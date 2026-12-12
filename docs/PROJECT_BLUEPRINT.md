# SUBRACE / PSY MIDI GEN — סיכום פרויקט מלא + שלד לפרויקטים עתידיים

אפליקציית ווב אחת → טלפון (PWA) + פלאגין VST3/AU ל-Ableton + אפליקציית מק.

---

## 0. הרעיון המרכזי (השלד)

- מקור אמת אחד: קובץ `index.html` יחיד (HTML+CSS+JS) שמכיל את כל הממשק והלוגיקה.
- אותו קובץ בדיוק משמש ל-3 יעדים:
  1. ווב/טלפון: GitHub Pages + PWA (manifest + service worker) → "התקן אפליקציה" ב-Chrome.
  2. פלאגין VST3 + AU ל-Ableton (JUCE 8, C++): ה-HTML מוטמע בפלאגין (BinaryData) ומוצג ב-WebView.
  3. אפליקציית מק עצמאית (JUCE Standalone) – נבנית יחד עם הפלאגין.
- ה-JS מזהה אם הוא רץ בתוך הפלאגין (`window.__JUCE__.backend`) ומחליף התנהגות:
  בדפדפן – WebAudio מנגן; בפלאגין – ה-C++ מנגן ומסתנכרן ל-Ableton, וה-JS רק שולח את התבנית.
- הבנייה למק נעשית בענן (GitHub Actions, מכונת macOS) – אין צורך ב-Xcode על המחשב.
- התקנה במק בשורת Terminal אחת (`curl | bash`).

## 1. כתובות ושמות

- ריפו: https://github.com/subracemoty-create/psy-midi-gen (Public)
- אתר/PWA: https://subracemoty-create.github.io/psy-midi-gen/
- התקנה/עדכון במק (Terminal):
  ```
  curl -fsSL https://subracemoty-create.github.io/psy-midi-gen/install.sh | bash
  ```
  ואז Ableton → Settings → Plug-Ins → Rescan (אם Ableton פתוח – לסגור ולפתוח).
- שם הפלאגין: **Subrace** | יצרן: Moty | Plugin code: `PsyG` | Manufacturer code: `Moty`
- BUNDLE_ID: `com.moty.subrace` | CMake target: `PsyMidiGen`
- Release קבוע: tag `mac-latest`, קובץ `Subrace-mac.zip` (נמחק ונוצר מחדש בכל build)
- התקנה בטלפון (Android): לפתוח את הקישור ב-Chrome → ⋮ → "התקן אפליקציה".
  אחרי עדכון: לסגור ולפתוח את האפליקציה (ה-service worker מגיש קודם גרסה שמורה).
- עמוד Claude (artifact) של הגרסה הווב: claude.ai/artifact/QAJcvNdJAqxm5d8ztr2DJ9

## 2. מבנה הריפו

```
index.html                 ← כל האפליקציה (גם מוטמעת בפלאגין)
manifest.webmanifest       ← PWA (name, icons, display: standalone, theme #0d0f12)
sw.js                      ← service worker (cache-first + עדכון ברקע; לשנות CACHE='psygen-vN' בכל שינוי)
icons/                     ← icon-192.png, icon-512.png, maskable-512.png, apple-touch-icon.png
install.sh                 ← מתקין במק (VST3 + AU + App)
README.md
docs/PROJECT_BLUEPRINT.md  ← המסמך הזה
plugin/CMakeLists.txt      ← JUCE 8.0.4 דרך FetchContent (או -DJUCE_DIR=... מקומי)
plugin/Source/Synth.h                  ← סינתי מונו + קיק + האט (DSP)
plugin/Source/PluginProcessor.h/.cpp   ← סקוונסר מסונכרן, MIDI out, שמירת state, אחסון MIDI/WAV
plugin/Source/PluginEditor.h/.cpp      ← WebView + פס תחתון (גרירות/שמירות/סטטוס)
.github/workflows/build-mac.yml  ← בונה Universal (arm64+x86_64), auval, מפרסם Release
.github/workflows/pages.yml      ← פורס את האתר ל-GitHub Pages מכל push
```

## 3. האפליקציה (index.html) – פיצ'רים

### פאנל עליון
- Root Note (12 כפתורים), Scale: Phrygian Dominant, Natural Minor, Harmonic Minor, Dorian, Hirajoshi
- Generator Mode: Psytrance Rolling Bass | Acid 303 Lead | Uplifting/Goa Melody & Arp
- Pattern style לכל מצב:
  - Bass: Rolling K-B-B-B, Gallop K-_-B-B, Driving K-B-_-B, Mixed groove
  - Acid: Hypnotic, Squelch & slide, Octave jumper
  - Melody: Goa arp (16ths, pedal), Uplifting arp, Lead hook (call & response)
- BPM 130–150 (ברירת מחדל 138), אורך 2/4/8 תיבות, Octave −1/0/+1
- Variation (0–100%), מתג Flat-2 tension (b2 כרומטי גם כשלא בסולם), Kick 4/4, Off-beat hat
- כפתורים: Generate new (G), Mutate 25% (M), Play/Stop (Space), Download MIDI, Lock all, Clear locks
- תצוגת LCD: סולם, תווי הסולם, תו המתח→פתרון, BPM, תיבות, מספר תווים/נעולים, מיקום ניגון

### לוגיקה מוזיקלית (לא רנדומלית)
- עוגנים: שורש/קווינטה בתחילת תיבות; b2 (או b6→5 אם אין b2) כתו מתח שנפתר לשורש.
- Bass: תבניות גרוב לכל רבע; "turns" בסוף כל 2 תיבות (A-B-A-C = Call & Response); Staccato; Accent על התו שלפני הקיק.
- Acid: מוטיב תיבה אחת, תגובה בכל תיבה 2, Fill בתיבה אחרונה; Accents, Slides (gate=1 → legato), קפיצות אוקטבה.
- Melody: מהלך אקורדים לפי הסולם; ארפ מוטיב 8 צעדים (pedal/walk/updown/broken); hook עם תבניות ריתמיות טראנס (3+3+3+3+2+2), שאלה/תשובה, סוף לופ על תו מתח → פתרון בתחילת הלופ.
- Velocity/Gate משתנים לפי תפקיד התו.
- Step Lock: לחיצה על צעד (שורת Lock או ה-Piano Roll) נועלת; Generate/Mutate לא נוגעים בנעולים.
- Shift+לחיצה על ה-Piano Roll = ציור/מחיקת תו. שמות תווים לפי Ableton (C3=60).
- Mutate: משנה 25% מהתווים הלא-נעולים; עוגני תיבה משנים רק velocity.

### סאונד בדפדפן (WebAudio)
- סינתי מונו: Saw/Square → Lowpass (Q ב-dB) עם Envelope → WaveShaper (tanh) → Volume
- גלישה אמיתית ב-Slides, Accent מגביר פילטר/עוצמה, קיק עם sidechain duck על הסינתי, האט מרעש.
- Preview synth: Wave, Cutoff (לוגריתמי), Resonance, Env mod, Decay, Volume. Presets לכל מצב.
- Scheduler עם lookahead של 120ms (setInterval 25ms) + playhead ב-requestAnimationFrame.

### ייצוא MIDI (.mid)
- SMF Format 0, PPQ 96, tempo meta + time signature 4/4, track name.
- Slide לתו שונה = חפיפה קטנה (legato); Slide לאותו תו = תו אחד ארוך (tie); אין note-on לפני note-off של אותו pitch.

### ייצוא WAV (ההבדל בין MIDI ל-WAV = הצליל + תנועת הפילטר)
- רינדור Offline (OfflineAudioContext) של הלופ דרך אותו סינתי ופילטר.
- Filter motion: Static | Filter LFO 1 bar | Wobble 1/4 bar | Open & close | Build-up riser (גם רזוננס עולה) |
  My recorded knob moves (מקליטים תנועות Cutoff/Res/Env/Decay בזמן ניגון מתיבה 1).
- התנועה מזיזה גם Cutoff וגם Env amount (אחרת ה-Envelope "מסתיר" את התנועה).
- Loops: 1×/2×/4×, אופציה לכלול Kick & Hat.
- 24-bit, 48kHz, סטריאו, אורך מדויק בתיבות, pre-roll של לופ אחד (לופ חלק בלי קפיצה), נרמול ל-−1dBFS,
  בלי Compressor ברינדור (כדי לא להזיז תזמון).
- שם קובץ: `PsyGen_<mode>_<root>_<scale>_<bpm>bpm_<bars>bars_<motion>.wav`

## 4. כללי ברזל שלמדנו (חובה בפרויקט הבא)

- `index.html` חייב להיות **ASCII בלבד**: תווים מיוחדים כ-HTML entities (`&#x...;`) ב-HTML, וכ-`\uXXXX` בתוך ה-JS.
  (WebKit בתוך הפלאגין הציג "Â·" במקום "·" גם עם charset.)
- להוסיף ל-CSS: `[hidden]{display:none!important}` (אחרת `display:flex` דורס את `hidden`).
- כל ה-JS בתוך בלוק `{ }` אחד בסוף ה-body; לבדוק תחביר עם `node --check` לפני כל העלאה.
- בעמוד Claude (artifact): הורדות רק דרך capability `downloads` (להכריז `declare_capabilities` אחרי פרסום).
  רשימת הסיומות המותרת לא כוללת `.mid`/`.wav` → לעטוף ב-ZIP (store, עם CRC32). מחוץ ל-Claude – הורדה ישירה.
- Service worker נרשם רק ב-https, לא בתוך Claude ולא בתוך הפלאגין.

## 5. גשר JS ↔ C++ (JUCE 8 WebBrowserComponent)

זיהוי: `const JB = window.__JUCE__?.backend` (מוזרק לפני סקריפט הדף).

**JS → C++** (`JB.emitEvent(name, obj)`):
- `ready` → C++ עונה `restore {json}`
- `state {json, midi(base64), name, rev}` (בכל שינוי; rev = sessionId-מונה)
- `transport {play}` → ניגון חופשי כש-Ableton עצור
- `saveMidi {midi, name}`
- `wav {wav(base64), name, save, rev}` → נשמר בפלאגין; `save=true` → כתיבה ל-Music/Subrace

**C++ → JS** (`web.emitEventIfBrowserIsVisible`):
- `restore {json}` → שחזור מצב מפרויקט Ableton
- `pos {step, playing, host, bpm}` → playhead + BPM של Ableton (30Hz, רק בשינוי)
- `requestWav {save}` → JS מרנדר WAV מיד ושולח

הערות:
- בפלאגין ה-JS לא מנגן בזמן אמת (ה-C++ מנגן), אבל כן מרנדר WAV offline ושולח base64.
- בפלאגין ה-JS מרנדר WAV אוטומטית ברקע ~700ms אחרי כל שינוי → Drag WAV תמיד מוכן.
- בדיקת rev: גרירה/שמירה רק כשה-WAV תואם לגרסה האחרונה, אחרת מחכים לרינדור חדש.

## 6. הפלאגין (C++ / JUCE)

### CMake (juce_add_plugin)
- `IS_SYNTH TRUE`, `NEEDS_MIDI_INPUT TRUE`, `NEEDS_MIDI_OUTPUT TRUE`, `IS_MIDI_EFFECT FALSE`,
  `NEEDS_WEB_BROWSER TRUE`, `EDITOR_WANTS_KEYBOARD_FOCUS TRUE`, `FORMATS AU VST3 Standalone` (במק),
  `VST3_CATEGORIES Instrument Synth Generator`, `AU_MAIN_TYPE kAudioUnitType_MusicDevice`
- `juce_add_binary_data(PsyAssets SOURCES ../index.html)`
- defines: `JUCE_WEB_BROWSER=1 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0`
- יעד בדיקות אופציונלי: `-DPSY_BUILD_TESTS=ON -DPSY_TEST_SOURCE=<test.cpp>` → PsyTest (console)

### Processor
- סנכרון: step = ppqPosition × 4 (16ths); index = step mod (bars×16). כש-Ableton עצור ו-Play נלחץ → free-run בטמפו של Ableton.
- זיהוי קפיצה/לופ (expectedStep) → note-off וניקוי.
- אירועים מדויקים לדגימה בתוך הבלוק; Slide = note-on חדש לפני note-off ישן (legato), אותו תו = tie.
- MIDI out בערוץ 1 + סינתי פנימי (מתג "Plugin preview synth").
- התבנית עוברת ל-audio thread ב-SpinLock + `std::swap` (בלי הקצאות ב-audio thread).
- getState/setState = ה-JSON של ה-UI (התבנית מתנגנת גם בלי לפתוח את החלון).
- MIDI ו-WAV שמורים ב-Processor (שורדים סגירה/פתיחה של החלון).

### Synth.h
polyBLEP saw/square, TPT state-variable lowpass (Q = 10^(dB/20)), envelopes חד-קוטביים, glide, tanh,
קיק (170→46Hz) עם duck, האט (xorshift + highpass).

### Editor (פס תחתון)
- **Drag MIDI clip** → קובץ זמני (Ableton מעתיק MIDI לתוך הקליפ).
- **Drag WAV (audio)** → נכתב ל-`~/Music/Subrace` (Ableton מקשר לקבצי אודיו ולא מעתיק – קובץ זמני היה נעלם).
- **Save .mid file / Save .wav file** → `~/Music/Subrace` + פתיחת Finder. אותו רינדור לא נשמר פעמיים.
- DragPad: `performExternalDragDropOfFiles` בתוך mouseDrag, ניסיון אחד לכל תנועה.
- Resource provider מחזיר את index.html עם `text/html; charset=utf-8`.

### שימוש ב-Ableton
- לטעון Subrace על ערוץ MIDI (Instruments → Plug-Ins). מנגן מסונכרן ל-Transport.
- לשלוט בסינתי אחר: בערוץ שני MIDI From = ערוץ Subrace → Subrace, Monitor = In (עדיף VST3 לניתוב MIDI).
- גרירת קליפים מהפס התחתון ל-Clip Slot / Arrangement.

## 7. בנייה בענן + פרסום (GitHub Actions)

### build-mac.yml (רץ על push ל-plugin/**, index.html, ה-workflow)
- `runs-on: macos-latest` ← **macos-14 הוצא משימוש ונכשל מיד!**
- `cmake -S plugin -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0`
- `cmake --build build --config Release --target PsyMidiGen_All`
- העתקה ל-dist: Subrace.vst3, Subrace.component, Subrace.app → `codesign --force --deep --sign -` (ad-hoc) → zip
- `auval -v aumu PsyG Moty` (נבדק: AU VALIDATION SUCCEEDED)
- `gh release delete mac-latest --cleanup-tag` ; `gh release create mac-latest ... --target <sha>` (permissions: contents: write)
- build של ~3–6 דקות.

### pages.yml
- checkout → מעתיק index.html, manifest, sw.js, install.sh, icons ל-site → `upload-pages-artifact@v4` → `deploy-pages@v4`
- permissions: `pages: write`, `id-token: write`
- **חובה בהגדרות הריפו:** Settings → Pages → Source = "GitHub Actions"
  (pushes של אפליקציית Claude לא מפעילים פריסה של "Deploy from a branch").

מלכודת YAML: נקודתיים בתוך שם צעד → לשים במרכאות.

## 8. התקנה במק (install.sh)

- מוריד את `Subrace-mac.zip` מ-Release `mac-latest` (curl – קבצים שירדו ב-curl לא מסומנים בהסגר).
- מתקין:
  - `~/Library/Audio/Plug-Ins/VST3/Subrace.vst3`
  - `~/Library/Audio/Plug-Ins/Components/Subrace.component`
  - `~/Applications/Subrace.app`
- `xattr -dr com.apple.quarantine` + `killall -9 AudioComponentRegistrar` (רענון AU).
- הפלאגין לא חתום אצל אפל (ad-hoc בלבד) → ההתקנה דרך הסקריפט עוקפת את Gatekeeper.

## 9. הגדרות GitHub חד-פעמיות (לכל ריפו חדש)

1. github.com/new → שם → Public → Create (בלי README).
2. לתת לאפליקציית Claude גישה: github.com/apps/claude/installations/select_target →
   subracemoty-create → Repository access → להוסיף את הריפו → Save.
3. אחרי ה-push הראשון: Settings → Pages → Source = GitHub Actions.

## 10. איך בדקנו (לשמור על אותה שיטה)

- JS: `node --check`; הרצת הגנרטורים ב-node לכל מצב/סגנון/סולם/אורך (אין NaN, תווים 0–127), בדיקת MIDI עם mido.
- C++: קומפילציה על Linux עם JUCE מקומי; PsyTest: מזין תבנית מה-JS לפלאגין, מריץ free-run וסנכרון host מדומה,
  ומשווה את ה-MIDI: התאמה תו-בתו, תזמון מדויק לדגימה, Slides כ-legato, אין תווים תקועים, אודיו בלי NaN.
- ממשק הפלאגין: Standalone ב-Xvfb + xdotool + צילומי מסך (בדיקת הגשר, תווים מיוחדים, גרירה/שמירה כתבו קבצים).
- ווב: Playwright + Chrome headless: הורדות WAV, הקלטת תנועות כפתור בזמן ניגון, ניתוח WAV
  (אורך מדויק, פורמט, peak, מעבר לופ, "בהירות" לכל רבע כדי לוודא שתנועת הפילטר נשמעת).
- CI: auval + lipo (x86_64 arm64).
- לא נבדק אוטומטית: שחרור גרירה בתוך Ableton, צליל במק אמיתי – בודקים ידנית.

## 11. פתוח / לעתיד

- גרסת Windows (מחשב ASUS): צריך WebView2 (`NEEDS_WEBVIEW2` + חבילת NuGet ב-CI) + workflow ל-windows-latest.
- חתימה ו-Notarization של אפל (Developer ID) כדי להוריד בלי סקריפט.
- ה-WAV בפלאגין מרונדר בסינתי של ה-JS – קרוב מאוד לסינתי ה-C++ אבל לא זהה (אפשר בעתיד רינדור offline ב-C++).
- אפשר להוסיף: אוטומציה מ-Ableton לפרמטרים (AudioProcessorValueTreeState), עוד סולמות/סגנונות, ייצוא stems.

## 12. תבנית לפרויקט הבא (מה מחליפים ומה משאירים)

**משאירים כמו שזה:** מבנה הריפו, הגשר JS↔C++, ה-WebView + resource provider, ה-Editor עם פס הגרירות/שמירות,
build-mac.yml, pages.yml, install.sh, PWA (manifest/sw/icons), עטיפת ZIP לעמוד Claude, כללי ASCII, שיטת הבדיקות.

**מחליפים:** הלוגיקה/הממשק בתוך index.html, ה-DSP ב-Synth.h, הסקוונסר ב-processBlock (אם אין צורך במוזיקה –
להשאיר רק את ה-WebView ולהגדיר את הפלאגין כ-Instrument/Effect לפי הצורך), שמות: PRODUCT_NAME, BUNDLE_ID,
PLUGIN_CODE (4 תווים ייחודיים), שם התיקייה ב-Music, שם קובץ ה-zip וה-Release, שם הריפו בכל הקישורים.

**סדר עבודה מומלץ:**
1. לבנות את index.html כעמוד ב-Claude ולבדוק.
2. ליצור ריפו + גישה ל-Claude.
3. להוסיף PWA + Pages.
4. להוסיף JUCE + גשר + CI למק.
5. לבדוק ב-Linux, לדחוף, לחכות ל-build.
6. `curl | bash` במק → Rescan ב-Ableton.

## 13. אפליקציה שנייה באותה שיטה: Goa Call & Response (שיטת "לופ מרונדר")

כשלאפליקציה יש סאונד מורכב (כמה סינתים, Reverb, Delay, Reverse) – לא משכתבים את ה-DSP ל-C++:
- `goa/app.html` = האפליקציה המקורית כמו שהיא. `goa/wrap.py` מוסיף לה את הגשר בזמן הבנייה (CMake מריץ אותו) ומוציא HTML ב-ASCII.
- בתוך הפלאגין ה-JS מרנדר את הלופ offline (אותם סינתים ו-FX) ב-sample rate של Ableton ושולח WAV (base64) לפלאגין.
- הפלאגין מנגן את הלופ לפי המיקום המוזיקלי (ppq mod אורך הלופ בביטים) → מסונכרן ל-Ableton, זהה לצליל של האפליקציה.
- MIDI out: רשימת תווים בביטים [start, end, note, vel] שה-JS שולח; הפלאגין מנגן אותה בלופ מול ה-ppq.
- BPM עוקב אחרי Ableton (מתעדכן ומרנדר מחדש); בתוך Ableton כפתורי ה-BPM נעולים, ב-Standalone פתוחים.
- Drag WAV / Save .wav = הלופ המרונדר כפול מספר הלופים שנבחר (WAV 16-bit), נכתב ל-Music/Goa Call & Response.
- ה-state של הפרויקט שומר גם את ה-WAV של הלופ, כך שהפלאגין מנגן גם בלי לפתוח את החלון.
- שם עם `&`: PRODUCT_NAME בלי & (שם הקבצים: "Goa Call and Response"), ו-PLUGIN_NAME עם & (מה ש-Ableton מציג).
  `&` ב-PRODUCT_NAME שובר את פקודות הבנייה של JUCE.
- Release נפרד: `goa-mac-latest`, workflow נפרד (`build-goa-mac.yml`), מתקין נפרד (`install-goa.sh`).
- עדכון האפליקציה: מחליפים את `goa/app.html` ודוחפים – הבנייה וה-Release מתעדכנים לבד.
