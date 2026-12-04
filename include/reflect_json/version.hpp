// The library's version. CMake reads it from here.
#pragma once

#define REFLECT_JSON_VERSION_MAJOR 0
#define REFLECT_JSON_VERSION_MINOR 1
#define REFLECT_JSON_VERSION_PATCH 0

/// The version as one number, to compare: 1.2.3 is 10203.
#define REFLECT_JSON_VERSION                                                                                           \
    (REFLECT_JSON_VERSION_MAJOR * 10000 + REFLECT_JSON_VERSION_MINOR * 100 + REFLECT_JSON_VERSION_PATCH)
