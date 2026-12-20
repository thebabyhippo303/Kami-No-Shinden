# SPDX-License-Identifier: GPL-3.0-only
add_executable(test_hashi_gc_dev
  ${CMAKE_SOURCE_DIR}/third_party/hashi/components/gc-dev/tests/test_gc_dev.c)
target_link_libraries(test_hashi_gc_dev PRIVATE hashi_gc_dev)
add_test(NAME hashi_gc_dev COMMAND test_hashi_gc_dev)
