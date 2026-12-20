# SPDX-License-Identifier: GPL-3.0-only
# Android arm64: builds Kami-No-Shinden as libmain.so loaded by SDL3's Java side.
# Configure with:
#   -DKAMI_JNI_SURFACE_FN=Java_org_nimbusrecomp_<game>_GameActivity_nativeSurfaceReady
#   -DKAMI_LOG_TAG=<game>
cmake_minimum_required(VERSION 3.25)
project(KamiNoShindenAndroid LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

set(KAMI_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(HASHI "${KAMI_ROOT}/third_party/hashi/components")

set(KAMI_JNI_SURFACE_FN "Java_org_nimbusrecomp_kami_GameActivity_nativeSurfaceReady"
    CACHE STRING "JNI symbol name for GameActivity.nativeSurfaceReady")
set(KAMI_LOG_TAG "kami-gc" CACHE STRING "Android logcat tag")

add_library(main SHARED
  kami_android_main.cpp
  ${KAMI_ROOT}/src/gc_host.cpp
  ${KAMI_ROOT}/src/gc_ax.cpp
  ${KAMI_ROOT}/src/gc_disc.cpp
  ${KAMI_ROOT}/src/gc_lan.cpp
  ${HASHI}/gc-dev/src/gc_dev.c
  ${HASHI}/gc-cheats/src/gc_cheats.c)
set_source_files_properties(${KAMI_ROOT}/src/gc_host.cpp PROPERTIES
  COMPILE_DEFINITIONS "main=kami_host_main")
target_compile_definitions(main PRIVATE
  KAMI_JNI_SURFACE_FN=${KAMI_JNI_SURFACE_FN}
  KAMI_LOG_TAG="${KAMI_LOG_TAG}")
target_include_directories(main PRIVATE
  ${KAMI_ROOT}/src
  ${HASHI}/gc-dev/include
  ${HASHI}/gc-cheats/include)
target_compile_options(main PRIVATE -O3 -Wno-unused-parameter -Wno-unused-function)
target_link_libraries(main PRIVATE log android dl)
target_link_options(main PRIVATE "LINKER:-z,defs" "LINKER:-z,max-page-size=16384")
