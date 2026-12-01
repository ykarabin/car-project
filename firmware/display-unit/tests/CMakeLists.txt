cmake_minimum_required(VERSION 3.22)
project(display_unit_host_tests C)
include(${CMAKE_CURRENT_LIST_DIR}/../../../tools/cmake/HostTestOptions.cmake)

enable_testing()
set(UI ../main/ui)
set(RTC ../components/rtc)
set(BACKLIGHT ../components/backlight)
set(STRICT -Wall -Wextra -Werror -pedantic -Wconversion -Wsign-conversion -Wshadow)

add_executable(state_test state_test.c ${UI}/state.c fakes/nvs.c)
target_include_directories(state_test PRIVATE fakes ${UI})
target_link_libraries(state_test PRIVATE m)
add_test(NAME state_limits_and_settings COMMAND state_test)

add_executable(time_edit_test time_edit_test.c ${UI}/time_edit.c)
target_include_directories(time_edit_test PRIVATE ${UI} ${RTC}/include)
add_test(NAME time_editing COMMAND time_edit_test)

add_executable(fmt_test fmt_test.c ${UI}/fmt.c)
target_include_directories(fmt_test PRIVATE ${UI})
target_link_libraries(fmt_test PRIVATE m)
add_test(NAME decimal_comma COMMAND fmt_test)

add_executable(pcf85063_test pcf85063_test.c ${RTC}/pcf85063.c)
target_include_directories(pcf85063_test PRIVATE ${RTC} ${RTC}/include)
add_test(NAME rtc_registers COMMAND pcf85063_test)

add_executable(backlight_curve_test backlight_curve_test.c ${BACKLIGHT}/backlight_curve.c)
target_include_directories(backlight_curve_test PRIVATE ${BACKLIGHT})
add_test(NAME backlight_duty COMMAND backlight_curve_test)

set(SENSORS ../components/sensors)
add_executable(bme280_test bme280_test.c ${SENSORS}/bme280.c)
target_include_directories(bme280_test PRIVATE ${SENSORS})
target_link_libraries(bme280_test PRIVATE m)
add_test(NAME bme280_compensation COMMAND bme280_test)

add_executable(veml7700_test veml7700_test.c ${SENSORS}/veml7700.c)
target_include_directories(veml7700_test PRIVATE ${SENSORS})
target_link_libraries(veml7700_test PRIVATE m)
add_test(NAME veml7700_lux_and_ranges COMMAND veml7700_test)

add_executable(pin_flow_test pin_flow_test.c ${UI}/pin_flow.c)
target_include_directories(pin_flow_test PRIVATE ${UI})
add_test(NAME pin_check_and_change COMMAND pin_flow_test)

foreach(target pin_flow_test state_test time_edit_test fmt_test pcf85063_test backlight_curve_test bme280_test
               veml7700_test)
    set_target_properties(${target} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_compile_options(${target} PRIVATE ${STRICT})
endforeach()
