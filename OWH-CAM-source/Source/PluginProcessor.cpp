#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static const char* secIds[] = { "env","hp","lp","tape","stut","bloom","freeze",
                                "halo","widen","crush","gate","riser","horns","prayer" };

// MPC-style XY mapping per section: X = hand left-to-right, Y = hand
// bottom-to-top. Mix is deliberately absent: Mix stays manual on all effects.
struct XyMap { const char* xId; const char* yId; const char* xLabel; const char* yLabel; };
static const XyMap xyMaps[] = {
    { "env_base",    "env_res",    "Base Hz",   "Resonance" },  // EnvFilter
    { "hp_cut",      "hp_res",     "Cutoff",    "Resonance" },  // HighPass
    { "lp_cut",      "lp_res",     "Cutoff",    "Resonance" },  // LowPass
    { "tape_time",   "tape_curve", "Time",      "Curve" },      // TapeStop
    { "stut_div",    "stut_gate",  "Division",  "Gate" },       // Stutter (X stepped)
    { "bloom_decay", "bloom_size", "Decay",     "Size" },       // Bloom
    { "freeze_len",  "freeze_rel", "Length",    "Release" },    // Freeze
    { "halo_rate",   "halo_depth", "Rate",      "Depth" },      // Halo
    { "widen_width", "widen_rel",  "Width",     "Release" },    // Widen
    { "crush_bits",  "crush_rate", "Bits",      "Downsample" }, // Crush (stepped)
    { "gate_div",    "gate_depth", "Division",  "Depth" },      // GateChop (X stepped)
    { "riser_peak",  "riser_noise","Peak Hz",   "Noise" },      // Riser
    { "horns_drive", "horns_tone", "Drive",     "Tone Hz" },    // Horns
    { nullptr,       nullptr,      nullptr,     nullptr }       // PrayerReset
};

AudioProcessorValueTreeState::ParameterLayout OwhCamProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout L;
    auto add = [&] (const String& id, const String& name, NormalisableRange<float> r, float def) {
        L.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def)); };
    auto skew = [] (float lo, float hi, float centre) {
        NormalisableRange<float> r (lo, hi); r.setSkewForCentre (centre); return r; };
    // per-section: mix, attack ms, release ms, trigger mode
    for (auto* id : secIds) {
        String s (id);
        add (s + "_mix", s + " Mix", { 0.0f, 1.0f }, 1.0f);
        add (s + "_atk", s + " Attack ms", { 1.0f, 500.0f }, 5.0f);
        add (s + "_rel", s + " Release ms", { 5.0f, 2000.0f }, 120.0f);
        L.add (std::make_unique<AudioParameterChoice> (ParameterID { s + "_mode", 1 },
               s + " Trigger", StringArray { "Momentary", "Latch", "One-Shot" }, 0));
    }
    add ("hp_cut", "HP Cutoff", skew (20, 12000, 400), 300);
    add ("hp_res", "HP Resonance", { 0.5f, 8.0f }, 0.71f);
    add ("hp_slope", "HP Slope stages", { 1.0f, 2.0f, 1.0f }, 2);
    add ("lp_cut", "LP Cutoff", skew (80, 18000, 2000), 6000);
    add ("lp_res", "LP Resonance", { 0.5f, 8.0f }, 0.71f);
    add ("lp_slope", "LP Slope stages", { 1.0f, 2.0f, 1.0f }, 2);
    add ("tape_time", "Tape Stop Time s", { 0.05f, 2.0f }, 0.45f);
    add ("tape_curve", "Tape Curve", { 0.5f, 3.0f }, 1.4f);
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "stut_div", 1 },
           "Stutter Division", StringArray { "1/4","1/8","1/16","1/32","1/64" }, 2));
    add ("stut_gate", "Stutter Gate", { 0.1f, 1.0f }, 0.9f);
    add ("bloom_decay", "Bloom Decay", { 0.1f, 0.92f }, 0.72f);
    add ("bloom_size", "Bloom Size", { 0.3f, 2.0f }, 1.0f);
    add ("freeze_len", "Freeze Length ms", { 30.0f, 1000.0f }, 250.0f);
    add ("halo_rate", "Halo Rate Hz", { 0.05f, 4.0f }, 0.4f);
    add ("halo_depth", "Halo Depth", { 0.0f, 1.0f }, 0.6f);
    add ("halo_fb", "Halo Feedback", { 0.0f, 0.8f }, 0.35f);
    add ("widen_width", "Width", { 0.0f, 2.0f }, 1.6f);
    add ("crush_bits", "Crush Bits", { 2.0f, 16.0f, 1.0f }, 8);
    add ("crush_rate", "Crush Downsample", { 1.0f, 40.0f, 1.0f }, 6);
    add ("crush_drive", "Crush Drive", { 0.0f, 24.0f }, 6);
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "gate_div", 1 },
           "Gate Division", StringArray { "1/8","1/16","1/32" }, 1));
    add ("gate_depth", "Gate Depth", { 0.0f, 1.0f }, 0.9f);
    add ("riser_len", "Riser Length s", { 0.25f, 8.0f }, 2.0f);
    add ("riser_peak", "Riser Peak Hz", skew (500, 16000, 4000), 9000);
    add ("riser_noise", "Riser Noise", { 0.0f, 1.0f }, 0.35f);
    add ("horns_drive", "Horns Drive dB", { 0.0f, 36.0f }, 14);
    add ("horns_tone", "Horns Tone Hz", skew (500, 16000, 4000), 7000);
    add ("env_sens", "Env Sensitivity", { 0.0f, 2.0f }, 1.0f);
    add ("env_base", "Env Base Hz", skew (80, 4000, 600), 300);
    add ("env_range", "Env Range Oct", { 0.0f, 4.0f }, 2.5f);
    add ("env_res", "Env Resonance", { 0.5f, 8.0f }, 2.0f);
    add ("out_gain", "Output Gain dB", { -24.0f, 12.0f }, 0);
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "quantize", 1 },
           "Beat Quantize", StringArray { "Off", "1/4", "1/2", "1 Bar" }, 0));
    return L;
}

OwhCamProcessor::OwhCamProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "OWHCAM", createLayout())
{
    for (auto& a : pendingTrigger) a.store (-1);
    gestureEngine.onGesture = [this] (Gesture g, bool held, float, float) {
        int sec = gestureEngine.mapping[(size_t) g];
        if (sec < 0) return;
        if (held && (Section) sec != Section::PrayerReset) {
            // Fast intuitive swapping: a new gesture replaces the previous
            // gesture section. Default state (no gesture) is dry / bypass.
            for (size_t i = 0; i < (size_t) Section::Count; ++i)
                if ((int) i != sec) pendingTrigger[i].store (0);
        }
        triggerSection ((Section) sec, held);
    };
    // OSC from MediaPipe helper (localhost only by convention; UDP 47861)
    oscOk = osc.connect (47861);
    if (oscOk) osc.addListener (this);
    startPreviewServer();
    setLatencySamples (0); // zero-latency path, by design
}
OwhCamProcessor::~OwhCamProcessor()
{
    osc.removeListener (this); osc.disconnect();
    previewRun.store (false);
    previewServer.close();
    if (previewThread.joinable()) previewThread.join();
    if (trackerProcess.isRunning()) trackerProcess.kill();
}

bool OwhCamProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == AudioChannelSet::stereo()
        && l.getMainInputChannelSet() == AudioChannelSet::stereo();
}

void OwhCamProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    ring.prepare (sr, 4.0); haloBuf.prepare (sr, 0.1);
    const double bloomTimes[4] = { 0.0297, 0.0371, 0.0411, 0.0437 };
    for (int i = 0; i < 4; ++i) bloomBuf[(size_t) i].prepare (sr, bloomTimes[i] * 2.2 + 0.05);
    limiter.prepare (sr);
    for (auto& s : sections) { s.amount = 0; s.target = false; s.sm.prepare (sr, 5.0); }
    for (auto& c : hp) for (auto& f : c) f.reset();
    for (auto& c : lp) for (auto& f : c) f.reset();
    tapeActive = freezeCaptured = stutterAnchored = false;
}

void OwhCamProcessor::triggerSection (Section s, bool held)
{
    if (s == Section::PrayerReset) { if (held) prayerReset(); return; }
    int mode = (int) p ((String (secIds[(size_t) s]) + "_mode").toRawUTF8());
    int cmd = -1;
    if (mode == 0) cmd = held ? 1 : 0;                 // momentary
    else if (mode == 1) cmd = held ? 2 : -1;           // latch toggle on press
    else cmd = held ? 3 : -1;                          // one-shot on press
    if (cmd >= 0) {
        pendingTrigger[(size_t) s].store (cmd);
        if (held) { lastFired = sectionName (s); lastFiredTime = Time::currentTimeMillis(); }
    }
}
void OwhCamProcessor::prayerReset()
{
    for (size_t i = 0; i < (size_t) Section::Count; ++i) pendingTrigger[i].store (0);
    lastFired = "PRAYER RESET"; lastFiredTime = Time::currentTimeMillis();
}

void OwhCamProcessor::applyXyFromGesture()
{
    int sec = gestureEngine.mapping[(size_t) gestureEngine.current()];
    if (sec < 0 || sec >= (int) Section::PrayerReset || !gestureEngine.xyValid()) {
        xyIsValid.store (false);
        xySection.store (-1);
        xyLastWrittenSection = -1;
        return; // values hold where the hand left them on release
    }
    float x = gestureEngine.xyX(), y = gestureEngine.xyY();
    xySection.store (sec);
    xyX.store (x);
    xyY.store (y);
    xyIsValid.store (true);
    bool sectionChanged = sec != xyLastWrittenSection;
    if (!sectionChanged && std::fabs (x - xyLastWrittenX) < 0.002f
        && std::fabs (y - xyLastWrittenY) < 0.002f)
        return; // throttle host automation writes
    const auto& map = xyMaps[sec];
    // Normalised writes respect parameter skew and step/choice snapping,
    // and the editor knobs move with the hand. Never writes *_mix.
    if (auto* px = apvts.getParameter (map.xId)) px->setValueNotifyingHost (x);
    if (auto* py = apvts.getParameter (map.yId)) py->setValueNotifyingHost (y);
    xyLastWrittenSection = sec;
    xyLastWrittenX = x;
    xyLastWrittenY = y;
}

OwhCamProcessor::XyInfo OwhCamProcessor::getXyInfo() const
{
    XyInfo info;
    info.section = xySection.load();
    info.x = xyX.load();
    info.y = xyY.load();
    info.valid = xyIsValid.load() && info.section >= 0
                 && info.section < (int) Section::PrayerReset;
    if (info.valid) {
        const auto& map = xyMaps[info.section];
        info.xId = map.xId; info.yId = map.yId;
        info.xLabel = map.xLabel; info.yLabel = map.yLabel;
    }
    return info;
}

void OwhCamProcessor::oscMessageReceived (const OSCMessage& m)
{
    auto addr = m.getAddressPattern().toString();
    if (addr == "/owh/landmarks" && m.size() >= 64) { // hand(0/1) + 63 floats
        HandFrame& h = (m[0].getInt32() == 0 ? oscLeft : oscRight);
        h.present = true; lastLandmarkMs.store (Time::currentTimeMillis());
        for (int i = 0; i < 63; ++i) h.lm[(size_t) i] = m[i + 1].getFloat32();
        gestureEngine.pushFrame (oscLeft, oscRight, (double) Time::currentTimeMillis());
        applyXyFromGesture();
    } else if (addr == "/owh/handlost" && m.size() >= 1) {
        (m[0].getInt32() == 0 ? oscLeft : oscRight).present = false;
        gestureEngine.pushFrame (oscLeft, oscRight, (double) Time::currentTimeMillis());
        applyXyFromGesture();
    } else if (addr == "/owh/trigger" && m.size() >= 2) { // sectionName, held
        auto name = m[0].getString();
        for (size_t i = 0; i < (size_t) Section::Count; ++i)
            if (name.equalsIgnoreCase (sectionName ((Section) i)))
                triggerSection ((Section) i, m[1].getInt32() != 0);
    }
}

void OwhCamProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) {
        hostBpm = pos->getBpm().orFallback (120.0);
        hostPpq = pos->getPpqPosition().orFallback (0.0);
        hostPlaying = pos->getIsPlaying();
    }
    // apply pending triggers (beat-quantize: hold until next grid line if playing)
    int quant = (int) p ("quantize");
    double grid = quant == 1 ? 1.0 : quant == 2 ? 2.0 : quant == 3 ? 4.0 : 0.0;
    bool onGrid = grid == 0 || !hostPlaying
        || std::fmod (hostPpq, grid) < (hostBpm / 60.0) * n / sr + 1e-6;
    for (size_t i = 0; i < (size_t) Section::Count; ++i) {
        int cmd = pendingTrigger[i].load();
        if (cmd < 0 || !onGrid) continue;
        pendingTrigger[i].store (-1);
        auto& st = sections[i];
        if (cmd == 1) st.target = true;
        else if (cmd == 0) st.target = false;
        else if (cmd == 2) st.target = !st.target;
        else if (cmd == 3) { st.target = true; st.oneshotUntil = sampleCounter + (int64_t) (sr * 1.0); }
        if ((Section) i == Section::TapeStop && st.target) { tapeActive = true; tapePos = 0; tapeRate = 1.0; }
        if ((Section) i == Section::Freeze && st.target) freezeCaptured = false;
        if ((Section) i == Section::Stutter && st.target) stutterAnchored = false;
    }
    for (size_t i = 0; i < (size_t) Section::Count; ++i) {
        auto& st = sections[i];
        if (st.oneshotUntil > 0 && sampleCounter >= st.oneshotUntil) { st.target = false; st.oneshotUntil = 0; }
        String id (secIds[i]);
        double ms = st.target ? p ((id + "_atk").toRawUTF8()) : p ((id + "_rel").toRawUTF8());
        st.sm.prepare (sr, jmax (1.0, ms));
    }

    // filter coefficients once per block (cheap; smoothed by section amount)
    int hpStages = (int) p ("hp_slope"), lpStages = (int) p ("lp_slope");
    for (int ch = 0; ch < 2; ++ch) {
        for (auto& f : hp[ch]) f.highpass (sr, p ("hp_cut"), p ("hp_res"));
        for (auto& f : lp[ch]) f.lowpass (sr, p ("lp_cut"), p ("lp_res"));
        crushTone[ch].lowpass (sr, 9000, 0.71);
        hornsTone[ch].lowpass (sr, p ("horns_tone"), 0.71);
    }
    const double beatSamples = sr * 60.0 / jmax (20.0, hostBpm);
    const double stutDivs[] = { 1.0, 0.5, 0.25, 0.125, 0.0625 };
    double stutLen = beatSamples * stutDivs[jlimit (0, 4, (int) p ("stut_div"))];
    const double gateDivs[] = { 0.5, 0.25, 0.125 };
    double gateLen = beatSamples * gateDivs[jlimit (0, 2, (int) p ("gate_div"))];
    float outGain = Decibels::decibelsToGain (p ("out_gain"));

    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : L;

    for (int i = 0; i < n; ++i, ++sampleCounter) {
        float dryL = L[i], dryR = R[i];
        ring.push (dryL, dryR);
        float amt[(size_t) Section::Count];
        for (size_t s = 0; s < (size_t) Section::Count; ++s)
            amt[s] = sections[s].amount = sections[s].sm.next (sections[s].target ? 1.0f : 0.0f);
        auto mixAmt = [&] (Section s) { return amt[(size_t) s] * p ((String (secIds[(size_t) s]) + "_mix").toRawUTF8()); };

        float wetL = dryL, wetR = dryR;

        // --- time sections (read capture ring; dry path never delayed) ---
        if (amt[(size_t) Section::TapeStop] > 0.001f && tapeActive) {
            double t = jmin (1.0, tapePos / (sr * p ("tape_time")));
            tapeRate = std::pow (1.0 - t, p ("tape_curve"));
            tapePos += 1.0;
            double ago = tapePos - tapePos * tapeRate; // growing lag = pitch down
            float a = mixAmt (Section::TapeStop);
            wetL = wetL * (1 - a) + ring.read (0, ago) * a;
            wetR = wetR * (1 - a) + ring.read (1, ago) * a;
            if (t >= 1.0 && !sections[(size_t) Section::TapeStop].target) tapeActive = false;
        }
        if (amt[(size_t) Section::Stutter] > 0.001f) {
            if (!stutterAnchored) { stutterAnchor = sampleCounter; stutterAnchored = true; }
            double phase = std::fmod ((double) (sampleCounter - stutterAnchor), stutLen);
            double ago = phase + 1.0;
            float gate = phase < stutLen * p ("stut_gate") ? 1.0f : 0.0f;
            float a = mixAmt (Section::Stutter);
            wetL = wetL * (1 - a) + ring.read (0, ago) * gate * a;
            wetR = wetR * (1 - a) + ring.read (1, ago) * gate * a;
        }
        if (amt[(size_t) Section::Freeze] > 0.001f) {
            double len = sr * p ("freeze_len") * 0.001;
            if (!freezeCaptured) { freezeStart = len; freezeCaptured = true; }
            double phase = std::fmod ((double) sampleCounter, len);
            double ago = freezeStart - phase; if (ago < 1) ago += len;
            float xf = (float) jmin (1.0, jmin (phase, len - phase) / (sr * 0.01));
            float a = mixAmt (Section::Freeze) * xf;
            wetL = wetL * (1 - a) + ring.read (0, ago) * a;
            wetR = wetR * (1 - a) + ring.read (1, ago) * a;
        }

        // --- filters (always running to avoid state clicks; crossfaded by amount) ---
        {
            float hL = wetL, hR = wetR, lL = wetL, lR = wetR;
            for (int s = 0; s < hpStages; ++s) { hL = hp[0][s].process (hL); hR = hp[1][s].process (hR); }
            for (int s = 0; s < lpStages; ++s) { lL = lp[0][s].process (lL); lR = lp[1][s].process (lR); }
            float ah = mixAmt (Section::HighPass), al = mixAmt (Section::LowPass);
            wetL = wetL * (1 - ah) + hL * ah;  wetR = wetR * (1 - ah) + hR * ah;
            wetL = wetL * (1 - al) + lL * al;  wetR = wetR * (1 - al) + lR * al;
        }
        // --- crush ---
        if (amt[(size_t) Section::Crush] > 0.001f) {
            int hold = jmax (1, (int) p ("crush_rate"));
            if (++crushCount >= hold) { crushCount = 0; crushHold[0] = wetL; crushHold[1] = wetR; }
            float steps = std::pow (2.0f, p ("crush_bits") - 1.0f);
            float drive = Decibels::decibelsToGain (p ("crush_drive"));
            float cL = crushTone[0].process (std::round (std::tanh (crushHold[0] * drive) * steps) / steps);
            float cR = crushTone[1].process (std::round (std::tanh (crushHold[1] * drive) * steps) / steps);
            float a = mixAmt (Section::Crush);
            wetL = wetL * (1 - a) + cL * a; wetR = wetR * (1 - a) + cR * a;
        }
        // --- horns saturation (1x tanh, tone-filtered; no oversampling = no latency) ---
        if (amt[(size_t) Section::Horns] > 0.001f) {
            float drive = Decibels::decibelsToGain (p ("horns_drive"));
            float norm = 1.0f / std::tanh (jmin (drive, 8.0f));
            float hL = hornsTone[0].process (std::tanh (wetL * drive) * norm * 0.8f);
            float hR = hornsTone[1].process (std::tanh (wetR * drive) * norm * 0.8f);
            float a = mixAmt (Section::Horns);
            wetL = wetL * (1 - a) + hL * a; wetR = wetR * (1 - a) + hR * a;
        }
        // --- halo chorus ---
        haloBuf.push (wetL, wetR);
        if (amt[(size_t) Section::Halo] > 0.001f) {
            haloPhase += 2 * M_PI * p ("halo_rate") / sr;
            double dly = sr * 0.012 + std::sin (haloPhase) * sr * 0.008 * p ("halo_depth");
            float a = mixAmt (Section::Halo) * 0.5f;
            wetL += haloBuf.read (0, jmax (1.0, dly)) * a;
            wetR += haloBuf.read (1, jmax (1.0, dly * 1.07)) * a;
        }
        // --- bloom feedback-delay throw ---
        {
            float a = mixAmt (Section::Bloom);
            float sumL = 0, sumR = 0;
            const double times[4] = { 0.0297, 0.0371, 0.0411, 0.0437 };
            for (int k = 0; k < 4; ++k) {
                double ago = sr * times[k] * p ("bloom_size");
                float fbL = bloomBuf[(size_t) k].read (0, ago), fbR = bloomBuf[(size_t) k].read (1, ago);
                bloomBuf[(size_t) k].push (wetL * 0.5f + fbR * p ("bloom_decay"),
                                            wetR * 0.5f + fbL * p ("bloom_decay"));
                sumL += fbL; sumR += fbR;
            }
            wetL += sumL * 0.25f * a; wetR += sumR * 0.25f * a;
        }
        // --- widen (mid/side) ---
        if (amt[(size_t) Section::Widen] > 0.001f) {
            float mid = (wetL + wetR) * 0.5f, side = (wetL - wetR) * 0.5f;
            float w = 1.0f + (p ("widen_width") - 1.0f) * mixAmt (Section::Widen);
            wetL = mid + side * w; wetR = mid - side * w;
        }
        // --- gate chop ---
        if (amt[(size_t) Section::GateChop] > 0.001f) {
            gatePhase = std::fmod (gatePhase + 1.0, gateLen);
            float g = gatePhase < gateLen * 0.5 ? 1.0f : 1.0f - p ("gate_depth");
            float a = mixAmt (Section::GateChop);
            wetL *= (1 - a) + g * a; wetR *= (1 - a) + g * a;
        }
        // --- riser ---
        {
            float a = mixAmt (Section::Riser);
            riserEnv += ((sections[(size_t) Section::Riser].target ? 1.0 : 0.0) - riserEnv)
                        / (sr * jmax (0.05f, p ("riser_len")));
            if (a > 0.001f) {
                double cut = 200.0 * std::pow (p ("riser_peak") / 200.0, riserEnv);
                riserLp[0].lowpass (sr, cut, 2.0); riserLp[1].lowpass (sr, cut, 2.0);
                float nz = (noise.nextFloat() * 2.0f - 1.0f) * p ("riser_noise") * (float) riserEnv;
                wetL = wetL * (1 - a) + (riserLp[0].process (wetL + nz)) * a;
                wetR = wetR * (1 - a) + (riserLp[1].process (wetR + nz)) * a;
            }
        }
        // --- envelope filter (POINT gesture): resonant lowpass whose cutoff
        // follows the input envelope. No gesture = dry (the bypass state). ---
        {
            float a = mixAmt (Section::EnvFilter);
            float level = jmax (std::fabs (dryL), std::fabs (dryR));
            float coeff = level > envLevel ? 0.35f : (float) std::exp (-1.0 / (sr * 0.090));
            envLevel = level + (envLevel - level) * coeff;
            if (a > 0.001f) {
                float drive = jlimit (0.0f, 1.0f, envLevel * 2.2f * p ("env_sens"));
                double targetCut = p ("env_base") * std::pow (2.0, p ("env_range") * drive);
                envCut += (targetCut - envCut) * 0.02;
                if ((sampleCounter & 15) == 0)
                    for (int ch = 0; ch < 2; ++ch) envLp[ch].lowpass (sr, envCut, p ("env_res"));
                float eL = envLp[0].process (wetL), eR = envLp[1].process (wetR);
                wetL = wetL * (1 - a) + eL * a;
                wetR = wetR * (1 - a) + eR * a;
            }
        }
        float outL = wetL * outGain;
        float outR = wetR * outGain;
        limiter.process (outL, outR); // always last, cannot be gestured off
        L[i] = outL; if (buffer.getNumChannels() > 1) R[i] = outR;
    }
}

AudioProcessorEditor* OwhCamProcessor::createEditor() { return new OwhCamEditor (*this); }
void OwhCamProcessor::getStateInformation (MemoryBlock& dest)
{ if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest); }
void OwhCamProcessor::setStateInformation (const void* data, int size)
{ if (auto xml = getXmlFromBinary (data, size)) apvts.replaceState (ValueTree::fromXml (*xml)); }


// ---- bundled hand tracker (auto-launched) + camera preview stream ----
#if JUCE_WINDOWS
 #include <windows.h>
 static void owhModuleAnchor() {}
#endif

void OwhCamProcessor::startTracker()
{
    if (trackerProcess.isRunning()) { trackerStatus = "TRACKER RUNNING"; return; }
#if JUCE_WINDOWS
    char dllPath[MAX_PATH] = {};
    HMODULE mod = nullptr;
    if (GetModuleHandleExA (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
                              | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR> (&owhModuleAnchor), &mod)
        && GetModuleFileNameA (mod, dllPath, MAX_PATH) > 0)
    {
        auto dllDir = File (String (dllPath)).getParentDirectory();
        // VST3: Contents/x86_64-win/OWH CAM.vst3 -> Contents/Resources/tracker
        // Standalone: tracker/ sits beside the .exe
        File candidates[] = {
            dllDir.getParentDirectory().getChildFile ("Resources/tracker/OWH-Tracker.exe"),
            dllDir.getChildFile ("tracker/OWH-Tracker.exe"),
            dllDir.getChildFile ("OWH-Tracker.exe")
        };
        for (auto& exe : candidates) {
            if (exe.existsAsFile()) {
                StringArray args { exe.getFullPathName(), "--port", "47861",
                                   "--preview-port", "47862" };
                if (trackerProcess.start (args)) {
                    trackerStatus = "TRACKER STARTING - CAMERA WARMING UP";
                    return;
                }
            }
        }
        trackerStatus = "TRACKER EXE NOT FOUND IN PLUGIN FOLDER";
    } else trackerStatus = "TRACKER: COULD NOT LOCATE PLUGIN FOLDER";
#else
    trackerStatus = "TRACKER BUNDLED IN WINDOWS BUILD ONLY";
#endif
}

void OwhCamProcessor::startPreviewServer()
{
    if (! previewServer.createListener (47862, "127.0.0.1")) return;
    previewRun.store (true);
    previewThread = std::thread ([this] {
        while (previewRun.load()) {
            std::unique_ptr<StreamingSocket> client (previewServer.waitForNextConnection());
            if (client == nullptr) continue;
            while (previewRun.load() && client->isConnected()) {
                uint32_t lenBE = 0;
                if (client->read (&lenBE, 4, true) != 4) break;
                uint32_t len = ByteOrder::swapIfBigEndian (lenBE);
                if (len == 0 || len > 2000000) break;
                MemoryBlock jpeg (len);
                if (client->read (jpeg.getData(), (int) len, true) != (int) len) break;
                auto img = ImageFileFormat::loadFrom (jpeg.getData(), jpeg.getSize());
                if (img.isValid()) {
                    const ScopedLock sl (previewLock);
                    previewImage = img;
                    lastPreviewMs.store (Time::currentTimeMillis());
                }
            }
        }
    });
}

Image OwhCamProcessor::preview() const
{
    const ScopedLock sl (previewLock);
    return previewImage;
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OwhCamProcessor(); }
