cmake_minimum_required(VERSION 3.22)
project(telepathy CXX)

# C++20, for the coroutines the server is written in: the brain is C++17, this codebase is not.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(FetchContent)

# Standalone Asio: headers only, and no CMakeLists of its own - SOURCE_SUBDIR points at nothing so
# FetchContent downloads it without trying to add it as a subproject.
FetchContent_Declare(asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG        asio-1-30-2
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  none)
FetchContent_MakeAvailable(asio)

add_library(asio INTERFACE)
target_include_directories(asio SYSTEM INTERFACE ${asio_SOURCE_DIR}/asio/include)
target_compile_definitions(asio INTERFACE ASIO_STANDALONE ASIO_NO_DEPRECATED)
if(WIN32)
    target_compile_definitions(asio INTERFACE _WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(asio INTERFACE ws2_32 mswsock)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(asio INTERFACE Threads::Threads)
endif()

# The brain's SHA-256 and its bundled nlohmann/json, used where they are rather than copied.
set(brain ${CMAKE_CURRENT_SOURCE_DIR}/../brain)

add_library(telepathy-proto STATIC
    src/Protocol.cpp
    src/Frame.cpp
    src/Auth.cpp
    src/LoopStore.cpp
    ${brain}/src/Sha256.cpp)
target_include_directories(telepathy-proto PUBLIC include ${brain}/include ${brain}/third_party/json)

add_executable(telepathy src/Main.cpp src/Server.cpp)
target_include_directories(telepathy PRIVATE src)
target_link_libraries(telepathy PRIVATE telepathy-proto asio)

if(MSVC)
    target_compile_options(telepathy-proto PRIVATE /W4 /permissive-)
    target_compile_options(telepathy PRIVATE /W4 /permissive- /bigobj)
else()
    target_compile_options(telepathy-proto PRIVATE -Wall -Wextra)
    target_compile_options(telepathy PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_executable(telepathy-test test/TestProtocol.cpp)
target_link_libraries(telepathy-test PRIVATE telepathy-proto)
add_test(NAME protocol COMMAND telepathy-test)
