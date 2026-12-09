# The platform's start-up and main-loop services for every program (bd
# c0e.3, system.h): the bring-up order (system.c).
add_library(dvt_system STATIC
  system.c
)
target_include_directories(dvt_system PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_system
  PUBLIC
    dvt_settings
  PRIVATE
    dvt_board
    dvt_platform
    dvt_rtc
    dvt_screen
    dvt_video
    hardware_gpio_headers
    pico_stdlib_headers
)
dvt_compile_options(dvt_system)
