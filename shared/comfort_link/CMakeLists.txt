if(ESP_PLATFORM)
    idf_component_register(SRCS "comfort_link.c" "comfort_light.c" INCLUDE_DIRS ".")
    return()
endif()

add_library(comfort_link STATIC comfort_link.c comfort_light.c)
target_include_directories(comfort_link PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(comfort_link PUBLIC c_std_11)
set_target_properties(comfort_link PROPERTIES
                      C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
