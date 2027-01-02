# PicoDeck-ED-Info-CrowPanel

An animated guide to the star system you are in, for the **Elecrow CrowPanel
Advance 5.0"** (ESP32-S3, 800x480). It is a separate firmware for the same
hardware as [PicoDeck-ED-Display-CrowPanel](../PicoDeck-ED-Display-CrowPanel/README.md):
a panel runs one application at a time. The third application,
[Ship](../PicoDeck-ED-Ship-CrowPanel/README.md), shows your loadout. All three
share the screen style, themes and SETUP.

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
- **New scan:** when you scan a body while the SYSTEM page is open, its data is
  shown for 8 seconds, then the map returns. A nav beacon, which reports all
  bodies at once, only fills the map.
- **New station:** a station or installation that you find is shown the same way, as
  a turning 3D model.
- **Sounds:** a burst of data for a new scan or station, and the clatter of a teletype
  while the facts are typed on arrival. **SETUP > SOUNDS** has a switch for each.

![hyperspace](../img/crowpanel-info-hyperspace.png)

## Pages

| Page | Content |
|---|---|
| SYSTEM | map with the bodies on their orbits; touch one to open it, **TOUR** shows all scanned ones one after the other. Below it the signals: stations, installations, megaships, beacons, carriers, mining sites, conflict zones |
| BODIES | list of stars, planets, moons, and signals; touch a row to open it |
| MATS | materials, rarest first, each with the best body to collect it; the colors show the rarity |
| FORCES | superpower with one of its ships, controlling faction, population, and Powerplay: power, control, reinforcement against undermining, rivals |
| VALUE | what your scans are worth, and what mapping would add |
| SETUP | Wi-Fi, PC, brightness, sounds, themes and screen orientation |

The page of a body has a turning globe that is painted from the scan: type,
temperature, atmosphere, volcanism, axial tilt, and rings change how it looks.
**MATS** and **FACTS** switch between materials and data, **PREV** and **NEXT** go
to the next body, and a touch anywhere else goes back.

![forces](../img/crowpanel-info-forces.png)

![station](../img/crowpanel-info-station.png)

The models are drawn in the style of the game. EDDiscovery does not tell the type of a
station, so every one is a Coriolis.

The map shows the order of the bodies, not their real distances and positions.

## What EDDiscovery does not tell

- The discovery scanner (honk) only counts the bodies. The panel shows the ones it
  knows nothing about as question marks around the map. They turn into planets
  when you scan them: with the FSS scanner, at a nav beacon (all at once), or by
  flying close.
- If the game already knew a system completely, it does not report the bodies again,
  not even in the FSS scanner. The panel notices that from the honk (100%) and
  points to the nav beacon, if there is one.
- Where a station is, and of which type. In a list of several signals it does not
  tell stations from installations. If there are very many signals, it only
  tells their number. Signals that disappear after some minutes are not shown.
- The factions apart from the controlling one are not available.
- Powerplay and population come from the text of the last jump in EDDiscovery's
  journal. They need EDDiscovery in English, and appear after the first jump into
  a system.

## Install

Follow the [Display instructions](../PicoDeck-ED-Display-CrowPanel/README.md)
for first start, Windows Firewall and flashing a released image. Use
`PicoDeck-ED-Info-CrowPanel.bin` for Info.

To build it, install the toolchain once with `setup-toolchain-esp32.cmd`, then:

```powershell
.\PicoDeck-ED-Info-CrowPanel\build.cmd -Port COM6
```

This preserves the panel settings when switching between Display, Info and
Ship. For Linux, see *GitHub release workflow* in the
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
| `globe.c`, `painter.c` | planets and stars, painted in the background |
| `fx.c` | star field, corona, orbits, tunnel |
| `solid.c`, `mesh_build.h` | 3D renderer and mesh building blocks shared with Ship |
| `models.c` | Info models of stations, ships and signals |
| `canvas.c` | draws frames in strips in fast memory |

Drawing into the frame buffer in PSRAM was too slow for animations. `canvas.c`
therefore draws strips of 24 rows in internal memory and copies them by DMA.
Everything that draws is called once per strip and must draw the same each time.
Most pages run at 24 frames per second.

The test console has the commands `shot`, `tap X Y`, `json {...}`, `sound N`, and
`heap`, which also prints the frame rate.
