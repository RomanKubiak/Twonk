#include "AppParts.hpp"

/// @file AppScreens.cpp
/// @brief The screens: opened, drawn, read; the fonts; screenshots.

App::SecondScreen* App::screenOfTouch(SDL_TouchID device)
{
    const auto known = touchScreens.find(device);
    if (known != touchScreens.end())
        return known->second;
    // the small panel's controller is the QDtech MPI5001, the DSI strip's a Goodix; anything else
    // is the main monitor's
    std::string name;
    for (int i = 0; i < SDL_GetNumTouchDevices(); ++i)
        if (SDL_GetTouchDevice(i) == device && SDL_GetTouchName(i))
            name = SDL_GetTouchName(i);
    const bool small = name.find("QDtech") != std::string::npos || name.find("MPI") != std::string::npos;
    const bool goodix = name.find("Goodix") != std::string::npos;
    SecondScreen* const screen = small && second.window ? &second : goodix && strip.window ? &strip : nullptr;
    std::printf("touch: %s -> %s screen\n", name.empty() ? "?" : name.c_str(), screen ? screen->name : "main");
    return touchScreens[device] = screen;
}

bool App::openScreen(SecondScreen& screen, int display, const char* name, screens::Size size)
{
    screen.name = name;
    SDL_Rect bounds{0, 0, size.w, size.h};
    Uint32 flags = SDL_WINDOW_ALLOW_HIGHDPI;
    if (size.w == 0) {
        SDL_GetDisplayBounds(display, &bounds);
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
    screen.window = SDL_CreateWindow((std::string("twonk ") + name).c_str(), SDL_WINDOWPOS_CENTERED_DISPLAY(display),
                                     SDL_WINDOWPOS_CENTERED_DISPLAY(display), bounds.w, bounds.h, flags);
    if (!screen.window) {
        std::fprintf(stderr, "%s screen: %s\n", name, SDL_GetError());
        return false;
    }
    // no vsync here: the main screen paces the frames, and waiting for two displays' blanks in
    // turn could halve the rate
    screen.renderer = SDL_CreateRenderer(screen.window, -1, 0);
    if (!screen.renderer) {
        std::fprintf(stderr, "%s screen: %s\n", name, SDL_GetError());
        closeScreen(screen);
        return false;
    }
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(screen.renderer, &w, &h);
    screen.turn = screens::Turn{0, {w, h}};
    if (&screen == &strip) {
        // laid out 1920x480 whichever way it scans; 400 design pixels high, which is the small
        // panel's size of everything on the 8.8" one (a button 4.6 mm on both)
        screen.turn.degrees = h > w ? 90 : 0;   // or the other way up: applyPrefs
        screen.scale = static_cast<float>(std::min(w, h)) / 400.0f;
    } else {
        screen.scale = uiScaleFor(w, h);
    }

    screen.context = ImGui::CreateContext();
    ImGui::SetCurrentContext(screen.context);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigInputTrickleEventQueue = true;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    Theme::apply(screen.scale);
    char* basePath = SDL_GetBasePath();
    const std::filesystem::path dir = std::filesystem::path(basePath ? basePath : "./") / "fonts";
    SDL_free(basePath);
    if (!io.Fonts->AddFontFromFileTTF((dir / defaultFont).string().c_str(), Theme::baseFontSize * screen.scale))
        io.Fonts->AddFontDefault();
    screen.mono = io.Fonts->AddFontFromFileTTF((dir / "Cousine-Regular.ttf").string().c_str(), Theme::baseFontSize * screen.scale);
    ImGui_ImplSDL2_InitForSDLRenderer(screen.window, screen.renderer);
    ImGui_ImplSDLRenderer2_Init(screen.renderer);
    ImGui::SetCurrentContext(mainContext);
    Theme::setScale(mainScale);
    std::printf("%s screen: display %d, %dx%d, scale %.2f, turned %d\n", name, display, w, h, static_cast<double>(screen.scale),
                screen.turn.degrees);
    return true;
}

void App::closeScreen(SecondScreen& screen)
{
    if (screen.context) {
        ImGui::SetCurrentContext(screen.context);
        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext(screen.context);
        ImGui::SetCurrentContext(mainContext);
    }
    if (screen.renderer) gldraw::forget(screen.renderer), SDL_DestroyRenderer(screen.renderer);
    if (screen.window)
        SDL_DestroyWindow(screen.window);
    screen = SecondScreen{};
}

ImVec2 App::beginScreen(SecondScreen& screen)
{
    ImGui::SetCurrentContext(screen.context);
    Theme::apply(screen.scale);   // its own style, every frame: follows the theme when it changes
    std::swap(Theme::mono, screen.mono);
    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    if (screen.turn.degrees != 0) {   // laid out upright; the backend only knows the panel
        const screens::Size up = screen.turn.upright();
        ImGui::GetIO().DisplaySize = ImVec2(static_cast<float>(up.w), static_cast<float>(up.h));
        ImGui::GetIO().DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
    }
    ImGui::NewFrame();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin(screen.name, nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    return size;
}

void App::endScreen(SecondScreen& screen)
{
    widgets::drawChoicePicker(ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize);   // its lists open over it, not on the main screen
    ImGui::End();
    ImGui::Render();
    widgets::touch::endFrame(screen.context);
    ImDrawData* data = ImGui::GetDrawData();
    if (screen.turn.degrees != 0) {
        // the triangles are turned rather than the finished picture: no second pass over it for
        // the GPU, and the text stays sharp (a quarter turn puts pixels on pixels)
        const auto turned = [&](float x, float y) {
            const screens::Point p = screen.turn.toPanel({x, y});
            return ImVec2(p.x, p.y);
        };
        for (ImDrawList* list : data->CmdLists) {
            for (ImDrawVert& v : list->VtxBuffer) v.pos = turned(v.pos.x, v.pos.y);
            for (ImDrawCmd& c : list->CmdBuffer) {
                const ImVec2 a = turned(c.ClipRect.x, c.ClipRect.y), b = turned(c.ClipRect.z, c.ClipRect.w);
                c.ClipRect = ImVec4(std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y));
            }
        }
        data->DisplaySize = ImVec2(static_cast<float>(screen.turn.panel.w), static_cast<float>(screen.turn.panel.h));
    }
    SDL_RenderSetScale(screen.renderer, data->FramebufferScale.x, data->FramebufferScale.y);
    const ImVec4 clear = ImGui::ColorConvertU32ToFloat4(Theme::background());
    SDL_SetRenderDrawColor(screen.renderer, static_cast<Uint8>(clear.x * 255.0f), static_cast<Uint8>(clear.y * 255.0f),
                           static_cast<Uint8>(clear.z * 255.0f), 255);
    SDL_RenderClear(screen.renderer);
    gldraw::render(data, screen.renderer);
    if (!screen.shot.empty()) {
        saveScreenshotTo(screen.shot, screen.renderer);
        screen.shot.clear();
    }
    SDL_RenderPresent(screen.renderer);
    std::swap(Theme::mono, screen.mono);
    ImGui::SetCurrentContext(mainContext);
    Theme::setScale(mainScale);
}

float App::drawScreenTabs(SecondScreen& screen, const std::vector<const char*>& names)
{
    const float pad = Theme::px(6.0f), tabW = Theme::px(110.0f);
    float x = pad;
    for (int p = 0; p < static_cast<int>(names.size()); ++p) {
        ImGui::SetCursorScreenPos(ImVec2(x, pad));
        ImGui::PushID(p);
        if (widgets::button("page", names[static_cast<std::size_t>(p)], ImVec2(tabW, Theme::px(30.0f)), screen.page == p)) screen.page = p;
        ImGui::PopID();
        x += tabW + Theme::px(4.0f);
    }
    return x;
}

void App::drawSecondScreen()
{
    // every other frame: 30 a second is plenty for the routes, and the Pi has two screens to fill
    if (!second.window || ++second.frame % 2 != 0)
        return;
    const ImVec2 size = beginScreen(second);
    // its pages: the MOD routes (next to the joystick, faders and NeoSlider they mostly route)
    // and the X/Y pad, which is a source for them
    const float pad = Theme::px(6.0f);
    drawScreenTabs(second, {"ROUTES", "XY PAD"});
    const ImVec2 body(pad, pad + Theme::px(34.0f));
    const ImVec2 bodySize(size.x - 2.0f * pad, size.y - body.y - pad);
    if (second.page == 1)
        xyPadView.draw(ImVec2(body.x + Theme::px(6.0f), body.y + Theme::px(6.0f)), ImVec2(bodySize.x - Theme::px(12.0f), bodySize.y - Theme::px(12.0f)));
    else
        modView.draw(body, bodySize);
    endScreen(second);
}

void App::drawStrip()
{
    // every other frame, the ones the small panel leaves out
    if (!strip.window || ++strip.frame % 2 != 1)
        return;
    const ImVec2 size = beginScreen(strip);
    const float pad = Theme::px(6.0f), gap = Theme::px(4.0f), tabH = Theme::px(30.0f);
    const int page = strip.page;
    // the MIXER, the XY PAD and the GAME are in the glitch look, the tabs over them too
    std::optional<Theme::PaletteScope> glitchLook;
    if (page == 0 || page == 3) {
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), size, widgets::glitch::plate);
        glitchLook.emplace(widgets::glitch::inkColour(), widgets::glitch::plateColour());
    }
    drawScreenTabs(strip, {"MIXER", "DRUMS", "ROUTES", "XY PAD"});
    if (strip.page != page) prefs.set(Prefs::stripPage, std::to_string(strip.page));
    // at the right end: the panel's light, and the picture the other way up (the touch goes with it)
    float x = size.x - pad - Theme::px(80.0f);
    bool flip = false;
    ImGui::SetCursorScreenPos(ImVec2(x, pad));
    if (widgets::button("flip", "FLIP", ImVec2(Theme::px(80.0f), tabH), false)) flip = true;
    if (stripLight.present()) {
        x -= Theme::px(110.0f) + gap;
        ImGui::SetCursorScreenPos(ImVec2(x, pad));
        const std::string label = "LIGHT " + std::to_string(stripLightShown) + "%";
        if (widgets::button("light", label.c_str(), ImVec2(Theme::px(110.0f), tabH), false)) {
            stripLightShown = stripLightShown <= 10 ? 100 : stripLightShown <= 25 ? 10 : stripLightShown <= 50 ? 25 : 50;
            stripLight.set(stripLightShown);
            prefs.set(Prefs::stripLight, std::to_string(stripLightShown));
        }
    }
    const ImVec2 body(pad, pad + tabH + gap);
    const ImVec2 bodySize(size.x - 2.0f * pad, size.y - body.y - pad);
    switch (strip.page) {
    case 1: stripDrums.draw(body, bodySize); break;
    case 2: stripRoutes.draw(body, bodySize); break;
    case 3: stripPad.draw(body, bodySize); break;
    default: stripMixer.draw(body, bodySize); break;
    }
    endScreen(strip);
    if (flip) {
        strip.turn.degrees = (strip.turn.degrees + 180) % 360;
        prefs.set(Prefs::stripTurn, strip.turn.degrees >= 180 ? "270" : "90");
    }
}

void App::updateLayout()
{
    if (sequencer.layoutVersion() == appliedLayout)
        return;
    appliedLayout = sequencer.layoutVersion();
    if (activeTracks.size() != sequencer.tracks().size())
        activeTracks.assign(sequencer.tracks().size(), false);
    for (int t = 0; t < static_cast<int>(activeTracks.size()); ++t) {
        const bool active = sequencer.isActive(t);
        if (active == activeTracks[static_cast<std::size_t>(t)])
            continue;
        activeTracks[static_cast<std::size_t>(t)] = active;
        const bool sampler = Sequencer::kindOf(t) == Sequencer::Kind::sampler;
        if (active) {
            if (sampler)
                loadTrackMachine(t);
        } else {
            // a track taken out of use starts afresh when it is added again
            resetTrack(t);
            if (sampler && engine.isRunning()) {
                engine.unloadSfz(Sequencer::slotOf(t));
                if (static_cast<std::size_t>(Sequencer::slotOf(t)) < loadedSfz.size())
                    loadedSfz[static_cast<std::size_t>(Sequencer::slotOf(t))] = {-1, -1};
            }
        }
    }
    followMachines();
    updateTrackMix();
}

void App::loadFonts(float size)
{
    // Every font shipped next to the binary is loaded once; choosing one in the settings
    // is then only a matter of which is the default. ImGui 1.92 rasterises glyphs as they
    // are needed, so the ones never shown cost nothing.
    ImGuiIO& io = ImGui::GetIO();
    char* basePath = SDL_GetBasePath();
    const std::filesystem::path dir = std::filesystem::path(basePath ? basePath : "./") / "fonts";
    SDL_free(basePath);
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (it->path().extension() == ".ttf")
            files.push_back(it->path());
    std::sort(files.begin(), files.end());
    for (const std::filesystem::path& file : files)
        if (ImFont* font = io.Fonts->AddFontFromFileTTF(file.string().c_str(), size))
            fonts.emplace_back(file.filename().string(), font);
    for (const auto& [name, font] : fonts)
        if (name == "Cousine-Regular.ttf") Theme::mono = font;   // the readouts' digits, all one width
    if (fonts.empty()) {
        std::fprintf(stderr, "no fonts in %s, using the built-in one\n", dir.string().c_str());
        io.Fonts->AddFontDefault();
        return;
    }
    useFont(defaultFont);
}

void App::useFont(const std::string& file)
{
    const std::string wanted = file.empty() ? std::string(defaultFont) : file;
    for (const auto& [name, font] : fonts)
        if (name == wanted) {
            ImGui::GetIO().FontDefault = font;
            return;
        }
    if (!fonts.empty())
        ImGui::GetIO().FontDefault = fonts.front().second;
}

bool App::saveScreenshot() const { return saveScreenshotTo(options.screenshotPath); }

void App::screenshotRequest(int frame)
{
    const char* home = std::getenv("HOME");
    if (!home) return;
    const std::string dir = std::string(home) + "/twonk/";
    if (shotFrames > 0) {   // switched: a few frames drawn, then the shot (taken in drawFrame), then back
        if (--shotFrames == 0) shotNow = true;
        return;
    }
    if (shotNow) return;
    if (frame % 30 != 0) return;
    std::ifstream in(dir + "screenshot.request");
    if (!in) return;
    std::string view, word;
    int tab = -1;
    in >> view >> word;
    in.close();
    if (view == "SET") {   // SET <parameter> <value>, a line each: no shot
        std::ifstream again(dir + "screenshot.request");
        std::string id;
        float value = 0.0f;
        while (again >> view >> id >> value) {
            Parameter* p = view == "SET" ? params.find(id) : nullptr;
            if (p) p->set(value);
            std::printf("request: %s %s %g\n", p ? "set" : "no parameter", id.c_str(), static_cast<double>(p ? p->value() : value));
        }
        std::fflush(stdout);
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (view == "DRUMTAB") {   // DRUMTAB <steps>: X0xView::script's, such as 1 or cell:tr707; no shot
        x0xView.script(word);
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (view == "TRANSPORT") {   // TRANSPORT 1 | 0: start, stop
        if (word == "1") transport.play();
        else transport.stop();
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (view == "ROLL" && !word.empty()) {   // ROLL <steps> <rows>: its zoom; no shot
        std::ifstream again(dir + "screenshot.request");
        int steps = 16, rows = 36;
        again >> view >> steps >> rows;
        rollView.setZoom(steps, rows);
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (view == "REC") {   // REC <kind> <number> step|live|off [0 one, 1 two voices, 2 poly] [lane]: its page shown and armed; no shot
        std::ifstream again(dir + "screenshot.request");
        std::string kind, mode;
        int number = 0, two = 0, lane = 0;
        again >> view >> kind >> number >> mode >> two >> lane;
        rec::Recorder& recorder = rec::Recorder::get();
        for (const auto& s : noteSources.all())
            if (kind == NoteSource::kindWord(s->kind) && number == s->number) {
                menuBar.select(s->name().c_str());
                recorder.arm(s->kind == NoteSource::roll ? "roll.0" : s->owner(), mode == "step" ? rec::step : mode == "live" ? rec::live : rec::off);
                recorder.setCount(two + 1);
                if (mode == "clear") synthPlayer.pattern(0).clear();
                recorder.setLane(lane);
            }
        std::printf("request: recording %s\n", recorder.active() ? recorder.owner().c_str() : "nothing");
        for (const SynthPattern::Note& n : synthPlayer.pattern(0).notes()) std::printf("request: roll 1: note %d on step %d, %d long\n", n.pitch, n.start() + 1, n.length());
        std::fflush(stdout);
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (view == "SOURCE") {   // SOURCE <kind> <number> [add | remove | a line it is saved as]: set, and how it is doing; no shot
        std::ifstream again(dir + "screenshot.request");
        for (std::string line; std::getline(again, line);) {
            std::istringstream fields(line);
            std::string kind, rest;
            int number = 0;
            fields >> view >> kind >> number;
            std::getline(fields >> std::ws, rest);
            int kindOf = 0;
            while (kindOf < NoteSource::kindCount && kind != NoteSource::kindWord(kindOf)) ++kindOf;
            if (view == "SOURCE" && rest == "add") {
                noteSources.add(kindOf);
                continue;
            }
            if (view == "SOURCE" && rest == "remove") {
                noteSources.remove(noteSources.find(kindOf, number));
                continue;
            }
            for (const auto& s : noteSources.all()) {
                if (view != "SOURCE" || kind != NoteSource::kindWord(s->kind) || number != s->number) continue;
                if (!rest.empty()) s->load(rest);
                std::printf("request: %s: %s\n", s->name().c_str(), s->status().c_str());
            }
        }
        std::fflush(stdout);
        std::remove((dir + "screenshot.request").c_str());
        return;
    }
    if (word == "FX") {   // MIX FX <target>: an effects page, left open
        std::string target;
        std::ifstream again(dir + "screenshot.request");
        again >> view >> word >> target;
        mixerView.openEffects(target == "MIX" ? MixerView::mixEffects() : std::atoi(target.c_str()));
    } else if (!word.empty()) {
        tab = std::atoi(word.c_str());
    }
    std::remove((dir + "screenshot.request").c_str());
    if (view == "SMALL") {   // the second screen, as it is drawn next
        if (second.window) second.shot = dir + "screen.bmp";
        return;
    }
    if (view == "STRIP") {   // the strip, as its panel scans it (turned); "STRIP 1" shows a page first
        if (strip.window) {
            if (!word.empty()) strip.page = std::clamp(std::atoi(word.c_str()), 0, 3);
            strip.shot = dir + "screen.bmp";
        }
        return;
    }
    shotBack = menuBar.current().shownName();
    shotTabBack = -1;
    if (!view.empty()) menuBar.select(view.c_str());
    if (tab >= 0) {
        shotMxr = view == "MXR";
        shotTabBack = shotMxr ? mxrView.currentPage() : settingsView.currentTab();
        if (shotMxr) mxrView.setPage(tab);
        else settingsView.setTab(tab);
    }
    shotFrames = 4;
}

bool App::saveScreenshotTo(const std::string& path, SDL_Renderer* from) const
{
    if (!from) from = renderer;
    int width = 0;
    int height = 0;
    SDL_GetRendererOutputSize(from, &width, &height);
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surface)
        return false;
    const bool ok = SDL_RenderReadPixels(from, nullptr, SDL_PIXELFORMAT_ARGB8888, surface->pixels, surface->pitch) == 0 &&
                    SDL_SaveBMP(surface, path.c_str()) == 0;
    SDL_FreeSurface(surface);
    if (ok)
        std::printf("screenshot %s\n", path.c_str());
    else
        std::fprintf(stderr, "screenshot failed: %s\n", SDL_GetError());
    return ok;
}
