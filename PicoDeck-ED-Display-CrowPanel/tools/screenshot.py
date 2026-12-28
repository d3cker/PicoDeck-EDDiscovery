"""Save what the panel shows as a PNG, optionally after console commands.

Usage: screenshot.py COM6 out.png ["tap 80 450" ...]
Needs pyserial (included in the ESP-IDF Python environment).
"""

import struct
import sys
import time
import zlib

import serial


def open_port(port):
    link = serial.Serial()
    link.port = port
    link.baudrate = 115200
    link.timeout = 1
    # Leave the auto-reset lines alone so that opening does not reboot.
    link.dtr = False
    link.rts = False
    link.open()
    return link


def command(link, text):
    link.write((text + "\n").encode())
    link.flush()


def capture(link, timeout=60):
    command(link, "shot")
    width = height = 0
    rows = {}
    deadline = time.time() + timeout
    while time.time() < deadline:
        line = link.readline().decode("ascii", "replace").strip()
        if line.startswith("#BEGIN"):
            width, height = map(int, line.split()[1:])
        elif line.startswith("#R "):
            y = int(line.split()[1])
            rows[y] = rows[y - 1]
        elif line.startswith("#S "):
            parts = line.split()
            row = []
            for run in parts[2:]:
                color, count = run.split("*")
                row += [int(color, 16)] * int(count)
            if len(row) != width:
                raise RuntimeError(f"row {parts[1]} is damaged")
            rows[int(parts[1])] = row
        elif line.startswith("#END"):
            if len(rows) != height:
                raise RuntimeError(f"{len(rows)} of {height} rows received")
            return width, height, [rows[y] for y in range(height)]
    raise RuntimeError("no screenshot received")


def write_png(path, width, height, rows):
    raw = bytearray()
    for row in rows:
        raw.append(0)
        for c in row:
            r, g, b = c >> 11, (c >> 5) & 63, c & 31
            raw += bytes((r * 255 // 31, g * 255 // 63, b * 255 // 31))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(
            ">I", zlib.crc32(body))

    with open(path, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n")
        out.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2,
                                             0, 0, 0)))
        out.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
        out.write(chunk(b"IEND", b""))


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    with open_port(sys.argv[1]) as link:
        for text in sys.argv[3:]:
            command(link, text)
            time.sleep(0.4)
        link.reset_input_buffer()
        write_png(sys.argv[2], *capture(link))


if __name__ == "__main__":
    main()
