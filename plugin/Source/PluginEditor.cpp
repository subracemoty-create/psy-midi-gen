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

    // little MIDI-clip glyph
    auto icon = r.removeFromLeft (r.getHeight()).reduced (10.0f);
    g.drawRoundedRectangle (icon, 3.0f, 1.5f);
    for (int i = 0; i < 4; ++i)
        g.fillRect (icon.getX() + 3.0f + (float) i * icon.getWidth() / 4.5f,
                    icon.getY() + 4.0f + (float) ((i * 5) % 9),
                    icon.getWidth() / 6.0f, 2.5f);

    g.setColour (inkCol);
    g.setFont (FontOptions (15.0f, Font::bold));
    g.drawText (label, r.toNearestInt(), Justification::centredLeft);
}

void DragPad::mouseDrag (const MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 4) return;
    dragging = true;
    const File f = makeFile ? makeFile() : File();
    if (f.existsAsFile())
        DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [this] { dragging = false; });
    else
        dragging = false;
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
                   proc.updateFromUI (v.getProperty ("json", "").toString(),
                                      v.getProperty ("midi", "").toString(),
                                      v.getProperty ("name", "").toString());
               })
               .withEventListener ("transport", [this] (var v) { proc.setFreeRun ((bool) v.getProperty ("play", false)); })
               .withEventListener ("saveMidi", [this] (var) { saveMidi(); })
               .withEventListener ("saveWav", [this] (var v)
               {
                   saveWav (v.getProperty ("wav", "").toString(), v.getProperty ("name", "Subrace.wav").toString());
               }))
{
    drag.label = "Drag MIDI clip";
    wavDrag.label = "Drag WAV (audio)";
    wavDrag.makeFile = [this]
    {
        if (! lastWav.existsAsFile())
            status.setText ("Press Export WAV first, then drag the audio from here.", dontSendNotification);
        return lastWav;
    };
    drag.makeFile = [this] { return proc.writeMidiTo (File::getSpecialLocation (File::tempDirectory).getChildFile ("Subrace"), false); };
    saveBtn.onClick = [this] { saveMidi(); };
    saveBtn.setColour (TextButton::buttonColourId, panelCol);
    saveBtn.setColour (TextButton::textColourOffId, inkCol);
    status.setColour (Label::textColourId, muteCol);
    status.setFont (FontOptions (14.0f));
    status.setText ("Load on a MIDI track. Route MIDI to other tracks: MIDI From > this track > Subrace.", dontSendNotification);

    addAndMakeVisible (web);
    addAndMakeVisible (drag);
    addAndMakeVisible (wavDrag);
    addAndMakeVisible (saveBtn);
    addAndMakeVisible (status);

    setResizable (true, true);
    setResizeLimits (760, 560, 2600, 1800);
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

void PsyEditor::saveWav (const String& base64, const String& name)
{
    MemoryOutputStream mo;
    if (base64.isEmpty() || ! Base64::convertFromBase64 (mo, base64) || mo.getDataSize() < 44)
    {
        status.setText ("WAV export failed.", dontSendNotification);
        return;
    }
    const File dir = musicFolder();
    dir.createDirectory();
    const String legal = File::createLegalFileName (name);
    const File f = dir.getNonexistentChildFile (legal.upToLastOccurrenceOf (".wav", false, true), ".wav", true);
    if (f.replaceWithData (mo.getData(), mo.getDataSize()))
    {
        lastWav = f;
        status.setText ("WAV saved: " + f.getFileName() + "  -  drag it from \"Drag WAV\"", dontSendNotification);
        wavDrag.repaint();
    }
    else
        status.setText ("Could not write the WAV file.", dontSendNotification);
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
    drag.setBounds (footer.removeFromLeft (220));
    footer.removeFromLeft (8);
    wavDrag.setBounds (footer.removeFromLeft (220));
    footer.removeFromLeft (8);
    saveBtn.setBounds (footer.removeFromLeft (200));
    footer.removeFromLeft (12);
    status.setBounds (footer);
    web.setBounds (r);
}
