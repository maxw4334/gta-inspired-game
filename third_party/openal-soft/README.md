# OpenAL Soft 1.25.2

Built from the unchanged source of https://github.com/kcat/openal-soft, tag `1.25.2`
(commit b2c48f7718ef3fcf67921a8b6534c4914e328970), as a shared library for each system:

| Folder | Built with | Output through |
|---|---|---|
| windows-x64 | MinGW-w64, static runtime | WASAPI, DirectSound, WinMM |
| windows-arm64 | zig 0.17.1 (clang) | WASAPI, DirectSound, WinMM |
| android/arm64-v8a | NDK 29, API 29, 16 KB pages | OpenSL ES |
| linux-x64 | GCC, for tests | PulseAudio, ALSA |

Options: `-DLIBTYPE=SHARED -DCMAKE_BUILD_TYPE=Release -DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_TESTS=OFF -DALSOFT_INSTALL=OFF
-DALSOFT_EAX=OFF -DALSOFT_ENABLE_MODULES=OFF -DALSOFT_UPDATE_BUILD_VERSION=OFF`, and the backends SDL2, SDL3, Oboe, PipeWire, JACK and
PortAudio off. On Windows also `-DALSOFT_STATIC_LIBGCC=ON -DALSOFT_STATIC_STDCXX=ON -DALSOFT_STATIC_WINPTHREAD=ON` (x64), or
`-DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DALSOFT_BUILD_IMPORT_LIB=OFF` (arm64). On Android `-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384`.

License: LGPL 2.1 or later (`COPYING`), with parts under `BSD-3Clause` and `LICENSE-pffft`. The game opens the library while it runs
(`src/audio/spatial.inl`), so it can be replaced by another build of the same name. Without it the game plays in plain stereo.
