#include "LoopFiles.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

/// @file LoopFiles.cpp
/// @brief Loops from and to WAV files, racks on disk, and the hits in a loop: see LoopFiles.hpp.

namespace loopfiles {

namespace fs = std::filesystem;

namespace {

constexpr double pi = 3.14159265358979323846;

/// @brief An in-place radix-2 FFT of @p a (its size a power of two).
void fft(std::vector<std::complex<float>>& a)
{
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {   // bit reversal
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * pi / static_cast<double>(len);
        const std::complex<float> wl(static_cast<float>(std::cos(ang)), static_cast<float>(std::sin(ang)));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

/// @brief @p in (at @p from Hz) at @p to Hz: a windowed sinc (Lanczos, 16 taps a side), its
///        cutoff below the lower Nyquist.
std::vector<float> resample(const std::vector<float>& in, double from, double to)
{
    if (in.empty() || from == to) return in;
    const double ratio = to / from, cutoff = std::min(1.0, ratio);
    constexpr int taps = 16;
    const std::size_t outN = static_cast<std::size_t>(std::llround(static_cast<double>(in.size()) * ratio));
    std::vector<float> out(outN);
    const double reach = taps / cutoff;
    for (std::size_t o = 0; o < outN; ++o) {
        const double centre = static_cast<double>(o) / ratio;
        const long first = static_cast<long>(std::ceil(centre - reach)), last = static_cast<long>(std::floor(centre + reach));
        double acc = 0.0, wsum = 0.0;
        for (long i = std::max(0L, first); i <= std::min(static_cast<long>(in.size()) - 1, last); ++i) {
            const double x = (static_cast<double>(i) - centre) * cutoff;
            const double sinc = x == 0.0 ? 1.0 : std::sin(pi * x) / (pi * x);
            const double win = std::fabs(x) < taps ? (x == 0.0 ? 1.0 : std::sin(pi * x / taps) / (pi * x / taps)) : 0.0;
            const double w = sinc * win;
            acc += w * in[static_cast<std::size_t>(i)];
            wsum += w;
        }
        out[o] = static_cast<float>(wsum != 0.0 ? acc / wsum : 0.0);
    }
    return out;
}

std::uint32_t le32(const unsigned char* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24; }
std::uint16_t le16(const unsigned char* p) { return static_cast<std::uint16_t>(p[0] | p[1] << 8); }

}  // namespace

// --- rhythm -----------------------------------------------------------------------------------

std::vector<std::size_t> onsets(const std::vector<float>& left, const std::vector<float>& right, unsigned int rate, float sensitivity)
{
    constexpr std::size_t n = 1024, hop = 256;
    const std::size_t total = std::min(left.size(), right.size());
    std::vector<std::size_t> found;
    if (total < n || rate == 0) return found;
    std::vector<float> mono(total);
    for (std::size_t i = 0; i < total; ++i) mono[i] = 0.5f * (left[i] + right[i]);

    // the flux: how much the log spectrum rose since the last frame, summed over the bins
    std::vector<float> window(n), prev(n / 2, 0.0f), flux;
    for (std::size_t i = 0; i < n; ++i) window[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * pi * static_cast<double>(i) / (n - 1)));
    std::vector<std::complex<float>> buf(n);
    for (std::size_t at = 0; at + n <= total; at += hop) {
        for (std::size_t i = 0; i < n; ++i) buf[i] = {mono[at + i] * window[i], 0.0f};
        fft(buf);
        float rise = 0.0f;
        for (std::size_t k = 1; k < n / 2; ++k) {
            const float mag = std::log1p(100.0f * std::abs(buf[k]));
            rise += std::max(0.0f, mag - prev[k]);
            prev[k] = mag;
        }
        flux.push_back(at == 0 ? 0.0f : rise);
    }
    const float top = *std::max_element(flux.begin(), flux.end());
    if (top <= 0.0f) return found;
    // a peak counts when it stands over the local mean by a margin the sensitivity sets
    const float s = std::clamp(sensitivity, 0.0f, 1.0f);
    const float mult = 1.0f + (1.0f - s) * 1.6f, base = (0.02f + (1.0f - s) * 0.14f) * top;
    const std::size_t minGap = std::max<std::size_t>(1, static_cast<std::size_t>(0.06 * rate / hop));   // 60 ms between hits
    std::size_t lastPeak = 0;
    bool any = false;
    for (std::size_t f = 1; f + 1 < flux.size(); ++f) {
        double mean = 0.0;
        int count = 0;
        for (std::size_t g = f >= 8 ? f - 8 : 0; g <= std::min(flux.size() - 1, f + 8); ++g) mean += flux[g], ++count;
        mean /= count;
        bool peak = flux[f] > mult * static_cast<float>(mean) + base;
        for (std::size_t g = f >= 3 ? f - 3 : 0; peak && g <= std::min(flux.size() - 1, f + 3); ++g)
            if (flux[g] > flux[f]) peak = false;
        if (!peak || (any && f - lastPeak < minGap)) continue;
        lastPeak = f, any = true;
        // where the attack starts: from the loudest sample in the frame back while the envelope
        // is still over a sixth of it, then back to a zero crossing
        const std::size_t from = f * hop, to = std::min(total, from + n);
        std::size_t loud = from;
        for (std::size_t i = from; i < to; ++i)
            if (std::fabs(mono[i]) > std::fabs(mono[loud])) loud = i;
        const float peakLevel = std::fabs(mono[loud]);
        float env = peakLevel;
        std::size_t start = loud;
        const std::size_t floor = from >= hop * 2 ? from - hop * 2 : 0;
        while (start > floor) {
            env = 0.97f * env + 0.03f * std::fabs(mono[start - 1]);
            if (env < peakLevel / 6.0f) break;
            --start;
        }
        for (std::size_t back = 0; back < 64 && start > 0; ++back, --start)
            if ((mono[start - 1] <= 0.0f) != (mono[start] <= 0.0f)) break;
        if (start < static_cast<std::size_t>(0.01 * rate)) continue;
        if (!found.empty() && start <= found.back() + static_cast<std::size_t>(0.03 * rate)) continue;
        found.push_back(start);
    }
    return found;
}

std::size_t snap(const std::vector<std::size_t>& marks, std::size_t frame, std::size_t reach)
{
    std::size_t best = frame, dist = reach + 1;
    for (std::size_t m : marks) {
        const std::size_t d = m > frame ? m - frame : frame - m;
        if (d < dist) dist = d, best = m;
    }
    return best;
}

std::vector<std::size_t> grid(const Looper::Loop& loop, double beatsEach)
{
    std::vector<std::size_t> out;
    if (loop.beats <= 0.0 || beatsEach <= 0.0 || loop.frames() == 0) return out;
    // on the transport's grid: a slice in place starts where its start beat is, not on a beat
    const double offset = std::fmod(loop.start, beatsEach);
    for (double b = offset > 1e-9 ? beatsEach - offset : 0.0; b < loop.beats - 1e-9; b += beatsEach)
        if (b > 1e-9) out.push_back(static_cast<std::size_t>(std::llround(b / loop.beats * static_cast<double>(loop.frames()))));
    return out;
}

// --- audio files ------------------------------------------------------------------------------

bool readWav(const std::string& path, unsigned int rate, std::vector<float>& left, std::vector<float>& right, std::string& error)
{
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) { error = "not a file: " + path; return false; }   // a folder opens, then throws on read
    std::ifstream f(path, std::ios::binary);
    if (!f) { error = "cannot read " + path; return false; }
    std::vector<unsigned char> data;
    try {
        data.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    } catch (const std::exception&) {
        error = "cannot read " + path;
        return false;
    }
    if (data.size() < 12 || std::memcmp(data.data(), "RIFF", 4) != 0 || std::memcmp(data.data() + 8, "WAVE", 4) != 0) {
        error = "not a WAV file";
        return false;
    }
    int format = 0, channels = 0, bits = 0;
    std::uint32_t fileRate = 0;
    const unsigned char* samples = nullptr;
    std::size_t bytes = 0;
    for (std::size_t at = 12; at + 8 <= data.size();) {
        const std::uint32_t size = le32(data.data() + at + 4);
        const unsigned char* body = data.data() + at + 8;
        const std::size_t avail = std::min<std::size_t>(size, data.size() - at - 8);
        if (std::memcmp(data.data() + at, "fmt ", 4) == 0 && avail >= 16) {
            format = le16(body), channels = le16(body + 2), fileRate = le32(body + 4), bits = le16(body + 14);
            if (format == 0xFFFE && avail >= 26) format = le16(body + 24);   // WAVE_FORMAT_EXTENSIBLE: its sub-format
        } else if (std::memcmp(data.data() + at, "data", 4) == 0) {
            samples = body, bytes = avail;
        }
        at += 8 + size + (size & 1);
    }
    if (!samples || channels <= 0 || fileRate == 0 || (format != 1 && format != 3)) {
        error = "unsupported WAV (PCM or float only)";
        return false;
    }
    const int width = bits / 8;
    if (width <= 0 || (format == 1 && (bits != 8 && bits != 16 && bits != 24 && bits != 32)) || (format == 3 && bits != 32 && bits != 64)) {
        error = "unsupported sample size";
        return false;
    }
    const std::size_t frames = bytes / static_cast<std::size_t>(width * channels);
    left.assign(frames, 0.0f), right.assign(frames, 0.0f);
    const auto sample = [&](const unsigned char* p) -> float {
        if (format == 3) {
            if (bits == 32) { float v; std::memcpy(&v, p, 4); return v; }
            double v;
            std::memcpy(&v, p, 8);
            return static_cast<float>(v);
        }
        switch (bits) {
        case 8: return (static_cast<float>(p[0]) - 128.0f) / 128.0f;
        case 16: return static_cast<float>(static_cast<std::int16_t>(le16(p))) / 32768.0f;
        case 24: return static_cast<float>(static_cast<std::int32_t>(static_cast<std::uint32_t>(p[0] << 8 | p[1] << 16 | p[2] << 24)) >> 8) / 8388608.0f;
        default: return static_cast<float>(static_cast<std::int32_t>(le32(p))) / 2147483648.0f;
        }
    };
    for (std::size_t i = 0; i < frames; ++i) {
        const unsigned char* p = samples + i * static_cast<std::size_t>(width * channels);
        left[i] = sample(p);
        right[i] = channels > 1 ? sample(p + width) : left[i];
    }
    if (fileRate != rate) {
        left = resample(left, fileRate, rate);
        right = resample(right, fileRate, rate);
    }
    return true;
}

bool writeWav(const std::string& path, unsigned int rate, const std::vector<float>& left, const std::vector<float>& right)
{
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    const std::uint32_t frames = static_cast<std::uint32_t>(std::min(left.size(), right.size()));
    const std::uint32_t dataBytes = frames * 8;
    const auto u32 = [&](std::uint32_t v) { const unsigned char b[4] = {static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8), static_cast<unsigned char>(v >> 16), static_cast<unsigned char>(v >> 24)}; f.write(reinterpret_cast<const char*>(b), 4); };
    const auto u16 = [&](std::uint16_t v) { const unsigned char b[2] = {static_cast<unsigned char>(v), static_cast<unsigned char>(v >> 8)}; f.write(reinterpret_cast<const char*>(b), 2); };
    f.write("RIFF", 4); u32(36 + dataBytes); f.write("WAVE", 4);
    f.write("fmt ", 4); u32(16); u16(3); u16(2); u32(rate); u32(rate * 8); u16(8); u16(32);   // IEEE float, stereo
    f.write("data", 4); u32(dataBytes);
    for (std::uint32_t i = 0; i < frames; ++i) {
        f.write(reinterpret_cast<const char*>(&left[i]), 4);
        f.write(reinterpret_cast<const char*>(&right[i]), 4);
    }
    return static_cast<bool>(f);
}

Looper::LoopPtr loadLoop(const std::string& path, unsigned int rate, double bpm, std::string& error)
{
    auto loop = std::make_shared<Looper::Loop>();
    if (!readWav(path, rate, loop->left, loop->right, error)) return nullptr;
    if (loop->frames() < 64) { error = "too short"; return nullptr; }
    const double beats = static_cast<double>(loop->frames()) / rate * std::max(20.0, bpm) / 60.0;
    loop->beats = beats >= 1.0 ? std::max(1.0, std::round(beats)) : std::max(0.25, std::round(beats * 4.0) / 4.0);
    loop->name = fs::path(path).stem().string();
    loop->computePeaks();
    return loop;
}

std::vector<std::string> audioFiles(const std::string& dir)
{
    std::vector<std::string> out;
    std::error_code ec;
    const auto isWav = [](const fs::path& p) {
        std::string e = p.extension().string();
        std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return e == ".wav";
    };
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (e.is_regular_file(ec) && isWav(e.path())) out.push_back(e.path().string());
        else if (e.is_directory(ec) && e.path().filename() != "racks")
            for (const auto& g : fs::directory_iterator(e.path(), ec))
                if (g.is_regular_file(ec) && isWav(g.path())) out.push_back(g.path().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

// --- racks ------------------------------------------------------------------------------------

bool saveRack(const std::vector<Looper::LoopPtr>& loops, const std::string& dir, unsigned int rate, std::string& error)
{
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) { error = "cannot make " + dir; return false; }
    std::ofstream list(fs::path(dir) / "rack.txt");
    if (!list) { error = "cannot write " + dir; return false; }
    list << "twonk-rack 1\n";
    for (std::size_t i = 0; i < loops.size(); ++i) {
        const Looper::Loop& l = *loops[i];
        const std::string file = "loop" + std::to_string(i + 1) + ".wav";
        if (!writeWav((fs::path(dir) / file).string(), rate, l.left, l.right)) { error = "cannot write " + file; return false; }
        const Looper::TapeSettings& t = *l.tape;
        list << "loop file=" << file << " beats=" << l.beats << " period=" << l.period << " start=" << l.start << " playing=" << (l.playing ? 1 : 0)
             << " tape=" << t.mode.load() << " wow=" << t.wow.load() << " flutter=" << t.flutter.load() << " age=" << t.age.load()
             << " saturation=" << t.saturation.load() << " hiss=" << t.hiss.load() << " dropouts=" << t.dropouts.load()
             << " pitch=" << t.varispeed.load() << " name=" << l.name << "\n";
    }
    return static_cast<bool>(list);
}

std::vector<Looper::LoopPtr> loadRack(const std::string& dir, unsigned int rate, std::string& error)
{
    std::vector<Looper::LoopPtr> loops;
    std::ifstream list(fs::path(dir) / "rack.txt");
    if (!list) { error = "no rack.txt in " + dir; return loops; }
    std::string line;
    std::getline(list, line);
    if (line.rfind("twonk-rack", 0) != 0 && line.rfind("groovecan-rack", 0) != 0) {   // (racks saved before the rename to Twonk)
        error = "not a rack";
        return loops;
    }
    while (std::getline(list, line)) {
        if (line.rfind("loop ", 0) != 0) continue;
        auto loop = std::make_shared<Looper::Loop>();
        std::string file;
        const std::size_t nameAt = line.find(" name=");
        if (nameAt != std::string::npos) loop->name = line.substr(nameAt + 6);
        std::istringstream fields(line.substr(5, nameAt == std::string::npos ? std::string::npos : nameAt - 5));
        std::string field;
        while (fields >> field) {
            const std::size_t eq = field.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = field.substr(0, eq), value = field.substr(eq + 1);
            const double v = std::atof(value.c_str());
            if (key == "file") file = value;
            else if (key == "beats") loop->beats = v;
            else if (key == "period") loop->period = v;
            else if (key == "start") loop->start = v;
            else if (key == "playing") loop->playing = v != 0.0;
            else if (key == "tape") loop->tape->mode.store(static_cast<int>(v));
            else if (key == "wow") loop->tape->wow.store(static_cast<float>(v));
            else if (key == "flutter") loop->tape->flutter.store(static_cast<float>(v));
            else if (key == "age") loop->tape->age.store(static_cast<float>(v));
            else if (key == "saturation") loop->tape->saturation.store(static_cast<float>(v));
            else if (key == "hiss") loop->tape->hiss.store(static_cast<float>(v));
            else if (key == "dropouts") loop->tape->dropouts.store(static_cast<float>(v));
            else if (key == "pitch") loop->tape->varispeed.store(static_cast<float>(v));
        }
        if (file.empty() || file.find('/') != std::string::npos || file.find("..") != std::string::npos) continue;   // only files beside rack.txt
        std::string why;
        if (!readWav((fs::path(dir) / file).string(), rate, loop->left, loop->right, why)) {
            error = file + ": " + why;
            continue;
        }
        loop->computePeaks();
        loops.push_back(loop);
    }
    return loops;
}

std::vector<std::string> savedRacks(const std::string& root)
{
    std::vector<std::pair<fs::file_time_type, std::string>> found;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(root, ec))
        if (e.is_directory(ec) && fs::exists(e.path() / "rack.txt", ec))
            found.push_back({fs::last_write_time(e.path() / "rack.txt", ec), e.path().string()});
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<std::string> out;
    for (auto& f : found) out.push_back(f.second);
    return out;
}

}  // namespace loopfiles
