# The TRS-80 Model 4 (bd k3o; docs/ideas/trs80.md): trs80.c, the machine
# around z80pack's Z80 core (lib/z80pack, vendored, MIT), and trs80_memory.c,
# its memory. Portable, host-tested (test/test_trs80.c).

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

add_library(dvt_trs80 STATIC trs80.c trs80_memory.c)
target_include_directories(dvt_trs80 PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_trs80 PRIVATE dvt_runner dvt_trs80_z80pack)
dvt_compile_options(dvt_trs80)
