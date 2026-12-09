# HSTX DVI bring-up test pattern (bd dmt.8.1): hstx_test.uf2 next to the
# terminal, stdio on the board's UART, all in SRAM (no cold code). DVI_MODE
# picks the timing (src/video/hstx_dvi.h).
dvt_program(hstx_test SOURCES hstx_test.c STDIO_UART)
target_link_libraries(hstx_test
  dvt_platform
  dvt_video
  hardware_dma
  hardware_vreg
  pico_stdlib
)
