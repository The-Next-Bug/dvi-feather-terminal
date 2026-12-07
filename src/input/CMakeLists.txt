# Keys: HID boot keyboard reports to VT100 key codes (keyboard.c) and to
# key down/up events (hidkeys.c), key bytes to names for the status line
# (keyname.c), the idle timer that blanks the screen (blank.c).
add_library(dvt_input STATIC
  blank.c
  hidkeys.c
  keyboard.c
  keyname.c
)
target_include_directories(dvt_input PUBLIC ${CMAKE_CURRENT_LIST_DIR})
dvt_compile_options(dvt_input)
# Cold (in flash, ld/; a key now and then, from inside TinyUSB's tuh_task,
# itself in flash): small rather than fast.
if(DVT_FIRMWARE)
  set_property(SOURCE hidkeys.c APPEND PROPERTY COMPILE_OPTIONS -Os)
endif()
