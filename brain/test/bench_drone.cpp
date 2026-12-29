// The drone's worst case on the bench: SIZE and DENSITY at the top, the pool full. Not a test.
#include "DRONE/Drone.hpp"
#include "LOOP/Looper.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

int main()
{
    const unsigned int rate = 48000;
    auto loop = std::make_shared<Looper::Loop>();
    loop->left.resize(rate * 4);
    for (std::size_t i = 0; i < loop->left.size(); ++i) loop->left[i] = 0.3f * std::sin(0.01f * static_cast<float>(i));
    loop->right = loop->left;
    loop->beats = 8.0;
    Drone d;
    d.prepare(rate);
    d.setSource(Drone::fromLoop(loop, 2048, rate));
    d.on = true;
    d.setValue(Drone::size, 1.0f);
    d.setValue(Drone::density, 1.0f);
    d.setValue(Drone::scatter, 0.6f);
    std::vector<float> l(256), r(256);
    for (int i = 0; i < 400; ++i) d.render(l.data(), r.data(), 256, 0.0, 0.0, false);   // fill the pool
    const auto t0 = std::chrono::steady_clock::now();
    const int blocks = 48000 * 5 / 256;
    for (int i = 0; i < blocks; ++i) d.render(l.data(), r.data(), 256, 0.0, 0.0, false);
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("worst case: %.1f %% of one core (%.1f ms per second of audio)\n", s / 5.0 * 100.0, s / 5.0 * 1000.0);
}
