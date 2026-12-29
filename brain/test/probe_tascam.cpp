// On the core: find the US-16x08, send it the state, and print the meters' peaks for a few seconds.
#include "MIXER/Tascam.hpp"
#include <chrono>
#include <cstdio>
#include <thread>
int main(int argc, char** argv)
{
    const int seconds = argc > 1 ? std::atoi(argv[1]) : 3;
    Tascam t;
    t.start();
    float peak[34] = {};
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
        for (int i = 0; i < 18; ++i) peak[i] = std::max(peak[i], t.meter(i));
        for (int c = 0; c < 16; ++c) peak[18 + c] = std::max(peak[18 + c], t.reduction(c));
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::printf("present %d card %d\nlevels:", t.present(), t.cardIndex());
    for (int i = 0; i < 18; ++i) std::printf(" %.3f", static_cast<double>(peak[i]));
    std::printf("\nreduction:");
    for (int i = 18; i < 34; ++i) std::printf(" %.3f", static_cast<double>(peak[i]));
    std::printf("\n");
    t.stop();
}
