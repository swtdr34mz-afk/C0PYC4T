/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* One measuring run (a Session) and what it leaves: a folder in Documents/SWTD AUDIO/C0PYC4T with
 *   wav/       every recording (24 bit), numbered as the steps
 *   profile.json   the device, the plan, and for every step what was set and what was measured
 *   report.html    the curves (cutoff, envelope times, LFO, tuning, harmonics ...), for anyone to look at
 *   README.txt     what this is and where to send it
 * and next to it the same as one ZIP: the file to send.
 *
 * The recordings are analysed and written on a thread of their own, one after the other (a filter test needs its
 * reference, which comes before it). */
#pragma once
#include "../core/Copycat.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <atomic>
#include <map>
#include <memory>

namespace ccp
{
struct StepResult {
    bool done = false;
    cc::Analysis a;
    juce::String file;
};

/* a chart: what the panel's CURVES page and the report draw */
enum Chart { C_FILTER, C_NOISE_FILTER, C_KEYTRACK, C_FENV, C_AMP, C_LFO, C_TUNING, C_HARMONICS, C_VELOCITY, C_DRIFT, C_DRIVE, C_DEEP,
            C_DHITS, C_DPITCH, C_DDECAY, C_DTONE, C_DREPEAT, kCharts };   /* (the last five: drum machines) */
struct Series {
    juce::String name;
    std::vector<std::pair<float, float>> pts;
};
struct ChartData {
    juce::String title, xLabel, yLabel;
    bool logY = false, xPercent = true;
    float yMin = 0.0f, yMax = 1.0f, xMin = 0.0f, xMax = 1.0f;
    std::vector<Series> series;
    bool empty() const
    {
        for (auto &s : series)
            if (!s.pts.empty())
                return false;
        return true;
    }
};

class Session
{
public:
    Session(const cc::Device &d, std::vector<cc::Step> plan, const cc::Timing &t, int detail, double sr, int channel, const juce::String &label,
            const juce::String &route, const juce::String &version);
    const cc::Device dev;
    std::vector<cc::Step> plan;   /* (grows only while nothing is pending, on the message thread: grow) */
    void grow(const std::vector<cc::Step> &more);
    cc::Results results() const;  /* (every finished step so far) */
    const cc::Timing timing;
    const int detail;
    const double sr;
    const int channel;
    const juce::String label, route, version;
    const juce::Time started;
    juce::File folder;            /* (made at the first recording) */
    juce::File zipFile;
    std::atomic<int> pending{0}, finished{0};
    std::atomic<float> floorDb{-90.0f};
    std::atomic<bool> stopped{false}, packed{false}, packing{false};
    std::atomic<bool> clipped{false};
    std::atomic<int> notSame{0};  /* (repeats of the same settings that came back with another sound) */
    std::vector<std::string> checks;   /* (RUN CHECK's findings; made when packing, before packed is set) */

    bool presets = false;         /* (a PRESETS run: the synth's own patches) */
    bool match = false;           /* (SOUND MATCH: the INIT and real sounds, untouched) */
    bool twin = false;            /* (TWIN SCAN: everything; match and presets are on too) */
    bool oneVoice = false;        /* (... its knobs recorded on one and the same voice) */
    juce::String jobText, jobName;   /* (a JOB run: the job itself, kept in the package as job.c0job) */
    /* (any thread) a SysEx message the synth sent while a program was loaded: written as sysex/program NNN.syx */
    void addDump(int program, std::vector<juce::uint8> data);
    int dumpCount() const;
    /* READ BACK so far: numbers that did not get as far as they were sent (before an hour is recorded with them) */
    juce::StringArray cutShort();
    /* (the worker thread) one recording: analysed, written */
    void add(const cc::Take &meta, std::vector<float> l, std::vector<float> r);
    /* (the worker thread) profile.json, report.html, README.txt and the ZIP; returns the ZIP (or a missing file) */
    juce::File pack();

    StepResult result(int step) const;
    int lastDone() const { return last.load(); }
    ChartData chart(int which) const;
    static const char *chartName(int which);
    /* the first chart with something in it for a group (the panel follows the run) */
    static int chartFor(int test);

private:
    mutable juce::CriticalSection lock;
    std::vector<StepResult> res;
    int ref = -1, noiseRef = -1;
    std::map<std::string, int> sameFirst;   /* (sameSoundKey: the first step that had it) */
    std::vector<std::pair<int, std::vector<juce::uint8>>> dumps;
    std::atomic<int> last{-1};
    std::vector<cc::BackLine> backs;        /* (TWIN SCAN, READ BACK) what each number changed in the synth's data */
    void readBack();                        /* (under the lock) */
    int initSame = -1;                      /* (the INIT's data before and after its notes: 1 the same, 0 not, -1 not known) */
    juce::var toJson() const;
    juce::String reportHtml() const;
};

juce::String safeName(const juce::String &s);
} // namespace ccp
