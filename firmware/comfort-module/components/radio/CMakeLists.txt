idf_component_register(SRCS "radio.c" "rds.c" "stations.c"
                       INCLUDE_DIRS "include"
                       REQUIRES comfort_link
                       PRIV_REQUIRES si4703 esp_driver_gpio esp_timer nvs_flash)
target_compile_options(${COMPONENT_LIB} PRIVATE
                       -Wconversion -Wsign-conversion -Wshadow -Wformat=2)
