/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
#include "ui/Dialog.h"
#include "PluginEditor.h"
#include "WindowSize.h"

namespace cui
{
Bar::Bar(CopycatProcessor &p) : proc(p)
{
    /* PHONE: the phone remote's QR code (START, GO from the rack, where the synth's knobs are) */
    phone = proc.remote.makeButton(col::PRINT, juce::Colour(0xff2e2120), swtd::remote::Remote::Style::hardware, font(15.0f, true));
    phone->setBounds(572, 7, 100, H - 14);
    addAndMakeVisible(*phone);
    addAndMakeVisible(help);
    help.setBounds(1450, 8, 30, 30);
    timerCallback();
    startTimerHz(6);
}

juce::Rectangle<float> Bar::box(int b) const
{
    static const float X[NB][2] = {{14, 40}, {60, 40}, {110, 360}, {480, 80}, {1350, 92}, {1494, 44}, {1546, 44}};
    return {X[b][0], 7.0f, X[b][1], (float)H - 14.0f};
}

void Bar::say(const juce::String &s)
{
    if (s.isEmpty())
        return;
    msg = s;
    msgUntil = juce::Time::getMillisecondCounter() + 6000;
    repaint();
}

void Bar::timerCallback()
{
    const int n = proc.getCurrentProgram();
    auto t = juce::String(n + 1).paddedLeft('0', 2) + "  " + proc.deviceName() + (proc.edited() ? "  *" : "");
    if (t != shown || (msg.isNotEmpty() && juce::Time::getMillisecondCounter() > msgUntil)) {
        if (juce::Time::getMillisecondCounter() > msgUntil)
            msg.clear();
        shown = t;
        repaint();
    }
}

void Bar::paint(juce::Graphics &g)
{
    const bool glass = !(expert && expert());   /* (the simple view: dark glass like it) */
    g.setGradientFill(glass ? juce::ColourGradient(juce::Colour(0xff15171b), 0, 0, juce::Colour(0xff0c0d10), 0, (float)H, false)
                            : juce::ColourGradient(juce::Colour(0xff2c2120), 0, 0, juce::Colour(0xff181111), 0, (float)H, false));
    g.fillAll();
    g.setColour(juce::Colour(0xff080404));
    g.fillRect(0.0f, (float)H - 2.0f, (float)getWidth(), 2.0f);
    auto mouse = getMouseXYRelative().toFloat();
    for (int b = 0; b < NB; ++b) {
        auto r = box(b);
        bool over = isMouseOver() && r.contains(mouse);
        if (b == B_DEVICE) {
            g.setColour(juce::Colour(0xff0a0806));
            g.fillRoundedRectangle(r, 4.0f);
            g.setColour(juce::Colour(over ? 0xff6a5a40 : 0xff3a3226));
            g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.2f);
            g.setColour(glass ? juce::Colour(0xff00d4ff) : col::AMBER);
            g.setFont(lcdFont(22.0f));
            g.drawFittedText(shown, r.reduced(14, 0).withTrimmedRight(20).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
            g.setColour(col::AMBER.darker(0.5f));
            g.setFont(font(15.0f, true));
            g.drawText(juce::String::fromUTF8("\xe2\x96\xbe"), r.removeFromRight(28.0f), juce::Justification::centred);
            continue;
        }
        if (glass)
            g.setColour(juce::Colour(over ? 0xff20323a : 0xff181c22));
        else
            g.setGradientFill(juce::ColourGradient(juce::Colour(over ? 0xff4a3a38 : 0xff382b2a), r.getX(), r.getY(), juce::Colour(over ? 0xff302423 : 0xff241a19),
                                                   r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle(r, 5.0f);
        g.setColour(juce::Colour(0x30ffffff));
        g.drawHorizontalLine((int)r.getY() + 1, r.getX() + 4, r.getRight() - 4);
        g.setColour(juce::Colour(0xff0a0505));
        g.drawRoundedRectangle(r, 5.0f, 1.2f);
        juce::String t = b == B_PREV ? juce::String::fromUTF8("\xe2\x97\x80") : b == B_NEXT ? juce::String::fromUTF8("\xe2\x96\xb6") : b == B_SAVE ? "SAVE" : b == B_VIEW ? juce::String(expert && expert() ? "SIMPLE" : "EXPERT") : b == B_SMALLER ? "A-" : "A+";
        g.setColour(glass ? (b == B_VIEW ? juce::Colour(0xffc04dff) : juce::Colour(0xff00d4ff)) : col::PRINT);
        g.setFont(font(16.0f, true));
        g.drawFittedText(t, r.toNearestInt(), juce::Justification::centred, 1, 0.8f);
    }
    g.setFont(font(14.5f, false));
    const auto line = juce::Rectangle<int>(690, 0, 648, H);
    if (msg.isNotEmpty()) {
        g.setColour(col::AMBER);
        g.drawFittedText(msg, line, juce::Justification::centredLeft, 2, 0.85f);
    } else {
        g.setColour(juce::Colour(0xff9a8f86));
        g.drawFittedText(glass ? juce::String::fromUTF8("five steps, left to right: SETUP, LEVEL, MAP CHECK, RECORD, SEND  \xc2\xb7  EXPERT: the map, LEARN, the tests, PRESETS")
                               : juce::String::fromUTF8("the device: how C0PYC4T reaches your synth  \xc2\xb7  click a section's name to zoom in  \xc2\xb7  right click a knob: MIDI learn"),
                         line, juce::Justification::centredLeft, 1, 0.85f);
    }
}

void Bar::deviceMenu()
{
    juce::PopupMenu m;
    const int cur = proc.getCurrentProgram();
    m.addSectionHeader("BUILT IN");
    for (int i = 0; i < proc.numBuiltIn; ++i)
        m.addItem(1 + i, juce::String(i + 1).paddedLeft('0', 2) + "  " + proc.getProgramName(i), !proc.running(), cur == i);
    m.addSeparator();
    m.addSectionHeader("YOURS");
    if ((int)proc.devices.size() <= proc.numBuiltIn)
        m.addItem(-1, "(none yet: map your synth, then SAVE)", false);
    for (int i = proc.numBuiltIn; i < (int)proc.devices.size(); ++i)
        m.addItem(1 + i, juce::String(i + 1).paddedLeft('0', 2) + "  " + proc.getProgramName(i), !proc.running(), cur == i);
    m.addSeparator();
    m.addItem(10000, "Save as...");
    m.addItem(10004, "Load a device file (.c0pyc4t)...", !proc.running());
    m.addItem(10001, "Import a folder of devices...");
    m.addItem(10002, "Open the devices folder");
    m.addItem(10003, "Read the devices folder again");
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(box(B_DEVICE).toNearestInt())), [this, here = juce::Component::SafePointer<juce::Component>(this)](int r) {
        if (r == 0 || here == nullptr) return;   /* (nothing chosen, or the window was closed under the open menu: this is gone) */
        if (r == 10000)
            saveDialog();
        else if (r == 10001) {
            chooser = std::make_unique<juce::FileChooser>("A folder with C0PYC4T devices (.c0pyc4t)", juce::File::getSpecialLocation(juce::File::userHomeDirectory));
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this](const juce::FileChooser &fc) {
                auto f = fc.getResult();
                if (f.isDirectory()) {
                    int n = proc.importFolder(f);
                    say(juce::String(n) + (n == 1 ? " device" : " devices") + " imported");
                }
            });
        } else if (r == 10004) {
            chooser = std::make_unique<juce::FileChooser>("A C0PYC4T device", juce::File::getSpecialLocation(juce::File::userHomeDirectory), "*.c0pyc4t");
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser &fc) {
                auto f = fc.getResult();
                if (f.existsAsFile())
                    say(proc.importFile(f) ? "Loaded: " + proc.deviceName() : "Not a C0PYC4T device: " + f.getFileName());
            });
        } else if (r == 10002) {
            auto f = ccp::userDeviceFolder();
            f.createDirectory();
            f.startAsProcess();
        } else if (r == 10003)
            proc.loadDevices();
        else if (r >= 1)
            proc.setCurrentProgram(r - 1);
        timerCallback();
    });
}

void Bar::saveDialog()
{
    dialog = std::make_unique<juce::AlertWindow>("SAVE DEVICE", "How C0PYC4T reaches this synth (its CCs / NRPNs, waves, settings). Send the file to a friend with the same synth:",
                                                 juce::MessageBoxIconType::NoIcon);
    dialog->addTextEditor("name", proc.deviceName(), "Name:");
    dialog->addButton("SAVE", 1, juce::KeyPress(juce::KeyPress::returnKey));
    dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    ccdlg::show(*this, *dialog, [this](int r) {
        if (r == 1 && dialog != nullptr) {
            auto name = dialog->getTextEditorContents("name");
            if (proc.saveDevice(name))
                say("Saved: " + name.trim().toUpperCase());
            else
                say("Could not save into " + ccp::userDeviceFolder().getFullPathName());
        }
        timerCallback();
    });
}

void Bar::mouseDown(const juce::MouseEvent &e)
{
    int b = -1;
    for (int i = 0; i < NB; ++i)
        if (box(i).contains(e.position))
            b = i;
    switch (b) {
    case B_PREV:
        if (!proc.running())
            proc.stepDevice(-1);
        break;
    case B_NEXT:
        if (!proc.running())
            proc.stepDevice(1);
        break;
    case B_DEVICE: deviceMenu(); break;
    case B_VIEW: if (onView) onView(); break;
    case B_SAVE: saveDialog(); break;
    case B_SMALLER: if (onSize) onSize(-0.1f); break;
    case B_BIGGER: if (onSize) onSize(0.1f); break;
    default: break;
    }
    timerCallback();
    repaint();
}
} // namespace cui

CopycatEditor::CopycatEditor(CopycatProcessor &p) : AudioProcessorEditor(p), proc(p), panel(p)
{
    addAndMakeVisible(bar);
    addAndMakeVisible(holder);
    holder.addAndMakeVisible(panel);
    holder.addChildComponent(flow);
    panel.say = [this](const juce::String &s) { bar.say(s); };
    flow.say = [this](const juce::String &s) { bar.say(s); };
    flow.deviceMenu = [this] { bar.deviceMenu(); };
    bar.expert = [this] { return proc.expertView; };
    bar.onView = [this] { setView(!proc.expertView); };
    zoom = std::make_unique<szoom::Driver>(holder, panel, (float)cui::Panel::W, (float)cui::Panel::H, cui::col::AMBER, cui::col::PRINT, &panel.sharp);
    zoom->setSections(panel.zoomSections());
    tips.setFinder([this](juce::Component &c, juce::Point<int>) {
        swtd::Found f;
        auto t = panel.tipAt(c);
        f.param = t.first;
        f.label = t.second;
        return f;
    });
    const double W = cui::Panel::W, H = cui::Panel::H + cui::Bar::H;
    auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->userArea;
    double fit = juce::jlimit(0.4, 2.0, juce::jmin((area.getWidth() - 40) / W, (area.getHeight() - 90) / H));
    /* the very first time: as large as the screen allows (90 % of its width, 85 % of its height) */
    const double first = juce::jlimit(0.4, fit, juce::jmin(area.getWidth() * 0.9 / W, area.getHeight() * 0.85 / H));
    const double kept = (double)proc.uiScale.load();
    const bool keptSet = proc.uiScaleSet;
    setResizable(true, true);
    setResizeLimits((int)(W * 0.4), (int)(H * 0.4), (int)(W * fit), (int)(H * fit));
    if (auto *c = getConstrainer())
        c->setFixedAspectRatio(W / H);
    double s = keptSet ? kept : winsize::last("C0PYC4T", first);
    s = juce::jlimit(0.4, fit, s);
    bar.onSize = [this, fit](float d) {
        double sc = juce::jlimit(0.4, fit, (double)getWidth() / cui::Panel::W + d);
        setSize((int)std::lround(cui::Panel::W * sc), (int)std::lround((cui::Panel::H + cui::Bar::H) * sc));
    };
    sized = true;
    setSize((int)std::lround(W * s), (int)std::lround(H * s));
    setView(proc.expertView);
}

void CopycatEditor::setView(bool expert)
{
    proc.expertView = expert;
    panel.showReports = expert;
    panel.setVisible(expert);
    flow.setVisible(!expert);
    bar.repaint();
    resized();
}

CopycatEditor::~CopycatEditor()
{
    winsize::remember("C0PYC4T", (double)proc.uiScale.load());
    zoom.reset();
}

void CopycatEditor::resized()
{
    float s = (float)getWidth() / (float)cui::Panel::W;
    int barH = (int)std::lround(cui::Bar::H * s);
    bar.setTransform(juce::AffineTransform::scale(s));
    bar.setBounds(0, 0, cui::Panel::W, cui::Bar::H);
    holder.setBounds(0, barH, getWidth(), juce::jmax(1, getHeight() - barH));
    panel.setBounds(0, 0, cui::Panel::W, cui::Panel::H);
    if (zoom)
        zoom->resized();
    flow.setTransform(juce::AffineTransform::scale(s));
    flow.setBounds(0, 0, cui::Panel::W, cui::Panel::H);
    if (!sized)
        return;
    proc.uiScale = s;
    proc.uiScaleSet = true;
    winsize::remember("C0PYC4T", (double)s);
}
