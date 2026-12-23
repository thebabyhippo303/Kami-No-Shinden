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

add_executable(test_idle_loop idle_loop.cpp)
target_include_directories(test_idle_loop PRIVATE ../src)
add_test(NAME idle_loop COMMAND test_idle_loop)

add_executable(test_place place.cpp)
target_include_directories(test_place PRIVATE ../src)
add_test(NAME place COMMAND test_place)

add_executable(test_bink_track bink_track.cpp)
target_include_directories(test_bink_track PRIVATE ../src)
add_test(NAME bink_track COMMAND test_bink_track)

add_executable(test_gp_record gp_record.cpp)
target_include_directories(test_gp_record PRIVATE ../src)
add_test(NAME gp_record COMMAND test_gp_record)

find_package(Threads REQUIRED)
add_executable(test_ram_track ram_track.cpp)
target_include_directories(test_ram_track PRIVATE ../src)
target_link_libraries(test_ram_track PRIVATE Threads::Threads)
add_test(NAME ram_track COMMAND test_ram_track)
set_tests_properties(ram_track PROPERTIES SKIP_RETURN_CODE 77)

add_executable(test_gx_preload gx_preload.cpp)
target_include_directories(test_gx_preload PRIVATE ../src)
add_test(NAME gx_preload COMMAND test_gx_preload)

add_executable(test_core_identity core_identity.cpp ../src/gc_lan.cpp)
target_include_directories(test_core_identity PRIVATE ../src)
if(WIN32)
  target_link_libraries(test_core_identity PRIVATE ws2_32)
endif()
add_test(NAME core_identity COMMAND test_core_identity)

add_executable(test_lan_link lan_link.cpp ../src/gc_lan.cpp)
target_include_directories(test_lan_link PRIVATE ../src)
target_link_libraries(test_lan_link PRIVATE Threads::Threads)
if(WIN32)
  target_link_libraries(test_lan_link PRIVATE ws2_32)
endif()
add_test(NAME lan_link COMMAND test_lan_link)

find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME build_id_generator COMMAND "${Python3_EXECUTABLE}" -IB "${CMAKE_CURRENT_SOURCE_DIR}/test_core_id.py")
endif()

add_executable(test_si_report si_report.cpp)
target_include_directories(test_si_report PRIVATE ../src)
add_test(NAME si_report COMMAND test_si_report)

add_executable(test_ax_voice ax_voice.cpp ../src/gc_ax.cpp)
target_include_directories(test_ax_voice PRIVATE ../src)
add_test(NAME ax_voice COMMAND test_ax_voice)

add_executable(test_dsp_program dsp_program.cpp)
target_include_directories(test_dsp_program PRIVATE ../src)
add_test(NAME dsp_program COMMAND test_dsp_program)

add_executable(test_session_rec session_rec.cpp)
target_include_directories(test_session_rec PRIVATE ../src)
add_test(NAME session_rec COMMAND test_session_rec)

add_executable(test_replay_proof replay_proof.cpp)
target_include_directories(test_replay_proof PRIVATE ../src)
add_test(NAME replay_proof COMMAND test_replay_proof)

add_executable(test_profile_flush profile_flush.cpp)
target_include_directories(test_profile_flush PRIVATE ../src)
add_test(NAME profile_flush COMMAND test_profile_flush)

add_executable(test_card_flush card_flush.cpp)
target_include_directories(test_card_flush PRIVATE ../src)
add_test(NAME card_flush COMMAND test_card_flush)

add_executable(test_cadence cadence.cpp)
target_include_directories(test_cadence PRIVATE ../src)
add_test(NAME cadence COMMAND test_cadence)
add_executable(test_console_clock console_clock.cpp)
target_include_directories(test_console_clock PRIVATE ../src)
add_test(NAME console_clock COMMAND test_console_clock)

add_executable(test_picture_hold picture_hold.cpp)
target_include_directories(test_picture_hold PRIVATE ../src)
add_test(NAME picture_hold COMMAND test_picture_hold)

add_executable(test_matched_c matched_c.cpp)
target_include_directories(test_matched_c PRIVATE ${PROJECT_SOURCE_DIR}/src)
add_test(NAME matched_c COMMAND test_matched_c)

add_executable(test_vmem_pages vmem_pages.cpp)
target_include_directories(test_vmem_pages PRIVATE ${PROJECT_SOURCE_DIR}/src)
add_test(NAME vmem_pages COMMAND test_vmem_pages)
