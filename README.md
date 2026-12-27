# ESP-DL MicroPython Binding

MicroPython bindings for **ESP-DL v3.3.18** running on **MicroPython v1.29.0** and **ESP-IDF v5.5.4**, with **MicroPython VFS / LittleFS model loading**, integrated camera support ([micropython-camera-API](https://github.com/cnadler86/micropython-camera-API)), and JPEG decoding ([mp_jpeg](https://github.com/cnadler86/mp_jpeg)).

## Target Stack

| Component | Version |
|-----------|---------|
| MicroPython | `v1.29.0` |
| ESP-IDF | `v5.5.4` (Docker: `espressif/idf:v5.5.4`) |
| ESP-DL (`esp-dl` submodule) | `v3.3.18` (branch `micropython-v3.3.18`) |
| Camera API | `cnadler86/micropython-camera-API` (`v2.2.0`) |
| JPEG | `cnadler86/mp_jpeg` (`esp_new_jpeg` `1.0.2`) |
| OpenCV (for `ColorDetector`) | `100312dog/opencv-mobile` (`0.2.1`) |

## Available Models (13 total)

All neural models support loading from **MicroPython VFS / LittleFS** (via `CONFIG_*_MODEL_IN_SDCARD=y` or passing `model="/models/..."` at runtime):

| Class | Compile Flag | Model / Size (S3) | Description |
|-------|--------------|-------------------|-------------|
| `FaceDetector` | `MP_DL_FACE_DETECTOR_ENABLED` | MSRMNP (`0.18 MB`) / ESPDet (`0.46 MB`) | Faces + 5 facial landmarks (MSRMNP) |
| `FaceRecognizer` | `MP_DL_FACE_RECOGNITION_ENABLED` | MFN (`1.24 MB`) / MBF (`3.36 MB`) | Face enrollment & recognition via VFS DB |
| `HumanDetector` | `MP_DL_PEDESTRIAN_DETECTOR_ENABLED` | Pico (`0.42 MB`) | Pedestrian / person detection |
| `CatDetector` | `MP_DL_CAT_DETECTOR_ENABLED` | ESPDet-Pico (`0.48 MB`) | Cat detection |
| `DogDetector` | `MP_DL_DOG_DETECTOR_ENABLED` | ESPDet-Pico (`0.48 MB`) | Dog detection |
| `HandDetector` | `MP_DL_HAND_DETECTOR_ENABLED` | ESPDet-Pico (`0.47 MB`) | Hand detection |
| `HandGestureRecognizer` | `MP_DL_HAND_GESTURE_ENABLED` | Hand + MobileNetV2 (`0.47 + 0.75 MB`) | Hand detection + gesture classification |
| `CocoDetector` | `MP_DL_COCO_DETECTOR_ENABLED` | YOLO11n-320 (`2.73 MB`) | 80-class COCO object detection |
| `PoseDetector` | `MP_DL_POSE_DETECTOR_ENABLED` | YOLO11n-Pose (`2.97 MB`) | 17-keypoint human pose estimation (optional; disabled by default on ESP32-S3 `DL_PART` — see note below) |
| `ImageNet` | `MP_DL_IMAGENET_CLS_ENABLED` | MobileNetV2 (`3.44 MB`) | ImageNet classification |
| `ColorDetector` | `MP_DL_COLOR_DETECTOR_ENABLED` | OpenCV-mobile (no `.espdl`) | HSV color blob detection + morphology |
| `MotionDetector` | `MP_DL_MOTION_DETECTOR_ENABLED` | Built-in (no `.espdl`) | Frame-diff motion point counter |
| `QRReader` | `MP_DL_QR_READER_ENABLED` | `quirc` (no `.espdl`) | QR detection, corners & payload decoding |

## Pixel Format Constants

Aligned with `esp-dl v3.3.18` `dl::image::pix_type_t`:

- `espdl.RGB888` (`0`) — default for all models
- `espdl.GRAYSCALE` (`6`)
- `espdl.RGB565_LE` (`9`) — matches `mp_jpeg` default output
- `espdl.RGB565_BE` (`10`) — matches `esp32-camera` raw RGB565 output
- `espdl.RGB565` (`10`) — alias for `RGB565_BE`

> **Note:** `mp_jpeg` defaults to `RGB565_LE`. Pass `jpeg.Decoder(pixel_format="RGB888")` explicitly when feeding ESP-DL neural detectors.

## Building with Docker (`espressif/idf:v5.5.4`)

Clone the three companion repositories into the same parent directory:

```sh
git clone --depth 1 --branch v1.29.0 https://github.com/micropython/micropython.git
git clone --recursive https://github.com/cnadler86/micropython-camera-API.git
git clone https://github.com/cnadler86/mp_jpeg.git
git clone --recursive https://github.com/cnadler86/mp_esp_dl_models.git
```

### WSL2 / Linux / macOS (recommended on Windows for fast builds)

Building inside a native WSL2 ext4 directory (e.g. `~/mixly`) avoids the slow Windows NTFS bind mount and reuses a persistent Docker `ccache` volume:

```sh
cd ~/mixly/mp_esp_dl_models
./build_docker.sh ESP32_GENERIC_S3 DL_PART FREENOVE_ESP32S3_CAM
```

### Windows (PowerShell)

`build_docker.ps1` stores the CMake/Ninja build tree and `ccache` inside named Docker volumes and copies the final images back to `boards/$BuildName/`:

```powershell
.\build_docker.ps1 -Board ESP32_GENERIC_S3 -Variant DL_PART -CameraModel FREENOVE_ESP32S3_CAM
```

Output firmware is written to `boards/build-ESP32_GENERIC_S3-DL_PART-FREENOVE_ESP32S3_CAM/firmware.bin` (~4.3 MB, fits in the `0x4F0000` `factory` partition with ~15% free).

## 16 MB Partition Layout (`boards/partitions-dl_part.csv`)

| Name | Type | Offset | Size | Purpose |
|------|------|--------|------|---------|
| `nvs` | data/nvs | `0x9000` | `0x6000` (24 KB) | Wi-Fi / NVS config |
| `phy_init` | data/phy | `0xf000` | `0x1000` (4 KB) | RF calibration |
| `factory` | app/factory | `0x10000` | `0x4F0000` (4.94 MB) | MicroPython + ESP-DL bindings (12 enabled by default) + Camera + JPEG |
| `models` | data/0xff | `0x500000` | `0x800000` (8.00 MB) | LittleFS image with `.espdl` models |
| `vfs` | data/fat | `0xD00000` | `0x300000` (3.00 MB) | MicroPython root filesystem |

## Flashing Firmware & Models

1. Put the board into download mode (for TinyUSB CDC boards, `python -m mpremote connect COM4 bootloader`), then flash firmware:

```sh
python -m esptool --chip esp32s3 --port COM3 --baud 460800 write-flash -z 0x0 boards/build-ESP32_GENERIC_S3-DL_PART-FREENOVE_ESP32S3_CAM/firmware.bin
```

2. Flash the compact S3 model suite (~6.74 MB, 9 models) to the `models` LittleFS partition (`0x500000`):

```sh
python utils/flash_models_littlefs.py --list
python utils/flash_models_littlefs.py --port COM3 --preset s3-suite
```

Available presets: `s3-suite` (face, face rec, human, cat, dog, hand, gesture, coco 320), `s3-vision` (face, coco 320, ImageNet).

> **Why `PoseDetector` (`coco_pose` / `s3-pose`) is disabled by default on ESP32-S3:** According to upstream `esp-dl` benchmarks, `yolo11n_pose_s8_v2_s3` (640×640) takes `~4.4 s/frame` (`51.3 + 4371.2 + 7.7 ms`, ~0.23 FPS) on ESP32-S3, and the upstream README advises against loading it from sdcard/VFS when PSRAM is smaller than 16 MB. The binding (`src/esp_pose_detector.cpp`) remains available if you explicitly enable `MP_DL_POSE_DETECTOR_ENABLED` in `mpconfigvariant_DL_PART.cmake`.

## Quick Usage Examples

### Mounting `/models` and Running Detectors

```python
import esp32, os, camera, jpeg, espdl

p = esp32.Partition.find(type=esp32.Partition.TYPE_DATA, subtype=0xFF, label="models")[0]
os.mount(os.VfsLfs2(p), "/models")

cam = camera.Camera(frame_size=camera.FrameSize.QVGA, pixel_format=camera.PixelFormat.JPEG)
dec = jpeg.Decoder(pixel_format="RGB888")

rgb = dec.decode(cam.capture())

face = espdl.FaceDetector(cam.pixel_width, cam.pixel_height, espdl.RGB888)
print("faces:", face.run(rgb))

# Explicit VFS model path + live thresholds
coco = espdl.CocoDetector(
    cam.pixel_width, cam.pixel_height, espdl.RGB888,
    model="/models/coco_detect/coco_detect_yolo11n_320_s8_v1.espdl",
    score_thr=0.35, nms_thr=0.6,
)
print("coco:", coco.run(rgb))

# Motion detector (compares consecutive frames)
motion = espdl.MotionDetector(cam.pixel_width, cam.pixel_height, espdl.RGB888, stride=8, threshold=18)
print("motion pts:", motion.run(rgb))
```

### Live Camera Frontend with Bounding-Box Overlay

Copy `examples/CameraSettings.html` and `examples/CameraSettings.py` to the ESP32-S3 root VFS:

```sh
python -m mpremote connect COM4 cp examples/CameraSettings.html :CameraSettings.html
python -m mpremote connect COM4 cp examples/CameraSettings.py :CameraSettings.py
```

Configure `WIFI_SSID` / `WIFI_PASSWORD` in `CameraSettings.py`, leave defaults to start the built-in AP (`ESP32S3-Vision` / `esp32password`), or pass credentials directly from the CLI:

```sh
python -m mpremote connect COM4 exec "import CameraSettings; CameraSettings.run('YOUR_SSID', 'YOUR_PASSWORD')"
```

Features:
- Responsive `<canvas>` overlay aligned to the MJPEG stream (`ResizeObserver`)
- Automatic `/models` mount and dynamic model dropdown (`/get_models`)
- Live `score_thr` / `nms_thr` sliders, detection pause toggle, FPS / detection count / motion alert badges
- COCO 80-class labels, 5-point face landmarks, 17-point COCO pose skeleton, QR 4-corner polygon, and pre-configured HSV color presets

## Benchmark Measurements (Freenove ESP32-S3 CAM, 320x240 OV2640, Octal PSRAM)

Measured on-board with models loaded from LittleFS `/models`:

| Model | Load Time | Inference Time (no-det baseline) |
|-------|-----------|----------------------------------|
| `FaceDetector` (MSRMNP) | `351 ms` | `36 ms` |
| `HumanDetector` (Pico) | `481 ms` | `117 ms` |
| `CatDetector` (ESPDet-Pico) | `595 ms` | `124 ms` |
| `DogDetector` (ESPDet-Pico) | `597 ms` | `125 ms` |
| `HandDetector` (ESPDet-Pico) | `590 ms` | `124 ms` |
| `HandGestureRecognizer` | `3129 ms` | `124 ms` |
| `CocoDetector` (YOLO11n-320) | `3045 ms` | `816 ms` |
| `ColorDetector` (opencv-mobile) | — | `213 ms` (total incl. init) |
| `QRReader` (`RGB888`) | `1 ms` | `28 ms` |
| `QRReader` (`RGB565_LE`) | `1 ms` | `32 ms` |

## API Notes

- All neural detectors accept `model` (enum `int` or VFS `str` path), `lazy_load`, `score_thr`, and `nms_thr`.
- Missing VFS paths are validated via `mp_isfile()` before calling into C++ and raise `OSError(ENOENT)` cleanly.
- `espdl.FaceDetector` returns `features: None` when using ESPDet models that do not output 5 facial keypoints.
- `espdl.PoseDetector` returns `keypoints` as a flat 34-int tuple `(x0, y0, ..., x16, y16)` or `None`.
- `espdl.HandGestureRecognizer` returns `[{'score', 'box', 'gesture': {'name', 'score'}}]`.
- `espdl.MotionDetector.run(fb)` compares against the previous frame (`0` on first call) and also supports `run(fb1, fb2)`.
