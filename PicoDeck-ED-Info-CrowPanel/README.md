# PicoDeck-ED-Info-CrowPanel

An animated guide to the star system you are in, for the **Elecrow CrowPanel
Advance 5.0"** (ESP32-S3, 800x480). It is a separate firmware for the same
hardware as [PicoDeck-ED-Display-CrowPanel](../PicoDeck-ED-Display-CrowPanel/README.md):
a panel runs one of the two at a time. Look, themes, and SETUP are the same.

![system map](../img/crowpanel-info-system.png)

![planet](../img/crowpanel-info-planet.png)

All data comes from the EDDiscovery Web Server on your PC, and only from there.
The panel does not contact any other service, and does not ask EDDiscovery to
look up bodies on the web.

## What it does by itself

- **Hyperspace:** during a jump the screen becomes a tunnel in the colors of the
  target star, with its name and class, and whether you can scoop fuel there.
- **Arrival:** the star appears with the first facts about the system. If nobody
  scanned it before you, it says **FIRST DISCOVERY!**
- **Tour:** after a minute without a touch on the SYSTEM page, it shows all
  scanned bodies one after the other.
- The ship's computer has a comment on everything. Do not take it personally.

![hyperspace](../img/crowpanel-info-hyperspace.png)

## Pages

| Page | Content |
|---|---|
| SYSTEM | map with the bodies on their orbits; touch one to open it, or **TOUR** |
| BODIES | list of stars, planets, and moons; touch a row to open it |
| MATS | materials, rarest first, each with the best body to collect it |
| FORCES | controlling faction, population, and Powerplay: power, control, reinforcement against undermining, rivals |
| VALUE | what your scans are worth, and what mapping would add |
| SETUP | as on the other firmware: Wi-Fi, PC, brightness, sounds, themes, upside down |

The page of a body has a turning globe that is painted from the scan: type,
temperature, atmosphere, volcanism, axial tilt, and rings change how it looks.
**MATS** and **FACTS** switch between materials and data, **PREV** and **NEXT** go
to the next body, and a touch anywhere else goes back.

![forces](../img/crowpanel-info-forces.png)

The map shows the order of the bodies, not their real distances and positions.

## What EDDiscovery does not tell

- Only bodies that you scanned are known. Use the discovery scanner after a jump.
- The factions apart from the controlling one are not available.
- Powerplay and population come from the text of the last jump in EDDiscovery's
  journal. They need EDDiscovery in English, and appear after the first jump into
  a system.

## Install

First start, Windows Firewall, and flashing a released image work as described
for [the other firmware](../PicoDeck-ED-Display-CrowPanel/README.md); use
`PicoDeck-ED-Info-CrowPanel.bin`.

To build it, install the toolchain once with `setup-toolchain-esp32.cmd`, then:

```powershell
.\PicoDeck-ED-Info-CrowPanel\build.cmd -Port COM6
```

This keeps the settings in the panel, also when you change from one firmware to
the other. For Linux, see *GitHub release workflow* in the
[main README](../README.md).

## Code structure

Wi-Fi, SETUP, themes, text, sounds, and the drivers are compiled from
`PicoDeck-ED-Display-CrowPanel/main`, the EDDJSON client from `common`.

| File | Purpose |
|---|---|
| `main.c` | start-up and the UI loop |
| `messages.c` | connection and requests to EDDiscovery |
| `system_info.c`, `json.c` | what is known about the star system |
| `ui.c` | pages, hyperspace, and arrival |
| `quips.c` | comments of the ship's computer |
| `globe.c`, `painter.c` | planets and stars, painted in the background |
| `fx.c` | star field, corona, orbits, tunnel |
| `canvas.c` | draws frames in strips in fast memory |

Drawing into the frame buffer in PSRAM was too slow for animations. `canvas.c`
therefore draws strips of 24 rows in internal memory and copies them by DMA.
Everything that draws is called once per strip and must draw the same each time.
Most pages run at 24 frames per second.

The test console has the commands `shot`, `tap X Y`, `json {...}`, `sound N`, and
`heap`, which also prints the frame rate.
