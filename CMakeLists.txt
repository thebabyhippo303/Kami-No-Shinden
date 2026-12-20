# SPDX-License-Identifier: GPL-3.0-only
cmake_minimum_required(VERSION 3.25)
project(KamiNoShinden LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(hashi_gc_dev STATIC third_party/hashi/components/gc-dev/src/gc_dev.c)
target_include_directories(hashi_gc_dev PUBLIC third_party/hashi/components/gc-dev/include)
target_compile_options(hashi_gc_dev PRIVATE -Wall -Wextra)

add_library(hashi_gc_cheats STATIC third_party/hashi/components/gc-cheats/src/gc_cheats.c)
target_include_directories(hashi_gc_cheats PUBLIC third_party/hashi/components/gc-cheats/include)
target_compile_options(hashi_gc_cheats PRIVATE -Wall -Wextra -Wno-unused-parameter)

add_library(kami_disc STATIC src/gc_disc.cpp)
target_include_directories(kami_disc PUBLIC src)
target_compile_options(kami_disc PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-unused-function)

add_executable(kami-gc
  src/gc_ax.cpp
  src/gc_host.cpp
  src/gc_lan.cpp)
target_include_directories(kami-gc PRIVATE src)
if(WIN32)
  target_link_libraries(kami-gc PRIVATE kami_disc hashi_gc_dev hashi_gc_cheats ws2_32)
  target_link_options(kami-gc PRIVATE -static -Wl,--image-base,0x180000000 -Wl,--dynamicbase -Wl,--high-entropy-va)
else()
  target_link_libraries(kami-gc PRIVATE kami_disc hashi_gc_dev hashi_gc_cheats dl pthread m)
endif()
target_compile_options(kami-gc PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-unused-function)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
