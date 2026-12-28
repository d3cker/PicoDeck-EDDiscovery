$ErrorActionPreference = "Stop"

# Portable ESP-IDF environment for PicoDeck-ED-Display-CrowPanel (ESP32-S3).
# Nothing is installed globally: everything lives in .toolchain, next to the
# RP2040 toolchain, and downloads are cached in .downloads.

$repositoryRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot ".."))
$downloads = Join-Path $repositoryRoot ".downloads"
$toolchainRoot = Join-Path $repositoryRoot ".toolchain"
New-Item -ItemType Directory -Force -Path $downloads, $toolchainRoot | Out-Null

$packages = @(
    @{ Name="esp-idf-v5.5.7.zip"; Url="https://github.com/espressif/esp-idf/releases/download/v5.5.7/esp-idf-v5.5.7.zip"; Sha256="78D691644A0033CCF36E4E4E5EFD59466AFE5A5A91AF6435939D72654B2D6709" },
    @{ Name="python-3.12.10.nupkg"; Url="https://www.nuget.org/api/v2/package/python/3.12.10"; Sha256="0EB85C2DFCCCCF1B17352DE4C397F69194035B7D37149EACC16F1147D93DE3B8" }
)

foreach ($package in $packages) {
    $destination = Join-Path $downloads $package.Name
    if (-not (Test-Path -LiteralPath $destination)) {
        Write-Output "Downloading $($package.Name)"
        & curl.exe -L --fail --output $destination $package.Url
        if ($LASTEXITCODE -ne 0) { throw "Download failed: $($package.Url)" }
    }
    $actual = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash
    if ($actual -ne $package.Sha256) {
        throw "SHA-256 mismatch for $($package.Name). Delete it and run setup again."
    }
}

function Expand-Package([string]$Archive, [string]$Destination) {
    New-Item -ItemType Directory -Force -Path $Destination | Out-Null
    & "$env:SystemRoot\System32\tar.exe" -xf (Join-Path $downloads $Archive) -C $Destination
    if ($LASTEXITCODE -ne 0) { throw "Extraction failed: $Archive" }
}

# ESP-IDF needs a Python with venv and pip; the embeddable package used by the
# RP2040 build has neither, so the full NuGet build is used here.
$pythonRoot = Join-Path $toolchainRoot "python312-full"
$python = Join-Path $pythonRoot "tools\python.exe"
if (-not (Test-Path -LiteralPath $python)) {
    Expand-Package "python-3.12.10.nupkg" $pythonRoot
}

$idf = Join-Path $toolchainRoot "esp-idf-v5.5.7"
$idfStamp = Join-Path $toolchainRoot ".esp-idf-v5.5.7-extracted"
if (-not (Test-Path -LiteralPath $idfStamp)) {
    Write-Output "Extracting ESP-IDF v5.5.7"
    Expand-Package "esp-idf-v5.5.7.zip" $toolchainRoot
    New-Item -ItemType File -Force -Path $idfStamp | Out-Null
}

$env:IDF_PATH = $idf
$env:IDF_TOOLS_PATH = Join-Path $toolchainRoot "espressif"
$env:PYTHONNOUSERSITE = "1"
Remove-Item Env:PYTHONPATH, Env:PYTHONHOME -ErrorAction SilentlyContinue
$idfTools = Join-Path $idf "tools\idf_tools.py"

# idf_tools.py verifies the SHA-256 of every archive it downloads.
& $python $idfTools --non-interactive install --targets=esp32s3
if ($LASTEXITCODE -ne 0) { throw "ESP-IDF tool installation failed" }
& $python $idfTools --non-interactive install-python-env
if ($LASTEXITCODE -ne 0) { throw "ESP-IDF Python environment installation failed" }

Write-Output ""
Write-Output "ESP32 toolchain ready in $toolchainRoot"
