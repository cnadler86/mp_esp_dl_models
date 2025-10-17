#!/usr/bin/env python3
"""
ESP32-S3 LittleFS Model Flash Tool
Creates LittleFS images with ESP-DL models and flashes them with esptool

Based on the solution:
python -m littlefs create --block-size=4096 --block-count=2048 source_dir/ image.img
esptool.py write_flash 0x400000 image.img

Usage:
    python3 flash_models_littlefs.py                    # Interactive selection
    python3 flash_models_littlefs.py --list             # List all models
    python3 flash_models_littlefs.py --models coco,face # Flash specific categories
    python3 flash_models_littlefs.py --help             # Show help
"""

import os
import sys
import subprocess
import tempfile
import shutil
import argparse
from pathlib import Path
from typing import List, Tuple, Dict, Optional

# Configuration - Adjust to your setup
MODELS_BASE_PATH = "../esp-dl/models"  # Relative to utils/
PARTITION_TABLE_FILE = (
    "../boards/partitions-dl_part.csv"  # Partition table file in boards/
)
MODELS_PARTITION_LABEL = "models"  # Label of the models partition
BLOCK_SIZE = 4096
DEFAULT_SERIAL_PORT = "/dev/ttyUSB0"


def parse_partition_table(csv_file: str, partition_label: str) -> Tuple[int, int]:
    """Parse partition table CSV to get offset and size for a specific partition."""
    try:
        csv_path = Path(csv_file)
        if not csv_path.exists():
            raise FileNotFoundError(f"Partition table not found: {csv_file}")

        with open(csv_path, "r", encoding="utf-8") as f:
            for line in f:
                line = line.strip()
                # Skip comments and empty lines
                if line.startswith("#") or not line:
                    continue

                # Parse CSV line: Name, Type, SubType, Offset, Size, Flags
                parts = [part.strip() for part in line.split(",")]
                if len(parts) >= 5:
                    name = parts[0]
                    if name == partition_label:
                        offset_str = parts[3]
                        size_str = parts[4]

                        # Parse hex values
                        offset = (
                            int(offset_str, 16)
                            if offset_str.startswith("0x")
                            else int(offset_str)
                        )
                        size = (
                            int(size_str, 16)
                            if size_str.startswith("0x")
                            else int(size_str)
                        )

                        print(f"[INFO] Partition '{partition_label}' found:")
                        print(f"   Offset: {offset_str} ({offset:#x})")
                        print(f"   Size: {size_str} ({size / (1024 * 1024):.1f} MB)")

                        return offset, size

        raise ValueError(f"Partition '{partition_label}' not found in {csv_file}")

    except (FileNotFoundError, ValueError, OSError) as e:
        print(f"[ERROR] Error parsing partition table: {e}")
        print("[INFO] Using default values: offset=0x400000, size=0x800000")
        return 0x400000, 0x800000  # Fallback defaults


# Parse partition configuration
PARTITION_OFFSET, PARTITION_SIZE = parse_partition_table(
    PARTITION_TABLE_FILE, MODELS_PARTITION_LABEL
)
BLOCK_COUNT = PARTITION_SIZE // BLOCK_SIZE


class ModelFlashTool:
    def __init__(
        self,
        models_path: str,
        partition_offset: Optional[int] = None,
        partition_size: Optional[int] = None,
        block_size: Optional[int] = None,
    ):
        self.models_path = Path(models_path)
        self.models_data: Dict[str, List[Tuple[str, str, int]]] = {}
        self.partition_offset = partition_offset or PARTITION_OFFSET
        self.partition_size = partition_size or PARTITION_SIZE
        self.block_size = block_size or BLOCK_SIZE
        self.block_count = self.partition_size // self.block_size

    def find_espdl_models(self) -> Dict[str, List[Tuple[str, str, int]]]:
        """Find all .espdl models organized by categories."""
        models = {}

        if not self.models_path.exists():
            print(f"[ERROR] Models path not found: {self.models_path}")
            return {}

        for category_dir in self.models_path.iterdir():
            if not category_dir.is_dir():
                continue

            category_name = category_dir.name
            models_subdir = category_dir / "models" / "s3"

            if models_subdir.exists():
                espdl_files = []
                for espdl_file in models_subdir.glob("*.espdl"):
                    rel_path = f"{category_name}/{espdl_file.name}"
                    try:
                        size = espdl_file.stat().st_size
                        espdl_files.append((rel_path, str(espdl_file), size))
                    except FileNotFoundError:
                        continue

                if espdl_files:
                    # Sort by size (smallest first)
                    espdl_files.sort(key=lambda x: x[2])
                    models[category_name] = espdl_files

        self.models_data = models
        return models

    def list_all_models(self) -> None:
        """List all available models."""
        models = self.find_espdl_models()

        if not models:
            print("[ERROR] No .espdl models found!")
            return

        print("\\n[LIST] Available ESP-DL Models")
        print("=" * 50)

        total_models = 0
        total_size = 0

        for category, model_list in models.items():
            print(f"\\n[FOLDER] {category.upper()}:")
            for rel_path, _, size in model_list:
                size_mb = size / (1024 * 1024)
                print(f"   • {rel_path:<40} ({size_mb:5.1f} MB)")
                total_models += 1
                total_size += size

        print(
            f"\\n[INFO] Summary: {total_models} models, {total_size / (1024 * 1024):.1f} MB total"
        )
        print(f"[SIZE] Partition size: {self.partition_size / (1024 * 1024):.1f} MB")

    def display_categories(self) -> None:
        """Display available categories for selection."""
        if not self.models_data:
            self.find_espdl_models()

        print("\\n[COPY] Available Categories:")
        print("-" * 30)

        for i, (category, model_list) in enumerate(self.models_data.items(), 1):
            total_size = sum(size for _, _, size in model_list) / (1024 * 1024)
            print(
                f"  {i:2d}. {category:<20} ({len(model_list)} models, {total_size:5.1f} MB)"
            )

    def display_models_in_category(self, category: str) -> None:
        """Display models in a specific category."""
        if category not in self.models_data:
            print(f"[ERROR] Category '{category}' not found!")
            return

        model_list = self.models_data[category]
        print(f"\\n[FOLDER] Models in '{category}':")
        print("-" * 40)

        for i, (rel_path, _, size) in enumerate(model_list, 1):
            size_mb = size / (1024 * 1024)
            model_name = Path(rel_path).name
            print(f"  {i:2d}. {model_name:<30} ({size_mb:5.1f} MB)")

    def select_categories(self) -> List[str]:
        """Interactive category selection."""
        if not self.models_data:
            self.find_espdl_models()

        if not self.models_data:
            return []

        self.display_categories()

        print(
            f"\\nSelect categories (1-{len(self.models_data)}, multiple with comma, 'all' for all):"
        )
        print("Examples: '1,3,5' or 'all' or 'coco,face'")

        selection = input("Selection: ").strip()

        if selection.lower() == "all":
            return list(self.models_data.keys())

        selected_categories = []

        # Try numeric selection first
        if selection.replace(",", "").replace(" ", "").isdigit():
            try:
                indices = [int(x.strip()) - 1 for x in selection.split(",")]
                category_list = list(self.models_data.keys())
                for idx in indices:
                    if 0 <= idx < len(category_list):
                        selected_categories.append(category_list[idx])
                    else:
                        print(f"[WARNING]  Index {idx + 1} is invalid.")
            except ValueError:
                pass
        else:
            # Try name-based selection
            for name in selection.split(","):
                name = name.strip()
                # Partial matching
                matches = [
                    cat
                    for cat in self.models_data.keys()
                    if name.lower() in cat.lower()
                ]
                if matches:
                    selected_categories.extend(matches)
                else:
                    print(f"[WARNING]  Category '{name}' not found.")

        return list(set(selected_categories))  # Remove duplicates

    def select_models_in_categories(
        self, categories: List[str]
    ) -> List[Tuple[str, str, int]]:
        """Select specific models within categories."""
        if not categories:
            return []

        selected_models = []

        for category in categories:
            if category not in self.models_data:
                continue

            model_list = self.models_data[category]

            print(f"\\n[FOLDER] Category: {category}")
            self.display_models_in_category(category)

            print(
                f"\\nSelect models from '{category}' (1-{len(model_list)}, multiple with comma, 'all' for all, 'skip' to skip):"
            )
            selection = input("Selection: ").strip()

            if selection.lower() == "skip":
                continue
            elif selection.lower() == "all":
                selected_models.extend(model_list)
            else:
                try:
                    indices = [int(x.strip()) - 1 for x in selection.split(",")]
                    for idx in indices:
                        if 0 <= idx < len(model_list):
                            selected_models.append(model_list[idx])
                        else:
                            print(
                                f"[WARNING]  Index {idx + 1} is invalid in category '{category}'."
                            )
                except ValueError:
                    print(f"[ERROR] Invalid input for category '{category}', skipping.")

        return selected_models

    def quick_select_by_categories(
        self, category_names: List[str]
    ) -> List[Tuple[str, str, int]]:
        """Quick selection by category names (for command line usage)."""
        if not self.models_data:
            self.find_espdl_models()

        selected_models = []

        for name in category_names:
            matches = [
                cat for cat in self.models_data.keys() if name.lower() in cat.lower()
            ]
            for category in matches:
                selected_models.extend(self.models_data[category])
                print(f"[FOLDER] Added all models from category: {category}")

        return selected_models

    def interactive_selection(self) -> List[Tuple[str, str, int]]:
        """Full interactive model selection."""
        if not self.models_data:
            self.find_espdl_models()

        if not self.models_data:
            print("[ERROR] No models found!")
            return []

        print("\\n[SELECT] Model Selection Mode")
        print("1. Select by categories (recommended)")
        print("2. Show all models and select individually")

        choice = input("\\nChoose mode (1/2): ").strip()

        if choice == "2":
            return self._select_individual_models()
        else:
            categories = self.select_categories()
            if not categories:
                print("[ERROR] No categories selected.")
                return []

            print(f"\\n[OK] Selected categories: {', '.join(categories)}")
            print(
                "Do you want to select all models from these categories or choose specific ones?"
            )
            print("1. All models from selected categories")
            print("2. Choose specific models")

            choice = input("Choose (1/2): ").strip()

            if choice == "2":
                return self.select_models_in_categories(categories)
            else:
                selected_models = []
                for category in categories:
                    selected_models.extend(self.models_data[category])
                return selected_models

    def _select_individual_models(self) -> List[Tuple[str, str, int]]:
        """Select individual models from all categories."""
        all_models = []
        for _, model_list in self.models_data.items():
            all_models.extend(model_list)

        print("\\n[LIST] All Available Models:")
        print("-" * 50)

        for i, (rel_path, _, size) in enumerate(all_models, 1):
            size_mb = size / (1024 * 1024)
            print(f"  {i:3d}. {rel_path:<40} ({size_mb:5.1f} MB)")

        print(
            f"\\nSelect models (1-{len(all_models)}, multiple with comma, 'all' for all):"
        )
        selection = input("Selection: ").strip()

        if selection.lower() == "all":
            return all_models

        selected_models = []
        try:
            indices = [int(x.strip()) - 1 for x in selection.split(",")]
            for idx in indices:
                if 0 <= idx < len(all_models):
                    selected_models.append(all_models[idx])
                else:
                    print(f"[WARNING]  Index {idx + 1} is invalid.")
        except ValueError:
            print("[ERROR] Invalid input!")
            return []

        return selected_models

    def create_littlefs_image(
        self, selected_models: List[Tuple[str, str, int]], output_path: str
    ) -> bool:
        """Create LittleFS image with selected models."""
        print(f"\\n[BUILD] Creating LittleFS image: {output_path}")
        print(f"   Block size: {self.block_size}, Block count: {self.block_count}")

        try:
            with tempfile.TemporaryDirectory() as temp_dir:
                staging_dir = Path(temp_dir) / "models"
                staging_dir.mkdir()

                # Copy selected models
                print("[COPY] Copying models...")
                for rel_path, full_path, size in selected_models:
                    dest_file = staging_dir / rel_path
                    dest_file.parent.mkdir(parents=True, exist_ok=True)

                    try:
                        shutil.copy2(full_path, dest_file)
                        size_mb = size / (1024 * 1024)
                        print(f"   [OK] {rel_path} ({size_mb:.1f} MB)")
                    except FileNotFoundError:
                        print(f"   [ERROR] {rel_path} (file not found)")
                        return False

                # Create LittleFS image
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

                print(f"[RUN] Running: {' '.join(cmd)}")
                subprocess.run(cmd, check=True, capture_output=True, text=True)

                print("[OK] LittleFS image created successfully!")

                # Show image size
                image_size = os.path.getsize(output_path) / (1024 * 1024)
                print(f"[SIZE] Image size: {image_size:.1f} MB")

                return True

        except subprocess.CalledProcessError as e:
            print("[ERROR] Error creating LittleFS image:")
            print(f"   Command: {' '.join(e.cmd)}")
            print(f"   Return code: {e.returncode}")
            if e.stdout:
                print(f"   Stdout: {e.stdout}")
            if e.stderr:
                print(f"   Stderr: {e.stderr}")
            return False
        except (OSError, IOError) as e:
            print(f"[ERROR] File operation error: {e}")
            return False

    def flash_to_esp32(self, image_path: str, port: str) -> bool:
        """Flash LittleFS image to ESP32-S3 with esptool."""
        print("\\n[FLASH] Flashing image to ESP32-S3...")
        print(f"   Port: {port}")
        print(f"   Offset: 0x{self.partition_offset:X}")

        # Find esptool executable
        esptool_cmd = "esptool"
        if shutil.which("esptool.exe"):
            esptool_cmd = "esptool.exe"
        elif shutil.which("esptool"):
            esptool_cmd = "esptool"
        else:
            # Try in Python's Scripts directory
            python_dir = Path(sys.executable).parent
            if (python_dir / "esptool.exe").exists():
                esptool_cmd = str(python_dir / "esptool.exe")
            elif (python_dir / "esptool").exists():
                esptool_cmd = str(python_dir / "esptool")

        try:
            cmd = [
                esptool_cmd,
                "--chip",
                "esp32s3",
                "--port",
                port,
                "--baud",
                "921600",
                "write_flash",
                f"0x{self.partition_offset:X}",
                image_path,
            ]

            print(f"[RUN] Running: {' '.join(cmd)}")
            subprocess.run(cmd, check=True)
            print("[OK] Flash operation completed successfully!")
            return True

        except subprocess.CalledProcessError as e:
            print("[ERROR] Error during flashing:")
            print(f"   Return code: {e.returncode}")
            print("Possible causes:")
            print("   - ESP32 not connected or wrong port")
            print("   - ESP32 not in download mode")
            print("   - No permission for serial port")
            return False


def check_dependencies() -> bool:
    """Check if all required tools are installed."""
    missing = []
    
    # Check for esptool - either system-wide or in current Python environment
    esptool_found = False
    if shutil.which("esptool") or shutil.which("esptool.exe"):
        esptool_found = True
    else:
        # Check in the same directory as current Python executable
        python_dir = Path(sys.executable).parent
        if (python_dir / "esptool.exe").exists() or (python_dir / "esptool").exists():
            esptool_found = True
    
    if not esptool_found:
        missing.append(("esptool", "pip install esptool"))
    
    # Check if python is available
    if not sys.executable:
        missing.append(("python", "Python should be available"))

    # Check littlefs-python module
    try:
        import importlib.util
        spec = importlib.util.find_spec("littlefs")
        if spec is None:
            missing.append(("littlefs-python", "pip install littlefs-python"))
    except ImportError:
        missing.append(("littlefs-python", "pip install littlefs-python"))

    if missing:
        print("[ERROR] Missing dependencies:")
        for dep, cmd in missing:
            print(f"   {dep}: {cmd}")
        return False

    print("[OK] All dependencies are installed")
    return True


def parse_arguments():
    """Parse command line arguments."""
    parser = argparse.ArgumentParser(
        description="ESP32-S3 LittleFS Model Flash Tool",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Examples:
  python3 flash_models_littlefs.py                    # Interactive selection
  python3 flash_models_littlefs.py --list             # List all models
  python3 flash_models_littlefs.py --models coco,face # Flash specific categories
  python3 flash_models_littlefs.py --port /dev/ttyACM0 # Custom port
        """,
    )

    parser.add_argument(
        "--list", action="store_true", help="List all available models and exit"
    )
    parser.add_argument(
        "--models", type=str, help="Comma-separated list of model categories to flash"
    )
    parser.add_argument(
        "--port",
        type=str,
        default=DEFAULT_SERIAL_PORT,
        help=f"Serial port (default: {DEFAULT_SERIAL_PORT})",
    )
    parser.add_argument(
        "--models-path",
        type=str,
        default=MODELS_BASE_PATH,
        help=f"Path to models directory (default: {MODELS_BASE_PATH})",
    )
    parser.add_argument(
        "--partition-table",
        type=str,
        default=PARTITION_TABLE_FILE,
        help=f"Partition table CSV file (default: {PARTITION_TABLE_FILE})",
    )
    parser.add_argument(
        "--partition-label",
        type=str,
        default=MODELS_PARTITION_LABEL,
        help=f"Models partition label (default: {MODELS_PARTITION_LABEL})",
    )

    return parser.parse_args()


def main():
    """Main function."""
    args = parse_arguments()

    # Parse partition configuration from command line arguments
    partition_offset, partition_size = parse_partition_table(
        args.partition_table, args.partition_label
    )

    print("[START] ESP32-S3 LittleFS Model Flash Tool")
    print("=" * 50)
    print("Based on:")
    print("  python -m littlefs create --block-size=4096 --block-count=2048")
    print("  esptool.py write_flash 0x400000")
    print()

    # Initialize tool
    tool = ModelFlashTool(
        args.models_path, partition_offset, partition_size, BLOCK_SIZE
    )

    # List models and exit if requested
    if args.list:
        tool.list_all_models()
        return

    # Check dependencies
    if not check_dependencies():
        sys.exit(1)

    # Find models
    print(f"[SEARCH] Searching for models in: {args.models_path}")
    models = tool.find_espdl_models()
    if not models:
        print("[ERROR] No .espdl models found!")
        print(f"Check the path: {os.path.abspath(args.models_path)}")
        sys.exit(1)

    total_models = sum(len(models[cat]) for cat in models)
    print(f"[OK] Found {total_models} models in {len(models)} categories")

    # Select models
    if args.models:
        # Command line model selection
        category_names = [name.strip() for name in args.models.split(",")]
        selected_models = tool.quick_select_by_categories(category_names)
    else:
        # Interactive selection
        selected_models = tool.interactive_selection()

    if not selected_models:
        print("[ERROR] No models selected.")
        sys.exit(1)

    # Check size
    total_size = sum(size for _, _, size in selected_models) / (1024 * 1024)
    max_size = partition_size / (1024 * 1024)

    print(f"\\n[INFO] Selected models ({len(selected_models)}):")
    for rel_path, _, size in selected_models:
        size_mb = size / (1024 * 1024)
        print(f"   • {rel_path} ({size_mb:.1f} MB)")

    print(f"\\n[SIZE] Total size: {total_size:.1f} MB / {max_size:.1f} MB")

    if total_size > max_size:
        print("[ERROR] Models are too large for the partition!")
        print("Reduce selection or increase partition size.")
        sys.exit(1)

    # Get confirmation
    print("\\n[READY]  Ready to flash:")
    print(f"   Models: {len(selected_models)}")
    print(f"   Size: {total_size:.1f} MB")
    print(f"   Port: {args.port}")
    print(f"   Offset: 0x{partition_offset:X}")

    if not args.models:  # Only ask for confirmation in interactive mode
        confirm = input("\\nStart flashing? (y/N): ").strip().lower()
        if confirm != "y":
            print("[ERROR] Aborted.")
            sys.exit(0)

    # Create and flash image
    image_path = "models_littlefs.img"

    try:
        if tool.create_littlefs_image(selected_models, image_path):
            if tool.flash_to_esp32(image_path, args.port):
                print("\\n[SUCCESS] Successfully completed!")
                print("\\nUse in MicroPython:")
                print("  import esp32, os")
                print(
                    "  p = esp32.Partition.find(type=esp32.Partition.TYPE_DATA, subtype=0xff, label='models')[0]"
                )
                print("  os.mount(os.VfsLfs2(p), '/models')")
                print("  print(os.listdir('/models'))")
            else:
                sys.exit(1)
        else:
            sys.exit(1)
    finally:
        # Cleanup
        if os.path.exists(image_path):
            os.unlink(image_path)
            print(f"[CLEANUP] Cleaned up temporary image: {image_path}")


if __name__ == "__main__":
    main()
