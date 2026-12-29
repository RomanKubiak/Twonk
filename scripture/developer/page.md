# A page of your own, and its parameters

The example is PULSE: a page with a lamp that lights with the beat, and two knobs. It has all a page needs: a view, parameters, a
place in the menu.

![PULSE](examples/pulse.png)

    git apply scripture/developer/examples/pulse.patch       # try it
    git apply -R scripture/developer/examples/pulse.patch    # and take it out

## 1. The view

A page is a class derived from [`View`](../../brain/src/UI/View.hpp), in a folder named after it. `src/PULSE/PulseView.hpp`:

```cpp
#pragma once

#include "UI/View.hpp"

class Parameters;
class Transport;

/// @file PulseView.hpp
/// @brief The PULSE page: the developer guide's example of a page (scripture/developer/page.md).

/// @brief A lamp that lights on the beat, every EVERY-th one, and dies away as slowly as DECAY says.
class PulseView : public View {
public:
    PulseView(Parameters& params, Transport& transport) : params(params), transport(transport) {}

    /// @brief Its two parameters. Before the settings and the session are read, so that these find them.
    static void registerParameters(Parameters& params);

    const char* name() const override { return "PULSE"; }
    TabColours tabColours() const override { return {{IM_COL32(255, 226, 52, 255), IM_COL32(255, 52, 176, 255)}, 2, false}; }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    Parameters& params;
    Transport& transport;
};
```

`name()` is on its tab and is what `--view` takes. `tabColours()` paints the tab. `draw()` is called once a frame with the room
it has.

## 2. Its parameters

```cpp
params.add("pulse.every", "Every", ParamKind::integer, 1, 16, 1, 1, ParamRole::none, -1);
//          id             name     kind              min max step start  role            index
```

- **The id is for ever**: sessions and MIDI maps have it. Its first part is the family, and numbers go between dots (`wasp.1.cutoff`).
- **The role** says what the value does when it changes. `ParamRole::none`: nothing, whoever wants it reads it, as here. For one that
  must reach the audio thread add a role to [Parameters.hpp](../../brain/src/CORE/Parameters.hpp) and a case to `App::applyParameter` in
  [AppParameters.cpp](../../brain/src/CORE/AppParameters.cpp); `index` is what the case needs to know which one it is.
- **They are registered in `App::registerParameters`**, before the session is loaded, so that its values find them.

Now it is saved with sessions, follows MIDI and can be a modulation's destination. For a readable path in
the lists ([modulation.md](../brain/modulation.md)) it needs one line in `families` of
[ParamPath.cpp](../../brain/src/CORE/ParamPath.cpp), and one in `App::placeInUse` if it is not always there.

## 3. Drawing

`src/PULSE/PulseView.cpp`:

```cpp
#include "PulseView.hpp"

#include "CORE/Parameters.hpp"
#include "TRANSPORT/Transport.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file PulseView.cpp
/// @brief The PULSE page: see PulseView.hpp.

void PulseView::registerParameters(Parameters& params)
{
    params.add("pulse.every", "Every", ParamKind::integer, 1, 16, 1, 1, ParamRole::none, -1);
    params.add("pulse.decay", "Decay", ParamKind::real, 0, 1, 0.01f, 0.5f, ParamRole::none, -1);
}

void PulseView::draw(ImVec2 pos, ImVec2 size)
{
    Parameter *every = params.find("pulse.every"), *decay = params.find("pulse.decay");
    if (!every || !decay) return;

    // the lamp: how long ago the last lit beat was
    const TransportLine::Snapshot line = transport.snapshot();
    float light = 0.0f;
    if (line.running) {
        const double beat = line.tickAt(transport.now()) / TransportLine::ppqn, since = std::fmod(beat, every->intValue());
        light = static_cast<float>(std::exp(-since * (12.0 - 11.0 * static_cast<double>(decay->value()))));
    }
    ImDrawList* const d = ImGui::GetWindowDrawList();
    const ImVec2 middle(pos.x + size.x * 0.5f, pos.y + size.y * 0.4f);
    const float radius = std::min(size.x, size.y) * 0.25f;
    d->AddNgonFilled(middle, radius, Theme::accent(Theme::idleAlpha + light * (1.0f - Theme::idleAlpha)), 6);
    d->AddNgon(middle, radius, Theme::ink(Theme::outlineAlpha), 6, Theme::px(2.0f));

    // the controls: a widget shows a value and says when a finger changed it; the parameter keeps it
    const ImVec2 cell(Theme::px(90.0f), Theme::px(100.0f));
    ImGui::PushID("pulse");
    ImGui::SetCursorScreenPos(ImVec2(middle.x - cell.x * 1.1f, pos.y + size.y - cell.y - Theme::px(20.0f)));
    float turned = every->normalized();
    char text[16];
    std::snprintf(text, sizeof text, every->intValue() == 1 ? "BEAT" : "%d BEATS", every->intValue());
    if (widgets::knob("every", cell, &turned, "EVERY", text)) every->setNormalized(turned);
    ImGui::SetCursorScreenPos(ImVec2(middle.x + cell.x * 0.1f, pos.y + size.y - cell.y - Theme::px(20.0f)));
    turned = decay->normalized();
    std::snprintf(text, sizeof text, "%.0f%%", static_cast<double>(turned) * 100.0);
    if (widgets::knob("decay", cell, &turned, "DECAY", text)) decay->setNormalized(turned);
    ImGui::PopID();
}
```

- **Sizes in design pixels**: `Theme::px(90)`. A fixed number of pixels is tiny on one screen and huge on another.
- **Colours from the theme**: `Theme::ink`, `Theme::accent`, `Theme::background`. There is a dark theme too.
- **Fingers**: at least 34 design pixels for anything touched. The widgets in
  [UI/Widgets](../../brain/src/UI/Widgets/) handle several fingers and wheels already: look there before drawing a control.
- **`PushID`** around the page, so that a knob "decay" here is not the one of another page. `TWONK_IDCHECK=1` finds clashes.
- **Nothing is computed that can wait**: `draw` runs 60 times a second on a small computer ([ui-speed.md](../brain/ui-speed.md)).

## 4. Into the app

| File | Line |
|---|---|
| [App.hpp](../../brain/src/CORE/App.hpp) | `#include "PULSE/PulseView.hpp"` and the member `PulseView pulseView;` |
| [App.cpp](../../brain/src/CORE/App.cpp) | `, pulseView(params, transport)` with the others, in the members' order, and `&pulseView` in the menu bar's list |
| [AppParameters.cpp](../../brain/src/CORE/AppParameters.cpp) | `PulseView::registerParameters(params);` in `App::registerParameters` |
| [CMakeLists.txt](../../brain/CMakeLists.txt) | `src/PULSE/PulseView.cpp` |

## 5. Look at it

    brain/build.sh screenshot --view PULSE --play --frames 60 --set pulse.decay=0.8

A picture is not a test. What the page computes goes into a class of its own without any drawing, and that gets one
([testing.md](testing.md)).
