idf_component_register(SRCS "backlight.c" "backlight_curve.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES esp_driver_ledc)
target_compile_options(${COMPONENT_LIB} PRIVATE
                       -Wconversion -Wsign-conversion -Wshadow -Wformat=2)
