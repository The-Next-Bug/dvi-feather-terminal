# The platform's start-up and main-loop services for every program (bd
# c0e.3, system.h): the bring-up order and the main loop's services
# (system.c), core 0's crash and hang reports (crash.c), the USB log on the
# card (usblog.c), the board for the shell around a guest program
# (shell_board.c; the shell is src/ui/shell.c), what the board is, as text
# (boardinfo.c), how deep core 0's stack
# went (stackwatch.c), the WiFi modem (wifimodem.c, WIFI_MODEM boards), the
# board for set-up's widgets (bios_board.c, bd o62.9), its part of the status
# line (statusfields.c, bd c0e.13).
# bios_board.c, boardinfo.c, statusfields.c, usblog.c, shell_board.c and wifimodem.c are cold
# code (ld/).
add_library(dvt_system STATIC
  bios_board.c
  boardinfo.c
  crash.c
  shell_board.c
  stackwatch.c
  statusfields.c
  system.c
  usblog.c
  wifimodem.c
)
target_include_directories(dvt_system PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_system
  PUBLIC
    dvt_bios_ui
    dvt_input
    dvt_screen
    dvt_settings
    dvt_ui
    fatfs
  PRIVATE
    dvt_board
    dvt_clock
    dvt_modem
    dvt_platform
    dvt_rtc
    dvt_storage
    dvt_term
    dvt_usb
    dvt_video
    hardware_gpio_headers
    hardware_irq_headers
    hardware_structs
    hardware_timer_headers
    hardware_watchdog_headers
    pico_stdlib_headers
)
dvt_compile_options(dvt_system)
# Every panic() goes to crash.c, which shows it (there is no stdio).
target_link_options(dvt_system INTERFACE -Wl,--wrap=panic)
