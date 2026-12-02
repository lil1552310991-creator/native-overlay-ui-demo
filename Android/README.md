# Android ARM64 source

This is a Root-level overlay experiment, not an APK and not an ordinary installable app. The public source package intentionally excludes the old self-extracting `.sh` builds because those binaries bundled game-recorded audio and online-collected images that are not included in this repository.

## Source layout

Keep `Source/persona-root` and `Source/persona-android-demo` as siblings. The former contains the C++/Java host, tests, CMake and packaging scripts; the latter contains the ImGui source and optional runtime assets.

The original build requires PowerShell, Python 3, CMake, a JDK, Android SDK platform 36, build-tools 36.0.0, NDK 27.2.12479018, and the NDK-bundled CMake 3.22.1/Ninja. The original recipe is preserved in the project history, but a complete package requires a rights-cleared asset pack (tracks, lyrics, covers/background and optional textures). Do not run Root builds on a device unless you understand and have reviewed the produced program.

No device is accessed or modified by compiling the source.
