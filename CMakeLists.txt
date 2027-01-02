cmake_minimum_required(VERSION 3.16)

# Update this and WHATSNEW before tagging a release
project(pacifi3d VERSION 0.5.0 LANGUAGES C)

option(PACIFI3D_BUNDLED_SDL
    "Download SDL3 and build it into the executable, as used for releases" OFF)
if(EMSCRIPTEN)
    set(PACIFI3D_BUNDLED_SDL ON) # there is no other
endif()
option(PACIFI3D_TESTS "Build what tests/run.py needs, on Linux" OFF)
option(PACIFI3D_SANITIZE "Stop at memory mistakes, which is slower" OFF)

# Default to Release for single-configuration generators
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose the build type." FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
        "Debug" "Release" "RelWithDebInfo" "MinSizeRel")
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# --- Generate icon.h from src/icon.bmp (pure CMake for cross-compiling) ---
set(GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(ICON_HEADER "${GENERATED_DIR}/icon.h")
file(MAKE_DIRECTORY "${GENERATED_DIR}")

add_custom_command(
    OUTPUT "${ICON_HEADER}"
    COMMAND "${CMAKE_COMMAND}"
        "-DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/src/icon.bmp"
        "-DOUTPUT=${ICON_HEADER}"
        "-DSYMBOL=icon"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/bin2h.cmake"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/bin2h.cmake"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/icon.bmp"
    COMMENT "Generating icon.h from src/icon.bmp"
    VERBATIM
)

# --- Dependencies: SDL3 + libm. OpenGL is found by SDL when the game runs ---
if(PACIFI3D_BUNDLED_SDL)
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    # Don't require the Visual C++ runtime to be installed either
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    FetchContent_Declare(SDL3
        URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
        URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
    )
    FetchContent_MakeAvailable(SDL3)
else()
    find_package(SDL3 REQUIRED CONFIG)
endif()
find_library(MATH_LIBRARY m)

# --- Main executable ---
set(PACIFI3D_SOURCES
    src/cutscene.c
    src/fruit.c
    src/ghost.c
    src/input.c
    src/matrix.c
    src/memory.c
    src/mesh.c
    src/options.c
    src/pacifi3d.c
    src/pacman.c
    src/render.c
    src/rom.c
    src/settings.c
    src/sound.c
    src/torn.c
    src/touch.c
    src/video.c
    src/video3d.c
    src/wsg.c
    src/zip.c
    src/jgz80/z80.c      # https://github.com/carmiker/jgz80 at 15762e3, unchanged
    src/puff/puff.c      # https://github.com/madler/zlib contrib/puff at v1.4, unchanged
    "${ICON_HEADER}"
)

if(WIN32)
    # Name, version and manifest, as virus scanners distrust anonymous programs
    configure_file(src/win32/version.h.in "${GENERATED_DIR}/version.h" @ONLY)
    list(APPEND PACIFI3D_SOURCES src/win32/pacman.rc)
    if(MSVC)
        # Merged with the linker's own manifest. MinGW gets it from pacman.rc
        list(APPEND PACIFI3D_SOURCES src/win32/pacifi3d.manifest)
    endif()
    add_executable(pacifi3d WIN32 ${PACIFI3D_SOURCES})
elseif(ANDROID)
    # SDL's Java code loads this, see android/build.gradle
    list(APPEND PACIFI3D_SOURCES src/android/choose.c)
    add_library(pacifi3d SHARED ${PACIFI3D_SOURCES})
    set_target_properties(pacifi3d PROPERTIES OUTPUT_NAME main)
elseif(EMSCRIPTEN)
    # For web/web.js, which starts it
    add_executable(pacifi3d ${PACIFI3D_SOURCES})
    target_link_options(pacifi3d PRIVATE
        -sENVIRONMENT=web -sMODULARIZE -sEXPORT_NAME=createPacifi3D -sINVOKE_RUN=0
        -sEXPORTED_RUNTIME_METHODS=callMain,FS,IDBFS -lidbfs.js
        -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
        -sALLOW_MEMORY_GROWTH -sSTACK_SIZE=1MB)
elseif(APPLE)
    set(MACOS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/src/macosx/pacifi3d.icns")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/macosx/Info.plist" MACOS_PLIST_CONTENT)
    string(REPLACE "%VERSION%" "${PROJECT_VERSION}" MACOS_PLIST_CONTENT "${MACOS_PLIST_CONTENT}")
    set(MACOS_PLIST "${GENERATED_DIR}/Info.plist")
    file(WRITE "${MACOS_PLIST}" "${MACOS_PLIST_CONTENT}")

    set_source_files_properties("${MACOS_ICON}" PROPERTIES
        MACOSX_PACKAGE_LOCATION Resources)
    add_executable(pacifi3d MACOSX_BUNDLE ${PACIFI3D_SOURCES} "${MACOS_ICON}")
    set_target_properties(pacifi3d PROPERTIES
        OUTPUT_NAME "Pacifi3D"
        MACOSX_BUNDLE_INFO_PLIST "${MACOS_PLIST}"
    )
else()
    add_executable(pacifi3d ${PACIFI3D_SOURCES})
endif()

target_include_directories(pacifi3d PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${GENERATED_DIR}"
)

target_compile_definitions(pacifi3d PRIVATE
    "PACIFI3D_VERSION=\"${PROJECT_VERSION}\""
)

if(WIN32)
    target_compile_definitions(pacifi3d PRIVATE WIN32)
endif()

if(APPLE)
    target_compile_definitions(pacifi3d PRIVATE GL_SILENCE_DEPRECATION)
    # An unsigned app won't run on Apple silicon. "-" needs no certificate.
    add_custom_command(TARGET pacifi3d POST_BUILD
        COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:pacifi3d>"
        VERBATIM
    )
endif()

if(MSVC)
    target_compile_definitions(pacifi3d PRIVATE
        _CRT_SECURE_NO_WARNINGS)
    # jgz80 needs these, which other compilers define. Windows is little endian
    target_compile_definitions(pacifi3d PRIVATE
        __ORDER_LITTLE_ENDIAN__=1234 __ORDER_BIG_ENDIAN__=4321 __BYTE_ORDER__=1234)
    # without conversions between number types, as for GCC and Clang
    target_compile_options(pacifi3d PRIVATE /W3 /wd4244 /wd4305)
    # No build time, so that the same code gives the same file
    target_link_options(pacifi3d PRIVATE /Brepro)
elseif(MINGW)
    target_link_options(pacifi3d PRIVATE -Wl,--no-insert-timestamp)
endif()

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(pacifi3d PRIVATE
        -Wall
        -Wextra
        -Wno-unused-parameter
        -Wno-sign-compare
        -Wunused
        -Wpointer-arith
        -Wbad-function-cast
        -Wcast-align
        -Wstrict-prototypes
        -Wundef
        -Wformat-security
        -Wwrite-strings
        -Wshadow
        -Wmissing-prototypes
        -Wredundant-decls
        $<$<CONFIG:Release>:-fstrict-aliasing>
    )
    # GCC only has this from version 14
    include(CheckCCompilerFlag)
    check_c_compiler_flag(-Wmissing-variable-declarations HAS_MISSING_VARIABLES)
    if(HAS_MISSING_VARIABLES)
        target_compile_options(pacifi3d PRIVATE -Wmissing-variable-declarations)
    endif()
endif()

target_link_libraries(pacifi3d PRIVATE SDL3::SDL3)

if(MATH_LIBRARY)
    target_link_libraries(pacifi3d PRIVATE "${MATH_LIBRARY}")
endif()

if(PACIFI3D_SANITIZE)
    target_compile_options(pacifi3d PRIVATE -g -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(pacifi3d PRIVATE -fsanitize=address,undefined)
endif()

if(PACIFI3D_TESTS)
    # so that the driver can see into the game
    set_target_properties(pacifi3d PROPERTIES ENABLE_EXPORTS ON)
    if(UNIX AND NOT APPLE)
        add_library(driver MODULE tests/driver.c)
        target_link_libraries(driver PRIVATE SDL3::SDL3 ${CMAKE_DL_LIBS})
        add_executable(zipcheck tests/zipcheck.c src/puff/puff.c)
        target_link_libraries(zipcheck PRIVATE SDL3::SDL3)
        foreach(TEST_TARGET driver zipcheck)
            target_compile_options(${TEST_TARGET} PRIVATE -Wall -Wextra -Wno-unused-parameter)
        endforeach()
    endif()

    # The viewer is all of the game except for its main file. It works on Windows too
    set(VIEWER_SOURCES ${PACIFI3D_SOURCES})
    list(FILTER VIEWER_SOURCES INCLUDE REGEX "^src/.*\\.c$")
    list(REMOVE_ITEM VIEWER_SOURCES src/pacifi3d.c)
    add_executable(viewer tests/viewer.c ${VIEWER_SOURCES})
    foreach(PROPERTY COMPILE_DEFINITIONS COMPILE_OPTIONS INCLUDE_DIRECTORIES LINK_LIBRARIES LINK_OPTIONS)
        get_target_property(VALUE pacifi3d ${PROPERTY})
        if(VALUE)
            set_target_properties(viewer PROPERTIES ${PROPERTY} "${VALUE}")
        endif()
    endforeach()
endif()

# Windows needs SDL3.dll next to the executable
if(WIN32 AND TARGET SDL3::SDL3-shared)
    set(WIN32_RUNTIME_DLLS "$<TARGET_FILE:SDL3::SDL3-shared>")
    add_custom_command(TARGET pacifi3d POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            ${WIN32_RUNTIME_DLLS}
            "$<TARGET_FILE_DIR:pacifi3d>"
        COMMENT "Copying SDL3.dll"
        VERBATIM
    )
endif()

# --- Install & Packaging ---
# The game runs from its own folder, with roms/ next to it. ROMs must never be
# distributed, so only name files here and never whole directories of ROMs.
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "${CMAKE_BINARY_DIR}/dist" CACHE PATH "" FORCE)
endif()

if(EMSCRIPTEN)
    # a folder for a web server, instead of the packages below
        include(cmake/weblicenses.cmake)
    install(FILES "$<TARGET_FILE:pacifi3d>" "$<TARGET_FILE_DIR:pacifi3d>/pacifi3d.wasm"
        web/index.html web/web.js web/web.css web/manifest.json
        web/icon.svg web/icon-192.png web/icon-512.png web/icon-maskable.png
        web/icon-apple.png "${WEB_LICENSES}"
        DESTINATION .)
    return()
endif()

install(TARGETS pacifi3d
    RUNTIME DESTINATION .
    BUNDLE DESTINATION .
)

if(WIN32 AND WIN32_RUNTIME_DLLS)
    install(FILES ${WIN32_RUNTIME_DLLS} DESTINATION .)
endif()

install(FILES README.md WHATSNEW LICENSE DESTINATION .)
# goes with every copy, at the same place as the README links to
install(FILES src/jgz80/LICENSE DESTINATION src/jgz80)
install(FILES
    doc/third-person.png doc/first-person.png doc/chase.png
    doc/classic.png doc/night.png doc/neon.png
    DESTINATION doc
)
install(FILES roms/rom.txt DESTINATION roms)

set(CPACK_PACKAGE_VENDOR "Pacifi3D")
if(WIN32)
    set(PACKAGE_PLATFORM "windows-x64")
elseif(APPLE)
    set(PACKAGE_PLATFORM "macos")
else()
    string(TOLOWER "${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}" PACKAGE_PLATFORM)
endif()
set(CPACK_PACKAGE_FILE_NAME "pacifi3d-${PROJECT_VERSION}-${PACKAGE_PLATFORM}")
if(WIN32 OR APPLE)
    set(CPACK_GENERATOR "ZIP")
else()
    set(CPACK_GENERATOR "TGZ")
endif()
include(CPack)
