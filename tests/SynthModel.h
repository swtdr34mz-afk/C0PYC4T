/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* A simulated synth for the tests and the pictures: it takes a Prophet Rev2's NRPNs (layer A), has a known filter
 * (four one-poles, its knob over ten octaves from 20 Hz), known envelope times and a known LFO. MIDI reaches it 3 ms
 * late, like a real one. */
#pragma once
#include "../core/Copycat.h"
#include <cmath>
#include <deque>
#include <map>
#include <random>

namespace cc
{
struct Model {
    double sr = 48000.0;
    std::map<int, int> nrpn;          /* NRPN -> value */
    int pn = 0, vmsb = 0;
    int note = -1, vel = 0;
    bool gate = false;
    double phase = 0.0, lfoPh = 0.0, env = 0.0, fenv = 0.0;
    int envStage = 0, fStage = 0;    /* 0 off, 1 attack, 2 decay/sustain, 3 release */
    double s1 = 0, s2 = 0, s3 = 0, s4 = 0;
    std::mt19937 rng{7};
    std::deque<std::pair<int64_t, Msg>> queue;   /* (the MIDI arrives 3 ms late) */
    int64_t t = 0;
    bool manualCutoff = false;
    float handCutoff = 1.0f;
    /* (voices that are not quite alike: each key takes the next one; empty: all the same) */
    std::vector<double> voiceCents, voiceCut;
    int voice = -1;

    int get(int n, int def) const
    {
        auto it = nrpn.find(n);
        return it == nrpn.end() ? def : it->second;
    }
    static double attackMs(double x) { return 2.0 + 3000.0 * x * x * x; }
    static double decayMs(double x) { return 5.0 + 4000.0 * x * x * x; }   /* (to -60 dB, exponential) */
    static double lfoHz(double x) { return 0.1 * std::pow(2.0, x * 9.5); }
    double cutoffHz(double knob) const { return 20.0 * std::pow(2.0, knob * 10.0); }

    void midi(const Msg &m)
    {
        const int st = m.d[0] & 0xF0;
        if (st == 0x90 && m.d[2] > 0) {
            note = m.d[1], vel = m.d[2], gate = true, envStage = 1, fStage = 1;
            fenv = 0.0;
            voice = get(168, 0) > 0 && get(169, 1) == 0 ? 0 : voice + 1;   /* (unison with one voice: always the first) */
        } else if (st == 0x80 || (st == 0x90 && m.d[2] == 0)) {
            if (m.d[1] == note)
                gate = false, envStage = 3, fStage = 3;
        } else if (st == 0xB0) {
            if (m.d[1] == 99)
                pn = (pn & 127) | (m.d[2] << 7);
            else if (m.d[1] == 98)
                pn = (pn & ~127) | m.d[2];
            else if (m.d[1] == 6)
                vmsb = m.d[2];
            else if (m.d[1] == 38)
                nrpn[pn] = (vmsb << 7) | m.d[2];
            else if (m.d[1] == 123)
                gate = false, envStage = 0;
        }
    }
    float tick()
    {
        while (!queue.empty() && queue.front().first <= t) {
            midi(queue.front().second);
            queue.pop_front();
        }
        ++t;
        std::normal_distribution<double> nd(0.0, 1.0);
        const double noiseFloor = 3.0e-5 * nd(rng);
        if (envStage == 0 || note < 0)
            return (float)noiseFloor;
        /* the amp envelope: linear attack, exponential decay to sustain, exponential release */
        const double a = attackMs(get(33, 0) / 127.0), d = decayMs(get(34, 40) / 127.0), r = decayMs(get(36, 10) / 127.0);
        const double sus = get(35, 127) / 127.0;
        if (envStage == 1) {
            env += 1000.0 / (a * sr);
            if (env >= 1.0)
                env = 1.0, envStage = 2;
        } else if (envStage == 2) {
            env = sus + (env - sus) * std::exp(-6.9 / (d * sr / 1000.0));
        } else if (envStage == 3) {
            env *= std::exp(-6.9 / (r * sr / 1000.0));
            if (env < 1e-6)
                envStage = 0, env = 0.0;
        }
        /* the filter envelope: like the amp's, its amount (NRPN 20, 127 the middle) moves the cutoff's knob */
        {
            const double fa = attackMs(get(23, 0) / 127.0), fd = decayMs(get(24, 40) / 127.0), fr = decayMs(get(26, 10) / 127.0);
            const double fs = get(25, 0) / 127.0;
            if (fStage == 1) {
                fenv += 1000.0 / (fa * sr);
                if (fenv >= 1.0)
                    fenv = 1.0, fStage = 2;
            } else if (fStage == 2)
                fenv = fs + (fenv - fs) * std::exp(-6.9 / (fd * sr / 1000.0));
            else if (fStage == 3)
                fenv *= std::exp(-6.9 / (fr * sr / 1000.0));
        }
        /* the LFO: a triangle on the pitch, amount 127 = an octave */
        const double lr = lfoHz(get(37, 75) / 150.0), la = get(39, 0) / 127.0;
        lfoPh += lr / sr;
        lfoPh -= std::floor(lfoPh);
        const double tri = lfoPh < 0.5 ? 4.0 * lfoPh - 1.0 : 3.0 - 4.0 * lfoPh;
        const double f = 440.0 * std::pow(2.0, (note - 69) / 12.0 + tri * la + (voiceCents.empty() ? 0.0 : voiceCents[(size_t)voice % voiceCents.size()] / 1200.0));
        phase += f / sr;
        phase -= std::floor(phase);
        const int wave = get(2, 1);
        double osc = wave == 0 ? 0.0 : (wave == 3 ? (phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase) : (wave == 4 ? (phase < 0.5 ? 1.0 : -1.0) : 2.0 * phase - 1.0));
        osc += get(14, 0) / 127.0 * 0.5 * nd(rng);
        /* the filter: four one-poles, resonance by feedback; the cutoff's knob over 10 octaves from 20 Hz */
        double knob = (manualCutoff ? handCutoff : get(15, 164) / 164.0) + (get(20, 127) - 127) / 127.0 * 0.6 * fenv;
        if (!voiceCut.empty())
            knob += voiceCut[(size_t)voice % voiceCut.size()];
        const double fc = std::min(18000.0, cutoffHz(knob));
        const double g = 1.0 - std::exp(-2.0 * 3.14159265 * fc / sr);
        const double k = 3.6 * get(16, 0) / 127.0;
        const double in = std::tanh(osc - k * s4);
        s1 += g * (in - s1), s2 += g * (s1 - s2), s3 += g * (s2 - s3), s4 += g * (s3 - s4);
        return (float)(0.3 * s4 * env * (0.25 + 0.75 * vel / 127.0) + noiseFloor);
    }
};

} // namespace cc
