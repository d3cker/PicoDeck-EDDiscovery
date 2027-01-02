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
buffers during 3D animation. Wi-Fi transmit power is capped at 11 dBm to
reduce peak demand on USB power. This can reduce wireless range. If the
USB adapter disappears or the picture flickers, check with a short data
cable and a direct USB port.
