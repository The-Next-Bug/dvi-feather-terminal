# The platform's start-up and main-loop services for every program (bd
# c0e.3, system.h): the bring-up order (system.c), core 0's crash and hang
# reports (crash.c).
add_library(dvt_system STATIC
  crash.c
  system.c
)
target_include_directories(dvt_system PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_system
  PUBLIC
    dvt_screen
    dvt_settings
  PRIVATE
    dvt_board
    dvt_platform
    dvt_rtc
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
