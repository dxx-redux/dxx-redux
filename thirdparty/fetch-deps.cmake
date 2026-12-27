# Download (and optionally build) known-good releases of SDL2, libogg,
# libvorbis (vorbisfile), FLAC, mpg123, FluidSynth, PhysFS, zlib, libpng and GLEW
# into thirdparty/deps.
#
#   cmake -P thirdparty/fetch-deps.cmake
#   cmake -P thirdparty/fetch-deps.cmake -- --build
#   cmake -P thirdparty/fetch-deps.cmake -- --clean
#   cmake -P thirdparty/fetch-deps.cmake -- --clean --build
#
# Sources go to   thirdparty/deps/src/
# Install prefix  thirdparty/deps/install/   (override: DEPS_PREFIX=/some/dir)
#                 thirdparty/deps/install-<triplet>/ when cross compiling
#
# Versions are pinned in this script. Override one with e.g.
# -DSDL2_VERSION=2.30.0 or SDL2_VERSION=2.30.0 in the environment.
#
# Cross compiling: set CMAKE_TOOLCHAIN_FILE to a toolchain file. The install
# prefix is added to the toolchain's CMAKE_FIND_ROOT_PATH so the libraries can
# find each other. FluidSynth also needs a cross-built glib, which this script
# doesn't provide; it is skipped automatically for Windows and macOS targets.
#
# A compiler and a CMake-supported build tool or IDE are still required for
# --build. No curl, tar, Bash, grep, sed, make, or Ninja is required by this
# script itself.

cmake_minimum_required(VERSION 3.21)

function(fatal message_text)
    message(FATAL_ERROR "${message_text}")
endfunction()

function(log message_text)
    message(STATUS "==> ${message_text}")
endfunction()

function(get_setting name default output)
    if(DEFINED ${name} AND NOT "${${name}}" STREQUAL "")
        set(value "${${name}}")
    elseif(DEFINED ENV{${name}} AND NOT "$ENV{${name}}" STREQUAL "")
        set(value "$ENV{${name}}")
    else()
        set(value "${default}")
    endif()
    set(${output} "${value}" PARENT_SCOPE)
endfunction()

set(do_build FALSE)
set(do_clean FALSE)
set(found_argument_separator FALSE)
if(CMAKE_ARGC GREATER 0)
    math(EXPR last_argument "${CMAKE_ARGC} - 1")
    foreach(argument_index RANGE 0 ${last_argument})
        set(argument "${CMAKE_ARGV${argument_index}}")
        if(NOT found_argument_separator)
            if(argument STREQUAL "--")
                set(found_argument_separator TRUE)
            endif()
            continue()
        endif()
        if(argument STREQUAL "--")
            continue()
        elseif(argument STREQUAL "--build")
            set(do_build TRUE)
        elseif(argument STREQUAL "--clean")
            set(do_clean TRUE)
        elseif(argument STREQUAL "--help" OR argument STREQUAL "-h")
            message("Download and optionally build the pinned third-party dependencies.\n\n"
                    "Usage:\n"
                    "  cmake -P thirdparty/fetch-deps.cmake\n"
                    "  cmake -P thirdparty/fetch-deps.cmake -- --build\n"
                    "  cmake -P thirdparty/fetch-deps.cmake -- --clean\n"
                    "  cmake -P thirdparty/fetch-deps.cmake -- --clean --build\n\n"
                    "There is intentionally no --latest mode. Set dependency versions\n"
                    "with -DNAME_VERSION=value or matching environment variables.")
            return()
        else()
            fatal("unknown argument: ${argument}")
        endif()
    endforeach()
endif()

get_filename_component(here "${CMAKE_CURRENT_LIST_FILE}" DIRECTORY)
get_setting("DEPS_DIR" "${here}/deps" deps)
get_filename_component(deps "${deps}" ABSOLUTE)
set(src "${deps}/src")

set(jobs "")
if(DEFINED JOBS AND NOT "${JOBS}" STREQUAL "")
    set(jobs "${JOBS}")
elseif(DEFINED ENV{JOBS} AND NOT "$ENV{JOBS}" STREQUAL "")
    set(jobs "$ENV{JOBS}")
endif()

set(host_system "${CMAKE_HOST_SYSTEM_NAME}")
set(target_system "${host_system}")
set(toolchain_file "")
if(DEFINED CMAKE_TOOLCHAIN_FILE AND NOT "${CMAKE_TOOLCHAIN_FILE}" STREQUAL "")
    set(toolchain_file "${CMAKE_TOOLCHAIN_FILE}")
elseif(DEFINED ENV{CMAKE_TOOLCHAIN_FILE} AND NOT "$ENV{CMAKE_TOOLCHAIN_FILE}" STREQUAL "")
    set(toolchain_file "$ENV{CMAKE_TOOLCHAIN_FILE}")
endif()

set(host "")
set(build_suffix "")
if(toolchain_file)
    get_filename_component(toolchain_file "${toolchain_file}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
    file(MAKE_DIRECTORY "${deps}")
    file(TO_CMAKE_PATH "${toolchain_file}" toolchain_file_cmake)
    set(print_compiler_file "${deps}/print-cc.cmake")
    file(WRITE "${print_compiler_file}"
        "include(\"${toolchain_file_cmake}\")\n"
        "message(\"SYSTEM=\${CMAKE_SYSTEM_NAME}\")\n"
        "message(\"CC=\${CMAKE_C_COMPILER}\")\n")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -P "${print_compiler_file}"
        RESULT_VARIABLE print_result
        OUTPUT_VARIABLE print_output
        ERROR_VARIABLE print_error
    )
    if(NOT print_result EQUAL 0)
        fatal("could not inspect CMAKE_TOOLCHAIN_FILE:\n${print_output}${print_error}")
    endif()
    string(REGEX MATCH "SYSTEM=([^\r\n]*)" _system_match "${print_output}")
    set(target_system "${CMAKE_MATCH_1}")
    string(REGEX MATCH "CC=([^\r\n]*)" _compiler_match "${print_output}")
    set(cross_compiler "${CMAKE_MATCH_1}")
    if(cross_compiler)
        get_filename_component(cross_compiler "${cross_compiler}" NAME)
        string(REGEX REPLACE "(-gcc|-cc|-clang)(\\.exe)?$" "" host "${cross_compiler}")
    endif()
    if(NOT host)
        set(host "cross")
    endif()
    set(build_suffix "-${host}")
    log("cross compiling for ${host} (${target_system}) (toolchain ${toolchain_file})")
endif()

if(DEFINED DEPS_PREFIX AND NOT "${DEPS_PREFIX}" STREQUAL "")
    set(prefix "${DEPS_PREFIX}")
elseif(DEFINED ENV{DEPS_PREFIX} AND NOT "$ENV{DEPS_PREFIX}" STREQUAL "")
    set(prefix "$ENV{DEPS_PREFIX}")
elseif(host)
    set(prefix "${deps}/install-${host}")
else()
    set(prefix "${deps}/install")
endif()
get_filename_component(prefix "${prefix}" ABSOLUTE)

set(prefix_for_check "${prefix}")
cmake_path(HAS_ROOT_PATH prefix_for_check has_root_path)
cmake_path(HAS_RELATIVE_PART prefix_for_check has_relative_part)
if(has_root_path AND NOT has_relative_part)
    fatal("refusing to use a filesystem root as the install prefix '${prefix}'")
endif()

if(do_clean)
    log("removing ${prefix}")
    file(REMOVE_RECURSE "${prefix}")
    file(GLOB build_dirs LIST_DIRECTORIES true "${src}/*/dxx-build*")
    foreach(build_dir IN LISTS build_dirs)
        if(IS_DIRECTORY "${build_dir}")
            log("removing ${build_dir}")
            file(REMOVE_RECURSE "${build_dir}")
        endif()
    endforeach()
    if(NOT do_build)
        return()
    endif()
endif()

function(download name url)
    set(source_dir "${src}/${name}")
    set(marker "${source_dir}/.unpacked")
    if(EXISTS "${marker}")
        file(READ "${marker}" old_url)
        string(STRIP "${old_url}" old_url)
        if(old_url STREQUAL "${url}" AND IS_DIRECTORY "${source_dir}")
            message(STATUS "${name}: already unpacked (${url})")
            return()
        endif()
    endif()

    get_filename_component(archive_name "${url}" NAME)
    set(archive "${src}/.dl-${name}-${archive_name}")
    set(staging "${src}/.${name}-extract")
    log("${name}: ${url}")
    file(MAKE_DIRECTORY "${src}")
    file(REMOVE_RECURSE "${source_dir}" "${staging}")

    set(download_ok FALSE)
    foreach(attempt RANGE 1 3)
        file(REMOVE "${archive}")
        file(DOWNLOAD "${url}" "${archive}" SHOW_PROGRESS STATUS download_status)
        list(GET download_status 0 download_code)
        if(download_code EQUAL 0)
            set(download_ok TRUE)
            break()
        endif()
        list(GET download_status 1 download_message)
        message(WARNING "${name}: download attempt ${attempt} failed: ${download_message}")
    endforeach()
    if(NOT download_ok)
        fatal("could not download ${url}")
    endif()

    file(MAKE_DIRECTORY "${staging}")
    file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${staging}")
    file(GLOB extracted LIST_DIRECTORIES true "${staging}/*")
    list(LENGTH extracted extracted_count)
    if(NOT extracted_count EQUAL 1)
        fatal("expected one top-level directory in ${archive}, found ${extracted_count}")
    endif()
    list(GET extracted 0 extracted_root)
    if(NOT IS_DIRECTORY "${extracted_root}")
        fatal("expected ${archive} to contain one top-level directory")
    endif()
    file(RENAME "${extracted_root}" "${source_dir}")
    file(REMOVE_RECURSE "${staging}" "${archive}")
    file(WRITE "${marker}" "${url}\n")
endfunction()

get_setting("SDL2_VERSION" "2.32.10" sdl2)
get_setting("LIBOGG_VERSION" "1.3.6" ogg)
get_setting("LIBVORBIS_VERSION" "1.3.7" vorbis)
get_setting("FLAC_VERSION" "1.5.0" flac)
get_setting("MPG123_VERSION" "1.34.1" mpg123)
get_setting("FLUIDSYNTH_VERSION" "2.6.3" fluid)
get_setting("PHYSFS_VERSION" "3.2.0" physfs)
get_setting("ZLIB_VERSION" "1.3.2" zlib)
get_setting("LIBPNG_VERSION" "1.6.59" png)
get_setting("GLEW_VERSION" "2.3.1" glew)

set(want_fluid TRUE)
if(target_system STREQUAL "Windows" OR target_system STREQUAL "Darwin")
    set(want_fluid FALSE)
endif()

if(want_fluid)
    set(fluid_summary "${fluid}")
else()
    set(fluid_summary "disabled")
endif()
message(STATUS "SDL2 ${sdl2}, libogg ${ogg}, libvorbis ${vorbis}, FLAC ${flac}, mpg123 ${mpg123}, FluidSynth ${fluid_summary}, PhysFS ${physfs}, zlib ${zlib}, libpng ${png}, GLEW ${glew}")
if(NOT want_fluid)
    message(STATUS "FluidSynth is skipped for Windows and macOS targets")
endif()

download(sdl2 "https://github.com/libsdl-org/SDL/releases/download/release-${sdl2}/SDL2-${sdl2}.tar.gz")
download(libogg "https://downloads.xiph.org/releases/ogg/libogg-${ogg}.tar.xz")
download(libvorbis "https://downloads.xiph.org/releases/vorbis/libvorbis-${vorbis}.tar.xz")
download(flac "https://downloads.xiph.org/releases/flac/flac-${flac}.tar.xz")
download(mpg123 "https://mpg123.de/download/mpg123-${mpg123}.tar.bz2")
if(want_fluid)
    download(fluidsynth "https://github.com/FluidSynth/fluidsynth/archive/refs/tags/v${fluid}.tar.gz")
endif()
download(physfs "https://github.com/icculus/physfs/archive/refs/tags/release-${physfs}.tar.gz")
download(zlib "https://github.com/madler/zlib/releases/download/v${zlib}/zlib-${zlib}.tar.xz")
download(libpng "https://github.com/pnggroup/libpng/archive/refs/tags/v${png}.tar.gz")
download(glew "https://github.com/nigels-com/glew/releases/download/glew-${glew}/glew-${glew}.tgz")

if(NOT do_build)
    message("")
    message("Sources unpacked in ${src}. Re-run with --build to build and install them.")
    return()
endif()

file(MAKE_DIRECTORY "${prefix}")

set(generator_args)
if(DEFINED CMAKE_GENERATOR AND NOT "${CMAKE_GENERATOR}" STREQUAL "")
    list(APPEND generator_args -G "${CMAKE_GENERATOR}")
elseif(DEFINED ENV{CMAKE_GENERATOR} AND NOT "$ENV{CMAKE_GENERATOR}" STREQUAL "")
    list(APPEND generator_args -G "$ENV{CMAKE_GENERATOR}")
endif()

set(toolchain_args)
if(toolchain_file)
    file(TO_CMAKE_PATH "${toolchain_file}" toolchain_file_cmake)
    set(wrapper "${deps}/toolchain-wrapper.cmake")
    file(TO_CMAKE_PATH "${prefix}" prefix_cmake)
    file(WRITE "${wrapper}"
        "include(\"${toolchain_file_cmake}\")\n"
        "list(APPEND CMAKE_FIND_ROOT_PATH \"${prefix_cmake}\")\n")
    list(APPEND toolchain_args "-DCMAKE_TOOLCHAIN_FILE=${wrapper}")
endif()

function(build_dependency name)
    set(source_dir "${src}/${name}")
    if(SOURCE_SUBDIR)
        set(source_dir "${source_dir}/${SOURCE_SUBDIR}")
    endif()
    set(build_dir "${src}/${name}/dxx-build${build_suffix}")
    log("building ${name}")

    set(configure_command
        "${CMAKE_COMMAND}" -S "${source_dir}" -B "${build_dir}"
        ${generator_args}
        -DCMAKE_BUILD_TYPE=Release
        "-DCMAKE_INSTALL_PREFIX=${prefix}"
        -DCMAKE_INSTALL_LIBDIR=lib
        "-DCMAKE_PREFIX_PATH=${prefix}"
        "-DCMAKE_INSTALL_RPATH=${prefix}/lib"
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5
        -DBUILD_SHARED_LIBS=ON
        ${toolchain_args}
        ${ARGN}
    )
    execute_process(COMMAND ${configure_command} RESULT_VARIABLE configure_result)
    if(NOT configure_result EQUAL 0)
        fatal("configuration failed for ${name}")
    endif()

    set(build_command "${CMAKE_COMMAND}" --build "${build_dir}" --config Release --parallel)
    if(jobs)
        list(APPEND build_command "${jobs}")
    endif()
    execute_process(COMMAND ${build_command} RESULT_VARIABLE build_result)
    if(NOT build_result EQUAL 0)
        fatal("build failed for ${name}")
    endif()

    execute_process(
        COMMAND "${CMAKE_COMMAND}" --install "${build_dir}" --config Release
        RESULT_VARIABLE install_result
    )
    if(NOT install_result EQUAL 0)
        fatal("install failed for ${name}")
    endif()
endfunction()

set(sdl_options -DSDL_TEST=OFF -DSDL_TESTS=OFF)
if(host STREQUAL "i586-w64-mingw32")
    list(APPEND sdl_options -DSDL_SSE=OFF -DSDL_SSE2=OFF -DSDL_SSE3=OFF)
endif()
build_dependency(sdl2 ${sdl_options})
build_dependency(zlib
    -DZLIB_BUILD_TESTING=OFF
    -DZLIB_BUILD_STATIC=OFF
    -DZLIB_BUILD_SHARED=ON
)
build_dependency(libpng
    -DPNG_SHARED=ON
    -DPNG_STATIC=OFF
    -DPNG_TESTS=OFF
    -DPNG_TOOLS=OFF
    -DPNG_FRAMEWORK=OFF
)
set(SOURCE_SUBDIR "build/cmake")
build_dependency(glew -DBUILD_UTILS=OFF)
set(SOURCE_SUBDIR "")
build_dependency(physfs
    -DPHYSFS_BUILD_STATIC=OFF
    -DPHYSFS_BUILD_SHARED=ON
    -DPHYSFS_BUILD_TEST=OFF
    -DPHYSFS_BUILD_DOCS=OFF
)

if(target_system STREQUAL "Windows")
    file(READ "${src}/libogg/CMakeLists.txt" libogg_cmake)
    string(FIND "${libogg_cmake}" "if(WIN32 AND BUILD_SHARED_LIBS)" libogg_match)
    if(NOT libogg_match EQUAL -1)
        string(REPLACE "if(WIN32 AND BUILD_SHARED_LIBS)"
            "if(MSVC AND BUILD_SHARED_LIBS)" libogg_cmake "${libogg_cmake}")
        file(WRITE "${src}/libogg/CMakeLists.txt" "${libogg_cmake}")
    endif()
endif()
build_dependency(libogg -DINSTALL_DOCS=OFF)

if(target_system STREQUAL "Windows")
    file(READ "${src}/libvorbis/lib/CMakeLists.txt" libvorbis_cmake)
    string(REGEX MATCH "if\\(WIN32\\)\\n[^\\n]*\\.def\\)" libvorbis_match "${libvorbis_cmake}")
    if(libvorbis_match)
        string(REGEX REPLACE "if\\(WIN32\\)(\\n[^\\n]*\\.def\\))"
            "if(MSVC)\\1" libvorbis_cmake "${libvorbis_cmake}")
        file(WRITE "${src}/libvorbis/lib/CMakeLists.txt" "${libvorbis_cmake}")
    endif()
endif()
build_dependency(libvorbis -DBUILD_TESTING=OFF)
build_dependency(flac
    -DBUILD_CXXLIBS=OFF
    -DBUILD_PROGRAMS=OFF
    -DBUILD_EXAMPLES=OFF
    -DBUILD_TESTING=OFF
    -DBUILD_DOCS=OFF
    -DINSTALL_MANPAGES=OFF
    -DWITH_OGG=ON
)

set(SOURCE_SUBDIR "ports/cmake")
build_dependency(mpg123 -DBUILD_LIBOUT123=OFF -DBUILD_PROGRAMS=OFF -DNETWORK=OFF)
set(SOURCE_SUBDIR "")

if(want_fluid)
    build_dependency(fluidsynth
        -Denable-sdl2=OFF
        -Denable-sdl3=OFF
        -Denable-alsa=OFF
        -Denable-pulseaudio=OFF
        -Denable-pipewire=OFF
        -Denable-jack=OFF
        -Denable-oss=OFF
        -Denable-dbus=OFF
        -Denable-readline=OFF
        -Denable-network=OFF
        -Denable-aufile=ON
        -Denable-libsndfile=OFF
        -Denable-opensles=OFF
        -Denable-portaudio=OFF
        -Denable-waveout=OFF
        -Denable-dsound=OFF
        -Denable-wasapi=OFF
        -Denable-coreaudio=OFF
        -Denable-coremidi=OFF
        -Denable-midishare=OFF
        -Denable-oboe=OFF
    )
endif()

message(STATUS "done")
message("Installed into ${prefix}")
message("Re-run cmake for d1/ or d2/; the build picks it up automatically.")
if(toolchain_file)
    message("")
    message("Cross compiling: configure the game with the wrapper toolchain file:")
    message("  cmake -S d1 -B build-d1 -DCMAKE_TOOLCHAIN_FILE=${deps}/toolchain-wrapper.cmake")
endif()
