# PicoDeck-ED-Display-CrowPanel

The PicoDeck telemetry display and keyboard for the **Elecrow CrowPanel Advance 5.0"**
(DIS02050A): ESP32-S3-WROOM-1-N16R8, 800x480 IPS panel, GT911 capacitive touch.
It shows the same EDDiscovery data as
[PicoDeck-ED-Display](../PicoDeck-ED-Display/README.md), laid out for the larger
screen, and has the 24 buttons of
[PicoDeck-ED-Keyboard](../PicoDeck-ED-Keyboard/README.md) as a Bluetooth
keyboard. One panel replaces both Pico devices, or two panels share the work.

For the same panel there is also
[PicoDeck-ED-Info-CrowPanel](../PicoDeck-ED-Info-CrowPanel/README.md), an animated
guide to the current star system.
For ship modules, passenger cabins, weapons and jump performance, see
[PicoDeck-ED-Ship-CrowPanel](../PicoDeck-ED-Ship-CrowPanel/README.md).

![route page](../img/crowpanel-route.png)

![keys page](../img/crowpanel-keys.png)

## Difference from the Pico version: Wi-Fi instead of USB network

The Pico appears to Windows as a USB network adapter. This panel cannot do that:
its USB-C connector goes to a CH340 USB-to-UART bridge, not to the USB pins of
the ESP32-S3. The panel therefore connects to EDDiscovery over **2.4 GHz
Wi-Fi**. The USB cable is used for power, flashing, and the test console.

```text
EDDiscovery Web Server on the PC, TCP 6502
            ^
            | EDDJSON WebSocket over the local network
            |
Wi-Fi router / access point  <- - - 2.4 GHz - - ->  CrowPanel
```

The PC may use Ethernet or Wi-Fi, as long as both are on the same network and
the network lets Wi-Fi clients reach the PC (guest networks usually do not).

## First start

1. In EDDiscovery, enable the **Web Server** on port `6502`.
2. Allow EDDiscovery through Windows Firewall, see below.
3. On the panel, open **SETUP**, touch **WI-FI NETWORK**, pick the network, and
   type the password.
4. The panel looks for a PC with port 6502 open in its own `/24` network. If
   EDDiscovery was not running yet, touch **FIND PC** later, or enter the
   address with **PC ADDRESS**.
5. The header changes to **ONLINE**.

Settings are stored in the flash of the panel. The Wi-Fi password is stored
unencrypted, as is usual for ESP32 devices without flash encryption.

If the PC gets a new address from the router, touch **FIND PC** again, or
reserve a fixed address for the PC in the router.

### Windows Firewall

The connection now comes from the local network, so the rule used for the Pico
USB adapters may not cover it. In an **administrator** PowerShell:

```powershell
New-NetFirewallRule -DisplayName "EDDiscovery Web Server (PicoDeck)" -Direction Inbound -Action Allow -Protocol TCP -LocalPort 6502 -Profile Private -RemoteAddress LocalSubnet
```

Do not limit the rule to `EDDiscovery.exe`: the port is opened by the Windows
HTTP service (`http.sys`, process *System*), so such a rule never matches.

The network must be set to *Private* in Windows. If Windows has asked about
EDDiscovery before and the answer was no, remove the blocking rule as well: a
block rule wins over an allow rule.

## Controls

- Tabs at the bottom select ROUTE, SHIP, SYSTEM, INFO, KEYS, or SETUP.
- A touch anywhere on a telemetry page shows the next one, as on the Pico.
- Text that does not fit scrolls.

## Screen and keyboard options

**SETUP > SCREEN AND KEYBOARD** has these settings. They are kept without power.

| Setting | Effect |
|---|---|
| ORANGE, PURPLE, BLUE, GREEN, PINK | color theme, icons included. Each has its own colors for values, good states, and warnings; white stays white |
| UPSIDE DOWN | turns the picture and the touch by 180 degrees, to have the USB cable on the other side |
| GAME PAGES | shows or hides ROUTE, SHIP, SYSTEM, and INFO |
| KEYBOARD | shows or hides KEYS; off also turns Bluetooth off. Needs a restart, which the panel offers |
| BLUETOOTH NAME | name shown in Windows, up to 18 characters |

GAME PAGES or KEYBOARD must stay on.

![purple theme](../img/crowpanel-keys-purple.png)

### Two panels

Flash the same firmware to both and set each one up on its own:

- telemetry panel: **KEYBOARD** off
- keyboard panel: **GAME PAGES** off. It starts on KEYS. Wi-Fi is needed only for
  the highlighting; without it the buttons still work.

Both panels react to the game. To hear alarms only once, turn the sounds off on
one of them in **SETUP > SOUNDS**.

## Bluetooth keyboard

The PC needs Bluetooth 4.0 (Low Energy) or newer. Pair once: in Windows open
**Settings > Bluetooth & devices > Add device > Bluetooth** and choose
**PicoDeck** (or the name set in SETUP). Later the panel reconnects by itself,
usually within half a minute after it was switched on.

The **KEYS** page has the same buttons, keys, icons, and highlighting as the Pico
keyboard, see its
[key map](../PicoDeck-ED-Keyboard/README.md#button-layout-and-default-hid-map).
A tile is white while the game reports the function as active. The buttons also
work without EDDiscovery, but without highlighting. Gray buttons mean that the
keyboard is not connected.

- Pairing does not ask for a code. The panel is visible while no PC is
  connected, so pair it in a place you trust.
- Wi-Fi and Bluetooth share one radio. Measured with constant telemetry, a key
  arrived after 34 ms (median) and 83 ms at most. Each key is held for 150 ms,
  because shorter presses could be missed.
- Windows keeps showing the old name after a change of BLUETOOTH NAME. Remove the
  keyboard in Windows and add it again to see the new one. It also works without.

## Sounds

The panel clicks on touch and makes a sound when the number of remaining jumps
changes (jump, arrival, new route, route cleared), when the shields go down or
come back, and when LOW FUEL, OVERHEAT, DANGER, or INTERDICT turns on. A more
important sound interrupts a less important one.

**SETUP > SOUNDS** turns all sounds or each group on and off, and selects the
output. Turning something on plays a sample. The shield sounds are off by
default.

| Output | Hardware | Sound |
|---|---|---|
| BUZZER | on the board | one pitch, so the effects differ in rhythm |
| SPEAKER | external speaker on the **SPK** connector | synthesized effects |

The speaker shares its pins with the TF card slot and the wireless header. Set
the function switch on the board to **MIC&SPK**, with the power off.

Nothing sounds during the first 3 seconds after connecting, because the first
data describes the present state and not a change. Leaving the ship or the game
does not count as losing the shields.

## Hardware revisions

LCD, touch, and I2C pins are the same on hardware V1.0 to V1.5. The backlight
controller differs:

| Hardware | Backlight controller | Support |
|---|---|---|
| V1.2 to V1.5 | STC8H1K28 at `0x30`, levels 0 to 245 | full |
| V1.1 | STC8H1K28 at `0x30`, commands `0x05` to `0x10` | full brightness; dimming is not implemented |
| V1.0 | I/O expander | backlight not implemented |

The buzzer and amplifier commands are those of V1.2 and newer (246 to 249), so
sounds are not supported on V1.0 and V1.1.

The pin map is in `main/board.h`, and the backlight commands are in
`main/panel_io.c`.

## Flash a released image

Download `PicoDeck-ED-Display-CrowPanel.bin` from
[GitHub Releases](https://github.com/d3cker/PicoDeck-EDDiscovery/releases) and
write it with esptool (needs Python). `COM6` is an example: see *Ports* in
Device Manager, `USB-SERIAL CH340K`.

```powershell
pip install esptool
python -m esptool --chip esp32s3 --port COM6 --baud 460800 write_flash 0x0 PicoDeck-ED-Display-CrowPanel.bin
```

This erases all settings saved in the panel, including Wi-Fi and the Bluetooth
pairing. If the panel was paired before, remove it from the Bluetooth devices in
Windows and pair it again.

## Build and flash

Windows 10 or 11 x64. Nothing is installed globally; ESP-IDF v5.5.7 and its
tools go to the ignored `.toolchain` directory and need about 5 GB.

```powershell
.\setup-toolchain-esp32.cmd
```

Then build, and flash the panel on its serial port (see *Ports* in Device
Manager, `USB-SERIAL CH340K`):

```powershell
.\PicoDeck-ED-Display-CrowPanel\build.cmd -Port COM6
```

Without `-Port` the script only builds. The result is one image with the
bootloader, partition table, and application:

```text
PicoDeck-ED-Display-CrowPanel\dist\PicoDeck-ED-Display-CrowPanel.bin
```

It can be written to offset `0x0` with any ESP32 flash tool. Doing so also
clears the saved settings, while `build.cmd -Port` keeps them. For Linux, see
*GitHub release workflow* in the [main README](../README.md).

If flashing does not start, hold **BOOT**, press **RESET**, and release
**BOOT**. This CH340K was not reliable above 460800 baud.

## Code structure

`common/websocket_client.c`, `common/eddjson_client.c`, and from
PicoDeck-ED-Display `edd_state.c`, `font5x7.c`, and jsmn are compiled unmodified,
and so are `buttons.c`, `edd_buttons.c`, and `icons.c` from PicoDeck-ED-Keyboard.
`main/compat/` maps the two Pico SDK functions they use to ESP-IDF.

| File | Purpose |
|---|---|
| `main.c` | start-up and the UI loop |
| `dashboard.c` | header, tabs, telemetry pages |
| `keys_page.c` | KEYS page |
| `bt_keyboard.c` | Bluetooth LE keyboard (NimBLE) |
| `setup_ui.c` | SETUP page, network list, keyboard, keypad |
| `net_wifi.c` | Wi-Fi connection, reconnect, scan |
| `host_finder.c` | search for the PC |
| `display.c` | RGB LCD with two frame buffers in PSRAM |
| `panel_io.c` | GT911 touch, backlight, buzzer, and amplifier over I2C |
| `panel_io_fnk0115n.c`, `touch_map.c` | the same for the [Freenove FNK0115N](../PicoDeck-ED-Display-FNK0115N/README.md), and its touch calibration |
| `sound.c` | sound effects for the buzzer and the speaker |
| `teletype.c` | teletype sound used by Info |
| `sound_events.c` | which change of the telemetry makes which sound |
| `theme.c` | color themes |
| `gfx.c` | text, rectangles, and icons |
| `settings.c` | saved settings |
| `console.c` | test console |

The shared WebSocket client uses the raw lwIP API. Its receive callbacks run in
the TCP/IP task of ESP-IDF, so `main.c` holds `LOCK_TCPIP_CORE()` around every
call into it and copies the parsed state before drawing.

Wi-Fi and Bluetooth need the internal memory, so `linker.lf` moves the large
receive buffers to PSRAM. `bt_keyboard.c` also stops NimBLE from asking the PC
for its features: with a Bluetooth 4.0 adapter this could hang the connection.

## Test console

The serial port accepts commands at 115200 baud: `shot`, `tap X Y`,
`json {...}`, `sound N`, `click US`, `key N`, `bt`,
`btdrop`, and `heap`. `tools/screenshot.py` saves the screen as a PNG:

```powershell
.\.toolchain\espressif\python_env\idf5.5_py3.12_env\Scripts\python.exe .\PicoDeck-ED-Display-CrowPanel\tools\screenshot.py COM6 screen.png "tap 80 450"
```

`json` accepts one EDDJSON message, so all pages can be tested without
EDDiscovery.

## Troubleshooting

| Panel shows | Check |
|---|---|
| `CHECK PASSWORD` | the Wi-Fi password |
| `NETWORK NOT FOUND` | the network must be 2.4 GHz; ESP32-S3 has no 5 GHz radio |
| `NO PC FOUND WITH PORT 6502 OPEN` | EDDiscovery is running, its Web Server is enabled, Windows Firewall |
| `RECONNECT` | EDDiscovery is running and its Web Server has started; restart EDDiscovery if another program used port 6502 |
| `KEYBOARD NOT CONNECTED` | Bluetooth is on in Windows; if it stays, remove PicoDeck there and add it again |
| `CONNECTING` below the PC address | the address, Windows Firewall |
