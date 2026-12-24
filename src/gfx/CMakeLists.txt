# Composers for a guest's video (gfx.c: packed pixels, character cells;
# gfx_lines.c: line drawings; gfx_vga.c: a VGA's text from its planes), run by core 1 through video.h's
# video_guest_t (bd c0e.4.2, c0e.4.3, c0e.5.6).
add_library(dvt_gfx STATIC
  gfx.c
  gfx_lines.c
  gfx_stage.c
  gfx_vga.c
)
target_include_directories(dvt_gfx PUBLIC ${CMAKE_CURRENT_LIST_DIR})
dvt_compile_options(dvt_gfx)
