# PicoDeck-EDDiscovery

PicoDeck shows live data from **Elite Dangerous** on a small touch screen beside
your PC, and is a touch keyboard for the functions of your ship. It is derived from
the ideas in the original
[EDDPiDeck](https://github.com/d3cker/EDDPiDeck/tree/devel).

> **EDDiscovery is required**, for both hardware versions. All firmware images get
> their data from the EDDiscovery Web Server over the `EDDJSON` WebSocket.
> SHIP also reads module names from the same server's HTTP module map.
> Without it, the keyboards still send key presses, but do not show the state of
> the ship, and the other pages have no useful data.

## Choose your hardware

There are two separate versions. You need only one of them.

| | 5" touch panel | Raspberry Pi Pico |
|---|:---:|:---:|
| | <img src="img/board-crowpanel.png" width="330" alt="5 inch touch panel"> | <img src="img/picodeck.jpg" width="430" alt="two Raspberry Pi Pico devices"> |
| Devices | one panel per application | a display and a keyboard |
| Screen | 5", 800x480 | 3.5", 480x320 each |
| Connection to the PC | Wi-Fi for data, Bluetooth for the Display keyboard | USB |
| Chip | ESP32-S3 | RP2040 |
| Animated star system guide | yes | no |
| Ship loadout and module details | yes | no |
| Read on | **[Part 1: 5" touch panels](#part-1-5-touch-panels-esp32-s3)** | **[Part 2: Raspberry Pi Pico](#part-2-raspberry-pi-pico-rp2040)** |

## EDDiscovery setup (both versions)

1. Install and start [EDDiscovery](https://github.com/EDDiscovery/EDDiscovery).
2. In EDDiscovery, enable its **Web Server**.
3. Set the Web Server port to `6502`.
4. Keep EDDiscovery running while you use PicoDeck.
5. When Windows Firewall prompts for EDDiscovery, allow it: for a touch panel on
   your home network, for the Pico on the profile of its USB adapters.
6. If no prompt appears and PicoDeck cannot connect, allow TCP port `6502` in
   Windows Firewall. For the touch panels there is a
   [ready command](PicoDeck-ED-Display-CrowPanel/README.md#windows-firewall).

The Pico version was tested with an EDDiscovery executable that reported product
version `19.1.8.0+Release_18.1.5_Real-401-gcf55b4e54`, the touch panels with 20.1.1. The protocol fields used by the
firmware are intentionally parsed defensively, but other EDDiscovery versions
may expose different fields or event timing.

---

## Part 1: 5" touch panels (ESP32-S3)

Both models run Display, Info or Ship. All three applications receive data
over Wi-Fi. Display also provides a Bluetooth keyboard.

| | [Elecrow CrowPanel Advance 5.0"](https://www.elecrow.com/crowpanel-advance-5-0-hmi-esp32-ai-display-800x480-ips-artificial-intelligent-touch-screen.html) | [Freenove FNK0115N 5.0"](https://github.com/Freenove/Freenove_ESP32_S3_Display_FNK0115) |
|---|:---:|:---:|
| | <img src="img/board-crowpanel.png" width="330" alt="Elecrow CrowPanel Advance 5.0"> | <img src="img/board-fnk0115n.png" width="330" alt="Freenove FNK0115N"> |
| Screen | 800x480 IPS, wide viewing angle | 800x480 TN, narrow viewing angle |
| Touch | capacitive, a light touch is enough | resistive, press with a fingernail or a pen |
| Sound | buzzer on the board, or a speaker | speaker |
| Telemetry and keyboard | [PicoDeck-ED-Display-CrowPanel](PicoDeck-ED-Display-CrowPanel/README.md) | [PicoDeck-ED-Display-FNK0115N](PicoDeck-ED-Display-FNK0115N/README.md) |
| Star system guide | [PicoDeck-ED-Info-CrowPanel](PicoDeck-ED-Info-CrowPanel/README.md) | [PicoDeck-ED-Info-FNK0115N](PicoDeck-ED-Info-FNK0115N/README.md) |
| Ship loadout | [PicoDeck-ED-Ship-CrowPanel](PicoDeck-ED-Ship-CrowPanel/README.md) | [PicoDeck-ED-Ship-FNK0115N](PicoDeck-ED-Ship-FNK0115N/README.md) |

<sub>CrowPanel: own drawing. FNK0115N: photo by Freenove with our screen added,
[CC BY-NC-SA 3.0](https://creativecommons.org/licenses/by-nc-sa/3.0/).</sub>

Each panel runs one application at a time. Choose the image that matches
both the board and the application.

| Telemetry and keyboard | Star system guide | Ship loadout |
|:---:|:---:|:---:|
| ![keyboard page](img/crowpanel-keys.png) | ![planet page](img/crowpanel-info-planet.png) | ![ship overview](img/ship-overview.png) |
| Route, ship, warnings and a Bluetooth keyboard with 24 buttons. | Animated system map with planets, materials, stations, Powerplay and scan values. | Current ship, drive, mass, power, armour, cargo racks, cabins and weapons with rotating 3D models. |

SHIP plays [section effects](PicoDeck-ED-Ship-CrowPanel/README.md#sound-effects)
when you change pages. Its warnings are visual only.

USB provides power, flashing and access to the test console. Follow the
links in the board table for installation and build instructions.

---

## Part 2: Raspberry Pi Pico (RP2040)

![picodeck](img/picodeck.jpg)

**Everything in this part is only about the Raspberry Pi Pico**, not about the 5"
touch panels. This version has two devices, a display and a keyboard. Both run as
native RP2040 firmware and communicate with the gaming PC over USB. You can also use
only one of them.

### What the two Pico devices do

| | PicoDeck-ED-Display | PicoDeck-ED-Keyboard |
|---|---|---|
| | ![telemetry](img/display.jpg) | ![keyboard](img/keys.jpg)|
| Primary purpose | Show route, ship, system, commander, and warning data | Send 24 configurable Elite Dangerous keyboard commands |
| Original hardware | Waveshare Pico-Eval-Board | Waveshare Pico-ResTouch-LCD-3.5 |
| Display | 3.5-inch, 480x320, ILI9488 | 3.5-inch, 480x320, ILI9488 |
| Touch | XPT2046 interrupt; touch anywhere changes page | Full XPT2046 coordinate input for the 6x4 button grid |
| Extra input | Eval Board `KEY1` also changes page | Touch buttons; long-press SYSTEM MAP enters BOOTSEL |
| USB functions | CDC-NCM network adapter | HID keyboard plus CDC-NCM network adapter |
| EDDiscovery data | Status, indicators, generic UI events, and recent journal rows | Indicator state and GUI focus |
| USB subnet | `192.168.7.0/24` | `192.168.8.0/24` |

The firmware images are not interchangeable by function. Flash the **Display**
firmware when you want telemetry pages and flash the **Keyboard** firmware when
you want HID controls, regardless of which compatible Waveshare screen carrier
you physically use.

**Both Pico firmware builds work with either supported Waveshare LCD model. You can
use the same LCD model for both devices; two different display models are not
required.**

### Pico hardware used for development

- Two classic **Raspberry Pi Pico RP2040** boards. Pico W, Pico 2, and Pico 2 W
  were not build or hardware targets.
- One [Waveshare Pico-Eval-Board](https://www.waveshare.com/wiki/Pico-Eval-Board).
  It integrates a 3.5-inch 480x320 ILI9488 resistive-touch display, an XPT2046
  touch controller, `KEY1`, a CP2102 USB-to-UART connector, and other evaluation
  peripherals.
- One [Waveshare Pico-ResTouch-LCD-3.5](https://www.waveshare.com/wiki/Pico-ResTouch-LCD-3.5).
  It is a compact Pico display carrier with a 480x320 ILI9488 panel, XPT2046
  resistive touch, programmable backlight, and microSD slot.
- Two USB data cables, one from each Pico's **native USB connector** to the
  Windows gaming PC.
- A Windows 11 x64 gaming PC running Elite Dangerous and EDDiscovery.

### First-time installation of the Picos

Download the ready-to-flash UF2 files from [GitHub Releases](https://github.com/d3cker/PicoDeck-EDDiscovery/releases),
or build them yourself using the Windows or Linux instructions below. Flash the
correct UF2 to each Pico:

1. Disconnect the Pico's native USB cable.
2. Hold the Pico's **BOOTSEL** button.
3. Reconnect the native USB cable while holding BOOTSEL.
4. Release BOOTSEL when the `RPI-RP2` drive appears.
5. Copy the appropriate UF2 file onto `RPI-RP2`.
6. The drive disappears and the Pico reboots automatically.
7. Wait for Windows to install the WINNCM adapter. The keyboard also installs a
   standard HID keyboard interface.
8. Confirm that Windows receives `192.168.7.2` for Display or `192.168.8.2` for
   Keyboard. Leave gateway and DNS blank.

Always use the Pico's native USB port for network operation. On the Eval Board,
the second micro-USB connector is attached to a CP2102 UART bridge; it may power
the board but cannot carry the CDC-NCM interface.

### How the USB network of the Picos works

There is no Ethernet PHY, Ethernet cable, Wi-Fi radio, router, Internet service,
or serial telemetry bridge in either device. TinyUSB makes each Pico appear to
Windows as a **CDC-NCM USB network adapter**. lwIP runs a small IPv4 and TCP
stack directly on the RP2040.

Each Pico is the DHCP server for its own point-to-point USB link:

| Device | Pico/lwIP address | Windows address | Mask | Gateway | DNS |
|---|---:|---:|---:|---:|---:|
| Display | `192.168.7.1` | `192.168.7.2` | `/24` | none | none |
| Keyboard | `192.168.8.1` | `192.168.8.2` | `/24` | none | none |

The two different subnets are deliberate. If both adapters used identical
addresses, Windows would have duplicate connected routes and could send replies
through the wrong USB interface. The absence of a gateway and DNS server is
also deliberate: Windows must continue using the normal LAN/Wi-Fi adapter for
Internet access.

The data flow is:

```text
Elite Dangerous journal/status
            |
            v
EDDiscovery Web Server on Windows, TCP 6502
            ^
            | EDDJSON WebSocket over IPv4
            |
Windows WINNCM USB adapter <==== native Pico USB cable ====> TinyUSB + lwIP
```

The Pico initiates the TCP connection to the Windows-side address. Nothing is
forwarded to the Internet and Windows Internet Connection Sharing must not be
enabled on either Pico adapter.

The keyboard is a composite USB device: the HID keyboard interface and network
interface share the same cable and USB device. Windows sees the two functions
separately. The Display exposes only its network function.

### Troubleshooting both Pico USB adapters

- If Device Manager shows **code 10** for the PicoDeck network adapter, flash a
  release after v0.3.1. Since the Windows 11 update KB5124008 (September 2026),
  Windows does not start the adapter with the older images.
- If only one Pico works, check `Get-NetIPAddress` in PowerShell. The host
  addresses must be different: `.7.2` and `.8.2`.
- If an adapter says *Unidentified network*, that is normal. It is a private
  point-to-point link with no gateway.
- If Internet access breaks, remove any manually entered gateway/DNS and disable
  Internet Connection Sharing on both Pico adapters.
- If a Pico never reaches EDDiscovery, verify TCP port `6502`, Windows Firewall,
  and that EDDiscovery is running before rebooting the Pico.
- If Windows cached an older USB layout, remove the old PicoDeck device from
  Device Manager, disconnect the Pico, and reconnect it.

### Pico build on Windows

The repository includes a portable toolchain installer. No global CMake, Ninja,
Python, ARM compiler, Pico SDK, TinyUSB, or lwIP installation is required.

#### Host requirements

- 64-bit Windows 10 or Windows 11
- PowerShell 5.1 or newer
- `curl.exe` and `tar.exe` available in `PATH` (included with current Windows)
- Internet access for the first setup
- approximately 1 GB of free disk space for downloads, extracted tools, and
  build trees

#### Install the shared toolchain

Open the repository root in File Explorer and double-click:

```text
setup-toolchain.cmd
```

Or from PowerShell:

```powershell
cd C:\path\to\PicoDeck-EDDiscovery
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\setup-toolchain.ps1
```

The installer downloads pinned archives, verifies their SHA-256 hashes, and
extracts them into ignored `.downloads` and `.toolchain` directories.

| Component | Pinned version/revision |
|---|---|
| Raspberry Pi Pico SDK | 2.2.0 |
| TinyUSB | commit `86ad6e56c1700e85f1c5678607a762cfe3aa2f47` |
| lwIP | commit `77dcd25a72509eb83f72b033d219b1d40cd8eb95` |
| Arm GNU Toolchain | 14.3.Rel1 / GCC 14.3.1 |
| CMake | 3.28.6 |
| Ninja | 1.12.1 |
| Raspberry Pi SDK tools | 2.2.0-3 |
| picotool | 2.2.0-a4 |
| Embedded Python | 3.12.10 x64 |

The setup is idempotent. Running it again reuses valid downloads and installed
components.

#### Build both Pico firmware images

Double-click `build-all.cmd`, or run:

```powershell
cd C:\path\to\PicoDeck-EDDiscovery
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\build-all.ps1 -Configuration Release
```

Outputs:

```text
dist\PicoDeck-ED-Display.uf2
dist\PicoDeck-ED-Keyboard.uf2
dist\LICENSE
dist\THIRD_PARTY_NOTICES.md
dist\ICON_UPSTREAM_LICENSE.md
```

The license and notice files are copied beside the firmware so the `dist`
directory can be published as a complete release bundle.

Use `-Configuration Debug` for an unoptimized debug build. Each subproject can
also be built separately with its own `build.cmd`.

Each build wrapper records the shared-toolchain location used by its build
tree. If the repository or `.toolchain` directory is moved, the wrapper detects
the mismatch and rebuilds that target from a clean CMake cache automatically.
Repeated builds with the same toolchain remain incremental.

### Development environment used for the Picos

The release build was developed and verified on:

- Windows 11 Pro 25H2 x64, build `26200.8655`
- Windows PowerShell `5.1.26100.8655`
- classic Raspberry Pi Pico / RP2040 targets
- Pico SDK 2.2.0
- Arm GNU Toolchain 14.3.Rel1 (`arm-none-eabi-gcc` 14.3.1)
- CMake 3.28.6 and Ninja 1.12.1
- Python 3.12.10 embedded x64
- picotool 2.2.0-a4
- EDDiscovery on the same Windows PC as Elite Dangerous

The build does not require Visual Studio, VS Code, Arduino IDE, or Thonny.

### Using the other Pico screen carrier

Both tested Waveshare products use a 480x320 ILI9488 display over SPI and an
XPT2046 resistive-touch controller. The project configurations also use the
same essential GPIO map:

| Signal | Pico GPIO |
|---|---:|
| LCD DC | GP8 |
| LCD CS | GP9 |
| LCD SCK | GP10 |
| LCD MOSI | GP11 |
| LCD MISO | GP12 |
| Backlight | GP13 |
| LCD reset | GP15 |
| Touch CS | GP16 |
| Touch IRQ | GP17 |
| SD CS / D3 | GP22 |

This makes a carrier swap practical, but not conceptually automatic: choose the
firmware by the function you want, then validate orientation and touch behavior
on the actual hardware revision.

#### Run PicoDeck-ED-Display on Pico-ResTouch-LCD-3.5

1. Assemble the Pico and ResTouch module in the orientation shown by Waveshare;
   the Pico USB connector and microSD slot must face the same direction.
2. Flash `PicoDeck-ED-Display.uf2`, not the Keyboard UF2.
3. Connect the Pico's native USB port to Windows.
4. The standalone ResTouch carrier has no Eval Board `KEY1`, but the Display
   firmware also advances pages when the screen is touched, so all required UI
   navigation remains available.
5. Verify display rotation. If it is inverted on another board revision, adjust
   the ILI9488 memory-access/orientation command in
   `PicoDeck-ED-Display/src/lcd.c` and rebuild.
6. Display page switching uses only the XPT2046 touch interrupt, not coordinates,
   so coordinate calibration is not required for this use case.

#### Run PicoDeck-ED-Keyboard on Pico-Eval-Board

1. Install the Pico in the Eval Board and use the Pico's native USB connector.
2. Flash `PicoDeck-ED-Keyboard.uf2`, not the Display UF2.
3. Verify all 24 touch tiles, especially the four corners.
4. The Keyboard needs actual X/Y coordinates. If touches are offset, mirrored,
   or assigned to adjacent tiles, recalibrate the Q16.16 coefficients in
   `PicoDeck-ED-Keyboard/src/board.h` and review the axis inversion in
   `PicoDeck-ED-Keyboard/src/touch.c`.
5. If the image orientation differs, adjust the ILI9488 orientation in
   `PicoDeck-ED-Keyboard/src/lcd.c` and make the corresponding touch-axis change.
6. The Eval Board's physical `KEY1` is not assigned by the Keyboard firmware;
   all keyboard interaction remains touchscreen-based.

#### Checklist for an untested ILI9488/XPT2046 carrier

Before assuming compatibility, verify resolution, controller models, voltage,
GPIO mapping, SPI mode, display orientation, backlight polarity/PWM, touch axis
order, touch calibration, and access to the Pico's native USB connector. Change
the target project's `src/board.h`, `src/lcd.c`, and (for coordinate touch)
`src/touch.c`, then rebuild that project. Do not solve a hardware swap by
flashing the firmware for the wrong application.

---

## For developers: both versions

### Repository layout

| Folder or file | Raspberry Pi Pico | 5" touch panels | Content |
|---|:---:|:---:|---|
| `PicoDeck-ED-Display/` | yes | some files | telemetry and route display; the panels compile its message parser and font |
| `PicoDeck-ED-Keyboard/` | yes | some files | 24-button touch keyboard; the panels compile its button list and icons |
| `PicoDeck-ED-Display-CrowPanel/` | | yes | telemetry and keyboard, **source code for both panels** |
| `PicoDeck-ED-Info-CrowPanel/` | | yes | star system guide, **source code for both panels** |
| `PicoDeck-ED-Ship-CrowPanel/` | | yes | ship and loadout, **source code for both panels** |
| `PicoDeck-ED-Display-FNK0115N/` | | yes | build of the first one for the Freenove |
| `PicoDeck-ED-Info-FNK0115N/` | | yes | build of the second one for the Freenove |
| `PicoDeck-ED-Ship-FNK0115N/` | | yes | ship and loadout for the Freenove |
| `common/` | yes | two files | connection to EDDiscovery, see below |
| `tools/` | yes | yes | build scripts for Windows and Linux |
| `setup-toolchain.cmd` | yes | | installs the Pico build environment |
| `setup-toolchain-esp32.cmd` | | yes | installs the ESP32-S3 build environment (ESP-IDF) |
| `build-all.cmd` | yes | | builds both Pico images into `dist/` |
| `.github/workflows/` | yes | yes | release build |

Each firmware folder has its own README and `build.cmd`.

### Shared code in `common/`

`common/` was made for the two Picos, and most of it is **only for the Pico**. The
touch panels use just the two files that talk to EDDiscovery:

| File | Raspberry Pi Pico | ESP32-S3 panels | Purpose |
|---|:---:|:---:|---|
| `websocket_client.c` | yes | **yes** | RFC 6455 handshake, framing, fragmentation, ping/pong, timeouts, and reconnect backoff |
| `eddjson_client.c` | yes | **yes** | EDDJSON WebSocket subprotocol, initial and periodic requests |
| `net_usb.c` | yes | no | network over USB: TinyUSB NCM-to-lwIP interface and the local DHCP server |
| `lwipopts.h` | yes | no | lwIP configuration without an operating system |
| `picodeck_common.cmake` | yes | no | adds these files to a Pico build |

The panels have Wi-Fi and get the network, lwIP, and its configuration from ESP-IDF.

The application code supplies what is different: WebSocket key and ping payload,
EDDJSON request set, receive-buffer size, and message handler, and on the Pico also
USB subnet, DHCP domain, and interface name. The USB descriptors of the Picos are
not shared, because Display exposes NCM only, while Keyboard is a composite HID plus
NCM device.

### GitHub release workflow

The repository contains a manual GitHub Actions workflow named **Build and
release UF2**. It builds both Pico applications and the six ESP32-S3 images on a
standard `ubuntu-24.04` GitHub hosted runner. It publishes a GitHub Release with
the two UF2 files and the six `.bin` files for CrowPanel and Freenove only after
the complete build and validation succeeds.

#### Reproduce the Linux build locally

On an x86-64 Linux host with `bash`, `curl`, `tar`, `unzip`, `sha256sum`, Git,
CMake, Ninja, and Python 3 installed:

```bash
bash ./tools/setup-toolchain-linux.sh
bash ./tools/build-all-linux.sh Release
```

The first command downloads the same pinned Pico SDK, TinyUSB, lwIP, and Arm
GNU Toolchain revisions used by the workflow, verifies their SHA-256 hashes,
and installs them under ignored `.toolchain-linux/` and `.downloads-linux/`
directories. The second command builds both applications and creates `dist/`.
Internet access is required for the first setup and for the Pico SDK's pinned
picotool checkout.

The images for CrowPanel and Freenove have their own pair of scripts. They also need the Python
`venv` module. Run them after the Pico build, because that one starts a new
`dist/SHA256SUMS.txt`:

```bash
bash ./tools/setup-toolchain-esp32-linux.sh
bash ./tools/build-crowpanel-linux.sh
```

## Licenses and third-party material

Original PicoDeck-EDDiscovery source code and documentation are licensed under
the repository-level [MIT License](LICENSE). Third-party material is excluded
from that grant and keeps its original license.

In particular, the generated Keyboard icon masks and the copies embedded in the
Keyboard UF2 are derived from artwork by Keath Milligan and remain licensed
under CC BY-SA 3.0. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for
attribution, modifications, source revision, license links, and notices for the
other components used by the firmware.
