# ESP32-S3 MicroPython: LittleFS Model Partition Guide

This guide shows how to store ESP-DL models in a separate LittleFS partition on the ESP32-S3 and access them from MicroPython. This is significantly faster than copying files via mpremote or Thonny.

## 📋 Overview

## 🗂️ Project Structure (Example)

```
boards/
├── partitions-dl_part.csv          # Partition layout
├── ESP32_GENERIC_S3/
│   ├── sdkconfig.dl_part           # ESP-IDF configuration
│   └── mpconfigvariant_DL_PART.cmake # MicroPython build config
└── test_models_access.py           # Test script for MicroPython
utils/
├── flash_models_littlefs.py        # Tool for flashing
└── LittleFS_Models_Flash_Guide.md  # This documentation
```

## 🔧 Configuration

### 1. Partition Table (`partitions-dl_part.csv`)

```csv
# Name,   Type, SubType, Offset,  Size, Flags
nvs,      data, nvs,     0x9000,  0x6000,
phy_init, data, phy,     0xf000,  0x1000,
factory,  app,  factory, 0x10000, 0x4F0000,
models,   data, 0xff,    0x500000, 0x800000,    # LittleFS for models
vfs,      data, fat,     0xD00000, 0x300000,    # Standard VFS
```

**Important parameters:**
- `models`: Partition name (freely configurable, but you might need to change it also in the flash tool)
- `data`: Partition type for data
- `0xff`: SubType for custom data (important for `esp32.Partition.find()`)

### 2. ESP-IDF Configuration (`sdkconfig.dl_part`)

```ini
# Custom partition table (use your own if needed)
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions-dl_part.csv"

# ESP-DL Model configuration (coco example)
CONFIG_COCO_DETECT_MODEL_IN_SDCARD=y
```

## 🛠️ Installation and Setup

### 1. Install dependencies

```bash
# Python littlefs-python package
pip install littlefs-python esptool
```

### 2. Create and flash LittleFS image

#### Manual method (simple commands):

For manual control or understanding the underlying process:

```bash
# Step 1: Create a directory with your models
mkdir temp_models
cp ./esp-dl/models/coco_detect/models/s3/coco_detect_yolo11n_320_s8_v1.espdl temp_models/
# Add more models as needed...

# Step 2: Create LittleFS image
python -m littlefs create --block-size=4096 --block-count=2048 temp_models/ models.img

# Step 3: Flash to ESP32-S3 at the correct offset (0x500000 = models partition)
python -m esptool --chip esp32s3 --port COM3 --baud 460800 write-flash 0x500000 models.img

# Step 4: Cleanup
rm -rf temp_models models.img
```

**Key parameters:**
- `--block-size=4096`: LittleFS block size (must match MicroPython VfsLfs2 expectations)
- `--block-count=2048`: Total blocks = 8MB partition / 4KB = 2048 blocks
- `0x500000`: Flash offset from partition table (must match models partition)

#### Automatic script (`flash_models_littlefs.py`):

The included Python script provides an easy-to-use interface with multiple selection options.

**Features:**
- Interactive category-based model selection
- Command-line options for automation
- Automatic size validation
- Progress indicators
- Smart model matching

**Usage options:**

```bash
# Interactive selection with categories
python3 flash_models_littlefs.py

# List all available models
python3 flash_models_littlefs.py --list

# Recommended compact S3 suite (9 models, ~6.74 MB)
python3 flash_models_littlefs.py --port COM3 --preset s3-suite

# Quick flash specific categories
python3 flash_models_littlefs.py --models coco,face

# Custom port
python3 flash_models_littlefs.py --port /dev/ttyACM0

# Custom partition table
python3 flash_models_littlefs.py --partition-table my_partitions.csv --partition-label my_models

# Help
python3 flash_models_littlefs.py --help
```

**Example workflow:**
```bash
cd /path/to/your/boards/directory
python3 flash_models_littlefs.py --list          # See what's available
python3 flash_models_littlefs.py --models coco   # Flash COCO models quickly
# or
python3 flash_models_littlefs.py                 # Interactive selection
```

**Advanced configuration:**
The tool automatically reads partition configuration from `partitions-dl_part.csv`. For different partition layouts:
```bash
# Use custom partition table
python3 flash_models_littlefs.py --partition-table partitions-16mb.csv

# Use different partition label
python3 flash_models_littlefs.py --partition-label ai_models
```

## 📱 MicroPython Usage

### 1. Mount partition

```python
import esp32
import os

# Find partition (SubType 0xff, Label 'models')
partitions = esp32.Partition.find(type=esp32.Partition.TYPE_DATA, subtype=0xff, label='models')

if partitions:
    p = partitions[0]
    print(f"Partition found: {p.info()}")
    
    # Mount as LittleFS
    os.mount(os.VfsLfs2(p), '/models')
    print("Models partition mounted at /models")
    
    # List available models
    print("Available models:")
    for root, dirs, files in os.walk('/models'):
        for file in files:
            print(f"  {os.path.join(root, file).replace('/models/', '')}")
else:
    print("Models partition not found!")
```

### 2. Test script (`test_models_access.py`)

```python
import esp32
import os

def list_files_recursive(path, prefix=""):
    try:
        items = os.listdir(path)
        for item in items:
            item_path = path + "/" + item if path != "/" else "/" + item
            try:
                # Try to list the item as directory
                os.listdir(item_path)
                # If successful, it's a directory - recurse
                print(f"  📁 {prefix}{item}/")
                list_files_recursive(item_path, prefix + "  ")
            except OSError:
                # If it fails, it's a file
                try:
                    stat = os.stat(item_path)
                    size_mb = stat[6] / (1024 * 1024)  # Size in MB
                    print(f"  📄 {prefix}{item} ({size_mb:.1f} MB)")
                except:
                    print(f"  📄 {prefix}{item}")
    except OSError as e:
        print(f"Error reading {path}: {e}")

def main():
    p1 = esp32.Partition.find(type=esp32.Partition.TYPE_DATA, subtype=0xff, label='models')
    if not p1:
        print("❌ Partition 'models' not found!")
        return

    partition = p1[0]
    print(f"✅ Partition found: {partition.info()}")

    try:
        vfs = os.VfsLfs2(partition)
        os.mount(vfs, '/models')
        print("✅ LittleFS mounted at /models")
    except OSError as e:
        print(f"❌ Failed to mount LittleFS: {e}")
        print("💡 Partition might be empty or not formatted as LittleFS")
        return

    print("\n📂 Models in partition:")
    try:
        list_files_recursive("/models")
    except Exception as e:
        print(f"❌ Error listing files: {e}")

if __name__ == "__main__":
    main()

```

## 🚀 Custom Usage

1. **Adjust partition table**: Copy `../boards/partitions-dl_part.csv` and adjust sizes
2. **Create SDK config**: Create `../boards/sdkconfig.dl_part` with your settings  
3. **Adjust flash tool**: Adapt paths in `flash_models_littlefs.py` (now in utils/)

## 🎯 Flash Tool Features

The enhanced flash tool offers flexible model selection:

### Selection modes:
1. **Category-based selection**
   - Browse by model categories (coco_detect, human_face_detect, etc.)
   - Select entire categories or specific models within categories
   
2. **Individual model selection**
   - Browse all models from all categories
   - Select specific models by index

### Command line options:
- `--list`: List all available models
- `--models coco,face`: Quick flash specific categories
- `--port /dev/ttyACM0`: Custom serial port
- `--models-path ../path/to/models`: Custom models directory

### Interactive features:
- Smart category matching (e.g., "coco" matches "coco_detect")
- Size validation before flashing
- Progress indicators
- Automatic cleanup of temporary files

## 🔍 Troubleshooting

### Partition not found
```python
# List all partitions
for p in esp32.Partition.find():
    print(f"Label: {p.info()[4]}, Type: {p.info()[1]}, SubType: {p.info()[2]}")
```

### Mount errors
```python
# Check partition details
p = esp32.Partition.find(type=esp32.Partition.TYPE_DATA, subtype=0xff)[0]
print(f"Partition: {p.info()}")

# Test different VFS types
try:
    os.mount(os.VfsLfs2(p), '/models')
    print("LittleFS successful")
except:
    try:
        os.mount(os.VfsFat(p), '/models')
        print("FAT successful")
    except:
        print("Both VFS types failed")
```

### Size issues
- Increase partition size in CSV file
- Select fewer or smaller models
- Adjust block count in LittleFS

## 📊 Partition Size Recommendations

| Flash Size | Models Partition | Description |
|------------|------------------|-------------|
| 8MB        | 2-4MB           | 1-2 large models |
| 16MB       | 8MB             | 4-8 models |
| 32MB       | 16MB            | Complete model suite |

## 🔗 References

- [ESP32 Partition Tables](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/partition-tables.html)
- [MicroPython VFS](https://docs.micropython.org/en/latest/library/os.html#filesystem-mounting)
- [LittleFS Python](https://pypi.org/project/littlefs-python/)
- [esptool Documentation](https://docs.espressif.com/projects/esptool/en/latest/)

This solution provides maximum speed and reliability when transferring ESP-DL models to the ESP32-S3!
