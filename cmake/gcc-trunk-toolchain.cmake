# Toolchain file for the locally built GCC trunk.
set(GCC_TRUNK_ROOT "$ENV{HOME}/opt/gcc-trunk" CACHE PATH "GCC trunk install prefix")

set(CMAKE_C_COMPILER   "${GCC_TRUNK_ROOT}/bin/gcc")
set(CMAKE_CXX_COMPILER "${GCC_TRUNK_ROOT}/bin/g++")

# Binaries must load the trunk libstdc++ (the system one is too old),
# so embed its location as an rpath.
set(CMAKE_BUILD_RPATH   "${GCC_TRUNK_ROOT}/lib64")
set(CMAKE_INSTALL_RPATH "${GCC_TRUNK_ROOT}/lib64")
