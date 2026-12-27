import asyncio
import gc
import json
import os
import time
import esp32
import network
from acamera import Camera, FrameSize, PixelFormat
from jpeg import Decoder
import espdl

# ---------------- Configuration ----------------
WIFI_SSID = "<yourSSID>"
WIFI_PASSWORD = "<yourPW>"
AP_FALLBACK = True
AP_SSID = "ESP32S3-Vision"
AP_PASSWORD = "esp32password"
WIFI_CONNECT_TIMEOUT_S = 12

DEFAULT_MODEL = "FaceDetector"
DEFAULT_FRAME_SIZE = FrameSize.QVGA
DEFAULT_JPEG_QUALITY = 85

COCO_LABELS = (
    "person", "bicycle", "car", "motorcycle", "airplane", "bus", "train", "truck", "boat",
    "traffic light", "fire hydrant", "stop sign", "parking meter", "bench", "bird", "cat",
    "dog", "horse", "sheep", "cow", "elephant", "bear", "zebra", "giraffe", "backpack",
    "umbrella", "handbag", "tie", "suitcase", "frisbee", "skis", "snowboard", "sports ball",
    "kite", "baseball bat", "baseball glove", "skateboard", "surfboard", "tennis racket",
    "bottle", "wine glass", "cup", "fork", "knife", "spoon", "bowl", "banana", "apple",
    "sandwich", "orange", "broccoli", "carrot", "hot dog", "pizza", "donut", "cake", "chair",
    "couch", "potted plant", "bed", "dining table", "toilet", "tv", "laptop", "mouse",
    "remote", "keyboard", "cell phone", "microwave", "oven", "toaster", "sink", "refrigerator",
    "book", "clock", "vase", "scissors", "teddy bear", "hair drier", "toothbrush",
)

# Model name -> required VFS files (empty list = no .espdl file needed)
MODEL_FILES = {
    "None": [],
    "FaceDetector": [
        "/models/human_face_detect/human_face_detect_msr_s8_v1.espdl",
        "/models/human_face_detect/human_face_detect_mnp_s8_v1.espdl",
    ],
    "FaceRecognizer": [
        "/models/human_face_detect/human_face_detect_msr_s8_v1.espdl",
        "/models/human_face_detect/human_face_detect_mnp_s8_v1.espdl",
        "/models/human_face_recognition/human_face_feat_mfn_s8_v1.espdl",
    ],
    "HumanDetector": ["/models/pedestrian_detect/pedestrian_detect_pico_s8_v1.espdl"],
    "CatDetector": ["/models/cat_detect/espdet_pico_224_224_cat.espdl"],
    "DogDetector": ["/models/dog_detect/espdet_pico_224_224_dog.espdl"],
    "HandDetector": ["/models/hand_detect/espdet_pico_224_224_hand.espdl"],
    "HandGestureRecognizer": [
        "/models/hand_detect/espdet_pico_224_224_hand.espdl",
        "/models/hand_gesture_recognition/mobilenetv2_0_5_128_128_gesture.espdl",
    ],
    "CocoDetector": ["/models/coco_detect/coco_detect_yolo11n_320_s8_v1.espdl"],
    "PoseDetector": ["/models/coco_pose/coco_pose_yolo11n_pose_s8_v2.espdl"],
    "ColorDetector": [],
    "QRReader": [],
    "MotionDetector": [],
}

MODEL_ORDER = (
    "None",
    "FaceDetector",
    "FaceRecognizer",
    "HumanDetector",
    "CatDetector",
    "DogDetector",
    "HandDetector",
    "HandGestureRecognizer",
    "CocoDetector",
    "PoseDetector",
    "ColorDetector",
    "QRReader",
    "MotionDetector",
)


def mount_models_partition():
    try:
        os.listdir("/models")
        return True
    except OSError:
        pass
    parts = esp32.Partition.find(type=esp32.Partition.TYPE_DATA, subtype=0xFF, label="models")
    if not parts:
        print("[WARN] No 'models' partition found; VFS models unavailable.")
        return False
    try:
        os.mount(os.VfsLfs2(parts[0]), "/models")
        print("[OK] Mounted LittleFS 'models' partition at /models")
        return True
    except OSError as e:
        print("[WARN] Failed to mount /models:", e)
        return False


def file_exists(path):
    try:
        os.stat(path)
        return True
    except OSError:
        return False


def get_available_models():
    available = []
    for name in MODEL_ORDER:
        if name == "None":
            available.append(name)
            continue
        if not hasattr(espdl, name):
            continue
        req = MODEL_FILES.get(name, [])
        if all(file_exists(p) for p in req):
            available.append(name)
    return available


def score_color(score):
    if score >= 0.80:
        return "#22c55e"
    if score >= 0.55:
        return "#f59e0b"
    return "#ef4444"


def create_model(name, width, height):
    if name == "None" or not hasattr(espdl, name):
        return None
    cls = getattr(espdl, name)
    if name == "ColorDetector":
        m = cls(width, height, pixel_format=espdl.RGB888)
        m.register_color((0, 100, 100), (10, 255, 255), "red", 256)
        m.register_color((20, 100, 100), (35, 255, 255), "yellow", 256)
        m.register_color((40, 80, 80), (85, 255, 255), "green", 256)
        m.register_color((100, 100, 80), (135, 255, 255), "blue", 256)
        m.enable_morphology(5)
        return m
    if name == "MotionDetector":
        return cls(width, height, pixel_format=espdl.RGB888, stride=8, threshold=18)
    if name == "QRReader":
        return cls(width, height, pixel_format=espdl.RGB888)
    if name == "FaceRecognizer":
        return cls(width, height, pixel_format=espdl.RGB888, db_path="/face.db")
    return cls(width, height, pixel_format=espdl.RGB888)


def format_results(model_name, model_obj, raw):
    boxes = []
    motion_pts = 0
    if model_name == "MotionDetector":
        return {"boxes": [], "motion": int(raw or 0)}
    if not raw:
        return {"boxes": [], "motion": 0}

    color_map = {"red": "#ef4444", "yellow": "#eab308", "green": "#22c55e", "blue": "#3b82f6"}

    for item in raw:
        box = item.get("box")
        if not box or len(box) < 4:
            continue
        score = float(item.get("score", 1.0))
        entry = {
            "x1": int(box[0]),
            "y1": int(box[1]),
            "x2": int(box[2]),
            "y2": int(box[3]),
            "score": round(score, 2),
            "color": score_color(score),
            "label": f"{int(score * 100)}%",
        }
        if model_name == "FaceDetector":
            entry["label"] = f"Face {int(score * 100)}%"
            if item.get("features"):
                entry["keypoints"] = list(item["features"])
        elif model_name == "FaceRecognizer":
            person = item.get("person")
            if person:
                pname = person.get("name") or f"ID {person.get('id')}"
                sim = int(person.get("similarity", 0) * 100)
                entry["label"] = f"{pname} ({sim}%)"
            else:
                entry["label"] = f"Unknown {int(score * 100)}%"
            if item.get("features"):
                entry["keypoints"] = list(item["features"])
        elif model_name == "HumanDetector":
            entry["label"] = f"Person {int(score * 100)}%"
        elif model_name == "CatDetector":
            entry["label"] = f"Cat {int(score * 100)}%"
        elif model_name == "DogDetector":
            entry["label"] = f"Dog {int(score * 100)}%"
        elif model_name == "HandDetector":
            entry["label"] = f"Hand {int(score * 100)}%"
        elif model_name == "HandGestureRecognizer":
            g = item.get("gesture")
            if g:
                entry["label"] = f"{g['name']} {int(g['score'] * 100)}%"
            else:
                entry["label"] = f"Hand {int(score * 100)}%"
        elif model_name == "CocoDetector":
            cat_id = int(item.get("category", -1))
            cname = COCO_LABELS[cat_id] if 0 <= cat_id < len(COCO_LABELS) else f"Class {cat_id}"
            entry["label"] = f"{cname} {int(score * 100)}%"
        elif model_name == "PoseDetector":
            entry["label"] = f"Pose {int(score * 100)}%"
            if item.get("keypoints"):
                entry["keypoints"] = list(item["keypoints"])
        elif model_name == "ColorDetector":
            cat_id = int(item.get("category", -1))
            cname = model_obj.get_color_name(cat_id) if model_obj else f"Color {cat_id}"
            entry["label"] = cname
            entry["color"] = color_map.get(cname.lower(), "#06b6d4")
        elif model_name == "QRReader":
            entry["label"] = item.get("data", "QR")
            entry["color"] = "#8b5cf6"
            if item.get("corners"):
                entry["corners"] = [[int(p[0]), int(p[1])] for p in item["corners"]]
        boxes.append(entry)

    return {"boxes": boxes, "motion": motion_pts}


def connect_wifi(ssid=None, password=None):
    target_ssid = WIFI_SSID if ssid is None else ssid
    target_password = WIFI_PASSWORD if password is None else password
    if target_ssid and target_ssid != "<yourSSID>":
        sta = network.WLAN(network.STA_IF)
        sta.active(True)
        sta.connect(target_ssid, target_password)
        start = time.time()
        while not sta.isconnected() and (time.time() - start) < WIFI_CONNECT_TIMEOUT_S:
            time.sleep(0.5)
        if sta.isconnected():
            network.WLAN(network.AP_IF).active(False)
            ip = sta.ifconfig()[0]
            print(f"[WIFI] Connected to {target_ssid} -> http://{ip}")
            return ip
        print("[WIFI] STA connection timed out.")
        sta.active(False)

    if AP_FALLBACK:
        ap = network.WLAN(network.AP_IF)
        ap.active(True)
        ap.config(essid=AP_SSID, password=AP_PASSWORD, authmode=network.AUTH_WPA_WPA2_PSK)
        ip = ap.ifconfig()[0]
        print(f"[WIFI] AP mode active: SSID='{AP_SSID}' PW='{AP_PASSWORD}' -> http://{ip}")
        return ip

    raise RuntimeError("Wi-Fi connection failed and AP_FALLBACK is disabled.")


def parse_query_value(request_line, key="value"):
    if "?" not in request_line:
        return None
    query = request_line.split("?", 1)[1].split(" ", 1)[0]
    for part in query.split("&"):
        if "=" in part:
            k, v = part.split("=", 1)
            if k == key:
                return v
    return None


# ---------------- Global State ----------------
mount_models_partition()
available_models = get_available_models()
print("[INFO] Available models:", available_models)

cam = Camera(
    frame_size=DEFAULT_FRAME_SIZE,
    pixel_format=PixelFormat.JPEG,
    jpeg_quality=DEFAULT_JPEG_QUALITY,
    fb_count=2,
    init=False,
)
decoder = Decoder(pixel_format="RGB888")

active_model_name = DEFAULT_MODEL if DEFAULT_MODEL in available_models else "None"
active_model = None
detection_enabled = True
latest_payload = {"width": 320, "height": 240, "model": active_model_name, "fps": 0.0, "motion": 0, "boxes": []}
streaming = False
model_lock = False

try:
    with open("CameraSettings.html", "r") as f:
        html_bytes = f.read().encode("utf-8")
except Exception as e:
    print("Error reading CameraSettings.html. Copy it from examples/ to the board root.")
    raise e


def get_cam_size():
    try:
        return cam.pixel_width, cam.pixel_height
    except AttributeError:
        return latest_payload.get("width", 320), latest_payload.get("height", 240)


def switch_model(new_name):
    global active_model_name, active_model, latest_payload, model_lock
    if new_name not in available_models:
        return False
    model_lock = True
    try:
        active_model = None
        gc.collect()
        w, h = get_cam_size()
        active_model = create_model(new_name, w, h)
        active_model_name = new_name
        latest_payload = {"width": w, "height": h, "model": new_name, "fps": 0.0, "motion": 0, "boxes": []}
        print(f"[MODEL] Switched to {new_name} ({w}x{h}), mem_free={gc.mem_free()}")
        return True
    except Exception as e:
        print(f"[MODEL] Failed to load {new_name}: {e}")
        active_model = None
        active_model_name = "None"
        return False
    finally:
        model_lock = False


async def send_response(writer, status="200 OK", content_type="text/plain", body=b""):
    if isinstance(body, str):
        body = body.encode("utf-8")
    header = (
        f"HTTP/1.1 {status}\r\n"
        f"Content-Type: {content_type}\r\n"
        f"Content-Length: {len(body)}\r\n"
        f"Cache-Control: no-cache\r\n"
        f"Connection: close\r\n\r\n"
    ).encode("utf-8")
    writer.write(header)
    if body:
        writer.write(body)
    await writer.drain()


async def stream_camera(writer):
    global latest_payload, active_model, streaming
    if streaming:
        await send_response(writer, "503 Service Unavailable", body=b"Stream already active")
        return
    streaming = True
    try:
        cam.init()
        w, h = cam.pixel_width, cam.pixel_height
        if active_model_name != "None" and active_model is None:
            switch_model(active_model_name)
        elif active_model is not None:
            active_model.width = w
            active_model.height = h

        await asyncio.sleep_ms(300)
        writer.write(b"HTTP/1.1 200 OK\r\nContent-Type: multipart/x-mixed-replace; boundary=frame\r\nCache-Control: no-cache\r\n\r\n")
        await writer.drain()

        fps_smooth = 0.0
        last_t = time.ticks_ms()

        while True:
            frame = await cam.acapture()
            if not frame or len(frame) < 4 or frame[0] != 0xFF or frame[1] != 0xD8:
                await asyncio.sleep_ms(5)
                continue

            jpg = bytes(frame)
            w, h = cam.pixel_width, cam.pixel_height

            writer.write(b"--frame\r\nContent-Type: image/jpeg\r\nContent-Length: %d\r\n\r\n" % len(jpg))
            writer.write(jpg)
            writer.write(b"\r\n")
            await writer.drain()

            now = time.ticks_ms()
            dt = time.ticks_diff(now, last_t)
            last_t = now
            if dt > 0:
                inst_fps = 1000.0 / dt
                fps_smooth = inst_fps if fps_smooth == 0.0 else (fps_smooth * 0.8 + inst_fps * 0.2)

            if detection_enabled and active_model is not None and not model_lock:
                try:
                    if active_model.width != w or active_model.height != h:
                        active_model.width = w
                        active_model.height = h
                    rgb = decoder.decode(jpg)
                    raw = active_model.run(rgb)
                    formatted = format_results(active_model_name, active_model, raw)
                    latest_payload = {
                        "width": w,
                        "height": h,
                        "model": active_model_name,
                        "fps": round(fps_smooth, 1),
                        "motion": formatted["motion"],
                        "boxes": formatted["boxes"],
                    }
                except Exception as e:
                    print("[DETECT] Error:", e)
                    await asyncio.sleep_ms(50)
            else:
                latest_payload = {
                    "width": w,
                    "height": h,
                    "model": active_model_name,
                    "fps": round(fps_smooth, 1),
                    "motion": 0,
                    "boxes": [],
                }
    except OSError:
        pass
    finally:
        streaming = False
        try:
            cam.deinit()
        except Exception:
            pass
        print("Streaming stopped and camera deinitialized.")


async def handle_client(reader, writer):
    global detection_enabled
    try:
        req_line = await reader.readline()
        if not req_line:
            return
        # Drain remaining HTTP headers
        while True:
            hdr = await reader.readline()
            if not hdr or hdr == b"\r\n":
                break

        line = req_line.decode("utf-8", "ignore").strip()
        if not line.startswith("GET "):
            await send_response(writer, "405 Method Not Allowed")
            return

        path_and_query = line.split(" ", 2)[1]
        path = path_and_query.split("?", 1)[0]

        if path == "/stream":
            await stream_camera(writer)
        elif path == "/get_boxes":
            await send_response(writer, content_type="application/json", body=json.dumps(latest_payload))
        elif path == "/get_models":
            await send_response(writer, content_type="application/json", body=json.dumps(available_models))
        elif path == "/get_model":
            await send_response(writer, body=active_model_name)
        elif path == "/set_model":
            val = parse_query_value(path_and_query)
            ok = switch_model(val) if val else False
            await send_response(writer, "200 OK" if ok else "404 Not Found")
        elif path == "/get_detect_enabled":
            await send_response(writer, body="True" if detection_enabled else "False")
        elif path == "/set_detect_enabled":
            val = parse_query_value(path_and_query)
            detection_enabled = (val == "1" or val == "true" or val == "True")
            await send_response(writer)
        elif path == "/get_score_thr":
            val = getattr(active_model, "score_thr", None) if active_model else None
            await send_response(writer, body=f"{val:.2f}" if val is not None else "")
        elif path == "/set_score_thr":
            val = parse_query_value(path_and_query)
            if active_model and hasattr(active_model, "score_thr") and val is not None:
                active_model.score_thr = float(val)
                await send_response(writer)
            else:
                await send_response(writer, "404 Not Found")
        elif path == "/get_nms_thr":
            val = getattr(active_model, "nms_thr", None) if active_model else None
            await send_response(writer, body=f"{val:.2f}" if val is not None else "")
        elif path == "/set_nms_thr":
            val = parse_query_value(path_and_query)
            if active_model and hasattr(active_model, "nms_thr") and val is not None:
                active_model.nms_thr = float(val)
                await send_response(writer)
            else:
                await send_response(writer, "404 Not Found")
        elif path.startswith("/set_"):
            prop = path[5:]
            raw_val = parse_query_value(path_and_query)
            if raw_val is None:
                await send_response(writer, "400 Bad Request")
                return
            value = int(raw_val)
            try:
                setattr(cam, prop, value)
                if prop == "frame_size" and active_model is not None:
                    active_model.width = cam.pixel_width
                    active_model.height = cam.pixel_height
                await send_response(writer)
            except (AttributeError, ValueError):
                try:
                    cam.reconfigure(**{prop: value})
                    if prop == "frame_size" and active_model is not None:
                        active_model.width = cam.pixel_width
                        active_model.height = cam.pixel_height
                    await send_response(writer)
                except Exception as e:
                    print(f"[CAM] Error setting {prop}: {e}")
                    await send_response(writer, "404 Not Found")
        elif path.startswith("/get_"):
            prop = path[5:]
            try:
                val = getattr(cam, prop)
                await send_response(writer, body=str(val))
            except AttributeError:
                await send_response(writer, "404 Not Found")
        else:
            await send_response(writer, content_type="text/html; charset=utf-8", body=html_bytes)
    except Exception as e:
        print("[HTTP] Error:", e)
    finally:
        try:
            writer.close()
            await writer.wait_closed()
        except Exception:
            pass


async def start_server(ssid=None, password=None):
    ip = connect_wifi(ssid, password)
    server = await asyncio.start_server(handle_client, "0.0.0.0", 80)
    print(f"[HTTP] Server running on http://{ip}")
    while True:
        await asyncio.sleep(3600)


def run(ssid=None, password=None):
    try:
        asyncio.run(start_server(ssid=ssid, password=password))
    except KeyboardInterrupt:
        try:
            cam.deinit()
        except Exception:
            pass
        print("Server stopped.")


if __name__ == "__main__":
    run()
