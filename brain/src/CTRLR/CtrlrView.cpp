#include "CtrlrView.hpp"
#include "UI/Widgets/Keyboard.hpp"
#include "UI/Widgets/Touch.hpp"

#include "MIDI/LivePlay.hpp"
#include "MIDI/MidiHub.hpp"
#include "MIDI/MidiNames.hpp"
#include "RtMidi.h"
#include "MIDI/VoiceMidiOut.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Knob.hpp"
#include "UI/Widgets/PanelSlider.hpp"
#include "UI/Widgets/PanelSwitch.hpp"
#include "imgui_internal.h"

#include "json.hpp"

#include <algorithm>
#include <chrono>
#include <set>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

/// @file CtrlrView.cpp
/// @brief The CTRLR page's instances and their panels (CtrlrView.hpp).

namespace {

widgets::KnobStyle styleOf(const std::string& s)
{
    static const std::pair<const char*, widgets::KnobStyle> styles[] = {
        {"silver", widgets::KnobStyle::silver}, {"black", widgets::KnobStyle::black}, {"red", widgets::KnobStyle::red},
        {"blue", widgets::KnobStyle::blue},     {"green", widgets::KnobStyle::green}, {"white", widgets::KnobStyle::white},
        {"dark", widgets::KnobStyle::dark},     {"brown", widgets::KnobStyle::brown}, {"evolver", widgets::KnobStyle::evolver}};
    for (const auto& [name, style] : styles)
        if (s == name) return style;
    return widgets::KnobStyle::silver;
}

/// @brief "#rrggbb" as a colour, or nothing.
std::optional<ImVec4> colour(const std::string& s)
{
    if (s.size() != 7 || s[0] != '#') return std::nullopt;
    const unsigned long v = std::strtoul(s.c_str() + 1, nullptr, 16);
    return ImVec4(((v >> 16) & 255) / 255.0f, ((v >> 8) & 255) / 255.0f, (v & 255) / 255.0f, 1.0f);
}

std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}


}  // namespace

CtrlrView::~CtrlrView()
{
    if (dirty) saveState();
}

void CtrlrView::touched()
{
    dirty = true;
    changedAt = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0.0;
}

void CtrlrView::setup(const std::string& devicesDir, const std::string& path)
{
    ctrlr::setFolder(devicesDir);
    statePath = path;
    devices.clear();
    errors.clear();
    for (const std::string& file : ctrlr::catalogue(devicesDir)) {
        std::string error;
        if (auto d = ctrlr::load(file, error)) {
            if (!statePath.empty() && !ctrlr::loadPresets(*d, presetsPath(*d), error))   // the user's own, kept beside the state
                errors.push_back(error), std::fprintf(stderr, "ctrlr6: %s\n", error.c_str());
            devices.push_back(std::move(d));
        } else {
            errors.push_back(error), std::fprintf(stderr, "ctrlr6: %s\n", error.c_str());
        }
    }
    loadState();
    // TWONK_CTRLR_DEVICE: a device id (or several, comma separated) to make instances of and show
    if (const char* e = std::getenv("TWONK_CTRLR_DEVICE")) {
        std::string list = e;
        for (std::size_t at = 0; at <= list.size();) {
            const std::size_t comma = std::min(list.find(',', at), list.size());
            const std::string id = list.substr(at, comma - at);
            for (int d = 0; d < static_cast<int>(devices.size()); ++d)
                if (devices[static_cast<std::size_t>(d)]->id == id && canAdd(d)) addInstance(d), chosen = d;
            at = comma + 1;
        }
    }
    if (instances.empty())   // the first start: one of each
        for (int d = 0; d < static_cast<int>(devices.size()); ++d) addInstance(d);
    // TWONK_CTRLR_VARS: "view=1,osc=3" - vars of the instance shown, for screenshots
    if (const char* e = std::getenv("TWONK_CTRLR_VARS"); e && current >= 0) {
        std::string list = e;
        for (std::size_t at = 0; at < list.size();) {
            const std::size_t comma = std::min(list.find(',', at), list.size());
            const std::string item = list.substr(at, comma - at);
            const std::size_t eq = item.find('=');
            auto& vars = instances[static_cast<std::size_t>(current)].vars;
            if (eq != std::string::npos && vars.count(item.substr(0, eq))) vars[item.substr(0, eq)] = std::atoi(item.c_str() + eq + 1);
            at = comma + 1;
        }
    }
    // TWONK_CTRLR_LOOK: the look of the instance shown, by its index (screenshots)
    if (const char* e = std::getenv("TWONK_CTRLR_LOOK"); e && current >= 0 && current < static_cast<int>(instances.size()))
        instances[static_cast<std::size_t>(current)].look = std::atoi(e);
    for (int i = 0; i < static_cast<int>(instances.size()); ++i) startInstance(i);
    if (current < 0 || current >= static_cast<int>(instances.size())) current = instances.empty() ? -1 : 0;
    if (const char* e = std::getenv("TWONK_CTRLR_PAGE"); e && current >= 0) instances[static_cast<std::size_t>(current)].page = std::atoi(e);
    // TWONK_CTRLR_TREE: print the parameter folders (CTRLR's), for a look at what was registered
    if (std::getenv("TWONK_CTRLR_TREE")) {
        const ParamFolder tree = params.tree();
        const auto print = [&](const auto& self, const ParamFolder& f, int depth) -> void {
            std::printf("%*s%s/ (%d)\n", depth * 2, "", f.name.c_str(), f.total());
            for (const ParamFolder& sub : f.folders) self(self, sub, depth + 1);
            if (depth >= 3)
                for (std::size_t i = 0; i < std::min<std::size_t>(f.params.size(), 3); ++i)
                    std::printf("%*s%s = %d\n", depth * 2 + 2, "", params.at(f.params[i]).id().c_str(), params.at(f.params[i]).intValue());
        };
        for (const ParamFolder& f : tree.folders)
            if (f.name == "CTRLR") print(print, f, 0);
            else std::printf("%s/ (%d)\n", f.name.c_str(), f.total());
        std::fflush(stdout);
    }
}

int CtrlrView::destinationOf(const std::string& key) const
{
    for (const Instance& in : instances)
        if (in.key == key) return in.destination;
    return MidiHub::off;
}

bool CtrlrView::canAdd(int device) const
{
    // a device file can cap its instances (the ODDY board has two voices, so two)
    const int limit = devices[static_cast<std::size_t>(device)]->maxInstances;
    if (limit <= 0) return true;
    return std::count_if(instances.begin(), instances.end(), [device](const Instance& o) { return o.device == device; }) < limit;
}

CtrlrView::Instance& CtrlrView::addInstance(int device, int number)
{
    const ctrlr::Device& d = *devices[static_cast<std::size_t>(device)];
    std::string stem;   // the parameters' ids take the device's id, made safe for one
    for (const char c : d.id) stem += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : '_';
    const auto taken = [&](int n) {
        return std::any_of(instances.begin(), instances.end(), [&](const Instance& o) { return o.key == stem + "_" + std::to_string(n); });
    };
    if (number <= 0 || taken(number)) {   // the lowest number free for this device
        number = 1;
        while (taken(number)) ++number;
    }
    Instance in;
    in.device = device;
    in.key = stem + "_" + std::to_string(number);
    in.arp->setKey(in.key);   // the session has its settings under it
    in.name = upper(d.name) + " " + std::to_string(number);
    in.channel = d.channelPerInstance ? std::clamp(number, 1, 16) : d.channel;
    in.destination = MidiHub::off;
    if (d.port == "oddy") in.destination = MidiHub::oddy;   // where the file says it lives
    else if (d.port == "evo") in.destination = MidiHub::evo;
    else if (!d.port.empty()) in.destination = MidiHub::deviceNamed(d.port, &in.input);   // a module by its port's name
    // the folder of each parameter: where the panel shows it
    std::vector<std::string> folderOf(d.params.size(), "CTRLR/" + in.name + "/OTHER");
    std::vector<bool> placed(d.params.size(), false);
    for (const ctrlr::Page& page : d.pages)
        for (const ctrlr::Panel& panel : page.panels)
            for (const ctrlr::Group& group : panel.groups)
                for (const ctrlr::Control& c : group.controls) {
                    if (placed[static_cast<std::size_t>(c.index)]) continue;
                    placed[static_cast<std::size_t>(c.index)] = true;
                    std::string path = "CTRLR/" + in.name;
                    // page / panel (when the page has more than one) / group
                    const std::string none;
                    for (const std::string* part : {&page.name, page.panels.size() > 1 ? &panel.title : &none, &group.title})
                        if (!part->empty()) {   // a "/" in a name ("FILTER / AMP") would be a folder of its own
                            std::string name = upper(*part);
                            std::replace(name.begin(), name.end(), '/', '-');
                            path += "/" + name;
                        }
                    folderOf[static_cast<std::size_t>(c.index)] = path;
                }
    const std::string prefix = "ctrlr." + in.key + ".";
    for (std::size_t i = 0; i < d.params.size(); ++i) {
        const ctrlr::Param& p = d.params[i];
        const bool named = !p.options.empty() && p.min == 0;   // an option parameter counts its names from 0
        Parameter& q = params.add(prefix + p.id, p.name, named ? ParamKind::option : ParamKind::integer, static_cast<float>(p.min),
                                  static_cast<float>(p.max), 1.0f, static_cast<float>(p.def), ParamRole::ctrlrParam, static_cast<int>(i),
                                  named ? p.options : std::vector<std::string>{});
        q.setGroup(p.group.empty() ? folderOf[i] : "CTRLR/" + in.name + "/" + p.group);
        in.params.push_back(&q);
    }
    if (d.programs > 0) {
        in.program = &params.add(prefix + "program", "Program", ParamKind::integer, 0.0f, static_cast<float>(d.programs - 1), 1.0f, 0.0f,
                                 ParamRole::ctrlrProgram, 0);
        in.program->setGroup("CTRLR/" + in.name);
    }
    params.touchLayout();
    in.vars = d.vars;
    instances.push_back(std::move(in));
    current = static_cast<int>(instances.size()) - 1;
    touched();
    return instances.back();
}

void CtrlrView::removeInstance(int index)
{
    Instance& gone = instances[static_cast<std::size_t>(index)];
    for (int n = 0; n < 128; ++n)
        if (gone.held.test(static_cast<std::size_t>(n))) hub.noteOff(gone.destination, gone.channel, n);
    for (Parameter* p : gone.params) params.retire(p->id());
    if (gone.program) params.retire(gone.program->id());
    instances.erase(instances.begin() + index);
    current = std::min(current, static_cast<int>(instances.size()) - 1);
    touched();
}

CtrlrView::Instance* CtrlrView::instanceOf(const Parameter& param)
{
    // "ctrlr.<key>.<param>"
    const std::string& id = param.id();
    const std::size_t a = id.find('.'), b = a == std::string::npos ? a : id.find('.', a + 1);
    if (b == std::string::npos) return nullptr;
    const std::string key = id.substr(a + 1, b - a - 1);
    for (Instance& in : instances)
        if (in.key == key) return &in;
    return nullptr;
}

void CtrlrView::apply(const Parameter& param)
{
    Instance* in = instanceOf(param);
    if (!in) return;
    if (param.role() == ParamRole::ctrlrProgram) {
        if (in->receivedProgram == param.intValue()) {
            in->receivedProgram = -1;   // it came from the device (whose onProgramIn has run)
            std::printf("ctrlr: %s program %d, from the device: not sent back\n", in->name.c_str(), param.intValue() + 1);
        } else {
            std::printf("ctrlr: %s program %d -> %s channel %d\n", in->name.c_str(), param.intValue() + 1,
                        in->destination == MidiHub::off ? "OFF" : MidiHub::destinationName(in->destination), in->channel);
            const ctrlr::Device& dv = *devices[static_cast<std::size_t>(in->device)];
            if (dv.banks > 1)
                hub.send(in->destination, {static_cast<unsigned char>(0xB0 | ((in->channel - 1) & 15)), static_cast<unsigned char>(dv.bankCc),
                                           static_cast<unsigned char>(std::clamp(in->bank, 0, dv.banks - 1))});
            hub.send(in->destination, ctrlr::Device::programChange(param.intValue(), in->channel));
            // chosen here: the device's values change with it, so the hook asks for them as
            // it does when the program is chosen on the device
            const ctrlr::Device& d = *devices[static_cast<std::size_t>(in->device)];
            if (d.onProgramIn >= 0 && !in->input.empty()) runHook(static_cast<int>(in - instances.data()), d.onProgramIn, param.intValue());
        }
    } else if (const auto r = in->received.find(param.index()); r != in->received.end() && r->second == param.intValue()) {
        in->received.erase(r);   // the device's own value: not back to it
    } else {
        send(*in, param.index(), param.intValue());
    }
    touched();
    // its hook, whoever changed it
    const ctrlr::Device& d = *devices[static_cast<std::size_t>(in->device)];
    if (param.role() == ParamRole::ctrlrParam && !d.onParam.empty()) {
        const auto h = d.onParam.find(d.params[static_cast<std::size_t>(param.index())].id);
        if (h != d.onParam.end()) runHook(static_cast<int>(in - instances.data()), h->second, param.intValue());
    }
}

void CtrlrView::send(Instance& in, int param, int value)
{
    if (in.destination == MidiHub::off) return;
    std::vector<std::vector<unsigned char>> messages;
    std::string error;
    if (!devices[static_cast<std::size_t>(in.device)]->messages(param, value, in.channel, messages, &error))
        lastError = error;
    for (const auto& m : messages) hub.send(in.destination, m);
    if (!messages.empty()) in.sentAt[param] = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void CtrlrView::sendAll(Instance& in)
{
    for (int p = 0; p < static_cast<int>(in.params.size()); ++p) send(in, p, in.params[static_cast<std::size_t>(p)]->intValue());
}

void CtrlrView::loadState()
{
    if (statePath.empty()) return;
    std::ifstream f(statePath);
    if (!f) return;
    try {
        const nlohmann::json j = nlohmann::json::parse(f);
        for (const auto& s : j.at("instances")) {
            const std::string id = s.value("device", "");
            int device = -1;
            for (int d = 0; d < static_cast<int>(devices.size()); ++d)
                if (devices[static_cast<std::size_t>(d)]->id == id) device = d;
            if (device < 0) continue;   // its file is gone
            if (!canAdd(device)) continue;   // past the device's limit (a state from before it had one)
            Instance& in = addInstance(device, s.value("number", 0));
            const ctrlr::Device& d = *devices[static_cast<std::size_t>(device)];
            in.destination = std::clamp(s.value("destination", 0), 0, static_cast<int>(MidiHub::allDestinations) - 1);
            in.channel = std::clamp(s.value("channel", d.channel), 1, 16);
            in.page = s.value("page", 0);
            in.noteMap = s.value("noteMap", 0);
            in.octave = s.value("octave", 2);
            in.clock = s.value("clock", false);
            in.input = s.value("input", "");
            in.bank = s.value("bank", 0);
            in.look = std::clamp(s.value("look", 0), 0, std::max(0, static_cast<int>(d.looks.size()) - 1));
            in.preset = std::max(0, s.value("preset", 0));
            if (s.contains("vars"))
                for (const auto& [name, value] : s.at("vars").items())
                    if (in.vars.count(name) && value.is_number_integer()) in.vars[name] = value.get<int>();
            if (in.program) in.program->set(static_cast<float>(s.value("program", 0)));
            if (s.contains("values"))
                for (const auto& [key, value] : s.at("values").items()) {   // by id, so a changed file keeps what still fits
                    const int p = d.find(key);
                    if (p >= 0 && value.is_number()) in.params[static_cast<std::size_t>(p)]->set(value.get<float>());
                }
        }
        current = j.value("current", 0);
        chosen = std::clamp(j.value("chosen", 0), 0, std::max(0, static_cast<int>(devices.size()) - 1));
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ctrlr6: %s: %s\n", statePath.c_str(), e.what());
    }
    dirty = false;
}

void CtrlrView::saveState()
{
    dirty = false;
    if (statePath.empty()) return;
    nlohmann::json j;
    j["current"] = current;
    j["chosen"] = chosen;
    j["instances"] = nlohmann::json::array();
    for (const Instance& in : instances) {
        const ctrlr::Device& d = *devices[static_cast<std::size_t>(in.device)];
        const std::size_t underscore = in.key.rfind('_');
        nlohmann::json s = {{"device", d.id}, {"number", std::atoi(in.key.c_str() + underscore + 1)}, {"destination", in.destination},
                            {"channel", in.channel}, {"program", in.program ? in.program->intValue() : 0}, {"page", in.page},
                            {"noteMap", in.noteMap}, {"octave", in.octave}, {"vars", in.vars}, {"clock", in.clock}, {"input", in.input}, {"bank", in.bank},
                            {"look", in.look}, {"preset", in.preset}};
        nlohmann::json values = nlohmann::json::object();
        for (std::size_t p = 0; p < d.params.size(); ++p) values[d.params[p].id] = in.params[p]->intValue();
        s["values"] = values;
        j["instances"].push_back(s);
    }
    const std::string temp = statePath + ".tmp";
    {
        std::ofstream f(temp);
        if (!f) return;
        f << j.dump(1) << "\n";
    }
    std::rename(temp.c_str(), statePath.c_str());
}

void CtrlrView::draw(ImVec2 pos, ImVec2 size)
{
    const float pad = Theme::px(8.0f), gap = Theme::px(8.0f), ctlH = Theme::px(44.0f);
    float x = pos.x + pad;
    float y = pos.y + pad;

    // the top row: which device file, ADD, and a tab for every instance
    if (devices.empty()) {
        const std::string msg = "No device files in " + ctrlr::folder() + (errors.empty() ? std::string() : " - " + errors.front());
        widgets::textLeft(ImVec2(x, y), ImVec2(pos.x + size.x - pad, y + ctlH), msg.c_str(), Theme::px(16.0f), Theme::ink(0.8f));
        return;
    }
    chosen = std::clamp(chosen, 0, static_cast<int>(devices.size()) - 1);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::choice("devfile", "DEVICE FILE", chosen, static_cast<int>(devices.size()),
                        [this](int i) { return upper(devices[static_cast<std::size_t>(i)]->name); }, ImVec2(Theme::px(260.0f), ctlH)))
        dirty = true;
    x += Theme::px(260.0f) + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    const bool room = canAdd(chosen);   // the device may be at its limit (ODDY: two)
    if (widgets::button("add", room ? "+ ADD" : "FULL", ImVec2(Theme::px(90.0f), ctlH)) && room) {
        addInstance(chosen);
        startInstance(static_cast<int>(instances.size()) - 1);
    }
    x += Theme::px(90.0f) + gap * 2.0f;
    const float removeW = Theme::px(110.0f);
    const float tabsEnd = pos.x + size.x - pad - removeW - gap;
    for (int i = 0; i < static_cast<int>(instances.size()); ++i) {
        const std::string& n = instances[static_cast<std::size_t>(i)].name;
        const float bw = std::max(Theme::px(110.0f), ImGui::CalcTextSize(n.c_str()).x + Theme::px(28.0f));
        if (x + bw > tabsEnd) break;
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::PushID(i);
        if (widgets::button("inst", n.c_str(), ImVec2(bw, ctlH), i == current)) current = i, dirty = true;
        ImGui::PopID();
        x += bw + gap;
    }
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - pad - removeW, y));
    if (widgets::button("remove", "REMOVE", ImVec2(removeW, ctlH), false, current < 0) && current >= 0) removeInstance(current);
    if (current < 0) return;
    Instance& in = instances[static_cast<std::size_t>(current)];
    const ctrlr::Device& dev = *devices[static_cast<std::size_t>(in.device)];

    // the second row: where this instance sends, its program, its pages - flowing on to more
    // rows where the screen is narrow (a box that does not fit starts the next one)
    y += ctlH + gap;
    x = pos.x + pad;
    const auto fit = [&](float w) {
        if (x > pos.x + pad && x + w > pos.x + size.x - pad) {
            y += ctlH + gap;
            x = pos.x + pad;
        }
    };
    ImGui::PushID(current);
    {
        int to = in.destination;
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (midiOutChoice("dest", "MIDI OUT", to, ImVec2(Theme::px(220.0f), ctlH), "MIDI OUT ")) {
            setHeld(in, {}, 0);
            in.destination = to;
            dirty = true;
        }
        x += Theme::px(220.0f) + gap;
        int ch = in.channel - 1;
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::choice("chan", "CHANNEL", ch, 16, [](int i) { return "CH " + std::to_string(i + 1); }, ImVec2(Theme::px(130.0f), ctlH)))
            in.channel = ch + 1, dirty = true;
        x += Theme::px(130.0f) + gap;
        if (in.program && dev.banks > 1) {   // the bank: the program again with it, and its values asked for
            int bank = std::clamp(in.bank, 0, dev.banks - 1);
            fit(Theme::px(150.0f));
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (widgets::choice("bank", "BANK", bank, dev.banks, [](int i) { return "BANK " + std::to_string(i + 1); }, ImVec2(Theme::px(150.0f), ctlH))) {
                in.bank = bank;
                touched();
                if (in.destination != MidiHub::off) {
                    hub.send(in.destination, {static_cast<unsigned char>(0xB0 | ((in.channel - 1) & 15)), static_cast<unsigned char>(dev.bankCc), static_cast<unsigned char>(bank)});
                    hub.send(in.destination, ctrlr::Device::programChange(in.program->intValue(), in.channel));
                }
                if (dev.onProgramIn >= 0 && !in.input.empty()) runHook(current, dev.onProgramIn, in.program->intValue());
            }
            x += Theme::px(150.0f) + gap;
        }
        if (in.program) {   // a parameter: App sends the change
            int prog = std::clamp(in.program->intValue(), 0, dev.programs - 1);
            fit(Theme::px(150.0f));
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (widgets::choice("prog", "PROGRAM", prog, dev.programs, [](int i) { return "PROG " + std::to_string(i + 1); }, ImVec2(Theme::px(150.0f), ctlH))) {
                std::printf("ctrlr: %s PROG picked %d\n", in.name.c_str(), prog + 1);
                in.receivedProgram = -1;   // picked here: goes to the device whatever it last reported
                in.program->set(static_cast<float>(prog));
            }
            x += Theme::px(150.0f) + gap;
        }
        if (!dev.noteMaps.empty()) {
            int map = std::clamp(in.noteMap, 0, static_cast<int>(dev.noteMaps.size()) - 1);
            fit(Theme::px(140.0f));
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (widgets::choice("notemap", "NOTE MAP", map, static_cast<int>(dev.noteMaps.size()), [&dev](int i) { return dev.noteMaps[static_cast<std::size_t>(i)]; },
                                ImVec2(Theme::px(140.0f), ctlH)))
                in.noteMap = map, dirty = true;
            x += Theme::px(140.0f) + gap;
        }
        fit(Theme::px(130.0f));
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::button("clock", "MIDI CLOCK", ImVec2(Theme::px(130.0f), ctlH), in.clock)) {
            in.clock = !in.clock;
            touched();
            const ctrlr::Device& d = dev;   // the panel may want to know (a sync key's var)
            if (d.vars.count("sync")) setVar(current, "sync", in.clock ? 1 : 0);
        }
        x += Theme::px(130.0f) + gap;
        fit(Theme::px(120.0f));
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (widgets::button("sendall", "SEND ALL", ImVec2(Theme::px(120.0f), ctlH))) sendAll(in);
        x += Theme::px(120.0f) + gap * 2.0f;
        // its look: the same panel in other colours
        if (dev.looks.size() > 1) {
            int look = std::clamp(in.look, 0, static_cast<int>(dev.looks.size()) - 1);
            fit(Theme::px(160.0f));
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (widgets::choice("look", "LOOK", look, static_cast<int>(dev.looks.size()), [&dev](int i) { return "LOOK " + dev.looks[static_cast<std::size_t>(i)].name; },
                                ImVec2(Theme::px(160.0f), ctlH))) {
                in.look = look;
                touched();
                startInstance(current);   // hooks that colour things by the look
            }
            x += Theme::px(160.0f) + gap;
        }
        // MIDI IN: where the device's own MIDI comes in - its knobs, its programs, its dumps
        {
            const std::vector<std::string>& ports = inputPorts();
            std::vector<std::string> items = {""};
            int pick = 0;
            for (const std::string& p : ports) {
                items.push_back(p);
                if (!in.input.empty() && samePort(p, in.input)) pick = static_cast<int>(items.size()) - 1;
            }
            if (!in.input.empty() && pick == 0) items.push_back(in.input), pick = static_cast<int>(items.size()) - 1;   // not plugged in now
            fit(Theme::px(210.0f));
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (widgets::choice("src", "MIDI IN", pick, static_cast<int>(items.size()),
                                [&items](int i) { return i == 0 ? std::string("MIDI IN OFF") : "IN " + MidiHub::displayName(items[static_cast<std::size_t>(i)]); },
                                ImVec2(Theme::px(210.0f), ctlH))) {
                in.input = items[static_cast<std::size_t>(pick)];
                for (auto& n : in.nrpn) n[0] = n[1] = -1;
                touched();
            }
            x += Theme::px(210.0f) + gap * 2.0f;
        }
        // presets: the file's, then the user's; SAVE adds one, DEL takes a user's away
        {
            const int count = static_cast<int>(dev.presets.size());
            int pick = std::clamp(in.preset, 0, std::max(0, count - 1));
            const float pw = Theme::px(250.0f), bw = Theme::px(80.0f);
            fit(pw + 3.0f * bw + 3.0f * gap);   // the picker and its three keys together
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (count == 0) {
                widgets::button("nopreset", "NO PRESETS", ImVec2(pw, ctlH), false, true);
            } else if (widgets::choice("preset", "PRESET", pick, count, [&dev](int i) {
                           const ctrlr::Preset& p = dev.presets[static_cast<std::size_t>(i)];
                           return (p.user ? "* " : "") + p.name;
                       }, ImVec2(pw, ctlH))) {
                in.preset = pick;
                touched();
            }
            x += pw + gap;
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (widgets::button("loadpreset", "LOAD", ImVec2(bw, ctlH), false, count == 0) && count > 0) loadPreset(current, pick);
            x += bw + gap;
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (widgets::button("savepreset", "SAVE", ImVec2(bw, ctlH))) in.preset = savePreset(current), touched();
            x += bw + gap;
            const bool user = count > 0 && dev.presets[static_cast<std::size_t>(pick)].user;
            ImGui::SetCursorScreenPos(ImVec2(x, y));
            if (widgets::button("delpreset", "DEL", ImVec2(bw, ctlH), false, !user) && user) {
                ctrlr::Device& d = *devices[static_cast<std::size_t>(in.device)];
                d.presets.erase(d.presets.begin() + pick);
                if (!ctrlr::savePresets(d, presetsPath(d))) lastError = "could not save " + presetsPath(d);
                in.preset = std::max(0, pick - 1);
                touched();
            }
            x += bw + gap * 2.0f;
        }
        // one page shown: the one named PANEL, else the first; the others stay in the device file
        in.page = 0;
        for (std::size_t i = 0; i < dev.pages.size(); ++i) {
            std::string n = dev.pages[i].name;
            for (char& c : n) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (n == "PANEL") { in.page = static_cast<int>(i); break; }
        }
        if (!lastError.empty())
            widgets::textLeft(ImVec2(x + gap, y), ImVec2(pos.x + size.x - pad, y + ctlH), lastError.c_str(), Theme::px(14.0f), IM_COL32(230, 80, 60, 255));
    }

    // the page: its panels side by side by their widths, every box as tall as the shortest allows
    const ImVec2 area(pos.x + pad, y + ctlH + gap * 2.5f);   // room for the panels' titles
    ImVec2 areaSize(size.x - 2.0f * pad, pos.y + size.y - pad - area.y);
    const ctrlr::Page& page = dev.pages[static_cast<std::size_t>(in.page)];
    if (page.absolute) {   // a front panel: the whole area, its own keyboard if it has one
        drawFront(current, page, ImVec2(pos.x + pad, y + ctlH + gap), ImVec2(size.x - 2.0f * pad, pos.y + size.y - pad - (y + ctlH + gap)));
        ImGui::PopID();
        return;
    }
    const float keysH = dev.keyboard ? std::min(Theme::px(170.0f), areaSize.y * 0.28f) : 0.0f;
    if (dev.keyboard) areaSize.y -= keysH + gap;
    float total = 0.0f;
    for (const ctrlr::Panel& p : page.panels) total += std::max(0.05f, p.width);
    const float usable = areaSize.x - gap * static_cast<float>(page.panels.size() - 1);
    std::vector<std::pair<ImVec2, ImVec2>> rects;
    float px = area.x;
    for (const ctrlr::Panel& p : page.panels) {
        const float w = usable * std::max(0.05f, p.width) / total;
        rects.push_back({ImVec2(px, area.y), ImVec2(w, areaSize.y)});
        px += w + gap;
    }
    float boxHeight = 1e9f;
    for (std::size_t i = 0; i < page.panels.size(); ++i)
        boxHeight = std::min(boxHeight, drawPanel(in, page.panels[i], static_cast<int>(i), rects[i].first, rects[i].second, 0.0f));
    for (std::size_t i = 0; i < page.panels.size(); ++i) drawPanel(in, page.panels[i], static_cast<int>(i), rects[i].first, rects[i].second, boxHeight);
    if (dev.keyboard) {
        const std::optional<ImVec4> a = page.panels.empty() ? std::nullopt : colour(page.panels.front().accent);
        drawKeyboard(in, ImVec2(area.x, area.y + areaSize.y + gap), ImVec2(areaSize.x, keysH),
                     a ? ImGui::ColorConvertFloat4ToU32(*a) : Theme::accent(1.0f));
    }
    ImGui::PopID();
}

const std::vector<short>& CtrlrView::table(const std::string& path)
{
    auto it = tables.find(path);
    if (it == tables.end()) {
        std::vector<short> samples;
        std::ifstream f(path, std::ios::binary);
        unsigned char b[2];
        while (f.read(reinterpret_cast<char*>(b), 2)) samples.push_back(static_cast<short>(static_cast<unsigned short>(b[0] | (b[1] << 8))));
        it = tables.emplace(path, std::move(samples)).first;
    }
    return it->second;
}

void CtrlrView::setHeld(Instance& in, const std::bitset<128>& want, int velocity)
{
    if (want == in.held) return;
    for (int n = 0; n < 128; ++n)
        if (in.held.test(static_cast<std::size_t>(n)) && !want.test(static_cast<std::size_t>(n))) hub.noteOff(in.destination, in.channel, n);
    for (int n = 0; n < 128; ++n)
        if (want.test(static_cast<std::size_t>(n)) && !in.held.test(static_cast<std::size_t>(n))) hub.noteOn(in.destination, in.channel, n, velocity);
    in.held = want;
}

void CtrlrView::drawKeyboard(Instance& in, ImVec2 k0, ImVec2 size, ImU32 accent)
{
    (void)accent;
    // C0 up, two octaves and a C shown from the instance's octave (< > move it, and the session
    // keeps it); the pointer's key and one under every other finger: a chord (a poly chain plays it)
    in.keys.whites = 15;
    in.keys.octave = in.octave;
    in.keys.chord = true;
    KeyArp& arp = *in.arp;
    arp.hubDestination = in.destination;
    arp.hubChannel = std::clamp(in.channel, 1, 16) - 1;
    const widgets::KeyboardResult r = widgets::arpKeyboard("keys", k0, size, in.keys, liveLit(in), arp);
    if (in.keys.octave != in.octave) in.octave = in.keys.octave, dirty = true;
    setHeld(in, arp.takes() ? std::bitset<128>() : r.held, 110);   // with ARP or LATCH on, the arp plays them
}

float CtrlrView::drawPanel(Instance& in, const ctrlr::Panel& panel, int panelIndex, ImVec2 pos, ImVec2 size, float boxHeight)
{
    const ctrlr::Device& dev = *devices[static_cast<std::size_t>(in.device)];
    ImDrawList* d = ImGui::GetWindowDrawList();
    const bool drawing = boxHeight > 0.0f;
    // the panel in its own look, when it names one: its background, and its ink for everything on it;
    // the instance's look over that
    const ctrlr::Look* lk = dev.looks.empty() ? nullptr : &dev.looks[static_cast<std::size_t>(std::clamp(in.look, 0, static_cast<int>(dev.looks.size()) - 1))];
    const auto pick = [&](const std::string& own, const std::string ctrlr::Look::*field) { return lk && !(lk->*field).empty() ? lk->*field : own; };
    const std::optional<ImVec4> ink = colour(pick(panel.ink, &ctrlr::Look::ink)), background = colour(pick(panel.background, &ctrlr::Look::panelBackground)),
                                accentColour = colour(pick(panel.accent, &ctrlr::Look::accent));
    std::optional<Theme::PaletteScope> look;
    if (ink && background) look.emplace(*ink, *background);
    const ImU32 accent = accentColour ? ImGui::ColorConvertFloat4ToU32(*accentColour) : Theme::accent(1.0f);
    std::optional<Theme::AccentScope> tint;
    if (accentColour) tint.emplace(accent);
    if (drawing && background)   // the panel's colour reaches over its title, so the title sits on it
        d->AddRectFilled(ImVec2(pos.x, pos.y - Theme::px(12.0f)), ImVec2(pos.x + size.x, pos.y + size.y), ImGui::ColorConvertFloat4ToU32(*background), Theme::px(8.0f));
    const float pad = Theme::px(10.0f), titleH = Theme::px(16.0f);
    const ImVec4 inner = drawing ? widgets::groupBox(pos, size, panel.title.c_str()) : ImVec4(pos.x + pad, pos.y + titleH, pos.x + size.x - pad, pos.y + size.y - pad);
    if (drawing)   // the look's colour, a stripe along the panel's foot
        d->AddRectFilled(ImVec2(pos.x + Theme::px(8.0f), pos.y + size.y - Theme::px(5.0f)), ImVec2(pos.x + size.x - Theme::px(8.0f), pos.y + size.y - Theme::px(2.0f)), accent, 1.5f);
    const auto& groups = panel.groups;
    const int count = static_cast<int>(groups.size());
    const float gap = Theme::px(6.0f), boxPad = Theme::px(8.0f), header = Theme::px(24.0f);
    const float width = inner.z - inner.x, height = inner.w - inner.y;
    const auto knobs = [&](int i) { return std::max(1, static_cast<int>(groups[static_cast<std::size_t>(i)].controls.size())); };
    // the largest knob at which every box fits, flowed left to right
    const auto rowsFor = [&](float cell) {
        int rows = 1;
        float cx = 0.0f;
        for (int i = 0; i < count; ++i) {
            const float bw = std::min(width, knobs(i) * cell + 2.0f * boxPad);
            if (cx > 0.0f && cx + bw > width) ++rows, cx = 0.0f;
            cx += bw + gap;
        }
        return rows;
    };
    float kw = Theme::px(150.0f);
    while (kw > Theme::px(40.0f) && rowsFor(kw) * (kw * 1.2f + header + boxPad + gap) > height) kw -= Theme::px(2.0f);
    const int rows = rowsFor(kw);
    const float natural = (height - gap * (rows - 1)) / rows - header - boxPad;   // the rows fill the panel
    if (!drawing) return natural;
    const float kh = boxHeight;
    const float rowGap = rows > 1 ? std::max(gap, (height - rows * (kh + header + boxPad)) / (rows - 1)) : gap;
    // the rows; each stretched to the full width, the room left shared out by knob counts
    std::vector<int> rowOf(static_cast<std::size_t>(count));
    {
        int row = 0;
        float fx = 0.0f;
        for (int i = 0; i < count; ++i) {
            const float bw = std::min(width, knobs(i) * kw + 2.0f * boxPad);
            if (fx > 0.0f && fx + bw > width) ++row, fx = 0.0f;
            rowOf[static_cast<std::size_t>(i)] = row;
            fx += bw + gap;
        }
    }
    std::vector<float> widthOf(static_cast<std::size_t>(count));
    for (int r = 0; r < rows; ++r) {
        int total = 0, boxes = 0;
        float used = 0.0f;
        for (int i = 0; i < count; ++i)
            if (rowOf[static_cast<std::size_t>(i)] == r) total += knobs(i), ++boxes, used += std::min(width, knobs(i) * kw + 2.0f * boxPad);
        const float spare = std::max(0.0f, width - used - gap * (boxes - 1));
        for (int i = 0; i < count; ++i)
            if (rowOf[static_cast<std::size_t>(i)] == r)
                widthOf[static_cast<std::size_t>(i)] = std::min(width, knobs(i) * kw + 2.0f * boxPad) + spare * knobs(i) / std::max(1, total);
    }
    float cx = inner.x, cy = inner.y;
    ImGui::PushID(panelIndex);
    for (int i = 0; i < count; ++i) {
        const ctrlr::Group& g = groups[static_cast<std::size_t>(i)];
        const float bw = widthOf[static_cast<std::size_t>(i)];
        if (i > 0 && rowOf[static_cast<std::size_t>(i)] != rowOf[static_cast<std::size_t>(i - 1)]) cx = inner.x, cy += kh + header + boxPad + rowGap;
        const ImVec4 box = widgets::groupBox(ImVec2(cx, cy), ImVec2(bw, kh + header + boxPad), g.title.c_str());
        ImGui::PushID(i);
        if (!g.notes.empty()) {   // the title strip plays the group's note, from the note map chosen
            const int note = g.notes[static_cast<std::size_t>(std::clamp(in.noteMap, 0, static_cast<int>(g.notes.size()) - 1))];
            ImGui::SetCursorScreenPos(ImVec2(cx, cy));
            ImGui::InvisibleButton("play", ImVec2(bw, header));
            if (ImGui::IsItemClicked() && note >= 0) hub.note(in.destination, in.channel, note, 110, 0.0, 0.2);
            if (ImGui::IsItemActive()) d->AddRectFilled(ImVec2(cx, cy), ImVec2(cx + bw, cy + header), Theme::accent(0.35f), Theme::px(4.0f));
            d->AddTriangleFilled(ImVec2(cx + bw - Theme::px(18.0f), cy + Theme::px(6.0f)), ImVec2(cx + bw - Theme::px(18.0f), cy + Theme::px(18.0f)),
                                 ImVec2(cx + bw - Theme::px(8.0f), cy + Theme::px(12.0f)), note >= 0 ? accent : Theme::ink(Theme::idleAlpha * 3.0f));
        }
        // the controls fanned across the box, each centred in its share of it
        const int n = static_cast<int>(g.controls.size());
        const float cell = (box.z - box.x) / static_cast<float>(std::max(1, n));
        const float w = std::min(kw, cell);
        float kx = box.x + (cell - w) * 0.5f;
        for (int k = 0; k < n; ++k) {
            const ctrlr::Control& c = g.controls[static_cast<std::size_t>(k)];
            const ctrlr::Param& p = dev.params[static_cast<std::size_t>(c.index)];
            Parameter& q = *in.params[static_cast<std::size_t>(c.index)];
            const int value = q.intValue();
            const std::string text = textOf(static_cast<int>(&in - instances.data()), c.index, value);
            ImGui::PushID(k);
            int changed = value;
            if (c.widget == "switch") {   // a button stepping through the values, its name on it
                const float sh = std::min(kh, Theme::px(44.0f));
                widgets::textCentered(ImVec2(kx, box.y), ImVec2(kx + w, box.y + Theme::px(18.0f)), c.label.c_str(), Theme::px(13.0f), Theme::ink(0.7f));
                ImGui::SetCursorScreenPos(ImVec2(kx + Theme::px(4.0f), box.y + Theme::px(22.0f)));
                if (widgets::button("sw", text.c_str(), ImVec2(w - Theme::px(8.0f), sh), value != p.min)) changed = value >= p.max ? p.min : value + 1;
            } else {
                float t = p.max > p.min ? static_cast<float>(value - p.min) / static_cast<float>(p.max - p.min) : 0.0f;
                ImGui::SetCursorScreenPos(ImVec2(kx, box.y));
                if (widgets::knob("k", ImVec2(w, kh), &t, c.label.c_str(), text.c_str(), styleOf(c.style)))
                    changed = p.min + static_cast<int>(t * static_cast<float>(p.max - p.min) + 0.5f);
            }
            if (changed != value) q.set(static_cast<float>(std::clamp(changed, p.min, p.max)));   // App sends it
            ImGui::PopID();
            kx += cell;
        }
        ImGui::PopID();
        cx += bw + gap;
    }
    ImGui::PopID();
    return natural;
}

// ---------------------------------------------------------------- hooks

/// @brief A hook's reach into one instance: what ui.*, param.* and midi.* do.
class CtrlrHost : public ctrlr::HookHost {
public:
    CtrlrHost(CtrlrView& view, int index) : view(view), index(index) {}
    CtrlrView::Instance& in() { return view.instances[static_cast<std::size_t>(index)]; }
    const ctrlr::Device& dev() { return *view.devices[static_cast<std::size_t>(in().device)]; }

    int var(const std::string& name) override
    {
        const auto it = in().vars.find(name);
        return it == in().vars.end() ? 0 : it->second;
    }
    void setVar(const std::string& name, int value) override { view.setVar(index, name, value); }
    int param(const std::string& id) override
    {
        if (id == "program") return in().program ? in().program->intValue() : -1;
        const int p = dev().find(id);
        return p < 0 ? -1 : in().params[static_cast<std::size_t>(p)]->intValue();
    }
    void setParam(const std::string& id, int value) override
    {
        if (id == "program" && in().program) in().receivedProgram = -1, in().program->set(static_cast<float>(value));
        else if (const int p = dev().find(id); p >= 0) in().params[static_cast<std::size_t>(p)]->set(static_cast<float>(value));
    }
    void updateParam(const std::string& id, int value) override
    {
        if (id == "program" && in().program) {
            if (in().program->intValue() != value) in().receivedProgram = value, in().program->set(static_cast<float>(value));
        } else if (const int p = dev().find(id); p >= 0) {
            view.received(index, p, value);
        }
    }
    void show(const std::string& element, bool shown) override { in().overrides[element].shown = shown ? 1 : 0; }
    void label(const std::string& element, const std::string& text) override
    {
        auto& o = in().overrides[element];
        o.label = text;
        o.hasLabel = true;
    }
    void bind(const std::string& element, const std::string& param) override
    {
        auto& o = in().overrides[element];
        o.param = param;
        o.hasParam = true;
    }
    void colour(const std::string& element, const std::string& colour) override { in().overrides[element].colour = colour; }
    void display(int line, const std::string& text) override
    {
        if (line >= 1 && line <= 2) in().display[static_cast<std::size_t>(line - 1)] = text;
    }
    void page(const std::string& name) override
    {
        const auto& pages = dev().pages;
        for (std::size_t p = 0; p < pages.size(); ++p)
            if (pages[p].name == name) in().page = static_cast<int>(p);
    }
    void send(const std::vector<unsigned char>& bytes) override { view.hub.send(in().destination, bytes); }
    int channel() override { return in().channel; }
    void setChannel(int channel) override
    {
        if (in().channel != channel) in().channel = channel, view.touched();
    }
    void clock(bool on) override
    {
        if (in().clock != on) in().clock = on, view.touched();
    }
    long long ticks() override { return in().clock && in().destination != MidiHub::off ? view.hub.clockTicks() : -1; }
    std::string instance() override { return in().key; }
    void dim(const std::string& element, bool dimmed) override { in().overrides[element].dimmed = dimmed ? 1 : 0; }
    std::string look() override
    {
        const auto& looks = dev().looks;
        return looks.empty() ? std::string() : looks[static_cast<std::size_t>(std::clamp(in().look, 0, static_cast<int>(looks.size()) - 1))].name;
    }

private:
    CtrlrView& view;
    int index;
};

void CtrlrView::frame()
{
    pollInputs();
    // a second after the last change, the page shown or not (a device's own changes come in either way)
    if (dirty && ImGui::GetTime() - changedAt > 1.0) saveState();
    // the clock goes to every MIDI OUT an instance taking it sends to, and nowhere else
    bool wanted[MidiHub::allDestinations] = {};
    for (const Instance& in : instances)
        if (in.clock && in.destination > MidiHub::off && in.destination < MidiHub::allDestinations) wanted[in.destination] = true;
    for (int d = MidiHub::off + 1; d < MidiHub::allDestinations; ++d)
        if (d != MidiHub::chip) hub.setClock(d, wanted[d]);
    // onTick: on each frame the clock moved, and once when it stops
    const long long now = hub.clockTicks();
    for (int i = 0; i < static_cast<int>(instances.size()); ++i) {
        Instance& in = instances[static_cast<std::size_t>(i)];
        const ctrlr::Device& d = *devices[static_cast<std::size_t>(in.device)];
        if (d.onTick < 0) continue;
        const long long t = in.clock && in.destination != MidiHub::off ? now : -1;
        if (t == in.lastTick) continue;
        in.lastTick = t;
        runHook(i, d.onTick, static_cast<int>(std::min<long long>(t, 0x7fffffff)));
    }
}

void CtrlrView::runHook(int index, int ref, int value)
{
    if (ref < 0) return;
    CtrlrHost host(*this, index);
    std::string error;
    devices[static_cast<std::size_t>(instances[static_cast<std::size_t>(index)].device)]->run(ref, host, value, &error);
    if (!error.empty()) lastError = error, std::fprintf(stderr, "ctrlr6: %s\n", error.c_str());
}

bool CtrlrView::lit(int index, int ref)
{
    CtrlrHost host(*this, index);
    std::string error;
    const bool on = devices[static_cast<std::size_t>(instances[static_cast<std::size_t>(index)].device)]->run(ref, host, 0, &error);
    if (!error.empty()) lastError = error;
    return on;
}

void CtrlrView::setVar(int index, const std::string& name, int value)
{
    Instance& in = instances[static_cast<std::size_t>(index)];
    auto it = in.vars.find(name);
    if (it == in.vars.end() || it->second == value) return;
    it->second = value;
    touched();
    const ctrlr::Device& d = *devices[static_cast<std::size_t>(in.device)];
    if (const auto h = d.onVar.find(name); h != d.onVar.end()) runHook(index, h->second, value);
}

void CtrlrView::startInstance(int index)
{
    // what the hooks derive (bindings, labels, what is shown) is not kept: onLoad makes it
    // again from the vars and values the instance came back with
    Instance& in = instances[static_cast<std::size_t>(index)];
    const ctrlr::Device& d = *devices[static_cast<std::size_t>(in.device)];
    in.overrides.clear();
    runHook(index, d.onLoad, 0);
}

std::string CtrlrView::textOf(int index, int param, int value)
{
    const ctrlr::Device& d = *devices[static_cast<std::size_t>(instances[static_cast<std::size_t>(index)].device)];
    if (d.params[static_cast<std::size_t>(param)].displayRef < 0) return d.params[static_cast<std::size_t>(param)].text(value);
    CtrlrHost host(*this, index);
    std::string error;
    std::string text = d.text(param, value, &host, &error);
    if (!error.empty()) lastError = error;
    return text;
}

void CtrlrView::loadPreset(int index, int preset)
{
    Instance& in = instances[static_cast<std::size_t>(index)];
    const ctrlr::Device& d = *devices[static_cast<std::size_t>(in.device)];
    if (preset < 0 || preset >= static_cast<int>(d.presets.size())) return;
    const ctrlr::Preset& p = d.presets[static_cast<std::size_t>(preset)];
    for (std::size_t i = 0; i < d.params.size(); ++i) {   // every parameter: a preset is a whole sound
        const auto it = p.values.find(d.params[i].id);
        if (it != p.values.end()) in.params[i]->set(static_cast<float>(it->second));
        else if (p.whole) in.params[i]->set(static_cast<float>(d.params[i].def));
    }
    if (p.program >= 0 && in.program) in.receivedProgram = -1, in.program->set(static_cast<float>(p.program));
    in.display[0] = p.name;   // as the synth's own display names what it plays
    in.display[1] = "PRESET";
    touched();
}

int CtrlrView::savePreset(int index)
{
    Instance& in = instances[static_cast<std::size_t>(index)];
    ctrlr::Device& d = *devices[static_cast<std::size_t>(in.device)];
    ctrlr::Preset p;
    int user = 1;
    for (const ctrlr::Preset& o : d.presets) user += o.user ? 1 : 0;
    char stamp[32];
    const std::time_t now = std::time(nullptr);
    std::strftime(stamp, sizeof stamp, "%d %b %H:%M", std::localtime(&now));
    p.name = "USER " + std::to_string(user) + "  " + upper(stamp);
    p.user = true;
    for (std::size_t i = 0; i < d.params.size(); ++i) p.values[d.params[i].id] = in.params[i]->intValue();
    if (in.program) p.program = in.program->intValue();
    d.presets.push_back(std::move(p));
    if (statePath.empty() || !ctrlr::savePresets(d, presetsPath(d))) lastError = "could not save " + presetsPath(d);
    else in.display[1] = "SAVED " + d.presets.back().name;
    return static_cast<int>(d.presets.size()) - 1;
}

std::string CtrlrView::presetsPath(const ctrlr::Device& d) const
{
    const std::filesystem::path state(statePath);
    return (state.parent_path() / "ctrlr6-presets" / (d.id + ".json")).string();
}

void CtrlrView::sendAllTo(int destination)
{
    for (Instance& in : instances)
        if (in.destination == destination && destination != MidiHub::off) sendAll(in);
}

bool CtrlrView::importValues(const std::string& deviceId, int channel, const std::function<int(const ctrlr::Param&)>& value)
{
    const std::string prefix = instanceFor(deviceId, channel);
    if (prefix.empty()) return false;
    for (Instance& in : instances)
        if ("ctrlr." + in.key + "." == prefix) {
            const ctrlr::Device& d = *devices[static_cast<std::size_t>(in.device)];
            for (std::size_t i = 0; i < d.params.size(); ++i)
                if (const int v = value(d.params[i]); v >= 0) in.params[i]->set(static_cast<float>(v));
            touched();
        }
    return true;
}

bool CtrlrView::wantsClock(int destination) const
{
    return std::any_of(instances.begin(), instances.end(), [&](const Instance& in) { return in.clock && in.destination == destination; });
}

std::string CtrlrView::instanceFor(const std::string& deviceId, int channel)
{
    int device = -1;
    for (int d = 0; d < static_cast<int>(devices.size()); ++d)
        if (devices[static_cast<std::size_t>(d)]->id == deviceId) device = d;
    if (device < 0) return "";
    for (const Instance& in : instances)
        if (in.device == device && in.channel == channel) return "ctrlr." + in.key + ".";
    if (!canAdd(device)) return "";   // the device has all the instances it may
    const int shown = current;
    Instance& in = addInstance(device);
    in.channel = channel;
    startInstance(static_cast<int>(instances.size()) - 1);
    current = shown >= 0 ? shown : current;
    return "ctrlr." + in.key + ".";
}

// ---------------------------------------------------------------- the front-panel page

namespace {

/// @brief A panel key, oval and grey, with its LED to the right. @return whether it was tapped.
bool panelKey(const char* id, ImVec2 c, float s, bool lit, bool blueLed)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 half(15.0f * s, 8.0f * s);
    ImGui::SetCursorScreenPos(ImVec2(c.x - half.x - 4.0f * s, c.y - half.y - 4.0f * s));
    ImGui::InvisibleButton(id, ImVec2(2.0f * half.x + 26.0f * s, 2.0f * half.y + 8.0f * s));
    const bool tapped = ImGui::IsItemDeactivated() && ImGui::IsItemHovered() && widgets::isTap();
    const bool held = ImGui::IsItemActive();
    const float sink = held ? 1.0f * s : 0.0f;
    const ImVec2 k0(c.x - half.x, c.y - half.y + sink), k1(c.x + half.x, c.y + half.y + sink);
    d->AddRectFilled(ImVec2(k0.x, k0.y + 2.0f * s), ImVec2(k1.x, k1.y + 2.0f * s), IM_COL32(10, 10, 40, 140), half.y);
    const int v0 = d->VtxBuffer.Size;
    d->AddRectFilled(k0, k1, IM_COL32_WHITE, half.y);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(d, v0, d->VtxBuffer.Size, k0, ImVec2(k0.x, k1.y),
                                                  held ? IM_COL32(170, 172, 180, 255) : IM_COL32(222, 224, 230, 255), IM_COL32(128, 130, 140, 255));
    d->AddRect(k0, k1, IM_COL32(30, 30, 50, 200), half.y, 1.0f);
    const ImVec2 led(k1.x + 10.0f * s, c.y);
    const float r = 4.2f * s;
    if (lit) {
        d->AddCircleFilled(led, r * 2.2f, blueLed ? IM_COL32(90, 150, 255, 90) : IM_COL32(255, 60, 40, 90), 0);
        d->AddCircleFilled(led, r, blueLed ? IM_COL32(150, 200, 255, 255) : IM_COL32(255, 70, 50, 255), 0);
    } else {
        d->AddCircleFilled(led, r, IM_COL32(60, 54, 90, 255), 0);
    }
    return tapped;
}

ImU32 u32(const std::optional<ImVec4>& c, ImU32 fallback) { return c ? ImGui::ColorConvertFloat4ToU32(*c) : fallback; }

}  // namespace

void CtrlrView::drawFront(int index, const ctrlr::Page& page, ImVec2 pos, ImVec2 size)
{
    Instance& in = instances[static_cast<std::size_t>(index)];
    const ctrlr::Device& dev = *devices[static_cast<std::size_t>(in.device)];
    ImDrawList* d = ImGui::GetWindowDrawList();
    // laid out on the page's design, scaled to fit and centred across
    const float s = std::min(size.x / page.designW, size.y / page.designH);
    const ImVec2 origin(pos.x + (size.x - page.designW * s) * 0.5f, pos.y);
    const auto at = [&](float x, float y) { return ImVec2(origin.x + x * s, origin.y + y * s); };
    const ctrlr::Look* lk = dev.looks.empty() ? nullptr : &dev.looks[static_cast<std::size_t>(std::clamp(in.look, 0, static_cast<int>(dev.looks.size()) - 1))];
    const auto themed = [&](const char* key, ImU32 fallback) {   // the look's colour, else the page's
        if (lk)
            if (const auto it = lk->theme.find(key); it != lk->theme.end()) return u32(colour(it->second), fallback);
        const auto it = page.theme.find(key);
        return it == page.theme.end() ? fallback : u32(colour(it->second), fallback);
    };
    const auto hasTheme = [&](const char* key) { return (lk && lk->theme.count(key)) || page.theme.count(key); };
    const ImU32 box = themed("box", IM_COL32(52, 60, 172, 255)), edge = themed("edge", IM_COL32(126, 138, 236, 255));
    const ImU32 print = themed("print", IM_COL32(242, 244, 255, 255)), dim = themed("dim", IM_COL32(150, 158, 220, 255));
    const ImU32 accent = themed("accent", IM_COL32(255, 200, 90, 255)), lcdBack = themed("lcd", IM_COL32(20, 80, 200, 255));
    const ImU32 lcdInk = themed("lcdInk", IM_COL32(190, 245, 255, 255));
    const std::optional<ImVec4> back = colour(lk && !lk->background.empty() ? lk->background : page.background);
    if (back) d->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), ImGui::ColorConvertFloat4ToU32(*back), Theme::px(8.0f));
    if (back && lk && lk->texture == "speckle") {   // flecks: the same scatter every frame, about one per 30 x 30 px
        std::uint32_t seed = 0x9E3779B9u;
        const auto next = [&seed] { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.0f; };
        const int flecks = static_cast<int>(size.x * size.y / (Theme::px(30.0f) * Theme::px(30.0f)));
        const float fd = std::max(1.0f, Theme::px(1.2f));
        for (int i = 0; i < flecks; ++i) {
            const ImVec2 p(pos.x + next() * size.x, pos.y + next() * size.y);
            const int shade = 70 + static_cast<int>(next() * 70.0f);
            d->AddRectFilled(p, ImVec2(p.x + fd, p.y + fd), IM_COL32(shade, shade - 4, shade - 8, 255));
        }
    }
    std::optional<Theme::PaletteScope> look;
    if (back) look.emplace(ImGui::ColorConvertU32ToFloat4(print), *back);
    const auto colourOf = [&](const std::string& name, ImU32 fallback) {
        if (name == "print") return print;
        if (name == "dim") return dim;
        if (name == "accent") return accent;
        return u32(colour(name), fallback);
    };
    // a parameter id with the vars it names filled in: "osc_{osc}_level" -> "osc_2_level"
    const auto resolve = [&](const std::string& t) {
        std::string out;
        for (std::size_t i = 0; i < t.size(); ++i) {
            if (t[i] == '{') {
                const std::size_t end = t.find('}', i);
                out += std::to_string(in.vars[t.substr(i + 1, end - i - 1)]);
                i = end;
            } else {
                out += t[i];
            }
        }
        return out;
    };
    for (std::size_t e = 0; e < page.elements.size(); ++e) {
        const ctrlr::Element& el = page.elements[e];
        const Override* o = nullptr;
        if (!el.id.empty())
            if (const auto it = in.overrides.find(el.id); it != in.overrides.end()) o = &it->second;
        bool shown = el.whenVar.empty() || std::find(el.whenIn.begin(), el.whenIn.end(), in.vars[el.whenVar]) != el.whenIn.end();
        if (o && o->shown >= 0) shown = o->shown == 1;
        if (!shown) continue;
        const std::string label = o && o->hasLabel ? o->label : el.label;
        const ImU32 tint = o && !o->colour.empty() ? colourOf(o->colour, print) : 0;
        const ImVec2 p0 = at(el.x, el.y), p1 = at(el.x + el.w, el.y + el.h);
        ImGui::PushID(static_cast<int>(e));
        const bool dimmed = o && o->dimmed == 1;
        if (dimmed) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.35f);
        if (el.type == "section") {
            d->AddRectFilled(p0, p1, tint ? tint : box, 8.0f * s);
            d->AddRect(p0, p1, edge, 8.0f * s, 1.5f * s);
            const std::string title = o && o->hasLabel ? o->label : el.text.empty() ? el.label : el.text;
            if (!title.empty()) widgets::textLeft(ImVec2(p0.x + 10.0f * s, p0.y + 4.0f * s), ImVec2(p1.x, p0.y + 22.0f * s), title.c_str(), 13.0f * s, print);
        } else if (el.type == "text") {
            const std::string text = o && o->hasLabel ? o->label : el.text;
            const ImU32 c = tint ? tint : colourOf(el.colour.empty() ? "print" : el.colour, print);
            if (el.align == "center") widgets::textCentered(p0, p1, text.c_str(), el.size * s, c);
            else widgets::textLeft(p0, p1, text.c_str(), el.size * s, c);
        } else if (el.type == "knob") {
            if (tint) {   // coloured by a hook: a lit pad behind it
                ImVec4 c = ImGui::ColorConvertU32ToFloat4(tint);
                c.w = 0.55f;
                d->AddRectFilled(ImVec2(p0.x + 3.0f * s, p0.y + 2.0f * s), ImVec2(p1.x - 3.0f * s, p1.y - 2.0f * s), ImGui::ColorConvertFloat4ToU32(c), 6.0f * s);
            }
            if (!el.var.empty() && el.param.empty() && !(o && o->hasParam)) {   // a knob of the panel's own state
                const int v = in.vars[el.var];
                float t = el.max > el.min ? static_cast<float>(v - el.min) / static_cast<float>(el.max - el.min) : 0.0f;
                const int i = v - el.min;
                const std::string text = i >= 0 && i < static_cast<int>(el.items.size()) ? el.items[static_cast<std::size_t>(i)] : std::to_string(v);
                ImGui::SetCursorScreenPos(p0);
                if (widgets::knob("k", ImVec2(p1.x - p0.x, p1.y - p0.y), &t, label.c_str(), text.c_str(), styleOf(el.style.empty() ? "evolver" : el.style), true))
                    setVar(index, el.var, el.min + static_cast<int>(std::lround(t * static_cast<float>(el.max - el.min))));
            } else {
                const int p = dev.find(o && o->hasParam ? o->param : resolve(el.param));
                if (p >= 0) {
                    Parameter& q = *in.params[static_cast<std::size_t>(p)];
                    const ctrlr::Param& info = dev.params[static_cast<std::size_t>(p)];
                    const int v = q.intValue();
                    float t = info.max > info.min ? static_cast<float>(v - info.min) / static_cast<float>(info.max - info.min) : 0.0f;
                    const std::string text = textOf(index, p, v);
                    // a cell much wider than tall (a sequencer step): the knob to the left, its value beside it
                    const bool wide = (p1.x - p0.x) > 1.3f * (p1.y - p0.y);
                    const float kw = wide ? (p1.y - p0.y) * 1.05f : p1.x - p0.x;
                    const float kx = wide ? p0.x + (p1.x - p0.x) * 0.5f - kw * 0.8f : p0.x;
                    if (wide)
                        widgets::textLeft(ImVec2(kx + kw + 2.0f * s, p0.y + (p1.y - p0.y) * 0.35f), ImVec2(p1.x, p1.y), text.c_str(), 12.0f * s,
                                          tint ? tint : print);
                    ImGui::SetCursorScreenPos(ImVec2(kx, p0.y));
                    ImGui::PushID(p);
                    if (widgets::knob("k", ImVec2(kw, p1.y - p0.y), &t, label.empty() ? info.name.c_str() : label.c_str(), text.c_str(),
                                      styleOf(el.style.empty() ? "evolver" : el.style), true))
                        q.set(static_cast<float>(info.min + static_cast<int>(std::lround(t * static_cast<float>(info.max - info.min)))));
                    if (ImGui::IsItemActive()) in.touchedParam = p, in.display[1].clear();
                    ImGui::PopID();
                }
            }
        } else if (el.type == "choice") {   // the value by name; a tap opens the list
            const ImVec2 box(p1.x - p0.x, p1.y - p0.y);
            if (!label.empty())   // its name over it, as the panel prints one
                widgets::textLeft(ImVec2(p0.x + 2.0f * s, p0.y - 15.0f * s), ImVec2(p1.x, p0.y - 1.0f * s), label.c_str(), 11.0f * s, tint ? tint : print);
            ImGui::SetCursorScreenPos(p0);
            if (!el.var.empty() && el.param.empty() && !(o && o->hasParam)) {
                int i = in.vars[el.var] - el.min;
                const int n = std::max(1, static_cast<int>(el.items.size()));
                if (widgets::choice("c", label.c_str(), i, n, [&el](int k) { return el.items.empty() ? std::to_string(k) : el.items[static_cast<std::size_t>(k)]; }, box))
                    setVar(index, el.var, el.min + i);
            } else if (const int p = dev.find(o && o->hasParam ? o->param : resolve(el.param)); p >= 0) {
                Parameter& q = *in.params[static_cast<std::size_t>(p)];
                const ctrlr::Param& info = dev.params[static_cast<std::size_t>(p)];
                int i = q.intValue() - info.min;
                ImGui::PushID(p);
                const std::string title = label.empty() ? info.name : info.name;
                if (widgets::choice("c", title.c_str(), i, info.max - info.min + 1, [&, p](int k) { return textOf(index, p, info.min + k); }, box)) {
                    q.set(static_cast<float>(info.min + i));
                    in.touchedParam = p, in.display[1].clear();
                }
                ImGui::PopID();
            }
        } else if (el.type == "key") {
            const ImVec2 c = p0;   // a key's "pos" is its centre
            bool on = false;
            const int p = el.param.empty() ? -1 : dev.find(resolve(el.param));
            if (el.litRef >= 0) on = lit(index, el.litRef);
            else if (!el.var.empty()) on = in.vars[el.var] == el.value;
            else if (p >= 0) on = in.params[static_cast<std::size_t>(p)]->intValue() != dev.params[static_cast<std::size_t>(p)].min;
            if (panelKey("key", c, s, on, el.led == "blue")) {
                if (el.tapRef >= 0) runHook(index, el.tapRef, el.var.empty() ? 0 : in.vars[el.var]);
                else if (!el.var.empty()) setVar(index, el.var, el.value);
                else if (p >= 0) {
                    Parameter& q = *in.params[static_cast<std::size_t>(p)];
                    const ctrlr::Param& info = dev.params[static_cast<std::size_t>(p)];
                    q.set(static_cast<float>(q.intValue() != info.min ? info.min : std::min(info.max, info.min + 1)));
                    in.touchedParam = p, in.display[1].clear();
                }
                if (el.action == "sendAll") sendAll(in);
                else if (el.action.rfind("page:", 0) == 0) CtrlrHost(*this, index).page(el.action.substr(5));
                if (el.tapRef >= 0 && !el.var.empty()) {}   // the tap script decides about the var
            }
            if (!label.empty())   // to the right of its LED
                widgets::textLeft(ImVec2(c.x + 36.0f * s, c.y - 8.0f * s), ImVec2(c.x + 36.0f * s + el.size * s * 14.0f, c.y + 8.0f * s), label.c_str(),
                                  11.0f * s, tint ? tint : print);
        } else if (el.type == "led") {
            const bool on = !el.var.empty() && in.vars[el.var] == el.value;
            d->AddCircleFilled(p0, 4.0f * s, on ? IM_COL32(255, 70, 50, 255) : IM_COL32(60, 54, 90, 255), 0);
            if (!label.empty())
                widgets::textCentered(ImVec2(p0.x - 16.0f * s, p0.y + 6.0f * s), ImVec2(p0.x + 16.0f * s, p0.y + 20.0f * s), label.c_str(), 10.0f * s, print);
        } else if (el.type == "list") {   // the printed list; a tap on a name picks it
            const int rows = el.rows > 0 ? el.rows : static_cast<int>(el.items.size());
            const int cols = std::max(1, (static_cast<int>(el.items.size()) + rows - 1) / rows);
            const float cw = (p1.x - p0.x) / static_cast<float>(cols), rh = (p1.y - p0.y) / static_cast<float>(rows);
            for (int i = 0; i < static_cast<int>(el.items.size()); ++i) {
                const ImVec2 a(p0.x + static_cast<float>(i / rows) * cw, p0.y + static_cast<float>(i % rows) * rh);
                ImGui::SetCursorScreenPos(a);
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("item", ImVec2(cw, rh)) && !el.var.empty()) setVar(index, el.var, el.min + i);
                ImGui::PopID();
                const bool picked = !el.var.empty() && in.vars[el.var] == el.min + i;
                widgets::textLeft(a, ImVec2(a.x + cw, a.y + rh), el.items[static_cast<std::size_t>(i)].c_str(), el.size * s, picked ? accent : print);
            }
        } else if (el.type == "display") {
            d->AddRectFilled(ImVec2(p0.x - 6.0f * s, p0.y - 6.0f * s), ImVec2(p1.x + 6.0f * s, p1.y + 6.0f * s), IM_COL32(16, 16, 30, 255), 4.0f * s);
            d->AddRectFilled(p0, p1, tint ? tint : lcdBack, 2.0f * s);
            std::string line1 = in.display[0], line2 = in.display[1];
            if (line1.empty()) line1 = in.name + "  " + (in.destination == MidiHub::off ? std::string("- MIDI OUT OFF -") : std::string("MIDI OUT ") + MidiHub::destinationName(in.destination));
            if (line2.empty()) {
                if (in.touchedParam >= 0) {
                    const ctrlr::Param& info = dev.params[static_cast<std::size_t>(in.touchedParam)];
                    line2 = info.name + ": " + textOf(index, in.touchedParam, in.params[static_cast<std::size_t>(in.touchedParam)]->intValue());
                } else {
                    line2 = "channel " + std::to_string(in.channel);
                }
            }
            const float lh = (p1.y - p0.y) * 0.5f;
            widgets::textLeft(ImVec2(p0.x + 10.0f * s, p0.y + 4.0f * s), ImVec2(p1.x - 6.0f * s, p0.y + lh), line1.c_str(), 17.0f * s, lcdInk);
            widgets::textLeft(ImVec2(p0.x + 10.0f * s, p0.y + lh), ImVec2(p1.x - 6.0f * s, p1.y - 4.0f * s), line2.c_str(), 17.0f * s, lcdInk);
        } else if (el.type == "wave") {   // a small screen: the row of its table the parameter picks
            d->AddRectFilled(ImVec2(p0.x - 4.0f * s, p0.y - 4.0f * s), ImVec2(p1.x + 4.0f * s, p1.y + 4.0f * s), IM_COL32(16, 16, 30, 255), 4.0f * s);
            d->AddRectFilled(p0, p1, tint ? tint : lcdBack, 2.0f * s);
            const int p = dev.find(resolve(el.param));
            const auto rt = dev.resources.find(el.table);
            if (p >= 0 && rt != dev.resources.end()) {
                const ctrlr::Param& info = dev.params[static_cast<std::size_t>(p)];
                const int v = in.params[static_cast<std::size_t>(p)]->intValue();
                const std::vector<short>& t = table(rt->second);
                const int rows = info.max - info.min + 1;
                const int len = rows > 0 ? static_cast<int>(t.size()) / rows : 0;
                const float top = p0.y + 17.0f * s, bottom = p1.y - 5.0f * s, mid = (top + bottom) * 0.5f, half = (bottom - top) * 0.5f;
                d->AddLine(ImVec2(p0.x + 4.0f * s, mid), ImVec2(p1.x - 4.0f * s, mid), (lcdInk & 0x00FFFFFFu) | 0x40000000u, 1.0f * s);
                if (len >= 2 && v >= info.min && v <= info.max) {
                    const short* row = t.data() + static_cast<std::size_t>(v - info.min) * static_cast<std::size_t>(len);
                    std::vector<ImVec2> pts(static_cast<std::size_t>(len));
                    const float x0 = p0.x + 6.0f * s, w = (p1.x - p0.x) - 12.0f * s;
                    for (int k = 0; k < len; ++k)
                        pts[static_cast<std::size_t>(k)] = ImVec2(x0 + w * static_cast<float>(k) / static_cast<float>(len - 1),
                                                                  mid - half * static_cast<float>(row[k]) / 32768.0f);
                    d->AddPolyline(pts.data(), len, lcdInk, 1.6f * s);
                }
                const std::string title = (label.empty() ? info.name : label) + "  " + textOf(index, p, v);
                widgets::textLeft(ImVec2(p0.x + 6.0f * s, p0.y + 2.0f * s), ImVec2(p1.x - 4.0f * s, p0.y + 16.0f * s), title.c_str(), 11.0f * s, lcdInk);
            }
        } else if (el.type == "joystick") {   // an X-Y stick in a square well: a diamond, its corners named by "items" (left, top, right, bottom)
            const int px = dev.find(resolve(el.param)), py = dev.find(resolve(el.paramY));
            if (px >= 0 && py >= 0) {
                Parameter& qx = *in.params[static_cast<std::size_t>(px)];
                Parameter& qy = *in.params[static_cast<std::size_t>(py)];
                const ctrlr::Param& ix = dev.params[static_cast<std::size_t>(px)];
                const ctrlr::Param& iy = dev.params[static_cast<std::size_t>(py)];
                const auto norm = [](int v, const ctrlr::Param& i) { return i.max > i.min ? static_cast<float>(v - i.min) / static_cast<float>(i.max - i.min) : 0.5f; };
                const float side = std::min(p1.x - p0.x, p1.y - p0.y);
                const ImVec2 c((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f);
                const float half = side * 0.5f, reach = half - 12.0f * s;
                const ImVec2 w0(c.x - half, c.y - half), w1(c.x + half, c.y + half);
                d->AddRectFilled(w0, w1, IM_COL32(14, 14, 18, 255), 10.0f * s);
                d->AddRect(w0, w1, edge, 10.0f * s, 1.5f * s);
                const ImU32 grid = (dim & 0x00FFFFFFu) | 0x90000000u;
                const ImVec2 dl(c.x - reach, c.y), dt(c.x, c.y - reach), dr(c.x + reach, c.y), db(c.x, c.y + reach);
                d->AddQuad(dl, dt, dr, db, grid, 1.5f * s);
                d->AddLine(dl, dr, (grid & 0x00FFFFFFu) | 0x40000000u, 1.0f * s);
                d->AddLine(dt, db, (grid & 0x00FFFFFFu) | 0x40000000u, 1.0f * s);
                ImGui::SetCursorScreenPos(w0);
                ImGui::PushID(px);
                ImGui::InvisibleButton("stick", ImVec2(side, side));
                const widgets::touch::Hold hand = widgets::touch::hold();   // another finger than the one on the keys
                if (hand.held) {
                    const ImVec2 m = hand.pos;
                    const float tx = std::clamp((m.x - (c.x - reach)) / (2.0f * reach), 0.0f, 1.0f);
                    const float ty = std::clamp((m.y - (c.y - reach)) / (2.0f * reach), 0.0f, 1.0f);
                    const int vx = ix.min + static_cast<int>(std::lround(tx * static_cast<float>(ix.max - ix.min)));
                    const int vy = iy.min + static_cast<int>(std::lround(ty * static_cast<float>(iy.max - iy.min)));
                    if (vx != qx.intValue()) qx.set(static_cast<float>(vx));
                    if (vy != qy.intValue()) qy.set(static_cast<float>(vy));
                    in.touchedParam = px, in.display[1] = "MIX " + textOf(index, px, vx) + " / " + textOf(index, py, vy);
                }
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {   // back to the middle
                    qx.set(static_cast<float>(ix.center >= 0 ? ix.center : (ix.min + ix.max + 1) / 2));
                    qy.set(static_cast<float>(iy.center >= 0 ? iy.center : (iy.min + iy.max + 1) / 2));
                }
                const bool held = hand.held;
                ImGui::PopID();
                const ImVec2 k(c.x - reach + 2.0f * reach * norm(qx.intValue(), ix), c.y - reach + 2.0f * reach * norm(qy.intValue(), iy));
                d->AddLine(c, k, accent, 2.5f * s);
                d->AddCircleFilled(c, 5.0f * s, IM_COL32(60, 60, 70, 255));
                d->AddCircleFilled(ImVec2(k.x, k.y + 2.0f * s), 13.0f * s, IM_COL32(0, 0, 0, 120));
                d->AddCircleFilled(k, 13.0f * s, held ? IM_COL32(250, 250, 255, 255) : IM_COL32(200, 200, 208, 255));
                d->AddCircle(k, 13.0f * s, IM_COL32(40, 40, 50, 255), 0, 1.5f * s);
                d->AddCircleFilled(k, 5.0f * s, accent);
                if (el.items.size() == 4) {   // the corner names, outside the well
                    const float fs = 20.0f * s, off = 6.0f * s + fs * 0.6f;
                    const ImVec2 at4[4] = {ImVec2(w0.x - off, c.y), ImVec2(c.x, w0.y - off), ImVec2(w1.x + off, c.y), ImVec2(c.x, w1.y + off)};
                    for (int i = 0; i < 4; ++i)
                        widgets::textCentered(ImVec2(at4[i].x - fs, at4[i].y - fs), ImVec2(at4[i].x + fs, at4[i].y + fs), el.items[static_cast<std::size_t>(i)].c_str(), fs,
                                              accent);
                }
            }
        } else if (el.type == "keyboard") {
            drawFrontKeyboard(in, p0, ImVec2(p1.x - p0.x, p1.y - p0.y), s, el.wheels, accent);
        } else if (el.type == "title") {   // a module's name box: filled when the look has a fill, else outlined
            const ImU32 fill = hasTheme("titleFill") ? themed("titleFill", edge) : 0;
            if (fill) d->AddRectFilled(p0, p1, fill, 2.0f * s);
            else d->AddRect(p0, p1, edge, 0.0f, 1.2f * s);
            const std::string text = o && o->hasLabel ? o->label : el.text;
            widgets::textCentered(p0, p1, text.c_str(), el.size * s, fill ? themed("titleInk", print) : print);
        } else if (el.type == "line") {   // a rule along its longer side
            const bool across = el.w >= el.h;
            const ImVec2 a = across ? ImVec2(p0.x, (p0.y + p1.y) * 0.5f) : ImVec2((p0.x + p1.x) * 0.5f, p0.y);
            const ImVec2 b = across ? ImVec2(p1.x, (p0.y + p1.y) * 0.5f) : ImVec2((p0.x + p1.x) * 0.5f, p1.y);
            d->AddLine(a, b, themed("rule", edge), 1.2f * s);
        } else if (el.type == "slider" || el.type == "switch") {
            const int p = dev.find(o && o->hasParam ? o->param : resolve(el.param));
            if (p >= 0) {
                Parameter& q = *in.params[static_cast<std::size_t>(p)];
                const ctrlr::Param& info = dev.params[static_cast<std::size_t>(p)];
                const int v = q.intValue();
                ImGui::PushID(p);
                if (el.type == "slider") {   // a capped lever on a slot, its name under it
                    static const std::pair<const char*, widgets::CapColour> caps[] = {
                        {"blue", widgets::CapColour::blue}, {"teal", widgets::CapColour::teal}, {"salmon", widgets::CapColour::salmon},
                        {"yellow", widgets::CapColour::yellow}, {"grey", widgets::CapColour::grey}, {"red", widgets::CapColour::red}};
                    widgets::CapColour cap = widgets::CapColour::grey;
                    for (const auto& [n, c] : caps)
                        if (el.cap == n) cap = c;
                    const float capH = label.empty() ? 0.0f : 16.0f * s;
                    float t = info.max > info.min ? static_cast<float>(v - info.min) / static_cast<float>(info.max - info.min) : 0.0f;
                    const std::string text = textOf(index, p, v);
                    ImGui::SetCursorScreenPos(p0);
                    if (widgets::panelSlider("s", ImVec2(p1.x - p0.x, p1.y - p0.y - capH), &t, cap, el.bipolar, text.c_str())) {
                        q.set(static_cast<float>(info.min + static_cast<int>(std::lround(std::clamp(t, 0.0f, 1.0f) * static_cast<float>(info.max - info.min)))));
                        in.touchedParam = p, in.display[1].clear();
                    }
                    if (!label.empty())
                        widgets::textCentered(ImVec2(p0.x - 6.0f * s, p1.y - capH), ImVec2(p1.x + 6.0f * s, p1.y), label.c_str(), 10.5f * s, tint ? tint : print);
                } else {   // a lever through its positions, each named
                    const int count = std::max(2, info.max - info.min + 1);
                    std::vector<std::string> names;
                    for (int k = 0; k < count; ++k) names.push_back(textOf(index, p, info.min + k));
                    std::vector<const char*> ptrs;
                    for (const std::string& n : names) ptrs.push_back(n.c_str());
                    int at = std::clamp(v - info.min, 0, count - 1);
                    ImGui::SetCursorScreenPos(p0);
                    if (widgets::panelSwitch("w", ImVec2(p1.x - p0.x, p1.y - p0.y), label.empty() ? nullptr : label.c_str(), ptrs.data(), count, &at)) {
                        q.set(static_cast<float>(info.min + at));
                        in.touchedParam = p, in.display[1].clear();
                    }
                }
                ImGui::PopID();
            }
        }
        if (dimmed) ImGui::PopStyleVar();
        ImGui::PopID();
    }
}

std::bitset<128> CtrlrView::liveLit(const Instance& in) const
{
    return live::playing(instanceTarget(in)) ? live::heldNotes() : std::bitset<128>();
}

View::LiveTarget CtrlrView::instanceTarget(const Instance& in)
{
    LiveTarget t;
    if (in.destination == MidiHub::off) return t;
    t.kind = LiveTarget::device;
    t.destination = in.destination;
    t.channel = in.channel;
    return t;
}

void CtrlrView::drawFrontKeyboard(Instance& in, ImVec2 pos, ImVec2 size, float s, bool wheels, ImU32 accent)
{
    (void)accent;
    float kx = pos.x;
    if (wheels) {   // pitch springs back to the middle, modulation stays where it is left; a MIDI controller moves them too
        const bool bent = live::follow(in.follow, instanceTarget(in), &in.pitch, &in.mod);
        const float wheelW = 44.0f * s, gap = 14.0f * s;
        const unsigned char ch = static_cast<unsigned char>((in.channel - 1) & 15);
        if (widgets::wheel("pitch", pos, ImVec2(wheelW, size.y), in.pitch, !bent, "Pitch")) {
            const int bend = std::clamp(static_cast<int>(in.pitch * 16383.0f), 0, 16383);
            hub.send(in.destination, {static_cast<unsigned char>(0xE0 | ch), static_cast<unsigned char>(bend & 0x7F), static_cast<unsigned char>(bend >> 7)});
        }
        if (widgets::wheel("modwheel", ImVec2(pos.x + wheelW + gap, pos.y), ImVec2(wheelW, size.y), in.mod, false, "Mod"))
            hub.send(in.destination, {static_cast<unsigned char>(0xB0 | ch), 1, static_cast<unsigned char>(in.mod * 127.0f)});
        kx = pos.x + 2.0f * (wheelW + gap) + gap;
    }
    // as many white keys as fit at the panel's size, from the instance's octave
    const float kw = pos.x + size.x - kx;
    const int whites = std::clamp(static_cast<int>(kw / (40.0f * s)), 8, 36);
    in.frontKeys.whites = whites;
    in.frontKeys.octave = in.octave;
    in.frontKeys.chord = true;   // a chord for a poly chain (an Evolver with the two on the Teensy behind it)
    const widgets::KeyboardResult r = widgets::keyboard("frontkeys", ImVec2(kx, pos.y), ImVec2(kw, size.y), in.frontKeys, liveLit(in));
    if (in.frontKeys.octave != in.octave) in.octave = in.frontKeys.octave, dirty = true;
    setHeld(in, r.held, 100);
}

namespace {
double seconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}  // namespace

const std::vector<std::string>& CtrlrView::inputPorts()
{
    const double now = seconds();
    if (now - inputsListedAt < 2.0) return inputNames;
    inputsListedAt = now;
    inputNames.clear();
    try {
        RtMidiIn probe(RtMidi::LINUX_ALSA, "twonk probe");
        for (unsigned i = 0; i < probe.getPortCount(); ++i) {
            const std::string name = probe.getPortName(i);
            if (name.rfind("twonk", 0) != 0 && name.rfind("groovecan", 0) != 0 && name.find("Midi Through") == std::string::npos) inputNames.push_back(name);
        }
    } catch (const RtMidiError& e) {
        std::fprintf(stderr, "ctrlr6: listing MIDI inputs: %s\n", e.getMessage().c_str());
    }
    return inputNames;
}

void CtrlrView::portChanged(const std::string& alsaName)
{
    inputsListedAt = -100.0;
    for (auto& [port, slot] : inputs)
        if (samePort(port, alsaName)) slot = Input{};
}

void CtrlrView::pollInputs()
{
    std::set<std::string> wanted;
    for (const Instance& in : instances)
        if (!in.input.empty()) wanted.insert(in.input);
    for (auto it = inputs.begin(); it != inputs.end();) it = wanted.count(it->first) ? std::next(it) : inputs.erase(it);
    if (wanted.empty()) return;
    const double now = seconds();
    const bool listed = now - inputsListedAt >= 2.0;
    const std::vector<std::string>& ports = inputPorts();
    for (const std::string& port : wanted) {
        Input& slot = inputs[port];
        const auto there = std::find_if(ports.begin(), ports.end(), [&](const std::string& p) { return samePort(p, port); });
        if (listed && there == ports.end()) slot.in.reset();   // unplugged: open it again when it is back
        if (!slot.in && there != ports.end() && now - slot.triedAt > 2.0) {
            slot.triedAt = now;
            try {
                auto in = std::make_shared<RtMidiIn>(RtMidi::LINUX_ALSA, "twonk ctrlr", 4096);
                for (unsigned i = 0; i < in->getPortCount(); ++i)
                    if (samePort(in->getPortName(i), port)) {
                        in->openPort(i, "ctrlr in");
                        in->ignoreTypes(false, true, true);   // SysEx in (the dumps); no clock or active sensing
                        slot.in = std::move(in);
                        break;
                    }
            } catch (const RtMidiError& e) {
                std::fprintf(stderr, "ctrlr6: MIDI IN %s: %s\n", port.c_str(), e.getMessage().c_str());
            }
        }
        if (!slot.in) continue;
        std::vector<unsigned char> message;
        for (int n = 0; n < 512; ++n) {
            try {
                slot.in->getMessage(&message);
            } catch (const RtMidiError&) {
                slot.in.reset();
                break;
            }
            if (message.empty()) break;
            for (int i = 0; i < static_cast<int>(instances.size()); ++i) {
                const Instance& in = instances[static_cast<std::size_t>(i)];
                if (in.input == port) receive(i, message, inputIsDevice(in) ? Origin::device : Origin::controller);
            }
        }
    }
}

bool CtrlrView::inputIsDevice(const Instance& in) const
{
    if (in.input.empty()) return false;
    const std::string out = in.destination == MidiHub::off ? std::string() : hub.portOf(in.destination);
    return (!out.empty() && samePort(out, in.input)) || LivePlay::modulePort(in.input) || LivePlay::modulePort(MidiHub::displayName(in.input));
}

void CtrlrView::received(int index, int param, int value, Origin origin)
{
    Instance& in = instances[static_cast<std::size_t>(index)];
    const ctrlr::Param& info = devices[static_cast<std::size_t>(in.device)]->params[static_cast<std::size_t>(param)];
    value = std::clamp(value, info.min, info.max);
    Parameter& q = *in.params[static_cast<std::size_t>(param)];
    if (q.intValue() == value) return;
    if (origin == Origin::device) {   // the device's echo of what went to it a moment ago: older than what is here
        const auto s = in.sentAt.find(param);
        if (s != in.sentAt.end() && seconds() - s->second < 0.25) return;
    }
    if (origin == Origin::controller) in.received.erase(param);   // a controller's: on to the device
    else in.received[param] = value;                             // there already
    q.set(static_cast<float>(value));
    in.touchedParam = param, in.display[1].clear();
}

void CtrlrView::forwarded(int destination, int channel, const std::vector<unsigned char>& m)
{
    if (m.empty() || (m[0] & 0xF0) != 0xB0) return;
    for (int i = 0; i < static_cast<int>(instances.size()); ++i) {
        const Instance& in = instances[static_cast<std::size_t>(i)];
        if (in.destination != destination || in.channel - 1 != channel) continue;
        std::vector<unsigned char> own = m;   // on the instance's channel, as the route sent it
        own[0] = static_cast<unsigned char>(0xB0 | (channel & 15));
        receive(i, own, Origin::forwarded);
    }
}

void CtrlrView::receive(int index, const std::vector<unsigned char>& m, Origin origin)
{
    Instance& in = instances[static_cast<std::size_t>(index)];
    const ctrlr::Device& d = *devices[static_cast<std::size_t>(in.device)];
    if (m.empty()) return;
    const unsigned char status = m[0];
    if (status == 0xF0) {
        if (d.onSysex >= 0) {
            CtrlrHost host(*this, index);
            std::string error;
            d.run(d.onSysex, host, m, &error);
            if (!error.empty()) lastError = error, std::fprintf(stderr, "ctrlr6: %s\n", error.c_str());
        }
        return;
    }
    if (status >= 0xF0 || (status & 0x0F) != in.channel - 1) return;
    const auto each = [&](const std::function<void(int, const ctrlr::Param&)>& f) {
        for (int p = 0; p < static_cast<int>(d.params.size()); ++p) f(p, d.params[static_cast<std::size_t>(p)]);
    };
    if ((status & 0xF0) == 0xB0 && m.size() >= 3) {
        const int cc = m[1], v = m[2];
        if (d.banks > 1 && cc == d.bankCc && in.program) {   // its bank: the Program Change after it follows
            if (v < d.banks && in.bank != v) in.bank = v, touched();
            return;
        }
        int* nrpn = in.nrpn[static_cast<int>(origin)];
        bool& rpn = in.rpn[static_cast<int>(origin)];
        if (cc == 99 || cc == 101) nrpn[0] = v, rpn = cc == 101;
        else if (cc == 98 || cc == 100) nrpn[1] = v, rpn = cc == 100;
        else if ((cc == 6 || cc == 38) && nrpn[0] >= 0 && nrpn[1] >= 0) {
            const int number = nrpn[0] * 128 + nrpn[1];
            const ctrlr::Type type = rpn ? ctrlr::Type::rpn : ctrlr::Type::nrpn;
            bool taken = false;
            each([&](int p, const ctrlr::Param& info) {
                if (info.type != type || info.number != number) return;
                taken = true;
                const int now = in.params[static_cast<std::size_t>(p)]->intValue();
                if (cc == 6) received(index, p, info.max > 127 ? (v << 7) | (now & 127) : v, origin);
                else received(index, p, (now & ~127) | v, origin);
            });
            int& lsb = in.dataLsb[static_cast<int>(origin)];
            if (cc == 38) {
                lsb = v;
            } else {
                // one no parameter takes: the device's own scheme (the VS's slider positions), for its hook
                if (!taken && !rpn && d.onNrpn >= 0) {
                    CtrlrHost host(*this, index);
                    std::string error;
                    d.run(d.onNrpn, host, {static_cast<unsigned char>(nrpn[0]), static_cast<unsigned char>(nrpn[1]), static_cast<unsigned char>(v),
                                           static_cast<unsigned char>(lsb)}, &error);
                    if (!error.empty()) lastError = error, std::fprintf(stderr, "ctrlr6: %s\n", error.c_str());
                }
                lsb = 0;
            }
            return;
        }
        each([&](int p, const ctrlr::Param& info) {
            const int now = in.params[static_cast<std::size_t>(p)]->intValue();
            if (info.type == ctrlr::Type::cc && info.number == cc) received(index, p, v, origin);
            else if (info.type == ctrlr::Type::cc14 && info.number == cc) received(index, p, (v << 7) | (now & 127), origin);
            else if (info.type == ctrlr::Type::cc14 && info.number + 32 == cc) received(index, p, (now & ~127) | v, origin);
        });
    } else if ((status & 0xF0) == 0xD0 && m.size() >= 2 && origin == Origin::device) {   // its own keys; a controller's are played to it (LivePlay)
        each([&](int p, const ctrlr::Param& info) {
            if (info.type == ctrlr::Type::pressure) received(index, p, m[1], origin);
        });
    } else if ((status & 0xF0) == 0xE0 && m.size() >= 3 && origin == Origin::device) {
        each([&](int p, const ctrlr::Param& info) {
            if (info.type == ctrlr::Type::pitchbend) received(index, p, (m[2] << 7) | m[1], origin);
        });
    } else if ((status & 0xF0) == 0xC0 && m.size() >= 2) {
        if (in.program && in.program->intValue() != m[1]) {
            if (origin != Origin::controller) in.receivedProgram = m[1];   // a controller's goes on to the device
            in.program->set(static_cast<float>(m[1]));
        }
        if (origin == Origin::device) runHook(index, d.onProgramIn, m[1]);
    }
}

View::LiveTarget CtrlrView::liveTarget() const
{
    LiveTarget t;
    if (current < 0 || current >= static_cast<int>(instances.size())) return t;
    const Instance& in = instances[static_cast<std::size_t>(current)];
    if (in.destination == MidiHub::off) return t;
    t.kind = LiveTarget::device;
    t.destination = in.destination;
    t.channel = in.channel;
    return t;
}

std::vector<std::string> CtrlrView::instanceInputs() const
{
    std::vector<std::string> out;
    for (const Instance& in : instances)
        if (!in.input.empty()) out.push_back(in.input);
    return out;
}
