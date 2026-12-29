# libctrlr — the ctrlr6 device file loader

`brain/libctrlr/` is the code that reads a [ctrlr6 device file](ctrlr6.md) and runs its Lua,
as a library of its own. The core's CTRLR page uses it, and any other C++17 program can use it
too: one header, one library, nothing else to link.

What it does:

- Loads and checks a device file (`ctrlr::load`) and lists the device files under a folder
  (`ctrlr::catalogue`).
- Builds the MIDI that sets a parameter (`Device::messages`): CC, 14-bit CC, NRPN, RPN,
  program change, pitch bend, static SysEx from tokens, or SysEx built by a Lua script.
- Shows a parameter's value the way the panel does (`Device::text`, with the file's display
  scripts).
- Runs the panel's hooks (`Device::run`: onLoad, onTick, onProgramIn, onSysex, onNrpn, onVar,
  onParam) against a `ctrlr::HookHost` that the program supplies. The host is how a hook
  reads and sets variables and parameters, shows and labels elements, and sends MIDI.
- Reads and writes user presets (`ctrlr::loadPresets` / `ctrlr::savePresets`).

The library has no UI. The program draws `Device::pages` itself, the way
`brain/src/CTRLR/CtrlrView.cpp` does with ImGui.

## Layout

| Path | What |
|---|---|
| `include/ctrlr/ctrlr.hpp` | The public header: the whole API, with its Doxygen docs |
| `src/ctrlr.cpp` | The implementation |
| `CMakeLists.txt` | Builds `libctrlr.a` and `libctrlr.so`, installs them |
| `ctrlr.pc.in` | pkg-config template |
| `example.cpp` | The smallest user: prints a device's parameters and the MIDI each sends |

It is built from two third-party libraries, both MIT licensed:

- Lua 5.4, from `brain/third_party/lua`. It is compiled into the library.
- nlohmann/json, from `brain/third_party/json`. It is header-only and used only inside the
  library.

You can point the build at other copies with `-DCTRLR_LUA_DIR=...` and `-DCTRLR_JSON_DIR=...`.

## Building on its own

```sh
cmake -S brain/libctrlr -B build/ctrlr -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build build/ctrlr
cmake --install build/ctrlr
```

| Option | Default | |
|---|---|---|
| `CTRLR_BUILD_STATIC` | ON | `libctrlr.a`, target `ctrlr::static` |
| `CTRLR_BUILD_SHARED` | ON | `libctrlr.so.1`, target `ctrlr::shared` |

The install puts in place:

- `include/ctrlr/ctrlr.hpp`;
- both libraries;
- `lib/pkgconfig/ctrlr.pc`;
- a CMake package, `lib/cmake/ctrlr`.

The shared library exports only the ctrlr API. Lua's symbols stay hidden, so a program that
has its own Lua does not clash with it. The static library holds Lua's objects too, so it
needs nothing else at link time except `-ldl` (and `-lm`).

## Using it

With CMake, after an install:

```cmake
find_package(ctrlr REQUIRED)
target_link_libraries(myapp PRIVATE ctrlr::shared)   # or ctrlr::static
```

Or inside your own tree, the way the core does it:

```cmake
set(CTRLR_BUILD_SHARED OFF CACHE BOOL "" FORCE)
add_subdirectory(path/to/libctrlr)
target_link_libraries(myapp PRIVATE ctrlr::static)
```

Without CMake:

```sh
c++ -std=c++17 app.cpp $(pkg-config --cflags --libs ctrlr)                 # shared
c++ -std=c++17 -DCTRLR_STATIC app.cpp -I/usr/local/include libctrlr.a -ldl  # static
```

**Define `CTRLR_STATIC` when you link the static library.** The CMake target `ctrlr::static`
does this for you. Without it, the header marks the API as imported from a DLL on Windows;
elsewhere it does no harm.

The smallest program:

```cpp
#include <ctrlr/ctrlr.hpp>

std::string error;
auto device = ctrlr::load("ctrlr6/evolver/evolver.json", error);
if (!device) { /* error says why */ }
std::vector<std::vector<unsigned char>> out;
int index = device->find("osc_1_frequency");
device->messages(index, 24, device->channel, out, &error);   // the SysEx that sets it
```

To use the panel's hooks, derive a class from `ctrlr::HookHost` and pass it to `Device::run`.
`brain/src/CTRLR/CtrlrView.hpp` is a complete host.

`ctrlr::loadPanel(text, name, params, error)` reads a panel for parameters someone else owns,
from a string: the given parameters stand in for "midi", and the document may have no "device",
"midi", "hooks", element scripts or resources. It also takes two things only such a panel uses:
a control `{"widget": "meter", "meter": id}` or `{"widget": "canvas", "id": name}`, and the
elements `meter` and `canvas`. The core's cells use it for the panel their program carries
([cells.md](cells.md#panels)).

## In the core

- `brain/CMakeLists.txt` adds the library with `add_subdirectory(libctrlr)` and links
  `ctrlr::static`.
- `brain/test/Makefile` builds `test_ctrlr` straight from `src/ctrlr.cpp`. The test checks
  every device file in `brain/ctrlr6/`, and checks the odyssey file's SysEx against the
  board's own `sysexSet`.
- The API reference is in the Doxygen output, `scripture/api/`, under namespace `ctrlr`.

The version is set in two places, which must match: `CTRLR_VERSION_*` in the header and
`project(ctrlr VERSION ...)` in `CMakeLists.txt`. The shared library's soname follows the
major version.
