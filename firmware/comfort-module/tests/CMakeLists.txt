cmake_minimum_required(VERSION 3.22)
project(comfort_module_host_tests C)
include(${CMAKE_CURRENT_LIST_DIR}/../../../tools/cmake/HostTestOptions.cmake)

enable_testing()
set(LINK ../../../shared/comfort_link)
set(STRICT -Wall -Wextra -Werror -pedantic -Wconversion -Wsign-conversion -Wshadow)

add_executable(rds_test rds_test.c ../components/radio/rds.c)
target_include_directories(rds_test PRIVATE ../components/radio ${LINK})
add_test(NAME rds_ps_radiotext_and_errors COMMAND rds_test)

add_executable(stations_test stations_test.c ../components/radio/stations.c)
target_include_directories(stations_test PRIVATE ../components/radio ${LINK})
add_test(NAME station_list COMMAND stations_test)

add_executable(slave_session_test slave_session_test.c ../components/comfort_slave/slave_session.c
               ${LINK}/comfort_link.c ${LINK}/comfort_light.c)
target_include_directories(slave_session_test PRIVATE fakes ../components/comfort_slave
                           ../components/comfort_slave/include ${LINK})
add_test(NAME slave_requests_and_answers COMMAND slave_session_test)

add_executable(light_frame_test light_frame_test.c ../components/lights/light_frame.c ${LINK}/comfort_light.c)
target_include_directories(light_frame_test PRIVATE ../components/lights ${LINK})
add_test(NAME light_frame_layout_and_current COMMAND light_frame_test)

add_executable(console_command_test console_command_test.c ../main/console_command.c)
target_include_directories(console_command_test PRIVATE ../main ${LINK})
add_test(NAME console_commands COMMAND console_command_test)

foreach(target rds_test stations_test slave_session_test light_frame_test console_command_test)
    set_target_properties(${target} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_compile_options(${target} PRIVATE ${STRICT})
endforeach()
