# Toolchain: 32-bit Windows (i686-pc-windows-msvc) with clang-cl and lld-link,
# against an MSVC CRT + Windows SDK sysroot made by `xwin splat`.
# Set XWIN_SYSROOT (environment or -D) to the splat output directory.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_VERSION 10.0)
set(CMAKE_SYSTEM_PROCESSOR X86)

if(NOT XWIN_SYSROOT)
    set(XWIN_SYSROOT "$ENV{XWIN_SYSROOT}")
endif()
if(NOT EXISTS "${XWIN_SYSROOT}/crt/include")
    message(FATAL_ERROR "XWIN_SYSROOT (${XWIN_SYSROOT}) is not an xwin sysroot; run ./build.sh setup")
endif()
# Pass it on to try_compile projects.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES XWIN_SYSROOT)

set(LLVM_BIN "/usr/lib/llvm-21/bin" CACHE PATH "LLVM tools directory")

set(CMAKE_C_COMPILER   ${LLVM_BIN}/clang-cl)
set(CMAKE_CXX_COMPILER ${LLVM_BIN}/clang-cl)
set(CMAKE_LINKER       ${LLVM_BIN}/lld-link)
set(CMAKE_AR           ${LLVM_BIN}/llvm-lib)
set(CMAKE_RC_COMPILER  ${LLVM_BIN}/llvm-rc)
set(CMAKE_MT           ${LLVM_BIN}/llvm-mt)

set(triple i686-pc-windows-msvc)
set(CMAKE_C_COMPILER_TARGET   ${triple})
set(CMAKE_CXX_COMPILER_TARGET ${triple})

set(sys_includes
    "${XWIN_SYSROOT}/crt/include"
    "${XWIN_SYSROOT}/sdk/include/ucrt"
    "${XWIN_SYSROOT}/sdk/include/um"
    "${XWIN_SYSROOT}/sdk/include/shared"
    "${XWIN_SYSROOT}/sdk/include/winrt")

set(imsvc "")
set(rc_inc "")
foreach(dir IN LISTS sys_includes)
    string(APPEND imsvc " /imsvc \"${dir}\"")
    string(APPEND rc_inc " /I \"${dir}\"")
endforeach()

set(CMAKE_C_FLAGS_INIT   "--target=${triple} -fms-compatibility-version=19.40 ${imsvc}")
set(CMAKE_CXX_FLAGS_INIT "--target=${triple} -fms-compatibility-version=19.40 /EHsc ${imsvc}")
set(CMAKE_RC_FLAGS_INIT  "${rc_inc}")

set(libpaths
    "/libpath:\"${XWIN_SYSROOT}/crt/lib/x86\""
    "/libpath:\"${XWIN_SYSROOT}/sdk/lib/um/x86\""
    "/libpath:\"${XWIN_SYSROOT}/sdk/lib/ucrt/x86\"")
string(JOIN " " libpaths ${libpaths})
set(CMAKE_EXE_LINKER_FLAGS_INIT    "${libpaths}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${libpaths}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${libpaths}")

# xwin ships only the release CRT.
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES CMAKE_MSVC_RUNTIME_LIBRARY)

set(CMAKE_FIND_ROOT_PATH ${XWIN_SYSROOT})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
