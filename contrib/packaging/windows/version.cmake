# Set DXX_VERSION, used in the zip names, to the version tag of HEAD, without the "v",
# or else the commit hash. Expects DXX_SOURCE_DIR.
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
