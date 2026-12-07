# ESP32 Wi-Fi access-point Markdown Editor (markdowndevice, Annex B).
#
# Standard ESP-IDF top-level project file. The real build config lives in
# main/CMakeLists.txt (sources + embedded web assets) and sdkconfig.defaults.
cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(markdowndevice)
