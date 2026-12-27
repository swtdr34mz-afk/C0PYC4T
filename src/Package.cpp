/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
#include "Package.h"
#include "DeviceIO.h"
#include <cmath>
#include <map>
#include <unordered_map>

namespace ccp
{
namespace
{
const char *testKey(int t)
{
    static const char *n[] = {"noise_floor", "wave", "filter_reference", "filter", "noise_reference", "noise_filter", "sweep", "keytrack",
                              "filter_env_decay", "filter_env_attack", "amp_attack", "amp_decay", "amp_release", "lfo", "velocity", "drift", "drive",
                              "drum_hit", "drum_repeat", "drum_pitch", "drum_decay", "drum_tone", "map_check", "preset", "self_oscillation",
                              "deep_pair", "deep_random", "deep_chord", "deep_moving", "deep_reference",
                              "machine_picked", "machine_reference", "machine_knob", "machine_pair", "machine_random",
                              "voice", "one_voice", "read_back", "panel_reference", "panel_knob", "panel_check"};
    static_assert(sizeof n / sizeof n[0] == cc::kTests, "a word for every test");
    return t >= 0 && t < cc::kTests ? n[t] : "?";
}
const char *detailName(int d)
{
    static const char *n[3] = {"QUICK", "NORMAL", "FINE"};
    return n[juce::jlimit(0, 2, d)];
}
juce::String num(float v, int dec = 1)
{
    if (!std::isfinite(v))
        return "0";
    return juce::String(v, dec);
}
} // namespace

juce::String safeName(const juce::String &s)
{
    auto t = juce::File::createLegalFileName(s.trim()).replaceCharacters("%", "_");
    return t.isEmpty() ? juce::String("SYNTH") : t.substring(0, 60);
}

Session::Session(const cc::Device &d, std::vector<cc::Step> p, const cc::Timing &t, int det, double rate, int ch, const juce::String &lab,
                 const juce::String &rt, const juce::String &ver)
    : dev(d), plan(std::move(p)), timing(t), detail(det), sr(rate), channel(ch), label(lab), route(rt), version(ver), started(juce::Time::getCurrentTime())
{
    res.resize(plan.size());
    auto base = packageFolder();
    auto name = safeName(label.isNotEmpty() ? label : juce::String(dev.name)) + " " + started.formatted("%Y-%m-%d %H-%M");
    folder = base.getNonexistentChildFile(name, "", false);
}

void Session::grow(const std::vector<cc::Step> &more)
{
    const juce::ScopedLock sl(lock);
    plan.insert(plan.end(), more.begin(), more.end());
    res.resize(plan.size());
}

cc::Results Session::results() const
{
    const juce::ScopedLock sl(lock);
    cc::Results r;
    for (size_t i = 0; i < plan.size(); ++i)
        if (res[i].done)
            r.push_back({plan[i], res[i].a});
    return r;
}

void Session::readBack()
{
    /* the sound's data with one number changed, against the data at rest: which bytes are that number's, and did it arrive */
    std::vector<uint8_t> rest;
    std::map<int, std::pair<int, std::vector<uint8_t>>> back;
    std::vector<std::vector<uint8_t>> sounds;
    for (auto &d : dumps) {
        const auto data = cc::unpackDump(d.second);
        if (d.first == 1000)
            rest = data;
        else if (d.first > 1000)
            back[d.first - 1001].second = data;
        else if (d.first >= 0)
            sounds.push_back(data);
    }
    for (auto &s : plan)
        if (s.test == cc::T_PREAD && !s.pset.empty())
            if (auto it = back.find(s.pset.back().first); it != back.end())
                it->second.first = s.pset.back().second;
    backs = cc::readBackLines(dev.panel, rest, back, sounds);
}

juce::StringArray Session::cutShort()
{
    const juce::ScopedLock sl(lock);
    readBack();
    juce::StringArray v;
    for (auto &b : backs)
        if (b.cut())
            v.add(juce::String(dev.panel.state[(size_t)b.state].name) + " " + juce::String(b.arrived) + " of " + juce::String(b.sent));
    return v;
}

void Session::add(const cc::Take &meta, std::vector<float> l, std::vector<float> r)
{
    if (meta.step < 0 || meta.step >= (int)plan.size())
        return;
    const cc::Step &s = plan[(size_t)meta.step];
    cc::Take t = meta;
    t.length = (int)l.size();
    t.l = std::move(l);
    t.r = std::move(r);
    auto mono = cc::monoOf(t);
    cc::Analysis a = cc::analyse(mono, sr, t, s, floorDb.load());
    if (s.test == cc::T_NOISE && meta.step == 0)
        floorDb = a.rmsDb;
    if (twin)
        a.print = cc::fingerprint(t, sr, a);
    {
        const juce::ScopedLock sl(lock);
        if (s.test == cc::T_FREF)
            ref = meta.step;
        if (s.test == cc::T_FNOISE_REF)
            noiseRef = meta.step;
        if ((s.test == cc::T_FILTER || s.test == cc::T_KEYTRACK) && ref >= 0)
            cc::filterResponse(a, res[(size_t)ref].a, false);
        if (s.test == cc::T_FNOISE && noiseRef >= 0)
            cc::filterResponse(a, res[(size_t)noiseRef].a, true);
    }
    if (a.clipped)
        clipped = true;

    /* the recording: 24 bit; one channel when the other is the same or silent */
    folder.getChildFile("wav").createDirectory();
    bool same = true;
    double el = 0.0, er = 0.0;
    for (int i = 0; i < t.length; ++i) {
        if (same && std::fabs(t.l[(size_t)i] - t.r[(size_t)i]) > 1.0e-6f)
            same = false;
        el += (double)t.l[(size_t)i] * t.l[(size_t)i];
        er += (double)t.r[(size_t)i] * t.r[(size_t)i];
    }
    const bool mono1 = same || er < el * 0.001 || el < er * 0.001;
    const auto groupWord = s.test >= cc::T_PVOICE && s.test <= cc::T_PCHECK ? juce::String(s.test == cc::T_PKNOB ? "knob" : "twin") : s.test == cc::T_PRESET ? juce::String("preset") : juce::String(cc::groupName(s.group < 0 ? 0 : s.group, dev.isDrum()));
    const auto fname = juce::String(meta.step).paddedLeft('0', 3) + " " + safeName(groupWord).toLowerCase() + " - " + safeName(juce::String(s.name)).toLowerCase() + (twin ? ".flac" : ".wav");   /* (TWIN SCAN: hundreds of recordings - half the size, nothing lost) */
    auto file = folder.getChildFile("wav").getChildFile(s.test == cc::T_NOISE && meta.step == 0 ? juce::String(twin ? "000 noise floor.flac" : "000 noise floor.wav") : fname);
    file.deleteFile();
    if (s.test != cc::T_PREAD) {   /* (READ BACK plays nothing) */
        std::unique_ptr<juce::OutputStream> os(file.createOutputStream());
        juce::WavAudioFormat wavFormat;
        juce::FlacAudioFormat flacFormat;
        juce::AudioFormat &wav = twin ? static_cast<juce::AudioFormat &>(flacFormat) : wavFormat;
        const std::unordered_map<juce::String, juce::String> info{
            {juce::WavAudioFormat::bwavDescription, juce::String("C0PYC4T: ") + juce::String(dev.name) + " - " + juce::String(s.name)},
            {juce::WavAudioFormat::bwavOriginator, "C0PYC4T " + version}};
        const auto opts = juce::AudioFormatWriterOptions().withSampleRate(sr).withNumChannels(mono1 ? 1 : 2).withBitsPerSample(24).withMetadataValues(info);
        if (os != nullptr)
            if (auto w = wav.createWriterFor(os, opts)) {
                const float *ch[2] = {t.l.data(), t.r.data()};
                if (mono1 && !same && er > el)
                    ch[0] = t.r.data();
                w->writeFromFloatArrays(ch, mono1 ? 1 : 2, t.length);
            }
    }
    {
        const juce::ScopedLock sl(lock);
        auto &rr = res[(size_t)meta.step];
        rr.a = a;
        rr.a.truncated = meta.truncated || a.truncated;
        rr.file = s.test == cc::T_PREAD ? juce::String() : "wav/" + file.getFileName();
        rr.done = true;
        /* the same settings as an earlier step: does it sound the same? */
        if (const auto key = presets && !s.panel ? std::string() : cc::sameSoundKey(dev, s); !key.empty()) {
            const auto it = sameFirst.find(key);
            if (it == sameFirst.end())
                sameFirst[key] = meta.step;
            else if (cc::soundDistance(res[(size_t)it->second].a, a) > cc::kSameSoundDb)
                notSame++;
        }
    }
    last = meta.step;
    ++finished;
}

StepResult Session::result(int step) const
{
    const juce::ScopedLock sl(lock);
    return step >= 0 && step < (int)res.size() ? res[(size_t)step] : StepResult();
}

const char *Session::chartName(int w)
{
    static const char *n[kCharts] = {"FILTER CUTOFF", "FILTER ON NOISE", "KEY TRACK", "FILTER ENVELOPE", "AMP ENVELOPE", "LFO RATE",
                                     "TUNING", "HARMONICS", "VELOCITY", "DRIFT", "DRIVE", "DEEP SCAN",
                                     "DRUM VELOCITY", "DRUM PITCH", "DRUM DECAY", "DRUM TONE", "HIT TO HIT"};
    return w >= 0 && w < kCharts ? n[w] : "?";
}

int Session::chartFor(int test)
{
    switch (test) {
    case cc::T_WAVE: return C_HARMONICS;
    case cc::T_FREF:
    case cc::T_FILTER:
    case cc::T_SWEEP: return C_FILTER;
    case cc::T_FNOISE_REF:
    case cc::T_FNOISE: return C_NOISE_FILTER;
    case cc::T_KEYTRACK: return C_KEYTRACK;
    case cc::T_FENV_A:
    case cc::T_FENV_D: return C_FENV;
    case cc::T_AMP_A:
    case cc::T_AMP_D:
    case cc::T_AMP_R: return C_AMP;
    case cc::T_LFO: return C_LFO;
    case cc::T_VELO: return C_VELOCITY;
    case cc::T_DRIFT: return C_DRIFT;
    case cc::T_DRIVE: return C_DRIVE;
    case cc::T_DPAIR:
    case cc::T_DRAND:
    case cc::T_DPOLY:
    case cc::T_DMOVE:
    case cc::T_DANCHOR:
    case cc::T_MSELECT:
    case cc::T_MREF:
    case cc::T_MKNOB:
    case cc::T_MPAIR:
    case cc::T_MRAND: return C_DEEP;
    case cc::T_DHIT: return C_DHITS;
    case cc::T_DPITCH: return C_DPITCH;
    case cc::T_DDECAY: return C_DDECAY;
    case cc::T_DTONE: return C_DTONE;
    case cc::T_DREP: return C_DREPEAT;
    default: return C_FILTER;
    }
}

ChartData Session::chart(int which) const
{
    ChartData c;
    c.title = chartName(which);
    const juce::ScopedLock sl(lock);
    auto seriesFor = [&](const juce::String &name) -> Series & {
        for (auto &s : c.series)
            if (s.name == name)
                return s;
        c.series.push_back({name, {}});
        return c.series.back();
    };
    auto pct = [](float v) { return juce::String((int)std::lround(v * 100.0f)) + " %"; };
    int deepX = -1, deepY = -1, deepNote = 999;   /* (DEEP SCAN's chart: its first pair, at that pair's lowest note) */
    for (const auto &s : plan)
        if (s.test == cc::T_DPAIR) {
            if (deepX < 0)
                deepX = s.roleX, deepY = s.roleY;
            if (s.roleX == deepX && s.roleY == deepY)
                deepNote = juce::jmin(deepNote, s.note);
        }
    for (size_t i = 0; i < plan.size(); ++i) {
        const auto &s = plan[i];
        const auto &r = res[i];
        if (!r.done)
            continue;
        const auto &a = r.a;
        auto put = [&](const juce::String &name, float x, float y) {
            if (std::isfinite(y))
                seriesFor(name).pts.push_back({x, y});
        };
        auto voiceName = [&]() {
            return s.voice >= 0 && s.voice < (int)dev.drums.size() ? juce::String(dev.drums[(size_t)s.voice].name) : juce::String("DRUM");
        };
        auto knobName = [&]() {
            const int v = s.voice, p = (int)s.y;
            return v >= 0 && v < (int)dev.drums.size() && p >= 0 && p < (int)dev.drums[(size_t)v].params.size()
                       ? voiceName() + " " + dev.drums[(size_t)v].params[(size_t)p].name : voiceName();
        };
        switch (which) {
        case C_DHITS:
            if (s.test == cc::T_DHIT && !a.silent)
                put(voiceName(), s.x * 127.0f, a.peakDb);
            break;
        case C_DPITCH:
            if (s.test == cc::T_DPITCH && !a.silent && a.hitPitchHz > 0.0f)
                put(knobName(), s.x, a.hitPitchHz);
            break;
        case C_DDECAY:
            if (s.test == cc::T_DDECAY && !a.silent && cc::curveValue(a, s.test) > 0.0f)
                put(knobName(), s.x, cc::curveValue(a, s.test));
            break;
        case C_DTONE:
            if (s.test == cc::T_DTONE && !a.silent && a.centroidHz > 0.0f)
                put(knobName(), s.x, a.centroidHz);
            break;
        case C_DREPEAT:
            if (s.test == cc::T_DREP && !a.silent)
                put(voiceName(), s.x + 1.0f, a.peakDb);
            break;
        case C_FILTER:
            if (s.test == cc::T_FILTER && a.cutoffHz > 0.0f && !a.silent && !a.cutoffBeyond)
                put("RESO " + pct(s.y), s.x, a.cutoffHz);
            break;
        case C_NOISE_FILTER:
            if (s.test == cc::T_FNOISE && a.cutoffHz > 0.0f && !a.silent && !a.cutoffBeyond)
                put("RESO " + pct(s.y), s.x, a.cutoffHz);
            break;
        case C_KEYTRACK:
            if (s.test == cc::T_KEYTRACK && a.cutoffHz > 0.0f && !a.silent && !a.cutoffBeyond)
                put("KEY TRACK " + pct(s.x), s.y, a.cutoffHz);
            break;
        case C_FENV:
            if (s.test == cc::T_FENV_D && a.decayMs > 0.0f)
                put("DECAY", s.x, a.decayMs);
            if (s.test == cc::T_FENV_A && a.riseMs > 0.0f)
                put("ATTACK", s.x, a.riseMs);
            break;
        case C_AMP:
            if (s.test == cc::T_AMP_A && !a.silent)
                put("ATTACK", s.x, juce::jmax(0.5f, a.riseMs));
            if (s.test == cc::T_AMP_D && !a.silent && cc::curveValue(a, s.test) > 0.0f)
                put("DECAY (60 dB)", s.x, cc::curveValue(a, s.test));
            if (s.test == cc::T_AMP_R && !a.silent && cc::curveValue(a, s.test) > 0.0f)
                put("RELEASE (60 dB)", s.x, cc::curveValue(a, s.test));
            break;
        case C_LFO:
            if (s.test == cc::T_LFO && a.modHz > 0.0f)
                put("RATE", s.x, a.modHz);
            break;
        case C_TUNING:
            if (s.test == cc::T_WAVE && a.f0 > 0.0f) {
                const int w = (int)s.x;
                put(w >= 0 && w < (int)dev.waves.size() ? juce::String(dev.waves[(size_t)w].name) : juce::String("WAVE"), s.y, a.cents);
            }
            break;
        case C_HARMONICS:
            break;
        case C_VELOCITY:
            if (s.test == cc::T_VELO && !a.silent)
                put("PEAK", s.x * 127.0f, a.peakDb);
            break;
        case C_DRIFT:
            if (s.test == cc::T_DRIFT && a.f0 > 0.0f)
                put("PITCH", s.x + 1.0f, a.cents);
            break;
        case C_DEEP:
            /* the first pair on the grid at its lowest note: brightness over knob x, one line per position of knob y */
            if (s.test == cc::T_DPAIR && a.centroidHz > 0.0f && s.roleX == deepX && s.roleY == deepY && s.note == deepNote)
                put(juce::String(cc::roleName(s.roleY)) + " " + pct(s.y), s.x, a.centroidHz);
            break;
        case C_DRIVE:
            if (s.test == cc::T_DRIVE && a.centroidHz > 0.0f)
                put(s.y > 0.0f ? "BRIGHTNESS, RESO " + pct(s.y) : juce::String("BRIGHTNESS"), s.x, a.centroidHz);
            break;
        default: break;
        }
    }
    if (which == C_HARMONICS) {
        /* per wave: the first 16 harmonics against the fundamental, at the note nearest C3 (48) */
        std::map<int, int> best;
        for (size_t i = 0; i < plan.size(); ++i) {
            const auto &s = plan[i];
            if (s.test != cc::T_WAVE || !res[i].done || res[i].a.f0 <= 0.0f)
                continue;
            const int w = (int)s.x;
            auto it = best.find(w);
            if (it == best.end() || std::abs((int)s.y - 48) < std::abs((int)plan[(size_t)it->second].y - 48))
                best[w] = (int)i;
        }
        for (auto &[w, i] : best) {
            const auto &a = res[(size_t)i].a;
            Series sr2;
            sr2.name = w >= 0 && w < (int)dev.waves.size() ? juce::String(dev.waves[(size_t)w].name) : juce::String("WAVE");
            for (int h = 1; h <= 16; ++h)
                if (a.harm[(size_t)h - 1] > -119.0f)
                    sr2.pts.push_back({(float)h, juce::jmax(-80.0f, a.harm[(size_t)h - 1] - a.harm[0])});
            c.series.push_back(sr2);
        }
    }
    /* the axes */
    switch (which) {
    case C_FILTER:
    case C_NOISE_FILTER:
        c.xLabel = "CUTOFF KNOB", c.yLabel = "Hz", c.logY = true, c.yMin = 20.0f, c.yMax = 20000.0f;
        break;
    case C_KEYTRACK: c.xLabel = "NOTE", c.yLabel = "Hz", c.logY = true, c.yMin = 20.0f, c.yMax = 20000.0f, c.xPercent = false, c.xMin = 20.0f, c.xMax = 100.0f; break;
    case C_FENV:
    case C_AMP: c.xLabel = "KNOB", c.yLabel = "ms", c.logY = true, c.yMin = 1.0f, c.yMax = 30000.0f; break;
    case C_LFO: c.xLabel = "RATE KNOB", c.yLabel = "Hz", c.logY = true, c.yMin = 0.05f, c.yMax = 100.0f; break;
    case C_TUNING: c.xLabel = "NOTE", c.yLabel = "cents", c.xPercent = false, c.xMin = 20.0f, c.xMax = 100.0f, c.yMin = -25.0f, c.yMax = 25.0f; break;
    case C_HARMONICS: c.xLabel = "HARMONIC", c.yLabel = "dB", c.xPercent = false, c.xMin = 1.0f, c.xMax = 16.0f, c.yMin = -60.0f, c.yMax = 5.0f; break;
    case C_VELOCITY: c.xLabel = "VELOCITY", c.yLabel = "dB", c.xPercent = false, c.xMin = 0.0f, c.xMax = 127.0f, c.yMin = -60.0f, c.yMax = 0.0f; break;
    case C_DRIFT: c.xLabel = "NOTE PLAYED", c.yLabel = "cents", c.xPercent = false, c.xMin = 1.0f, c.xMax = 32.0f, c.yMin = -10.0f, c.yMax = 10.0f; break;
    case C_DEEP: c.xLabel = deepX >= 0 ? juce::String(cc::roleName(deepX)) + " KNOB" : juce::String("KNOB"), c.yLabel = "Hz", c.logY = true, c.yMin = 100.0f, c.yMax = 10000.0f; break;
    case C_DRIVE: c.xLabel = "DRIVE KNOB", c.yLabel = "Hz", c.logY = true, c.yMin = 100.0f, c.yMax = 10000.0f; break;
    case C_DHITS: c.xLabel = "VELOCITY", c.yLabel = "dB", c.xPercent = false, c.xMin = 0.0f, c.xMax = 127.0f, c.yMin = -60.0f, c.yMax = 0.0f; break;
    case C_DPITCH: c.xLabel = "KNOB", c.yLabel = "Hz", c.logY = true, c.yMin = 20.0f, c.yMax = 5000.0f; break;
    case C_DDECAY: c.xLabel = "KNOB", c.yLabel = "ms", c.logY = true, c.yMin = 5.0f, c.yMax = 30000.0f; break;
    case C_DTONE: c.xLabel = "KNOB", c.yLabel = "Hz", c.logY = true, c.yMin = 100.0f, c.yMax = 15000.0f; break;
    case C_DREPEAT: c.xLabel = "HIT", c.yLabel = "dB", c.xPercent = false, c.xMin = 1.0f, c.xMax = 16.0f, c.yMin = -60.0f, c.yMax = 0.0f; break;
    default: break;
    }
    /* linear axes grow to hold every point */
    if (!c.logY)
        for (auto &s : c.series)
            for (auto &p : s.pts) {
                c.yMin = juce::jmin(c.yMin, std::floor(p.second / 5.0f) * 5.0f);
                c.yMax = juce::jmax(c.yMax, std::ceil(p.second / 5.0f) * 5.0f);
                if (!c.xPercent)
                    c.xMax = juce::jmax(c.xMax, p.first);
            }
    else
        for (auto &s : c.series)
            for (auto &p : s.pts) {
                c.yMin = juce::jmin(c.yMin, juce::jmax(1.0e-3f, p.second));
                c.yMax = juce::jmax(c.yMax, p.second);
            }
    return c;
}

juce::var Session::toJson() const
{
    auto *o = new juce::DynamicObject();
    o->setProperty("format", "c0pyc4t-profile");
    o->setProperty("version", 1);
    o->setProperty("app", "C0PYC4T " + version);
    o->setProperty("label", label);
    o->setProperty("date", started.toISO8601(true));
    o->setProperty("sampleRate", sr);
    o->setProperty("midiChannel", channel);
    o->setProperty("route", route);
    o->setProperty("detail", detailName(detail));
    o->setProperty("stopped", stopped.load());
    o->setProperty("noiseFloorDb", (double)floorDb.load());
    o->setProperty("clipped", clipped.load());
    if (match)
        o->setProperty("mode", twin ? "twin_scan" : "sound_match");
    if (twin) {
        const auto r = results();
        const auto own = cc::ownSpread(r), one = cc::ownSpread(r, cc::T_PMONO);
        auto *tw = new juce::DynamicObject();
        tw->setProperty("ownSpreadDb", num(own.db, 2).getDoubleValue());
        tw->setProperty("ownSpreadFarDb", num(own.farDb, 2).getDoubleValue());
        tw->setProperty("voicesCents", num(own.cents, 1).getDoubleValue());
        tw->setProperty("voicesLevelDb", num(own.levelDb, 2).getDoubleValue());
        tw->setProperty("oneVoice", oneVoice);
        tw->setProperty("oneVoiceSpreadDb", num(one.db, 2).getDoubleValue());
        juce::Array<juce::var> st;
        for (auto &p : dev.panel.state) {
            auto *x = new juce::DynamicObject();
            x->setProperty("kind", juce::String(cc::kindName(p.kind)));
            x->setProperty("number", p.number);
            x->setProperty("rest", p.rest);
            if (!p.name.empty())
                x->setProperty("name", juce::String(p.name));
            st.add(juce::var(x));
        }
        tw->setProperty("rest", st);
        juce::Array<juce::var> ks;
        for (auto &k : cc::panelReport(dev, r)) {
            const auto &pk = dev.panel.knobs[(size_t)k.knob];
            auto *x = new juce::DynamicObject();
            x->setProperty("name", juce::String(pk.full()));
            x->setProperty("number", dev.panel.state[(size_t)pk.state].number);
            x->setProperty("recordings", k.points);
            x->setProperty("reachDb", num(k.reach, 1).getDoubleValue());
            x->setProperty("betweenDb", num(k.worst, 1).getDoubleValue());
            x->setProperty("noEffect", k.dead);
            ks.add(juce::var(x));
        }
        tw->setProperty("knobs", ks);
        juce::Array<juce::var> bs;
        for (auto &b : backs) {
            auto *x = new juce::DynamicObject();
            x->setProperty("number", dev.panel.state[(size_t)b.state].number);
            juce::Array<juce::var> cs;
            for (auto &c : b.changed)
                cs.add(juce::Array<juce::var>{c[0], c[1], c[2]});
            x->setProperty("bytes", cs);   /* (byte, at rest, changed) */
            x->setProperty("sent", b.sent);
            if (b.arrived >= 0)
                x->setProperty("arrived", b.arrived);
            if (b.soundsUpTo >= 0)
                x->setProperty("soundsUpTo", b.soundsUpTo);
            bs.add(juce::var(x));
        }
        tw->setProperty("readBack", bs);
        if (initSame >= 0)
            tw->setProperty("initSame", initSame == 1);
        o->setProperty("twin", juce::var(tw));
    }
    {
        juce::Array<juce::var> ch;
        for (auto &c : checks)
            ch.add(juce::String(c));
        o->setProperty("runCheck", ch);
    }
    auto *tm = new juce::DynamicObject();
    tm->setProperty("settleS", timing.settleS);
    tm->setProperty("preRollS", timing.preS);
    tm->setProperty("gapS", timing.gapS);
    tm->setProperty("holdScale", timing.holdScale);
    tm->setProperty("maxTailS", timing.maxTailS);
    o->setProperty("timing", juce::var(tm));
    o->setProperty("device", deviceToVar(dev));
    juce::Array<juce::var> steps;
    const juce::ScopedLock sl(lock);
    for (size_t i = 0; i < plan.size(); ++i) {
        const auto &s = plan[i];
        const auto &r = res[i];
        auto *x = new juce::DynamicObject();
        x->setProperty("index", (int)i);
        x->setProperty("group", s.test >= cc::T_PVOICE && s.test <= cc::T_PCHECK ? juce::String("twin") : s.test == cc::T_PRESET ? juce::String("presets") : s.group < 0 ? juce::String("noise_floor") : juce::String(dev.isDrum() ? juce::String(cc::groupName(s.group, true)).toLowerCase() : juce::String(cc::groupKey(s.group))));
        x->setProperty("test", testKey(s.test));
        x->setProperty("name", juce::String(s.name));
        x->setProperty("recorded", r.done);
        if (!r.done) {
            steps.add(juce::var(x));
            continue;
        }
        x->setProperty("file", r.file);
        x->setProperty("note", s.note);
        x->setProperty("velocity", s.velocity);
        if (s.volume >= 0)
            x->setProperty("volumeCC", s.volume);
        if (s.test == cc::T_PRESET) {
            x->setProperty("program", s.program);
            if (s.bank >= 0)
                x->setProperty("bank", s.bank);
            juce::Array<juce::var> ns;
            ns.add(s.note);
            for (int c : s.chord)
                ns.add(c);
            x->setProperty("notes", ns);
        }
        if (s.panel) {   /* (everything at rest but these: number, raw) */
            if (s.knob >= 0)
                x->setProperty("knob", juce::String(dev.panel.knobs[(size_t)s.knob].full())), x->setProperty("position", num(s.x, 4).getDoubleValue());
            auto *ps = new juce::DynamicObject();
            for (auto &p : s.pset)
                ps->setProperty(juce::String(dev.panel.state[(size_t)p.first].number), p.second);
            x->setProperty("panel", juce::var(ps));
            if (s.test == cc::T_PCHECK)
                x->setProperty("holdout", true);
        }
        if (s.voice >= 0 && s.voice < (int)dev.drums.size()) {
            const auto &dv = dev.drums[(size_t)s.voice];
            x->setProperty("voice", juce::String(dv.name));
            auto *ks = new juce::DynamicObject();
            for (auto &st : s.dsets)
                if (st.role >= 0 && st.role < (int)dv.params.size())
                    ks->setProperty(juce::String(dv.params[(size_t)st.role].name).toLowerCase().replaceCharacter(' ', '_'), num(st.v, 3).getDoubleValue());
            x->setProperty("knobs", juce::var(ks));
        }
        if (s.machine >= 0 && s.machine < (int)dev.machines.size()) {
            /* (every knob of the machine as it was sent: the raw value the synth got) */
            const auto &m = dev.machines[(size_t)s.machine];
            x->setProperty("machine", juce::String(m.name));
            auto *ks = new juce::DynamicObject();
            for (int pi = 0; pi < (int)m.params.size(); ++pi) {
                const auto &c = m.params[(size_t)pi].ctl;
                float v = c.base;
                for (auto &st : s.dsets)
                    if (st.role == pi)
                        v = st.v;
                ks->setProperty(juce::String(m.params[(size_t)pi].name).toLowerCase().replaceCharacter(' ', '_'), c.raw(v));
            }
            x->setProperty("knobs_raw", juce::var(ks));
            if (s.test == cc::T_MRAND)
                x->setProperty("holdout", s.holdout);
        }
        auto *sets = new juce::DynamicObject();
        for (auto &st : s.sets) {
            if (st.role == cc::R_WAVE && !dev.waves.empty())
                sets->setProperty("wave", juce::String(dev.waves[(size_t)juce::jlimit(0, (int)dev.waves.size() - 1, (int)st.v)].name));
            else
                sets->setProperty(cc::roleKey(st.role), (double)st.v);
        }
        auto sweepText = [](float from, float to, float cycles) {
            return cycles > 0.0f ? juce::String(from) + " .. " + juce::String(to) + " and back, " + juce::String(cycles) + " times"
                                 : juce::String(from) + " .. " + juce::String(to);
        };
        if (s.sweepRole >= 0)
            sets->setProperty(juce::String(cc::roleKey(s.sweepRole)) + "_sweep", sweepText(s.sweepFrom, s.sweepTo, s.sweepCycles));
        if (s.sweepRole2 >= 0)
            sets->setProperty(juce::String(cc::roleKey(s.sweepRole2)) + "_sweep", sweepText(s.sweepFrom2, s.sweepTo2, s.sweepCycles2));
        x->setProperty("set", juce::var(sets));
        if (s.group == cc::G_DEEP) {
            if (s.roleX >= 0)
                x->setProperty("pair", juce::String(cc::roleKey(s.roleX)) + " x " + juce::String(cc::roleKey(s.roleY)));
            if (s.test == cc::T_DRAND || s.test == cc::T_DPOLY)
                x->setProperty("holdout", s.holdout);
            if (!s.chord.empty()) {
                juce::Array<juce::var> ns;
                ns.add(s.note);
                for (int c : s.chord)
                    ns.add(c);
                x->setProperty("notes", ns);
            }
        }
        x->setProperty("holdS", s.holdS);
        x->setProperty("manual", s.manual);
        const auto &a = r.a;
        auto *an = new juce::DynamicObject();
        an->setProperty("silent", a.silent);
        an->setProperty("clipped", a.clipped);
        an->setProperty("truncated", a.truncated);
        an->setProperty("peakDb", num(a.peakDb, 2).getDoubleValue());
        an->setProperty("rmsDb", num(a.rmsDb, 2).getDoubleValue());
        if (!a.silent) {
            an->setProperty("latencyMs", (double)a.latencyMs);
            if (a.f0 > 0.0f) {
                an->setProperty("f0Hz", num(a.f0, 3).getDoubleValue());
                an->setProperty("cents", num(a.cents, 2).getDoubleValue());
                juce::Array<juce::var> h;
                for (auto v : a.harm)
                    h.add(num(v, 2).getDoubleValue());
                an->setProperty("harmonicsDb", h);
            }
            an->setProperty("centroidHz", num(a.centroidHz, 1).getDoubleValue());
            juce::Array<juce::var> b;
            for (auto v : a.bands)
                b.add(num(v, 2).getDoubleValue());
            an->setProperty("thirdOctaveDb", b);
            an->setProperty("attackMs", (double)a.attackMs);
            an->setProperty("riseMs", (double)a.riseMs);
            an->setProperty("decayMs", (double)a.decayMs);
            an->setProperty("decay60Ms", num(a.decay60Ms, 1).getDoubleValue());
            an->setProperty("releaseMs", (double)a.releaseMs);
            an->setProperty("release60Ms", num(a.release60Ms, 1).getDoubleValue());
            an->setProperty("sustainDb", num(a.sustainDb, 2).getDoubleValue());
            if (s.test >= cc::T_DHIT) {
                an->setProperty("hitPitchHz", num(a.hitPitchHz, 2).getDoubleValue());
                an->setProperty("hitEndPitchHz", num(a.hitEndPitchHz, 2).getDoubleValue());
                an->setProperty("hitDecayMs", num(a.hitDecayMs, 1).getDoubleValue());
                an->setProperty("hitDecay60Ms", num(a.hitDecay60Ms, 1).getDoubleValue());
                an->setProperty("flatness", num(a.flatness, 4).getDoubleValue());
            }
            if (s.test == cc::T_LFO) {
                an->setProperty("modHz", num(a.modHz, 3).getDoubleValue());
                an->setProperty("modCents", num(a.modCents, 1).getDoubleValue());
                an->setProperty("modDb", num(a.modDb, 2).getDoubleValue());
            }
            if (a.cutoffHz > 0.0f) {
                an->setProperty("cutoffHz", num(a.cutoffHz, 1).getDoubleValue());
                an->setProperty("cutoffOutOfRange", a.cutoffBeyond);
                an->setProperty("resonancePeakDb", num(a.peakGainDb, 2).getDoubleValue());
                an->setProperty("resonancePeakHz", num(a.peakHz, 1).getDoubleValue());
            }
        }
        x->setProperty("analysis", juce::var(an));
        steps.add(juce::var(x));
    }
    o->setProperty("steps", steps);
    /* (DEEP SCAN) how much quieter the chords were played (MIDI volume): one note at full and at the chords' volume.
       Add it to a chord's levels for the real ones; 0 when the synth ignores the MIDI volume */
    {
        float full = 0.0f, low = 0.0f;
        bool a = false, b = false;
        for (size_t i = 0; i < plan.size(); ++i) {
            if (!res[i].done || res[i].a.silent)
                continue;
            if (plan[i].name == "CHORD GAIN A (FULL)") full = res[i].a.rmsDb, a = true;
            if (plan[i].name == "CHORD GAIN B (CHORD VOLUME)") low = res[i].a.rmsDb, b = true;
        }
        if (a && b)
            o->setProperty("chordGainDb", num(full - low, 2).getDoubleValue());
    }
    return juce::var(o);
}

juce::String Session::reportHtml() const
{
    static const char *pal[] = {"#ffb24a", "#57d0c7", "#ef7f6c", "#c6b3ff", "#9fd36b", "#f0d36b", "#6fb2ff", "#ff8fcf"};
    juce::String h;
    h << "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>C0PYC4T - " << label.replace("<", "&lt;") << "</title>"
      << "<style>body{background:#141010;color:#eadfca;font:15px/1.45 -apple-system,Segoe UI,Helvetica,sans-serif;margin:0;padding:28px 34px}"
         "h1{font-size:30px;margin:0 0 4px;letter-spacing:.04em}h2{font-size:17px;letter-spacing:.06em;margin:26px 0 8px;color:#ffb24a}"
         ".sub{color:#a99f8c}.grid{display:flex;flex-wrap:wrap;gap:18px}.card{background:#1d1716;border:1px solid #3a2c28;border-radius:8px;padding:10px}"
         "table{border-collapse:collapse;font-size:13px}td,th{padding:3px 10px 3px 0;text-align:left;border-bottom:1px solid #2a211f}a{color:#57d0c7}"
         ".warn{color:#ff7a5c}</style></head><body>";
    h << "<h1>C0PYC4T &middot; " << juce::String(label).replace("<", "&lt;") << "</h1>";
    h << "<div class=sub>" << juce::String(dev.name) << " &middot; " << started.formatted("%Y-%m-%d %H:%M") << " &middot; " << juce::String((int)sr) << " Hz &middot; "
      << detailName(detail) << " &middot; noise floor " << num(floorDb.load(), 1) << " dB &middot; C0PYC4T " << version << "</div>";
    if (clipped.load())
        h << "<p class=warn>Some recordings clipped: the input was too loud for them.</p>";
    for (auto &c : checks)
        h << "<p class=warn>RUN CHECK - " << juce::String(c).replace("<", "&lt;") << "</p>";
    if (twin) {
        const auto r = results();
        const auto own = cc::ownSpread(r), one = cc::ownSpread(r, cc::T_PMONO);
        h << "<h2>TWIN SCAN</h2><p>The same key played again and again: this synth differs from itself by " << num(own.db, 1) << " dB (its voices are " << num(own.cents, 1)
          << " cents and " << num(own.levelDb, 1) << " dB apart). A plugin no further away than that can not be told from it: this is the finish line.</p>";
        if (oneVoice)
            h << "<p>Every knob was recorded on one and the same voice: there it repeats itself within " << num(one.db, 1) << " dB.</p>";
        h << "<table><tr><th>knob</th><th>recordings</th><th>how much it changes</th><th>least sure in between</th></tr>";
        for (auto &k : cc::panelReport(dev, r))
            h << "<tr><td>" << juce::String(dev.panel.knobs[(size_t)k.knob].full()).replace("<", "&lt;") << "</td><td>" << k.points << "</td><td>"
              << (k.dead ? juce::String("<span class=warn>no effect</span>") : num(k.reach, 1) + " dB") << "</td><td>"
              << (dev.panel.knobs[(size_t)k.knob].isSwitch() ? juce::String("-") : num(k.worst, 1) + " dB") << "</td></tr>";
        h << "</table><h2>CURVES</h2>";
    }
    if (stopped.load())
        h << "<p class=warn>Stopped before the end: only the finished steps are here.</p>";
    h << "<div class=grid>";
    for (int w = 0; w < kCharts; ++w) {
        auto c = chart(w);
        if (c.empty())
            continue;
        const float W = 620.0f, H = 330.0f, L = 64.0f, R = 18.0f, T = 34.0f, B = 46.0f;
        auto X = [&](float x) { return L + (W - L - R) * (x - (c.xPercent ? 0.0f : c.xMin)) / ((c.xPercent ? 1.0f : c.xMax) - (c.xPercent ? 0.0f : c.xMin)); };
        auto Y = [&](float y) {
            float t = c.logY ? (std::log10(juce::jmax(1e-4f, y)) - std::log10(c.yMin)) / (std::log10(c.yMax) - std::log10(c.yMin)) : (y - c.yMin) / (c.yMax - c.yMin);
            return T + (H - T - B) * (1.0f - juce::jlimit(-0.05f, 1.05f, t));
        };
        h << "<div class=card><svg width=\"" << (int)W << "\" height=\"" << (int)H << "\" viewBox=\"0 0 " << (int)W << " " << (int)H << "\" font-family=\"Helvetica\">";
        h << "<text x=\"" << L << "\" y=\"20\" fill=\"#eadfca\" font-size=\"15\" font-weight=\"bold\">" << c.title << "</text>";
        /* grid */
        juce::Array<float> ys;
        if (c.logY) {
            for (float d = std::pow(10.0f, std::floor(std::log10(c.yMin))); d <= c.yMax * 1.001f; d *= 10.0f)
                for (float m : {1.0f, 2.0f, 5.0f})
                    if (d * m >= c.yMin * 0.999f && d * m <= c.yMax * 1.001f)
                        ys.add(d * m);
        } else
            for (int i = 0; i <= 5; ++i)
                ys.add(c.yMin + (c.yMax - c.yMin) * (float)i / 5.0f);
        for (auto y : ys) {
            h << "<line x1=\"" << L << "\" x2=\"" << (W - R) << "\" y1=\"" << Y(y) << "\" y2=\"" << Y(y) << "\" stroke=\"#3a2c28\"/>";
            juce::String t = y >= 1000.0f ? juce::String(y / 1000.0f, y >= 10000.0f ? 0 : 1) + "k" : (std::fabs(y) < 1.0f && y != 0.0f ? juce::String(y, 2) : juce::String((int)std::lround(y)));
            h << "<text x=\"" << (L - 6) << "\" y=\"" << (Y(y) + 4) << "\" fill=\"#a99f8c\" font-size=\"11\" text-anchor=\"end\">" << t << "</text>";
        }
        for (int i = 0; i <= 4; ++i) {
            const float xv = c.xPercent ? (float)i / 4.0f : c.xMin + (c.xMax - c.xMin) * (float)i / 4.0f;
            h << "<text x=\"" << X(xv) << "\" y=\"" << (H - B + 16) << "\" fill=\"#a99f8c\" font-size=\"11\" text-anchor=\"middle\">"
              << (c.xPercent ? juce::String(i * 25) + "%" : juce::String((int)std::lround(xv))) << "</text>";
        }
        h << "<text x=\"" << ((L + W - R) / 2) << "\" y=\"" << (H - 8) << "\" fill=\"#a99f8c\" font-size=\"11\" text-anchor=\"middle\">" << c.xLabel << "</text>";
        h << "<text x=\"14\" y=\"" << (T + (H - T - B) / 2) << "\" fill=\"#a99f8c\" font-size=\"11\" transform=\"rotate(-90 14 " << (T + (H - T - B) / 2) << ")\" text-anchor=\"middle\">"
          << c.yLabel << "</text>";
        int k = 0;
        float lx = W - R;
        for (auto &s : c.series) {
            if (s.pts.empty())
                continue;
            juce::String col = pal[k % 8];
            juce::String pts;
            auto sorted = s.pts;
            std::sort(sorted.begin(), sorted.end());
            for (auto &p : sorted)
                pts << num(X(p.first), 1) << "," << num(Y(p.second), 1) << " ";
            h << "<polyline fill=\"none\" stroke=\"" << col << "\" stroke-width=\"2\" points=\"" << pts << "\"/>";
            for (auto &p : sorted)
                h << "<circle cx=\"" << num(X(p.first), 1) << "\" cy=\"" << num(Y(p.second), 1) << "\" r=\"2.6\" fill=\"" << col << "\"/>";
            const float tw = 7.0f * (float)s.name.length() + 22.0f;
            lx -= tw;
            h << "<rect x=\"" << lx << "\" y=\"10\" width=\"10\" height=\"6\" fill=\"" << col << "\"/><text x=\"" << (lx + 14) << "\" y=\"17\" fill=\"#eadfca\" font-size=\"11\">" << s.name << "</text>";
            ++k;
        }
        h << "</svg></div>";
    }
    h << "</div><h2>EVERY STEP</h2><table><tr><th>#</th><th>step</th><th>peak</th><th>pitch</th><th>result</th><th>recording</th></tr>";
    const juce::ScopedLock sl(lock);
    for (size_t i = 0; i < plan.size(); ++i) {
        const auto &s = plan[i];
        const auto &r = res[i];
        if (!r.done)
            continue;
        const auto &a = r.a;
        juce::String v = a.silent ? juce::String("silent") : num(cc::curveValue(a, s.test), 1) + " " + cc::curveUnit(s.test);
        if (s.test == cc::T_VELO && !a.silent)
            v << "  brightness " << num(a.centroidHz, 0) << " Hz";
        if (a.cutoffBeyond)
            v = (a.cutoffHz > 1000.0f ? "over " : "under ") + num(a.cutoffHz, 0) + " Hz (out of range)";
        if (a.truncated)
            v << " (not settled)";
        h << "<tr><td>" << (int)i << "</td><td>" << juce::String(s.name).replace("<", "&lt;") << "</td><td>" << num(a.peakDb, 1) << " dB</td><td>"
          << (a.f0 > 0.0f ? num(a.f0, 2) + " Hz (" + num(a.cents, 1) + ")" : juce::String("-")) << "</td><td>" << v << "</td><td><a href=\"" << r.file << "\">"
          << r.file.fromFirstOccurrenceOf("/", false, false) << "</a></td></tr>";
    }
    h << "</table><p class=sub>Made with C0PYC4T (SWTD AUDIO) &middot; swtdr34mz-afk.github.io</p></body></html>";
    return h;
}

void Session::addDump(int program, std::vector<juce::uint8> data)
{
    const juce::ScopedLock sl(lock);
    dumps.push_back({program, std::move(data)});
}

int Session::dumpCount() const
{
    const juce::ScopedLock sl(lock);
    return (int)dumps.size();
}

juce::File Session::pack()
{
    packing = true;
    folder.createDirectory();
    {
        /* the patches' SysEx (one file per program, its messages one after the other: as a librarian loads them) */
        const juce::ScopedLock sl(lock);
        if (!dumps.empty()) {
            auto dir = folder.getChildFile("sysex");
            dir.createDirectory();
            std::map<int, juce::MemoryBlock> per;
            for (auto &d : dumps)
                per[d.first].append(d.second.data(), d.second.size());
            for (auto &p : per)
                dir.getChildFile((p.first == 1000 ? juce::String("panel at rest") : p.first > 1000 ? "panel " + juce::String(dev.panel.state[(size_t)(p.first - 1001)].number).paddedLeft('0', 4) : p.first == -2 ? juce::String("init after its notes") : p.first < 0 ? juce::String(match ? "init" : "unknown") : "program " + juce::String(p.first).paddedLeft('0', 3)) + ".syx").replaceWithData(p.second.getData(), p.second.getSize());
        }
    }
    if (!presets || match) {
        const juce::ScopedLock sl(lock);
        std::vector<std::pair<cc::Step, cc::Analysis>> got;
        for (size_t i = 0; i < plan.size(); ++i)
            if (res[i].done)
                got.push_back({plan[i], res[i].a});
        checks = cc::runCheck(dev, got);
        if (twin) {
            readBack();
            for (auto &f : cc::readBackFaults(dev.panel, backs))
                checks.push_back(f);
        }
        /* the INIT's data, asked for before its first note and after its last */
        std::vector<uint8_t> before, after;
        for (auto &d : dumps)
            if (d.first == -1 || d.first == -2)
                (d.first == -1 ? before : after) = cc::unpackDump(d.second);
        if (!before.empty() && before.size() == after.size()) {
            int n = 0;
            for (size_t i = 0; i < before.size(); ++i)
                n += before[i] != after[i] ? 1 : 0;
            initSame = n == 0 ? 1 : 0;
            if (n > 0)
                checks.push_back("INIT CHANGED: the synth's data is not the same before and after the INIT's notes (" + std::to_string(n) +
                                 (n == 1 ? " value" : " values") + "). Was a knob touched, or INIT loaded after GO?");
        }
    }
    if (jobText.isNotEmpty())
        folder.getChildFile("job.c0job").replaceWithText(jobText);
    folder.getChildFile("profile.json").replaceWithText(juce::JSON::toString(toJson(), false));
    folder.getChildFile("report.html").replaceWithText(reportHtml());
    juce::String readme;
    readme << "C0PYC4T - " << label << "\n"
           << "Device: " << juce::String(dev.name) << "   Measured: " << started.formatted("%Y-%m-%d %H:%M") << "   " << juce::String((int)sr) << " Hz\n\n"
           << "This folder is a measurement of a hardware synth, made with C0PYC4T (SWTD AUDIO):\n"
           << "  wav/          every recording, numbered as the test steps\n"
           << "  profile.json  the device, what every step set on the synth, and what was measured\n"
           << "  report.html   the curves - open it in a browser\n"
           << (jobName.isNotEmpty() ? "  job.c0job     the job (" + jobName + "): which sound each recording is\n" : juce::String())
           << (twin ? "  (TWIN SCAN: the INIT, every voice, every knob, check patches, real sounds; recordings as .flac, nothing lost)\n" : "")
           << (presets && !twin ? "  (PRESETS: the synth's own patches, each as single notes, two velocities and chords; sysex/ holds the patches' data, if the synth sent it)\n" : "")
           << "\n"
           << "Send the ZIP next to this folder to swtdr34mz on the Discord (https://discord.gg/QEp8KqBcdG):\n"
           << "with it the plugins of this synth can be made closer to the real thing. Thank you!\n";
    folder.getChildFile("README.txt").replaceWithText(readme);
    /* the ZIP: the folder's contents, under the folder's name */
    zipFile = folder.getSiblingFile(folder.getFileName() + ".zip");
    zipFile.deleteFile();
    juce::ZipFile::Builder zb;
    for (auto &f : folder.findChildFiles(juce::File::findFiles, true))
        zb.addFile(f, f.hasFileExtension("wav") ? 6 : 9, folder.getFileName() + "/" + f.getRelativePathFrom(folder).replaceCharacter('\\', '/'));
    {
        juce::FileOutputStream os(zipFile);
        if (os.openedOk())
            zb.writeToStream(os, nullptr);
    }
    packed = true;
    packing = false;
    return zipFile;
}
} // namespace ccp
