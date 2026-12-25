cmake_minimum_required(VERSION 3.16)

project(hi75c-pro-dongle VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra)

find_package(Threads REQUIRED)

# Protocol and sender thread, no Qt and no OpenRGB
add_library(hi75c-core STATIC
    src/HidrawTransport.cpp
    src/Layout.cpp
    src/LightEngine.cpp
    src/Palette.cpp
    src/Protocol.cpp
    src/Transport.cpp
)
target_include_directories(hi75c-core PUBLIC src)
target_link_libraries(hi75c-core PUBLIC Threads::Threads)

# Command line test tool
add_executable(hi75cctl tools/hi75cctl.cpp)
target_link_libraries(hi75cctl PRIVATE hi75c-core)

# OpenRGB plugin
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)
find_package(nlohmann_json REQUIRED)

add_library(hi75c-pro-dongle MODULE
    src/Hi75cPlugin.cpp
    src/Hi75cPlugin.h
    src/metadata.json
)
target_include_directories(hi75c-pro-dongle PRIVATE include/openrgb)
target_link_libraries(hi75c-pro-dongle PRIVATE
    hi75c-core
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    nlohmann_json::nlohmann_json
)
set_target_properties(hi75c-pro-dongle PROPERTIES
    PREFIX ""
    AUTOMOC ON
    CXX_VISIBILITY_PRESET hidden
)

enable_testing()
add_executable(hi75c-tests tests/tests.cpp)
target_link_libraries(hi75c-tests PRIVATE hi75c-core)
add_test(NAME hi75c-tests COMMAND hi75c-tests)
