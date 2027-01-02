# PicoDeck-ED-Ship-CrowPanel

**SHIP** is a touch dashboard for the **Elecrow CrowPanel Advance 5.0"**
(ESP32-S3, 800x480). It shares the themes and controls of
[Display](../PicoDeck-ED-Display-CrowPanel/README.md) and
[Info](../PicoDeck-ED-Info-CrowPanel/README.md).
The [Freenove FNK0115N build](../PicoDeck-ED-Ship-FNK0115N/README.md)
uses the same pages with its own hardware drivers.

![Ship overview](../img/ship-overview.png)

## First start

1. Enable the EDDiscovery Web Server on the PC and allow TCP port 6502 on
   your local network. Use English in EDDiscovery for the module fields.
2. On the panel, select **SETUP > WI-FI NETWORK** and connect to a 2.4 GHz
   network that can reach the PC. Use **FIND PC** or enter the **PC ADDRESS**.
3. Wait for **ONLINE** and the module map. The ship is read-only. You can
   inspect modules without changing anything in the game.

## Pages

| Tab | What to look for |
|---|---|
| SHIP | Ship name, current and maximum jump, mass, power plant, fuel, cargo and counts of hardpoints, racks, cabins and seats. Touch the ship to open CORE or a reading to open its page. |
| DRIVE | FSD class and rating, jump range, dry mass, optimal mass, fuel per jump and engineering. Touch **POWER** for generation and rated draw by group. **MODULE** opens the full specification. |
| CORE | Armour, power plant, thrusters, FSD, life support, distributor, sensors and tank. Hull health and rebuy come from the latest matching loadout in the recent journal. |
| BAYS | Cargo racks with capacity, passenger cabins with travel class and seats, then other optional internals. |
| GUNS | Weapon type, class, mount and damage per second. Touch **UTILITY** to see utility modules. |
| SETUP | Wi-Fi, PC, brightness, themes, screen orientation and sounds. |

Touch a module to inspect its specifications, including resistance values
and engineering changes where supplied. Use **PREV** and **NEXT** on long
lists and specifications. Touch the rotating model or **BACK** to return.
The 3D models are original illustrations of equipment types. EDDiscovery
does not send 3D geometry.

## Sound effects

The speaker plays a short effect once when you enter a different section.
SHIP has a flyby, DRIVE a turbine and pressure release, POWER bubbling
coolant, CORE mechanical knocks, BAYS a sliding hatch, GUNS a loading
mechanism and UTILITY radio static. Rapid navigation fades the previous
effect. Opening details and paging use the normal touch click.

Use **SETUP > SOUNDS** to switch effects on or off. GUNS and UTILITY
share a switch. Enabling a switch plays a preview. Alerts remain visible
in the header. Alerts, loadout updates and reconnections are silent.

For full effects on the CrowPanel, connect a speaker, set the hardware
switch to **MIC&SPK** and select **SPEAKER** under **SETUP > SOUNDS**.
The built-in buzzer can only play short patterns of clicks.

![Frame shift drive](../img/ship-drive.png)

## Reading the numbers

- **JUMP NOW**, fuel and cargo come from EDDiscovery's ship status.
- **EST** marks an estimate. SHIP uses the drive's optimal mass, fuel limit
  and fuel constants to solve the jump range equation for current mass.
  The server rounds range, so all values derived from it are approximate.
  Dry mass excludes fuel and cargo. Maximum jump assumes an empty hold
  and fuel for one full jump. Full load uses the full tank and hold.
  Missing inputs, insufficient fuel and detected boosts suppress estimates.
- **RATED DRAW** adds the reported power draws of fitted modules. Actual
  consumption depends on which modules are active. Weapon DPS also sums
  reported values, without modelling heat or distributor limits.
- A dash means a value is unavailable. Some items such as bulkheads have
  a slot number and name only. The cabin count and number of seats refer
  to installed capacity.

![Power budget](../img/ship-power.png)

## Data source

Tested with the EDDiscovery 20.1.1 Web Server. SHIP uses the EDDJSON
WebSocket for status, indicators, up to 400 recent journal entries and
module changes. A request to `/modulemap/image.png` also triggers
`moduledisplayobjects` on all connected WebSockets. The panel combines
the image labels with the matching rectangles and multi-line tooltips.
It asks for the map on connection and after equipment changes, with a
minimum interval of ten seconds during a session.

The image layout and tooltip labels depend on EDDiscovery. If the image
cannot be read, the panel uses the module categories and fields available
in the tooltips. A partial map is marked on SHIP. Clients with small
WebSocket buffers may reconnect when EDDiscovery broadcasts a large map.
All data comes from the PC running EDDiscovery.

## Build and install

Use `PicoDeck-ED-Ship-CrowPanel.bin` for the CrowPanel. See the
[installation guide](../PicoDeck-ED-Display-CrowPanel/README.md) for
USB drivers, flashing released images and firewall settings.

From the repository root with the ESP-IDF toolchain installed, run

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\PicoDeck-ED-Display-CrowPanel\tools\build.ps1 -Project PicoDeck-ED-Ship-CrowPanel
```

Add `-Port COM6` with the correct port number to flash while preserving
settings. Writing the merged binary at address zero erases saved settings.
The [main README](../README.md) describes the Linux release build.

The serial console runs at 115200 baud. It accepts `shot`, `tap X Y`,
`json {...}`, `sound N`, `click US` and `heap`. The latter reports free
memory, frame rate, LCD refresh counters, brightness and the reason for the
last ESP32 reset. SETUP redraws on touch or connection changes and once a
second while idle. The LCD continues to refresh at its normal rate.
Restart after injecting test data.

## Test on a PC

The parser tests use synthetic messages and require only a C11 compiler.
Run them from the repository root on Linux or WSL.

```sh
ship=PicoDeck-ED-Ship-CrowPanel
info=PicoDeck-ED-Info-CrowPanel/main
cc -std=c11 -Wall -Wextra -I"$ship/main" -I"$info" \
    "$ship/tests/ship_test.c" "$ship/main/ship.c" "$info/json.c" \
    -lm -o /tmp/picodeck-ship-checks
/tmp/picodeck-ship-checks
```
