# ============================================================================
# Miyoo A30 dependency setup for the Perfect Dark PC port.
#
# Included from the top-level CMakeLists when -DMIYOO_A30=ON.  The actual
# toolchain file lives outside the repository in the A30 build tree (mounted
# at /a30build inside the container); this file only points CMake at the A30
# root filesystem and the Khronos headers exported alongside it.
# ============================================================================

if(NOT MIYOO_A30)
    return()
endif()

set(A30_SYSROOT "/workspace/miyooa30" CACHE PATH "Miyoo A30 target root filesystem")
set(A30_LIBDIR "${A30_SYSROOT}/usr/miyoo/lib" CACHE PATH "A30 runtime libraries")
set(A30_GLIBDIR "${A30_SYSROOT}/usr/lib" CACHE PATH "A30 GLES/EGL libraries")

set(A30_SDL2_INCLUDE_DIR "/workspace/SDL2-2.26.1/include" CACHE PATH "SDL2 headers")
set(A30_SDL2_LIBRARY "${A30_LIBDIR}/libSDL2-2.0.so.0" CACHE FILEPATH "SDL2 runtime library")

# Khronos GLES2/EGL/KHR headers were exported next to this tree and are mounted
# at /a30build/include in the build container.
set(A30_KHRONOS_INCLUDE "/a30build/include" CACHE PATH "Khronos EGL/GLES2/KHR headers")
if(NOT EXISTS "${A30_KHRONOS_INCLUDE}/GLES2/gl2.h")
    set(A30_KHRONOS_INCLUDE "${CMAKE_CURRENT_LIST_DIR}/../a30build/include")
endif()
if(NOT EXISTS "${A30_GLIBDIR}/libGLESv2.so.2")
    message(FATAL_ERROR "Miyoo A30: GLESv2 library not found at ${A30_GLIBDIR}")
endif()

set(A30_ZLIB_INCLUDE_DIR "/opt/a30sysroot/usr/include" CACHE PATH "Cross zlib headers")
set(A30_ZLIB_LIBRARY "/opt/a30sysroot/usr/lib/libz.a" CACHE FILEPATH "Cross zlib static library")
if(NOT EXISTS "${A30_ZLIB_INCLUDE_DIR}/zlib.h")
    set(A30_ZLIB_INCLUDE_DIR "/usr/include")
    set(A30_ZLIB_LIBRARY "/usr/lib/arm-linux-gnueabihf/libz.a")
endif()

foreach(_a30_path IN ITEMS
        "${A30_SDL2_INCLUDE_DIR}/SDL.h"
        "${A30_SDL2_LIBRARY}"
        "${A30_KHRONOS_INCLUDE}/GLES2/gl2.h"
        "${A30_GLIBDIR}/libGLESv2.so.2"
        "${A30_ZLIB_INCLUDE_DIR}/zlib.h"
        "${A30_ZLIB_LIBRARY}")
    if(NOT EXISTS "${_a30_path}")
        message(FATAL_ERROR "Miyoo A30 dependency missing: ${_a30_path}")
    endif()
endforeach()

message(STATUS "Miyoo A30: sysroot ${A30_SYSROOT}")
message(STATUS "Miyoo A30: SDL2 ${A30_SDL2_LIBRARY}")

# Let the normal find_package() calls succeed without searching the host.
set(SDL2_INCLUDE_DIR "${A30_SDL2_INCLUDE_DIR}" CACHE PATH "" FORCE)
set(SDL2_LIBRARY "-l:libSDL2-2.0.so.0" CACHE STRING "" FORCE)
set(SDL2_FOUND TRUE)
set(ZLIB_INCLUDE_DIR "${A30_ZLIB_INCLUDE_DIR}" CACHE PATH "" FORCE)
set(ZLIB_LIBRARY "${A30_ZLIB_LIBRARY}" CACHE FILEPATH "" FORCE)
set(ZLIB_FOUND TRUE)
set(GL_LIBRARY "-l:libGLESv2.so.2" CACHE STRING "" FORCE)
set(EXTRA_LIBRARIES "m;dl;rt;pthread" CACHE STRING "" FORCE)

link_directories("${A30_LIBDIR}" "${A30_GLIBDIR}")
include_directories(SYSTEM "${A30_KHRONOS_INCLUDE}")

add_compile_definitions(
    MIYOO_A30=1
    PLATFORM_MIYOO=1
    MIYOO=1
    TARGET_MIYOO=1
    TARGET_A30=1
    TARGET_HANDHELD=1
    HANDHELD=1
    _FILE_OFFSET_BITS=64
    _GNU_SOURCE=1
)

# Saved states and the fixed loader addresses require a non-PIE executable.
add_compile_options(-fno-pie)
add_link_options(-no-pie -Wl,--gc-sections)
