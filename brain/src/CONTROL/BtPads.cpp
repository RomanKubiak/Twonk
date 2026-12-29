#include "BtPads.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

/// @file BtPads.cpp
/// @brief Finding and reading the controllers' input nodes.

namespace {
template <std::size_t N>
bool bitSet(const unsigned char (&bits)[N], int bit)
{
    return static_cast<std::size_t>(bit / 8) < N && (bits[bit / 8] >> (bit % 8) & 1);
}

/// A made-up controller for the screenshots (TWONK_PAD_DEMO).
PadCaps demoCaps(bool motion)
{
    PadCaps c;
    c.address = "00:11:22:33:44:55";
    c.vendor = 0x054c;
    c.motion = motion;
    c.name = motion ? "Wireless Controller Motion Sensors" : "Wireless Controller";
    input_absinfo stick{};
    stick.maximum = 255;
    stick.value = 128;
    input_absinfo trigger = stick;
    trigger.value = 90;
    input_absinfo sensor{};
    sensor.minimum = -32768, sensor.maximum = 32767, sensor.resolution = 8192, sensor.value = 3000;
    if (motion) {
        for (int a = ABS_X; a <= ABS_RZ; ++a) c.axes.push_back({a, sensor});
        return c;
    }
    for (int a : {ABS_X, ABS_Y, ABS_RX, ABS_RY}) c.axes.push_back({a, stick});
    c.axes[1].second.value = 40;
    for (int a : {ABS_Z, ABS_RZ}) c.axes.push_back({a, trigger});
    for (int k = BTN_SOUTH; k <= BTN_THUMBR; ++k)
        if (k != BTN_C && k != BTN_Z) c.keys.push_back(k);
    return c;
}
}  // namespace

BtPads::~BtPads() { stop(); }

void BtPads::start()
{
    if (running.exchange(true)) return;
    if (std::getenv("TWONK_PAD_DEMO")) {
        std::lock_guard<std::mutex> g(lock);
        for (const bool motion : {false, true}) {
            const PadCaps c = demoCaps(motion);
            nodes.push_back(std::make_unique<Node>(Node{-1, "", keyFor(c), PadNode(c)}));
        }
        nodes[0]->pad.event(EV_KEY, BTN_EAST, 1);
        rebuild();
        return;
    }
    thread = std::thread([this] { run(); });
    pthread_setname_np(thread.native_handle(), "bt-pads");
}

void BtPads::stop()
{
    running.store(false);
    if (thread.joinable()) thread.join();
    for (const auto& n : nodes)
        if (n->fd >= 0) ::close(n->fd);
    std::lock_guard<std::mutex> g(lock);
    nodes.clear();
    rebuild();
}

std::string BtPads::slug(const std::string& name)
{
    std::string s;
    for (const char c : name) {
        if (std::isalnum(static_cast<unsigned char>(c))) s += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        else if (!s.empty() && s.back() != '-') s += '-';
    }
    while (!s.empty() && s.back() == '-') s.pop_back();
    return s.empty() ? "controller" : s;
}

std::string BtPads::keyFor(const PadCaps& caps)
{
    // a second one of the same make is "-2", and stays it when it comes back
    const std::string name = slug(caps.name);
    std::vector<std::string>& had = numbers[name];
    auto it = std::find(had.begin(), had.end(), caps.address);
    if (it == had.end()) it = had.insert(had.end(), caps.address);
    const auto n = it - had.begin() + 1;
    return "pad." + name + (n > 1 ? "-" + std::to_string(n) : "") + ".";
}

bool BtPads::capabilities(int fd, PadCaps& c)
{
    input_id id{};
    if (::ioctl(fd, EVIOCGID, &id) < 0 || id.bustype != BUS_BLUETOOTH) return false;
    c.vendor = id.vendor;
    char text[256] = {};
    if (::ioctl(fd, EVIOCGNAME(sizeof text - 1), text) >= 0) c.name = text;
    std::memset(text, 0, sizeof text);
    if (::ioctl(fd, EVIOCGUNIQ(sizeof text - 1), text) >= 0) c.address = text;
    unsigned char props[(INPUT_PROP_MAX + 8) / 8] = {};
    if (::ioctl(fd, EVIOCGPROP(sizeof props), props) >= 0) c.motion = bitSet(props, INPUT_PROP_ACCELEROMETER);
    unsigned char keys[(KEY_MAX + 8) / 8] = {}, rel[(REL_MAX + 8) / 8] = {}, abs[(ABS_MAX + 8) / 8] = {};
    if (::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) >= 0)
        for (int k = 1; k <= KEY_MAX; ++k)
            if (bitSet(keys, k)) c.keys.push_back(k);
    if (::ioctl(fd, EVIOCGBIT(EV_REL, sizeof rel), rel) >= 0)
        for (int r = 0; r <= REL_MAX; ++r)
            if (bitSet(rel, r)) c.wheels.push_back(r);
    if (::ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs), abs) >= 0)
        for (int a = 0; a <= ABS_MAX; ++a) {
            input_absinfo info{};
            if (bitSet(abs, a) && ::ioctl(fd, EVIOCGABS(a), &info) >= 0) c.axes.push_back({a, info});
        }
    return PadNode::usable(c);
}

void BtPads::refresh(Node& n)
{
    for (const auto& a : n.pad.about().axes) {
        input_absinfo info{};
        if (::ioctl(n.fd, EVIOCGABS(a.first), &info) >= 0) n.pad.event(EV_ABS, a.first, info.value);
    }
    unsigned char down[(KEY_MAX + 8) / 8] = {};
    if (::ioctl(n.fd, EVIOCGKEY(sizeof down), down) >= 0)
        for (const int k : n.pad.about().keys) n.pad.event(EV_KEY, k, bitSet(down, k) ? 1 : 0);
}

void BtPads::look()
{
    DIR* d = ::opendir("/dev/input");
    if (!d) return;
    while (const dirent* e = ::readdir(d)) {
        if (std::strncmp(e->d_name, "event", 5) != 0) continue;
        const std::string file = std::string("/dev/input/") + e->d_name;
        if (std::any_of(nodes.begin(), nodes.end(), [&](const auto& n) { return n->file == file; })) continue;
        struct stat st{};
        if (::stat(file.c_str(), &st) != 0) continue;
        // looked at already, unless it is another one now or udev has just opened it to us
        const std::uint64_t mark = static_cast<std::uint64_t>(st.st_ino) * 1000003u ^
                                   (static_cast<std::uint64_t>(st.st_ctim.tv_sec) * 1000000000u + static_cast<std::uint64_t>(st.st_ctim.tv_nsec));
        const auto it = passed.find(file);
        if (it != passed.end() && it->second == mark) continue;
        const int fd = ::open(file.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        PadCaps caps;
        if (fd < 0 || !capabilities(fd, caps)) {
            if (fd >= 0) ::close(fd);
            passed[file] = mark;
            continue;
        }
        auto n = std::make_unique<Node>(Node{fd, file, keyFor(caps), PadNode(caps)});
        if (n->pad.ours()) ::ioctl(fd, EVIOCGRAB, 1);   // a touchpad is not to move the screen's pointer
        std::printf("controller: %s (%s) at %s, %zu controls\n", caps.name.c_str(), caps.address.c_str(), file.c_str(), n->pad.controls().size());
        std::lock_guard<std::mutex> g(lock);
        nodes.push_back(std::move(n));
        rebuild();
    }
    ::closedir(d);
}

void BtPads::rebuild()
{
    shown.clear();
    from.clear();
    std::vector<std::vector<const Node*>> groups;
    for (const auto& n : nodes) {
        const PadCaps& c = n->pad.about();
        std::size_t i = 0;
        while (i < shown.size() && (c.address.empty() || shown[i].address != c.address)) ++i;
        if (i == shown.size()) {
            shown.push_back({c.name, c.address, {}});
            groups.emplace_back();
        }
        if (c.name.size() < shown[i].name.size()) shown[i].name = c.name;   // without its "Motion Sensors"
        groups[i].push_back(n.get());
    }
    for (std::size_t i = 0; i < shown.size(); ++i)
        for (const Node* n : groups[i]) {
            // "TOUCHPAD X": what the node's name has over the controller's
            const std::string& name = n->pad.about().name;
            std::string extra;
            if (!n->pad.about().motion && name.size() > shown[i].name.size() && name.compare(0, shown[i].name.size(), shown[i].name) == 0) {
                extra = name.substr(shown[i].name.size() + 1) + " ";
                for (char& ch : extra) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            }
            for (std::size_t k = 0; k < n->pad.controls().size(); ++k) {
                const PadNode::Control& c = n->pad.controls()[k];
                shown[i].controls.push_back({n->key + c.key, extra + c.label, c.value, c.button});
                from.push_back({n, k});
            }
        }
    ++changed;
}

bool BtPads::read(std::vector<Device>& list, std::uint64_t& version) const
{
    std::lock_guard<std::mutex> g(lock);
    const bool fresh = version != changed;
    if (fresh) {
        list = shown;
        version = changed;
    }
    std::size_t at = 0;
    for (Device& d : list)
        for (Control& c : d.controls) {
            c.value = from[at].first->pad.controls()[from[at].second].value;
            ++at;
        }
    return fresh;
}

void BtPads::run()
{
    auto next = std::chrono::steady_clock::now();
    while (running.load()) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= next) {
            next = now + std::chrono::seconds(1);
            look();
        }
        std::vector<pollfd> fds;
        for (const auto& n : nodes) fds.push_back({n->fd, POLLIN, 0});
        if (::poll(fds.data(), fds.size(), nodes.empty() ? 500 : 100) <= 0) continue;
        for (std::size_t i = fds.size(); i-- > 0;) {
            if (!fds[i].revents) continue;
            Node& n = *nodes[i];
            input_event ev[64];
            const ssize_t got = ::read(n.fd, ev, sizeof ev);
            if (got <= 0) {
                if (got < 0 && (errno == EAGAIN || errno == EINTR)) continue;
                std::printf("controller: %s gone\n", n.pad.about().name.c_str());
                ::close(n.fd);
                std::lock_guard<std::mutex> g(lock);
                nodes.erase(nodes.begin() + static_cast<std::ptrdiff_t>(i));
                rebuild();
                continue;
            }
            std::lock_guard<std::mutex> g(lock);
            bool more = false;
            for (std::size_t k = 0; k < static_cast<std::size_t>(got) / sizeof ev[0]; ++k) {
                if (ev[k].type == EV_SYN && ev[k].code == SYN_DROPPED) refresh(n);
                else more = n.pad.event(ev[k].type, ev[k].code, ev[k].value) || more;
            }
            if (more) rebuild();
        }
    }
}
