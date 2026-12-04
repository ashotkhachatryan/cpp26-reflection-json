# A project of its own that uses the installed library.
cmake_minimum_required(VERSION 3.28)
project(package_test LANGUAGES CXX)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(reflect_json ${EXPECTED_VERSION} EXACT REQUIRED)
add_executable(package_test main.cpp)
target_link_libraries(package_test PRIVATE reflect_json::reflect_json)
add_executable(package_test_core core.cpp)
target_link_libraries(package_test_core PRIVATE reflect_json::core)
