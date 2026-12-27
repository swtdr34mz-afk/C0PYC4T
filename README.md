# C0PYC4T · SWTD AUDIO

**Measures your hardware synth, so its plugin can sound like it.** Put C0PYC4T on the track your synth comes in on:
it plays the synth through a test plan by MIDI (the cutoff in steps at several resonances, every envelope knob, the
LFO, every wave at six notes, velocity, drift ...), records every step and measures it - cutoff in Hz, envelope times
in ms, LFO rate, tuning in cents, harmonics. At the end it packs everything into **one ZIP**: send it on the Discord,
and the plugins of that synth get closer to the real thing. Spoken "copycat". Free, offline, no account, no tracking.
VST3 and the app on Windows, macOS and Linux, AU on the Mac, LV2 on Linux.

**Download:** [Releases](https://github.com/swtdr34mz-afk/C0PYC4T/releases/latest) ·
**All plugins in one app:** [P0RT4L](https://swtdr34mz-afk.github.io/#p0rt4l) ·
**Manual:** [C0PYC4T](https://swtdr34mz-afk.github.io/manuals/c0pyc4t/) ·
**Bugs & ideas:** [Discord](https://discord.gg/QEp8KqBcdG) · **Support:** [Ko-fi](https://ko-fi.com/swtdr34mz)

![C0PYC4T](docs/c0pyc4t.png)

## How it works

1. Put C0PYC4T on the **audio track** your synth's audio comes in on (input monitoring on). Its MIDI goes to the synth
   **through the DAW** (C0PYC4T's MIDI out: route it to the synth's MIDI track or port) or **straight to a MIDI port**
   (click MIDI OUT: best for timing, and the only way for SysEx).
2. Pick the **device** in the bar on top: how C0PYC4T reaches your synth. Built in: Sequential
   Take 5, Fourm, Prophet-5 / -10, 6, 12 and Rev2, Moog Matriarch and Sub 37, Digitone II, Hydrasynth, PolyBrute 12 and
   more, and **GENERIC CC** (the standard sound controllers: CC 74 cutoff, 71 resonance, 73 attack, 75 decay, 72
   release). NOTES tells you what to set on the synth (for the Rev2: GLOBALS > MIDI Param Rcv: NRPN).
3. **CHECK** plays one note, a chord and full resonance: the level should be between -24 and -14 dB, the pitch right.
   Not even noise? In a DAW the track has to be armed (or its monitoring on).
4. **TWIN SCAN**, **START.** Load the INIT when it asks, GO, then don't touch the synth. The ZIP is made by itself at the end
   (Documents / SWTD AUDIO / C0PYC4T); **STOP** packs the steps finished so far.

## TWIN SCAN

One run that brings everything a plugin needs to become the synth's twin:

1. **The untouched sound**: the INIT as it is, low, middle, high, soft, hard, a stab, a chord.
2. **The voices**: the same key again and again. How much the synth differs from itself is the finish line: a plugin no
   further away than that can't be told from it. Then the same key on *one* voice: if the synth repeats itself better
   there, every knob is recorded on it, so the voices' differences don't end up in the knobs' curves.
3. **Read back** (synths that send their sound by SysEx): every number sent at its highest once and looked up in the synth's own
   data. A knob that does not get all the way pauses the run before the long part. On the Take 5 MAP CHECK does this before.
4. **Every knob that sounds**, each set up so that it can be heard (a table per synth: `core/Panels.cpp`; without one,
   the MAP's knobs). First a few positions. Then C0PYC4T predicts the sound between two of them, records it, and goes on
   dividing only where it was wrong.
5. **Check patches**: many knobs at random at once, never used for tuning.
6. **Real sounds**: program after program, their data by SysEx (or six sounds loaded by hand, at the start).

`profile.json` holds every step's raw values, the own spread and, per knob, how well what lies between the recordings is
predicted. Its recordings are FLAC.

## Your own synth: the MAP

Every row is something C0PYC4T turns: WAVE, NOISE, CUTOFF, RESONANCE, KEY TRACK, the filter envelope, the amp envelope,
LFO RATE and AMOUNT, DRIVE. Click a row to set how it is sent:

- **LEARN**: click, then turn that knob on the synth all the way down and up. C0PYC4T takes the CC or NRPN it sends
  (the synth's MIDI out has to reach C0PYC4T: through the DAW, or pick a port at MIDI IN).
- **CC** or **NRPN**: from the synth's manual (NRPN: its number and range; "seven-bit value" for synths that send the
  value in CC 6 alone).
- **BY HAND**: a knob that can't be reached by MIDI. C0PYC4T tells you what to turn and waits for **GO** (on the panel,
  or on your phone: PHONE in the bar). Groups with a knob by hand use five steps at most.
- **NOT ON THIS SYNTH**: its tests are left out.

**REST** is where a knob sits between tests (mouse wheel). **SAVE** in the bar keeps the device as a `.c0pyc4t` file
(Documents / SWTD AUDIO / C0PYC4T Devices): send it to a friend with the same synth.

## The tests

| Test | What it plays | What it measures |
|---|---|---|
| WAVES | every wave, notes C1 to C6 (FINE: every half octave) | tuning (cents), the first 32 harmonics |
| FILTER | a saw at C1, the cutoff in 9 / 17 / 33 steps at 3 / 5 / 7 resonances; also on noise (osc off) | cutoff (Hz), the resonance's peak |
| SWEEP | the cutoff turned slowly from closed to open | the recording, for the filter's sound |
| KEY TRACK | key track at 0 / 50 / 100 %, low to high notes | how the cutoff follows the keys |
| FILTER ENV | filter attack and decay in steps, filter nearly closed | the times |
| AMP ENV | attack, decay (sustain 0) and release in steps | attack (to 90 %), decay and release (to 60 dB) in ms |
| LFO | the rate in steps, wobbling the pitch | the LFO's rate in Hz |
| VELOCITY | one note, soft to hard | level |
| DRIFT | the same note 8 / 16 / 32 times | how much the pitch wanders (and the voices differ) |
| DRIVE | the drive in steps | brightness |

The first step is always the **noise floor**: the input with the synth quiet. **HOLD** makes notes longer or shorter,
**SETTLE** is the wait after each setting, **MAX TAIL** the longest it waits for a slow envelope.

## PRESETS: the synth's own patches

**PRESETS** (next to LOAD) plays the synth's stored patches as they are - nothing on the synth is changed: program
after program (a program change, optionally a bank on CC 32), each as single notes (C1, C2, C3, C4), C3 soft and hard,
and three chords (C major, A minor, a wide Cmaj7), held and let ring. About 40 seconds a patch: ten patches in under
ten minutes. With **SysEx dump** set (Prophet Rev2, Prophet 6, Trigon-6, or your own request in hex: BB = bank,
PP = program), C0PYC4T also asks the synth for each patch's data and puts it in `sysex/program NNN.syx` - best with
SYNTH MIDI OUT and MIDI IN on ports (most DAWs drop SysEx). Leave BANK empty to use the bank chosen on the synth.

## The package

```
REV2 16 #2041 2026-11-30 20-15/
  wav/          every recording, 24 bit, numbered as the steps
  profile.json  the device, what every step set on the synth, and what was measured
  report.html   the curves - open it in a browser
  README.txt
REV2 16 #2041 2026-11-30 20-15.zip   <- the file to send
```

## SWTD AUDIO

- **BR41NROD**: at MIDI OUT, *A synth from BR41NROD's rig* takes its port and channel.
- **PHONE**: START, GO, PAUSE, SKIP and STOP on your phone (same Wi-Fi), for the knobs turned by hand at the rack.

## First start

- **macOS:** open the `.pkg` installer: no Terminal step. The app asks once for the audio input: allow it.
- **Windows:** unzip, put `C0PYC4T.vst3` into `C:\Program Files\Common Files\VST3`.
- **Linux:** unpack; VST3 and LV2 into `~/.vst3` / `~/.lv2`, or start `C0PYC4T` (the app).

## Building

Needs CMake 3.22+ and a C++17 compiler. JUCE 8.0.10 comes from GitHub (or `-DC0PYC4T_JUCE_DIR=/path/to/JUCE`).

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cmake -S tests -B build-tests && cmake --build build-tests && build-tests/core_tests    # the core's tests
```

`-DC0PYC4T_SNAPSHOT=ON` builds `CopycatShot`: the self test against a simulated synth (`--selftest`) and the panel as
pictures.

## Layout

```
core/       the device, TWIN SCAN (Twin) and its tables (Panels), the test plan, the runner (MIDI out, audio in, one recording per step), the analysis
src/        the plugin: processor, the package (WAV, JSON, report, ZIP), device files, MIDI ports, the editor
src/ui/     the panel (Panel) and its photo-real parts (Render)
tests/      the core's tests and the simulated synth
tools/      CopycatShot
```

Unofficial and independent: C0PYC4T is not affiliated with any synth maker. Prophet Rev2 is a product of Sequential.
MPL-2.0 · swtdr34mz
