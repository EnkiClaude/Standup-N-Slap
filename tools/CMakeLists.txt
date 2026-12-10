add_executable(ssn_render_demo render_demo.cpp)
target_link_libraries(ssn_render_demo PRIVATE ssn_dsp)

add_executable(ssn_bench bench.cpp)
target_link_libraries(ssn_bench PRIVATE ssn_dsp)

add_executable(ssn_render_note render_note.cpp)
target_link_libraries(ssn_render_note PRIVATE ssn_dsp)

add_executable(ssn_render_string render_string.cpp)
target_link_libraries(ssn_render_string PRIVATE ssn_dsp)

add_executable(ssn_soak soak.cpp)
target_link_libraries(ssn_soak PRIVATE ssn_dsp)

add_executable(ssn_render_midi render_midi.cpp)
target_link_libraries(ssn_render_midi PRIVATE ssn_dsp)
