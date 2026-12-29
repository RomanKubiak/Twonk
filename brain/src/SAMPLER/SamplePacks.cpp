#include "SamplePacks.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <utility>

/// @file SamplePacks.cpp
/// @brief Scan packs/ for machine SFZ files and their .sounds sidecars.

namespace {

using Attributes = std::map<std::string, std::string>;

/// @brief Up to the first @p length alphanumerics of @p text, upper-cased.
std::string abbreviate(const std::string& text, std::size_t length)
{
    std::string out;
    for (char c : text)
        if (out.size() < length && std::isalnum(static_cast<unsigned char>(c)))
            out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

/// @brief "#RRGGBB" into @p color (packed like ImU32); other text leaves it unchanged.
void parseColor(const Attributes& attributes, const char* key, std::uint32_t& color)
{
    const auto it = attributes.find(key);
    unsigned int r = 0, g = 0, b = 0;
    if (it != attributes.end() && std::sscanf(it->second.c_str(), "#%2x%2x%2x", &r, &g, &b) == 3)
        color = 0xFF000000u | (static_cast<std::uint32_t>(b) << 16) | (static_cast<std::uint32_t>(g) << 8) | r;
}

void applyPalette(const Attributes& attributes, TrackPalette& palette)
{
    parseColor(attributes, "backdrop", palette.backdrop);
    parseColor(attributes, "off", palette.off);
    parseColor(attributes, "offalt", palette.offAlt);
    parseColor(attributes, "on", palette.on);
    parseColor(attributes, "playhead", palette.playhead);
    parseColor(attributes, "mark", palette.mark);
    parseColor(attributes, "header", palette.header);
    parseColor(attributes, "headertext", palette.headerText);
    parseColor(attributes, "accent", palette.accent);
}

/// @brief The `<twonk>...</twonk>` text from the file's leading comments, or "".
std::string styleBlock(const std::string& sfzPath)
{
    std::ifstream in(sfzPath);
    std::string text, line;
    while (std::getline(in, line)) {
        if (line.rfind("//", 0) != 0)
            break;  // the block is only looked for before the first SFZ header
        text += line.substr(2) + " ";
    }
    std::size_t begin = text.find("<twonk"), end = text.find("</twonk>");
    if (begin == std::string::npos) {   // packs built before the rename to Twonk
        begin = text.find("<groovecan");
        end = text.find("</groovecan>");
    }
    return begin == std::string::npos || end == std::string::npos || end < begin ? std::string() : text.substr(begin, end - begin);
}

/// @brief Parse the elements of a style block: name plus attributes, for each start tag.
std::vector<std::pair<std::string, Attributes>> parseElements(const std::string& xml)
{
    std::vector<std::pair<std::string, Attributes>> elements;
    std::size_t at = 0;
    while ((at = xml.find('<', at)) != std::string::npos) {
        const std::size_t close = xml.find('>', at);
        if (close == std::string::npos)
            break;
        const std::string tag = xml.substr(at + 1, close - at - 1);
        at = close + 1;
        std::size_t i = 0;
        while (i < tag.size() && !std::isspace(static_cast<unsigned char>(tag[i])) && tag[i] != '/')
            ++i;
        std::pair<std::string, Attributes> element(tag.substr(0, i), {});
        for (;;) {
            const std::size_t equals = tag.find("=\"", i);
            if (equals == std::string::npos)
                break;
            const std::size_t valueEnd = tag.find('"', equals + 2);
            if (valueEnd == std::string::npos)
                break;
            std::size_t keyStart = equals;
            while (keyStart > i && !std::isspace(static_cast<unsigned char>(tag[keyStart - 1])))
                --keyStart;
            element.second[tag.substr(keyStart, equals - keyStart)] = tag.substr(equals + 2, valueEnd - equals - 2);
            i = valueEnd + 1;
        }
        elements.push_back(std::move(element));
    }
    return elements;
}

/// @brief Fill in the machine's short names and colours from its SFZ (defaults where it has none).
void loadStyle(Machine& machine)
{
    machine.displayName = abbreviate(machine.name, 16);
    machine.shortName = abbreviate(machine.name, 4);
    TrackPalette palette;
    const auto elements = parseElements(styleBlock(machine.sfzPath));
    for (const auto& [name, attributes] : elements) {
        if (name == "twonk" || name == "groovecan") {
            if (const auto it = attributes.find("name"); it != attributes.end())
                machine.displayName = it->second;
            if (const auto it = attributes.find("short"); it != attributes.end())
                machine.shortName = it->second;
            if (const auto it = attributes.find("category"); it != attributes.end())
                machine.category = it->second;
            if (const auto it = attributes.find("library"); it != attributes.end())
                machine.library = it->second == "1";
        } else if (name == "track") {
            applyPalette(attributes, palette);
        }
    }
    for (Sound& sound : machine.sounds) {
        sound.shortName = abbreviate(sound.name, 4);
        sound.palette = palette;
        for (const auto& [name, attributes] : elements) {
            const auto note = attributes.find("note");
            if (name != "sound" || note == attributes.end() || std::atoi(note->second.c_str()) != sound.note)
                continue;
            if (const auto it = attributes.find("short"); it != attributes.end())
                sound.shortName = it->second;
            if (const auto it = attributes.find("group"); it != attributes.end())
                sound.group = it->second;
            if (const auto it = attributes.find("tab"); it != attributes.end())
                sound.tab = it->second == "1";
            applyPalette(attributes, sound.palette);
        }
    }
}

}  // namespace

bool SamplePacks::readMachine(const std::string& dir, Machine& machine)
{
    namespace fs = std::filesystem;
    const fs::path path(dir);
    const std::string id = path.filename().string();
    const fs::path sfz = path / (id + ".sfz");
    const fs::path sidecar = path / (id + ".sounds");
    if (!fs::exists(sfz) || !fs::exists(sidecar))
        return false;
    machine.sfzPath = sfz.string();
    machine.name = id;
    if (std::FILE* f = std::fopen(sidecar.string().c_str(), "r")) {
        int note = 36;
        int variations = 1;
        char name[64];
        while (std::fscanf(f, "%d\t%63[^\t]\t%d\n", &note, name, &variations) == 3)
            machine.sounds.push_back({note, name, variations, {}, {}, {}});
        std::fclose(f);
    }
    if (machine.sounds.empty())
        return false;
    loadStyle(machine);
    return true;
}

void SamplePacks::load(const std::string& packsDir, const std::string& userDir)
{
    machineList.clear();
    namespace fs = std::filesystem;
    // Each machine is <dir>/<id>/<id>.sfz with a sibling <id>.sounds sidecar: the deployed
    // packs, then the user's (so saving one never moves a deployed machine's index)
    for (int set = 0; set < 2; ++set) {
        const std::string& root = set == 0 ? packsDir : userDir;
        if (root.empty())
            continue;
        std::vector<Machine> found;
        std::error_code ec;
        for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
            Machine machine;
            if (it->is_directory() && readMachine(it->path().string(), machine)) {
                machine.user = set == 1;
                if (machine.category.empty())   // one that does not say
                    machine.category = machine.user ? "MY PACKS" : machine.name == "osdk" ? "DRUM KITS" : "DRUM MACHINES";
                found.push_back(std::move(machine));
            }
        }
        std::sort(found.begin(), found.end(), [](const Machine& a, const Machine& b) { return a.name < b.name; });
        for (Machine& m : found)
            machineList.push_back(std::move(m));
    }
}

void SamplePacks::follow(const std::string& from, const std::string& to)
{
    if (from.empty() || to.empty() || from == to) return;
    namespace fs = std::filesystem;
    for (Machine& m : machineList) {
        const fs::path dir = fs::path(m.sfzPath).parent_path();
        if (dir.parent_path() != fs::path(from)) continue;
        const fs::path there = fs::path(to) / dir.filename() / fs::path(m.sfzPath).filename();
        std::error_code ec;
        if (fs::exists(there, ec)) m.sfzPath = there.string();
    }
}

int SamplePacks::addUserPacks(const std::string& userDir)
{
    SamplePacks found;
    found.load(std::string(), userDir);
    int added = 0;
    for (Machine& m : found.machineList)
        if (std::none_of(machineList.begin(), machineList.end(), [&](const Machine& have) { return have.user && have.name == m.name; })) {
            machineList.push_back(std::move(m));
            ++added;
        }
    return added;
}

namespace {

/// @brief One header of an SFZ (`<group>`, `<region>`...) and its opcodes in order.
struct SfzSection {
    std::string header;
    std::vector<std::pair<std::string, std::string>> opcodes;
};

/// @brief An SFZ's sections. Comments go; a value runs up to the next opcode, so a sample path
///        may hold spaces.
std::vector<SfzSection> parseSfz(const std::string& path)
{
    std::ifstream in(path);
    std::string text, line;
    while (std::getline(in, line)) {
        const std::size_t comment = line.find("//");
        text += (comment == std::string::npos ? line : line.substr(0, comment)) + "\n";
    }
    std::vector<SfzSection> out;
    const auto word = [](char c, bool digits) {
        return std::isalpha(static_cast<unsigned char>(c)) || c == '_' || (digits && std::isdigit(static_cast<unsigned char>(c)));
    };
    // the headers: "<name>", by position
    std::vector<std::pair<std::size_t, std::string>> heads;
    for (std::size_t i = text.find('<'); i != std::string::npos; i = text.find('<', i + 1)) {
        std::size_t j = i + 1;
        while (j < text.size() && word(text[j], false))
            ++j;
        if (j > i + 1 && j < text.size() && text[j] == '>')
            heads.emplace_back(i, text.substr(i + 1, j - i - 1));
    }
    for (std::size_t h = 0; h < heads.size(); ++h) {
        const std::size_t from = heads[h].first + heads[h].second.size() + 2;
        const std::size_t to = h + 1 < heads.size() ? heads[h + 1].first : text.size();
        const std::string body = text.substr(from, to - from);
        SfzSection section;
        section.header = heads[h].second;
        // the opcodes: a name ([A-Za-z0-9_]+) before "=", as (name start, value start)
        std::vector<std::pair<std::size_t, std::size_t>> found;
        for (std::size_t e = body.find('='); e != std::string::npos; e = body.find('=', e + 1)) {
            std::size_t n = e;
            while (n > 0 && word(body[n - 1], true))
                --n;
            if (n < e && (found.empty() || n >= found.back().second))
                found.emplace_back(n, e + 1);
        }
        for (std::size_t o = 0; o < found.size(); ++o) {
            const std::size_t start = found[o].second;
            const std::size_t end = o + 1 < found.size() ? found[o + 1].first : body.size();
            std::string value = body.substr(start, end - start);
            while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())))
                value.pop_back();
            section.opcodes.emplace_back(body.substr(found[o].first, start - 1 - found[o].first), value);
        }
        out.push_back(std::move(section));
    }
    return out;
}

/// @brief "#RRGGBB" of a colour packed like ImU32.
std::string hexColour(std::uint32_t c)
{
    char text[8];
    std::snprintf(text, sizeof text, "#%02X%02X%02X", c & 0xFFu, (c >> 8) & 0xFFu, (c >> 16) & 0xFFu);
    return text;
}

std::string paletteAttributes(const TrackPalette& p)
{
    return "backdrop=\"" + hexColour(p.backdrop) + "\" off=\"" + hexColour(p.off) + "\" offalt=\"" + hexColour(p.offAlt) +
           "\" on=\"" + hexColour(p.on) + "\" playhead=\"" + hexColour(p.playhead) + "\" mark=\"" + hexColour(p.mark) +
           "\" header=\"" + hexColour(p.header) + "\" headertext=\"" + hexColour(p.headerText) + "\" accent=\"" +
           hexColour(p.accent) + "\"";
}

/// @brief A file or directory name from a title: lower-case letters and digits, dashes between.
std::string slug(const std::string& title)
{
    std::string out;
    for (char c : title) {
        if (std::isalnum(static_cast<unsigned char>(c)))
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        else if (!out.empty() && out.back() != '-')
            out += '-';
    }
    while (!out.empty() && out.back() == '-')
        out.pop_back();
    return out.empty() ? std::string("pack") : out;
}

}  // namespace

std::string SamplePacks::sampleOf(int machine, int sound) const
{
    namespace fs = std::filesystem;
    if (machine < 0 || machine >= static_cast<int>(machineList.size()) || sound < 0 || sound >= soundCount(machine)) return {};
    const Machine& source = machineList[static_cast<std::size_t>(machine)];
    const int note = source.sounds[static_cast<std::size_t>(sound)].note;
    std::string defaultPath, best;
    std::vector<std::pair<std::string, std::string>> group;
    int loudest = -1;
    for (const SfzSection& section : parseSfz(source.sfzPath)) {
        if (section.header == "control")
            for (const auto& [k, v] : section.opcodes)
                if (k == "default_path") defaultPath = v;
        if (section.header == "group") group = section.opcodes;
        if (section.header != "region") continue;
        int lokey = -1, hikey = -1, high = 127;
        std::string sample;
        const auto read = [&](const std::vector<std::pair<std::string, std::string>>& opcodes) {
            for (const auto& [k, v] : opcodes) {
                const int n = std::atoi(v.c_str());
                if (k == "key") lokey = hikey = n;
                else if (k == "lokey") lokey = n;
                else if (k == "hikey") hikey = n;
                else if (k == "hivel") high = n;
                else if (k == "sample") sample = v;
            }
        };
        read(group), read(section.opcodes);
        if (sample.empty() || note < lokey || note > hikey || high <= loudest) continue;
        std::replace(sample.begin(), sample.end(), '\\', '/');
        loudest = high;
        best = (fs::path(source.sfzPath).parent_path() / defaultPath / sample).string();
    }
    return best;
}

int SamplePacks::saveUserPack(const std::string& userDir, const std::string& title, const std::vector<SoundPick>& picks,
                              std::string& error)
{
    namespace fs = std::filesystem;
    if (userDir.empty()) {
        error = "NO FOLDER FOR USER PACKS";
        return -1;
    }
    if (picks.empty()) {
        error = "NO SOUNDS TO SAVE";
        return -1;
    }
    // a new directory each time: my-<title>, my-<title>-2, ...
    std::string id = "my-" + slug(title);
    for (int n = 2; fs::exists(fs::path(userDir) / id) || findMachine(id) >= 0; ++n)
        id = "my-" + slug(title) + "-" + std::to_string(n);
    const fs::path dir = fs::path(userDir) / id;
    std::error_code ec;
    fs::create_directories(dir / "wav", ec);
    if (ec) {
        error = "CANNOT WRITE " + dir.string();
        return -1;
    }
    // a pack that is not saved whole leaves nothing behind
    const auto fail = [&](const std::string& why) {
        error = why;
        std::error_code ignored;
        fs::remove_all(dir, ignored);
        return -1;
    };

    std::string display;
    for (char c : title)
        display += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    std::set<int> notesTaken;
    std::set<std::string> namesTaken;
    std::ostringstream regions, style, sounds;
    std::vector<std::pair<int, const Sound*>> made;   // note, source sound: for the style block

    for (const SoundPick& pick : picks) {
        if (pick.machine < 0 || pick.machine >= static_cast<int>(machineList.size()))
            continue;
        const Machine& source = machineList[static_cast<std::size_t>(pick.machine)];
        if (pick.sound < 0 || pick.sound >= static_cast<int>(source.sounds.size()))
            continue;
        const Sound& sound = source.sounds[static_cast<std::size_t>(pick.sound)];
        // its own note if no sound before it took it, else the lowest free from 36
        int note = sound.note;
        if (notesTaken.count(note))
            for (note = 36; note < 128 && notesTaken.count(note); ++note) {}
        if (note >= 128) {
            return fail("TOO MANY SOUNDS");
        }
        notesTaken.insert(note);
        std::string name = sound.name;
        if (namesTaken.count(name))
            name += "-" + source.name;
        namesTaken.insert(name);

        // its regions: every one whose key range holds the sound's note, its group's opcodes folded in
        const fs::path sourceDir = fs::path(source.sfzPath).parent_path();
        std::string defaultPath;
        std::vector<std::pair<std::string, std::string>> group;
        int found = 0;
        regions << "// " << name << " from " << source.displayName << "\n";
        for (const SfzSection& section : parseSfz(source.sfzPath)) {
            if (section.header == "control") {
                for (const auto& [k, v] : section.opcodes)
                    if (k == "default_path")
                        defaultPath = v;
                continue;
            }
            if (section.header == "group" || section.header == "global" || section.header == "master") {
                if (section.header == "group")
                    group = section.opcodes;
                else
                    group.clear();   // the global's are the standard ones, written again below
                continue;
            }
            if (section.header != "region")
                continue;
            std::vector<std::pair<std::string, std::string>> all = group;
            for (const auto& kv : section.opcodes)
                all.push_back(kv);
            int lokey = -1, hikey = -1, keycenter = -1;
            std::string sample;
            for (const auto& [k, v] : all) {
                const int n = std::atoi(v.c_str());
                if (k == "key") lokey = hikey = n;
                else if (k == "lokey") lokey = n;
                else if (k == "hikey") hikey = n;
                else if (k == "pitch_keycenter") keycenter = n;
                else if (k == "sample") sample = v;
            }
            if (sample.empty() || lokey < 0 || sound.note < lokey || sound.note > hikey)
                continue;
            std::replace(sample.begin(), sample.end(), '\\', '/');
            const fs::path from = sourceDir / defaultPath / sample;
            const std::string rel = source.name + "/" + sample;
            fs::create_directories((dir / "wav" / rel).parent_path(), ec);
            fs::copy_file(from, dir / "wav" / rel, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                return fail("CANNOT COPY " + from.string());
            }
            regions << "<region> sample=" << rel << " key=" << note;
            if (keycenter >= 0 && keycenter != sound.note)   // a pitched sample keeps its offset
                regions << " pitch_keycenter=" << keycenter + note - sound.note;
            for (const auto& [k, v] : all) {
                if (k == "key" || k == "lokey" || k == "hikey" || k == "pitch_keycenter" || k == "sample")
                    continue;
                if (k == "group" || k == "off_by")   // a choke stays within its own machine's sounds
                    regions << " " << k << "=" << (pick.machine + 1) * 10000 + std::atoi(v.c_str());
                else
                    regions << " " << k << "=" << v;
            }
            regions << "\n";
            ++found;
        }
        if (!found) {
            return fail("NO REGIONS FOR " + name);
        }
        sounds << note << "\t" << name << "\t" << sound.variations << "\n";
        made.emplace_back(note, &sound);
    }
    if (made.empty()) {
        return fail("NO SOUNDS TO SAVE");
    }

    std::string shortName;
    for (char c : display)
        if (shortName.size() < 4 && std::isalnum(static_cast<unsigned char>(c)))
            shortName += c;
    style << "// " << display << " - saved on the DRUMS screen from sounds of other packs\n";
    style << "// <twonk version=\"1\" name=\"" << display << "\" short=\"" << shortName << "\">\n";
    style << "//   <track " << paletteAttributes(made.front().second->palette) << "/>\n";
    for (const auto& [note, sound] : made)
        style << "//   <sound note=\"" << note << "\" short=\"" << sound->shortName << "\" " << paletteAttributes(sound->palette) << "/>\n";
    style << "// </twonk>\n";
    // as samples/tools/build_packs.py writes them: the track CCs of App.cpp drive the envelope
    style << "<control>\ndefault_path=wav/\n"
             "set_cc73=0 set_cc75=127 set_cc79=127 set_cc72=13 set_cc74=127 set_cc71=0\n"
             "<global>\nloop_mode=one_shot\n"
             "ampeg_attack=0 ampeg_attack_oncc73=4 ampeg_decay=0 ampeg_decay_oncc75=4 "
             "ampeg_sustain=0 ampeg_sustain_oncc79=100 ampeg_release=0 ampeg_release_oncc72=4\n";
    {
        std::ofstream sfz(dir / (id + ".sfz"));
        sfz << style.str() << regions.str();
        std::ofstream side(dir / (id + ".sounds"));
        side << sounds.str();
        if (!sfz || !side) {
            return fail("CANNOT WRITE " + dir.string());
        }
    }
    Machine machine;
    if (!readMachine(dir.string(), machine)) {
        return fail("SAVED PACK DOES NOT READ BACK");
    }
    machine.user = true;
    machine.category = "MY PACKS";
    machineList.push_back(std::move(machine));
    return static_cast<int>(machineList.size()) - 1;
}

std::vector<std::string> SamplePacks::categories() const
{
    // the ones the packs are known to have, then any other as it comes
    std::vector<std::string> out;
    const auto has = [&](const std::string& c) { return std::any_of(machineList.begin(), machineList.end(), [&](const Machine& m) { return m.category == c; }); };
    for (const char* c : {"DRUM MACHINES", "DRUM KITS", "MY PACKS",
                          "ROLAND", "BOSS", "KORG", "YAMAHA", "ALESIS", "LINN + OBERHEIM", "E-MU + SEQUENTIAL", "AKAI", "SIMMONS", "KAWAI + CASIO",
                          "ANALOG + DIGITAL", "ORGAN RHYTHMS", "MORE MACHINES",   // samples/tools/import_vintage.py
                          "KICKS", "SNARES", "CLAPS + RIMS", "HATS", "CYMBALS + TOMS", "LATIN + PERCUSSION", "FX + VOICES"})
        if (has(c)) out.push_back(c);
    for (const Machine& m : machineList)
        if (std::find(out.begin(), out.end(), m.category) == out.end()) out.push_back(m.category);
    return out;
}

std::vector<int> SamplePacks::tabSounds(int machine) const
{
    std::vector<int> out;
    const int count = soundCount(machine);
    if (count == 0) return out;
    const Machine& m = machineList[static_cast<std::size_t>(clampMachine(machine))];
    for (int s = 0; s < count; ++s)
        if (m.sounds[static_cast<std::size_t>(s)].tab) out.push_back(s);
    if (!out.empty()) return out;
    const int most = m.library ? std::min(count, 8) : count;
    std::set<std::string> groups;
    if (m.library)
        for (int s = 0; s < count && static_cast<int>(out.size()) < most; ++s)
            if (groups.insert(m.sounds[static_cast<std::size_t>(s)].group).second) out.push_back(s);
    for (int s = 0; s < count && static_cast<int>(out.size()) < most; ++s)
        if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
    std::sort(out.begin(), out.end());
    return out;
}

int SamplePacks::clampMachine(int machine) const
{
    if (machineList.empty())
        return -1;
    return std::min(std::max(0, machine), static_cast<int>(machineList.size()) - 1);
}

int SamplePacks::soundCount(int machine) const
{
    const int m = clampMachine(machine);
    return m < 0 ? 0 : static_cast<int>(machineList[static_cast<std::size_t>(m)].sounds.size());
}

int SamplePacks::clampSound(int machine, int sound) const
{
    const int count = soundCount(machine);
    if (count == 0)
        return -1;
    return std::min(std::max(0, sound), count - 1);
}

int SamplePacks::findMachine(const std::string& name) const
{
    for (std::size_t i = 0; i < machineList.size(); ++i)
        if (machineList[i].name == name)
            return static_cast<int>(i);
    return -1;
}

int SamplePacks::findSound(int machine, const std::string& name) const
{
    if (machine < 0 || machine >= static_cast<int>(machineList.size()))
        return -1;
    const std::vector<Sound>& sounds = machineList[static_cast<std::size_t>(machine)].sounds;
    for (std::size_t i = 0; i < sounds.size(); ++i)
        if (sounds[i].name == name)
            return static_cast<int>(i);
    return -1;
}
