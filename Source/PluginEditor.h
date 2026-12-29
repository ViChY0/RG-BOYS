#pragma once
#include "PluginProcessor.h"

namespace rg
{
// Button drawn with the built-in pixel font
class PixButton : public juce::Button
{
public:
    PixButton (const juce::String& text, juce::Colour c) : juce::Button (text), colour (c)
    {
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
    }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    juce::Colour colour;
};

class DragBox : public juce::Component
{
public:
    explicit DragBox (RGProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
private:
    RGProcessor& proc;
    bool dragging = false;
};
}

class RGEditor : public juce::AudioProcessorEditor,
                 public juce::FileDragAndDropTarget,
                 private juce::ChangeListener,
                 private juce::Timer
{
public:
    explicit RGEditor (RGProcessor&);
    ~RGEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    void refresh();
    int sampleAt (int x) const;
    int xAt (int sample) const;

    RGProcessor& proc;
    juce::OwnedArray<rg::PixButton> fxButtons;
    rg::PixButton captureB, undoB, redoB, clearB, snapB;
    juce::Slider amount, fade;
    rg::DragBox drag;

    juce::Rectangle<int> wave { 176, 86, 708, 300 };
    std::vector<float> peaks;
    std::vector<rg::Stroke> strokes;
    int currentFx = 0, viewStart = 0, viewLen = 0, lastClipLen = 0;
    int anchor = -1, hover = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RGEditor)
};
