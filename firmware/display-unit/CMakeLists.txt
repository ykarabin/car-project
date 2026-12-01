cmake_minimum_required(VERSION 3.22)
list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../shared/comfort_link")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(display-unit)

# LVGL and its adapter are vendor code: their headers count as system headers, so our strict
# warnings (-Wconversion and the rest) apply to our sources only
foreach(vendor lvgl__lvgl espressif__esp_lvgl_adapter)
    idf_component_get_property(vendor_lib ${vendor} COMPONENT_LIB)
    get_target_property(vendor_inc ${vendor_lib} INTERFACE_INCLUDE_DIRECTORIES)
    set_target_properties(${vendor_lib} PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${vendor_inc}")
endforeach()
