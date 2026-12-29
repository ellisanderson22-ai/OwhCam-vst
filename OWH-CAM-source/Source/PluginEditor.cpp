#include "PluginEditor.h"
using namespace juce;

static const int bones[][2] = { {0,1},{1,2},{2,3},{3,4},{0,5},{5,6},{6,7},{7,8},{5,9},{9,10},
    {10,11},{11,12},{9,13},{13,14},{14,15},{15,16},{13,17},{17,18},{18,19},{19,20},{0,17} };


// BEST DOGGER HUD: red JARVIS-style tracking display.
static const Colour HUD_RED   { 0xffff1e1e };
static const Colour HUD_DIM   { 0xff8f1218 };
static const Colour HUD_PALE  { 0xffffd7d7 };

void LcdComponent::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Colour (0xff0a0406)); g.fillRect (b);

    // camera feed (dimmed, red-tinted) from the bundled tracker
    auto img = proc.preview();
    if (img.isValid()) {
        g.setOpacity (0.55f);
        g.drawImage (img, b, RectanglePlacement::fillDestination);
        g.setOpacity (1.0f);
        g.setColour (Colour (0x55ff0000)); g.fillRect (b);
        g.setColour (Colour (0xaa0a0406)); g.fillRect (b);
    }
    // HUD grid + scan sweep
    g.setColour (Colour (0x22ff1e1e));
    for (float x = b.getX(); x < b.getRight(); x += 40.0f) g.drawVerticalLine ((int) x, b.getY(), b.getBottom());
    for (float y = b.getY(); y < b.getBottom(); y += 40.0f) g.drawHorizontalLine ((int) y, b.getX(), b.getRight());
    float sweep = b.getX() + std::fmod ((float) Time::currentTimeMillis() * 0.08f, b.getWidth());
    g.setColour (Colour (0x33ff1e1e)); g.fillRect (sweep, b.getY(), 2.0f, b.getHeight());
    // corner brackets
    g.setColour (HUD_RED);
    const float L = 26.0f;
    for (int k = 0; k < 4; ++k) {
        float cx = (k % 2 == 0) ? b.getX() + 8 : b.getRight() - 8;
        float cy = (k < 2) ? b.getY() + 8 : b.getBottom() - 8;
        float sx = (k % 2 == 0) ? 1.0f : -1.0f, sy = (k < 2) ? 1.0f : -1.0f;
        g.drawLine (cx, cy, cx + sx * L, cy, 2.5f);
        g.drawLine (cx, cy, cx, cy + sy * L, 2.5f);
    }

    auto hands = proc.lastHands();
    bool anyHand = false;
    const int fingertips[] = { 4, 8, 12, 16, 20 };
    for (auto& h : hands) if (h.present) {
        anyHand = true;
        // landmarks arrive already mirrored (selfie view); draw as-is
        auto pt = [&] (int i) { return Point<float> (b.getX() + h.x (i) * b.getWidth(),
                                                     b.getY() + h.y (i) * b.getHeight()); };
        // bones: glowing red core over dim halo
        for (auto& bone : bones) {
            g.setColour (Colour (0x55ff1e1e));
            g.drawLine (Line<float> (pt (bone[0]), pt (bone[1])), 5.0f);
            g.setColour (HUD_RED);
            g.drawLine (Line<float> (pt (bone[0]), pt (bone[1])), 1.8f);
        }
        // digitized red rings on every joint, bigger on fingertips
        float pulse = 1.0f + 0.18f * std::sin ((float) Time::currentTimeMillis() * 0.008f);
        for (int i = 0; i < 21; ++i) {
            bool tip = false;
            for (int t : fingertips) if (t == i) tip = true;
            float r = (tip ? 11.0f : 6.5f) * pulse;
            auto c = pt (i);
            g.setColour (HUD_RED);
            g.drawEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c), tip ? 2.4f : 1.6f);
            g.setColour (Colour (0x88ff1e1e));
            g.drawEllipse (Rectangle<float> (r * 3.1f, r * 3.1f).withCentre (c), 1.0f);
            g.setColour (HUD_PALE);
            g.fillEllipse (Rectangle<float> (3.5f, 3.5f).withCentre (c));
            if (tip) { // tick marks, Stark-style
                for (int k = 0; k < 4; ++k) {
                    float a = k * MathConstants<float>::halfPi + 0.4f;
                    g.setColour (HUD_RED);
                    g.drawLine (c.x + std::cos (a) * r * 1.25f, c.y + std::sin (a) * r * 1.25f,
                                c.x + std::cos (a) * r * 1.6f,  c.y + std::sin (a) * r * 1.6f, 1.8f);
                }
            }
        }
        // rotating reticle around palm centre
        auto c = pt (9);
        float rot = (float) Time::currentTimeMillis() * 0.0012f;
        for (int k = 0; k < 3; ++k) {
            Path arc;
            arc.addCentredArc (c.x, c.y, 58.0f, 58.0f, 0.0f,
                               rot + k * 2.094f, rot + k * 2.094f + 1.5f, true);
            g.setColour (Colour (0xccff1e1e));
            g.strokePath (arc, PathStrokeType (2.0f));
        }
    }
    if (! anyHand) {
        g.setColour (HUD_PALE); g.setFont (Font (FontOptions (16.0f)).boldened());
        g.drawText (proc.landmarkAgeMs() < 4000 ? "HAND LOST - SHOW ME YOUR HAND"
                                                : "SCANNING FOR HAND...",
                    getLocalBounds(), Justification::centred);
        g.setFont (Font (FontOptions (11.5f))); g.setColour (HUD_DIM);
        g.drawText (proc.getTrackerStatus(), getLocalBounds().translated (0, 24), Justification::centred);
    }
    // HUD readouts
    g.setFont (Font (FontOptions (13.0f)).boldened()); g.setColour (HUD_RED);
    g.drawText ("BEST DOGGER // OWH CAM", 14, 10, 240, 18, Justification::left);
    g.drawText (anyHand ? "HAND LOCKED" : "SEARCHING", (int) b.getWidth() - 150, 10, 136, 18, Justification::right);
    g.setFont (Font (FontOptions (17.0f)).boldened()); g.setColour (HUD_PALE);
    g.drawText (String ("GESTURE: ") + gestureName (proc.currentGesture()), 14, 32, 280, 22, Justification::left);
    g.setFont (Font (FontOptions (11.5f))); g.setColour (HUD_DIM);
    g.drawText ("DEFAULT: DRY / BYPASS - GESTURE = EFX", 14, (int) b.getHeight() - 24, 320, 16, Justification::left);
    g.drawText (Time::getCurrentTime().formatted ("%H:%M:%S"), (int) b.getWidth() - 90,
                (int) b.getHeight() - 24, 76, 16, Justification::right);
    // MPC-style XY pad: framed square, crosshair at hand position, readouts
    // for the active effect's X/Y parameters. Mix is never XY-controlled.
    if (auto xy = proc.getXyInfo(); xy.valid) {
        const float pad = 150.0f;
        Rectangle<float> padBounds (b.getRight() - pad - 16.0f, 56.0f, pad, pad);
        g.setColour (Colour (0x660a0406)); g.fillRect (padBounds);
        g.setColour (HUD_RED); g.drawRect (padBounds, 2.0f);
        g.setColour (Colour (0x44ff1e1e));
        for (int k = 1; k < 3; ++k) {
            float fx = padBounds.getX() + pad * (float) k / 3.0f;
            float fy = padBounds.getY() + pad * (float) k / 3.0f;
            g.drawVerticalLine ((int) fx, padBounds.getY(), padBounds.getBottom());
            g.drawHorizontalLine ((int) fy, padBounds.getX(), padBounds.getRight());
        }
        float cx = padBounds.getX() + xy.x * pad;
        float cy = padBounds.getY() + (1.0f - xy.y) * pad;
        g.setColour (Colour (0x88ff1e1e));
        g.drawVerticalLine ((int) cx, padBounds.getY(), padBounds.getBottom());
        g.drawHorizontalLine ((int) cy, padBounds.getX(), padBounds.getRight());
        g.setColour (HUD_RED);
        g.drawEllipse (Rectangle<float> (22.0f, 22.0f).withCentre ({ cx, cy }), 2.2f);
        g.setColour (HUD_PALE);
        g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre ({ cx, cy }));
        auto valueText = [&] (const String& id) {
            if (auto* param = proc.apvts.getParameter (id))
                return param->getCurrentValueAsText();
            return String ("--");
        };
        g.setFont (Font (FontOptions (12.0f)).boldened()); g.setColour (HUD_PALE);
        g.drawText (String ("XY // ") + sectionName ((Section) xy.section),
                    (int) padBounds.getX(), (int) padBounds.getY() - 20, (int) pad, 16,
                    Justification::left);
        g.setFont (Font (FontOptions (11.5f))); g.setColour (HUD_RED);
        g.drawText ("X " + xy.xLabel + ": " + valueText (xy.xId),
                    (int) padBounds.getX(), (int) padBounds.getBottom() + 4, (int) pad, 15,
                    Justification::left);
        g.drawText ("Y " + xy.yLabel + ": " + valueText (xy.yId),
                    (int) padBounds.getX(), (int) padBounds.getBottom() + 20, (int) pad, 15,
                    Justification::left);
    }
    int64_t since = Time::currentTimeMillis() - proc.lastFiredMs();
    if (since < 900 && proc.lastFiredName().isNotEmpty()) {
        g.setColour (HUD_PALE); g.setFont (Font (FontOptions (30.0f)).boldened());
        g.drawText ("[ " + proc.lastFiredName() + " ]", getLocalBounds(), Justification::centred);
    }
}


static std::vector<std::pair<String,String>> knobParamsFor (Section s)
{
    switch (s) {
        case Section::HighPass: return {{"hp_cut","Cutoff"},{"hp_res","Reso"},{"hp_slope","Slope"},{"hp_mix","Mix"}};
        case Section::LowPass:  return {{"lp_cut","Cutoff"},{"lp_res","Reso"},{"lp_slope","Slope"},{"lp_mix","Mix"}};
        case Section::TapeStop: return {{"tape_time","Time"},{"tape_curve","Curve"},{"tape_mix","Mix"},{"tape_rel","Release"}};
        case Section::Stutter:  return {{"stut_gate","Gate"},{"stut_mix","Mix"},{"stut_atk","Attack"},{"stut_rel","Release"}};
        case Section::Bloom:    return {{"bloom_decay","Decay"},{"bloom_size","Size"},{"bloom_mix","Mix"},{"bloom_rel","Release"}};
        case Section::Freeze:   return {{"freeze_len","Length"},{"freeze_mix","Mix"},{"freeze_atk","Attack"},{"freeze_rel","Release"}};
        case Section::Halo:     return {{"halo_rate","Rate"},{"halo_depth","Depth"},{"halo_fb","Feedback"},{"halo_mix","Mix"}};
        case Section::Widen:    return {{"widen_width","Width"},{"widen_mix","Mix"},{"widen_atk","Attack"},{"widen_rel","Release"}};
        case Section::Crush:    return {{"crush_bits","Bits"},{"crush_rate","Downsamp"},{"crush_drive","Drive"},{"crush_mix","Mix"}};
        case Section::GateChop: return {{"gate_depth","Depth"},{"gate_mix","Mix"},{"gate_atk","Attack"},{"gate_rel","Release"}};
        case Section::Riser:    return {{"riser_len","Length"},{"riser_peak","Peak"},{"riser_noise","Noise"},{"riser_mix","Mix"}};
        case Section::Horns:    return {{"horns_drive","Drive"},{"horns_tone","Tone"},{"horns_mix","Mix"},{"horns_rel","Release"}};
        default:                return {{"env_sens","Sensitivity"},{"env_base","Base Hz"},{"env_range","Range Oct"},{"env_res","Resonance"}};
    }
}
static const char* secId (Section s) {
    static const char* ids[] = { "env","hp","lp","tape","stut","bloom","freeze",
                                 "halo","widen","crush","gate","riser","horns","prayer" };
    return ids[(size_t) s];
}

OwhCamEditor::OwhCamEditor (OwhCamProcessor& p) : AudioProcessorEditor (&p), proc (p), lcd (p)
{
    addAndMakeVisible (lcd);
    for (size_t i = 0; i < pads.size(); ++i) {
        auto sec = (Section) i;
        pads[i].setButtonText (sectionName (sec));
        pads[i].setClickingTogglesState (false);
        pads[i].onStateChange = [this, sec] {
            if (pads[(size_t) sec].isDown()) { selectSection (sec); proc.triggerSection (sec, true); }
            else proc.triggerSection (sec, false);
        };
        addAndMakeVisible (pads[i]);
    }
    prayerBtn.onClick = [this] { proc.prayerReset(); };
    addAndMakeVisible (prayerBtn);
    trackerBtn.onClick = [this] { proc.startTracker(); };
    addAndMakeVisible (trackerBtn);
    proc.startTracker(); // camera + hand tracking come up with the plugin
    modeBox.addItemList ({ "Momentary", "Latch", "One-Shot" }, 1);
    addAndMakeVisible (modeBox);
    status.setJustificationType (Justification::centred);
    addAndMakeVisible (status);
    selectSection (Section::EnvFilter);
    setSize (860, 640);
    startTimerHz (20);
}
OwhCamEditor::~OwhCamEditor() { stopTimer(); }

void OwhCamEditor::selectSection (Section s) { selected = s; rebuildKnobs(); resized(); repaint(); }

void OwhCamEditor::rebuildKnobs()
{
    knobs.clear();
    for (auto& [id, name] : knobParamsFor (selected)) {
        auto k = std::make_unique<Knob>();
        k->slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k->slider.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 16);
        k->label.setText (name, dontSendNotification);
        k->label.setJustificationType (Justification::centred);
        addAndMakeVisible (k->slider); addAndMakeVisible (k->label);
        k->att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->slider);
        knobs.push_back (std::move (k));
    }
    modeAtt.reset();
    modeAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (
        proc.apvts, String (secId (selected)) + "_mode", modeBox);
}

void OwhCamEditor::timerCallback()
{
    for (size_t i = 0; i < pads.size(); ++i) {
        float a = proc.sectionAmount ((Section) i);
        pads[i].setColour (TextButton::buttonColourId,
            (Section) i == selected ? Colour (0xff5a1016) : Colour (0xff18090c));
        pads[i].setColour (TextButton::textColourOffId,
            a > 0.05f ? Colour (0xffff2a2a) : Colour (0xffffc9c9));
    }
    bool tracking = proc.landmarkAgeMs() < 1500;
    status.setText (String ("gesture: ") + gestureName (proc.currentGesture())
        + "   hand: " + (tracking ? "TRACKED" : "not seen")
        + "   " + proc.getTrackerStatus()
        + "   latency: 0 samples", dontSendNotification);
}


void OwhCamEditor::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    // dark HUD body, red trim
    g.setGradientFill (ColourGradient (Colour (0xff1a070a), b.getTopLeft(),
                                       Colour (0xff050203), b.getBottomLeft(), false));
    g.fillRoundedRectangle (b.reduced (4), 16.0f);
    g.setColour (HUD_RED);
    g.drawRoundedRectangle (b.reduced (4), 16.0f, 1.6f);
    g.setColour (Colour (0x44ff1e1e));
    g.drawRoundedRectangle (b.reduced (9), 13.0f, 1.0f);
    // gold diamond dog tag (Best Dogger)
    {
        Path tag;
        auto c = Point<float> (44.0f, 34.0f);
        tag.startNewSubPath (c.x, c.y - 15); tag.lineTo (c.x + 12, c.y);
        tag.lineTo (c.x, c.y + 15); tag.lineTo (c.x - 12, c.y); tag.closeSubPath();
        g.setColour (Colour (0xffffc21e)); g.fillPath (tag);
        g.setColour (Colour (0xff0a0406));
        g.fillEllipse (Rectangle<float> (6, 6).withCentre (c + Point<float> (0, -3)));
    }
    g.setColour (HUD_PALE); g.setFont (Font (FontOptions (21.0f)).boldened());
    g.drawText ("OWH CAM", 66, 14, 200, 26, Justification::left);
    g.setColour (HUD_RED); g.setFont (Font (FontOptions (11.0f)).boldened());
    g.drawText ("BEST DOGGER TACTICAL EFX // ROWH AUDIO", 66, 40, 380, 14, Justification::left);
    auto lcdArea = Rectangle<int> (28, 60, 520, 390);
    g.setColour (Colour (0xff12040a)); g.fillRoundedRectangle (lcdArea.expanded (8).toFloat(), 10.0f);
    g.setColour (HUD_DIM); g.drawRoundedRectangle (lcdArea.expanded (8).toFloat(), 10.0f, 1.2f);
    g.setColour (HUD_RED); g.setFont (Font (FontOptions (12.5f)).boldened());
    g.drawText ("GESTURE MAP", 580, 60, 240, 16, Justification::left);
    g.setFont (Font (FontOptions (11.5f))); g.setColour (HUD_PALE);
    StringArray lines;
    for (int gi = 1; gi < 14; ++gi) {
        int sec = proc.gestureEngine.mapping[(size_t) gi];
        if (sec >= 0) lines.add (String (gestureName ((Gesture) gi)) + "  >  " + sectionName ((Section) sec));
    }
    for (int i = 0; i < lines.size(); ++i)
        g.drawText (lines[i], 580, 82 + i * 17, 250, 15, Justification::left);
}

void OwhCamEditor::resized()
{
    lcd.setBounds (28, 60, 520, 390);
    trackerBtn.setBounds (580, 300, 110, 30);
    prayerBtn.setBounds (700, 300, 132, 30);
    modeBox.setBounds (580, 340, 150, 26);
    status.setBounds (28, 606, 804, 20);
    // pads: 13 across two rows under LCD
    int pw = 60, ph = 34;
    for (size_t i = 0; i < pads.size(); ++i) {
        int row = (int) i / 7, col = (int) i % 7;
        pads[i].setBounds (28 + col * (pw + 4), 466 + row * (ph + 4), pw, ph);
    }
    // knobs right of pads
    for (size_t i = 0; i < knobs.size(); ++i) {
        int x = 500 + (int) i * 88;
        knobs[i]->label.setBounds (x, 466, 84, 16);
        knobs[i]->slider.setBounds (x, 482, 84, 84);
    }
}
