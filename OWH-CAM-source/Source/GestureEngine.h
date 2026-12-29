#pragma once
#include <array>
#include <cmath>
#include <functional>
#include <string>

// OWH CAM gesture layer. Pure C++ (no JUCE) so it is testable anywhere.
// Landmarks: MediaPipe 21 points/hand, x/y normalised 0..1 (mirrored selfie view).

enum class Gesture { None, Point, Fist, Sword, OpenPalm, Pinch, Horns, Claw,
                     PalmsTogether, KnobCW, KnobCCW, HandRaise, HandLower, TwoHandsApart };
enum class Section { EnvFilter, HighPass, LowPass, TapeStop, Stutter, Bloom, Freeze,
                     Halo, Widen, Crush, GateChop, Riser, Horns, PrayerReset, Count };

inline const char* gestureName (Gesture g) {
    switch (g) { case Gesture::Point: return "POINT"; case Gesture::Fist: return "FIST";
        case Gesture::Sword: return "SWORD"; case Gesture::OpenPalm: return "OPEN PALM";
        case Gesture::Pinch: return "PINCH"; case Gesture::Horns: return "HORNS";
        case Gesture::Claw: return "CLAW"; case Gesture::PalmsTogether: return "PRAYER";
        case Gesture::KnobCW: return "KNOB >"; case Gesture::KnobCCW: return "KNOB <";
        case Gesture::HandRaise: return "RAISE"; case Gesture::HandLower: return "LOWER";
        case Gesture::TwoHandsApart: return "WIDEN"; default: return "--"; }
}
inline const char* sectionName (Section s) {
    switch (s) { case Section::EnvFilter: return "ENV FILTER"; case Section::HighPass: return "HIGH-PASS";
        case Section::LowPass: return "LOW-PASS"; case Section::TapeStop: return "TAPE STOP";
        case Section::Stutter: return "STUTTER"; case Section::Bloom: return "BLOOM";
        case Section::Freeze: return "FREEZE"; case Section::Halo: return "HALO";
        case Section::Widen: return "WIDEN"; case Section::Crush: return "CRUSH";
        case Section::GateChop: return "GATE CHOP"; case Section::Riser: return "RISER";
        case Section::Horns: return "HORNS"; case Section::PrayerReset: return "PRAYER RESET";
        default: return "--"; }
}

struct HandFrame {
    bool present = false;
    std::array<float, 63> lm {};          // 21 * (x,y,z)
    float x (int i) const { return lm[(size_t) i * 3]; }
    float y (int i) const { return lm[(size_t) i * 3 + 1]; }
};

class GestureEngine {
public:
    // Fired on intent-filtered gesture edges. held=true on start, false on end.
    std::function<void (Gesture, bool held, float height01, float velocity)> onGesture;

    // Interchangeable mapping (defaults per Ellis spec). -1 = unmapped.
    std::array<int, 14> mapping { -1, (int) Section::EnvFilter, (int) Section::TapeStop,
        (int) Section::Stutter, (int) Section::Bloom, (int) Section::Freeze,
        (int) Section::Horns, (int) Section::Crush, (int) Section::PrayerReset,
        (int) Section::HighPass, (int) Section::LowPass, (int) Section::Riser,
        -1, (int) Section::Widen };

    void setIntentHoldMs (double ms) { holdMs = ms; }

    void pushFrame (const HandFrame& left, const HandFrame& right, double nowMs) {
        hands = { left, right };
        updateXy (left, right);
        Gesture raw = classify (left, right);
        // Knob turn: wrist->middle-knuckle angle delta in a natural knob grip.
        raw = detectKnobTurn (right.present ? right : left, raw, nowMs);
        if (raw != candidate) { candidate = raw; candidateSince = nowMs; }
        // Knob turns bypass the intent hold: the rotation itself is the intent,
        // and a one-frame detection must not be filtered out.
        double effectiveHold = (candidate == Gesture::KnobCW || candidate == Gesture::KnobCCW)
                                   ? 0.0 : holdMs;
        if (candidate != active && nowMs - candidateSince >= effectiveHold) {
            if (active != Gesture::None && onGesture) onGesture (active, false, height, velocity);
            active = candidate;
            if (active != Gesture::None && onGesture) onGesture (active, true, height, velocity);
        }
        // Hand lost -> release everything (never stuck-on).
        if (!left.present && !right.present) {
            knobLatch = Gesture::None;
            knobAccum = 0.0f;
            if (active != Gesture::None) {
                if (onGesture) onGesture (active, false, height, 0.0f);
                active = candidate = Gesture::None;
            }
        }
    }

    Gesture current() const { return active; }
    float handHeight01() const { return height; }
    // MPC-style XY position: palm centre, edge-remapped 0.15..0.85 of frame to
    // the full 0..1 range, Y inverted so hand-up is value-up, lightly smoothed.
    bool xyValid() const { return xyIsValid; }
    float xyX() const { return xyPosX; }
    float xyY() const { return xyPosY; }
    const std::array<HandFrame, 2>& lastHands() const { return hands; }

private:
    static float dist (const HandFrame& h, int a, int b) {
        float dx = h.x (a) - h.x (b), dy = h.y (a) - h.y (b);
        return std::sqrt (dx * dx + dy * dy);
    }
    // Finger extended: tip farther from wrist than its PIP joint.
    static bool extended (const HandFrame& h, int tip, int pip) {
        return dist (h, tip, 0) > dist (h, pip, 0) * 1.08f;
    }
    Gesture classify (const HandFrame& L, const HandFrame& R) {
        if (L.present && R.present) {
            float palmGap = std::hypot (L.x (9) - R.x (9), L.y (9) - R.y (9));
            if (palmGap < 0.09f) return Gesture::PalmsTogether;
            if (palmGap > 0.55f) return Gesture::TwoHandsApart;
        }
        const HandFrame& h = R.present ? R : L;
        if (!h.present) return Gesture::None;
        height = 1.0f - h.y (0);
        bool idx = extended (h, 8, 6), mid = extended (h, 12, 10),
             rng = extended (h, 16, 14), pky = extended (h, 20, 18);
        float pinchD = dist (h, 4, 8), handScale = dist (h, 0, 9) + 1e-4f;
        bool pinch = pinchD < 0.35f * handScale && mid;
        if (!idx && !mid && !rng && !pky) return Gesture::Fist;
        if (idx && !mid && !rng && !pky) return Gesture::Point;
        if (idx && mid && !rng && !pky)  return Gesture::Sword;
        if (idx && !mid && !rng && pky)  return Gesture::Horns;
        if (pinch) return Gesture::Pinch;
        if (idx && mid && rng && pky) {
            // Claw: fingers up but tips curled toward palm (tip below DIP height-wise spread)
            float curl = (dist (h, 8, 5) + dist (h, 12, 9)) / (2.0f * handScale);
            return curl < 0.85f ? Gesture::Claw : Gesture::OpenPalm;
        }
        return Gesture::None;
    }
    void updateXy (const HandFrame& L, const HandFrame& R) {
        if (!L.present && !R.present) { xyIsValid = false; return; }
        float px, py;
        if (L.present && R.present) { px = 0.5f * (L.x (9) + R.x (9)); py = 0.5f * (L.y (9) + R.y (9)); }
        else { const HandFrame& h = R.present ? R : L; px = h.x (9); py = h.y (9); }
        auto remap = [] (float v) {
            float r = (v - 0.15f) / 0.70f;
            return r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);
        };
        float tx = remap (px), ty = 1.0f - remap (py);
        if (!xyIsValid) { xyPosX = tx; xyPosY = ty; xyIsValid = true; }
        else { xyPosX += 0.35f * (tx - xyPosX); xyPosY += 0.35f * (ty - xyPosY); }
    }
    // Natural knob grip: pinch, point, fist, claw, or unclassified, with the
    // thumb near index/middle or most fingers curled. A real grip often
    // classifies as Fist/None, which the old Pinch/Point-only test missed.
    bool knobGrip (const HandFrame& h, Gesture raw) {
        if (raw != Gesture::Pinch && raw != Gesture::Point && raw != Gesture::Fist
            && raw != Gesture::Claw && raw != Gesture::None) return false;
        float scale = dist (h, 0, 9) + 1e-4f;
        if (dist (h, 4, 8) < 0.55f * scale || dist (h, 4, 12) < 0.55f * scale) return true;
        int curled = 0;
        if (!extended (h, 8, 6)) ++curled;
        if (!extended (h, 12, 10)) ++curled;
        if (!extended (h, 16, 14)) ++curled;
        if (!extended (h, 20, 18)) ++curled;
        return curled >= 3;
    }
    Gesture detectKnobTurn (const HandFrame& h, Gesture raw, double nowMs) {
        if (!h.present) { lastAngle = -999.0f; knobLatch = Gesture::None; knobAccum = 0.0f; return raw; }
        // A distinct gesture ends the knob latch: open hand, prayer, two
        // hands, sword, horns, claw, or raise. Point is part of a knob grip.
        if (raw == Gesture::OpenPalm || raw == Gesture::PalmsTogether
            || raw == Gesture::TwoHandsApart || raw == Gesture::Sword
            || raw == Gesture::Horns || raw == Gesture::Claw
            || raw == Gesture::HandRaise)
            knobLatch = Gesture::None;
        float ang = std::atan2 (h.y (9) - h.y (0), h.x (9) - h.x (0));
        if (lastAngle > -900.0f && knobGrip (h, raw)) {
            float d = ang - lastAngle;
            while (d > 3.14159f) d -= 6.28318f;
            while (d < -3.14159f) d += 6.28318f;
            if (std::fabs (d) < 0.6f) { // ignore tracking jumps
                // Decay instead of a hard window reset, so a steady turn
                // accumulates and a stale partial turn fades.
                double dt = nowMs - knobLastMs;
                if (dt > 0.0 && dt < 1000.0) knobAccum *= (float) std::exp (-dt / 450.0);
                knobAccum += d;
                // Mirrored selfie view: from the USER's perspective, CW turn
                // (turn right) = angle decreasing in image coords (y down).
                // Turn right = high-pass, turn left = low-pass.
                if (knobAccum < -0.35f) { knobAccum = 0; knobLatch = Gesture::KnobCW; }
                else if (knobAccum > 0.35f) { knobAccum = 0; knobLatch = Gesture::KnobCCW; }
            }
        }
        lastAngle = ang;
        knobLastMs = nowMs;
        velocity = 0.0f;
        // Latch: once fired, the filter stays active for XY sweeping while
        // the hand stays in a grip-ish pose, until a clearing gesture above,
        // hand loss, or an opposite turn (which switches the latch).
        if (knobLatch != Gesture::None
            && (raw == Gesture::Fist || raw == Gesture::Pinch || raw == Gesture::Point || raw == Gesture::None
                || raw == Gesture::KnobCW || raw == Gesture::KnobCCW))
            return knobLatch;
        return raw;
    }
    std::array<HandFrame, 2> hands {};
    Gesture active = Gesture::None, candidate = Gesture::None;
    Gesture knobLatch = Gesture::None;
    double candidateSince = 0, holdMs = 50.0, knobLastMs = 0;
    float height = 0.5f, velocity = 0.0f, lastAngle = -999.0f, knobAccum = 0.0f;
    bool xyIsValid = false;
    float xyPosX = 0.5f, xyPosY = 0.5f;
};
