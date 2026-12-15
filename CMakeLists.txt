# ESP-IDF project file. PlatformIO builds Arduino-ESP32 as an ESP-IDF component
# (framework = arduino, espidf) so sdkconfig.defaults can shrink TLS buffers.
cmake_minimum_required(VERSION 3.16.0)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(cyd-spotify)
