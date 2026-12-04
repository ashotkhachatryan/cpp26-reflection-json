cmake_minimum_required(VERSION 3.28)

# The version is the one in version.hpp.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/include/reflect_json/version.hpp" version_header)
foreach(part MAJOR MINOR PATCH)
  string(REGEX MATCH "REFLECT_JSON_VERSION_${part} ([0-9]+)" _ "${version_header}")
  set(version_${part} "${CMAKE_MATCH_1}")
endforeach()
project(reflect_json VERSION ${version_MAJOR}.${version_MINOR}.${version_PATCH} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include(GNUInstallDirs)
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
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(reflect_json_core PUBLIC cxx_std_26)
target_link_libraries(reflect_json_core PRIVATE $<BUILD_LOCAL_INTERFACE:reflect_json_warnings>)
set_target_properties(reflect_json_core PROPERTIES EXPORT_NAME core)

# reflect_json: the header-only reflection serializer on top of the core.
# Users of it need -freflection too.
add_library(reflect_json INTERFACE)
add_library(reflect_json::reflect_json ALIAS reflect_json)
target_include_directories(reflect_json INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_options(reflect_json INTERFACE -freflection)
target_link_libraries(reflect_json INTERFACE reflect_json_core)

option(REFLECT_JSON_INSTALL "Generate the reflect_json install target" ${PROJECT_IS_TOP_LEVEL})
if(REFLECT_JSON_INSTALL)
  include(CMakePackageConfigHelpers)
  set(package_dir ${CMAKE_INSTALL_LIBDIR}/cmake/reflect_json)
  install(TARGETS reflect_json_core reflect_json EXPORT reflect_json_targets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(DIRECTORY include/reflect_json DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(EXPORT reflect_json_targets NAMESPACE reflect_json:: DESTINATION ${package_dir})
  write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/reflect_json-config-version.cmake
    COMPATIBILITY SameMinorVersion)
  install(FILES cmake/reflect_json-config.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/reflect_json-config-version.cmake
    DESTINATION ${package_dir})
endif()

option(REFLECT_JSON_BUILD_EXAMPLES "Build the reflect_json examples" ON)
if(REFLECT_JSON_BUILD_EXAMPLES)
  add_executable(reflect_json_example examples/main.cpp)
  target_link_libraries(reflect_json_example PRIVATE reflect_json reflect_json_warnings)
  add_executable(reflect_json_samples examples/samples.cpp)
  target_link_libraries(reflect_json_samples PRIVATE reflect_json reflect_json_warnings)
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
