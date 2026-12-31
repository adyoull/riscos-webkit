# Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
# riscos-crossdev's toolchain file, then the compilers swapped for
# riscos-webkit's wrappers (tools/), which drop -pthread: GCCSDK's driver
# rejects it, and CMake's Threads and pkg-config results add it.
include("${RCD_DIR}/cmake/riscos.cmake")
set(CMAKE_C_COMPILER "${CMAKE_CURRENT_LIST_DIR}/arm-riscos-gnueabihf-gcc")
set(CMAKE_CXX_COMPILER "${CMAKE_CURRENT_LIST_DIR}/arm-riscos-gnueabihf-g++")
set(CMAKE_ASM_COMPILER "${CMAKE_CURRENT_LIST_DIR}/arm-riscos-gnueabihf-gcc")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES RCD_DIR)
