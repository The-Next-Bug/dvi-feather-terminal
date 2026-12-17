# The settings record (settings.c: fields, validation, the two flash
# sectors' format), the record underneath it (record.c), the tagged store
# that replaces both (settings_store.c, bd o62.7; machine_tag.h) and UF2
# parsing for the firmware update (uf2.c).
add_library(dvt_settings STATIC
  record.c
  settings.c
  settings_store.c
  uf2.c
)
target_include_directories(dvt_settings PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_settings PUBLIC dvt_common dvt_screen)
dvt_compile_options(dvt_settings)
