cmake_minimum_required(VERSION 3.21)

# Collect the PDB files of the MSVC build into one zip per architecture.
# Run from the repository root with:
#   cmake [-DARCH=x86] -P contrib/packaging/windows/build_symbols.cmake
if(NOT DEFINED DXX_SOURCE_DIR)
    get_filename_component(DXX_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
else()
    get_filename_component(DXX_SOURCE_DIR "${DXX_SOURCE_DIR}" ABSOLUTE)
endif()

if(NOT DEFINED D1_BUILD_DIR)
    set(D1_BUILD_DIR "${DXX_SOURCE_DIR}/buildd1")
endif()
if(NOT DEFINED D2_BUILD_DIR)
    set(D2_BUILD_DIR "${DXX_SOURCE_DIR}/buildd2")
endif()
if(NOT DEFINED DXX_OUTPUT_DIR)
    set(DXX_OUTPUT_DIR "${DXX_SOURCE_DIR}")
endif()
if(NOT DEFINED ARCH)
    set(ARCH x64)
endif()

get_filename_component(D1_BUILD_DIR "${D1_BUILD_DIR}" ABSOLUTE BASE_DIR "${DXX_SOURCE_DIR}")
get_filename_component(D2_BUILD_DIR "${D2_BUILD_DIR}" ABSOLUTE BASE_DIR "${DXX_SOURCE_DIR}")
get_filename_component(DXX_OUTPUT_DIR "${DXX_OUTPUT_DIR}" ABSOLUTE BASE_DIR "${DXX_SOURCE_DIR}")

# Name the zip after the version tag of HEAD, without the "v", or else the commit hash.
if(NOT DXX_VERSION)
    find_program(GIT_EXECUTABLE git)
    if(GIT_EXECUTABLE)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" tag --points-at HEAD --list "v*"
            WORKING_DIRECTORY "${DXX_SOURCE_DIR}"
            OUTPUT_VARIABLE DXX_VERSION
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        # Use the first one if there are several
        string(REGEX REPLACE "[\r\n].*" "" DXX_VERSION "${DXX_VERSION}")
        string(REGEX REPLACE "^v" "" DXX_VERSION "${DXX_VERSION}")
        if(NOT DXX_VERSION)
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" rev-parse --short HEAD
                WORKING_DIRECTORY "${DXX_SOURCE_DIR}"
                OUTPUT_VARIABLE DXX_VERSION
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET
            )
        endif()
    endif()
endif()
if(NOT DXX_VERSION)
    set(DXX_VERSION unknown)
endif()

# SDL2 is built as a DLL, even though the triplet is named "static".
set(triplet "${ARCH}-windows-static-sdl2-release")

file(MAKE_DIRECTORY "${DXX_OUTPUT_DIR}")
set(temp_dir "${DXX_OUTPUT_DIR}/symbolstemp")
file(REMOVE_RECURSE "${temp_dir}")

function(collect_symbols pretty_name build_dir)
    foreach(pdb IN ITEMS "${build_dir}/main/${pretty_name}.pdb"
        "${build_dir}/vcpkg_installed/${triplet}/bin/SDL2.pdb")
        if(NOT EXISTS "${pdb}")
            message(FATAL_ERROR "Required symbol file does not exist: ${pdb}")
        endif()
        file(COPY "${pdb}" DESTINATION "${temp_dir}/${pretty_name}")
    endforeach()
endfunction()

collect_symbols(d1x-redux "${D1_BUILD_DIR}")
collect_symbols(d2x-redux "${D2_BUILD_DIR}")

if(ARCH STREQUAL "x64")
    set(zip_suffix "")
else()
    set(zip_suffix "-${ARCH}")
endif()
set(zip_file "${DXX_OUTPUT_DIR}/dxx-redux-${DXX_VERSION}-symbols${zip_suffix}.zip")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar cf "${zip_file}" --format=zip -- d1x-redux d2x-redux
    WORKING_DIRECTORY "${temp_dir}"
    RESULT_VARIABLE result
)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "Could not create ${zip_file}")
endif()

file(REMOVE_RECURSE "${temp_dir}")
message(STATUS "Created ${zip_file}")
