#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <memory>
#include <vector>

// One MIDI note of the loop, in beats from the loop start
struct NoteEv { double s = 0.0, e = 0.0; int n = 60, v = 100; };

struct NoteSet
{
    std::vector<NoteEv> notes;
    double loopBeats = 8.0;      // loop length in quarter notes
    double stepsPerBeat = 4.0;   // 4 = 16ths, 6 = 1/16 triplets
    double bpm = 142.0;          // used when the host gives no tempo (standalone)
};

// The loop rendered by the web app (same synths + FX), played back in sync with the host
struct AudioLoop
{
    juce::AudioBuffer<float> audio;
    double loopBeats = 8.0;
};

class GoaProcessor : public juce::AudioProcessor
{
public:
    GoaProcessor();

    void prepareToPlay (double sampleRate, int blockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Goa Call & Response"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- bridge to the web UI (message thread) ----
    void updateFromUI (const juce::var& v);   // 'state' event
    void setLoopFromUI (const juce::var& v);  // 'loop' event
    juce::String getUIJson() const;
    juce::File writeMidiTo (const juce::File& dir, bool uniqueName) const;
    juce::File writeWavTo (const juce::File& dir);   // current loop x WAV loops; reused until it changes
    bool isLoopFresh() const;                        // audio matches the latest pattern/settings
    void setFreeRun (bool shouldRun) { freeRunRequest.store (shouldRun ? 1 : 0); }

    // read by the editor's timer
    std::atomic<int> uiStep { -1 };
    std::atomic<bool> uiPlaying { false }, uiHostTempo { false };
    std::atomic<double> uiBpm { 0.0 }, uiSampleRate { 48000.0 };

private:
    static bool parseNotes (const juce::String& json, NoteSet& out);
    bool decodeLoop (const void* data, size_t size, double loopBeats);
    void allNotesOff (juce::MidiBuffer&, int pos);

    // shared between threads
    juce::SpinLock lock;
    std::unique_ptr<NoteSet> pendingNotes, curNotes;
    std::unique_ptr<AudioLoop> pendingLoop, curLoop;
    bool hasPendingNotes = false, hasPendingLoop = false;

    mutable juce::CriticalSection uiLock;
    juce::String uiJson, notesJson, uiRev, loopRev, baseName { "GOA_CR" };
    juce::MemoryBlock midiBytes, loopWavBytes;
    juce::AudioBuffer<float> loopCopy;   // message-thread copy for WAV export
    double loopCopySr = 48000.0, notesLoopBeats = 8.0, notesSpb = 4.0, notesBpm = 142.0, loopBeatsSaved = 8.0;
    int wavLoops = 1, loopStamp = 0, wavStamp = -1, wavStampLoops = 0;
    juce::File wavWritten;
    std::atomic<int> freeRunRequest { -1 };

    // audio thread only
    double sr = 48000.0;
    bool freeRun = false, wasRunning = false;
    double freePpq = 0.0, expectedPpq = -1.0e9;
    int active[128] = {};
    struct MEv { int off; bool on; int n; int v; };
    std::vector<MEv> evs;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GoaProcessor)
};
