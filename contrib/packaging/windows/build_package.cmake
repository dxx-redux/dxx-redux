cmake_minimum_required(VERSION 3.21)

# Run from the repository root with:
#   cmake [-DARCH=x86] -P contrib/packaging/windows/build_package.cmake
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

get_filename_component(D1_BUILD_DIR "${D1_BUILD_DIR}" ABSOLUTE BASE_DIR "${DXX_SOURCE_DIR}")
get_filename_component(D2_BUILD_DIR "${D2_BUILD_DIR}" ABSOLUTE BASE_DIR "${DXX_SOURCE_DIR}")
get_filename_component(DXX_OUTPUT_DIR "${DXX_OUTPUT_DIR}" ABSOLUTE BASE_DIR "${DXX_SOURCE_DIR}")

if(NOT DEFINED DXX_GIT_HASH OR NOT DXX_GIT_HASH)
    find_program(GIT_EXECUTABLE git)
    if(GIT_EXECUTABLE)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" rev-parse --short HEAD
            WORKING_DIRECTORY "${DXX_SOURCE_DIR}"
            OUTPUT_VARIABLE DXX_GIT_HASH
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
    endif()
endif()
if(NOT DXX_GIT_HASH)
    set(DXX_GIT_HASH unknown)
endif()

file(MAKE_DIRECTORY "${DXX_OUTPUT_DIR}")
set(DXX_TEMP_DIR "${DXX_OUTPUT_DIR}/packagetemp")

function(build_package package_id pretty_name game_name build_dir)
    set(main_dir "${build_dir}/main")
    set(executable "${main_dir}/${game_name}.exe")
    set(ini_file "${DXX_SOURCE_DIR}/${package_id}/${package_id}x-default.ini")
    set(package_dir "${DXX_TEMP_DIR}/${pretty_name}")
    if(ARCH STREQUAL "x86")
        set(zip_suffix "-x86")
    else()
        set(zip_suffix "")
    endif()
    set(zip_file "${DXX_OUTPUT_DIR}/${pretty_name}-${DXX_GIT_HASH}${zip_suffix}.zip")

    foreach(file_path IN ITEMS "${executable}"
        "${DXX_SOURCE_DIR}/COPYING.txt"
        "${DXX_SOURCE_DIR}/ChangeLog.txt"
        "${ini_file}")
        if(NOT EXISTS "${file_path}")
            message(FATAL_ERROR "Required package file does not exist: ${file_path}")
        endif()
    endforeach()

    file(GLOB dlls LIST_DIRECTORIES false "${main_dir}/*.dll")
    if(NOT dlls)
        message(FATAL_ERROR "No DLLs found in ${main_dir}")
    endif()

    file(REMOVE_RECURSE "${package_dir}")

    # Keep these copies explicit to match the shell package script.
    file(COPY "${executable}" DESTINATION "${package_dir}")
    file(COPY "${DXX_SOURCE_DIR}/COPYING.txt" DESTINATION "${package_dir}")
    file(COPY "${DXX_SOURCE_DIR}/ChangeLog.txt" DESTINATION "${package_dir}")
    file(COPY "${ini_file}" DESTINATION "${package_dir}")
    foreach(dll IN LISTS dlls)
        file(COPY "${dll}" DESTINATION "${package_dir}")
    endforeach()

    # Name the files individually, so they end up in the root of the zip.
    file(GLOB package_files RELATIVE "${package_dir}" "${package_dir}/*")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E tar cf "${zip_file}" --format=zip -- ${package_files}
        WORKING_DIRECTORY "${package_dir}"
        RESULT_VARIABLE result
    )
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Could not create ${zip_file}")
    endif()

    file(REMOVE_RECURSE "${package_dir}")
    message(STATUS "Created ${zip_file}")
endfunction()

file(MAKE_DIRECTORY "${DXX_TEMP_DIR}")
build_package(d1 d1x-redux d1x-redux "${D1_BUILD_DIR}")
build_package(d2 d2x-redux d2x-redux "${D2_BUILD_DIR}")
file(REMOVE_RECURSE "${DXX_TEMP_DIR}")
