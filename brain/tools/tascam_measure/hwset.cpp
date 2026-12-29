// On the core, with the twonk service stopped: the Tascam class's own path (the driver's
// controls, then the HIGH band over usbfs) - every control to its default, then each
// "channel field value" given, e.g.  hwset 8 4 1 13 24 14 15   (IN 9: EQ on, HIGH +12 dB, freq 15)
#include "MIXER/Tascam.hpp"
#include <chrono>
#include <cstdlib>
#include <thread>
int main(int argc, char** argv)
{
    Tascam t;
    for (int i = 1; i + 2 < argc; i += 3)
        t.set(std::atoi(argv[i]), static_cast<Tascam::Field>(std::atoi(argv[i + 1])), std::atoi(argv[i + 2]));
    t.start();
    for (int i = 0; i < 300 && !t.present(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));   // the whole state sent
    t.stop();
}
