#!/usr/bin/env python3
"""OWH CAM helper: webcam -> MediaPipe Hands -> OSC landmarks to the plugin.

The plugin does gesture classification + intent filtering; this helper only
streams raw landmarks (21 points/hand) over localhost UDP 47861.
Video never leaves this computer.

Setup (Windows):
    py -m pip install mediapipe opencv-python python-osc
Run:
    py mediapipe_osc_helper.py [--camera 0] [--port 47861]
Press q in the preview window to quit. Use --no-preview for headless.
"""
import argparse
import cv2
import mediapipe as mp
from pythonosc.udp_client import SimpleUDPClient


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--camera", type=int, default=0)
    ap.add_argument("--port", type=int, default=47861)
    ap.add_argument("--no-preview", action="store_true")
    args = ap.parse_args()

    client = SimpleUDPClient("127.0.0.1", args.port)
    cap = cv2.VideoCapture(args.camera)
    cap.set(cv2.CAP_PROP_FRAME_WIDTH, 640)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 480)
    if not cap.isOpened():
        raise SystemExit(f"could not open camera {args.camera}")

    hands = mp.solutions.hands.Hands(
        max_num_hands=2, model_complexity=0,          # lite model = lowest latency
        min_detection_confidence=0.6, min_tracking_confidence=0.5)
    draw = mp.solutions.drawing_utils
    seen = {0: False, 1: False}

    while True:
        ok, frame = cap.read()
        if not ok:
            continue
        frame = cv2.flip(frame, 1)                    # mirrored selfie view
        rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
        result = hands.process(rgb)
        now = {0: False, 1: False}
        if result.multi_hand_landmarks:
            for lm, handed in zip(result.multi_hand_landmarks,
                                  result.multi_handedness):
                # MediaPipe handedness is for the mirrored image: "Left" = user's right
                idx = 1 if handed.classification[0].label == "Left" else 0
                now[idx] = True
                flat = []
                for p in lm.landmark:
                    flat += [float(p.x), float(p.y), float(p.z)]
                client.send_message("/owh/landmarks", [idx] + flat)
                if not args.no_preview:
                    draw.draw_landmarks(frame, lm, mp.solutions.hands.HAND_CONNECTIONS)
        for idx in (0, 1):
            if seen[idx] and not now[idx]:
                client.send_message("/owh/handlost", [idx])
        seen = now
        if not args.no_preview:
            cv2.putText(frame, "OWH CAM helper - q to quit", (10, 24),
                        cv2.FONT_HERSHEY_SIMPLEX, 0.6, (0, 255, 90), 2)
            cv2.imshow("OWH CAM", frame)
            if cv2.waitKey(1) & 0xFF == ord("q"):
                break
    cap.release()
    cv2.destroyAllWindows()


if __name__ == "__main__":
    main()
