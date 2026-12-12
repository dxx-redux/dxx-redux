# Vendored sdl12-compat is linked statically (except on Windows); SDL_mixer is shared.
# Shared by d1/ and d2/: builds the vendored SDL 1.2 pieces when requested.
# Include after the options are declared and before any find_package(SDL).
set(DXX_VENDOR_DIR "${CMAKE_CURRENT_LIST_DIR}")

# Libraries built by thirdparty/fetch-deps.sh --build (SDL2, ogg, vorbisfile, flac,
# mpg123, fluidsynth, physfs, zlib, libpng, glew) are used in preference to the system ones when present.
set(DXX_VENDOR_DEPS_PREFIX "${DXX_VENDOR_DIR}/deps/install")
if(CMAKE_CROSSCOMPILING AND CMAKE_C_COMPILER)
    # fetch-deps.sh installs cross builds into install-<compiler triplet>
    get_filename_component(_dxx_cc "${CMAKE_C_COMPILER}" NAME)
    string(REGEX REPLACE "(-gcc|-cc|-clang)(\\.exe)?$" "" _dxx_triplet "${_dxx_cc}")
    set(DXX_VENDOR_DEPS_PREFIX "${DXX_VENDOR_DIR}/deps/install-${_dxx_triplet}")
endif()
if(IS_DIRECTORY "${DXX_VENDOR_DEPS_PREFIX}")
    message(STATUS "Using libraries from ${DXX_VENDOR_DEPS_PREFIX}")
    list(PREPEND CMAKE_PREFIX_PATH "${DXX_VENDOR_DEPS_PREFIX}")
    if(DEFINED ENV{PKG_CONFIG_PATH} AND NOT "$ENV{PKG_CONFIG_PATH}" STREQUAL "")
        set(ENV{PKG_CONFIG_PATH} "${DXX_VENDOR_DEPS_PREFIX}/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")
    else()
        set(ENV{PKG_CONFIG_PATH} "${DXX_VENDOR_DEPS_PREFIX}/lib/pkgconfig")
    endif()
    # sdl12-compat dlopen()s SDL2 at runtime, so the directory must be in the RPATH.
    list(APPEND CMAKE_BUILD_RPATH "${DXX_VENDOR_DEPS_PREFIX}/lib")
endif()

# Windows: the shared libraries built by fetch-deps.sh (DLLs in <prefix>/bin)
# have to sit next to the executable.
set(DXX_VENDOR_DLLS "")
if(WIN32 AND IS_DIRECTORY "${DXX_VENDOR_DEPS_PREFIX}/bin")
    file(GLOB DXX_VENDOR_DLLS "${DXX_VENDOR_DEPS_PREFIX}/bin/*.dll")
endif()
function(dxx_copy_vendor_dlls target)
    set(_dlls ${DXX_VENDOR_DLLS})
    if(WIN32 AND VENDORED_SDL12_COMPAT)
        list(APPEND _dlls "$<TARGET_FILE:SDL>")  # SDL.dll (sdl12-compat)
    endif()
    if(WIN32 AND SDLMIXER)
        list(APPEND _dlls "$<TARGET_FILE:sdl-mixer-1.2>")  # SDL_mixer (shared)
    endif()
    if(_dlls)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_dlls} "$<TARGET_FILE_DIR:${target}>"
            COMMENT "Copying vendored DLLs next to ${target}"
            VERBATIM)
        install(FILES ${_dlls} DESTINATION .)
    endif()
endfunction()

if(VENDORED_SDL12_COMPAT)
    set(SDL12_STATIC ON CACHE BOOL "" FORCE)
    set(SDL12DEVEL OFF CACHE BOOL "" FORCE)
    set(STATICDEVEL OFF CACHE BOOL "" FORCE)
    add_subdirectory("${DXX_VENDOR_DIR}/sdl12-compat" "${CMAKE_BINARY_DIR}/thirdparty/sdl12-compat")
    list(PREPEND CMAKE_MODULE_PATH "${DXX_VENDOR_DIR}/cmake")
endif()

if(SDLMIXER)
    set(SDL_MIXER_STATIC OFF CACHE BOOL "" FORCE)
    add_subdirectory("${DXX_VENDOR_DIR}/sdl-mixer-1.2" "${CMAKE_BINARY_DIR}/thirdparty/sdl-mixer-1.2")
    set(SDL_MIXER_LIBRARY sdl-mixer-1.2)
endif()
