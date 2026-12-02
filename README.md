# Native Overlay UI Demo

A cross-platform UI prototype with a Windows/Direct3D 11 preview and an Android ARM64 overlay implementation.

> This repository contains interface/demo code only. It is not connected to a game or a real host. The Android implementation is a Root-only overlay experiment, not an APK and not a normal consumer app.

## Repository layout

- `PC/Source/` — Windows C++20 source and Dear ImGui dependency.
- `PC/Builds/Windows-x64/ui_preview_144.exe` — previously built Windows demo executable. The resource pack is intentionally not included, so this binary is not a self-contained runnable demo in this repository.
- `Android/Source/persona-root/` and `Android/Source/persona-android-demo/` — Android ARM64 C++/Java source and the ImGui source used by the build. Keep these directories side by side.
- `PC/licenses/`, `Android/licenses/` — notices for included third-party components and fonts.

## Resource pack intentionally omitted

The original demonstration used music recorded from a game, online-collected images, and song/lyric data. They are not included here because being replaceable placeholders does not itself grant permission to redistribute them publicly. No Android self-extracting Root build is included because those builds bundle the same media. Add only assets that you created or are licensed to redistribute, and preserve the required notices.

The runtime asset directory expects the following files (intentionally not included):

- Catalogue: `tracks.tsv`
- Track metadata/lyrics: `song-1.tsv`, `song-2.tsv`, `song-3.tsv`, `song-4.tsv`, `song-5.tsv`
- Audio: `song-1.mp3`, `song-2.mp3`, `song-3.mp3`, `song-4.mp3`, `song-5.mp3`
- Background: `bg.jpg`
- Covers: `cover-1.jpg`, `cover-2.jpg`, `cover-3.jpg`, `cover-4.jpg`, `cover-5.jpg`
- Optional UI textures: `panel-shadow.png`, `row-type.png`, and its metadata `row-type.tsv`

The source compiles without the omitted media, but the full interactive preview needs a compatible resource pack.

## Build: Windows

Requirements: CMake 3.24+, Ninja, and a C++20 Windows x64 compiler. From `PC/Source`:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

For a complete runtime demo, place a rights-cleared resource pack at the path passed to the program (or in the installed `assets` directory). See `PC/README.md`.

## Build: Android

See `Android/README.md` for the Android toolchain and packaging steps. Building or running the overlay requires an ARM64 Android device and Root privileges. Review the source and understand the impact before running any Root-level program. No device operation is performed by this repository's build instructions.

## License

Project code is offered under the MIT License in `LICENSE`. Third-party code and fonts remain under their respective licenses in the `licenses` directories. This license does not cover trademarks, third-party game assets, or any user-supplied media.
