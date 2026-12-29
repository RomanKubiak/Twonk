#pragma once

#include "OscSender.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

class ModSources;
class Parameter;
class Parameters;

/// @file VideoControl.hpp
/// @brief The ODROID-C2 visualizer: shader catalog, shader selection and the modulation matrix.

/// @brief Drives the C2's shader over OSC: which shader runs, and what each of its parameters is.
///
/// The C2 reports its shaders and their `@param` uniforms (see eyes/c2/src/main.c); each becomes
/// a slot here. A slot's value each frame is
///
///     clamp(base + sum_r amount_r * source_r, 0, 1)  ->  mapped onto the uniform's [min, max]
///
/// where the sources are any @ref ModSources entry (clock, sequencer, audio, or any parameter) and
/// there may be up to @ref maxRoutes routes per slot. The shader choice (`video.shader`), each
/// slot's base (`video.param.N`) and each route's amount (`video.param.N.mod.R`) are themselves
/// @ref Parameter "Parameters", so MIDI and a HUI can drive them like any other control.
///
/// Routings are kept per shader and saved to a config file, so switching shaders restores that
/// shader's knobs. Everything runs on the control thread from @ref update.
///
/// On top of the shader sit the post effects (@ref fx): a fixed catalog the C2 knows too, any
/// of them on at once, applied in @ref fxOrder (top first). Their parameters are slots like the
/// shader's (slots @ref maxParams and up, see @ref fxSlot), with the same base and routes, but
/// shared by every shader. The C2 gets the chain as `/c2/fx ,s "id id ..."` (empty: no
/// post pass at all) and each parameter as `/fx_<id>_<key> ,f`.
class VideoControl {
public:
    static constexpr int maxParams = 8;  ///< Shader parameters exposed per shader.
    static constexpr int maxRoutes = 8;  ///< Modulation routes per shader parameter.
    static constexpr int fxCount = 13;   ///< Post effects in the catalog.
    static constexpr int fxParams = 2;   ///< Parameter slots per effect (some use one).
    static constexpr int slotCount = maxParams + fxCount * fxParams;  ///< Shader + effect slots.

    /// @brief One parameter of a post effect: uniform `fx_<id>_<key>`, sent in [min, max].
    struct FxParam {
        const char* key;    ///< Uniform suffix.
        const char* label;  ///< Display name.
        /// @brief The range, and the value it has before it is touched.
        float min, max, def;
    };
    /// @brief One post effect (eyes/c2/src/main.c has its GLSL under the same id).
    struct Fx {
        const char* id;     ///< "pixelate"
        const char* name;   ///< "PIXELATE"
        int count;          ///< Parameters used (1 or 2).
        FxParam params[fxParams];   ///< the first @ref count are used
    };
    static const Fx& fx(int index);   ///< @brief The catalog entry @p index (0 .. fxCount-1).
    /// @brief The slot of effect @p index's parameter @p param.
    static constexpr int fxSlot(int index, int param) { return maxParams + index * fxParams + param; }

    /// @brief One `@param` uniform of a shader.
    struct ShaderParam {
        std::string uniform;  ///< GLSL uniform name, sent as OSC "/<uniform>".
        std::string label;    ///< Display name.
        float min = 0.0f;     ///< Value at normalized 0.
        float max = 1.0f;     ///< Value at normalized 1.
        float def = 0.0f;     ///< Default value (shader units).
    };

    /// @brief One shader offered by the C2.
    struct Shader {
        std::string file;                 ///< File name on the C2, e.g. "hex.frag".
        std::string name;                 ///< Display name, e.g. "HEX".
        std::vector<ShaderParam> params;  ///< At most @ref maxParams.
        float fps = 0.0f;                 ///< The C2's average frame rate for it, as drawn; 0 until it has run.
        /// @brief The name for the shader lists: with its frame rate, once it has one, in front ("23 FPS  HEX").
        std::string listName() const;
    };

    /// @brief State of the OSC link to the C2.
    enum class Link { noTarget, offline, online };

    /// @brief Construct over the shared registry, sources and OSC link (none owned).
    VideoControl(Parameters& params, ModSources& sources, OscSender& osc);

    /// @brief Register the `video.*` parameters. Call once, after the other parameters.
    void registerParameters();

    /// @brief Set the file routings are saved to, and load it. Empty disables persistence.
    /// @note Call after @ref registerParameters and after the @ref ModSources are built.
    void setConfigPath(std::string path);

    /// @brief Per-frame work: read the C2's replies, keep the link alive, react to parameter
    ///        changes, compute the slot values and send them. Control thread.
    void update();

    /// @brief Ask the C2 for its shader catalog now (otherwise it is polled every few seconds).
    void refresh();

    Link link() const;                                        ///< @brief Current link state.
    /// @brief The C2's picture, width over height (its /c2/size; 16:9 until it says).
    float pictureAspect() const { return aspect; }
    /// @brief The visualizer's own touch screen (the C2's, "/c2/touch"): a finger at @p x, @p y
    ///        (0..1, y up), or lifted. @return true when it changed since @p seen (updated).
    bool remoteTouch(float& x, float& y, bool& down, std::uint32_t& seen) const
    {
        if (seen == touchCount) return false;
        seen = touchCount;
        x = touchX;
        y = touchY;
        down = touchDown;
        return true;
    }
    /// @brief A sound NEON SIEGE on the C2 asks for ("/c2/sfx ,ifff": the arcade::Sound, pan -1..1,
    ///        pitch 0.25..4, gain 0..2): the core plays it, on the GAME strip.
    struct Sfx { int sound = 0; float pan = 0.0f, pitch = 1.0f, gain = 1.0f; };
    /// @brief The sounds asked for since the last call.
    std::vector<Sfx> takeSfx() { std::vector<Sfx> out; out.swap(sfx); return out; }
    /// @brief Ask the C2 for its picture (@p preview) and its stats lines (@p stats) while the
    ///        VIDEO page shows them: call every frame it is drawn. The C2 sends them while asked
    ///        (a /c2/watch every second, each good for 3 s).
    void watch(bool preview, bool stats);
    /// @brief The C2's picture, shrunk (/c2/pv): RGBA rows, top first. @return true when a
    ///        newer frame than @p seen arrived (updated).
    bool preview(std::vector<std::uint8_t>& rgba, int& width, int& height, std::uint64_t& seen) const;
    /// @brief Whether a frame of the C2's picture arrived in the last second.
    bool previewLive() const;
    /// @brief The C2's stats overlay text (/c2/stats), or none when it has not sent any lately.
    std::vector<std::string> stats() const;
    /// @brief The stats overlay on the C2's own screen: on or off (/c2/hud, sent again every few seconds).
    void setRemoteHud(bool on);
    bool remoteHud() const { return remoteHudOn; }   ///< @brief See @ref setRemoteHud.

    /// @brief A camera on the C2: the grabber, the microscope...
    struct Camera {
        std::string id;     ///< What picks it (the driver's name for it).
        std::string name;   ///< "MICROSCOPE", "GRABBER"...
    };
    /// @brief The cameras connected to the C2 now (/c2/cams).
    const std::vector<Camera>& cameras() const { return cameraList; }
    /// @brief The choice: "auto" (the first there is), "off" or a camera's id, connected or not.
    const std::string& cameraChoice() const { return cameraWanted; }
    const std::string& cameraRunning() const { return cameraOpen; }   ///< @brief The id of the one running, or "".
    const std::string& cameraError() const { return cameraFault; }    ///< @brief Why the chosen one is not, or "".
    /// @brief Choose the C2's camera (see @ref cameraChoice): the picture of the CAMERA effect and of
    ///        shaders using `u_cam`. Kept in the config file, not in sessions: it is about what is plugged in.
    void selectCamera(const std::string& id);

    const std::vector<Shader>& shaders() const { return catalog; }  ///< @brief The C2's shaders.
    /// @brief Index of the selected shader in @ref shaders, or -1 until the catalog is known.
    int currentShader() const;
    /// @brief The selected shader, or nullptr until the catalog is known.
    const Shader* current() const;
    /// @brief Last error the C2 reported (e.g. a shader compile log), or "".
    const std::string& lastError() const { return c2Error; }
    /// @brief Shader the C2 says is running ("" until it replied).
    const std::string& running() const { return zeroCurrent; }
    /// @brief Select a shader by catalog index (through the `video.shader` parameter).
    void selectShader(int index);

    Parameter& base(int slot);                ///< @brief The slot's base value parameter (normalized).
    Parameter& amount(int slot, int route);   ///< @brief A route's amount parameter, in [-1, 1].
    int slotOf(const std::string& id) const;  ///< @brief The slot whose base value is parameter @p id, or -1.
    int routeCount(int slot) const;           ///< @brief Number of routes on a slot.
    /// @brief Source index (into @ref ModSources) of a route, or -1 if its source no longer exists.
    int routeSource(int slot, int route) const;
    /// @brief Stored source key of a route (shown when the source is missing).
    const std::string& routeKey(int slot, int route) const;
    /// @brief Add a route from @p source with amount 0.5. @return its index, or -1 if full.
    int addRoute(int slot, int source);
    /// @brief Point an existing route at another source.
    void setRouteSource(int slot, int route, int source);
    /// @brief Remove a route; later routes (and their amounts) move up one.
    void removeRoute(int slot, int route);

    /// @brief Find the sources of the routes that had none: a controller has been connected.
    void resolveSources();

    /// @brief The shader choice and every shader's routing as text (the format of the config file).
    std::string routingText();
    /// @brief Replace the shader choice and routings from @ref routingText output.
    void setRoutingText(const std::string& text);
    /// @brief Counts the user's changes to the routing (not the C2's catalog replies).
    std::uint64_t edits() const { return editCount; }

    bool fxEnabled(int index) const;            ///< @brief Whether effect @p index is in the chain.
    void setFxEnabled(int index, bool on);      ///< @brief Put it in or take it out (its `video.fx.<id>` parameter).
    Parameter& fxSwitch(int index);             ///< @brief Its on/off parameter.
    /// @brief Every effect, in the order they apply (the enabled ones form the chain).
    const std::array<int, fxCount>& fxOrder() const { return order; }
    /// @brief Move effect @p index @p delta places in @ref fxOrder (negative: earlier).
    void moveFx(int index, int delta);
    /// @brief The chain as sent to the C2: the enabled effects' ids in order, space separated.
    std::string fxChain() const;

    std::string slotLabel(int slot) const;      ///< @brief A slot's name ("" when unused).
    float slotMin(int slot) const;              ///< @brief A slot's value at normalized 0.
    float slotMax(int slot) const;              ///< @brief ... and at 1.

    /// @brief The slot's modulated value this frame, normalized [0, 1].
    float output(int slot) const;
    /// @brief The slot's modulated value this frame in shader units.
    float outputValue(int slot) const;

private:
    /// @brief One live route: the source key (persisted) and its resolved index.
    struct Route {
        std::string key;  ///< ModSources key.
        int source = -1;  ///< Resolved index, -1 if missing.
    };

    /// @brief Stored routing of one shader.
    struct Preset {
        std::array<float, maxParams> base{};                              ///< Base per slot.
        std::array<std::vector<std::pair<std::string, float>>, maxParams> routes;  ///< (key, amount).
    };

    using SteadyClock = std::chrono::steady_clock;

    void handle(const OscMessage& message);      ///< @brief Apply one reply of the C2's.
    void commitCatalog();                        ///< @brief Adopt the fully received pending catalog.
    void switchTo(const std::string& file);      ///< @brief Store the live routing and load @p file's.
    void requestShader();                        ///< @brief Ask the C2 to run @ref currentFile if it does not.
    void storeLive();                            ///< @brief Save the live routing into the current preset.
    void loadLive();                             ///< @brief Load the current shader's preset (or defaults) live.
    void resyncGenerations();                    ///< @brief Mark the current parameter values as seen.
    void markDirty();                            ///< @brief Schedule a save.
    void load();                                 ///< @brief Read @ref configPath.
    void readRouting(std::istream& in);          ///< @brief Parse routing text into the presets.
    /// @brief Apply one `fxorder` / `fx` / `fxroute` line; the first `fx` line clears the live effects.
    void readFx(const std::string& line, bool& seen);
    void save();                                 ///< @brief Write @ref configPath.
    int findShader(const std::string& file) const;  ///< @brief Catalog index of @p file, or -1.

    Parameters& params;   ///< Shared registry (not owned).
    ModSources& sources;  ///< Modulation sources (not owned).
    OscSender& osc;       ///< Link to the C2 (not owned).

    Parameter* shaderParam = nullptr;                                     ///< `video.shader`.
    std::array<Parameter*, slotCount> baseParams{};                       ///< `video.param.N` / `video.fx.<id>.<key>`.
    std::array<std::array<Parameter*, maxRoutes>, slotCount> amountParams{};  ///< ... `.mod.R`.
    std::array<std::vector<Route>, slotCount> routes;                     ///< Live routes per slot.
    std::array<float, slotCount> outputs{};                               ///< Last computed values.
    std::array<Parameter*, fxCount> fxOn{};                               ///< `video.fx.<id>`.
    std::array<std::uint64_t, fxCount> fxOnGen{};                         ///< Seen generations of those.
    std::array<int, fxCount> order{};                                     ///< Effects in applying order.
    std::string fxSent;                                                   ///< The chain last sent.
    SteadyClock::time_point fxSentAt;                                     ///< ... and when.

    std::vector<Shader> catalog;           ///< Committed catalog from the C2.
    std::vector<Shader> pending;           ///< Catalog being received.
    std::vector<int> pendingParamCounts;   ///< Announced parameter count per pending shader.
    int pendingCount = -1;                 ///< Announced shader count; -1 when not receiving.
    int pendingCurrentIndex = -1;          ///< Index the C2 reported running in /c2/begin.

    std::string currentFile;               ///< Selected shader file ("" = none yet).
    bool liveFromDefaults = true;          ///< Live routing came from placeholder defaults.
    std::map<std::string, Preset> presets; ///< Routing per shader file.
    std::string zeroCurrent;               ///< What the C2 says it runs.
    std::string c2Error;                 ///< Last /c2/error text.

    std::uint64_t shaderGen = 0;                         ///< Seen generation of `video.shader`.
    std::array<std::uint64_t, slotCount> baseGen{};      ///< Seen generations of the bases.
    std::array<std::array<std::uint64_t, maxRoutes>, slotCount> amountGen{};  ///< ... of the amounts.

    std::string configPath;                ///< Persistence file, or "".
    bool dirty = false;                    ///< Unsaved changes.
    std::uint64_t editCount = 0;           ///< See @ref edits.
    SteadyClock::time_point dirtySince;    ///< When the oldest unsaved change happened.
    SteadyClock::time_point lastPing;      ///< Last /c2/list sent.
    SteadyClock::time_point lastReply;     ///< Last message from the C2.
    bool everPinged = false;               ///< Whether a /c2/list was sent yet.
    bool everReplied = false;              ///< Whether the C2 ever answered.
    float aspect = 16.0f / 9.0f;   ///< the C2's picture, width over height
    float touchX = 0.5f, touchY = 0.5f;   ///< see remoteTouch
    bool touchDown = false;
    std::uint32_t touchCount = 0;
    std::vector<Sfx> sfx;   ///< see takeSfx

    // the C2's picture and stats, while watched
    SteadyClock::time_point watchedAt;        ///< Last frame the VIDEO page asked for them.
    SteadyClock::time_point watchSentAt;      ///< Last /c2/watch sent.
    bool watchPreview = false, watchStats = false;   ///< What the page asked for.
    std::vector<std::uint8_t> pvPixels;       ///< The picture being filled, RGBA.
    int pvWidth = 0, pvHeight = 0;
    std::int32_t pvFrame = -1;                ///< The C2's number of the frame being filled.
    std::uint64_t pvDone = 0;                 ///< Frames completed (see @ref preview).
    SteadyClock::time_point pvAt;             ///< When the last frame completed.
    std::vector<std::string> statLines;       ///< The last /c2/stats.
    SteadyClock::time_point statsAt;          ///< ... and when it came.
    bool remoteHudOn = false;                 ///< See @ref setRemoteHud.

    std::vector<Camera> cameraList;           ///< See @ref cameras.
    std::string cameraWanted = "auto";        ///< See @ref cameraChoice.
    std::string cameraOpen, cameraFault;      ///< See @ref cameraRunning and @ref cameraError.
};
