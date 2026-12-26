/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* C0PYC4T - the processor. An audio effect on the track the hardware synth comes in on: it plays the synth through
 * a test plan by MIDI (through the DAW - its MIDI out - or straight to a MIDI port), records the synth's audio from
 * its input, step by step, and leaves a package (recordings, profile.json, report.html, one ZIP) to send to whoever
 * builds the synth's plugin. The audio passes through (MONITOR) or is muted.
 *
 * The device (which CC or NRPN moves the synth's cutoff, envelopes, LFO ...) is chosen like a preset: the built-in
 * ones, your own (SAVE). A control is taught by turning the synth's own knob (LEARN: the synth's MIDI out has to reach
 * C0PYC4T, through the DAW or a MIDI input port). The device, the synth's name, channel and ports stay with the
 * project; the timing and which tests run are parameters (automation, MIDI learn: a right click). */
#pragma once
#include "../core/Copycat.h"
#include "DeviceIO.h"
#include "MidiPorts.h"
#include "Package.h"
#include "SwtdRemote.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include <memory>

class CopycatProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    CopycatProcessor();
    ~CopycatProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "C0PYC4T"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    /* the devices are the programs: the built-in ones, then yours (Documents/SWTD AUDIO/C0PYC4T Devices) */
    int getNumPrograms() override { return juce::jmax(1, (int)devices.size()); }
    int getCurrentProgram() override { return current; }
    void setCurrentProgram(int) override;
    const juce::String getProgramName(int) override;
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    /* ---- the parameters */
    juce::AudioProcessorValueTreeState params;
    juce::RangedAudioParameter *param(const juce::String &id) { return params.getParameter(id); }
    float value(const juce::String &id) const { return params.getRawParameterValue(id)->load(); }
    void setParam(const juce::String &id, float plain);
    static juce::String gid(int g) { return "g_" + juce::String(cc::groupKey(g)); }

    /* ---- the device (message thread) */
    cc::Device device;
    std::vector<cc::Device> devices;     /* built-in, then the user's */
    int numBuiltIn = 0;
    void loadDevices();
    void stepDevice(int d);
    bool saveDevice(const juce::String &name);
    int importFolder(const juce::File &folder);
    bool importFile(const juce::File &f);
    bool edited() const;
    juce::String deviceName() const { return juce::String(device.name); }
    void deviceChanged();                /* (a control changed: the plan's length again) */

    /* ---- the synth: its name (the package's), channel, ports */
    juce::String label;
    std::atomic<int> channel{1};
    juce::String outPort, inPort;        /* empty: through the DAW */
    void setOutPort(const juce::String &p);
    void setInPort(const juce::String &p);
    bool outFailed() const { return outPort.isNotEmpty() && !portOut.isOpen(); }
    bool inFailed() const { return inPort.isNotEmpty() && !portIn.isOpen(); }
    void takeFromRig(const ccp::RigDevice &d);

    /* ---- the run */
    cc::Runner runner;
    std::atomic<bool> soundChanged{false};   /* (paused: the same settings came back with another sound) */
    std::shared_ptr<ccp::Session> session;
    std::vector<cc::Step> previewPlan() const;     /* (what START would play now) */
    cc::Timing timing() const;
    juce::String start();                /* a line for the user */
    void stop();
    void go() { runner.go(); }
    void skip() { runner.skip(); }
    void togglePause() { runner.setPaused(!runner.isPaused()); }
    bool running() const { return runner.state.load() == cc::Runner::RUNNING || runner.state.load() == cc::Runner::WAIT_GO; }
    bool waiting() const { return runner.state.load() == cc::Runner::WAIT_GO; }
    juce::String levelCheck();
    std::atomic<bool> checking{false};
    float checkFloor = -120.0f;          /* (the level check's noise floor) */
    juce::String checkResult;            /* (the level check's answer, once) */
    /* MAP CHECK: does every control reach the synth? (its report: shown by the panel when mapReportSerial moves) */
    juce::String mapCheck();
    std::atomic<bool> mapping{false};
    juce::String mapReport;
    std::atomic<int> mapReportSerial{0}, mapBad{0};
    /* PRESETS: the synth's own patches as they are (program after program: single notes, velocities, chords), and,
       where the synth sends it, each patch's SysEx - to rebuild the factory sounds. first: the program number as sent
       (0 = the bank's first), bank -1: none sent (the bank chosen on the synth), dump: cc::DumpKind */
    /* SOUND MATCH: the INIT and real sounds as they are (cc::makeMatchPlan) */
    bool matchOn() const { return value("match") > 0.5f && !device.isDrum() && !twinOn(); }
    /* TWIN SCAN: everything a plugin needs, in one run that finds by itself where to look closer (cc::makeTwinPlan) */
    bool twinPossible() const { return twinOk; }      /* (its knobs by MIDI) */
    bool twinOn() const { return value("twin") > 0.5f && twinOk; }
    juce::String twin();
    juce::String twinLine;               /* (what it is doing, in words) */
    double twinAhead = 0.0;              /* (seconds of steps not in the plan yet, about) */
    int matchDump() const;
    std::vector<cc::Step> matchPlan() const;
    juce::String match();
    juce::String presets(int first, int count, int bank, int dump, const juce::String &hex);
    int presetFirst = 0, presetCount = 10, presetBank = -1, presetDump = cc::DUMP_NONE;
    juce::String presetHex;
    std::atomic<bool> presetMode{false};
    /* JOB: a recording job (.c0job) written for this synth: named sounds, each with its takes; the ZIP keeps the job */
    juce::String job(const juce::File &f);
    static juce::String parseJob(const juce::String &json, std::vector<cc::JobItem> &items, juce::String &name);
    std::atomic<int> dumpsGot{0};
    juce::File lastZip;
    juce::String takeMessage();          /* (a line for the bar, once) */
    int planSteps = 0;
    double planSeconds = 0.0;

    /* ---- LEARN: the next control moved on the synth becomes this role's */
    std::atomic<int> learnRole{-1};
    void learn(int role);
    /* LEARN ALL: every control in turn (turn it on the synth; it moves on by itself, SKIP / a second click: not on this synth) */
    std::atomic<bool> learnAllOn{false};
    void learnAll();
    void learnSkip();
    void nextLearnAll(int role);
    /* (drum machines) a voice's note: hit its pad */
    std::atomic<int> learnNoteVoice{-1}, learnedNote{-1};
    void learnNote(int voice);
    std::atomic<int> midiIn{0};

    /* ---- for the panel: the input's shape over the last two seconds (min / max every 4 ms) */
    static constexpr int kScope = 512;
    std::array<std::atomic<float>, kScope> scopeHi{}, scopeLo{};
    std::atomic<int> scopePos{0};
    std::atomic<int> midiOutCount{0};
    std::atomic<float> uiScale{1.0f};
    bool expertView = false;             /* (the window: the EXPERT panel or the simple steps) */
    bool uiScaleSet = false;
    bool isStandalone() const { return wrapperType == wrapperType_Standalone; }
    double sampleRateNow() const { return sr; }

    swtd::remote::Remote remote{"C0PYC4T", juce::Colour(0xffffb24a), this};

private:
    juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void setupRemote();
    void timerCallback() override { messageThreadWork(); }

public:
    void messageThreadWork();   /* (the timer's work: public for the self test) */
    int pendingJobs() { return worker.getNumJobs(); }

private:
    void midiFromSynth(const juce::MidiMessage &m);   /* (audio or MIDI input thread) */
    void finishLearn();

    double sr = 48000.0;
    int current = 0;
    juce::String loadedJson;             /* (the device as loaded: edited() compares with it) */
    ccp::PortOut portOut;
    ccp::PortIn portIn;
    juce::ThreadPool worker{1};
    juce::String message;
    bool checkMode = false, wasRunning = false, mapMode = false;
    /* PATCH CHECK: the run's first plain notes (WAVE, FILTER REFERENCE) must hold their pitch, or the synth is not on a
       plain patch and the run stops (START again right after: runs without it) */
    int patchChecked = 0, patchBad = 0;
    bool patchSkipNext = false, patchSkip = false;
    bool notSameAsked = false;
    juce::String patchStopMsg;
    std::vector<std::pair<cc::Step, cc::Analysis>> mapResults;
    void finishMapCheck();
    bool twinOk = false;
    int twinStage = 0, twinRounds = 0;   /* 1 untouched sounds and voices, 2 every knob, 3 looking closer, 4 checks and sounds */
    double twinLeft = 0.0;
    std::vector<cc::Step> twinKnobs, twinLast;
    void growTwin();
    /* (PRESETS) the SysEx that came in, and for which program (the MIDI thread fills it, the message thread empties it) */
    juce::CriticalSection sysexLock;
    std::vector<std::pair<int, std::vector<juce::uint8>>> sysexIn;
    std::atomic<int> presetProg{-1};
    int lastDumpStep = -1;
    int runDump = 0, dumpAsked = 0, dumpDueStep = -1;   /* (this run's dump request) */
    juce::uint32 dumpDueAt = 0;
    bool noDumpTold = false;
    std::vector<uint8_t> mapData;                       /* (MAP CHECK: the synth's data with every number at its highest) */
    bool mapAsked = false;
    juce::String mapOk;                                 /* (mapSignature() of the last finished MAP CHECK) */
    bool startAfterMap = false;
    juce::String mapSignature() const;
    juce::String dumpRoute;
    juce::MidiBuffer out;

    /* LEARN's state: the NRPN being assembled per channel, what was seen (under a spin lock: two threads) */
    juce::SpinLock learnLock;
    int nrpnNum[16]{}, nrpnMsb[16]{};
    bool nrpn14[16]{};
    /* (the controls seen while the knob is turned: the one moved most wins - a mod wheel touched by accident loses) */
    struct Seen {
        int kind = cc::K_NONE, num = -1, count = 0, min7 = 127, max7 = 0, min14 = 16383, max14 = 0;
        bool fourteen = false;
    };
    std::array<Seen, 8> seen;
    juce::uint32 seenLast = 0;
    std::atomic<bool> outDirect{false}, inDirect{false};
    float scHi = -1.0f, scLo = 1.0f;
    int scCount = 0;
    JUCE_DECLARE_WEAK_REFERENCEABLE(CopycatProcessor)
};
