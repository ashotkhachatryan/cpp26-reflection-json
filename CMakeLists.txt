cmake_minimum_required(VERSION 3.28)
project(reflect_json LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# Flags for our own targets only, so third-party code builds with its defaults.
# GCC needs -freflection to enable P2996 static reflection.
add_library(reflect_json_warnings INTERFACE)
target_compile_options(reflect_json_warnings INTERFACE -freflection -Wall -Wextra)

option(REFLECT_JSON_WARNINGS_AS_ERRORS "Treat warnings in our own code as errors" OFF)
if(REFLECT_JSON_WARNINGS_AS_ERRORS)
  target_compile_options(reflect_json_warnings INTERFACE -Werror)
endif()

# reflect_json_core: the compiled token layer (reader, writer, DOM). It must
# not include <meta>, so it builds fast and with other compilers (D3, D10).
add_library(reflect_json_core
  src/big_integer.cpp
  src/date_format.cpp
  src/date_time.cpp
  src/decimal.cpp
  src/exceptions.cpp
  src/json_path.cpp
  src/json_path_query.cpp
  src/json_position.cpp
  src/json_reader.cpp
  src/json_text_reader.cpp
  src/json_text_writer.cpp
  src/json_writer.cpp
  src/jtoken.cpp
  src/jtoken_compare.cpp
  src/jtoken_convert.cpp
  src/jtoken_load.cpp
  src/jtoken_merge.cpp
  src/jtoken_reader.cpp
  src/jtoken_write.cpp
  src/jtoken_writer.cpp
  src/time_text.cpp)
add_library(reflect_json::core ALIAS reflect_json_core)
target_include_directories(reflect_json_core PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(reflect_json_core PUBLIC cxx_std_26)
target_link_libraries(reflect_json_core PRIVATE reflect_json_warnings)

# reflect_json: the header-only reflection serializer on top of the core.
# Users of it need -freflection too.
add_library(reflect_json INTERFACE)
add_library(reflect_json::reflect_json ALIAS reflect_json)
target_include_directories(reflect_json INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_options(reflect_json INTERFACE -freflection)
target_link_libraries(reflect_json INTERFACE reflect_json_core)

option(REFLECT_JSON_BUILD_EXAMPLES "Build the reflect_json examples" ON)
if(REFLECT_JSON_BUILD_EXAMPLES)
  add_executable(reflect_json_example examples/main.cpp)
  target_link_libraries(reflect_json_example PRIVATE reflect_json reflect_json_warnings)
endif()

option(REFLECT_JSON_BUILD_TESTS "Build the reflect_json tests" ON)
if(REFLECT_JSON_BUILD_TESTS)
  include(FetchContent)
  FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.8.1
    GIT_SHALLOW ON
    SYSTEM)
  FetchContent_MakeAvailable(Catch2)
  # GCC trunk 17.0.0 (20261117) has an internal compiler error (value-range.h)
  # on Catch2's benchmark code at -O2 and above. Catch2's own speed doesn't
  # matter, so optimised builds compile it at -O1. Our code keeps its flags.
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(Catch2 PRIVATE $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:-O1>)
  endif()

  enable_testing()
  add_subdirectory(tests)

  # Every fuzz target also runs for a moment as a test.
  option(REFLECT_JSON_BUILD_FUZZERS "Build the reflect_json fuzz targets" ON)
  if(REFLECT_JSON_BUILD_FUZZERS)
    add_subdirectory(fuzz)
  endif()
endif()
