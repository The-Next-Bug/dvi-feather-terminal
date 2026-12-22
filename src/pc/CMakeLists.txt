# letni-pc's machine (bd adn; docs/ideas/x86.md): an AT-class PC around
# Tiny386's CPU and devices (lib/tiny386, vendored, BSD-3-Clause; the
# devices MIT), with pc.c, the machine, pc_cmos.c, pc_fwcfg.c, pc_vga.c,
# pc_keys.c and pc_disk.c ours, and the PC's CP437 fonts font_gen.py makes.
# Portable, host-tested (test/test_pc.c).

set(TINY386_DIR "${CMAKE_CURRENT_LIST_DIR}/../../lib/tiny386")
add_library(dvt_tiny386 STATIC
  ${TINY386_DIR}/i386.c
  ${TINY386_DIR}/i8259.c
  ${TINY386_DIR}/i8254.c
  ${TINY386_DIR}/i8042.c
  ${TINY386_DIR}/ide.c
)
target_include_directories(dvt_tiny386 PUBLIC ${TINY386_DIR})
dvt_compile_options(dvt_tiny386 THIRD_PARTY)
# 256 TLB entries, not 512: 4 KB of SRAM. The guest's unaligned words
# through packed structs, which C allows (the M33 still does them in one
# access; i386.c's casts are undefined behavior).
target_compile_definitions(dvt_tiny386 PRIVATE I386_SMALL_TLB I386_ALIGNED_ONLY)

# The fonts: Terminus, and misc-fixed for 43 and 50 rows, in code page
# 437's order, in flash; pc_vga.c copies the one for the output and the
# text mode's rows into SRAM.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(PC_FONT_GEN "${CMAKE_CURRENT_LIST_DIR}/../render/font_gen.py")
set(PC_FONTS "${CMAKE_CURRENT_LIST_DIR}/../../assets/fonts")
set(PC_FONT_SOURCES "")
foreach(f "8x16;Uni2-Terminus16.psf.gz;8;16;0" "9x16;Uni2-Terminus16.psf.gz;9;16;1"
          "10x20;Uni2-Terminus20x10.psf.gz;10;20;0" "12x24;Uni2-Terminus24x12.psf.gz;12;24;0"
          "8x14;Uni2-Terminus14.psf.gz;8;14;0" "8x12;misc-fixed-6x12.bdf;8;12;2"
          "8x10;misc-fixed-6x10.bdf;8;10;2" "8x9;misc-fixed-6x9.bdf;8;9;2")
  list(GET f 0 name)
  list(GET f 1 source)
  list(GET f 2 width)
  list(GET f 3 height)
  list(GET f 4 pad)
  set(out "${CMAKE_CURRENT_BINARY_DIR}/pc_font_${name}.c")
  add_custom_command(
    OUTPUT ${out}
    COMMAND Python3::Interpreter ${PC_FONT_GEN} --cp437 --flash --pad-x ${pad}
            ${PC_FONTS}/${source} ${width} ${height} pc_font_${name} ${out}
    DEPENDS ${PC_FONT_GEN} ${PC_FONTS}/${source}
    COMMENT "Generating pc_font_${name} (${source}, code page 437)"
    VERBATIM)
  list(APPEND PC_FONT_SOURCES ${out})
endforeach()

add_library(dvt_pc STATIC pc.c pc_cmos.c pc_disk.c pc_fwcfg.c pc_keys.c pc_vga.c ${PC_FONT_SOURCES})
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
    ${_seabios_sources}
  COMMENT "Building SeaBIOS for letni-pc"
  VERBATIM)
add_custom_target(pc_seabios DEPENDS ${PC_SEABIOS_OUT}/BIOS.BIN ${PC_SEABIOS_OUT}/VGABIOS.BIN)
