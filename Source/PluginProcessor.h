#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <memory>
#include "Effects.h"

class RGProcessor : public juce::AudioProcessor,
                    public juce::ChangeBroadcaster,
                    private juce::Timer
{
public:
    static constexpr int maxSeconds = 60;

    RGProcessor();
    ~RGProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                  { return true; }
    const juce::String getName() const override      { return "RG BOYS"; }
    bool acceptsMidi() const override                { return false; }
    bool producesMidi() const override               { return false; }
    double getTailLengthSeconds() const override     { return 0.0; }
    int getNumPrograms() override                    { return 1; }
    int getCurrentProgram() override                 { return 0; }
    void setCurrentProgram (int) override            {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Editor API
    void toggleCapture();
    bool isCapturing() const            { return armed.load(); }
    double capturedSeconds() const      { return capLen.load() / sampleRate; }
    void addStroke (rg::Stroke);
    void eraseAt (int sample);
    void clearStrokes();
    void undo();
    void redo();
    bool loadFile (const juce::File&);
    juce::File exportWav();
    int snapSample (int sample, bool roundUp) const;
    int clipLength() const;
    std::vector<rg::Stroke> getStrokes() const;
    void getPeaks (std::vector<float>&, int width, int from, int to) const;
    int getPlayPosition() const         { return playPos.load(); }
    double getClipRate() const          { return clipRate; }

private:
    struct Rendered
    {
        juce::AudioBuffer<float> audio;
        std::vector<float> mask;
        juce::int64 start = 0;
    };

    void timerCallback() override;
    void commitCapture();
    void render();
    void pushHistory();
    void setClip (juce::AudioBuffer<float>&&, juce::int64 start, double ppq, double bpm);

    juce::CriticalSection modelLock;
    juce::AudioBuffer<float> dry;
    std::vector<rg::Stroke> strokes;
    std::vector<std::vector<rg::Stroke>> undoStack, redoStack;
    juce::int64 clipStart = 0;
    double clipPpq = 0.0, clipBpm = 120.0, clipRate = 44100.0;

    juce::SpinLock renderLock;
    std::shared_ptr<const Rendered> rendered;

    juce::AudioBuffer<float> capture;
    std::atomic<bool> armed { false }, finishPending { false };
    std::atomic<int> capLen { 0 }, playPos { -1 };
    std::atomic<juce::int64> capStart { 0 }, lastTime { 0 };
    std::atomic<double> capPpq { 0.0 }, capBpm { 120.0 }, lastPpq { 0.0 };
    double sampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RGProcessor)
};
