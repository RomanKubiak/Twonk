#include "App.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

void printUsage(const char* program)
{
    std::printf("usage: %s [options]\n"
                "  --fullscreen            fill the display (KMS/DRM on the Pi: SDL_VIDEODRIVER=kmsdrm)\n"
                "  --size WxH              window size, default 800x480\n"
                "  --debug-input           log touch events\n"
                "  --screenshot FILE.bmp   render headless, save one frame and exit\n"
                "  --frames N              frames before the screenshot, default 90\n"
                "  --play                  start the transport at launch\n"
                "  --expand N              open the properties of track N (0-based)\n"
                "  --view NAME             start on a view (sequencer, sampler, synth, mixer, settings)\n",
                program);
}

}

int main(int argc, char** argv)
{
    // logs go to a file when started in the background; keep them line by line
    std::setvbuf(stdout, nullptr, _IOLBF, 0);

    App::Options options;
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        const bool hasValue = i + 1 < argc;
        if (std::strcmp(arg, "--fullscreen") == 0) {
            options.fullscreen = true;
        } else if (std::strcmp(arg, "--size") == 0 && hasValue) {
            if (std::sscanf(argv[++i], "%dx%d", &options.width, &options.height) != 2) {
                printUsage(argv[0]);
                return 2;
            }
        } else if (std::strcmp(arg, "--debug-input") == 0) {
            options.debugInput = true;
        } else if (std::strcmp(arg, "--screenshot") == 0 && hasValue) {
            options.screenshotPath = argv[++i];
        } else if (std::strcmp(arg, "--frames") == 0 && hasValue) {
            options.screenshotFrames = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--play") == 0) {
            options.startPlaying = true;
        } else if (std::strcmp(arg, "--expand") == 0 && hasValue) {
            options.expandTrack = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--view") == 0 && hasValue) {
            options.view = argv[++i];
        } else {
            printUsage(argv[0]);
            return std::strcmp(arg, "--help") == 0 ? 0 : 2;
        }
    }

    App app(options);
    return app.run();
}
