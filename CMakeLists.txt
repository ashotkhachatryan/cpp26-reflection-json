cmake_minimum_required(VERSION 3.28)
project(reflect_json LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Flags for our own targets only, so third-party code builds with its defaults.
# GCC needs -freflection to enable P2996 static reflection.
add_library(reflect_json_warnings INTERFACE)
target_compile_options(reflect_json_warnings INTERFACE -freflection -Wall -Wextra)

option(REFLECT_JSON_BUILD_TESTS "Build the reflect_json tests" ON)
if(REFLECT_JSON_BUILD_TESTS)
  include(FetchContent)
  FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.8.1
    GIT_SHALLOW ON
    SYSTEM)
  FetchContent_MakeAvailable(Catch2)

  enable_testing()
  add_subdirectory(tests)
endif()
