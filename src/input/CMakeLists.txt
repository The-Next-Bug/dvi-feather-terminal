# Keys: HID boot keyboard reports to key down/up events (hidkeys.c, the
# keyboard's interface; src/term/vtkeys.c makes the terminal's bytes of
# them), key bytes to names for the status line (keyname.c), the idle
# timer that blanks the screen (blank.c), key events between a guest and
# its set-up with the escape chord (keyroute.c, bd c0e.6.4), USB keys' names
# (usbname.c), HID mouse reports to mouse events (hidmouse.c, bd c0e.11).
add_library(dvt_input STATIC
  blank.c
  hidkeys.c
  hidmouse.c
  keyname.c
  keyroute.c
  usbname.c
)
target_include_directories(dvt_input PUBLIC ${CMAKE_CURRENT_LIST_DIR})
dvt_compile_options(dvt_input)
# Cold (in flash, ld/; a key now and then, from inside TinyUSB's tuh_task,
# itself in flash): small rather than fast.
if(DVT_FIRMWARE)
  set_property(SOURCE hidkeys.c hidmouse.c keyroute.c APPEND PROPERTY COMPILE_OPTIONS -Os)
endif()
