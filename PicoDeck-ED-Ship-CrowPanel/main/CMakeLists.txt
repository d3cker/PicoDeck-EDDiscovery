set(repo "${CMAKE_CURRENT_LIST_DIR}/../..")
set(panel "${repo}/PicoDeck-ED-Display-CrowPanel/main")
set(info "${repo}/PicoDeck-ED-Info-CrowPanel/main")
set(pico_display "${repo}/PicoDeck-ED-Display")

# Set by the projects for the Freenove board, which use this component as well.
if(PANEL_FNK0115N)
    set(panel_sources "${panel}/panel_io_fnk0115n.c" "${panel}/touch_map.c")
else()
    set(panel_sources "${panel}/panel_io.c")
endif()

idf_component_register(
    SRCS
        main.c
        ship.c
        ship_ui.c
        ship_models.c
        ship_sfx.c
        module_map.c
        messages.c
        # The same strip renderer and mesh pipeline as Info.
        "${info}/canvas.c"
        "${info}/fx.c"
        "${info}/fx_memory.c"
        "${info}/json.c"
        "${info}/no_keyboard.c"
        "${info}/solid.c"
        # Shared with the other CrowPanel firmware.
        "${panel}/console.c"
        "${panel}/display.c"
        "${panel}/gfx.c"
        "${panel}/host_finder.c"
        "${panel}/net_wifi.c"
        ${panel_sources}
        "${panel}/settings.c"
        "${panel}/setup_ui.c"
        "${panel}/sound.c"
        "${panel}/teletype.c"
        "${panel}/theme.c"
        # Shared with the RP2040 firmware, compiled unmodified.
        "${repo}/common/eddjson_client.c"
        "${repo}/common/websocket_client.c"
        "${pico_display}/src/font5x7.c"
    INCLUDE_DIRS
        "."
        "${panel}"
        "${info}"
        "${panel}/compat"
    LDFRAGMENTS linker.lf
    PRIV_REQUIRES
        esp_app_format esp_driver_gpio esp_driver_i2c esp_driver_i2s
        esp_driver_ledc esp_driver_spi esp_driver_uart
        esp_http_client esp_hw_support esp_lcd esp_mm esp_netif esp_event esp_psram esp_timer
        esp_wifi lwip nvs_flash
)

# See the include path note in PicoDeck-ED-Display-CrowPanel/main.
target_include_directories(${COMPONENT_LIB} PRIVATE AFTER "${pico_display}/src")

if(PANEL_FNK0115N)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PANEL_FNK0115N=1)
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    SHIP_PANEL=1
    WEBSOCKET_CLIENT_RX_CAPACITY=262144u
    WEBSOCKET_CLIENT_SEND_CHUNK_SIZE=256u
    CONSOLE_LINE_CAPACITY=262144
    SETUP_FULL_PANEL=0
)
target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall -Wextra -Wno-sign-compare -Wno-unused-const-variable)
