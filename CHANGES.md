# C0PYC4T – changes

The newest first. To release a new version: raise the number in VERSION and put its notes here under
"## <the new number>". After the merge into main the release is made by itself (build.yml), the downloads are
built into it, and the Discord post follows.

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
