idf_component_register(SRCS "si4703.c"
                       INCLUDE_DIRS "include"
                       REQUIRES esp_driver_i2c esp_driver_gpio)
target_compile_options(${COMPONENT_LIB} PRIVATE
                       -Wconversion -Wsign-conversion -Wshadow -Wformat=2)
