# The CP/M disk images built into the firmware (diskimg.h), compressed by
# diskimg_gen.py from z80pack's images, for dvt_disks (CMakeLists.txt here:
# GENERATED is the output directory). Sets DISKIMG_SOURCES and the target
# diskimg_data. Also included by src/disks/images, which makes them alone
# (scripts/disks.sh; CI's disks job) for builds given them in DISKIMG_DIR.

find_package(Python3 REQUIRED COMPONENTS Interpreter)

# MP/M II's MPM.SYS with our XIOS (drives A-H, hard disks: bd l1j), made by
# M80, LINK and GENSYS on the Z80 machine (src/machine/cpm/mpm/build.sh)
# for the banks the machine has: 7 user segments of 48 KB on the PSRAM
# boards (MP/M II's most), MACHINE_BANKS (and bank 0 below the system) on
# the others. The host tests also make the PSRAM boards' (mpm7), which
# test_machine boots on 15 banks.
if(PSRAM_BANKS)
  set(MPM_BANKS 7)
elseif(DEFINED MACHINE_BANKS)
  set(MPM_BANKS ${MACHINE_BANKS})
else()
  set(MPM_BANKS 2) # simmem.h's default, the host tests'
endif()
if(MPM_BANKS GREATER 7)
  set(MPM_BANKS 7)
elseif(MPM_BANKS LESS 1)
  message(FATAL_ERROR "MP/M II needs a bank besides bank 0 (MACHINE_BANKS is ${MACHINE_BANKS})")
endif()
# DISKIMG_BANKS: the MP/M layouts to make compressed image data for
# (diskimg_data_mpm<banks>.c each): this build's, unless src/disks/images
# asks for more.
if(NOT DEFINED DISKIMG_BANKS)
  set(DISKIMG_BANKS ${MPM_BANKS})
endif()

# DISKIMG_DIR: images made once elsewhere (scripts/disks.sh's output, the
# CI disks job's artifact): its diskimg_data_mpm<banks>.c is compiled and
# nothing here is made (the host tests take mpm7/ and tunes/ from it too:
# test/CMakeLists.txt). Empty: made in this build.
set(DISKIMG_DIR "" CACHE PATH "Prebuilt disk images (scripts/disks.sh's output); empty: built here")
if(DISKIMG_DIR)
  set(DISKIMG_SOURCES "${DISKIMG_DIR}/diskimg_data_mpm${MPM_BANKS}.c")
  if(NOT EXISTS "${DISKIMG_SOURCES}")
    message(FATAL_ERROR "DISKIMG_DIR has no ${DISKIMG_SOURCES}: make it with "
      "DISKIMG_BANKS=${MPM_BANKS} scripts/disks.sh, or leave DISKIMG_DIR empty")
  endif()
  message(STATUS "CP/M disk images from ${DISKIMG_DIR} (MP/M for ${MPM_BANKS} banks)")
  add_custom_target(diskimg_data)
  return()
endif()

set(Z80PACK_DIR "${CMAKE_CURRENT_LIST_DIR}/../../lib/z80pack")
set(DISKIMG_GEN "${CMAKE_CURRENT_LIST_DIR}/diskimg_gen.py")
# NAME=file: written to the SD card as /DISKS80/NAME.DSK. @FD and @HD8 are
# blank 8" and 8 MB disks, which DISKIMG_SYSTEM and DISKIMG_FILES (below)
# fill: the OS disks are made from what this build makes from source and
# from files vendored one by one (bd y6u.13), not from picosim's images,
# which the build only boots to run DRI's tools (and dri3.py --compare
# reads by hand).
set(DISKIMG_IMAGES
  "CPM22=@FD"
  "Z80TESTS=${Z80PACK_DIR}/cpmsim/disks/library/z80tests.dsk"
  "EMPTY=@FD"
  "CPM31=@FD"
  "CPM32=@HD8"
  "CPM3GEN=${GENERATED}/cpm3/cpm3gen.dsk"
  "F83=@HD8"
  "WS4=@HD8")
# MPM1 and MPM2 follow, per layout (below).
# CPM31 (boot disk) and CPM32 are the banked CP/M 3 picosim ships, made
# from source: mount them on A: and B: and boot (bd f8w). CPM3GEN is the
# system generation work disk with our BIOS sources and what they made.
# CPM32 is an 8 MB disk: room for our tools, and for temporary files (our
# BIOS makes B: the temporary drive).
# MPM1 (boot disk) and MPM2 are picosim's MP/M II with our XIOS (bd l1j):
# mount them on A: and B: and boot. MPM1 boots MP/M itself (MPMLDR on its
# system tracks); MPM2, the system generation disk, is on an 8 MB disk, as
# CPM32: room for our tools. Their MPM.SYS is made for this build's banks
# (below).
# F83 is Laxen and Perry's F83 Forth for CP/M-80 (lib/f83, bd xdu): its
# 553 KB of files on a blank 8 MB disk. Its F83.COM is patched by our
# VIEWDRV.BLK so that VIEW reads the source from F83's own drive
# (src/machine/cpm/f83/build.sh, run with cpmrun: below).
set(F83_DIR "${CMAKE_CURRENT_LIST_DIR}/../../lib/f83")
set(F83_FILES -READ.ME README.80 F83-FIXS.TXT KERNEL80.BLK META80.BLK CPU8080.BLK
  EXTEND80.BLK UTILITY.BLK HUFFMAN.BLK CLOCK.BLK EXPAND80.BLK BASIC.BLK)
# WS4 is WordStar 4.00 for CP/M-80 as installed for the VT100, the
# wordstar-4 project's rebuild from source with its bug fixes and a PS
# printer (lib/wordstar, PATCHED.TXT, FIXES.TXT; bd 6on, x6d; WSADM.COM is
# WS80.COM with an ADM-3A user area) on a blank 8 MB disk, its WS.OVR patched to keep
# the temporary files on H: (the WS4 set's RAM disk or WSTEMP) and its
# WS*.COM to find their overlays on C: (src/machine/cpm/ws4/ws4_patch.py).
# Left out for flash room (~80 KB compressed): PATCH.LST, READ.ME,
# WINSTALL.COM (WSCHANGE installs as well), SAMPLE1.BAK and PATCHED.TXT
# (the rebuild's README).
set(WS4_DIR "${CMAKE_CURRENT_LIST_DIR}/../../lib/wordstar")
set(WS4_PATCHED WS.OVR WS.COM WS80.COM WSADM.COM)
set(WS4_FILES ANAGRAM.COM CHAPTER1.DOC CHAPTER2.DOC CHAPTER3.DOC DIARY.DOC DICTSORT.COM
  ERRWORDS.TXT FIND.COM HOMONYMS.TXT HYEXCEPT.TXT HYPHEN.COM LOOKUP.COM MAINDICT.CMP
  MARKFIX.COM MOVEPRN.COM PRINT.TST REVIEW.COM RULER.DOC SAMPLE1.DOC SAMPLE2.DOC
  SAMPLE3.DOC SPELL.COM TABLE.DOC TEXT.DOC TW.COM WC.COM WORDFREQ.COM WSCHANGE.COM
  WSCHANGE.OVR WSCHHELP.OVR WSHELP.OVR WSINDEX.XCL WSMSGS.OVR WSPRINT.OVR WSSHORT.OVR
  WSPS.PRO FIXES.TXT)
set(WS4_OUT "${GENERATED}/ws4")
set(WS4_PATCH "${CMAKE_CURRENT_LIST_DIR}/../machine/cpm/ws4/ws4_patch.py")
set(_ws4_patched_out)
set(_ws4_patched_in)
foreach(_file IN LISTS WS4_PATCHED)
  string(TOLOWER ${_file} _host)
  list(APPEND _ws4_patched_out ${WS4_OUT}/${_host})
  list(APPEND _ws4_patched_in ${WS4_DIR}/${_file})
endforeach()
add_custom_command(
  OUTPUT ${_ws4_patched_out}
  COMMAND Python3::Interpreter ${WS4_PATCH} ${_ws4_patched_in} ${WS4_OUT}
  DEPENDS ${WS4_PATCH} ${_ws4_patched_in}
  COMMENT "Patching WordStar 4 (temporary files on H:, overlays from C:, help level 2)"
  VERBATIM)

# CPM22 gets our CP/M 2.2 system (src/machine/cpm): 62K, eight drives of
# any of the image formats. The boot loader and BIOS are assembled by
# src/machine/cpm/build.sh with z80pack's z80asm, built with the host C
# compiler.
set(CPM_DIR "${CMAKE_CURRENT_LIST_DIR}/../machine/cpm")
set(CPM_OUT "${GENERATED}/cpm")
find_program(HOST_CC NAMES cc gcc clang REQUIRED)
file(GLOB _z80asm_sources "${Z80PACK_DIR}/z80asm/*.[ch]")
# Also CLS, z80pack's tools (lib/z80pack/cpmtools; bd y6u.13) and CP/M
# 3's boot loader (picosim's srccpm3/boot.asm).
set(Z80PACK_TOOLS BYE CPU RESET SW8080 SWZ80 MEMMAP SURVEY)
set(CPM_PROGRAMS worms xls xpip xera termtest altscr mem hwinfo aytest ayplay aytrack cls)
set(_cpm_outputs ${CPM_OUT}/z80asm ${CPM_OUT}/boot.bin ${CPM_OUT}/bios.bin ${CPM_OUT}/boot3.bin
  ${CPM_OUT}/survey.mac)
foreach(_program IN LISTS CPM_PROGRAMS Z80PACK_TOOLS)
  string(TOLOWER ${_program} _program)
  list(APPEND _cpm_outputs ${CPM_OUT}/${_program}.com)
endforeach()
file(GLOB _cpmtools_sources "${Z80PACK_DIR}/cpmtools/*")
add_custom_command(
  OUTPUT ${_cpm_outputs}
  COMMAND ${CMAKE_COMMAND} -E env CC=${HOST_CC} ${CPM_DIR}/build.sh ${CPM_OUT}
  DEPENDS ${CPM_DIR}/build.sh ${CPM_DIR}/boot.asm ${CPM_DIR}/bios.asm ${CPM_DIR}/worms.asm
    ${CPM_DIR}/xls.asm ${CPM_DIR}/xpip.asm ${CPM_DIR}/xera.asm ${CPM_DIR}/xfer.inc
    ${CPM_DIR}/console.inc ${CPM_DIR}/ay.inc
    ${CPM_DIR}/termtest.asm ${CPM_DIR}/altscr.asm ${CPM_DIR}/mem.asm ${CPM_DIR}/hwinfo.asm
    ${CPM_DIR}/aytest.asm ${CPM_DIR}/ayplay.asm ${CPM_DIR}/aytrack.asm ${CPM_DIR}/cls.asm
    ${_cpmtools_sources} ${Z80PACK_DIR}/picosim/srccpm3/boot.asm
    ${_z80asm_sources}
  COMMENT "Assembling the CP/M 2.2 boot loader and BIOS, and our CP/M programs"
  VERBATIM)
# The PL/M-80 toolchain for DRI's PL/M programs (bd y6u.6): c-ports'
# plm80c, asm80, link, locate, objhex and lib (lib/c-ports, a submodule),
# built with the host C compiler, and plm80.lib from its reconstructed
# source (lib/intel80tools). The CP/M 3 step gets it as PLM80 (its PL/M
# recipes: bd y6u.8).
set(PLM80_DIR "${CPM_DIR}/plm80")
set(PLM80_OUT "${GENERATED}/plm80")
set(_cports "${CMAKE_CURRENT_LIST_DIR}/../../lib/c-ports")
file(GLOB _cports_sources
  "${_cports}/plm80c/*.[ch]" "${_cports}/asm80/*.[ch]" "${_cports}/link/*.[ch]"
  "${_cports}/locate/*.[ch]" "${_cports}/objhex/*.[ch]" "${_cports}/lib/*.[ch]"
  "${_cports}/shared/*.[ch]" "${_cports}/utility/*.[ch]" "${_cports}/Linux/*/Makefile")
set(PLM80_TOOLS ${PLM80_OUT}/plm80c ${PLM80_OUT}/asm80 ${PLM80_OUT}/link ${PLM80_OUT}/locate
  ${PLM80_OUT}/objhex ${PLM80_OUT}/lib ${PLM80_OUT}/plm80.lib)
add_custom_command(
  OUTPUT ${PLM80_TOOLS}
  COMMAND ${CMAKE_COMMAND} -E env CC=${HOST_CC} PYTHON=${Python3_EXECUTABLE} ${PLM80_DIR}/build.sh ${PLM80_OUT}
  DEPENDS ${PLM80_DIR}/build.sh ${CPM_DIR}/common.sh ${_cports_sources}
    ${CMAKE_CURRENT_LIST_DIR}/../../lib/intel80tools/plm80.lib_all.src
  COMMENT "Building the PL/M-80 toolchain (c-ports) and plm80.lib"
  VERBATIM)
# CP/M 3's CPM3.SYS with our banked BIOS (drives A-H, hard disks: bd
# f8w.4), made by DRI's RMAC, LINK and GENCPM running on the Z80 machine on
# the build host (src/machine/cpm/cpm3/build.sh, bd f8w.3), from BDOS
# modules built from DRI's sources (dri3.py).
set(CPM3_DIR "${CPM_DIR}/cpm3")
set(CPM3_OUT "${GENERATED}/cpm3")
file(GLOB _machine_sources "${Z80PACK_DIR}/z80core/*.[ch]" "${Z80PACK_DIR}/iodevices/sd-fdc.[ch]"
  "${CMAKE_CURRENT_LIST_DIR}/../machine/z80pack/*.h" "${CMAKE_CURRENT_LIST_DIR}/../clock/datetime.[ch]")
# DRI's own parts come from John Elliott's build tree, lib/dri-cpm/cpm3,
# made by cpm3/dri3.py (bd y6u.11): the BDOS modules and CPMLDR.REL (for
# the CPM3GEN work disk), and the programs on CPM31 and CPM32 (system
# files there, as picosim's; DRI3_*_DATA: not), the PL/M ones built with
# the PL/M-80 toolchain (bd y6u.8).
file(GLOB _dri_cpm3_sources "${CMAKE_CURRENT_LIST_DIR}/../../lib/dri-cpm/cpm3/*")
set(DRI3_CPM31 CCP.COM DATE.COM DEVICE.COM DIR.COM DUMP.COM ED.COM ERASE.COM GENCOM.COM
  GET.COM HELP.COM HEXCOM.COM PIP.COM PUT.COM RENAME.COM SAVE.COM SET.COM SETDEF.COM
  SHOW.COM SID.COM SUBMIT.COM TYPE.COM)
set(DRI3_CPM31_DATA HELP.HLP)
set(DRI3_CPM32 COPYSYS.COM GENCPM.COM PATCH.COM)
set(DRI3_CPM32_DATA)
# disk_file(DISK NAME PATH): PATH onto image DISK as NAME (8.3; NAME[SYS]
# with the system attribute), in DISKIMG_FILES; DISKIMG_INPUTS: the paths.
set(DISKIMG_FILES)
set(DISKIMG_INPUTS)
macro(disk_file _disk _name _path)
  list(APPEND DISKIMG_FILES --file ${_disk} ${_name} ${_path})
  list(APPEND DISKIMG_INPUTS ${_path})
endmacro()
set(_dri3_outputs)
foreach(_disk CPM31 CPM32)
  foreach(_list ${_disk} ${_disk}_DATA)
    foreach(_file IN LISTS DRI3_${_list})
      string(TOLOWER ${_file} _host)
      set(_attr "[SYS]")
      if(_list MATCHES "_DATA$")
        set(_attr "")
      endif()
      list(APPEND _dri3_outputs ${CPM3_OUT}/${_host})
      disk_file(${_disk} ${_file}${_attr} ${CPM3_OUT}/${_host})
    endforeach()
  endforeach()
endforeach()
file(GLOB _picosim_cpm3_files "${Z80PACK_DIR}/picosim/files/cpm3/*")
add_custom_command(
  OUTPUT ${CPM3_OUT}/cpm3.sys ${CPM3_OUT}/cpmldr.com ${CPM3_OUT}/vt100dyn.com ${CPM3_OUT}/profile.sub
    ${CPM3_OUT}/readme.txt
    ${CPM3_OUT}/cpm3gen.dsk ${CPM3_OUT}/cpmrun ${CPM3_OUT}/resbdos3.spr ${CPM3_OUT}/bnkbdos3.spr
    ${CPM3_OUT}/cpmldr.rel ${_dri3_outputs}
  COMMAND ${CMAKE_COMMAND} -E env CC=${HOST_CC} PYTHON=${Python3_EXECUTABLE} PLM80=${PLM80_OUT}
    ${CPM3_DIR}/build.sh ${CPM3_OUT}
  DEPENDS ${PLM80_TOOLS} ${CPM3_DIR}/build.sh ${CPM_DIR}/common.sh ${CPM3_DIR}/cpmrun.c ${CPM3_DIR}/sysgen.run ${CPM3_DIR}/bnkbios3.asm
    ${CPM3_DIR}/gencpm.dat ${CPM3_DIR}/profile.sub ${CPM3_DIR}/readme.txt ${CPM3_DIR}/dri3.py
    ${_dri_cpm3_sources} ${DISKIMG_GEN} ${CMAKE_CURRENT_LIST_DIR}/../machine/machine.c
    ${CMAKE_CURRENT_LIST_DIR}/../machine/machine.h ${_machine_sources}
    ${CMAKE_CURRENT_LIST_DIR}/../runner/runner.c ${CMAKE_CURRENT_LIST_DIR}/../runner/runner.h
    ${Z80PACK_DIR}/picosim/disks/cpm3-1.dsk ${_picosim_cpm3_files}
    ${Z80PACK_DIR}/picosim/srccpm3/ldrbios.asm
  COMMENT "Making CP/M 3's CPM3.SYS and CPMLDR.COM (RMAC, LINK, GENCPM on the Z80 machine)"
  VERBATIM)

# CP/M 2.2's CCP and BDOS from DRI's sources (lib/dri-cpm/cpm22, bd y6u.2),
# assembled for CPM22_MSIZE K by DRI's MAC under CP/M 2.2 on the Z80 machine
# (src/machine/cpm/cpm22/build.sh, with the CP/M 3 step's cpmrun). The
# boot loader and BIOS (boot.asm, bios.asm: MSIZE) must agree with it.
set(CPM22_MSIZE 62)
set(DRI_CPM_DIR "${CMAKE_CURRENT_LIST_DIR}/../../lib/dri-cpm")
set(CPM22_OUT "${GENERATED}/cpm22")
# Its utilities too (cpm22/dri22.py, bd y6u.7): the PL/M ones with the
# PL/M-80 toolchain, the assembler ones by MAC (SYSGEN too: bd y6u.14);
# on CPM22.
set(DRI22_CPM22 ASM.COM DDT.COM DUMP.COM ED.COM LOAD.COM PIP.COM STAT.COM SUBMIT.COM SYSGEN.COM
  XSUB.COM)
set(_dri22_outputs)
foreach(_file IN LISTS DRI22_CPM22)
  string(TOLOWER ${_file} _host)
  list(APPEND _dri22_outputs ${CPM22_OUT}/${_host})
  disk_file(CPM22 ${_file} ${CPM22_OUT}/${_host})
endforeach()
file(GLOB _dri_cpm22_sources "${DRI_CPM_DIR}/cpm22/*")
add_custom_command(
  OUTPUT ${CPM22_OUT}/ccpbdos.bin ${_dri22_outputs}
  COMMAND ${CMAKE_COMMAND} -E env CPMRUN=${CPM3_OUT}/cpmrun PYTHON=${Python3_EXECUTABLE}
    PLM80=${PLM80_OUT} ${CPM_DIR}/cpm22/build.sh ${CPM22_OUT} ${CPM22_MSIZE}
  DEPENDS ${CPM_DIR}/cpm22/build.sh ${CPM_DIR}/common.sh ${CPM_DIR}/cpm22/mac.run ${CPM_DIR}/cpm22/dri22.py
    ${CPM3_DIR}/dri3.py ${CPM_DIR}/hex2bin.py ${_dri_cpm22_sources} ${PLM80_TOOLS}
    ${CPM3_OUT}/cpmrun ${DISKIMG_GEN} ${Z80PACK_DIR}/picosim/disks/cpm22.dsk
  COMMENT "Assembling CP/M 2.2's CCP and BDOS and building its utilities from DRI's sources"
  VERBATIM)

# F83.COM with VIEWDRV.BLK loaded, saved by F83 under CP/M 2.2 with the
# CP/M 3 step's cpmrun.
set(F83_SRC "${CPM_DIR}/f83")
set(F83_OUT "${GENERATED}/f83")
add_custom_command(
  OUTPUT ${F83_OUT}/f83.com ${F83_OUT}/viewdrv.blk ${F83_OUT}/ay.blk
  COMMAND ${CMAKE_COMMAND} -E make_directory ${F83_OUT}
  COMMAND ${CMAKE_COMMAND} -E env CPMRUN=${CPM3_OUT}/cpmrun PYTHON=${Python3_EXECUTABLE}
    ${F83_SRC}/build.sh ${F83_OUT}
  DEPENDS ${F83_SRC}/build.sh ${CPM_DIR}/common.sh ${F83_SRC}/f83.run ${F83_SRC}/viewdrv.fth ${F83_SRC}/ay.fth
    ${F83_DIR}/F83.COM
    ${CPM3_OUT}/cpmrun ${DISKIMG_GEN} ${Z80PACK_DIR}/picosim/disks/cpm22.dsk
  COMMENT "Patching F83.COM's VIEW (F83 on the Z80 machine)"
  VERBATIM)

set(MPM_DIR "${CPM_DIR}/mpm")
set(MPM_DEPENDS ${MPM_DIR}/build.sh ${CPM_DIR}/common.sh ${MPM_DIR}/bnkxios.mac ${CPM3_OUT}/cpmrun ${CPM_OUT}/z80asm
  ${DISKIMG_GEN} ${Z80PACK_DIR}/picosim/disks/mpm-1.dsk ${Z80PACK_DIR}/picosim/disks/mpm-2.dsk
  ${Z80PACK_DIR}/picosim/srcmpm/boot.asm ${Z80PACK_DIR}/picosim/srcmpm/mpmldr.bin)
set(MPM_LAYOUTS ${DISKIMG_BANKS}) # banks; made in mpm<banks>/
if(NOT DVT_FIRMWARE)
  list(APPEND MPM_LAYOUTS 7)
endif()
list(REMOVE_DUPLICATES MPM_LAYOUTS)
set(MPM_OUTPUTS)
foreach(_banks IN LISTS MPM_LAYOUTS)
  set(_dir mpm${_banks})
  add_custom_command(
    OUTPUT ${GENERATED}/${_dir}/mpm.sys ${GENERATED}/${_dir}/mpm1.dsk ${GENERATED}/${_dir}/mpm2.dsk
    COMMAND ${CMAKE_COMMAND} -E env CPMRUN=${CPM3_OUT}/cpmrun Z80ASM=${CPM_OUT}/z80asm
      PYTHON=${Python3_EXECUTABLE} ${MPM_DIR}/build.sh ${GENERATED}/${_dir} ${_banks}
    DEPENDS ${MPM_DEPENDS}
    COMMENT "Making MP/M II's MPM.SYS for ${_banks} banks (M80, LINK, GENSYS on the Z80 machine)"
    VERBATIM)
  list(APPEND MPM_OUTPUTS ${GENERATED}/${_dir}/mpm1.dsk)
  add_custom_command(
    OUTPUT ${GENERATED}/${_dir}/mpm2hd8.dsk
    COMMAND Python3::Interpreter ${DISKIMG_GEN} --convert ${GENERATED}/${_dir}/mpm2.dsk HD8
      ${GENERATED}/${_dir}/mpm2hd8.dsk
    DEPENDS ${DISKIMG_GEN} ${GENERATED}/${_dir}/mpm2.dsk
    COMMENT "Copying MP/M's second disk onto an 8 MB disk (MPM2, ${_banks} banks)"
    VERBATIM)
endforeach()

# AYPLAY's example tunes (bd 1ls.18.10): our arrangements of public-domain
# melodies, rendered into PSG files.
set(TUNES_OUT "${GENERATED}/tunes")
set(TUNES ${TUNES_OUT}/korobein.psg ${TUNES_OUT}/jacques.psg ${TUNES_OUT}/ode.psg)
add_custom_command(
  OUTPUT ${TUNES}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${TUNES_OUT}
  COMMAND Python3::Interpreter ${CPM_DIR}/tunes/psg_gen.py ${TUNES_OUT}
  DEPENDS ${CPM_DIR}/tunes/psg_gen.py
  COMMENT "Rendering AYPLAY's tunes"
  VERBATIM)

# The system tracks: CP/M 2.2's (boot loader, CCP and BDOS, BIOS) on
# CPM22, CP/M 3's (picosim's boot loader, CPMLDR.COM) on CPM31.
set(DISKIMG_SYSTEM --system CPM22 ${CPM_OUT}/boot.bin --system CPM22 ${CPM22_OUT}/ccpbdos.bin
  --system CPM22 ${CPM_OUT}/bios.bin
  --system CPM31 ${CPM_OUT}/boot3.bin --system CPM31 ${CPM3_OUT}/cpmldr.com)
list(APPEND DISKIMG_INPUTS ${CPM_OUT}/boot.bin ${CPM22_OUT}/ccpbdos.bin ${CPM_OUT}/bios.bin
  ${CPM_OUT}/boot3.bin ${CPM3_OUT}/cpmldr.com)

# What else is on the OS disks besides the DRI programs built from source
# (above), each from one place (bd y6u.13):
# - DRI's tools that DRI shipped only as binaries, from lib/dri-cpm (MAC,
#   RMAC, LINK, LIB);
# - z80pack's tools, built from lib/z80pack/cpmtools (BYE, RESET, CPU,
#   SW8080, SWZ80, MEMMAP, SURVEY), and CLS (ours: cls.asm);
# - files no source is published for, vendored one by one from picosim's
#   disks into lib/z80pack/picosim/files (UPSTREAM.md there): XREF,
#   INITDIR, HIST.UTL, TRACE.UTL, VT100DYN (patched: cpm3/build.sh), CP/M
#   3's SID 3.0 on CPM22, VIEW, MLOAD, SDIR, WordMaster (WM);
# - our programs (src/machine/cpm).
# picosim's disks also had CPM22's AUTO.SUB (a MOVCPM patch script) and
# PROFILE.SUB ("stat" at boot), XDIR (drives A and B only), and its own 64K
# system's files (BIOS, BOOT, CPM64.SYS, MOVCPM, SYSGEN64.SUB): left out
# (user, 2026-12-06; our system is made by the build, src/machine/cpm).
set(DRI22_DIR "${DRI_CPM_DIR}/cpm22")
set(DRI3_DIR "${DRI_CPM_DIR}/cpm3")
set(PICOSIM_FILES "${Z80PACK_DIR}/picosim/files")
disk_file(CPM22 MAC.COM ${DRI22_DIR}/MAC.COM)
disk_file(CPM22 LINK.COM ${DRI22_DIR}/LINK.COM)
disk_file(CPM22 RMAC.COM ${DRI3_DIR}/RMAC.CPM)
foreach(_file VIEW.COM MLOAD.COM SDIR.COM SID.COM WM.COM WM.HLP)
  disk_file(CPM22 ${_file} ${PICOSIM_FILES}/cpm22/${_file})
endforeach()
foreach(_tool CLS ${Z80PACK_TOOLS})
  string(TOLOWER ${_tool} _host)
  disk_file(CPM22 ${_tool}.COM ${CPM_OUT}/${_host}.com)
endforeach()
disk_file(CPM22 SURVEY.MAC ${CPM_OUT}/survey.mac)

disk_file(CPM31 CPM3.SYS ${CPM3_OUT}/cpm3.sys)
disk_file(CPM31 VT100DYN.COM[SYS] ${CPM3_OUT}/vt100dyn.com)
disk_file(CPM31 PROFILE.SUB ${CPM3_OUT}/profile.sub)
disk_file(CPM31 README.TXT ${CPM3_OUT}/readme.txt)
disk_file(CPM31 HIST.UTL ${PICOSIM_FILES}/cpm3/HIST.UTL)
disk_file(CPM31 TRACE.UTL ${PICOSIM_FILES}/cpm3/TRACE.UTL)

foreach(_tool BYE CLS CPU RESET SW8080 SWZ80)
  string(TOLOWER ${_tool} _host)
  disk_file(CPM32 ${_tool}.COM[SYS] ${CPM_OUT}/${_host}.com)
endforeach()
disk_file(CPM32 MAC.COM[SYS] ${DRI3_DIR}/MAC.CPM)
disk_file(CPM32 RMAC.COM[SYS] ${DRI3_DIR}/RMAC.CPM)
disk_file(CPM32 LINK.COM[SYS] ${DRI3_DIR}/LINK.CPM)
disk_file(CPM32 LIB.COM[SYS] ${DRI22_DIR}/LIB.COM)
foreach(_file INITDIR.COM XREF.COM WM.COM)
  disk_file(CPM32 ${_file}[SYS] ${PICOSIM_FILES}/cpm3/${_file})
endforeach()
disk_file(CPM32 WM.HLP ${PICOSIM_FILES}/cpm22/WM.HLP)

# Our programs: on CPM22, and on CPM32 too (CPM31 is nearly full; B: is
# on CP/M 3's search path); HWINFO and AYTEST on CPM31 as well. MEM shows
# the memory and the banks, HWINFO the board and its hardware. TERMTEST
# (the terminal's personalities) and ALTSCR (the alternate screen) go
# with the test programs.
set(OUR_TOOLS WORMS.COM XLS.COM XPIP.COM XERA.COM MEM.COM HWINFO.COM AYTEST.COM AYPLAY.COM
  AYTRACK.COM)
set(OUR_TUNES KOROBEIN.PSG JACQUES.PSG ODE.PSG)
foreach(_disk CPM22 CPM32)
  foreach(_tool IN LISTS OUR_TOOLS)
    string(TOLOWER ${_tool} _host)
    disk_file(${_disk} ${_tool} ${CPM_OUT}/${_host})
  endforeach()
  foreach(_tune IN LISTS OUR_TUNES)
    string(TOLOWER ${_tune} _host)
    disk_file(${_disk} ${_tune} ${TUNES_OUT}/${_host})
  endforeach()
endforeach()
disk_file(CPM31 HWINFO.COM ${CPM_OUT}/hwinfo.com)
disk_file(CPM31 AYTEST.COM ${CPM_OUT}/aytest.com)
disk_file(Z80TESTS TERMTEST.COM ${CPM_OUT}/termtest.com)
disk_file(Z80TESTS ALTSCR.COM ${CPM_OUT}/altscr.com)
# Our tools on MP/M's MPM2 too (MPM1 is nearly full): run them from B: or
# with B: in front (MP/M looks on the current drive, then on A: for
# system files).
foreach(_tool IN LISTS OUR_TOOLS)
  string(TOLOWER ${_tool} _host)
  list(APPEND DISKIMG_FILES --file MPM2 ${_tool} ${CPM_OUT}/${_host})
endforeach()
foreach(_tune IN LISTS OUR_TUNES)
  string(TOLOWER ${_tune} _host)
  list(APPEND DISKIMG_FILES --file MPM2 ${_tune} ${TUNES_OUT}/${_host})
endforeach()
set(_f83_paths ${F83_OUT}/f83.com ${F83_OUT}/viewdrv.blk ${F83_OUT}/ay.blk)
list(APPEND DISKIMG_FILES --file F83 F83.COM ${F83_OUT}/f83.com --file F83 VIEWDRV.BLK ${F83_OUT}/viewdrv.blk
  --file F83 AY.BLK ${F83_OUT}/ay.blk)
foreach(_file IN LISTS F83_FILES)
  list(APPEND DISKIMG_FILES --file F83 ${_file} ${F83_DIR}/${_file})
  list(APPEND _f83_paths ${F83_DIR}/${_file})
endforeach()

set(_ws4_paths ${_ws4_patched_out})
foreach(_file IN LISTS WS4_PATCHED)
  string(TOLOWER ${_file} _host)
  list(APPEND DISKIMG_FILES --file WS4 ${_file} ${WS4_OUT}/${_host})
endforeach()
foreach(_file IN LISTS WS4_FILES)
  list(APPEND DISKIMG_FILES --file WS4 ${_file} ${WS4_DIR}/${_file})
  list(APPEND _ws4_paths ${WS4_DIR}/${_file})
endforeach()

set(_diskimg_files)
foreach(_image IN LISTS DISKIMG_IMAGES)
  string(REGEX REPLACE "^[^=]*=" "" _file "${_image}")
  if(NOT _file MATCHES "^@")
    list(APPEND _diskimg_files "${_file}")
  endif()
endforeach()

set(DISKIMG_OUTPUTS)
foreach(_banks IN LISTS DISKIMG_BANKS)
  set(_out ${GENERATED}/diskimg_data_mpm${_banks}.c)
  list(APPEND DISKIMG_OUTPUTS ${_out})
  add_custom_command(
    OUTPUT ${_out}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${GENERATED}
    COMMAND Python3::Interpreter ${DISKIMG_GEN} ${_out} ${DISKIMG_SYSTEM} ${DISKIMG_FILES}
      ${DISKIMG_IMAGES} MPM1=${GENERATED}/mpm${_banks}/mpm1.dsk MPM2=${GENERATED}/mpm${_banks}/mpm2hd8.dsk
    DEPENDS ${DISKIMG_GEN} ${_diskimg_files} ${DISKIMG_INPUTS} ${_f83_paths} ${_ws4_paths} ${TUNES}
      ${_cpm_outputs} ${GENERATED}/mpm${_banks}/mpm1.dsk ${GENERATED}/mpm${_banks}/mpm2hd8.dsk
    COMMENT "Compressing the built-in CP/M disk images (MP/M for ${_banks} banks)"
    VERBATIM)
endforeach()
if(NOT MPM_BANKS IN_LIST DISKIMG_BANKS)
  message(FATAL_ERROR "DISKIMG_BANKS (${DISKIMG_BANKS}) leaves out this build's ${MPM_BANKS}")
endif()
set(DISKIMG_SOURCES "${GENERATED}/diskimg_data_mpm${MPM_BANKS}.c")

# One target runs the generators; everything that compiles DISKIMG_SOURCES
# depends on it (add_dependencies), so parallel builds do not race them.
add_custom_target(diskimg_data DEPENDS ${DISKIMG_OUTPUTS} ${MPM_OUTPUTS})
