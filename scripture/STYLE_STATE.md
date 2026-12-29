# Project Style State

This file records the local C++ naming and layout conventions so future users or LLMs can continue the project consistently.

## File Layout

- `brain/`: everything in `brain/src/<UNIT>/`, a `.hpp` and its `.cpp` side by side, a folder for each page or
  service of the application, and in it one for each synth, machine and effect, its name in capitals ([the folders](../brain/src/README.md)).
- The firmware in `limbs/`: public headers in `include/`, implementations in `src/`.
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

## Documentation

- Every class and public method carries a documentation comment in **Doxygen** format. Doxygen is
  not obsolete - it is still the only mature C++ tool that also renders dependency, collaboration,
  include and call graphs (through Graphviz `dot`), which is what we want. A nicer HTML front end
  (Doxygen Awesome CSS, or Sphinx + Breathe over Doxygen's XML) is optional and does not change the
  comments.
- Use the `///` triple-slash form with `@` commands (not `/** */`, not `\brief`):
  - Every class: one `/// @brief` line, plus a short paragraph when the role is not obvious.
  - Every public method: `/// @brief`, then `@param` / `@param[out]` for each argument, `@return`
    for non-void results, and `@note` / `@warning` for realtime-safety or lifetime caveats.
  - Templates document `@tparam`; a header may open with a `/// @file` + `@brief`.
  - Member variables that are kept get a trailing `///< ` comment.
- Keep briefs to one sentence; let the naming carry the rest (see the sparse-comments rule above).
- Private helpers are documented when their behavior is non-obvious; trivial ones need not be.
- The generator's settings are in `Doxyfile` at the root (`doxygen` there writes `scripture/api/html`), with
  `HAVE_DOT` for the graphs and without `third_party/` and `upstream/`.
- [manual/](manual/) and [developer/](developer/) change with the code they describe, pictures too; `scripture/tools/wiki.py`
  makes the wiki from them ([developer/wiki.md](developer/wiki.md)).
