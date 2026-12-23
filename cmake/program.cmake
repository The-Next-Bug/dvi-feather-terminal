# Firmware programs (bd c0e.1): apps/<name>/ each make one or more programs
# over the libraries in src/, built for the board the build is configured
# for. What every program shares is here; what is its own (definitions,
# libraries, link options) stays in its CMakeLists.txt.

# term_build.h (TERM_BUILD_ID and its like), for every program. Runs on
# every build; rewrites the header only when git state changes.
set(DVT_BUILD_INFO_DIR "${CMAKE_BINARY_DIR}/build_info")
add_custom_target(build_info
  COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
          -DOUTPUT=${DVT_BUILD_INFO_DIR}/term_build.h
          -P ${PROJECT_SOURCE_DIR}/cmake/build_info.cmake
  BYPRODUCTS ${DVT_BUILD_INFO_DIR}/term_build.h
  VERBATIM)

# dvt_program(<target> SOURCES <source>... [COLD_CODE] [STDIO_UART]
#             [CARD_NAME <8.3 name>] [REQUIRES <feature>...] [EXTRA]
#             [NO_UPDATE] [TEXT_CELLS])
#
# Makes the executable <target> (outputs <target>.uf2, .elf, .bin, .dis,
# .elf.map next to the build's top, where scripts/build.sh, CI and
# scripts/check_sram_only.py look: pico_add_extra_outputs writes the UF2 to
# ARCHIVE_OUTPUT_DIRECTORY), our warnings on its sources (not the SDK's,
# built into it too), run from SRAM (copy_to_ram), no stdio on USB.
#   COLD_CODE   cold code stays in flash (ld/: the linker script override,
#               bd qur.24), as long as COPY_TO_RAM is on; the program then
#               has to pass scripts/check_sram_only.py (its roots and
#               windows in apps/<name>/sram_check.txt). The platform's
#               libraries are named in ld/, the program's own objects in
#               apps/<name>/ld/program_cold.incl if it has any (bd c0e.1.2).
#   STDIO_UART  stdio on the board's UART (hstx_test); otherwise none (the
#               terminal's UART belongs to serial.c).
#   CARD_NAME   scripts/build.sh also copies <target>.uf2 to this name (and
#               to SDCARD): the file the program's own firmware update looks
#               for on a card (the terminal's FIRMWARE.UF2).
#   REQUIRES    board features the program cannot run without (bd c0e.1.5):
#               PSRAM (PSRAM_BANKS, the board header's). On a board without
#               one the program is not added, only recorded as skipped for
#               scripts/build.sh, and the rest of the board's build goes
#               on: the caller follows dvt_program with
#               if(NOT TARGET <target>) return() endif().
#   EXTRA       not in the default build (bd c0e.1.9: keyview): left out
#               of "all" (EXCLUDE_FROM_ALL), built by scripts/build.sh only
#               when named in PROGRAMS.
#   NO_UPDATE   it has no firmware update (hstx_test): said in its identity,
#               so the panel that installs it can warn.
#   TEXT_CELLS  the screen's rows drawn as cells (dvt_video_cells: 80
#               columns, about 20 KB, bd adn.20) rather than by the raster
#               (dvt_video_raster, 113 KB): for guest programs, whose
#               machines want the SRAM. A program that links dvt_video
#               links one of the two.
# Every image carries its identity (apps/firmware_id.c, bd c0e.2): <target>,
# the build and the board, which set-up's firmware update shows. <target> is also
# how the panel tells a new version from another firmware: do not rename one.
# The program is recorded for scripts/build.sh in <build>/programs.txt
# (dvt_programs_written).
function(dvt_program target)
  cmake_parse_arguments(PARSE_ARGV 1 arg "COLD_CODE;STDIO_UART;EXTRA;NO_UPDATE;TEXT_CELLS" "CARD_NAME" "SOURCES;REQUIRES")
  set(missing "")
  foreach(feature IN LISTS arg_REQUIRES)
    if(feature STREQUAL "PSRAM")
      if(NOT PSRAM_BANKS)
        list(APPEND missing PSRAM)
      endif()
    else()
      message(FATAL_ERROR "dvt_program(${target}): REQUIRES ${feature}: known features: PSRAM")
    endif()
  endforeach()
  if(missing)
    list(JOIN missing "," needs)
    message(STATUS "${target}: not built for ${PICO_BOARD}, which lacks ${needs}")
    set_property(GLOBAL APPEND PROPERTY DVT_PROGRAMS
      "${target} skipped ${CMAKE_CURRENT_SOURCE_DIR} needs=${needs}")
    return()
  endif()
  add_executable(${target} ${arg_SOURCES} ${PROJECT_SOURCE_DIR}/apps/firmware_id.c)
  add_dependencies(${target} build_info)
  target_include_directories(${target} PRIVATE ${DVT_BUILD_INFO_DIR} ${PROJECT_SOURCE_DIR}/src/settings)
  if(arg_NO_UPDATE)
    set(id_flags 0)
  else()
    set(id_flags FIRMWARE_ID_UPDATES)
  endif()
  target_compile_definitions(${target} PRIVATE
    DVT_PROGRAM="${target}" DVT_BOARD="${PICO_BOARD}" DVT_PROGRAM_FLAGS=${id_flags})
  # Kept although a program may not use it.
  target_link_options(${target} PRIVATE -Wl,-u,firmware_id)
  # Its text renderer: unused (dropped by --gc-sections) without video.c.
  if(arg_TEXT_CELLS)
    target_link_libraries(${target} dvt_video_cells)
  else()
    target_link_libraries(${target} dvt_video_raster)
  endif()
  # The PSRAM's region for its statics (DVT_PSRAM_BSS, dvt_macros.h): the
  # SDK's is empty otherwise. 8 MB, the boards' chip; the start-up checks
  # the chip is there (system_need_psram).
  if(PSRAM_BANKS)
    pico_override_psram_size(${target} 0x800000)
  endif()
  if(arg_EXTRA)
    set_target_properties(${target} PROPERTIES EXCLUDE_FROM_ALL TRUE)
  endif()
  set_target_properties(${target} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
  set_source_files_properties(${arg_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
  if(arg_COLD_CODE)
    if(COPY_TO_RAM)
      pico_set_binary_type(${target} copy_to_ram)
      # The program's own cold objects (apps/<name>/ld/program_cold.incl,
      # bd c0e.1.2) first: the linker takes the first -L that has a file,
      # so it shadows ld/'s empty default.
      if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/ld/program_cold.incl)
        pico_add_linker_script_override_path(${target} ${CMAKE_CURRENT_SOURCE_DIR}/ld GLOB_FILES)
      endif()
      pico_add_linker_script_override_path(${target} ${PROJECT_SOURCE_DIR}/ld GLOB_FILES)
      set(kind cold)
    else()
      set(kind flash)
    endif()
  else()
    pico_set_binary_type(${target} copy_to_ram)
    set(kind ram)
  endif()
  if(arg_STDIO_UART)
    pico_enable_stdio_uart(${target} 1)
  else()
    pico_enable_stdio_uart(${target} 0)
  endif()
  pico_enable_stdio_usb(${target} 0)
  pico_add_extra_outputs(${target})
  set(record "${target} ${kind} ${CMAKE_CURRENT_SOURCE_DIR}")
  if(arg_CARD_NAME)
    string(APPEND record " card=${arg_CARD_NAME}")
  endif()
  if(arg_EXTRA)
    string(APPEND record " extra=1")
  endif()
  set_property(GLOBAL APPEND PROPERTY DVT_PROGRAMS "${record}")
endfunction()

# dvt_programs_written(): <build>/programs.txt, one line per program:
# "<target> <kind> <source dir> [key=value...]", kind cold (copy_to_ram
# with cold code in flash), ram (all in SRAM), flash (COPY_TO_RAM off) or
# skipped (REQUIRES not met: needs=<features>, comma separated);
# the source dir (apps/<name>, absolute) is where
# scripts/check_sram_only.py finds the program's sram_check.txt (bd
# c0e.1.3); then card=<name> (CARD_NAME) and extra=1 (EXTRA: built only
# when named). scripts/build.sh reads it (bd c0e.1.4).
function(dvt_programs_written)
  get_property(programs GLOBAL PROPERTY DVT_PROGRAMS)
  list(JOIN programs "\n" text)
  file(WRITE ${CMAKE_BINARY_DIR}/programs.txt "${text}\n")
endfunction()
