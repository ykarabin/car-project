idf_component_register(SRCS "lights.c" "light_frame.c"
                       INCLUDE_DIRS "include"
                       REQUIRES comfort_link
                       PRIV_REQUIRES esp_driver_gpio esp_timer nvs_flash)
target_compile_options(${COMPONENT_LIB} PRIVATE
                       -Wconversion -Wsign-conversion -Wshadow -Wformat=2)
