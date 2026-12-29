#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_osc/juce_osc.h>
#include "DspSections.h"
#include "GestureEngine.h"
#include <atomic>
#include <thread>

class OwhCamProcessor : public juce::AudioProcessor,
                        private juce::OSCReceiver::Listener<juce::OSCReceiver::MessageLoopCallback>
{
public:
    OwhCamProcessor();
    ~OwhCamProcessor() override;
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "OWH CAM"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Gesture / pad entry point (message thread or OSC thread; atomics to audio).
    void triggerSection (Section s, bool held);
    void prayerReset();
    float sectionAmount (Section s) const { return sections[(size_t) s].amount; }
    Gesture currentGesture() const { return gestureEngine.current(); }
    std::array<HandFrame,2> lastHands() const { return gestureEngine.lastHands(); }
    bool oscConnected() const { return oscOk; }
    void startTracker();
    bool trackerRunning() { return trackerProcess.isRunning(); }
    juce::String getTrackerStatus() const { return trackerStatus; }
    juce::Image preview() const;
    int64_t landmarkAgeMs() const { return juce::Time::currentTimeMillis() - lastLandmarkMs.load(); }
    juce::String lastFiredName() const { return lastFired; }
    int64_t lastFiredMs() const { return lastFiredTime; }

    // MPC-style XY state for the HUD. Section -1 / valid=false when no
    // gesture effect is active. XY never writes any *_mix parameter.
    struct XyInfo { int section = -1; float x = 0.5f, y = 0.5f; bool valid = false;
                    juce::String xId, yId, xLabel, yLabel; };
    XyInfo getXyInfo() const;

    juce::AudioProcessorValueTreeState apvts;
    GestureEngine gestureEngine;

private:
    void oscMessageReceived (const juce::OSCMessage&) override;
    void applyXyFromGesture();
    std::atomic<int> xySection { -1 };
    std::atomic<float> xyX { 0.5f }, xyY { 0.5f };
    std::atomic<bool> xyIsValid { false };
    int xyLastWrittenSection = -1;
    float xyLastWrittenX = -1.0f, xyLastWrittenY = -1.0f;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float p (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    double sr = 48000.0;
    int64_t sampleCounter = 0;
    double hostBpm = 120.0, hostPpq = 0.0; bool hostPlaying = false;
    owh::RingBuffer ring;
    owh::FastLimiter limiter;
    std::array<owh::SectionState, (size_t) Section::Count> sections;
    std::array<std::atomic<int>, (size_t) Section::Count> pendingTrigger {}; // -1 none,0 off,1 on,2 toggle,3 oneshot
    // filters: 2 cascaded biquads/ch for HP & LP (slope via cascade count)
    owh::Biquad hp[2][2], lp[2][2], riserLp[2], crushTone[2], hornsTone[2], envLp[2];
    float envLevel = 0.0f; double envCut = 300.0;
    // halo chorus/phaser-ish: short modulated delay
    owh::RingBuffer haloBuf; double haloPhase = 0;
    // bloom: feedback delay network (cheap reverb throw)
    std::array<owh::RingBuffer,4> bloomBuf; std::array<float,4> bloomFb {};
    // freeze / stutter / tape read heads
    double tapePos = 0, tapeRate = 1.0; bool tapeActive = false;
    double freezeStart = 0; bool freezeCaptured = false;
    int64_t stutterAnchor = 0; bool stutterAnchored = false;
    float crushHold[2] {}; int crushCount = 0;
    double gatePhase = 0, riserEnv = 0;
    juce::Random noise;
    juce::OSCReceiver osc; bool oscOk = false;
    HandFrame oscLeft, oscRight;
    juce::String lastFired; int64_t lastFiredTime = 0;
    // bundled tracker process + camera preview stream (localhost only)
    void startPreviewServer();
    juce::ChildProcess trackerProcess;
    juce::String trackerStatus { "TRACKER NOT STARTED" };
    juce::StreamingSocket previewServer;
    std::thread previewThread;
    std::atomic<bool> previewRun { false };
    mutable juce::CriticalSection previewLock;
    juce::Image previewImage;
    std::atomic<int64_t> lastPreviewMs { 0 }, lastLandmarkMs { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OwhCamProcessor)
};
