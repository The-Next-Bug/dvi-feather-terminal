# DVI out: the HSTX driver (hstx_dvi.c: timing, TMDS, DMA, the blanking
# command lists), core 1's scanline engine (video.c: composes scanlines on
# core 1 from SRAM only: a guest's picture, the screen's rows), and the
# startup logo over it (video_splash.c).
add_library(dvt_video STATIC
  hstx_dvi.c
  video.c
  video_splash.c
)
target_include_directories(dvt_video PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_video
  PUBLIC
    dvt_render
    dvt_screen
  PRIVATE
    dvt_board
    dvt_platform
    hardware_clocks_headers
    hardware_dma_headers
    hardware_irq_headers
    hardware_pll_headers
    hardware_structs
    hardware_sync_headers
    hardware_vreg_headers
    pico_multicore_headers
    pico_stdlib_headers
)
dvt_compile_options(dvt_video)

# The text renderers (video_internal.h): object libraries, so the one a
# program links (dvt_program: dvt_video_raster, or dvt_video_cells with
# TEXT_CELLS) defines what video.c calls, ahead of the archives.
#   dvt_video_raster  the terminal's: raster.c, every layout, 113 KB
#   dvt_video_cells   guest programs': textcells.c through gfx_cells, 80
#                     columns, about 20 KB (bd adn.20)
foreach(renderer raster cells)
  add_library(dvt_video_${renderer} OBJECT video_${renderer}.c)
  target_link_libraries(dvt_video_${renderer}
    PUBLIC
      dvt_video
    PRIVATE
      dvt_gfx
      dvt_render
      pico_stdlib_headers
  )
  dvt_compile_options(dvt_video_${renderer})
endforeach()
