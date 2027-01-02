DXX-Redux
=========

Descent 1&2 source port based on [DXX-Retro](https://github.com/CDarrow/DXX-Retro).

Building in Visual Studio
-------------------------

- Open the d1 or d2 folder in Visual Studio with 'Open a folder' or Open > CMake
  Project...

- Wait until CMake generation finishes

- Select Startup Item main/d1x-redux.exe

- Optionally select Debug > Debug and Launch Settings for d1x-redux and add
  below the line starting with "name":
  `"args": [ "-hogdir", "c:\\game-data-folder" ]`

Building in msys2 / Linux
-------------------------

- Install the required packages

  - msys2 (use the 'MSYS2 UCRT64' entry in the Start menu)

    `pacman -S git mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-physfs
    mingw-w64-ucrt-x86_64-sdl2-compat mingw-w64-ucrt-x86_64-libpng mingw-w64-ucrt-x86_64-glew
    mingw-w64-ucrt-x86_64-libvorbis mingw-w64-ucrt-x86_64-flac mingw-w64-ucrt-x86_64-mpg123`

  - Debian/Ubuntu

    `apt install build-essential git cmake libphysfs-dev libsdl2-dev libpng-dev libglew-dev libflac-dev
    libvorbis-dev libmpg123-dev libfluidsynth-dev libcurl4-openssl-dev`

  - Fedora

    `sudo dnf install make gcc-c++ git cmake physfs-devel sdl2-compat-devel libpng-devel glew-devel
    flac-devel libvorbis-devel mpg123-devel fluidsynth-devel libcurl-devel`

  - Arch Linux

    `pacman -S base-devel git cmake physfs sdl2 libpng glew flac libvorbis mpg123 fluidsynth curl`

- Get the source code from github

  `git clone https://github.com/dxx-redux/dxx-redux`

- Enter the dxx-redux directory

  `cd dxx-redux`

- Enter the the d1 or d2 directory

  `cd d1`

- Set the build options

  `cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo`

  (see `cmake -B build -L` for more options)

- Build the code

  `cmake --build build`

  (add `-j4` to use 4 cores)

Making a release
----------------

The main menu tells players when GitHub's latest release is newer than their game. On Windows, pressing U
downloads that release's zip, replaces the game's files and starts it again. On Linux and Mac, or if the
game's folder can't be written to, it opens the download page. For that to work:

- The tag is `v` and the version, like `v1.3` or `v1.3.1`, and the version in `d1/CMakeLists.txt` and
  `d2/CMakeLists.txt` is the same. If it's older, the game keeps offering the update after it's installed.

- The Windows zips are named as they were for 1.2: `d1x-redux-1.2.zip` (64-bit) and `d1x-redux-1.2-x86.zip`, and
  the same for `d2x-redux`, with exactly what's after the `v` in the tag. The "Package - MSVC" workflow names them
  like that if the tag is there when it runs.

- `d1x-redux.exe` or `d2x-redux.exe` is at the top of its zip, or in the one folder that's there.
