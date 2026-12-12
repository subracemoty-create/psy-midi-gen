#include "GoaEditor.h"
#include "BinaryData.h"

using namespace juce;

static const Colour bgCol (0xff0d0e12), panelCol (0xff171920), lineCol (0xff252832), cyan (0xff00f0ff), mag (0xffff2a85), inkCol (0xffe6e8f0), muteCol (0xff8a90a0);

//==============================================================================
void DragPad::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const Colour acc = audioIcon ? mag : cyan;
    g.setColour (acc.withAlpha (hover ? 0.20f : 0.10f));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (acc);
    float dashes[] = { 6.0f, 4.0f };
    Path p;
    p.addRoundedRectangle (r, 8.0f);
    PathStrokeType (1.5f).createDashedStroke (p, p, dashes, 2);
    g.fillPath (p);

    auto icon = r.removeFromLeft (r.getHeight()).reduced (10.0f);
    g.drawRoundedRectangle (icon, 3.0f, 1.5f);
    if (audioIcon)
    {
        Path w;
        const float cy = icon.getCentreY(), x0 = icon.getX() + 3.0f, x1 = icon.getRight() - 3.0f;
        w.startNewSubPath (x0, cy);
        for (int i = 1; i <= 12; ++i)
            w.lineTo (x0 + (x1 - x0) * (float) i / 12.0f,
                      cy + icon.getHeight() * 0.35f * std::sin ((float) i * 1.9f) * (i % 3 == 0 ? 0.4f : 1.0f));
        g.strokePath (w, PathStrokeType (1.5f));
    }
    else
    {
        for (int i = 0; i < 4; ++i)
            g.fillRect (icon.getX() + 3.0f + (float) i * icon.getWidth() / 4.5f,
                        icon.getY() + 4.0f + (float) ((i * 5) % 9), icon.getWidth() / 6.0f, 2.5f);
    }
    g.setColour (inkCol);
    g.setFont (FontOptions (14.0f, Font::bold));
    g.drawText (label, r.toNearestInt(), Justification::centredLeft);
}

void DragPad::mouseDrag (const MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 4) return;
    dragging = true;   // one attempt per gesture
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

GoaEditor::GoaEditor (GoaProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      web (WebBrowserComponent::Options{}
               .withNativeIntegrationEnabled()
               .withKeepPageLoadedWhenBrowserIsHidden()
               .withResourceProvider ([this] (const String& url) { return getResource (url); })
               .withEventListener ("ready", [this] (var)
               {
                   web.emitEventIfBrowserIsVisible ("restore", makeObj ({ { "json", proc.getUIJson() } }));
               })
               .withEventListener ("state", [this] (var v) { proc.updateFromUI (v); })
               .withEventListener ("loop", [this] (var v)
               {
                   proc.setLoopFromUI (v);
                   if (pendingWavSave && proc.isLoopFresh()) { pendingWavSave = false; saveWav(); }
                   else status.setText ("Audio ready - drag the WAV or press Save .wav file", dontSendNotification);
               })
               .withEventListener ("transport", [this] (var v) { proc.setFreeRun ((bool) v.getProperty ("play", false)); })
               .withEventListener ("saveFile", [this] (var v) { saveFileFromUI (v); }))
{
    drag.label = "Drag MIDI clip";
    drag.makeFile = [this]
    {
        // Ableton copies MIDI into the clip, so a temp file is fine
        return proc.writeMidiTo (File::getSpecialLocation (File::tempDirectory).getChildFile ("GoaCallResponse"), false);
    };

    wavDrag.label = "Drag WAV (audio)";
    wavDrag.audioIcon = true;
    wavDrag.makeFile = [this]
    {
        // Ableton links to audio files instead of copying them, so the WAV goes to a permanent folder
        if (! proc.isLoopFresh())
        {
            status.setText ("Rendering the audio for your latest change - drag again in a second.", dontSendNotification);
            return File();
        }
        const File f = proc.writeWavTo (musicFolder());
        status.setText (f.existsAsFile() ? "Dragging " + f.getFileName() + "  (also kept in Music/Goa Call & Response)"
                                         : String ("Could not write the WAV."), dontSendNotification);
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
    status.setFont (FontOptions (13.0f));
    status.setText ("Load on a MIDI track. MIDI out: on another track set MIDI From > this track > Goa Call & Response.", dontSendNotification);

    addAndMakeVisible (web);
    addAndMakeVisible (drag);
    addAndMakeVisible (wavDrag);
    addAndMakeVisible (saveBtn);
    addAndMakeVisible (saveWavBtn);
    addAndMakeVisible (status);

    setResizable (true, true);
    setResizeLimits (900, 560, 2600, 1800);
    setSize (1240, 760);

    web.goToURL (WebBrowserComponent::getResourceProviderRoot());
    startTimerHz (30);
}

GoaEditor::~GoaEditor() { stopTimer(); }

File GoaEditor::musicFolder()
{
    return File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Goa Call & Response");
}

void GoaEditor::saveMidi()
{
    const File f = proc.writeMidiTo (musicFolder(), true);
    if (f.existsAsFile())
    {
        status.setText ("Saved " + f.getFileName() + " in Music/Goa Call & Response", dontSendNotification);
        f.revealToUser();
    }
    else
        status.setText ("Nothing to save yet.", dontSendNotification);
}

void GoaEditor::saveWav()
{
    if (! proc.isLoopFresh())
    {
        pendingWavSave = true;
        status.setText ("Rendering the audio...", dontSendNotification);
        return;
    }
    const File f = proc.writeWavTo (musicFolder());
    if (f.existsAsFile())
    {
        status.setText ("Saved " + f.getFileName() + " in Music/Goa Call & Response", dontSendNotification);
        f.revealToUser();
    }
    else
        status.setText ("Could not write the WAV.", dontSendNotification);
}

void GoaEditor::saveFileFromUI (const var& v)
{
    MemoryOutputStream mo;
    const String b64 = v.getProperty ("data", "").toString();
    if (b64.isEmpty() || ! Base64::convertFromBase64 (mo, b64)) return;
    const File dir = musicFolder();
    dir.createDirectory();
    const File want = dir.getChildFile (File::createLegalFileName (v.getProperty ("name", "Goa.bin").toString()));
    const File f = want.exists() ? dir.getNonexistentChildFile (want.getFileNameWithoutExtension(), want.getFileExtension(), true) : want;
    if (f.replaceWithData (mo.getData(), mo.getDataSize()))
    {
        status.setText ("Saved " + f.getFileName() + " in Music/Goa Call & Response", dontSendNotification);
        f.revealToUser();
    }
}

std::optional<WebBrowserComponent::Resource> GoaEditor::getResource (const String& url)
{
    const String path = url.upToFirstOccurrenceOf ("?", false, false);
    if (path == "/" || path.isEmpty() || path == "/index.html")
    {
        std::vector<std::byte> data ((size_t) BinaryData::plugin_ui_htmlSize);
        std::memcpy (data.data(), BinaryData::plugin_ui_html, data.size());
        return WebBrowserComponent::Resource { std::move (data), "text/html; charset=utf-8" };
    }
    return std::nullopt;
}

void GoaEditor::timerCallback()
{
    const int st = proc.uiStep.load();
    const bool pl = proc.uiPlaying.load(), host = proc.uiHostTempo.load();
    const double bpm = proc.uiBpm.load(), srate = proc.uiSampleRate.load();

    if (st != lastStep || pl != lastPlaying || host != lastHost || std::abs (bpm - lastBpm) > 0.01
        || std::abs (srate - lastSr) > 1.0 || ++ticks >= 30)
    {
        ticks = 0;
        lastStep = st; lastPlaying = pl; lastHost = host; lastBpm = bpm; lastSr = srate;
        web.emitEventIfBrowserIsVisible ("pos", makeObj ({ { "step", st }, { "playing", pl }, { "host", host },
                                                            { "bpm", bpm }, { "sr", srate } }));
    }
}

void GoaEditor::paint (Graphics& g)
{
    g.fillAll (bgCol);
    g.setColour (lineCol);
    g.fillRect (0, getHeight() - 56, getWidth(), 1);
}

void GoaEditor::resized()
{
    auto r = getLocalBounds();
    auto footer = r.removeFromBottom (56).reduced (10, 8);
    drag.setBounds (footer.removeFromLeft (180));
    footer.removeFromLeft (8);
    wavDrag.setBounds (footer.removeFromLeft (195));
    footer.removeFromLeft (10);
    saveBtn.setBounds (footer.removeFromLeft (130));
    footer.removeFromLeft (8);
    saveWavBtn.setBounds (footer.removeFromLeft (130));
    footer.removeFromLeft (12);
    status.setBounds (footer);
    web.setBounds (r);
}
