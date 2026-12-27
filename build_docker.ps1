param(
    [string]$Board = "ESP32_GENERIC_S3",
    [string]$Variant = "DL_PART",
    [string]$CameraModel = "FREENOVE_ESP32S3_CAM",
    [string]$Image = "espressif/idf:v5.5.4",
    [switch]$Clean
)

$ErrorActionPreference = "Stop"

$RepoDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$ParentDir = Split-Path -Parent $RepoDir
$RepoName = Split-Path -Leaf $RepoDir
$BuildName = "build-$Board"
if ($Variant) { $BuildName += "-$Variant" }
if ($CameraModel) { $BuildName += "-$CameraModel" }

Write-Host "=============================================="
Write-Host "ESP-DL MicroPython Docker Build"
Write-Host "  Image:        $Image"
Write-Host "  Workspace:    $ParentDir -> /workspace"
Write-Host "  Repo:         $RepoName"
Write-Host "  Board:        $Board"
Write-Host "  Variant:      $Variant"
Write-Host "  Camera model: $CameraModel"
Write-Host "  Build dir:    boards/$BuildName"
Write-Host "=============================================="

$CleanCmd = if ($Clean) { "rm -rf /build/$BuildName" } else { "true" }
$VariantFlag = if ($Variant) { "-D MICROPY_BOARD_VARIANT=$Variant" } else { "" }
$CameraFlag = if ($CameraModel) { "-D MICROPY_CAMERA_MODEL=$CameraModel" } else { "" }

$InnerScript = @"
set -e
export HOME=/tmp
git config --global --add safe.directory '*'
. /opt/esp/idf/export.sh

if [ ! -f /workspace/micropython/mpy-cross/build/mpy-cross ]; then
    echo '>>> Initializing MicroPython submodules and building mpy-cross...'
    cd /workspace/micropython
    git submodule update --init --depth 1 lib/micropython-lib lib/berkeley-db-1.xx lib/libffi
    make -C mpy-cross -j`$(nproc)
fi

if [ ! -d /workspace/micropython/ports/esp32/managed_components ] && [ ! -d /workspace/$RepoName/boards/managed_components ]; then
    cd /workspace/micropython/ports/esp32
    make BOARD=$Board submodules
else
    echo '>>> Skipping redundant MicroPython submodules check (managed_components already present)'
fi

$CleanCmd
mkdir -p /build/$BuildName
cd /workspace/$RepoName/boards
idf.py -D MICROPY_DIR=/workspace/micropython -D MICROPY_BOARD=$Board $VariantFlag $CameraFlag -B /build/$BuildName build

cd /build/$BuildName
python /workspace/micropython/ports/esp32/makeimg.py \
    sdkconfig \
    bootloader/bootloader.bin \
    partition_table/partition-table.bin \
    micropython.bin \
    firmware.bin \
    micropython.uf2

mkdir -p /workspace/$RepoName/boards/$BuildName
cp -f firmware.bin micropython.bin micropython.uf2 /workspace/$RepoName/boards/$BuildName/

echo '>>> Build complete:'
ls -lh firmware.bin micropython.bin micropython.uf2
"@

# Normalize line endings to LF for bash inside container
$InnerScript = $InnerScript -replace "`r`n", "`n"

docker run --rm `
    -e CCACHE_DIR=/ccache `
    -e IDF_CCACHE_ENABLE=1 `
    -v "${ParentDir}:/workspace" `
    -v "mp-espdl-build:/build" `
    -v "mp-espdl-ccache:/ccache" `
    -v "mp-espdl-idf-cache:/root/.cache" `
    -v "mp-espdl-comp-cache:/tmp/.cache" `
    $Image `
    bash -c $InnerScript

if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}
Write-Host "Firmware ready at: $RepoDir\boards\$BuildName\firmware.bin"
