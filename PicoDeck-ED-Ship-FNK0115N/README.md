# PicoDeck-ED-Ship-FNK0115N

**SHIP** shows the current loadout on the Freenove FNK0115N 5-inch resistive
touch panel. See the [Ship guide](../PicoDeck-ED-Ship-CrowPanel/README.md)
for the pages, data source, estimates and controls.

Use the image **PicoDeck-ED-Ship-FNK0115N.bin** for model N. For the hardware,
touch calibration and speaker, see the
[Freenove instructions](../PicoDeck-ED-Display-FNK0115N/README.md).
The first boot offers five-point calibration. It is also available under
**SETUP > SCREEN AND THEMES**.

Connect the speaker with the board powered off. After reconnecting USB,
switch pages to hear the [section effects](../PicoDeck-ED-Ship-CrowPanel/README.md#sound-effects).
The panel stays silent on startup and during telemetry updates.

Run the shared build script from the repository root. Add `-Port COM9` only
after checking the port number of your own board.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\PicoDeck-ED-Display-CrowPanel\tools\build.ps1 -Project PicoDeck-ED-Ship-FNK0115N
```

This build uses the same LCD pin drive strength, 20 MHz Wi-Fi channel and
continuous I2S output as the other Freenove applications. SHIP runs the LCD
pixel clock at 16 MHz to give the driver more time to refill the display
buffers during 3D animation. SHIP limits Wi-Fi transmit power to 5 dBm
to help keep the CH340 serial port connected on a bus-powered USB hub.
This can reduce wireless range. If EDDiscovery drops out, check reception
near the access point.

SHIP also uses the weakest pin drive strength for backlight control, the
touch clock, select and data output, and speaker BCLK and data. The speaker
word clock shares GPIO18 with the touch interrupt and keeps its stronger
drive. The panel samples touch at most once every 16 ms. All five brightness
levels remain available. Full brightness holds the backlight control high.

## USB troubleshooting

If Windows keeps losing the CH340 serial port, try the same cable on a
direct USB port. On a bus-powered hub, try **SETUP > BRIGHTNESS** at one or
two bars and check the animated pages with sound. The serial port can drop
while the ESP32 stays online.

Send `heap` at 115200 baud to check the ESP32 uptime in the log timestamp,
the last reset reason, brightness and the active Wi-Fi transmit limit.
Compare the EDDiscovery message count between calls to verify that the
panel is receiving updates. `LCD 20/20 pins at drive 0`
means that all RGB data and control pins use the weakest drive setting.
The pin setting is independent of brightness. A reset reason of `power-on`
alone cannot identify what interrupted power or reset the board.
