#!/usr/bin/env bash
set -euo pipefail

# ESP-IDF environment for PicoDeck-ED-Display-CrowPanel (ESP32-S3), the Linux
# counterpart of setup-toolchain-esp32.ps1. Nothing is installed globally.

repository_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
downloads="$repository_root/.downloads-linux"
toolchain_root="$repository_root/.toolchain-linux"

required_commands=(curl sha256sum unzip python3 cmake ninja)
for command_name in "${required_commands[@]}"; do
    if ! command -v "$command_name" >/dev/null 2>&1; then
        echo "Missing required command: $command_name" >&2
        exit 1
    fi
done

mkdir -p "$downloads" "$toolchain_root"

archive="$downloads/esp-idf-v5.5.7.zip"
if [[ ! -f "$archive" ]]; then
    echo "Downloading esp-idf-v5.5.7.zip"
    curl --location --fail --retry 3 --no-progress-meter --output "$archive" \
        "https://github.com/espressif/esp-idf/releases/download/v5.5.7/esp-idf-v5.5.7.zip"
fi
if ! echo "78d691644a0033ccf36e4e4e5efd59466afe5a5a91af6435939d72654b2d6709  $archive" \
    | sha256sum --check --status; then
    echo "SHA-256 mismatch for $archive" >&2
    echo "Delete the file and run setup again." >&2
    exit 1
fi

idf_root="$toolchain_root/esp-idf-v5.5.7"
idf_stamp="$toolchain_root/.esp-idf-v5.5.7-extracted"
if [[ ! -f "$idf_stamp" ]]; then
    echo "Extracting ESP-IDF v5.5.7"
    unzip -q -o "$archive" -d "$toolchain_root"
    touch "$idf_stamp"
fi

export IDF_PATH="$idf_root"
export IDF_TOOLS_PATH="$toolchain_root/espressif"
export PYTHONNOUSERSITE=1
unset PYTHONPATH PYTHONHOME

# idf_tools.py verifies the SHA-256 of every archive it downloads.
python3 "$idf_root/tools/idf_tools.py" --non-interactive install --targets=esp32s3
python3 "$idf_root/tools/idf_tools.py" --non-interactive install-python-env

echo
echo "ESP32 toolchain ready in $toolchain_root"
