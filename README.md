# Psy MIDI Gen

Trance & psytrance MIDI generator with WAV export (the loop rendered through the synth and filter, with filter motion or your recorded knob moves): rolling psy basslines, acid 303 leads, Goa / uplifting arps and hooks, with step locks, 25% mutate and standard MIDI export.

- **Phone / browser (installable app):** https://subracemoty-create.github.io/psy-midi-gen/ - on Android open it in Chrome and choose "Install app".
- **Mac - plugin "Subrace" (Ableton VST3 + AU, and a standalone app):** paste in Terminal
  `curl -fsSL https://subracemoty-create.github.io/psy-midi-gen/install.sh | bash`
  then Ableton > Settings > Plug-Ins > Rescan.

## Using the plugin in Ableton
- Load **Subrace** (Instruments > Plug-Ins) on a MIDI track. It plays in sync with Ableton's transport using its preview synth.
- **To drive another synth:** on a second MIDI track set *MIDI From* = the Subrace track, then choose *Subrace* in the lower menu, and set Monitor to *In*. Turn off "Plugin preview synth" if you only want the MIDI.
- **To get a clip:** drag the "Drag MIDI clip" pad into a clip slot or the arrangement.
- **To get audio:** pick a filter motion under WAV export (LFO, wobble, open & close, build-up, or your own recorded knob moves), press Export WAV, then drag "Drag WAV (audio)" into an audio track. Files are also saved in Music/Subrace.
- When Ableton is stopped, the Play button previews the loop at the session tempo.

## Full project write-up
See [docs/PROJECT_BLUEPRINT.md](docs/PROJECT_BLUEPRINT.md) - everything we built and how, as a skeleton for future projects (Hebrew).

## Layout
- `index.html` - the whole app (also embedded inside the plugin)
- `manifest.webmanifest`, `sw.js`, `icons/` - phone/PWA install
- `plugin/` - JUCE 8 plugin (C++): host-synced sequencer, mono preview synth, MIDI out, drag-to-DAW
- `.github/workflows/build-mac.yml` - builds the universal Mac binaries and publishes the `mac-latest` release

## Goa Call & Response plugin (Moty)
Same method, second app: `goa/app.html` is the web app; `goa/wrap.py` adds the plugin bridge at build time; `goa/plugin/` is the JUCE plugin.
It plays the app's own rendered loop (same 303 / FM lead, reverb, delay and reverse) in sync with Ableton, sends the MIDI out, and has Drag MIDI / Drag WAV / Save .mid / Save .wav.
- Install on the Mac: `curl -fsSL https://subracemoty-create.github.io/psy-midi-gen/install-goa.sh | bash`
- To update the app: replace `goa/app.html` and push - the Mac build and the `goa-mac-latest` release update automatically.
