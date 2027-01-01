# Host unit tests for the portable terminal code (no pico-sdk). Run with
# scripts/test.sh, or:
#   cmake -S test -B build/test && cmake --build build/test && ctest --test-dir build/test
cmake_minimum_required(VERSION 3.13)
# For scripts/lint.sh (clang-tidy).
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
project(dvi_terminal_tests C)
set(CMAKE_C_STANDARD 11)

enable_testing()

set(SRC "${CMAKE_CURRENT_LIST_DIR}/../src")
include(../cmake/dvt.cmake)

# The portable libraries, sanitized like the tests; ours with warnings as
# errors (FatFs and z80pack built as they come).
set(DVT_C_OPTIONS -fsanitize=address,undefined)
set(DVT_WARNING_OPTIONS -Werror)
# The tests cover the WiFi modem's code (a firmware option, WIFI_MODEM).
add_compile_definitions(WIFI_MODEM=1)
# Test-only functions that need a library's internals (raster_glyph_row,
# ...): a firmware build calling one fails to compile.
add_compile_definitions(DVT_TESTING=1)
add_subdirectory(../src src)

# unit_test(<name> <sources or libraries>...): builds test_<name> from
# test_<name>.c, the given src/ files and dvt_* libraries, and registers it
# with CTest: as SPLIT_<name> tests (<name>.<i>of<n>, TEST_SHARD in test.h)
# that can run at the same time, for the slow ones.
set(SPLIT_machine 12)
set(SPLIT_pc 6)
set(SPLIT_pcvideo 4)
set(SPLIT_runner 3)
set(SPLIT_dostests 6)
function(unit_test name)
  set(srcs "")
  set(libs "")
  foreach(a ${ARGN})
    if(TARGET ${a})
      list(APPEND libs ${a})
    else()
      list(APPEND srcs "${SRC}/${a}")
    endif()
  endforeach()
  add_executable(test_${name} test_${name}.c ${srcs})
  target_link_libraries(test_${name} ${libs})
  target_include_directories(test_${name} PRIVATE ${SRC})
  target_compile_options(test_${name} PRIVATE -Wall -Wextra -Werror -fsanitize=address,undefined)
  target_link_options(test_${name} PRIVATE -fsanitize=address,undefined)
  if(NOT SPLIT_${name})
    add_test(NAME ${name} COMMAND test_${name})
    return()
  endif()
  set(n ${SPLIT_${name}})
  foreach(i RANGE 1 ${n})
    add_test(NAME ${name}.${i}of${n} COMMAND test_${name})
    set_tests_properties(${name}.${i}of${n} PROPERTIES ENVIRONMENT "TEST_SHARD=${i}/${n}")
  endforeach()
endfunction()

# src/board/board.h's pin checks against every boards/*.h and some mistakes.
add_test(NAME board COMMAND ${CMAKE_CURRENT_LIST_DIR}/test_board.sh)
set_tests_properties(board PROPERTIES ENVIRONMENT "CC=${CMAKE_C_COMPILER}")

unit_test(screen dvt_screen)
unit_test(vtparse dvt_term)
unit_test(term dvt_term)
unit_test(telnet dvt_term)
unit_test(palette dvt_screen)
unit_test(raster dvt_render dvt_ui)
# The user guide's screenshots and settings tables (docs/guide/gen/docgen.c,
# run by scripts/docs.sh; bd 1ay): built with the tests, not one of them.
add_executable(docgen ${CMAKE_CURRENT_LIST_DIR}/../docs/guide/gen/docgen.c diskio_ram.c picture.c
  ${CMAKE_CURRENT_LIST_DIR}/../apps/terminal/terminal_bios.c)
target_link_libraries(docgen dvt_ui dvt_term dvt_render dvt_settings dvt_clock dvt_screen)
target_include_directories(docgen PRIVATE ${SRC} ${SRC}/video ${CMAKE_CURRENT_LIST_DIR}
  ${CMAKE_CURRENT_LIST_DIR}/../apps/terminal)
target_compile_options(docgen PRIVATE -Wall -Wextra -Werror -fsanitize=address,undefined)
target_link_options(docgen PRIVATE -fsanitize=address,undefined)
unit_test(runner dvt_runner)
# Never with dvt_machine: both have z80pack's CPU, whose state is globals.
unit_test(trs80 dvt_trs80 dvt_sound)
target_link_libraries(test_trs80 m)
unit_test(trs80_picture dvt_trs80 dvt_screen)
unit_test(trs80_keyboard dvt_trs80)
unit_test(wd1793 dvt_trs80 dvt_disks)
unit_test(trs80_hard dvt_trs80 dvt_disks)
# Its clock is trs80.c's: that machine's CPU before dvt_disks' dvt_machine's.
unit_test(trs80_frehd dvt_trs80 dvt_trs80_z80pack dvt_disks)
foreach(_t trs80 trs80_picture trs80_keyboard wd1793 trs80_hard trs80_frehd)
  target_sources(test_${_t} PRIVATE diskio_ram.c)
  target_link_libraries(test_${_t} fatfs)
endforeach()
# The real ROM (lib/trs80-roms).
target_compile_definitions(test_trs80 PRIVATE
  MODEL4_ROM="${CMAKE_CURRENT_LIST_DIR}/../lib/trs80-roms/model4.rom")
# letni-pc's machine with SeaBIOS (bd adn.2).
unit_test(pc dvt_pc dvt_disks dvt_sound)
target_sources(test_pc PRIVATE pc_host.c diskio_ram.c)
target_link_libraries(test_pc fatfs)
target_compile_definitions(test_pc PRIVATE PC_BIOS_DIR="${CMAKE_BINARY_DIR}/seabios"
  PC_DOS_IMG="${CMAKE_BINARY_DIR}/freedos/BOOT.IMG")
# A small FreeDOS boot disk (its kernel and shell from the committed LiteUSB
# zip) for test_dos (the prompt and DIR) and test_mouse, test_mouse_packets
# (CuteMouse, from the same zip; mouse.asm, ps2.asm).
set(_fd_zip ${CMAKE_CURRENT_LIST_DIR}/../assets/pc/FD14-LiteUSB.zip)
add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/freedos/BOOT.IMG
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/freedos
  COMMAND nasm -f bin -o ${CMAKE_BINARY_DIR}/freedos/MOUSE.COM ${CMAKE_CURRENT_LIST_DIR}/freedos/mouse.asm
  COMMAND nasm -f bin -o ${CMAKE_BINARY_DIR}/freedos/PS2.COM ${CMAKE_CURRENT_LIST_DIR}/freedos/ps2.asm
  COMMAND Python3::Interpreter -I ${CMAKE_CURRENT_LIST_DIR}/freedos/mkboot.py --ctmouse ${_fd_zip}
    ${CMAKE_BINARY_DIR}/freedos/BOOT.IMG ${CMAKE_BINARY_DIR}/freedos/MOUSE.COM
    ${CMAKE_BINARY_DIR}/freedos/PS2.COM
  DEPENDS ${CMAKE_CURRENT_LIST_DIR}/freedos/mkboot.py ${CMAKE_CURRENT_LIST_DIR}/freedos/mouse.asm
    ${CMAKE_CURRENT_LIST_DIR}/freedos/ps2.asm ${_fd_zip}
  COMMENT "Making the FreeDOS boot disk (test/freedos/mkboot.py)"
  VERBATIM)
add_custom_target(pc_dos_image DEPENDS ${CMAKE_BINARY_DIR}/freedos/BOOT.IMG)
add_dependencies(test_pc pc_seabios pc_dos_image)
# letni-pc's video tests (bd adn.18): test/pcvideo's own guest, the image a
# person runs on a board (scripts/pc-card.sh), each screen checked.
unit_test(pcvideo dvt_pc dvt_disks)
target_sources(test_pcvideo PRIVATE pc_host.c diskio_ram.c)
target_link_libraries(test_pcvideo fatfs)
target_compile_definitions(test_pcvideo PRIVATE PC_BIOS_DIR="${CMAKE_BINARY_DIR}/seabios"
  PC_VIDTEST_IMG="${CMAKE_BINARY_DIR}/pcvideo/VIDTEST.IMG")
file(GLOB _pcvideo_sources "${CMAKE_CURRENT_LIST_DIR}/pcvideo/*")
add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/pcvideo/VIDTEST.IMG
  COMMAND ${CMAKE_CURRENT_LIST_DIR}/pcvideo/build.sh ${CMAKE_BINARY_DIR}/pcvideo
  DEPENDS ${_pcvideo_sources} ${CMAKE_CURRENT_LIST_DIR}/pcbench/link.ld
  COMMENT "Building the PC's video tests (test/pcvideo)"
  VERBATIM)
add_custom_target(pc_video_image DEPENDS ${CMAKE_BINARY_DIR}/pcvideo/VIDTEST.IMG)
add_dependencies(test_pcvideo pc_seabios pc_video_image)
# Other people's DOS video tests on letni-pc (bd adn.18.10): VGATEST on a
# FreeDOS disk, the one a person runs on a board.
unit_test(dostests dvt_pc dvt_disks dvt_sound)
target_sources(test_dostests PRIVATE pc_host.c diskio_ram.c)
target_link_libraries(test_dostests fatfs m)
target_compile_definitions(test_dostests PRIVATE PC_BIOS_DIR="${CMAKE_BINARY_DIR}/seabios"
  PC_DOSTEST_IMG="${CMAKE_BINARY_DIR}/dostests/DOSTEST.IMG" PC_TOOLS_IMG="${CMAKE_BINARY_DIR}/pctools/TOOLS.IMG")
file(GLOB_RECURSE _dostests_sources "${CMAKE_CURRENT_LIST_DIR}/dostests/*" "${CMAKE_CURRENT_LIST_DIR}/../lib/vgatest/*"
  "${CMAKE_CURRENT_LIST_DIR}/../lib/cga_comp/*")
add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/dostests/DOSTEST.IMG
  COMMAND ${CMAKE_CURRENT_LIST_DIR}/dostests/build.sh ${CMAKE_BINARY_DIR}/dostests
  DEPENDS ${_dostests_sources} ${CMAKE_CURRENT_LIST_DIR}/freedos/mkboot.py ${_fd_zip}
    ${CMAKE_CURRENT_LIST_DIR}/../assets/pc/edit07d.zip
  COMMENT "Making the DOS video tests' disk (test/dostests)"
  VERBATIM)
add_custom_target(pc_dostest_image DEPENDS ${CMAKE_BINARY_DIR}/dostests/DOSTEST.IMG)
# And our own DOS tools' floppy, run from that disk.
file(GLOB _pctools_sources "${CMAKE_CURRENT_LIST_DIR}/../src/pc/tools/*")
add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/pctools/TOOLS.IMG
  COMMAND ${CMAKE_CURRENT_LIST_DIR}/../src/pc/tools/build.sh ${CMAKE_BINARY_DIR}/pctools
  DEPENDS ${_pctools_sources}
  COMMENT "Making letni-pc's tools floppy (src/pc/tools)"
  VERBATIM)
add_custom_target(pc_tools_image DEPENDS ${CMAKE_BINARY_DIR}/pctools/TOOLS.IMG)
add_dependencies(test_dostests pc_seabios pc_dostest_image pc_tools_image)
# The guest's VGA, its registers and planes (lib/tiny386/vga.c, bd adn.11).
unit_test(vga dvt_tiny386)
# SingleStepTests on Tiny386's core (bd adn.2): test_sst runs the committed
# subset (test/sst/data); sst_run, optimized and built only with zlib, the
# whole suites for scripts/sst.sh. The MOO reader is lib/moo's.
unit_test(sst dvt_tiny386)
target_sources(test_sst PRIVATE sst/sst_check.c)
target_include_directories(test_sst PRIVATE ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/../lib/moo)
target_compile_definitions(test_sst PRIVATE SST_DATA_DIR="${CMAKE_CURRENT_LIST_DIR}/sst/data")
find_package(ZLIB)
if(ZLIB_FOUND)
  add_executable(sst_run sst/sst_run.c sst/sst_check.c ${CMAKE_CURRENT_LIST_DIR}/../lib/tiny386/i386.c)
  target_include_directories(sst_run PRIVATE ${CMAKE_CURRENT_LIST_DIR}/sst ${CMAKE_CURRENT_LIST_DIR}/../lib/moo
    ${CMAKE_CURRENT_LIST_DIR}/../lib/tiny386)
  target_compile_definitions(sst_run PRIVATE I386_ALIGNED_ONLY I386_NO_COLD)
  target_compile_options(sst_run PRIVATE -O2 -Wall -Wextra)
  set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/../lib/tiny386/i386.c TARGET_DIRECTORY sst_run
    PROPERTIES COMPILE_OPTIONS "-w")
  target_link_libraries(sst_run ZLIB::ZLIB m)
endif()
# Musashi's CPU by its own test programs (bd isx.1).
unit_test(m68k dvt_musashi)
target_compile_definitions(test_m68k PRIVATE M68K_TESTS="${CMAKE_CURRENT_LIST_DIR}/../lib/musashi/test")
unit_test(m68kbench dvt_m68k_bench)
# The Macintosh (bd isx): without Apple's ROM; with it, where the user has put
# it (roms/mac/MACLC.ROM, never in git): skipped without. mac_run, the same
# machine from the command line, is optimized and not sanitized.
add_library(mac_host STATIC mac_host.c)
target_include_directories(mac_host PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_compile_options(mac_host PRIVATE -Wall -Wextra -Werror -fsanitize=address,undefined)
target_link_libraries(mac_host PUBLIC dvt_mac dvt_sound)
unit_test(mac mac_host)
unit_test(mac_rom mac_host)
target_compile_definitions(test_mac_rom PRIVATE MAC_ROM="${CMAKE_CURRENT_LIST_DIR}/../roms/mac/MACLC.ROM")
set_tests_properties(mac_rom PROPERTIES SKIP_RETURN_CODE 77)
add_library(mac_run_vendored STATIC)
dvt_rebuild(mac_run_vendored dvt_musashi)
target_compile_options(mac_run_vendored PRIVATE -O2 -w)
add_executable(mac_run mac_run.c mac_host.c)
dvt_rebuild(mac_run dvt_common dvt_input dvt_runner dvt_sound dvt_mac)
target_include_directories(mac_run PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../lib/musashi)
target_compile_options(mac_run PRIVATE -O2 -Wall -Wextra -Werror)
target_link_libraries(mac_run mac_run_vendored)
# test386.asm, a ROM that checks a 386's protected mode (bd adn.15).
unit_test(test386 dvt_tiny386)
set(_test386 ${CMAKE_CURRENT_LIST_DIR}/../lib/test386)
target_compile_definitions(test_test386 PRIVATE TEST386_ROM="${CMAKE_BINARY_DIR}/test386/TEST386.BIN"
  TEST386_REFERENCE="${_test386}/test386-EE-reference.txt")
file(GLOB_RECURSE _test386_sources "${_test386}/src/*.asm")
add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/test386/TEST386.BIN
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/test386
  COMMAND nasm -w-all -i${CMAKE_CURRENT_LIST_DIR}/test386/ -i${_test386}/src/ -f bin
    -o ${CMAKE_BINARY_DIR}/test386/TEST386.BIN ${_test386}/src/test386.asm
  DEPENDS ${CMAKE_CURRENT_LIST_DIR}/test386/configuration.asm ${_test386_sources}
  COMMENT "Assembling test386.asm (lib/test386)"
  VERBATIM)
add_custom_target(test386_rom DEPENDS ${CMAKE_BINARY_DIR}/test386/TEST386.BIN)
add_dependencies(test_test386 test386_rom)
unit_test(hidkeys dvt_input)
unit_test(hidmouse dvt_input)
unit_test(keyroute dvt_input)
unit_test(vtkeys dvt_term)
unit_test(blank dvt_input)
unit_test(keyname dvt_input)
unit_test(settings dvt_settings)
unit_test(displayask dvt_ui)
unit_test(setupflow dvt_ui)
target_sources(test_setupflow PRIVATE diskio_ram.c)
unit_test(bios_keys dvt_bios_ui)
unit_test(bios dvt_bios_ui)
unit_test(bios_widgets dvt_bios_ui)
unit_test(bios_line dvt_bios_ui)
unit_test(bios_dialog dvt_bios_ui)
# The terminal's set-up config (apps/terminal/terminal_bios.c): its line's uses
# and the call window.
unit_test(terminal_bios dvt_ui)
target_sources(test_terminal_bios PRIVATE diskio_ram.c ${CMAKE_CURRENT_LIST_DIR}/../apps/terminal/terminal_bios.c)
target_include_directories(test_terminal_bios PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../apps/terminal)
# The widgets bound to the settings store, keyview's whole config included
# (its firmware widget brings FatFs: the RAM volumes).
unit_test(bios_store dvt_bios_ui dvt_ui)
target_sources(test_bios_store PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../apps/keyview/keyview_bios.c diskio_ram.c)
target_include_directories(test_bios_store PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../apps/keyview)
unit_test(splash dvt_render)
unit_test(textcells dvt_render)
unit_test(gfx dvt_gfx)
unit_test(gfx_lines dvt_gfx)
unit_test(gfx_stage dvt_gfx)
unit_test(clock dvt_clock)
unit_test(ay dvt_sound)
unit_test(speaker dvt_sound)
unit_test(rtc dvt_rtc_chips)
unit_test(xonxoff dvt_common)
unit_test(printjob dvt_printer)
unit_test(lineshare dvt_printer)
unit_test(modem dvt_modem)
unit_test(ltlink dvt_modem)
unit_test(zmi dvt_modem)
unit_test(espflash dvt_modem)
# Also checks the containers scripts/build-zimodem.sh made, if there are any.
target_compile_definitions(test_zmi PRIVATE
  ZMI_FILE="${CMAKE_CURRENT_LIST_DIR}/../build/zimodem/ZIMODEM.ZMI"
  ZMI_C3_FILE="${CMAKE_CURRENT_LIST_DIR}/../build/zimodem-xhc3f/ZIMODEM.ZMI")
unit_test(settings_store dvt_settings)
unit_test(uf2 dvt_settings)
# Also checks the firmware build/pico2-dvi-sock made, if there is one.
target_compile_definitions(test_uf2 PRIVATE
  FIRMWARE_UF2="${CMAKE_CURRENT_LIST_DIR}/../build/pico2-dvi-sock/dvi_terminal.uf2")

# FatFs on RAM volumes (diskio_ram.c, the disk_* functions FatFs calls).
unit_test(lz dvt_disks)
target_sources(test_lz PRIVATE diskio_ram.c)
unit_test(machine dvt_ui dvt_term dvt_clock dvt_sound)
target_sources(test_machine PRIVATE machine_host.c diskio_ram.c)
# AYPLAY's tunes as built for the disks, to compare its writes with, and
# the PSRAM boards' MP/M; from DISKIMG_DIR when the images were made apart
# (src/disks/diskimg.cmake).
if(DISKIMG_DIR)
  set(_disks_out "${DISKIMG_DIR}")
else()
  set(_disks_out "${CMAKE_BINARY_DIR}/src/disks/generated")
endif()
target_compile_definitions(test_machine PRIVATE TUNES_DIR="${_disks_out}/tunes"
  MPM7_DIR="${_disks_out}/mpm7")
unit_test(xfer dvt_disks)
target_sources(test_xfer PRIVATE diskio_ram.c)
unit_test(drives dvt_disks)
target_sources(test_drives PRIVATE diskio_ram.c)
# The TRS-80's disk images for the tests.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_target(trs80_disks
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/trs80_disks.py ${CMAKE_BINARY_DIR}/trs80-disks
  VERBATIM)
foreach(_t drives wd1793)
  target_compile_definitions(test_${_t} PRIVATE TRS80_DISKS="${CMAKE_BINARY_DIR}/trs80-disks")
  add_dependencies(test_${_t} trs80_disks)
endforeach()
unit_test(drivepanel dvt_ui)
target_sources(test_drivepanel PRIVATE diskio_ram.c)
unit_test(statusline dvt_ui)
target_sources(test_statusline PRIVATE diskio_ram.c)
unit_test(shell dvt_ui)
target_sources(test_shell PRIVATE diskio_ram.c)
# The demo machine (apps/demobox, portable), and its ROMs as rom_gen.py makes them.
unit_test(demobox dvt_ui dvt_gfx dvt_runner dvt_render dvt_sound)
target_sources(test_demobox PRIVATE diskio_ram.c ${CMAKE_CURRENT_LIST_DIR}/../apps/demobox/demobox.c)
target_include_directories(test_demobox PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../apps/demobox)
target_compile_definitions(test_demobox PRIVATE ROMS_DIR="${CMAKE_BINARY_DIR}/demobox-roms")
add_custom_target(demobox_roms
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/../apps/demobox/rom_gen.py ${CMAKE_BINARY_DIR}/demobox-roms
  VERBATIM)
add_dependencies(test_demobox demobox_roms)
# The TRS-80's set-up config (apps/trs80/model4_bios.c, bd o62.8.4): its
# line's uses kept in its section. dvt_trs80 first, as in the
# harness.
unit_test(model4_bios dvt_trs80 dvt_trs80_disks dvt_ui)
target_sources(test_model4_bios PRIVATE diskio_ram.c ${CMAKE_CURRENT_LIST_DIR}/../apps/trs80/model4.c
  ${CMAKE_CURRENT_LIST_DIR}/../apps/trs80/model4_bios.c)
target_include_directories(test_model4_bios PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../apps/trs80)
# The harness (test/harness, bd c0e.10.4): any machine in the shell run by a
# script; its tests, and the command with the machines' own scripts.
add_library(harness_lib STATIC harness/harness.c harness/machines.c harness/terminal.c picture.c diskio_ram.c
  ${CMAKE_CURRENT_LIST_DIR}/../apps/demobox/demobox.c ${CMAKE_CURRENT_LIST_DIR}/../apps/trs80/model4.c ${CMAKE_CURRENT_LIST_DIR}/../apps/trs80/model4_bios.c
  ${CMAKE_CURRENT_LIST_DIR}/../apps/trs80/model4_keys.c
  ${CMAKE_CURRENT_LIST_DIR}/../apps/keyview/keyview_bios.c ${CMAKE_CURRENT_LIST_DIR}/../apps/keyview/keyview_storage.c
  ${CMAKE_CURRENT_LIST_DIR}/../apps/letni-pc/letnipc.c ${CMAKE_CURRENT_LIST_DIR}/../apps/letni-pc/letnipc_install.c
  ${CMAKE_CURRENT_LIST_DIR}/../apps/mac/maclc.c ${CMAKE_CURRENT_LIST_DIR}/../apps/terminal/terminal_bios.c)
target_include_directories(harness_lib PUBLIC harness ${CMAKE_CURRENT_LIST_DIR} ${SRC} ${SRC}/video
  ${CMAKE_CURRENT_LIST_DIR}/../apps/demobox ${CMAKE_CURRENT_LIST_DIR}/../apps/trs80
  ${CMAKE_CURRENT_LIST_DIR}/../apps/keyview ${CMAKE_CURRENT_LIST_DIR}/../apps/letni-pc
  ${CMAKE_CURRENT_LIST_DIR}/../apps/mac
  ${CMAKE_CURRENT_LIST_DIR}/../apps/terminal)
target_compile_definitions(harness_lib PUBLIC DEMOBOX_ROMS="${CMAKE_BINARY_DIR}/demobox-roms"
  TRS80_ROMS="${CMAKE_BINARY_DIR}/trs80-roms" HARNESS_FILES="${CMAKE_CURRENT_LIST_DIR}/harness/files")
target_compile_options(harness_lib PUBLIC -Wall -Wextra -Werror -fsanitize=address,undefined)
target_link_options(harness_lib PUBLIC -fsanitize=address,undefined)
# dvt_trs80 before dvt_ui, which brings dvt_machine: both have z80pack's CPU,
# and only one of them may be used here (as in apps/trs80).
target_link_libraries(harness_lib PUBLIC dvt_trs80 dvt_trs80_disks dvt_pc dvt_pc_disks dvt_mac dvt_ui dvt_gfx dvt_runner dvt_render dvt_settings dvt_sound dvt_term dvt_clock m)
# For the TRS-80 a ROM of the tests' own.
add_custom_target(trs80_roms
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/trs80_rom.py ${CMAKE_BINARY_DIR}/trs80-roms
  VERBATIM)
add_dependencies(harness_lib demobox_roms trs80_roms)
unit_test(harness harness_lib)
unit_test(maclc harness_lib)
add_executable(harness harness/main.c)
target_link_libraries(harness harness_lib)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/harness-out)
add_test(NAME harness_demobox COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/demobox.txt ${CMAKE_BINARY_DIR}/harness-out)
add_test(NAME harness_trs80 COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/trs80.txt ${CMAKE_BINARY_DIR}/harness-out)
# Set-up's firmware update at 640x480 (bd o62.14), the harness's files for its
# stand-in UF2s.
add_test(NAME harness_trs80_update COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/trs80-update.txt
  ${CMAKE_BINARY_DIR}/harness-out ${CMAKE_CURRENT_LIST_DIR}/harness/files)
# The update from the start screen and the ROMs' screen, with nothing but a stick.
add_test(NAME harness_start_update COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/start-update.txt
  ${CMAKE_BINARY_DIR}/harness-out ${CMAKE_CURRENT_LIST_DIR}/harness/files)
# Its Line tab (bd o62.8.4): the RS-232 port and the printer.
add_test(NAME harness_trs80_line COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/trs80-line.txt ${CMAKE_BINARY_DIR}/harness-out)
# letni-pc's ROMs from the firmware onto the card (bd adn.19), and its own
# settings (bd adn.28); the guide's pictures (scripts/docs.sh).
foreach(_t install update settings guide)
  add_test(NAME harness_pc_${_t} COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/letni-pc-${_t}.txt
    ${CMAKE_BINARY_DIR}/harness-out ${CMAKE_CURRENT_LIST_DIR}/harness/files)
endforeach()
# The Macintosh's Line tab (bd isx.19), then its Storage tab (bd isx.14).
add_test(NAME harness_mac_line COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/mac-line.txt ${CMAKE_BINARY_DIR}/harness-out)
add_test(NAME harness_mac_storage COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/mac-storage.txt
  ${CMAKE_BINARY_DIR}/harness-out ${CMAKE_CURRENT_LIST_DIR}/harness/files)
add_test(NAME harness_terminal COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/terminal.txt ${CMAKE_BINARY_DIR}/harness-out)
# A tour of every tab of its set-up (bd o62.5.8); the TRS-80's is below.
add_test(NAME harness_terminal_tour COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/terminal-tour.txt ${CMAKE_BINARY_DIR}/harness-out)
add_test(NAME harness_terminal_storage COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/terminal-storage.txt ${CMAKE_BINARY_DIR}/harness-out)
add_test(NAME harness_terminal_line COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/terminal-line.txt ${CMAKE_BINARY_DIR}/harness-out)
add_test(NAME harness_keyview COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/keyview.txt ${CMAKE_BINARY_DIR}/harness-out)
# keyview's set-up on the boards: what each has fitted (bd o62.2); a tour
# of every tab and sub-pane (bd o62.2.7); its Storage tab (bd o62.4); its
# Line tab (bd o62.3) and the Adalogger Feather, without RTS/CTS.
foreach(_b sock frankless tour storage line adalogger)
  add_test(NAME harness_keyview_${_b}
    COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/keyview-${_b}.txt ${CMAKE_BINARY_DIR}/harness-out)
endforeach()
# With the real ROM (lib/trs80-roms).
set(_roms "${CMAKE_CURRENT_LIST_DIR}/../lib/trs80-roms")
foreach(_t basic boot-ldos boot-lsdos clock dates-both dates-ldos dates-lsdos hard-ldos hard-lsdos ldos lsdos lsdos-64k lsdos-12mhz install keyboard games lsgames lsplot print rs232 sound tape guide tour)
  add_test(NAME harness_trs80_${_t}
    COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/trs80-${_t}.txt ${CMAKE_BINARY_DIR}/harness-out ${_roms})
endforeach()
# XDIR, XCOPY, XBACKUP, XREMOVE/XKILL and WORMS from the disks LSUTIL and
# LDUTIL (bd k3o.39), with files of each kind for /XFER; the ROMs are its
# binary ones.
set(_utils "${CMAKE_BINARY_DIR}/trs80-utils")
file(COPY ${_roms}/model4.rom ${_roms}/model3.rom DESTINATION ${_utils})
string(REPEAT "A line of a PC's text, and\ta tab\r\n" 40 _text)
string(ASCII 1 _one)
file(WRITE ${_utils}/crlf.txt "${_text}")
string(REPLACE "\r\n" "\r" _text "${_text}")
file(WRITE ${_utils}/cr.txt "${_text}")
file(WRITE ${_utils}/lf.txt "one\n\ttwo\nthree\n")
file(WRITE ${_utils}/lfback.txt "one\r\n\ttwo\r\nthree\r\n")
file(WRITE ${_utils}/mixed.txt "one\r\ntwo\nthree\r\n")
string(REPEAT "x\r\n" 300 _text)
file(WRITE ${_utils}/late.txt "${_text}${_one}\r\n")
file(WRITE ${_utils}/empty.txt "")
file(WRITE ${_utils}/b1.dat "Z")
foreach(_n 255 256 257 286000)
  string(REPEAT "${_one}" ${_n} _text)
  file(WRITE ${_utils}/b${_n}.dat "${_text}")
endforeach()
foreach(_t lsdos ldos)
  add_test(NAME harness_trs80_utils-${_t}
    COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/trs80-utils-${_t}.txt ${CMAKE_BINARY_DIR}/harness-out ${_utils})
endforeach()
# The Model 4P diagnostic (bd v0z.1): DIAG4P.ROM as the firmware builds it,
# under the name the script copies, with the ROMS.CFG that points the ROM
# slot at it.
add_custom_target(trs80_diag4p
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/trs80-diag4p
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_BINARY_DIR}/src/trs80/DIAG4P.ROM
    ${CMAKE_BINARY_DIR}/trs80-diag4p/diag4p.rom
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_LIST_DIR}/harness/roms-diag4p.cfg
    ${CMAKE_BINARY_DIR}/trs80-diag4p/roms.cfg
  VERBATIM)
add_dependencies(trs80_diag4p dvt_trs80_disks)
add_dependencies(harness_lib trs80_diag4p)
add_test(NAME harness_trs80_diag4p
  COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/trs80-diag4p.txt ${CMAKE_BINARY_DIR}/harness-out
    ${CMAKE_BINARY_DIR}/trs80-diag4p)
# The Model 4 ROM set as the firmware builds it (bd v0z.6): the Gen 2,
# XDROM, XROM and XDROM Diagnostic images under the names the scripts copy,
# each with the ROMS.CFG that points the ROM slot at it. The src build's
# trs80_romset target assembles them; the Diagnostic's card name is
# XDIAG.ROM (8.3; the build's is XDROMDIAG.ROM).
add_custom_target(trs80_romset_files
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/trs80-romset
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_BINARY_DIR}/src/trs80/roms/MODEL4G2.ROM
    ${CMAKE_BINARY_DIR}/trs80-romset/model4g2.rom
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_BINARY_DIR}/src/trs80/roms/XDROM.ROM
    ${CMAKE_BINARY_DIR}/trs80-romset/xdrom.rom
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_BINARY_DIR}/src/trs80/roms/XROM.ROM
    ${CMAKE_BINARY_DIR}/trs80-romset/xrom.rom
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_BINARY_DIR}/src/trs80/roms/XDROMDIAG.ROM
    ${CMAKE_BINARY_DIR}/trs80-romset/xdromdiag.rom
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_LIST_DIR}/harness/roms-model4g2.cfg
    ${CMAKE_BINARY_DIR}/trs80-romset/roms-model4g2.cfg
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_LIST_DIR}/harness/roms-xdrom.cfg
    ${CMAKE_BINARY_DIR}/trs80-romset/roms-xdrom.cfg
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_LIST_DIR}/harness/roms-xrom.cfg
    ${CMAKE_BINARY_DIR}/trs80-romset/roms-xrom.cfg
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_LIST_DIR}/harness/roms-xdiag.cfg
    ${CMAKE_BINARY_DIR}/trs80-romset/roms-xdiag.cfg
  VERBATIM)
add_dependencies(trs80_romset_files trs80_romset)
add_dependencies(harness_lib trs80_romset_files)
foreach(_t model4g2 xdrom xrom xdiag roms)
  add_test(NAME harness_trs80_${_t}
    COMMAND harness ${CMAKE_CURRENT_LIST_DIR}/harness/trs80-${_t}.txt ${CMAKE_BINARY_DIR}/harness-out
      ${CMAKE_BINARY_DIR}/trs80-romset)
endforeach()
unit_test(romfile dvt_disks)
target_sources(test_romfile PRIVATE diskio_ram.c)
unit_test(usbvol dvt_disks)
# Its own sparse disk (any card size) as drive 0.
unit_test(sdformat dvt_disks)
# The SD card's driver, the pico-sdk's part of it made up (sdstub): the test
# includes sdcard.c, and is FatFs's disk 0.
unit_test(sdcard fatfs)
target_include_directories(test_sdcard PRIVATE ${CMAKE_CURRENT_LIST_DIR}/sdstub ${SRC}/storage)
# The guide's memory figures (docs/guide/gen/gen_memory.py).
add_test(NAME gen_memory COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/test_gen_memory.py)
# The API reference's comments (docs/api/doxyfilter.py), the guide's versions
# on the Pages site (docs/guide/gen/pages_site.py).
add_test(NAME doxyfilter COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/test_doxyfilter.py)
add_test(NAME pages_site COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/test_pages_site.py)
# The AppleTalk relay and watcher (tools/ltoudp.py).
add_test(NAME ltoudp COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/test_ltoudp.py)
# Who gets which frame in the router's port for WiFi modems (tools/router).
add_test(NAME router COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/test_router.py)
# The converter of TRS-80 disk images (tools/trs80disk.py).
add_test(NAME trs80disk COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/test_trs80disk.py)
# LS-DOS from its source (tools/lsdos.py, tools/mras.py): the vendored disk again.
add_test(NAME lsdos COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/test_lsdos.py)
# DIAG4P.ROM's bytes (bd v0z.1): the vendored bin, the hex beside it, and
# the image the build made (src/trs80/DIAG4P.ROM, as the harness's
# trs80-diag4p boots it).
add_test(NAME diag4p
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/test_diag4p.py
    ${CMAKE_BINARY_DIR}/src/trs80/DIAG4P.ROM
    ${CMAKE_CURRENT_LIST_DIR}/../lib/trs80-diagnosticrom/trs80m4pdiag.bin
    ${CMAKE_CURRENT_LIST_DIR}/../lib/trs80-diagnosticrom/trs80m4pdiag.hex)
# The reference ROM images and the extractor (bd v0z.2): the checked-in
# rows rebuild the checked-in images, and every gate passes (the published
# checksums, the Gen 1 cross-check against lib/trs80-roms/model4.rom, the
# XDROM/XROM diff bytes, the Diagnostic's facts).
add_test(NAME romref
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/test_romref.py
    ${CMAKE_CURRENT_LIST_DIR}/../src/trs80/roms/reference)
# The Model 4 ROM set as the build makes it (bd v0z.4): the romset test
# (bd v0z.5) byte-compares the four images against the reference images;
# the harness's smoke tests (bd v0z.6) boot them too, so the harness
# depends on the src build's trs80_romset target and the default build
# makes them.
add_dependencies(harness_lib trs80_romset)
add_test(NAME romset
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/test_romset.py
    ${CMAKE_BINARY_DIR}/src/trs80/roms
    ${CMAKE_CURRENT_LIST_DIR}/../src/trs80/roms/reference)
# The CPU exercisers (minutes): test_cpu is always built, optimized and
# without the sanitizers (they make it ten times slower), and run only with
# -DCPU_TESTS=ON (scripts/test.sh: CPU_TESTS=1). Its own copies of the
# libraries: ours with the test's warnings, the vendored ones as they come.
option(CPU_TESTS "Run the Z80 instruction exercisers (minutes)" OFF)
add_library(cpu_vendored STATIC)
dvt_rebuild(cpu_vendored dvt_z80pack fatfs)
target_compile_options(cpu_vendored PRIVATE -O2)
add_executable(test_cpu test_cpu.c machine_host.c diskio_ram.c)
dvt_rebuild(test_cpu dvt_common dvt_clock dvt_sound dvt_runner dvt_machine dvt_disks)
target_compile_options(test_cpu PRIVATE -O2 -Wall -Wextra -Werror)
target_link_libraries(test_cpu cpu_vendored)
# pc_bench: letni-pc's machine booting a disk image, optimized and without
# the sanitizers, for the CPU's speed (built, never run by ctest: see
# docs/guide/src/hacking/tests.md).
add_library(pc_bench_vendored STATIC)
dvt_rebuild(pc_bench_vendored dvt_tiny386 fatfs)
target_compile_options(pc_bench_vendored PRIVATE -O2 -w)
add_executable(pc_bench pc_bench.c diskio_ram.c)
dvt_rebuild(pc_bench dvt_common dvt_clock dvt_gfx dvt_input dvt_screen dvt_runner dvt_disks dvt_sound dvt_pc)
target_compile_options(pc_bench PRIVATE -O2 -Wall -Wextra -Werror)
target_compile_definitions(pc_bench PRIVATE PC_BIOS_DIR="${CMAKE_BINARY_DIR}/seabios")
target_link_libraries(pc_bench pc_bench_vendored)
add_dependencies(pc_bench pc_seabios pc_bench_image)
# Its own guest: test/pcbench/build.sh makes BENCH.IMG (nasm, the host's gcc).
file(GLOB _pcbench_sources "${CMAKE_CURRENT_LIST_DIR}/pcbench/*")
add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/pcbench/BENCH.IMG
  COMMAND ${CMAKE_CURRENT_LIST_DIR}/pcbench/build.sh ${CMAKE_BINARY_DIR}/pcbench
  DEPENDS ${_pcbench_sources}
  COMMENT "Building the PC benchmark's image (test/pcbench)"
  VERBATIM)
add_custom_target(pc_bench_image DEPENDS ${CMAKE_BINARY_DIR}/pcbench/BENCH.IMG)

if(CPU_TESTS)
  add_test(NAME cpu COMMAND test_cpu)
  set_tests_properties(cpu PROPERTIES TIMEOUT 3600)
endif()
