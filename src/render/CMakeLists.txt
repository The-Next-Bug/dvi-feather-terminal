# Screen lines to pixels: raster.c (cells to stored rows, rows to RGB565
# scanlines) with the generated font tables, the text rows' geometry
# (textrows.c), the rows as cells for gfx_cells (textcells.c, guest
# programs' renderer), and the startup logo (splash.c and its generated data).
set(GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated")
include(fonts.cmake)
include(logo.cmake)

add_library(dvt_render STATIC
  raster.c
  splash.c
  textcells.c
  textcells_memory.c
  textrows.c
  ${FONT_SOURCES}
  ${LOGO_SOURCES}
)
target_include_directories(dvt_render PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_render PUBLIC dvt_gfx dvt_screen PRIVATE dvt_common)
dvt_compile_options(dvt_render)
