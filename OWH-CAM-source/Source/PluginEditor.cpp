#include "PluginEditor.h"
using namespace juce;

static const int bones[][2] = { {0,1},{1,2},{2,3},{3,4},{0,5},{5,6},{6,7},{7,8},{5,9},{9,10},
    {10,11},{11,12},{9,13},{13,14},{14,15},{15,16},{13,17},{17,18},{18,19},{19,20},{0,17} };

void LcdComponent::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Colour (0xff101418)); g.fillRect (b);
    // washed-out digicam gradient + scanlines
    g.setGradientFill (ColourGradient (Colour (0x331a2a3a), b.getTopLeft(),
                                       Colour (0x33000000), b.getBottomLeft(), false));
    g.fillRect (b);
    g.setColour (Colour (0x14000000));
    for (float y = b.getY(); y < b.getBottom(); y += 3.0f) g.drawHorizontalLine ((int) y, b.getX(), b.getRight());

    auto hands = proc.lastHands();
    bool anyHand = false;
    for (auto& h : hands) if (h.present) {
        anyHand = true;
        auto pt = [&] (int i) { return Point<float> (b.getX() + (1.0f - h.x (i)) * b.getWidth(),
                                                     b.getY() + h.y (i) * b.getHeight()); };
        g.setColour (Colour (0xff39ff6a));
        for (auto& bone : bones) g.drawLine (Line<float> (pt (bone[0]), pt (bone[1])), 2.0f);
        for (int i = 0; i < 21; ++i) g.fillEllipse (Rectangle<float> (5, 5).withCentre (pt (i)));
        // focus brackets around hand
        auto c = pt (9); float s = 46.0f;
        g.setColour (Colours::white);
        for (int k = 0; k < 4; ++k) {
            float sx = (k % 2 == 0 ? -1.0f : 1.0f), sy = (k < 2 ? -1.0f : 1.0f);
            g.drawLine (c.x + sx * s, c.y + sy * s, c.x + sx * s * 0.55f, c.y + sy * s, 2.0f);
            g.drawLine (c.x + sx * s, c.y + sy * s, c.x + sx * s, c.y + sy * s * 0.55f, 2.0f);
        }
    }
    if (!anyHand && cameraViewer == nullptr) {
        g.setColour (Colour (0xff8fa3b8)); g.setFont (Font (FontOptions (15.0f)));
        g.drawText (proc.oscConnected() ? "NO HAND - OSC :47861 LISTENING" : "NO CAMERA / OSC OFFLINE", getLocalBounds(), Justification::centred);
        g.setFont (Font (FontOptions (11.0f)));
        g.drawText ("run tools/mediapipe_osc_helper.py or press CAMERA", getLocalBounds().translated (0, 22), Justification::centred);
    }
    // OSD
    g.setFont (Font (FontOptions (14.0f)).boldened());
    g.setColour (Colours::red);
    if ((Time::currentTimeMillis() / 700) % 2 == 0) g.fillEllipse (10, 10, 10, 10);
    g.setColour (Colours::white);
    g.drawText ("REC  SP", 26, 6, 90, 18, Justification::left);
    g.drawText ("OWH CAM", (int) b.getWidth() - 110, 6, 100, 18, Justification::right);
    g.setFont (Font (FontOptions (12.0f)));
    g.drawText ("[||||  ]", (int) b.getWidth() - 70, (int) b.getHeight() - 22, 62, 16, Justification::right);
    g.drawText ("W ------o-- T", 10, (int) b.getHeight() - 22, 110, 16, Justification::left);
    g.setColour (Colour (0xffff8c1a));
    g.drawText (Time::getCurrentTime().formatted ("%Y/%m/%d %H:%M"),
                (int) b.getWidth() / 2 - 60, (int) b.getHeight() - 22, 120, 16, Justification::centred);
    // gesture + fired readout / shutter flash
    g.setColour (Colour (0xff39ff6a)); g.setFont (Font (FontOptions (16.0f)).boldened());
    g.drawText (gestureName (proc.currentGesture()), 10, 28, 160, 20, Justification::left);
    int64_t since = Time::currentTimeMillis() - proc.lastFiredMs();
    if (since < 900 && proc.lastFiredName().isNotEmpty()) {
        if (since < 90) { g.setColour (Colour (0xccffffff)); g.fillRect (b); }
        g.setColour (Colours::white); g.setFont (Font (FontOptions (26.0f)).boldened());
        g.drawText (proc.lastFiredName() + " >", getLocalBounds(), Justification::centred);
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
        default:                return {{"bypass_mix","Fade"},{"bypass_atk","Attack"},{"bypass_rel","Release"},{"out_gain","Out dB"}};
    }
}
static const char* secId (Section s) {
    static const char* ids[] = { "bypass","hp","lp","tape","stut","bloom","freeze",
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
    cameraBtn.onClick = [this] {
#if OWH_HAS_CAMERA
        if (camera == nullptr) {
            auto devices = CameraDevice::getAvailableDevices();
            if (!devices.isEmpty()) {
                camera.reset (CameraDevice::openDevice (0, 320, 240, 640, 480, false));
                if (camera != nullptr) {
                    lcd.cameraViewer.reset (camera->createViewerComponent());
                    lcd.addAndMakeVisible (lcd.cameraViewer.get());
                    lcd.cameraViewer->setBounds (lcd.getLocalBounds());
                    lcd.cameraViewer->toBack();
                }
            }
        } else { lcd.cameraViewer.reset(); camera.reset(); }
#else
        status.setText ("camera preview n/a on this platform - use OSC helper", dontSendNotification);
#endif
    };
    addAndMakeVisible (cameraBtn);
    modeBox.addItemList ({ "Momentary", "Latch", "One-Shot" }, 1);
    addAndMakeVisible (modeBox);
    status.setJustificationType (Justification::centred);
    addAndMakeVisible (status);
    selectSection (Section::HighPass);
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
            (Section) i == selected ? Colour (0xff3a4a5a) : Colour (0xff22282e));
        pads[i].setColour (TextButton::textColourOffId,
            a > 0.05f ? Colour (0xff39ff6a) : Colours::white);
    }
    status.setText (String ("gesture: ") + gestureName (proc.currentGesture())
        + "   OSC :47861 " + (proc.oscConnected() ? "listening" : "offline")
        + "   latency: 0 samples", dontSendNotification);
}

void OwhCamEditor::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    // silver digicam body
    g.setGradientFill (ColourGradient (Colour (0xffc9ccd1), b.getTopLeft(),
                                       Colour (0xff8b9096), b.getBottomLeft(), false));
    g.fillRoundedRectangle (b.reduced (4), 18.0f);
    g.setColour (Colour (0xff6d7278));
    g.drawRoundedRectangle (b.reduced (4), 18.0f, 2.0f);
    for (auto& corner : { b.getTopLeft(), b.getTopRight(), b.getBottomLeft(), b.getBottomRight() }) {
        auto c = corner + Point<float> (corner.x < b.getCentreX() ? 18.0f : -18.0f,
                                        corner.y < b.getCentreY() ? 18.0f : -18.0f);
        g.setColour (Colour (0xff555a60)); g.fillEllipse (Rectangle<float> (10, 10).withCentre (c));
        g.setColour (Colour (0xff33373c)); g.drawLine (c.x - 3, c.y, c.x + 3, c.y, 1.6f);
    }
    g.setColour (Colour (0xff2b2f34)); g.setFont (Font (FontOptions (20.0f)).boldened());
    g.drawText ("OWH CAM", 28, 14, 200, 24, Justification::left);
    g.setFont (Font (FontOptions (11.0f)));
    g.drawText ("Rowh Audio - gesture master EFX - 4.0 MEGA PIXELS", 28, 38, 340, 14, Justification::left);
    // LCD bezel
    auto lcdArea = Rectangle<int> (28, 60, 520, 390);
    g.setColour (Colour (0xff1c1f23)); g.fillRoundedRectangle (lcdArea.expanded (10).toFloat(), 10.0f);
    // mapping readout (right column)
    g.setColour (Colour (0xff2b2f34)); g.setFont (Font (FontOptions (12.0f)).boldened());
    g.drawText ("GESTURE MAP", 580, 60, 240, 16, Justification::left);
    g.setFont (Font (FontOptions (11.5f)));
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
    if (lcd.cameraViewer != nullptr) lcd.cameraViewer->setBounds (lcd.getLocalBounds());
    cameraBtn.setBounds (580, 300, 110, 30);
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
