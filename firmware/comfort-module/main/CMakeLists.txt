idf_component_register(SRCS "main.c" "console.c" "console_command.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES radio lights comfort_slave comfort_link esp_driver_uart nvs_flash)
target_compile_options(${COMPONENT_LIB} PRIVATE
                       -Wconversion -Wsign-conversion -Wshadow -Wformat=2)
