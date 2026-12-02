# Windows PC build and demo

Run `Builds/Windows-x64/ui_preview_144.exe` from its directory with the adjacent `assets/` directory intact. The demo assets and executable are included.

Build from this directory with CMake 3.24+, Ninja, and a C++20 Windows x64 compiler:

```powershell
cmake -S Source -B Source/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build Source/build --parallel
ctest --test-dir Source/build --output-on-failure
cmake --install Source/build --prefix .\LocalDemo
```

The build installs the matching assets from `Source/projects/persona/generated/`.
