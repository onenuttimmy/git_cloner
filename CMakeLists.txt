# Set the minimum required version of CMake
cmake_minimum_required(VERSION 3.10)

# Name your project (this also names the CLion project)
project(GitCloner CXX)

# Use the C++17 standard (good practice)
set(CMAKE_CXX_STANDARD 17)

# --- Find GTKmm-3.0 ---
# This is the "magic" part.
# 1. Find the PkgConfig module, which knows how to talk to the system
find_package(PkgConfig REQUIRED)

# 2. Use PkgConfig to find "gtkmm-3.0" (the Arch package was 'gtkmm3')
# This is the CMake equivalent of running `pkg-config --cflags --libs gtkmm-3.0`
# It stores the results in variables prefixed with "GTKMM_"
pkg_check_modules(GTKMM REQUIRED gtkmm-3.0)

# --- Configure Your Executable ---
# Tell CMake to create an executable named "git_cloner" from "main.cpp"
add_executable(git_cloner main.cpp)

# 1. Add the include directories (for header files like <gtkmm.h>)
# This uses the "GTKMM_INCLUDE_DIRS" variable from pkg_check_modules
target_include_directories(git_cloner PUBLIC ${GTKMM_INCLUDE_DIRS})

# 2. Link the libraries (the .so files)
# This uses the "GTKMM_LIBRARIES" variable
target_link_libraries(git_cloner PUBLIC ${GTKMM_LIBRARIES})