#pragma once

#include "UI/View.hpp"
#include "UI/Widgets/PathPicker.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

/// @file VideoView.hpp
/// @brief The VIDEO page: the C2's shader, its parameters and what moves them.

class ModSources;
class VideoCapture;
class VideoControl;
struct SDL_Renderer;
struct SDL_Texture;

/// @brief VIDEO screen: choose the C2's shader and route modulation onto its parameters.
///
/// The overview shows the shader selector and one slider per shader parameter (its base value),
/// with an accent marker for the live, modulated value. Tapping a parameter's MOD button opens its
/// route editor: any number of sources (up to @ref VideoControl::maxRoutes), each with a signed
/// amount, picked by their paths among what the session has (@ref sourceList).
class VideoView : public View {
public:
    /// @brief Construct over the visualizer control and the source catalog (not owned).
    VideoView(VideoControl& video, ModSources& sources, VideoCapture& grabber);
    ~VideoView() override;
    /// @brief The renderer its preview's texture is made on (the main screen's). Not owned.
    void setRenderer(SDL_Renderer* r) { renderer = r; }
    /// @brief When it was last drawn (ImGui time): the grabber runs only while it is looked at.
    double lastDrawn() const { return drawnAt; }
    std::function<widgets::PathEntries()> sourceList;           ///< @brief The sources there are, by ModSource key. Set by the app.
    std::function<std::string(int source)> sourcePath;          ///< @brief One's path as text, in use or not.

    const char* name() const override { return "VJ"; }
    TabColours tabColours() const override { return {{IM_COL32(206, 58, 150, 255), IM_COL32(118, 70, 206, 255)}, 2}; }
    const char* alias() const override { return "video"; }   ///< what --view and the scripts call it
    void draw(ImVec2 pos, ImVec2 size) override;

    /// @brief Open a parameter's route editor, or the overview for @p slot < 0.
    void editSlot(int slot);

private:
    /// @brief The C2's camera: AUTO, OFF or one of those connected to it.
    void drawCameraChoice(ImVec2 pos, ImVec2 size);
    static constexpr float wideHeader = 1200.0f;   ///< From this width (design px) it is in the header, else with the effects.
    /// @brief Shader selector row and link status. @return the height used.
    float drawHeader(ImVec2 pos, float width);
    void drawOverview(ImVec2 pos, ImVec2 size);          ///< @brief Grid of parameter sliders.
    /// @brief The post effects in applying order: on/off, move up/down, their sliders and MODs.
    void drawEffects(ImVec2 pos, ImVec2 size);
    void drawEditor(int slot, ImVec2 pos, ImVec2 size);  ///< @brief One parameter's routes.
    void drawShaderPicker(ImVec2 pos, ImVec2 size);      ///< @brief Full-view shader list.
    void pickSource(int slot, int route);                ///< @brief Open the browser for a route's source; route -1: a new one's.
    /// @brief A slot's base-value slider with an accent marker at the live, modulated value.
    void baseSlider(const char* id, int slot, ImVec2 pos, ImVec2 size);
    /// @brief The grabber's picture and what it measures - to see the C2's output, or why not.
    void drawPreview(ImVec2 pos, ImVec2 size);

    VideoControl& video;        ///< Visualizer control (not owned).
    ModSources& sources;        ///< Source catalog (not owned).
    int editingSlot = -1;       ///< Parameter whose routes are open, or -1 for the overview.
    bool shaderPickerOpen = false;  ///< The shader list overlay is showing.
    int shownShader = -1;       ///< Shader the view last showed (to close the editor on a switch).
    VideoCapture& grabber;      ///< The analog video grabber (not owned).
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    int textureW = 0, textureH = 0;
    std::vector<std::uint8_t> pixels;
    std::uint64_t seenFrame = 0;
    double drawnAt = -100.0;
    bool previewShown = true;   ///< the preview panel beside the parameters
    bool effectsShown = false;  ///< the post effects instead of the shader's parameters
    int previewAspect = 0;      ///< the preview's shape: 0 AUTO (the grabber's), 1 16:9, 2 4:3, 3 as the frame
    // the C2's own picture over the network, shown while the grabber has no frames
    SDL_Texture* streamTexture = nullptr;
    int streamW = 0, streamH = 0;
    std::vector<std::uint8_t> streamPixels;
    std::uint64_t streamSeen = 0;
    bool statsShown = true;     ///< the C2's stats over the preview
};
