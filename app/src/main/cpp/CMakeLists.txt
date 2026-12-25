cmake_minimum_required(VERSION 3.22.1)
project(neonrush CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(neonrush SHARED game.cpp engineframe.cpp race.cpp camera.cpp raceview.cpp trackscene.cpp nativebridge.cpp racesnapshot.cpp carasset.cpp)
target_link_libraries(neonrush log android GLESv3)
target_compile_options(neonrush PRIVATE -O2 -Wall -Wno-unused-function)
