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
find_package(Threads REQUIRED)

find_package(PkgConfig QUIET)

# Prefer CMake package targets from fetch-deps.cmake, but support system codec
# development packages that only provide pkg-config metadata.
function(dxx_find_codec out_var cmake_package cmake_target pkg_var pkg_module)
	find_package(${cmake_package} CONFIG QUIET)
	if(TARGET ${cmake_target})
		set(${out_var} ${cmake_target} PARENT_SCOPE)
		return()
	endif()
	if(NOT PKG_CONFIG_FOUND)
		find_package(PkgConfig REQUIRED)
	endif()
	pkg_check_modules(${pkg_var} REQUIRED IMPORTED_TARGET ${pkg_module})
	set(${out_var} PkgConfig::${pkg_var} PARENT_SCOPE)
endfunction()

dxx_find_codec(SDL_MIXER_OGG Ogg Ogg::ogg OGG ogg)
dxx_find_codec(SDL_MIXER_VORBISFILE Vorbis Vorbis::vorbisfile VORBISFILE vorbisfile)
dxx_find_codec(SDL_MIXER_FLAC FLAC FLAC::FLAC FLAC flac)
dxx_find_codec(SDL_MIXER_MPG123 mpg123 MPG123::libmpg123 LIBMPG123 libmpg123)

# MIDI playback uses the native macOS implementation on Apple platforms.
if(APPLE)
	target_sources(sdl-mixer-1.2 PRIVATE
		native_midi/native_midi_macosx.c)
	target_include_directories(sdl-mixer-1.2 PRIVATE
		native_midi)
	target_compile_definitions(sdl-mixer-1.2 PRIVATE
		MID_MUSIC USE_NATIVE_MIDI)
	target_link_libraries(sdl-mixer-1.2 PUBLIC
		"-framework AudioToolbox")
elseif(NOT WIN32)
	# FluidSynth is required on non-Windows, non-macOS platforms (a host
	# FluidSynth must not leak into a cross build).
	dxx_find_codec(SDL_MIXER_FLUIDSYNTH FluidSynth FluidSynth::libfluidsynth FLUIDSYNTH fluidsynth)
endif()
# The *_DYNAMIC macros (OGG_DYNAMIC, FLAC_DYNAMIC, MPG123_DYNAMIC,
# FLUIDSYNTH_DYNAMIC) are intentionally not defined: the codec libraries below
# are linked directly instead of being loaded with SDL_LoadObject().
target_compile_definitions(sdl-mixer-1.2 PRIVATE
	WAV_MUSIC OGG_MUSIC MP3_MUSIC FLAC_MUSIC)
if(SDL_MIXER_FLUIDSYNTH)
	target_compile_definitions(sdl-mixer-1.2 PRIVATE
		MID_MUSIC USE_FLUIDSYNTH_MIDI)
	target_link_libraries(sdl-mixer-1.2 PUBLIC ${SDL_MIXER_FLUIDSYNTH})
endif()

target_include_directories(sdl-mixer-1.2 PRIVATE ${SDL_INCLUDE_DIRS})
target_link_libraries(sdl-mixer-1.2 PUBLIC
	SDL::SDL
	${SDL_MIXER_OGG}
	${SDL_MIXER_VORBISFILE}
	${SDL_MIXER_FLAC}
	${SDL_MIXER_MPG123})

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
