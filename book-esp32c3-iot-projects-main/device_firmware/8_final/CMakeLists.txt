cmake_minimum_required(VERSION 3.5)

add_compile_options(-fdiagnostics-color=always)


if(NOT DEFINED ENV{RAIMAKER_PATH})
    set(ENV{RAIMAKER_PATH} "E:/esp-rainmaker")
endif()

set(EXTRA_COMPONENT_DIRS
    ${CMAKE_CURRENT_LIST_DIR}/../components/light_driver
    ${CMAKE_CURRENT_LIST_DIR}/../components/light_driver_final
    ${CMAKE_CURRENT_LIST_DIR}/../components/motor_driver_final
    ${CMAKE_CURRENT_LIST_DIR}/../components/button
    ${CMAKE_CURRENT_LIST_DIR}/../components/app_storage
    ${CMAKE_CURRENT_LIST_DIR}/../components/app_wifi

    $ENV{RAIMAKER_PATH}/components/esp_rainmaker
    $ENV{RAIMAKER_PATH}/components/esp-insights/components
    $ENV{RAIMAKER_PATH}/examples/common/rmaker_app_insights
)

set(EXCLUDE_COMPONENTS "coap" "asio")
set(PROJECT_VER "1.1")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(8_final)