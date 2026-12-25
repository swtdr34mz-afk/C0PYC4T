/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* C0PYC4T's expert panel, 1600 x 940 units, in the dark glass of the SWTD tools (Glass.h, like the simple view): lit
 * section frames with dot-matrix titles, light print, cyan displays and controls. The static parts (frames, print) are
 * one picture, made again only when the size changes; knobs, switches, buttons, LEDs, displays and the big screen are their own components above it.
 *
 *  - SYNTH (left): the synth's name (masking tape), where its MIDI goes and comes from, its channel; the MAP: for
 *    every control C0PYC4T moves, how it is sent (CC, NRPN, by hand, not at all), where it rests between tests, LEARN.
 *  - TESTS (middle, top): which tests run (a switch each, with a line if the synth lacks what it needs), DETAIL,
 *    HOLD, SETTLE, MAX TAIL.
 *  - INPUT (middle, bottom): the level (aim for -24 to -14 dB), LEVEL CHECK, the noise floor, MONITOR, CLIP, MIDI.
 *  - RUN (right): the screen (LIVE: the input and the last measurement; CURVES: what has been measured so far;
 *    STEPS: the plan), the step and the progress, START, PAUSE, SKIP, STOP, GO (a knob turned by hand), PACK, FOLDER.
 * A right click on any knob or switch opens the host's menu for its parameter (MIDI learn, automation). */
#pragma once
#include "../PluginProcessor.h"
#include "../SectionZoom.h"
#include "Render.h"
#include <map>
#include <tuple>

namespace cui
{
/* the fonts and the switches' pictures, shared by all open windows, let go with the last */
struct Shared {
    Shared();
    juce::Typeface::Ptr semi, bold, cond;
    std::map<std::tuple<int, int, int, int>, juce::Image> toggles;
};
juce::Font font(float size, bool bold = true);
juce::Font lcdFont(float size);

namespace col
{
/* the dark glass of the SWTD tools (Glass.h): light print, cyan displays, purple for "by hand / waiting" */
const juce::Colour PRINT(0xffe9eef0), PRINT_SOFT(0xff8a929c), AMBER(0xff00d4ff), AMBER_DIM(0xff0a2a33), RED(0xffff5a4a), GREEN(0xff86e08a),
    COAT(0xff121418), INK(0xff0a0b0d), CYAN(0xffc04dff);
juce::Colour series(int i);
} // namespace col

class Panel : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1600, H = 940;
    explicit Panel(CopycatProcessor &);
    ~Panel() override;
    void paint(juce::Graphics &) override;
    void poll();
    std::vector<szoom::Section> zoomSections() const;
    szoom::Sharp sharp;
    std::function<void(const juce::String &)> say;   /* (a line in the bar above) */
    bool showReports = true;                         /* (MAP CHECK's report as a window: not in the simple view, it shows it itself) */

    struct Knob;
    struct Switch;
    struct Btn;
    struct Led;
    struct Lcd;
    struct Tape;
    struct Meter;
    struct Screen;

    void roleMenu(int role, juce::Component *target);
    void drumMenu(int voice, juce::Component *target);
    void outMenu(juce::Component *target);
    void inMenu(juce::Component *target);
    void channelMenu(juce::Component *target);
    void rename();
    void presetsDialog();
    void nrpnDialog(int role);
    void wavesDialog();
    void showPage(int page, int chart = -1);   /* the screen: 0 LIVE, 1 CURVES (and which chart), 2 STEPS */
    /* the tooltip's subject under the mouse: a parameter or a printed label */
    std::pair<juce::RangedAudioParameter *, juce::String> tipAt(juce::Component &c) const;

private:
    CopycatProcessor &proc;
    juce::SharedResourcePointer<dfui::Workers> workers;
    juce::SharedResourcePointer<Shared> shared;
    juce::Image bg;
    float bgScale = 0.0f, lastDensity = 0.0f;
    juce::String bgSig;
    int mapSerialSeen = -1;
    void showMapReport();
    bool wasMoving = false;
    std::vector<std::unique_ptr<juce::Component>> parts;
    std::vector<Knob *> knobs;
    std::vector<Switch *> switches;
    std::vector<Btn *> buttons;
    std::vector<Led *> leds;
    std::vector<Lcd *> lcds;
    Tape *tape = nullptr;
    Meter *meter = nullptr;
    Screen *screen = nullptr;
    std::unique_ptr<juce::AlertWindow> dialog;
    std::unique_ptr<juce::FileChooser> chooser;
    std::map<juce::Component *, juce::String> labels;   /* (a control's printed label, for its tooltip) */

    void build();
    juce::Image makeBackground(juce::Rectangle<float> area, float sc);
    void timerCallback() override { poll(); }
    Knob *knob(const juce::String &id, float cx, float cy, float d, dfui::KnobStyle st, uint32_t seed);
    Switch *toggle(const juce::String &id, int positions, float cx, float cy, uint32_t seed);

    template <typename T, typename... A> T *add(A &&...a)
    {
        auto p = std::make_unique<T>(std::forward<A>(a)...);
        T *raw = p.get();
        addAndMakeVisible(*raw);
        parts.push_back(std::move(p));
        return raw;
    }
};
} // namespace cui
