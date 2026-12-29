#pragma once
#include "PluginProcessor.h"

class LcdComponent : public juce::Component, private juce::Timer
{
public:
    explicit LcdComponent (OwhCamProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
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
    juce::TextButton trackerBtn { "RESTART TRACKER" }, prayerBtn { "PRAYER RESET" };
    std::array<juce::TextButton, (size_t) Section::Count - 1> pads;
    Section selected = Section::EnvFilter;
    struct Knob { juce::Slider slider; juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att; };
    std::vector<std::unique_ptr<Knob>> knobs;
    juce::ComboBox modeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAtt;
    juce::Label status;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OwhCamEditor)
};
