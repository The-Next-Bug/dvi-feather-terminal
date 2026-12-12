# HSTX DVI bring-up test pattern (bd dmt.8.1): hstx_test.uf2 next to the
# terminal, stdio on the board's UART, all in SRAM (no cold code). It
# starts in HSTX_TEST_MODE, any of the driver's modes (src/video/video_mode.h,
# bd c0e.5.1), by default the build's DVI_MODE; keys 1-6 on the UART change it.
set(HSTX_TEST_MODE "" CACHE STRING "The mode hstx_test starts in: empty DVI_MODE's, or 800x600, 1024x600, 640x480, 720x400, 720x480, 720x576")
set(mode "${HSTX_TEST_MODE}")
if(mode STREQUAL "")
  set(mode "${DVT_DVI_MODE}")
endif()
if(NOT mode MATCHES "^(800x600|1024x600|640x480|720x400|720x480|720x576)$")
  message(FATAL_ERROR "HSTX_TEST_MODE ${mode}: 800x600, 1024x600, 640x480, 720x400, 720x480 or 720x576")
endif()
string(TOUPPER "VIDEO_MODE_${mode}" mode_id)
dvt_program(hstx_test SOURCES hstx_test.c STDIO_UART NO_UPDATE)
target_compile_definitions(hstx_test PRIVATE HSTX_TEST_MODE=${mode_id})
target_link_libraries(hstx_test
  dvt_platform
  dvt_video
  hardware_dma
  hardware_vreg
  hardware_watchdog
  pico_stdlib
)
