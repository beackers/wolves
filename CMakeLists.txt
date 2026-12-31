cmake_minimum_required(VERSION 3.16.0)

set(CMAKE_C_COMPILER "arm-linux-gnueabihf-gcc")
set(CMAKE_CXX_COMPILER "arm-linux-gnueabihf-g++")
set(CMAKE_SYSTEM_NAME "Linux")
set(CMAKE_SYSTEM_PROCESSOR "arm")

project(wolves)

include("$ENV{HOME}/.minecraft-pi/sdk/lib/minecraft-pi-reborn/sdk/sdk.cmake")

add_library(wolves SHARED src/wolves.cpp src/wolf_model.cpp)
target_link_libraries(wolves mods reborn-patch symbols)
