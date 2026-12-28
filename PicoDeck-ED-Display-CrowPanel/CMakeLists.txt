cmake_minimum_required(VERSION 3.16)

set(PROJECT_VER "0.1.0")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Build only what the panel needs.
idf_build_set_property(MINIMAL_BUILD ON)
project(picodeck_ed_display_crowpanel)
