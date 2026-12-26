/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* TWIN SCAN's tables: every knob of a synth that sounds, its MIDI number and range, and what else must be set so that it can
 * be heard (an effect's TIME with the effect on, a filter envelope's DECAY with the filter closed). From the makers' MIDI
 * implementations. One line a knob:
 *
 *   SECTION/NAME: number lo-hi [/values] [with n=v,n=v] [notes 36,60] [pluck|long|tail] [soft] [min 1] [keep]
 *
 *   /values   a switch: that many values, every one recorded (else a knob: recorded until what lies between is predictable)
 *   with      other settings, raw, for this knob only
 *   pluck     a short note and its tail; long: a long note; tail: a short note, a long tail
 *   soft      played softly (what velocity does)
 *   min       from which DETAIL on (0 QUICK, 1 NORMAL, 2 FINE)
 *   keep      never low in a random patch (a closed filter, a level at 0: silence)
 *   times 5   what sets the voices apart (vintage, slop, pan spread): every position that often in a row, never on one voice
 *   REST: n@v ...   where every number rests (all that are used above must be here); a plain, open INIT sound
 *   ONE VOICE: n=v ...  what makes it play every key with the same voice (unison with one voice), so that a knob's
 *             recordings do not differ by the voice that happened to play them. Tried first: used only if it helps
 *   DATA: n=b n=b+c ...   the byte (or low + high byte) of the synth's own sound data that holds the number, as read back
 *             from a real one: MAP CHECK then sends every knob's highest value and looks whether it arrived
 *   CC: ...         (first line) the numbers are CCs, not NRPNs */
#include "Copycat.h"
#include <algorithm>
#include <cstdlib>

namespace cc
{
namespace
{
using Lines = std::vector<std::string>;

/* one line per effect type and knob */
void effects(Lines &v, const std::string &sec, int types, int first, int typeNo, int mixNo, int aNo, int aHi, int bNo, int bHi, const std::string &on)
{
    for (int t = first; t < first + types; ++t) {
        const std::string n = sec + " TYPE " + std::to_string(t), w = " with " + on + "," + std::to_string(typeNo) + "=" + std::to_string(t);
        v.push_back(n + "/PARAMETER 1: " + std::to_string(aNo) + " 0-" + std::to_string(aHi) + w + " pluck min 1");
        v.push_back(n + "/PARAMETER 2: " + std::to_string(bNo) + " 0-" + std::to_string(bHi) + w + " pluck min 1");
        v.push_back(n + "/MIX: " + std::to_string(mixNo) + " 0-127" + w + " pluck min 1");
    }
}

Lines take5()
{
    /* LFOs reach the filter through mod slot 15 (source 91, amount 107, destination 123: 15 = cutoff), nothing by hand.
     * The ranges are the synth's own data's (256 factory sounds, and a read back of 26.12.2026), NOT the manual's: it says
     * 0-127 for the shapes, resonance, LFO rates, reverb and FX, which was half of each knob. The FX's MIX is 19 and its
     * TIME 18 (the manual has them the other way round): 19 at 0 is dry, 18 lands in the byte of the time.
     * At rest: what the synth's own INIT holds, where it can be heard */
    Lines v{
        "REST: 4@0 6@0 7@1 8@2 9@700 10@84 11@0 12@1 13@2 14@700 15@84 16@0 17@1 18@100 19@64 20@100 21@0 23@0 24@64 25@40 26@40 27@127 28@40",
        "REST: 29@1023 31@0 32@0 33@0 34@0 35@0 36@127 37@0 38@0 39@64 41@0 42@0 43@60 44@0 45@18 46@127 47@0 48@0 49@0 50@60 51@127 52@18",
        "REST: 53@127 54@0 55@0 56@0 57@4 58@3 61@135 62@127 63@0 64@0 66@1 68@134 69@127 70@0 71@0 73@1 91@0 107@127 123@0 163@0",
        "DATA: 8=0 9=2+4 10=6 13=1 14=3+5 15=7 17=46 18=48 19=47 20=49 24=56 25=57 26=58 27=59 28=60 29=27+28 31=29 32=30 33=31 34=43 35=44",
        "DATA: 36=23 37=24 38=25 39=26 41=178 42=89 43=92 44=95 45=98 46=83 47=86 48=179 49=90 50=93 51=96 52=99 54=87 57=36 58=37",
        "DATA: 61=63 62=65 63=67 68=64 70=68",
        "ONE VOICE: 56=1 57=0 58=0",
        "OSC 1/OCTAVE: 8 0-4 /5",
        "OSC 1/FINE: 9 0-1400 min 1",
        "OSC 1/SHAPE: 10 0-254 notes 36,60",
        "OSC 1/LEVEL: 36 0-127 keep",
        "OSC 1/SUB LEVEL: 38 0-127 notes 48",
        "OSC 2/OCTAVE: 13 0-4 /5 with 36=0,37=127 min 1",
        "OSC 2/SHAPE: 15 0-254 with 36=0,37=127",
        "OSC 2/LEVEL: 37 0-127 with 14=707",
        "OSC 2/FINE BESIDE OSC 1: 14 650-750 with 37=127 long",
        "OSC 2/SYNC: 14 0-1400 with 6=1,36=0,37=127",
        "OSC 2/FM DEPTH: 37 0-127 with 11=1,13=3",
        "OSC 2/FM PITCH: 14 0-1400 with 11=1,37=90 min 1",
        "NOISE/COLOUR AND LEVEL: 39 0-127 with 36=0",
        "FILTER/CUTOFF: 29 0-1023 notes 36,60 keep",
        "FILTER/RESONANCE, HALF OPEN: 31 0-255 with 29=512 notes 36",
        "FILTER/RESONANCE, NEARLY CLOSED: 31 0-255 with 29=300 notes 36",
        "FILTER/CUTOFF, RESONANCE 75 %: 29 0-1023 with 31=191 notes 36",
        "FILTER/DRIVE, OPEN: 32 0-127 notes 36",
        "FILTER/DRIVE, HALF OPEN, RESONANCE 50 %: 32 0-127 with 29=512,31=128 notes 36",
        "FILTER/KEY AMOUNT: 33 0-127 with 29=400 notes 36,72",
        "ENV 1/AMOUNT: 46 0-254 with 29=400 notes 36",
        "ENV 1/DELAY: 41 0-127 with 29=250,46=230 long min 1",
        "ENV 1/ATTACK: 42 0-127 with 29=250,46=230,44=127 long",
        "ENV 1/DECAY: 43 0-127 with 29=250,46=230 long",
        "ENV 1/SUSTAIN: 44 0-127 with 29=250,46=230,43=40",
        "ENV 1/RELEASE: 45 0-127 with 29=250,46=230,44=127,52=110 tail",
        "ENV 1/VELOCITY: 47 0-1 /2 with 29=250,46=230,44=127 soft min 1",
        "ENV 2/DELAY: 48 0-127 long min 1",
        "ENV 2/ATTACK: 49 0-127 long",
        "ENV 2/DECAY: 50 0-127 with 51=0 long",
        "ENV 2/SUSTAIN: 51 0-127 with 50=40",
        "ENV 2/RELEASE: 52 0-127 tail",
        "ENV 2/VELOCITY: 54 0-1 /2 soft min 1",
        "LFO 1/RATE: 61 0-255 with 62=200,91=3,107=220,123=15,29=512 long",
        "LFO 1/AMOUNT: 62 127-254 with 91=3,107=220,123=15,29=512 long",
        "LFO 1/SHAPE: 63 0-4 /5 with 62=200,91=3,107=220,123=15,29=512 long",
        "LFO 2/RATE: 68 0-255 with 69=200,91=4,107=220,123=15,29=512 long min 1",
        "LFO 2/SHAPE: 70 0-4 /5 with 69=200,91=4,107=220,123=15,29=512 long min 1",
        "OUT/OVERDRIVE: 35 0-127 notes 36",
        "OUT/VINTAGE: 34 0-127 long times 5 min 1",
        "UNISON/VOICES: 57 0-5 /6 with 56=1",
        "UNISON/DETUNE: 58 0-7 /8 with 56=1 long",
        "REVERB/MIX: 24 0-127 with 23=1 pluck",
        "REVERB/SIZE: 25 0-255 with 23=1,24=100 pluck",
        "REVERB/PRE-DELAY: 26 0-255 with 23=1,24=100 pluck",
        "REVERB/DECAY: 27 0-255 with 23=1,24=100 pluck",
        "REVERB/TONE: 28 0-254 with 23=1,24=100 pluck",
        "FX/TYPE: 17 1-12 /12 with 16=1 pluck"};
    effects(v, "FX", 12, 1, 17, 19, 18, 255, 20, 255, "16=1");   /* (0 is no effect) */
    return v;
}

Lines fourm()
{
    /* routes: 0 off, 1 straight, 2 by the wheel, 3 both; amounts 127 = none */
    return {
        "REST: 1@2 3@700 5@700 7@0 8@0 9@1 10@1 11@0 12@0 13@64 14@64 15@127 16@0 19@0 20@0 21@0 23@0 27@1023 29@0 30@0 31@0 33@0 34@128 36@2",
        "REST: 37@0 38@0 40@0 41@0 42@120 43@120 44@0 45@127 46@36 47@36 48@0 49@0 50@127 51@127 53@127 57@0 58@0 59@4 60@20 65@0 66@0 67@0 68@127",
        "REST: 69@127 70@127 72@0 73@0 74@0 75@0 76@0 77@0 78@0 79@0 110@0",
        "ONE VOICE: 58=1 59=0 60=0",
        "OSC A/OCTAVE: 1 0-4 /5",
        "OSC A/FREQ: 3 0-1400 min 1",
        "OSC A/SAW AND PULSE: 11 0-1 /2",
        "OSC A/PULSE WIDTH: 13 0-127 with 9=0,11=1 notes 36,60",
        "OSC A/LEVEL: 15 0-127 keep",
        "OSC A/SYNC: 3 0-1400 with 7=1",
        "OSC B/TRIANGLE: 8 0-1 /2 with 10=0,15=0,16=127",
        "OSC B/SAW AND TRIANGLE: 8 0-1 /2 with 15=0,16=127 min 1",
        "OSC B/PULSE WIDTH: 14 0-127 with 10=0,12=1,15=0,16=127",
        "OSC B/LEVEL: 16 0-127 with 5=707",
        "OSC B/FREQ BESIDE OSC A: 5 650-750 with 16=127 long",
        "NOISE/LEVEL: 20 0-127 with 15=0,19=1",
        "NOISE/TYPE: 21 0-3 /4 with 15=0,19=1,20=127",
        "FILTER/CUTOFF: 27 0-1023 notes 36,60 keep",
        "FILTER/RESONANCE, HALF OPEN: 29 0-255 with 27=512 notes 36",
        "FILTER/RESONANCE, NEARLY CLOSED: 29 0-255 with 27=300 notes 36",
        "FILTER/CUTOFF, RESONANCE 75 %: 27 0-1023 with 29=191 notes 36",
        "FILTER/MIXER INTO THE FILTER: 15 0-127 with 27=512,29=128,16=127,5=700 notes 36",
        "FILTER/KEY AMOUNT: 31 0-127 with 30=1,27=400 notes 36,72",
        "FILTER ENV/AMOUNT: 53 0-254 with 27=400 notes 36",
        "FILTER ENV/ATTACK: 40 0-255 with 27=250,53=230,44=127 long",
        "FILTER ENV/DECAY: 42 0-255 with 27=250,53=230 long",
        "FILTER ENV/SUSTAIN: 44 0-127 with 27=250,53=230,42=80",
        "FILTER ENV/RELEASE: 46 0-255 with 27=250,53=230,44=127,47=220 tail",
        "FILTER ENV/VELOCITY AMOUNT: 50 0-127 with 48=1,27=250,53=230,44=127 soft min 1",
        "AMP ENV/ATTACK: 41 0-255 long",
        "AMP ENV/DECAY: 43 0-255 with 45=0 long",
        "AMP ENV/SUSTAIN: 45 0-127 with 43=80",
        "AMP ENV/RELEASE: 47 0-255 tail",
        "AMP ENV/VELOCITY AMOUNT: 51 0-127 with 49=1 soft min 1",
        "LFO/RATE: 34 0-255 with 67=1,70=200,76=1,27=512 long",
        "LFO/SHAPE: 36 0-15 /16 with 67=1,70=200,76=1,27=512 long",
        "LFO/REVERSE SAW: 37 0-1 /2 with 36=1,67=1,70=200,76=1,27=512 long min 1",
        "LFO/S AND H TYPE: 38 0-5 /6 with 36=8,67=1,70=200,76=1,27=512 long min 1",
        "LFO/AMOUNT TO PITCH: 70 0-254 with 67=1,72=1 long",
        "LFO/AMOUNT TO CUTOFF: 70 0-254 with 67=1,76=1,27=512 long",
        "LFO/AMOUNT TO PULSE WIDTH: 70 0-254 with 67=1,74=1,9=0,11=1 long min 1",
        "LFO/AMOUNT TO AMP: 70 0-254 with 67=1,77=1 long min 1",
        "POLY MOD/FILTER ENV TO PITCH A: 68 0-254 with 65=1,72=1,42=150 long",
        "POLY MOD/OSC B TO PITCH A: 69 0-254 with 66=1,72=1",
        "POLY MOD/OSC B TO CUTOFF: 69 0-254 with 66=1,76=1,27=512",
        "POLY MOD/OSC B TO PULSE WIDTH A: 69 0-254 with 66=1,74=1,9=0,11=1 min 1",
        "OUT/VINTAGE: 57 0-127 long times 5 min 1",
        "UNISON/DETUNE: 60 0-127 with 58=1 long"};
}

Lines prophet12()
{
    /* layer A; LFO 1's destination 30 = low-pass cutoff, 1 = osc 1 pitch; osc shape 18 = white noise */
    Lines v{
        "REST: 1@50 2@127 3@1 4@64 5@0 6@4 7@0 8@0 9@0 11@0 19@50 20@0 21@1 22@64 25@0 26@0 27@0 29@0 38@0 39@0 56@0 57@4 72@0 74@0 80@0 81@0 82@0",
        "REST: 83@0 84@0 90@164 91@0 92@0 93@1 94@0 95@0 96@0 97@127 98@36 100@0 101@0 103@127 104@0 105@0 106@0 107@60 108@127 109@20 110@0",
        "REST: 114@127 115@0 116@0 117@0 118@60 119@0 120@20 121@0 125@127 136@127 147@140 149@0 150@0 151@0 152@0 154@1 155@0 161@0 171@0 181@0",
        "REST: 187@60 189@0 190@0 191@0 195@70 197@0 198@0 199@0 206@0 207@0 214@0 215@0 283@0 284@20 285@1 289@0",
        "ONE VOICE: 283=1 284=0 285=0",
        "OSC 1/SHAPE: 3 0-19 /20 notes 48",
        "OSC 1/SAW, SHAPE MOD: 4 0-127",
        "OSC 1/PULSE WIDTH: 4 0-127 with 3=2 notes 36,60",
        "OSC 1/TRIANGLE, SHAPE MOD: 4 0-127 with 3=3 min 1",
        "OSC 1/SINE, SHAPE MOD: 4 0-127 with 3=4 min 1",
        "OSC 1/WAVES LEFT TO RIGHT: 4 0-127 with 3=5",
        "OSC 1/FM BY OSC 4: 7 0-255 with 3=4",
        "OSC 1/AM BY OSC 4: 8 0-255 with 3=4 min 1",
        "OSC 1/SLOP: 9 0-127 long times 5 min 1",
        "OSC 1/SUB LEVEL: 72 0-127",
        "OSC 1/LEVEL: 2 0-127 keep",
        "OSC 2/LEVEL: 20 0-127 with 19=53",
        "OSC 2/FINE BESIDE OSC 1: 19 0-100 with 20=127 long",
        "NOISE/WHITE LEVEL: 20 0-127 with 2=0,21=18",
        "CHARACTER/AIR: 80 0-127",
        "CHARACTER/GIRTH: 81 0-127",
        "CHARACTER/HACK: 82 0-127",
        "CHARACTER/DECIMATE: 83 0-127",
        "CHARACTER/DRIVE: 84 0-127 notes 36",
        "OUT/DISTORTION: 101 0-127 notes 36",
        "OUT/PAN SPREAD: 100 0-127 times 5 min 1",
        "LOW-PASS/CUTOFF: 90 0-164 notes 36,60 keep",
        "LOW-PASS/CUTOFF, 2-POLE: 90 0-164 with 93=0 notes 36 min 1",
        "LOW-PASS/RESONANCE, HALF OPEN: 91 0-127 with 90=82 notes 36",
        "LOW-PASS/RESONANCE, NEARLY CLOSED: 91 0-127 with 90=50 notes 36",
        "LOW-PASS/CUTOFF, RESONANCE 75 %: 90 0-164 with 91=95 notes 36",
        "LOW-PASS/KEY AMOUNT: 92 0-127 with 90=64 notes 36,72",
        "HIGH-PASS/CUTOFF: 94 0-127 notes 36",
        "HIGH-PASS/RESONANCE: 95 0-127 with 94=64 notes 36",
        "FEEDBACK/AMOUNT: 97 0-254 long",
        "FEEDBACK/TUNING: 98 0-48 with 97=220 long",
        "FILTER ENV/AMOUNT: 114 0-254 with 90=64 notes 36",
        "FILTER ENV/ATTACK: 117 0-127 with 90=40,114=230,119=127 long",
        "FILTER ENV/DECAY: 118 0-127 with 90=40,114=230 long",
        "FILTER ENV/SUSTAIN: 119 0-127 with 90=40,114=230,118=40",
        "FILTER ENV/RELEASE: 120 0-127 with 90=40,114=230,119=127,109=110 tail",
        "AMP ENV/ATTACK: 106 0-127 long",
        "AMP ENV/DECAY: 107 0-127 with 108=0 long",
        "AMP ENV/SUSTAIN: 108 0-127 with 107=40",
        "AMP ENV/RELEASE: 109 0-127 tail",
        "LFO 1/RATE: 147 0-255 with 151=80,155=30,90=82 long",
        "LFO 1/SHAPE: 150 0-7 /8 with 151=80,155=30,90=82 long",
        "LFO 1/AMOUNT TO CUTOFF: 151 0-127 with 155=30,90=82 long",
        "LFO 1/AMOUNT TO PITCH: 151 0-127 with 155=1 long",
        "LFO 1/SLEW: 152 0-127 with 150=3,151=80,155=30,90=82 long min 1",
        "DELAY 1/AMOUNT: 190 0-127 with 191=60 pluck",
        "DELAY 1/TIME: 187 0-255 with 190=90,191=60 pluck",
        "DELAY 1/FEEDBACK: 191 0-127 with 190=90 pluck",
        "UNISON/DETUNE: 284 0-127 with 283=1 long"};
    return v;
}

Lines prophet6()
{
    Lines v{
        "REST: 1@0 2@127 3@127 4@127 6@127 7@0 8@127 9@127 10@0 27@0 29@0 32@0 33@0 45@164 46@0 47@0 48@0 49@0 50@0 51@0 52@0 63@0 64@0 66@127 67@0",
        "REST: 68@38 69@127 70@13 71@0 77@127 78@0 79@38 80@0 81@13 82@127 88@127 89@0 90@0 91@0 93@0 94@0 95@0 96@0 97@0 98@0 119@0 120@64 121@80",
        "REST: 122@64 123@0 127@0 128@0 129@80 130@64 131@0 135@0 143@127 144@127 145@0 146@0 147@0 148@0 149@0 156@0 157@6 160@0",
        "ONE VOICE: 156=1 157=0",
        "OSC 1/SHAPE: 3 0-254 notes 36,60",
        "OSC 1/PULSE WIDTH: 4 0-255 with 3=254 notes 36,60",
        "OSC 1/LEVEL: 2 0-127 keep",
        "OSC 1/SUB LEVEL: 27 0-127",
        "OSC 2/SHAPE: 8 0-254 with 2=0,7=127",
        "OSC 2/LEVEL: 7 0-127 with 6=133",
        "OSC 2/FINE BESIDE OSC 1: 6 60-194 with 7=127 long",
        "NOISE/LEVEL: 32 0-127 with 2=0",
        "OUT/SLOP: 33 0-127 long times 5 min 1",
        "OUT/DISTORTION: 64 0-127 notes 36",
        "OUT/PAN SPREAD: 63 0-127 times 5 min 1",
        "LOW-PASS/CUTOFF: 45 0-164 notes 36,60 keep",
        "LOW-PASS/RESONANCE, HALF OPEN: 46 0-255 with 45=82 notes 36",
        "LOW-PASS/RESONANCE, NEARLY CLOSED: 46 0-255 with 45=50 notes 36",
        "LOW-PASS/CUTOFF, RESONANCE 75 %: 45 0-164 with 46=191 notes 36",
        "LOW-PASS/KEY AMOUNT: 47 0-2 /3 with 45=64 notes 72",
        "HIGH-PASS/CUTOFF: 49 0-164 notes 36",
        "HIGH-PASS/RESONANCE: 50 0-255 with 49=82 notes 36",
        "FILTER ENV/LOW-PASS AMOUNT: 77 0-254 with 45=64 notes 36",
        "FILTER ENV/HIGH-PASS AMOUNT: 82 0-254 with 49=64 notes 36 min 1",
        "FILTER ENV/ATTACK: 78 0-127 with 45=40,77=230,80=127 long",
        "FILTER ENV/DECAY: 79 0-127 with 45=40,77=230 long",
        "FILTER ENV/SUSTAIN: 80 0-127 with 45=40,77=230,79=40",
        "FILTER ENV/RELEASE: 81 0-127 with 45=40,77=230,80=127,70=110 tail",
        "AMP ENV/ATTACK: 67 0-127 long",
        "AMP ENV/DECAY: 68 0-127 with 69=0 long",
        "AMP ENV/SUSTAIN: 69 0-127 with 68=40",
        "AMP ENV/RELEASE: 70 0-127 tail",
        "LFO/RATE: 88 0-254 with 89=160,97=1,45=82 long",
        "LFO/SHAPE: 90 0-4 /5 with 89=160,97=1,45=82 long",
        "LFO/AMOUNT TO CUTOFF: 89 0-255 with 97=1,45=82 long",
        "LFO/AMOUNT TO PITCH: 89 0-255 with 93=1 long",
        "LFO/AMOUNT TO PULSE WIDTH: 89 0-255 with 95=1,3=254 long min 1",
        "POLY MOD/FILTER ENV TO PITCH 1: 143 0-254 with 145=1,79=70 long",
        "POLY MOD/OSC 2 TO PITCH 1: 144 0-254 with 145=1",
        "POLY MOD/OSC 2 TO CUTOFF: 144 0-254 with 148=1,45=82",
        "POLY MOD/OSC 2 TO SHAPE 1: 144 0-254 with 146=1 min 1",
        "FX A/TYPE: 119 0-5 /6 with 135=1 pluck",
        "FX B/TYPE: 127 0-9 /10 with 135=1,128=64 pluck"};
    effects(v, "FX B", 9, 1, 127, 128, 129, 255, 130, 127, "135=1");
    return v;
}

Lines rev2()
{
    /* layer A; LFO 1's destination 11 = cutoff, 1 = osc 1 pitch */
    Lines v{
        "REST: 2@1 6@50 7@1 10@0 12@0 13@0 14@0 15@164 16@0 17@0 18@0 19@1 20@127 21@0 22@0 23@0 24@38 25@0 26@13 28@0 30@127 31@0 32@0 33@0 34@38",
        "REST: 35@127 36@13 37@75 38@0 39@0 40@0 41@0 44@0 49@0 54@0 57@0 58@127 102@50 103@50 110@0 111@0 153@0 154@0 155@64 156@60 157@60 158@0",
        "REST: 167@4 168@0 169@15 172@0",
        "ONE VOICE: 167=0 168=1 169=0",
        "OSC 1/SHAPE: 2 0-4 /5 notes 48",
        "OSC 1/SAW, SHAPE MOD: 102 0-99",
        "OSC 1/PULSE WIDTH: 102 0-99 with 2=4 notes 36,60",
        "OSC 1/TRIANGLE, SHAPE MOD: 102 0-99 with 2=3 min 1",
        "OSC 1/SUB LEVEL: 110 0-127",
        "OSC 1/SLOP: 12 0-127 long times 5 min 1",
        "MIXER/OSC 1 TO OSC 2: 13 0-127 with 6=53",
        "OSC 2/FINE BESIDE OSC 1: 6 0-100 with 13=64 long",
        "NOISE/LEVEL: 14 0-127 with 2=0",
        "FILTER/CUTOFF: 15 0-164 notes 36,60 keep",
        "FILTER/CUTOFF, 2-POLE: 15 0-164 with 19=0 notes 36",
        "FILTER/RESONANCE, HALF OPEN: 16 0-127 with 15=82 notes 36",
        "FILTER/RESONANCE, NEARLY CLOSED: 16 0-127 with 15=50 notes 36",
        "FILTER/CUTOFF, RESONANCE 75 %: 15 0-164 with 16=95 notes 36",
        "FILTER/KEY AMOUNT: 17 0-127 with 15=64 notes 36,72",
        "FILTER/AUDIO MOD: 18 0-127 with 15=82",
        "FILTER ENV/AMOUNT: 20 0-254 with 15=64 notes 36",
        "FILTER ENV/ATTACK: 23 0-127 with 15=40,20=230,25=127 long",
        "FILTER ENV/DECAY: 24 0-127 with 15=40,20=230 long",
        "FILTER ENV/SUSTAIN: 25 0-127 with 15=40,20=230,24=40",
        "FILTER ENV/RELEASE: 26 0-127 with 15=40,20=230,25=127,36=110 tail",
        "AMP ENV/ATTACK: 33 0-127 long",
        "AMP ENV/DECAY: 34 0-127 with 35=0 long",
        "AMP ENV/SUSTAIN: 35 0-127 with 34=40",
        "AMP ENV/RELEASE: 36 0-127 tail",
        "LFO 1/RATE: 37 0-150 with 39=80,40=11,15=82 long",
        "LFO 1/SHAPE: 38 0-4 /5 with 39=80,40=11,15=82 long",
        "LFO 1/AMOUNT TO CUTOFF: 39 0-127 with 40=11,15=82 long",
        "LFO 1/AMOUNT TO PITCH: 39 0-127 with 40=1 long",
        "OUT/PAN SPREAD: 28 0-127 times 5 min 1",
        "UNISON/DETUNE: 167 0-16 with 168=1 long",
        "FX/TYPE: 154 0-13 /14 with 153=1 pluck"};
    effects(v, "FX", 13, 0, 154, 155, 156, 255, 157, 127, "153=1");
    return v;
}

Lines prophet5()
{
    Lines v{
        "CC:",
        "REST: 14@0 15@1 20@0 21@60 22@60 23@0 24@0 25@1 26@0 27@120 28@0 29@0 30@1 31@0 35@0 41@0 46@60 47@0 52@0 53@0 54@0 55@0 56@0 57@0 58@0",
        "REST: 59@0 60@0 61@0 62@0 63@0 73@120 85@0 89@0 90@0 102@0 103@0 104@0 105@36 106@36 107@0 108@120 109@12 110@12 112@0 113@10 114@2 116@0 117@0 118@1 119@0",
        "ONE VOICE: 112=1 113=1 114=0",
        "OSC A/SAW AND SQUARE: 20 0-1 /2",
        "OSC A/PULSE WIDTH: 21 0-120 with 15=0,20=1 notes 36,60",
        "OSC A/LEVEL: 27 0-120 keep",
        "OSC B/TRIANGLE: 52 0-1 /2 with 27=0,28=120",
        "OSC B/PULSE WIDTH: 22 0-120 with 27=0,28=120,30=0,116=1",
        "OSC B/LEVEL: 28 0-120 with 14=6",
        "OSC B/FINE BESIDE OSC A: 14 0-127 with 28=120 long",
        "NOISE/LEVEL: 29 0-120 with 27=0"};
    for (const char *rev : {"0", "1"}) {   /* (both filters: Rev 1/2 and Rev 3) */
        const std::string n = std::string("FILTER ") + (rev[0] == '0' ? "A" : "B"), w = std::string(" with 41=") + rev;
        v.push_back(n + "/CUTOFF: 73 0-120" + w + " notes 36,60 keep");
        v.push_back(n + "/RESONANCE, HALF OPEN: 31 0-120" + w + ",73=60 notes 36");
        v.push_back(n + "/RESONANCE, NEARLY CLOSED: 31 0-120" + w + ",73=36 notes 36");
        v.push_back(n + "/CUTOFF, RESONANCE 75 %: 73 0-120" + w + ",31=90 notes 36");
        v.push_back(n + "/ENV AMOUNT: 89 0-120" + w + ",73=40 notes 36");
        v.push_back(n + "/ENV ATTACK: 103 0-120" + w + ",73=24,89=80,107=120 long");
        v.push_back(n + "/ENV DECAY: 105 0-120" + w + ",73=24,89=80 long");
    }
    for (const char *l : {
             "FILTER A/KEYBOARD: 35 0-2 /3 with 73=48 notes 72",
             "FILTER ENV/SUSTAIN: 107 0-120 with 73=24,89=80,105=36",
             "FILTER ENV/RELEASE: 109 0-120 with 73=24,89=80,107=120,110=100 tail",
             "AMP ENV/ATTACK: 104 0-120 long",
             "AMP ENV/DECAY: 106 0-120 with 108=0 long",
             "AMP ENV/SUSTAIN: 108 0-120 with 106=36",
             "AMP ENV/RELEASE: 110 0-120 tail",
             "LFO/RATE: 46 0-120 with 47=60,58=1,73=60 long",
             "LFO/AMOUNT TO CUTOFF: 47 0-120 with 58=1,73=60 long",
             "LFO/AMOUNT TO PITCH: 47 0-120 with 54=1 long",
             "LFO/SAW: 117 0-1 /2 with 118=0,47=60,58=1,73=60 long min 1",
             "LFO/SQUARE: 119 0-1 /2 with 118=0,47=60,58=1,73=60 long min 1",
             "LFO/SOURCE MIX TO NOISE: 53 0-120 with 47=60,58=1,73=60 long min 1",
             "POLY MOD/FILTER ENV TO PITCH A: 59 0-127 with 61=1,105=60 long",
             "POLY MOD/OSC B TO PITCH A: 60 0-120 with 61=1",
             "POLY MOD/OSC B TO CUTOFF: 60 0-120 with 63=1,73=60",
             "POLY MOD/OSC B TO PULSE WIDTH A: 60 0-120 with 62=1,15=0,20=1 min 1",
             "OUT/VINTAGE: 85 0-127 long times 5 min 1",
             "UNISON/DETUNE: 114 0-7 /8 with 112=1 long"})
        v.push_back(l);
    return v;
}

std::string trimmed(const std::string &s)
{
    const auto a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
std::vector<std::string> split(const std::string &s, char c)
{
    std::vector<std::string> v;
    std::string t;
    for (char x : s) {
        if (x == c) {
            if (!t.empty())
                v.push_back(t);
            t.clear();
        } else
            t += x;
    }
    if (!t.empty())
        v.push_back(t);
    return v;
}
bool isNumber(const std::string &s) { return !s.empty() && s.size() < 6 && s.find_first_not_of("0123456789") == std::string::npos; }
} // namespace

std::vector<std::string> builtInPanel(const std::string &n)
{
    if (n == "SEQUENTIAL TAKE 5") return take5();
    if (n == "SEQUENTIAL FOURM") return fourm();
    if (n == "SEQUENTIAL PROPHET 12") return prophet12();
    if (n == "SEQUENTIAL PROPHET 6") return prophet6();
    if (n == "PROPHET REV2") return rev2();
    if (n == "SEQUENTIAL PROPHET-5 / PROPHET-10") return prophet5();
    return {};
}

std::string parsePanel(const std::vector<std::string> &lines, Panel &p)
{
    p = {};
    int kind = K_NRPN;
    auto stateOf = [&](int number) {
        for (size_t i = 0; i < p.state.size(); ++i)
            if (p.state[i].number == number)
                return (int)i;
        return -1;
    };
    /* where everything rests first: the knobs' lines may come in any order */
    for (int pass = 0; pass < 2; ++pass)
        for (auto &raw : lines) {
            const auto line = trimmed(raw);
            if (line.empty())
                continue;
            const auto colon = line.find(':');
            if (colon == std::string::npos)
                return "no ':' in: " + line;
            const auto head = trimmed(line.substr(0, colon));
            const auto words = split(line.substr(colon + 1), ' ');
            if (head == "CC") {
                kind = K_CC;
                continue;
            }
            if (head == "REST") {
                if (pass == 0)
                    for (auto &w : words) {
                        const auto q = split(w, '@');
                        if (q.size() != 2 || !isNumber(q[0]) || !isNumber(q[1]) || stateOf(std::stoi(q[0])) >= 0)
                            return "not a rest value (or twice): " + w;
                        p.state.push_back({kind, std::stoi(q[0]), std::stoi(q[1]), {}});
                    }
                continue;
            }
            if (pass == 0)
                continue;
            if (head == "DATA") {
                for (auto &w : words) {
                    const auto q = split(w, '=');
                    const auto b = q.size() == 2 ? split(q[1], '+') : std::vector<std::string>();
                    const int st = q.size() == 2 && isNumber(q[0]) ? stateOf(std::stoi(q[0])) : -1;
                    if (st < 0 || b.empty() || b.size() > 2 || !isNumber(b[0]) || !isNumber(b.back()))
                        return "not a place in the data: " + w;
                    p.state[(size_t)st].byteLo = std::stoi(b[0]);
                    p.state[(size_t)st].byteHi = b.size() == 2 ? std::stoi(b[1]) : -1;
                }
                continue;
            }
            if (head == "ONE VOICE") {
                for (auto &w : words) {
                    const auto q = split(w, '=');
                    const int st = q.size() == 2 && isNumber(q[0]) && isNumber(q[1]) ? stateOf(std::stoi(q[0])) : -1;
                    if (st < 0)
                        return "no rest value for " + w + " in ONE VOICE";
                    p.oneVoice.push_back({st, std::stoi(q[1])});
                }
                continue;
            }
            PanelKnob k;
            const auto slash = head.find('/');
            k.section = slash == std::string::npos ? std::string() : head.substr(0, slash);
            k.name = slash == std::string::npos ? head : head.substr(slash + 1);
            k.notes = {48};
            for (size_t i = 0; i < words.size(); ++i) {
                const auto &w = words[i];
                const bool more = i + 1 < words.size();
                if (i == 0) {
                    if (!isNumber(w) || (k.state = stateOf(std::stoi(w))) < 0)
                        return "no rest value for its number: " + line;
                } else if (i == 1) {
                    const auto q = split(w, '-');
                    if (q.size() != 2 || !isNumber(q[0]) || !isNumber(q[1]))
                        return "no range: " + line;
                    k.lo = std::stoi(q[0]), k.hi = std::stoi(q[1]);
                    if (k.hi <= k.lo || k.hi > (kind == K_CC ? 127 : 16383))
                        return "a wrong range: " + line;
                } else if (w[0] == '/' && isNumber(w.substr(1)))
                    k.steps = std::stoi(w.substr(1));
                else if (w == "with" && more) {
                    for (auto &x : split(words[++i], ',')) {
                        const auto q = split(x, '=');
                        const int st = q.size() == 2 && isNumber(q[0]) && isNumber(q[1]) ? stateOf(std::stoi(q[0])) : -1;
                        if (st < 0 || st == k.state)
                            return "no rest value for " + x + " in: " + line;
                        k.with.push_back({st, std::stoi(q[1])});
                    }
                } else if (w == "notes" && more) {
                    k.notes.clear();
                    for (auto &x : split(words[++i], ','))
                        if (isNumber(x) && std::stoi(x) < 128)
                            k.notes.push_back(std::stoi(x));
                    if (k.notes.empty())
                        return "no notes: " + line;
                } else if (w == "min" && more && isNumber(words[i + 1]))
                    k.minDetail = std::stoi(words[++i]);
                else if (w == "times" && more && isNumber(words[i + 1]))
                    k.times = std::clamp(std::stoi(words[++i]), 1, 16);
                else if (w == "pluck")
                    k.play = PLAY_PLUCK;
                else if (w == "long")
                    k.play = PLAY_LONG;
                else if (w == "tail")
                    k.play = PLAY_TAIL;
                else if (w == "soft")
                    k.soft = true;
                else if (w == "keep")
                    k.keep = true;
                else
                    return "not understood (" + w + "): " + line;
            }
            if (k.hi <= k.lo)
                return "no range: " + line;
            if (k.steps > 1 && k.hi - k.lo + 1 != k.steps)
                return "its range is not its number of values: " + line;
            if (p.state[(size_t)k.state].name.empty())
                p.state[(size_t)k.state].name = k.section + " " + k.name;
            p.knobs.push_back(std::move(k));
        }
    return {};
}
} // namespace cc
