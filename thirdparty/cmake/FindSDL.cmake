# FindSDL override: use the vendored sdl12-compat when VENDORED_SDL12_COMPAT
# is on, otherwise fall back to CMake's stock FindSDL module.
if(VENDORED_SDL12_COMPAT AND TARGET SDL)
    set(SDL_FOUND TRUE)
    set(SDL_VERSION_STRING "${sdl12_compat_VERSION}")
    set(SDL_INCLUDE_DIR "${DXX_VENDOR_DIR}/sdl12-compat/include/SDL;${DXX_VENDOR_DIR}/sdl12-compat/include")
    set(SDL_INCLUDE_DIRS "${SDL_INCLUDE_DIR}")
    set(SDL_LIBRARY SDL)
    set(SDL_LIBRARIES SDL)
else()
    list(REMOVE_ITEM CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}")
    include(${CMAKE_ROOT}/Modules/FindSDL.cmake)
    list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}")
endif()
