# The licenses of everything in the web version, in one file
set(WEB_LICENSES "${GENERATED_DIR}/licenses.txt")
set(LINE "\n------------------------------------------------------------------------\n\n")

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/web/licenses.txt" TEXT)
string(REPLACE "%VERSION%" "${PROJECT_VERSION}" TEXT "${TEXT}")
foreach(PART
    "SDL;${sdl3_SOURCE_DIR}/LICENSE.txt"
    "jgz80;${CMAKE_CURRENT_SOURCE_DIR}/src/jgz80/LICENSE"
    "puff;${CMAKE_CURRENT_SOURCE_DIR}/src/puff/puff.h"
    "Emscripten;${EMSCRIPTEN_ROOT_PATH}/LICENSE"
    "musl;${EMSCRIPTEN_ROOT_PATH}/system/lib/libc/musl/COPYRIGHT"
    "Pacifi3D;${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
    list(GET PART 0 NAME)
    list(GET PART 1 FROM)
    file(READ "${FROM}" LICENSE_TEXT)
    if(NAME STREQUAL "puff")
        # the comment which it starts with
        string(FIND "${LICENSE_TEXT}" "*/" END)
        math(EXPR END "${END} - 2")
        string(SUBSTRING "${LICENSE_TEXT}" 2 ${END} LICENSE_TEXT)
    endif()
    string(APPEND TEXT "${LINE}${NAME}\n\n${LICENSE_TEXT}")
endforeach()
file(WRITE "${WEB_LICENSES}" "${TEXT}")
