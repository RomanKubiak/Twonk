// The US-16x08's DSP, measured: one input channel of two recordings (flat, then with a setting)
// compared as averaged spectra (white noise in).
//
//   analyse rms  TAKE.wav CH            the channel's rms, dBFS
//   analyse eq   FLAT.wav TAKE.wav CH   the gain curve: its peak (or shelf), where it is, and
//                                       the -3 dB points around the peak (Q = f0 / bandwidth)
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

namespace {
constexpr int N = 4096;
constexpr double fs = 48000.0;

std::vector<float> channel(const char* path, int ch)
{
    std::ifstream f(path, std::ios::binary);
    std::vector<char> d((std::istreambuf_iterator<char>(f)), {});
    if (d.size() < 44) return {};
    const int chans = *reinterpret_cast<const std::uint16_t*>(&d[22]);
    std::size_t at = 12;   // find "data"
    while (at + 8 <= d.size() && std::memcmp(&d[at], "data", 4) != 0) at += 8 + *reinterpret_cast<const std::uint32_t*>(&d[at + 4]);
    at += 8;
    std::vector<float> out;
    for (std::size_t i = at + static_cast<std::size_t>(ch) * 2; i + 1 < d.size(); i += static_cast<std::size_t>(chans) * 2)
        out.push_back(*reinterpret_cast<const std::int16_t*>(&d[i]) / 32768.0f);
    return out;
}

void fft(std::vector<std::complex<double>>& a)
{
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * M_PI / static_cast<double>(len);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

/// @brief The averaged power spectrum (Welch, Hann, half overlap), skipping the first 0.2 s.
std::vector<double> spectrum(const std::vector<float>& x)
{
    std::vector<double> p(N / 2, 0.0);
    int frames = 0;
    for (std::size_t s = 9600; s + N <= x.size(); s += N / 2, ++frames) {
        std::vector<std::complex<double>> a(N);
        for (int i = 0; i < N; ++i) a[static_cast<std::size_t>(i)] = x[s + static_cast<std::size_t>(i)] * (0.5 - 0.5 * std::cos(2.0 * M_PI * i / (N - 1)));
        fft(a);
        for (int k = 0; k < N / 2; ++k) p[static_cast<std::size_t>(k)] += std::norm(a[static_cast<std::size_t>(k)]);
    }
    for (double& v : p) v /= std::max(1, frames);
    return p;
}

/// @brief The power in a 1/6 octave band around @p f.
double band(const std::vector<double>& p, double f)
{
    const double lo = f / std::pow(2.0, 1.0 / 12.0), hi = f * std::pow(2.0, 1.0 / 12.0);
    double s = 0.0;
    int n = 0;
    for (int k = 1; k < N / 2; ++k) {
        const double fk = k * fs / N;
        if (fk >= lo && fk <= hi) s += p[static_cast<std::size_t>(k)], ++n;
    }
    if (n == 0) {   // narrower than a bin: the nearest
        const int k = static_cast<int>(std::lround(f * N / fs));
        return p[static_cast<std::size_t>(std::clamp(k, 1, N / 2 - 1))];
    }
    return s / n;
}
}  // namespace

int main(int argc, char** argv)
{
    if (argc >= 4 && std::strcmp(argv[1], "rms") == 0) {
        const std::vector<float> x = channel(argv[2], std::atoi(argv[3]));
        double s = 0.0;
        std::size_t n = 0;
        for (std::size_t i = 9600; i < x.size(); ++i) s += x[i] * x[i], ++n;
        std::printf("%.2f\n", 10.0 * std::log10(s / std::max<std::size_t>(1, n) + 1e-20));
        return 0;
    }
    if (argc < 5 || std::strcmp(argv[1], "eq") != 0) {
        std::fprintf(stderr, "usage: analyse rms TAKE CH | analyse eq FLAT TAKE CH\n");
        return 2;
    }
    const int ch = std::atoi(argv[4]);
    const std::vector<double> a = spectrum(channel(argv[2], ch)), b = spectrum(channel(argv[3], ch));
    // the gain at 1/24-octave steps from 20 Hz to 20 kHz
    std::vector<double> f, g;
    for (double x = 20.0; x <= 20000.0; x *= std::pow(2.0, 1.0 / 24.0)) {
        f.push_back(x);
        g.push_back(10.0 * std::log10((band(b, x) + 1e-30) / (band(a, x) + 1e-30)));
    }
    // smooth a little (three points)
    std::vector<double> s = g;
    for (std::size_t i = 1; i + 1 < g.size(); ++i) s[i] = (g[i - 1] + g[i] + g[i + 1]) / 3.0;
    std::size_t peak = 0;
    for (std::size_t i = 0; i < s.size(); ++i)
        if (std::fabs(s[i]) > std::fabs(s[peak])) peak = i;
    const double top = s[peak];
    // the -3 dB points (from the peak's level) either side, and the half-gain points (a shelf's corner)
    auto cross = [&](double level, int dir) {
        for (long i = static_cast<long>(peak); i >= 0 && i < static_cast<long>(s.size()); i += dir)
            if ((top > 0 && s[static_cast<std::size_t>(i)] < level) || (top < 0 && s[static_cast<std::size_t>(i)] > level)) return f[static_cast<std::size_t>(i)];
        return 0.0;
    };
    const double lo3 = cross(top > 0 ? top - 3.0 : top + 3.0, -1), hi3 = cross(top > 0 ? top - 3.0 : top + 3.0, +1);
    const double loHalf = cross(top * 0.5, -1), hiHalf = cross(top * 0.5, +1);
    const double q = lo3 > 0 && hi3 > 0 ? f[peak] / (hi3 - lo3) : 0.0;
    std::printf("peak %+.1f dB at %.0f Hz  -3dB %.0f..%.0f Hz (Q %.2f)  half-gain %.0f..%.0f Hz  edges %+.1f / %+.1f dB\n", top, f[peak], lo3, hi3, q,
                loHalf, hiHalf, s[2], s[s.size() - 3]);
    return 0;
}
