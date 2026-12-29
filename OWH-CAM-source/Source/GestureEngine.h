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
        Gesture raw = classify (left, right);
        // Knob turn: wrist->middle-knuckle angle delta while pinching/pointing-ish.
        raw = detectKnobTurn (right.present ? right : left, raw, nowMs);
        if (raw != candidate) { candidate = raw; candidateSince = nowMs; }
        if (candidate != active && nowMs - candidateSince >= holdMs) {
            if (active != Gesture::None && onGesture) onGesture (active, false, height, velocity);
            active = candidate;
            if (active != Gesture::None && onGesture) onGesture (active, true, height, velocity);
        }
        // Hand lost -> release everything (never stuck-on).
        if (!left.present && !right.present && active != Gesture::None) {
            if (onGesture) onGesture (active, false, height, 0.0f);
            active = candidate = Gesture::None;
        }
    }

    Gesture current() const { return active; }
    float handHeight01() const { return height; }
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
    Gesture detectKnobTurn (const HandFrame& h, Gesture raw, double nowMs) {
        if (!h.present) { lastAngle = -999.0f; return raw; }
        float ang = std::atan2 (h.y (9) - h.y (0), h.x (9) - h.x (0));
        if (lastAngle > -900.0f && (raw == Gesture::Pinch || raw == Gesture::Point)) {
            float d = ang - lastAngle;
            while (d > 3.14159f) d -= 6.28318f;
            while (d < -3.14159f) d += 6.28318f;
            knobAccum += d;
            if (nowMs - knobWindowStart > 350.0) { knobAccum = 0; knobWindowStart = nowMs; }
            // Mirrored selfie view: from the USER's perspective, CW turn = angle decreasing
            // in image coords (y down). Flip here if a helper sends unmirrored landmarks.
            if (knobAccum < -0.55f) { knobAccum = 0; return Gesture::KnobCW; }
            if (knobAccum >  0.55f) { knobAccum = 0; return Gesture::KnobCCW; }
        }
        lastAngle = ang;
        velocity = 0.0f;
        return raw;
    }
    std::array<HandFrame, 2> hands {};
    Gesture active = Gesture::None, candidate = Gesture::None;
    double candidateSince = 0, holdMs = 50.0, knobWindowStart = 0;
    float height = 0.5f, velocity = 0.0f, lastAngle = -999.0f, knobAccum = 0.0f;
};
