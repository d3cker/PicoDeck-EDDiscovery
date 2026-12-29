set(repo "${CMAKE_CURRENT_LIST_DIR}/../..")
set(pico_display "${repo}/PicoDeck-ED-Display")
set(pico_keyboard "${repo}/PicoDeck-ED-Keyboard")

# Set by the projects for the Freenove board, which use this component as well.
if(PANEL_FNK0115N)
    set(panel_sources panel_io_fnk0115n.c touch_map.c)
else()
    set(panel_sources panel_io.c)
endif()

idf_component_register(
    SRCS
        main.c
        bt_keyboard.c
        console.c
        dashboard.c
        display.c
        gfx.c
        host_finder.c
        keys_page.c
        net_wifi.c
        ${panel_sources}
        settings.c
        setup_ui.c
        sound.c
        sound_events.c
        teletype.c
        theme.c
        # Shared with the RP2040 firmware, compiled unmodified.
        "${repo}/common/eddjson_client.c"
        "${repo}/common/websocket_client.c"
        "${pico_display}/src/edd_state.c"
        "${pico_display}/src/font5x7.c"
        "${pico_keyboard}/src/buttons.c"
        "${pico_keyboard}/src/edd_buttons.c"
        "${pico_keyboard}/assets/icons.c"
    INCLUDE_DIRS
        "."
        "compat"
        "${pico_display}/third_party/jsmn"
    LDFRAGMENTS linker.lf
    PRIV_REQUIRES
        bt esp_app_format esp_driver_gpio esp_driver_i2c esp_driver_i2s
        esp_driver_ledc esp_driver_spi esp_driver_uart
        esp_hw_support esp_lcd esp_netif esp_event esp_psram esp_timer
        esp_wifi lwip nvs_flash
)

# Do not add ${repo}/common here: its lwipopts.h is the RP2040 configuration and
# would shadow the ESP-IDF one. compat/ forwards the two headers that are needed.
#
# The shared headers sit next to the RP2040 board.h, lcd.h and dashboard.h, so
# those directories must come after this component's own headers.
target_include_directories(${COMPONENT_LIB} PRIVATE AFTER
    "${pico_display}/src" "${pico_keyboard}/src" "${pico_keyboard}/assets")

if(PANEL_FNK0115N)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PANEL_FNK0115N=1)
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    WEBSOCKET_CLIENT_RX_CAPACITY=32768u
    WEBSOCKET_CLIENT_SEND_CHUNK_SIZE=256u
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-sign-compare)

# See the wrapper in bt_keyboard.c.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=ble_hs_hci_cmd_tx")
