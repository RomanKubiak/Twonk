#include "Slicer.hpp"

#include "LoopFiles.hpp"

#include "json.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>

/// @file Slicer.cpp
/// @brief The SLICER's kit: see Slicer.hpp.

void Slicer::defaults()
{
    kit = cell::Kit{};
    kit.baseNote = 36;
    kit.keyMode = cell::keysSlices;
    kit.gain = 1.0f;
    kit.velocity = 0.7f;
    for (int f = 0; f < cell::sfFieldCount; ++f) kit.value[f] = cell::sliceField(f).def;
}

cell::KitSlice Slicer::fresh(std::uint32_t start, std::uint32_t end) const
{
    Slice s{};
    s.start = start;
    s.end = end;
    for (int f = 0; f < cell::sfFieldCount; ++f) s.value[f] = kit.value[f];
    return s;
}

void Slicer::load(const Looper::Loop& loop, unsigned int rate)
{
    auto copy = std::make_shared<Looper::Loop>();
    const std::size_t n = std::min<std::size_t>(loop.frames(), cell::slicerBankFrames);
    copy->left.assign(loop.left.begin(), loop.left.begin() + static_cast<std::ptrdiff_t>(n));
    copy->right.assign(loop.right.begin(), loop.right.begin() + static_cast<std::ptrdiff_t>(std::min(n, loop.right.size())));
    copy->right.resize(n, 0.0f);
    copy->beats = loop.frames() > 0 ? loop.beats * static_cast<double>(n) / static_cast<double>(loop.frames()) : 0.0;
    copy->name = loop.name;
    copy->computePeaks();
    sample = std::move(copy);
    sampleRate = rate > 0 ? rate : 48000;
    slices.assign(1, fresh(0, static_cast<std::uint32_t>(n)));
    kit.chromaticSlice = 0;
    sampleDirty = true;
    ++samples;
    changed();
}

bool Slicer::loadWav(const std::string& path, unsigned int rate, double bpm, std::string& error)
{
    const Looper::LoopPtr l = loopfiles::loadLoop(path, rate, bpm, error);
    if (!l) return false;
    load(*l, rate);
    return true;
}

void Slicer::setBeats(double b)
{
    if (!sample) return;
    sample->beats = std::max(0.0, b);
    changed();
}

int Slicer::sliceAt(std::size_t frame) const
{
    for (int s = 0; s < count(); ++s)
        if (frame < slice(s).end) return s;
    return count() - 1;
}

int Slicer::cut(std::size_t frame)
{
    if (empty() || count() >= cell::maxSlices) return -1;
    const int s = sliceAt(frame);
    if (s < 0) return -1;
    Slice& a = slices[static_cast<std::size_t>(s)];
    const std::uint32_t at = static_cast<std::uint32_t>(frame);
    const std::uint32_t least = std::max(1u, sampleRate / 100);   // 10 ms: no crumbs
    if (at < a.start + least || at + least > a.end) return -1;
    Slice b = a;   // the later half keeps the locks
    b.start = at;
    a.end = at;
    slices.insert(slices.begin() + s + 1, b);
    changed();
    return s + 1;
}

void Slicer::join(int s)
{
    if (s < 0 || s + 1 >= count()) return;
    slices[static_cast<std::size_t>(s)].end = slices[static_cast<std::size_t>(s + 1)].end;
    slices.erase(slices.begin() + s + 1);
    if (kit.chromaticSlice >= count()) kit.chromaticSlice = count() - 1;
    changed();
}

void Slicer::move(int s, std::size_t frame)
{
    if (s <= 0 || s >= count()) return;
    const std::uint32_t least = std::max(1u, sampleRate / 100);
    Slice& prev = slices[static_cast<std::size_t>(s - 1)];
    Slice& cur = slices[static_cast<std::size_t>(s)];
    if (prev.start + least * 2 > cur.end) return;
    const std::uint32_t at = std::clamp(static_cast<std::uint32_t>(frame), prev.start + least, cur.end - least);
    if (at == cur.start) return;
    prev.end = cur.start = at;
    changed();
}

void Slicer::clear()
{
    if (empty()) return;
    Slice first = slices.empty() ? fresh(0, 0) : slices.front();
    first.start = 0;
    first.end = static_cast<std::uint32_t>(frames());
    slices.assign(1, first);
    kit.chromaticSlice = 0;
    changed();
}

void Slicer::chopEqual(int parts)
{
    if (empty()) return;
    clear();
    parts = std::clamp(parts, 1, cell::maxSlices);
    const std::size_t n = frames();
    for (int k = 1; k < parts; ++k) cut(zeroCrossing(n * static_cast<std::size_t>(k) / static_cast<std::size_t>(parts)));
}

void Slicer::chopTransients(float sensitivity)
{
    if (empty()) return;
    clear();
    for (std::size_t at : loopfiles::onsets(sample->left, sample->right, sampleRate, sensitivity)) cut(at);
}

void Slicer::chopGrid(double beatsEach)
{
    if (empty() || beats() <= 0.0 || beatsEach <= 0.0) return;
    clear();
    const double per = static_cast<double>(frames()) / beats() * beatsEach;
    for (double at = per; at < static_cast<double>(frames()) - 1.0; at += per) cut(zeroCrossing(static_cast<std::size_t>(std::lround(at))));
}

std::size_t Slicer::zeroCrossing(std::size_t frame) const
{
    if (empty()) return frame;
    const auto& l = sample->left;
    const std::size_t reach = sampleRate / 500, n = l.size();
    for (std::size_t d = 0; d <= reach; ++d) {
        for (const std::size_t at : {frame + d, frame >= d ? frame - d : frame}) {
            if (at == 0 || at >= n) continue;
            if ((l[at - 1] <= 0.0f) != (l[at] <= 0.0f)) return at;
        }
    }
    return frame;
}

float Slicer::value(int s, int field) const
{
    if (s < 0 || s >= count()) return kit.value[field];
    const Slice& sl = slice(s);
    return (sl.lock >> field) & 1u ? sl.value[field] : kit.value[field];
}

void Slicer::set(int s, int field, float v)
{
    const cell::SliceFieldSpec& f = cell::sliceField(field);
    v = std::clamp(v, f.min, f.max);
    if (f.options > 0) v = std::round(v);
    if (s < 0 || s >= count()) {
        kit.value[field] = v;
    } else {
        Slice& sl = slices[static_cast<std::size_t>(s)];
        sl.value[field] = v;
        sl.lock |= 1u << field;
    }
    changed();
}

void Slicer::unlock(int s, int field)
{
    if (s < 0 || s >= count()) return;
    slices[static_cast<std::size_t>(s)].lock &= ~(1u << field);
    changed();
}

void Slicer::unlockAll(int s)
{
    if (s < 0 || s >= count()) return;
    slices[static_cast<std::size_t>(s)].lock = 0;
    changed();
}

void Slicer::setBaseNote(int n)
{
    kit.baseNote = std::clamp(n, 0, 127);
    changed();
}

void Slicer::setChromatic(bool on, int s)
{
    kit.keyMode = on ? cell::keysChromatic : cell::keysSlices;
    kit.chromaticSlice = std::clamp(s, 0, std::max(0, count() - 1));
    changed();
}

void Slicer::setGain(float g)
{
    kit.gain = std::clamp(g, 0.0f, 4.0f);
    changed();
}

void Slicer::setVelocity(float v)
{
    kit.velocity = std::clamp(v, 0.0f, 1.0f);
    changed();
}

int Slicer::noteOf(int s) const
{
    if (chromatic()) return s == kit.chromaticSlice ? kit.baseNote : -1;
    const int n = kit.baseNote + s;
    return n >= 0 && n <= 127 ? n : -1;
}

void Slicer::play(int s, bool down)
{
    const int n = noteOf(s);
    if (n < 0) return;
    if (down) cell.noteOn(n, 110);
    else cell.noteOff(n);
}

void Slicer::audition(bool on)
{
    if (on) cell.audition();
    else cell.stopAudition();
}

double Slicer::auditionFrame() const
{
    const auto* port = static_cast<const cell::SlicerPort*>(cell.extra());
    if (!port || empty()) return -1.0;
    const float at = port->auditionAt.load(std::memory_order_relaxed);
    return at < 0.0f ? -1.0 : static_cast<double>(at) * static_cast<double>(frames());
}

void Slicer::voices(std::array<int, cell::slicerVoices>& slice, std::array<double, cell::slicerVoices>& frame) const
{
    slice.fill(-1);
    frame.fill(0.0);
    const auto* port = static_cast<const cell::SlicerPort*>(cell.extra());
    if (!port || empty()) return;
    for (int k = 0; k < cell::slicerVoices; ++k) {
        const float at = port->voiceAt[k].load(std::memory_order_relaxed);
        if (at < 0.0f) continue;
        slice[static_cast<std::size_t>(k)] = port->voiceSlice[k].load(std::memory_order_relaxed);
        frame[static_cast<std::size_t>(k)] = static_cast<double>(at) * static_cast<double>(frames());
    }
}

void Slicer::publishKit(cell::SlicerPort& port, std::uint32_t inBank)
{
    bank = inBank;
    kit.bank = inBank;
    kit.frames = static_cast<std::uint32_t>(frames());
    kit.rate = sampleRate;
    kit.beats = static_cast<float>(beats());
    kit.sliceCount = static_cast<std::uint32_t>(std::min<std::size_t>(slices.size(), cell::maxSlices));
    for (std::uint32_t s = 0; s < kit.sliceCount; ++s) kit.slice[s] = slices[s];
    const std::uint32_t seq = port.kitSeq.load(std::memory_order_relaxed);
    port.kitSeq.store(seq + 1, std::memory_order_relaxed);   // odd: being written
    std::atomic_thread_fence(std::memory_order_release);
    std::memcpy(static_cast<void*>(&port.kit), static_cast<const void*>(&kit), sizeof(cell::Kit));
    port.kitSeq.store(seq + 2, std::memory_order_release);
    kitDirty = false;
}

void Slicer::poll()
{
    cell.control(cell::ctlOn, empty() ? 0.0f : 1.0f);   // it runs while it has a sample
    auto* port = static_cast<cell::SlicerPort*>(cell.extra());
    if (!port) return;
    const auto writeSample = [&](std::uint32_t b) {
        const std::size_t n = frames();
        if (n > 0) {
            std::memcpy(port->bank[b][0], sample->left.data(), n * sizeof(float));
            std::memcpy(port->bank[b][1], sample->right.data(), n * sizeof(float));
        }
        sampleDirty = false;
        publishKit(*port, b);
    };
    if (port != wroteTo) {   // new memory: the sample into bank 0, nothing reads it yet; nothing playing
        wroteTo = port;
        for (int v = 0; v < cell::slicerVoices; ++v) port->voiceAt[v].store(-1.0f), port->voiceSlice[v].store(-1);
        port->auditionAt.store(-1.0f);
        writeSample(0);
        return;
    }
    if (sampleDirty) {
        // into the bank the cell is not reading - nor the one the last kit named, should it
        // not have taken that yet
        const std::uint32_t other = 1u - bank;
        const std::uint32_t reading = port->reading.load(std::memory_order_acquire);
        const bool caughtUp = port->kitTaken.load(std::memory_order_acquire) == port->kitSeq.load(std::memory_order_relaxed);
        if (reading != other + 1 && (caughtUp || !cell.cell() || !cell.cell()->live())) writeSample(other);
        return;
    }
    if (kitDirty) publishKit(*port, bank);
}

bool Slicer::save(const std::string& dir, std::string& error, bool withSample) const
{
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(dir, ec);
    nlohmann::json j;
    j["name"] = sample ? sample->name : "";
    j["beats"] = beats();
    j["rate"] = sampleRate;
    j["baseNote"] = kit.baseNote;
    j["chromatic"] = chromatic();
    j["chromaticSlice"] = kit.chromaticSlice;
    j["gain"] = kit.gain;
    j["velocity"] = kit.velocity;
    for (int f = 0; f < cell::sfFieldCount; ++f) j["sample"][cell::sliceField(f).id] = kit.value[f];
    j["slices"] = nlohmann::json::array();
    for (const Slice& s : slices) {
        nlohmann::json o;
        o["start"] = s.start;
        o["end"] = s.end;
        for (int f = 0; f < cell::sfFieldCount; ++f)
            if ((s.lock >> f) & 1u) o["locked"][cell::sliceField(f).id] = s.value[f];
        j["slices"].push_back(o);
    }
    const std::string tmp = (fs::path(dir) / "kit.json.tmp").string();
    {
        std::ofstream out(tmp);
        out << j.dump(1);
        if (!out) {
            error = "cannot write " + tmp;
            return false;
        }
    }
    if (withSample && sample && !loopfiles::writeWav((fs::path(dir) / "sample.wav").string(), sampleRate, sample->left, sample->right)) {
        error = "cannot write the sample";
        return false;
    }
    fs::rename(tmp, fs::path(dir) / "kit.json", ec);
    if (ec) {
        error = ec.message();
        return false;
    }
    return true;
}

bool Slicer::load(const std::string& dir, unsigned int rate, std::string& error)
{
    namespace fs = std::filesystem;
    std::ifstream in(fs::path(dir) / "kit.json");
    if (!in) {
        error = "no kit in " + dir;
        return false;
    }
    try {
        const nlohmann::json j = nlohmann::json::parse(in);
        std::vector<float> l, r;
        if (!loopfiles::readWav((fs::path(dir) / "sample.wav").string(), rate, l, r, error)) return false;
        Looper::Loop loop;
        loop.left = std::move(l);
        loop.right = std::move(r);
        loop.beats = j.value("beats", 4.0);
        loop.name = j.value("name", std::string("KIT"));
        defaults();
        load(loop, rate);
        const double scale = static_cast<double>(rate) / std::max(1u, j.value("rate", rate));   // frames at another rate
        kit.baseNote = j.value("baseNote", 36);
        kit.keyMode = j.value("chromatic", false) ? cell::keysChromatic : cell::keysSlices;
        kit.gain = j.value("gain", 1.0f);
        kit.velocity = j.value("velocity", 0.7f);
        if (j.contains("sample"))
            for (int f = 0; f < cell::sfFieldCount; ++f) kit.value[f] = j["sample"].value(cell::sliceField(f).id, kit.value[f]);
        slices.clear();
        const std::uint32_t n = static_cast<std::uint32_t>(frames());
        for (const auto& o : j.value("slices", nlohmann::json::array())) {
            if (static_cast<int>(slices.size()) >= cell::maxSlices) break;
            Slice s = fresh(std::min(n, static_cast<std::uint32_t>(o.value("start", 0u) * scale)), std::min(n, static_cast<std::uint32_t>(o.value("end", 0u) * scale)));
            if (o.contains("locked"))
                for (int f = 0; f < cell::sfFieldCount; ++f)
                    if (o["locked"].contains(cell::sliceField(f).id)) {
                        s.value[f] = o["locked"][cell::sliceField(f).id].get<float>();
                        s.lock |= 1u << f;
                    }
            slices.push_back(s);
        }
        // end to end over the whole sample, whatever the file said
        if (slices.empty()) slices.push_back(fresh(0, n));
        slices.front().start = 0;
        for (std::size_t s = 1; s < slices.size(); ++s) slices[s].start = slices[s - 1].end;
        slices.back().end = n;
        slices.erase(std::remove_if(slices.begin(), slices.end(), [](const Slice& s) { return s.end <= s.start; }), slices.end());
        if (slices.empty()) slices.push_back(fresh(0, n));
        kit.chromaticSlice = std::clamp(j.value("chromaticSlice", 0), 0, count() - 1);
        changed();
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}
