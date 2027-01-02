# The TRS-80 Model 4 (bd k3o; docs/ideas/trs80.md): trs80.c, the machine
# around z80pack's Z80 core (lib/z80pack, vendored, MIT), trs80_memory.c, its
# memory, wd1793.c, the disk controller, and trs80_hard.c, the hard disks',
# on src/disks' drives, trs80_frehd.c, FreHD's commands for images and files,
# trs80_keyboard.c, trs80_uart.c, the RS-232 port, and trs80_picture.c, its screen, with the character generator
# font_gen.py makes. Portable, host-tested (test/test_trs80.c).

# The core in a second configuration, our sim*.h in z80pack/: src/machine's
# is the CP/M machine's. Its CPU state is globals (A, B, PC, ...), so a
# program links only one of the two machines, and only trs80.c and
# trs80_memory.c see its headers.
set(Z80PACK_DIR "${CMAKE_CURRENT_LIST_DIR}/../../lib/z80pack")
add_library(dvt_trs80_z80pack STATIC
  ${Z80PACK_DIR}/z80core/simglb.c
  ${Z80PACK_DIR}/z80core/simcore.c
  ${Z80PACK_DIR}/z80core/simz80.c
  ${Z80PACK_DIR}/z80core/simz80-cb.c
  ${Z80PACK_DIR}/z80core/simz80-dd.c
  ${Z80PACK_DIR}/z80core/simz80-ddcb.c
  ${Z80PACK_DIR}/z80core/simz80-ed.c
  ${Z80PACK_DIR}/z80core/simz80-fd.c
  ${Z80PACK_DIR}/z80core/simz80-fdcb.c
)
target_include_directories(dvt_trs80_z80pack PUBLIC
  ${CMAKE_CURRENT_LIST_DIR}/z80pack
  ${Z80PACK_DIR}/z80core)
dvt_compile_options(dvt_trs80_z80pack THIRD_PARTY)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(FONTS "${CMAKE_CURRENT_LIST_DIR}/../../assets/fonts")
set(TRS80_FONT "${CMAKE_CURRENT_BINARY_DIR}/trs80_font.c")
add_custom_command(
  OUTPUT ${TRS80_FONT}
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/font_gen.py
          ${FONTS}/misc-fixed-6x12.bdf ${FONTS}/trs80-glyphs.txt ${TRS80_FONT}
  DEPENDS font_gen.py ../render/font_gen.py ${FONTS}/misc-fixed-6x12.bdf ${FONTS}/trs80-glyphs.txt
  COMMENT "Generating the TRS-80's character generator"
  VERBATIM)

# DIAG4P.ROM: misterblack1's Model 4P diagnostic (lib/trs80-diagnosticrom,
# GPL-2.0; bd v0z.1), its 1308-byte boot ROM padded with FFh to the 14 KB
# the app loads a ROM as. Built here because the harness's trs80-diag4p
# boots it from the build tree.
set(DIAG4P_SRC "${CMAKE_CURRENT_LIST_DIR}/../../lib/trs80-diagnosticrom")
set(DIAG4P_ROM "${CMAKE_CURRENT_BINARY_DIR}/DIAG4P.ROM")
add_custom_command(
  OUTPUT ${DIAG4P_ROM}
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_LIST_DIR}/roms/diag4p_gen.py
          ${DIAG4P_SRC}/trs80m4pdiag.bin ${DIAG4P_ROM}
  DEPENDS ${CMAKE_CURRENT_LIST_DIR}/roms/diag4p_gen.py ${DIAG4P_SRC}/trs80m4pdiag.bin
  COMMENT "Padding the Model 4P diagnostic to DIAG4P.ROM"
  VERBATIM)

# The Model 4 ROM set built from source (bd v0z.3, v0z.4): MODEL4G2.ROM,
# XDROM.ROM, XROM.ROM and XDROMDIAG.ROM (14 KB each), assembled by
# roms/build.sh with z80pack's z80asm, built there from lib/z80pack/z80asm
# with the host C compiler, gated on the published checksums. The
# byte-exact test against the reference images is the romset test (bd
# v0z.5); the app's diskimg entries and known[] CRCs come with the
# integration (bd v0z.6). The target runs them on demand; nothing depends
# on them until then.
find_program(HOST_CC NAMES cc gcc clang REQUIRED)
set(TRS80_ROMS_DIR "${CMAKE_CURRENT_LIST_DIR}/roms")
set(TRS80_ROMS_OUT "${CMAKE_CURRENT_BINARY_DIR}/roms")
file(GLOB TRS80_ROMS_SOURCES "${TRS80_ROMS_DIR}/*.asm")
file(GLOB _z80asm_sources "${Z80PACK_DIR}/z80asm/*.[ch]")
add_custom_command(
  OUTPUT ${TRS80_ROMS_OUT}/MODEL4G2.ROM ${TRS80_ROMS_OUT}/XDROM.ROM
    ${TRS80_ROMS_OUT}/XROM.ROM ${TRS80_ROMS_OUT}/XDROMDIAG.ROM
  COMMAND ${CMAKE_COMMAND} -E make_directory ${TRS80_ROMS_OUT}
  COMMAND ${CMAKE_COMMAND} -E env CC=${HOST_CC} ${TRS80_ROMS_DIR}/build.sh ${TRS80_ROMS_OUT}
  DEPENDS ${TRS80_ROMS_DIR}/build.sh ${TRS80_ROMS_SOURCES} ${_z80asm_sources}
  COMMENT "Assembling the Model 4 ROM set (Gen 2, XDROM, XROM, the Diagnostic)"
  VERBATIM)
add_custom_target(trs80_romset DEPENDS
  ${TRS80_ROMS_OUT}/MODEL4G2.ROM ${TRS80_ROMS_OUT}/XDROM.ROM
  ${TRS80_ROMS_OUT}/XROM.ROM ${TRS80_ROMS_OUT}/XDROMDIAG.ROM)

# What starts LDOS or LS-DOS from the hard disk (dos/hdboot*.asm, bd k3o.20.5),
# as C.
set(TRS80_BOOT "${CMAKE_CURRENT_BINARY_DIR}/trs80_boot.c")
set(HD_DIR "${CMAKE_CURRENT_LIST_DIR}/dos")
set(MRAS "${CMAKE_CURRENT_LIST_DIR}/../../tools/mras.py")
add_custom_command(
  OUTPUT ${TRS80_BOOT}
  COMMAND Python3::Interpreter ${MRAS} HDBOOT1 ${CMAKE_CURRENT_BINARY_DIR}/hdboot1.cmd -I ${HD_DIR}
  COMMAND Python3::Interpreter ${MRAS} HDBOOT ${CMAKE_CURRENT_BINARY_DIR}/hdboot.cmd -I ${HD_DIR}
  COMMAND Python3::Interpreter ${HD_DIR}/boot_gen.py ${CMAKE_CURRENT_BINARY_DIR}/hdboot1.cmd
    ${CMAKE_CURRENT_BINARY_DIR}/hdboot.cmd ${TRS80_BOOT}
  DEPENDS ${MRAS} ${HD_DIR}/boot_gen.py ${HD_DIR}/hdboot1.asm ${HD_DIR}/hdboot.asm ${HD_DIR}/hddrv.asm
  VERBATIM)
add_library(dvt_trs80 STATIC trs80.c trs80_memory.c trs80_keyboard.c trs80_picture.c trs80_uart.c wd1793.c trs80_hard.c trs80_frehd.c trs80_format.c ${TRS80_BOOT} ${TRS80_FONT})
target_include_directories(dvt_trs80 PUBLIC ${CMAKE_CURRENT_LIST_DIR})
# dvt_disks last: it brings dvt_machine, whose CPU must not be taken.
target_link_libraries(dvt_trs80 PUBLIC dvt_gfx dvt_input dvt_runner PRIVATE dvt_clock dvt_sound dvt_common dvt_screen dvt_trs80_z80pack dvt_disks)
dvt_compile_options(dvt_trs80)

# The built-in disks, compressed (src/disks/diskimg.h): LDOS and LS-DOS, as
# DMK images, GAMES, an LDOS data disk made of Misosys's games, LSGAMES, the
# BASIC ones of them that LS-DOS's BASIC can run, turned into text it loads
# (tools/trs80basic.py, with basic6-fixes.txt; bd k3o.33), and the
# notice they come with, which has to stay with them
# (lib/misosys/UPSTREAM.md); beside them the ROMs (lib/trs80-roms, the
# Model 4P diagnostic, lib/trs80-diagnosticrom, and the Model 4 ROM set
# built from source by roms/build.sh: Gen 2, XDROM, XROM and the XDROM
# Diagnostic), installed with them and loaded from the card as any other
# (romslots).
set(MISOSYS "${CMAKE_CURRENT_LIST_DIR}/../../lib/misosys")
set(TRS80_ROMS "${CMAKE_CURRENT_LIST_DIR}/../../lib/trs80-roms")
set(TRS80_DISKS "${CMAKE_CURRENT_BINARY_DIR}/disks")
set(TRS80DISK "${CMAKE_CURRENT_LIST_DIR}/../../tools/trs80disk.py")
set(TRS80BASIC "${CMAKE_CURRENT_LIST_DIR}/../../tools/trs80basic.py")
set(DISKIMG_GEN "${CMAKE_CURRENT_LIST_DIR}/../disks/diskimg_gen.py")
file(MAKE_DIRECTORY ${TRS80_DISKS})
# LS-DOS's files are assembled from its source (tools/lsdos.py, bd 9cf.2) onto
# the vendored disk, which has those without one; the result is that disk again,
# byte for byte (test_lsdos). What we change is changed in it after that.
# Its drive table (DCT$, lib/lsdos-src/l631sys/Lowcore.asm) has drives 2
# and 3 off: a RET where 0 and 1 have a JP to the driver. The machine has all
# four (bd k3o.37); LDOS's table has them on. Both systems take dates to 2079
# by Matthew Reed's patches (bd 9cf.3), and today's from the board's clock at
# their start (bd 9cf.4). Each loads its RS-232 driver then, by an AUTO command
# (bd k3o.30).
set(LSDOS_DRIVES --patch 2784:c93d0e4444=c33d0e4444 --patch 278e:c93d0e4448=c33d0e4448)
set(LSDOS_SRC "${CMAKE_CURRENT_LIST_DIR}/../../lib/lsdos-src")
set(LSDOS_PY "${CMAKE_CURRENT_LIST_DIR}/../../tools/lsdos.py")
file(GLOB LSDOS_FILES CONFIGURE_DEPENDS ${LSDOS_SRC}/l631sys/* ${LSDOS_SRC}/l631utl/*)
add_custom_command(
  OUTPUT ${TRS80_DISKS}/lsdos-631.dsk
  COMMAND Python3::Interpreter ${LSDOS_PY} ${LSDOS_SRC} ${MISOSYS}/lsdos-631.dsk ${TRS80_DISKS}/lsdos-631.dsk
  DEPENDS ${LSDOS_PY} ${CMAKE_CURRENT_LIST_DIR}/../../tools/mras.py ${TRS80DISK} ${LSDOS_FILES} ${MISOSYS}/lsdos-631.dsk
  VERBATIM)
# The hard disks' driver, HD/DCT, for both (dos/hd.asm, bd k3o.20.3): started by
# the AUTO command, which goes on with the one after it.
add_custom_command(
  OUTPUT ${TRS80_DISKS}/hd.dct
  COMMAND Python3::Interpreter ${MRAS} HD ${TRS80_DISKS}/hd.dct -I ${HD_DIR}
  DEPENDS ${MRAS} ${HD_DIR}/hd.asm ${HD_DIR}/hddrv.asm
  VERBATIM)
set(HD_ON_DISK --add HD/DCT=${TRS80_DISKS}/hd.dct@01/01/2027)
# XDIR, XCOPY, XBACKUP, XREMOVE (XKILL on LDOS) and WORMS (dos/, bd k3o.39),
# the same programs for both, on a data disk for each: neither system disk has
# room for them.
set(UTILITIES)
foreach(_u xdir xcopy xbackup xremove worms)
  string(TOUPPER ${_u} _name)
  add_custom_command(
    OUTPUT ${TRS80_DISKS}/${_u}.cmd
    COMMAND Python3::Interpreter ${MRAS} ${_name} ${TRS80_DISKS}/${_u}.cmd -I ${HD_DIR}
    DEPENDS ${MRAS} ${HD_DIR}/${_u}.asm ${HD_DIR}/xlib.asm ${HD_DIR}/xvars.asm
      ${HD_DIR}/xfile.asm ${HD_DIR}/xfvars.asm
    VERBATIM)
  list(APPEND UTILITIES ${TRS80_DISKS}/${_u}.cmd)
endforeach()
set(UTIL_BOTH)
foreach(_u xdir xcopy xbackup worms)
  string(TOUPPER ${_u} _name)
  list(APPEND UTIL_BOTH ${TRS80_DISKS}/${_u}.cmd=${_name}/CMD)
endforeach()
set(LSGAMES basic6:${MISOSYS}/ultrek.bas)
foreach(_g BANKO CONCENT DOGSTAR EZPLOT SINWAVE TREASURE)
  list(APPEND LSGAMES basic6:${MISOSYS}/lance.zip/${_g}.BAS)
endforeach()
add_custom_command(
  OUTPUT ${TRS80_DISKS}/trs80_disks.c
  COMMAND Python3::Interpreter ${TRS80DISK} convert ${MISOSYS}/ldos-531.dsk ${TRS80_DISKS}/ldos.dmk
    --fix ${MISOSYS}/dates-ldos.fix --fix ${MISOSYS}/clock-ldos.fix
    ${HD_ON_DISK} --auto "HD/DCT SET *CL RS232T/DVR"
  COMMAND Python3::Interpreter ${TRS80DISK} convert ${TRS80_DISKS}/lsdos-631.dsk ${TRS80_DISKS}/lsdos.dmk
    ${LSDOS_DRIVES} --fix ${MISOSYS}/dates-lsdos.fix --fix ${MISOSYS}/clock-lsdos.fix
    ${HD_ON_DISK} --auto "HD/DCT SET *CL COM/DVR"
  COMMAND Python3::Interpreter ${TRS80DISK} ldos --boot ${MISOSYS}/ldos-531.dsk
    --name GAMES --date 07/27/97 --tracks 80 --sides 2 ${TRS80_DISKS}/games.dmk
    ${MISOSYS}/cornsoft.zip ${MISOSYS}/lance.zip ${MISOSYS}/ultrek.bas
    text:${MISOSYS}/ultratrek.txt=ULTRATRK/TXT text:${MISOSYS}/NOTICE.txt=MISOSYS/TXT
  COMMAND Python3::Interpreter ${TRS80DISK} ldos --boot ${MISOSYS}/ldos-531.dsk
    --name LSGAMES --date 07/27/97 --tracks 40 --sides 2 --fixes ${MISOSYS}/basic6-fixes.txt
    ${TRS80_DISKS}/lsgames.dmk ${LSGAMES}
    ${MISOSYS}/lance.zip/DOGSTAR.DOC
    text:${MISOSYS}/ultratrek.txt=ULTRATRK/TXT text:${MISOSYS}/NOTICE.txt=MISOSYS/TXT
  COMMAND Python3::Interpreter ${TRS80DISK} ldos --boot ${MISOSYS}/ldos-531.dsk
    --name LSUTIL --date 01/01/27 --tracks 40 --sides 2 ${TRS80_DISKS}/lsutil.dmk
    ${UTIL_BOTH} ${TRS80_DISKS}/xremove.cmd=XREMOVE/CMD
  COMMAND Python3::Interpreter ${TRS80DISK} ldos --boot ${MISOSYS}/ldos-531.dsk
    --name LDUTIL --date 01/01/27 --tracks 40 --sides 2 ${TRS80_DISKS}/ldutil.dmk
    ${UTIL_BOTH} ${TRS80_DISKS}/xremove.cmd=XKILL/CMD
  COMMAND Python3::Interpreter ${DISKIMG_GEN} ${TRS80_DISKS}/trs80_disks.c --list trs80_disks
    LSDOS=${TRS80_DISKS}/lsdos.dmk LDOS=${TRS80_DISKS}/ldos.dmk GAMES=${TRS80_DISKS}/games.dmk
    LSGAMES=${TRS80_DISKS}/lsgames.dmk
    LSUTIL=${TRS80_DISKS}/lsutil.dmk LDUTIL=${TRS80_DISKS}/ldutil.dmk
    MISOSYS.TXT=${MISOSYS}/NOTICE.txt
    MODEL4.ROM=${TRS80_ROMS}/model4.rom MODEL3.ROM=${TRS80_ROMS}/model3.rom
    DIAG4P.ROM=${DIAG4P_ROM}
    MODEL4G2.ROM=${TRS80_ROMS_OUT}/MODEL4G2.ROM XDROM.ROM=${TRS80_ROMS_OUT}/XDROM.ROM
    XROM.ROM=${TRS80_ROMS_OUT}/XROM.ROM XDIAG.ROM=${TRS80_ROMS_OUT}/XDROMDIAG.ROM
  DEPENDS ${TRS80DISK} ${TRS80BASIC} ${MISOSYS}/basic6-fixes.txt ${MISOSYS}/dates-ldos.fix ${MISOSYS}/dates-lsdos.fix
    ${MISOSYS}/clock-ldos.fix ${MISOSYS}/clock-lsdos.fix ${TRS80_DISKS}/hd.dct ${UTILITIES} ${DISKIMG_GEN} ${MISOSYS}/ldos-531.dsk ${TRS80_DISKS}/lsdos-631.dsk ${MISOSYS}/NOTICE.txt
    ${MISOSYS}/cornsoft.zip ${MISOSYS}/lance.zip ${MISOSYS}/ultrek.bas ${MISOSYS}/ultratrek.txt
    ${TRS80_ROMS}/model4.rom ${TRS80_ROMS}/model3.rom ${DIAG4P_ROM}
    ${TRS80_ROMS_OUT}/MODEL4G2.ROM ${TRS80_ROMS_OUT}/XDROM.ROM
    ${TRS80_ROMS_OUT}/XROM.ROM ${TRS80_ROMS_OUT}/XDROMDIAG.ROM
  VERBATIM)
add_library(dvt_trs80_disks STATIC ${TRS80_DISKS}/trs80_disks.c)
target_include_directories(dvt_trs80_disks PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_trs80_disks PUBLIC dvt_disks)
dvt_compile_options(dvt_trs80_disks)
