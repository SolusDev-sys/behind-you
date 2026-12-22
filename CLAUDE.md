# behind-you

Windows desktop app: watches the laptop webcam and shows a Steam-style "friend online" popup in a screen corner when someone appears behind the user.

Milestones and open objectives: [ROADMAP.md](ROADMAP.md).

## Stack (decided, don't change without asking)
- C++20, MSVC, CMake presets, vcpkg manifest mode (`vcpkg.json`)
- OpenCV 4.14 (`dnn`, `videoio` via MSMF) for capture and inference
- YOLOv8n exported to ONNX (`models/`, see `models/README.md`); only class 0 (person) matters
- Dear ImGui, docking branch (vcpkg feature `docking-experimental`), with Win32 + DX11 backends for the UI; multi-viewports put notifications in OS windows of their own
- License: AGPL-3.0 (required by YOLOv8)

## Hardware target
i5-9300H, Intel UHD 630, no discrete GPU. Integrated laptop webcam. Inference runs on CPU unless measurements justify otherwise.

## Targets (starting values; revise when measured)
- Popup within ~250 ms of a second person appearing
- ≥ 15 FPS detection on CPU
- Low CPU use while idle

## Core behaviour
- The user is always in frame. Alert on an **additional** person (≥ 2 people), not on "any person".
- Require the condition for several consecutive frames before alerting (no flicker), and apply a cooldown between alerts.
- The popup must never steal keyboard focus.

## Commands
```sh
cmake --preset msvc                  # configure (requires the VCPKG_ROOT environment variable)
cmake --build --preset release       # build
build\msvc\Release\behind-you.exe    # run
ctest --preset release               # tests
```

## Code conventions

### Naming and layout
- Files: `snake_case.cpp` / `snake_case.hpp`. Sources live in `src/`, tests in `tests/`.
- Types `PascalCase`; functions and variables `camelCase`; constants `kPascalCase`; private members `trailingUnderscore_`.
- Everything lives in namespace `behind_you`. Use an anonymous namespace for file-local helpers.
- Formatting: 4-space indent, 100-column limit, opening brace on the same line.
- Headers start with `#pragma once`.
- Include order, with groups separated by blank lines: the file's own header, then the standard library, then third-party (`<opencv2/...>`, `<imgui.h>`, `<windows.h>`), then project headers.

### Resources and errors
- RAII for everything. No raw `new`/`delete`. COM/D3D objects are held in `Microsoft::WRL::ComPtr`, Win32 handles in small owning wrappers.
- Expected failures (camera missing, model file missing) return `std::optional` or `bool` and log the reason to stderr. Exceptions are only for truly exceptional cases.
- OpenCV throws `cv::Exception`. Catch it at module boundaries; never let it escape a thread.

### Real-time code
- Threads are `std::jthread` with `std::stop_token`. Never detach a thread.
- Shared state is guarded by a mutex or is an atomic, and the comment says which.
- No heap allocation per frame in the capture or detection loop. Reuse `cv::Mat` buffers.
- No blocking calls (file I/O, sleeps, waiting on the UI) on the detection thread.

### Output and formatting
- Console output is C++-style: `std::cout << std::format(...)` for stdout, `std::cerr << ...` for diagnostics. No `printf`/`fprintf`/`puts`.
- Formatting into a fixed buffer uses `std::format_to_n`, not `snprintf`; copying a string into one uses `copyTruncated` (`src/fixed_text.hpp`).
- Functions that print take `std::ostream&`, not `FILE*`, so tests can pass a `std::ostringstream`.
- Exceptions, where C++-style would break the code's logic:
  - Real-time paths (capture/detection loops, per-frame UI code): `std::format` allocates a `std::string`, so use `std::format_to_n` into a stack or preallocated buffer. One-off messages on error or state-change paths may use `std::format`.
  - Third-party printf-style APIs (`ImGui::Text`, `ImGui::TextColored`, ...) keep their format strings.
- Flush with `std::cout.flush()` / `std::endl` where output must not wait for exit (stdout is fully buffered when redirected).

### Comments and tests
- Comments explain *why*, not *what*.
- Each module gets Catch2 tests in `tests/`. Bug fixes come with a test that reproduces the bug.

## Rules
- Never claim a speedup or accuracy change without showing benchmark/eval output.
- Performance work: one change at a time, measured before and after; profile before optimizing.
- No new dependencies without asking.
- Warnings are errors (`/W4 /WX`); fix them, don't suppress them.
- Never commit model weights or recordings of people.
