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
