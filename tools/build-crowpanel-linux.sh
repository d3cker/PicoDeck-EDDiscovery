#!/usr/bin/env bash
set -euo pipefail

repository_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
toolchain_root="$repository_root/.toolchain-linux"
project="$repository_root/PicoDeck-ED-Display-CrowPanel"
build="$project/build-linux"
dist="$repository_root/dist"
firmware_name="PicoDeck-ED-Display-CrowPanel.bin"

export IDF_PATH="$toolchain_root/esp-idf-v5.5.7"
export IDF_TOOLS_PATH="$toolchain_root/espressif"
export PYTHONNOUSERSITE=1
unset PYTHONPATH PYTHONHOME
if [[ ! -f "$IDF_PATH/export.sh" || ! -d "$IDF_TOOLS_PATH" ]]; then
    echo "ESP32 toolchain not found." >&2
    echo "Run tools/setup-toolchain-esp32-linux.sh first." >&2
    exit 1
fi

# export.sh is not written for "set -eu".
set +eu
# shellcheck disable=SC1091
source "$IDF_PATH/export.sh"
export_status=$?
set -eu
if [[ "$export_status" -ne 0 ]]; then
    echo "ESP-IDF environment is incomplete. Run setup again." >&2
    exit 1
fi

echo
echo "Building PicoDeck-ED-Display-CrowPanel"
idf.py -C "$project" -B "$build" -DSDKCONFIG="$build/sdkconfig" build

# One image that contains bootloader, partition table and application.
mkdir -p "$dist"
(
    cd "$build"
    python -m esptool --chip esp32s3 merge_bin -o "$dist/$firmware_name" @flash_args
    python -m esptool --chip esp32s3 image_info --version 2 \
        picodeck_ed_display_crowpanel.bin
)

cp "$repository_root/LICENSE" "$repository_root/THIRD_PARTY_NOTICES.md" "$dist/"
cp "$repository_root/PicoDeck-ED-Keyboard/assets/UPSTREAM_LICENSE.md" \
    "$dist/ICON_UPSTREAM_LICENSE.md"

# build-all-linux.sh starts a new checksum file, so this script runs after it.
(
    cd "$dist"
    touch SHA256SUMS.txt
    sed -i "/  $firmware_name\$/d" SHA256SUMS.txt
    sha256sum "$firmware_name" >> SHA256SUMS.txt
)

echo
echo "Firmware ready: $dist/$firmware_name"
