# behind-you

Watches your laptop webcam and shows a small popup in the corner of the screen when someone appears behind you.

Status: early development. The app currently opens a window with a live webcam preview; person
detection and the popup are not implemented yet.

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
5. Run the app: `build\msvc\Release\behind-you.exe`. Diagnostics (camera errors, versions) go to the console.
6. Export the model: see [models/README.md](models/README.md).

## License

behind-you is licensed under the [GNU AGPL-3.0](LICENSE).

Third-party components:

| Component | License |
|---|---|
| [OpenCV](https://opencv.org) | Apache-2.0 |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT |
| [YOLOv8](https://github.com/ultralytics/ultralytics) (model and weights, © Ultralytics) | AGPL-3.0 |
