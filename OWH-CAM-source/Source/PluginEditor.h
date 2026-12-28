#pragma once
#include "PluginProcessor.h"
#include <juce_video/juce_video.h>
#define OWH_HAS_CAMERA (JUCE_WINDOWS || JUCE_MAC || JUCE_IOS || JUCE_ANDROID)

class LcdComponent : public juce::Component, private juce::Timer
{
public:
    explicit LcdComponent (OwhCamProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
    std::unique_ptr<juce::Component> cameraViewer; // JUCE CameraDevice preview when available
private:
    void timerCallback() override { repaint(); }
    OwhCamProcessor& proc;
};

class OwhCamEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit OwhCamEditor (OwhCamProcessor&);
    ~OwhCamEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    void selectSection (Section s);
    void rebuildKnobs();
    OwhCamProcessor& proc;
    LcdComponent lcd;
    juce::TextButton cameraBtn { "CAMERA" }, prayerBtn { "PRAYER RESET" };
    std::array<juce::TextButton, (size_t) Section::Count - 1> pads;
    Section selected = Section::HighPass;
    struct Knob { juce::Slider slider; juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att; };
    std::vector<std::unique_ptr<Knob>> knobs;
    juce::ComboBox modeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAtt;
    juce::Label status;
#if OWH_HAS_CAMERA
    std::unique_ptr<juce::CameraDevice> camera;
#endif
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OwhCamEditor)
};
