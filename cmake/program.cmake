# Firmware programs (bd c0e.1): apps/<name>/ each make one or more programs
# over the libraries in src/, built for the board the build is configured
# for. What every program shares is here; what is its own (definitions,
# libraries, link options) stays in its CMakeLists.txt.

# dvt_program(<target> SOURCES <source>... [COLD_CODE] [STDIO_UART]
#             [CARD_NAME <8.3 name>])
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
# The program is recorded for scripts/build.sh in <build>/programs.txt
# (dvt_programs_written).
function(dvt_program target)
  cmake_parse_arguments(PARSE_ARGV 1 arg "COLD_CODE;STDIO_UART" "CARD_NAME" "SOURCES")
  add_executable(${target} ${arg_SOURCES})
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
  set_property(GLOBAL APPEND PROPERTY DVT_PROGRAMS "${record}")
endfunction()

# dvt_programs_written(): <build>/programs.txt, one line per program:
# "<target> <kind> <source dir> [key=value...]", kind cold (copy_to_ram
# with cold code in flash), ram (all in SRAM) or flash (COPY_TO_RAM off);
# the source dir (apps/<name>, absolute) is where
# scripts/check_sram_only.py finds the program's sram_check.txt (bd
# c0e.1.3); then card=<name> (CARD_NAME). scripts/build.sh reads it (bd
# c0e.1.4).
function(dvt_programs_written)
  get_property(programs GLOBAL PROPERTY DVT_PROGRAMS)
  list(JOIN programs "\n" text)
  file(WRITE ${CMAKE_BINARY_DIR}/programs.txt "${text}\n")
endfunction()
