add_executable (d1x-redux
    ai.c
    aipath.c
    automap.c
    bm.c
    bmread.c
    cntrlcen.c
    collide.c
    config.c
    console.c
    controls.c
    credits.c
    custom.c
    digiobj.c
    dumpmine.c
    effects.c
    endlevel.c
    fireball.c
    fuelcen.c
    fvi.c
    game.c
    gamecntl.c
    gamefont.c
    gamemine.c
    gamerend.c
    gamesave.c
    gameseg.c
    gameseq.c
    gauges.c
    hostage.c
    hud.c
    inferno.c
    kconfig.c
    kmatrix.c
    laser.c
    lighting.c
    menu.c
    mglobal.c
    mission.c
    morph.c
    multi.c
    multibot.c
    newdemo.c
    newmenu.c
    object.c
    paging.c
    physics.c
    piggy.c
    player.c
    playsave.c
    polyobj.c
    powerup.c
    render.c
    robot.c
    scores.c
    slew.c
    snddecom.c
    songs.c
    state.c
    switch.c
    terrain.c
    texmerge.c
    text.c
    titles.c
    vclip.c
    wall.c
    weapon.c
    )

include_directories(${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/arch/include)

target_compile_definitions(d1x-redux PUBLIC
    DXX_VERSION_MAJORi=${PROJECT_VERSION_MAJOR}
    DXX_VERSION_MINORi=${PROJECT_VERSION_MINOR}
    DXX_VERSION_MICROi=$<IF:$<BOOL:${PROJECT_VERSION_PATCH}>,${PROJECT_VERSION_PATCH},0>
    )

include(CheckTypeSize)
check_type_size("ssize_t" SIZEOF_SSIZE_T LANGUAGE C)
if(NOT "${SIZEOF_SSIZE_T}" STREQUAL "")
    target_compile_definitions(d1x-redux PUBLIC HAVE_SSIZE_T=1)
endif()

if(OPENGL)
    target_link_libraries(d1x-redux PRIVATE arch_ogl xmodel)
endif()

if(SDLMIXER)
    target_link_libraries(d1x-redux PUBLIC ${SDL_MIXER_LIBRARIES})
endif()

if(EDITOR)
    target_sources(d1x-redux PRIVATE bmread.c)
    target_link_libraries(d1x-redux PRIVATE editor ui)
endif()

if(UDP)
    target_sources(d1x-redux PRIVATE net_udp.c)
    target_sources(d1x-redux PRIVATE mswitch.c)
    if(AUTODL)
        target_sources(d1x-redux PRIVATE autodl.c)
        if(WIN32)
            list(APPEND EXTRA_LIBRARIES winhttp)
        else()
            find_package(CURL REQUIRED)
            target_include_directories(d1x-redux PRIVATE ${CURL_INCLUDE_DIRS})
            list(APPEND EXTRA_LIBRARIES ${CURL_LIBRARIES})
        endif()
    endif()
endif()

if(WIN32)
    list(APPEND EXTRA_LIBRARIES glu32 winmm ws2_32 dbghelp)
    target_link_libraries(d1x-redux PRIVATE arch_win32)
    target_sources(d1x-redux PRIVATE
        ${CMAKE_SOURCE_DIR}/arch/win32/d1x-rebirth.ico
        ${CMAKE_SOURCE_DIR}/arch/win32/d1x-rebirth.rc
        )
    # Version resource
    set(DXX_RC_VERSION_PATCH 0)
    if(PROJECT_VERSION_PATCH)
        set(DXX_RC_VERSION_PATCH ${PROJECT_VERSION_PATCH})
    endif()
    set(DXX_RC_VERSION "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${DXX_RC_VERSION_PATCH}")
    set(DXX_RC_VERSION_COMMA "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${DXX_RC_VERSION_PATCH},0")
    configure_file(${CMAKE_SOURCE_DIR}/arch/win32/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/version.rc @ONLY)
    target_sources(d1x-redux PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/version.rc)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        # The manifest has to be included through the .rc for compatibility with MSYS. However
        # MSVC will automatically generate a manifest using this method - which will cause a
        # collision - so we need to tell it not to.
        target_link_options(d1x-redux PRIVATE "/MANIFEST:NO")
        if(CMAKE_BUILD_TYPE STREQUAL "Debug")
            # Enable Hot Reload for debug builds
            target_link_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Debug>:/INCREMENTAL>)
            target_compile_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Debug>:/ZI>)
        endif()
    endif()

    if(DXX_VENDOR_DLLS OR VENDORED_SDL12_COMPAT)
        dxx_copy_vendor_dlls(d1x-redux)
    else()
        install(FILES
            ${PROJECT_BINARY_DIR}/main/SDL.dll
            ${PROJECT_BINARY_DIR}/main/physfs.dll
            DESTINATION .)
        if(CMAKE_BUILD_TYPE STREQUAL "Debug")
            install(FILES ${PROJECT_BINARY_DIR}/main/zlibd1.dll DESTINATION .)
        else()
            install(FILES ${PROJECT_BINARY_DIR}/main/zlib1.dll DESTINATION .)
        endif()
        if(SDLMIXER)
            install(FILES ${PROJECT_BINARY_DIR}/main/SDL_mixer.dll DESTINATION .)
        endif()
        if(OPENGL)
            if(CMAKE_BUILD_TYPE STREQUAL "Debug")
                install(FILES ${PROJECT_BINARY_DIR}/main/glew32d.dll DESTINATION .)
            else()
                install(FILES ${PROJECT_BINARY_DIR}/main/glew32.dll DESTINATION .)
            endif()
        endif()
        if(PNG)
            if(CMAKE_BUILD_TYPE STREQUAL "Debug")
                install(FILES ${PROJECT_BINARY_DIR}/main/libpng16d.dll DESTINATION .)
            else()
                install(FILES ${PROJECT_BINARY_DIR}/main/libpng16.dll DESTINATION .)
            endif()
        endif()
    endif()
endif()

if(APPLE)
    target_link_libraries(d1x-redux PRIVATE arch_cocoa)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(d1x-redux PRIVATE arch_x11)
    list(APPEND EXTRA_LIBRARIES "X11")
endif()

if(NOT WIN32)
    list(APPEND EXTRA_LIBRARIES "m")
endif()

find_package(SDL 1.2 REQUIRED)
find_package(PhysFS REQUIRED)
if(OPENGL)
    find_package(OpenGL REQUIRED)
    find_package(GLEW REQUIRED)
    list(APPEND EXTRA_LIBRARIES GLEW::GLEW)
endif()
if(PNG)
    find_package(PNG REQUIRED)
    list(APPEND EXTRA_LIBRARIES PNG::PNG)
endif()
target_include_directories(d1x-redux PUBLIC ${SDL_INCLUDE_DIR} ${PHYSFS_INCLUDE_DIR})
target_link_libraries(d1x-redux PRIVATE 2d 3d arch_sdl iff maths mem misc texmap)
target_link_libraries(d1x-redux PUBLIC ${OPENGL_LIBRARY} ${SDL_LIBRARY} ${SDL_MIXER_LIBRARY} ${PHYSFS_LIBRARY} ${EXTRA_LIBRARIES})
target_sources(d1x-redux PRIVATE vers_id.c)
install(TARGETS d1x-redux RUNTIME DESTINATION .)

if(MSVC AND NOT "${VCPKG_INSTALLED_DIR}" STREQUAL "" AND NOT "${VCPKG_TARGET_TRIPLET}" STREQUAL "")
    find_file(SDL2FILE NAMES SDL2.dll REQUIRED
        PATHS "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin"
        NO_DEFAULT_PATH)
    add_custom_command(TARGET d1x-redux POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${SDL2FILE}"
            $<TARGET_FILE_DIR:d1x-redux>)
endif()
