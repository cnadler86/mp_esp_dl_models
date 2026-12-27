#!/usr/bin/env bash
set -euo pipefail

BOARD="${1:-ESP32_GENERIC_S3}"
VARIANT="${2:-DL_PART}"
CAMERA_MODEL="${3:-FREENOVE_ESP32S3_CAM}"
IMAGE="${IDF_DOCKER_IMAGE:-espressif/idf:v5.5.4}"

REPO_DIR="$(cd "$(dirname "$0")" && pwd)"
PARENT_DIR="$(dirname "$REPO_DIR")"
REPO_NAME="$(basename "$REPO_DIR")"
BUILD_NAME="build-${BOARD}"
[ -n "$VARIANT" ] && BUILD_NAME="${BUILD_NAME}-${VARIANT}"
[ -n "$CAMERA_MODEL" ] && BUILD_NAME="${BUILD_NAME}-${CAMERA_MODEL}"

VARIANT_FLAG=""
[ -n "$VARIANT" ] && VARIANT_FLAG="-D MICROPY_BOARD_VARIANT=${VARIANT}"
CAMERA_FLAG=""
[ -n "$CAMERA_MODEL" ] && CAMERA_FLAG="-D MICROPY_CAMERA_MODEL=${CAMERA_MODEL}"

docker run --rm \
    -e CCACHE_DIR=/ccache \
    -e IDF_CCACHE_ENABLE=1 \
    -v "${PARENT_DIR}:/workspace" \
    -v "mp-espdl-ccache:/ccache" \
    -v "mp-espdl-comp-cache:/tmp/.cache" \
    "$IMAGE" \
    bash -c "
set -e
export HOME=/tmp
git config --global --add safe.directory '*'
. /opt/esp/idf/export.sh

if [ ! -f /workspace/micropython/mpy-cross/build/mpy-cross ]; then
    cd /workspace/micropython
    git submodule update --init --depth 1 lib/micropython-lib lib/berkeley-db-1.xx lib/libffi
    make -C mpy-cross -j\$(nproc)
fi

if [ ! -d /workspace/micropython/ports/esp32/managed_components ] && [ ! -d /workspace/${REPO_NAME}/boards/managed_components ]; then
    cd /workspace/micropython/ports/esp32
    make BOARD=${BOARD} submodules
else
    echo '>>> Skipping redundant MicroPython submodules check (managed_components already present)'
fi

cd /workspace/${REPO_NAME}/boards
idf.py -D MICROPY_DIR=/workspace/micropython -D MICROPY_BOARD=${BOARD} ${VARIANT_FLAG} ${CAMERA_FLAG} -B ${BUILD_NAME} build

cd ${BUILD_NAME}
python /workspace/micropython/ports/esp32/makeimg.py \
    sdkconfig bootloader/bootloader.bin partition_table/partition-table.bin \
    micropython.bin firmware.bin micropython.uf2
ls -lh firmware.bin micropython.bin micropython.uf2
"
