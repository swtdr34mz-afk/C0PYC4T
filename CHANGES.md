# C0PYC4T – changes

The newest first. To release a new version: raise the number in VERSION and put its notes here under
"## <the new number>". After the merge into main the release is made by itself (build.yml), the downloads are
built into it, and the Discord post follows.

## 1.7.2
- DEEP SCAN plays its chords at a lower MIDI volume (CC 7), so four voices don't clip the input; one note at full and at that volume measures by how much, and the package stores it (chordGainDb, each chord's volumeCC). Nothing to turn during the run.
- LEVEL CHECK plays a chord after the note (filter open, full velocity) and warns when it clips: a DEEP SCAN's chords are far louder than one note and came in clipped.

## 1.7.1
- DEEP SCAN in the full panel too: the DEEP SCAN button under DETAIL (DETAIL sets its size there).
- DEEP SCAN releases every note before the next step. On a Sub 37 a lost note-off left one note hanging, and the synth played nothing more for the rest of the run.
- DEEP SCAN pauses by itself when its reference patch comes back silent ("NO SOUND FROM THE SYNTH"): check the synth, then GO ON. No more half an hour of silence.

## 1.7.0
- New: DEEP SCAN, the fourth choice in RECORD. Instead of one knob at a time it measures knobs together: the pairs that act on each other (cutoff and resonance, drive and resonance, the filter envelope ...) on a grid at low, middle and high notes, a few hundred patches with every knob at a random position at once (some as chords), two knobs moving at different speeds on a held note, and the same reference patch every 30 steps to see how the synth drifts. About 35 minutes (5 and 20 minutes in the full panel's QUICK and NORMAL). Only knobs sent by MIDI.
- The package marks every tenth random patch as a check: it is kept back to compare the finished plugin against.

## 1.6.2
- DRIVE now also measures how drive, resonance and cutoff act on each other: 36 more steps, about a minute (not at QUICK). A hot filter can swallow its own resonance, and this shows how much.

## 1.6.1
- MOOG SUB 37: fixed the LFO that MAP CHECK and the recordings kept finding. The Sub's MOD 1 / MOD 2 amounts are bipolar, so "0" meant full negative modulation; they now rest at the middle (no modulation), MOD 2's programmable amount too.

## 1.6.0
- New device ERICA STEAMPIPE: the CCs to map once in its CC MAP menu, then the filter, the steam envelope, the LFO, the saturation and its presets can be recorded
- MOOG SUB 37: MAP CHECK no longer finds the LFO on in the rest note after an INIT patch. The LFO depth is now MOD 1 > PITCH itself (it rests at 0), and the mod wheel is set full up instead of being used as the depth.
- New PATCH CHECK: the first plain notes of a run are checked for a steady pitch on the played note. If the synth is still on a patch with an LFO or a mod on the pitch, the run stops after a few seconds with a hint (load an init patch) instead of recording for half an hour. START again right away runs without the check. LEVEL CHECK warns about it too.
- Fix: MIDI Learn now writes clean automation (no host calls from the audio thread). <!-- no-announce -->
- MAP CHECK no longer flags LFO RATE on every synth: it now compares how fast the LFO wobbles, not only how much. A correctly mapped LFO RATE passes.
- FILTER now also measures self-oscillation on synths that can mute their oscillators (Take 5 so far): no oscillator, the resonance near and at full, across the cutoff. Shows where the filter starts to sing and how loud.
- DRIVE at FINE detail runs a second time with the resonance up, to show how the peak reacts to a hot filter.
- LEVEL CHECK now also measures the synth's noise floor (a moment of silence before the note) and says how far below the note it sits, with tips if it is noisy (screen whine, hum, hiss). Recordings were always made with the noise floor in mind: it is the first take of every run.
- The level target is now -18 to -6 dB (24 bit has room to spare); if it is too low, turn the synth's own volume all the way up before adding input gain.
- Fixed: the ZIP was always named after the synth chosen at the start (e.g. "MY PROPHET REV2") even when another synth was recorded. The name now follows the chosen synth, unless you renamed it.
- EXPERT view in the same dark glass look as the simple view: lit section frames, dot-matrix titles, cyan displays, knobs and switches, glass buttons.

## 1.5.1

- Sub 37 / Subsequent 37: no LFO wobble any more in the level check and the other tests. The mod wheel stays down and only the LFO test turns it up.

## 1.5.0
- Fixed: old hover-tip texts could stay on screen over the panel after the tip faded out (Windows, e.g. Studio One) until the window was resized. <!-- no-announce -->

## 1.4.5
- MOOG SUB 37: Mod 1 to the filter, Mod 1's PGM amount and Mod 2 are set to 0 first, so an init sound no longer wobbles with an LFO during LEVEL CHECK and the takes.

## 1.4.4
- New built-in synth: DSI POLY EVOLVER (CC, from its manual's received controller list; LFO depth through the mod wheel as in program 128).

## 1.4.3
- Windows: the download now holds the standalone C0PYC4T.exe next to the VST3, to measure a synth without a DAW. At the first start Windows may say "unknown publisher": More info, then Run anyway.

## 1.4.2
- New built-in synths: WALDORF M and DREADBOX ARTEMIS (CC, from their manuals' CC tables; USB or DIN).
- Mac installer: the VST3 now goes into /Library/Audio/Plug-Ins/VST3/SWTDR34MZ (same as P0RT4L); an older copy right in VST3 is removed, so the DAW does not list it twice.

## 1.4.1
- New built-in synth: MOOG SUB 37 (CC, from its manual's CC table; USB or DIN).

## 1.4.0
- New built-in synths: SEQUENTIAL PROPHET 6 (NRPN), ALESIS ANDROMEDA A6 (NRPN, not tried on an A6 yet: MAP CHECK first) and MOOG MATRIARCH (its knobs take no MIDI: by hand, the LFO depth through the mod wheel).
- PRESETS (next to LOAD): the synth's own patches as they are, to rebuild them: program after program (FIRST, HOW MANY, BANK on CC 32 or none), each as single notes from C1 to C4, soft and hard, and three chords, held and let ring (about 40 s a patch). Nothing on the synth is changed.
- PRESETS with SysEx dump (Prophet Rev2, Prophet 6, Trigon-6 or your own request in hex): each patch's data comes into the package as sysex/program NNN.syx.
- MIDI: a program change goes out as two bytes (JUCE sent three: a synth could read the extra byte as a second program change).

## 1.3.1
- Filter decay: each step holds its note for a fixed time (longer for longer settings, at most MAX TAIL) instead of "until settled": a slowly closing filter barely moves the level and was taken as settled at once, so long decays read as 2 ms.

## 1.3.0
- MAP CHECK (above the map): before a run, C0PYC4T plays a clean rest note and each control at both ends, and tells you what doesn't reach the synth (no change heard), a noisy or wobbling rest note (a knob sent to the wrong number, an LFO left on), or a drum voice that stays silent - each with what to do (LEARN it, check the synth's MIDI settings).

## 1.2.0
- DRUM MODE: drum machines get their own tests: HITS (each voice at several velocities, the accent), KNOBS (each knob in a few positions: pitch, decay or tone; knobs without MIDI are turned by hand, C0PYC4T says where, then GO), REPEAT (the same hit again and again: how much an analog voice varies).
- Every hit measured: level, how long it rings, its pitch just after the hit and 80 ms later (a kick's drop), how noisy it is; five new charts in the report.
- New devices: ARTURIA DRUMBRUTE IMPACT, ERICA HEXDRUMS (notes and knobs, the knobs by hand) and GENERIC DRUMS; a voice's menu adds knobs (by hand or CC), renames, adds or removes voices; LEARN / LEARN ALL learn the notes from the pads.

## 1.1.2
- Velocity: the test now shuts the filter halfway and holds its envelope up, so a synth whose velocity moves the filter (e.g. the Take 5) shows it; the report lists each step's brightness next to its level.

## 1.1.1
- Filter: a harmonic only counts where it stands clear of the noise beside it. A filter closed almost all the way no longer reads as ~10 kHz; a cutoff beyond what the reference shows is marked "out of range" and left off the curves.
- LFO: fast rates (up to ~150 Hz) are measured period by period; before, anything over ~30 Hz read as 0 Hz.
- Envelopes: "settled" is judged on the level averaged over 50 ms, so low notes no longer end every step as "not settled". The filter decay test waits as long as MAX TAIL allows; a decay still falling then is not plotted.
- Drive: measured with the filter half open, so its added brightness shows.

## 1.1.0
- LEARN ALL: every control in turn: turn it on the synth, C0PYC4T writes down its CC / NRPN and range (wide amounts as bipolar) and moves on; then SAVE.
- MIDI to the synth's port is paced (a few messages a millisecond): a burst of a step's settings is no longer partly lost.
- New device: SEQUENTIAL TAKE 5 (as NRPN, tried on a Take 5).
- Dialogs (synth name, NRPN, waves, save device) open inside the plugin window and block the panel until OK or Cancel; before, they could slip behind the DAW's window and turn up again later.
- The DAW's program field (e.g. Cubase's bar above the plugin) shows the chosen device; before, it could still name the previous one.

## 1.0.0
The first C0PYC4T: it plays your hardware synth through a test plan by MIDI, records every step and measures it - then packs one ZIP to send, so the synth's plugin can sound like the real thing.
Ten tests: WAVES (tuning, harmonics), FILTER (the cutoff in Hz at every knob position and resonance, on a saw and on noise), SWEEP, KEY TRACK, FILTER ENV, AMP ENV (attack, decay, release in ms), LFO (its real rate), VELOCITY, DRIFT, DRIVE.
The package: every recording as a 24-bit WAV, profile.json with every number, report.html with the curves.
Devices: PROPHET REV2 (its NRPNs) and GENERIC CC built in; your own with LEARN (turn the synth's knob), CC, NRPN or BY HAND (C0PYC4T says what to turn, then GO) - SAVE as a file to share.
LEVEL CHECK plays one note: the level and the pitch. The screen shows the input, the curves as they grow, and the plan.
MIDI through the DAW or straight to a port; BR41NROD's rig; START, GO and STOP on your phone.
