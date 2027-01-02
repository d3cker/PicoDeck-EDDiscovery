# Third-party notices

The repository-level [MIT License](LICENSE) applies to the original
PicoDeck-EDDiscovery source code and documentation. It does not replace the
licenses of the third-party material listed below.

## Elite Dangerous icon artwork

The generated icon masks in
`PicoDeck-ED-Keyboard/assets/icons.c`, including copies embedded in
`PicoDeck-ED-Keyboard.uf2`, `PicoDeck-ED-Display-CrowPanel.bin`, and
`PicoDeck-ED-Display-FNK0115N.bin`, are derived from the **Sidewinder Orange** theme in
[`streamdeck-elite-icons`](https://github.com/Ordo-Corona-Stellarum/streamdeck-elite-icons)
at commit `d2f58e41d86374dfc67efe15098d06f021d4cb79`.

- original artwork: Copyright (C) 2020 Keath Milligan
- license: [Creative Commons Attribution-ShareAlike 3.0 Unported](https://creativecommons.org/licenses/by-sa/3.0/)
- changes: the source PNG artwork was resized and converted into four-level
  alpha masks for rendering by the firmware; the ESP32-S3 versions scale them
  up while drawing
- upstream notice in the source tree:
  `PicoDeck-ED-Keyboard/assets/UPSTREAM_LICENSE.md` (copied as
  `ICON_UPSTREAM_LICENSE.md` in Keyboard and ESP32-S3 release bundles)

The generated masks remain available under CC BY-SA 3.0. When redistributing
the Keyboard source or a firmware image containing these masks, preserve the
attribution, the indication of changes, and the CC BY-SA 3.0 license link or
license text. The rest of the PicoDeck-EDDiscovery code is not relicensed under
CC BY-SA merely because it is distributed alongside the icon assets.

The upstream repository separately licenses its software under GPLv3 or later.
PicoDeck-EDDiscovery does not copy or compile that upstream software; it uses
only the image artwork and the generated masks derived from it.

## Picture of the Freenove FNK0115N

`img/board-fnk0115n.png` is based on `Picture/FNK0115N_Top.png` from
[Freenove_ESP32_S3_Display_FNK0115](https://github.com/Freenove/Freenove_ESP32_S3_Display_FNK0115).

- original photo: Copyright (C) Freenove Creative Technology Co., Ltd.
- license, also of the changed picture:
  [Creative Commons Attribution-NonCommercial-ShareAlike 3.0 Unported](https://creativecommons.org/licenses/by-nc-sa/3.0/)
- changes: a screenshot of PicoDeck was added to the dark screen

It is only used in the documentation and is not part of any firmware.

## jsmn

PicoDeck-ED-Display vendors the jsmn JSON parser, Copyright (c) 2010 Serge A.
Zaitsev, under the MIT License. Its complete license is stored in
`PicoDeck-ED-Display/third_party/jsmn/LICENSE`.

## Raspberry Pi Pico SDK

The firmware is built with the Raspberry Pi Pico SDK, Copyright 2020 Raspberry
Pi (Trading) Ltd., under its BSD 3-Clause license. SDK components may carry
their own notices; refer to the licenses supplied with the pinned SDK source.

## TinyUSB

The firmware is built with TinyUSB, Copyright (c) 2018 hathach (tinyusb.org),
under the MIT License. Refer to `lib/tinyusb/LICENSE` in the pinned Pico SDK
source installed by `tools/setup-toolchain.ps1`.

## lwIP

The firmware is built with lwIP, Copyright (c) 2001, 2002 Swedish Institute of
Computer Science, under its BSD-style 3-Clause license. Refer to
`lib/lwip/COPYING` in the pinned Pico SDK source installed by
`tools/setup-toolchain.ps1`.

## ESP-IDF

The CrowPanel and FNK0115N images of PicoDeck-ED-Display, PicoDeck-ED-Info and PicoDeck-ED-Ship
are built with the Espressif IoT Development Framework (ESP-IDF) v5.5.7, Copyright Espressif Systems (Shanghai) CO LTD,
under the Apache License 2.0. It contains further components under their own
licenses, including FreeRTOS (MIT), lwIP (BSD), Mbed TLS (Apache 2.0),
wpa_supplicant (BSD), and Espressif's binary Wi-Fi libraries (Apache 2.0).
Refer to the ESP-IDF source installed by the `tools/setup-toolchain-esp32*` scripts and
to the [ESP-IDF copyright notices](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32s3/COPYRIGHT.html).
The RP2040 images do not contain ESP-IDF.
