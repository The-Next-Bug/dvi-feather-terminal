# letni-pc's machine (bd adn; docs/ideas/x86.md): an AT-class PC around
# Tiny386's CPU and devices (lib/tiny386, vendored, BSD-3-Clause; the
# devices and VGA MIT), with pc.c, the machine, pc_cmos.c, pc_fwcfg.c,
# pc_vga.c (the VGA's picture), pc_keys.c and pc_disk.c ours.
# Portable, host-tested (test/test_pc.c).

set(TINY386_DIR "${CMAKE_CURRENT_LIST_DIR}/../../lib/tiny386")
add_library(dvt_tiny386 STATIC
  ${TINY386_DIR}/i386.c
  ${TINY386_DIR}/i8259.c
  ${TINY386_DIR}/i8254.c
  ${TINY386_DIR}/i8042.c
  ${TINY386_DIR}/ide.c
  ${TINY386_DIR}/vga.c
)
target_include_directories(dvt_tiny386 PUBLIC ${TINY386_DIR})
dvt_compile_options(dvt_tiny386 THIRD_PARTY)
# 256 TLB entries, not 512: 4 KB of SRAM. The guest's unaligned words
# through packed structs, which C allows (the M33 still does them in one
# access; i386.c's casts are undefined behavior).
target_compile_definitions(dvt_tiny386 PRIVATE I386_SMALL_TLB I386_ALIGNED_ONLY)

add_library(dvt_pc STATIC pc.c pc_cmos.c pc_disk.c pc_fwcfg.c pc_keys.c pc_vga.c)
target_include_directories(dvt_pc PUBLIC ${CMAKE_CURRENT_LIST_DIR})
# dvt_disks last: it brings dvt_machine, whose CPU must not be taken.
target_link_libraries(dvt_pc PUBLIC dvt_gfx dvt_input dvt_runner PRIVATE dvt_tiny386 dvt_clock dvt_screen dvt_disks)
dvt_compile_options(dvt_pc)

# SeaBIOS for the machine (lib/seabios, LGPL-3.0; seabios/build.sh with
# seabios/letni-pc.config): BIOS.BIN and VGABIOS.BIN in
# ${CMAKE_BINARY_DIR}/seabios, for the tests and the harness, built on
# demand with the host's gcc. The boards load them from the card.
set(PC_SEABIOS_OUT "${CMAKE_BINARY_DIR}/seabios")
file(GLOB_RECURSE _seabios_sources "${CMAKE_CURRENT_LIST_DIR}/../../lib/seabios/src/*.[chS]"
  "${CMAKE_CURRENT_LIST_DIR}/../../lib/seabios/vgasrc/*.[chS]")
add_custom_command(
  OUTPUT ${PC_SEABIOS_OUT}/BIOS.BIN ${PC_SEABIOS_OUT}/VGABIOS.BIN
  COMMAND ${CMAKE_CURRENT_LIST_DIR}/seabios/build.sh ${PC_SEABIOS_OUT}
  DEPENDS ${CMAKE_CURRENT_LIST_DIR}/seabios/build.sh ${CMAKE_CURRENT_LIST_DIR}/seabios/letni-pc.config
    ${CMAKE_CURRENT_LIST_DIR}/seabios/386-no-bswap.patch
    ${CMAKE_CURRENT_LIST_DIR}/seabios/bell-scroll.patch
    ${CMAKE_CURRENT_LIST_DIR}/seabios/mono-mode.patch
    ${_seabios_sources}
  COMMENT "Building SeaBIOS for letni-pc"
  VERBATIM)
add_custom_target(pc_seabios DEPENDS ${PC_SEABIOS_OUT}/BIOS.BIN ${PC_SEABIOS_OUT}/VGABIOS.BIN)
