# Vendored dependencies

Used by the d1/ and d2/ CMake builds (see `thirdparty/thirdparty.cmake`).

| Directory | Upstream | Commit |
|-----------|----------|--------|
| sdl12-compat | https://github.com/libsdl-org/sdl12-compat | e5fdbd3fe054f19ffe410275435e38ad17ac2bee |
| sdl-mixer-1.2 | https://github.com/arbruijn/sdl-mixer-1.2 | acd9045c001d85ff8997f4570862a41741ed2a76 |

sdl12-compat has its `test/` and `build-scripts/` directories removed, and the fake CD-ROM audio support (MP3 player, `dr_mp3.h`) removed;
the SDL_CD* functions remain as stubs that report no drives.

sdl-mixer-1.2 has the bundled third-party trees (`external/`), the
Xcode/VisualC project files, the autoconf build (`configure`, `acinclude`,
`build-scripts`, ...), the bundled Timidity (and its code in `music.c`) and some
binary archives removed, since the CMake build uses CMake package discovery
when available and pkg-config as a fallback.

Options (d1 and d2): `VENDORED_SDL12_COMPAT` builds SDL 1.2 on top of SDL2
using sdl12-compat (default ON). SDL_mixer 1.2 is always built from source when `SDLMIXER`
is ON.

Both are linked statically into the game (`SDL12_STATIC` / `SDL_MIXER_STATIC`
options, added to the vendored CMakeLists and forced ON by `thirdparty.cmake`).
sdl12-compat still loads the SDL2 shared library at runtime.

## Newer SDL2 / codec libraries

`thirdparty/fetch-deps.cmake` downloads pinned versions of SDL2, libogg, libvorbis, FLAC,
mpg123, FluidSynth, PhysFS, zlib, libpng and GLEW into `thirdparty/deps/src`; with
`--build` it also builds and installs them into `thirdparty/deps/install`. Run it
with `cmake -P thirdparty/fetch-deps.cmake -- --build` (the `.sh` file is a Unix
compatibility wrapper). If that directory exists
the d1/d2 CMake builds use it instead of the system libraries (delete it to
go back; `cmake -P thirdparty/fetch-deps.cmake -- --clean` does that and also
removes build directories). `thirdparty/deps` is git-ignored.
