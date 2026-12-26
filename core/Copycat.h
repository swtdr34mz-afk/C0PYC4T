/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* C0PYC4T's core, plain C++ (no JUCE): what a synth is made of for the measurements (the Device: which CC or NRPN
 * moves its cutoff, its envelopes, its LFO), the test plan made from it, the Runner that plays the plan on the audio
 * thread (MIDI out, the synth's audio in, one recording per step) and the analysis of every recording (level, pitch,
 * harmonics, bands, envelope times, the LFO's rate, the filter's cutoff against a reference).
 *
 * Every value a step sets is a knob position 0..1 (as the synth's own knob would be turned), sent as the device's CC
 * or NRPN in its own range. Waves are the device's raw values (its list of shapes). */
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace cc
{
/* ------------------------------------------------------------------------------------------------- the device --- */
enum Role {
    R_WAVE,
    R_NOISE,
    R_CUTOFF,
    R_RESO,
    R_KEYTRACK,
    R_FENV_AMT,
    R_FENV_A,
    R_FENV_D,
    R_FENV_S,
    R_FENV_R,
    R_AMP_A,
    R_AMP_D,
    R_AMP_S,
    R_AMP_R,
    R_LFO_RATE,
    R_LFO_AMT,
    R_DRIVE,
    kRoles
};
const char *roleName(int role);   /* "CUTOFF", "AMP ATTACK", ... (what the panel prints) */
const char *roleKey(int role);    /* "cutoff", "amp_attack", ... (the device file's and the JSON's keys) */

enum Kind { K_NONE, K_CC, K_NRPN, K_MANUAL };
const char *kindName(int kind);   /* "-", "CC", "NRPN", "BY HAND" */

struct Control {
    int kind = K_NONE;
    int number = 0;               /* the CC (0..127) or the NRPN (0..16383) */
    int lo = 0, hi = 127;         /* the range the synth takes */
    float base = 0.0f;            /* the knob's position between tests (0..1) */
    bool bipolar = false;         /* (an amount around a centre: base 0.5 is "none") */
    bool msbOnly = false;         /* (an NRPN whose value is CC 6 alone, 0..127; else CC 6 and 38, seven bits each) */
    bool used() const { return kind != K_NONE; }
    bool sendable() const { return kind == K_CC || kind == K_NRPN; }
    int raw(float v) const;       /* the knob position as the synth's value */
};

/* a setting sent before every test, the same each time (an LFO's destination, a mixer at osc 1 only) */
struct Fixed {
    int kind = K_CC, number = 0, value = 0;
    std::string label;
};

struct Wave {
    std::string name;
    int value = 0;                /* the raw value of the device's WAVE control */
};

/* a drum machine's voice (KICK, SNARE ...): the note that plays it and its knobs (by CC / NRPN, or BY HAND) */
struct DrumParam {
    std::string name;             /* "DECAY", "TUNE" ... (PITCH / TUNE: measured as pitch, DECAY: as length, else tone) */
    Control ctl;                  /* (its base: where it rests) */
};
struct DrumVoice {
    std::string name;             /* "KICK" */
    int note = 36;
    std::vector<DrumParam> params;
};
/* a synth whose sound engine has MACHINES (the Digitone II: FM TONE, FM DRUM, WAVETONE, SWARMER): each with its own
 * knobs on the same CCs. A machine is picked by hand (prompt), its knobs measured one by one, in pairs and at random */
struct MachineParam {
    std::string name;             /* "RATIO A" */
    Control ctl;                  /* (its base: where it rests) */
    int steps = 0;                /* > 1: a switch with that many values (raw lo .. lo + steps - 1), all of them measured */
};
struct SynthMachine {
    std::string name;             /* "FM TONE" */
    std::string prompt;           /* how to pick it on the synth */
    bool drum = false;            /* (short hits instead of held notes) */
    std::vector<MachineParam> params;
    std::vector<std::pair<int, int>> pairs;   /* knobs that act on each other: measured on a grid */
};
/* TWIN SCAN: every knob of a synth that sounds, not only the kRoles above (core/Panels.cpp holds the tables). A knob is one
 * number of the synth's state, turned over its range while a few others are set so that it can be heard. */
enum Play { PLAY_NOTE, PLAY_PLUCK, PLAY_LONG, PLAY_TAIL };
struct PanelState {
    int kind = K_NRPN, number = 0, rest = 0;   /* (raw, as the synth takes it) */
    std::string name;                          /* the knob it belongs to (empty: only kept at rest) */
    bool msbOnly = false;
    int byteLo = -1, byteHi = -1;              /* where the synth's own sound data holds it (-1: not known / one byte) */
};
struct PanelKnob {
    std::string section, name;                 /* "FILTER", "RESONANCE, HALF OPEN" */
    int state = -1;                            /* which number it turns */
    int lo = 0, hi = 0, steps = 0;             /* steps > 1: a switch, every value recorded */
    std::vector<int> values;                   /* (a switch whose values are no plain row: its raw values) */
    std::vector<std::pair<int, int>> with;     /* state, raw: what else is set, so that it is heard */
    std::vector<int> notes{48};
    int play = PLAY_NOTE, minDetail = 0;
    bool soft = false;                         /* (played softly: what velocity does) */
    bool keep = false;                         /* (never low in a random patch: silence) */
    int times = 1;                             /* (more: what sets the voices apart; each position that often, on every voice) */
    bool isSwitch() const { return steps > 1; }
    int raw(float x) const;                    /* 0..1 over its way */
    std::string full() const { return section.empty() ? name : section + " " + name; }
};
struct Panel {
    std::vector<PanelState> state;
    std::vector<PanelKnob> knobs;
    std::vector<std::pair<int, int>> oneVoice;   /* state, raw: every key on the same voice (or none known) */
    bool empty() const { return knobs.empty(); }
};
struct Device;
std::vector<std::string> builtInPanel(const std::string &deviceName);            /* (its lines, or none) */
std::string parsePanel(const std::vector<std::string> &lines, Panel &p);         /* (empty: fine, else what is wrong) */
/* the highest value each number is sent (its knobs' top): state, raw */
std::vector<std::pair<int, int>> panelTops(const Panel &p);
Panel panelFor(const Device &d);   /* the device's own table, else one made of the knobs it has by MIDI (none by hand) */

struct Device {
    std::string name = "GENERIC CC";
    std::string notes;            /* what the user should know (global settings on the synth) */
    std::array<Control, kRoles> ctl{};
    std::vector<Wave> waves;
    std::vector<Fixed> fixed;
    std::vector<Fixed> mute;      /* (optional) what silences the oscillators: the filter's self-oscillation, measured on nothing */
    std::vector<uint8_t> sysexInit;   /* (sent once at the start, if any: a complete basic program) */
    std::vector<DrumVoice> drums;     /* a drum machine: its voices (then the tests are HITS, KNOBS, REPEAT) */
    std::vector<SynthMachine> machines;   /* (a synth with machines: DEEP SCAN measures them, MACHINE SCAN) */
    int voices = 8;                       /* how many notes at once (TWIN SCAN plays each voice in turn) */
    std::vector<std::string> panelText;   /* TWIN SCAN: every knob that sounds, as lines (core/Panels.cpp) ... */
    Panel panel;                          /* ... and read */
    bool mended = false;                  /* (loaded with numbers known to be wrong by now: put right, mendDevice) */
    bool isDrum() const { return !drums.empty(); }
    int sawIndex() const;         /* the wave the filter is measured with: the one named SAW, else the first */
};

/* the built-in devices: the GM sound controllers (CC 74, 71, 73 ...) and the Prophet Rev2 */
std::vector<Device> builtInDevices();
/* a device saved with an older C0PYC4T (a DAW's project, a device file) whose numbers turned out wrong: put right */
void mendDevice(Device &d);

/* ------------------------------------------------------------------------------------------------- the plan --- */
enum Group { G_WAVES, G_FILTER, G_SWEEP, G_KEYTRACK, G_FENV, G_AMP, G_LFO, G_VELO, G_DRIFT, G_DRIVE, G_DEEP, kGroups };
/* (G_DEEP: DEEP SCAN, its own mode - makeDeepPlan; not one of the test switches) */
constexpr int kTestGroups = G_DEEP;
const char *groupName(int g);     /* "WAVES", "FILTER", ... */
const char *groupName(int g, bool drum);   /* (a drum machine: HITS, KNOBS, REPEAT in the first three; the rest unused) */
const char *groupKey(int g);
/* what a group needs mapped; empty if it can run (else the first missing role's name) */
std::string groupNeeds(const Device &d, int g);

/* two knobs on one CC / NRPN (a LEARN gone wrong): the second overwrites the first at every refresh - a Take 5 with LFO
 * AMOUNT learned on CUTOFF's NRPN jumped to a half-open filter every 25 steps. Empty when every number is used once,
 * else what clashes ("CUTOFF and LFO AMOUNT are both on NRPN 29") */
std::string mappingClash(const Device &d);

enum Test { T_NOISE, T_WAVE, T_FREF, T_FILTER, T_FNOISE_REF, T_FNOISE, T_SWEEP, T_KEYTRACK, T_FENV_D, T_FENV_A, T_AMP_A, T_AMP_D, T_AMP_R, T_LFO, T_VELO, T_DRIFT, T_DRIVE,
           T_DHIT, T_DREP, T_DPITCH, T_DDECAY, T_DTONE, T_MCHECK,
           T_PRESET, T_SELFOSC,
           T_DPAIR, T_DRAND, T_DPOLY, T_DMOVE, T_DANCHOR,
           T_MSELECT, T_MREF, T_MKNOB, T_MPAIR, T_MRAND,
           T_PVOICE, T_PMONO, T_PREAD, T_PREF, T_PKNOB, T_PCHECK,   /* (TWIN SCAN: the same key again and again, the same on one voice, a setting read back by SysEx, the rest sound, a knob, a random patch to check with) */
           kTests };   /* (MACHINE SCAN: a machine picked, its reference notes, one knob, two on a grid, all at random) */   /* (DEEP SCAN: two knobs on a grid, every knob at random, a random patch as a chord, two knobs moving, the reference patch again) */   /* (drums: a hit at a velocity, a repeat, a knob as pitch / length / tone; PRESETS: a stored patch as it is) */
enum Until { U_FIXED, U_PLATEAU, U_SILENCE };
enum Detail { D_QUICK, D_NORMAL, D_FINE };

struct Set {
    int role = 0;
    float v = 0.0f;               /* knob position; for R_WAVE: the index into the device's waves */
};

struct Step {
    int test = T_WAVE, group = G_WAVES;
    std::string name;             /* "CUTOFF 50 % RESO 25 %" */
    std::vector<Set> sets;
    int note = 48, velocity = 100;   /* note < 0: no note (the noise floor) */
    float holdS = 1.0f;           /* how long the note is held (the most, with U_PLATEAU / U_SILENCE) */
    float tailS = 0.4f;           /* after the note off (the most, with U_SILENCE) */
    int holdUntil = U_FIXED, tailUntil = U_FIXED;
    int sweepRole = -1;           /* a knob turned from sweepFrom to sweepTo while the note is held */
    float sweepFrom = 0.0f, sweepTo = 1.0f;
    float x = 0.0f, y = 0.0f;     /* the varied values (for the curves): the knob, a second one (resonance) */
    int voice = -1;               /* (drums) the voice; its knobs at their base, but those in dsets */
    int machine = -1;             /* (MACHINE SCAN) the machine; its knobs at their base, but those in dsets */
    bool panel = false;           /* (TWIN SCAN) the device's panel: everything at rest but pset */
    int knob = -1;                /* (... the knob it is about) */
    std::vector<std::pair<int, int>> pset;   /* (... state, raw) */
    std::vector<Set> dsets;       /* (drums, machines: role = the voice's / machine's knob index) */
    bool manual = false;          /* a knob to be turned by hand first: waits for GO */
    bool mute = false;            /* the device's mute messages first (no oscillator: only what the filter makes itself) */
    std::string prompt;           /* (what to turn, by hand) */
    /* (PRESETS) the synth's own patch, played as it is: no control is sent, only the program change */
    bool keepPatch = false;
    int program = -1, bank = -1;  /* program >= 0: a program change first (bank >= 0: CC 0 = 0 and CC 32 = bank before it) */
    float settleS = -1.0f;        /* (>= 0: this step's own wait after its messages, e.g. a synth loading a patch) */
    std::vector<int> chord;       /* more notes played with note (a chord) */
    int volume = -1;              /* (0..127) the synth's MIDI volume (CC 7) for this step; -1: full, as always */
    bool firstOfPreset = false;   /* (the patch's first step: the moment to ask for its SysEx dump) */
    /* (DEEP SCAN) a second knob moving while the note is held; cycles > 0: up and down that many times (else once from .. to) */
    int sweepRole2 = -1;
    float sweepFrom2 = 0.0f, sweepTo2 = 1.0f;
    float sweepCycles = 0.0f, sweepCycles2 = 0.0f;
    int roleX = -1, roleY = -1;   /* (DEEP SCAN pairs: which knobs x and y are) */
    bool holdout = false;         /* (DEEP SCAN: kept back to check the finished plugin against, not used to tune it) */
};

struct Timing {
    float settleS = 0.25f;        /* after the settings, before the note */
    float preS = 0.05f;           /* recorded before the note */
    float gapS = 0.15f;           /* between steps */
    float holdScale = 1.0f;       /* HOLD: longer or shorter notes */
    float maxTailS = 8.0f;        /* MAX TAIL: the longest an envelope is waited for */
};

std::vector<Step> makePlan(const Device &d, const std::array<bool, kGroups> &groups, int detail, const Timing &t);
/* DEEP SCAN: knobs measured together instead of one at a time - pairs that act on each other on a grid (at low, middle
 * and high notes), a few hundred patches with every knob at a random position at once (a Latin hypercube, the same for
 * every run of a device: seeded by its name; every tenth one kept back as a check), some of them as chords, two knobs
 * moving at different speeds on a held note, and the same reference patch every 30 steps (how the synth drifts).
 * Only knobs sent by MIDI; the LFO stays where it rests.
 * A synth with MACHINES gets the MACHINE SCAN instead: per machine (picked by hand) reference notes, every knob in
 * steps (a switch: every value), its pairs on a grid and patches with every knob at random (every tenth kept back). */
std::vector<Step> makeDeepPlan(const Device &d, int detail, const Timing &t);
uint32_t deepSeed(const Device &d);
/* how long a plan takes, about (seconds; steps that wait for the sound: their likely length) */
double estimateSeconds(const std::vector<Step> &plan, const Timing &t);

/* --------------------------------------------------------------------------------------------------- MIDI --- */
struct Msg {
    uint8_t d[3];
};
/* a control at a knob position (or raw: the value as it is): its messages (a CC, or the four of an NRPN) */
void controlMessages(const Control &c, int channel, int rawValue, std::vector<Msg> &out);
void fixedMessages(const Fixed &f, int channel, std::vector<Msg> &out);

/* what the Runner sends: through the DAW (sample offset in the block) or straight to a port */
struct MidiSink {
    virtual ~MidiSink() = default;
    virtual void send(int offset, const Msg &m) = 0;
};

/* -------------------------------------------------------------------------------------------------- Runner --- */
/* A recording: the step it belongs to, the audio (two channels), where the note went on and off */
struct Take {
    int step = -1;
    int length = 0, noteOn = 0, noteOff = 0;
    bool truncated = false;       /* (the sound had not settled / died away when the time was up) */
    std::vector<float> l, r;
};

class Runner
{
public:
    enum State { IDLE, RUNNING, WAIT_GO, DONE };
    static constexpr int kSlots = 2;

    /* (message thread, not while running) */
    void prepare(double sampleRate, float maxStepSeconds = 40.0f);
    /* growing: a plan that gets more steps while it runs - at its end the Runner waits (hungry()) until more come or
     * setOpen(false) lets it finish */
    bool start(const Device &d, std::vector<Step> plan, int channel, const Timing &t, bool growing = false);
    void stop() { stopReq = true; }
    void go() { goReq = true; }
    void skip() { skipReq = true; }
    void setPaused(bool p)
    {
        paused = p;
        if (!p)
            quietAlarm = false, clipAlarm = false;
    }
    bool isPaused() const { return paused.load(); }
    /* the last step GO was given for (a sound loaded by hand is there only from then on) */
    int goneStep() const { return gone.load(); }
    /* (message thread; append: false when there is no room left) */
    static constexpr size_t kMaxSteps = 6000;
    void setOpen(bool o) { open = o; }
    bool append(const std::vector<Step> &more);
    bool hungry() const { return waitingMore.load() && stepIndex.load() + 1 >= stepsTotal.load(); }
    /* the reference patch came back silent while the first one sounded: the run paused itself (the synth went quiet) */
    bool wentQuiet() const { return quietAlarm.load(); }
    /* three notes in a row clipped: the run paused itself (input gain too high) */
    bool clipStop() const { return clipAlarm.load(); }

    /* (audio thread) in: the synth's audio (1 or 2 channels) */
    void process(const float *const *in, int numChannels, int n, MidiSink &out);

    /* (message thread) a finished recording, or -1; then release(slot) when done with it */
    int fetch();
    Take &take(int k) { return slots[(size_t)k]; }
    void release(int k) { slotState[(size_t)k] = 0; }

    std::atomic<int> state{IDLE};
    std::atomic<int> stepIndex{-1};
    std::atomic<int> stepsTotal{0};
    std::atomic<float> stepProgress{0.0f};   /* 0..1 of the current step */
    std::atomic<float> levelDb{-120.0f};     /* the input's peak now */
    std::atomic<float> floorDb{-90.0f};      /* the noise floor (measured in the first step) */
    std::atomic<bool> clipped{false};
    std::atomic<int> midiSent{0};
    const std::vector<Step> &plan() const { return steps; }
    double sampleRate() const { return sr; }

private:
    enum Phase { P_START, P_SETTLE, P_WAITGO, P_WAITSLOT, P_PRE, P_HOLD, P_TAIL, P_GAP, P_END };
    void beginStep(MidiSink &out, int offset);
    void finishStep(bool truncated);
    float windowDb() const;

    double sr = 48000.0;
    int maxLen = 0;
    Device dev;
    std::vector<Step> steps;
    Timing tim;
    int channel = 1;
    std::array<Take, kSlots> slots;
    std::array<std::atomic<int>, kSlots> slotState{};   /* 0 free, 1 recording, 2 ready, 3 taken */
    std::array<int, kRoles> lastRaw{};
    std::vector<int> panelNow;    /* (the panel's state as last sent, -1: not known) */
    int panelSent = 0;
    std::atomic<bool> open{false}, waitingMore{false};
    std::vector<Msg> msgs;
    int phase = P_END, slot = -1, cur = -1;
    int64_t phasePos = 0, phaseLen = 0;
    int recPos = 0, quietRun = 0, steadyRun = 0;
    float lastWin = -200.0f, peakSeen = -200.0f;
    std::vector<float> winHist;   /* (the window levels of the held note, for "settled") */
    int sweepLast = -1, sweepLast2 = -1;
    /* a 20 ms window of the input's power, for "the sound has died away / settled" */
    std::vector<float> win;
    int winPos = 0, winCount = 0;
    double winSum = 0.0;
    double noiseAcc = 0.0;
    int64_t noiseN = 0;
    std::atomic<int> gone{-1};
    std::atomic<bool> stopReq{false}, goReq{false}, skipReq{false}, paused{false}, quietAlarm{false}, clipAlarm{false};
    float stepPeak = 0.0f;
    int clipRun = 0;
    float refPeak = -200.0f;   /* (the first reference patch's peak) */
};

/* ------------------------------------------------------------------------------------------------ analysis --- */
constexpr int kHarm = 32, kBands = 31;   /* harmonics; third-octave bands 20 Hz .. 20 kHz */
float bandCentre(int b);

/* A FINGERPRINT of how something sounds over time: the level in third octaves (50 Hz .. 16 kHz, left and right power) at
 * moments after the key goes down and after it comes up, the pitch, a vibrato's rate and depth, the stereo width. Two
 * recordings are as far apart as they sound: printDistance, in dB (a pitch 8 cents off counts as 1 dB). */
constexpr int kPrintBands = 26, kPrintOn = 8, kPrintOff = 5, kPrintSlices = kPrintOn + kPrintOff;
struct Print {
    bool silent = true;
    std::vector<float> cell;      /* kPrintSlices * kPrintBands, dB */
    std::array<float, 3> width{{-30.0f, -30.0f, -30.0f}};
    float cents = 0.0f, modRate = 0.0f, modCents = 0.0f;   /* (the rate as log2 Hz; 0 depth: none) */
    bool pitched = false;
    bool empty() const { return cell.empty(); }
};

struct Analysis {
    Print print;                  /* (TWIN SCAN's steps) */
    bool valid = false, silent = true, clipped = false, truncated = false;
    float peakDb = -120.0f, rmsDb = -120.0f;     /* the peak, the level while held */
    float latencyMs = 0.0f;                      /* note on to sound */
    float f0 = 0.0f, cents = 0.0f;               /* the pitch, and how far from the note */
    float centroidHz = 0.0f;
    std::array<float, kHarm> harm{};             /* the harmonics' levels (dB), -120 where none */
    std::vector<float> partials;                 /* (every harmonic up to 18 kHz, dB: for the filter's response) */
    std::vector<float> gaps;                     /* (the level halfway between harmonic h and h+1: the noise under them) */
    bool cutoffBeyond = false;                   /* (the cutoff is outside what the reference can show: not plotted) */
    std::array<float, kBands> bands{};           /* third-octave band levels (dB) */
    float attackMs = 0.0f;                       /* 10 % to 90 % of the peak */
    float riseMs = 0.0f;                         /* sound start to 90 % */
    float decayMs = 0.0f;                        /* the peak to 20 dB below it */
    float decay60Ms = 0.0f;                      /* (60 dB, from the slope) */
    float releaseMs = 0.0f;                      /* the note off to 20 dB below */
    float release60Ms = 0.0f;
    float sustainDb = 0.0f;                      /* the level at the note off, against the peak */
    float modHz = 0.0f, modCents = 0.0f, modDb = 0.0f;
    float zcModHz = 0.0f;                        /* (the rate from the period-by-period pitch: fast LFOs) */   /* a vibrato / tremolo: its rate and depth */
    float cutoffHz = 0.0f, peakGainDb = 0.0f, peakHz = 0.0f;   /* (filter tests, against their reference) */
    float hitPitchHz = 0.0f, hitEndPitchHz = 0.0f;   /* (drums) the strongest partial just after the hit and 80 ms later (a kick's drop) */
    float hitDecayMs = 0.0f, hitDecay60Ms = 0.0f;    /* (drums) the peak to 20 dB below; and to 60 dB, from the slope */
    float flatness = 0.0f;                           /* (drums) 0 tone .. 1 noise, the first 100 ms */
};

/* mono: the take's two channels as one (the louder one alone, when the other is all but silent) */
std::vector<float> monoOf(const Take &t);
Analysis analyse(const std::vector<float> &mono, double sr, const Take &t, const Step &s, float floorDb);
/* a filter test against its reference (the same note with the filter open): the cutoff, the resonance's peak */
void filterResponse(Analysis &a, const Analysis &ref, bool fromBands);

/* PATCH CHECK: is the synth on a plain patch? On a held note the pitch must stay on the played note (any octave):
 * a patch left over with an LFO or a mod on the pitch (or a self-oscillating filter swept by one) makes every
 * measurement useless. The pitch is followed in short windows over the held part. */
struct PatchCheck {
    int status = -1;              /* -1 not judged (no note, too high, too short), 0 fine, 1 not a plain patch */
    float offCents = 0.0f;        /* the median distance from the note (folded into one octave) */
    float spreadCents = 0.0f;     /* how far the pitch moves while the note is held */
    int windows = 0, voiced = 0;
    std::string why;              /* (status 1) what was found */
};
PatchCheck patchCheck(const std::vector<float> &mono, double sr, const Take &t, int note);

/* the summary curves for the panel and the profile: one point per finished step, by test */
struct Point {
    int test;
    float x, y;                   /* the knob(s) */
    float value;                  /* Hz, ms, cents ... */
};
float curveValue(const Analysis &a, int test);   /* the number a test is about (cutoff Hz, attack ms ...) */
const char *curveUnit(int test);

/* THE SAME SOUND TWICE: steps that send the synth the very same settings and note must sound the same. sameSoundKey: equal
 * for such steps (empty: not comparable); soundDistance: how far two recordings are apart (mean dB over the third-octave
 * bands that carry the sound; the same synth repeats itself within about 1 dB) */
std::string sameSoundKey(const Device &d, const Step &s);
float soundDistance(const Analysis &a, const Analysis &b);
constexpr float kSameSoundDb = 6.0f;
/* RUN CHECK: after a run, what in it can't be trusted (the same sound that came back different, a knob that did nothing
 * over a large part of its way, recordings that clipped or went silent). Empty: all good */
std::vector<std::string> runCheck(const Device &d, const std::vector<std::pair<Step, Analysis>> &results);

float noteHz(float note);
std::string percent(float v);     /* "25 %" */

/* MAP CHECK: before a run, is every control really reaching the synth? A rest note (clean: no noise, no wobble),
 * then each control at its two ends (around a setting where it can be heard): something must change. */
/* readTops: at its end every number at once at its highest value, no note, the synth's data asked for (evaluateTops) */
std::vector<Step> makeMapCheckPlan(const Device &d, const Timing &t, bool readTops = false);
struct TopLine {
    int state = 0, sent = 0, got = 0;
    bool isSwitch = false;
    bool fine() const { return std::abs(got - sent) <= (sent > 20 ? 2 : 0); }
};
/* did the highest values arrive? (data: the unpacked dump; only numbers whose place in it is known; empty: no use) */
std::vector<TopLine> evaluateTops(const Panel &p, const std::vector<uint8_t> &data);
/* READ BACK, on any synth: one number changed at a time, against the data at rest */
struct BackLine {
    int state = 0, sent = 0;
    std::vector<std::array<int, 3>> changed;   /* byte, at rest, changed */
    int arrived = -1;     /* (one byte, holding the number as it is sent: what is in it now; -1: can not be said) */
    int soundsUpTo = -1;  /* (... the highest value of that byte in the synth's own sounds of this run) */
    bool cut() const { return arrived >= 0 && arrived < sent - (sent > 20 ? 2 : 0); }   /* (it did not get as far as it was sent) */
};
std::vector<BackLine> readBackLines(const Panel &p, const std::vector<uint8_t> &rest, const std::map<int, std::pair<int, std::vector<uint8_t>>> &back,
                                    const std::vector<std::vector<uint8_t>> &sounds);
/* what is wrong with it, in words (none: fine) */
std::vector<std::string> readBackFaults(const Panel &p, const std::vector<BackLine> &lines);
struct MapCheckLine {
    std::string what;   /* "CUTOFF", "REST NOTE", "KICK" */
    int status = 0;     /* 0 ok, 1 no effect / a problem, 2 nothing heard */
    std::string hint;   /* what to do */
};
std::vector<MapCheckLine> evaluateMapCheck(const Device &d, const std::vector<std::pair<Step, Analysis>> &results);

/* ----------------------------------------------------------------------------------------------- TWIN SCAN --- */
/* One run that brings everything a plugin needs to become the synth's twin:
 *   1  the INIT untouched, as SOUND MATCH plays it
 *      (and the same key on one voice: if that repeats better, every knob is recorded on it - see oneVoiceHelps)
 *   2  VOICES: the same key again and again, each voice several times: how much the synth differs from itself (OWN
 *      SPREAD). That is the finish line: a plugin no further away than that can not be told from the synth.
 *   3  READ BACK (synths that send their sound by SysEx): every number changed once and the sound asked for: did the
 *      synth take it, and where does it keep it?
 *   4  EVERY KNOB of the panel, each where it can be heard. A few positions first; then C0PYC4T predicts the sound
 *      between two positions from its neighbours, records it, and goes on dividing only where it was wrong
 *      (refinePanel) - many recordings where a knob does much, few where it does little.
 *   5  CHECK patches: many knobs at random at once, never used for tuning: the proof.
 *   6  real sounds (as SOUND MATCH). Synths whose sounds are loaded by hand: these come first, then nobody is needed. */
Print fingerprint(const Take &t, double sr, const Analysis &a);
float printDistance(const Print &a, const Print &b);
Print printBetween(const Print &a, const Print &b, float f);   /* the sound expected a part f of the way from a to b */

struct TwinPlan {
    std::vector<Step> first;      /* the untouched sounds, the voices, READ BACK */
    std::vector<Step> knobs;      /* the knobs' first positions */
    std::vector<Step> last;       /* after the refining: the check patches, the real sounds by program change */
    double refineSeconds = 0.0;   /* the most the refining may take */
};
TwinPlan makeTwinPlan(const Device &d, bool byProgram, bool readBack, int firstProgram, int count, int bank, int detail, const Timing &t);

using Results = std::vector<std::pair<Step, Analysis>>;
struct OwnSpread {
    int presses = 0;
    float db = 0.0f;              /* the same key twice: the median distance ... */
    float farDb = 0.0f;           /* ... and two that differ much (one pair in twenty) */
    float cents = 0.0f;           /* between the voices: the pitch from lowest to highest */
    float levelDb = 0.0f;         /* ... the level */
    float meanDb = -120.0f;       /* how loud they are (rms) */
};
OwnSpread ownSpread(const Results &r, int test = T_PVOICE);   /* (T_PMONO: on one voice) */
/* did playing on one voice make the synth repeat itself better? Then every knob is recorded on it (putOnOneVoice) */
bool oneVoiceHelps(const Results &r);
void putOnOneVoice(const Panel &p, std::vector<Step> &v);
float refineTarget(const Results &r);   /* (how well the in-between has to be predicted, dB) */
/* the next positions to record (best first, as many as fit into the seconds left); empty: everything between the
 * recordings can be predicted, or the knob's own steps are reached */
std::vector<Step> refinePanel(const Device &d, const Results &r, int detail, const Timing &t, double secondsLeft);
struct KnobReport {
    int knob = -1, points = 0;
    float reach = 0.0f;           /* how much the sound changes over its way (the most, dB) */
    float worst = 0.0f;           /* how far off the prediction still is at the worst place (dB) */
    bool dead = false;            /* nothing changes: a wrong number, or it does not sound here */
};
std::vector<KnobReport> panelReport(const Device &d, const Results &r);

/* PRESETS: the synth's stored patches as they are (to rebuild them): program after program, each played as low and
 * middle single notes, two velocities and three chords, held and let ring. first: the first program (0-based, as
 * sent), count: how many, bank: -1 none, else sent as CC 0 = 0, CC 32 = bank. */
struct PresetTake {
    const char *name;             /* "C2 LOW" */
    std::vector<int> notes;       /* (the first is the step's note, the rest its chord) */
    int velocity;
};
const std::vector<PresetTake> &presetTakes();
std::vector<Step> makePresetPlan(int first, int count, int bank, const Timing &t);

/* SOUND MATCH: the synth as it really sounds, to lay a plugin beside it - no knob set by C0PYC4T. First the INIT program
 * untouched (loaded by hand, GO), then real sounds: by program change (byProgram, their data read by SysEx) or loaded /
 * set by hand; each as a few notes, a stab and a chord. Then each sound once more with one knob moving (cutoff, resonance,
 * drive: only byProgram, where a program change brings the sound back; never the same program twice in a row). A synth with
 * machines: the INIT of each. */
std::vector<Step> makeMatchPlan(const Device &d, bool byProgram, int first, int count, int bank, const Timing &t);

/* JOB: a recording job written for C0PYC4T (a .c0job file): named sounds, each loaded by a program change or, where
 * the synth can't (a sound from a pool, a drum kit), by hand with a prompt and GO; each played as the takes asked for
 * (names from presetTakes(), "DRUM" hits, or own notes). The package keeps the job, so every recording has its name. */
struct JobTake {
    std::string name;
    std::vector<int> notes;
    int velocity = 100;
    float holdS = -1.0f;          /* (< 0: the run's hold) */
};
struct JobItem {
    std::string label;            /* "A031 TUBEN" */
    std::string prompt;           /* (by hand) what to load; empty: "Load <label>" */
    int program = -1, bank = -1;  /* program >= 0: sent, no GO needed */
    std::vector<JobTake> takes;   /* empty: all of presetTakes() */
};
std::vector<JobTake> jobTakesNamed(const std::string &name);   /* "C2 LOW", "ALL", "DRUM", "SHORT": the takes; unknown: none */
std::vector<Step> makeJobPlan(const std::vector<JobItem> &items, const Timing &t);

/* a Sequential sound dump (F0 01 <model> <command> ... F7): its bytes, seven to every eight sent; empty when it is none */
std::vector<uint8_t> unpackDump(const std::vector<uint8_t> &sysex);

/* SysEx dump requests the synths answer with the loaded program's data (Sequential: its edit buffer; own hex: BB, PP
 * filled in with the bank and program); none or a bad template: empty */
enum DumpKind { DUMP_NONE, DUMP_REV2, DUMP_PROPHET6, DUMP_TRIGON6, DUMP_CUSTOM, DUMP_TAKE5, DUMP_FOURM, DUMP_PROPHET12, DUMP_PROPHET5, kDumpKinds };
const char *dumpName(int k);
int dumpForDevice(const std::string &deviceName);   /* (a built-in device's own request, or DUMP_NONE) */
/* custom: a hex template with BB for the bank and PP for the program ("F0 01 2F 05 BB PP F7") */
std::vector<uint8_t> dumpRequest(int kind, int bank, int program, const std::string &custom = {});
} // namespace cc
