# letni-pc's machine (bd adn; docs/ideas/x86.md): an AT-class PC around
# Tiny386's CPU and devices (lib/tiny386, vendored, BSD-3-Clause; the
# devices and VGA MIT), with pc.c, the machine, pc_cmos.c, pc_fwcfg.c,
# pc_vga.c (the VGA's picture), pc_fdc.c, pc_isa.c, pc_keys.c and pc_disk.c ours.
# Portable, host-tested (test/test_pc.c).

set(TINY386_DIR "${CMAKE_CURRENT_LIST_DIR}/../../lib/tiny386")
add_library(dvt_tiny386 STATIC
  ${TINY386_DIR}/i386.c
  ${TINY386_DIR}/i8259.c
  ${TINY386_DIR}/i8254.c
  ${TINY386_DIR}/i8257.c
  ${TINY386_DIR}/i8042.c
  ${TINY386_DIR}/ide.c
  ${TINY386_DIR}/vga.c
)
target_include_directories(dvt_tiny386 PUBLIC ${TINY386_DIR})
target_link_libraries(dvt_tiny386 PRIVATE dvt_common) # DVT_PSRAM_BSS
dvt_compile_options(dvt_tiny386 THIRD_PARTY)
# 256 TLB entries, not 512: 4 KB of SRAM. The guest's unaligned words
# through packed structs, which C allows (the M33 still does them in one
# access; i386.c's casts are undefined behavior).
target_compile_definitions(dvt_tiny386 PRIVATE I386_ALIGNED_ONLY)
# A trial (bd adn.30.5; scripts/build.sh's CMAKE_ARGS): the whole core in SRAM,
# at -O3 and with 512 TLB entries, some 80 KB more; the VGA's memory is
# smaller for it (apps/letni-pc/CMakeLists.txt).
set(LETNIPC_STAGE 0 CACHE STRING "letni-pc: the picture's lines fetched from the PSRAM too (a trial, apps/letni-pc/stage.h)")
if(LETNIPC_STAGE GREATER 1)
  target_compile_definitions(dvt_tiny386 PUBLIC VGA_MIRROR)
endif()
option(LETNIPC_CORE_SRAM "letni-pc: the whole 386 core in SRAM (a trial)" OFF)
if(LETNIPC_CORE_SRAM)
  target_compile_definitions(dvt_tiny386 PRIVATE I386_NO_COLD)
else()
  target_compile_definitions(dvt_tiny386 PRIVATE I386_SMALL_TLB)
endif()
# One region for GCC's register allocator: with its default, cpu_exec1 keeps
# the cpu pointer in r11, whose loads and stores are all 32-bit instructions
# (BENCH 4% slower, 4 KB more SRAM); so, in r4 (bd adn.5.6). -O2, not the
# build's -O3: 18 KB of SRAM less, 2% slower on the board.
if(DVT_FIRMWARE)
  set_source_files_properties(${TINY386_DIR}/i386.c PROPERTIES COMPILE_OPTIONS
    "-fira-region=one;$<IF:$<BOOL:${LETNIPC_CORE_SRAM}>,-O3,-O2>")
endif()

add_library(dvt_pc STATIC pc.c pc_cmos.c pc_disk.c pc_fat12.c pc_fdc.c pc_fwcfg.c pc_isa.c pc_keys.c pc_opl.c pc_sb16.c pc_sound.c pc_speaker.c pc_vga.c)
target_include_directories(dvt_pc PUBLIC ${CMAKE_CURRENT_LIST_DIR})
# dvt_disks last: it brings dvt_machine, whose CPU must not be taken.
target_link_libraries(dvt_pc PUBLIC dvt_gfx dvt_input dvt_runner PRIVATE dvt_sound dvt_tiny386 dvt_clock dvt_screen dvt_disks)
dvt_compile_options(dvt_pc)

# SeaBIOS for the machine (lib/seabios, LGPL-3.0; seabios/build.sh with
# seabios/letni-pc.config): BIOS.BIN and VGABIOS.BIN in
# ${CMAKE_BINARY_DIR}/seabios, for the tests, the harness and the
# firmware (dvt_pc_disks), built on demand with the host's gcc. The boards
# load them from the card.
set(PC_SEABIOS_OUT "${CMAKE_BINARY_DIR}/seabios")
file(GLOB_RECURSE _seabios_sources "${CMAKE_CURRENT_LIST_DIR}/../../lib/seabios/src/*.[chS]"
  "${CMAKE_CURRENT_LIST_DIR}/../../lib/seabios/vgasrc/*.[chS]")
add_custom_command(
  OUTPUT ${PC_SEABIOS_OUT}/BIOS.BIN ${PC_SEABIOS_OUT}/VGABIOS.BIN
  COMMAND ${CMAKE_CURRENT_LIST_DIR}/seabios/build.sh ${PC_SEABIOS_OUT}
  DEPENDS ${CMAKE_CURRENT_LIST_DIR}/seabios/build.sh ${CMAKE_CURRENT_LIST_DIR}/seabios/letni-pc.config
    ${CMAKE_CURRENT_LIST_DIR}/seabios/386-no-bswap.patch
    ${CMAKE_CURRENT_LIST_DIR}/seabios/any-floppy.patch
    ${CMAKE_CURRENT_LIST_DIR}/seabios/bell-scroll.patch
    ${CMAKE_CURRENT_LIST_DIR}/seabios/mono-mode.patch
    ${_seabios_sources}
  COMMENT "Building SeaBIOS for letni-pc"
  VERBATIM)
add_custom_target(pc_seabios DEPENDS ${PC_SEABIOS_OUT}/BIOS.BIN ${PC_SEABIOS_OUT}/VGABIOS.BIN)

# What the firmware installs on the card (pc_disks.h, bd adn.19): those ROMs,
# our benchmark's and video tests' disks (nasm, the host's gcc), and the DOS
# tests' (FreeDOS out of assets/pc, VGATEST, CGA_COMP, our FMTEST),
# compressed; mostly empty, so small. Built only for what links it.
set(PC_DISKS "${CMAKE_CURRENT_BINARY_DIR}/disks")
set(PC_GUESTS "${CMAKE_CURRENT_LIST_DIR}/../../test")
set(DISKIMG_GEN "${CMAKE_CURRENT_LIST_DIR}/../disks/diskimg_gen.py")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB _pc_guest_sources "${PC_GUESTS}/pcbench/*" "${PC_GUESTS}/pcvideo/*" "${PC_GUESTS}/dostests/*"
  "${PC_GUESTS}/freedos/mkboot.py" "${CMAKE_CURRENT_LIST_DIR}/../../lib/vgatest/*"
  "${CMAKE_CURRENT_LIST_DIR}/../../lib/cga_comp/*" "${CMAKE_CURRENT_LIST_DIR}/../../assets/pc/*.zip")
add_custom_command(
  OUTPUT ${PC_DISKS}/pc_disks.c
  COMMAND ${PC_GUESTS}/pcbench/build.sh ${PC_DISKS}/bench
  COMMAND ${PC_GUESTS}/pcvideo/build.sh ${PC_DISKS}/video
  COMMAND ${PC_GUESTS}/dostests/build.sh ${PC_DISKS}/dostests
  COMMAND Python3::Interpreter ${DISKIMG_GEN} ${PC_DISKS}/pc_disks.c --list pc_disks
    BENCH=${PC_DISKS}/bench/BENCH.IMG VIDTEST=${PC_DISKS}/video/VIDTEST.IMG
    DOSTEST=${PC_DISKS}/dostests/DOSTEST.IMG
    BIOS.BIN=${PC_SEABIOS_OUT}/BIOS.BIN VGABIOS.BIN=${PC_SEABIOS_OUT}/VGABIOS.BIN
  DEPENDS ${DISKIMG_GEN} ${_pc_guest_sources} ${PC_SEABIOS_OUT}/BIOS.BIN ${PC_SEABIOS_OUT}/VGABIOS.BIN
  COMMENT "Packing letni-pc's ROMs and disks"
  VERBATIM)
add_library(dvt_pc_disks STATIC EXCLUDE_FROM_ALL ${PC_DISKS}/pc_disks.c)
add_dependencies(dvt_pc_disks pc_seabios)
target_include_directories(dvt_pc_disks PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_pc_disks PUBLIC dvt_disks)
dvt_compile_options(dvt_pc_disks)
