/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* The simple view (the default): one way through, in five steps - SETUP, LEVEL, MAP CHECK, RECORD, SEND - a bar of
 * them on top, the setup on the left (the synth, its MIDI, the audio, the level, the synth's own notes), the step on
 * the right: what it does, what came out, one big button that does it. Dark glass, lit cyan lines and dot-matrix
 * titles like HERZRASEN's EDIT view. Everything else (the MAP, LEARN, the tests, PRESETS) is in the EXPERT view
 * (ui/Panel.h). 1600 x 940 units, like the panel. */
#pragma once
#include "Panel.h"

namespace cui
{
class Flow : public juce::Component, private juce::Timer
{
public:
    explicit Flow(CopycatProcessor &p, Panel &panel);
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseMove(const juce::MouseEvent &) override { repaint(); }
    void mouseExit(const juce::MouseEvent &) override { repaint(); }
    std::function<void(const juce::String &)> say;
    std::function<void()> deviceMenu;   /* (the bar's list of synths) */
    void showStep(int s) { step = juce::jlimit(0, 4, s); repaint(); }
    void refresh() { timerCallback(); }   /* (the timer's work now: for the screenshots and the film) */

private:
    enum Hit { H_NONE, H_STEP, H_SYNTH, H_OUT, H_IN, H_CHAN, H_AUDIO, H_MAIN, H_SECOND, H_THIRD, H_FOURTH, H_DETAIL };
    struct Where {
        int what = H_NONE, a = 0;
    };
    Where at(juce::Point<float> q) const;
    juce::Rectangle<float> stepBox(int i) const;
    juce::Rectangle<float> rowBox(int i) const;
    juce::Rectangle<float> mainBox() const;
    juce::Rectangle<float> smallBox(int i) const;
    juce::Rectangle<float> detailBox(int i) const;
    void timerCallback() override;
    void act(int what, int a);
    void anchorAt(juce::Rectangle<float> r);
    bool stepDone(int s) const;

    CopycatProcessor &proc;
    Panel &panel;
    juce::Component anchor;
    int step = 0;
    bool wasRunning = false, wasMapping = false, wasChecking = false;
    int mapSeen = -1;
    juce::String levelLine, mapLines;
    bool levelGood = false, mapGood = false, recorded = false;
};
} // namespace cui
