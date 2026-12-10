#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

PsyProcessor::PsyProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true))
{
    evs.reserve (512);
    pat.steps.resize (64);
}

bool PsyProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void PsyProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    synth.prepare (sr);
    kick.prepare (sr);
    hat.prepare (sr);
    wasRunning = false;
    activeNote = -1;
    activeSlide = false;
}

void PsyProcessor::renderAudio (AudioBuffer<float>& buffer, int start, int num)
{
    const int chans = buffer.getNumChannels();
    for (int i = start; i < start + num; ++i)
    {
        const float s = synth.next() * kick.duckGain() + kick.next() * 0.8f + hat.next();
        const float v = std::tanh (s) * 0.9f;
        for (int c = 0; c < chans; ++c)
            buffer.setSample (c, i, v);
    }
}

void PsyProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    midi.clear();

    {
        const SpinLock::ScopedTryLockType tl (patLock);
        if (tl.isLocked() && hasPending)
        {
            std::swap (pat, pending);
            hasPending = false;
        }
    }
    synth.setParams (pat.syn);

    const int fr = freeRunRequest.exchange (-1);
    if (fr >= 0)
    {
        freeRun = (fr == 1);
        if (freeRun) { freeStep = 0.0; wasRunning = false; }
    }

    bool hostPlaying = false, hostTempo = false;
    double ppq = 0.0, bpm = pat.bpm;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) { bpm = *b; hostTempo = true; }
            if (pos->getIsPlaying())
                if (auto p = pos->getPpqPosition()) { hostPlaying = true; ppq = *p; }
        }
    }
    if (hostPlaying) freeRun = false;
    bpm = jlimit (20.0, 400.0, bpm);
    uiHostTempo = hostTempo;
    uiBpm = hostTempo ? bpm : pat.bpm;

    const bool running = hostPlaying || freeRun;
    const int N = (int) pat.steps.size();

    evs.clear();
    if (! running || N == 0)
    {
        if (wasRunning && activeNote >= 0)
        {
            midi.addEvent (MidiMessage::noteOff (1, activeNote), 0);
            synth.noteOff();
        }
        activeNote = -1;
        activeSlide = false;
        wasRunning = false;
        uiStep = -1;
        uiPlaying = false;
        renderAudio (buffer, 0, n);
        return;
    }

    const double stepsPerSample = bpm / 60.0 / sr * 4.0;
    const double startStep = hostPlaying ? ppq * 4.0 : freeStep;
    const double endStep = startStep + n * stepsPerSample;

    if (! wasRunning || std::abs (startStep - expectedStep) > 0.5)
    {
        if (activeNote >= 0) evs.push_back ({ 0, evOff, activeNote, 0, false, false });
        activeNote = -1;
        activeSlide = false;
        nextStep = (long long) std::ceil (startStep - 1.0e-7);
    }
    wasRunning = true;

    auto offFor = [&] (double st) { return jlimit (0, n - 1, (int) ((st - startStep) / stepsPerSample)); };

    while ((double) nextStep < endStep)
    {
        const int off = offFor ((double) nextStep);

        if (activeNote >= 0 && ! activeSlide && offAt <= (double) nextStep + 1.0e-9)
        {
            evs.push_back ({ offFor (offAt), evOff, activeNote, 0, false, false });
            activeNote = -1;
        }

        const int idx = (int) (((nextStep % N) + N) % N);
        if (pat.kick && idx % 4 == 0) evs.push_back ({ off, evKick, 0, 0, false, false });
        if (pat.hat  && idx % 4 == 2) evs.push_back ({ off, evHat,  0, 0, false, false });

        const auto& s = pat.steps[(size_t) idx];
        if (s.on)
        {
            if (activeNote >= 0 && activeSlide)
            {
                if (activeNote == s.note)
                    evs.push_back ({ off, evTie, s.note, s.vel, s.acc, true });
                else
                {
                    // new note first, then release the old one -> legato / glide in mono synths
                    evs.push_back ({ off, evOn, s.note, s.vel, s.acc, true });
                    evs.push_back ({ off, evOff, activeNote, 0, false, false });
                }
            }
            else
            {
                if (activeNote >= 0) evs.push_back ({ off, evOff, activeNote, 0, false, false });
                evs.push_back ({ off, evOn, s.note, s.vel, s.acc, false });
            }
            activeNote = s.note;
            const auto& nx = pat.steps[(size_t) ((idx + 1) % N)];
            activeSlide = s.slide && nx.on;
            offAt = (double) nextStep + std::max (0.05, s.gate);
        }
        else if (activeNote >= 0 && activeSlide)
        {
            evs.push_back ({ off, evOff, activeNote, 0, false, false });
            activeNote = -1;
            activeSlide = false;
        }
        ++nextStep;
    }

    if (activeNote >= 0 && ! activeSlide && offAt < endStep)
    {
        evs.push_back ({ offFor (offAt), evOff, activeNote, 0, false, false });
        activeNote = -1;
    }

    expectedStep = endStep;
    if (! hostPlaying) freeStep = endStep;
    uiStep = (int) (((long long) std::floor (startStep) % N + N) % N);
    uiPlaying = true;

    std::stable_sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.off < b.off; });

    int cursor = 0;
    for (const auto& e : evs)
    {
        if (e.off > cursor) { renderAudio (buffer, cursor, e.off - cursor); cursor = e.off; }
        switch (e.type)
        {
            case evOn:
                midi.addEvent (MidiMessage::noteOn (1, e.note, (uint8) jlimit (1, 127, e.vel)), e.off);
                if (pat.synthOn) synth.noteOn (e.note, e.vel, e.acc, e.glide);
                break;
            case evOff:
                midi.addEvent (MidiMessage::noteOff (1, e.note), e.off);
                if (synth.currentNote() == e.note) synth.noteOff();
                break;
            case evTie:  synth.tie(); break;
            case evKick: kick.trigger(); break;
            case evHat:  hat.trigger(); break;
        }
    }
    if (cursor < n) renderAudio (buffer, cursor, n - cursor);
}

//==============================================================================
static double getD (const var& o, const char* key, double def)
{
    const var v = o.getProperty (Identifier (key), var());
    return (v.isDouble() || v.isInt() || v.isInt64()) ? (double) v : def;
}

bool PsyProcessor::parsePattern (const String& json, Pattern& out)
{
    const var v = JSON::parse (json);
    if (! v.isObject()) return false;
    const var S = v.getProperty ("S", var());
    const auto* arr = v.getProperty ("steps", var()).getArray();
    if (arr == nullptr || ! S.isObject()) return false;

    out.steps.clear();
    out.steps.reserve ((size_t) arr->size());
    for (const auto& st : *arr)
    {
        PatStep p;
        p.on = (bool) st.getProperty ("on", false);
        p.note = jlimit (0, 127, (int) getD (st, "n", 60));
        p.vel = jlimit (1, 127, (int) getD (st, "v", 100));
        p.gate = jlimit (0.05, 16.0, getD (st, "g", 0.5));
        p.acc = (bool) st.getProperty ("acc", false);
        p.slide = (bool) st.getProperty ("sl", false);
        out.steps.push_back (p);
    }
    out.bpm = jlimit (20.0, 400.0, getD (S, "bpm", 138.0));
    out.kick = (bool) S.getProperty ("kick", false);
    out.hat = (bool) S.getProperty ("hat", false);
    out.synthOn = (bool) S.getProperty ("synthOn", true);

    const var y = S.getProperty ("syn", var());
    out.syn.square = y.getProperty ("wave", "sawtooth").toString() == "square";
    out.syn.cut = (float) getD (y, "cut", 380.0);
    out.syn.res = (float) getD (y, "res", 6.0);
    out.syn.env = (float) getD (y, "env", 1500.0);
    out.syn.dec = (float) getD (y, "dec", 0.14);
    out.syn.vol = (float) getD (y, "vol", 0.8);
    return true;
}

void PsyProcessor::setPending (Pattern&& p)
{
    const SpinLock::ScopedLockType sl (patLock);
    pending = std::move (p);
    hasPending = true;
}

void PsyProcessor::updateFromUI (const String& json, const String& midiBase64, const String& name)
{
    Pattern p;
    if (parsePattern (json, p))
        setPending (std::move (p));

    MemoryOutputStream mo;
    const bool okMidi = midiBase64.isNotEmpty() && Base64::convertFromBase64 (mo, midiBase64);

    const ScopedLock sl (uiLock);
    uiJson = json;
    if (okMidi) midiBytes = mo.getMemoryBlock();
    if (name.isNotEmpty()) midiName = File::createLegalFileName (name);
}

String PsyProcessor::getUIJson() const
{
    const ScopedLock sl (uiLock);
    return uiJson;
}

File PsyProcessor::writeMidiTo (const File& dir, bool uniqueName) const
{
    const ScopedLock sl (uiLock);
    if (midiBytes.getSize() == 0) return {};
    dir.createDirectory();
    File f = dir.getChildFile (midiName);
    if (uniqueName && f.exists())
        f = dir.getNonexistentChildFile (f.getFileNameWithoutExtension(), ".mid", true);
    return f.replaceWithData (midiBytes.getData(), midiBytes.getSize()) ? f : File();
}

void PsyProcessor::setUiRev (const String& rev)
{
    const ScopedLock sl (uiLock);
    uiRev = rev;
}

bool PsyProcessor::isWavFresh() const
{
    const ScopedLock sl (uiLock);
    return wavBytes.getSize() > 44 && wavRev == uiRev;
}

void PsyProcessor::setWav (MemoryBlock&& data, const String& name, const String& rev)
{
    const ScopedLock sl (uiLock);
    wavBytes = std::move (data);
    wavRev = rev;
    if (name.isNotEmpty()) wavName = File::createLegalFileName (name);
    ++wavVersion;
}

bool PsyProcessor::hasWav() const
{
    const ScopedLock sl (uiLock);
    return wavBytes.getSize() > 44;
}

String PsyProcessor::getWavName() const
{
    const ScopedLock sl (uiLock);
    return wavName;
}

File PsyProcessor::ensureWavFile (const File& dir)
{
    const ScopedLock sl (uiLock);
    if (wavBytes.getSize() <= 44) return {};
    if (wavWrittenVersion == wavVersion && wavWritten.existsAsFile()) return wavWritten;
    if (! dir.createDirectory()) return {};
    File f = dir.getChildFile (wavName);
    if (f.exists())
        f = dir.getNonexistentChildFile (f.getFileNameWithoutExtension(), ".wav", true);
    if (! f.replaceWithData (wavBytes.getData(), wavBytes.getSize())) return {};
    wavWritten = f;
    wavWrittenVersion = wavVersion;
    return f;
}

void PsyProcessor::getStateInformation (MemoryBlock& dest)
{
    MemoryOutputStream mo (dest, false);
    mo.writeString (getUIJson());
}

void PsyProcessor::setStateInformation (const void* data, int size)
{
    MemoryInputStream mi (data, (size_t) size, false);
    const String s = mi.readString();
    Pattern p;
    if (parsePattern (s, p))
        setPending (std::move (p));
    const ScopedLock sl (uiLock);
    uiJson = s;
}

AudioProcessorEditor* PsyProcessor::createEditor() { return new PsyEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PsyProcessor(); }
