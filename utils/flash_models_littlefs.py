#!/usr/bin/env python3
"""
ESP32-S3 LittleFS Model Flash Tool
Creates LittleFS images with ESP-DL models and flashes them with esptool.

Usage:
    python flash_models_littlefs.py                         # Interactive selection
    python flash_models_littlefs.py --list                  # List all models
    python flash_models_littlefs.py --preset s3-suite       # Recommended compact S3 suite
    python flash_models_littlefs.py --models coco,face      # Flash specific categories
    python flash_models_littlefs.py --files path1,path2     # Flash exact model filenames
    python flash_models_littlefs.py --port COM4 --preset s3-suite
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Dict, List, Optional, Tuple

SCRIPT_DIR = Path(__file__).resolve().parent
MODELS_BASE_PATH = SCRIPT_DIR / ".." / "esp-dl" / "models"
PARTITION_TABLE_FILE = SCRIPT_DIR / ".." / "boards" / "partitions-dl_part.csv"
MODELS_PARTITION_LABEL = "models"
BLOCK_SIZE = 4096
DEFAULT_SERIAL_PORT = "COM4" if os.name == "nt" else "/dev/ttyUSB0"

# Compact S3 model suite (~6.5 MB total) that fits comfortably in an 8 MB models partition
PRESETS = {
    "s3-suite": [
        "human_face_detect/human_face_detect_msr_s8_v1.espdl",
        "human_face_detect/human_face_detect_mnp_s8_v1.espdl",
        "human_face_recognition/human_face_feat_mfn_s8_v1.espdl",
        "pedestrian_detect/pedestrian_detect_pico_s8_v1.espdl",
        "cat_detect/espdet_pico_224_224_cat.espdl",
        "dog_detect/espdet_pico_224_224_dog.espdl",
        "hand_detect/espdet_pico_224_224_hand.espdl",
        "hand_gesture_recognition/mobilenetv2_0_5_128_128_gesture.espdl",
        "coco_detect/coco_detect_yolo11n_320_s8_v1.espdl",
    ],
    "s3-pose": [
        "human_face_detect/human_face_detect_msr_s8_v1.espdl",
        "human_face_detect/human_face_detect_mnp_s8_v1.espdl",
        "pedestrian_detect/pedestrian_detect_pico_s8_v1.espdl",
        "hand_detect/espdet_pico_224_224_hand.espdl",
        "hand_gesture_recognition/mobilenetv2_0_5_128_128_gesture.espdl",
        "coco_pose/coco_pose_yolo11n_pose_s8_v2.espdl",
    ],
    "s3-vision": [
        "human_face_detect/human_face_detect_msr_s8_v1.espdl",
        "human_face_detect/human_face_detect_mnp_s8_v1.espdl",
        "coco_detect/coco_detect_yolo11n_320_s8_v1.espdl",
        "imagenet_cls/imagenet_cls_mobilenetv2_s8_v1.espdl",
    ],
}


def parse_partition_table(csv_file: Path, partition_label: str) -> Tuple[int, int]:
    """Parse partition table CSV to get offset and size for a specific partition."""
    try:
        if not csv_file.exists():
            raise FileNotFoundError(f"Partition table not found: {csv_file}")

        with open(csv_file, "r", encoding="utf-8") as f:
            for line in f:
                line = line.strip()
                if line.startswith("#") or not line:
                    continue
                parts = [part.strip() for part in line.split(",")]
                if len(parts) >= 5 and parts[0] == partition_label:
                    offset = int(parts[3], 16) if parts[3].startswith("0x") else int(parts[3])
                    size = int(parts[4], 16) if parts[4].startswith("0x") else int(parts[4])
                    print(f"[INFO] Partition '{partition_label}': offset={offset:#x}, size={size / (1024 * 1024):.2f} MB")
                    return offset, size

        raise ValueError(f"Partition '{partition_label}' not found in {csv_file}")
    except (FileNotFoundError, ValueError, OSError) as e:
        print(f"[WARN] {e}; using defaults offset=0x400000, size=0x800000")
        return 0x400000, 0x800000


class ModelFlashTool:
    def __init__(
        self,
        models_path: Path,
        partition_offset: int,
        partition_size: int,
        block_size: int = BLOCK_SIZE,
    ):
        self.models_path = Path(models_path)
        self.models_data: Dict[str, List[Tuple[str, str, int]]] = {}
        self.partition_offset = partition_offset
        self.partition_size = partition_size
        self.block_size = block_size
        self.block_count = self.partition_size // self.block_size

    def find_espdl_models(self) -> Dict[str, List[Tuple[str, str, int]]]:
        """Find all .espdl models organized by categories (models/s3/*.espdl)."""
        models: Dict[str, List[Tuple[str, str, int]]] = {}
        if not self.models_path.exists():
            print(f"[ERROR] Models path not found: {self.models_path}")
            return {}

        for category_dir in sorted(self.models_path.iterdir()):
            if not category_dir.is_dir():
                continue
            models_subdir = category_dir / "models" / "s3"
            if models_subdir.exists():
                espdl_files = []
                for espdl_file in sorted(models_subdir.glob("*.espdl")):
                    rel_path = f"{category_dir.name}/{espdl_file.name}"
                    try:
                        espdl_files.append((rel_path, str(espdl_file), espdl_file.stat().st_size))
                    except FileNotFoundError:
                        continue
                if espdl_files:
                    espdl_files.sort(key=lambda x: x[2])
                    models[category_dir.name] = espdl_files

        self.models_data = models
        return models

    def list_all_models(self) -> None:
        models = self.find_espdl_models()
        if not models:
            print("[ERROR] No .espdl models found!")
            return

        print("\nAvailable ESP-DL S3 Models")
        print("=" * 65)
        total_models = 0
        total_size = 0
        for category, model_list in models.items():
            print(f"\n[{category}]")
            for rel_path, _, size in model_list:
                print(f"  - {rel_path:<52} ({size / (1024 * 1024):5.2f} MB)")
                total_models += 1
                total_size += size
        print(f"\nTotal: {total_models} models ({total_size / (1024 * 1024):.2f} MB)")
        print(f"Partition capacity: {self.partition_size / (1024 * 1024):.2f} MB")
        print("\nPresets:")
        for name, items in PRESETS.items():
            print(f"  --preset {name:<10} ({len(items)} models)")

    def _index_by_rel(self) -> Dict[str, Tuple[str, str, int]]:
        if not self.models_data:
            self.find_espdl_models()
        idx = {}
        for model_list in self.models_data.values():
            for entry in model_list:
                idx[entry[0]] = entry
        return idx

    def select_by_rel_paths(self, rel_paths: List[str]) -> List[Tuple[str, str, int]]:
        idx = self._index_by_rel()
        selected = []
        for rel in rel_paths:
            rel = rel.strip().replace("\\", "/")
            if rel in idx:
                selected.append(idx[rel])
            else:
                matches = [v for k, v in idx.items() if rel in k]
                if matches:
                    selected.extend(matches)
                else:
                    print(f"[WARN] Model not found: {rel}")
        # Deduplicate while preserving order
        seen = set()
        unique = []
        for item in selected:
            if item[0] not in seen:
                seen.add(item[0])
                unique.append(item)
        return unique

    def quick_select_by_categories(self, category_names: List[str]) -> List[Tuple[str, str, int]]:
        if not self.models_data:
            self.find_espdl_models()
        selected = []
        for name in category_names:
            for category in self.models_data:
                if name.lower() in category.lower():
                    selected.extend(self.models_data[category])
                    print(f"[INFO] Added category: {category}")
        return selected

    def interactive_selection(self) -> List[Tuple[str, str, int]]:
        if not self.models_data:
            self.find_espdl_models()
        all_models = [item for lst in self.models_data.values() for item in lst]
        print("\nAvailable models:")
        for i, (rel_path, _, size) in enumerate(all_models, 1):
            print(f"  {i:2d}. {rel_path:<52} ({size / (1024 * 1024):5.2f} MB)")
        print("\nEnter numbers separated by comma, 'all', or a preset name (e.g. s3-suite):")
        choice = input("Selection: ").strip()
        if choice in PRESETS:
            return self.select_by_rel_paths(PRESETS[choice])
        if choice.lower() == "all":
            return all_models
        selected = []
        for tok in choice.split(","):
            tok = tok.strip()
            if tok.isdigit():
                i = int(tok) - 1
                if 0 <= i < len(all_models):
                    selected.append(all_models[i])
        return selected

    def create_littlefs_image(self, selected_models: List[Tuple[str, str, int]], output_path: str) -> bool:
        print(f"\n[BUILD] Creating LittleFS image: {output_path}")
        print(f"   block_size={self.block_size}, block_count={self.block_count} ({self.partition_size / (1024 * 1024):.2f} MB)")
        try:
            with tempfile.TemporaryDirectory() as temp_dir:
                staging_dir = Path(temp_dir) / "models"
                staging_dir.mkdir()
                for rel_path, full_path, size in selected_models:
                    dest_file = staging_dir / rel_path
                    dest_file.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(full_path, dest_file)
                    print(f"   + {rel_path} ({size / (1024 * 1024):.2f} MB)")

                cmd = [
                    sys.executable,
                    "-m",
                    "littlefs",
                    "create",
                    f"--block-size={self.block_size}",
                    f"--block-count={self.block_count}",
                    str(staging_dir),
                    output_path,
                ]
                subprocess.run(cmd, check=True, capture_output=True, text=True)
                print(f"[OK] Image created: {os.path.getsize(output_path) / (1024 * 1024):.2f} MB")
                return True
        except subprocess.CalledProcessError as e:
            print(f"[ERROR] Failed to create LittleFS image:\n{e.stdout}\n{e.stderr}")
            return False
        except OSError as e:
            print(f"[ERROR] File operation error: {e}")
            return False

    def flash_to_esp32(self, image_path: str, port: str, baud: int = 460800) -> bool:
        print(f"\n[FLASH] Flashing {image_path} to {port} at offset 0x{self.partition_offset:X} (baud={baud})...")
        cmd = [
            sys.executable,
            "-m",
            "esptool",
            "--chip",
            "esp32s3",
            "--port",
            port,
            "--baud",
            str(baud),
            "write-flash",
            f"0x{self.partition_offset:X}",
            image_path,
        ]
        try:
            subprocess.run(cmd, check=True)
            print("[OK] Flash completed successfully!")
            return True
        except subprocess.CalledProcessError as e:
            print(f"[ERROR] Flashing failed (exit {e.returncode})")
            return False


def check_dependencies(flash: bool) -> bool:
    missing = []
    try:
        import littlefs  # noqa: F401
    except ImportError:
        missing.append("littlefs-python")
    if flash:
        try:
            import esptool  # noqa: F401
        except ImportError:
            missing.append("esptool")
    if missing:
        print(f"[ERROR] Missing packages: {', '.join(missing)}")
        print(f"Install with: {sys.executable} -m pip install {' '.join(missing)}")
        return False
    return True


def parse_arguments():
    parser = argparse.ArgumentParser(description="ESP32-S3 LittleFS Model Flash Tool")
    parser.add_argument("--list", action="store_true", help="List available S3 models and presets")
    parser.add_argument("--preset", choices=sorted(PRESETS.keys()), help="Use a predefined model preset")
    parser.add_argument("--models", type=str, help="Comma-separated category names")
    parser.add_argument("--files", type=str, help="Comma-separated relative model paths")
    parser.add_argument("--port", type=str, default=DEFAULT_SERIAL_PORT, help=f"Serial port (default: {DEFAULT_SERIAL_PORT})")
    parser.add_argument("--baud", type=int, default=460800, help="Flash baud rate (default: 460800)")
    parser.add_argument("--output", type=str, help="Save image to file instead of deleting it")
    parser.add_argument("--no-flash", action="store_true", help="Only create the LittleFS image, do not flash")
    parser.add_argument("--models-path", type=str, default=str(MODELS_BASE_PATH), help="Path to esp-dl/models")
    parser.add_argument("--partition-table", type=str, default=str(PARTITION_TABLE_FILE), help="Partition table CSV")
    parser.add_argument("--partition-label", type=str, default=MODELS_PARTITION_LABEL, help="Partition label")
    return parser.parse_args()


def main():
    args = parse_arguments()
    partition_offset, partition_size = parse_partition_table(Path(args.partition_table), args.partition_label)
    tool = ModelFlashTool(Path(args.models_path), partition_offset, partition_size, BLOCK_SIZE)

    if args.list:
        tool.list_all_models()
        return

    if not check_dependencies(flash=not args.no_flash):
        sys.exit(1)

    if not tool.find_espdl_models():
        sys.exit(1)

    if args.preset:
        selected = tool.select_by_rel_paths(PRESETS[args.preset])
    elif args.files:
        selected = tool.select_by_rel_paths(args.files.split(","))
    elif args.models:
        selected = tool.quick_select_by_categories([m.strip() for m in args.models.split(",")])
    else:
        selected = tool.interactive_selection()

    if not selected:
        print("[ERROR] No models selected.")
        sys.exit(1)

    total_mb = sum(size for _, _, size in selected) / (1024 * 1024)
    max_mb = partition_size / (1024 * 1024)
    print(f"\n[INFO] Selected {len(selected)} models: {total_mb:.2f} MB / {max_mb:.2f} MB")
    if total_mb >= max_mb * 0.96:
        print("[ERROR] Models are too large for the partition (leaving space for LittleFS metadata)!")
        sys.exit(1)

    image_path = args.output or "models_littlefs.img"
    keep_image = bool(args.output)
    try:
        if not tool.create_littlefs_image(selected, image_path):
            sys.exit(1)
        if not args.no_flash:
            if not tool.flash_to_esp32(image_path, args.port, baud=args.baud):
                sys.exit(1)
            print("\n[SUCCESS] Mount in MicroPython with:")
            print("  import esp32, os")
            print(f"  p = esp32.Partition.find(type=esp32.Partition.TYPE_DATA, subtype=0xff, label='{args.partition_label}')[0]")
            print("  os.mount(os.VfsLfs2(p), '/models')")
    finally:
        if not keep_image and os.path.exists(image_path):
            os.unlink(image_path)


if __name__ == "__main__":
    main()
