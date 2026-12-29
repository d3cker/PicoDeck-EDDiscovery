param(
    # Serial port of the panel, for example COM6. Flashes after the build.
    [string]$Port = "",
    # Folder of the firmware to build; the image gets the same name.
    [string]$Project = "PicoDeck-ED-Display-CrowPanel"
)

$ErrorActionPreference = "Stop"
$repositoryRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot "..\.."))
$projectRoot = Join-Path $repositoryRoot $Project
$toolchainRoot = Join-Path $repositoryRoot ".toolchain"
$build = Join-Path $projectRoot "build"
$dist = Join-Path $projectRoot "dist"

$env:IDF_PATH = Join-Path $toolchainRoot "esp-idf-v5.5.7"
$env:IDF_TOOLS_PATH = Join-Path $toolchainRoot "espressif"
$env:PYTHONNOUSERSITE = "1"
Remove-Item Env:PYTHONPATH, Env:PYTHONHOME, Env:MSYSTEM -ErrorAction SilentlyContinue
$basePython = Join-Path $toolchainRoot "python312-full\tools\python.exe"
if (-not (Test-Path -LiteralPath $basePython) -or
    -not (Test-Path -LiteralPath $env:IDF_TOOLS_PATH)) {
    throw "ESP32 toolchain not found. Run setup-toolchain-esp32.cmd first."
}

# Ask ESP-IDF for its tool paths instead of changing the caller's profile.
$exports = & $basePython (Join-Path $env:IDF_PATH "tools\idf_tools.py") export --format key-value
if ($LASTEXITCODE -ne 0) { throw "ESP-IDF environment is incomplete. Run setup-toolchain-esp32.cmd again." }
foreach ($line in $exports) {
    $name, $value = $line -split "=", 2
    if (-not $value) { continue }
    if ($name -eq "PATH") { $env:Path = $value.Replace("%PATH%", $env:Path) }
    else { Set-Item -Path "Env:$name" -Value $value }
}
$python = Join-Path $env:IDF_PYTHON_ENV_PATH "Scripts\python.exe"
$idf = Join-Path $env:IDF_PATH "tools\idf.py"

$sdkconfig = Join-Path $build "sdkconfig"
& $python $idf -C $projectRoot -B $build "-DSDKCONFIG=$sdkconfig" build
if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE" }

# One image that contains bootloader, partition table and application.
New-Item -ItemType Directory -Force $dist | Out-Null
$firmware = Join-Path $dist "$Project.bin"
Push-Location $build
try {
    & $python -m esptool --chip esp32s3 merge_bin -o $firmware "@flash_args"
    if ($LASTEXITCODE -ne 0) { throw "Merging the firmware image failed" }
} finally { Pop-Location }
foreach ($name in "LICENSE", "THIRD_PARTY_NOTICES.md") {
    Copy-Item -LiteralPath (Join-Path $repositoryRoot $name) -Destination (Join-Path $dist $name) -Force
}
Copy-Item -LiteralPath (Join-Path $repositoryRoot "PicoDeck-ED-Keyboard\assets\UPSTREAM_LICENSE.md") `
    -Destination (Join-Path $dist "ICON_UPSTREAM_LICENSE.md") -Force
Write-Output ""
Write-Output "Firmware ready: $firmware"

if ($Port) {
    # Separate parts, so that saved Wi-Fi settings survive an update.
    & $python $idf -C $projectRoot -B $build "-DSDKCONFIG=$sdkconfig" -p $Port -b 460800 flash
    if ($LASTEXITCODE -ne 0) { throw "Flashing failed with exit code $LASTEXITCODE" }
}
