idf_component_register(SRCS "sensors.c" "bme280.c" "veml7700.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES board esp_driver_i2c)
target_compile_options(${COMPONENT_LIB} PRIVATE
                       -Wconversion -Wsign-conversion -Wshadow -Wformat=2)
