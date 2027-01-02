# PicoDeck-ED-Display-FNK0115N

The firmware [PicoDeck-ED-Display-CrowPanel](../PicoDeck-ED-Display-CrowPanel/README.md)
for the **Freenove FNK0115N**: ESP32-S3, 5.0" TN, 800x480, resistive touch. It is
compiled from the same source, so pages, keyboard, themes, first start, and
Windows Firewall are described there. This page has only what is different.

[PicoDeck-ED-Info-FNK0115N](../PicoDeck-ED-Info-FNK0115N/README.md) is the
animated star system guide for the same panel.
[PicoDeck-ED-Ship-FNK0115N](../PicoDeck-ED-Ship-FNK0115N/README.md) shows the
ship's equipment, power and jump performance.

> Only for the model **N**. The models B, L, and Q have another screen or touch
> controller.

## Differences

| | CrowPanel | FNK0115N |
|---|---|---|
| Touch | light touch | press, best with a fingernail or a pen |
| Calibration | not needed | at the first start |
| Sound | buzzer or speaker | speaker on the **SPEAK** connector |
| Viewing angle | wide (IPS) | narrow (TN), also with UPSIDE DOWN |

## Touch calibration

At the first start, touch the cross in each corner and in the middle. If a touch
was not precise enough, it starts again. Without a touch it ends after 25 seconds
and uses values of a typical panel. Repeat it in **SETUP > SCREEN AND KEYBOARD >
CALIBRATE TOUCH**.

## Install

`PicoDeck-ED-Display-FNK0115N.bin` replaces the demo that Freenove installed;
their web page can install it again. Flash it as described for the CrowPanel.

To build it, install the toolchain once with `setup-toolchain-esp32.cmd`, then:

```powershell
.\PicoDeck-ED-Display-FNK0115N\build.cmd -Port COM9
```

Do not hold **BOOT** while a sound plays: the button and the speaker share a pin.

## Hardware

| Part | GPIO |
|---|---|
| LCD DE, VSYNC, HSYNC, PCLK | 40, 41, 39, 42 |
| LCD blue 0-4 | 8, 3, 46, 9, 1 |
| LCD green 0-5 | 5, 6, 7, 15, 16, 4 |
| LCD red 0-4 | 45, 48, 47, 21, 14 |
| Backlight (PWM) | 2 |
| XPT2046 touch SCK, MOSI, MISO, CS | 12, 11, 13, 38 |
| NS4168 amplifier BCLK, LRCLK, DATA | 0, 18, 17 |

Display and Info use a 20 MHz LCD pixel clock, about 46 refreshes per second.
[Ship](../PicoDeck-ED-Ship-FNK0115N/README.md) uses 16 MHz to keep the picture
stable during 3D animation. All three use the weakest LCD pin drive strength
to reduce interference with Wi-Fi. The board definitions are in
`board.h` and `panel_io_fnk0115n.c` of the CrowPanel version.
