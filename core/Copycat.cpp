/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
#include "Copycat.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cctype>
#include <cstdio>

namespace cc
{
namespace
{
constexpr float PI = 3.14159265358979f;
float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
float toDb(double p) { return p > 1.0e-14 ? (float)(10.0 * std::log10(p)) : -140.0f; }   /* (from power) */
float ampDb(double a) { return a > 1.0e-7 ? (float)(20.0 * std::log10(a)) : -140.0f; }
std::vector<float> spread(int n)
{
    std::vector<float> v;
    if (n <= 1)
        return {1.0f};
    for (int i = 0; i < n; ++i)
        v.push_back((float)i / (float)(n - 1));
    return v;
}
/* (detail -1: a knob turned by hand - five steps at most) */
int pick(int detail, int q, int n, int f) { return detail < 0 ? std::min(q, 5) : (detail == D_QUICK ? q : (detail == D_FINE ? f : n)); }
} // namespace

/* ======================================================================================== the device === */
const char *roleName(int r)
{
    static const char *n[kRoles] = {"WAVE", "NOISE", "CUTOFF", "RESONANCE", "KEY TRACK", "FILTER ENV AMOUNT", "FILTER ATTACK", "FILTER DECAY",
                                    "FILTER SUSTAIN", "FILTER RELEASE", "AMP ATTACK", "AMP DECAY", "AMP SUSTAIN", "AMP RELEASE", "LFO RATE", "LFO AMOUNT",
                                    "DRIVE"};
    return r >= 0 && r < kRoles ? n[r] : "?";
}
const char *roleKey(int r)
{
    static const char *n[kRoles] = {"wave", "noise", "cutoff", "resonance", "keytrack", "fenv_amount", "fenv_attack", "fenv_decay", "fenv_sustain",
                                    "fenv_release", "amp_attack", "amp_decay", "amp_sustain", "amp_release", "lfo_rate", "lfo_amount", "drive"};
    return r >= 0 && r < kRoles ? n[r] : "?";
}
const char *kindName(int k)
{
    static const char *n[4] = {"-", "CC", "NRPN", "BY HAND"};
    return k >= 0 && k < 4 ? n[k] : "?";
}

int Control::raw(float v) const { return lo + (int)std::lround(clamp01(v) * (float)(hi - lo)); }

int Device::sawIndex() const
{
    for (size_t i = 0; i < waves.size(); ++i) {
        std::string n = waves[i].name;
        for (auto &c : n)
            c = (char)std::toupper((unsigned char)c);
        if (n.find("SAW") != std::string::npos && n.find("TRI") == std::string::npos)
            return (int)i;
    }
    for (size_t i = 0; i < waves.size(); ++i) {
        std::string n = waves[i].name;
        for (auto &c : n)
            c = (char)std::toupper((unsigned char)c);
        if (n != "OFF")
            return (int)i;
    }
    return 0;
}

namespace
{
int offIndex(const Device &d)
{
    for (size_t i = 0; i < d.waves.size(); ++i) {
        std::string n = d.waves[i].name;
        for (auto &c : n)
            c = (char)std::toupper((unsigned char)c);
        if (n == "OFF")
            return (int)i;
    }
    return -1;
}
Control ccCtl(int n, float base = 0.0f) { Control c; c.kind = K_CC; c.number = n; c.lo = 0; c.hi = 127; c.base = base; return c; }
Control nrpn(int n, int hi, float base = 0.0f, bool bip = false)
{
    Control c;
    c.kind = K_NRPN;
    c.number = n;
    c.lo = 0;
    c.hi = hi;
    c.base = base;
    c.bipolar = bip;
    return c;
}
} // namespace

std::vector<Device> builtInDevices()
{
    std::vector<Device> v;
    {
        /* the GM2 "sound controllers": many synths take these (Roland, Korg, Novation, Behringer, Arturia ...) */
        Device d;
        d.name = "GENERIC CC";
        d.notes = "The standard sound controllers: CC 74 cutoff, 71 resonance, 73 attack, 75 decay, 72 release, 76 / 77 vibrato. "
                  "Check them against your synth's manual, or teach each one with LEARN.";
        d.ctl[R_CUTOFF] = ccCtl(74, 1.0f);
        d.ctl[R_RESO] = ccCtl(71, 0.0f);
        d.ctl[R_AMP_A] = ccCtl(73, 0.0f);
        d.ctl[R_AMP_D] = ccCtl(75, 0.5f);
        d.ctl[R_AMP_R] = ccCtl(72, 0.1f);
        d.ctl[R_LFO_RATE] = ccCtl(76, 0.5f);
        d.ctl[R_LFO_AMT] = ccCtl(77, 0.0f);
        v.push_back(d);
    }
    {
        /* the Sequential Prophet Rev2: its program parameters as NRPN (the User's Guide's table), layer A */
        Device d;
        d.name = "PROPHET REV2";
        d.notes = "On the Rev2: GLOBALS > MIDI Param Rcv: NRPN (or ALL), and its MIDI channel. Start from a basic program "
                  "(effects off, the mod matrix empty, Layer A). C0PYC4T sets osc 1 only, LFO 1 to osc pitch, the filter 4-pole.";
        d.waves = {{"OFF", 0}, {"SAW", 1}, {"SAW+TRI", 2}, {"TRIANGLE", 3}, {"PULSE", 4}};
        d.ctl[R_WAVE] = nrpn(2, 4, 1.0f);
        d.ctl[R_NOISE] = nrpn(14, 127, 0.0f);
        d.ctl[R_CUTOFF] = nrpn(15, 164, 1.0f);
        d.ctl[R_RESO] = nrpn(16, 127, 0.0f);
        d.ctl[R_KEYTRACK] = nrpn(17, 127, 0.0f);
        d.ctl[R_FENV_AMT] = nrpn(20, 254, 0.5f, true);
        d.ctl[R_FENV_A] = nrpn(23, 127, 0.0f);
        d.ctl[R_FENV_D] = nrpn(24, 127, 0.3f);
        d.ctl[R_FENV_S] = nrpn(25, 127, 0.0f);
        d.ctl[R_FENV_R] = nrpn(26, 127, 0.1f);
        d.ctl[R_AMP_A] = nrpn(33, 127, 0.0f);
        d.ctl[R_AMP_D] = nrpn(34, 127, 0.3f);
        d.ctl[R_AMP_S] = nrpn(35, 127, 1.0f);
        d.ctl[R_AMP_R] = nrpn(36, 127, 0.1f);
        d.ctl[R_LFO_RATE] = nrpn(37, 150, 0.5f);
        d.ctl[R_LFO_AMT] = nrpn(39, 127, 0.0f);
        d.fixed = {{K_NRPN, 13, 0, "OSC MIX: OSC 1"},        {K_NRPN, 3, 0, "OSC 1 GLIDE: 0"},     {K_NRPN, 19, 1, "FILTER: 4-POLE"},
                   {K_NRPN, 21, 0, "FILTER ENV VEL: 0"},     {K_NRPN, 22, 0, "FILTER ENV DELAY: 0"}, {K_NRPN, 30, 127, "VCA ENV AMOUNT: 127"},
                   {K_NRPN, 32, 0, "VCA ENV DELAY: 0"},      {K_NRPN, 38, 0, "LFO 1 SHAPE: TRIANGLE"}, {K_NRPN, 40, 1, "LFO 1 DEST: OSC 1 FREQ"},
                   {K_NRPN, 41, 0, "LFO 1 CLOCK SYNC: OFF"}, {K_NRPN, 57, 0, "ENV 3 DEST: OFF"}};
        v.push_back(d);
    }
    {
        /* the Sequential Take 5 as NRPN (Take 5 MIDI Implementation 1.2, the dump layout from F1VE); env 1 = filter,
         * env 2 = amp. Tried on a Take 5: its CCs are too coarse (the bipolar amounts have no exact centre, CC 43 turned
         * the noise up, the cutoff did not follow), so NRPN. Env 1 and LFO amounts: 0..254/255, 127 = none */
        Device d;
        d.name = "SEQUENTIAL TAKE 5";
        d.notes = "On the Take 5: Settings > MIDI Param Rcv: NRPN, and its MIDI channel. Start from the INIT program (noise at 0). "
                  "LFO 1's destination: osc fine (hold LFO 1 dest, move an osc's fine knob).";
        /* (0-254 / 255 in the synth's own data, not 0-127 as in its manual; its INIT is a saw at 84, a third of the way) */
        d.waves = {{"SINE", 0}, {"SAW", 84}, {"SQUARE", 169}, {"PULSE", 220}};
        d.ctl[R_WAVE] = nrpn(10, 254, 1.0f);
        d.ctl[R_CUTOFF] = nrpn(29, 1023, 1.0f);
        d.ctl[R_RESO] = nrpn(31, 255, 0.0f);
        d.ctl[R_KEYTRACK] = nrpn(33, 127, 0.0f);
        d.ctl[R_DRIVE] = nrpn(32, 127, 0.0f);
        d.ctl[R_FENV_AMT] = nrpn(46, 254, 0.5f, true);
        d.ctl[R_FENV_A] = nrpn(42, 127, 0.0f);
        d.ctl[R_FENV_D] = nrpn(43, 127, 0.5f);
        d.ctl[R_FENV_S] = nrpn(44, 127, 1.0f);
        d.ctl[R_FENV_R] = nrpn(45, 127, 0.1f);
        d.ctl[R_AMP_A] = nrpn(49, 127, 0.0f);
        d.ctl[R_AMP_D] = nrpn(50, 127, 0.5f);
        d.ctl[R_AMP_S] = nrpn(51, 127, 1.0f);
        d.ctl[R_AMP_R] = nrpn(52, 127, 0.1f);
        d.ctl[R_LFO_RATE] = nrpn(61, 255, 0.0f);
        d.ctl[R_LFO_AMT] = nrpn(62, 255, 0.0f);
        d.ctl[R_LFO_AMT].lo = 127; // 127 = none, the test turns it up from there
        d.fixed = {{K_NRPN, 36, 127, "OSC 1 LEVEL: FULL"}, {K_NRPN, 37, 0, "OSC 2: OFF"},          {K_NRPN, 38, 0, "SUB: OFF"},
                   {K_NRPN, 4, 0, "GLIDE: OFF"},          {K_NRPN, 56, 0, "UNISON: OFF"},        {K_NRPN, 163, 0, "ARP: OFF"},
                   {K_NRPN, 16, 0, "FX: OFF"},            {K_NRPN, 23, 0, "REVERB: OFF"},        {K_NRPN, 34, 0, "VINTAGE: 0"},
                   {K_NRPN, 47, 0, "ENV 1 VELOCITY: OFF"}, {K_NRPN, 54, 0, "ENV 2 VELOCITY: OFF"}, {K_NRPN, 53, 127, "ENV 2 (AMP) AMOUNT: FULL"},
                   {K_NRPN, 69, 127, "LFO 2 AMOUNT: NONE"}, {K_NRPN, 64, 0, "LFO 1 CLOCK SYNC: OFF"}};
        d.mute = {{K_NRPN, 36, 0, "OSC 1 LEVEL: 0"}};
        v.push_back(d);
    }
    {
        /* the Sequential Prophet-6 as NRPN (Operation Manual, NRPN table). LFO initial amount 0..255 (0 = none), its
         * destination osc 1 freq; the filter env amount 0..254 (127 = none); the LPF key amount 0..2 (off, half, full) */
        Device d;
        d.name = "SEQUENTIAL PROPHET 6";
        d.notes = "On the Prophet-6: GLOBALS > MIDI Param Rcv: NRPN, and its MIDI channel. Start from a basic program. "
                  "MAP CHECK first.";
        d.waves = {{"TRIANGLE", 0}, {"SAW", 127}, {"SQUARE", 254}};
        d.ctl[R_WAVE] = nrpn(3, 254, 1.0f);
        d.ctl[R_NOISE] = nrpn(32, 127, 0.0f);
        d.ctl[R_CUTOFF] = nrpn(45, 164, 1.0f);
        d.ctl[R_RESO] = nrpn(46, 255, 0.0f);
        d.ctl[R_KEYTRACK] = nrpn(47, 2, 0.0f);
        d.ctl[R_DRIVE] = nrpn(64, 127, 0.0f);
        d.ctl[R_FENV_AMT] = nrpn(77, 254, 0.5f, true);
        d.ctl[R_FENV_A] = nrpn(78, 127, 0.0f);
        d.ctl[R_FENV_D] = nrpn(79, 127, 0.3f);
        d.ctl[R_FENV_S] = nrpn(80, 127, 0.0f);
        d.ctl[R_FENV_R] = nrpn(81, 127, 0.1f);
        d.ctl[R_AMP_A] = nrpn(67, 127, 0.0f);
        d.ctl[R_AMP_D] = nrpn(68, 127, 0.3f);
        d.ctl[R_AMP_S] = nrpn(69, 127, 1.0f);
        d.ctl[R_AMP_R] = nrpn(70, 127, 0.1f);
        d.ctl[R_LFO_RATE] = nrpn(88, 254, 0.5f);
        d.ctl[R_LFO_AMT] = nrpn(89, 255, 0.0f);
        d.fixed = {{K_NRPN, 2, 127, "OSC 1 LEVEL: FULL"},     {K_NRPN, 7, 0, "OSC 2 LEVEL: 0"},        {K_NRPN, 27, 0, "SUB: 0"},
                   {K_NRPN, 49, 0, "HIGH-PASS: OPEN"},       {K_NRPN, 48, 0, "LPF VELOCITY: OFF"},    {K_NRPN, 71, 0, "VCA VELOCITY: OFF"},
                   {K_NRPN, 66, 127, "VCA ENV AMOUNT: FULL"}, {K_NRPN, 90, 0, "LFO SHAPE: FIRST"},     {K_NRPN, 91, 0, "LFO SYNC: OFF"},
                   {K_NRPN, 93, 1, "LFO > FREQ 1: ON"},      {K_NRPN, 94, 0, "LFO > FREQ 2: OFF"},    {K_NRPN, 95, 0, "LFO > PW: OFF"},
                   {K_NRPN, 96, 0, "LFO > AMP: OFF"},        {K_NRPN, 97, 0, "LFO > LPF: OFF"},       {K_NRPN, 98, 0, "LFO > HPF: OFF"},
                   {K_NRPN, 29, 0, "GLIDE: OFF"},            {K_NRPN, 156, 0, "UNISON: OFF"},         {K_NRPN, 135, 0, "FX: OFF"},
                   {K_NRPN, 33, 0, "SLOP: 0"},               {K_NRPN, 143, 127, "POLYMOD FENV: NONE"}, {K_NRPN, 144, 127, "POLYMOD OSC 2: NONE"}};
        v.push_back(d);
    }
    {
        /* the Alesis Andromeda A6: its parameters as NRPN, number = parent * 128 + child (the A6 SysEx spec's
         * parameter chart). Env 2 = filter, env 3 = amp. Not tried on an A6 yet: MAP CHECK tells, LEARN fixes */
        Device d;
        d.name = "ALESIS ANDROMEDA A6";
        d.notes = "On the A6: GLOBAL > MIDI: NRPN receive on, and its MIDI channel. Start from an init program: osc 1 only, "
                  "filter 2 open, effects off. LFO 1 to osc 1 pitch and its depth by hand. Not tried on an A6 yet: MAP CHECK "
                  "first, then LEARN ALL (turn each knob) for what it flags.";
        auto a6 = [](int parent, int child, float base) { return nrpn(parent * 128 + child, 16383, base); };
        d.ctl[R_NOISE] = a6(17, 7, 0.0f);
        d.ctl[R_CUTOFF] = a6(18, 0, 1.0f);
        d.ctl[R_RESO] = a6(18, 1, 0.0f);
        d.ctl[R_KEYTRACK] = a6(18, 2, 0.0f);
        d.ctl[R_FENV_AMT] = a6(18, 3, 0.0f);
        d.ctl[R_FENV_A] = a6(22, 1, 0.0f);
        d.ctl[R_FENV_D] = a6(22, 2, 0.3f);
        d.ctl[R_FENV_S] = a6(22, 8, 0.0f);
        d.ctl[R_FENV_R] = a6(22, 4, 0.1f);
        d.ctl[R_AMP_A] = a6(23, 1, 0.0f);
        d.ctl[R_AMP_D] = a6(23, 2, 0.3f);
        d.ctl[R_AMP_S] = a6(23, 8, 1.0f);
        d.ctl[R_AMP_R] = a6(23, 4, 0.1f);
        d.ctl[R_LFO_RATE] = a6(8, 10, 0.5f);
        d.ctl[R_LFO_AMT].kind = K_MANUAL;
        d.fixed = {{K_NRPN, 17 * 128 + 0, 16383, "OSC 1 LEVEL: FULL"}, {K_NRPN, 17 * 128 + 1, 0, "OSC 2 LEVEL: 0"}};
        v.push_back(d);
    }
    {
        /* the Moog Matriarch: its knobs take no MIDI (only notes, bend, mod wheel, aftertouch), so BY HAND; the LFO
         * depth through the mod wheel (CC 1 drives the modulation section) */
        Device d;
        d.name = "MOOG MATRIARCH";
        d.notes = "The Matriarch's knobs take no MIDI: C0PYC4T says which knob to turn, then GO. Set it up: osc 1 saw, "
                  "osc 2-4 off in the mixer, noise 0, delay mix 0, paraphony mono (Globals), filters low-pass. "
                  "Modulation: triangle, pitch amount about halfway; C0PYC4T moves the mod wheel.";
        for (int r : {R_CUTOFF, R_RESO, R_KEYTRACK, R_FENV_AMT, R_FENV_A, R_FENV_D, R_FENV_S, R_FENV_R, R_AMP_A, R_AMP_D, R_AMP_S,
                      R_AMP_R, R_LFO_RATE}) {
            d.ctl[(size_t)r].kind = K_MANUAL;
            d.ctl[(size_t)r].base = 0.5f;
        }
        d.ctl[R_CUTOFF].base = 1.0f;
        d.ctl[R_RESO].base = d.ctl[R_KEYTRACK].base = d.ctl[R_FENV_AMT].base = d.ctl[R_FENV_A].base = d.ctl[R_AMP_A].base = 0.0f;
        d.ctl[R_AMP_S].base = 1.0f;
        d.ctl[R_LFO_AMT] = ccCtl(1, 0.0f);
        v.push_back(d);
    }
    {
        /* the Vermona PERfourMER MKII: four analogue mono voices, no patch memory, its knobs take no MIDI (only notes,
         * bend, mod wheel, aftertouch, velocity, clock), so every knob BY HAND. One ADSR per voice drives VCF and VCA
         * (VCA MODE EG), so the envelope is measured as AMP; the filter envelope's depth is not a test of its own. The
         * four voices differ: in M1 every voice on its own MIDI channel, one run per channel shows how. */
        Device d;
        d.name = "VERMONA PERFOURMER MKII";
        d.notes = "The PERfourMER's knobs take no MIDI: C0PYC4T says which knob to turn, then GO. Play mode M1, voice 1 on "
                  "its own MIDI channel (MIDI CH, TRIG), the other voices' VOLUME down. Voice 1: OCTAVE 8', GLIDE 0, "
                  "EG INT (VCO) at the middle, TUNE at the middle, SYNC off; VCF EG INT 0, LFO INT 0, TRACK 50 %; "
                  "VCA MODE EG, PAN at the middle; velocity, mod wheel, aftertouch and bend off. Then the other voices "
                  "the same way on their channels (WAVES and DRIFT are enough): no two voices sound alike.";
        d.waves = {{"SINE", 0}, {"TRIANGLE", 1}, {"SQUARE", 2}, {"SAW", 3}};
        for (int r : {R_WAVE, R_CUTOFF, R_RESO, R_KEYTRACK, R_AMP_A, R_AMP_D, R_AMP_S, R_AMP_R, R_LFO_RATE, R_LFO_AMT}) {
            d.ctl[(size_t)r].kind = K_MANUAL;
            d.ctl[(size_t)r].base = 0.5f;
        }
        d.ctl[R_WAVE].base = 3.0f;                     /* (SAW) */
        d.ctl[R_CUTOFF].base = 1.0f;
        d.ctl[R_RESO].base = d.ctl[R_AMP_A].base = d.ctl[R_LFO_AMT].base = 0.0f;
        d.ctl[R_AMP_S].base = 1.0f;
        d.ctl[R_AMP_R].base = 0.1f;
        v.push_back(d);
    }
    {
        /* the Moog Subsequent 37 as CC (its manual's CC table, the 7-bit MSBs). The filter EG amount is bipolar (64 = none);
         * the wheel goes full up and Mod 1's pitch amount (CC 4) is the LFO depth. All Mod amounts are bipolar
         * (CC 64 = none, 0 = full negative: sending 0 turned the LFO full on, upside down);
         * Mod 1 to the filter, its PGM amount and Mod 2 go to 0, or the full wheel lets an init sound's LFO in */
        Device d;
        d.name = "MOOG SUB 37";
        d.notes = "Sub 37 and Subsequent 37 (same CCs). On the synth (USB or DIN): MIDI > IN PORTS: USB or BOTH, and its MIDI channel. Start from an init preset. "
                  "Hold PANEL for 3 seconds for the INIT patch. The waves by hand (osc 1 wave). C0PYC4T sets the mod wheel: don't touch it. MAP CHECK first.";
        d.ctl[R_NOISE] = ccCtl(117, 0.0f);
        d.ctl[R_CUTOFF] = ccCtl(19, 1.0f);
        d.ctl[R_RESO] = ccCtl(21, 0.0f);
        d.ctl[R_KEYTRACK] = ccCtl(22, 0.0f);
        d.ctl[R_DRIVE] = ccCtl(18, 0.0f);
        d.ctl[R_FENV_AMT] = ccCtl(27, 0.5f);
        d.ctl[R_FENV_AMT].bipolar = true;
        d.ctl[R_FENV_A] = ccCtl(23, 0.0f);
        d.ctl[R_FENV_D] = ccCtl(24, 0.3f);
        d.ctl[R_FENV_S] = ccCtl(25, 0.0f);
        d.ctl[R_FENV_R] = ccCtl(26, 0.1f);
        d.ctl[R_AMP_A] = ccCtl(28, 0.0f);
        d.ctl[R_AMP_D] = ccCtl(29, 0.3f);
        d.ctl[R_AMP_S] = ccCtl(30, 1.0f);
        d.ctl[R_AMP_R] = ccCtl(31, 0.1f);
        d.ctl[R_LFO_RATE] = ccCtl(3, 0.5f);
        /* the LFO's depth is MOD 1 > PITCH itself (CC 4): 0 = no LFO at all, in every other test. The wheel is not
         * trusted for it: how far it scales MOD 1 is set per patch (MOD 1 CONTROL), and on an INIT patch a wheel at 0
         * still lets the LFO onto the pitch (found by a MAP CHECK on a real Sub 37). So the wheel goes full up, fixed */
        d.ctl[R_LFO_AMT] = ccCtl(4, 0.0f);
        d.ctl[R_LFO_AMT].lo = 64;          /* the Sub's mod amounts are bipolar: 64 (noon) = none, 0 = full negative.
                                              So the depth runs 64 .. 127, and 0 (its rest) is noon */
        d.ctl[R_LFO_AMT].bipolar = true;
        d.fixed = {{K_CC, 114, 127, "OSC 1 LEVEL: FULL"}, {K_CC, 116, 0, "OSC 2 LEVEL: 0"},   {K_CC, 115, 0, "SUB: 0"},
                   {K_CC, 118, 0, "FEEDBACK: 0"},         {K_CC, 109, 96, "FILTER: -24 DB"},  {K_CC, 86, 0, "FILTER EG VELOCITY: 0"},
                   {K_CC, 87, 0, "AMP EG VELOCITY: 0"},   {K_CC, 65, 0, "GLIDE: OFF"},        {K_CC, 71, 0, "MOD 1 SOURCE: TRIANGLE LFO"},
                   {K_CC, 11, 64, "MOD 1 > FILTER: NONE (NOON)"}, {K_CC, 20, 64, "MOD 1 PGM AMOUNT: NONE (NOON)"},
                   {K_CC, 15, 64, "MOD 2 > PITCH: NONE (NOON)"},  {K_CC, 16, 64, "MOD 2 > FILTER: NONE (NOON)"},
                   {K_CC, 17, 64, "MOD 2 PGM AMOUNT: NONE (NOON)"},
                   {K_CC, 1, 127, "MOD WHEEL: FULL (MOD 1 > PITCH IS THE LFO DEPTH)"}};
        v.push_back(d);
    }
    {
        /* the Waldorf M as CC (its manual's "MIDI CC Messages Support" table). No CC for an LFO to pitch: that depth
         * by hand on OSC 1's MOD page. The VCF env amount taken as bipolar (64 = none) */
        Device d;
        d.name = "WALDORF M";
        d.notes = "On the M: MIDI menu > CC Controls Receive: on, and its MIDI channel (USB or DIN). Start from an init sound: "
                  "VCF and VCA velocity 0, effects off. OSC 1 > MOD 1: source LFO 1, its amount by hand. The waves by hand. "
                  "MAP CHECK first.";
        d.ctl[R_NOISE] = ccCtl(48, 0.0f);
        d.ctl[R_CUTOFF] = ccCtl(50, 1.0f);
        d.ctl[R_RESO] = ccCtl(56, 0.0f);
        d.ctl[R_KEYTRACK] = ccCtl(51, 0.0f);
        d.ctl[R_FENV_AMT] = ccCtl(52, 0.5f);
        d.ctl[R_FENV_AMT].bipolar = true;
        d.ctl[R_FENV_A] = ccCtl(14, 0.0f);
        d.ctl[R_FENV_D] = ccCtl(15, 0.3f);
        d.ctl[R_FENV_S] = ccCtl(16, 0.0f);
        d.ctl[R_FENV_R] = ccCtl(17, 0.1f);
        d.ctl[R_AMP_A] = ccCtl(18, 0.0f);
        d.ctl[R_AMP_D] = ccCtl(19, 0.3f);
        d.ctl[R_AMP_S] = ccCtl(20, 1.0f);
        d.ctl[R_AMP_R] = ccCtl(21, 0.1f);
        d.ctl[R_LFO_RATE] = ccCtl(24, 0.5f);
        d.ctl[R_LFO_AMT].kind = K_MANUAL;
        d.fixed = {{K_CC, 45, 127, "OSC 1 LEVEL: FULL"}, {K_CC, 46, 0, "OSC 2 LEVEL: 0"}, {K_CC, 65, 0, "GLIDE: OFF"},
                   {K_CC, 58, 127, "VCA ENV AMOUNT: FULL"}};
        v.push_back(d);
    }
    {
        /* the Dreadbox Artemis as CC (its manual's MIDI CC list). CC 12-15 = the envelope (filter / FM), 73/9/11/72 the
         * VCA envelope; key tracking only OFF / MID / HIGH, so not swept. The CCs span 0..127 for the panel's 0..100 */
        Device d;
        d.name = "DREADBOX ARTEMIS";
        d.notes = "On the Artemis: MENU > GLOBAL PARAMETERS > CC IN: on, and its MIDI channel (USB or DIN). The VCA button off "
                  "(two envelopes). Start from an init preset: effects off, SUB / NOISE at 0. The waves by hand (VCO morph). "
                  "MAP CHECK first.";
        d.ctl[R_CUTOFF] = ccCtl(75, 1.0f);
        d.ctl[R_RESO] = ccCtl(71, 0.0f);
        d.ctl[R_FENV_AMT] = ccCtl(6, 0.0f);
        d.ctl[R_FENV_A] = ccCtl(12, 0.0f);
        d.ctl[R_FENV_D] = ccCtl(13, 0.3f);
        d.ctl[R_FENV_S] = ccCtl(14, 0.0f);
        d.ctl[R_FENV_R] = ccCtl(15, 0.1f);
        d.ctl[R_AMP_A] = ccCtl(73, 0.0f);
        d.ctl[R_AMP_D] = ccCtl(9, 0.3f);
        d.ctl[R_AMP_S] = ccCtl(11, 1.0f);
        d.ctl[R_AMP_R] = ccCtl(72, 0.1f);
        d.ctl[R_LFO_RATE] = ccCtl(23, 0.5f);
        d.ctl[R_LFO_AMT] = ccCtl(19, 0.0f);
        d.fixed = {{K_CC, 8, 0, "VCO MIX: VCO 1"}, {K_CC, 20, 0, "LFO 1 > VCF: 0"}, {K_CC, 18, 0, "LFO 1 > VCO 1 & 2"},
                   {K_CC, 5, 0, "GLIDE: 0"},       {K_CC, 82, 0, "KEY TRACK: OFF"}};
        v.push_back(d);
    }
    {
        /* the DSI Poly Evolver as CC (its manual's "Received Controller Messages"). No CC for the LFOs: program 128
         * (the basic program) routes the mod wheel to LFO 1 amount and LFO 1 to the osc pitch, so the wheel is the
         * LFO depth and the LFO rate is by hand. The filter env amount is bipolar (-99..+99, 64 = none) */
        Device d;
        d.name = "DSI POLY EVOLVER";
        d.notes = "On the Poly Evolver: GLOBAL > MIDI Controller enable: on, and its MIDI channel. Load program 128 (the "
                  "basic program: mod wheel to LFO 1 amount, LFO 1 to the osc pitch). Sequencer off. The waves and the LFO 1 "
                  "rate by hand. MAP CHECK first.";
        d.ctl[R_NOISE] = ccCtl(62, 0.0f);
        d.ctl[R_CUTOFF] = ccCtl(52, 1.0f);
        d.ctl[R_RESO] = ccCtl(53, 0.0f);
        d.ctl[R_KEYTRACK] = ccCtl(61, 0.0f);
        d.ctl[R_DRIVE] = ccCtl(12, 0.0f);
        d.ctl[R_FENV_AMT] = ccCtl(54, 0.5f);
        d.ctl[R_FENV_AMT].bipolar = true;
        d.ctl[R_FENV_A] = ccCtl(55, 0.0f);
        d.ctl[R_FENV_D] = ccCtl(56, 0.3f);
        d.ctl[R_FENV_S] = ccCtl(57, 0.0f);
        d.ctl[R_FENV_R] = ccCtl(58, 0.1f);
        d.ctl[R_AMP_A] = ccCtl(75, 0.0f);
        d.ctl[R_AMP_D] = ccCtl(76, 0.3f);
        d.ctl[R_AMP_S] = ccCtl(77, 1.0f);
        d.ctl[R_AMP_R] = ccCtl(78, 0.1f);
        d.ctl[R_LFO_RATE].kind = K_MANUAL;
        d.ctl[R_LFO_RATE].base = 0.5f;
        d.ctl[R_LFO_AMT] = ccCtl(1, 0.0f);
        d.fixed = {{K_CC, 24, 127, "OSC 1 LEVEL: FULL"}, {K_CC, 25, 0, "OSC 2 LEVEL: 0"},      {K_CC, 26, 0, "OSC 3 LEVEL: 0"},
                   {K_CC, 27, 0, "OSC 4 LEVEL: 0"},      {K_CC, 59, 0, "FILTER AUDIO MOD: 0"}, {K_CC, 40, 0, "FM 4>3: 0"},
                   {K_CC, 42, 0, "RM 4>3: 0"},           {K_CC, 86, 0, "FEEDBACK: 0"},         {K_CC, 105, 0, "DELAY 1: 0"},
                   {K_CC, 106, 0, "DELAY 2: 0"},         {K_CC, 107, 0, "DELAY 3: 0"}};
        v.push_back(d);
    }
    {
        /* the Erica Synths Steampipe (physical modelling): its parameters have no fixed CCs, they are mapped in its
         * CC MAP menu, so these numbers are a suggestion the user maps once (the manual's names). The steam envelope
         * is the amp envelope (it blows the pipe), the pipe's LPF the cutoff, SATURATION the drive, LFO 1 to the pipe's
         * fine tune the LFO. The reverb goes off through CC 91 */
        Device d;
        d.name = "ERICA STEAMPIPE";
        d.notes = "On the Steampipe: MIDI > CC receive on (DIN or USB), and its MIDI channel. CC MAP: PIPE LPF = 74, "
                  "STEAM ATTACK = 73, DECAY = 75, SUSTAIN = 79, RELEASE = 72, SATURATION = 70, STEAM MIX = 80, "
                  "LFO 1 SPEED = 76, LFO 1 AMOUNT = 77, REVERB MIX = 91. Start from the INIT patch, then route LFO 1 "
                  "to PIPE FINE in the matrix. MAP CHECK first. Then PRESETS: the factory patches as they are.";
        d.ctl[R_NOISE] = ccCtl(80, 0.0f);
        d.ctl[R_CUTOFF] = ccCtl(74, 1.0f);
        d.ctl[R_DRIVE] = ccCtl(70, 0.0f);
        d.ctl[R_AMP_A] = ccCtl(73, 0.0f);
        d.ctl[R_AMP_D] = ccCtl(75, 0.5f);
        d.ctl[R_AMP_S] = ccCtl(79, 1.0f);
        d.ctl[R_AMP_R] = ccCtl(72, 0.1f);
        d.ctl[R_LFO_RATE] = ccCtl(76, 0.5f);
        d.ctl[R_LFO_AMT] = ccCtl(77, 0.0f);
        d.fixed = {{K_CC, 91, 0, "REVERB MIX: 0"}};
        v.push_back(d);
    }
    {
        /* the Arturia PolyBrute 12 (and PolyBrute 6) as CC (the manual's 13.1 "MIDI Continuous Controller assignments").
         * Measured through the LADDER filter (the Steiner closed by hand); its Disto is the drive. The VCF env amount is
         * bipolar (64 = none). No CC for an LFO amount: the mod wheel, routed in the matrix to LFO 1 > VCO pitch */
        Device d;
        d.name = "ARTURIA POLYBRUTE 12";
        d.notes = "On the PolyBrute: SETTINGS > MIDI: Enable CC on Knobs ON, Input Src USB, and its MIDI channel; use the port "
                  "PolyBrute MIDI (not PolyBrute VST). Start from an init sound: VCO 1 saw only, VCO 1 into the LADDER filter only "
                  "(Steiner off), Morph knob fully to A, effects and distortion off, no stereo / layer. Matrix: mod wheel to "
                  "LFO 1 > VCO pitch. The waves by hand (saw / tri / square mix). MAP CHECK first.";
        d.ctl[R_NOISE] = ccCtl(21, 0.0f);
        d.ctl[R_CUTOFF] = ccCtl(25, 1.0f);
        d.ctl[R_RESO] = ccCtl(87, 0.0f);
        d.ctl[R_KEYTRACK] = ccCtl(71, 0.0f);
        d.ctl[R_DRIVE] = ccCtl(85, 0.0f);
        d.ctl[R_FENV_AMT] = ccCtl(26, 0.5f);
        d.ctl[R_FENV_AMT].bipolar = true;
        d.ctl[R_FENV_A] = ccCtl(102, 0.0f);
        d.ctl[R_FENV_D] = ccCtl(103, 0.3f);
        d.ctl[R_FENV_S] = ccCtl(28, 0.0f);
        d.ctl[R_FENV_R] = ccCtl(104, 0.1f);
        d.ctl[R_AMP_A] = ccCtl(105, 0.0f);
        d.ctl[R_AMP_D] = ccCtl(106, 0.3f);
        d.ctl[R_AMP_S] = ccCtl(29, 1.0f);
        d.ctl[R_AMP_R] = ccCtl(107, 0.1f);
        d.ctl[R_LFO_RATE] = ccCtl(91, 0.5f);
        d.ctl[R_LFO_AMT] = ccCtl(1, 0.0f);
        d.fixed = {{K_CC, 19, 0, "VCO 2 LEVEL: 0"},     {K_CC, 94, 0, "VCF ENV VELO: 0"}, {K_CC, 95, 0, "VCA ENV VELO: 0"},
                   {K_CC, 5, 0, "GLIDE: 0"},            {K_CC, 13, 0, "MOD FX: 0"},       {K_CC, 31, 0, "DELAY LEVEL: 0"},
                   {K_CC, 2, 0, "REVERB LEVEL: 0"},     {K_CC, 3, 0, "MORPH: A"}};
        v.push_back(d);
    }
    {
        /* the Sequential Prophet 12 (keyboard and module): layer A's NRPNs (the operation manual's parameter table).
         * LPF 0..164, its env amount 0..254 (127 = none); LPF env 117-120, VCA env 106-109; Drive is the character
         * section's. Not tried on a Prophet 12 yet: MAP CHECK first */
        Device d;
        d.name = "SEQUENTIAL PROPHET 12";
        d.notes = "On the Prophet 12: GLOBALS > MIDI Param Rcv: NRPN, and its MIDI channel. Start from a basic program (layer A): "
                  "the arpeggiator off, no modulation. C0PYC4T sets osc 1, white noise on osc 2 and LFO 1 to osc 1's pitch. MAP CHECK first.";
        d.waves = {{"OFF", 0}, {"SAW", 1}, {"PULSE", 2}, {"TRIANGLE", 3}, {"SINE", 4}};
        d.ctl[R_WAVE] = nrpn(3, 19, 1.0f);
        d.ctl[R_NOISE] = nrpn(20, 127, 0.0f);
        d.ctl[R_CUTOFF] = nrpn(90, 164, 1.0f);
        d.ctl[R_RESO] = nrpn(91, 127, 0.0f);
        d.ctl[R_KEYTRACK] = nrpn(92, 127, 0.0f);
        d.ctl[R_DRIVE] = nrpn(84, 127, 0.0f);
        d.ctl[R_FENV_AMT] = nrpn(114, 254, 0.5f, true);
        d.ctl[R_FENV_A] = nrpn(117, 127, 0.0f);
        d.ctl[R_FENV_D] = nrpn(118, 127, 0.3f);
        d.ctl[R_FENV_S] = nrpn(119, 127, 0.0f);
        d.ctl[R_FENV_R] = nrpn(120, 127, 0.1f);
        d.ctl[R_AMP_A] = nrpn(106, 127, 0.0f);
        d.ctl[R_AMP_D] = nrpn(107, 127, 0.3f);
        d.ctl[R_AMP_S] = nrpn(108, 127, 1.0f);
        d.ctl[R_AMP_R] = nrpn(109, 127, 0.1f);
        d.ctl[R_LFO_RATE] = nrpn(147, 255, 0.5f);
        d.ctl[R_LFO_AMT] = nrpn(151, 127, 0.0f);
        d.fixed = {{K_NRPN, 2, 127, "OSC 1 LEVEL: FULL"},  {K_NRPN, 21, 18, "OSC 2 SHAPE: WHITE NOISE"}, {K_NRPN, 38, 0, "OSC 3 LEVEL: 0"},
                   {K_NRPN, 56, 0, "OSC 4 LEVEL: 0"},      {K_NRPN, 80, 0, "AIR: 0"},             {K_NRPN, 81, 0, "GIRTH: 0"},
                   {K_NRPN, 82, 0, "HACK: 0"},             {K_NRPN, 83, 0, "DECIMATE: 0"},        {K_NRPN, 93, 1, "LPF: 4-POLE"},
                   {K_NRPN, 94, 0, "HIGH-PASS: OPEN"},     {K_NRPN, 97, 127, "FEEDBACK: NONE"},   {K_NRPN, 103, 127, "VCA ENV AMOUNT: FULL"},
                   {K_NRPN, 104, 0, "VCA VELOCITY: OFF"},  {K_NRPN, 115, 0, "LPF VELOCITY: OFF"}, {K_NRPN, 116, 0, "LPF ENV DELAY: 0"},
                   {K_NRPN, 150, 0, "LFO 1 SHAPE: TRIANGLE"}, {K_NRPN, 155, 1, "LFO 1 DEST: OSC 1 PITCH"}, {K_NRPN, 149, 0, "LFO 1 SYNC: OFF"}, {K_NRPN, 190, 0, "DELAY 1: 0"},     {K_NRPN, 198, 0, "DELAY 2: 0"},
                   {K_NRPN, 206, 0, "DELAY 3: 0"},         {K_NRPN, 214, 0, "DELAY 4: 0"},        {K_NRPN, 283, 0, "UNISON: OFF"},
                   {K_NRPN, 74, 0, "GLIDE: OFF"},          {K_NRPN, 9, 0, "SLOP: 0"}};
        v.push_back(d);
    }
    {
        /* the ASM Hydrasynth (keyboard, Explorer, Deluxe, desktop): its CC chart. ENV 1 is wired to the filters, ENV 2 to
         * the amp; filter 1's ENV 1 amount is bipolar (64 = none). LFO 1 to pitch through the mod matrix (by hand). Not
         * tried on a Hydrasynth yet: MAP CHECK first */
        Device d;
        d.name = "ASM HYDRASYNTH";
        d.notes = "On the Hydrasynth: SYSTEM SETUP > MIDI: Param TX/RX: CC, and its MIDI channel. Start from Init: osc 1 saw, "
                  "filter 1 low-pass (ladder), filter 2 out of the way (open / off), mutators off. Mod matrix: LFO 1 > osc 1 pitch "
                  "(by hand). The waves by hand. MAP CHECK first.";
        d.ctl[R_NOISE] = ccCtl(3, 0.0f);
        d.ctl[R_CUTOFF] = ccCtl(74, 1.0f);
        d.ctl[R_RESO] = ccCtl(71, 0.0f);
        d.ctl[R_KEYTRACK] = ccCtl(51, 0.5f);
        d.ctl[R_DRIVE] = ccCtl(50, 0.0f);
        d.ctl[R_FENV_AMT] = ccCtl(54, 0.5f);
        d.ctl[R_FENV_AMT].bipolar = true;
        d.ctl[R_FENV_A] = ccCtl(81, 0.0f);
        d.ctl[R_FENV_D] = ccCtl(82, 0.3f);
        d.ctl[R_FENV_S] = ccCtl(83, 0.0f);
        d.ctl[R_FENV_R] = ccCtl(84, 0.1f);
        d.ctl[R_AMP_A] = ccCtl(85, 0.0f);
        d.ctl[R_AMP_D] = ccCtl(86, 0.3f);
        d.ctl[R_AMP_S] = ccCtl(87, 1.0f);
        d.ctl[R_AMP_R] = ccCtl(88, 0.1f);
        d.ctl[R_LFO_RATE] = ccCtl(72, 0.5f);
        d.ctl[R_LFO_AMT] = ccCtl(70, 0.0f);
        d.fixed = {{K_CC, 46, 0, "OSC 2 VOL: 0"},     {K_CC, 48, 0, "OSC 3 VOL: 0"},    {K_CC, 9, 0, "RING MOD VOL: 0"},
                   {K_CC, 31, 0, "MUTATOR 1 MIX: 0"}, {K_CC, 35, 0, "MUTATOR 2 MIX: 0"}, {K_CC, 39, 0, "MUTATOR 3 MIX: 0"},
                   {K_CC, 42, 0, "MUTATOR 4 MIX: 0"}, {K_CC, 93, 0, "PRE-FX MIX: 0"},    {K_CC, 94, 0, "POST-FX MIX: 0"},
                   {K_CC, 92, 0, "DELAY MIX: 0"},     {K_CC, 91, 0, "REVERB MIX: 0"},    {K_CC, 66, 0, "GLIDE: OFF"}};
        v.push_back(d);
    }
    {
        /* the Sequential Prophet-5 / Prophet-10 (rev 4): their CCs (values 0..120, switches 0..1, keyboard 0..2).
         * Wheel mod / LFO destination by hand. Not tried on a Prophet-5 / -10 yet: MAP CHECK first */
        auto p5 = [](int n, float base, int hi = 120) { Control c = ccCtl(n, base); c.hi = hi; return c; };
        Device d;
        d.name = "SEQUENTIAL PROPHET-5 / PROPHET-10";
        d.notes = "On the Prophet-5 / -10 (rev 4): GLOBALS > Param Rcv: CC, and its MIDI channel. Start from a basic program: "
                  "osc A saw only, filter rev of your choice (it stays as you set it; TWIN SCAN records both), poly mod off. MAP CHECK first.";
        d.ctl[R_NOISE] = p5(29, 0.0f);
        d.ctl[R_CUTOFF] = p5(73, 1.0f);
        d.ctl[R_RESO] = p5(31, 0.0f);
        d.ctl[R_KEYTRACK] = p5(35, 0.0f, 2);
        d.ctl[R_FENV_AMT] = p5(89, 0.0f);
        d.ctl[R_FENV_A] = p5(103, 0.0f);
        d.ctl[R_FENV_D] = p5(105, 0.3f);
        d.ctl[R_FENV_S] = p5(107, 0.0f);
        d.ctl[R_FENV_R] = p5(109, 0.1f);
        d.ctl[R_AMP_A] = p5(104, 0.0f);
        d.ctl[R_AMP_D] = p5(106, 0.3f);
        d.ctl[R_AMP_S] = p5(108, 1.0f);
        d.ctl[R_AMP_R] = p5(110, 0.1f);
        d.ctl[R_LFO_RATE] = p5(46, 0.5f);
        d.ctl[R_LFO_AMT] = p5(47, 0.0f);
        d.fixed = {{K_CC, 27, 120, "OSC A LEVEL: FULL"},  {K_CC, 28, 0, "OSC B LEVEL: 0"},          {K_CC, 15, 1, "OSC A SAW: ON"},
                   {K_CC, 20, 0, "OSC A SQUARE: OFF"},    {K_CC, 63, 0, "POLY MOD > FILTER: OFF"},  {K_CC, 61, 0, "POLY MOD > FREQ A: OFF"},
                   {K_CC, 62, 0, "POLY MOD > PW: OFF"},   {K_CC, 90, 0, "FILTER ENV VELOCITY: OFF"}, {K_CC, 102, 0, "AMP ENV VELOCITY: OFF"},
                   {K_CC, 26, 0, "GLIDE: 0"},             {K_CC, 112, 0, "UNISON: OFF"},          {K_CC, 118, 1, "LFO TRIANGLE: ON"},
                   {K_CC, 117, 0, "LFO SAW: OFF"},        {K_CC, 119, 0, "LFO SQUARE: OFF"},       {K_CC, 53, 0, "LFO SOURCE MIX: LFO"},
                   {K_CC, 54, 1, "LFO > FREQ A: ON"},     {K_CC, 55, 0, "LFO > FREQ B: OFF"},      {K_CC, 56, 0, "LFO > PW A: OFF"},
                   {K_CC, 57, 0, "LFO > PW B: OFF"},      {K_CC, 58, 0, "LFO > FILTER: OFF"}};
        v.push_back(d);
    }
    {
        /* the Sequential Fourm: its NRPNs (Fourm MIDI Implementation 1.1). Amounts 0..254, 127 = none; the LFO goes to
         * osc A's pitch straight (route 1). Not tried on a Fourm yet: MAP CHECK first */
        Device d;
        d.name = "SEQUENTIAL FOURM";
        d.notes = "On the Fourm: GLOBAL > MIDI Param In: NRPN, MIDI SysX on and its port as your cable (USB or MIDI), and its MIDI channel. "
                  "Start from the Basic Program (hold TRANSPOSE, press PROGRAM). Nothing by hand: C0PYC4T sets the rest. MAP CHECK first.";
        d.ctl[R_NOISE] = nrpn(20, 127, 0.0f);
        d.ctl[R_CUTOFF] = nrpn(27, 1023, 1.0f);
        d.ctl[R_RESO] = nrpn(29, 255, 0.0f);
        d.ctl[R_KEYTRACK] = nrpn(31, 127, 0.0f);
        d.ctl[R_FENV_AMT] = nrpn(53, 254, 0.5f, true);
        d.ctl[R_FENV_A] = nrpn(40, 255, 0.0f);
        d.ctl[R_FENV_D] = nrpn(42, 255, 0.4f);
        d.ctl[R_FENV_S] = nrpn(44, 127, 0.0f);
        d.ctl[R_FENV_R] = nrpn(46, 255, 0.15f);
        d.ctl[R_AMP_A] = nrpn(41, 255, 0.0f);
        d.ctl[R_AMP_D] = nrpn(43, 255, 0.4f);
        d.ctl[R_AMP_S] = nrpn(45, 127, 1.0f);
        d.ctl[R_AMP_R] = nrpn(47, 255, 0.15f);
        d.ctl[R_LFO_RATE] = nrpn(34, 255, 0.5f);
        d.ctl[R_LFO_AMT] = nrpn(70, 254, 0.0f);
        d.ctl[R_LFO_AMT].lo = 127;   /* (127 = none) */
        d.fixed = {{K_NRPN, 9, 1, "OSC A SAW: ON"},          {K_NRPN, 11, 0, "OSC A PULSE: OFF"},      {K_NRPN, 15, 127, "OSC A LEVEL: FULL"},
                   {K_NRPN, 16, 0, "OSC B LEVEL: 0"},        {K_NRPN, 7, 0, "SYNC: OFF"},              {K_NRPN, 19, 1, "NOISE: ON (LEVEL 0)"},
                   {K_NRPN, 21, 0, "NOISE: WHITE"},          {K_NRPN, 30, 1, "FILTER KEYBOARD: ON"},   {K_NRPN, 48, 0, "FILTER ENV VELOCITY: OFF"},
                   {K_NRPN, 49, 0, "AMP ENV VELOCITY: OFF"}, {K_NRPN, 33, 0, "LFO SYNC: OFF"},         {K_NRPN, 36, 2, "LFO SHAPE: ONE"},
                   {K_NRPN, 65, 0, "FILTER ENV ROUTE: OFF"}, {K_NRPN, 66, 0, "OSC B ROUTE: OFF"},      {K_NRPN, 67, 1, "LFO ROUTE: STRAIGHT"},
                   {K_NRPN, 72, 1, "FREQ A: MODULATED"},     {K_NRPN, 73, 0, "FREQ B: NOT"},           {K_NRPN, 74, 0, "PW A: NOT"},
                   {K_NRPN, 75, 0, "PW B: NOT"},             {K_NRPN, 76, 0, "CUTOFF: NOT"},           {K_NRPN, 77, 0, "AMP: NOT"},
                   {K_NRPN, 78, 0, "LFO FREQ: NOT"},         {K_NRPN, 79, 0, "LFO AMOUNT: NOT"},       {K_NRPN, 23, 0, "GLIDE: OFF"},
                   {K_NRPN, 57, 0, "VINTAGE: 0"},            {K_NRPN, 58, 0, "UNISON: OFF"},           {K_NRPN, 110, 0, "ARP: OFF"}};
        d.mute = {{K_NRPN, 15, 0, "OSC A LEVEL: 0"}};
        v.push_back(d);
    }
    {
        /* drum machines whose knobs take no MIDI: their notes; the knobs BY HAND (C0PYC4T says where to turn, then GO) */
        auto hand = [](const char *name) {
            DrumParam p;
            p.name = name;
            p.ctl.kind = K_MANUAL;
            p.ctl.base = 0.5f;
            return p;
        };
        auto voice = [&](const char *name, int note, std::initializer_list<const char *> knobs) {
            DrumVoice dv;
            dv.name = name, dv.note = note;
            for (auto *k : knobs)
                dv.params.push_back(hand(k));
            return dv;
        };
        Device d;
        d.name = "GENERIC DRUMS";
        d.notes = "The General MIDI drum notes. Your drum machine's notes: LEARN ALL (hit each pad). Its knobs: add them (a voice's menu).";
        d.drums = {voice("KICK", 36, {}), voice("SNARE", 38, {}), voice("CLAP", 39, {}), voice("CL HAT", 42, {}), voice("OP HAT", 46, {}),
                   voice("LO TOM", 45, {}), voice("HI TOM", 50, {}), voice("RIM", 37, {}), voice("CYMBAL", 49, {})};
        v.push_back(d);
        Device b;
        b.name = "ARTURIA DRUMBRUTE IMPACT";
        b.notes = "Its default drum map (36..45; MIDI Control Center can change it). Its knobs take no MIDI: by hand. "
                  "The accent: velocity over its threshold.";
        b.drums = {voice("KICK", 36, {"TUNE", "DECAY"}), voice("SNARE 1", 37, {"TONE", "DECAY"}), voice("SNARE 2", 38, {"TONE", "DECAY"}),
                   voice("TOM HIGH", 39, {"TUNE"}),      voice("TOM LOW", 40, {"TUNE"}),          voice("CYMBAL", 41, {"DECAY"}),
                   voice("COWBELL", 42, {}),             voice("CLOSED HAT", 43, {}),             voice("OPEN HAT", 44, {"DECAY"}),
                   voice("FM DRUM", 45, {"DECAY"})};
        v.push_back(b);
        Device h;
        h.name = "ERICA HEXDRUMS";
        h.notes = "Its voices on notes 36..45 (check the order with LEARN ALL: hit each pad). Its knobs take no MIDI: by hand.";
        h.drums = {voice("BD1", 36, {"PITCH", "DECAY"}), voice("BD2", 37, {"PITCH", "DECAY", "TONE"}), voice("MACHINE", 38, {"PITCH", "DECAY"}),
                   voice("SNARE", 39, {"PITCH", "DECAY", "TONE"}), voice("CLAP", 40, {"PITCH"}),          voice("RIM", 41, {"PITCH"}),
                   voice("OPEN HAT", 42, {"PITCH", "DECAY"}), voice("CLOSED HAT", 43, {}),             voice("CRASH", 44, {"PITCH", "DECAY"}),
                   voice("RIDE", 45, {"PITCH", "DECAY"})};
        v.push_back(h);
    }
    {
        /* the Elektron Digitone II: its MIDI implementation (the user manual, appendix C) - track 1's sound by CC.
         * The SYN pages' eight knobs A..H sit on CC 40-47 (page 1), 48-55 (2), 56-63 (3), 70-77 (4) for every machine;
         * what they do depends on the machine (appendix A). Switches take their value as it is (ALGO 1..8 = 0..7). */
        Device d;
        d.name = "ELEKTRON DIGITONE II";
        d.notes = "On the DN2: a new project, track 1 selected, its FX sends at 0. SETTINGS > MIDI CONFIG: receive notes and CC on, "
                  "track 1 on the channel set here (AUTO CHANNEL another one). The machine can't be picked by MIDI: DEEP SCAN "
                  "(the MACHINE SCAN) stops before each machine - FUNC + SYN, pick it, then GO. The tests besides DEEP SCAN run on "
                  "whichever machine is on track 1 (FM TONE is a good start).";
        d.ctl[R_CUTOFF] = ccCtl(16, 1.0f);
        d.ctl[R_RESO] = ccCtl(17, 0.0f);
        d.ctl[R_FENV_A] = ccCtl(20, 0.0f);
        d.ctl[R_FENV_D] = ccCtl(21, 0.3f);
        d.ctl[R_FENV_S] = ccCtl(22, 0.0f);
        d.ctl[R_FENV_R] = ccCtl(23, 0.1f);
        d.ctl[R_FENV_AMT] = ccCtl(24, 0.5f);
        d.ctl[R_FENV_AMT].bipolar = true;
        d.ctl[R_KEYTRACK] = ccCtl(26, 0.0f);
        d.ctl[R_AMP_A] = ccCtl(84, 0.0f);
        d.ctl[R_AMP_D] = ccCtl(86, 0.3f);
        d.ctl[R_AMP_S] = ccCtl(87, 1.0f);
        d.ctl[R_AMP_R] = ccCtl(88, 0.1f);
        d.ctl[R_DRIVE] = ccCtl(81, 0.0f);
        d.fixed = {{K_CC, 91, 1, "AMP MODE: ADSR"}, {K_CC, 29, 0, "CHORUS SEND: 0"}, {K_CC, 30, 0, "DELAY SEND: 0"},
                   {K_CC, 31, 0, "REVERB SEND: 0"}};
        static const int pageCC[4] = {40, 48, 56, 70};
        /* a machine's knobs: page, knob (0..7 = A..H), name, rest, switch values (0: a knob) */
        /* (the DN2 takes a stepped knob's CC as the step's number, not spread over 0..127: RATIO C's 19 ratios are
           CC 0..18 and everything above is its last one. So these knobs are recorded at every CC value, and their
           rest is a real step: S3 the fourth (a ratio of 1), S1 the second) */
        constexpr float S3 = 3.0f / 127.0f, S1 = 1.0f / 127.0f;
        struct K {
            int page, knob;
            const char *name;
            float base;
            int steps;
        };
        auto machine = [&](const char *name, bool drum, std::initializer_list<K> ks, std::initializer_list<std::pair<const char *, const char *>> pairs) {
            SynthMachine m;
            m.name = name, m.drum = drum;
            m.prompt = std::string("On the DN2: FUNC + SYN, pick ") + name + " for track 1, then GO";
            for (const K &k : ks) {
                MachineParam p;
                p.name = k.name;
                p.ctl = ccCtl(pageCC[k.page - 1] + k.knob, k.base);
                p.steps = k.steps;
                if (k.steps > 1)
                    p.ctl.hi = k.steps - 1;
                m.params.push_back(p);
            }
            auto find = [&](const char *n) {
                for (size_t i = 0; i < m.params.size(); ++i)
                    if (m.params[i].name == n)
                        return (int)i;
                return -1;
            };
            for (auto &pr : pairs)
                if (find(pr.first) >= 0 && find(pr.second) >= 0)
                    m.pairs.push_back({find(pr.first), find(pr.second)});
            return m;
        };
        d.machines.push_back(machine("FM TONE", false,
            {{1, 0, "ALGO", 0.0f, 8}, {1, 1, "RATIO C", S3, 128}, {1, 2, "RATIO A", S3, 128}, {1, 3, "RATIO B", S3, 128},
             {1, 4, "HARM", 0.5f, 0}, {1, 5, "DTUN", 0.0f, 0}, {1, 6, "FDBK", 0.0f, 0}, {1, 7, "MIX", 0.5f, 0},
             {2, 0, "A ATK", 0.0f, 0}, {2, 1, "A DEC", 0.5f, 0}, {2, 2, "A END", 0.5f, 0}, {2, 3, "A LEV", 0.5f, 0},
             {2, 4, "B ATK", 0.0f, 0}, {2, 5, "B DEC", 0.5f, 0}, {2, 6, "B END", 0.5f, 0}, {2, 7, "B LEV", 0.5f, 0},
             {3, 0, "A DEL", 0.0f, 0}, {3, 1, "A TRIG", 1.0f, 2}, {3, 2, "A RESET", 1.0f, 2}, {3, 3, "PHASE RESET", 0.0f, 5},
             {3, 4, "B DEL", 0.0f, 0}, {3, 5, "B TRIG", 1.0f, 2}, {3, 6, "B RESET", 1.0f, 2},
             {4, 0, "OFFSET C", 0.5f, 0}, {4, 1, "OFFSET A", 0.5f, 0}, {4, 2, "OFFSET B1", 0.5f, 0}, {4, 3, "OFFSET B2", 0.5f, 0},
             {4, 4, "KEYTRK A", 0.5f, 0}, {4, 5, "KEYTRK B1", 0.5f, 0}, {4, 6, "KEYTRK B2", 0.5f, 0}},
            {{"RATIO C", "RATIO A"}, {"RATIO A", "A LEV"}, {"RATIO B", "B LEV"}, {"HARM", "MIX"}, {"FDBK", "A LEV"}, {"A LEV", "B LEV"}}));
        d.machines.push_back(machine("FM DRUM", true,
            {{1, 0, "TUNE", 0.5f, 0}, {1, 1, "STIM", 0.0f, 0}, {1, 2, "SDEP", 0.0f, 0}, {1, 3, "ALGO", 0.0f, 128},
             {1, 4, "OP C WAVE", 0.0f, 128}, {1, 5, "OP AB WAVE", 0.0f, 128}, {1, 6, "FDBK", 0.0f, 0}, {1, 7, "FOLD", 0.0f, 0},
             {2, 0, "A DEC", 0.5f, 0}, {2, 1, "A END", 0.0f, 0}, {2, 2, "A RATIO", S3, 128}, {2, 3, "A MOD", 0.5f, 0},
             {2, 4, "B DEC", 0.5f, 0}, {2, 5, "B END", 0.0f, 0}, {2, 6, "B RATIO", S3, 128}, {2, 7, "B MOD", 0.0f, 0},
             {3, 0, "HOLD", 0.0f, 0}, {3, 1, "DEC", 0.5f, 0}, {3, 2, "PHASE C", 0.0f, 0}, {3, 3, "LEV", 1.0f, 0},
             {3, 4, "NOISE RESET", 0.0f, 2}, {3, 5, "NOISE RM", 0.0f, 0},
             {4, 0, "NOISE HOLD", 0.0f, 0}, {4, 1, "NOISE DEC", 0.3f, 0}, {4, 2, "TRANSIENT", 0.0f, 0}, {4, 3, "TRANS LEV", 0.0f, 0},
             {4, 4, "NOISE BASE", 0.0f, 0}, {4, 5, "NOISE WIDTH", 1.0f, 0}, {4, 6, "GRAIN", 0.0f, 0}, {4, 7, "NOISE LEV", 0.0f, 0}},
            {{"TUNE", "A MOD"}, {"STIM", "SDEP"}, {"A RATIO", "A MOD"}, {"NOISE LEV", "NOISE DEC"}, {"DEC", "FOLD"}}));
        d.machines.push_back(machine("WAVETONE", false,
            {{1, 0, "TUNE 1", 0.5f, 0}, {1, 1, "WAVE 1", 0.0f, 128}, {1, 2, "PD 1", 0.5f, 0}, {1, 3, "LEV 1", 1.0f, 0},
             {1, 4, "TUNE 2", 0.5f, 0}, {1, 5, "WAVE 2", 0.0f, 128}, {1, 6, "PD 2", 0.5f, 0}, {1, 7, "LEV 2", 0.0f, 0},
             {2, 0, "OFFSET 1", 0.5f, 0}, {2, 1, "TABLE 1", 0.0f, 128}, {2, 2, "MOD", 0.0f, 4}, {2, 3, "RESET", 1.0f, 3},
             {2, 4, "OFFSET 2", 0.5f, 0}, {2, 5, "TABLE 2", 0.0f, 128}, {2, 6, "DRIFT", 0.0f, 0},
             {3, 0, "NOISE ATK", 0.0f, 0}, {3, 1, "NOISE HOLD", 1.0f, 0}, {3, 2, "NOISE DEC", 0.5f, 0}, {3, 3, "NOISE LEV", 0.0f, 0},
             {3, 4, "NOISE BASE", 0.0f, 0}, {3, 5, "NOISE WIDTH", 1.0f, 0}, {3, 6, "NOISE TYPE", 0.0f, 3}, {3, 7, "NOISE CHAR", 0.0f, 0}},
            {{"WAVE 1", "PD 1"}, {"TUNE 2", "LEV 2"}, {"MOD", "TUNE 2"}, {"TABLE 1", "WAVE 1"}, {"NOISE LEV", "NOISE CHAR"}}));
        d.machines.push_back(machine("SWARMER", false,
            {{1, 0, "TUNE", 0.5f, 0}, {1, 1, "SWARM", 0.5f, 0}, {1, 2, "DETUNE", 0.3f, 0}, {1, 3, "MIX", 0.5f, 0},
             {1, 4, "MAIN OCT", S1, 128}, {1, 5, "MAIN", 0.5f, 0}, {1, 6, "ANIM", 0.0f, 0}, {1, 7, "NOISE MOD", 0.0f, 0}},
            {{"SWARM", "DETUNE"}, {"DETUNE", "ANIM"}, {"MIX", "MAIN"}}));
        v.push_back(d);
    }
    /* how many voices, and every knob that sounds (TWIN SCAN) */
    static const std::pair<const char *, int> voices[] = {
        {"SEQUENTIAL TAKE 5", 5}, {"SEQUENTIAL FOURM", 4}, {"SEQUENTIAL PROPHET 6", 6}, {"SEQUENTIAL PROPHET 12", 12}, {"PROPHET REV2", 16},
        {"SEQUENTIAL PROPHET-5 / PROPHET-10", 10}, {"ALESIS ANDROMEDA A6", 16}, {"MOOG MATRIARCH", 1}, {"MOOG SUB 37", 1}, {"VERMONA PERFOURMER MKII", 4},
        {"DSI POLY EVOLVER", 4}, {"ARTURIA POLYBRUTE 12", 12}, {"ELEKTRON DIGITONE II", 16}};
    for (auto &d : v) {
        for (auto &n : voices)
            if (d.name == n.first)
                d.voices = n.second;
        d.panelText = builtInPanel(d.name);
        parsePanel(d.panelText, d.panel);
    }
    return v;
}

/* ========================================================================================== the plan === */
const char *groupName(int g)
{
    static const char *n[kGroups] = {"WAVES", "FILTER", "SWEEP", "KEY TRACK", "FILTER ENV", "AMP ENV", "LFO", "VELOCITY", "DRIFT", "DRIVE", "DEEP SCAN"};
    return g >= 0 && g < kGroups ? n[g] : "?";
}
const char *groupName(int g, bool drum)
{
    if (!drum)
        return groupName(g);
    static const char *n[kGroups] = {"HITS", "KNOBS", "REPEAT", "", "", "", "", "", "", "", ""};
    return g >= 0 && g < kGroups ? n[g] : "?";
}
const char *groupKey(int g)
{
    static const char *n[kGroups] = {"waves", "filter", "sweep", "keytrack", "filter_env", "amp_env", "lfo", "velocity", "drift", "drive", "deep_scan"};
    return g >= 0 && g < kGroups ? n[g] : "?";
}

std::string groupNeeds(const Device &d, int g)
{
    if (d.isDrum()) {
        if (g == G_WAVES || g == G_SWEEP)
            return {};
        if (g == G_FILTER) {
            for (auto &v : d.drums)
                if (!v.params.empty())
                    return {};
            return "A KNOB";
        }
        return "A SYNTH";
    }
    auto need = [&](int r) -> std::string { return d.ctl[(size_t)r].used() ? std::string() : std::string(roleName(r)); };
    switch (g) {
    case G_FILTER: return need(R_CUTOFF);
    case G_SWEEP:
        if (!d.ctl[R_CUTOFF].sendable())
            return d.ctl[R_CUTOFF].used() ? "CUTOFF BY MIDI" : "CUTOFF";
        return {};
    case G_KEYTRACK: {
        auto a = need(R_CUTOFF);
        return a.empty() ? need(R_KEYTRACK) : a;
    }
    case G_FENV: {
        for (int r : {R_CUTOFF, R_FENV_AMT, R_FENV_D})
            if (!d.ctl[(size_t)r].used())
                return roleName(r);
        return {};
    }
    case G_AMP:
        if (!d.ctl[R_AMP_A].used() && !d.ctl[R_AMP_R].used() && !(d.ctl[R_AMP_D].used() && d.ctl[R_AMP_S].used()))
            return "AMP ATTACK";
        return {};
    case G_LFO: {
        auto a = need(R_LFO_RATE);
        return a.empty() ? need(R_LFO_AMT) : a;
    }
    case G_DRIVE: return need(R_DRIVE);
    case G_DEEP: {
        if (!d.machines.empty())
            return {};
        int n = 0;
        for (int r = R_NOISE; r < kRoles; ++r)
            if (d.ctl[(size_t)r].sendable())
                ++n;
        return d.ctl[R_CUTOFF].sendable() && n >= 2 ? std::string() : std::string("CUTOFF AND ONE MORE BY MIDI");
    }
    default: return {};
    }
}

std::string percent(float v) { return std::to_string((int)std::lround(clamp01(v) * 100.0f)) + " %"; }
float noteHz(float note) { return 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f); }

namespace
{
std::string noteName(int n)
{
    static const char *nm[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(nm[((n % 12) + 12) % 12]) + std::to_string(n / 12 - 1);
}
} // namespace

namespace
{
int drumTest(const std::string &name)
{
    auto has = [&](const char *w) { return name.find(w) != std::string::npos; };
    if (has("PITCH") || has("TUNE") || has("FREQ"))
        return T_DPITCH;
    if (has("DECAY") || has("LENGTH") || has("RELEASE") || has("GATE"))
        return T_DDECAY;
    return T_DTONE;
}

/* a drum machine: per voice its hits at several velocities (HITS), each knob in a few positions (KNOBS: two hits each;
 * a knob turned by hand waits for GO, and goes back to where it rests afterwards), the same hit again and again (REPEAT:
 * how much an analog voice varies from hit to hit). A hit: the note 60 ms, then until it has died away. */
std::vector<Step> makeDrumPlan(const Device &d, const std::array<bool, kGroups> &groups, int detail, const Timing &t)
{
    std::vector<Step> plan;
    const float maxT = std::max(1.0f, t.maxTailS);
    {
        Step s;
        s.test = T_NOISE;
        s.group = -1;
        s.name = "NOISE FLOOR";
        s.note = -1;
        s.holdS = 1.5f;
        s.tailS = 0.0f;
        plan.push_back(s);
    }
    std::string backPrompt;   /* (a knob turned by hand: back to its rest before the next step) */
    auto hit = [&](const DrumVoice &v, int vi, int group, int test, int vel, const std::string &name) {
        Step s;
        s.group = group, s.test = test, s.voice = vi;
        s.note = v.note, s.velocity = vel;
        s.holdS = 0.06f, s.holdUntil = U_FIXED;
        s.tailS = maxT, s.tailUntil = U_SILENCE;
        s.name = v.name + " " + name;
        if (!backPrompt.empty()) {
            s.manual = true, s.prompt = backPrompt;
            backPrompt.clear();
        }
        return s;
    };
    for (int vi = 0; vi < (int)d.drums.size(); ++vi) {
        const auto &v = d.drums[(size_t)vi];
        if (groups[G_WAVES]) {
            std::vector<int> vels = detail == D_QUICK ? std::vector<int>{127, 64} : detail == D_NORMAL ? std::vector<int>{127, 100, 64, 32}
                                                                                                    : std::vector<int>{127, 112, 96, 80, 64, 48, 32, 16};
            for (int vel : vels) {
                auto s = hit(v, vi, G_WAVES, T_DHIT, vel, "VEL " + std::to_string(vel));
                s.x = (float)vel / 127.0f;
                plan.push_back(s);
            }
        }
        if (groups[G_FILTER])
            for (int pi = 0; pi < (int)v.params.size(); ++pi) {
                const auto &p = v.params[(size_t)pi];
                if (!p.ctl.used())
                    continue;
                const bool hand = p.ctl.kind == K_MANUAL;
                const int n = hand ? (detail == D_FINE ? 5 : 3) : pick(detail, 3, 5, 9);
                const int hits = detail == D_QUICK ? 1 : 2;
                const int test = drumTest(p.name);
                for (float x : spread(n))
                    for (int h = 0; h < hits; ++h) {
                        auto s = hit(v, vi, G_FILTER, test, 100, p.name + " " + percent(x));
                        s.dsets.push_back({pi, x});
                        s.x = x, s.y = (float)pi;
                        if (hand && h == 0)
                            s.manual = true, s.prompt = "Turn " + v.name + " " + p.name + " to " + percent(x);
                        plan.push_back(s);
                    }
                if (hand)
                    backPrompt = "Turn " + v.name + " " + p.name + " back to " + percent(p.ctl.base);
            }
        if (groups[G_SWEEP]) {
            const int n = pick(detail, 4, 8, 16);
            for (int k = 0; k < n; ++k) {
                auto s = hit(v, vi, G_SWEEP, T_DREP, 100, "HIT " + std::to_string(k + 1));
                s.x = (float)k;
                plan.push_back(s);
            }
        }
    }
    if (!backPrompt.empty()) {
        /* (the last knob back by hand: a step of its own, the noise floor once more) */
        Step s = plan.front();
        s.name = "DONE";
        s.manual = true, s.prompt = backPrompt;
        s.holdS = 0.3f;
        plan.push_back(s);
    }
    return plan;
}
} // namespace

std::vector<Step> makePlan(const Device &d, const std::array<bool, kGroups> &groups, int detail, const Timing &t)
{
    if (d.isDrum())
        return makeDrumPlan(d, groups, detail, t);
    std::vector<Step> plan;
    const float hs = std::max(0.25f, t.holdScale);
    const float maxT = std::max(1.0f, t.maxTailS);
    const bool hasWaves = !d.waves.empty() && d.ctl[R_WAVE].used();
    const int saw = hasWaves ? d.sawIndex() : -1;
    auto manual = [&](int r) { return d.ctl[(size_t)r].kind == K_MANUAL; };
    auto has = [&](int r) { return d.ctl[(size_t)r].used(); };
    /* a group with a knob to be turned by hand: the fewest steps (nobody turns a knob 85 times) */
    auto det = [&](std::initializer_list<int> roles) {
        for (int r : roles)
            if (manual(r))
                return -1;
        return detail;
    };
    auto add = [&](Step s) {
        if (s.name.empty())
            s.name = groupName(s.group);
        plan.push_back(std::move(s));
    };
    auto withSaw = [&](Step &s) {
        if (saw >= 0)
            s.sets.push_back({R_WAVE, (float)saw});
    };

    /* the noise floor: the input with the synth quiet */
    {
        Step s;
        s.test = T_NOISE;
        s.group = -1;
        s.name = "NOISE FLOOR";
        s.note = -1;
        s.holdS = 1.5f;
        s.tailS = 0.0f;
        add(s);
    }
    if (groups[G_WAVES]) {
        std::vector<int> notes;
        const int dt = det({R_WAVE});
        if (dt == D_QUICK)
            notes = {36, 60, 84};
        else if (dt == D_NORMAL)
            notes = {24, 36, 48, 60, 72, 84};
        else
            for (int n = 24; n <= 96; n += 6)
                notes.push_back(n);
        const int nw = hasWaves ? (int)d.waves.size() : 1;
        for (int w = 0; w < nw; ++w) {
            if (hasWaves && w == offIndex(d))
                continue;
            for (int n : notes) {
                Step s;
                s.test = T_WAVE;
                s.group = G_WAVES;
                if (hasWaves)
                    s.sets.push_back({R_WAVE, (float)w});
                s.note = n;
                s.holdS = 1.2f * hs;
                s.tailS = 0.4f;
                s.x = (float)w;
                s.y = (float)n;
                s.name = (hasWaves ? d.waves[(size_t)w].name : std::string("WAVE")) + " " + noteName(n);
                add(s);
            }
        }
    }
    if (groups[G_FILTER] && groupNeeds(d, G_FILTER).empty()) {
        const int dt = det({R_CUTOFF, R_RESO});
        const auto cuts = spread(pick(dt, 9, 17, 33));
        std::vector<float> resos = has(R_RESO) ? spread(pick(dt, 3, 5, 7)) : std::vector<float>{-1.0f};
        Step ref;
        ref.test = T_FREF;
        ref.group = G_FILTER;
        withSaw(ref);
        ref.sets.push_back({R_CUTOFF, 1.0f});
        if (has(R_RESO))
            ref.sets.push_back({R_RESO, 0.0f});
        ref.note = 36;
        ref.holdS = 1.0f * hs;
        ref.tailS = 0.3f;
        ref.x = 1.0f;
        ref.name = "FILTER REFERENCE (OPEN)";
        add(ref);
        /* (the knob turned by hand changes least often: the outer loop) */
        std::vector<std::pair<float, float>> pairs;
        if (manual(R_CUTOFF) && !manual(R_RESO))
            for (float c : cuts)
                for (float r : resos)
                    pairs.push_back({c, r});
        else
            for (float r : resos)
                for (float c : cuts)
                    pairs.push_back({c, r});
        for (auto [c, r] : pairs) {
            Step s;
            s.test = T_FILTER;
            s.group = G_FILTER;
            withSaw(s);
            s.sets.push_back({R_CUTOFF, c});
            if (r >= 0.0f)
                s.sets.push_back({R_RESO, r});
            s.note = 36;
            s.holdS = 0.9f * hs;
            s.tailS = 0.25f;
            s.x = c;
            s.y = r < 0.0f ? 0.0f : r;
            s.name = "CUTOFF " + percent(c) + (r >= 0.0f ? "  RESO " + percent(r) : "");
            add(s);
        }
        /* the filter on its own: no oscillator, the resonance near and at full. Where it starts to sing, how loud,
         * how it tracks the cutoff (when the device knows how to mute its oscillators) */
        if (dt > D_QUICK && !d.mute.empty() && has(R_RESO) && !manual(R_RESO) && !manual(R_CUTOFF)) {
            const std::vector<float> sres = dt == D_FINE ? std::vector<float>{0.84f, 0.88f, 0.92f, 0.96f, 1.0f} : std::vector<float>{0.88f, 0.94f, 1.0f};
            for (float r : sres)
                for (float c : spread(pick(dt, 3, 5, 9))) {
                    Step s;
                    s.test = T_SELFOSC;
                    s.group = G_FILTER;
                    s.mute = true;
                    s.sets = {{R_CUTOFF, c}, {R_RESO, r}};
                    if (has(R_NOISE))
                        s.sets.push_back({R_NOISE, 0.0f});
                    s.note = 48;
                    s.holdS = 1.5f * hs;
                    s.tailS = 0.4f;
                    s.x = c, s.y = r;
                    s.name = "SELF-OSC CUTOFF " + percent(c) + "  RESO " + percent(r);
                    add(s);
                }
        }
        /* the filter on noise: smooth, every frequency at once (when the oscillator can be switched off) */
        const int off = hasWaves ? offIndex(d) : -1;
        if (dt > D_QUICK && off >= 0 && has(R_NOISE) && !manual(R_NOISE) && !manual(R_CUTOFF)) {
            Step nr;
            nr.test = T_FNOISE_REF;
            nr.group = G_FILTER;
            nr.sets = {{R_WAVE, (float)off}, {R_NOISE, 1.0f}, {R_CUTOFF, 1.0f}};
            if (has(R_RESO))
                nr.sets.push_back({R_RESO, 0.0f});
            nr.note = 48;
            nr.holdS = 1.5f * hs;
            nr.tailS = 0.25f;
            nr.x = 1.0f;
            nr.name = "NOISE REFERENCE (OPEN)";
            add(nr);
            std::vector<float> nres = has(R_RESO) ? std::vector<float>{0.0f, 0.5f} : std::vector<float>{-1.0f};
            for (float r : nres)
                for (float c : cuts) {
                    Step s = nr;
                    s.test = T_FNOISE;
                    s.sets = {{R_WAVE, (float)off}, {R_NOISE, 1.0f}, {R_CUTOFF, c}};
                    if (r >= 0.0f)
                        s.sets.push_back({R_RESO, r});
                    s.holdS = 1.2f * hs;
                    s.x = c;
                    s.y = r < 0.0f ? 0.0f : r;
                    s.name = "NOISE  CUTOFF " + percent(c) + (r >= 0.0f ? "  RESO " + percent(r) : "");
                    add(s);
                }
        }
    }
    if (groups[G_SWEEP] && groupNeeds(d, G_SWEEP).empty()) {
        std::vector<float> resos = has(R_RESO) && !manual(R_RESO) ? std::vector<float>{0.0f, 0.7f} : std::vector<float>{-1.0f};
        for (float r : resos) {
            Step s;
            s.test = T_SWEEP;
            s.group = G_SWEEP;
            withSaw(s);
            s.sets.push_back({R_CUTOFF, 0.0f});
            if (r >= 0.0f)
                s.sets.push_back({R_RESO, r});
            s.note = 36;
            s.holdS = (detail == D_FINE ? 16.0f : 8.0f) * hs;
            s.tailS = 0.3f;
            s.sweepRole = R_CUTOFF;
            s.y = r < 0.0f ? 0.0f : r;
            s.name = "CUTOFF SWEEP" + (r >= 0.0f ? "  RESO " + percent(r) : "");
            add(s);
        }
    }
    if (groups[G_KEYTRACK] && groupNeeds(d, G_KEYTRACK).empty()) {
        const int dt = det({R_KEYTRACK, R_CUTOFF});
        const auto kts = spread(pick(dt, 2, 3, 5));
        std::vector<int> notes = dt == D_QUICK ? std::vector<int>{36, 84} : (dt == D_NORMAL ? std::vector<int>{36, 60, 84} : std::vector<int>{24, 36, 48, 60, 72, 84, 96});
        for (float k : kts)
            for (int n : notes) {
                Step s;
                s.test = T_KEYTRACK;
                s.group = G_KEYTRACK;
                withSaw(s);
                s.sets.push_back({R_CUTOFF, 0.35f});
                if (has(R_RESO))
                    s.sets.push_back({R_RESO, 0.3f});
                s.sets.push_back({R_KEYTRACK, k});
                s.note = n;
                s.holdS = 0.9f * hs;
                s.tailS = 0.25f;
                s.x = k;
                s.y = (float)n;
                s.name = "KEY TRACK " + percent(k) + "  " + noteName(n);
                add(s);
            }
    }
    if (groups[G_FENV] && groupNeeds(d, G_FENV).empty()) {
        const int dt = det({R_FENV_D, R_FENV_A, R_CUTOFF, R_FENV_AMT});
        const auto vals = spread(pick(dt, 3, 6, 11));
        auto base = [&](Step &s) {
            s.group = G_FENV;
            withSaw(s);
            s.sets.push_back({R_CUTOFF, 0.12f});
            if (has(R_RESO))
                s.sets.push_back({R_RESO, 0.2f});
            s.sets.push_back({R_FENV_AMT, 1.0f});
            s.note = 36;
            s.holdUntil = U_PLATEAU;
            s.holdS = maxT;   /* (a long decay needs the time; the step ends as soon as it has settled) */
            s.tailS = 0.3f;
        };
        for (float v : vals) {
            Step s;
            base(s);
            s.test = T_FENV_D;
            if (has(R_FENV_A))
                s.sets.push_back({R_FENV_A, 0.0f});
            if (has(R_FENV_S))
                s.sets.push_back({R_FENV_S, 0.0f});
            s.sets.push_back({R_FENV_D, v});
            /* a fixed hold, not "until settled": a filter closing slowly barely moves the level, which read as
               settled at once (a decay of 2 ms). Longer for longer settings, at most MAX TAIL */
            s.holdUntil = U_FIXED;
            s.holdS = std::min(maxT, 0.6f + 25.0f * v * v * v);
            s.x = v;
            s.name = "FILTER DECAY " + percent(v);
            add(s);
        }
        if (has(R_FENV_A))
            for (float v : vals) {
                Step s;
                base(s);
                s.test = T_FENV_A;
                s.sets.push_back({R_FENV_A, v});
                if (has(R_FENV_S))
                    s.sets.push_back({R_FENV_S, 1.0f});
                else
                    s.sets.push_back({R_FENV_D, 1.0f});
                /* a fixed hold here too: early in a slow attack the filter is still shut and the level stands still, which
                   read as settled (a Take 5's attack at 100 % was cut off after half a second) */
                s.holdUntil = U_FIXED;
                s.holdS = std::min(maxT, 0.6f + 25.0f * v * v * v);
                s.x = v;
                s.name = "FILTER ATTACK " + percent(v);
                add(s);
            }
    }
    if (groups[G_AMP] && groupNeeds(d, G_AMP).empty()) {
        const int dt = det({R_AMP_A, R_AMP_D, R_AMP_S, R_AMP_R});
        const auto vals = spread(pick(dt, 3, 8, 13));
        auto base = [&](Step &s) {
            s.group = G_AMP;
            withSaw(s);
            s.note = 48;
            s.tailS = 0.3f;
        };
        if (has(R_AMP_A))
            for (float v : vals) {
                Step s;
                base(s);
                s.test = T_AMP_A;
                s.sets.push_back({R_AMP_A, v});
                if (has(R_AMP_S))
                    s.sets.push_back({R_AMP_S, 1.0f});
                if (has(R_AMP_R))
                    s.sets.push_back({R_AMP_R, 0.0f});
                s.holdUntil = U_PLATEAU;
                s.holdS = maxT;
                s.x = v;
                s.name = "AMP ATTACK " + percent(v);
                add(s);
            }
        if (has(R_AMP_D) && has(R_AMP_S))
            for (float v : vals) {
                Step s;
                base(s);
                s.test = T_AMP_D;
                if (has(R_AMP_A))
                    s.sets.push_back({R_AMP_A, 0.0f});
                s.sets.push_back({R_AMP_S, 0.0f});
                s.sets.push_back({R_AMP_D, v});
                if (has(R_AMP_R))
                    s.sets.push_back({R_AMP_R, 0.0f});
                s.holdUntil = U_SILENCE;
                s.holdS = maxT;
                s.x = v;
                s.name = "AMP DECAY " + percent(v);
                add(s);
            }
        if (has(R_AMP_R))
            for (float v : vals) {
                Step s;
                base(s);
                s.test = T_AMP_R;
                if (has(R_AMP_A))
                    s.sets.push_back({R_AMP_A, 0.0f});
                if (has(R_AMP_S))
                    s.sets.push_back({R_AMP_S, 1.0f});
                s.sets.push_back({R_AMP_R, v});
                s.holdS = 0.6f;
                s.tailUntil = U_SILENCE;
                s.tailS = maxT;
                s.x = v;
                s.name = "AMP RELEASE " + percent(v);
                add(s);
            }
    }
    if (groups[G_LFO] && groupNeeds(d, G_LFO).empty()) {
        const int dt = det({R_LFO_RATE, R_LFO_AMT});
        for (float v : spread(pick(dt, 3, 8, 13))) {
            Step s;
            s.test = T_LFO;
            s.group = G_LFO;
            withSaw(s);
            s.sets.push_back({R_LFO_AMT, 0.15f});
            s.sets.push_back({R_LFO_RATE, v});
            s.note = 60;
            s.holdS = (v < 0.2f ? 8.0f : (detail == D_FINE ? 6.0f : 4.0f)) * hs;
            s.tailS = 0.2f;
            s.x = v;
            s.name = "LFO RATE " + percent(v);
            add(s);
        }
    }
    if (groups[G_VELO]) {
        std::vector<int> vels = detail == D_QUICK ? std::vector<int>{32, 80, 127} : (detail == D_NORMAL ? std::vector<int>{16, 32, 48, 64, 80, 96, 112, 127} : std::vector<int>{});
        if (vels.empty())
            for (int v = 8; v <= 128; v += 8)
                vels.push_back(std::min(127, v));
        for (int v : vels) {
            Step s;
            s.test = T_VELO;
            s.group = G_VELO;
            withSaw(s);
            /* the filter half shut and its envelope held up: a synth whose velocity moves the filter amount
               (Sequential) shows it as brightness, not only as level */
            if (has(R_CUTOFF))
                s.sets.push_back({R_CUTOFF, 0.3f});
            if (has(R_RESO))
                s.sets.push_back({R_RESO, 0.0f});
            if (has(R_FENV_AMT))
                s.sets.push_back({R_FENV_AMT, 1.0f});
            if (has(R_FENV_A))
                s.sets.push_back({R_FENV_A, 0.0f});
            if (has(R_FENV_S))
                s.sets.push_back({R_FENV_S, 1.0f});
            else if (has(R_FENV_D))
                s.sets.push_back({R_FENV_D, 1.0f});
            s.note = 60;
            s.velocity = v;
            s.holdS = 0.8f * hs;
            s.tailS = 0.3f;
            s.x = (float)v / 127.0f;
            s.name = "VELOCITY " + std::to_string(v);
            add(s);
        }
    }
    if (groups[G_DRIFT]) {
        const int n = pick(detail, 8, 16, 32);
        for (int i = 0; i < n; ++i) {
            Step s;
            s.test = T_DRIFT;
            s.group = G_DRIFT;
            withSaw(s);
            s.note = 48;
            s.holdS = 0.6f * hs;
            s.tailS = 0.25f;
            s.x = (float)i;
            s.name = "DRIFT " + std::to_string(i + 1) + " / " + std::to_string(n);
            add(s);
        }
    }
    if (groups[G_DRIVE] && groupNeeds(d, G_DRIVE).empty()) {
        /* (and at a fine detail once more with the resonance up: how the peak reacts to a hot filter) */
        const std::vector<float> dres = has(R_RESO) && !manual(R_RESO) && det({R_DRIVE}) == D_FINE ? std::vector<float>{0.0f, 0.67f} : std::vector<float>{0.0f};
        for (float dr : dres)
        for (float v : spread(pick(det({R_DRIVE}), 3, 5, 9))) {
            Step s;
            s.test = T_DRIVE;
            s.group = G_DRIVE;
            withSaw(s);
            s.sets.push_back({R_DRIVE, v});
            if (has(R_CUTOFF))
                s.sets.push_back({R_CUTOFF, 0.5f});   /* (half open: what the drive adds is heard, not filtered away) */
            if (has(R_RESO))
                s.sets.push_back({R_RESO, dr});
            s.note = 36;
            s.holdS = 0.9f * hs;
            s.tailS = 0.25f;
            s.x = v, s.y = dr;
            s.name = "DRIVE " + percent(v) + (dr > 0.0f ? "  RESO " + percent(dr) : "");
            add(s);
        }
        /* how DRIVE, RESONANCE and CUTOFF act on each other: a hot filter can swallow its own resonance (a grid,
           with the cutoff by MIDI; at QUICK it is left out) */
        if (has(R_RESO) && !manual(R_RESO) && has(R_CUTOFF) && !manual(R_CUTOFF) && !manual(R_DRIVE) && detail != D_QUICK)
            for (float cut : {0.3f, 0.55f, 0.8f})
                for (float dr : {0.0f, 0.33f, 0.67f, 0.85f})
                    for (float v : {0.0f, 0.5f, 1.0f}) {
                        Step s;
                        s.test = T_DRIVE;
                        s.group = G_DRIVE;
                        withSaw(s);
                        s.sets.push_back({R_DRIVE, v});
                        s.sets.push_back({R_CUTOFF, cut});
                        s.sets.push_back({R_RESO, dr});
                        s.note = 36;
                        s.holdS = 1.0f * hs;
                        s.tailS = 0.25f;
                        s.x = v, s.y = dr;
                        s.name = "DRIVE " + percent(v) + "  RESO " + percent(dr) + "  CUTOFF " + percent(cut);
                        add(s);
                    }
    }

    /* the same plain note again and again through the run: if it comes back different, something moved (RUN CHECK) */
    bool anyHand = false;
    for (int r = 0; r < kRoles; ++r)
        anyHand = anyHand || manual(r);
    if (!anyHand && plan.size() > 20) {
        std::vector<Step> with;
        int refs = 0;
        for (size_t i = 0; i < plan.size(); ++i) {
            with.push_back(plan[i]);
            if (i % 24 == 0 || i + 1 == plan.size()) {
                Step s;
                s.test = T_DANCHOR;
                s.group = G_DRIFT;
                withSaw(s);
                s.note = 48;
                s.holdS = 0.6f * hs;
                s.tailS = 0.25f;
                s.x = (float)refs;
                s.name = "REFERENCE " + std::to_string(++refs);
                with.push_back(s);
            }
        }
        plan = std::move(with);
    }

    /* knobs turned by hand: a step waits for GO when one of them is to be somewhere else than in the step before */
    std::array<float, kRoles> state;
    state.fill(-1.0f);
    for (auto &s : plan) {
        std::array<float, kRoles> want;
        for (int r = 0; r < kRoles; ++r)
            want[(size_t)r] = d.ctl[(size_t)r].base;
        for (auto &st : s.sets)
            want[(size_t)st.role] = st.v;
        std::string prompt;
        for (int r = 0; r < kRoles; ++r) {
            if (!manual(r) || std::fabs(want[(size_t)r] - state[(size_t)r]) < 1.0e-4f)
                continue;
            std::string what = r == R_WAVE && hasWaves ? d.waves[(size_t)std::clamp((int)want[(size_t)r], 0, (int)d.waves.size() - 1)].name : percent(want[(size_t)r]);
            prompt += (prompt.empty() ? "" : ", ") + std::string(roleName(r)) + " to " + what;
            state[(size_t)r] = want[(size_t)r];
        }
        if (!prompt.empty()) {
            s.manual = true;
            s.prompt = "Turn " + prompt;
        }
    }
    return plan;
}

/* ============================================================================================ DEEP SCAN === */
namespace
{
/* (its own small generator: the same numbers on every computer, so a plugin can rebuild the very same patches) */
struct Rng {
    uint32_t x;
    uint32_t next()
    {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        return x;
    }
    float unit() { return (float)(next() >> 8) / 16777216.0f; }
    int below(int n) { return n <= 1 ? 0 : (int)(next() % (uint32_t)n); }
};
/* where a knob is sensible at random: envelope times not so long that a note is all attack, enough sustain to hear */
void deepRange(int r, float &lo, float &hi)
{
    lo = 0.0f, hi = 1.0f;
    switch (r) {
    case R_CUTOFF: lo = 0.15f; break;
    case R_FENV_A:
    case R_FENV_D:
    case R_FENV_R:
    case R_AMP_D: hi = 0.7f; break;
    case R_AMP_A: hi = 0.5f; break;
    case R_AMP_R: hi = 0.6f; break;
    case R_AMP_S: lo = 0.35f; break;
    case R_NOISE: hi = 0.6f; break;
    default: break;
    }
}
} // namespace

uint32_t deepSeed(const Device &d)
{
    uint32_t h = 2166136261u;   /* (FNV-1a of the device's name) */
    for (unsigned char c : d.name)
        h = (h ^ c) * 16777619u;
    return h ? h : 1u;
}

constexpr int kChordVolume = 64;
namespace
{
/* MACHINE SCAN (DEEP SCAN on a synth with machines): per machine, picked by hand first */
std::vector<Step> makeMachinePlan(const Device &d, int detail, const Timing &t)
{
    std::vector<Step> plan;
    const float hs = std::max(0.25f, t.holdScale);
    const float maxT = std::max(1.0f, t.maxTailS);
    {
        Step s;
        s.test = T_NOISE, s.group = -1, s.name = "NOISE FLOOR", s.note = -1, s.holdS = 1.5f, s.tailS = 0.0f;
        plan.push_back(s);
    }
    Rng rng{deepSeed(d)};
    for (int mi = 0; mi < (int)d.machines.size(); ++mi) {
        const SynthMachine &m = d.machines[(size_t)mi];
        int sinceRef = 0, refs = 0;
        auto note = [&](int test, int nt, const std::string &name) {
            Step s;
            s.group = G_DEEP, s.test = test, s.machine = mi;
            s.note = nt, s.velocity = 100;
            if (m.drum) {
                s.holdS = 0.08f, s.holdUntil = U_FIXED;
                s.tailS = maxT, s.tailUntil = U_SILENCE;
            } else {
                s.holdS = 1.2f * hs, s.holdUntil = U_FIXED;
                s.tailS = std::min(maxT, 3.0f), s.tailUntil = U_SILENCE;
            }
            s.name = m.name + "  " + name;
            return s;
        };
        auto ref = [&](int nt) {
            auto s = note(T_MREF, nt, "REFERENCE " + noteName(nt));
            s.x = (float)refs++;
            plan.push_back(s);
            sinceRef = 0;
        };
        auto add = [&](Step s) {
            if (sinceRef >= 30)
                ref(48);   /* (the same patch again: how the synth drifts) */
            plan.push_back(std::move(s));
            ++sinceRef;
        };
        /* the machine picked by hand, then its rest at several notes */
        {
            auto s = note(T_MSELECT, 48, "PICKED");
            s.manual = true, s.prompt = m.prompt;
            plan.push_back(s);
        }
        for (int nt : detail == D_QUICK ? std::vector<int>{36, 60, 84} : std::vector<int>{24, 36, 48, 60, 72, 84, 96})
            ref(nt);
        for (int v : {127, 64, 32}) {
            auto s = note(T_MREF, 48, "VEL " + std::to_string(v));
            s.velocity = v, s.x = -1.0f;
            add(s);
        }
        /* every knob in steps (a switch: each of its values) */
        for (int pi = 0; pi < (int)m.params.size(); ++pi) {
            const MachineParam &p = m.params[(size_t)pi];
            if (!p.ctl.sendable())
                continue;
            std::vector<float> xs;
            if (p.steps > 1)
                for (int k = 0; k < p.steps; ++k)
                    xs.push_back((float)k / (float)(p.steps - 1));
            else
                xs = spread(pick(detail, 5, 9, 17));
            for (float x : xs) {
                auto s = note(T_MKNOB, 48, p.name + " " + (p.steps > 1 ? std::to_string(p.ctl.raw(x)) : percent(x)));
                s.dsets.push_back({pi, x});
                s.x = x, s.y = (float)pi;
                add(s);
            }
        }
        /* knobs that act on each other, on a grid (two notes but at QUICK) */
        const int gridN = pick(detail, 3, 5, 5);
        for (auto &pr : m.pairs)
            for (int nt : detail == D_QUICK ? std::vector<int>{48} : std::vector<int>{36, 60})
                for (float y : spread(gridN))
                    for (float x : spread(gridN)) {
                        const auto &pa = m.params[(size_t)pr.first], &pb = m.params[(size_t)pr.second];
                        auto s = note(T_MPAIR, nt, pa.name + " " + percent(x) + "  " + pb.name + " " + percent(y) + "  " + noteName(nt));
                        s.dsets.push_back({pr.first, x});
                        s.dsets.push_back({pr.second, y});
                        s.x = x, s.y = y;
                        add(s);
                    }
        /* every knob at random at once (a Latin hypercube), notes C2 .. C6, every tenth kept back as the check */
        const int n = pick(detail, 24, 60, 120);
        std::vector<std::vector<int>> perm;
        for (size_t k = 0; k < m.params.size() + 1; ++k) {
            std::vector<int> v((size_t)n);
            for (int i = 0; i < n; ++i)
                v[(size_t)i] = i;
            for (int i = n - 1; i > 0; --i)
                std::swap(v[(size_t)i], v[(size_t)rng.below(i + 1)]);
            perm.push_back(v);
        }
        for (int i = 0; i < n; ++i) {
            const float un = ((float)perm.back()[(size_t)i] + 0.5f) / (float)n;
            auto s = note(T_MRAND, 36 + (int)std::lround(un * 48.0f), "PATCH " + std::to_string(i + 1) + " / " + std::to_string(n));
            for (int pi = 0; pi < (int)m.params.size(); ++pi)
                if (m.params[(size_t)pi].ctl.sendable())
                    s.dsets.push_back({pi, ((float)perm[(size_t)pi][(size_t)i] + rng.unit()) / (float)n});
            s.holdout = i % 10 == 9;
            if (s.holdout)
                s.name += "  (CHECK)";
            s.x = (float)i;
            add(s);
        }
        ref(48);
    }
    return plan;
}
} // namespace

std::vector<Step> makeDeepPlan(const Device &d, int detail, const Timing &t)
{
    if (!d.machines.empty())
        return makeMachinePlan(d, detail, t);
    std::vector<Step> plan;
    if (d.isDrum() || !groupNeeds(d, G_DEEP).empty())
        return plan;
    const float hs = std::max(0.25f, t.holdScale);
    const float maxT = std::max(1.0f, t.maxTailS);
    auto ok = [&](int r) { return d.ctl[(size_t)r].sendable(); };
    const bool hasWaves = !d.waves.empty() && ok(R_WAVE);
    const int saw = hasWaves ? d.sawIndex() : -1;
    auto base = [&](Step &s) {
        s.group = G_DEEP;
        if (saw >= 0)
            s.sets.push_back({R_WAVE, (float)saw});
    };
    int sinceAnchor = 0, anchors = 0;
    auto anchor = [&] {
        Step s;
        base(s);
        s.test = T_DANCHOR;
        if (ok(R_CUTOFF))
            s.sets.push_back({R_CUTOFF, 0.5f});
        s.note = 48;
        s.holdS = 0.6f * hs;
        s.tailS = 0.25f;
        s.x = (float)anchors;
        s.name = "REFERENCE " + std::to_string(++anchors);
        plan.push_back(s);
        sinceAnchor = 0;
    };
    auto add = [&](Step s) {
        if (sinceAnchor >= 30)
            anchor();
        plan.push_back(std::move(s));
        ++sinceAnchor;
    };
    {
        Step s;
        s.test = T_NOISE, s.group = -1, s.name = "NOISE FLOOR", s.note = -1, s.holdS = 1.5f, s.tailS = 0.0f;
        plan.push_back(s);
    }
    anchor();

    /* 1. pairs that act on each other, on a grid */
    struct Pair {
        int a, b;
    };
    std::vector<Pair> pairs;
    for (Pair p : {Pair{R_CUTOFF, R_RESO}, Pair{R_DRIVE, R_RESO}, Pair{R_CUTOFF, R_DRIVE}, Pair{R_CUTOFF, R_FENV_AMT}, Pair{R_FENV_AMT, R_FENV_D},
                   Pair{R_RESO, R_FENV_AMT}, Pair{R_CUTOFF, R_KEYTRACK}})
        if (ok(p.a) && ok(p.b))
            pairs.push_back(p);
    pairs.resize(std::min(pairs.size(), (size_t)pick(detail, 3, 5, 6)));
    const int gridN = pick(detail, 3, 5, 5);
    const std::vector<int> gridNotes = detail == D_QUICK ? std::vector<int>{48} : (detail == D_FINE ? std::vector<int>{36, 60, 84} : std::vector<int>{36, 60});
    for (const Pair &p : pairs) {
        const bool env = p.a == R_FENV_AMT || p.b == R_FENV_AMT || p.a == R_FENV_D || p.b == R_FENV_D;
        for (int nt : gridNotes)
            for (float y : spread(gridN))
                for (float x : spread(gridN)) {
                    Step s;
                    base(s);
                    s.test = T_DPAIR;
                    s.sets.push_back({p.a, x});
                    s.sets.push_back({p.b, y});
                    /* (the filter half shut where the pair has no cutoff of its own: what the other two do is heard) */
                    if (p.a != R_CUTOFF && p.b != R_CUTOFF && ok(R_CUTOFF))
                        s.sets.push_back({R_CUTOFF, env ? 0.25f : 0.5f});
                    if (env && p.a != R_FENV_D && p.b != R_FENV_D && ok(R_FENV_D))
                        s.sets.push_back({R_FENV_D, 0.4f});
                    if (env && ok(R_FENV_S))
                        s.sets.push_back({R_FENV_S, 0.0f});
                    s.note = nt;
                    s.holdS = (env ? 1.2f : 0.7f) * hs;
                    s.tailS = 0.3f;
                    s.x = x, s.y = y, s.roleX = p.a, s.roleY = p.b;
                    s.name = std::string(roleName(p.a)) + " " + percent(x) + "  " + roleName(p.b) + " " + percent(y) + "  " + noteName(nt);
                    add(s);
                }
    }

    /* 2. every knob at random at once (a Latin hypercube: each knob's range cut into as many slices as there are
     *    patches, every slice used once); notes and velocities spread the same way */
    std::vector<int> roles;
    for (int r = R_NOISE; r < kRoles; ++r)
        if (r != R_LFO_RATE && r != R_LFO_AMT && ok(r))
            roles.push_back(r);
    Rng rng{deepSeed(d)};
    const int nRand = pick(detail, 50, 120, 240), nPoly = pick(detail, 0, 6, 12);
    const int total = nRand + nPoly;
    auto strata = [&] {
        std::vector<int> v((size_t)total);
        for (int i = 0; i < total; ++i)
            v[(size_t)i] = i;
        for (int i = total - 1; i > 0; --i)
            std::swap(v[(size_t)i], v[(size_t)rng.below(i + 1)]);
        return v;
    };
    std::vector<std::vector<int>> perm;
    for (size_t k = 0; k < roles.size() + 2; ++k)
        perm.push_back(strata());
    static const int velos[3] = {45, 90, 127};
    for (int i = 0; i < total; ++i) {
        const bool poly = i >= nRand;
        Step s;
        s.group = G_DEEP;
        s.test = poly ? T_DPOLY : T_DRAND;
        if (hasWaves)
            s.sets.push_back({R_WAVE, (float)rng.below((int)d.waves.size())});
        for (size_t k = 0; k < roles.size(); ++k) {
            float lo, hi;
            deepRange(roles[k], lo, hi);
            const float u = ((float)perm[k][(size_t)i] + rng.unit()) / (float)total;
            s.sets.push_back({roles[k], lo + (hi - lo) * u});
        }
        const float un = ((float)perm[roles.size()][(size_t)i] + 0.5f) / (float)total;
        s.note = poly ? 48 : 36 + (int)std::lround(un * 48.0f);   /* (C2 .. C6) */
        if (poly) {
            s.chord = {55, 60, 64};
            s.volume = kChordVolume;   /* (four voices: turned down by MIDI, so they don't clip the input) */
        }
        s.velocity = velos[perm[roles.size() + 1][(size_t)i] % 3];
        s.holdS = 2.5f * hs;
        s.holdUntil = U_PLATEAU;
        s.tailS = std::min(maxT, 4.0f);
        s.tailUntil = U_SILENCE;
        s.holdout = !poly && i % 10 == 9;
        s.x = (float)i;
        s.name = std::string(poly ? "CHORD " : "PATCH ") + std::to_string(poly ? i - nRand + 1 : i + 1) + " / " + std::to_string(poly ? nPoly : nRand) + (s.holdout ? "  (CHECK)" : "");
        if (poly && i == nRand) {
            /* before the chords: one note at full MIDI volume and at the chords' volume - how much quieter the chords
               were made, measured (the package adds it back: chordGainDb) */
            for (int v : {127, kChordVolume}) {
                Step g = s;
                g.test = T_DANCHOR;
                g.chord.clear();
                g.volume = v;
                g.holdout = false;
                g.name = v == 127 ? "CHORD GAIN A (FULL)" : "CHORD GAIN B (CHORD VOLUME)";
                add(g);
            }
        }
        add(s);
    }

    /* 3. two knobs moving on a held note, at different speeds: every combination of their positions passes by */
    int moves = 0;
    const int nMove = pick(detail, 1, 3, 5);
    for (const Pair &p : pairs) {
        if (moves >= nMove || p.a == R_KEYTRACK || p.b == R_KEYTRACK)
            continue;
        Step s;
        base(s);
        s.test = T_DMOVE;
        if (p.a != R_CUTOFF && p.b != R_CUTOFF && ok(R_CUTOFF))
            s.sets.push_back({R_CUTOFF, 0.5f});
        s.sweepRole = p.a, s.sweepFrom = 0.0f, s.sweepTo = 1.0f, s.sweepCycles = 1.0f;
        s.sweepRole2 = p.b, s.sweepFrom2 = 0.0f, s.sweepTo2 = 1.0f, s.sweepCycles2 = 3.5f;
        s.roleX = p.a, s.roleY = p.b;
        s.note = 48;
        s.holdS = detail == D_FINE ? 12.0f : 8.0f;
        s.tailS = 0.3f;
        s.x = (float)moves;
        s.name = std::string("MOVING ") + roleName(p.a) + " + " + roleName(p.b);
        add(s);
        ++moves;
    }
    anchor();
    return plan;
}

double estimateSeconds(const std::vector<Step> &plan, const Timing &t)
{
    double s = 0.0;
    for (auto &st : plan) {
        s += (st.settleS >= 0.0f ? st.settleS : t.settleS) + t.preS + t.gapS;
        s += st.holdUntil == U_FIXED ? st.holdS : std::min(st.holdS, 3.0f);
        s += st.tailUntil == U_FIXED ? st.tailS : std::min(st.tailS, 2.5f);
        if (st.manual)
            s += 8.0;
    }
    return s;
}

/* ============================================================================================== MIDI === */
void controlMessages(const Control &c, int channel, int v, std::vector<Msg> &out)
{
    const uint8_t st = (uint8_t)(0xB0 | ((channel - 1) & 15));
    if (c.kind == K_CC) {
        out.push_back({{st, (uint8_t)(c.number & 127), (uint8_t)std::clamp(v, 0, 127)}});
    } else if (c.kind == K_NRPN) {
        v = std::clamp(v, 0, c.msbOnly ? 127 : 16383);
        out.push_back({{st, 99, (uint8_t)((c.number >> 7) & 127)}});
        out.push_back({{st, 98, (uint8_t)(c.number & 127)}});
        if (c.msbOnly)
            out.push_back({{st, 6, (uint8_t)v}});
        else {
            out.push_back({{st, 6, (uint8_t)((v >> 7) & 127)}});
            out.push_back({{st, 38, (uint8_t)(v & 127)}});
        }
    }
}

void fixedMessages(const Fixed &f, int channel, std::vector<Msg> &out)
{
    Control c;
    c.kind = f.kind;
    c.number = f.number;
    controlMessages(c, channel, f.value, out);
}

/* ============================================================================================ Runner === */
void Runner::prepare(double sampleRate, float maxStepSeconds)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxLen = (int)(sr * (double)maxStepSeconds);
    for (auto &t : slots) {
        t.l.assign((size_t)maxLen, 0.0f);
        t.r.assign((size_t)maxLen, 0.0f);
    }
    for (auto &s : slotState)
        s = 0;
    win.assign((size_t)std::max(16, (int)(sr * 0.02)), 0.0f);
    msgs.reserve(1024);
}

bool Runner::start(const Device &d, std::vector<Step> plan, int ch, const Timing &t, bool growing)
{
    if (state.load() == RUNNING || state.load() == WAIT_GO || maxLen <= 0)
        return false;
    dev = d;
    open = growing;
    steps = std::move(plan);
    tim = t;
    channel = std::clamp(ch, 1, 16);
    lastRaw.fill(-1);
    gone = -1;
    for (auto &s : slotState)
        s = 0;
    stopReq = false;
    goReq = false;
    quietAlarm = false;
    clipAlarm = false;
    clipRun = 0;
    refPeak = -200.0f;
    skipReq = false;
    paused = false;
    cur = -1;
    slot = -1;
    phase = P_START;
    if (open.load())
        steps.reserve(std::max(kMaxSteps, steps.size()));   /* (append: the audio thread reads while it grows, it must not move) */
    waitingMore = false;
    panelNow.assign(dev.panel.state.size(), -1);
    panelSent = 0;
    msgs.reserve(std::max<size_t>(1024, 8 * dev.panel.state.size()));
    stepsTotal = (int)steps.size();
    stepIndex = -1;
    stepProgress = 0.0f;
    clipped = false;
    midiSent = 0;
    state = RUNNING;
    return true;
}

bool Runner::append(const std::vector<Step> &more)
{
    if (steps.size() + more.size() > steps.capacity())
        return false;
    for (auto &s : more)
        steps.push_back(s);
    waitingMore = false;
    stepsTotal.store((int)steps.size(), std::memory_order_release);
    return true;
}

float Runner::windowDb() const { return winCount > 0 ? toDb(winSum / (double)winCount) : -140.0f; }

void Runner::beginStep(MidiSink &out, int offset)
{
    const Step &s = steps[(size_t)cur];
    msgs.clear();
    if (s.keepPatch) {
        /* (PRESETS) the synth's own patch: its program, nothing else */
        const uint8_t ch = (uint8_t)((channel - 1) & 15);
        if (s.program >= 0) {
            if (s.bank >= 0) {
                msgs.push_back(Msg{{(uint8_t)(0xB0 | ch), 0, 0}});
                msgs.push_back(Msg{{(uint8_t)(0xB0 | ch), 32, (uint8_t)std::clamp(s.bank, 0, 127)}});
            }
            msgs.push_back(Msg{{(uint8_t)(0xC0 | ch), (uint8_t)std::clamp(s.program, 0, 127), 0}});
        }
        for (auto &m : msgs)
            out.send(offset, m);
        midiSent += (int)msgs.size();
        return;
    }
    if (s.panel) {
        /* (TWIN SCAN) the whole panel at rest but what this step sets; only what changes is sent, all of it now and then */
        if (panelSent++ % 40 == 0)
            std::fill(panelNow.begin(), panelNow.end(), -1);
        for (size_t i = 0; i < dev.panel.state.size(); ++i) {
            const auto &st = dev.panel.state[i];
            int raw = st.rest;
            for (auto &p : s.pset)
                if (p.first == (int)i)
                    raw = p.second;
            if (raw == panelNow[i])
                continue;
            panelNow[i] = raw;
            Control c;
            c.kind = st.kind, c.number = st.number, c.msbOnly = st.msbOnly;
            controlMessages(c, channel, raw, msgs);
        }
        for (auto &m : msgs)
            out.send(offset, m);
        midiSent += (int)msgs.size();
        return;
    }
    /* the fixed settings: at the start, and now and then again (a synth that was touched in between) */
    const bool wasMuted = cur > 0 && steps[(size_t)cur - 1].mute;
    if (cur == 0 || cur % 25 == 0 || (wasMuted && !s.mute))   /* (after a muted step: the oscillators back) */
        for (auto &f : dev.fixed)
            fixedMessages(f, channel, msgs);
    if (s.mute)
        for (auto &f : dev.mute)
            fixedMessages(f, channel, msgs);
    /* the MIDI volume (CC 7): set on every run's first step (LEVEL CHECK included) and whenever it changes, so every step
       plays at a known volume - a synth's own volume knob is overridden by it (Take 5: 127 is ~15 dB above a knob at noon) */
    const int vol = s.volume >= 0 ? s.volume : 127;
    if (cur == 0 || cur % 25 == 0 || vol != (steps[(size_t)cur - 1].volume >= 0 ? steps[(size_t)cur - 1].volume : 127))
        msgs.push_back(Msg{{(uint8_t)(0xB0 | ((channel - 1) & 15)), 7, (uint8_t)std::clamp(vol, 0, 127)}});
    std::array<float, kRoles> want;
    for (int r = 0; r < kRoles; ++r)
        want[(size_t)r] = dev.ctl[(size_t)r].base;
    for (auto &st : s.sets)
        want[(size_t)st.role] = st.v;
    if (s.sweepRole >= 0)
        want[(size_t)s.sweepRole] = s.sweepFrom;
    if (s.sweepRole2 >= 0)
        want[(size_t)s.sweepRole2] = s.sweepFrom2;
    for (int r = 0; r < kRoles; ++r) {
        const Control &c = dev.ctl[(size_t)r];
        if (!c.sendable())
            continue;
        int raw;
        if (r == R_WAVE && !dev.waves.empty())
            raw = dev.waves[(size_t)std::clamp((int)std::lround(want[(size_t)r]), 0, (int)dev.waves.size() - 1)].value;
        else
            raw = c.raw(want[(size_t)r]);
        if (raw != lastRaw[(size_t)r] || cur % 25 == 0) {
            controlMessages(c, channel, raw, msgs);
            lastRaw[(size_t)r] = raw;
        }
    }
    /* (drums: the voice's knobs, at their rest but those the step turns) */
    if (s.voice >= 0 && s.voice < (int)dev.drums.size()) {
        const auto &v = dev.drums[(size_t)s.voice];
        for (int pi = 0; pi < (int)v.params.size(); ++pi) {
            const Control &c = v.params[(size_t)pi].ctl;
            if (!c.sendable())
                continue;
            float x = c.base;
            for (auto &st : s.dsets)
                if (st.role == pi)
                    x = st.v;
            controlMessages(c, channel, c.raw(x), msgs);
        }
    }
    /* (machines: the machine's knobs, at their rest but those the step turns) */
    if (s.machine >= 0 && s.machine < (int)dev.machines.size()) {
        const auto &m = dev.machines[(size_t)s.machine];
        for (int pi = 0; pi < (int)m.params.size(); ++pi) {
            const Control &c = m.params[(size_t)pi].ctl;
            if (!c.sendable())
                continue;
            float x = c.base;
            for (auto &st : s.dsets)
                if (st.role == pi)
                    x = st.v;
            controlMessages(c, channel, c.raw(x), msgs);
        }
    }
    for (auto &m : msgs)
        out.send(offset, m);
    midiSent += (int)msgs.size();
}

void Runner::finishStep(bool truncated)
{
    if (slot >= 0) {
        auto &t = slots[(size_t)slot];
        t.length = recPos;
        t.truncated = truncated;
        if (steps[(size_t)cur].test == T_NOISE && cur == 0 && noiseN > 0)   /* (SOUND MATCH's later silences may hold a drone) */
            floorDb = std::max(-120.0f, toDb(noiseAcc / (double)noiseN));
        slotState[(size_t)slot] = 2;
        slot = -1;
    }
}

void Runner::process(const float *const *in, int nch, int n, MidiSink &out)
{
    /* the level, always (the meter, LEVEL CHECK) */
    float pk = 0.0f;
    for (int c = 0; c < std::min(nch, 2); ++c)
        for (int i = 0; i < n; ++i)
            pk = std::max(pk, std::fabs(in[c][i]));
    const float now = ampDb(pk);
    const float lv = levelDb.load();
    levelDb = now > lv ? now : std::max(now, lv - (float)n / (float)sr * 20.0f);
    if (pk > 0.999f && (state == RUNNING || state == WAIT_GO))
        clipped = true;

    const int st = state.load();
    if (st != RUNNING && st != WAIT_GO)
        return;
    const auto noteOff = [&](int off) {
        const Step &s = steps[(size_t)cur];
        if (s.note >= 0) {
            Msg m{{(uint8_t)(0x80 | ((channel - 1) & 15)), (uint8_t)s.note, 0}};
            out.send(off, m);
            for (int c : s.chord) {
                m.d[1] = (uint8_t)std::clamp(c, 0, 127);
                out.send(off, m);
            }
        }
    };
    if (stopReq.exchange(false)) {
        if (cur >= 0 && cur < stepsTotal.load() && (phase == P_HOLD))
            noteOff(0);
        out.send(0, Msg{{(uint8_t)(0xB0 | ((channel - 1) & 15)), 123, 0}});
        if (slot >= 0)
            slotState[(size_t)slot] = 0, slot = -1;
        phase = P_END;
        state = IDLE;
        stepIndex = -1;
        return;
    }
    if (skipReq.exchange(false) && cur >= 0 && phase != P_GAP && phase != P_START) {
        if (phase == P_HOLD)
            noteOff(0);
        if (slot >= 0)
            slotState[(size_t)slot] = 0, slot = -1;
        if (state == WAIT_GO)
            state = RUNNING;
        phase = P_GAP;
        phasePos = 0;
        phaseLen = (int64_t)(tim.gapS * sr);
    }
    const float thresh = std::max(floorDb.load() + 10.0f, -80.0f);
    const int check = std::max(1, (int)(sr * 0.01));   /* every 10 ms: settled? died away? */
    const int wsz = (int)win.size();

    for (int i = 0; i < n; ++i) {
        if (phase == P_START) {
            const int total = stepsTotal.load(std::memory_order_acquire);
            if (cur + 1 >= total && open.load()) {   /* (more steps may come) */
                waitingMore = true;
                return;
            }
            waitingMore = false;
            ++cur;
            if (cur >= total) {
                out.send(i, Msg{{(uint8_t)(0xB0 | ((channel - 1) & 15)), 123, 0}});
                phase = P_END;
                state = DONE;
                stepIndex = total;
                return;
            }
            stepIndex = cur;
            stepProgress = 0.0f;
            beginStep(out, i);
            phase = P_SETTLE;
            phasePos = 0;
            /* (the wait counts from when the messages are out: a 5-pin MIDI cable takes 3125 bytes a second) */
            phaseLen = (int64_t)(((steps[(size_t)cur].settleS >= 0.0f ? steps[(size_t)cur].settleS : tim.settleS) + (double)msgs.size() * 3.0 / 3125.0) * sr);
        }
        if (phase == P_END)
            return;
        const Step &s = steps[(size_t)cur];
        const float l = in[0][i], r = nch > 1 ? in[1][i] : l;
        switch (phase) {
        case P_SETTLE:
            if (++phasePos >= phaseLen) {
                if (s.manual) {
                    phase = P_WAITGO;
                    state = WAIT_GO;
                } else
                    phase = P_WAITSLOT;
            }
            break;
        case P_WAITGO:
            if (goReq.exchange(false)) {
                gone = cur;
                state = RUNNING;
                phase = P_WAITSLOT;
            }
            break;
        case P_WAITSLOT:
            if (paused.load())
                break;
            for (int k = 0; k < kSlots; ++k)
                if (slotState[(size_t)k].load() == 0) {
                    slot = k;
                    slotState[(size_t)k] = 1;
                    break;
                }
            if (slot >= 0) {
                auto &t = slots[(size_t)slot];
                t.step = cur;
                t.length = t.noteOn = t.noteOff = 0;
                t.truncated = false;
                recPos = 0;
                std::fill(win.begin(), win.end(), 0.0f);
                winPos = winCount = 0;
                winSum = 0.0;
                quietRun = steadyRun = 0;
                lastWin = -200.0f;
                winHist.clear();
                peakSeen = -200.0f;
                stepPeak = 0.0f;
                noiseAcc = 0.0;
                noiseN = 0;
                phase = P_PRE;
                phasePos = 0;
                phaseLen = std::max<int64_t>(1, (int64_t)(tim.preS * sr));
            }
            break;
        default: break;
        }
        if (phase == P_PRE || phase == P_HOLD || phase == P_TAIL) {
            auto &t = slots[(size_t)slot];
            if (recPos < maxLen) {
                t.l[(size_t)recPos] = l;
                t.r[(size_t)recPos] = r;
                ++recPos;
            }
            const float p = 0.5f * (l * l + r * r);
            stepPeak = std::max(stepPeak, std::max(std::fabs(l), std::fabs(r)));
            winSum += (double)p - (double)win[(size_t)winPos];
            win[(size_t)winPos] = p;
            winPos = (winPos + 1) % wsz;
            winCount = std::min(winCount + 1, wsz);
            if (s.test == T_NOISE && phase == P_HOLD) {
                noiseAcc += p;
                ++noiseN;
            }
            ++phasePos;
            const bool full = recPos >= maxLen;
            const bool tick = phasePos % check == 0;
            float wdb = -200.0f;
            if (tick) {
                wdb = windowDb();
                peakSeen = std::max(peakSeen, wdb);
            }
            if (phase == P_PRE) {
                if (phasePos >= phaseLen) {
                    if (s.note >= 0) {
                        out.send(i, Msg{{(uint8_t)(0x90 | ((channel - 1) & 15)), (uint8_t)s.note, (uint8_t)std::clamp(s.velocity, 1, 127)}});
                        ++midiSent;
                        for (int c : s.chord) {
                            out.send(i, Msg{{(uint8_t)(0x90 | ((channel - 1) & 15)), (uint8_t)std::clamp(c, 0, 127), (uint8_t)std::clamp(s.velocity, 1, 127)}});
                            ++midiSent;
                        }
                    }
                    t.noteOn = recPos;
                    phase = P_HOLD;
                    phasePos = 0;
                    phaseLen = std::max<int64_t>(1, (int64_t)(s.holdS * sr));
                    sweepLast = sweepLast2 = -1;
                }
            } else if (phase == P_HOLD) {
                stepProgress = 0.75f * (float)phasePos / (float)phaseLen;
                /* a knob turned while the note is held: a new value every 5 ms */
                /* (two NRPN knobs at once: every 12 ms, eight messages are more than a 5-pin MIDI cable takes in 5) */
                const bool heavy = s.sweepRole >= 0 && s.sweepRole2 >= 0 &&
                                   (dev.ctl[(size_t)s.sweepRole].kind == K_NRPN || dev.ctl[(size_t)s.sweepRole2].kind == K_NRPN);
                if ((s.sweepRole >= 0 || s.sweepRole2 >= 0) && phasePos % std::max(1, (int)(sr * (heavy ? 0.012 : 0.005))) == 1) {
                    const float f = (float)phasePos / (float)phaseLen;
                    auto turn = [&](int role, float from, float to, float cycles, int &last) {
                        if (role < 0)
                            return;
                        const Control &c = dev.ctl[(size_t)role];
                        float k = f;
                        if (cycles > 0.0f) {   /* (up and down) */
                            const float ph = f * cycles - std::floor(f * cycles);
                            k = ph < 0.5f ? 2.0f * ph : 2.0f - 2.0f * ph;
                        }
                        const int raw = c.raw(from + (to - from) * k);
                        if (raw != last && c.sendable()) {
                            msgs.clear();
                            controlMessages(c, channel, raw, msgs);
                            for (auto &m : msgs)
                                out.send(i, m);
                            last = raw;
                            lastRaw[(size_t)role] = raw;
                        }
                    };
                    turn(s.sweepRole, s.sweepFrom, s.sweepTo, s.sweepCycles, sweepLast);
                    turn(s.sweepRole2, s.sweepFrom2, s.sweepTo2, s.sweepCycles2, sweepLast2);
                }
                bool done = phasePos >= phaseLen || full;
                bool trunc = (phasePos >= phaseLen && s.holdUntil != U_FIXED) || full;
                const double el = (double)phasePos / sr;
                if (tick && s.holdUntil == U_PLATEAU && el > 0.12) {
                    /* settled: no longer rising (or falling) more than a quarter dB in 10 ms, for 150 ms */
                    /* (averaged over 50 ms, compared with 300 ms before: a single window ripples with a low note) */
                    winHist.push_back(wdb);
                    const size_t nh = winHist.size();
                    if (nh >= 35) {
                        float now = 0.0f, then = 0.0f;
                        for (size_t q = 0; q < 5; ++q)
                            now += winHist[nh - 1 - q], then += winHist[nh - 31 - q];
                        now /= 5.0f, then /= 5.0f;
                        if (now > thresh + 6.0f && std::fabs(now - then) < 0.5f)
                            ++steadyRun;
                        else
                            steadyRun = 0;
                    }
                    lastWin = wdb;
                    if (steadyRun >= 5)
                        done = true, trunc = false;
                }
                if (tick && s.holdUntil == U_SILENCE && el > 0.05) {
                    quietRun = (wdb < thresh && (peakSeen > thresh + 10.0f || el > 1.0)) ? quietRun + 1 : 0;
                    if (quietRun >= 15)
                        done = true, trunc = false;
                }
                if (done) {
                    if (s.note >= 0) {
                        noteOff(i);
                        ++midiSent;
                    }
                    t.noteOff = recPos;
                    t.truncated = trunc;
                    phase = P_TAIL;
                    phasePos = 0;
                    phaseLen = std::max<int64_t>(0, (int64_t)(s.tailS * sr));
                    quietRun = 0;
                    if (phaseLen == 0) {
                        finishStep(t.truncated);
                        phase = P_GAP;
                        phasePos = 0;
                        phaseLen = (int64_t)(tim.gapS * sr);
                    }
                }
            } else {
                stepProgress = 0.75f + 0.25f * (float)phasePos / (float)std::max<int64_t>(1, phaseLen);
                bool done = phasePos >= phaseLen || full;
                bool trunc = t.truncated || (phasePos >= phaseLen && s.tailUntil == U_SILENCE) || full;
                if (tick && s.tailUntil == U_SILENCE && (double)phasePos / sr > 0.03) {
                    quietRun = wdb < thresh ? quietRun + 1 : 0;
                    if (quietRun >= 15)
                        done = true, trunc = t.truncated;
                }
                if (done) {
                    finishStep(trunc);
                    phase = P_GAP;
                    phasePos = 0;
                    phaseLen = (int64_t)(tim.gapS * sr);
                }
            }
        } else if (phase == P_GAP) {
            if (++phasePos >= phaseLen) {
                /* every note released before the next step: a note-off lost on the way (a busy USB port) left a
                 * mono synth holding one note, and with low-note priority it played nothing more (a Sub 37, 1.7.0) */
                if ((s.group == G_DEEP || s.panel) && s.note >= 0)   /* (DEEP SCAN: hundreds of notes in a row; the other tests are short) */
                    out.send(i, Msg{{(uint8_t)(0xB0 | ((channel - 1) & 15)), 123, 0}});
                /* three notes in a row at full scale: the input is too hot (chords, drive): pause instead of recording it */
                if (s.note >= 0 && s.test != T_NOISE) {
                    clipRun = stepPeak > 0.985f ? clipRun + 1 : 0;
                    if (clipRun >= 3) {
                        clipAlarm = true;
                        paused = true;
                        clipRun = 0;
                    }
                }
                if (s.test == T_DANCHOR) {   /* (the reference patch: is the synth still there?) */
                    if (refPeak < -150.0f)
                        refPeak = peakSeen;
                    else if (refPeak > thresh + 20.0f && peakSeen < thresh) {
                        quietAlarm = true;
                        paused = true;
                    }
                }
                phase = P_START;
            }
        }
    }
}

int Runner::fetch()
{
    int best = -1;
    for (int k = 0; k < kSlots; ++k)
        if (slotState[(size_t)k].load() == 2 && (best < 0 || slots[(size_t)k].step < slots[(size_t)best].step))
            best = k;
    if (best >= 0)
        slotState[(size_t)best] = 3;
    return best;
}

/* ========================================================================================== analysis === */
float bandCentre(int b) { return 1000.0f * std::pow(2.0f, (float)(b - 17) / 3.0f); }   /* (20 Hz .. 20 kHz: 31 bands) */

namespace
{
void fft(std::vector<std::complex<float>> &a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const float ang = -2.0f * PI / (float)len;
        const std::complex<float> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (size_t j = 0; j < len / 2; ++j) {
                auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

/* the magnitude spectrum of a stretch (Hann), as amplitudes (a full-scale sine: 1) */
std::vector<float> spectrum(const float *x, int len, int &nfft)
{
    nfft = 1;
    while (nfft * 2 <= len && nfft < 65536)
        nfft *= 2;
    std::vector<std::complex<float>> a((size_t)nfft);
    double wsum = 0.0;
    for (int i = 0; i < nfft; ++i) {
        const float w = 0.5f - 0.5f * std::cos(2.0f * PI * (float)i / (float)(nfft - 1));
        wsum += w;
        a[(size_t)i] = {x[i] * w, 0.0f};
    }
    fft(a);
    std::vector<float> m((size_t)nfft / 2);
    for (int i = 0; i < nfft / 2; ++i)
        m[(size_t)i] = (float)(2.0 * std::abs(a[(size_t)i]) / wsum);
    return m;
}

float magAt(const std::vector<float> &m, float bin)
{
    /* the highest bin within one of the point (a harmonic's peak, wherever the window put it) */
    const int b = (int)std::lround(bin);
    float best = 0.0f;
    for (int k = b - 1; k <= b + 1; ++k)
        if (k > 0 && k < (int)m.size())
            best = std::max(best, m[(size_t)k]);
    return best;
}

float pitchOfSegment(const float *x, int len, double sr, float expect)
{
    /* YIN's difference function around the expected period (half to double) */
    const int P = (int)(sr / std::max(10.0f, expect));
    const int lo = std::max(2, (int)(P / 2.2)), hi = std::min(len / 2, (int)(P * 2.2));
    if (hi <= lo + 2)
        return 0.0f;
    const int W = len - hi;
    std::vector<double> d((size_t)hi + 2, 0.0);
    for (int tau = 1; tau <= hi + 1; ++tau) {
        double s = 0.0;
        for (int i = 0; i < W; i += 1) {
            const double v = (double)x[i] - (double)x[i + tau];
            s += v * v;
        }
        d[(size_t)tau] = s;
    }
    std::vector<double> cm((size_t)hi + 2, 1.0);
    double run = 0.0;
    for (int tau = 1; tau <= hi + 1; ++tau) {
        run += d[(size_t)tau];
        cm[(size_t)tau] = run > 0.0 ? d[(size_t)tau] * (double)tau / run : 1.0;
    }
    int best = -1;
    for (int tau = lo; tau <= hi; ++tau)
        if (cm[(size_t)tau] < 0.15 && cm[(size_t)tau] <= cm[(size_t)tau - 1] && cm[(size_t)tau] <= cm[(size_t)tau + 1]) {
            best = tau;
            break;
        }
    if (best < 0) {
        double mn = 1e9;
        for (int tau = lo; tau <= hi; ++tau)
            if (cm[(size_t)tau] < mn)
                mn = cm[(size_t)tau], best = tau;
    }
    const double a = cm[(size_t)best - 1], b = cm[(size_t)best], c = cm[(size_t)best + 1];
    const double den = a - 2.0 * b + c;
    const double off = std::fabs(den) > 1e-12 ? 0.5 * (a - c) / den : 0.0;
    return (float)(sr / ((double)best + std::clamp(off, -1.0, 1.0)));
}

float percentile(std::vector<float> v, float q)
{
    if (v.empty())
        return 0.0f;
    std::sort(v.begin(), v.end());
    return v[(size_t)std::clamp((int)std::lround(q * (float)(v.size() - 1)), 0, (int)v.size() - 1)];
}

/* the slope of the level (dB per ms) between two levels below a start, fitted; 60 dB at that slope */
float t60(const std::vector<float> &env, int from, int to, float top)
{
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    int cnt = 0;
    for (int k = from; k < to && k < (int)env.size(); ++k) {
        const float e = env[(size_t)k];
        if (e <= top - 3.0f && e >= top - 30.0f) {
            sx += k, sy += e, sxx += (double)k * k, sxy += (double)k * e;
            ++cnt;
        }
    }
    if (cnt < 4)
        return 0.0f;
    const double den = cnt * sxx - sx * sx;
    if (std::fabs(den) < 1e-9)
        return 0.0f;
    const double slope = (cnt * sxy - sx * sy) / den;   /* dB per frame (1 ms) */
    return slope < -1e-4 ? (float)(60.0 / -slope) : 0.0f;
}
} // namespace

PatchCheck patchCheck(const std::vector<float> &mono, double sr, const Take &t, int note)
{
    PatchCheck pc;
    if (note < 0 || mono.empty() || sr <= 0.0)
        return pc;
    const double want = noteHz((float)note);
    if (want > 1100.0)
        return pc;   /* (high notes: the short windows below are not made for them; the low ones tell enough) */
    /* four to one (a box average: enough for a pitch up to ~1.5 kHz) */
    const int D = 4;
    const double s4 = sr / D;
    const int from = t.noteOn + (int)(0.12 * sr);
    int to = (t.noteOff > t.noteOn ? t.noteOff : (int)mono.size()) - (int)(0.02 * sr);
    to = std::min(to, (int)mono.size());
    if (to - from < (int)(0.3 * sr))
        return pc;
    std::vector<float> x;
    x.reserve((size_t)((to - from) / D + 1));
    for (int i = from; i + D <= to; i += D) {
        float s = 0.0f;
        for (int k = 0; k < D; ++k)
            s += mono[(size_t)i + (size_t)k];
        x.push_back(s / D);
    }
    /* windows: lags for 8 Hz .. 1.2 kHz (a pitch LFO can pull a note far down, and it must still be seen) */
    const int minLag = std::max(2, (int)(s4 / 1200.0)), maxLag = (int)(s4 / 8.0), N = (int)(0.09 * s4);
    const int W = N + maxLag, hop = (int)(0.1 * s4);
    if ((int)x.size() < W)
        return pc;
    std::vector<double> rmsw;
    for (int st = 0; st + W <= (int)x.size(); st += hop) {
        double e = 0.0;
        for (int j = 0; j < W; ++j)
            e += (double)x[(size_t)(st + j)] * x[(size_t)(st + j)];
        rmsw.push_back(std::sqrt(e / W));
    }
    const double loud = *std::max_element(rmsw.begin(), rmsw.end());
    if (loud < 1e-5)
        return pc;   /* (silent: the level check says so) */
    std::vector<float> d((size_t)maxLag + 1), offs;
    int wi = 0;
    for (int st = 0; st + W <= (int)x.size(); st += hop, ++wi) {
        if (rmsw[(size_t)wi] < loud * 0.03)
            continue;   /* (a window far down: the note dying away, not the patch) */
        pc.windows++;
        const float *p = x.data() + st;
        /* YIN: the difference function, normalised by its running mean */
        double run = 0.0;
        d[0] = 1.0f;
        int best = -1;
        for (int tau = 1; tau <= maxLag; ++tau) {
            double s = 0.0;
            for (int j = 0; j < N; ++j) {
                const double v = (double)p[j] - p[j + tau];
                s += v * v;
            }
            run += s;
            d[(size_t)tau] = run > 0.0 ? (float)(s * tau / run) : 1.0f;
        }
        for (int tau = minLag; tau < maxLag; ++tau)
            if (d[(size_t)tau] < 0.2f) {
                while (tau + 1 < maxLag && d[(size_t)tau + 1] < d[(size_t)tau])
                    ++tau;
                best = tau;
                break;
            }
        if (best < 0) {
            int m = minLag;
            for (int tau = minLag; tau < maxLag; ++tau)
                if (d[(size_t)tau] < d[(size_t)m])
                    m = tau;
            if (d[(size_t)m] < 0.35f)
                best = m;
        }
        if (best < 0)
            continue;
        double tb = best;
        if (best > 1 && best < maxLag) {   /* (between the samples) */
            const double a = d[(size_t)best - 1], b = d[(size_t)best], c = d[(size_t)best + 1], den = a - 2.0 * b + c;
            if (std::fabs(den) > 1e-9)
                tb += 0.5 * (a - c) / den;
        }
        const double c = 1200.0 * std::log2(s4 / tb / want);
        offs.push_back((float)(c - 1200.0 * std::round(c / 1200.0)));   /* (an octave up or down is the same note) */
        pc.voiced++;
    }
    if (pc.windows < 3)
        return pc;
    if (pc.voiced * 2 < pc.windows) {
        pc.status = 1;
        pc.why = "no steady pitch on a held note";
        return pc;
    }
    auto sorted = offs;
    std::sort(sorted.begin(), sorted.end(), [](float a, float b) { return std::fabs(a) < std::fabs(b); });
    pc.offCents = std::fabs(sorted[sorted.size() / 2]);
    pc.spreadCents = *std::max_element(offs.begin(), offs.end()) - *std::min_element(offs.begin(), offs.end());
    pc.status = 0;
    if (pc.spreadCents > 120.0f) {
        pc.status = 1;
        pc.why = "the pitch moves " + std::to_string((int)std::lround(pc.spreadCents)) + " cents while the note is held";
    } else if (pc.offCents > 80.0f) {
        pc.status = 1;
        pc.why = "the pitch is " + std::to_string((int)std::lround(pc.offCents)) + " cents away from the played note";
    }
    return pc;
}

std::vector<float> monoOf(const Take &t)
{
    std::vector<float> m((size_t)t.length);
    double el = 0.0, er = 0.0;
    for (int i = 0; i < t.length; ++i)
        el += (double)t.l[(size_t)i] * t.l[(size_t)i], er += (double)t.r[(size_t)i] * t.r[(size_t)i];
    const bool onlyL = er < el * 0.001, onlyR = el < er * 0.001;
    for (int i = 0; i < t.length; ++i)
        m[(size_t)i] = onlyL ? t.l[(size_t)i] : (onlyR ? t.r[(size_t)i] : 0.5f * (t.l[(size_t)i] + t.r[(size_t)i]));
    return m;
}

Analysis analyse(const std::vector<float> &x, double sr, const Take &t, const Step &s, float floorDb)
{
    Analysis a;
    a.harm.fill(-120.0f);
    a.bands.fill(-120.0f);
    a.truncated = t.truncated;
    const int N = (int)x.size();
    if (N < 256)
        return a;
    a.valid = true;
    double pk = 0.0;
    for (float v : x)
        pk = std::max(pk, (double)std::fabs(v));
    a.peakDb = ampDb(pk);
    a.clipped = pk > 0.999;

    /* the level, every millisecond (a 4 ms window) */
    const int hop = std::max(1, (int)(sr / 1000.0)), wl = hop * 4;
    std::vector<float> env;
    env.reserve((size_t)(N / hop + 1));
    for (int c = 0; c + wl <= N; c += hop) {
        double p = 0.0;
        for (int i = c; i < c + wl; ++i)
            p += (double)x[(size_t)i] * x[(size_t)i];
        env.push_back(toDb(p / wl));
    }
    const int nE = (int)env.size();
    const int on = t.noteOn / hop, off = std::max(on + 1, t.noteOff / hop);
    float emax = -140.0f;
    int kmax = on;
    for (int k = on; k < nE; ++k)
        if (env[(size_t)k] > emax)
            emax = env[(size_t)k], kmax = k;
    const float thresh = std::max(floorDb + 10.0f, -80.0f);
    a.silent = emax < thresh + 3.0f;
    if (s.test == T_NOISE) {
        double p = 0.0;
        for (float v : x)
            p += (double)v * v;
        a.rmsDb = toDb(p / N);
        a.silent = true;
        return a;
    }
    if (a.silent)
        return a;

    /* when the sound starts: the first time it is 12 dB over the floor (and within 40 dB of its peak) */
    int kon = on;
    for (int k = on; k < nE; ++k)
        if (env[(size_t)k] > std::max(thresh + 2.0f, emax - 40.0f)) {
            kon = k;
            break;
        }
    a.latencyMs = (float)(kon - on);
    if (s.test >= T_DHIT) {
        /* a hit: how long it rings (the peak to 20 dB below, and to 60 dB from the slope), the strongest partial just
           after it and 80 ms later (a kick's pitch drop), how noisy it is (spectral flatness, the first 100 ms) */
        int k20 = -1;
        for (int k = kmax; k < nE; ++k)
            if (env[(size_t)k] < emax - 20.0f) {
                k20 = k;
                break;
            }
        if (k20 > 0)
            a.hitDecayMs = (float)(k20 - kmax);
        a.hitDecay60Ms = t60(env, kmax, k20 > 0 ? std::min(nE, kmax + 3 * (k20 - kmax)) : nE, emax);
        const int s0 = kon * hop + (int)(0.004 * sr);
        auto segment = [&](int from, int len, int nfft) {
            std::vector<std::complex<float>> b((size_t)nfft);
            for (int i = 0; i < len && from + i < N; ++i)
                b[(size_t)i] = {x[(size_t)(from + i)] * (0.5f - 0.5f * std::cos(2.0f * PI * (float)i / (float)(len - 1))), 0.0f};
            fft(b);
            std::vector<float> m((size_t)nfft / 2);
            for (int i = 0; i < nfft / 2; ++i)
                m[(size_t)i] = std::abs(b[(size_t)i]);
            return m;
        };
        auto peakHz = [&](int from) -> float {
            const int len = (int)(0.04 * sr), nfft = 16384;
            if (from + len > N)
                return 0.0f;
            auto m = segment(from, len, nfft);
            const int b0 = std::max(2, (int)(25.0 * nfft / sr)), b1 = std::min((int)m.size() - 2, (int)(5000.0 * nfft / sr));
            int best = -1;
            for (int b = b0; b <= b1; ++b)
                if (best < 0 || m[(size_t)b] > m[(size_t)best])
                    best = b;
            if (best < 0 || m[(size_t)best] <= 0.0f)
                return 0.0f;
            const float l = m[(size_t)best - 1], c = m[(size_t)best], r = m[(size_t)best + 1];
            const float den = l - 2.0f * c + r, off = std::fabs(den) > 1e-12f ? 0.5f * (l - r) / den : 0.0f;
            return (float)(((double)best + off) * sr / nfft);
        };
        a.hitPitchHz = peakHz(s0);
        if (kmax + 80 < k20 || k20 < 0)
            a.hitEndPitchHz = peakHz(s0 + (int)(0.08 * sr));
        {
            const int len = std::min((int)(0.1 * sr), N - s0);
            if (len > 256) {
                auto m = segment(s0, len, 8192);
                double lg = 0.0, ar = 0.0;
                int cnt = 0;
                for (int b = (int)(100.0 * 8192 / sr); b < std::min((int)m.size(), (int)(10000.0 * 8192 / sr)); ++b) {
                    const double p = (double)m[(size_t)b] * m[(size_t)b] + 1e-20;
                    lg += std::log(p), ar += p, ++cnt;
                }
                if (cnt > 0 && ar > 0.0)
                    a.flatness = (float)(std::exp(lg / cnt) / (ar / cnt));
            }
        }
    }
    /* the attack: 10 % to 90 % of the peak's amplitude (-20 dB, -0.9 dB) */
    int k10 = -1, k90 = -1;
    for (int k = kon; k <= kmax; ++k) {
        if (k10 < 0 && env[(size_t)k] >= emax - 20.0f)
            k10 = k;
        if (k90 < 0 && env[(size_t)k] >= emax - 0.92f)
            k90 = k;
    }
    if (k10 >= 0 && k90 >= 0) {
        a.attackMs = (float)(k90 - k10);
        a.riseMs = (float)(k90 - kon);
    }
    /* the decay (while the note is held): from the peak to 20 dB below it */
    const int holdEnd = std::min(off, nE - 1);
    for (int k = kmax; k < holdEnd; ++k)
        if (env[(size_t)k] < emax - 20.0f) {
            a.decayMs = (float)(k - kmax);
            break;
        }
    a.decay60Ms = t60(env, kmax, holdEnd, emax);
    const float atOff = env[(size_t)std::max(0, std::min(holdEnd - 2, nE - 1))];
    a.sustainDb = atOff - emax;
    /* the release: from the note off to 20 dB below its level then */
    if (off < nE - 2) {
        for (int k = off; k < nE; ++k)
            if (env[(size_t)k] < atOff - 20.0f) {
                a.releaseMs = (float)(k - off);
                break;
            }
        a.release60Ms = t60(env, off, nE, atOff);
    }
    /* filter envelopes: the level falls (or rises) to where it settles: when 90 % of the way (in dB) is gone */
    if (s.test == T_FENV_D || s.test == T_FENV_A) {
        const float endLv = env[(size_t)std::max(kmax, holdEnd - 5)];
        if (s.test == T_FENV_D && t.truncated)
            a.decayMs = 0.0f;   /* (still falling when the time was up: no end level to measure against) */
        else if (s.test == T_FENV_D) {
            for (int k = kmax; k < holdEnd; ++k)
                if (env[(size_t)k] <= emax - 0.9f * (emax - endLv)) {
                    a.decayMs = (float)(k - kmax);
                    break;
                }
        }
    }

    if (s.test == T_FENV_A) {
        /* how long the filter opens: by the sound's upper edge (99.5 % of its energy, the highs lifted), not by the
           level - a low note is at full level long before the filter is open. The time to 90 % of the way, in octaves */
        const int nf = 4096, step = std::max(1, (int)(sr * 0.01)), from = kon * hop;
        std::vector<float> edge;
        std::vector<std::complex<float>> b((size_t)nf);
        const int bMax = std::min(nf / 2 - 1, (int)(16000.0 * nf / sr));
        for (int p = from; p + nf <= t.noteOff; p += step) {
            for (int i = 0; i < nf; ++i)
                b[(size_t)i] = {x[(size_t)(p + i)] * (0.5f - 0.5f * std::cos(2.0f * PI * (float)i / (float)(nf - 1))), 0.0f};
            fft(b);
            double sum = 0.0, acc = 0.0;
            std::vector<double> pw((size_t)bMax + 1, 0.0);
            double top = 0.0;
            for (int k = 2; k <= bMax; ++k)
                top = std::max(top, (double)std::norm(b[(size_t)k]));
            for (int k = 2; k <= bMax; ++k)   /* (the noise floor, 60 dB down, is not the sound's edge) */
                if (const double q = (double)std::norm(b[(size_t)k]); q > top * 1.0e-6)
                    sum += pw[(size_t)k] = q * (double)k * (double)k;
            int k = 2;
            for (; k < bMax && acc < 0.995 * sum; ++k)
                acc += pw[(size_t)k];
            edge.push_back(std::log2((float)k));
        }
        if (edge.size() >= 8) {
            const float lo = edge.front(), hi = percentile(edge, 0.95f);
            if (hi - lo > 0.5f)
                for (size_t i = 0; i < edge.size(); ++i)
                    if (edge[i] >= lo + 0.9f * (hi - lo)) {
                        a.riseMs = (float)((double)i * step + 0.5 * nf) * 1000.0f / (float)sr;
                        /* (still opening in the last tenth of the note: longer than it was held) */
                        a.truncated = a.truncated || i + edge.size() / 10 >= edge.size();
                        break;
                    }
        }
    }

    /* the steady part: from a quarter into the note (at least 80 ms after the start) to just before the note off */
    const int sOn = kon * hop;
    const int holdLen = t.noteOff - sOn;
    int segA = sOn + std::max((int)(sr * 0.08), holdLen / 4), segB = t.noteOff - (int)(sr * 0.02);
    if (s.test == T_AMP_D || s.test == T_FENV_D || s.test == T_AMP_R) {
        /* (a dying sound: right after its peak) */
        segA = kmax * hop + (int)(sr * 0.005);
        segB = std::min(t.noteOff, segA + (int)(sr * 0.25));
    }
    if (segB - segA < 2048) {
        segA = std::max(0, sOn);
        segB = std::min(N, segA + 8192);
    }
    if (segB - segA >= 1024) {
        const int len = std::min(segB - segA, 65536);
        double p = 0.0;
        for (int i = segA; i < segA + len; ++i)
            p += (double)x[(size_t)i] * x[(size_t)i];
        a.rmsDb = toDb(p / len);
        int nfft = 0;
        const auto m = spectrum(x.data() + segA, len, nfft);
        const float binHz = (float)(sr / nfft);
        /* third-octave bands; the centroid */
        std::array<double, kBands> bp{};
        double cs = 0.0, ws = 0.0;
        for (int k = 1; k < (int)m.size(); ++k) {
            const float f = (float)k * binHz;
            const double pw = (double)m[(size_t)k] * m[(size_t)k];
            cs += pw * f, ws += pw;
            const int b = (int)std::lround(3.0f * std::log2(f / 1000.0f)) + 17;
            if (b >= 0 && b < kBands)
                bp[(size_t)b] += pw;
        }
        for (int b = 0; b < kBands; ++b)
            a.bands[(size_t)b] = toDb(bp[(size_t)b] * 0.5);
        a.centroidHz = ws > 0.0 ? (float)(cs / ws) : 0.0f;
        /* the pitch: the strongest sum of the first eight harmonics within a semitone of the note, to a cent */
        const bool pitched = s.note >= 0 && s.test != T_FNOISE && s.test != T_FNOISE_REF;
        if (pitched) {
            const float fe = noteHz((float)s.note);
            float bestF = fe, bestS = -1e9f;
            for (int c = -100; c <= 100; ++c) {
                const float f = fe * std::pow(2.0f, (float)c / 1200.0f);
                float sum = 0.0f;
                for (int h = 1; h <= 8; ++h) {
                    const float bin = f * (float)h / binHz;
                    if (bin >= (float)m.size() - 2)
                        break;
                    sum += ampDb(magAt(m, bin) + 1e-9f) / (float)h;
                }
                if (sum > bestS)
                    bestS = sum, bestF = f;
            }
            /* then finer: the pitch from the time signal itself (YIN), near the spectrum's answer */
            const float y = pitchOfSegment(x.data() + segA, std::min(len, (int)(sr * 0.2)), sr, bestF);
            a.f0 = (y > 0.0f && std::fabs(1200.0f * std::log2(y / bestF)) < 30.0f) ? y : bestF;
            a.cents = 1200.0f * std::log2(a.f0 / fe);
            for (int h = 1; h <= 400; ++h) {
                const float fh = a.f0 * (float)h, bin = fh / binHz;
                if (fh > 18000.0f || bin >= (float)m.size() - 2)
                    break;
                a.partials.push_back(ampDb(magAt(m, bin)));
                a.gaps.push_back(ampDb(magAt(m, bin + 0.5f * a.f0 / binHz) + 1e-9f));
                if (h <= kHarm)
                    a.harm[(size_t)h - 1] = a.partials.back();
            }
        }
    }

    /* a vibrato or tremolo (the LFO tests): the pitch every 10 ms, its swings' rate and depth */
    if ((s.test == T_LFO || s.test == T_MCHECK) && a.f0 > 0.0f) {
        const int fl = (int)(sr * 0.04), fh = (int)(sr * 0.01);
        std::vector<float> c;
        for (int p = sOn + (int)(sr * 0.05); p + fl < t.noteOff; p += fh) {
            const float f = pitchOfSegment(x.data() + p, fl, sr, a.f0);
            if (f > 0.0f)
                c.push_back(1200.0f * std::log2(f / a.f0));
        }
        std::vector<float> lv;
        for (int k = kon + 50; k < holdEnd; ++k)
            lv.push_back(env[(size_t)k]);
        auto rateOf = [](const std::vector<float> &v, float hyst, float stepMs) {
            if (v.size() < 8)
                return 0.0f;
            float mean = 0.0f;
            for (float q : v)
                mean += q;
            mean /= (float)v.size();
            int cross = 0, state = 0, first = -1, last = -1;
            for (size_t i = 0; i < v.size(); ++i) {
                const float q = v[i] - mean;
                const int sNow = q > hyst ? 1 : (q < -hyst ? -1 : 0);
                if (sNow != 0 && sNow != state) {
                    if (state != 0) {
                        ++cross;
                        if (first < 0)
                            first = (int)i;
                        last = (int)i;
                    }
                    state = sNow;
                }
            }
            if (cross < 2 || last <= first)
                return 0.0f;
            return (float)(cross - 1) * 0.5f / ((float)(last - first) * stepMs / 1000.0f);
        };
        a.modCents = 0.5f * (percentile(c, 0.95f) - percentile(c, 0.05f));
        /* a fast vibrato: the 40 ms pitch windows above average it away. The pitch period by period instead
           (the note smoothed to near a sine, its rising zero crossings), and the track's strongest swing */
        std::vector<float> zt, zc;   /* (time s, cents) */
        {
            const double wc = std::exp(-2.0 * 3.14159265358979 * 1.5 * a.f0 / sr);
            double y1 = 0.0, y2 = 0.0, y3 = 0.0, prev = 0.0, lastX = -1.0;
            const int from = sOn + (int)(sr * 0.05);
            for (int i = from; i < t.noteOff; ++i) {
                y1 = (1.0 - wc) * x[(size_t)i] + wc * y1;
                y2 = (1.0 - wc) * y1 + wc * y2;
                y3 = (1.0 - wc) * y2 + wc * y3;
                if (i > from + (int)(sr * 0.02) && prev < 0.0 && y3 >= 0.0) {
                    const double xc = (double)(i - 1) + (-prev) / std::max(1e-12, y3 - prev);
                    if (lastX >= 0.0) {
                        const double per = (xc - lastX) / sr;
                        const float fz = (float)(1.0 / per);
                        if (fz > a.f0 * 0.7f && fz < a.f0 * 1.4f) {
                            zt.push_back((float)(0.5 * (xc + lastX) / sr));
                            zc.push_back(1200.0f * std::log2(fz / a.f0));
                        }
                    }
                    lastX = xc;
                }
                prev = y3;
            }
        }
        if (zc.size() > 32) {
            const float zDepth = 0.5f * (percentile(zc, 0.95f) - percentile(zc, 0.05f));
            if (zDepth >= 4.0f && zDepth > a.modCents * 1.5f)
                a.modCents = zDepth;
            float mean = 0.0f;
            for (float q : zc)
                mean += q;
            mean /= (float)zc.size();
            const float span = zt.back() - zt.front();
            const float fMax = std::min(150.0f, 0.4f * (float)zc.size() / std::max(0.01f, span));
            float bestHz = 0.0f, bestP = 0.0f, sumP = 0.0f;
            int nP = 0;
            for (float fq = std::max(0.05f, 1.5f / span); fq <= fMax; fq *= 1.01f) {
                double re = 0.0, im = 0.0;
                for (size_t q = 0; q < zc.size(); ++q) {
                    const double ph = 2.0 * 3.14159265358979 * fq * zt[q];
                    re += (zc[q] - mean) * std::cos(ph), im += (zc[q] - mean) * std::sin(ph);
                }
                const float pw = (float)(re * re + im * im);
                sumP += pw, ++nP;
                if (pw > bestP)
                    bestP = pw, bestHz = fq;
            }
            /* (a clear peak, well over the average: else it is noise) */
            if (a.modCents >= 4.0f && nP > 0 && bestP > 8.0f * sumP / (float)nP)
                a.zcModHz = bestHz;
        }
        a.modDb = 0.5f * (percentile(lv, 0.95f) - percentile(lv, 0.05f));
        if (a.zcModHz > 0.0f)
            a.modHz = a.zcModHz;
        else if (a.modCents >= 4.0f)
            a.modHz = rateOf(c, std::max(2.0f, a.modCents * 0.3f), 10.0f);
        else if (a.modDb >= 0.75f)
            a.modHz = rateOf(lv, std::max(0.3f, a.modDb * 0.3f), 1.0f);
    }
    return a;
}

void filterResponse(Analysis &a, const Analysis &ref, bool fromBands)
{
    if (!a.valid || !ref.valid)
        return;
    std::vector<float> f, r;
    if (fromBands) {
        for (int b = 0; b < kBands; ++b)
            if (ref.bands[(size_t)b] > -100.0f && bandCentre(b) >= 30.0f && bandCentre(b) <= 16000.0f) {
                f.push_back(bandCentre(b));
                r.push_back(a.bands[(size_t)b] - ref.bands[(size_t)b]);
            }
    } else {
        const float f0 = a.f0 > 0.0f ? a.f0 : ref.f0;
        if (f0 <= 0.0f)
            return;
        const size_t n = std::min(a.partials.size(), ref.partials.size());
        for (size_t h = 0; h < n; ++h) {
            /* (a harmonic is only measured where it stands 10 dB over the noise beside it, in the reference too) */
            const bool refOk = ref.partials[h] > -90.0f && (h >= ref.gaps.size() || ref.partials[h] > ref.gaps[h] + 10.0f);
            if (!refOk)
                continue;
            const bool heard = a.partials[h] > -119.0f && (h >= a.gaps.size() || a.partials[h] > a.gaps[h] + 10.0f);
            f.push_back(f0 * (float)(h + 1));
            r.push_back(heard ? std::max(-60.0f, a.partials[h] - ref.partials[h]) : -60.0f);
        }
    }
    if (f.size() < 3)
        return;
    int pk = 0;
    for (size_t i = 1; i < r.size(); ++i)
        if (r[i] > r[(size_t)pk])
            pk = (int)i;
    a.peakGainDb = r[(size_t)pk];
    a.peakHz = f[(size_t)pk];
    /* the passband: the level below the peak (a ladder with resonance is quieter there than with none) */
    std::vector<float> below(r.begin(), r.begin() + pk);
    float base = r[0];
    if (!below.empty()) {
        std::sort(below.begin(), below.end());
        base = below[below.size() / 2];
    }
    /* resonant (a peak 3 dB over the passband): the cutoff is where it peaks */
    if (pk > 0 && r[(size_t)pk] > base + 3.0f) {
        a.cutoffHz = f[(size_t)pk];
        a.cutoffBeyond = pk == (int)r.size() - 1;   /* (a peak at the last point: rising past it) */
        return;
    }
    if (pk == 0 && r[0] <= -3.0f) {
        a.cutoffHz = f[0] * std::pow(2.0f, (r[0] + 3.0f) / 24.0f);   /* (below the lowest point: a 24 dB slope assumed) */
        a.cutoffBeyond = r[0] <= -59.0f;                              /* (nothing got through: only "below") */
        return;
    }
    /* else: where the response, past its peak, falls 3 dB under the passband */
    for (size_t i = (size_t)pk + 1; i < r.size(); ++i)
        if (r[i] <= base - 3.0f) {
            const float t = (r[i - 1] - (base - 3.0f)) / std::max(1e-3f, r[i - 1] - r[i]);
            a.cutoffHz = f[i - 1] * std::pow(f[i] / f[i - 1], std::clamp(t, 0.0f, 1.0f));
            return;
        }
    a.cutoffHz = f.back();   /* (open further than the last point) */
    a.cutoffBeyond = true;
}

float curveValue(const Analysis &a, int test)
{
    switch (test) {
    case T_FILTER:
    case T_FNOISE:
    case T_KEYTRACK: return a.cutoffBeyond ? 0.0f : a.cutoffHz;   /* (out of range: not a point on the curve) */
    case T_FENV_D: return a.decayMs;
    case T_FENV_A: return a.riseMs;
    case T_AMP_A: return a.riseMs;
    case T_AMP_D: return a.decay60Ms > 0.0f ? a.decay60Ms : a.decayMs * 3.0f;
    case T_AMP_R: return a.release60Ms > 0.0f ? a.release60Ms : a.releaseMs * 3.0f;
    case T_LFO: return a.modHz;
    case T_VELO: return a.peakDb;
    case T_DRIFT:
    case T_WAVE: return a.cents;
    case T_SELFOSC: return a.rmsDb;
    case T_DRIVE:
    case T_DPAIR:
    case T_DRAND:
    case T_DPOLY:
    case T_DMOVE:
    case T_SWEEP: return a.centroidHz;
    case T_DANCHOR: return a.cents;
    case T_MSELECT:
    case T_MREF:
    case T_MKNOB:
    case T_MPAIR:
    case T_MRAND: return a.centroidHz;
    case T_PVOICE:
    case T_PMONO: return a.cents;
    case T_PREF:
    case T_PKNOB:
    case T_PCHECK: return a.centroidHz;
    case T_NOISE: return a.rmsDb;
    case T_DHIT:
    case T_DREP: return a.peakDb;
    case T_DPITCH: return a.hitPitchHz;
    case T_DDECAY: return a.hitDecay60Ms > 0.0f ? a.hitDecay60Ms : a.hitDecayMs * 3.0f;
    case T_DTONE: return a.centroidHz;
    default: return 0.0f;
    }
}

const char *curveUnit(int test)
{
    switch (test) {
    case T_FILTER:
    case T_FNOISE:
    case T_KEYTRACK:
    case T_LFO:
    case T_DRIVE:
    case T_DPAIR:
    case T_DRAND:
    case T_DPOLY:
    case T_DMOVE:
    case T_MSELECT:
    case T_MREF:
    case T_MKNOB:
    case T_MPAIR:
    case T_MRAND:
    case T_PREF:
    case T_PKNOB:
    case T_PCHECK:
    case T_SWEEP: return "Hz";
    case T_PVOICE:
    case T_PMONO: return "cents";
    case T_DANCHOR: return "cents";
    case T_FENV_D:
    case T_FENV_A:
    case T_AMP_A:
    case T_AMP_D:
    case T_AMP_R: return "ms";
    case T_DRIFT:
    case T_WAVE: return "cents";
    case T_DPITCH:
    case T_DTONE: return "Hz";
    case T_DDECAY: return "ms";
    default: return "dB";
    }
}

/* ================================================================================== MAP CHECK === */
void mendDevice(Device &d)
{
    if (d.name != "SEQUENTIAL TAKE 5")
        return;
    /* (up to 3.0: half of the shape, the resonance and the LFO's rate; OVERDRIVE, 35, learned as DRIVE, 32) */
    auto &w = d.ctl[R_WAVE];
    const auto widen = [&](int role, int number, int top) {
        auto &c = d.ctl[(size_t)role];
        if (c.kind == K_NRPN && c.number == number && !c.msbOnly && c.hi == 127)
            c.hi = top, d.mended = true;
    };
    if (!w.used() || (w.kind == K_NRPN && w.number == 10 && w.hi == 127))
        for (auto &b : builtInDevices())
            if (b.name == d.name)
                w = b.ctl[R_WAVE], d.waves = b.waves, d.mended = true;
    widen(R_RESO, 31, 255);
    widen(R_LFO_RATE, 61, 255);
    auto &dr = d.ctl[R_DRIVE];
    if (dr.kind == K_NRPN && dr.number == 35)
        dr.number = 32, d.mended = true;
}

std::vector<TopLine> evaluateTops(const Panel &p, const std::vector<uint8_t> &data)
{
    std::vector<TopLine> v;
    for (auto &top : panelTops(p)) {
        const auto &st = p.state[(size_t)top.first];
        if (st.byteLo < 0 || std::max(st.byteLo, st.byteHi) >= (int)data.size())
            continue;
        TopLine l;
        l.state = top.first, l.sent = top.second;
        l.got = data[(size_t)st.byteLo] + (st.byteHi >= 0 ? 256 * data[(size_t)st.byteHi] : 0);
        for (auto &k : p.knobs)
            l.isSwitch = l.isSwitch || (k.state == top.first && k.isSwitch());
        v.push_back(l);
    }
    return v;
}

std::vector<BackLine> readBackLines(const Panel &p, const std::vector<uint8_t> &rest, const std::map<int, std::pair<int, std::vector<uint8_t>>> &back,
                                    const std::vector<std::vector<uint8_t>> &sounds)
{
    std::vector<BackLine> v;
    for (auto &q : back) {
        const auto &now = q.second.second;
        if (q.first < 0 || q.first >= (int)p.state.size() || rest.empty() || now.size() != rest.size())
            continue;
        BackLine b;
        b.state = q.first, b.sent = q.second.first;
        for (size_t i = 0; i < now.size() && b.changed.size() < 16; ++i)
            if (now[i] != rest[i])
                b.changed.push_back({(int)i, rest[i], now[i]});
        /* (the byte holds the number itself: at rest it is what it was set to) */
        if (b.changed.size() == 1 && b.sent < 256 && b.changed[0][1] == p.state[(size_t)b.state].rest) {
            b.arrived = b.changed[0][2];
            for (auto &s : sounds)
                if (s.size() == rest.size())
                    b.soundsUpTo = std::max(b.soundsUpTo, (int)s[(size_t)b.changed[0][0]]);
        }
        v.push_back(b);
    }
    return v;
}

std::vector<std::string> readBackFaults(const Panel &p, const std::vector<BackLine> &lines)
{
    std::vector<std::string> v;
    std::string none;
    int n = 0;
    const auto tops = panelTops(p);
    for (auto &b : lines) {
        const auto &name = p.state[(size_t)b.state].name;
        if (b.changed.empty())
            none += (n++ ? ", " : "") + name;
        if (b.cut())
            v.push_back("NOT ALL THE WAY: " + name + " was sent " + std::to_string(b.sent) + ", the synth's own data says " + std::to_string(b.arrived));
        for (auto &t : tops)
            if (t.first == b.state && b.arrived == b.sent && b.soundsUpTo > t.second)
                v.push_back("ONLY A PART OF THE KNOB: " + name + " was recorded up to " + std::to_string(t.second) + ", the synth's own sounds go up to " +
                            std::to_string(b.soundsUpTo));
    }
    if (n > 0)
        v.push_back("NOT TAKEN: " + none + ". The synth's own data did not change when C0PYC4T sent " + (n > 1 ? "these" : "this"));
    return v;
}

std::vector<Step> makeMapCheckPlan(const Device &d, const Timing &t, bool readTops)
{
    std::vector<Step> plan;
    auto note = [&](int nt, float hold) {
        Step s;
        s.test = T_MCHECK, s.group = -1;
        s.note = nt, s.velocity = 100;
        s.holdS = hold, s.holdUntil = U_FIXED;
        s.tailS = std::max(1.0f, std::min(3.0f, t.maxTailS)), s.tailUntil = U_SILENCE;
        return s;
    };
    if (d.isDrum()) {
        for (int vi = 0; vi < (int)d.drums.size(); ++vi) {
            const auto &v = d.drums[(size_t)vi];
            auto s = note(v.note, 0.06f);
            s.voice = vi, s.velocity = 127, s.x = -1.0f, s.y = -1.0f, s.name = v.name;
            plan.push_back(s);
            for (int pi = 0; pi < (int)v.params.size(); ++pi) {
                if (!v.params[(size_t)pi].ctl.sendable())
                    continue;
                for (float x : {0.0f, 1.0f}) {
                    auto k = s;
                    k.dsets.push_back({pi, x});
                    k.x = x, k.y = (float)pi;
                    k.name = v.name + " " + v.params[(size_t)pi].name + (x > 0.5f ? " 100 %" : " 0 %");
                    plan.push_back(k);
                }
            }
        }
        return plan;
    }
    {
        auto s = note(48, 1.5f);
        s.x = -1.0f, s.y = -1.0f, s.name = "REST NOTE";
        plan.push_back(s);
    }
    for (int r = 0; r < kRoles; ++r) {
        const Control &c = d.ctl[(size_t)r];
        if (!c.sendable())
            continue;
        if (r == R_WAVE && d.waves.size() < 2)
            continue;
        for (float x : {0.0f, 1.0f}) {
            /* (where the control can be heard: the filter partly closed for the filter's controls, the filter envelope
               opened up for its times, some LFO for its rate, a high note for key tracking) */
            auto s = note(r == R_KEYTRACK ? 72 : 48, 0.7f);
            auto set = [&](int role, float v) {
                if (d.ctl[(size_t)role].sendable())
                    s.sets.push_back({role, v});
            };
            const bool filterish = r == R_RESO || r == R_KEYTRACK || r == R_FENV_AMT || r == R_FENV_A || r == R_FENV_D || r == R_FENV_S ||
                                   r == R_FENV_R;
            if (filterish)
                set(R_CUTOFF, 0.25f);
            if (r == R_FENV_A || r == R_FENV_D || r == R_FENV_S || r == R_FENV_R) {
                set(R_FENV_AMT, 1.0f);
                if (r != R_FENV_S)
                    set(R_FENV_S, 0.3f);
            }
            if (r == R_AMP_D || r == R_AMP_R)
                set(R_AMP_S, 0.3f);
            if (r == R_FENV_R)
                set(R_AMP_R, 0.8f);   /* (the filter's release heard only while the note still rings) */
            if (r == R_LFO_RATE)
                set(R_LFO_AMT, 0.3f);
            if (r == R_WAVE)
                s.sets.push_back({R_WAVE, x > 0.5f ? (float)(d.waves.size() - 1) : 0.0f});
            else
                s.sets.push_back({r, x});
            s.x = x, s.y = (float)r;
            s.name = std::string(roleName(r)) + (x > 0.5f ? " 100 %" : " 0 %");
            plan.push_back(s);
        }
    }
    bool known = false;
    for (auto &st : d.panel.state)
        known = known || st.byteLo >= 0;
    if (readTops && known)
        for (int k = 0; k < 2; ++k) {   /* (all of it at the top, no note; then all of it back at rest) */
            Step s;
            s.test = T_PREAD, s.group = -1, s.panel = true, s.note = -1;
            s.name = k == 0 ? "HIGHEST VALUES" : "BACK TO REST";
            s.x = s.y = -5.0f - (float)k;
            if (k == 0) {
                s.pset = panelTops(d.panel);
                s.firstOfPreset = true, s.program = -3;
                s.settleS = 1.2f, s.holdS = 2.4f;   /* (asked for after half a second; the data takes up to 1.5 s on a 5-pin cable) */
            } else
                s.holdS = 0.1f;
            s.tailS = 0.0f;
            plan.push_back(s);
        }
    return plan;
}

std::vector<MapCheckLine> evaluateMapCheck(const Device &d, const std::vector<std::pair<Step, Analysis>> &results)
{
    std::vector<MapCheckLine> out;
    auto lg = [](float a, float b) { return std::fabs(std::log2((std::max(a, 0.0f) + 5.0f) / (std::max(b, 0.0f) + 5.0f))); };
    /* how different two notes are, in "clearly audible" units: 1 = a change anyone hears */
    auto distance = [&](const Analysis &a, const Analysis &b) {
        float dd = 0.0f;
        if (a.centroidHz > 0.0f && b.centroidHz > 0.0f)
            dd = std::max(dd, std::fabs(std::log2(a.centroidHz / b.centroidHz)) / 0.2f);
        dd = std::max(dd, std::fabs(a.rmsDb - b.rmsDb) / 3.0f);
        dd = std::max(dd, std::fabs(a.peakDb - b.peakDb) / 3.0f);
        dd = std::max(dd, lg(a.attackMs, b.attackMs) / 0.6f);
        dd = std::max(dd, lg(a.decayMs, b.decayMs) / 0.6f);
        dd = std::max(dd, lg(a.releaseMs, b.releaseMs) / 0.6f);
        if (d.isDrum())
            dd = std::max(dd, lg(a.hitDecayMs, b.hitDecayMs) / 0.6f);   /* (a held note's "hit decay" is meaningless) */
        if (a.modCents < 300.0f && b.modCents < 300.0f)                 /* (past that: no pitch to follow, noise) */
            dd = std::max(dd, std::fabs(a.modCents - b.modCents) / 10.0f);
        dd = std::max(dd, std::fabs(a.flatness - b.flatness) / 0.1f);
        /* the LFO's speed: LFO RATE changes how fast it wobbles, not how much (both notes wobble, at different rates;
           one too slow to show a cycle in the note counts as a change against a clear one) */
        {
            const bool wa = a.modCents >= 4.0f || a.modDb >= 0.75f, wb = b.modCents >= 4.0f || b.modDb >= 0.75f;
            if (wa || wb) {
                if (a.modHz > 0.0f && b.modHz > 0.0f)
                    dd = std::max(dd, std::fabs(std::log2(a.modHz / b.modHz)) / 0.5f);
                else if (std::max(a.modHz, b.modHz) >= 1.0f)
                    dd = std::max(dd, 1.0f);
            }
        }
        float top = -200.0f;
        for (int k = 0; k < kBands; ++k)
            top = std::max(top, std::max(a.bands[(size_t)k], b.bands[(size_t)k]));
        for (int k = 0; k < kBands; ++k)
            if (a.bands[(size_t)k] > top - 30.0f && b.bands[(size_t)k] > top - 30.0f)   /* (the bands that carry the sound, not the floor) */
                dd = std::max(dd, std::fabs(a.bands[(size_t)k] - b.bands[(size_t)k]) / 9.0f);
        if (getenv("CC_MAPDEBUG"))
            std::fprintf(stderr, "peak %.1f/%.1f cent %.0f/%.0f rms %.1f/%.1f att %.0f/%.0f dec %.0f/%.0f rel %.0f/%.0f mod %.1f/%.1f flat %.3f/%.3f -> %.2f\n", a.peakDb, b.peakDb, a.centroidHz,
                         b.centroidHz, a.rmsDb, b.rmsDb, a.attackMs, b.attackMs, a.decayMs, b.decayMs, a.releaseMs, b.releaseMs, a.modCents, b.modCents,
                         a.flatness, b.flatness, dd);
        if (getenv("CC_MAPDEBUG"))
            for (int k = 0; k < kBands; ++k)
                if (std::fabs(a.bands[(size_t)k] - b.bands[(size_t)k]) > 9.0f && a.bands[(size_t)k] > top - 30.0f && b.bands[(size_t)k] > top - 30.0f)
                    std::fprintf(stderr, "  band %d %.1f/%.1f top %.1f\n", k, a.bands[(size_t)k], b.bands[(size_t)k], top);
        return dd;
    };
    auto find = [&](float y, float x, int voice) -> const Analysis * {
        for (auto &r : results)
            if (std::fabs(r.first.y - y) < 0.01f && std::fabs(r.first.x - x) < 0.01f && r.first.voice == voice)
                return &r.second;
        return nullptr;
    };
    if (d.isDrum()) {
        for (int vi = 0; vi < (int)d.drums.size(); ++vi) {
            const auto &v = d.drums[(size_t)vi];
            const Analysis *h = find(-1.0f, -1.0f, vi);
            if (h == nullptr)
                continue;
            if (h->silent) {
                out.push_back({v.name, 2, "Nothing heard on note " + std::to_string(v.note) + ": LEARN its note (hit its pad), or the wheel on NOTE"});
                continue;
            }
            out.push_back({v.name, 0, "heard"});
            for (int pi = 0; pi < (int)v.params.size(); ++pi) {
                const Analysis *a = find((float)pi, 0.0f, vi), *b = find((float)pi, 1.0f, vi);
                if (a == nullptr || b == nullptr)
                    continue;
                const bool ok = distance(*a, *b) >= 1.0f;
                out.push_back({v.name + " " + v.params[(size_t)pi].name, ok ? 0 : 1,
                               ok ? "works" : "No change heard: a wrong CC? Check it in the drum machine's MIDI settings, or make it BY HAND"});
            }
        }
        return out;
    }
    const Analysis *rest = find(-1.0f, -1.0f, -1);
    if (rest != nullptr) {
        if (rest->silent)
            out.push_back({"REST NOTE", 2, "Nothing heard: the synth's audio on this track's input, its MIDI channel, MIDI OUT"});
        else {
            bool clean = true;
            if (rest->flatness > 0.25f)
                out.push_back({"REST NOTE", 1, "It sounds noisy: NOISE (or a knob sent to the wrong number) is up. LEARN NOISE"}), clean = false;
            if (rest->modCents > 12.0f)
                out.push_back({"REST NOTE", 1, "Its pitch wobbles (" + std::to_string((int)std::lround(rest->modCents)) +
                                                   " cents): the LFO is on. LFO AMOUNT: its rest, or LEARN it (some synths have none in the middle)"}),
                    clean = false;
            if (clean)
                out.push_back({"REST NOTE", 0, "clean"});
        }
    }
    for (int r = 0; r < kRoles; ++r) {
        const Analysis *a = find((float)r, 0.0f, -1), *b = find((float)r, 1.0f, -1);
        if (a == nullptr || b == nullptr)
            continue;
        if (a->silent && b->silent) {
            out.push_back({roleName(r), 2, "Nothing heard at either end"});
            continue;
        }
        const bool ok = distance(*a, *b) >= 1.0f;
        out.push_back({roleName(r), ok ? 0 : 1, ok ? "works" : "No change heard: LEARN it (turn that knob on the synth), or check the synth takes CC / NRPN"});
    }
    /* (the filter's other controls are heard with the filter partly closed: a dead CUTOFF takes them along) */
    bool cutoffDead = false;
    for (auto &l : out)
        if (l.what == roleName(R_CUTOFF) && l.status != 0)
            cutoffDead = true;
    if (cutoffDead)
        for (auto &l : out)
            for (int r : {R_RESO, R_KEYTRACK, R_FENV_AMT, R_FENV_A, R_FENV_D, R_FENV_S, R_FENV_R})
                if (l.what == roleName(r) && l.status != 0)
                    l.hint = "Fix CUTOFF first (this one is checked with the filter partly closed), then MAP CHECK again";
    return out;
}

/* ========================================================================================== RUN CHECK === */
std::string mappingClash(const Device &d)
{
    auto num = [](const Control &c) { return std::string(kindName(c.kind)) + " " + std::to_string(c.number); };
    for (int a = 0; a < kRoles; ++a) {
        const Control &x = d.ctl[(size_t)a];
        if (!x.sendable())
            continue;
        for (int b = a + 1; b < kRoles; ++b) {
            const Control &y = d.ctl[(size_t)b];
            if (y.kind == x.kind && y.number == x.number)
                return std::string(roleName(a)) + " and " + roleName(b) + " are both on " + num(x);
        }
        for (auto &f : d.fixed)
            if (f.kind == x.kind && f.number == x.number)
                return std::string(roleName(a)) + " and the fixed setting " + f.label + " are both on " + num(x);
    }
    return {};
}

std::string sameSoundKey(const Device &d, const Step &s)
{
    if (s.note < 0 || s.keepPatch || s.mute || s.sweepRole >= 0 || s.sweepRole2 >= 0 || s.test == T_NOISE)
        return {};
    std::string k = std::to_string(s.note) + "v" + std::to_string(s.velocity) + "h" + std::to_string((int)std::lround(s.holdS * 100.0f)) + "u" +
                    std::to_string(s.holdUntil) + "c" + std::to_string(s.volume);
    for (int c : s.chord)
        k += "+" + std::to_string(c);
    std::array<float, kRoles> want;
    for (int r = 0; r < kRoles; ++r)
        want[(size_t)r] = d.ctl[(size_t)r].base;
    for (auto &st : s.sets)
        want[(size_t)st.role] = st.v;
    for (int r = 0; r < kRoles; ++r)
        if (d.ctl[(size_t)r].used())
            k += "," + std::to_string(r == R_WAVE && !d.waves.empty() ? (int)std::lround(want[(size_t)r]) : d.ctl[(size_t)r].raw(want[(size_t)r]));
    const auto knobs = [&](const Control &c, int i) {
        float v = c.base;
        for (auto &st : s.dsets)
            if (st.role == i)
                v = st.v;
        k += ";" + std::to_string(c.raw(v));
    };
    if (s.panel) {   /* (TWIN SCAN: everything at rest but these) */
        k = "P" + std::to_string(s.note) + "v" + std::to_string(s.velocity) + "h" + std::to_string((int)std::lround(s.holdS * 100.0f));
        auto ps = s.pset;
        ps.erase(std::remove_if(ps.begin(), ps.end(), [&](auto &p) { return p.second == d.panel.state[(size_t)p.first].rest; }), ps.end());
        std::sort(ps.begin(), ps.end());
        for (auto &p : ps)
            k += ";" + std::to_string(p.first) + "=" + std::to_string(p.second);
        return k;
    }
    if (s.voice >= 0 && s.voice < (int)d.drums.size()) {
        k += "V" + std::to_string(s.voice);
        const auto &v = d.drums[(size_t)s.voice];
        for (int i = 0; i < (int)v.params.size(); ++i)
            knobs(v.params[(size_t)i].ctl, i);
    }
    if (s.machine >= 0 && s.machine < (int)d.machines.size()) {
        k += "M" + std::to_string(s.machine);
        const auto &m = d.machines[(size_t)s.machine];
        for (int i = 0; i < (int)m.params.size(); ++i)
            knobs(m.params[(size_t)i].ctl, i);
    }
    return k;
}

float soundDistance(const Analysis &a, const Analysis &b)
{
    if (a.silent || b.silent)
        return a.silent == b.silent ? 0.0f : 99.0f;
    float top = -200.0f;
    for (int k = 0; k < kBands; ++k)
        top = std::max(top, std::max(a.bands[(size_t)k], b.bands[(size_t)k]));
    float sum = 0.0f;
    int n = 0;
    for (int k = 0; k < kBands; ++k) {
        /* (down to 45 dB under the loudest band: below that it is the noise floor) */
        const float x = std::max(a.bands[(size_t)k], top - 45.0f), y = std::max(b.bands[(size_t)k], top - 45.0f);
        if (x > top - 44.9f || y > top - 44.9f)
            sum += std::fabs(x - y), ++n;
    }
    return n > 0 ? sum / (float)n : 0.0f;
}

std::vector<std::string> runCheck(const Device &d, const std::vector<std::pair<Step, Analysis>> &results)
{
    std::vector<std::string> out;
    if (auto c = mappingClash(d); !c.empty())
        out.push_back("MAPPING: " + c + ": one overwrites the other. LEARN the wrong one again and record anew");
    /* the same settings, a different sound */
    {
        std::vector<std::pair<std::string, size_t>> first;
        int compared = 0, off = 0;
        std::string where;
        for (size_t i = 0; i < results.size(); ++i) {
            const auto key = sameSoundKey(d, results[i].first);
            if (key.empty() || !results[i].second.valid)
                continue;
            size_t at = results.size();
            for (auto &f : first)
                if (f.first == key)
                    at = f.second;
            if (at == results.size()) {
                first.push_back({key, i});
                continue;
            }
            ++compared;
            if (soundDistance(results[at].second, results[i].second) > kSameSoundDb) {
                ++off;
                if (where.empty())
                    where = results[at].first.name + " / " + results[i].first.name;
            }
        }
        if (off > 0)
            out.push_back("NOT THE SAME TWICE: " + std::to_string(off) + " of " + std::to_string(compared) +
                          " repeats came back with a different sound (first: " + where + "). A knob moved, a wrong LEARN, or a random / free mod is on");
    }
    /* a knob of a machine that does nothing over the top of its way (a list of values, taken by number) */
    for (int mi = 0; mi < (int)d.machines.size(); ++mi)
        for (int pi = 0; pi < (int)d.machines[(size_t)mi].params.size(); ++pi) {
            const auto &p = d.machines[(size_t)mi].params[(size_t)pi];
            if (p.steps > 1)
                continue;
            std::vector<std::pair<float, const Analysis *>> pts;
            for (auto &r : results)
                if (r.first.test == T_MKNOB && r.first.machine == mi && (int)r.first.y == pi && r.second.valid)
                    pts.push_back({r.first.x, &r.second});
            if (pts.size() < 5)
                continue;
            std::sort(pts.begin(), pts.end(), [](auto &a, auto &b) { return a.first < b.first; });
            size_t from = pts.size() - 1;
            while (from > 0 && soundDistance(*pts[from - 1].second, *pts.back().second) < 0.7f)
                --from;
            if (from > 0 && pts[from].first <= 0.5f)
                out.push_back(d.machines[(size_t)mi].name + " " + p.name + ": nothing changes above " + percent(pts[from].first) +
                              ". It looks like a knob with steps: its positions need recording one by one");
        }
    /* (TWIN SCAN) a knob that did nothing: its number is wrong, or it can not be heard like this */
    if (!d.panel.empty()) {
        std::string dead;
        int n = 0;
        for (auto &k : panelReport(d, results))
            if (k.dead)
                dead += (n++ ? ", " : "") + d.panel.knobs[(size_t)k.knob].full();
        if (n > 0)
            out.push_back("NO EFFECT: " + dead + ". The synth does not take " + (n > 1 ? "these numbers" : "this number") + ", or it can not be heard here");
    }
    int clip = 0, silent = 0, notes = 0;
    for (auto &r : results)
        if (r.first.note >= 0 && r.second.valid)
            ++notes, clip += r.second.clipped ? 1 : 0, silent += r.second.silent ? 1 : 0;
    if (clip > 0)
        out.push_back("CLIPPED: " + std::to_string(clip) + " of " + std::to_string(notes) + " recordings. Less input gain");
    if (notes > 0 && silent * 5 > notes)
        out.push_back("SILENT: " + std::to_string(silent) + " of " + std::to_string(notes) + " recordings");
    return out;
}

/* ============================================================================================ PRESETS === */
const std::vector<PresetTake> &presetTakes()
{
    /* low and middle single notes, the middle one soft and hard (does the patch follow velocity?), three chords */
    static const std::vector<PresetTake> t{
        {"C1 LOW", {24}, 100},
        {"C2 LOW", {36}, 100},
        {"C3 MID", {48}, 100},
        {"C4 MID", {60}, 100},
        {"C3 SOFT", {48}, 40},
        {"C3 HARD", {48}, 127},
        {"C MAJOR", {48, 52, 55, 60}, 100},
        {"A MINOR", {45, 52, 57, 60, 64}, 100},
        {"CMAJ7 WIDE", {36, 43, 52, 59}, 100},
    };
    return t;
}

std::vector<Step> makePresetPlan(int first, int count, int bank, const Timing &t)
{
    std::vector<Step> plan;
    Step nf;   /* the noise floor first (the patch as it is: no note) */
    nf.test = T_NOISE, nf.group = -1, nf.name = "NOISE FLOOR", nf.note = -1, nf.keepPatch = true;
    nf.holdS = 0.5f, nf.tailS = 0.0f;
    plan.push_back(nf);
    const float hold = std::clamp(2.5f * t.holdScale, 0.5f, 20.0f);
    const float tail = std::max(1.0f, t.maxTailS);
    for (int p = 0; p < std::max(0, count); ++p) {
        const int prog = std::clamp(first + p, 0, 127);
        bool firstStep = true;
        for (auto &k : presetTakes()) {
            Step s;
            s.test = T_PRESET, s.group = -1, s.keepPatch = true;
            s.program = prog, s.bank = bank;
            s.note = k.notes.front();
            s.chord.assign(k.notes.begin() + 1, k.notes.end());
            s.velocity = k.velocity;
            s.holdS = hold, s.holdUntil = U_FIXED;
            s.tailS = tail, s.tailUntil = U_SILENCE;
            s.settleS = firstStep ? std::max(1.0f, t.settleS) : t.settleS;   /* (a synth loads its patch: a second) */
            s.firstOfPreset = firstStep;
            s.x = (float)prog;
            char num[8];
            std::snprintf(num, sizeof num, "%03d", prog);
            s.name = std::string("PROGRAM ") + num + " " + k.name;
            plan.push_back(s);
            firstStep = false;
        }
        if (first + p >= 127)
            break;
    }
    return plan;
}

std::vector<Step> makeMatchPlan(const Device &d, bool byProgram, int first, int count, int bank, const Timing &t)
{
    std::vector<Step> plan;
    if (d.isDrum())
        return plan;
    struct Tk {
        const char *name;
        std::vector<int> notes;
        int velocity;
        float hold;
    };
    static const std::vector<Tk> tk{{"C2", {36}, 100, 2.0f},       {"C3", {48}, 100, 2.0f}, {"C4", {60}, 100, 1.5f},          {"C3 SOFT", {48}, 40, 1.0f},
                                    {"C3 HARD", {48}, 127, 1.0f}, {"C3 STAB", {48}, 110, 0.12f}, {"C MINOR", {48, 55, 60, 63}, 100, 2.5f}};
    const float tail = std::clamp(t.maxTailS, 1.0f, 5.0f);
    /* the sound itself: a moment of silence first (loaded, its SysEx asked for; the noise floor), then the notes */
    auto sound = [&](const std::string &label, const std::string &prompt, int program, bool drum) {
        Step q;
        q.test = T_NOISE, q.group = -1, q.keepPatch = true, q.note = -1;
        q.name = label + " LOADED";
        q.program = program, q.bank = bank;
        /* (loaded by hand: its data can be asked for only after GO, and takes up to 1.5 s) */
        q.settleS = 1.0f, q.holdS = byProgram && !prompt.empty() ? 2.4f : 1.0f, q.tailS = 0.0f;
        q.firstOfPreset = true;
        q.x = (float)program;
        if (!prompt.empty())
            q.manual = true, q.prompt = prompt;
        plan.push_back(q);
        for (auto &k : tk) {
            if (drum && k.notes.size() > 1)
                continue;
            Step s;
            s.test = T_PRESET, s.group = -1, s.keepPatch = true;   /* (no program change again: it is loaded) */
            s.note = k.notes.front();
            s.chord.assign(k.notes.begin() + 1, k.notes.end());
            s.velocity = k.velocity;
            s.holdS = drum ? 0.1f : k.hold * std::max(0.25f, t.holdScale);
            s.tailS = tail, s.tailUntil = U_SILENCE;
            s.x = (float)program;
            s.name = label + " " + k.name;
            plan.push_back(s);
        }
    };
    if (!d.machines.empty())
        for (auto &m : d.machines)
            sound("INIT " + m.name, m.prompt + ". Turn nothing: its fresh INIT is recorded as it is", -1, m.drum);
    else {
        sound("INIT", "Load the INIT program fresh on the synth and turn nothing, then GO", -1, false);
        /* the same key again and again, every voice in turn: how much the synth differs from itself */
        const int voices = std::clamp(d.voices, 1, 16), rounds = voices > 8 ? 2 : voices > 1 ? 3 : 8;
        for (int r = 0; r < rounds; ++r)
            for (int i = 0; i < voices; ++i) {
                Step s;
                s.test = T_PVOICE, s.group = -1, s.keepPatch = true;
                s.note = 48, s.velocity = 100, s.holdS = 0.7f, s.tailS = 1.5f, s.tailUntil = U_SILENCE;
                s.x = (float)i, s.y = (float)r;
                s.name = "INIT VOICE " + std::to_string(i + 1) + " / " + std::to_string(voices) + "  ROUND " + std::to_string(r + 1);
                plan.push_back(s);
            }
        if (byProgram) {   /* (its data once more: was it the same sound from the first note to the last?) */
            Step s;
            s.test = T_PREAD, s.group = -1, s.keepPatch = true, s.note = -1, s.program = -2, s.firstOfPreset = true;
            s.settleS = 0.9f, s.holdS = 1.8f, s.tailS = 0.0f;
            s.name = "INIT STILL THE SAME";
            plan.push_back(s);
        }
    }
    count = std::max(0, count);
    if (!byProgram) {
        static const char *kind[6] = {"a BASS", "a PAD", "a LEAD", "a PLUCK", "BRASS or STRINGS", "your FAVOURITE"};
        for (int i = 0; i < std::min(count, 6); ++i)
            sound("SOUND " + std::to_string(i + 1), std::string("Load ") + kind[i] + " on the synth, take a photo of its settings, then GO", -1, false);
        return plan;
    }
    const int last = std::min(127, first + count - 1);
    auto label = [](int p) {
        char b[24];
        std::snprintf(b, sizeof b, "PROGRAM %03d", p);
        return std::string(b);
    };
    for (int p = std::max(0, first); p <= last; ++p)
        sound(label(p), {}, p, false);
    for (int r : {R_CUTOFF, R_RESO, R_DRIVE}) {
        if (!d.ctl[(size_t)r].sendable() || last <= first)
            continue;
        for (int p = std::max(0, first); p <= last; ++p) {
            Step s;
            s.test = T_PRESET, s.group = -1, s.keepPatch = true;
            s.program = p, s.bank = bank, s.settleS = 1.0f;
            s.note = 36, s.velocity = 100;
            s.holdS = 4.0f, s.tailS = 0.5f;
            s.sweepRole = r, s.sweepFrom = 0.0f, s.sweepTo = 1.0f, s.sweepCycles = 1.0f;
            s.x = (float)p;
            s.name = label(p) + " MOVING " + roleName(r);
            plan.push_back(s);
        }
    }
    return plan;
}

std::vector<JobTake> jobTakesNamed(const std::string &name)
{
    std::vector<JobTake> out;
    auto up = name;
    for (auto &c : up) c = (char)std::toupper((unsigned char)c);
    auto from = [&](const PresetTake &k) { JobTake j; j.name = k.name, j.notes = k.notes, j.velocity = k.velocity; out.push_back(j); };
    if (up == "ALL") {
        for (auto &k : presetTakes()) from(k);
    } else if (up == "DRUM") {   /* (a drum sound: its own note, soft, middle, hard, short) */
        for (int v : {40, 90, 127}) {
            JobTake j;
            j.name = "HIT V" + std::to_string(v), j.notes = {60}, j.velocity = v, j.holdS = 0.1f;
            out.push_back(j);
        }
    } else if (up == "SHORT") {   /* (a pluck, a stab: let go at once, the tail rings) */
        for (int n : {36, 48, 60}) {
            JobTake j;
            j.name = "SHORT " + std::string(n == 36 ? "C2" : n == 48 ? "C3" : "C4"), j.notes = {n}, j.velocity = 100, j.holdS = 0.15f;
            out.push_back(j);
        }
    } else {
        for (auto &k : presetTakes())
            if (up == k.name) from(k);
    }
    return out;
}

std::vector<Step> makeJobPlan(const std::vector<JobItem> &items, const Timing &t)
{
    std::vector<Step> plan;
    Step nf;
    nf.test = T_NOISE, nf.group = -1, nf.name = "NOISE FLOOR", nf.note = -1, nf.keepPatch = true;
    nf.holdS = 0.5f, nf.tailS = 0.0f;
    plan.push_back(nf);
    const float hold = std::clamp(2.5f * t.holdScale, 0.5f, 20.0f);
    const float tail = std::max(1.0f, t.maxTailS);
    int idx = 0;
    for (auto &it : items) {
        auto takes = it.takes;
        if (takes.empty())
            takes = jobTakesNamed("ALL");
        bool firstStep = true;
        for (auto &k : takes) {
            if (k.notes.empty())
                continue;
            Step s;
            s.test = T_PRESET, s.group = -1, s.keepPatch = true;
            s.program = firstStep ? std::clamp(it.program, -1, 127) : -1, s.bank = it.bank;
            s.note = std::clamp(k.notes.front(), 0, 127);
            for (size_t i = 1; i < k.notes.size(); ++i) s.chord.push_back(std::clamp(k.notes[i], 0, 127));
            s.velocity = std::clamp(k.velocity, 1, 127);
            s.holdS = k.holdS >= 0.0f ? std::clamp(k.holdS, 0.02f, 20.0f) : hold, s.holdUntil = U_FIXED;
            s.tailS = tail, s.tailUntil = U_SILENCE;
            s.settleS = firstStep ? std::max(1.0f, t.settleS) : t.settleS;
            s.firstOfPreset = firstStep && it.program >= 0;
            if (firstStep && it.program < 0) {   /* (loaded by hand: wait for GO) */
                s.manual = true;
                s.prompt = it.prompt.empty() ? "Load " + it.label : it.prompt;
            }
            s.x = (float)idx;
            s.name = it.label + " " + k.name;
            plan.push_back(s);
            firstStep = false;
        }
        ++idx;
    }
    return plan;
}

const char *dumpName(int k)
{
    static const char *n[kDumpKinds] = {"NO DUMP", "PROPHET REV2", "PROPHET 6", "TRIGON-6", "OWN (HEX)", "TAKE 5", "FOURM", "PROPHET 12", "PROPHET-5 / -10"};
    return k >= 0 && k < kDumpKinds ? n[k] : "?";
}

int dumpForDevice(const std::string &n)
{
    if (n == "SEQUENTIAL TAKE 5")
        return DUMP_TAKE5;
    if (n == "SEQUENTIAL PROPHET 6")
        return DUMP_PROPHET6;
    if (n == "PROPHET REV2")
        return DUMP_REV2;
    if (n == "SEQUENTIAL FOURM")
        return DUMP_FOURM;
    if (n == "SEQUENTIAL PROPHET 12")
        return DUMP_PROPHET12;
    if (n == "SEQUENTIAL PROPHET-5 / PROPHET-10")
        return DUMP_PROPHET5;
    return DUMP_NONE;
}

std::vector<uint8_t> unpackDump(const std::vector<uint8_t> &x)
{
    std::vector<uint8_t> out;
    if (x.size() < 14 || x[0] != 0xF0 || x[1] != 0x01 || x.back() != 0xF7)
        return out;
    size_t i = x[3] == 0x02 ? 6 : 4;   /* (0x02, a program: its bank and number first; 0x03, the edit buffer) */
    for (; i + 1 < x.size() - 1; i += 8)
        for (size_t k = 1; k < 8 && i + k < x.size() - 1; ++k)
            out.push_back((uint8_t)(x[i + k] | (((x[i] >> (k - 1)) & 1) << 7)));
    return out;
}

std::vector<uint8_t> dumpRequest(int kind, int bank, int program, const std::string &custom)
{
    const uint8_t b = (uint8_t)std::clamp(bank < 0 ? 0 : bank, 0, 127), p = (uint8_t)std::clamp(program, 0, 127);
    /* (Sequential: F0 01 <model> 06 F7, "request the edit buffer": the program just loaded, whatever its bank) */
    switch (kind) {
    case DUMP_REV2: return {0xF0, 0x01, 0x2F, 0x06, 0xF7};
    case DUMP_PROPHET6: return {0xF0, 0x01, 0x2D, 0x06, 0xF7};
    case DUMP_TRIGON6: return {0xF0, 0x01, 0x33, 0x06, 0xF7};
    case DUMP_TAKE5: return {0xF0, 0x01, 0x35, 0x06, 0xF7};
    case DUMP_FOURM: return {0xF0, 0x01, 0x3B, 0x06, 0xF7};
    case DUMP_PROPHET12: return {0xF0, 0x01, 0x2A, 0x06, 0xF7};
    case DUMP_PROPHET5: return {0xF0, 0x01, 0x31, 0x06, 0xF7};
    case DUMP_CUSTOM: {
        std::vector<uint8_t> out;
        std::string tok;
        bool bad = false;
        auto flush = [&] {
            if (tok.empty())
                return;
            for (auto &c : tok)
                c = (char)std::toupper((unsigned char)c);
            if (tok == "BB")
                out.push_back(b);
            else if (tok == "PP")
                out.push_back(p);
            else if (tok.size() <= 2 && tok.find_first_not_of("0123456789ABCDEF") == std::string::npos)
                out.push_back((uint8_t)std::stoi(tok, nullptr, 16));
            else
                bad = true;
            tok.clear();
        };
        for (char c : custom) {
            if (std::isspace((unsigned char)c) || c == ',')
                flush();
            else
                tok += c;
        }
        flush();
        if (bad || out.size() < 3 || out.front() != 0xF0 || out.back() != 0xF7)
            return {};
        return out;
    }
    default: return {};
    }
}
} // namespace cc
