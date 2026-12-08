cmake_minimum_required(VERSION 3.22)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# only build what main needs
idf_build_set_property(MINIMAL_BUILD ON)
# cutting text short is intended here, snprintf does it safely
idf_build_set_property(COMPILE_OPTIONS "-Wno-format-truncation" APPEND)
project(papercalendar)
