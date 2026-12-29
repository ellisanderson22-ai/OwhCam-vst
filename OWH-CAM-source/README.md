# OWH CAM — gesture master-chain EFX (Rowh Audio)

Early-2000s digicam-styled VST3 master effect. You dial each section in by
hand; hand gestures (webcam + local MediaPipe tracking) only **trigger** the
sections. Point = envelope filter, knob-turn right = high-pass, left = low-pass,
fist = tape stop, sword fingers = stutter, open palm = bloom, pinch =
freeze, horns = saturation, claw = crush, palms together = prayer reset.
Full spec: `../seraph-cam/OWH-CAM-spec.md`.

## Latency design (the hard requirement)
**Reported host latency: 0 samples. The dry path is never delayed.**
- Minimum-phase biquad filters only — no linear-phase FIR, no lookahead.
- Limiter is feedforward fast-attack with a safety clamp, zero lookahead
  (inter-sample "true peak" can overshoot the ceiling by <1 dB; that is the
  honest price of 0 latency).
- No oversampling. Horns saturation is tanh voiced at 1x.
- Gesture smoothing is gain/filter ramps (attack/release per section,
  default 5 ms / 120 ms), never delay lines.
- Time sections (tape/stutter/freeze/bloom) read a capture ring buffer;
  they add no latency to the dry signal.
- Camera/tracking runs in the helper process / its own thread and talks OSC
  over localhost; it can never block the audio thread. Gesture-to-sound
  latency is dominated by camera frame rate + the 90 ms intent filter
  (tunable), not by the DSP.

## Build — Windows (Visual Studio 2022 + CMake)
```bat
cmake -B build -A x64
cmake --build build --config Release --parallel
```
Artefacts: `build\OWHCAM_artefacts\Release\VST3\OWH CAM.vst3` and
`...\Standalone\OWH CAM.exe`. JUCE 8.0.12 is fetched automatically
(FetchContent, pinned tag). Or push to GitHub and run the included
**Build OWH CAM** Actions workflow to get a Windows build zip.

## Install for Studio One
Copy the whole `OWH CAM.vst3` folder to:
`C:\Program Files\Common Files\VST3\`
then in Studio One: Studio One > Options > Locations > VST Plug-Ins —
make sure that path is listed, and rescan (or restart Studio One).
Insert **OWH CAM** on your master bus (Mixdown / main out insert).

## Camera + gesture tracking (v1 path)
1. Install the helper deps: `py -m pip install mediapipe opencv-python python-osc`
2. Run `py tools\mediapipe_osc_helper.py` (add `--camera 1` for a USB cam).
3. Load OWH CAM in Studio One. The LCD skeleton + gesture readout light up;
   the plugin listens on UDP 127.0.0.1:47861.
4. No camera handy? The on-screen pads trigger every section manually —
   hold a pad = hold the gesture. The CAMERA button opens an in-plugin
   preview where the platform supports it (Windows/macOS); tracking itself
   still comes from the helper in v1.

**Honest limits:** MediaPipe is not embedded in the plugin yet (its C++
build is heavy); the OSC helper is the v1 tracking path and native embedded
tracking is v2. Video never leaves your computer either way. Logic support
is intentionally not a goal (Studio One / Windows first).

## OSC protocol (for custom controllers)
- `/owh/landmarks` — int hand (0=left,1=right) + 63 floats (21 xyz, mirrored)
- `/owh/handlost` — int hand
- `/owh/trigger` — string section name (e.g. `"TAPE STOP"`), int held 0/1

## Sections & params
Every section: Mix, Attack, Release, Trigger mode (Momentary / Latch /
One-Shot), plus its own knobs in the editor. Beat Quantize (Off/1/4/1/2/
1 Bar) can snap gesture triggers to the host grid. Prayer Reset and the
final limiter always win; hand leaving frame releases held sections.
