idf_component_register(SRCS "comfort_master.c"
                       INCLUDE_DIRS "include"
                       REQUIRES comfort_link
                       PRIV_REQUIRES board esp_driver_i2c esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE
                       -Wconversion -Wsign-conversion -Wshadow -Wformat=2)
