/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* The window: the bar on top (the devices back / next, their list - a click -, SAVE, PHONE, a line for what just
 * happened, the ?, the size A- / A+) and the panel (ui/Panel.h) under it, scaled to the window's width. The window
 * keeps its shape; its size is kept with the project and as the start for new instances; the very first time it opens
 * as large as the screen allows. Section zoom: a click on a section's name. */
#pragma once
#include "PluginProcessor.h"
#include "SectionZoom.h"
#include "SwtdHelp.h"
#include "TipsText.h"
#include "ui/Flow.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include "../common/SwtdPicture.h"

namespace cui
{
class Bar : public juce::Component, private juce::Timer
{
public:
    static constexpr int H = 46;
    explicit Bar(CopycatProcessor &p);
    void paint(juce::Graphics &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseMove(const juce::MouseEvent &) override { repaint(); }
    void mouseExit(const juce::MouseEvent &) override { repaint(); }
    std::function<void(float)> onSize;
    std::function<void()> onView;
    std::function<bool()> expert;
    void deviceMenu();
    void say(const juce::String &s);
    swtd::HelpButton help{"c0pyc4t"};

private:
    enum { B_PREV, B_NEXT, B_DEVICE, B_SAVE, B_VIEW, B_SMALLER, B_BIGGER, NB };
    juce::Rectangle<float> box(int b) const;
    void timerCallback() override;
    void saveDialog();
    CopycatProcessor &proc;
    juce::String shown, msg;
    juce::uint32 msgUntil = 0;
    std::unique_ptr<juce::AlertWindow> dialog;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::Component> phone;
};
} // namespace cui

class CopycatEditor : public juce::AudioProcessorEditor
{
public:
    explicit CopycatEditor(CopycatProcessor &);
    ~CopycatEditor() override;
    void paint(juce::Graphics &g) override { g.fillAll(juce::Colour(0xff110908)); }
    void resized() override;
    cui::Panel &getPanel() { return panel; }
    cui::Flow &getFlow() { return flow; }
    szoom::Driver &getZoom() { return *zoom; }
    swtd::Tips &getTips() { return tips; }
    void setView(bool expert);

private:
    CopycatProcessor &proc;
    juce::SharedResourcePointer<cui::Shared> shared;
    cui::Bar bar{proc};
    juce::Component holder;
    cui::Panel panel;
    cui::Flow flow{proc, panel};
    std::unique_ptr<szoom::Driver> zoom;
    swtd::Tips tips{this, "c0pyc4t", kTips};
    bool sized = false;
    swtd::SoftWindow softWindow{*this};          /* Windows: drawn in software (SwtdPicture.h) */
};
