# The Macintosh (bd isx): Musashi's 68000 and 68020 (lib/musashi, vendored,
# MIT; its UPSTREAM.md has our changes). Portable, host-tested
# (test/test_m68k.c).

set(MUSASHI_DIR "${CMAKE_CURRENT_LIST_DIR}/../../lib/musashi")
set(MUSASHI_OUT "${CMAKE_CURRENT_BINARY_DIR}/musashi")
# Its generator, built with the host's compiler, multiplies the instructions
# of m68k_in.c out by their addressing modes: m68kops.c, a function each.
find_program(HOST_CC NAMES cc gcc clang REQUIRED)
add_custom_command(
  OUTPUT ${MUSASHI_OUT}/m68kops.c ${MUSASHI_OUT}/m68kops.h
  COMMAND ${CMAKE_COMMAND} -E make_directory ${MUSASHI_OUT}
  COMMAND ${HOST_CC} -w -O1 -o ${MUSASHI_OUT}/m68kmake ${MUSASHI_DIR}/m68kmake.c
  COMMAND ${MUSASHI_OUT}/m68kmake ${MUSASHI_OUT} ${MUSASHI_DIR}/m68k_in.c > ${MUSASHI_OUT}/m68kmake.log
  DEPENDS ${MUSASHI_DIR}/m68kmake.c ${MUSASHI_DIR}/m68k_in.c
  COMMENT "Generating Musashi's instructions"
  VERBATIM)
add_library(dvt_musashi STATIC EXCLUDE_FROM_ALL
  ${MUSASHI_DIR}/m68kcpu.c
  ${MUSASHI_OUT}/m68kops.c
  m68kmem.c
)
target_include_directories(dvt_musashi PUBLIC ${MUSASHI_DIR} PRIVATE ${MUSASHI_OUT})
target_link_libraries(dvt_musashi PUBLIC dvt_common) # DVT_PSRAM_BSS
dvt_compile_options(dvt_musashi THIRD_PARTY)
# 28 KB less SRAM than the build's -O3.
if(DVT_FIRMWARE)
  target_compile_options(dvt_musashi PRIVATE -O2)
endif()
# The opcodes' 128 KB table in the PSRAM (m68kconf.h); OFF: in SRAM, to
# compare in mactrial, through scripts/build.sh's CMAKE_ARGS.
option(M68K_OPCODES_IN_PSRAM "Musashi's opcode table in the PSRAM" ON)
target_compile_definitions(dvt_musashi PUBLIC M68K_OPCODES_IN_PSRAM=$<BOOL:${M68K_OPCODES_IN_PSRAM}>)

# The machine: a Macintosh LC (mac.h). MAC_TRACE prints what the ROM does.
add_library(dvt_mac STATIC EXCLUDE_FROM_ALL
  mac.c
  mac_adb.c
  mac_asc.c
  mac_egret.c
  mac_scc.c
  mac_scsi.c
  mac_swim.c
  mac_v8.c
)
target_include_directories(dvt_mac PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_mac PUBLIC dvt_common dvt_input dvt_musashi dvt_runner PRIVATE dvt_sound)
dvt_compile_options(dvt_mac)
option(MAC_TRACE "The Macintosh prints Egret's packets and SCSI's commands" OFF)
target_compile_definitions(dvt_mac PRIVATE MAC_TRACE=$<BOOL:${MAC_TRACE}>)

# The speed trial's 68k programs (bd isx.1), for test_m68kbench and
# apps/mactrial. Made when configuring, not when building: the linter reads
# m68k_bench.c in every board's build, and mactrial, an extra, is built in none.
set(BENCH_OUT "${CMAKE_CURRENT_BINARY_DIR}/bench")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(MAKE_DIRECTORY ${BENCH_OUT})
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/bench_gen.py)
execute_process(
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/bench_gen.py ${BENCH_OUT}/bench_code.h
  COMMAND_ERROR_IS_FATAL ANY)
add_library(dvt_m68k_bench STATIC EXCLUDE_FROM_ALL m68k_bench.c)
target_include_directories(dvt_m68k_bench PUBLIC ${CMAKE_CURRENT_LIST_DIR} PRIVATE ${BENCH_OUT})
target_link_libraries(dvt_m68k_bench PRIVATE dvt_musashi)
dvt_compile_options(dvt_m68k_bench)
