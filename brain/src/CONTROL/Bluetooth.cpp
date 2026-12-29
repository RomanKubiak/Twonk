#include "Bluetooth.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dbus/dbus.h>
#include <functional>
#include <pthread.h>

/// @file Bluetooth.cpp
/// @brief BlueZ over D-Bus, on its thread.

namespace {
constexpr const char* bluez = "org.bluez";
constexpr const char* agentPath = "/org/twonk/pads";
constexpr auto scanFor = std::chrono::seconds(60);
using Clock = std::chrono::steady_clock;

struct Error {
    std::string name, text;
    explicit operator bool() const { return !name.empty(); }
};

std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
}  // namespace

/// The connection, all of it the thread's.
struct Bluetooth::Impl {
    Bluetooth& owner;
    DBusConnection* bus = nullptr;
    std::string adapter;          // its object, "" none
    std::string pairing;          // the device being paired: the only one the agent answers for
    bool agent = false;
    std::vector<Device> found;
    bool powered = false;

    explicit Impl(Bluetooth& o) : owner(o) {}
    ~Impl() { close(); }

    void close()
    {
        if (!bus) return;
        dbus_connection_close(bus);
        dbus_connection_unref(bus);
        bus = nullptr;
        agent = false;
        adapter.clear();
    }

    bool open()
    {
        if (bus && dbus_connection_get_is_connected(bus)) return true;
        close();
        DBusError e;
        dbus_error_init(&e);
        bus = dbus_bus_get_private(DBUS_BUS_SYSTEM, &e);
        dbus_error_free(&e);
        if (bus) dbus_connection_set_exit_on_disconnect(bus, FALSE);
        return bus != nullptr;
    }

    /// Sends @p m (taking it) and waits, answering BlueZ's questions to the agent meanwhile.
    DBusMessage* call(DBusMessage* m, int timeoutMs, Error& error)
    {
        DBusPendingCall* pending = nullptr;
        const bool sent = dbus_connection_send_with_reply(bus, m, &pending, timeoutMs) && pending;
        dbus_message_unref(m);
        if (!sent) {
            error = {"disconnected", "no D-Bus"};
            return nullptr;
        }
        while (!dbus_pending_call_get_completed(pending)) {
            if (owner.stopping.load() || !dbus_connection_read_write_dispatch(bus, 100)) {
                dbus_pending_call_cancel(pending);
                dbus_pending_call_unref(pending);
                error = {"disconnected", "stopped"};
                return nullptr;
            }
        }
        DBusMessage* reply = dbus_pending_call_steal_reply(pending);
        dbus_pending_call_unref(pending);
        if (reply && dbus_message_get_type(reply) == DBUS_MESSAGE_TYPE_ERROR) {
            const char* text = nullptr;
            dbus_message_get_args(reply, nullptr, DBUS_TYPE_STRING, &text, DBUS_TYPE_INVALID);
            error = {dbus_message_get_error_name(reply), text ? text : ""};
            dbus_message_unref(reply);
            return nullptr;
        }
        return reply;
    }

    Error simple(const std::string& path, const char* interface, const char* method, int timeoutMs = 10000,
                 const std::function<void(DBusMessage*)>& args = nullptr)
    {
        Error error;
        DBusMessage* m = dbus_message_new_method_call(bluez, path.c_str(), interface, method);
        if (args) args(m);
        if (DBusMessage* r = call(m, timeoutMs, error)) dbus_message_unref(r);
        return error;
    }

    Error setTrue(const std::string& path, const char* interface, const char* property)
    {
        return simple(path, "org.freedesktop.DBus.Properties", "Set", 10000, [&](DBusMessage* m) {
            DBusMessageIter it, v;
            const dbus_bool_t yes = TRUE;
            dbus_message_iter_init_append(m, &it);
            dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &interface);
            dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &property);
            dbus_message_iter_open_container(&it, DBUS_TYPE_VARIANT, "b", &v);
            dbus_message_iter_append_basic(&v, DBUS_TYPE_BOOLEAN, &yes);
            dbus_message_iter_close_container(&it, &v);
        });
    }

    /// BlueZ asks the agent: yes to whatever a controller needs, for the one being paired.
    static DBusHandlerResult asked(DBusConnection* bus, DBusMessage* m, void* self)
    {
        Impl& me = *static_cast<Impl*>(self);
        if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_METHOD_CALL || !dbus_message_has_interface(m, "org.bluez.Agent1"))
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        const std::string method = dbus_message_get_member(m);
        DBusMessage* reply = nullptr;
        if (method == "Release" || method == "Cancel") {
            reply = dbus_message_new_method_return(m);
        } else {
            DBusMessageIter it;
            const char* device = "";
            if (dbus_message_iter_init(m, &it) && dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_OBJECT_PATH) dbus_message_iter_get_basic(&it, &device);
            if (me.pairing.empty() || me.pairing != device) {
                reply = dbus_message_new_error(m, "org.bluez.Error.Rejected", "not being paired here");
            } else {
                reply = dbus_message_new_method_return(m);
                const char* pin = "0000";   // what controllers without a screen take
                const dbus_uint32_t passkey = 0;
                if (method == "RequestPinCode") dbus_message_append_args(reply, DBUS_TYPE_STRING, &pin, DBUS_TYPE_INVALID);
                if (method == "RequestPasskey") dbus_message_append_args(reply, DBUS_TYPE_UINT32, &passkey, DBUS_TYPE_INVALID);
            }
        }
        dbus_connection_send(bus, reply, nullptr);
        dbus_message_unref(reply);
        return DBUS_HANDLER_RESULT_HANDLED;
    }

    Error needAgent()
    {
        if (agent) return {};
        static const DBusObjectPathVTable table = {nullptr, &Impl::asked, nullptr, nullptr, nullptr, nullptr};
        dbus_connection_register_object_path(bus, agentPath, &table, this);
        const Error e = simple("/org/bluez", "org.bluez.AgentManager1", "RegisterAgent", 10000, [](DBusMessage* m) {
            const char* path = agentPath;
            const char* ability = "NoInputNoOutput";
            dbus_message_append_args(m, DBUS_TYPE_OBJECT_PATH, &path, DBUS_TYPE_STRING, &ability, DBUS_TYPE_INVALID);
        });
        agent = !e;
        return e;
    }

    /// Everything BlueZ knows: the adapter and the devices.
    bool list()
    {
        Error error;
        DBusMessage* r = call(dbus_message_new_method_call(bluez, "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects"), 5000, error);
        adapter.clear();
        found.clear();
        if (!r) return false;
        DBusMessageIter top, objects;
        dbus_message_iter_init(r, &top);
        if (dbus_message_iter_get_arg_type(&top) == DBUS_TYPE_ARRAY)
            for (dbus_message_iter_recurse(&top, &objects); dbus_message_iter_get_arg_type(&objects) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&objects)) {
                DBusMessageIter object, interfaces;
                const char* path = "";
                dbus_message_iter_recurse(&objects, &object);
                dbus_message_iter_get_basic(&object, &path);
                dbus_message_iter_next(&object);
                for (dbus_message_iter_recurse(&object, &interfaces); dbus_message_iter_get_arg_type(&interfaces) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&interfaces)) {
                    DBusMessageIter entry, props;
                    const char* interface = "";
                    dbus_message_iter_recurse(&interfaces, &entry);
                    dbus_message_iter_get_basic(&entry, &interface);
                    dbus_message_iter_next(&entry);
                    dbus_message_iter_recurse(&entry, &props);
                    if (!std::strcmp(interface, "org.bluez.Adapter1")) {
                        if (adapter.empty()) adapter = path, powered = adapterPowered(props);
                    } else if (!std::strcmp(interface, "org.bluez.Device1")) {
                        found.push_back(device(path, props));
                    }
                }
            }
        dbus_message_unref(r);
        std::stable_sort(found.begin(), found.end(), [](const Device& a, const Device& b) {
            const auto rank = [](const Device& d) { return d.connected ? 0 : d.paired ? 1 : 2; };
            if (rank(a) != rank(b)) return rank(a) < rank(b);
            return (a.rssi ? a.rssi : -200) > (b.rssi ? b.rssi : -200);
        });
        return !adapter.empty();
    }

    /// Each property's name and value, the value's iterator inside its variant.
    template <class F>
    static void each(DBusMessageIter props, F&& f)
    {
        for (; dbus_message_iter_get_arg_type(&props) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&props)) {
            DBusMessageIter p, v;
            const char* name = "";
            dbus_message_iter_recurse(&props, &p);
            dbus_message_iter_get_basic(&p, &name);
            dbus_message_iter_next(&p);
            dbus_message_iter_recurse(&p, &v);
            f(std::string(name), v, dbus_message_iter_get_arg_type(&v));
        }
    }

    static bool adapterPowered(const DBusMessageIter& props)
    {
        bool on = false;
        each(props, [&](const std::string& name, DBusMessageIter& v, int type) {
            dbus_bool_t b = FALSE;
            if (name == "Powered" && type == DBUS_TYPE_BOOLEAN) dbus_message_iter_get_basic(&v, &b), on = b;
        });
        return on;
    }

    static Device device(const char* path, const DBusMessageIter& props)
    {
        Device d;
        d.path = path;
        std::string icon;
        bool sink = false;
        unsigned cls = 0, appearance = 0;
        each(props, [&](const std::string& name, DBusMessageIter& v, int type) {
            const auto text = [&] { const char* s = ""; dbus_message_iter_get_basic(&v, &s); return std::string(s); };
            if (type == DBUS_TYPE_STRING && name == "Address") d.address = text();
            if (type == DBUS_TYPE_STRING && name == "Name") d.name = text();
            if (type == DBUS_TYPE_STRING && name == "Icon") icon = text();
            if (type == DBUS_TYPE_UINT32 && name == "Class") { dbus_uint32_t u = 0; dbus_message_iter_get_basic(&v, &u); cls = u; }
            if (type == DBUS_TYPE_UINT16 && name == "Appearance") { dbus_uint16_t u = 0; dbus_message_iter_get_basic(&v, &u); appearance = u; }
            if (type == DBUS_TYPE_INT16 && name == "RSSI") { dbus_int16_t n = 0; dbus_message_iter_get_basic(&v, &n); d.rssi = n; }
            if (type == DBUS_TYPE_ARRAY && name == "UUIDs") {
                DBusMessageIter u;
                for (dbus_message_iter_recurse(&v, &u); dbus_message_iter_get_arg_type(&u) == DBUS_TYPE_STRING; dbus_message_iter_next(&u)) {
                    const char* s = "";
                    dbus_message_iter_get_basic(&u, &s);
                    sink = sink || !std::strncmp(s, "0000110b-", 9);
                }
            }
            if (type == DBUS_TYPE_BOOLEAN) {
                dbus_bool_t b = FALSE;
                dbus_message_iter_get_basic(&v, &b);
                if (name == "Paired") d.paired = b;
                if (name == "Connected") d.connected = b;
            }
        });
        d.headphones = looksLikeHeadphones(icon, cls, sink);
        d.controller = !d.headphones && looksLikeController(icon, cls, appearance, d.name);
        return d;
    }
};

bool Bluetooth::looksLikeController(const std::string& icon, unsigned cls, unsigned appearance, const std::string& name)
{
    if (icon == "input-gaming") return true;
    if ((cls >> 8 & 0x1f) == 5 && ((cls >> 2 & 0x0f) == 1 || (cls >> 2 & 0x0f) == 2)) return true;   // a peripheral: joystick, gamepad
    if (appearance == 0x03C3 || appearance == 0x03C4) return true;                                 // the same, low energy
    const std::string n = upper(name);
    for (const char* part : {"CONTROLLER", "GAMEPAD", "JOY-CON", "JOYSTICK", "JOYPAD", "8BITDO", "VR BOX", "VR-", "REMOTE", "NINTENDO", "XBOX", "SHINECON", "MOCUTE", "GAMESIR"})
        if (n.find(part) != std::string::npos) return true;
    return false;
}

bool Bluetooth::looksLikeHeadphones(const std::string& icon, unsigned cls, bool sink)
{
    if (sink || icon == "audio-headphones" || icon == "audio-headset") return true;
    if ((cls >> 8 & 0x1f) != 4) return false;   // audio and video: of these what is heard
    const unsigned minor = cls >> 2 & 0x3f;     // headset, hands-free, loudspeaker, headphones, portable, hi-fi
    return minor == 1 || minor == 2 || (minor >= 5 && minor <= 7) || minor == 10;
}

std::string Bluetooth::explain(const std::string& error, const std::string& text)
{
    const auto is = [&](const char* e) { return error == std::string("org.bluez.Error.") + e; };
    if (is("AuthenticationFailed") || is("AuthenticationRejected") || is("AuthenticationCanceled")) return "it refused the pairing: put it in pairing mode again and retry";
    if (is("AuthenticationTimeout") || error == "org.freedesktop.DBus.Error.NoReply" || error == "org.freedesktop.DBus.Error.Timeout") return "it did not answer: is it still in pairing mode?";
    if (is("ConnectionAttemptFailed")) return "could not reach it: is it on, near, and in pairing mode?";
    if (is("NotReady")) return "Bluetooth is switched off";
    if (error == "org.freedesktop.DBus.Error.UnknownObject" || error == "org.freedesktop.DBus.Error.UnknownMethod" || is("DoesNotExist")) return "it is out of range: scan again";
    if (error == "org.freedesktop.DBus.Error.AccessDenied") return "the system does not allow it";
    if (text.find("page-timeout") != std::string::npos || text.find("Host is down") != std::string::npos) return "it is off or out of range";
    return text.empty() ? error : text;
}

Bluetooth::~Bluetooth() { stop(); }

void Bluetooth::stop()
{
    stopping.store(true);
    wake.notify_all();
    if (thread.joinable()) thread.join();
}

void Bluetooth::want()
{
    std::lock_guard<std::mutex> g(lock);
    if (Clock::now() + std::chrono::milliseconds(1500) > wantedUntil) wake.notify_all();
    wantedUntil = Clock::now() + std::chrono::seconds(2);
    if (std::getenv("TWONK_PAD_DEMO")) {   // for the screenshots
        now.ready = now.scanning = true;
        now.message = "Looking for devices";
        now.devices = {{"/a", "00:11:22:33:44:55", "Wireless Controller", 0, true, true, true},
                       {"/b", "98:B6:E9:00:11:22", "Joy-Con (R)", 0, true, false, true},
                       {"/c", "E4:17:D8:AA:BB:CC", "8BitDo Zero 2 gamepad", -58, false, false, true},
                       {"/d", "5C:F3:70:12:34:56", "Living room TV", -81, false, false, false},
                       {"/e", "38:18:4C:00:11:22", "Studio headphones", 0, true, true, false, true}};
        return;
    }
    start();
}

void Bluetooth::start()
{
    if (thread.joinable() || stopping.load()) return;
    thread = std::thread([this] { run(); });
    pthread_setname_np(thread.native_handle(), "bluetooth");
}

Bluetooth::State Bluetooth::state() const
{
    std::lock_guard<std::mutex> g(lock);
    return now;
}

void Bluetooth::ask(Do what, const std::string& address)
{
    std::lock_guard<std::mutex> g(lock);
    if (!address.empty() && !now.busy.empty()) return;   // one at a time
    if (!address.empty()) now.busy = address;
    asked.push_back({what, address});
    start();
    wake.notify_all();
}

void Bluetooth::scan(bool on) { ask(on ? Do::scanOn : Do::scanOff); }
void Bluetooth::pair(const std::string& a) { ask(Do::pair, a); }
void Bluetooth::connect(const std::string& a) { ask(Do::connect, a); }
void Bluetooth::disconnect(const std::string& a) { ask(Do::disconnect, a); }
void Bluetooth::forget(const std::string& a) { ask(Do::forget, a); }

void Bluetooth::run()
{
    Impl io(*this);
    Clock::time_point scanUntil{};
    bool scanning = false;
    const auto say = [&](const std::string& text, bool failed) {
        std::lock_guard<std::mutex> g(lock);
        now.message = text;
        now.failed = failed;
        if (!text.empty()) std::printf("bluetooth: %s\n", text.c_str());
    };
    const auto stopScan = [&] {
        if (scanning && !io.adapter.empty()) io.simple(io.adapter, "org.bluez.Adapter1", "StopDiscovery");
        scanning = false;
    };
    while (!stopping.load()) {
        std::pair<Do, std::string> job{Do::scanOff, ""};
        bool have = false;
        {
            std::unique_lock<std::mutex> g(lock);
            wake.wait_for(g, std::chrono::seconds(1), [&] { return stopping.load() || !asked.empty(); });
            if (!asked.empty()) {
                job = asked.front();
                asked.pop_front();
                have = true;
            }
        }
        if (stopping.load()) break;
        const bool looked = [&] { std::lock_guard<std::mutex> g(lock); return Clock::now() < wantedUntil; }();
        if (!looked && !have && !scanning) continue;   // nobody is looking
        const bool ready = io.open() && io.list();
        if (!ready) scanning = false;
        if (have && !ready) {
            say("No Bluetooth: the adapter is missing or its service is not running", true);
        } else if (have) {
            const auto it = std::find_if(io.found.begin(), io.found.end(), [&](const Device& d) { return d.address == job.second; });
            const Device d = it != io.found.end() ? *it : Device{};
            const std::string name = d.name.empty() ? job.second : d.name;
            Error e;
            if (job.first == Do::scanOn) {
                if (!io.powered) e = io.setTrue(io.adapter, "org.bluez.Adapter1", "Powered");
                if (!e) e = io.simple(io.adapter, "org.bluez.Adapter1", "StartDiscovery");
                scanning = !e || e.name == "org.bluez.Error.InProgress";
                scanUntil = Clock::now() + scanFor;
                say(scanning ? "Looking for devices" : "Cannot look for devices: " + explain(e.name, e.text), !scanning);
            } else if (job.first == Do::scanOff) {
                stopScan();
                say("", false);
            } else if (d.path.empty()) {
                say(name + ": it is out of range: scan again", true);
            } else if (job.first == Do::pair) {
                say("Pairing " + name, false);
                stopScan();   // a radio that is searching answers a pairing badly
                e = io.needAgent();
                io.pairing = d.path;
                if (!e) e = io.simple(d.path, "org.bluez.Device1", "Pair", 45000);
                if (!e || e.name == "org.bluez.Error.AlreadyExists") {
                    io.setTrue(d.path, "org.bluez.Device1", "Trusted");   // so it may reconnect by itself
                    say("Connecting " + name, false);
                    e = io.simple(d.path, "org.bluez.Device1", "Connect", 30000);
                    say(e ? name + " is paired but did not connect: " + explain(e.name, e.text) : name + " is paired and connected", static_cast<bool>(e));
                    if (d.headphones && onHeadphones) onHeadphones(d);
                } else {
                    say(name + ": " + explain(e.name, e.text), true);
                }
                io.pairing.clear();
            } else if (job.first == Do::connect) {
                say("Connecting " + name, false);
                stopScan();
                e = io.simple(d.path, "org.bluez.Device1", "Connect", 30000);
                say(e ? name + ": " + explain(e.name, e.text) : name + " is connected", static_cast<bool>(e));
                if (!e && d.headphones && onHeadphones) onHeadphones(d);
            } else if (job.first == Do::disconnect) {
                e = io.simple(d.path, "org.bluez.Device1", "Disconnect");
                say(e ? name + ": " + explain(e.name, e.text) : name + " is disconnected", static_cast<bool>(e));
            } else if (job.first == Do::forget) {
                e = io.simple(io.adapter, "org.bluez.Adapter1", "RemoveDevice", 10000, [&](DBusMessage* m) {
                    const char* path = d.path.c_str();
                    dbus_message_append_args(m, DBUS_TYPE_OBJECT_PATH, &path, DBUS_TYPE_INVALID);
                });
                say(e ? name + ": " + explain(e.name, e.text) : name + " is forgotten", static_cast<bool>(e));
            }
            io.list();
        }
        if (scanning && (Clock::now() > scanUntil || !looked)) {   // it slows everything else on the radio
            stopScan();
            say("", false);
        }
        std::lock_guard<std::mutex> g(lock);
        now.ready = ready;
        now.scanning = scanning;
        now.devices = io.found;
        if (have && !job.second.empty()) now.busy.clear();
    }
    // (the connection closes: with it BlueZ calls off this one's search, and its agent)
}
