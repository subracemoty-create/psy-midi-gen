#include "GoaProcessor.h"
#include "GoaEditor.h"

using namespace juce;

GoaProcessor::GoaProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true))
{
    evs.reserve (1024);
    curNotes = std::make_unique<NoteSet>();
}

bool GoaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void GoaProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    uiSampleRate = sampleRate;
    wasRunning = false;
    for (auto& a : active) a = 0;
}

void GoaProcessor::allNotesOff (MidiBuffer& midi, int pos)
{
    for (int n = 0; n < 128; ++n)
    {
        if (active[n] > 0) midi.addEvent (MidiMessage::noteOff (1, n), pos);
        active[n] = 0;
    }
}

void GoaProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    midi.clear();

    {
        const SpinLock::ScopedTryLockType tl (lock);
        if (tl.isLocked())
        {
            if (hasPendingNotes) { std::swap (curNotes, pendingNotes); hasPendingNotes = false; }
            if (hasPendingLoop)  { std::swap (curLoop, pendingLoop);   hasPendingLoop = false; }
        }
    }

    const int fr = freeRunRequest.exchange (-1);
    if (fr >= 0)
    {
        freeRun = (fr == 1);
        if (freeRun) { freePpq = 0.0; wasRunning = false; }
    }

    bool hostPlaying = false, hostTempo = false;
    double ppq = 0.0, bpm = curNotes ? curNotes->bpm : 142.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) { bpm = *b; hostTempo = true; }
            if (pos->getIsPlaying())
                if (auto p = pos->getPpqPosition()) { hostPlaying = true; ppq = *p; }
        }
    if (hostPlaying) freeRun = false;
    bpm = jlimit (20.0, 400.0, bpm);
    uiHostTempo = hostTempo;
    uiBpm = bpm;

    const bool running = hostPlaying || freeRun;
    if (! running || curNotes == nullptr)
    {
        if (wasRunning) allNotesOff (midi, 0);
        wasRunning = false;
        uiPlaying = false;
        uiStep = -1;
        return;
    }

    const double bps = bpm / 60.0 / sr;                 // beats per sample
    const double p0 = hostPlaying ? ppq : freePpq;
    const double p1 = p0 + n * bps;
    if (! wasRunning || std::abs (p0 - expectedPpq) > 1.0e-3 + 4.0 * bps)
        allNotesOff (midi, 0);                          // start, loop brace or relocation
    wasRunning = true;

    // ---- MIDI out: loop the note list against the host position
    const NoteSet& NS = *curNotes;
    const double LB = NS.loopBeats;
    auto offFor = [&] (double beat) { return jlimit (0, n - 1, (int) ((beat - p0) / bps)); };
    evs.clear();
    if (LB > 0.0 && ! NS.notes.empty())
    {
        const auto k0 = (long long) std::floor (p0 / LB) - 1, k1 = (long long) std::floor (p1 / LB);
        for (long long k = k0; k <= k1; ++k)
        {
            const double base = (double) k * LB;
            for (const auto& e : NS.notes)
            {
                const double s = base + e.s, f = base + e.e;
                if (s >= p0 && s < p1) evs.push_back ({ offFor (s), true, e.n, e.v });
                if (f >= p0 && f < p1) evs.push_back ({ offFor (f), false, e.n, 0 });
            }
        }
        std::stable_sort (evs.begin(), evs.end(), [] (const MEv& a, const MEv& b)
                          { return a.off != b.off ? a.off < b.off : (! a.on && b.on); });
        for (const auto& m : evs)
        {
            if (m.on)
            {
                midi.addEvent (MidiMessage::noteOn (1, m.n, (uint8) jlimit (1, 127, m.v)), m.off);
                ++active[m.n];
            }
            else if (active[m.n] > 0)
            {
                midi.addEvent (MidiMessage::noteOff (1, m.n), m.off);
                --active[m.n];
            }
        }
    }

    // ---- audio: play the rendered loop, indexed by musical position (stays in sync with the host)
    if (curLoop != nullptr && curLoop->audio.getNumSamples() > 1 && curLoop->loopBeats > 0.0)
    {
        const auto& A = *curLoop;
        const int len = A.audio.getNumSamples(), chans = A.audio.getNumChannels();
        for (int c = 0; c < buffer.getNumChannels(); ++c)
        {
            const float* src = A.audio.getReadPointer (jmin (c, chans - 1));
            float* dst = buffer.getWritePointer (c);
            for (int i = 0; i < n; ++i)
            {
                double ph = std::fmod (p0 + i * bps, A.loopBeats);
                if (ph < 0.0) ph += A.loopBeats;
                const double x = ph / A.loopBeats * len;
                int i0 = (int) x;
                if (i0 >= len) i0 = 0;
                const float frac = (float) (x - i0);
                const int i1 = (i0 + 1) % len;
                dst[i] = src[i0] + (src[i1] - src[i0]) * frac;
            }
        }
    }

    expectedPpq = p1;
    if (! hostPlaying) freePpq = p1;
    if (LB > 0.0)
    {
        double ph = std::fmod (p0, LB);
        if (ph < 0.0) ph += LB;
        uiStep = (int) std::floor (ph * NS.stepsPerBeat + 1.0e-6);
    }
    uiPlaying = true;
}

//==============================================================================
bool GoaProcessor::parseNotes (const String& json, NoteSet& out)
{
    const var v = JSON::parse (json);
    const auto* arr = v.getArray();
    if (arr == nullptr) return false;
    out.notes.clear();
    out.notes.reserve ((size_t) arr->size());
    for (const auto& item : *arr)
    {
        const auto* a = item.getArray();
        if (a == nullptr || a->size() < 4) continue;
        NoteEv e;
        e.s = (double) (*a)[0];
        e.e = (double) (*a)[1];
        e.n = jlimit (0, 127, (int) (*a)[2]);
        e.v = jlimit (1, 127, (int) (*a)[3]);
        if (e.e <= e.s) e.e = e.s + 0.01;
        out.notes.push_back (e);
    }
    return true;
}

void GoaProcessor::updateFromUI (const var& v)
{
    auto ns = std::make_unique<NoteSet>();
    const String notes = v.getProperty ("notes", "[]").toString();
    if (parseNotes (notes, *ns))
    {
        ns->loopBeats = jmax (0.25, (double) v.getProperty ("loopBeats", 8.0));
        ns->stepsPerBeat = jmax (1.0, (double) v.getProperty ("spb", 4.0));
        ns->bpm = jlimit (20.0, 400.0, (double) v.getProperty ("bpm", 142.0));
        const NoteSet copy = *ns;
        {
            const SpinLock::ScopedLockType sl (lock);
            pendingNotes = std::move (ns);
            hasPendingNotes = true;
        }
        const ScopedLock ul (uiLock);
        notesJson = notes;
        notesLoopBeats = copy.loopBeats;
        notesSpb = copy.stepsPerBeat;
        notesBpm = copy.bpm;
    }

    MemoryOutputStream mo;
    const String midiB64 = v.getProperty ("midi", "").toString();
    const bool okMidi = midiB64.isNotEmpty() && Base64::convertFromBase64 (mo, midiB64);

    const ScopedLock ul (uiLock);
    uiJson = v.getProperty ("json", "").toString();
    uiRev = v.getProperty ("rev", "").toString();
    if (okMidi) midiBytes = mo.getMemoryBlock();
    const String nm = v.getProperty ("name", "").toString();
    if (nm.isNotEmpty()) baseName = File::createLegalFileName (nm);
    wavLoops = jlimit (1, 16, (int) v.getProperty ("wavLoops", 1));
}

bool GoaProcessor::decodeLoop (const void* data, size_t size, double loopBeats)
{
    WavAudioFormat fmt;
    std::unique_ptr<AudioFormatReader> reader (fmt.createReaderFor (new MemoryInputStream (data, size, false), true));
    if (reader == nullptr || reader->lengthInSamples < 2) return false;

    auto loop = std::make_unique<AudioLoop>();
    const int len = (int) reader->lengthInSamples;
    loop->audio.setSize ((int) jmax (1u, reader->numChannels), len);
    reader->read (&loop->audio, 0, len, 0, true, true);
    loop->loopBeats = jmax (0.25, loopBeats);

    const ScopedLock ul (uiLock);
    loopCopy.makeCopyOf (loop->audio);
    loopCopySr = reader->sampleRate;
    loopBeatsSaved = loop->loopBeats;
    ++loopStamp;
    {
        const SpinLock::ScopedLockType sl (lock);
        pendingLoop = std::move (loop);
        hasPendingLoop = true;
    }
    return true;
}

void GoaProcessor::setLoopFromUI (const var& v)
{
    MemoryOutputStream mo;
    const String b64 = v.getProperty ("wav", "").toString();
    if (b64.isEmpty() || ! Base64::convertFromBase64 (mo, b64)) return;
    if (decodeLoop (mo.getData(), mo.getDataSize(), (double) v.getProperty ("loopBeats", 8.0)))
    {
        const ScopedLock ul (uiLock);
        loopWavBytes = mo.getMemoryBlock();
        loopRev = v.getProperty ("rev", "").toString();
    }
}

bool GoaProcessor::isLoopFresh() const
{
    const ScopedLock ul (uiLock);
    return loopCopy.getNumSamples() > 1 && loopRev == uiRev;
}

String GoaProcessor::getUIJson() const
{
    const ScopedLock ul (uiLock);
    return uiJson;
}

File GoaProcessor::writeMidiTo (const File& dir, bool uniqueName) const
{
    const ScopedLock ul (uiLock);
    if (midiBytes.getSize() == 0 || ! dir.createDirectory()) return {};
    File f = dir.getChildFile (baseName + "_Full.mid");
    if (uniqueName && f.exists())
        f = dir.getNonexistentChildFile (f.getFileNameWithoutExtension(), ".mid", true);
    return f.replaceWithData (midiBytes.getData(), midiBytes.getSize()) ? f : File();
}

File GoaProcessor::writeWavTo (const File& dir)
{
    const ScopedLock ul (uiLock);
    const int len = loopCopy.getNumSamples(), chans = loopCopy.getNumChannels();
    if (len < 2) return {};
    if (wavStamp == loopStamp && wavStampLoops == wavLoops && wavWritten.existsAsFile()) return wavWritten;
    if (! dir.createDirectory()) return {};

    File f = dir.getChildFile (baseName + "_" + String (wavLoops) + "loop.wav");
    if (f.exists())
        f = dir.getNonexistentChildFile (f.getFileNameWithoutExtension(), ".wav", true);

    AudioBuffer<float> tiled (chans, len * wavLoops);
    for (int k = 0; k < wavLoops; ++k)
        for (int c = 0; c < chans; ++c)
            tiled.copyFrom (c, k * len, loopCopy, c, 0, len);

    WavAudioFormat fmt;
    auto* stream = new FileOutputStream (f);
    if (! stream->openedOk()) { delete stream; return {}; }
    std::unique_ptr<AudioFormatWriter> writer (fmt.createWriterFor (stream, loopCopySr, (unsigned int) chans, 16, {}, 0));
    if (writer == nullptr) { delete stream; return {}; }
    writer->writeFromAudioSampleBuffer (tiled, 0, tiled.getNumSamples());
    writer.reset();

    wavWritten = f;
    wavStamp = loopStamp;
    wavStampLoops = wavLoops;
    return f;
}

//==============================================================================
void GoaProcessor::getStateInformation (MemoryBlock& dest)
{
    const ScopedLock ul (uiLock);
    MemoryOutputStream mo (dest, false);
    mo.writeString ("GOA1");
    mo.writeString (uiJson);
    mo.writeString (notesJson);
    mo.writeDouble (notesLoopBeats);
    mo.writeDouble (notesSpb);
    mo.writeDouble (notesBpm);
    mo.writeDouble (loopBeatsSaved);
    mo.writeInt ((int) loopWavBytes.getSize());
    mo.write (loopWavBytes.getData(), loopWavBytes.getSize());
}

void GoaProcessor::setStateInformation (const void* data, int size)
{
    MemoryInputStream mi (data, (size_t) size, false);
    if (mi.readString() != "GOA1") return;
    const String json = mi.readString(), notes = mi.readString();
    const double lb = mi.readDouble(), spb = mi.readDouble(), bpm = mi.readDouble(), loopBeats = mi.readDouble();
    const int wavSize = mi.readInt();

    auto ns = std::make_unique<NoteSet>();
    if (parseNotes (notes, *ns))
    {
        ns->loopBeats = jmax (0.25, lb);
        ns->stepsPerBeat = jmax (1.0, spb);
        ns->bpm = jlimit (20.0, 400.0, bpm);
        const SpinLock::ScopedLockType sl (lock);
        pendingNotes = std::move (ns);
        hasPendingNotes = true;
    }
    if (wavSize > 44 && wavSize <= (int) mi.getNumBytesRemaining())
    {
        MemoryBlock wav ((size_t) wavSize);
        mi.read (wav.getData(), wavSize);
        if (decodeLoop (wav.getData(), wav.getSize(), loopBeats))
        {
            const ScopedLock ul (uiLock);
            loopWavBytes = wav;
        }
    }
    const ScopedLock ul (uiLock);
    uiJson = json;
    notesJson = notes;
    notesLoopBeats = lb; notesSpb = spb; notesBpm = bpm;
    uiRev = loopRev = {};   // restored audio matches the restored pattern
}

AudioProcessorEditor* GoaProcessor::createEditor() { return new GoaEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GoaProcessor(); }
