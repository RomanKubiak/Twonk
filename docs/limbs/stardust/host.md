# StardustHost

A small 32-bit Windows host for up to four Stardust (VST2) instances. It runs on the
X1 Carbon, which is connected to the core's 8-in/8-out USB audio gadget.

| Unit | Audio in | Audio out | MIDI |
|------|----------|-----------|------|
| 1    | 1/2      | 1/2       | channel 1 |
| 2    | 3/4      | 3/4       | channel 2 |
| 3    | 5/6      | 5/6       | channel 3 |
| 4    | 7/8      | 7/8       | channel 4 |

- MIDI on channel N goes to unit N. CC 1-22 set the plugin's parameters (value / 127),
  as MiniHost did on the effects stick: Stardust does not read MIDI itself. Its 32
  parameters are not in CC order (a "Stardust" first, "---" gaps), so each CC is matched
  to a parameter by name, in the order of `../stardust_cc_mapping.txt`. The core sends them and resends every value
  when the link comes up. Other MIDI reaches the plugin, rewritten to channel 1.
- `host.log` lists each unit's parameters and the CC -> parameter map when it loads, and how many CCs
  each unit took in every two-second line.
- An empty unit passes its channel pair through unchanged.
- Every MIDI input is enabled when it appears. That includes the core's USB MIDI,
  which comes and goes with the cable.
- On first start, a `Stardust*.dll` placed next to the exe is loaded into all four units.
- The audio device, plugin paths and plugin state are saved to
  `%APPDATA%\StardustHost\StardustHost.settings`: on quit, after each change, and every 30 s.

## Audio drivers

The exe offers three driver types: ASIO, Windows Audio (Exclusive Mode) and
Windows Audio (Low Latency Mode).

The core's gadget is a standard USB Audio Class 2 device. Windows 10's built-in
driver exposes it through WASAPI only. You have two choices:

- **WASAPI exclusive mode.** Pick *Windows Audio (Exclusive Mode)* in AUDIO SETUP.
  It needs no extra driver.
- **ASIO.** Install a wrapper driver such as ASIO4ALL or FlexASIO, then pick it under *ASIO*.

Both run at 48 kHz with all 8 channels in and out. The status line shows the buffer
size and the latency the driver reports.

## Building (Linux cross-compile)

```
./build.sh setup   # once: installs xwin, downloads the x86 MSVC CRT + Windows SDK
./build.sh         # Release -> /data/devel/stardust-host/out/StardustHost.exe
```

- **Toolchain:** clang-cl and lld-link (Debian `clang-21 lld-21 llvm-21`) build against
  an `xwin` sysroot, using `../../../limbs/stardust/host/cmake/win32-clang-cl.cmake`.
- **Location:** the tools, the downloaded dependencies and the build go in `$STARDUST_HOST_TOOLS`
  (default `/data/devel/stardust-host`). The build host's root disk is nearly full.
- **Library links:** `build.sh` links JUCE's mixed-case `#pragma comment(lib, ...)` names
  to the lowercase SDK files.
- **C runtime:** the CRT is the static release one in every configuration, so the exe needs
  no Visual C++ redistributable. xwin ships no debug CRT.

## Building (Windows, Visual Studio)

```
cmake -B build -A Win32
cmake --build build --config Release
```

## Dependencies

CMake fetches these at configure time, pinned:

- **JUCE 8.0.15.**
- **Steinberg ASIO SDK 2.3.3.** JUCE needs only `common/iasiodrv.h`.
- **LSP's VST2 header.** This is `vst2.h` from
  [lsp-plugins/lsp-3rd-party](https://github.com/lsp-plugins/lsp-3rd-party/tree/master/include/steinberg),
  a clean-room VST2 interface. `../../../limbs/stardust/host/vst2/aeffect.h` and `../../../limbs/stardust/host/vst2/aeffectx.h` are shims that present
  it under the Steinberg file names JUCE includes. They also rename `__pad1`/`__pad2` to
  `resvd1`/`resvd2`.
