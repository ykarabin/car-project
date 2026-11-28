idf_component_register(SRCS "comfort_slave.c" "slave_session.c"
                       INCLUDE_DIRS "include"
                       REQUIRES comfort_link
                       PRIV_REQUIRES esp_driver_i2c esp_driver_gpio esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE
                       -Wconversion -Wsign-conversion -Wshadow -Wformat=2)
