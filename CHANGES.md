## Unreleased

## 3.2
- Closing the plugin window while a menu is open no longer risks a crash <!-- no-announce -->

## 3.1
- Sequential Take 5: every knob now goes all the way. The manual gives 0-127 for the shapes, resonance, LFO rates, reverb and effects, the synth itself uses 0-255: until now half of these knobs was recorded. The oscillators rest on a true saw, the waves sit where the synth has them, and the effects' MIX and TIME are no longer mixed up. If you recorded a Take 5 before, a new TWIN SCAN is worth it.
- All 12 effect types of the Take 5 (before: 8, and an empty one).
- MAP CHECK on the Take 5 sends every knob's highest value and reads back what arrived. If a knob does not get all the way, the recording does not start.
- READ BACK, on every synth that sends its data: it pauses before the long part if a knob is cut short, and says so if the synth's own sounds go further than the knob was recorded.
- VINTAGE, SLOP and PAN SPREAD are recorded on all voices, five notes each: on one voice there is nothing to hear.
- Fixed: the INIT's data was asked for before you had loaded the INIT. Now it is asked for after GO, and once more after its last note: if they differ, the report says so.
- LEVEL CHECK also plays full resonance, so that nothing clips later. And if not even noise comes in, it says why: in a DAW the track must be armed or monitored.
- Projects and device files saved with an older version get the corrected Take 5 numbers by themselves.

## 3.0
- TWIN SCAN, the new first choice under RECORD (and a button in the expert view): one run that brings everything a plugin needs to become the synth's twin. The INIT untouched, every voice, every knob that sounds, check patches, real sounds. Help it at the start, then leave it alone.
- Every knob, not just the filter and the envelopes: second oscillator, sub, sync, FM, mixer, noise, LFOs, poly mod, unison, reverb and every effect type, each set up so it can be heard. Tables for Take 5, Prophet 6, Prophet 12, Rev2, Prophet-5 / -10 and the Fourm; other synths by MIDI use the knobs they have.
- One voice: on these synths C0PYC4T tries recording every knob on one and the same voice, and does so when the synth repeats itself better that way. Until now each note came from another voice, and the voices' small differences ended up in the curves.
- It looks closer by itself: from its recordings it predicts the sound between two knob positions, records it, and goes on only where it was wrong.
- The finish line: it measures how much the synth differs from itself, key after key. A plugin no further away than that can't be told from the synth. It is in the report.
- Read back: on synths that send their sound by SysEx every number is checked in the synth's own data. Numbers it did not take and knobs without effect are named.
- New synth: Sequential Fourm (by NRPN, nothing by hand). From Sequential's MIDI implementation, not tried on a Fourm yet: run MAP CHECK first.
- Less to set by hand: waves on the Take 5, Prophet 6 and Prophet 12, noise and the LFO's destination on the Prophet 12, the LFO's routing on the Prophet-5 / -10. SOUND MATCH reads the sounds' data on the Prophet 12, Prophet-5 / -10 and Fourm too.
- Fixed: in the expert view the BEST mark over the level still showed the old, too hot range.
- TWIN SCAN writes FLAC: about half the size of WAV, nothing lost.

## 2.4
- SOUND MATCH, the new first choice under RECORD (and by START in the expert view): records the synth as it really sounds instead of one oscillator with everything else off. First its INIT untouched, then real sounds - each as low, middle and high notes, soft, hard, a stab and a chord - then cutoff, resonance and drive moving on them. About 8 minutes. On a Take 5, Prophet 6 and Rev2 the 10 programs switch by themselves and their data is read by SysEx, so every recording comes with its exact settings. Other synths: 6 sounds loaded by hand, with a photo of the settings. Digitone II: the untouched INIT of each machine.
- START runs MAP CHECK first, once per synth, port and channel; when all is good the recording follows by itself.
- Two knobs on the same CC / NRPN (a LEARN gone wrong) are found: START and MAP CHECK name them instead of running. One overwrote the other every 25 steps, and part of the run was recorded with the wrong filter setting without a word.
- THE SAME NOTE TWICE: a normal run plays the same plain reference note every 24 steps. If the same settings come back with a different sound twice, C0PYC4T pauses and says so, instead of recording an hour of it.
- RUN CHECK: at the end every run is checked (repeats that differ, clipped or silent recordings, knobs that do nothing over half their way because they have steps). What it finds is in the message, report.html and profile.json.
- Fixed: FILTER ATTACK recordings ended before a slow attack was over, and its time was read from the level instead of the filter opening. Long attacks came out far too short.
- Moving two NRPN knobs at once no longer sends more than a 5-pin MIDI cable can carry.

## 2.3
- JOB: PRESETS > LOAD JOB loads a recording job (.c0job) - the sounds it names, each by program change or loaded by hand with a prompt and GO, each played as the job asks (single notes, chords, drum hits, short plucks, own notes). Everything ends up in one ZIP with the job in it, so every recording keeps its sound's name. An example is in docs/example.c0job.

## 2.2
- Elektron Digitone II: its stepped knobs (the FM ratios, FM DRUM ALGO / waves / ratios, WAVETONE waves and tables, SWARMER MAIN OCT) are now recorded at every MIDI value - the DN2 takes them as the step's number, so the old sweep mostly sat on the last ratio. The rest of a ratio is now a real one (1). The DEEP SCAN takes longer (NORMAL about 3 h 50 min).

## 2.1
- New synth: Elektron Digitone II (by CC) – its filter, envelopes and drive like any synth, and a MACHINE SCAN in DEEP SCAN: all four machines (FM TONE, FM DRUM, WAVETONE, SWARMER), each knob of their SYN pages in steps, every algorithm and switch value, knob pairs on a grid and random patches. The machine is picked by hand on the synth: C0PYC4T stops before each one and waits for GO.
- Fix: knobs and the mouse wheel send the DAW one clean automation move each (no stuck touch, no jagged curve); trackpad scrolling no longer races; the phone remote keeps the order of quick moves. <!-- no-announce -->

## 2.0
- New synths: Sequential Prophet 12 (by NRPN), ASM Hydrasynth (by CC) and Sequential Prophet-5 / Prophet-10 rev 4 (by CC) – all knobs by MIDI, so DEEP SCAN works on them too. Their setup is shown when you pick one; run MAP CHECK first.
- New synth: Arturia PolyBrute 12 (and PolyBrute 6) – its knobs by MIDI CC, measured through the Ladder filter. Its setup is shown when you pick it; run MAP CHECK first.

## 1.9
- Expert view: the synth's settings before a step (and other long lines) wrap onto two or three lines in the RUN screen and under it, instead of being cut short

## 1.8
- Synths whose knobs go by hand (Vermona PERfourMER and others): with DEEP SCAN switched on, START said "No test can run". DEEP SCAN needs the knobs by MIDI; on such a synth START now runs the normal tests and says so, and the DEEP SCAN button / tile shows "needs knobs by MIDI".
- Windows: no longer needs the Visual C++ runtime installed – fixes the plugin not showing up in some DAWs (e.g. Ableton Live on Windows 10). <!-- no-announce -->

## 1.7.5
- LEVEL CHECK aims lower: the test note now belongs between -24 and -14 dB (aim for -18), not -18 to -6. Chords, drive and resonance in a run get a lot louder than one plain note; the old band made them clip.
- The chord in LEVEL CHECK must stay under -6 dB, or it is not GOOD (it says how much gain to take off).
- A run pauses by itself when three notes in a row clip ("CLIPPING. Paused."): turn the gain down a little, then GO ON.

## 1.7.4
- LEVEL CHECK says TOO MUCH NOISE (and not GOOD) when the input hums or hisses loudly without a note: a BOOST, PAD or Hi-Z switch on the interface, too much gain or a hum loop. It says what to check, so nobody records a whole run through the noise.

## 1.7.3

- Fixed: the MIDI volume (CC 7) is now set at the start of every run, LEVEL CHECK included, so every step plays at the same known volume. In 1.7.2 the DEEP SCAN set it only for its chords and then to full, which on some synths (Take 5) is far above the volume knob: the steps after the chords clipped. Run LEVEL CHECK again after updating.
