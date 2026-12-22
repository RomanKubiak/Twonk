#include "CellHost.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>
int main(int argc, char** argv)
{
    const unsigned rate = argc > 1 ? atoi(argv[1]) : 44100;
    const unsigned frames = argc > 2 ? atoi(argv[2]) : 256;
    const int mode = argc > 3 ? atoi(argv[3]) : 0;
    const float amp = argc > 4 ? atof(argv[4]) : 0.3f;
    for (int m = 0; m < 4; ++m) {
        CellHost host{"metasonix", "./metasonix_test", 0};
        host.setSampleRate(rate);
        for (int i = 0; i < 2000 && !host.live(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        host.setSynchronous(true);
        host.setParam(0, host.paramIndex("model"), (float)m);
        std::vector<float> l(frames), r(frames);
        double worst = 0, sum = 0; int worstAt = -1;
        long n = 0;
        for (int b = 0; b < 200; ++b) {
            for (unsigned i = 0; i < frames; ++i, ++n) { float x = amp * std::sin(2 * M_PI * 220 * n / rate); if (mode == 1) x = x > 0 ? amp : -amp; if (mode == 2 && n % 1000 == 7) x = NAN; if (mode == 3 && n % 1000 == 7) x = INFINITY; if (mode == 4) x = amp * (2.f * (rand() / (float)RAND_MAX) - 1.f); l[i] = r[i] = b < 100 ? 0.f : x; }
            CellHost::BlockOptions o;
            o.deadlineNs = CellHost::nowNs() + 5000000000LL;
            auto t0 = std::chrono::steady_clock::now();
            bool ok = host.process(0, l.data(), r.data(), frames, {}, o);
            double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            sum += t;
            if (t > worst) worst = t, worstAt = b;
            if (!ok || t > 0.05) printf("  m%d block %d: %.1f ms ok=%d %s\n", m, b, t * 1e3, ok, host.lastEvent().c_str());
        }
        printf("model %d: worst %.1f ms at block %d, mean %.0f%% of real time\n", m, worst * 1e3, worstAt, 100 * sum / (200.0 * frames / rate));
    }
}
