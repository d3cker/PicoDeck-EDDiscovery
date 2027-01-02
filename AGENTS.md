# AGENTS.md

Firmware in C for small touch displays that show live data of the game Elite
Dangerous. The data comes from the PC program EDDiscovery, over its WebSocket
server (TCP port 6502, subprotocol `EDDJSON`). There is no PC software here.

For users, see [README.md](README.md). Each firmware folder has its own README.
What EDDiscovery offers and how to ask for it is described in
[EDDiscovery: the data source](#eddiscovery-the-data-source).

## Eight images from five code bases

| Folder = image name | Chip | Code |
|---|---|---|
| `PicoDeck-ED-Display` | RP2040, Pico SDK 2.2.0 | own `src/` |
| `PicoDeck-ED-Keyboard` | RP2040, Pico SDK 2.2.0 | own `src/` |
| `PicoDeck-ED-Display-CrowPanel` | ESP32-S3, ESP-IDF 5.5.7 | own `main/` |
| `PicoDeck-ED-Info-CrowPanel` | ESP32-S3, ESP-IDF 5.5.7 | own `main/`, plus drivers, Wi-Fi, SETUP, and sounds from `PicoDeck-ED-Display-CrowPanel/main` |
| `PicoDeck-ED-Ship-CrowPanel` | ESP32-S3, ESP-IDF 5.5.7 | own `main/`, plus the panel drivers and SETUP from Display and the strip renderer, 3D engine and JSON reader from Info |
| `PicoDeck-ED-Display-FNK0115N` | ESP32-S3 | none, builds the CrowPanel folder with `PANEL_FNK0115N` |
| `PicoDeck-ED-Info-FNK0115N` | ESP32-S3 | none, same |
| `PicoDeck-ED-Ship-FNK0115N` | ESP32-S3 | none, same |

Code is shared across folders, so **a change in one place can affect up to eight
images**. Build all that are affected:

| Changed | Build |
|---|---|
| `common/websocket_client.*`, `common/eddjson_client.*` | all eight |
| other files in `common/` | both Pico images |
| `PicoDeck-ED-Display/src/edd_state.*`, `third_party/jsmn` | Pico Display, both Display panels |
| `PicoDeck-ED-Display/src/font5x7.*` | Pico Display, all six panels |
| `PicoDeck-ED-Keyboard/src/buttons.*`, `edd_buttons.*`, `assets/icons.*` | Pico Keyboard, both Display panels |
| `PicoDeck-ED-Display-CrowPanel/main/` | all six panels |
| `PicoDeck-ED-Info-CrowPanel/main/` | both Info panels, also both Ship panels for canvas, fx, fx_memory, solid, models.h, mesh_build.h, no_keyboard or json |
| `PicoDeck-ED-Ship-CrowPanel/main/` | both Ship panels |

## Build

The toolchains are portable and live in `.toolchain/` (Windows) or
`.toolchain-linux/`. Nothing needs to be installed system-wide. If they are
missing, the setup scripts download them, several GB for ESP-IDF.

Call the `.ps1` scripts. The `.cmd` files are for double-clicking and wait for a
key at the end. Run these from the repository root:

```powershell
# Once
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\setup-toolchain.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\setup-toolchain-esp32.ps1

# Both Pico images, or one
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\build-all.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\PicoDeck-ED-Display\tools\build.ps1

# All six panel images use this script
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\PicoDeck-ED-Display-CrowPanel\tools\build.ps1 -Project PicoDeck-ED-Info-CrowPanel
```

The images are written to `dist/` in the firmware folder; `build-all.ps1` also
copies the Pico images to `dist/` in the root. On Linux, use `tools/*-linux.sh`.

After a change of `sdkconfig.defaults`, delete `build/sdkconfig` in the firmware
folder, otherwise the old values stay in use.

## Flash

Flash only when asked, and make sure it is the right device: several may be
connected, and COM port numbers change.

- **Panels:** add `-Port COM6` to the build command. This keeps the saved
  settings. Writing the merged `.bin` to address 0 erases Wi-Fi and pairing.
- **Pico:** hold BOOTSEL while connecting USB, then copy the `.uf2` to the
  `RPI-RP2` drive. Only a person can do this. On Keyboard, holding SYSTEM MAP for
  6 seconds does the same.
- The image must match the board. With the image for the other panel, the screen
  stays dark.

## Test

A successful build is the minimum. Say clearly what was not tried on hardware.
For Ship, see the [synthetic parser tests](PicoDeck-ED-Ship-CrowPanel/README.md#test-on-a-pc).

The panels have a test console on the serial port (115200 baud): `shot`,
`tap X Y`, `json {...}`, `sound N`, `click US`, and `heap`; only on Display also
`key N`, `bt`, and `btdrop`. This saves the screen as a PNG, after optional commands:

```powershell
.\.toolchain\espressif\python_env\idf5.5_py3.12_env\Scripts\python.exe .\PicoDeck-ED-Display-CrowPanel\tools\screenshot.py COM6 screen.png "tap 80 450"
```

- Look at the screenshot after every visual change, on each page it affects, and
  with long names and lists as well.
- `json` feeds in one EDDJSON message, so EDDiscovery is not needed. **Restart the
  panel afterwards**, or the user sees made-up data.
- `key N` presses a real key on the paired PC. Do not use it while the game runs.
- On Info and Ship, `heap` also prints the frame rate. Most animated pages run
  at about 24 fps, or 18.5 fps on Ship on Freenove with the 16 MHz pixel clock.
- In the Info firmware, `system_info.c`, `json.c`, `ui.c`, `fx.c`, `globe.c`,
  `solid.c`, and `models.c` do not use ESP-IDF, so they can be compiled and tested
  on a PC. Keep it that way.

Recorded EDDJSON messages contain the commander name and journal of the player.
Do not commit them.

## EDDiscovery: the data source

Everything on the screens comes from here. EDDiscovery reads the journal and
status files of the game and offers the result through its Web Server, which the
user has to enable. There is no official API document. This chapter is based on the
last public server source (release 20.0.1, `EDDiscovery/WebServer/` in
[EDDiscovery/EDDiscovery](https://github.com/EDDiscovery/EDDiscovery)) and was
compared with the answers of a running 20.1.1. Other versions may differ, so
treat every field as optional.

### Connection

- WebSocket at `ws://<PC>:6502/`, and the subprotocol must be `EDDJSON`. No login, no
  encryption.
- Send one JSON object as text. `requesttype` selects the question. The answer has
  `responsetype` as its first member, and it is not always the same word.
- An unknown `requesttype` gets **no answer at all**, not an error.
- EDDiscovery also sends messages without being asked, to all clients. An answer is
  therefore not always the next message: check `responsetype`.
- The JSON contains line breaks and indentation. Members may be `null`.
- `entry` and `start` are row numbers in the history of EDDiscovery. **Always send
  `-1`, the latest row.** If it is missing, you get row 0, the oldest one. Older rows
  are useful for tests: they give the state of that moment.
- With an empty history, `entry` or `firstrow` is `-1`, and the data is missing.
- Answers are built in the user interface thread of EDDiscovery. Do not ask in a
  fast loop. The firmware asks every 10 seconds at most, apart from changes.

In the firmware, use `eddjson_client.c`: `initial_requests` are sent after every
connect, `periodic_request` at an interval, and every complete message goes to the
callback. A message larger than `WEBSOCKET_CLIENT_RX_CAPACITY` breaks the connection:

| Image | Limit | Requests |
|---|---|---|
| Pico Keyboard | 8 KiB | `indicator` |
| Pico Display, Display panels | 32 KiB | `status`, `indicator`, `journal` with 50 rows |
| Info panels | 1 MiB | the same with 400 rows, `scandata` |
| Ship panels | 256 KiB | `status`, `indicator`, `journal` with 400 rows and the module map over HTTP |

To look at a real answer on the PC, without any extra software:

```powershell
$ws = New-Object Net.WebSockets.ClientWebSocket
$ws.Options.AddSubProtocol('EDDJSON')
$none = [Threading.CancellationToken]::None
$ws.ConnectAsync('ws://localhost:6502/', $none).Wait()
$request = '{"requesttype":"status","entry":-1}'
$ws.SendAsync([Text.Encoding]::UTF8.GetBytes($request), 'Text', $true, $none).Wait()
$buffer = New-Object byte[] 65536
$answer = New-Object IO.MemoryStream
do {
    $part = $ws.ReceiveAsync($buffer, $none).Result
    $answer.Write($buffer, 0, $part.Count)
} until ($part.EndOfMessage)
[Text.Encoding]::UTF8.GetString($answer.ToArray())
```

### Requests

| `requesttype` | Other members | `responsetype` | Content | Typical size |
|---|---|---|---|---|
| `status` | `entry` | `status` | system, ship, station, commander | 1.5 KB |
| `indicator` | | `indicator` | switches and live state of the ship | 1.5 KB |
| `journal` | `start`, `length` | `journalrequest` | game events as text, newest first | 200 bytes per row |
| `scandata` | `entry`, `edsm`, `spansh` | `scandata` | all known bodies of the system | 5 KB per scanned body |
| `missions` | `entry` | `missionslist` | missions | 0.5 KB per mission |
| `texts` | `entry`, `length` | `texts` | chat messages | |
| `presskey` | `key`, ... | `presskey` | **presses a key in the game** | |

- Leave `edsm` and `spansh` out or send `false`. `true` makes EDDiscovery fetch data
  from the web, which this project does not want.
- **Do not use `presskey`**, not even for a test. The keyboards are real USB or
  Bluetooth keyboards on purpose.

### Messages without a request

| `responsetype` | When | Content |
|---|---|---|
| `journalpush` | every new event | like `journalrequest`, one row |
| `status` | every new event | the full status |
| `indicatorpush` | a switch or state of the ship changed | like `indicator` |
| `genericui` | route target, music, attack | see below |
| `scandatachanged` | new scan, signal, or mapped body | nothing; ask for `scandata` |
| `moduleschanged` | equipment changed | Ship requests the module map again |
| `moduledisplayobjects` | HTTP request for the module map | rectangles and multi-line tooltips broadcast to all clients |
| `textspush`, `missionschanged`, `systemmapchanged` | | not used here |
| `journalrefresh` | the history was loaded again, e.g. another commander | 50 rows, followed by `status` |

- A discovery scan causes dozens of `scandatachanged` within seconds. Collect them;
  the Info firmware asks once per 1.5 s at most.
- `genericui` has `data.EventTypeID` and `data.EventTimeUTC`. Important are
  `FSDTarget`, with `data.FSDTarget.StarSystem`, `.StarClass`, and
  `.RemainingJumpsInRoute`, and `NavRouteClear`. Others are `Music`, `UnderAttack`,
  and `ShipTargeted`.
- `genericui` is never repeated. After a new connection, recover the route from the
  journal, as `edd_state.c` does.

### `status`

| Member | Meaning |
|---|---|
| `SystemData` | `System`, `SystemAddress`, `PosX`, `PosY`, `PosZ` (light years), `VisitCount` |
| `EDDB` | the controlling faction and the system: `Faction`, `State`, `Allegiance`, `Gov`, `Economy`, `Security`. Only the name is from EDDB, the data is from the journal |
| `Ship` | `Ship` (type and name), `Fuel`, `TankSize` (t), `Range` (`"35,04ly"`), `Cargo` (`"0/48"`), and the number of `Materials`, `Data`, `MicroResources` |
| `Travel` | `Dist`, `Jumps`, `Time` of a trip started in EDDiscovery, otherwise empty |
| `Bodyname`, `Bodytype`, `BodyApproached` | where the player is |
| `StationName`, `StationType`, `StationFaction` | set at a station, otherwise `null` or `Unknown`; the faction can be `null` at a station, too |
| `SolDist`, `HomeDist` | light years, `"-"` if unknown |
| `Commander`, `Credits`, `GameMode`, `Group`, `Wanted` | the player |
| `Mode` | `Docked`, `NormalSpace`, `Supercruise`, `Landed`, `SRV`, `Fighter`, `OnFootPlanet`, ...; also with the prefixes `Taxi`, `DropShip`, and `Multicrew` |
| `IsDocked`, `OnFoot`, `IsLandedInShipOrSRV` | the same as true or false |
| `InFSDJumpSequence`, `FSDJumpNextSystemName` | the target while jumping, otherwise `null`. `null` does not mean that the route was cleared |

The number of jumps left is **not** in here, only in `genericui` and the journal.

### `indicator`

- True or false: `Docked`, `Landed`, `LandingGear`, `ShieldsUp`, `Supercruise`,
  `HardpointsDeployed`, `InWing`, `Lights`, `NightVision`, `CargoScoopDeployed`,
  `SilentRunning`, `ScoopingFuel`, `FlightAssist`, `FsdMassLocked`, `FsdCharging`,
  `FsdCooldown`, `FsdJump` (in the hyperspace tunnel), `LowFuel`, `OverHeating`,
  `IsInDanger`, `BeingInterdicted`, `HUDInAnalysisMode`, `GlideMode`,
  `SrvHandbrake`, `SrvTurret`, `SrvUnderShip`, `SrvDriveAssist`, `SrvHighBeam`,
  `AimDownSight`, `BreathableAtmosphere`.
- `GUIFocus`: the open panel. `NoFocus`, `SystemPanel`, `TargetPanel`, `CommsPanel`,
  `RolePanel`, `StationServices`, `GalaxyMap`, `SystemMap`, `Orrey` (spelled like
  this), `FSSMode`, `SAAMode`, `Codex`.
- `ShipType`: `None`, `MainShip`, `SRV`, `Fighter`, `OnFoot`. `Mode` is more detailed,
  e.g. `MainShipSupercruise`, and has other values than `Mode` in `status`.
- `Pips`: systems, engines, weapons. Only valid if `ValidPips` is true.
- `Position`: latitude, longitude, altitude, heading. Check `ValidPosition`,
  `ValidAltitude`, and `ValidHeading`.
- `LegalState`, `BodyName`, `Firegroup`, and on foot `Oxygen`, `Health`, `Temperature`,
  `Gravity`, `SelectedWeaponLocalised`.
- When the game is not running, `ShipType` is `None`, and numbers have impossible
  values such as `-1`, `-999999`, or `-1.79e308`. Never draw them. Right after the
  start of EDDiscovery, all members except `ShipType` are missing.

### `journal`

`rows` is an array of arrays with five texts: event type, time in UTC (ISO 8601),
summary, details, and the note of the user. Newest first. The type is the name of the
game event with `Journal.` in front.

There are **no separate fields**, only the texts that EDDiscovery shows in its
table. This is the only source for some information:

| Event | Details (example) |
|---|---|
| `FSDJump` | `7,22 ly, Fuel used: 0,11 t, ..., Faction: ..., Population: 351793`, then `Power: ...`, `Power play State: Exploited`, `Power play Powers: A, B`, `Power Control Progress: 0,125195`, `Power Reinforcement: 43619`, `Power Undermining: 0`. Summary: `Jump to Njikan` |
| `StartJump` | `Hyperspace To Njikan, Orange K class star`, or `Supercruise` |
| `NavRoute` | `3Jumps, K⇒M⇒G⇒K: System A, System B, Destination`. Long routes have `..` in the middle |
| `NavRouteClear` | the route was deleted |
| `FSSDiscoveryScan` (honk) | `Progress: 37,3%, Bodies: 42, Others: 26, @ Njikan` |
| `FSSAllBodiesFound` | `12 @ Njikan` |
| `FSSSignalDiscovered` | `Detected 3 signals, Port A, Nav Beacon, Resource Extraction Site [High]`, or a single signal; may start with `@ System: ` |
| `FSSBodySignals` | `Biological: 4, Planetary Mining Location: 13, @ Njikan A 4` |
| `NavBeaconScan` | `Bodies: 32` |
| `Scan` | short text about one body; `scandata` has more |
| `Docked`, `SupercruiseExit`, `ApproachBody`, `ApproachSettlement`, `FuelScoop`, ... | |

- The texts depend on the language of EDDiscovery. The firmware expects English.
- The details can contain line breaks. Names can contain commas, so a value ends at
  the last comma before the next label, see `labeled()` in `system_info.c`.
- Some signals arrive **before** the `FSDJump` of the same system.
- Rows from before the last `FSDJump` belong to another system. Do not mix them.

### `scandata`

`Count` and `Bodies`. Each body has `NodeType`, `FullName` (usually without the name of
the system: `AB 4 d`), `BodyID`, and `Scan`.

- `NodeType`: `Star`, `Planet` (also moons), `Barycentre`, `StellarRing`,
  `PlanetaryRing`, `AsteroidCluster`, and others. Only the first two are places to
  visit.
- `Scan` is `null` if the body is known but not scanned. Bodies that were only counted
  by the honk are not in the list at all.
- `BodyID` is unique for stars and planets, but rings can share a negative number.
- The answer is about the system of the latest row. Right after a jump, that may
  still be the previous system.

`Scan` has about 130 members. Members that start with `n` are `null` if unknown.

| Topic | Members of `Scan` |
|---|---|
| Identity | `BodyName`, `BodyID`, `StarSystem`, `IsStar`, `IsPlanet`, `IsMainStar`, `Parents` (nearest first, with `Type` and `BodyID`) |
| Distance | `DistanceFromArrivalLS` (light seconds) |
| Star | `StarType` (`K`, `TTS`, `H`), `StarTypeText`, `StarClassification` (`K0V`), `nStellarMass` (Suns), `nAge` (million years), `nRadiusSols` |
| Planet | `PlanetClass` (`Icy Body`), `PlanetTypeText`, `TerraformState`, `nMassEM` (Earths), `nRadiusKM`, `nSurfaceGravityG`, `nSurfaceTemperature` (K), `nSurfacePressure` (Pa), `nLandable`, `nTidalLock` |
| Air and volcanism | `AtmosphereTranslated`, `AtmosphereComposition`, `VolcanismTranslated` |
| Orbit | `nSemiMajorAxisAU`, `nEccentricity`, `nOrbitalInclination`, `nOrbitalPeriodDays`, `nRotationPeriodDays` (negative: turns backwards), `nAxialTiltDeg` |
| Materials | `Materials`: object with the English name in lower case and percent, e.g. `"iron": 11.78` |
| Rings | `Rings`: `Name`, `RingClassID`, `InnerRad`, `OuterRad` (m), `MassMT`; `ReserveLevel` |
| Signals | `Signals`: `Type`, `Type_Localised`, `Count`; `Genuses` after mapping; `Organics` |
| Settlements | `SurfaceFeatures`, only those the player came close to |
| Discovery | `WasDiscovered`, `WasMapped`, `WasFootfalled` (by anyone before), `Mapped` (by this player) |
| Value | `EstimatedValue` (now), `MaximumEstimatedValue` (with mapping), in credits |

### Number and text formats

- JSON numbers always have a decimal point. **Numbers inside of texts follow the
  settings of Windows**: `"259,48"` on a Polish PC, `"259.48"` on an English one, and
  possibly a no-break space in thousands. `PosX`, `PosY`, `PosZ`, `Fuel`, and `TankSize`
  always have a point. Accept both.
- Many numbers of `status` are texts, e.g. `"Credits":"1234"`.
- The texts are UTF-8 and contain characters such as `⇒` and `°`. `font5x7.c` has no
  glyphs for them.

### What is not available

- The other factions of a system, and their influence.
- Where a station orbits, its type before docking, and market prices.
- Bodies that the player never scanned. In a system that the game already knows
  completely, it does not report them again; a scan of the nav beacon helps.
- The list of materials or commodities in the hold. Ship uses
  `/modulemap/image.png?textcolor=white&font=Arial&width=1280` for the names
  of fitted modules. Their classes and stats come in the separate WebSocket
  message `moduledisplayobjects`. This was tested with 20.1.1. Requesting this
  image or the system map (`/systemmap/`) sends a message to all connected devices.

If you need something new, first look at real answers with the script above, then
check in the journal whether the game reports it at all.

## Rules that are easy to break

**Shared client (`common/`)**
- `websocket_client.c` and `eddjson_client.c` run on both chips. From the Pico SDK
  they may use only `time_us_64()` and `get_rand_32()`, which
  `PicoDeck-ED-Display-CrowPanel/main/compat/` provides on the ESP32-S3.
- They use the raw lwIP API. On the ESP32-S3, hold `LOCK_TCPIP_CORE()` around every
  call into them. Their callbacks run in the TCP/IP task, so do not draw there.
- Do not add `common/` to the include path of a panel: its `lwipopts.h` is for the
  Pico and would replace the one of ESP-IDF.

**Pico**
- The USB networks must stay different: Display `192.168.7.0/24`, Keyboard
  `192.168.8.0/24`. No gateway and no DNS, or the PC may lose Internet access.
- `__wrap_tud_control_xfer()` in `net_usb.c` is needed: without it, Windows does not
  start the network adapter (code 10) since the update KB5124008. Remove it only
  together with an update to a TinyUSB that reports divisors of 4 by itself.
- Do not fix things inside `.toolchain/`. It is not in the repository, so neither
  users nor the release build would get the fix.

**Panels**
- Internal memory is scarce, and Wi-Fi and Bluetooth need it. Put large buffers
  into PSRAM; for static ones, add the file to `linker.lf`.
- Info and Ship draw frames in strips of 24 rows. Drawing functions are called once per
  strip and must draw the same each time: no state changes, no random numbers.
- Differences between the boards belong in `board.h`, `panel_io*.c`, and
  `touch_map.c`, not in the pages.
- On the Freenove, keep `LCD_DRIVE_CAPABILITY` and `WIFI_NARROW_CHANNEL`. Without
  them, the signals of the LCD disturb Wi-Fi so much that the connection drops.
- Ship also limits Wi-Fi transmit power on the Freenove. Check the physical
  screen during 3D animation as a screenshot cannot show LCD synchronization.
- On the Freenove, I2S must keep running without a sound, or the speaker makes noise.

**Behavior that was decided on purpose**
- EDDiscovery is the only source of data. Do not add Spansh, EDSM, or other online
  services. If EDDiscovery does not tell something, show that it is unknown; do not
  guess.
- Info shows a newly scanned body only briefly and then returns to the map. The
  tour starts only when TOUR is touched.
- White text stays white in every color theme.
- No jokes or filler texts on the screens.

## Style

- C11, 4 spaces, lines of about 80 characters, `snake_case`, and `s_` for static
  variables. Builds use `-Wall -Wextra`; do not add warnings.
- Comments explain why, in simple English. All texts in the repository and on the
  screens are in English.
- Line endings are set in `.gitattributes`: LF for C, Markdown, and shell scripts,
  CRLF for `.cmd` and `.ps1`.
- `PicoDeck-ED-Keyboard/assets/icons.c` is generated by
  `PicoDeck-ED-Keyboard/tools/generate-icons.ps1`. Do not edit it by hand.
- Update the README of the firmware when its behavior changes. Put pictures into
  `img/`, not on other servers, and only with a license that allows it. List
  third-party material in `THIRD_PARTY_NOTICES.md`.

## Git and releases

- Work on a branch from the current `origin/master`; fetch first. Changes reach
  `master` through pull requests, which the owner merges.
- Commit, push, or publish only when asked. Never commit build output,
  toolchains, or Wi-Fi credentials.
- The owner starts a release by hand on GitHub (`.github/workflows/release.yml`).
  It builds all eight images on Linux. A new image must be added there, in
  `tools/build-crowpanel-linux.sh` or `tools/build-all-linux.sh`, and in the README.
