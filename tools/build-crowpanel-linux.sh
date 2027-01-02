#!/usr/bin/env bash
set -euo pipefail

repository_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
toolchain_root="$repository_root/.toolchain-linux"
dist="$repository_root/dist"
# The image gets the name of its folder.
projects=(
    PicoDeck-ED-Display-CrowPanel PicoDeck-ED-Info-CrowPanel PicoDeck-ED-Ship-CrowPanel
    PicoDeck-ED-Display-FNK0115N PicoDeck-ED-Info-FNK0115N PicoDeck-ED-Ship-FNK0115N
)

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

mkdir -p "$dist"
for name in "${projects[@]}"; do
    project="$repository_root/$name"
    build="$project/build-linux"
    echo
    echo "Building $name"
    idf.py -C "$project" -B "$build" -DSDKCONFIG="$build/sdkconfig" build

    # One image that contains bootloader, partition table and application.
    (
        cd "$build"
        python -m esptool --chip esp32s3 merge_bin -o "$dist/$name.bin" @flash_args
        python -m esptool --chip esp32s3 image_info --version 2 \
            picodeck_ed_*.bin
    )
done

cp "$repository_root/LICENSE" "$repository_root/THIRD_PARTY_NOTICES.md" "$dist/"
cp "$repository_root/PicoDeck-ED-Keyboard/assets/UPSTREAM_LICENSE.md" \
    "$dist/ICON_UPSTREAM_LICENSE.md"

# build-all-linux.sh starts a new checksum file, so this script runs after it.
(
    cd "$dist"
    touch SHA256SUMS.txt
    for name in "${projects[@]}"; do
        sed -i "/  $name.bin\$/d" SHA256SUMS.txt
        sha256sum "$name.bin" >> SHA256SUMS.txt
    done
)

echo
echo "The images for CrowPanel and Freenove are ready in $dist"
