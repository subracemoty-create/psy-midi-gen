#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include <optional>
#include "GoaProcessor.h"

// A "drag me" pad: dragging it drops a file (MIDI clip or WAV audio) into Ableton.
class DragPad : public juce::Component
{
public:
    std::function<juce::File()> makeFile;
    juce::String label;
    bool audioIcon = false;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { dragging = false; }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

private:
    bool dragging = false, hover = false;
};

class GoaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GoaEditor (GoaProcessor&);
    ~GoaEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url);
    void saveMidi();
    void saveWav();
    void saveFileFromUI (const juce::var& v);
    static juce::File musicFolder();

    GoaProcessor& proc;
    DragPad drag, wavDrag;
    juce::TextButton saveBtn { "Save .mid file" }, saveWavBtn { "Save .wav file" };
    juce::Label status;
    juce::WebBrowserComponent web;

    int lastStep = -2, ticks = 0;
    bool lastPlaying = false, lastHost = false, pendingWavSave = false;
    double lastBpm = -1.0, lastSr = -1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GoaEditor)
};
