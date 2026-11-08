#include "SamplePacks.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <map>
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

/// @brief The <groovecan>...</groovecan> text from the file's leading comments, or "".
std::string styleBlock(const std::string& sfzPath)
{
    std::ifstream in(sfzPath);
    std::string text, line;
    while (std::getline(in, line)) {
        if (line.rfind("//", 0) != 0)
            break;  // the block is only looked for before the first SFZ header
        text += line.substr(2) + " ";
    }
    const std::size_t begin = text.find("<groovecan");
    const std::size_t end = text.find("</groovecan>");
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
        if (name == "groovecan") {
            if (const auto it = attributes.find("name"); it != attributes.end())
                machine.displayName = it->second;
            if (const auto it = attributes.find("short"); it != attributes.end())
                machine.shortName = it->second;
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
            applyPalette(attributes, sound.palette);
        }
    }
}

}  // namespace

void SamplePacks::load(const std::string& packsDir)
{
    machineList.clear();
    namespace fs = std::filesystem;
    std::error_code ec;

    // Each machine is packs/<id>/<id>.sfz with a sibling <id>.sounds sidecar.
    for (fs::directory_iterator it(packsDir, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_directory())
            continue;
        const std::string id = it->path().filename().string();
        const fs::path sfz = it->path() / (id + ".sfz");
        const fs::path sidecar = it->path() / (id + ".sounds");
        if (!fs::exists(sfz) || !fs::exists(sidecar))
            continue;

        Machine machine;
        machine.sfzPath = sfz.string();
        machine.name = id;
        if (std::FILE* f = std::fopen(sidecar.string().c_str(), "r")) {
            int note = 36;
            int variations = 1;
            char name[64];
            while (std::fscanf(f, "%d\t%63[^\t]\t%d\n", &note, name, &variations) == 3)
                machine.sounds.push_back({note, name, variations, {}, {}});
            std::fclose(f);
        }
        if (machine.sounds.empty())
            continue;
        loadStyle(machine);
        machineList.push_back(std::move(machine));
    }
    std::sort(machineList.begin(), machineList.end(),
              [](const Machine& a, const Machine& b) { return a.name < b.name; });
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
