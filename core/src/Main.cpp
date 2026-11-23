#include "Realtime.hpp"
#include "StallWatch.hpp"
#include "App.hpp"

#include <algorithm>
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
                "  --view NAME             start on a view (sampler, drumsynth, synth, mixer, video, settings)\n"
                "  --synthTab N            SYNTH tab: 0 roll, 1 seq, 2 route, 3 vco, 4 lfo, 5 vcf, 6 mix, 7 env, 8 fx\n"
                "  --settings-tab N        SETTINGS tab: 0 audio, 1 midi, 2 control, 3 locations, 4 ui\n"
                "  --dark                  start in the dark theme (for screenshots; the setting is in SETTINGS > UI)\n"
                "  --seq-notes             start with the step sequencer playing the synth\n"
                "  --synth-page N          show page N of the drum synth's properties (0-based)\n"
                "  --effects N             open the mixer effects of track N (0-based; 32-35 = bus A-D; 36 mix; 37 input)\n"
                "  --fx-page N             ... on page N (0 inserts, 1 EQ, 2 compressor, 3 Stardust)\n"
                "  --ui-scale X            UI scale of the main screen (default: from the panel's size)\n"
                "  --set ID=VALUE          set a parameter at launch, e.g. input.fx1.type=6\n"
                "  --add-track KIND        add a track at launch: sampler, drumsynth or midi\n"
                "  --video-edit N          open the modulation editor of shader parameter N (0-based)\n"
                "  --step-menu T:S         open the step menu of track T, step S (0-based)\n"
                "  --autosave-seconds N    how often to autosave the state if it changed, default 30\n"
                "  --session-dir DIR       keep session files in DIR instead of the app's data directory\n"
                "  --dialog open|save      show a session dialog at launch\n"
                "  --fresh                 start empty instead of reloading the last state\n",
                program);
}

}

int main(int argc, char** argv)
{
    // logs go to a file when started in the background; keep them line by line
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    stallwatch::install();   // a crash or a stalled UI thread leaves its stack in the log
    realtime::lockMemory();  // no page faults in the audio callback (needs LimitMEMLOCK)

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
        } else if (std::strcmp(arg, "--effects") == 0 && hasValue) {
            options.effects = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--strip-expand") == 0 && hasValue) {
            options.stripExpand = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--strip-presets") == 0 && hasValue) {
            options.stripPresets = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--loop-demo") == 0) {
            options.loopDemo = true;
        } else if (std::strcmp(arg, "--chip-demo") == 0) {
            options.chipDemo = true;
        } else if (std::strcmp(arg, "--evo-seq") == 0) {
            options.evoSequencer = true;
        } else if (std::strcmp(arg, "--tb-view") == 0 && hasValue) {
            options.tbView = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--ui-scale") == 0 && hasValue) {
            options.uiScale = static_cast<float>(std::atof(argv[++i]));
        } else if (std::strcmp(arg, "--fx-page") == 0 && hasValue) {
            options.effectsPage = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--set") == 0 && hasValue) {
            options.sets.emplace_back(argv[++i]);
        } else if (std::strcmp(arg, "--add-track") == 0 && hasValue) {
            options.addTracks.emplace_back(argv[++i]);
        } else if (std::strcmp(arg, "--synth-page") == 0 && hasValue) {
            options.synthPage = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--synthTab") == 0 && hasValue) {
            options.synthTab = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--dark") == 0) {
            options.dark = true;
        } else if (std::strcmp(arg, "--settings-tab") == 0 && hasValue) {
            options.settingsTab = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--seq-notes") == 0) {
            options.seqNotes = true;
        } else if (std::strcmp(arg, "--video-edit") == 0 && hasValue) {
            options.videoEdit = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--autosave-seconds") == 0 && hasValue) {
            options.autosaveSeconds = std::max(1, std::atoi(argv[++i]));
        } else if (std::strcmp(arg, "--session-dir") == 0 && hasValue) {
            options.sessionDir = argv[++i];
        } else if (std::strcmp(arg, "--dialog") == 0 && hasValue) {
            options.dialog = argv[++i];
        } else if (std::strcmp(arg, "--fresh") == 0) {
            options.fresh = true;
        } else if (std::strcmp(arg, "--step-menu") == 0 && hasValue) {
            if (std::sscanf(argv[++i], "%d:%d", &options.stepMenuTrack, &options.stepMenuStep) != 2) {
                printUsage(argv[0]);
                return 2;
            }
        } else {
            printUsage(argv[0]);
            return std::strcmp(arg, "--help") == 0 ? 0 : 2;
        }
    }

    App app(options);
    return app.run();
}
