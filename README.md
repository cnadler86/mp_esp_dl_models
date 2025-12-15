# ESP DL MicroPython Binding

This is a MicroPython binding for ESP-DL (Deep Learning) models that enables face detection, face recognition, human detection, cat detection, QR code detection, and image classification on ESP32 devices.

## Donate

I spent a lot of time and effort to make this. If you find this project useful, please consider donating to support my work.
[![Donate](https://img.shields.io/badge/Donate-PayPal-blue.svg)](https://www.paypal.me/cnadler)

## Available Models

- `FaceDetector`: Detects faces in images and provides bounding boxes and facial features
- `FaceRecognizer`: Recognizes enrolled faces and manages a face database
- `HumanDetector`: Detects people in images and provides bounding boxes
- `CatDetector`: Detects cats in images and provides bounding boxes
- `QRReader`: Detects and decodes QR codes in images
- `ImageNet`: Classifies images into predefined categories
- `CocoDetector`: Detects objects in images using COCO dataset categories
- `ColorDetector`: Detects dominant colors in images

### ColorDetector

The ColorDetector module detects and registers colors by HSV ranges and finds areas in an input image that match those colors. It's useful for simple color-based object detection, tracking, or segmentation tasks.

#### Constructor

```python
ColorDetector(width=224, height=224, pixel_format=espdl.RGB888)
```

Parameters:

- `width` (int, optional): Input image width. Default: 224
- `height` (int, optional): Input image height. Default: 224
- `pixel_format` (int, optional): Input image pixel format. Default: espdl.RGB888

#### Methods

- **register_color(hsv_min, hsv_max, name, area_threshold=256)**
  - Register a color by HSV range.
  - `hsv_min` and `hsv_max` are 3-element iterables containing H, S, V values (0-255).
  - `name` is a string label for the registered color.
  - `area_threshold` (int, optional) minimum area in pixels to consider a detection. Default is 256.

- **delete_color_by_index(index)**
  - Delete a registered color by its index (order of registration).

- **delete_color_by_name(name)**
  - Delete a registered color by its name.

- **enable_morphology(kernel_size=5)**
  - Enable morphology post-processing (e.g., open/close) to reduce noise. `kernel_size` controls the morphology kernel size.

- **get_color_name(index)**
  - Return the name of the registered color at `index`.

- **run(framebuffer)**
  - Run color detection on the provided image buffer.
  - `framebuffer` must be in the format declared by the constructor (`pixel_format`).
  - Returns a list of dictionaries, each containing:
    - `category`: registered color index (int)
    - `box`: bounding box [x1, y1, x2, y2]

#### Example

```python
from jpeg import Decoder
from espdl import ColorDetector

# Read a JPEG image from disk (example only). On-device you would get JPEG data from the camera.
with open("color.jpg", "rb") as f:
  img_jpg = f.read()

# Create a JPEG decoder and read image info (width, height, pixel format, ...)
Dec = Decoder()
Info = Dec.get_img_info(img_jpg)  # e.g. (width, height, format)

# Decode JPEG into a framebuffer in the decoder's default pixel format
ImgDec = Dec.decode(img_jpg)

# Create the ColorDetector using the decoded image dimensions.
# You can also pass pixel_format=espdl.RGB888 if needed.
Detector = ColorDetector(Info[0], Info[1])

# Register colors using HSV ranges. Values are 0-255 in this binding.
# Note: red wraps around the hue axis, so low/high ranges may span 0.
Detector.register_color((170, 100, 100), (10, 255, 255), "red")
Detector.register_color((20, 100, 100), (35, 255, 255), "yellow")
Detector.register_color((35, 100, 100), (85, 255, 255), "green")
Detector.register_color((100, 100, 100), (130, 255, 255), "blue")

# Optional: enable morphological filtering to reduce speckle/noise.
Detector.enable_morphology(5)

# Run the detector on the decoded framebuffer. The framebuffer must match
# the detector's expected pixel format and size.
results = Detector.run(ImgDec)

if results:
  for r in results:
    # Each result is a dict with 'category' and 'box'
    color_idx = r['category']           # registered color index (int)
    box = r['box']                      # bounding box [x1, y1, x2, y2]
    name = Detector.get_color_name(color_idx)  # get the human-readable name
    # Do something with the detection (print, draw on image, trigger action...)
    print(f"Detected color {name} (index={color_idx}) box={box}")
```

#### Notes

- HSV ranges are expected as 0-255 per channel to match the underlying ESP-DL implementation used by the binding.
- Use `area_threshold` to ignore small noisy detections.
- Call `enable_morphology()` when the input contains speckle noise to improve results.

## Installation & Building

### Requirements

- ESP-IDF:
  - Version 5.4.2 with MicroPython >=1.26.0
- Make sure you have the complete ESP32 build environment set up

### Precompiled Images

You can find precompiled images in two ways:

1. In the Actions section for passed workflows under artifacts
2. By forking the repository and manually starting the action

### Building from Source

1. Clone the required repositories:

```sh
git clone --recursive https://github.com/cnadler86/mp_esp_dl_models.git
git clone https://github.com/cnadler86/micropython-camera-API.git
git clone https://github.com/cnadler86/mp_jpeg.git
```

2. Build the firmware:
There are two ways to enable the different models:

a) Using mpconfigvariant files (recommended):
The models can be enabled in the board's mpconfigvariant files (e.g., mpconfigvariant_FLASH_16M.cmake). The following flags are available:

- MP_DL_FACE_DETECTOR_ENABLED
- MP_DL_FACE_RECOGNITION_ENABLED
- MP_DL_PEDESTRIAN_DETECTOR_ENABLED
- MP_DL_IMAGENET_CLS_ENABLED
- MP_DL_COCO_DETECTOR_ENABLED
- MP_DL_CAT_DETECTOR_ENABLED
- MP_DL_QR_READER_ENABLED

b) Using command line flags:
You can enable models directly through the idf.py command using -D flags:

```sh
idf.py -D MP_DL_FACE_RECOGNITION_ENABLED=1 -D MP_DL_CAT_DETECTOR_ENABLED=1 [other flags...]
```

Basic build command:

```sh
cd mp_esp_dl_models_mixly/boards/
idf.py -D MICROPY_DIR=<micropython-dir> -D MICROPY_BOARD=<BOARD_NAME> -D MICROPY_BOARD_VARIANT=<BOARD_VARIANT> -B build-<your-build-name> build
cd build-<your-build-name>
python ~/micropython/ports/esp32/makeimg.py sdkconfig bootloader/bootloader.bin partition_table/partition-table.bin micropython.bin firmware.bin micropython.uf2
```

## Module Usage

### Common Requirements

All models support various input pixel formats including RGB888 (default), RGB565, and others supported by ESP-DL. You can use [mp_jpeg](https://github.com/cnadler86/mp_jpeg/) to decode camera images to the correct format.

The pixel format can be set through the constructor's `pixel_format` parameter. This value matches the ESP-DL image format definitions.

### Pixel Formats

- `espdl.RGB888` (default)
- `espdl.RGB565`
- `espdl.GRAYSCALE`

### Model located in VFS or on SD-Card

To access a model that is located in the virtual file system (VFS), you need to 
pass the full path of the model's location via the model attribute at object creation.
If the model is on an SD-Card, you need to mount it into the micropython file system first.

```python
Det = CocoDetector(model="path/to/the/model.espdl")
```

This feature has to be activated at compile time via the respective CONFIG_<Name>_MODEL_IN_SDCARD macro.
Note: at the moment, only the CocoDetector supports this feature.

### FaceDetector

The FaceDetector module detects faces in images and can optionally provide facial feature points.

#### Constructor

```python
FaceDetector(width=320, height=240, pixel_format=espdl.RGB888, features=True)
```

**Parameters:**

- `width` (int, optional): Input image width. Default: 320
- `height` (int, optional): Input image height. Default: 240
- `pixel_format` (int, optional): Input image pixel format. Default: espdl.RGB888
- `features` (bool, optional): Whether to return facial feature points. Default: True

#### Methods

- **run(framebuffer)**
  
  Detects faces in the provided image.

  **Parameters:**
  - `framebuffer`: image data (required)

  **Returns:**
  List of dictionaries with detection results, each containing:
  - `score`: Detection confidence (float)
  - `box`: Bounding box coordinates [x1, y1, x2, y2]
  - `features`: Facial feature points [(x,y) coordinates for: left eye, right eye, nose, left mouth, right mouth] if enabled, None otherwise

### FaceRecognizer

The FaceRecognizer module manages a database of faces and can recognize previously enrolled faces.

#### Constructor

```python
FaceRecognizer(width=320, height=240, pixel_format=espdl.RGB888, features=True, db_path="face.db", model=None)
```

**Parameters:**

- `width` (int, optional): Input image width. Default: 320
- `height` (int, optional): Input image height. Default: 240
- `pixel_format` (int, optional): Input image pixel format. Default: espdl.RGB888
- `features` (bool, optional): Whether to return facial feature points. Default: True
- `db_path` (str, optional): Path to the face database file. Default: "face.db"
- `model` (str, optional): Feature extraction model to use ("MBF" or "MFN"). Default: None (uses default model)

#### Methods

- **run(framebuffer)**
  
  Detects and recognizes faces in the provided image.

  **Parameters:**
  - `framebuffer`: image data (required)

  **Returns:**
  List of dictionaries with recognition results, each containing:
  - `score`: Detection confidence
  - `box`: Bounding box coordinates [x1, y1, x2, y2]
  - `features`: Facial feature points (if enabled)
  - `person`: Recognition result containing:
    - `id`: Face ID
    - `similarity`: Match confidence (0-1)
    - `name`: Person name (if provided during enrollment)

- **enroll(framebuffer, validate=False, name=None)**
  
  Enrolls a new face in the database.

  **Parameters:**
  - `framebuffer`: image data
  - `validate` (bool, optional): Check if face is already enrolled. Default: False
  - `name` (str, optional): Name to associate with the face. Default: None

  **Returns:**
  - ID of the enrolled face

- **delete_face(id)**
  
  Deletes a face from the database.

  **Parameters:**
  - `id` (int): ID of the face to delete

- **print_database()**
  
  Prints the contents of the face database.

### HumanDetector and CatDetector

The HumanDetector module detects people in images. The CatDetector does the same for cats. Both modules provide bounding boxes for detected objects.

#### Constructor

```python
HumanDetector(width=320, height=240, pixel_format=espdl.RGB888) # For cats use CatDetector
```

**Parameters:**

- `width` (int, optional): Input image width. Default: 320
- `height` (int, optional): Input image height. Default: 240
- `pixel_format` (int, optional): Input image pixel format. Default: espdl.RGB888

#### Methods

- **run(framebuffer)**
  
  Detects people in the provided image.

  **Parameters:**
  - `framebuffer`: image data

  **Returns:**
  List of dictionaries with detection results, each containing:
  - `score`: Detection confidence
  - `box`: Bounding box coordinates [x1, y1, x2, y2]

### ImageNet

The ImageNet module classifies images into predefined categories.

#### Constructor

```python
ImageNet(width=320, height=240, pixel_format=espdl.RGB888)
```

**Parameters:**

- `width` (int, optional): Input image width. Default: 320
- `height` (int, optional): Input image height. Default: 240
- `pixel_format` (int, optional): Input image pixel format. Default: espdl.RGB888

#### Methods

- **run(framebuffer)**
  
  Classifies the provided image.

  **Parameters:**
  - `framebuffer`: image data

  **Returns:**
  List alternating between class names and confidence scores:
  `[class1, score1, class2, score2, ...]`

### QRReader

The `QRReader` module detects and decodes QR codes in images.

#### Constructor

```python
QRReader(width=320, height=240, pixel_format=espdl.RGB888)
```

**Parameters:**

- `width` (int, optional): Input image width. Default: 320
- `height` (int, optional): Input image height. Default: 240
- `pixel_format` (int, optional): Input image pixel format. Default: espdl.RGB888
- `rgb565_big_endian` (bool, optional): For RGB565 input, specifies if data is big-endian. Default: True.

#### Methods

- **run(framebuffer)**
  
  Detects and decodes QR codes in the provided image.

  **Parameters:**
  - `framebuffer`: image data (required)

  **Returns:**
  List of dictionaries, one per detected QR code. Each dictionary contains:
  - `data`: decoded payload string
  - `version`: QR code version (int)
  - `ecc_level`: error correction level as a single-letter string (`"L"`, `"M"`, `"Q"`, `"H"`)
  - `corners`: tuple of four (x,y) tuples describing the QR code corner coordinates
  - `box`: bounding box as tuple `(xmin, ymin, xmax, ymax)`

#### Example

```python
from espdl import QRReader
from jpeg import Decoder

dec = Decoder(pixel_format="RGB888")
img = dec.decode(jpeg_bytes)
qr = QRReader(320, 240)
results = qr.run(img)

if results:
    for r in results:
        print("payload:", r['data'])
        print("box:", r['box'])
        print("corners:", r['corners'])
        print("version:", r['version'], "ecc:", r['ecc_level'])
```

### COCO Detector

The COCO Detector module detects objects in images using the COCO dataset.

#### Constructor

```python
CocoDetector(width=320, height=240, pixel_format=espdl.RGB888, model=CONFIG_DEFAULT_COCO_DETECT_MODEL, param_copy=None, lazy_load=False, score_thr=None, nms_thr=None)
```

**Parameters:**

- `width` (int, optional): Input image width. Default: 320
- `height` (int, optional): Input image height. Default: 240
- `pixel_format` (int, optional): Input image pixel format. Default: espdl.RGB888
- `model`:
  - CONFIG_COCO_DETECT_MODEL_IN_FLASH_RODATA: (int, optional): COCO detection model to use. Default: CONFIG_DEFAULT_COCO_DETECT_MODEL
  - CONFIG_COCO_DETECT_MODEL_IN_SDCARD: (str, optional): Full path to the COCO detection model to use. Default: "models/coco_detect_yolo11n_320_s8_v3.espdl"
- `param_copy` (bool, optional): **Only available for flash-stored models (not SD card)**. Controls whether model parameters are copied to memory during initialization. When `None` (default), automatically determines based on available SPIRAM: if < 7MB SPIRAM, sets to `False` for memory efficiency; otherwise `True` for performance. Set explicitly to `True` for better performance with sufficient memory, or `False` to save memory at the cost of some performance.
- `lazy_load` (bool, optional): **Only available for flash-stored models (not SD card)**. Controls whether the model is loaded immediately (`False`, default) or on first use (`True`). Lazy loading can reduce initialization time and memory usage until the model is actually needed.
- `score_thr` (float, optional): Detection score threshold (0.0-1.0). Detections with scores below this threshold are filtered out. When `None` (default), uses 0.25
- `nms_thr` (float, optional): Non-maximum suppression threshold (0.0-1.0) for removing overlapping detections. Higher values allow more overlapping boxes. When `None` (default), uses 0.7

#### Methods

- **run(framebuffer)**
  
  Detects objects in the provided image.

  **Parameters:**
  - `framebuffer`: image data

  **Returns:**
  List of dictionaries with detection results, each containing:
  - `score`: Detection confidence
  - `box`: Bounding box coordinates [x1, y1, x2, y2]
  - `category`: Detected object class id

#### Attributes

The CocoDetector supports the following read/write attributes:

- `width` (int): Input image width
- `height` (int): Input image height
- `pixel_format` (int): Input image pixel format
- `score_thr` (float): Detection score threshold (0.0-1.0)
- `nms_thr` (float): Non-maximum suppression threshold (0.0-1.0)

**Example:**

```python
detector = CocoDetector(width=320, height=240)
# Read current thresholds
print(detector.score_thr)  # 0.25
print(detector.nms_thr)    # 0.7

# Adjust thresholds dynamically
detector.score_thr = 0.5  # Higher threshold = fewer but more confident detections
detector.nms_thr = 0.45   # Lower threshold = less overlapping boxes
```

## Usage Examples

### Face Detection Example

```python
from espdl import FaceDetector
import camera
from jpeg import Decoder

# Initialize components
cam = camera.Camera()
decoder = Decoder(pixel_format="RGB888")
face_detector = FaceDetector()

# Capture and process image
img = cam.capture()
framebuffer = decoder.decode(img)  # Convert to RGB888
results = face_detector.run(framebuffer)

if results:
    for face in results:
        print(f"Face detected with confidence: {face['score']}")
        print(f"Bounding box: {face['box']}")
        if face['features']:
            print(f"Facial features: {face['features']}")
```

### Face Recognition Example

```python
from espdl import FaceRecognizer
import camera
from jpeg import Decoder

# Initialize components
cam = camera.Camera()
decoder = Decoder(pixel_format="RGB888")
recognizer = FaceRecognizer(db_path="/faces.db")

# Enroll a face
img = cam.capture()
framebuffer = decoder.decode(img)
face_id = recognizer.enroll(framebuffer, name="John")
print(f"Enrolled face with ID: {face_id}")

# Later, recognize faces
img = cam.capture()
framebuffer = decoder.decode(img)
results = recognizer.run(framebuffer)

if results:
    for face in results:
        if face['person']:
            print(f"Recognized {face['person']['name']} (ID: {face['person']['id']})")
            print(f"Similarity: {face['person']['similarity']}")
```

## Benchmark Results

The following table shows the frames per second (fps) for different image sizes and models. The results are based on tests with a 2MP camera and an ESP32S3.

| Frame Size  | FaceDetector | HumanDetector |
|-------------|--------------|---------------|
| QQVGA       | 14.5         | 6.6           |
| R128x128    | 21           | 6.6           |
| QCIF        | 19.7         | 6.5           |
| HQVGA       | 18           | 6.3           |
| R240X240    | 16.7         | 6.1           |
| QVGA        | 15.2         | 6.6           |
| CIF         | 13           | 5.5           |
| HVGA        | 11.9         | 5.3           |
| VGA         | 8.2          | 4.4           |
| SVGA        | 6.2          | 3.8           |
| XGA         | 4.1          | 2.8           |
| HD          | 3.6          | 2.6           |

## Notes & Best Practices

1. **Image Format**: Always ensure input images are in the correct format. Use mp_jpeg for JPEG decoding from camera.

2. **Memory Management**: 
   - Close/delete detector objects when no longer needed
   - Consider memory constraints when choosing image dimensions

3. **Face Recognition**:
   - Enroll faces in good lighting conditions
   - Multiple enrollments of the same person can improve recognition
   - Use `validate=True` during enrollment to avoid duplicates

4. **Storage**:
   - Face database is persistent across reboots
   - Consider backing up the face database file

5. **Model Parameter Management (CocoDetector)**:
   - **Automatic mode** (recommended): Leave `param_copy=None` to let the system decide based on available SPIRAM
   - **Memory-constrained systems**: Use `param_copy=False` to save memory
   - **Performance-oriented systems**: Use `param_copy=True` for faster inference
   - **Lazy loading**: Use `lazy_load=True` to defer model loading until first use (default is `False` for immediate loading)
   - **Detection tuning**: Adjust `score_thr` (default 0.25) to control detection sensitivity - lower values detect more but may include false positives
   - **Overlap control**: Adjust `nms_thr` (default 0.7) to control how overlapping detections are merged - higher values keep more overlapping boxes
   - **SD card models**: Parameters `param_copy` and `lazy_load` have no effect for SD card models (warnings will be shown if set)

