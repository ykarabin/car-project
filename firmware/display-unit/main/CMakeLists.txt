set(UI_SRCS "ui/fmt.c" "ui/pin_flow.c" "ui/state.c" "ui/time_edit.c" "ui/ui.c" "ui/ui_auto.c" "ui/ui_char.c" "ui/ui_charge.c" "ui/ui_common.c"
            "ui/ui_drive.c" "ui/ui_kids.c" "ui/ui_light.c" "ui/ui_overlays.c" "ui/ui_pin.c"
            "ui/ui_radio.c" "ui/ui_settings.c" "ui/ui_splash.c" "ui/ui_theme.c")
# fonts and pictures from tools/make_*.py and make_fonts.sh
file(GLOB ASSET_SRCS "assets/*.c")
idf_component_register(SRCS "main.c" ${UI_SRCS} ${ASSET_SRCS}
                       INCLUDE_DIRS "." "ui" "assets"
                       PRIV_REQUIRES board rtc backlight sensors comfort_master comfort_link nvs_flash
                                     esp_timer)
# strict warnings for our own code, not for the generated assets
set_source_files_properties("main.c" ${UI_SRCS} PROPERTIES COMPILE_OPTIONS
                            "-Wconversion;-Wsign-conversion;-Wshadow;-Wformat=2")

idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
target_compile_options(${lvgl_lib} PRIVATE -Wno-format)
