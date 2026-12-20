# SPDX-License-Identifier: GPL-3.0-only
add_executable(test_hashi_gc_dev
  ${PROJECT_SOURCE_DIR}/third_party/hashi/components/gc-dev/tests/test_gc_dev.c)
target_link_libraries(test_hashi_gc_dev PRIVATE hashi_gc_dev)
add_test(NAME hashi_gc_dev COMMAND test_hashi_gc_dev)

add_executable(test_disc_table disc_table.cpp)
target_link_libraries(test_disc_table PRIVATE kami_disc)
add_test(NAME disc_table COMMAND test_disc_table)

add_executable(test_retrace_wait retrace_wait.cpp)
target_include_directories(test_retrace_wait PRIVATE ../src)
add_test(NAME retrace_wait COMMAND test_retrace_wait)

add_executable(test_gx_preload gx_preload.cpp)
target_include_directories(test_gx_preload PRIVATE ../src)
add_test(NAME gx_preload COMMAND test_gx_preload)
