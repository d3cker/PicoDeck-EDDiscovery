# Shared firmware components

**Mostly for the Raspberry Pi Pico.** This directory is compiled into both Pico
firmware targets. The ESP32-S3 touch panels compile only `websocket_client.c` and
`eddjson_client.c`.

It owns the transport and USB-network behavior that must remain consistent across
devices;
it does not contain display, touch, HID, or game-state presentation logic.

## Layers

- `net_usb` (Pico only): configurable TinyUSB NCM netif, lwIP frame exchange, and one-client
  DHCP server
- `websocket_client` (Pico and ESP32-S3): reusable RFC 6455 client over the lwIP raw TCP API
- `eddjson_client` (Pico and ESP32-S3): EDDiscovery's `EDDJSON` subprotocol and request scheduling
- `lwipopts.h` (Pico only): shared lwIP configuration
- `picodeck_common.cmake` (Pico only): common source and dependency integration

`picodeck_add_common(target, rx_capacity, send_chunk_size)` compiles the shared
sources directly into a firmware target. Compiling per target is intentional:
Display retains its 32 KiB receive buffers while Keyboard retains its smaller
8 KiB buffers.

Each Pico application creates a `net_usb_config_t` and an
`eddjson_client_config_t`. This keeps device-specific subnets, interface names,
WebSocket identity, and EDDJSON request sets out of the shared implementation.
The application receives complete EDDJSON messages through a callback and owns
all parsing and state updates.

USB descriptors are not shared. Display is an NCM-only USB device; Keyboard is
a composite HID plus NCM device and therefore requires a different descriptor
tree and TinyUSB configuration.

The ESP32-S3 firmware in `PicoDeck-ED-Display-CrowPanel`,
`PicoDeck-ED-Info-CrowPanel` and `PicoDeck-ED-Ship-CrowPanel` shares
`websocket_client.c` and `eddjson_client.c` with the Pico. The panels use
ESP-IDF for networking. The only Pico SDK calls in the shared clients are
`time_us_64()` and `get_rand_32()`, provided on the panels by
`PicoDeck-ED-Display-CrowPanel/main/compat/`. Ship handles its HTTP
request for module labels in its own `main/messages.c`.
