#!/usr/bin/env python3
"""Wraps goa/app.html (the plain web app) into the HTML that runs inside the
"Goa Call & Response" plugin window.

Usage: python3 wrap.py [input.html] [output.html]
To update the plugin with a new version of the app: replace app.html and push.

What it adds (only active inside the plugin, where window.__JUCE__ exists):
- live audio is played by the plugin (synced to Ableton), not by the WebView
- every change sends the pattern + MIDI to the plugin; the loop is rendered
  offline (same synths/FX) and sent as audio for playback and Drag WAV
- BPM follows the Ableton tempo; exports are saved to Music/Goa Call & Response
- the output file is pure ASCII (WebKit in plugins mis-decodes UTF-8)
"""
import sys

src = sys.argv[1] if len(sys.argv) > 1 else 'app.html'
dst = sys.argv[2] if len(sys.argv) > 2 else 'plugin-ui.html'
s = open(src, encoding='utf-8').read()


def rep(a, b):
    global s
    n = s.count(a)
    if n != 1:
        sys.exit(f'wrap.py: expected exactly one match ({n} found) for:\n{a[:120]}')
    s = s.replace(a, b)


# 1. bridge globals
rep("{\n'use strict';\n", """{
'use strict';
const JB = (window.__JUCE__ && window.__JUCE__.backend && typeof window.__JUCE__.backend.emitEvent === 'function') ? window.__JUCE__.backend : null;
let hostSr = 48000, jbRev = 0, jbLoopT = 0, jbBusy = false, jbAgain = false, jbBooted = false;
const jbSid = Math.random().toString(36).slice(2, 8);
const b64 = u => { let s = ''; for (let i = 0; i < u.length; i += 32768) s += String.fromCharCode.apply(null, u.subarray(i, i + 32768)); return btoa(s); };
""")

# 2. state comes from the Ableton project, not localStorage; tempo is whatever Ableton runs at
rep("const raw = localStorage.getItem(STORE); if (!raw) return false;",
    "const raw = JB ? (window.__goaRestore || null) : localStorage.getItem(STORE); if (!raw) return false;")
rep("d.bpm = clamp(+d.bpm || 142, 135, 152);",
    "d.bpm = JB ? (+d.bpm || 142) : clamp(+d.bpm || 142, 135, 152);")
rep("function saveState() { clearTimeout(saveT);",
    "function saveState() { if (JB) { if (jbBooted) jbSync(); return; } clearTimeout(saveT);")

# 3. no live WebAudio inside the plugin: transport goes to the plugin
rep("function ensureAudio() {\n  if (!actx) {", "function ensureAudio() {\n  if (JB) return null;\n  if (!actx) {")
rep("function startPlay() {\n  ensureAudio(); if (playing) return;",
    "function startPlay() {\n  if (JB) { JB.emitEvent('transport', { play: true }); return; }\n  ensureAudio(); if (playing) return;")
rep("function stopPlay() {\n  playing = false;",
    "function stopPlay() {\n  if (JB) { JB.emitEvent('transport', { play: false }); return; }\n  playing = false;")
rep("if (playing && sec === 'call') {", "if (playing && actx && sec === 'call') {")

# 4. exports are written by the plugin
rep("async function deliver(filename, bytes, mime) {\n",
    "async function deliver(filename, bytes, mime) {\n  if (JB) { JB.emitEvent('saveFile', { name: filename, data: b64(bytes) }); toast('Saved to Music / Goa Call & Response'); return; }\n")

# 5. render the loop at the host sample rate, and line it up with the beat:
#    the master limiter (DynamicsCompressor) looks ahead ~6 ms and every note is scheduled 0.5 ms late,
#    so the plugin measures that delay once and takes the loop window that much later (seamless loop -> nothing lost)
rep("async function renderLoopWav(loops) {\n  const sr = 44100,", "async function renderLoopWav(loops, srIn) {\n  const sr = srIn || 44100, shift = JB ? await jbLatency(srIn || 44100) : 0,")
rep("  const len = Math.ceil(totalLoops * loopDur * sr);\n  const oc = new OAC(2, len, sr), g = buildGraph(oc, {});",
    "  const len = Math.ceil(totalLoops * loopDur * sr) + shift + 64;\n  const oc = new OAC(2, len, sr), g = buildGraph(oc, {});")
rep("  const s0 = Math.round(pre * loopDur * sr), s1 = Math.round(totalLoops * loopDur * sr);",
    "  const s0 = Math.round(pre * loopDur * sr) + shift, s1 = Math.round(totalLoops * loopDur * sr) + shift;")
rep("$('#wavLoops').addEventListener('change', () => {});", "$('#wavLoops').addEventListener('change', () => { if (JB && jbBooted) jbSync(); });")

# 6. boot waits for the saved state from the plugin
rep("/* ============================== BOOT ============================== */\nif (!loadState()) {",
    "/* ============================== BOOT ============================== */\nfunction boot() {\nif (!loadState()) {")
rep("window.__goa = { state: () => state, getPlan, buildMidi, renderLoopWav, renderRev, startPlay, stopPlay, mutateSteps, genCall, genResp, revBuf, ensureAudio };\n",
    """window.__goa = { state: () => state, getPlan, buildMidi, renderLoopWav, renderRev, startPlay, stopPlay, mutateSteps, genCall, genResp, revBuf, ensureAudio };
}

/* ============================== PLUGIN BRIDGE ============================== */
// Delay of the render chain at this sample rate: the limiter's look-ahead (measured with an impulse) + the 0.5 ms note offset
const jbLatCache = {};
async function jbLatency(sr) {
  if (jbLatCache[sr] !== undefined) return jbLatCache[sr];
  let lat = 0;
  try {
    const n = Math.round(sr * 0.1), oc = new OAC(1, n, sr), c = oc.createDynamicsCompressor();
    c.threshold.value = -9; c.knee.value = 4; c.ratio.value = 14; c.attack.value = 0.002; c.release.value = 0.12;
    const b = oc.createBuffer(1, n, sr); b.getChannelData(0)[0] = 0.05;
    const src = oc.createBufferSource(); src.buffer = b; src.connect(c); c.connect(oc.destination); src.start(0);
    const out = (await renderOC(oc)).getChannelData(0);
    let pk = 0; for (let i = 0; i < out.length; i++) if (Math.abs(out[i]) > Math.abs(out[pk])) pk = i;
    lat = pk;
  } catch (e) { lat = Math.round(sr * 0.006); }
  return (jbLatCache[sr] = lat + Math.round(sr * 0.0005));
}
function midiNoteList() {
  const plan = getPlan(), tps = state.mode === 'triplet' ? 16 : 24, loopTicks = plan.total * tps, out = [];
  for (const sec of ['call', 'resp']) {
    const list = plan.notes[sec], gate = state[sec].gate;
    for (let k = 0; k < list.length; k++) {
      const a = list[k], b = list[k + 1], start = a.g * tps, contig = b && b.pos === a.pos + a.len;
      let dur = a.slide && contig ? a.len * tps + (b.midi !== a.midi ? 3 : 0) : Math.max(1, Math.round(gateDur(a.len, gate, plan.sd) / plan.sd * tps));
      dur = Math.min(dur, loopTicks - start);
      out.push([start / 96, (start + dur) / 96, a.midi, clamp(Math.round((a.acc ? 118 : 86) * (a.v || 1)), 1, 127)]);
    }
  }
  return { notes: out, loopBeats: loopTicks / 96 };
}
function jbSync() {
  jbRev++;
  const rev = jbSid + '-' + jbRev, ml = midiNoteList();
  try {
    JB.emitEvent('state', { json: JSON.stringify(state), midi: b64(buildMidi('full')), notes: JSON.stringify(ml.notes),
      loopBeats: ml.loopBeats, spb: state.mode === 'triplet' ? 6 : 4, bpm: state.bpm, wavLoops: +$('#wavLoops').value || 1, name: baseName(), rev });
  } catch (e) {}
  clearTimeout(jbLoopT); jbLoopT = setTimeout(jbRender, 350);
}
async function jbRender() {
  if (jbBusy) { jbAgain = true; return; }
  jbBusy = true;
  try {
    const rev = jbSid + '-' + jbRev, ml = midiNoteList();
    const wav = await renderLoopWav(1, hostSr);
    JB.emitEvent('loop', { wav: b64(wav), loopBeats: ml.loopBeats, rev });
    setStatus('Plugin audio ready \\u00b7 ' + (hostSr / 1000) + ' kHz');
  } catch (e) { toast('Audio render failed: ' + ((e && e.message) || e)); }
  finally { jbBusy = false; if (jbAgain) { jbAgain = false; jbRender(); } }
}
if (JB) {
  JB.addEventListener('pos', p => {
    if (!p || !jbBooted) return;
    const pl = !!p.playing;
    if (pl !== playing) { playing = pl; const b = $('#play'); b.classList.toggle('on', pl); b.textContent = pl ? '\\u25a0 STOP' : '\\u25b6 PLAY'; }
    curStep = pl ? (p.step | 0) : -1;
    const lockBpm = !!p.host;
    for (const id of ['#bpmDn', '#bpmUp']) $(id).disabled = lockBpm;
    const br = $('input[data-bind="bpm"]'); if (br) { br.disabled = lockBpm; br.title = lockBpm ? 'Follows the Ableton tempo' : ''; }
    let resync = false;
    if (p.sr && Math.abs(p.sr - hostSr) > 1) { hostSr = p.sr; resync = true; }
    if (p.host && p.bpm > 20 && Math.abs(p.bpm - state.bpm) > 0.01) {
      state.bpm = Math.round(p.bpm * 100) / 100; $('#bpmVal').textContent = state.bpm; changed('both'); resync = false;
    }
    if (resync) jbSync();
  });
  let started = false;
  const go = d => {
    if (started) return; started = true;
    window.__goaRestore = d && d.json ? d.json : null;
    boot(); jbBooted = true; jbSync();
    setStatus('Inside Ableton \\u00b7 rendering audio');
  };
  JB.addEventListener('restore', go); JB.emitEvent('ready', {}); setTimeout(() => go(null), 1500);
} else boot();
""")

# 7. pure ASCII output: entities in markup, \\u escapes in the script
head, rest = s.split('<script>\n', 1)
js, tail = rest.rsplit('</script>', 1)
ent = lambda t: ''.join(c if ord(c) < 128 else '&#x%x;' % ord(c) for c in t)
esc = lambda t: ''.join(c if ord(c) < 128 else '\\u%04x' % ord(c) for c in t)
out = ent(head) + '<script>\n' + esc(js) + '</script>' + ent(tail)
assert all(ord(c) < 128 for c in out)
open(dst, 'w', encoding='ascii').write(out)
print(f'wrap.py: wrote {dst} ({len(out)} bytes)')
