# This fork's own sources and test (FORK.md), included once by CMakeLists.txt before the test program is put together.
target_sources(sim_qvfr_launcher_shared PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/fork/game_stores.cpp)

sim_qvfr_test(fork_test ${CMAKE_CURRENT_SOURCE_DIR}/tests/fork_test.cpp)
target_include_directories(fork_test PRIVATE src)
target_compile_definitions(fork_test PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(fork_test PRIVATE /W4 /permissive- /utf-8)
target_link_libraries(fork_test PRIVATE sim_qvfr_launcher_shared)

# On GitHub's runner, which has no GPU, these take longer than upstream's 300 s. Deferred to the end of CMakeLists.txt,
# after upstream gives every GPU test its limit.
cmake_language(DEFER CALL set_tests_properties ac_cars_warp_test ac_dlss_warp_test ac_w4_warp_test PROPERTIES TIMEOUT 900)
