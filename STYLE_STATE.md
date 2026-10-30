# Project Style State

This file records the local C++ naming and layout conventions so future users or LLMs can continue the project consistently.

## File Layout

- Public project headers live in `include/`.
- Implementations live in `src/`.
- Project-owned filenames start with a capital letter, for example `Wifi.hpp`, `Wifi.cpp`, `Led.hpp`, and `Main.cpp`.
- External contract filenames may keep required spelling. `lwipopts.h` must stay lowercase because lwIP includes that exact filename.

## Naming

- Classes use PascalCase: `Wifi`, `Led`, `Uart`.
- Member functions use lower camel case: `printLine`, `isConnected`, `startConnect`.
- Free functions and static helpers use lower camel case and start lowercase: `deadlineReached`, `linkStatusToString`.
- Class member variables use lower camel case, start lowercase, and do not use a trailing underscore: `networkInterface`, `connectInProgress`, `nextReportMs`.
- Constants use lower camel case without a `k` prefix: `statusReportIntervalMs`, `wifiSsid`, `connectedHeartbeatPeriodMs`.
- Parameters and local variables use lower camel case: `nowMs`, `targetMs`, `ipAddressBuffer`.

## Formatting

- C++ standard is C++17.
- Prefer simple classes with narrow responsibilities.
- Keep comments sparse and only where they clarify non-obvious behavior.
- Keep SDK-required C configuration macros in their expected uppercase form.
