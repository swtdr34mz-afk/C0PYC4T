/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* C0PYC4T's core tests, without JUCE: a simulated synth (a Rev2's NRPN, a known filter, known envelope times, a known
 * LFO) is measured by the Runner and the analysis, and what they find is checked against what the model does. */
#include <algorithm>
#include "../core/Copycat.h"
#include "SynthModel.h"
#include <cmath>
#include <cstdio>
#include <map>

using namespace cc;

static int fails = 0;
static void check(bool ok, const char *what, double got = 0.0)
{
    std::printf("%s  %s", ok ? "ok  " : "FAIL", what);
    if (got != 0.0)
        std::printf("   (%.3f)", got);
    std::printf("\n");
    if (!ok)
        ++fails;
}

struct Sink : MidiSink {
    Model &m;
    int64_t base = 0;
    explicit Sink(Model &mm) : m(mm) {}
    void send(int offset, const Msg &msg) override { m.queue.push_back({base + offset + 144, msg}); }   /* 3 ms */
};


/* a simulated drum machine: KICK (note 36: a sine falling from 180 to 55 Hz, its decay on CC 20), SNARE (38: noise) */
struct DrumModel {
    std::vector<std::pair<int64_t, Msg>> queue;
    int64_t t = 0;
    double ph = 0.0, kAmp = 0.0, kF = 55.0, sAmp = 0.0;
    float decayKnob = 0.5f;
    uint32_t rnd = 12345;
    float tick()
    {
        for (size_t i = 0; i < queue.size();)
            if (queue[i].first <= t) {
                const Msg &m = queue[i].second;
                if ((m.d[0] & 0xF0) == 0x90 && m.d[2] > 0) {
                    if (m.d[1] == 36)
                        kAmp = m.d[2] / 127.0, kF = 180.0;
                    if (m.d[1] == 38)
                        sAmp = 0.7 * m.d[2] / 127.0;
                }
                if ((m.d[0] & 0xF0) == 0xB0 && m.d[1] == 20)
                    decayKnob = m.d[2] / 127.0f;
                queue.erase(queue.begin() + (long)i);
            } else
                ++i;
        ++t;
        const double sr = 48000.0;
        kF = 55.0 + (kF - 55.0) * std::exp(-1.0 / (0.03 * sr));
        ph += 2.0 * 3.14159265358979 * kF / sr;
        const double tau = 0.04 + 0.5 * decayKnob;
        kAmp *= std::exp(-1.0 / (tau * sr));
        sAmp *= std::exp(-1.0 / (0.12 * sr));
        rnd = rnd * 1664525u + 1013904223u;
        const double n = (double)(rnd >> 8) / 8388608.0 - 1.0;
        return (float)(0.8 * kAmp * std::sin(ph) + sAmp * n + 1e-5 * n);
    }
};
struct Result {
    Step step;
    Analysis a;
};

static std::vector<Result> run(Model &m, const Device &d, const std::vector<Step> &plan, const Timing &tm, bool pressGo = false, int *waited = nullptr)
{
    Runner r;
    r.prepare(48000.0, 20.0f);
    check(r.start(d, plan, 1, tm), "runner starts");
    Sink sink(m);
    std::vector<float> buf(256);
    std::vector<Result> out;
    Analysis ref, nref;
    int blocks = 0;
    while (r.state.load() != Runner::DONE && blocks < 48000 * 60 * 30 / 256) {
        for (auto &v : buf)
            v = m.tick();
        const float *ch[1] = {buf.data()};
        sink.base = (int64_t)blocks * 256;
        r.process(ch, 1, 256, sink);
        ++blocks;
        if (r.state.load() == Runner::WAIT_GO) {
            if (waited)
                ++*waited;
            if (pressGo) {
                const Step &s = r.plan()[(size_t)r.stepIndex.load()];
                for (auto &st : s.sets)
                    if (st.role == R_CUTOFF)
                        m.handCutoff = st.v;
                r.go();
            }
        }
        int k;
        while ((k = r.fetch()) >= 0) {
            auto &t = r.take(k);
            const Step &s = r.plan()[(size_t)t.step];
            auto mono = monoOf(t);
            Analysis a = analyse(mono, 48000.0, t, s, r.floorDb.load());
            if (s.panel || s.test == T_PVOICE)
                a.print = fingerprint(t, 48000.0, a);
            if (s.test == T_FREF)
                ref = a;
            if (s.test == T_FNOISE_REF)
                nref = a;
            if (s.test == T_FILTER || s.test == T_KEYTRACK)
                filterResponse(a, ref, false);
            if (s.test == T_FNOISE)
                filterResponse(a, nref, true);
            out.push_back({s, a});
            r.release(k);
        }
    }
    check(r.state.load() == Runner::DONE, "runner: the plan played to its end");
    return out;
}

int main()
{
    auto devs = builtInDevices();
    const Device &rev2 = devs[1];
    check(devs.size() >= 2 && rev2.name == "PROPHET REV2", "built-in devices");

    /* MIDI: a CC, and an NRPN in four (DSI: the value split in two seven-bit halves) */
    {
        std::vector<Msg> m;
        controlMessages(rev2.ctl[R_CUTOFF], 3, 164, m);
        check(m.size() == 4 && m[0].d[0] == 0xB2 && m[0].d[1] == 99 && m[1].d[2] == 15 && m[2].d[2] == 1 && m[3].d[2] == 36, "NRPN 15 = 164 on channel 3");
        m.clear();
        controlMessages(devs[0].ctl[R_CUTOFF], 1, devs[0].ctl[R_CUTOFF].raw(0.5f), m);
        check(m.size() == 1 && m[0].d[1] == 74 && m[0].d[2] == 64, "CC 74 at 50 %");
    }

    /* the plan: every group of the Rev2 can run; its length */
    Timing tm;
    std::array<bool, kGroups> all;
    all.fill(true);
    for (int g = 0; g < kGroups; ++g)
        if (g != G_DRIVE)
            check(groupNeeds(rev2, g).empty(), (std::string("Rev2 can run ") + groupName(g)).c_str());
    check(!groupNeeds(rev2, G_DRIVE).empty(), "Rev2 has no DRIVE: that group is left out");
    for (const char *nm : {"SEQUENTIAL PROPHET 6", "ALESIS ANDROMEDA A6", "MOOG MATRIARCH", "MOOG SUB 37", "WALDORF M", "DREADBOX ARTEMIS", "DSI POLY EVOLVER", "ARTURIA POLYBRUTE 12"}) {
        const Device *dv = nullptr;
        for (auto &x : devs)
            if (x.name == nm)
                dv = &x;
        bool ok = dv != nullptr;
        for (int g : {G_FILTER, G_FENV, G_AMP, G_LFO})
            ok = ok && groupNeeds(*dv, g).empty();
        for (auto &c : dv ? dv->ctl : rev2.ctl)
            ok = ok && (!c.sendable() || (c.number < 16384 && c.hi > 0));
        const auto p = dv ? makePlan(*dv, all, D_QUICK, tm) : std::vector<Step>{};
        if (dv)
            std::printf("      %s: %zu quick steps, about %.1f min\n", nm, p.size(), estimateSeconds(p, tm) / 60.0);
        check(ok && p.size() > 5, (std::string(nm) + ": filter, envelopes, LFO can run").c_str());
    }
    {
        /* the PERfourMER MKII: every knob by hand (no MIDI); filter, amp, LFO, waves run, and every knob step waits for GO */
        const Device *dv = nullptr;
        for (auto &x : devs)
            if (x.name == "VERMONA PERFOURMER MKII")
                dv = &x;
        bool ok = dv != nullptr;
        for (int g : {G_WAVES, G_FILTER, G_KEYTRACK, G_AMP, G_LFO, G_DRIFT})
            ok = ok && groupNeeds(*dv, g).empty();
        const auto p = dv ? makePlan(*dv, all, D_QUICK, tm) : std::vector<Step>{};
        int hand = 0;
        for (auto &s : p)
            hand += s.manual ? 1 : 0;
        if (dv)
            std::printf("      VERMONA PERFOURMER MKII: %zu quick steps, %d by hand, about %.1f min\n", p.size(), hand, estimateSeconds(p, tm) / 60.0);
        check(ok && p.size() > 5 && hand > 5 && hand < (int)p.size(), "VERMONA PERFOURMER MKII: by hand, filter, amp, LFO can run");
    }
    {
        /* the Steampipe: no filter envelope (a pipe), but the filter, the amp, the LFO and the drive run */
        const Device *dv = nullptr;
        for (auto &x : devs)
            if (x.name == "ERICA STEAMPIPE")
                dv = &x;
        bool ok = dv != nullptr;
        for (int g : {G_FILTER, G_SWEEP, G_AMP, G_LFO, G_DRIVE})
            ok = ok && groupNeeds(*dv, g).empty();
        const auto p = dv ? makePlan(*dv, all, D_QUICK, tm) : std::vector<Step>{};
        if (dv)
            std::printf("      ERICA STEAMPIPE: %zu quick steps, about %.1f min\n", p.size(), estimateSeconds(p, tm) / 60.0);
        check(ok && p.size() > 5, "ERICA STEAMPIPE: filter, amp, LFO, drive can run");
    }
    for (int dt = 0; dt < 3; ++dt) {
        auto p = makePlan(rev2, all, dt, tm);
        std::printf("      detail %d: %zu steps, about %.1f min\n", dt, p.size(), estimateSeconds(p, tm) / 60.0);
    }
    {
        auto pq = makePlan(rev2, all, D_QUICK, tm), pn = makePlan(rev2, all, D_NORMAL, tm), pf = makePlan(rev2, all, D_FINE, tm);
        check(pq.size() < pn.size() && pn.size() < pf.size(), "QUICK < NORMAL < FINE");
        check(estimateSeconds(pn, tm) < 20.0 * 60.0, "NORMAL takes less than 20 minutes", estimateSeconds(pn, tm) / 60.0);
        check(pn[0].test == T_NOISE && pn[0].note < 0, "the noise floor first, without a note");
    }

    /* ---- the measurements against the model */
    std::array<bool, kGroups> some{};
    some[G_WAVES] = some[G_FILTER] = some[G_AMP] = some[G_LFO] = some[G_DRIFT] = true;
    Model m;
    auto plan = makePlan(rev2, some, D_QUICK, tm);
    auto res = run(m, rev2, plan, tm);
    check(res.size() == plan.size(), "a recording for every step");
    int cents = 0, waves = 0;
    std::vector<std::pair<float, float>> cut, cutRes, att, rel, lfo;
    float floorDb = 0.0f;
    for (auto &r : res) {
        const auto &a = r.a;
        switch (r.step.test) {
        case T_NOISE: floorDb = a.rmsDb; break;
        case T_WAVE:
            ++waves;
            if (std::fabs(a.cents) < 3.0f)
                ++cents;
            else
                std::printf("      %s: %.1f cents\n", r.step.name.c_str(), a.cents);
            break;
        case T_FILTER:
            if (r.step.y < 0.01f)
                cut.push_back({r.step.x, a.cutoffHz});
            if (std::fabs(r.step.y - 0.5f) < 0.01f)
                cutRes.push_back({r.step.x, a.cutoffHz});
            break;
        case T_AMP_A: att.push_back({r.step.x, a.riseMs}); break;
        case T_AMP_R: rel.push_back({r.step.x, a.release60Ms}); break;
        case T_LFO: lfo.push_back({r.step.x, a.modHz}); break;
        default: break;
        }
    }
    check(floorDb < -80.0f && floorDb > -100.0f, "noise floor measured", floorDb);
    check(waves > 0 && cents == waves, "every wave and note in tune within 3 cents");
    bool up = cut.size() >= 5;
    for (size_t i = 1; i < cut.size(); ++i)
        if (cut[i].first > 0.15f && cut[i].second < cut[i - 1].second * 0.98f)
            up = false;
    check(up, "the cutoff rises with the knob");
    bool upRes = cutRes.size() >= 5;
    for (size_t i = 1; i < cutRes.size(); ++i)
        if (cutRes[i].first > 0.3f && cutRes[i].second < cutRes[i - 1].second * 0.98f)
            upRes = false;
    for (auto &c : cutRes)
        std::printf("      resonance 50 %%, cutoff %3.0f %%: %8.1f Hz   (model fc %8.1f Hz)\n", c.first * 100.0, c.second, m.cutoffHz(c.first));
    check(upRes, "with resonance too: the cutoff rises with the knob");
    for (auto &c : cut)
        std::printf("      cutoff %3.0f %%: %8.1f Hz   (model -3 dB %8.1f Hz)\n", c.first * 100.0, c.second, 0.435 * m.cutoffHz(c.first));
    for (auto &c : cut)
        if (c.first > 0.3f && c.first < 0.85f) {
            /* (four one-poles at fc: together -3 dB at fc * sqrt(2^(1/4) - 1) = 0.435 fc) */
            const double ratio = c.second / (0.435 * m.cutoffHz(c.first));
            check(ratio > 0.8 && ratio < 1.25, "cutoff: the model's -3 dB point", ratio);
        }
    for (auto &a : att)
        std::printf("      attack %3.0f %%: %8.1f ms   (model %8.1f ms)\n", a.first * 100.0, a.second, Model::attackMs(a.first));
    for (auto &a : att)
        if (a.first > 0.4f && a.first < 0.9f) {
            const double ratio = a.second / Model::attackMs(a.first);
            check(ratio > 0.8 && ratio < 1.2, "attack time", ratio);
        }
    for (auto &a : rel)
        std::printf("      release %3.0f %%: %8.1f ms   (model %8.1f ms to -60 dB)\n", a.first * 100.0, a.second, Model::decayMs(a.first));
    for (auto &a : rel)
        if (a.first > 0.4f) {
            const double ratio = a.second / Model::decayMs(a.first);
            check(ratio > 0.8 && ratio < 1.25, "release time (60 dB)", ratio);
        }
    for (auto &l : lfo)
        std::printf("      LFO %3.0f %%: %6.2f Hz   (model %6.2f Hz)\n", l.first * 100.0, l.second, Model::lfoHz(l.first));
    for (auto &l : lfo)
        if (l.first > 0.3f && l.first < 0.8f) {
            const double ratio = l.second / Model::lfoHz(l.first);
            check(ratio > 0.85 && ratio < 1.15, "LFO rate", ratio);
        }

    /* ---- a knob by hand: the plan waits for GO, and the cutoff is still measured */
    {
        Device d = rev2;
        d.ctl[R_CUTOFF].kind = K_MANUAL;
        std::array<bool, kGroups> f{};
        f[G_FILTER] = true;
        auto p = makePlan(d, f, D_NORMAL, tm);
        int manualSteps = 0;
        for (auto &s : p)
            manualSteps += s.manual ? 1 : 0;
        check(manualSteps > 0 && manualSteps <= 10, "by hand: few steps wait for GO (QUICK counts)", manualSteps);
        check(groupNeeds(d, G_SWEEP) == "CUTOFF BY MIDI", "by hand: no SWEEP");
        Model mm;
        mm.manualCutoff = true;
        int waited = 0;
        auto rr = run(mm, d, p, tm, true, &waited);
        check(waited > 0, "by hand: it waited for GO");
        Analysis lo, hi;
        for (auto &r : rr)
            if (r.step.test == T_FILTER && r.step.y < 0.01f) {
                if (r.step.x < 0.6f && r.step.x > 0.4f)
                    lo = r.a;
                if (r.step.x > 0.6f && r.step.x < 0.8f)
                    hi = r.a;
            }
        check(lo.cutoffHz > 0.0f && hi.cutoffHz > lo.cutoffHz, "by hand: the cutoff rises with the knob turned");
    }

    /* ---- STOP in the middle: quiet, idle, ready again */
    {
        Model mm;
        Runner r;
        r.prepare(48000.0, 20.0f);
        r.start(rev2, makePlan(rev2, some, D_QUICK, tm), 1, tm);
        Sink sink(mm);
        std::vector<float> buf(256, 0.0f);
        const float *ch[1] = {buf.data()};
        for (int b = 0; b < 400; ++b)
            r.process(ch, 1, 256, sink);
        r.stop();
        r.process(ch, 1, 256, sink);
        check(r.state.load() == Runner::IDLE, "STOP: idle");
        bool allOff = false;
        for (auto &q : mm.queue)
            if ((q.second.d[0] & 0xF0) == 0xB0 && q.second.d[1] == 123)
                allOff = true;
        check(allOff, "STOP: all notes off sent");
        check(r.start(rev2, makePlan(rev2, some, D_QUICK, tm), 1, tm), "STOP: starts again");
    }



    /* ---- MAP CHECK: the right map passes; a wrong cutoff number and a wobbling rest note are found */
    {
        Timing tm3;
        tm3.maxTailS = 3.0f;
        auto mc = [&](const Device &d) {
            Model mm;
            std::vector<std::pair<Step, Analysis>> rr;
            for (auto &x : run(mm, d, makeMapCheckPlan(d, tm3), tm3))
                rr.push_back({x.step, x.a});
            return evaluateMapCheck(d, rr);
        };
        int bad = 0;
        for (auto &l : mc(rev2))
            if (l.status != 0) {
                ++bad;
                std::printf("      map check (right map) flags %s: %s\n", l.what.c_str(), l.hint.c_str());
            }
        check(bad == 0, "map check: the right map passes", bad);
        Device wrong = rev2;
        wrong.ctl[R_CUTOFF].number = 99;   /* (nothing there) */
        bool cutoffFlagged = false;
        for (auto &l : mc(wrong)) {
            if (l.what == "CUTOFF" && l.status == 1)
                cutoffFlagged = true;
            if (l.status != 0)
                std::printf("      map check (wrong cutoff) flags %s\n", l.what.c_str());
        }
        check(cutoffFlagged, "map check: a wrong cutoff number is found");
        Device wob = rev2;
        wob.ctl[R_LFO_AMT].base = 0.6f;
        bool wobble = false;
        for (auto &l : mc(wob))
            if (l.what == "REST NOTE" && l.status == 1)
                wobble = true;
        check(wobble, "map check: an LFO left on at rest is found");
        Device deadRate = rev2;
        deadRate.ctl[R_LFO_RATE].number = 99;   /* (nothing there: the LFO's speed never changes) */
        bool rateFlagged = false;
        for (auto &l : mc(deadRate))
            if (l.what == "LFO RATE" && l.status == 1)
                rateFlagged = true;
        check(rateFlagged, "map check: a dead LFO RATE is found (its speed is compared, not only its depth)");
    }
    /* ---- a drum machine: hits, a knob, the repeat */
    {
        Device dm;
        dm.name = "TEST DRUMS";
        DrumVoice k;
        k.name = "KICK", k.note = 36;
        DrumParam p;
        p.name = "DECAY", p.ctl.kind = K_CC, p.ctl.number = 20, p.ctl.base = 0.5f;
        k.params.push_back(p);
        DrumVoice sn;
        sn.name = "SNARE", sn.note = 38;
        dm.drums = {k, sn};
        std::array<bool, kGroups> g{};
        g[G_WAVES] = g[G_FILTER] = g[G_SWEEP] = true;
        Timing tm2;
        tm2.maxTailS = 3.0f;
        auto plan = makePlan(dm, g, D_QUICK, tm2);
        check(groupNeeds(dm, G_FILTER).empty() && !groupNeeds(dm, G_LFO).empty(), "drums: KNOBS can run, LFO not");
        check(plan.size() == 1 + 2 + 3 + 4 + 2 + 4, "drums: the plan (floor, kick 2 hits + 3 knob + 4 repeats, snare 2 + 4)", (double)plan.size());
        DrumModel m;
        Runner r;
        r.prepare(48000.0, 20.0f);
        r.start(dm, plan, 1, tm2);
        struct DSink : MidiSink {
            DrumModel &m;
            int64_t base = 0;
            explicit DSink(DrumModel &mm) : m(mm) {}
            void send(int offset, const Msg &msg) override { m.queue.push_back({base + offset + 144, msg}); }
        } sink(m);
        std::vector<float> buf(256);
        std::vector<std::pair<Step, Analysis>> res;
        for (int b = 0; r.state.load() != Runner::DONE && b < 48000 * 120 / 256; ++b) {
            for (auto &v : buf)
                v = m.tick();
            const float *ch[1] = {buf.data()};
            sink.base = (int64_t)b * 256;
            r.process(ch, 1, 256, sink);
            int q;
            while ((q = r.fetch()) >= 0) {
                auto &t = r.take(q);
                const Step &s = r.plan()[(size_t)t.step];
                res.push_back({s, analyse(monoOf(t), 48000.0, t, s, r.floorDb.load())});
                r.release(q);
            }
        }
        check(r.state.load() == Runner::DONE, "drums: the run finishes");
        float loud = 0, soft = 0, d0 = 0, d1 = 0, kp = 0, kpEnd = 0, kFlat = 1, sFlat = 0;
        for (auto &x : res) {
            const auto &s = x.first;
            const auto &a = x.second;
            if (s.test == T_DHIT && s.voice == 0)
                (s.velocity == 127 ? loud : soft) = a.peakDb;
            if (s.test == T_DDECAY && s.x < 0.01f)
                d0 = curveValue(a, s.test);
            if (s.test == T_DDECAY && s.x > 0.99f)
                d1 = curveValue(a, s.test);
            if (s.test == T_DREP && s.voice == 0)
                kp = a.hitPitchHz, kpEnd = a.hitEndPitchHz, kFlat = a.flatness;
            if (s.test == T_DREP && s.voice == 1)
                sFlat = a.flatness;
        }
        check(loud > soft + 4.0f, "drums: velocity 127 louder than 64", loud - soft);
        check(d1 > 3.0f * d0 && d0 > 50.0f, "drums: DECAY 100 % rings far longer than 0 %", d1 / std::max(1.0f, d0));
        check(kp > 80.0f && kp < 200.0f, "drums: the kick's pitch at the hit", kp);
        check(kpEnd > 40.0f && kpEnd < kp * 0.8f, "drums: the kick's pitch drops", kpEnd);
        check(sFlat > kFlat * 5.0f, "drums: the snare is noisier than the kick", sFlat);
    }
    /* PRESETS: program changes (with the bank), no controls, chords as several notes, every note let go */
    {
        Timing pt;
        pt.holdScale = 0.2f, pt.maxTailS = 1.0f, pt.settleS = 0.05f;
        {   /* JOB: a sound by program change, one by hand (GO), drum hits, own notes */
            std::vector<JobItem> items(3);
            items[0].label = "PROG", items[0].program = 7, items[0].takes = jobTakesNamed("C2 LOW");
            items[1].label = "A031 TUBEN", items[1].takes = jobTakesNamed("DRUM");
            JobTake own;
            own.name = "LOW E", own.notes = {28, 40}, own.velocity = 90;
            items[2].label = "OWN", items[2].takes = {own};
            auto jp = makeJobPlan(items, pt);
            check(jp.size() == 1 + 1 + 3 + 1, "job: floor + 1 + 3 drum hits + 1", (double)jp.size());
            check(jp[1].program == 7 && !jp[1].manual && jp[1].firstOfPreset, "job: a program change, no GO");
            check(jp[2].manual && jp[2].program < 0 && jp[2].prompt == "Load A031 TUBEN", "job: by hand, waits for GO with its prompt");
            check(!jp[3].manual && jp[3].holdS < 0.2f && jp[3].velocity == 90 && jp[4].velocity == 127, "job: drum hits short, at their velocities");
            check(jp[5].name == "OWN LOW E" && jp[5].chord.size() == 1 && jp[5].manual, "job: own notes and its name");
            check(jobTakesNamed("NOPE").empty() && jobTakesNamed("ALL").size() == presetTakes().size(), "job: take names");
        }
        auto plan = makePresetPlan(4, 3, 5, pt);
        check(plan.size() == 1 + 3 * presetTakes().size(), "presets: the plan (floor, 3 programs x takes)", (double)plan.size());
        int firsts = 0;
        for (auto &st : plan)
            firsts += st.firstOfPreset ? 1 : 0;
        check(firsts == 3, "presets: one first step per program");
        struct Count : MidiSink {
            int pc = 0, bank32 = 0, other = 0, on = 0, off = 0, lastProg = -1;
            void send(int, const Msg &m) override
            {
                const int st = m.d[0] & 0xF0;
                if (st == 0xC0)
                    ++pc, lastProg = m.d[1];
                else if (st == 0xB0 && m.d[1] == 32 && m.d[2] == 5)
                    ++bank32;
                else if (st == 0xB0 && (m.d[1] == 0 || m.d[1] == 123))
                    ;
                else if (st == 0x90)
                    ++on;
                else if (st == 0x80)
                    ++off;
                else
                    ++other;
            }
        } cnt;
        Runner r;
        r.prepare(48000.0, 20.0f);
        Device rev2p = builtInDevices()[1];
        check(r.start(rev2p, plan, 1, pt), "presets: runner starts");
        std::vector<float> z(256, 0.0f);
        int blocks = 0;
        while (r.state.load() != Runner::DONE && blocks < 48000 * 60 * 10 / 256) {
            const float *ch[1] = {z.data()};
            r.process(ch, 1, 256, cnt);
            int k;
            while ((k = r.fetch()) >= 0)
                r.release(k);
            ++blocks;
        }
        check(r.state.load() == Runner::DONE, "presets: the run finishes");
        check(cnt.pc == 3 * (int)presetTakes().size() && cnt.lastProg == 6, "presets: a program change each step, the last program 7", cnt.pc);
        check(cnt.bank32 == cnt.pc, "presets: the bank before every program change");
        check(cnt.other == 0, "presets: the patch is left alone (no controls sent)", cnt.other);
        check(cnt.on == cnt.off && cnt.on > (int)(3 * presetTakes().size()), "presets: chords: every note on has its note off", cnt.on);
    }
    {
        auto rq = dumpRequest(DUMP_PROPHET6, 5, 3);
        check(rq.size() == 5 && rq[2] == 0x2D && rq[3] == 0x06, "dump request: Prophet 6 (edit buffer)");
        auto c = dumpRequest(DUMP_CUSTOM, 2, 9, "f0 3e 13 bb pp f7");
        check(c.size() == 6 && c[1] == 0x3E && c[3] == 2 && c[4] == 9, "dump request: own hex with BB / PP");
        check(dumpRequest(DUMP_CUSTOM, 0, 0, "F0 zz F7").empty() && dumpRequest(DUMP_CUSTOM, 0, 0, "01 02").empty(), "dump request: bad hex refused");
    }
    /* PATCH CHECK: a plain patch passes at every octave; a slow, deep LFO on the pitch (a patch left over) is found */
    {
        auto play = [](int note, int lfoAmt, int lfoRate, double hold) {
            Model m;
            m.nrpn[39] = lfoAmt, m.nrpn[37] = lfoRate;
            Msg on{}, off{};
            on.d[0] = 0x90, on.d[1] = (uint8_t)note, on.d[2] = 100;
            off.d[0] = 0x80, off.d[1] = (uint8_t)note;
            Take t;
            const int n = (int)(48000 * (hold + 0.4));
            t.noteOn = 2400, t.noteOff = 2400 + (int)(48000 * hold), t.length = n;
            std::vector<float> mono((size_t)n);
            for (int i = 0; i < n; ++i) {
                if (i == t.noteOn)
                    m.midi(on);
                if (i == t.noteOff)
                    m.midi(off);
                mono[(size_t)i] = m.tick();
            }
            return patchCheck(mono, 48000.0, t, note);
        };
        bool allOk = true;
        for (int note : {24, 36, 48, 60, 72, 84})
            allOk = allOk && play(note, 0, 75, 1.2).status == 0;
        check(allOk, "patch check: a plain patch passes (C1 .. C6)");
        int found = 0;
        for (int k = 0; k < 6; ++k)
            found += play(36 + 6 * k, 127, 0, 1.2).status == 1;   /* (0.1 Hz, an octave: as a left-over patch) */
        check(found >= 4, "patch check: a slow octave LFO on the pitch is found", found);
        check(play(48, 0, 75, 1.2).spreadCents < 20.0f, "patch check: a plain note holds its pitch", play(48, 0, 75, 1.2).spreadCents);
    }
    /* MOOG SUB 37: its MOD amounts are bipolar (64 = none). Nothing may rest at 0 = full negative LFO */
    for (const auto &d : builtInDevices())
        if (d.name == "MOOG SUB 37") {
            bool ok = d.ctl[R_LFO_AMT].raw(d.ctl[R_LFO_AMT].base) == 64 && d.ctl[R_LFO_AMT].raw(1.0f) == 127;
            for (const auto &f : d.fixed)
                if (f.kind == K_CC && (f.number == 4 || f.number == 11 || f.number == 15 || f.number == 16 || f.number == 17 || f.number == 20))
                    ok = ok && f.value == 64;
            check(ok, "Sub 37: every MOD amount rests at noon (64), the LFO test runs 64..127");
        }
    /* DRIVE x RESONANCE x CUTOFF: a hot filter may swallow its resonance; the DRIVE group measures them together */
    for (const auto &d : builtInDevices())
        if (d.name == "MOOG SUB 37") {
            std::array<bool, kGroups> only{};
            only[G_DRIVE] = true;
            Timing tq;
            int grid = 0;
            bool full = false;
            for (const auto &s : makePlan(d, only, D_NORMAL, tq)) {
                bool c = false;
                for (auto &st : s.sets) c = c || st.role == R_CUTOFF;
                if (s.test == T_DRIVE && c && s.y > 0.0f) ++grid;
                if (s.test == T_DRIVE && s.x == 1.0f && s.y == 0.85f) full = true;
            }
            check(grid >= 27 && full, "Sub 37: DRIVE measures drive x resonance x cutoff together", grid);
            std::printf("      SUB 37 DRIVE only: %zu steps, about %.1f min\n", makePlan(d, only, D_NORMAL, tq).size(), estimateSeconds(makePlan(d, only, D_NORMAL, tq), tq) / 60.0);
        }
    /* DEEP SCAN: pairs, random patches (a Latin hypercube, the same each time), chords, moving knobs, references */
    {
        const Device *sub = nullptr;
        for (auto &x : devs)
            if (x.name == "MOOG SUB 37")
                sub = &x;
        check(sub != nullptr && groupNeeds(*sub, G_DEEP).empty(), "Sub 37 can run DEEP SCAN");
        if (sub != nullptr) {
            for (int dt = 0; dt < 3; ++dt) {
                auto p = makeDeepPlan(*sub, dt, tm);
                int pairs = 0, rnd = 0, poly = 0, mv = 0, ref = 0, hold = 0;
                for (auto &s : p) {
                    pairs += s.test == T_DPAIR, rnd += s.test == T_DRAND, poly += s.test == T_DPOLY, mv += s.test == T_DMOVE, ref += s.test == T_DANCHOR;
                    hold += s.holdout;
                }
                std::printf("      DEEP SCAN detail %d: %zu steps (%d pairs, %d random, %d chords, %d moving, %d references), about %.1f min\n", dt, p.size(), pairs, rnd, poly,
                            mv, ref, estimateSeconds(p, tm) / 60.0);
                check(pairs > 0 && rnd >= 50 && mv >= 1 && ref >= 2 && hold == rnd / 10, "DEEP SCAN has every part, every tenth patch kept back");
                check(estimateSeconds(p, tm) < 45.0 * 60.0, "DEEP SCAN stays under 45 minutes", estimateSeconds(p, tm) / 60.0);
            }
            auto a = makeDeepPlan(*sub, 1, tm), b = makeDeepPlan(*sub, 1, tm);
            bool same = a.size() == b.size();
            for (size_t i = 0; same && i < a.size(); ++i)
                for (size_t k = 0; k < a[i].sets.size() && same; ++k)
                    same = a[i].sets[k].v == b[i].sets[k].v && a[i].note == b[i].note;
            check(same, "DEEP SCAN's random patches are the same every run");
            /* each knob's range used evenly: every tenth of it holds a tenth of the patches (+- 1) */
            std::vector<const Step *> rs;
            for (auto &s : a)
                if (s.test == T_DRAND || s.test == T_DPOLY)
                    rs.push_back(&s);
            bool even = !rs.empty();
            for (int role : {(int)R_CUTOFF, (int)R_RESO}) {
                float lo, hi;
                lo = role == R_CUTOFF ? 0.15f : 0.0f, hi = 1.0f;
                std::array<int, 10> bins{};
                for (auto *s : rs)
                    for (auto &st : s->sets)
                        if (st.role == role)
                            ++bins[(size_t)std::clamp((int)((st.v - lo) / (hi - lo) * 10.0f), 0, 9)];
                for (int c : bins)
                    even = even && std::abs(c - (int)rs.size() / 10) <= 1;
            }
            check(even, "DEEP SCAN spreads every knob evenly (Latin hypercube)");
            bool both = false;
            for (auto &s : a)
                both = both || (s.test == T_DMOVE && s.sweepRole >= 0 && s.sweepRole2 >= 0 && s.sweepCycles2 > s.sweepCycles);
            check(both, "DEEP SCAN moves two knobs at different speeds");
        }
    }

    /* the Digitone II: MACHINE SCAN - each machine picked by hand, every switch value measured, the knobs on their CCs */
    {
        const Device *dn = nullptr;
        auto all = builtInDevices();
        for (auto &d : all)
            if (d.name == "ELEKTRON DIGITONE II")
                dn = &d;
        check(dn != nullptr && dn->machines.size() == 4, "DIGITONE II: four machines");
        if (dn) {
            check(groupNeeds(*dn, G_DEEP).empty(), "DIGITONE II: DEEP SCAN can run");
            bool ccOk = true;
            for (auto &m : dn->machines) {
                std::vector<int> seen;
                for (auto &p : m.params) {
                    const int n = p.ctl.number;
                    ccOk = ccOk && p.ctl.kind == K_CC && ((n >= 40 && n <= 63) || (n >= 70 && n <= 77)) &&
                           std::find(seen.begin(), seen.end(), n) == seen.end();
                    seen.push_back(n);
                }
            }
            check(ccOk, "DIGITONE II: every machine knob on its own SYN-page CC");
            for (int det : {D_QUICK, D_NORMAL, D_FINE}) {
                Timing t;
                auto plan = makeDeepPlan(*dn, det, t);
                int picks = 0, algo = 0, holdouts = 0, rnd = 0;
                bool bad = false;
                for (auto &s : plan) {
                    if (s.test == T_MSELECT)
                        picks += s.manual && !s.prompt.empty() ? 1 : 0;
                    if (s.test >= T_MSELECT && (s.machine < 0 || s.machine >= 4))
                        bad = true;
                    if (s.test == T_MKNOB && s.machine == 0 && dn->machines[0].params[(size_t)s.dsets[0].role].name == "ALGO")
                        ++algo;
                    if (s.test == T_MRAND)
                        ++rnd, holdouts += s.holdout ? 1 : 0;
                }
                check(picks == 4 && !bad, "DIGITONE II: each machine picked by hand once, every step on a machine");
                check(algo == 8, "DIGITONE II: all eight FM TONE algorithms measured", algo);
                check(rnd > 0 && holdouts == rnd / 4 / 10 * 4, "DIGITONE II: random patches, every tenth kept back");
                std::printf("      (detail %d: %d steps, about %.0f min)\n", det, (int)plan.size(), estimateSeconds(plan, t) / 60.0);
            }
            /* the ALGO switch: raw 0..7 */
            const auto &algoP = dn->machines[0].params[0];
            check(algoP.ctl.raw(0.0f) == 0 && algoP.ctl.raw(1.0f) == 7, "DIGITONE II: ALGO sends 0..7");
            /* the stepped knobs (a ratio): every CC value its own step, the rest a real ratio (CC 3 = 1), not CC 19
               (which the DN2 takes as its 16) */
            const auto &ratioC = dn->machines[0].params[1];
            int ratioSteps = 0;
            for (const auto &s : makeDeepPlan(*dn, D_NORMAL, Timing{}))
                ratioSteps += s.test == T_MKNOB && s.machine == 0 && !s.dsets.empty() && s.dsets[0].role == 1 ? 1 : 0;
            check(ratioC.steps == 128 && ratioC.ctl.raw(ratioC.ctl.base) == 3 && ratioSteps == 128,
                  "DIGITONE II: RATIO C at every CC value, its rest at CC 3", (float)ratioSteps);
        }
    }

    /* RUN CHECK: a clean run is clean; LFO AMOUNT learned on CUTOFF's number (it happened on a Take 5) is found, by the
       mapping and by the sound */
    {
        bool clean = true;
        for (auto &d : builtInDevices())
            if (auto c = mappingClash(d); !c.empty())
                std::printf("      %s: %s\n", d.name.c_str(), c.c_str()), clean = false;
        check(clean, "no built-in device has two knobs on one number");
        std::array<bool, kGroups> g{};
        g[G_WAVES] = g[G_AMP] = g[G_DRIFT] = g[G_FILTER] = true;
        auto once = [&](const Device &d) {
            Model mm;
            const auto pl = makePlan(d, g, D_NORMAL, tm);
            std::vector<std::pair<Step, Analysis>> rs;
            for (auto &r : run(mm, d, pl, tm))
                rs.push_back({r.step, r.a});
            return runCheck(d, rs);
        };
        const auto good = once(rev2);
        for (auto &l : good)
            std::printf("      %s\n", l.c_str());
        check(good.empty(), "RUN CHECK: a clean run has nothing to say", (double)good.size());
        auto wrong = rev2;
        wrong.ctl[R_LFO_AMT].number = wrong.ctl[R_CUTOFF].number;
        wrong.ctl[R_LFO_AMT].lo = 80, wrong.ctl[R_LFO_AMT].hi = 164;
        check(!mappingClash(wrong).empty(), "RUN CHECK: two knobs on one number found");
        const auto bad = once(wrong);
        for (auto &l : bad)
            std::printf("      %s\n", l.c_str());
        check(bad.size() >= 2 && bad[1].rfind("NOT THE SAME TWICE", 0) == 0, "RUN CHECK: the same settings, another sound: found");
    }
    /* the filter envelope's attack: held to its end, timed by the filter, not by the level */
    {
        std::array<bool, kGroups> g{};
        g[G_FENV] = true;
        Model mm;
        for (auto &r : run(mm, rev2, makePlan(rev2, g, D_NORMAL, tm), tm))
            if (r.step.test == T_FENV_A) {
                const double want = Model::attackMs(r.step.x);
                std::printf("      filter attack %3.0f %%: %7.0f ms   (model %7.0f ms)\n", r.step.x * 100.0, r.a.riseMs, want);
                if (r.step.x > 0.35f)
                    check(r.a.riseMs > 0.75 * want && r.a.riseMs < 1.15 * want, "filter attack: near the model's", r.a.riseMs / want);
            }
    }

    /* SOUND MATCH: the INIT untouched after a GO, the programs, one knob moving; no setting ever sent; the same program
       never twice in a row where it has to bring the sound back */
    {
        const auto pl = makeMatchPlan(rev2, true, 0, 10, -1, tm);
        bool untouched = true, reload = true;
        int movers = 0;
        for (size_t i = 0; i < pl.size(); ++i) {
            untouched = untouched && pl[i].keepPatch && pl[i].sets.empty();
            if (pl[i].sweepRole >= 0) {
                ++movers;
                int before = -2;
                for (size_t k = i; k-- > 0 && before == -2;)
                    if (pl[k].program >= 0)
                        before = pl[k].program;
                reload = reload && pl[i].program >= 0 && before != pl[i].program;
            }
        }
        check(pl.size() > 60 && pl[0].manual && pl[0].firstOfPreset, "SOUND MATCH: the INIT first, by hand", (double)pl.size());
        check(untouched, "SOUND MATCH: no setting sent to the synth");
        check(movers >= 20 && reload, "SOUND MATCH: every moving knob on a freshly loaded sound", movers);
        std::printf("      about %.1f min\n", estimateSeconds(pl, tm) / 60.0);
        for (auto &d : builtInDevices())
            check(d.isDrum() == makeMatchPlan(d, false, 0, 10, -1, tm).empty(), ("SOUND MATCH plan: " + d.name).c_str());
        check(dumpRequest(dumpForDevice("SEQUENTIAL TAKE 5"), 0, 0) == std::vector<uint8_t>{0xF0, 0x01, 0x35, 0x06, 0xF7}, "the Take 5's edit buffer request");
        Model mm;
        auto p2 = makeMatchPlan(rev2, true, 0, 2, -1, tm);
        for (auto &x : p2)
            x.manual = false;   /* (nobody here to press GO) */
        auto rs = run(mm, rev2, p2, tm);
        bool heard = true;
        for (auto &r : rs)
            heard = heard && (r.step.note < 0 || !r.a.silent);
        check(heard, "SOUND MATCH: every note heard");
    }

    /* TWIN SCAN: the tables read, every knob's numbers in range and at rest somewhere on its way */
    for (auto &d : devs) {
        Panel p;
        const auto err = parsePanel(d.panelText, p);
        if (!err.empty())
            std::printf("      %s\n", err.c_str());
        check(err.empty(), ("TWIN SCAN table: " + d.name).c_str(), (double)p.knobs.size());
        bool ok = true;
        for (auto &k : p.knobs) {
            for (auto &w : k.with)
                ok = ok && w.second <= (p.state[(size_t)w.first].kind == K_CC ? 127 : 16383);
            const int rest = p.state[(size_t)k.state].rest;
            if (rest < k.lo || rest > k.hi)
                std::printf("      rest outside: %s (%d)\n", k.full().c_str(), rest), ok = false;
        }
        check(ok, "      its values");
        const Panel q = panelFor(d);
        check(q.empty() == (d.isDrum() || !d.machines.empty() || d.name.find("PERFOURMER") != std::string::npos), "      a table for every synth", (double)q.knobs.size());
        for (int det : {D_QUICK, D_NORMAL, D_FINE}) {
            Device e = d;
            e.panel = q;
            const auto tp = makeTwinPlan(e, dumpForDevice(d.name) != DUMP_NONE, dumpForDevice(d.name) != DUMP_NONE, 0, 10, -1, det, tm);
            if (!tp.first.empty())
                std::printf("      %-34s detail %d: %4d steps, %5.1f min, refining up to %.0f min\n", d.name.c_str(), det, (int)(tp.first.size() + tp.knobs.size() + tp.last.size()),
                            (estimateSeconds(tp.first, tm) + estimateSeconds(tp.knobs, tm) + estimateSeconds(tp.last, tm)) / 60.0, tp.refineSeconds / 60.0);
        }
    }
    /* the Take 5's ranges, as its own data has them (its manual says 127 for these: half of every knob was recorded, 3.0) */
    {
        Device d;
        for (auto &x : devs)
            if (x.name == "SEQUENTIAL TAKE 5")
                d = x;
        std::map<int, int> top, rest;
        for (auto &t : panelTops(d.panel))
            top[d.panel.state[(size_t)t.first].number] = t.second;
        for (auto &s : d.panel.state)
            rest[s.number] = s.rest;
        const std::map<int, int> want{{10, 254}, {15, 254}, {31, 255}, {18, 255}, {19, 127}, {20, 255}, {25, 255}, {26, 255}, {27, 255}, {28, 254}, {61, 255}, {68, 255},
                                      {17, 12}, {24, 127}, {32, 127}, {33, 127}, {34, 127}, {35, 127}, {42, 127}, {44, 127}, {46, 254}, {29, 1023}};
        for (auto &w : want)
            check(top[w.first] == w.second, ("Take 5: NRPN " + std::to_string(w.first) + " goes up to").c_str(), top[w.first]);
        check(rest[10] == 84 && rest[15] == 84 && d.waves[(size_t)d.sawIndex()].value == 84, "Take 5: at rest a whole saw (84)", rest[10]);
        check(d.ctl[R_DRIVE].number == 32 && d.ctl[R_RESO].hi == 255 && d.ctl[R_LFO_RATE].hi == 255 && d.ctl[R_WAVE].hi == 254, "Take 5: the profile's controls");
        for (auto &k : d.panel.knobs)
            for (auto &w : k.with)
                if (d.panel.state[(size_t)w.first].number == 31)
                    check(w.second >= 128, ("      " + k.full() + ": its resonance").c_str(), w.second);
        for (auto &k : d.panel.knobs)
            if (k.full().rfind("FX TYPE", 0) == 0 && k.full().find("MIX") != std::string::npos)
                check(d.panel.state[(size_t)k.state].number == 19, ("      " + k.full() + " is 19").c_str());

        /* an old project's Take 5 is put right, and only that */
        Device old = d;
        old.ctl[R_WAVE].hi = 127, old.ctl[R_RESO].hi = 127, old.ctl[R_LFO_RATE].hi = 127, old.ctl[R_DRIVE].number = 35;
        old.waves = {{"SINE", 0}, {"SAW", 42}, {"SQUARE", 85}, {"PULSE", 110}};
        mendDevice(old);
        check(old.mended && old.ctl[R_WAVE].hi == 254 && old.waves[1].value == 84 && old.ctl[R_RESO].hi == 255 && old.ctl[R_DRIVE].number == 32, "an old project's Take 5 is put right");
        Device same = d, other = rev2;
        mendDevice(same), mendDevice(other);
        check(!same.mended && !other.mended, "      a right one and other synths are left alone");

        /* MAP CHECK's last step: all at the top; a synth that stops at 127 is caught, knob by knob */
        const auto plan = makeMapCheckPlan(d, tm, true);
        const auto &q = plan[plan.size() - 2];
        check(q.test == T_PREAD && q.note < 0 && q.firstOfPreset && q.pset.size() == panelTops(d.panel).size(), "MAP CHECK: every number at its highest", (double)q.pset.size());
        check(plan.back().pset.empty() && plan.back().panel, "      and back to rest");
        check(makeMapCheckPlan(d, tm).size() + 2 == plan.size() && makeMapCheckPlan(rev2, tm, true).size() == makeMapCheckPlan(rev2, tm).size(), "      only where the data is known");
        std::vector<uint8_t> data(4102, 0);
        for (auto &t : panelTops(d.panel)) {
            const auto &st = d.panel.state[(size_t)t.first];
            check(st.byteLo >= 0, ("      " + st.name + ": its place in the data").c_str(), st.byteLo);
            data[(size_t)st.byteLo] = (uint8_t)(t.second & 255);
            if (st.byteHi >= 0)
                data[(size_t)st.byteHi] = (uint8_t)(t.second >> 8);
        }
        int bad = 0;
        for (auto &l : evaluateTops(d.panel, data))
            bad += l.fine() ? 0 : 1;
        check(bad == 0, "MAP CHECK: all arrived");
        data[29] = 127;
        std::string who;
        for (auto &l : evaluateTops(d.panel, data))
            if (!l.fine())
                ++bad, who = d.panel.state[(size_t)l.state].name;
        check(bad == 1 && who.find("RESONANCE") != std::string::npos, ("MAP CHECK: stuck at 127 is named: " + who).c_str());
        check(evaluateTops(d.panel, {}).empty(), "      no data: nothing said");

        /* READ BACK, any synth: what does not get all the way, and a table that is too short */
        Panel p;
        const auto perr = parsePanel({"REST: 1@0 2@0 3@5", "A/ONE: 1 0-127", "A/TWO: 2 0-255", "A/THREE: 3 0-100"}, p);
        check(perr.empty(), "READ BACK: a small table");
        const std::vector<uint8_t> r0{0, 0, 5, 9};
        const auto lines = readBackLines(p, r0, {{0, {127, {127, 0, 5, 9}}}, {1, {255, {0, 127, 5, 9}}}, {2, {100, r0}}}, {{200, 3, 5, 9}});
        const auto faults = readBackFaults(p, lines);
        check(faults.size() == 3 && faults[0].rfind("ONLY A PART OF THE KNOB: A ONE", 0) == 0 && faults[1].rfind("NOT ALL THE WAY: A TWO", 0) == 0 && faults[2].rfind("NOT TAKEN: A THREE", 0) == 0,
              "READ BACK: too short a table, a knob cut short, a number not taken", (double)faults.size());

        /* VINTAGE: heard only between voices: five notes a position, never on one voice */
        auto tp = makeTwinPlan(d, true, true, 0, 10, -1, D_NORMAL, tm);
        std::map<int, int> per;
        putOnOneVoice(d.panel, tp.knobs);
        bool free = true;
        for (auto &s : tp.knobs)
            if (s.knob >= 0 && d.panel.knobs[(size_t)s.knob].full() == "OUT VINTAGE") {
                ++per[s.pset.back().second];
                for (auto &w : s.pset)
                    free = free && d.panel.state[(size_t)w.first].number != 56;
            }
        bool five = per.size() == 5;
        for (auto &x : per)
            five = five && x.second == 5;
        check(five && free, "Take 5: VINTAGE on every voice, five notes a position", (double)per.size());
        /* the INIT's data: before its first note (after GO) and after its last, before anything is set */
        int at = -1, after = -1, setAt = -1;
        for (int i = 0; i < (int)tp.first.size(); ++i) {
            const auto &s = tp.first[(size_t)i];
            if (at < 0 && s.firstOfPreset && s.program == -1) at = i;
            if (s.firstOfPreset && s.program == -2) after = i;
            if (setAt < 0 && !s.pset.empty()) setAt = i;
        }
        check(at >= 0 && tp.first[(size_t)at].manual && after > at && after < setAt, "INIT: its data before and after its notes", after);
        {
            /* (what C0PYC4T waits for before it asks: GO, not the step's start) */
            Runner r;
            r.prepare(48000.0, 20.0f);
            Model m;
            Sink sink(m);
            std::vector<float> buf(256, 0.0f);
            const float *ch[1] = {buf.data()};
            r.start(d, {tp.first[(size_t)at]}, 1, tm);
            bool early = false;
            for (int i = 0; i < 48000 * 3 / 256; ++i)
                r.process(ch, 1, 256, sink), early = early || r.goneStep() >= 0;
            const bool waits = r.state.load() == Runner::WAIT_GO;
            r.go();
            r.process(ch, 1, 256, sink);
            check(!early && waits && r.goneStep() == 0, "INIT: its data is asked for after GO, not before the sound is loaded");
        }
    }
    /* a plan that grows while it runs, on the simulated synth: does it look closer where the sound changes, stop where it
       is predictable, and is it closer in the end than evenly spread positions? */
    {
        Device d = rev2;
        const auto idx = [&](const char *name) {
            for (size_t i = 0; i < d.panel.knobs.size(); ++i)
                if (d.panel.knobs[i].full() == name)
                    return (int)i;
            return -1;
        };
        const int cut = idx("FILTER CUTOFF, RESONANCE 75 %"), slop = idx("OSC 1 SLOP"), dec = idx("AMP ENV DECAY"), sus = idx("AMP ENV SUSTAIN");
        check(cut >= 0 && slop >= 0 && dec >= 0 && sus >= 0, "TWIN SCAN: the knobs of the test");
        auto tp = makeTwinPlan(d, true, false, 0, 1, -1, D_NORMAL, tm);
        std::vector<Step> first;
        for (auto &s : tp.first)
            if (s.test == T_NOISE || s.test == T_PVOICE || s.test == T_PMONO)
                first.push_back(s), first.back().manual = false;
        std::vector<Step> knobs;
        for (auto &s : tp.knobs)
            if (s.test == T_PREF || s.knob == cut || s.knob == slop || s.knob == dec || s.knob == sus)
                knobs.push_back(s);
        Model m;
        m.voiceCents = {0.0, 3.0, -4.0, 6.0, -2.0, 1.0, 5.0, -5.0, 2.0, -3.0, 4.0, -1.0, 0.5, -6.0, 3.5, -2.5};
        m.voiceCut = {0.0, 0.01, -0.012, 0.006, -0.004, 0.009, -0.008, 0.003, 0.012, -0.01, 0.002, -0.006, 0.008, -0.002, 0.005, -0.009};
        Runner r;
        r.prepare(48000.0, 20.0f);
        check(r.start(d, first, 1, tm, true), "TWIN SCAN: runner starts");
        Sink sink(m);
        std::vector<float> buf(256);
        Results got;
        int blocks = 0, rounds = 0;
        while (r.state.load() != Runner::DONE && blocks < 48000 * 60 * 60 / 256) {
            for (auto &v : buf)
                v = m.tick();
            const float *ch[1] = {buf.data()};
            sink.base = (int64_t)blocks * 256;
            r.process(ch, 1, 256, sink);
            ++blocks;
            for (int k; (k = r.fetch()) >= 0; r.release(k)) {
                auto &t = r.take(k);
                const Step &s = r.plan()[(size_t)t.step];
                Analysis a = analyse(monoOf(t), 48000.0, t, s, r.floorDb.load());
                a.print = fingerprint(t, 48000.0, a);
                got.push_back({s, a});
            }
            if (r.hungry()) {
                auto more = knobs.empty() ? refinePanel(d, got, D_NORMAL, tm, 3600.0) : knobs;
                knobs.clear();
                if (oneVoiceHelps(got))
                    putOnOneVoice(d.panel, more);
                if (more.empty() || ++rounds > 12)
                    r.setOpen(false);
                else
                    r.append(more);
            }
        }
        check(r.state.load() == Runner::DONE && rounds >= 2, "TWIN SCAN: it grew and came to its end", rounds);
        const auto own = ownSpread(got);
        check(own.presses == 32 && own.db > 0.1f && own.db < 3.0f, "TWIN SCAN: own spread (dB)", own.db);
        check(std::fabs(own.cents - 12.0f) < 2.0f, "TWIN SCAN: the voices' tuning, 12 cents apart", own.cents);
        check(oneVoiceHelps(got), "TWIN SCAN: one voice repeats itself better, the knobs are recorded on it (dB)", ownSpread(got, T_PMONO).db);
        std::map<int, KnobReport> rep;
        for (auto &k : panelReport(d, got))
            rep[k.knob] = k;
        for (auto &k : rep)
            std::printf("      %-32s %3d recordings, reach %5.1f dB, worst in between %4.1f dB%s\n", d.panel.knobs[(size_t)k.first].full().c_str(), k.second.points, k.second.reach,
                        k.second.worst, k.second.dead ? "  NO EFFECT" : "");
        check(rep[slop].dead && rep[slop].points == 25, "TWIN SCAN: a knob that does nothing is named and left alone", rep[slop].points);
        check(!rep[cut].dead && !rep[dec].dead && rep[cut].points > 12, "TWIN SCAN: it looks closer at the resonant cutoff", rep[cut].points);
        check(rep[sus].points < rep[cut].points, "TWIN SCAN: and less at a plain one", rep[sus].points);
        const auto rc = runCheck(d, {got.begin(), got.end()});
        bool named = false;
        for (auto &l : rc)
            named = named || l.rfind("NO EFFECT", 0) == 0;
        check(named, "RUN CHECK names it");
        /* the proof: positions never recorded, against what the recordings predict */
        std::vector<Step> probe;
        const auto &k = d.panel.knobs[(size_t)cut];
        const int n = rep[cut].points;
        for (int i = 0; i < 24; ++i)
            for (auto &s : tp.knobs)
                if (s.knob == cut) {
                    Step q = s;
                    q.x = ((float)i + 0.37f) / 24.0f;
                    q.pset.back().second = k.raw(q.x);
                    probe.push_back(q);
                    break;
                }
        const size_t nProbe = probe.size();
        for (int i = 0; i < n; ++i) {
            Step q = probe[0];
            q.pset.back().second = k.raw((float)i / (float)(n - 1));
            probe.push_back(q);
        }
        putOnOneVoice(d.panel, probe);
        std::map<int, Print> even, found, real;
        size_t at = 0;
        for (auto &x : run(m, d, probe, tm))
            (at++ < nProbe ? real : even)[x.step.pset.back().second] = x.a.print;
        for (auto &x : got)
            if (x.first.knob == cut)
                found[x.first.pset.back().second] = x.second.print;
        const auto off = [&](const std::map<int, Print> &have) {
            std::vector<float> v;
            for (auto &q : real) {
                auto hi = have.lower_bound(q.first);
                if (hi == have.begin() || hi == have.end())
                    continue;
                auto lo = std::prev(hi);
                v.push_back(printDistance(q.second, printBetween(lo->second, hi->second, (float)(q.first - lo->first) / (float)(hi->first - lo->first))));
            }
            std::sort(v.begin(), v.end());
            std::printf("      %d positions between: median %.2f dB, worst %.2f dB\n", (int)v.size(), v[v.size() / 2], v.back());
            return v[v.size() / 2];
        };
        std::printf("      found by itself (%d recordings), then evenly spread (the same number):\n", n);
        const float a = off(found), b = off(even);
        check(a < 1.0f && b < 1.5f, "TWIN SCAN: what was never recorded is predicted within a dB (median)", a);
    }

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
