# Native Overlay UI Demo

A cross-platform UI prototype with a Windows/Direct3D 11 preview and an Android ARM64 overlay implementation.

> This is a standalone interface/demo project. The Android implementation is a Root-only overlay experiment, not an APK or a normal consumer app. It is not connected to a real game host.

## Repository layout

- `PC/Source/` — Windows C++20 source and Dear ImGui dependency.
- `PC/Builds/Windows-x64/` — Windows demo executable and its adjacent `assets/` runtime pack. Extract/clone the whole directory structure before running.
- `Android/Source/persona-root/` and `Android/Source/persona-android-demo/` — Android ARM64 C++/Java source and the ImGui source used by the build; keep these directories side by side.
- `Android/Builds/ARM64-Root/` — two self-extracting Root shell builds for ARM64 Android. These are not APK files. See `Android/README.md` before use.
- `PC/licenses/`, `Android/licenses/` — notices for included third-party components and fonts.
- `ASSET_PROVENANCE.md` — publisher confirmation regarding public redistribution authorization for bundled media/builds.

## Included demo resources

The replaceable demo resource pack is included. The runtime files are:

- Catalogue: `tracks.tsv`
- Lyrics/track data: `song-1.tsv`, `song-2.tsv`, `song-3.tsv`, `song-4.tsv`, `song-5.tsv`
- Audio: `song-1.mp3`, `song-2.mp3`, `song-3.mp3`, `song-4.mp3`, `song-5.mp3`
- Background: `bg.jpg`
- Covers: `cover-1.jpg`, `cover-2.jpg`, `cover-3.jpg`, `cover-4.jpg`, `cover-5.jpg`
- Optional textures: `panel-shadow.png`, `row-type.png`, `row-type.tsv`

The publisher confirmed public redistribution authorization for the bundled assets; see `ASSET_PROVENANCE.md`.

## Build: Windows

Requirements: CMake 3.24+, Ninja, and a C++20 Windows x64 compiler. From `PC/Source`:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix .\LocalDemo
```

The install step copies the source asset pack into the output directory.

## Build and run: Android

See `Android/README.md` for toolchain requirements, build steps, and the two Root build variants. Running them requires an ARM64 Android device and Root privileges. Review the code and understand the effects before running any Root-level program.

## License

Project code is offered under the MIT License in `LICENSE`. Third-party code and fonts remain under their respective licenses in the `licenses` directories. The project license does not replace any third-party asset notices.
