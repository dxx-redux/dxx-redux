cmake_minimum_required(VERSION 3.16)
project(sdl-mixer-1.2)

option(SDL_MIXER_STATIC "Build SDL_mixer as a static library" OFF)
if(SDL_MIXER_STATIC)
	set(SDL_MIXER_LIBTYPE STATIC)
else()
	set(SDL_MIXER_LIBTYPE SHARED)
endif()

add_library(sdl-mixer-1.2 ${SDL_MIXER_LIBTYPE}
	dynamic_flac.c
	dynamic_fluidsynth.c 
	dynamic_mod.c
	dynamic_mp3.c
	dynamic_ogg.c
	effect_position.c
	effects_internal.c
	effect_stereoreverse.c
	load_aiff.c
	load_flac.c
	load_ogg.c
	load_voc.c
	mixer.c
	mp3utils.c
	music.c
	music_cmd.c
	music_flac.c
	music_fluidsynth.c
	music_mad.c
	music_mod.c
	music_modplug.c
	music_mpg.c
	music_ogg.c
	wavestream.c
	SDL_mixer.h
)

add_library(sdl-mixer-1.2::sdl-mixer-1.2 ALIAS sdl-mixer-1.2)

find_package(SDL 1.2 REQUIRED)

find_package(PkgConfig REQUIRED) 
pkg_check_modules(OGG REQUIRED IMPORTED_TARGET ogg)
#pkg_check_modules(VORBIS REQUIRED IMPORTED_TARGET vorbis)
pkg_check_modules(VORBISFILE REQUIRED IMPORTED_TARGET vorbisfile)
pkg_check_modules(FLAC REQUIRED IMPORTED_TARGET flac)
pkg_check_modules(LIBMPG123 REQUIRED IMPORTED_TARGET libmpg123)
pkg_check_modules(FLUIDSYNTH REQUIRED IMPORTED_TARGET fluidsynth)
# The *_DYNAMIC macros (OGG_DYNAMIC, FLAC_DYNAMIC, MPG123_DYNAMIC,
# FLUIDSYNTH_DYNAMIC) are intentionally not defined: the codec libraries below
# are linked directly instead of being loaded with SDL_LoadObject().
target_compile_definitions(sdl-mixer-1.2 PRIVATE
	WAV_MUSIC OGG_MUSIC MP3_MUSIC FLAC_MUSIC
	MID_MUSIC USE_FLUIDSYNTH_MIDI)

target_include_directories(sdl-mixer-1.2 PRIVATE ${SDL_INCLUDE_DIRS})
target_link_libraries(sdl-mixer-1.2 PUBLIC
	SDL::SDL
	PkgConfig::OGG
	#PkgConfig::VORBIS
	PkgConfig::VORBISFILE
	PkgConfig::FLAC
	PkgConfig::LIBMPG123
	PkgConfig::FLUIDSYNTH)

#target_include_directories(
#	sdl-mixer-1.2 PUBLIC
#    "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>"
#    "$<INSTALL_INTERFACE:.>")
target_include_directories(sdl-mixer-1.2 PUBLIC
	"${CMAKE_CURRENT_LIST_DIR}")
include(GNUInstallDirs)
install(
    TARGETS              sdl-mixer-1.2
    EXPORT               "${TARGETS_EXPORT_NAME}"
    LIBRARY DESTINATION  "${CMAKE_INSTALL_LIBDIR}"
    ARCHIVE DESTINATION  "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION  "${CMAKE_INSTALL_BINDIR}"
    INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(
    FILES SDL_mixer.h
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
