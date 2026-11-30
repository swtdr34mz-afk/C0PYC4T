/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* C0PYC4T's core tests, without JUCE: a simulated synth (a Rev2's NRPN, a known filter, known envelope times, a known
 * LFO) is measured by the Runner and the analysis, and what they find is checked against what the model does. */
#include "../core/Copycat.h"
#include "SynthModel.h"
#include <cmath>
#include <cstdio>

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

    std::printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
