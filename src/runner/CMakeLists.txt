# The machine runner (runner.c, bd c0e.7): when an emulated CPU runs, at
# which speed, and the events due meanwhile. It stays in SRAM, as it runs
# on every main-loop pass, but small rather than fast: the cycles are spent
# in the CPU it calls.
add_library(dvt_runner STATIC runner.c)
target_include_directories(dvt_runner PUBLIC ${CMAKE_CURRENT_LIST_DIR})
dvt_compile_options(dvt_runner)
target_compile_options(dvt_runner PRIVATE -Os)
