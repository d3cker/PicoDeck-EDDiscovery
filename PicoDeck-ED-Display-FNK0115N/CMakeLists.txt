cmake_minimum_required(VERSION 3.16)

set(PROJECT_VER "0.1.0")
# The same firmware as for the CrowPanel, compiled for another board.
set(PANEL_FNK0115N ON)
set(crowpanel "${CMAKE_CURRENT_LIST_DIR}/../PicoDeck-ED-Display-CrowPanel")
set(EXTRA_COMPONENT_DIRS "${crowpanel}/main")
set(SDKCONFIG_DEFAULTS "${crowpanel}/sdkconfig.defaults")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Build only what the panel needs.
idf_build_set_property(MINIMAL_BUILD ON)
project(picodeck_ed_display_fnk0115n)
