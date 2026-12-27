cmake_minimum_required(VERSION 3.16)

project(pacifi3d LANGUAGES C)

# Default to Release for single-configuration generators
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Choose the build type." FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
        "Debug" "Release" "RelWithDebInfo" "MinSizeRel")
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Prefer GLVND on modern Linux systems when available
if(POLICY CMP0072)
    cmake_policy(SET CMP0072 NEW)
endif()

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

# --- Dependencies: SDL3 + OpenGL + libm ---
find_package(SDL3 REQUIRED CONFIG)
find_package(OpenGL REQUIRED)
find_library(MATH_LIBRARY m)

# --- Main executable ---
set(PACIFI3D_SOURCES
    src/ghost.c
    src/input.c
    src/memory.c
    src/mesh.c
    src/namco.c
    src/pacifi3d.c
    src/pacman.c
    src/rom.c
    src/sound.c
    src/streams.c
    src/video.c
    src/video3d.c
    src/zip.c
    src/z80/Z80.c
    "${ICON_HEADER}"
)

if(WIN32)
    list(APPEND PACIFI3D_SOURCES src/win32/pacman.rc)
    add_executable(pacifi3d WIN32 ${PACIFI3D_SOURCES})
elseif(APPLE)
    set(MACOS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/src/macosx/pacifi3d.icns")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/macosx/Info.plist" MACOS_PLIST_CONTENT)
    string(REPLACE "%VERSION%, " "" MACOS_PLIST_CONTENT "${MACOS_PLIST_CONTENT}")
    string(REPLACE "%VERSION%" "" MACOS_PLIST_CONTENT "${MACOS_PLIST_CONTENT}")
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
    "${CMAKE_CURRENT_SOURCE_DIR}/src/z80"
    "${GENERATED_DIR}"
)

target_compile_definitions(pacifi3d PRIVATE
    "INLINE=static inline"
)

if(WIN32)
    target_compile_definitions(pacifi3d PRIVATE WIN32)
endif()

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(pacifi3d PRIVATE
        -Wall
        -Wno-sign-compare
        -Wunused
        -Wpointer-arith
        -Wbad-function-cast
        -Wcast-align
        -Waggregate-return
        -Wstrict-prototypes
        -Wundef
        -Wformat-security
        -Wwrite-strings
        $<$<CONFIG:Release>:-fstrict-aliasing>
    )
endif()

target_link_libraries(pacifi3d PRIVATE SDL3::SDL3)

if(TARGET OpenGL::GL)
    target_link_libraries(pacifi3d PRIVATE OpenGL::GL)
else()
    target_include_directories(pacifi3d PRIVATE ${OPENGL_INCLUDE_DIR})
    target_link_libraries(pacifi3d PRIVATE ${OPENGL_LIBRARIES})
endif()

if(MATH_LIBRARY)
    target_link_libraries(pacifi3d PRIVATE "${MATH_LIBRARY}")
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
include(GNUInstallDirs)

install(TARGETS pacifi3d
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    BUNDLE DESTINATION .
)

if(WIN32 AND WIN32_RUNTIME_DLLS)
    install(FILES ${WIN32_RUNTIME_DLLS}
        DESTINATION "${CMAKE_INSTALL_BINDIR}"
    )
endif()

install(FILES README.md WHATSNEW
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"
)

install(DIRECTORY doc/
    DESTINATION "${CMAKE_INSTALL_DOCDIR}"
)

install(FILES roms/rom.txt
    DESTINATION "${CMAKE_INSTALL_DATADIR}/pacifi3d/roms"
)

set(CPACK_PACKAGE_NAME "pacifi3d")
set(CPACK_PACKAGE_VENDOR "Pacifi3D")
if(WIN32)
    set(CPACK_GENERATOR "ZIP")
else()
    set(CPACK_GENERATOR "TGZ")
endif()
include(CPack)
