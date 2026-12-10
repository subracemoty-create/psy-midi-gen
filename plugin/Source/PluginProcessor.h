#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <vector>
#include "Synth.h"

struct PatStep
{
    bool on = false;
    int note = 60;
    int vel = 100;
    double gate = 0.5;   // in 16th steps
    bool acc = false;
    bool slide = false;
};

struct Pattern
{
    std::vector<PatStep> steps;
    double bpm = 138.0;
    bool kick = false, hat = false, synthOn = true;
    psy::SynthParams syn;
};

class PsyProcessor : public juce::AudioProcessor
{
public:
    PsyProcessor();

    void prepareToPlay (double sampleRate, int blockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Subrace"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- bridge to the web UI (message thread) ----
    void updateFromUI (const juce::String& json, const juce::String& midiBase64, const juce::String& name);
    juce::String getUIJson() const;
    juce::File writeMidiTo (const juce::File& dir, bool uniqueName) const;
    void setUiRev (const juce::String& rev);
    void setWav (juce::MemoryBlock&& data, const juce::String& name, const juce::String& rev);
    bool hasWav() const;
    bool isWavFresh() const;   // rendered from the latest pattern/settings
    juce::String getWavName() const;
    juce::File ensureWavFile (const juce::File& dir);   // writes the current render once, reuses it after
    void setFreeRun (bool shouldRun) { freeRunRequest.store (shouldRun ? 1 : 0); }

    // read by the editor's timer
    std::atomic<int> uiStep { -1 };
    std::atomic<bool> uiPlaying { false }, uiHostTempo { false };
    std::atomic<double> uiBpm { 0.0 };

private:
    static bool parsePattern (const juce::String& json, Pattern& out);
    void setPending (Pattern&& p);
    void renderAudio (juce::AudioBuffer<float>&, int start, int num);

    enum EvType { evOn, evOff, evTie, evKick, evHat };
    struct Ev { int off; EvType type; int note; int vel; bool acc; bool glide; };

    // shared between threads
    juce::SpinLock patLock;
    Pattern pending;
    bool hasPending = false;
    mutable juce::CriticalSection uiLock;
    juce::String uiJson;
    juce::MemoryBlock midiBytes;
    juce::String midiName { "PsyGen.mid" };
    juce::MemoryBlock wavBytes;
    juce::String wavName { "Subrace.wav" }, wavRev, uiRev;
    int wavVersion = 0, wavWrittenVersion = -1;
    juce::File wavWritten;
    std::atomic<int> freeRunRequest { -1 };

    // audio thread only
    Pattern pat;
    psy::MonoSynth synth;
    psy::Kick kick;
    psy::Hat hat;
    double sr = 44100.0;
    bool freeRun = false, wasRunning = false;
    double freeStep = 0.0, expectedStep = -1.0e9, offAt = 0.0;
    long long nextStep = 0;
    int activeNote = -1;
    bool activeSlide = false;
    std::vector<Ev> evs;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyProcessor)
};
