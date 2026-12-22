<p align="center">
  <img src="assets/behind-you.ico" alt="behind-you logo" width="128" height="128">
</p>

<h1 align="center">behind-you</h1>

<p align="center">
  Get an alert when someone is behind you. Windows app that uses your laptop webcam to detect a person walking up behind you and shows a desktop notification. Runs locally.
</p>

<p align="center">
  <a href="https://en.cppreference.com/w/cpp/20"><img src="https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white" alt="C++20"></a>
  <a href="https://learn.microsoft.com/vcpkg/"><img src="https://img.shields.io/badge/vcpkg-manifest%20mode-B8860B?style=flat-square" alt="vcpkg in manifest mode"></a>
  <br>
  <a href="https://opencv.org"><img src="https://img.shields.io/badge/OpenCV-4.14-5C3EE8?style=flat-square&logo=opencv&logoColor=white" alt="OpenCV 4.14"></a>
  <a href="https://github.com/ultralytics/ultralytics"><img src="https://img.shields.io/badge/YOLOv8n-ONNX-0B23A9?style=flat-square&logo=onnx&logoColor=white" alt="YOLOv8n exported to ONNX"></a>
  <a href="https://github.com/ocornut/imgui"><img src="https://img.shields.io/badge/Dear%20ImGui-1.93%20docking-4B6EAF?style=flat-square" alt="Dear ImGui 1.93, docking branch"></a>
  <a href="https://learn.microsoft.com/windows/win32/direct3d11/atoc-dx-graphics-direct3d-11"><img src="https://img.shields.io/badge/Direct3D-11-107C10?style=flat-square" alt="Direct3D 11"></a>
  <a href="https://github.com/catchorg/Catch2"><img src="https://img.shields.io/badge/Catch2-3.16-8A2BE2?style=flat-square" alt="Catch2 3.16"></a>
  <br>
  <img src="https://img.shields.io/badge/platform-Windows%20x64-0078D4?style=flat-square" alt="Platform: Windows x64">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-AGPL--3.0-A42E2B?style=flat-square&logo=gnu&logoColor=white" alt="License: AGPL-3.0"></a>
</p>

<p align="center">
  <img src="assets/behind-you%20showcase.png" alt="The behind-you window: two people boxed in the camera preview, a red &quot;Someone is behind you&quot; banner, the event log, and a notification in the bottom-right corner of the screen" width="850">
</p>

What is done and what comes next: [ROADMAP.md](ROADMAP.md).

## Build (Windows)

Requirements: Visual Studio 2026 with the C++ workload (includes vcpkg), CMake ≥ 3.25.

1. Set `VCPKG_ROOT` to a vcpkg checkout, e.g. the one bundled with Visual Studio:
   `C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg`
2. Configure (the first run builds OpenCV through vcpkg and takes a while):
   ```sh
   cmake --preset msvc
   ```
3. Build:
   ```sh
   cmake --build --preset release
   ```
4. Run the tests:
   ```sh
   ctest --preset release
   ```
5. Export the model: see [models/README.md](models/README.md).
6. Run the app from the repository root: `build\msvc\Release\behind-you.exe`
   (or `--model <path>` for another export). Without a model the preview still runs, with
   detection off. Diagnostics (camera errors, versions, alerts) go to the console.

   `--demo-notifications` raises one notification of each kind at start-up, a second apart, to
   see them stack and vanish without a second person in view. Each also gets a log row, marked
   "(demo)".

   The camera opens at 1280×720. Media Foundation hardware transforms are off by default: on the
   target laptop (Intel UHD 630) they slowed camera startup from ~2.0 s to ~6.0 s to the first
   frame, with the same detection FPS and CPU (3 runs each). To turn them on, e.g. on a machine
   where they help, set `OPENCV_VIDEOIO_MSMF_ENABLE_HW_TRANSFORMS=1`.

## License

behind-you is licensed under the [GNU AGPL-3.0](LICENSE).

Third-party components:

| Component | License |
|---|---|
| [OpenCV](https://opencv.org) | Apache-2.0 |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT |
| [YOLOv8](https://github.com/ultralytics/ultralytics) (model and weights, © Ultralytics) | AGPL-3.0 |
