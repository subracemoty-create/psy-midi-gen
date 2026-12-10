#include "PluginEditor.h"
#include "BinaryData.h"

using namespace juce;

static const Colour bgCol (0xff0d0f12), panelCol (0xff16191e), lineCol (0xff2c323b), mint (0xff4ff0bd), inkCol (0xffe9edf1), muteCol (0xff929ba8);

//==============================================================================
void DragPad::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (hover ? Colour (0xff163a2f) : Colour (0xff10261f));
    g.fillRoundedRectangle (r, 9.0f);
    g.setColour (mint);
    float dashes[] = { 6.0f, 4.0f };
    Path p;
    p.addRoundedRectangle (r, 9.0f);
    PathStrokeType (1.5f).createDashedStroke (p, p, dashes, 2);
    g.fillPath (p);

    auto icon = r.removeFromLeft (r.getHeight()).reduced (10.0f);
    g.drawRoundedRectangle (icon, 3.0f, 1.5f);
    if (audioIcon)
    {
        // little waveform
        Path w;
        const float cy = icon.getCentreY(), x0 = icon.getX() + 3.0f, x1 = icon.getRight() - 3.0f;
        w.startNewSubPath (x0, cy);
        for (int i = 1; i <= 12; ++i)
        {
            const float x = x0 + (x1 - x0) * (float) i / 12.0f;
            const float a = (icon.getHeight() * 0.35f) * std::sin ((float) i * 1.9f) * (i % 3 == 0 ? 0.4f : 1.0f);
            w.lineTo (x, cy + a);
        }
        g.strokePath (w, PathStrokeType (1.5f));
    }
    else
    {
        // little MIDI-clip glyph
        for (int i = 0; i < 4; ++i)
            g.fillRect (icon.getX() + 3.0f + (float) i * icon.getWidth() / 4.5f,
                        icon.getY() + 4.0f + (float) ((i * 5) % 9),
                        icon.getWidth() / 6.0f, 2.5f);
    }

    g.setColour (inkCol);
    g.setFont (FontOptions (15.0f, Font::bold));
    g.drawText (label, r.toNearestInt(), Justification::centredLeft);
}

void DragPad::mouseDrag (const MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 4) return;
    dragging = true;   // stays true until the mouse is released, so one gesture = one attempt
    const File f = makeFile ? makeFile() : File();
    if (f.existsAsFile())
        DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

//==============================================================================
static var makeObj (std::initializer_list<std::pair<const char*, var>> props)
{
    auto* o = new DynamicObject();
    for (const auto& p : props) o->setProperty (Identifier (p.first), p.second);
    return var (o);
}

PsyEditor::PsyEditor (PsyProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      web (WebBrowserComponent::Options{}
               .withNativeIntegrationEnabled()
               .withKeepPageLoadedWhenBrowserIsHidden()
               .withResourceProvider ([this] (const String& url) { return getResource (url); })
               .withEventListener ("ready", [this] (var)
               {
                   web.emitEventIfBrowserIsVisible ("restore", makeObj ({ { "json", proc.getUIJson() } }));
               })
               .withEventListener ("state", [this] (var v)
               {
                   proc.setUiRev (v.getProperty ("rev", "").toString());
                   proc.updateFromUI (v.getProperty ("json", "").toString(),
                                      v.getProperty ("midi", "").toString(),
                                      v.getProperty ("name", "").toString());
               })
               .withEventListener ("transport", [this] (var v) { proc.setFreeRun ((bool) v.getProperty ("play", false)); })
               .withEventListener ("saveMidi", [this] (var) { saveMidi(); })
               .withEventListener ("wav", [this] (var v) { onWavFromUI (v); }))
{
    drag.label = "Drag MIDI clip";
    drag.makeFile = [this]
    {
        // Ableton copies MIDI into the clip, so a temp file is fine here
        return proc.writeMidiTo (File::getSpecialLocation (File::tempDirectory).getChildFile ("Subrace"), false);
    };

    wavDrag.label = "Drag WAV (audio)";
    wavDrag.audioIcon = true;
    wavDrag.makeFile = [this]
    {
        // Ableton links to audio files instead of copying them, so the WAV goes to a permanent folder
        if (! proc.isWavFresh())
        {
            status.setText ("Rendering the WAV for your latest change - drag again in a second.", dontSendNotification);
            requestWav (false);
            return File();
        }
        const File f = proc.ensureWavFile (musicFolder());
        status.setText (f.existsAsFile() ? "Dragging " + f.getFileName() + "  (also kept in Music/Subrace)"
                                         : String ("Could not write the WAV to Music/Subrace."), dontSendNotification);
        return f;
    };

    saveBtn.onClick = [this] { saveMidi(); };
    saveWavBtn.onClick = [this] { saveWav(); };
    for (auto* b : { &saveBtn, &saveWavBtn })
    {
        b->setColour (TextButton::buttonColourId, panelCol);
        b->setColour (TextButton::textColourOffId, inkCol);
    }
    status.setColour (Label::textColourId, muteCol);
    status.setFont (FontOptions (14.0f));
    status.setText ("Load on a MIDI track. Route MIDI to other tracks: MIDI From > this track > Subrace.", dontSendNotification);

    addAndMakeVisible (web);
    addAndMakeVisible (drag);
    addAndMakeVisible (wavDrag);
    addAndMakeVisible (saveBtn);
    addAndMakeVisible (saveWavBtn);
    addAndMakeVisible (status);

    setResizable (true, true);
    setResizeLimits (860, 560, 2600, 1800);
    setSize (1180, 820);

    web.goToURL (WebBrowserComponent::getResourceProviderRoot());
    startTimerHz (30);
}

PsyEditor::~PsyEditor() { stopTimer(); }

File PsyEditor::musicFolder()
{
    return File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Subrace");
}

void PsyEditor::saveMidi()
{
    const File f = proc.writeMidiTo (musicFolder(), true);
    if (f.existsAsFile())
    {
        status.setText ("Saved " + f.getFileName() + " in Music/Subrace", dontSendNotification);
        f.revealToUser();
    }
    else
        status.setText ("Nothing to save yet - generate a pattern first.", dontSendNotification);
}

void PsyEditor::saveWav()
{
    if (! proc.isWavFresh())
    {
        pendingWavSave = true;
        status.setText ("Rendering the WAV...", dontSendNotification);
        requestWav (true);
        return;
    }
    const File f = proc.ensureWavFile (musicFolder());
    if (f.existsAsFile())
    {
        status.setText ("Saved " + f.getFileName() + " in Music/Subrace", dontSendNotification);
        f.revealToUser();
    }
    else
        status.setText ("Could not write the WAV to Music/Subrace.", dontSendNotification);
}

void PsyEditor::requestWav (bool save)
{
    web.emitEventIfBrowserIsVisible ("requestWav", makeObj ({ { "save", save } }));
}

void PsyEditor::onWavFromUI (const var& v)
{
    MemoryOutputStream mo;
    const String b64 = v.getProperty ("wav", "").toString();
    if (b64.isEmpty() || ! Base64::convertFromBase64 (mo, b64) || mo.getDataSize() <= 44)
    {
        status.setText ("WAV render failed.", dontSendNotification);
        return;
    }
    proc.setWav (mo.getMemoryBlock(), v.getProperty ("name", "Subrace.wav").toString(), v.getProperty ("rev", "").toString());

    if ((bool) v.getProperty ("save", false) || pendingWavSave)
    {
        pendingWavSave = false;
        saveWav();   // re-requests a render (and stays pending) if the pattern changed meanwhile
    }
    else
        status.setText ("WAV ready: " + proc.getWavName() + " - drag it or press Save .wav file", dontSendNotification);
}

std::optional<WebBrowserComponent::Resource> PsyEditor::getResource (const String& url)
{
    const String path = url.upToFirstOccurrenceOf ("?", false, false);
    if (path == "/" || path.isEmpty() || path == "/index.html")
    {
        std::vector<std::byte> data ((size_t) BinaryData::index_htmlSize);
        std::memcpy (data.data(), BinaryData::index_html, data.size());
        return WebBrowserComponent::Resource { std::move (data), "text/html; charset=utf-8" };
    }
    return std::nullopt;
}

void PsyEditor::timerCallback()
{
    const int st = proc.uiStep.load();
    const bool pl = proc.uiPlaying.load(), host = proc.uiHostTempo.load();
    const double bpm = proc.uiBpm.load();

    if (st != lastStep || pl != lastPlaying || host != lastHost || std::abs (bpm - lastBpm) > 0.01 || ++ticks >= 30)
    {
        ticks = 0;
        lastStep = st; lastPlaying = pl; lastHost = host; lastBpm = bpm;
        web.emitEventIfBrowserIsVisible ("pos", makeObj ({ { "step", st }, { "playing", pl }, { "host", host }, { "bpm", bpm } }));
    }
}

void PsyEditor::paint (Graphics& g)
{
    g.fillAll (bgCol);
    g.setColour (lineCol);
    g.fillRect (0, getHeight() - 56, getWidth(), 1);
}

void PsyEditor::resized()
{
    auto r = getLocalBounds();
    auto footer = r.removeFromBottom (56).reduced (10, 8);
    drag.setBounds (footer.removeFromLeft (190));
    footer.removeFromLeft (8);
    wavDrag.setBounds (footer.removeFromLeft (200));
    footer.removeFromLeft (10);
    saveBtn.setBounds (footer.removeFromLeft (140));
    footer.removeFromLeft (8);
    saveWavBtn.setBounds (footer.removeFromLeft (140));
    footer.removeFromLeft (12);
    status.setBounds (footer);
    web.setBounds (r);
}
