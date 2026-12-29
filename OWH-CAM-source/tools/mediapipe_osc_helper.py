#!/usr/bin/env python3
"""OWH CAM bundled hand tracker.

Auto-launched by the plugin (OWH-Tracker.exe in the Windows build).
Webcam -> MediaPipe Hands -> OSC landmarks (UDP 47861) + JPEG camera
preview frames (TCP 47862, 4-byte big-endian length prefix) to the
plugin, all on localhost. Video never leaves this computer.
Headless by default; --show-preview opens a debug window.
"""
import argparse
import socket
import struct
import sys
import time

import cv2
import mediapipe as mp
from pythonosc.udp_client import SimpleUDPClient


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--camera", type=int, default=0)
    ap.add_argument("--port", type=int, default=47861)
    ap.add_argument("--preview-port", type=int, default=47862)
    ap.add_argument("--show-preview", action="store_true")
    args = ap.parse_args()

    # Singleton: if another tracker already owns the preview connection
    # path, a second plugin instance should not fight over the camera.
    lock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        lock.bind(("127.0.0.1", 47863))
    except OSError:
        return 0  # tracker already running

    client = SimpleUDPClient("127.0.0.1", args.port)

    preview = None
    def connect_preview():
        try:
            s = socket.create_connection(("127.0.0.1", args.preview_port), timeout=2)
            s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            return s
        except OSError:
            return None

    cap = None
    for attempt in range(30):  # camera may need a moment / permission grant
        cap = cv2.VideoCapture(args.camera, cv2.CAP_DSHOW)
        cap.set(cv2.CAP_PROP_FRAME_WIDTH, 640)
        cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 480)
        if cap.isOpened():
            break
        cap.release()
        time.sleep(1.0)
    if cap is None or not cap.isOpened():
        return 2

    hands = mp.solutions.hands.Hands(
        max_num_hands=2, model_complexity=0,
        min_detection_confidence=0.55, min_tracking_confidence=0.5)
    seen = {0: False, 1: False}
    frame_no = 0

    while True:
        ok, frame = cap.read()
        if not ok:
            time.sleep(0.01)
            continue
        frame_no += 1
        frame = cv2.flip(frame, 1)  # mirrored selfie view
        rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
        result = hands.process(rgb)
        now = {0: False, 1: False}
        if result.multi_hand_landmarks:
            for lm, handed in zip(result.multi_hand_landmarks,
                                  result.multi_handedness):
                idx = 1 if handed.classification[0].label == "Left" else 0
                now[idx] = True
                flat = []
                for p in lm.landmark:
                    flat += [float(p.x), float(p.y), float(p.z)]
                client.send_message("/owh/landmarks", [idx] + flat)
        for idx in (0, 1):
            if seen[idx] and not now[idx]:
                client.send_message("/owh/handlost", [idx])
        seen = now

        # camera preview to plugin HUD (~15 fps, small JPEG)
        if frame_no % 2 == 0:
            if preview is None:
                preview = connect_preview()
            if preview is not None:
                small = cv2.resize(frame, (480, 360))
                ok_j, jpg = cv2.imencode(
                    ".jpg", small, [cv2.IMWRITE_JPEG_QUALITY, 62])
                if ok_j:
                    data = jpg.tobytes()
                    try:
                        preview.sendall(struct.pack(">I", len(data)) + data)
                    except OSError:
                        try:
                            preview.close()
                        except OSError:
                            pass
                        preview = None

        if args.show_preview:
            cv2.imshow("OWH CAM tracker", frame)
            if cv2.waitKey(1) & 0xFF == ord("q"):
                break

    cap.release()
    return 0


if __name__ == "__main__":
    sys.exit(main())
