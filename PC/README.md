# Windows PC build

The source is under `Source/`. Build with CMake 3.24+, Ninja, and a C++20 Windows x64 compiler. The repository includes a previously built executable under `Builds/Windows-x64/`, but does not include the original music/image/lyric resource pack, so the EXE is not a self-contained demo here.

Build and test from this directory:

```powershell
cmake -S Source -B Source/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build Source/build --parallel
ctest --test-dir Source/build --output-on-failure
```

The project expects media files listed in the top-level README for the complete preview. Only use resources you created or have permission to redistribute. The build may compile without those media files; the full demo runtime requires a compatible pack.
