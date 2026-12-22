# Beyond Earth - a civilization game for the ESP-Mosaico. Needs ESP-IDF 6.2 or newer.
# esp-mosaico-bsp drives the board; esp-mosaico-utils adds what Vibe Mode expects of an app (ESP-Iris) and
# the system-update-bundle target, which packs the game as an idea (.irisfw).
cmake_minimum_required(VERSION 3.16)
set(MOSAICO_UTILS_ROOT "${CMAKE_CURRENT_LIST_DIR}/third_party/esp-mosaico-utils")
set(MOSAICO_BSP_ROOT "${CMAKE_CURRENT_LIST_DIR}/third_party/esp-mosaico-bsp")
set(MOSAICO_ESP_IRIS_ROOT "${MOSAICO_UTILS_ROOT}/ESP-Iris")
set(SDKCONFIG_DEFAULTS "sdkconfig.defaults")
list(APPEND EXTRA_COMPONENT_DIRS
    "${MOSAICO_ESP_IRIS_ROOT}/components/esp_iris"
    "${MOSAICO_UTILS_ROOT}/mosaico-tools/components/esp_mosaico_app_recovery")
# The app only: the board keeps its own bootloader. The one built here is the stock ESP-IDF one, never flash it.
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/mosaico_application.cmake")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(beyond_earth VERSION 0.6.1)
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/system_update.cmake")
