# ESP-IDF project file. PlatformIO builds Arduino-ESP32 as an ESP-IDF component
# (framework = arduino, espidf) so sdkconfig.defaults can shrink TLS buffers.
cmake_minimum_required(VERSION 3.16.0)
# The app's version string (esp_app_desc_t, shown by the web flasher). Release builds
# (.github/workflows/release.yml) pass the tag in CYD_VERSION. Otherwise ESP-IDF uses
# `git describe`, taken when PlatformIO last configured the build.
if(NOT "$ENV{CYD_VERSION}" STREQUAL "")
  set(PROJECT_VER "$ENV{CYD_VERSION}")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(cyd-spotify)
