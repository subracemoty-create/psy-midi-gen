#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include <optional>
#include "PluginProcessor.h"

// The "drag me" pad: dragging it drops the current pattern as a .mid clip into Ableton.
class DragPad : public juce::Component
{
public:
    std::function<juce::File()> makeFile;
    juce::String label;
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

private:
    bool dragging = false, hover = false;
};

class PsyEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PsyEditor (PsyProcessor&);
    ~PsyEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url);
    void saveMidi();
    void saveWav (const juce::String& base64, const juce::String& name);
    static juce::File musicFolder();

    PsyProcessor& proc;
    DragPad drag, wavDrag;
    juce::File lastWav;
    juce::TextButton saveBtn { "Save .mid file" };
    juce::Label status;
    juce::WebBrowserComponent web;

    int lastStep = -2, ticks = 0;
    bool lastPlaying = false, lastHost = false;
    double lastBpm = -1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyEditor)
};
