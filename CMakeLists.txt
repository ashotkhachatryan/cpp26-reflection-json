cmake_minimum_required(VERSION 3.28)
project(reflect_json LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# GCC needs an explicit flag to enable P2996 static reflection.
add_compile_options(-freflection -Wall -Wextra)

# Targets are added from plan step M0.1 onwards.
