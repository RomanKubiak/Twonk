# libctrlr: loads ctrlr6 device files (a device's MIDI implementation and the panel that edits
# it, see scripture/brain/libctrlr.md) and runs their Lua hooks. Builds on its own
# (cmake -S brain/libctrlr -B build) or inside another project (add_subdirectory).
#
# Targets: ctrlr::static (libctrlr.a) and ctrlr::shared (libctrlr.so). Lua is compiled into
# both, so a user links one library and includes one header, <ctrlr/ctrlr.hpp>. In the shared
# library only the ctrlr API is exported; Lua's symbols stay hidden.
cmake_minimum_required(VERSION 3.16)
project(ctrlr VERSION 1.0.0 LANGUAGES C CXX)

option(CTRLR_BUILD_STATIC "Build libctrlr.a" ON)
option(CTRLR_BUILD_SHARED "Build libctrlr.so" ON)
set(CTRLR_LUA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/lua" CACHE PATH "Lua 5.4 sources")
set(CTRLR_JSON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/json" CACHE PATH "Directory holding nlohmann's json.hpp")

if(NOT CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()

# Lua as position-independent objects, shared by both libraries (lua.c and luac.c are the
# stand-alone programs, not the library).
file(GLOB CTRLR_LUA_SOURCES "${CTRLR_LUA_DIR}/*.c")
list(FILTER CTRLR_LUA_SOURCES EXCLUDE REGEX "/(lua|luac|onelua)\\.c$")
add_library(ctrlr_lua OBJECT ${CTRLR_LUA_SOURCES})
set_target_properties(ctrlr_lua PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
target_compile_options(ctrlr_lua PRIVATE -w)

set(CTRLR_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/ctrlr.cpp")

function(ctrlr_library name kind)
    add_library(${name} ${kind} ${CTRLR_SOURCES} $<TARGET_OBJECTS:ctrlr_lua>)
    target_include_directories(${name}
        PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:include>)
    target_include_directories(${name} SYSTEM PRIVATE "${CTRLR_LUA_DIR}" "${CTRLR_JSON_DIR}")
    set_target_properties(${name} PROPERTIES OUTPUT_NAME ctrlr POSITION_INDEPENDENT_CODE ON
        CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
    target_compile_definitions(${name} PRIVATE CTRLR_BUILDING)
    target_link_libraries(${name} PRIVATE m ${CMAKE_DL_LIBS})
endfunction()

set(CTRLR_TARGETS)
if(CTRLR_BUILD_STATIC)
    ctrlr_library(ctrlr_static STATIC)
    target_compile_definitions(ctrlr_static PUBLIC CTRLR_STATIC)
    set_target_properties(ctrlr_static PROPERTIES EXPORT_NAME static)
    add_library(ctrlr::static ALIAS ctrlr_static)
    list(APPEND CTRLR_TARGETS ctrlr_static)
endif()
if(CTRLR_BUILD_SHARED)
    ctrlr_library(ctrlr_shared SHARED)
    set_target_properties(ctrlr_shared PROPERTIES VERSION ${PROJECT_VERSION} SOVERSION ${PROJECT_VERSION_MAJOR})
    set_target_properties(ctrlr_shared PROPERTIES EXPORT_NAME shared)
    add_library(ctrlr::shared ALIAS ctrlr_shared)
    list(APPEND CTRLR_TARGETS ctrlr_shared)
endif()

# Installed only when built as a project of its own, not from inside the core.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    include(GNUInstallDirs)
    install(TARGETS ${CTRLR_TARGETS} EXPORT ctrlrTargets
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(DIRECTORY include/ctrlr DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(EXPORT ctrlrTargets NAMESPACE ctrlr:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ctrlr)
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/ctrlrConfig.cmake
        "include(\${CMAKE_CURRENT_LIST_DIR}/ctrlrTargets.cmake)\n")
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ctrlrConfig.cmake DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ctrlr)
    configure_file(ctrlr.pc.in ctrlr.pc @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ctrlr.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
endif()
