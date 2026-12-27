set(IDF_TARGET esp32s3)

set(SDKCONFIG_DEFAULTS
    ${MICROPY_PORT_DIR}/boards/sdkconfig.base
    ${MICROPY_PORT_DIR}/boards/sdkconfig.ble
    ${MICROPY_PORT_DIR}/boards/sdkconfig.spiram_quad
    ${MICROPY_PORT_DIR}/boards/sdkconfig.flash_qio_80m
    ${MICROPY_PORT_DIR}/boards/sdkconfig.csi
    ESP32_GENERIC_S3/sdkconfig.board
)

include($ENV{IDF_PATH}/tools/cmake/version.cmake)
set(IDF_VERSION "${IDF_VERSION_MAJOR}.${IDF_VERSION_MINOR}.${IDF_VERSION_PATCH}")

set(MP_DL_FACE_DETECTOR_ENABLED 1)
set(MP_DL_QR_READER_ENABLED 1)
