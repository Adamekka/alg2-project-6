cmake_minimum_required(VERSION 3.23)
project(alg2-project)

set(CMAKE_CXX_STANDARD 17)

file(GLOB SOURCES src/*.cpp)
add_executable(alg2-project ${SOURCES})
