# behind-you

Watches your laptop webcam and shows a small popup in the corner of the screen when someone appears behind you.

Status: early development. The main window has a toolbar (camera status, a Statistics button
that opens a window with rates, inference times, alert count and uptime, and the current camera
and detection rates) above two panes side by side, resizable with the splitter between them:
the live webcam preview with detected people boxed, and a log of what happened (alerts, the
camera and detection starting, stopping or coming back), with Clear and Auto-scroll. When a
second person stays in view the app shows a notification in the bottom-right corner of the
primary screen, also while the app is minimized or behind other windows, a red banner over the
preview and a log row. Notifications stack (at most three), vanish after about five seconds,
let clicks through and never take the keyboard. A lost or reconnected camera and a detection
error are reported the same way.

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
