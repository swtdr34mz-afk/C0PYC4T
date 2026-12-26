/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
#include "PluginProcessor.h"
#include "SwtdGesture.h"
#include "PluginEditor.h"
#include <cmath>
#include <set>

namespace
{
juce::String timeText(double s)
{
    if (s < 60.0)
        return juce::String((int)std::lround(s)) + " s";
    return juce::String((int)std::lround(s / 60.0)) + " min";
}
} // namespace

/* ============================================================================ the parameters === */
juce::AudioProcessorValueTreeState::ParameterLayout CopycatProcessor::layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{"detail", 1}, "Detail", StringArray{"QUICK", "NORMAL", "FINE"}, 1));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{"hold", 1}, "Hold", NormalisableRange<float>(0.5f, 2.0f, 0.01f), 1.0f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction(
                                                    [](float v, int) { return String(v, 2) + " x"; })));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{"tail", 1}, "Max Tail", NormalisableRange<float>(2.0f, 30.0f, 0.5f), 8.0f,
                                                AudioParameterFloatAttributes().withStringFromValueFunction(
                                                    [](float v, int) { return String(v, 1) + " s"; })));
    {
        NormalisableRange<float> r(50.0f, 1000.0f, 1.0f);
        r.setSkewForCentre(250.0f);
        l.add(std::make_unique<AudioParameterFloat>(ParameterID{"settle", 1}, "Settle", r, 250.0f,
                                                    AudioParameterFloatAttributes().withStringFromValueFunction(
                                                        [](float v, int) { return String((int)std::lround(v)) + " ms"; })));
    }
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"monitor", 1}, "Monitor", true));
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"deep", 1}, "Deep scan", false));
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"match", 1}, "Sound match", true));
    l.add(std::make_unique<AudioParameterBool>(ParameterID{"twin", 1}, "Twin scan", true));
    for (int g = 0; g < cc::kTestGroups; ++g)
        l.add(std::make_unique<AudioParameterBool>(ParameterID{gid(g), 1}, juce::String("Test ") + cc::groupName(g), true));
    return l;
}

CopycatProcessor::CopycatProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      params(*this, nullptr, "PARAMS", layout())
{
    loadDevices();
    current = 1;   /* (the Rev2: the synth this was made for first) */
    device = devices[(size_t)current];
    loadedJson = juce::JSON::toString(ccp::deviceToVar(device), true);
    label = "MY " + juce::String(device.name);
    portIn.onMessage = [this](const juce::MidiMessage &m) { midiFromSynth(m); };
    deviceChanged();
    setupRemote();
    startTimerHz(30);
}

CopycatProcessor::~CopycatProcessor()
{
    stopTimer();
    runner.stop();
    worker.removeAllJobs(false, 20000);
    portIn.close();
    portOut.close();
}

void CopycatProcessor::setupRemote()
{
    using K = swtd::remote::Kind;
    remote.addAction("start", "START", "RUN", [this] { start(); });
    remote.addAction("go", "GO", "RUN", [this] { go(); });
    remote.addAction("pause", "PAUSE", "RUN", [this] { togglePause(); });
    remote.addAction("skip", "SKIP", "RUN", [this] { skip(); });
    remote.addAction("stop", "STOP", "RUN", [this] { stop(); });
    remote.setLitGetter("go", [this] { return waiting(); });
    remote.setLitGetter("start", [this] { return running(); });
    remote.setLitGetter("pause", [this] { return runner.isPaused(); });
    remote.addParam("detail", "DETAIL", "TESTS", K::choice);
    remote.addParam("monitor", "MONITOR", "TESTS", K::toggle);
    remote.setPresetHooks([this](int d) { stepDevice(d); }, [this] { return deviceName(); });
    remote.setStatusGetter([this] {
        const int i = runner.stepIndex.load(), n = runner.stepsTotal.load();
        if (waiting() && i >= 0 && i < (int)runner.plan().size())
            return juce::String(runner.plan()[(size_t)i].prompt) + ", then GO";
        if (running() && i >= 0 && i < (int)runner.plan().size())
            return juce::String(i + 1) + " / " + juce::String(n) + "  " + juce::String(runner.plan()[(size_t)i].name);
        return label + " - " + deviceName() + " - ready";
    });
    remote.start();
}

bool CopycatProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), o = layouts.getMainOutputChannelSet();
    if (o != juce::AudioChannelSet::mono() && o != juce::AudioChannelSet::stereo())
        return false;
    return in == o;
}

void CopycatProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    const double nsr = sampleRate > 0 ? sampleRate : 48000.0;
    if (running()) {
        if (std::fabs(nsr - sr) < 1.0)
            return;
        runner.stop();   /* (a new rate in the middle: the recordings would not fit together) */
    }
    sr = nsr;
    runner.prepare(sr, 34.0f);
    out.ensureSize(8192);
}

void CopycatProcessor::setParam(const juce::String &id, float plain)
{
    if (auto *p = param(id)) {
        swtd::gestureBegin(p);
        p->setValueNotifyingHost(p->convertTo0to1(plain));
        swtd::gestureEnd(p);
    }
}

/* ============================================================================ the block === */
namespace
{
struct Sink : cc::MidiSink {
    juce::MidiBuffer &buf;
    ccp::PortOut &port;
    bool direct;
    double t0, msPer;
    int sent = 0;
    Sink(juce::MidiBuffer &b, ccp::PortOut &p, bool d, double t, double m) : buf(b), port(p), direct(d), t0(t), msPer(m) {}
    void send(int off, const cc::Msg &m) override
    {
        if (direct)
            port.push(t0 + (double)off * msPer, m.d[0], m.d[1], m.d[2]);
        else
            buf.addEvent(ccp::toMidi(m.d[0], m.d[1], m.d[2]), off);
    }
};
} // namespace

void CopycatProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    if (n <= 0)
        return;
    const int nin = getTotalNumInputChannels();
    for (int c = nin; c < getTotalNumOutputChannels(); ++c)
        buffer.clear(c, 0, n);
    /* MIDI in: the synth's own knobs (LEARN), when they come through the DAW; and what passes on (not the keys while
     * a test plays: nothing else should sound) */
    out.clear();
    const bool busy = running();
    for (const auto m : midi) {
        const auto &msg = m.getMessage();
        if (!inDirect.load())
            midiFromSynth(msg);
        if (!(busy && msg.isNoteOnOrOff()))
            out.addEvent(msg, m.samplePosition);
    }
    const double msPer = 1000.0 / sr;
    Sink sink(out, portOut, outDirect.load(), juce::Time::getMillisecondCounterHiRes() + (double)n * msPer, msPer);
    if (nin > 0) {
        const int before = runner.midiSent.load();
        runner.process(buffer.getArrayOfReadPointers(), juce::jmin(2, nin), n, sink);
        midiOutCount += runner.midiSent.load() - before;
        /* the screen's picture of the input */
        const int every = juce::jmax(1, (int)(sr * 0.004));
        const float *l = buffer.getReadPointer(0), *r = buffer.getReadPointer(juce::jmin(1, nin - 1));
        for (int i = 0; i < n; ++i) {
            const float v = 0.5f * (l[i] + r[i]);
            scHi = juce::jmax(scHi, v), scLo = juce::jmin(scLo, v);
            if (++scCount >= every) {
                const int w = (scopePos.load() + 1) % kScope;
                scopeHi[(size_t)w] = scHi;
                scopeLo[(size_t)w] = scLo;
                scopePos = w;
                scHi = -1.0f, scLo = 1.0f, scCount = 0;
            }
        }
    }
    if (value("monitor") < 0.5f)
        buffer.clear();
    midi.swapWith(out);
}

/* ============================================================================ LEARN === */
void CopycatProcessor::midiFromSynth(const juce::MidiMessage &m)
{
    if (m.isSysEx()) {
        /* (PRESETS) a patch's data: kept for the program loaded now */
        if ((presetMode.load() || mapping.load()) && running()) {
            const juce::ScopedLock sl(sysexLock);
            if (sysexIn.size() < 512)
                sysexIn.push_back({presetProg.load(), std::vector<juce::uint8>(m.getRawData(), m.getRawData() + m.getRawDataSize())});
        }
        midiIn++;
        return;
    }
    if (m.isNoteOn() && learnNoteVoice.load() >= 0) {
        learnedNote = m.getNoteNumber();
        midiIn++;
        return;
    }
    if (!m.isController())
        return;
    midiIn++;
    if (learnRole.load() < 0)
        return;
    const juce::SpinLock::ScopedLockType sl(learnLock);
    const int ch = juce::jlimit(0, 15, m.getChannel() - 1), num = m.getControllerNumber(), v = m.getControllerValue();
    auto note = [&](int kind, int number, int value, bool fourteen) {
        Seen *s = nullptr;
        for (auto &x : seen)
            if (x.count > 0 && x.kind == kind && x.num == number)
                s = &x;
        if (s == nullptr)
            for (auto &x : seen)
                if (x.count == 0) {
                    s = &x;
                    *s = Seen();
                    s->kind = kind, s->num = number;
                    break;
                }
        if (s == nullptr)
            return;
        ++s->count;
        if (fourteen) {
            s->fourteen = true;
            s->min14 = juce::jmin(s->min14, value), s->max14 = juce::jmax(s->max14, value);
        } else
            s->min7 = juce::jmin(s->min7, value), s->max7 = juce::jmax(s->max7, value);
        seenLast = juce::Time::getMillisecondCounter();
    };
    switch (num) {
    case 99: nrpnNum[ch] = (v << 7) | (nrpnNum[ch] & 127); break;
    case 98: nrpnNum[ch] = (nrpnNum[ch] & ~127) | v; break;
    case 6:
        nrpnMsb[ch] = v;
        note(cc::K_NRPN, nrpnNum[ch], v, false);
        break;
    case 38: note(cc::K_NRPN, nrpnNum[ch], (nrpnMsb[ch] << 7) | v, true); break;
    case 0: case 32: case 96: case 97: case 100: case 101: break;   /* (bank select, data inc / dec, RPN) */
    default:
        if (num < 120)
            note(cc::K_CC, num, v, false);
        break;
    }
}

void CopycatProcessor::learnNote(int voice)
{
    if (running() || voice < 0 || voice >= (int)device.drums.size())
        return;
    if (learnNoteVoice.load() == voice) {
        /* a second click: off (in LEARN ALL: the next voice) */
        learnNoteVoice = -1;
        if (learnAllOn.load())
            nextLearnAll(voice + 1);
        else
            message = "LEARN off";
        return;
    }
    learnedNote = -1;
    learnRole = -1;
    learnNoteVoice = voice;
    message = juce::String("LEARN: hit the pad of ") + device.drums[(size_t)voice].name + " (its note)";
}

void CopycatProcessor::learnAll()
{
    if (running())
        return;
    if (learnAllOn.load()) {
        learnAllOn = false;
        learnNoteVoice = -1;
        learnRole = -1;
        message = "LEARN ALL off";
        return;
    }
    learnAllOn = true;
    nextLearnAll(0);
}

void CopycatProcessor::learnSkip()
{
    const int r = learnRole.load();
    if (!learnAllOn.load() || r < 0)
        return;
    device.ctl[(size_t)r].kind = cc::K_NONE;
    deviceChanged();
    nextLearnAll(r + 1);
}

void CopycatProcessor::nextLearnAll(int role)
{
    learnRole = -1;
    if (device.isDrum()) {
        learnNoteVoice = -1;
        if (role >= (int)device.drums.size()) {
            learnAllOn = false;
            message = "LEARN ALL done: SAVE keeps it as a device (send the file to swtdr34mz on Discord)";
            return;
        }
        learnNote(role);
        message = "LEARN ALL " + juce::String(role + 1) + "/" + juce::String((int)device.drums.size()) + ": hit the pad of " +
                  device.drums[(size_t)role].name + " (not on it: click its LEARN)";
        return;
    }
    if (role >= cc::kRoles) {
        learnAllOn = false;
        message = "LEARN ALL done: SAVE keeps it as a device (send the file to swtdr34mz on Discord)";
        return;
    }
    learn(role);
    message = "LEARN ALL " + juce::String(role + 1) + "/" + juce::String(cc::kRoles) + ": turn " + cc::roleName(role) +
              " all the way down and up (not on this synth: click its LEARN)";
}

void CopycatProcessor::learn(int role)
{
    if (learnAllOn.load() && learnRole.load() == role) {
        learnSkip();
        return;
    }
    if (learnRole.load() == role) {
        /* a second click: done now (what was seen), or off */
        seenLast = 1;
        finishLearn();
        if (learnRole.load() >= 0) {
            learnRole = -1;
            message = "LEARN off";
        }
        return;
    }
    {
        const juce::SpinLock::ScopedLockType sl(learnLock);
        for (auto &s : seen)
            s = Seen();
        seenLast = juce::Time::getMillisecondCounter();
    }
    learnRole = role;
    message = juce::String("LEARN: turn ") + cc::roleName(role) + " on the synth, all the way down and up";
}

void CopycatProcessor::finishLearn()
{
    {
        const int v = learnNoteVoice.load(), n = learnedNote.load();
        if (v >= 0 && n >= 0 && v < (int)device.drums.size()) {
            device.drums[(size_t)v].note = n;
            learnNoteVoice = -1;
            learnedNote = -1;
            deviceChanged();
            if (learnAllOn.load())
                nextLearnAll(v + 1);
            else
                message = juce::String("LEARN: ") + device.drums[(size_t)v].name + " = note " + juce::String(n);
            return;
        }
    }
    const int role = learnRole.load();
    if (role < 0)
        return;
    Seen best;
    juce::uint32 last;
    {
        const juce::SpinLock::ScopedLockType sl(learnLock);
        for (auto &s : seen)
            if (s.count > best.count)
                best = s;
        last = seenLast;
    }
    const auto now = juce::Time::getMillisecondCounter();
    if (best.count == 0) {
        if (now - last > 30000 && !learnAllOn.load()) {
            learnRole = -1;
            message = "LEARN: nothing came in. Does the synth send its knobs (CC or NRPN), and does its MIDI out reach C0PYC4T?";
        }
        return;
    }
    if (best.count < 3 || now - last < 1500)
        return;
    auto &c = device.ctl[(size_t)role];
    c.kind = best.kind;
    c.number = best.num;
    c.msbOnly = false;
    if (best.kind == cc::K_CC) {
        c.lo = 0, c.hi = 127;
    } else if (best.fourteen) {
        c.lo = 0, c.hi = juce::jmax(1, best.max14);
    } else {
        c.msbOnly = true;
        c.lo = 0, c.hi = juce::jmax(1, best.max7);
    }
    /* an amount with a wide range (0..254 / 255, as Sequential's): bipolar, its middle is none */
    if ((role == cc::R_FENV_AMT || role == cc::R_LFO_AMT) && c.hi >= 250) {
        if (role == cc::R_FENV_AMT)
            c.lo = 0, c.base = 0.5f, c.bipolar = true;
        else
            c.lo = c.hi / 2, c.base = 0.0f, c.bipolar = true;
    }
    learnRole = -1;
    deviceChanged();
    if (learnAllOn.load()) {
        nextLearnAll(role + 1);
        return;
    }
    message = juce::String("LEARN: ") + cc::roleName(role) + " = " + cc::kindName(c.kind) + " " + juce::String(c.number) + "  (" + juce::String(c.lo) +
              " - " + juce::String(c.hi) + (c.kind == cc::K_NRPN && c.hi < 127 ? ": turned all the way?" : "") + ")";
}

/* ============================================================================ the run === */
cc::Timing CopycatProcessor::timing() const
{
    cc::Timing t;
    t.settleS = value("settle") / 1000.0f;
    t.holdScale = value("hold");
    t.maxTailS = value("tail");
    return t;
}

std::vector<cc::Step> CopycatProcessor::previewPlan() const
{
    if (twinOn()) {
        auto d = device;
        d.panel = cc::panelFor(device);
        const bool dump = matchDump() != cc::DUMP_NONE;
        auto tp = cc::makeTwinPlan(d, dump, dump, presetFirst, juce::jmin(presetCount, 32), presetBank, (int)value("detail"), timing());
        tp.first.insert(tp.first.end(), tp.knobs.begin(), tp.knobs.end());
        tp.first.insert(tp.first.end(), tp.last.begin(), tp.last.end());
        return tp.first;
    }
    if (matchOn())
        return matchPlan();
    /* (DEEP SCAN only where its knobs go by MIDI; a synth with knobs by hand records the normal tests instead) */
    if (value("deep") > 0.5f && !device.isDrum() && cc::groupNeeds(device, cc::G_DEEP).empty())
        return cc::makeDeepPlan(device, (int)value("detail"), timing());
    std::array<bool, cc::kGroups> g{};
    for (int i = 0; i < cc::kTestGroups; ++i)
        g[(size_t)i] = value(gid(i)) > 0.5f;
    return cc::makePlan(device, g, (int)value("detail"), timing());
}

int CopycatProcessor::matchDump() const
{
    /* the synth's own request; else the one chosen under PRESETS (its hex) */
    const int k = cc::dumpForDevice(device.name);
    return k != cc::DUMP_NONE ? k : presetDump == cc::DUMP_CUSTOM ? presetDump : (int)cc::DUMP_NONE;
}

std::vector<cc::Step> CopycatProcessor::matchPlan() const
{
    return cc::makeMatchPlan(device, matchDump() != cc::DUMP_NONE && device.machines.empty(), presetFirst, juce::jmin(presetCount, 32), presetBank, timing());
}

/* what a MAP CHECK stands for: this device on this port and channel */
juce::String CopycatProcessor::mapSignature() const
{
    return juce::String(outPort) + "|" + juce::String(channel.load()) + "|" + juce::JSON::toString(ccp::deviceToVar(device), true);
}

juce::String CopycatProcessor::match()
{
    if (outPort.isNotEmpty() && !portOut.isOpen() && !portOut.use(outPort))
        return "The MIDI port " + outPort + " could not be opened (in use by the DAW?)";
    const int dump = matchDump();
    /* the sounds' data comes back from the synth: its own MIDI in, if none is chosen */
    if (dump != cc::DUMP_NONE && inPort.isEmpty() && outPort.isNotEmpty() && ccp::PortIn::available().contains(outPort))
        setInPort(outPort);
    const auto t = timing();
    auto plan = matchPlan();
    if (plan.empty())
        return "SOUND MATCH is for synths; a drum machine: the normal tests";
    const auto route = outPort.isEmpty() ? juce::String("DAW MIDI out") : "port " + outPort;
    session = std::make_shared<ccp::Session>(device, plan, t, (int)value("detail"), sr, channel.load(), label, route, JucePlugin_VersionString);
    session->presets = true, session->match = true;
    {
        const juce::ScopedLock sl(sysexLock);
        sysexIn.clear();
    }
    runDump = dump, dumpRoute = outPort;
    dumpsGot = 0, lastDumpStep = -1, presetProg = -1, dumpDueStep = -1, dumpAsked = 0, noDumpTold = false;
    checkMode = false, mapMode = false;
    presetMode = true;
    if (!runner.start(device, plan, channel.load(), t)) {
        presetMode = false;
        session.reset();
        return "Could not start (the audio is not running?)";
    }
    wasRunning = true;
    return "SOUND MATCH: about " + timeText(cc::estimateSeconds(plan, t)) + ". Load INIT on the synth, turn nothing, then GO";
}

juce::String CopycatProcessor::twin()
{
    if (outPort.isNotEmpty() && !portOut.isOpen() && !portOut.use(outPort))
        return "The MIDI port " + outPort + " could not be opened (in use by the DAW?)";
    const int dump = matchDump();
    if (dump != cc::DUMP_NONE && inPort.isEmpty() && outPort.isNotEmpty() && ccp::PortIn::available().contains(outPort))
        setInPort(outPort);
    const auto t = timing();
    auto dev = device;
    dev.panel = cc::panelFor(device);
    auto plan = cc::makeTwinPlan(dev, dump != cc::DUMP_NONE, dump != cc::DUMP_NONE && outPort.isNotEmpty(), presetFirst, juce::jmin(presetCount, 32), presetBank,
                                 (int)value("detail"), t);
    if (plan.first.empty())
        return "TWIN SCAN needs a synth with knobs by MIDI";
    const auto route = outPort.isEmpty() ? juce::String("DAW MIDI out") : "port " + outPort;
    session = std::make_shared<ccp::Session>(dev, plan.first, t, (int)value("detail"), sr, channel.load(), label, route, JucePlugin_VersionString);
    session->plan.reserve(cc::Runner::kMaxSteps);
    session->presets = true, session->match = true, session->twin = true;
    {
        const juce::ScopedLock sl(sysexLock);
        sysexIn.clear();
    }
    runDump = dump, dumpRoute = outPort;
    dumpsGot = 0, lastDumpStep = -1, presetProg = -1, dumpDueStep = -1, dumpAsked = 0, noDumpTold = false;
    checkMode = false, mapMode = false, notSameAsked = false;
    twinKnobs = std::move(plan.knobs), twinLast = std::move(plan.last);
    twinLeft = plan.refineSeconds, twinStage = 1, twinRounds = 0;
    twinAhead = cc::estimateSeconds(twinKnobs, t) + cc::estimateSeconds(twinLast, t) + 0.6 * twinLeft;
    twinLine = "THE UNTOUCHED SOUND";
    presetMode = true;
    if (!runner.start(dev, plan.first, channel.load(), t, true)) {
        presetMode = false;
        session.reset();
        return "Could not start (the audio is not running?)";
    }
    wasRunning = true;
    return "TWIN SCAN: about " + timeText(cc::estimateSeconds(plan.first, t) + twinAhead) + ". Do what it asks at the start; after that it runs alone";
}

/* the plan is played to its end so far: what next? (every recording is in and analysed) */
void CopycatProcessor::growTwin()
{
    auto s = session;
    const auto t = timing();
    const auto got = s->results();
    std::vector<cc::Step> more;
    if (twinStage == 1) {
        s->oneVoice = cc::oneVoiceHelps(got);
        if (s->oneVoice) {
            cc::putOnOneVoice(s->dev.panel, twinKnobs);
            cc::putOnOneVoice(s->dev.panel, twinLast);
        }
        const auto own = cc::ownSpread(got);
        message = "Your synth differs from itself by " + juce::String(own.db, 1) + " dB, key after key" +
                  (s->oneVoice ? juce::String(". Every knob is recorded on one voice") : juce::String()) + ". Now every knob";
        if (const auto cut = s->cutShort(); !cut.isEmpty()) {
            runner.setPaused(true);
            message = "PAUSED: the synth does not take the knob's full way: " + cut.joinIntoString(", ") + " arrived. STOP and show this on the Discord (GO ON records only that part)";
        }
        more = std::move(twinKnobs);
        twinKnobs.clear();
        twinStage = 2, twinLine = "EVERY KNOB";
    } else if (twinStage == 2 || twinStage == 3) {
        twinStage = 3;
        if (++twinRounds <= 12)
            more = cc::refinePanel(s->dev, got, s->detail, t, twinLeft);
        twinLeft -= cc::estimateSeconds(more, t);
        if (!more.empty()) {
            std::set<int> knobs;
            for (auto &m : more)
                knobs.insert(m.knob);
            if (s->oneVoice)
                cc::putOnOneVoice(s->dev.panel, more);
            twinLine = "LOOKING CLOSER AT " + juce::String((int)knobs.size()) + (knobs.size() == 1 ? " KNOB" : " KNOBS") + " - ROUND " + juce::String(twinRounds);
            message = "TWIN SCAN: " + juce::String((int)more.size()) + " places it could not predict yet, at " + juce::String((int)knobs.size()) + " knobs. Looking closer";
        }
    }
    if (more.empty()) {
        more = std::move(twinLast);
        twinLast.clear();
        twinStage = 4, twinLeft = 0.0, twinLine = "CHECK PATCHES AND REAL SOUNDS";
        message = "TWIN SCAN: every knob is known. Now the check patches and real sounds";
    }
    twinAhead = cc::estimateSeconds(twinKnobs, t) + cc::estimateSeconds(twinLast, t) + (twinStage < 4 ? 0.6 * twinLeft : 0.0);
    s->grow(more);
    if (!runner.append(more) || twinStage == 4)
        runner.setOpen(false);
}

void CopycatProcessor::deviceChanged()
{
    twinOk = !device.isDrum() && device.machines.empty() && !cc::panelFor(device).empty();
    auto p = previewPlan();
    planSteps = (int)p.size();
    planSeconds = cc::estimateSeconds(p, timing());
    if (twinOn())   /* (and where it looks closer: how much is not known before; mostly well under the most it may take) */
        planSeconds += 0.6 * 60.0 * ((int)value("detail") == 0 ? 6 : (int)value("detail") == 2 ? 60 : 20);
}

juce::String CopycatProcessor::start()
{
    if (running())
        return "Already running";
    if (session != nullptr && session->pending.load() > 0)
        return "Still writing the last recordings, a moment";
    if (const auto clash = cc::mappingClash(device); !clash.empty())
        return "Not started: " + juce::String(clash) + ". One overwrites the other. LEARN the wrong one again";
    if (matchOn())
        return match();
    auto plan = previewPlan();
    if (plan.size() > 1 && mapOk != mapSignature()) {
        /* first: does every knob reach the synth? (a whole run where the filter never moved is useless) */
        auto m = mapCheck();
        startAfterMap = mapping.load();
        return startAfterMap ? m + " Then the run starts by itself." : m;
    }
    if (twinOn())
        return twin();
    if (plan.size() <= 1)
        return "No test can run: tell C0PYC4T at least the synth's CUTOFF (click its row, or LEARN; BY HAND is fine too)";
    if (outPort.isNotEmpty() && !portOut.isOpen() && !portOut.use(outPort))
        return "The MIDI port " + outPort + " could not be opened (in use by the DAW?)";
    juce::String note;
    if (value("deep") > 0.5f && !device.isDrum() && !cc::groupNeeds(device, cc::G_DEEP).empty())
        note = ". DEEP SCAN needs the cutoff and more knobs by MIDI, here they are by hand: this is a normal run";
    if (!device.sysexInit.empty()) {
        if (outPort.isNotEmpty() && portOut.sendSysex(device.sysexInit))
            note += " (basic program sent by SysEx)";
        else
            note += " (the SysEx program needs a MIDI port: load a basic program yourself)";
    }
    const auto t = timing();
    const auto route = outPort.isEmpty() ? juce::String("DAW MIDI out") : "port " + outPort;
    session = std::make_shared<ccp::Session>(device, plan, t, (int)value("detail"), sr, channel.load(), label, route, JucePlugin_VersionString);
    checkMode = false, mapMode = false, presetMode = false;
    notSameAsked = false;
    patchChecked = patchBad = 0;
    patchSkip = patchSkipNext || device.isDrum() || !device.machines.empty();   /* (an FM machine rarely sits on the note) */
    patchSkipNext = false;
    patchStopMsg.clear();
    if (!runner.start(device, plan, channel.load(), t)) {
        session.reset();
        return "Could not start (the audio is not running?)";
    }
    wasRunning = true;
    return "Running: " + juce::String((int)plan.size()) + " steps, about " + timeText(cc::estimateSeconds(plan, t)) + note;
}

void CopycatProcessor::stop()
{
    if (!running())
        return;
    runner.stop();
    if (session != nullptr && !checkMode)
        session->stopped = true;
}

juce::String CopycatProcessor::parseJob(const juce::String &json, std::vector<cc::JobItem> &items, juce::String &name)
{
    /* {"job": "DIGGATONI SWARMER", "synth": "Digitone II", "note": "...",
        "takes": ["ALL"],                                   (the default for every sound; optional)
        "sounds": [{"name": "A031 TUBEN", "load": "Track 1: load sound A031", "takes": ["C2 LOW", "C MAJOR"]},
                   {"name": "PROG 5", "program": 4, "bank": 0},
                   {"name": "KICK", "takes": ["DRUM"]},
                   {"name": "OWN", "takes": [{"name": "LOW E", "notes": [28], "velocity": 90, "hold": 1.5}]}]} */
    items.clear();
    const auto v = juce::JSON::parse(json);
    if (!v.isObject())
        return "JOB: not a C0PYC4T job file";
    name = v.getProperty("job", "JOB").toString();
    auto takesOf = [](const juce::var &t, std::vector<cc::JobTake> &out) -> juce::String {
        if (!t.isArray())
            return {};
        for (auto &e : *t.getArray()) {
            if (e.isString()) {
                auto add = cc::jobTakesNamed(e.toString().toUpperCase().toStdString());
                if (add.empty())
                    return "JOB: unknown take \"" + e.toString() + "\"";
                out.insert(out.end(), add.begin(), add.end());
            } else if (e.isObject()) {
                cc::JobTake k;
                k.name = e.getProperty("name", "TAKE").toString().toUpperCase().toStdString();
                if (auto *n = e.getProperty("notes", {}).getArray())
                    for (auto &x : *n) k.notes.push_back((int)x);
                k.velocity = (int)e.getProperty("velocity", 100);
                k.holdS = (float)(double)e.getProperty("hold", -1.0);
                if (k.notes.empty())
                    return "JOB: the take \"" + juce::String(k.name) + "\" has no notes";
                out.push_back(k);
            }
        }
        return {};
    };
    std::vector<cc::JobTake> deflt;
    if (auto e = takesOf(v.getProperty("takes", {}), deflt); e.isNotEmpty())
        return e;
    auto *arr = v.getProperty("sounds", {}).getArray();
    if (arr == nullptr || arr->isEmpty())
        return "JOB: no sounds in it";
    for (auto &e : *arr) {
        cc::JobItem it;
        it.label = e.getProperty("name", "SOUND " + juce::String(items.size() + 1)).toString().toUpperCase().toStdString();
        it.prompt = e.getProperty("load", "").toString().toStdString();
        it.program = e.hasProperty("program") ? juce::jlimit(0, 127, (int)e.getProperty("program", 0)) : -1;
        it.bank = e.hasProperty("bank") ? juce::jlimit(0, 127, (int)e.getProperty("bank", 0)) : -1;
        if (auto err = takesOf(e.getProperty("takes", {}), it.takes); err.isNotEmpty())
            return err;
        if (it.takes.empty())
            it.takes = deflt;
        items.push_back(it);
    }
    return {};
}

juce::String CopycatProcessor::job(const juce::File &f)
{
    if (running())
        return "Already running";
    if (session != nullptr && session->pending.load() > 0)
        return "Still writing the last recordings, a moment";
    const auto text = f.loadFileAsString();
    std::vector<cc::JobItem> items;
    juce::String name;
    if (auto err = parseJob(text, items, name); err.isNotEmpty())
        return err;
    if (outPort.isNotEmpty() && !portOut.isOpen() && !portOut.use(outPort))
        return "The MIDI port " + outPort + " could not be opened (in use by the DAW?)";
    const auto t = timing();
    auto plan = cc::makeJobPlan(items, t);
    const auto route = outPort.isEmpty() ? juce::String("DAW MIDI out") : "port " + outPort;
    auto dev = device;
    dev.name = "JOB";
    session = std::make_shared<ccp::Session>(dev, plan, t, (int)value("detail"), sr, channel.load(), label.isNotEmpty() ? label : name, route, JucePlugin_VersionString);
    session->presets = true;
    session->jobText = text, session->jobName = name;
    {
        const juce::ScopedLock sl(sysexLock);
        sysexIn.clear();
    }
    runDump = cc::DUMP_NONE;
    dumpsGot = 0, lastDumpStep = -1, presetProg = -1, dumpDueStep = -1;
    checkMode = false, mapMode = false;
    presetMode = true;
    if (!runner.start(dev, plan, channel.load(), t)) {
        presetMode = false;
        session.reset();
        return "Could not start (the audio is not running?)";
    }
    wasRunning = true;
    int byHand = 0;
    for (auto &it : items) byHand += it.program < 0 ? 1 : 0;
    return "JOB " + name + ": " + juce::String((int)items.size()) + " sounds, about " + timeText(cc::estimateSeconds(plan, t)) +
           (byHand > 0 ? ". " + juce::String(byHand) + " loaded by hand: load each, then GO" : juce::String());
}

juce::String CopycatProcessor::presets(int first, int count, int bank, int dump, const juce::String &hex)
{
    if (running())
        return "Already running";
    if (session != nullptr && session->pending.load() > 0)
        return "Still writing the last recordings, a moment";
    presetFirst = juce::jlimit(0, 127, first);
    presetCount = juce::jlimit(1, 128, count);
    presetBank = bank < 0 ? -1 : juce::jlimit(0, 127, bank);
    presetDump = juce::jlimit(0, (int)cc::kDumpKinds - 1, dump);
    presetHex = hex.trim();
    if (presetDump == cc::DUMP_CUSTOM && cc::dumpRequest(presetDump, 0, 0, presetHex.toStdString()).empty())
        return "PRESETS: the dump request is not valid hex (F0 ... F7, BB = bank, PP = program)";
    if (outPort.isNotEmpty() && !portOut.isOpen() && !portOut.use(outPort))
        return "The MIDI port " + outPort + " could not be opened (in use by the DAW?)";
    const auto t = timing();
    auto plan = cc::makePresetPlan(presetFirst, presetCount, presetBank, t);
    const auto route = outPort.isEmpty() ? juce::String("DAW MIDI out") : "port " + outPort;
    auto dev = device;
    dev.name = "PRESETS";   /* (the device's controls are not used: the patches are played as they are) */
    session = std::make_shared<ccp::Session>(dev, plan, t, (int)value("detail"), sr, channel.load(), label, route, JucePlugin_VersionString);
    session->presets = true;
    {
        const juce::ScopedLock sl(sysexLock);
        sysexIn.clear();
    }
    dumpsGot = 0;
    runDump = presetDump;
    lastDumpStep = -1, dumpDueStep = -1;
    presetProg = -1;
    checkMode = false, mapMode = false;
    presetMode = true;
    if (!runner.start(dev, plan, channel.load(), t)) {
        presetMode = false;
        session.reset();
        return "Could not start (the audio is not running?)";
    }
    wasRunning = true;
    juce::String note;
    if (presetDump != cc::DUMP_NONE) {
        if (outPort.isEmpty())
            note = ". The SysEx dump needs a MIDI port (SYNTH MIDI OUT): without it, sound only";
        else if (inPort.isEmpty())
            note = ". The patches' SysEx comes back through the DAW's MIDI in (if it lets SysEx through; best: a MIDI IN port)";
    }
    dumpRoute = outPort;
    return "PRESETS: " + juce::String(presetCount) + " programs from " + juce::String(presetFirst) + ", about " + timeText(cc::estimateSeconds(plan, t)) +
           ". Hands off the synth." + note;
}

juce::String CopycatProcessor::mapCheck()
{
    if (running())
        return "Wait until the run is done";
    if (const auto clash = cc::mappingClash(device); !clash.empty())
        return "MAP CHECK: " + juce::String(clash) + ". One overwrites the other. LEARN the wrong one again";
    /* (a synth that sends its data, through a port: do the knobs' highest values arrive?) */
    const int dump = cc::dumpForDevice(device.name);
    auto plan = cc::makeMapCheckPlan(device, timing(), dump != cc::DUMP_NONE && outPort.isNotEmpty());
    if (plan.empty())
        return "MAP CHECK: nothing to check";
    if (outPort.isNotEmpty() && !portOut.isOpen() && !portOut.use(outPort))
        return "The MIDI port " + outPort + " could not be opened (in use by the DAW?)";
    if (dump != cc::DUMP_NONE && inPort.isEmpty() && outPort.isNotEmpty() && ccp::PortIn::available().contains(outPort))
        setInPort(outPort);
    {
        const juce::ScopedLock sl(sysexLock);
        sysexIn.clear();
    }
    runDump = dump, dumpRoute = outPort, lastDumpStep = -1, dumpDueStep = -1, presetProg = -1;
    mapData.clear(), mapAsked = false;
    mapResults.clear();
    checkMode = true;
    mapMode = true;
    presetMode = false;
    mapping = true;
    if (!runner.start(device, plan, channel.load(), timing())) {
        mapping = false, mapMode = false;
        return "Could not start (the audio is not running?)";
    }
    wasRunning = true;
    return "MAP CHECK: " + juce::String((int)plan.size()) + " short notes, about " + juce::String((int)plan.size() * 2 / 60 + 1) + " min. Hands off the synth.";
}

void CopycatProcessor::finishMapCheck()
{
    mapping = false;
    const auto lines = cc::evaluateMapCheck(device, mapResults);
    juce::String rep;
    int bad = 0;
    for (auto &l : lines) {
        if (l.status != 0)
            ++bad;
        rep << (l.status == 0 ? "OK    " : (l.status == 2 ? "SILENT  " : "CHECK  ")) << juce::String(l.what) << ": " << juce::String(l.hint) << "\n";
    }
    if (lines.empty())
        rep = "Nothing was measured (stopped?)\n";
    const bool stopped = (int)mapResults.size() < (int)runner.plan().size();
    /* the highest values, in the synth's own data: a knob that gets only half its way records a plugin that is half right */
    juce::StringArray cut;
    if (mapAsked && !stopped) {
        const auto tops = cc::evaluateTops(device.panel, mapData);
        for (auto &l : tops)
            if (!l.fine()) {
                const auto what = juce::String(device.panel.state[(size_t)l.state].name) + ": sent " + juce::String(l.sent) + ", the synth has " + juce::String(l.got);
                rep << "CHECK  " << what << (l.isSwitch ? ". An older firmware on the synth?" : ". It does not get all the way") << "\n";
                ++bad;
                if (!l.isSwitch)
                    cut.add(what);
            }
        if (tops.empty()) {
            rep << "CHECK  HIGHEST VALUES: the synth did not send its data. MIDI IN: the synth (not also open in the DAW); on the synth SysEx to USB\n";
            ++bad;
        } else if (cut.isEmpty())
            rep << "OK    HIGHEST VALUES: " << juce::String((int)tops.size()) << " numbers read back, every knob gets all the way\n";
    }
    mapReport = (bad == 0 && !stopped ? juce::String("All good: every control reaches the synth. START away.\n\n")
                                     : juce::String(bad) + " to look at" + (stopped ? " (stopped early)" : "") + ":\n\n") +
                rep;
    mapBad = bad;
    mapReportSerial++;
    message = bad == 0 && !stopped ? "MAP CHECK: all good" : "MAP CHECK: " + juce::String(bad) + " to look at";
    /* (checked once per device, port and channel; with something to look at, the next START runs anyway: the user's call) */
    if (!stopped)
        mapOk = cut.isEmpty() ? mapSignature() : juce::String();
    if (!cut.isEmpty()) {
        /* (no "START again records anyway" here: it would record half of the knob) */
        startAfterMap = false;
        message = "NOT STARTED: " + cut[0] + (cut.size() > 1 ? " (and " + juce::String(cut.size() - 1) + " more)" : juce::String()) +
                  ". The synth does not take the knob's full way. Please show the MAP CHECK report on the Discord";
        return;
    }
    if (startAfterMap) {
        startAfterMap = false;
        if (bad == 0 && !stopped)
            message = "MAP CHECK: all good. " + start();
        else if (!stopped)
            message = "START held: " + juce::String(bad) + " to look at in the MAP CHECK report. Fix it, or START again to record anyway";
    }
}

juce::String CopycatProcessor::levelCheck()
{
    if (running())
        return "Wait until the run is done";
    /* one note: the device's settings between tests, a saw at C3 */
    cc::Step s;
    s.test = cc::T_WAVE;
    s.group = cc::G_WAVES;
    if (!device.waves.empty() && device.ctl[cc::R_WAVE].used())
        s.sets.push_back({cc::R_WAVE, (float)device.sawIndex()});
    s.note = 48;
    s.holdS = 1.5f;
    s.tailS = 0.3f;
    if (device.isDrum()) {
        /* (a drum machine: one hard hit of its first voice, the loudest it gets) */
        s.voice = 0;
        s.note = device.drums.front().note;
        s.velocity = 127;
        s.holdS = 0.06f;
        s.tailS = 1.5f;
    }
    s.name = "LEVEL CHECK";
    cc::Step nf;   /* first a moment of silence: the synth's noise floor (screen whine, hum, hiss) */
    nf.test = cc::T_NOISE, nf.group = -1, nf.name = "NOISE FLOOR", nf.note = -1, nf.keepPatch = true;
    nf.holdS = 1.0f, nf.tailS = 0.0f;
    checkFloor = -120.0f;
    if (outPort.isNotEmpty() && !portOut.isOpen() && !portOut.use(outPort))
        return "The MIDI port " + outPort + " could not be opened (in use by the DAW?)";
    checkMode = true;
    mapMode = false;
    presetMode = false;
    checking = true;
    std::vector<cc::Step> plan = {nf, s};
    if (!device.isDrum()) {
        /* then a chord, the filter open: four voices are far louder than one, and a DEEP SCAN plays chords - they
           must not clip either */
        cc::Step ch = s;
        ch.chord = {55, 60, 64};
        ch.velocity = 127;
        if (device.ctl[cc::R_CUTOFF].used())
            ch.sets.push_back({cc::R_CUTOFF, 1.0f});
        ch.name = "LEVEL CHECK CHORD";
        plan.push_back(ch);
        if (device.ctl[cc::R_RESO].sendable() && device.ctl[cc::R_CUTOFF].sendable()) {
            /* and the resonance all the way up while the filter opens: some filters whistle louder than any chord */
            cc::Step rs = s;
            rs.note = 36, rs.holdS = 2.5f, rs.velocity = 100;
            rs.sets.push_back({cc::R_RESO, 1.0f});
            rs.sweepRole = cc::R_CUTOFF, rs.sweepFrom = 0.15f, rs.sweepTo = 1.0f;
            rs.name = "LEVEL CHECK RESONANCE";
            plan.push_back(rs);
        }
    }
    if (!runner.start(device, plan, channel.load(), timing())) {
        checking = false;
        return "Could not start (the audio is not running?)";
    }
    wasRunning = true;
    return device.isDrum() ? "LEVEL CHECK: one hit..." : "LEVEL CHECK: one note, then a chord...";
}

juce::String CopycatProcessor::takeMessage()
{
    auto m = message;
    message.clear();
    return m;
}

/* ============================================================================ message thread === */
void CopycatProcessor::messageThreadWork()
{
    /* (PRESETS) each program's first step: ask the synth for the patch's SysEx; what came in goes to the package */
    const bool mapRun = checkMode && mapMode;
    if (presetMode.load() || mapRun) {
        const int si = runner.stepIndex.load();
        const auto &pl = runner.plan();
        /* (a sound loaded by hand is there after GO, not before: until 3.0 the INIT's data was the sound before it) */
        if (running() && !waiting() && si >= 0 && si < (int)pl.size() && si != lastDumpStep && pl[(size_t)si].firstOfPreset &&
            (!pl[(size_t)si].manual || runner.goneStep() == si)) {
            /* (half a second after the program change / the GO: the patch is loaded, and the request does not overtake it) */
            const auto now = juce::Time::getMillisecondCounter();
            if (dumpDueStep != si)
                dumpDueStep = si, dumpDueAt = now + 500;
            else if (now >= dumpDueAt) {
                lastDumpStep = si;
                presetProg = pl[(size_t)si].program;
                if (runDump != cc::DUMP_NONE && dumpRoute.isNotEmpty()) {
                    /* two sounds asked for and nothing came back: say so now, not after the run */
                    if (!mapRun && session != nullptr && session->match && dumpAsked >= 2 && dumpsGot == 0 && !noDumpTold) {
                        noDumpTold = true;
                        runner.setPaused(true);
                        message = "PAUSED: the synth does not send its sounds' data. Set MIDI IN to the synth, and SysEx to USB on the synth. Then STOP and START again (GO ON records without it)";
                    }
                    const auto rq = cc::dumpRequest(runDump, presetBank, pl[(size_t)si].program, presetHex.toStdString());
                    portOut.sendSysex(std::vector<juce::uint8>(rq.begin(), rq.end()));
                    ++dumpAsked;
                    mapAsked = mapAsked || mapRun;
                }
            }
        }
        std::vector<std::pair<int, std::vector<juce::uint8>>> got;
        {
            const juce::ScopedLock sl(sysexLock);
            got.swap(sysexIn);
        }
        if (mapRun) {
            for (auto &g : got)
                if (g.first == -3)
                    mapData = cc::unpackDump(g.second);
        } else if (auto s = session)
            for (auto &g : got) {
                s->addDump(g.first, std::move(g.second));
                dumpsGot++;
            }
    }
    /* the recordings: copied out of the runner (its slot free again at once), analysed and written on the worker */
    int k;
    while ((k = runner.fetch()) >= 0) {
        auto &t = runner.take(k);
        cc::Take meta;
        meta.step = t.step;
        meta.noteOn = t.noteOn;
        meta.noteOff = t.noteOff;
        meta.truncated = t.truncated;
        meta.length = t.length;
        std::vector<float> l(t.l.begin(), t.l.begin() + t.length), r(t.r.begin(), t.r.begin() + t.length);
        runner.release(k);
        if (checkMode && mapMode) {
            meta.l = std::move(l);
            meta.r = std::move(r);
            const auto &st = runner.plan()[(size_t)juce::jmax(0, meta.step)];
            mapResults.push_back({st, cc::analyse(cc::monoOf(meta), sr, meta, st, runner.floorDb.load())});
            message = "MAP CHECK: " + juce::String((int)mapResults.size()) + " / " + juce::String((int)runner.plan().size()) + "  " + st.name;
            continue;
        }
        if (checkMode) {
            meta.l = std::move(l);
            meta.r = std::move(r);
            const auto &st = runner.plan()[(size_t)juce::jmax(0, meta.step)];
            if (st.test == cc::T_NOISE) {
                checkFloor = cc::analyse(cc::monoOf(meta), sr, meta, st, -90.0f).rmsDb;
                message = "LEVEL CHECK: one note...";
                continue;
            }
            auto a = cc::analyse(cc::monoOf(meta), sr, meta, st, -90.0f);
            const int pk = (int)std::lround(a.peakDb);
            const bool more = meta.step + 1 < (int)runner.plan().size();
            if (st.sweepRole >= 0) {   /* (the last one: full resonance) */
                if (a.peakDb > -6.0f && !checkResult.contains("too hot") && !checkResult.contains("too loud"))
                    checkResult = "LEVEL CHECK: FULL RESONANCE REACHES " + juce::String(pk) + " dB - too hot. Turn the input gain down about " +
                                  juce::String(juce::jmax(3, pk + 9)) + " dB (it must stay under -6 dB), then LEVEL CHECK again";
                else if (!a.silent && a.peakDb <= -6.0f)
                    checkResult << ". Full resonance: " << pk << " dB - fine";
                message = checkResult;
                checking = false;
                continue;
            }
            if (!st.chord.empty()) {   /* (the chord, after the note: its headroom) */
                if (a.peakDb > -6.0f)   /* (not GOOD: a chord needs room, drive and resonance add more) */
                    checkResult = "LEVEL CHECK: A CHORD REACHES " + juce::String(pk) + " dB - too hot. Turn the input gain down about " +
                                  juce::String(juce::jmax(3, pk + 9)) + " dB (a chord must stay under -6 dB), then LEVEL CHECK again";
                else if (!a.silent)
                    checkResult << ". A chord: " << pk << " dB - fine";
                message = more && !a.silent ? juce::String("LEVEL CHECK: full resonance...") : checkResult;
                checking = more;
                continue;
            }
            if (a.silent && checkFloor < -110.0f)
                /* (not even a hiss: nothing is connected to this input at all) */
                checkResult = isStandalone() ? "LEVEL CHECK: NO INPUT AT ALL, not even noise. Pick your interface and the synth's input in the AUDIO settings"
                                             : "LEVEL CHECK: NO INPUT AT ALL, not even noise: the DAW does not let the input through. Arm this track (R) or switch its monitoring on, with the synth's input chosen";
            else if (a.silent)
                checkResult = "LEVEL CHECK: nothing heard. Is the synth's audio on this track's input, and its MIDI on channel " + juce::String(channel.load()) +
                              (outPort.isEmpty() ? " (through the DAW's MIDI out)?" : " (" + outPort + ")?");
            else if (a.peakDb > -1.0f)
                checkResult = "LEVEL CHECK: " + juce::String(pk) + " dB - too loud, it clips. Turn the input gain down (best: -24 to -14 dB, aim for -18)";
            else if (a.peakDb > -12.0f)
                checkResult = "LEVEL CHECK: " + juce::String(pk) + " dB - too hot: chords and drive get a lot louder later. Turn the input gain down (best: -24 to -14 dB, aim for -18)";
            else if (a.peakDb < -30.0f)
                checkResult = "LEVEL CHECK: " + juce::String(pk) + " dB - quiet. First the synth's own volume all the way up, then the input gain (best: -24 to -14 dB, aim for -18)";
            else
                checkResult = "LEVEL CHECK: " + juce::String(pk) + " dB" + (device.isDrum() ? juce::String() : ", " + juce::String(a.f0, 1) + " Hz") + " - good";
            /* the noise floor against the note: fine from 50 dB below, a hint from 40 */
            if (!a.silent && checkFloor > -119.0f) {
                const int fl = (int)std::lround(checkFloor), gap = (int)std::lround(a.peakDb - checkFloor);
                checkResult << ". Noise floor " << fl << " dB (" << gap << " dB below the note)";
                if (gap < 30 || checkFloor > -45.0f)
                    /* (too much: a BOOST / Hi-Z / mic input or a hum loop; NOT GOOD, so nobody records 35 minutes of it) */
                    checkResult = "LEVEL CHECK: TOO MUCH NOISE: " + juce::String(fl) + " dB without a note (" + juce::String(gap) +
                                  " dB below it). Interface: BOOST / PAD / Hi-Z off, line input, less gain; synth volume up. Still there? Synth and computer on one power strip";
                else if (gap < 40)
                    checkResult << " - noisy: synth volume all the way up, less input gain; check cables and hum. Fine to record: C0PYC4T takes the noise into account";
                else
                    checkResult << " - fine";
            }
            if (!a.silent && std::fabs(a.cents) > 60.0f)
                checkResult << ". The note is " << juce::String((int)std::lround(a.cents)) << " cents off: is the synth transposed?";
            if (!a.silent && !device.isDrum()) {
                const auto pc = cc::patchCheck(cc::monoOf(meta), sr, meta, st.note);
                if (pc.status == 1)
                    checkResult << ". Not a plain patch: " << juce::String(pc.why) << " - load an init patch (no LFO or mod on the pitch)";
            }
            if (more && !a.silent) {   /* (a chord still to come) */
                message = "LEVEL CHECK: a chord...";
                continue;
            }
            message = checkResult;
            checking = more;
            continue;
        }
        auto s = session;
        if (s == nullptr)
            continue;
        if (!patchSkip && !presetMode && patchChecked < 8 && patchStopMsg.isEmpty()) {
            const auto &st = runner.plan()[(size_t)juce::jmax(0, meta.step)];
            if ((st.test == cc::T_WAVE || st.test == cc::T_FREF) && !st.mute) {
                cc::Take tk = meta;
                tk.l = l, tk.r = r;
                const auto pc = cc::patchCheck(cc::monoOf(tk), sr, tk, st.note);
                if (pc.status >= 0) {
                    patchChecked++;
                    if (pc.status == 1 && ++patchBad >= 2) {
                        patchStopMsg = "STOPPED: the synth is not on a plain patch (" + juce::String(pc.why) +
                                       "). Load an init / basic patch: oscillator on, resonance 0, no LFO or mod on the pitch. Play a key by hand: a steady, plain tone. Then START again (START again right away runs without this check)";
                        patchSkipNext = true;
                        runner.stop();
                        s->stopped = true;
                        message = patchStopMsg;
                    }
                }
            }
        }
        s->pending++;
        worker.addJob([s, meta, l = std::move(l), r = std::move(r)]() mutable {
            s->add(meta, std::move(l), std::move(r));
            s->pending--;
        });
    }
    if (!runner.isPaused())
        soundChanged = false;
    if (auto s = session; s != nullptr && s->twin && running() && runner.hungry() && s->pending.load() == 0)
        growTwin();
    /* the same settings gave another sound, twice: pause once and say so, instead of recording an hour of it */
    if (auto s = session; s != nullptr && running() && !checkMode && (!presetMode || s->twin) && !notSameAsked && s->notSame.load() >= 2) {
        notSameAsked = true;
        soundChanged = true;
        runner.setPaused(true);
        message = "PAUSED: the same note with the same settings came back with a different sound. Was a knob moved, or is a wrong knob LEARNED? MAP CHECK helps. GO ON records on";
    }
    if (wasRunning && !running()) {
        wasRunning = false;
        if (checkMode && mapMode && mapping.load())
            finishMapCheck();
        else if (checkMode && checking.load()) {
            checking = false;
            message = "LEVEL CHECK stopped";
        }
    }
    /* the package, when the run is over (done or stopped) and every recording is written */
    if (auto s = session) {
        if (!running() && !checkMode && s->pending.load() == 0 && !s->packed.load() && !s->packing.load()) {
            if (s->finished.load() > 1) {
                s->packing = true;
                worker.addJob([s] { s->pack(); });
            } else if (runner.state.load() != cc::Runner::RUNNING) {
                s->packed = true;   /* (stopped before anything worth keeping) */
                s->folder.deleteRecursively();
            }
        }
        if (s->packed.load() && s->zipFile != lastZip && s->zipFile.existsAsFile()) {
            lastZip = s->zipFile;
            if (patchStopMsg.isNotEmpty())
                message = patchStopMsg;   /* (the few steps it made are not worth sending) */
            else
                message = (s->stopped.load() ? "Stopped. Package of the finished steps: " : "Done! Package ready: ") + lastZip.getFileName();
            if (!s->checks.empty() && patchStopMsg.isEmpty())
                message << "  -  RUN CHECK: " << juce::String(s->checks.front()) << (s->checks.size() > 1 ? " (more in report.html)" : "");
            if (s->presets) {
                message << "  (" << juce::String(s->dumpCount()) << " SysEx " << (s->dumpCount() == 1 ? "message" : "messages") << ")";
                presetMode = false;
            }
        }
    }
    finishLearn();
    /* the plan's length, now and then (the tests and the timing are parameters: they change without telling) */
    static int tick = 0;
    if (++tick % 15 == 0)
        deviceChanged();
    if (tick % 90 == 0) {
        if (outFailed())
            portOut.use(outPort);
        if (inFailed())
            portIn.use(inPort);
    }
}

/* ============================================================================ ports, rig === */
void CopycatProcessor::setOutPort(const juce::String &p)
{
    outPort = p;
    portOut.use(p);
    outDirect = p.isNotEmpty();
}

void CopycatProcessor::setInPort(const juce::String &p)
{
    inPort = p;
    portIn.use(p);
    inDirect = p.isNotEmpty();
}

void CopycatProcessor::takeFromRig(const ccp::RigDevice &d)
{
    label = d.port.toUpperCase().substring(0, 28);
    channel = d.channel;
    if (outPort.isNotEmpty() || isStandalone())
        setOutPort(d.port);
}

/* ============================================================================ the devices === */
void CopycatProcessor::loadDevices()
{
    devices = cc::builtInDevices();
    numBuiltIn = (int)devices.size();
    auto files = ccp::userDeviceFolder().findChildFiles(juce::File::findFiles, false, "*.c0pyc4t");
    files.sort();
    for (auto &f : files) {
        cc::Device d;
        if (ccp::deviceFromVar(juce::JSON::parse(f.loadFileAsString()), d))
            devices.push_back(d);
    }
}

const juce::String CopycatProcessor::getProgramName(int i)
{
    return i >= 0 && i < (int)devices.size() ? juce::String(devices[(size_t)i].name) : juce::String();
}

void CopycatProcessor::setCurrentProgram(int i)
{
    if (i < 0 || i >= (int)devices.size() || running())
        return;
    /* the name on the tape (and the ZIP's name) follows the synth, unless it was renamed by hand */
    if (label.isEmpty() || label.startsWith("MY "))
        label = "MY " + juce::String(devices[(size_t)i].name);
    current = i;
    device = devices[(size_t)i];
    loadedJson = juce::JSON::toString(ccp::deviceToVar(device), true);
    deviceChanged();
    /* the DAW's own program field (Cubase's bar above the plugin) shows the chosen device too, not the one before */
    juce::MessageManager::callAsync([w = juce::WeakReference<CopycatProcessor>(this)] {
        if (auto *p = w.get())
            p->updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withProgramChanged(true));
    });
}

void CopycatProcessor::stepDevice(int d)
{
    const int n = (int)devices.size();
    if (n > 0)
        setCurrentProgram(((current + d) % n + n) % n);
}

bool CopycatProcessor::edited() const { return juce::JSON::toString(ccp::deviceToVar(device), true) != loadedJson; }

bool CopycatProcessor::saveDevice(const juce::String &nameIn)
{
    auto name = nameIn.trim().toUpperCase().substring(0, 32);
    if (name.isEmpty())
        return false;
    auto folder = ccp::userDeviceFolder();
    folder.createDirectory();
    device.name = name.toStdString();
    auto file = folder.getChildFile(ccp::safeName(name) + ".c0pyc4t");
    if (!file.replaceWithText(juce::JSON::toString(ccp::deviceToVar(device), false)))
        return false;
    loadDevices();
    for (int i = numBuiltIn; i < (int)devices.size(); ++i)
        if (juce::String(devices[(size_t)i].name) == name)
            current = i;
    loadedJson = juce::JSON::toString(ccp::deviceToVar(device), true);
    return true;
}

bool CopycatProcessor::importFile(const juce::File &f)
{
    cc::Device d;
    if (!ccp::deviceFromVar(juce::JSON::parse(f.loadFileAsString()), d))
        return false;
    auto dest = ccp::userDeviceFolder();
    dest.createDirectory();
    if (f.getParentDirectory() != dest && !f.copyFileTo(dest.getChildFile(f.getFileName())))
        return false;
    loadDevices();
    for (int i = numBuiltIn; i < (int)devices.size(); ++i)
        if (devices[(size_t)i].name == d.name)
            setCurrentProgram(i);
    return true;
}

int CopycatProcessor::importFolder(const juce::File &folder)
{
    int n = 0;
    auto dest = ccp::userDeviceFolder();
    dest.createDirectory();
    for (auto &f : folder.findChildFiles(juce::File::findFiles, true, "*.c0pyc4t")) {
        cc::Device d;
        if (ccp::deviceFromVar(juce::JSON::parse(f.loadFileAsString()), d) && f.copyFileTo(dest.getChildFile(f.getFileName())))
            ++n;
    }
    loadDevices();
    return n;
}

/* ============================================================================ the state === */
void CopycatProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    auto state = params.copyState();
    juce::ValueTree s("SYNTH");
    s.setProperty("label", label, nullptr);
    s.setProperty("channel", channel.load(), nullptr);
    s.setProperty("outPort", outPort, nullptr);
    s.setProperty("inPort", inPort, nullptr);
    s.setProperty("device", juce::JSON::toString(ccp::deviceToVar(device), true), nullptr);
    s.setProperty("loaded", loadedJson, nullptr);
    s.setProperty("program", current, nullptr);
    s.setProperty("lastZip", lastZip.getFullPathName(), nullptr);
    s.setProperty("expertView", expertView, nullptr);
    s.setProperty("presetFirst", presetFirst, nullptr);
    s.setProperty("presetCount", presetCount, nullptr);
    s.setProperty("presetBank", presetBank, nullptr);
    s.setProperty("presetDump", presetDump, nullptr);
    s.setProperty("presetHex", presetHex, nullptr);
    s.setProperty("uiScale", uiScaleSet ? (double)uiScale.load() : 0.0, nullptr);
    state.removeChild(state.getChildWithName("SYNTH"), nullptr);
    state.appendChild(s, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void CopycatProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(params.state.getType()))
        return;
    auto state = juce::ValueTree::fromXml(*xml);
    auto s = state.getChildWithName("SYNTH");
    if (s.isValid()) {
        label = s.getProperty("label", label).toString();
        channel = juce::jlimit(1, 16, (int)s.getProperty("channel", 1));
        cc::Device d;
        if (ccp::deviceFromVar(juce::JSON::parse(s.getProperty("device", "").toString()), d)) {
            device = d;
            if (d.mended)
                message = juce::String(d.name) + ": saved with an older C0PYC4T, its numbers are corrected (some knobs went only half their way)";
        }
        loadedJson = s.getProperty("loaded", loadedJson).toString();
        if (cc::Device was; ccp::deviceFromVar(juce::JSON::parse(loadedJson), was))   /* (written as today: else an old project looks edited) */
            loadedJson = juce::JSON::toString(ccp::deviceToVar(was), true);
        current = juce::jlimit(0, juce::jmax(0, (int)devices.size() - 1), (int)s.getProperty("program", current));
        lastZip = juce::File(s.getProperty("lastZip", "").toString());
        expertView = (bool)s.getProperty("expertView", false);
        presetFirst = juce::jlimit(0, 127, (int)s.getProperty("presetFirst", 0));
        presetCount = juce::jlimit(1, 128, (int)s.getProperty("presetCount", 10));
        presetBank = juce::jlimit(-1, 127, (int)s.getProperty("presetBank", -1));
        presetDump = juce::jlimit(0, (int)cc::kDumpKinds - 1, (int)s.getProperty("presetDump", 0));
        presetHex = s.getProperty("presetHex", "").toString();
        const double sc = s.getProperty("uiScale", 0.0);
        if (sc > 0.1) {
            uiScale = (float)sc;
            uiScaleSet = true;
        }
        setOutPort(s.getProperty("outPort", "").toString());
        setInPort(s.getProperty("inPort", "").toString());
    }
    params.replaceState(state);
    if (!state.getChildWithProperty("id", "twin").isValid())   /* (saved before 3.0: what was chosen stays chosen) */
        setParam("twin", 0.0f);
    /* (replaceState leaves a parameter alone when its saved value equals its current one after rounding: every one set
     * to exactly what was saved) */
    for (auto *ap : getParameters())
        if (auto *rp = dynamic_cast<juce::RangedAudioParameter *>(ap)) {
            auto pt = state.getChildWithProperty("id", rp->getParameterID());
            if (!pt.isValid() || !pt.hasProperty("value"))
                continue;
            const float want = rp->convertTo0to1((float)(double)pt.getProperty("value"));
            if (std::fabs(rp->getValue() - want) > 1.0e-6f)
                rp->setValueNotifyingHost(want);
        }
    deviceChanged();
}

juce::AudioProcessorEditor *CopycatProcessor::createEditor() { return new CopycatEditor(*this); }

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new CopycatProcessor(); }
