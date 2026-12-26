/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* TWIN SCAN: the plan, the fingerprint two recordings are compared by, and the part that makes it find by itself where to
 * look closer: it predicts the sound between two knob positions from the recordings around it, records it, and divides on
 * only where it was wrong. See Copycat.h. */
#include "Copycat.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <map>

namespace cc
{
int PanelKnob::raw(float x) const
{
    x = std::clamp(x, 0.0f, 1.0f);
    if (!values.empty())
        return values[(size_t)std::lround(x * (float)(values.size() - 1))];
    return lo + (int)std::lround(x * (float)(hi - lo));
}

/* ------------------------------------------------------------------------------------------- the panel --- */
std::vector<std::pair<int, int>> panelTops(const Panel &p)
{
    std::map<int, int> m;
    for (auto &k : p.knobs) {
        auto it = m.insert({k.state, k.hi}).first;
        it->second = std::max(it->second, k.raw(1.0f));
    }
    return {m.begin(), m.end()};
}

Panel panelFor(const Device &d)
{
    if (!d.panel.empty() || d.isDrum() || !d.machines.empty())
        return d.panel;
    /* no table: the knobs it has by MIDI, each where it can be heard; what the profile fixes stays fixed */
    Panel p;
    std::array<int, kRoles> st;
    st.fill(-1);
    for (int r = 0; r < kRoles; ++r) {
        const Control &c = d.ctl[(size_t)r];
        if (!c.sendable())
            continue;
        const int rest = r == R_WAVE && !d.waves.empty() ? d.waves[(size_t)d.sawIndex()].value : c.raw(c.base);
        st[(size_t)r] = (int)p.state.size();
        p.state.push_back({c.kind, c.number, rest, roleName(r), c.msbOnly});
    }
    for (auto &f : d.fixed)
        p.state.push_back({f.kind, f.number, f.value, {}});
    auto set = [&](int role, float v) {
        std::vector<std::pair<int, int>> w;
        if (st[(size_t)role] >= 0)
            w.push_back({st[(size_t)role], d.ctl[(size_t)role].raw(v)});
        return w;
    };
    auto join = [](std::vector<std::pair<int, int>> a, const std::vector<std::pair<int, int>> &b) {
        a.insert(a.end(), b.begin(), b.end());
        return a;
    };
    auto add = [&](int role, const char *name, std::vector<std::pair<int, int>> with, std::vector<int> notes, int play, bool keep = false) {
        if (st[(size_t)role] < 0)
            return;
        const Control &c = d.ctl[(size_t)role];
        PanelKnob k;
        k.name = name, k.state = st[(size_t)role], k.lo = c.lo, k.hi = c.hi, k.with = std::move(with), k.notes = std::move(notes), k.play = play, k.keep = keep;
        if (c.hi - c.lo < 6)
            k.steps = c.hi - c.lo + 1;
        if (role == R_WAVE && !d.waves.empty()) {
            for (auto &w : d.waves)
                k.values.push_back(w.value);
            k.steps = (int)k.values.size();
        }
        p.knobs.push_back(std::move(k));
    };
    const bool amt = st[R_FENV_AMT] >= 0;
    const auto shut = join(set(R_CUTOFF, 0.25f), set(R_FENV_AMT, 0.9f));
    add(R_WAVE, "WAVE", {}, {48}, PLAY_NOTE);
    add(R_NOISE, "NOISE", {}, {48}, PLAY_NOTE);
    add(R_CUTOFF, "CUTOFF", {}, {36, 60}, PLAY_NOTE, true);
    add(R_RESO, "RESONANCE, HALF OPEN", set(R_CUTOFF, 0.5f), {36}, PLAY_NOTE);
    add(R_RESO, "RESONANCE, NEARLY CLOSED", set(R_CUTOFF, 0.3f), {36}, PLAY_NOTE);
    if (st[R_RESO] >= 0)
        add(R_CUTOFF, "CUTOFF, RESONANCE 75 %", set(R_RESO, 0.75f), {36}, PLAY_NOTE);
    add(R_DRIVE, "DRIVE, OPEN", {}, {36}, PLAY_NOTE);
    add(R_DRIVE, "DRIVE, HALF OPEN, RESONANCE 50 %", join(set(R_CUTOFF, 0.5f), set(R_RESO, 0.5f)), {36}, PLAY_NOTE);
    add(R_KEYTRACK, "KEY TRACK", set(R_CUTOFF, 0.4f), {36, 72}, PLAY_NOTE);
    add(R_FENV_AMT, "FILTER ENV AMOUNT", set(R_CUTOFF, 0.4f), {36}, PLAY_NOTE);
    if (amt) {
        add(R_FENV_A, "FILTER ENV ATTACK", join(shut, set(R_FENV_S, 1.0f)), {48}, PLAY_LONG);
        add(R_FENV_D, "FILTER ENV DECAY", join(shut, set(R_FENV_S, 0.0f)), {48}, PLAY_LONG);
        add(R_FENV_S, "FILTER ENV SUSTAIN", join(shut, set(R_FENV_D, 0.3f)), {48}, PLAY_NOTE);
        add(R_FENV_R, "FILTER ENV RELEASE", join(join(shut, set(R_FENV_S, 1.0f)), set(R_AMP_R, 0.85f)), {48}, PLAY_TAIL);
    }
    add(R_AMP_A, "AMP ATTACK", {}, {48}, PLAY_LONG);
    add(R_AMP_D, "AMP DECAY", set(R_AMP_S, 0.0f), {48}, PLAY_LONG);
    add(R_AMP_S, "AMP SUSTAIN", set(R_AMP_D, 0.3f), {48}, PLAY_NOTE);
    add(R_AMP_R, "AMP RELEASE", {}, {48}, PLAY_TAIL);
    if (st[R_LFO_AMT] >= 0) {
        add(R_LFO_AMT, "LFO AMOUNT", {}, {48}, PLAY_LONG);
        add(R_LFO_RATE, "LFO RATE", set(R_LFO_AMT, 0.4f), {48}, PLAY_LONG);
    }
    return p;
}

/* ------------------------------------------------------------------------------------- the fingerprint --- */
namespace
{
void fftIn(std::vector<std::complex<float>> &a)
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
        const double ang = -2.0 * 3.14159265358979 / (double)len;
        const std::complex<float> wl((float)std::cos(ang), (float)std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v, a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}
/* (ms after the key goes down, and after it comes up; the windows are 40 ms long, centred there) */
constexpr float kOnMs[kPrintOn] = {12.0f, 35.0f, 80.0f, 200.0f, 450.0f, 850.0f, 1500.0f, 2250.0f};
constexpr float kOffMs[kPrintOff] = {40.0f, 120.0f, 350.0f, 900.0f, 2000.0f};
/* (how many windows are averaged around each moment, 20 ms apart: the later, the more. One window alone catches noise and
 * beating voices at a random instant - the same sound twice would look like two sounds) */
constexpr int kOnAvg[kPrintOn] = {1, 1, 3, 7, 13, 17, 25, 25};
constexpr int kOffAvg[kPrintOff] = {1, 3, 9, 17, 25};
constexpr float kNone = -200.0f;
constexpr float kRange = 45.0f, kAudible = -78.0f;   /* (compared down to 45 dB under the loudest, never below what can be heard at the level a run is recorded at) */
float db(double p) { return p > 1.0e-20 ? (float)(10.0 * std::log10(p)) : kNone; }
/* does the sound repeat itself at its pitch, a tenth of a second after it starts? */
bool periodic(const Take &t, double sr, const Analysis &a)
{
    const int from = t.noteOn + (int)((a.latencyMs + 100.0) * 0.001 * sr), n = (int)(0.06 * sr), lag = (int)std::lround(sr / std::max(1.0f, a.f0));
    if (lag < 2 || from + n + lag >= std::min(t.length, (int)t.l.size()))
        return false;
    double xy = 0.0, xx = 0.0, yy = 0.0;
    for (int i = from; i < from + n; ++i) {
        const double x = (double)t.l[(size_t)i] + t.r[(size_t)i], y = (double)t.l[(size_t)(i + lag)] + t.r[(size_t)(i + lag)];
        xy += x * y, xx += x * x, yy += y * y;
    }
    return xx > 1.0e-9 * n && yy > 1.0e-9 * n && xy > 0.75 * std::sqrt(xx * yy);
}
} // namespace

Print fingerprint(const Take &t, double sr, const Analysis &a)
{
    Print p;
    p.cell.assign((size_t)(kPrintSlices * kPrintBands), kNone);
    p.silent = a.silent || !a.valid;
    if (p.silent)
        return p;
    /* (a pitch only where there is one: noise and very short sounds "measure" anything) */
    p.pitched = a.f0 > 0.0f && periodic(t, sr, a);
    p.cents = p.pitched ? a.cents : 0.0f;
    if (p.pitched && a.modCents > 6.0f && a.modHz > 0.0f)
        p.modCents = a.modCents, p.modRate = std::log2(a.modHz);
    int n = 512;
    while (n < (int)(sr * 0.04))
        n *= 2;
    const int len = std::min(t.length, (int)t.l.size());
    std::vector<float> win((size_t)n);
    for (int i = 0; i < n; ++i)
        win[(size_t)i] = 0.5f - 0.5f * std::cos(2.0f * 3.14159265f * (float)i / (float)(n - 1));
    std::vector<std::complex<float>> f((size_t)n);
    const int start = t.noteOn + (int)(a.latencyMs * 0.001 * sr);
    std::array<double, 3> mid{}, side{};
    std::vector<int> band((size_t)(n / 2), -1);
    for (int i = 1; i < n / 2; ++i) {
        const int b = (int)std::floor(3.0 * std::log2((double)i * sr / (double)n / 50.0) + 0.5);
        band[(size_t)i] = b >= 0 && b < kPrintBands ? b : -1;
    }
    const double norm = 1.0 / ((double)n * (double)n / 16.0 * 2.0);   /* (a sine at full scale reads 0 dB) */
    for (int k = 0; k < kPrintSlices; ++k) {
        const bool on = k < kPrintOn;
        const int mid0 = on ? start + (int)(kOnMs[k] * 0.001 * sr) : t.noteOff + (int)(kOffMs[k - kPrintOn] * 0.001 * sr);
        if ((on && k > 0 && mid0 > t.noteOff) || mid0 >= len)
            continue;   /* (the key is up already; or it had died away before) */
        const int avg = on ? kOnAvg[k] : kOffAvg[k - kPrintOn];
        std::array<double, kPrintBands> pw{};
        int windows = 0;
        for (int q = 0; q < avg; ++q) {
            const int c = mid0 + (int)(((float)q - 0.5f * (float)(avg - 1)) * 0.02 * sr);
            if (c >= len || (on && c > t.noteOff && q > 0))
                break;
            ++windows;
            for (int i = 0; i < n; ++i) {
                const int x = c - n / 2 + i;
                /* (left in the real part, right in the imaginary one: two spectra from one transform) */
                f[(size_t)i] = x >= 0 && x < len ? std::complex<float>(t.l[(size_t)x], t.r[(size_t)x]) * win[(size_t)i] : std::complex<float>();
            }
            fftIn(f);
            for (int i = 1; i < n / 2; ++i) {
                const auto x = f[(size_t)i], y = std::conj(f[(size_t)(n - i)]);
                const auto L = 0.5f * (x + y), R = std::complex<float>(0.0f, -0.5f) * (x - y);
                const int b = band[(size_t)i];
                if (b >= 0)
                    pw[(size_t)b] += (double)std::norm(L) + (double)std::norm(R);
                if (on) {
                    const double hz = (double)i * sr / (double)n;
                    const int w = hz < 400.0 ? 0 : hz < 2000.0 ? 1 : 2;
                    mid[(size_t)w] += (double)std::norm(L + R), side[(size_t)w] += (double)std::norm(L - R);
                }
            }
        }
        for (int b = 0; b < kPrintBands; ++b)
            p.cell[(size_t)(k * kPrintBands + b)] = db(pw[(size_t)b] * norm / (double)std::max(1, windows));
    }
    for (size_t w = 0; w < 3; ++w)
        p.width[w] = std::clamp(db(side[w] / std::max(1.0e-20, mid[w] + side[w])), -30.0f, 0.0f);
    return p;
}

float printDistance(const Print &a, const Print &b)
{
    if (a.silent && b.silent)
        return 0.0f;
    if (a.cell.size() != b.cell.size())
        return 24.0f;
    float top = kNone;
    for (size_t i = 0; i < a.cell.size(); ++i)
        top = std::max(top, std::max(a.cell[i], b.cell[i]));
    const float low = std::max(kAudible, top - kRange);
    double sum = 0.0;
    int n = 0;
    for (size_t i = 0; i < a.cell.size(); ++i) {
        const float x = std::max(low, a.cell[i]), y = std::max(low, b.cell[i]);
        if (x > low || y > low)
            sum += std::min(24.0f, std::fabs(x - y)), ++n;
    }
    float d = n > 0 ? (float)(sum / n) : 0.0f;
    if (a.pitched && b.pitched)
        d += std::min(6.0f, std::fabs(a.cents - b.cents) / 8.0f);
    if (a.modCents > 0.0f || b.modCents > 0.0f) {
        d += std::min(4.0f, std::fabs(a.modCents - b.modCents) / 25.0f);
        if (a.modCents > 0.0f && b.modCents > 0.0f)
            d += std::min(4.0f, std::fabs(a.modRate - b.modRate) * 4.0f);
    }
    float w = 0.0f;
    for (size_t i = 0; i < 3; ++i)
        w += std::fabs(a.width[i] - b.width[i]);
    return d + w / 3.0f * 0.15f;
}

Print printBetween(const Print &a, const Print &b, float f)
{
    if (a.cell.size() != b.cell.size())
        return f < 0.5f ? a : b;
    Print p = a;
    p.silent = a.silent && b.silent;
    const auto mix = [f](float x, float y) { return x + (y - x) * f; };
    float top = kNone;
    for (size_t i = 0; i < a.cell.size(); ++i)
        top = std::max(top, std::max(a.cell[i], b.cell[i]));
    for (size_t i = 0; i < a.cell.size(); ++i)   /* (what can not be heard counts as just not heard: no jump to -200) */
        p.cell[i] = mix(std::max({kAudible, top - 60.0f, a.cell[i]}), std::max({kAudible, top - 60.0f, b.cell[i]}));
    for (size_t i = 0; i < 3; ++i)
        p.width[i] = mix(a.width[i], b.width[i]);
    p.cents = a.pitched && b.pitched ? mix(a.cents, b.cents) : a.pitched ? a.cents : b.cents;
    p.pitched = a.pitched || b.pitched;
    p.modCents = mix(a.modCents, b.modCents);
    p.modRate = a.modCents <= 0.0f ? b.modRate : b.modCents <= 0.0f ? a.modRate : mix(a.modRate, b.modRate);
    return p;
}

/* -------------------------------------------------------------------------------------------- the plan --- */
namespace
{
std::string noteText(int n)
{
    static const char *nm[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(nm[n % 12]) + std::to_string(n / 12 - 1);
}
int picked(int detail, int q, int n, int f) { return detail == D_QUICK ? q : detail == D_FINE ? f : n; }

Step panelStep(const Timing &t, int test, int note, int play, const std::string &name)
{
    const float hs = std::max(0.25f, t.holdScale), maxT = std::max(1.0f, t.maxTailS);
    Step s;
    s.test = test, s.group = -1, s.panel = true;
    s.note = note, s.velocity = 100, s.name = name;
    s.holdS = (play == PLAY_PLUCK ? 0.12f : play == PLAY_TAIL ? 0.5f : play == PLAY_LONG ? 2.5f : 0.95f) * hs;
    s.tailS = std::min(maxT, play == PLAY_PLUCK ? 4.0f : play == PLAY_TAIL ? 8.0f : 1.2f);
    s.tailUntil = U_SILENCE;
    return s;
}
Step knobStep(const Panel &p, int ki, int note, float x, const Timing &t)
{
    const PanelKnob &k = p.knobs[(size_t)ki];
    Step s = panelStep(t, T_PKNOB, note, k.play,
                       k.full() + " " + (k.isSwitch() ? std::to_string(k.raw(x)) : percent(x)) + (k.notes.size() > 1 ? "  " + noteText(note) : std::string()));
    s.knob = ki;
    if (k.soft)
        s.velocity = 40;
    s.pset = k.with;
    s.pset.push_back({k.state, k.raw(x)});
    s.x = x, s.y = (float)ki;
    return s;
}
/* (a small, own generator: the same patches for every run of a device) */
struct Rand {
    uint32_t s;
    uint32_t next() { s ^= s << 13, s ^= s >> 17, s ^= s << 5; return s; }
    float unit() { return (float)(next() & 0xFFFFFF) / 16777216.0f; }
    int below(int n) { return n > 0 ? (int)(next() % (uint32_t)n) : 0; }
};
Step restStep(const Timing &t, int i) { return panelStep(t, T_PREF, 48, PLAY_NOTE, "REFERENCE " + std::to_string(i)); }
} // namespace

TwinPlan makeTwinPlan(const Device &d, bool byProgram, bool readBack, int firstProgram, int count, int bank, int detail, const Timing &t)
{
    TwinPlan out;
    const Panel &p = d.panel;
    if (d.isDrum() || p.empty())
        return out;
    /* the untouched sounds, as SOUND MATCH plays them */
    const auto match = makeMatchPlan(d, byProgram, firstProgram, count, bank, t);
    const auto sounds = [&](bool init) {
        std::vector<Step> v;
        for (auto &s : match) {
            const bool isInit = s.name.compare(0, 4, "INIT") == 0;
            if (isInit == init && s.test != T_PVOICE && s.test != T_PREAD)
                v.push_back(s);
        }
        return v;
    };
    if (!byProgram)
        out.first = sounds(false);   /* (loaded by hand: first, while somebody is there; the INIT last, the rest runs alone) */
    for (auto &s : sounds(true))
        out.first.push_back(s);
    for (auto &s : match)
        if (s.test == T_PVOICE || s.test == T_PREAD)
            out.first.push_back(s);

    if (!p.oneVoice.empty() && d.voices > 1)
        for (int i = 0; i < 8; ++i) {
            Step s = panelStep(t, T_PMONO, 48, PLAY_NOTE, "ONE VOICE " + std::to_string(i + 1) + " / 8");
            s.holdS = 0.7f, s.x = (float)i;
            s.pset = p.oneVoice;
            out.first.push_back(s);
        }

    /* READ BACK: every number once at its far end, no note, the sound asked for */
    if (readBack && detail > D_QUICK) {
        auto back = [&](const std::string &name, int state, int raw) {
            Step s;
            s.test = T_PREAD, s.group = -1, s.panel = true, s.note = -1, s.name = name;
            s.settleS = 0.9f, s.holdS = 0.9f, s.tailS = 0.0f;   /* (asked for after half a second; a 4 KB dump takes 1.5 s on a 5-pin cable) */
            s.firstOfPreset = true;
            s.program = 1000 + (state < 0 ? 0 : state + 1);
            if (state >= 0)
                s.pset.push_back({state, raw});
            s.x = (float)raw, s.y = (float)state;
            out.first.push_back(s);
        };
        back("READ BACK: AT REST", -1, 0);
        std::vector<char> seen(p.state.size(), 0);
        const auto tops = panelTops(p);
        for (auto &k : p.knobs) {
            if (seen[(size_t)k.state])
                continue;
            seen[(size_t)k.state] = 1;
            /* (its highest value: does it get there? A knob that rests at its top: its lowest) */
            int top = k.hi;
            for (auto &q : tops)
                if (q.first == k.state)
                    top = q.second;
            back("READ BACK: " + k.full(), k.state, top != p.state[(size_t)k.state].rest ? top : k.raw(0.0f));
        }
    }

    /* EVERY KNOB: its first positions (a switch: all of them) */
    int sinceRef = 1000, refs = 0;
    auto add = [&](std::vector<Step> &v, Step s) {
        if (sinceRef >= 30)
            v.push_back(restStep(t, ++refs)), sinceRef = 0;
        v.push_back(std::move(s));
        ++sinceRef;
    };
    for (int ki = 0; ki < (int)p.knobs.size(); ++ki) {
        const auto &k = p.knobs[(size_t)ki];
        if (k.minDetail > detail)
            continue;
        const int n = k.isSwitch() ? k.steps : std::min(5, k.hi - k.lo + 1);
        for (int note : k.notes)
            for (int i = 0; i < n; ++i)
                for (int q = 0; q < k.times; ++q) {
                    auto s = knobStep(p, ki, note, (float)i / (float)(n - 1), t);
                    if (k.times > 1)
                        s.name += "  " + std::to_string(q + 1) + " / " + std::to_string(k.times);
                    add(out.knobs, std::move(s));
                }
    }
    out.refineSeconds = 60.0 * picked(detail, 6, 20, 60);

    /* CHECK: six to twelve knobs at random at once, a note anywhere from C2 to C5 */
    Rand rng{deepSeed(d) ^ 0x7313u};
    const int checks = picked(detail, 12, 30, 60);
    sinceRef = 1000;
    for (int i = 0; i < checks; ++i) {
        Step s = panelStep(t, T_PCHECK, 36 + rng.below(37), PLAY_NOTE, "CHECK " + std::to_string(i + 1) + " / " + std::to_string(checks));
        s.holdout = true, s.x = (float)i;
        std::map<int, int> set;
        const int n = 6 + rng.below(7);
        for (int q = 0; q < n; ++q) {
            const auto &k = p.knobs[(size_t)rng.below((int)p.knobs.size())];
            for (auto &w : k.with)      /* (what makes it sound, unless something set it already) */
                set.insert(w);
            const float u = rng.unit();
            set[k.state] = k.raw(k.keep ? 0.4f + 0.6f * u : u);
        }
        /* (never shut, never without its oscillator) */
        for (auto &k : p.knobs)
            if (k.keep)
                if (auto it = set.find(k.state); it != set.end())
                    it->second = std::max(it->second, k.raw(0.35f));
        s.pset.assign(set.begin(), set.end());
        add(out.last, s);
    }
    out.last.push_back(restStep(t, 0));   /* (once more at the end: did it drift?) */
    if (byProgram)
        for (auto &s : sounds(false))
            out.last.push_back(s);
    return out;
}

/* ------------------------------------------------------------------------------------- what it learned --- */
OwnSpread ownSpread(const Results &r, int test)
{
    OwnSpread o;
    std::vector<const Analysis *> v;
    for (auto &x : r)
        if (x.first.test == test && x.second.valid && !x.second.silent && !x.second.print.empty())
            v.push_back(&x.second);
    o.presses = (int)v.size();
    if (v.size() < 3)
        return o;
    std::vector<float> dist, cents, level;
    for (size_t i = 0; i < v.size(); ++i) {
        for (size_t k = i + 1; k < v.size(); ++k)
            dist.push_back(printDistance(v[i]->print, v[k]->print));
        cents.push_back(v[i]->cents), level.push_back(v[i]->rmsDb);
    }
    std::sort(dist.begin(), dist.end());
    o.db = dist[dist.size() / 2], o.farDb = dist[dist.size() * 19 / 20];
    const auto range = [](const std::vector<float> &x) { return *std::max_element(x.begin(), x.end()) - *std::min_element(x.begin(), x.end()); };
    o.cents = range(cents), o.levelDb = range(level);
    o.meanDb = 0.0f;
    for (float x : level)
        o.meanDb += x / (float)level.size();
    return o;
}

bool oneVoiceHelps(const Results &r)
{
    const auto many = ownSpread(r), one = ownSpread(r, T_PMONO);
    return one.presses >= 6 && many.presses >= 3 && one.farDb < 0.8f * many.farDb &&
           one.meanDb < many.meanDb + 2.5f;   /* (louder: it stacks voices, that is not one) */
}

void putOnOneVoice(const Panel &p, std::vector<Step> &v)
{
    for (auto &s : v) {
        if (!s.panel || s.note < 0)
            continue;
        /* (not where the step is about unison itself) */
        bool own = s.knob >= 0 && s.knob < (int)p.knobs.size() && p.knobs[(size_t)s.knob].times > 1;   /* (or about how the voices differ) */
        for (auto &q : s.pset)
            for (auto &o : p.oneVoice)
                own = own || q.first == o.first;
        if (!own)
            s.pset.insert(s.pset.begin(), p.oneVoice.begin(), p.oneVoice.end());   /* (the knob's own value stays the last) */
    }
}

float refineTarget(const Results &r)
{
    /* (what the knobs were recorded on: one voice, or any) */
    const auto o = oneVoiceHelps(r) ? ownSpread(r, T_PMONO) : ownSpread(r);
    return std::clamp(0.8f + 1.3f * o.db, 1.0f, 3.5f);
}

namespace
{
struct Curve {
    int knob = -1, note = 48;
    std::vector<std::pair<int, const Print *>> pts;   /* raw, sorted */
    std::vector<float> miss;                          /* (how far each inner point is from what its neighbours predict) */
    std::vector<char> chance;                         /* (looking closer did not make it any more predictable: it is the synth's own chance) */
};
float missAt(const std::vector<std::pair<int, const Print *>> &p, size_t i, size_t reach)
{
    if (i < reach || i + reach >= p.size())
        return -1.0f;
    const auto &a = p[i - reach], &b = p[i + reach];
    return printDistance(*p[i].second, printBetween(*a.second, *b.second, (float)(p[i].first - a.first) / (float)(b.first - a.first)));
}
std::vector<Curve> curvesOf(const Device &d, const Results &r)
{
    std::map<std::pair<int, int>, std::map<int, const Print *>> m;
    for (auto &x : r)
        if (x.first.test == T_PKNOB && x.first.knob >= 0 && x.first.knob < (int)d.panel.knobs.size() && x.second.valid && !x.second.print.empty() && !x.first.pset.empty())
            m[{x.first.knob, x.first.note}][x.first.pset.back().second] = &x.second.print;
    std::vector<Curve> v;
    for (auto &q : m) {
        Curve c;
        c.knob = q.first.first, c.note = q.first.second;
        c.pts.assign(q.second.begin(), q.second.end());
        c.miss.assign(c.pts.size(), -1.0f), c.chance.assign(c.pts.size(), 0);
        for (size_t i = 0; i < c.pts.size(); ++i) {
            c.miss[i] = missAt(c.pts, i, 1);
            /* (halving the way should take a curve's error to a quarter; still nearly all of it: chance) */
            const float wide = missAt(c.pts, i, 2);
            c.chance[i] = c.miss[i] >= 0.0f && wide > 0.0f && c.miss[i] > 0.85f * wide && c.pts.size() >= 9;
        }
        v.push_back(std::move(c));
    }
    return v;
}
} // namespace

std::vector<Step> refinePanel(const Device &d, const Results &r, int detail, const Timing &t, double secondsLeft)
{
    const float target = refineTarget(r);
    struct Want {
        float gain;
        Step step;
    };
    std::vector<Want> want;
    for (auto &c : curvesOf(d, r)) {
        const auto &k = d.panel.knobs[(size_t)c.knob];
        if (k.isSwitch() || k.times > 1 || c.pts.size() < 3)
            continue;
        const int closest = std::max(1, (k.hi - k.lo) / picked(detail, 32, 64, 128));
        for (size_t i = 0; i + 1 < c.pts.size(); ++i) {
            const int a = c.pts[i].first, b = c.pts[i + 1].first;
            if (b - a < 2 * closest)
                continue;
            /* between two positions it is as unsure as it was wrong at either of them */
            const float miss = std::max(c.chance[i] ? 0.0f : c.miss[i], c.chance[i + 1] ? 0.0f : c.miss[i + 1]);
            if (miss <= target)
                continue;
            /* (the widest and least sure first: that is where the most is won) */
            want.push_back({miss * (float)(b - a) / (float)(k.hi - k.lo), knobStep(d.panel, c.knob, c.note, (float)((a + b) / 2 - k.lo) / (float)(k.hi - k.lo), t)});
        }
    }
    std::stable_sort(want.begin(), want.end(), [](const Want &a, const Want &b) { return a.gain > b.gain; });
    std::vector<Step> pick;
    for (auto &w : want) {
        const double s = estimateSeconds({w.step}, t);
        if (s > secondsLeft)
            break;
        secondsLeft -= s;
        pick.push_back(w.step);
    }
    /* (knob by knob: fewer messages, and easier to follow) */
    std::stable_sort(pick.begin(), pick.end(), [](const Step &a, const Step &b) { return a.knob != b.knob ? a.knob < b.knob : a.note != b.note ? a.note < b.note : a.x < b.x; });
    return pick;
}

std::vector<KnobReport> panelReport(const Device &d, const Results &r)
{
    const float own = (oneVoiceHelps(r) ? ownSpread(r, T_PMONO) : ownSpread(r)).farDb;
    std::map<int, KnobReport> m;
    for (auto &c : curvesOf(d, r)) {
        auto &k = m[c.knob];
        k.knob = c.knob;
        k.points += (int)c.pts.size();
        for (size_t i = 0; i < c.pts.size(); ++i) {
            k.worst = std::max(k.worst, d.panel.knobs[(size_t)c.knob].isSwitch() ? 0.0f : c.chance[i] ? 0.0f : c.miss[i]);
            for (size_t q = i + 1; q < c.pts.size(); ++q)
                k.reach = std::max(k.reach, printDistance(*c.pts[i].second, *c.pts[q].second));
        }
    }
    /* what sets the voices apart is not heard in one note: how much further apart are the notes of one position? */
    std::map<int, std::map<int, std::vector<const Print *>>> sets;
    for (auto &x : r)
        if (x.first.test == T_PKNOB && m.count(x.first.knob) && d.panel.knobs[(size_t)x.first.knob].times > 1 && x.second.valid && !x.second.print.empty() && !x.first.pset.empty())
            sets[x.first.knob][x.first.pset.back().second].push_back(&x.second.print);
    for (auto &q : sets) {
        float least = 1.0e9f, most = 0.0f;
        int n = 0;
        for (auto &at : q.second) {
            float sum = 0.0f;
            int pairs = 0;
            for (size_t i = 0; i < at.second.size(); ++i)
                for (size_t k = i + 1; k < at.second.size(); ++k)
                    sum += printDistance(*at.second[i], *at.second[k]), ++pairs;
            n += (int)at.second.size();
            if (pairs > 0)
                least = std::min(least, sum / (float)pairs), most = std::max(most, sum / (float)pairs);
        }
        auto &k = m[q.first];
        k.points = n, k.worst = 0.0f, k.reach = std::max(0.0f, most - least);
    }
    std::vector<KnobReport> v;
    for (auto &q : m) {
        q.second.dead = q.second.points > 1 && q.second.reach < std::max(0.4f, 1.2f * own);
        v.push_back(q.second);
    }
    return v;
}
} // namespace cc
