# Android ARM64 Root build and demo

`Builds/ARM64-Root/` contains two self-extracting shell builds. They are not APKs and require an ARM64 Android device with Root access and MT Manager to run. Run only one variant at a time. The package unpacks temporarily into memory and rerunning the same file closes its instance.

| File | Hide island | Volume key restores capsule | Long-press star offers exit |
|---|---|---|---|
| `灵动岛-仅隐藏版.sh` | Long-press island for about 0.65 seconds | Yes | No exit entry |
| `灵动岛-隐藏加退出版.sh` | Long-press island for about 0.65 seconds | Yes | Confirmation dialog; tap CLOSE |

## Source and assets

Keep `Source/persona-root` and `Source/persona-android-demo` side by side. The former contains the C++/Java host, tests, CMake and packaging scripts; the latter contains the ImGui source and shared assets.

## Rebuild on Windows

Requires PowerShell, Python 3, CMake, a JDK, Android SDK platform 36, build-tools 36.0.0, NDK 27.2.12479018, and the NDK-bundled CMake 3.22.1/Ninja. In `Source/persona-root`, use the original build recipe:

```powershell
$ErrorActionPreference='Stop'
foreach ($edition in 'OFF','ON') {
    cmake -S . -B build "-DPERSONA_ALLOW_EXIT=$edition"
    if ($LASTEXITCODE) { throw 'Configure failed' }
    .\build-root.ps1
    $name = if ($edition -eq 'ON') {'灵动岛-隐藏加退出版.sh'} else {'灵动岛-仅隐藏版.sh'}
    python packaging/build.py out/bundle "dist/$name"
    if ($LASTEXITCODE) { throw 'Packaging failed' }
}
```

The build creates Root shell packages under `Source/persona-root/dist`. Review source and understand the implications before running with Root. This repository does not automatically access or modify a device.
