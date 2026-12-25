/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
#include "Flow.h"
#include "../Package.h"
#include "Glass.h"

namespace cui
{
using namespace glass;
namespace
{

constexpr float X_L = 40.0f, W_L = 400.0f, X_R = 470.0f, W_R = 1090.0f, Y_TOP = 124.0f, H_BOX = 786.0f;
const char *STEP_NAME[5] = {"SETUP", "LEVEL", "MAP CHECK", "RECORD", "SEND"};

} // namespace

namespace glass
{
/* the dot matrix (5 x 7) of HERZRASEN's EDIT view */
const char *glyph(juce::juce_wchar ch)
{
    switch (juce::CharacterFunctions::toUpperCase(ch)) {
    case 'A': return "01110100011000111111100011000110001";
    case 'B': return "11110100011000111110100011000111110";
    case 'C': return "01110100011000010000100001000101110";
    case 'D': return "11110100011000110001100011000111110";
    case 'E': return "11111100001000011110100001000011111";
    case 'F': return "11111100001000011110100001000010000";
    case 'G': return "01110100011000010111100011000101111";
    case 'H': return "10001100011000111111100011000110001";
    case 'I': return "01110001000010000100001000010001110";
    case 'J': return "00111000100001000010000101001001100";
    case 'K': return "10001100101010011000101001001010001";
    case 'L': return "10000100001000010000100001000011111";
    case 'M': return "10001110111010110101100011000110001";
    case 'N': return "10001100011100110101100111000110001";
    case 'O': return "01110100011000110001100011000101110";
    case 'P': return "11110100011000111110100001000010000";
    case 'Q': return "01110100011000110001101011001001101";
    case 'R': return "11110100011000111110101001001010001";
    case 'S': return "01111100001000001110000010000111110";
    case 'T': return "11111001000010000100001000010000100";
    case 'U': return "10001100011000110001100011000101110";
    case 'V': return "10001100011000110001100010101000100";
    case 'W': return "10001100011000110101101011010101010";
    case 'X': return "10001100010101000100010101000110001";
    case 'Y': return "10001100010101000100001000010000100";
    case 'Z': return "11111000010001000100010001000011111";
    case '0': return "01110100011001110101110011000101110";
    case '1': return "00100011000010000100001000010001110";
    case '2': return "01110100010000100010001000100011111";
    case '3': return "11111000100010000010000011000101110";
    case '4': return "00010001100101010010111110001000010";
    case '5': return "11111100001111000001000011000101110";
    case '6': return "00110010001000011110100011000101110";
    case '7': return "11111000010001000100010000100001000";
    case '8': return "01110100011000101110100011000101110";
    case '9': return "01110100011000101111000010001001100";
    case '-': return "00000000000000011111000000000000000";
    case '+': return "00000001000010011111001000010000000";
    case '/': return "00001000010001000100010001000010000";
    case '.': return "00000000000000000000000000110001100";
    case ':': return "00000011000110000000011000110000000";
    case '>': return "01000001000001000001000100010001000";
    case '<': return "00010001000100010000010000010000010";
    case '!': return "00100001000010000100001000000000100";
    case '%': return "11000110010001000100010001001100011";
    default: return "00000000000000000000000000000000000";
    }
}

void dotText(juce::Graphics &g, const juce::String &t, juce::Rectangle<float> r, float h, juce::Colour col, juce::Justification j, bool on)
{
    const float px = juce::jmax(0.9f, h / 8.2f);
    float w = (float)t.length() * 6.0f * px - px, sx = 1.0f;
    if (w > r.getWidth() && w > 0.0f) {
        sx = r.getWidth() / w;
        w = r.getWidth();
    }
    const float hh = 7.0f * px;
    const float x = j.testFlags(juce::Justification::left) ? r.getX() : j.testFlags(juce::Justification::right) ? r.getRight() - w : r.getCentreX() - w * 0.5f;
    const float y = r.getCentreY() - hh * 0.5f;
    juce::Path lit, off;
    const float dot = px * 0.86f;
    for (int i = 0; i < t.length(); i++) {
        const char *gl = glyph(t[i]);
        const float cx = x + (float)i * 6.0f * px * sx;
        for (int k = 0; k < 35; k++)
            (gl[k] == '1' ? lit : off).addRectangle(cx + (float)(k % 5) * px * sx, y + (float)(k / 5) * px, dot * sx, dot);
    }
    g.setColour(col.withAlpha(0.045f));
    g.fillPath(off);
    if (!on) {
        g.setColour(col.withAlpha(0.32f));
        g.fillPath(lit);
        return;
    }
    g.setColour(col.withAlpha(0.16f));
    g.strokePath(lit, juce::PathStrokeType(2.2f));
    g.setColour(col.withAlpha(0.95f));
    g.fillPath(lit);
}

void glowStroke(juce::Graphics &g, const juce::Path &p, juce::Colour col, float w)
{
    g.setColour(col.withAlpha(0.12f));
    g.strokePath(p, juce::PathStrokeType(w + 3.5f));
    g.setColour(col.withAlpha(0.9f));
    g.strokePath(p, juce::PathStrokeType(w));
}

/* a section's frame: its title in a gap of the top line */
void frame(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &title, juce::Colour col, float th)
{
    const float px = juce::jmax(0.9f, th / 8.2f), tw = (float)title.length() * 6.0f * px - px;
    const float gx0 = r.getX() + 18.0f, gx1 = gx0 + tw + 14.0f, cr = 6.0f;
    g.setColour(CARD.withAlpha(0.55f));
    g.fillRoundedRectangle(r, cr);
    juce::Path p;
    p.startNewSubPath(gx1, r.getY());
    p.lineTo(r.getRight() - cr, r.getY());
    p.quadraticTo(r.getRight(), r.getY(), r.getRight(), r.getY() + cr);
    p.lineTo(r.getRight(), r.getBottom() - cr);
    p.quadraticTo(r.getRight(), r.getBottom(), r.getRight() - cr, r.getBottom());
    p.lineTo(r.getX() + cr, r.getBottom());
    p.quadraticTo(r.getX(), r.getBottom(), r.getX(), r.getBottom() - cr);
    p.lineTo(r.getX(), r.getY() + cr);
    p.quadraticTo(r.getX(), r.getY(), r.getX() + cr, r.getY());
    p.lineTo(gx0, r.getY());
    glowStroke(g, p, col.withAlpha(0.7f), 1.3f);
    dotText(g, title, juce::Rectangle<float>(gx0 + 7.0f, r.getY() - th * 0.5f - 1.0f, tw + 2.0f, th + 2.0f), th, col, juce::Justification::centredLeft);
}

/* a button: a lit box (filled when it is the one to press), its label in dots */
void button(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &label, juce::Colour col, bool primary, bool over, bool enabled, float th)
{
    juce::Path box;
    box.addRoundedRectangle(r, 6.0f);
    if (!enabled) {
        g.setColour(col.withAlpha(0.05f));
        g.fillPath(box);
        g.setColour(col.withAlpha(0.18f));
        g.strokePath(box, juce::PathStrokeType(1.0f));
        dotText(g, label, r.reduced(14.0f, 0.0f), th, col, juce::Justification::centred, false);
        return;
    }
    g.setColour(col.withAlpha(primary ? (over ? 0.30f : 0.22f) : (over ? 0.12f : 0.05f)));
    g.fillPath(box);
    glowStroke(g, box, col.withAlpha(primary ? 1.0f : (over ? 0.8f : 0.5f)), primary ? 2.0f : 1.2f);
    dotText(g, label, r.reduced(14.0f, 0.0f), th, primary ? col.brighter(0.35f) : col, juce::Justification::centred, true);
}

void background(juce::Graphics &g, float W, float H)
{
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff17191c), W * 0.5f, H * 0.45f, juce::Colour(0xff0a0b0d), 0.0f, 0.0f, true));
    g.fillAll();
    juce::Path sheen;
    sheen.startNewSubPath(1050.0f, 0.0f);
    sheen.lineTo(1130.0f, 0.0f);
    sheen.lineTo(900.0f, H);
    sheen.lineTo(820.0f, H);
    sheen.closeSubPath();
    g.setColour(juce::Colours::white.withAlpha(0.018f));
    g.fillPath(sheen);
}
} // namespace glass

namespace
{
using namespace glass;
void bodyText(juce::Graphics &g, const juce::String &t, juce::Rectangle<float> r, float size, juce::Colour c, int lines = 6)
{
    g.setColour(c);
    g.setFont(font(size, false));
    g.drawFittedText(t, r.toNearestInt(), juce::Justification::topLeft, lines, 0.95f);
}
/* the input over the last two seconds, as a lit trace (the processor's min / max every 4 ms) */
void scope(juce::Graphics &g, CopycatProcessor &proc, juce::Rectangle<float> r, juce::Colour col)
{
    const int n = CopycatProcessor::kScope, pos = proc.scopePos.load();
    g.setColour(col.withAlpha(0.05f));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(col.withAlpha(0.12f));
    g.drawHorizontalLine((int)r.getCentreY(), r.getX() + 6.0f, r.getRight() - 6.0f);
    juce::Path p;
    const float h = r.getHeight() * 0.46f;
    for (int i = 0; i < n; ++i) {
        const int k = (pos + i) % n;
        const float x = r.getX() + r.getWidth() * (float)i / (float)(n - 1);
        const float hi = juce::jlimit(-1.0f, 1.0f, proc.scopeHi[(size_t)k].load()), lo = juce::jlimit(-1.0f, 1.0f, proc.scopeLo[(size_t)k].load());
        p.addRectangle(x, r.getCentreY() - hi * h, juce::jmax(1.0f, r.getWidth() / (float)n), juce::jmax(1.0f, (hi - lo) * h));
    }
    g.setColour(col.withAlpha(0.18f));
    g.strokePath(p, juce::PathStrokeType(2.0f));
    g.setColour(col.withAlpha(0.9f));
    g.fillPath(p);
}
} // namespace

Flow::Flow(CopycatProcessor &p, Panel &pn) : proc(p), panel(pn)
{
    setOpaque(true);
    addChildComponent(anchor);
    anchor.setInterceptsMouseClicks(false, false);
    mapSeen = proc.mapReportSerial.load();
    recorded = proc.lastZip.existsAsFile();
    startTimerHz(15);
}

juce::Rectangle<float> Flow::stepBox(int i) const
{
    const float x0 = 330.0f, gap = 14.0f, w = (1560.0f - x0 - gap * 4.0f) / 5.0f;
    return {x0 + (float)i * (w + gap), 28.0f, w, 60.0f};
}
juce::Rectangle<float> Flow::rowBox(int i) const { return {X_L + 20.0f, Y_TOP + 34.0f + (float)i * 76.0f, W_L - 40.0f, 64.0f}; }
juce::Rectangle<float> Flow::mainBox() const { return {X_R + 34.0f, Y_TOP + H_BOX - 128.0f, 600.0f, 96.0f}; }
juce::Rectangle<float> Flow::smallBox(int i) const { return {X_R + 660.0f + (float)i * 202.0f, Y_TOP + H_BOX - 128.0f, 188.0f, 96.0f}; }
/* 0 SOUND MATCH, 1..3 QUICK NORMAL FINE, 4 DEEP SCAN, 5 TWIN SCAN, 6..8 its three lengths */
juce::Rectangle<float> Flow::detailBox(int i) const
{
    const float x = X_R + 34.0f, y = Y_TOP + 236.0f;
    if (i == 5)
        return {x, y, 380.0f, 100.0f};
    if (i >= 6)
        return {x + 392.0f + (float)(i - 6) * 134.0f, y, 126.0f, 100.0f};
    if (i == 0)
        return {x, y + 160.0f, 194.0f, 78.0f};
    return {x + (float)i * 206.0f, y + 160.0f, 194.0f, 78.0f};
}

bool Flow::stepDone(int s) const
{
    switch (s) {
    case 0: return step > 0;
    case 1: return levelGood;
    case 2: return mapGood;
    case 3: return recorded;
    default: return false;
    }
}

Flow::Where Flow::at(juce::Point<float> q) const
{
    for (int i = 0; i < 5; ++i)
        if (stepBox(i).contains(q))
            return {H_STEP, i};
    const int rows[5] = {H_SYNTH, H_OUT, H_CHAN, H_IN, H_AUDIO};
    for (int i = 0; i < 4; ++i)
        if (rowBox(i).contains(q))
            return {rows[i]};
    if (mainBox().contains(q))
        return {H_MAIN};
    for (int i = 0; i < 2; ++i)
        if (smallBox(i).contains(q))
            return {i == 0 ? H_SECOND : H_THIRD};
    if (step == 3 && !proc.running())
        for (int i = 0; i < (proc.twinOn() ? 9 : 6); ++i)
            if (detailBox(i).contains(q))
                return {H_DETAIL, i};
    return {};
}

void Flow::timerCallback()
{
    const bool run = proc.running();
    if (wasChecking && !proc.checking.load()) {
        levelLine = proc.checkResult;
        levelGood = levelLine.endsWith("good") || levelLine.contains(" - good");
    }
    wasChecking = proc.checking.load();
    if (mapSeen != proc.mapReportSerial.load()) {
        mapSeen = proc.mapReportSerial.load();
        mapLines = proc.mapReport;
        mapGood = proc.mapBad.load() == 0 && mapLines.startsWith("All good");
    }
    wasMapping = proc.mapping.load();
    if (wasRunning && !run && proc.lastZip.existsAsFile() && step == 3) {
        recorded = true;
        step = 4;
    }
    auto s = proc.session;
    if (s != nullptr && s->packed.load() && proc.lastZip.existsAsFile())
        recorded = true;
    wasRunning = run;
    repaint();
}

void Flow::anchorAt(juce::Rectangle<float> r)
{
    anchor.setBounds(r.toNearestInt());
}

void Flow::act(int what, int a)
{
    auto tell = [this](const juce::String &t) {
        if (say)
            say(t);
    };
    switch (what) {
    case H_STEP:
        if (!proc.running())
            step = a;
        break;
    case H_SYNTH:
        if (deviceMenu && !proc.running())
            deviceMenu();
        break;
    case H_OUT: anchorAt(rowBox(1)); panel.outMenu(&anchor); break;
    case H_CHAN: anchorAt(rowBox(2)); panel.channelMenu(&anchor); break;
    case H_IN: anchorAt(rowBox(3)); panel.inMenu(&anchor); break;
    case H_DETAIL:
        /* (DEEP SCAN: every knob together, at its biggest size) */
        if ((a == 0 && proc.device.isDrum()) || (a >= 5 && !proc.twinPossible()))
            break;
        if (a >= 6)
            proc.setParam("detail", (float)(a - 6));
        if (a > 0 && a < 5)
            if (auto *pp = proc.params.getParameter("detail"))
                pp->setValueNotifyingHost(pp->convertTo0to1((float)juce::jmin(a - 1, 2)));
        if (auto *pp = proc.params.getParameter("deep"))
            pp->setValueNotifyingHost(a == 4 ? 1.0f : 0.0f);
        if (auto *pp = proc.params.getParameter("match"))
            pp->setValueNotifyingHost(a == 0 ? 1.0f : 0.0f);
        proc.setParam("twin", a >= 5 ? 1.0f : 0.0f);
        proc.deviceChanged();
        break;
    case H_MAIN:
        switch (step) {
        case 0: step = 1; break;
        case 1: if (!proc.running()) tell(proc.levelCheck()); break;
        case 2:
            if (proc.mapping.load())
                proc.stop();
            else if (!proc.running())
                tell(proc.mapCheck());
            break;
        case 3:
            if (proc.waiting())
                proc.go();
            else if (!proc.running())
                tell(proc.start());
            break;
        case 4:
            if (proc.lastZip.existsAsFile())
                proc.lastZip.revealToUser();
            break;
        default: break;
        }
        break;
    case H_SECOND:
        if (step == 3 && proc.running()) {
            proc.togglePause();
            tell(proc.runner.isPaused() ? "PAUSE: after this step" : "Going on");
        } else if (step == 4)
            juce::URL("https://discord.com/channels/1575084208001523804/1577923243879432233").launchInDefaultBrowser();
        else if (step >= 1 && step <= 2 && !proc.running())
            step = step + 1;
        break;
    case H_THIRD:
        if (step == 3 && proc.running()) {
            proc.stop();
            tell("STOP: the finished steps are packed");
        } else if (step == 4) {
            auto f = ccp::packageFolder();
            f.createDirectory();
            f.startAsProcess();
        }
        break;
    default: break;
    }
}

void Flow::mouseDown(const juce::MouseEvent &e)
{
    const auto w = at(e.position);
    act(w.what, w.a);
    repaint();
}

void Flow::paint(juce::Graphics &g)
{
    const float W = (float)Panel::W, H = (float)Panel::H;
    background(g, W, H);
    const auto mouse = getMouseXYRelative().toFloat();
    const auto hov = isMouseOver(true) ? at(mouse) : Where{};
    const bool run = proc.running();
    const bool blink = (juce::Time::getMillisecondCounter() / 450) % 2 == 0;

    /* the name */
    dotText(g, "C0PYC4T", {40.0f, 30.0f, 260.0f, 34.0f}, 30.0f, CY, juce::Justification::centredLeft);
    dotText(g, "SYNTH PROFILER", {42.0f, 70.0f, 260.0f, 14.0f}, 11.0f, DIMT, juce::Justification::centredLeft);

    /* the steps */
    for (int i = 0; i < 5; ++i) {
        const auto r = stepBox(i);
        const bool cur = i == step, done = stepDone(i), over = hov.what == H_STEP && hov.a == i;
        juce::Path box;
        box.addRoundedRectangle(r, 5.0f);
        if (cur) {
            g.setColour(PU.withAlpha(0.20f));
            g.fillPath(box);
        } else if (done) {
            g.setColour(CY.withAlpha(0.08f));
            g.fillPath(box);
        }
        glowStroke(g, box, cur ? PU : CY.withAlpha(done ? 0.7f : (over ? 0.5f : 0.25f)), cur ? 1.8f : 1.1f);
        const auto lbl = juce::String(i + 1) + " " + STEP_NAME[i];
        dotText(g, lbl, r.reduced(14.0f, 0.0f), 15.0f, cur ? PU.brighter(0.4f) : (done || over ? CY : DIMT), juce::Justification::centredLeft, true);
        if (done && !cur)
            dotText(g, "OK", r.reduced(12.0f, 0.0f), 12.0f, CY, juce::Justification::centredRight);
    }

    /* SETUP (left) */
    frame(g, {X_L, Y_TOP, W_L, H_BOX}, "SETUP", CY);
    {
        const char *lab[4] = {"SYNTH", "MIDI OUT", "MIDI CHANNEL", "MIDI IN (LEARN)"};
        juce::String val[4] = {proc.deviceName(), proc.outPort.isEmpty() ? juce::String("through the DAW") : proc.outPort,
                               juce::String(proc.channel.load()), proc.inPort.isEmpty() ? juce::String("through the DAW") : proc.inPort};
        const bool bad[4] = {false, proc.outFailed(), false, proc.inFailed()};
        for (int i = 0; i < 4; ++i) {
            const auto r = rowBox(i);
            const bool over = hov.what != H_NONE && rowBox(i).contains(mouse);
            juce::Path box;
            box.addRoundedRectangle(r, 5.0f);
            g.setColour(CY.withAlpha(over ? 0.10f : 0.04f));
            g.fillPath(box);
            glowStroke(g, box, (bad[i] ? RED : CY).withAlpha(over ? 0.7f : 0.3f), 1.0f);
            dotText(g, lab[i], {r.getX() + 12.0f, r.getY() + 7.0f, r.getWidth() - 50.0f, 12.0f}, 10.0f, DIMT, juce::Justification::centredLeft);
            g.setColour(bad[i] ? RED : TXT);
            g.setFont(font(21.0f, true));
            g.drawFittedText(bad[i] ? val[i] + "  (not opened)" : val[i], juce::Rectangle<float>(r.getX() + 12.0f, r.getY() + 24.0f, r.getWidth() - 46.0f, 34.0f).toNearestInt(),
                             juce::Justification::centredLeft, 1, 0.8f);
            dotText(g, ">", {r.getRight() - 30.0f, r.getY(), 20.0f, r.getHeight()}, 14.0f, CY, juce::Justification::centred, over);
        }
        /* the audio */
        auto ar = rowBox(4);
        dotText(g, "AUDIO IN", {ar.getX() + 12.0f, ar.getY() + 7.0f, 200.0f, 12.0f}, 10.0f, DIMT, juce::Justification::centredLeft);
        bodyText(g, proc.isStandalone() ? juce::String("Options (top left) > Audio/MIDI Settings: your interface, input 1")
                                        : juce::String("This track's input: your interface, input 1"),
                 {ar.getX() + 12.0f, ar.getY() + 24.0f, ar.getWidth() - 20.0f, 44.0f}, 16.0f, TXT, 2);
        /* the level */
        const float ly = Y_TOP + 430.0f;
        dotText(g, "LEVEL", {X_L + 32.0f, ly, 120.0f, 14.0f}, 11.0f, DIMT, juce::Justification::centredLeft);
        const float db = proc.runner.levelDb.load();
        const juce::Rectangle<float> bar(X_L + 32.0f, ly + 24.0f, W_L - 64.0f, 22.0f);
        g.setColour(CY.withAlpha(0.06f));
        g.fillRoundedRectangle(bar, 4.0f);
        auto pos = [&](float d) { return bar.getX() + bar.getWidth() * juce::jlimit(0.0f, 1.0f, (d + 60.0f) / 60.0f); };
        g.setColour(CY.withAlpha(0.12f));
        g.fillRect(juce::Rectangle<float>(pos(-24.0f), bar.getY(), pos(-14.0f) - pos(-24.0f), bar.getHeight()));
        if (db > -99.0f) {
            const juce::Colour lc = db > -1.0f ? RED : (db >= -24.0f && db <= -14.0f ? CY : YEL);
            g.setColour(lc.withAlpha(0.9f));
            g.fillRoundedRectangle(juce::Rectangle<float>(bar.getX(), bar.getY() + 4.0f, pos(db) - bar.getX(), bar.getHeight() - 8.0f), 3.0f);
        }
        dotText(g, db > -99.0f ? juce::String((int)std::lround(db)) + " DB" : juce::String("- DB"), {bar.getX(), bar.getBottom() + 8.0f, bar.getWidth(), 14.0f}, 11.0f,
                CY, juce::Justification::centredRight);
        dotText(g, "BEST -24 TO -14", {bar.getX(), bar.getBottom() + 8.0f, bar.getWidth(), 14.0f}, 11.0f, DIMT, juce::Justification::centredLeft);
        /* the synth's own notes */
        const float ny = ly + 96.0f;
        dotText(g, "ON THE SYNTH", {X_L + 32.0f, ny, 200.0f, 14.0f}, 11.0f, DIMT, juce::Justification::centredLeft);
        const juce::String notes = juce::String(proc.device.notes).isNotEmpty() ? juce::String(proc.device.notes)
                                                                                  : juce::String("Load a basic (init) sound. Don't touch the synth while C0PYC4T plays it.");
        bodyText(g, notes, {X_L + 32.0f, ny + 22.0f, W_L - 60.0f, Y_TOP + H_BOX - ny - 40.0f}, 17.0f, TXT.withAlpha(0.85f), 12);
    }

    /* the step (right) */
    frame(g, {X_R, Y_TOP, W_R, H_BOX}, juce::String(step + 1) + " " + STEP_NAME[step], PU);
    const juce::Rectangle<float> head(X_R + 34.0f, Y_TOP + 40.0f, W_R - 68.0f, 44.0f), body(X_R + 34.0f, Y_TOP + 96.0f, W_R - 68.0f, 130.0f);
    const juce::Rectangle<float> result(X_R + 34.0f, Y_TOP + 240.0f, W_R - 68.0f, H_BOX - 400.0f);
    juce::String title, text, mainL;
    juce::Colour mainC = CY;
    bool mainOn = true;
    juce::String s2, s3;
    bool s2On = false, s3On = false;
    switch (step) {
    case 0:
        title = "Connect your synth";
        text = "Three things before the first note. Takes a minute.";
        mainL = "NEXT: LEVEL";
        break;
    case 1:
        title = "Set the level";
        text = "LEVEL CHECK plays one note. Turn your interface's gain until the bar sits in the lit band (-24 to -14 dB, aim for -18) and it says GOOD. Chords and drive get louder later, so leave room. Low? First turn the synth's own volume all the way up. It also measures the noise floor.";
        mainL = proc.checking.load() ? "LISTENING..." : "LEVEL CHECK";
        mainOn = !run;
        s2 = "NEXT";
        s2On = !run;
        break;
    case 2:
        title = "Check that every knob reaches the synth";
        text = "MAP CHECK plays a short note for each control C0PYC4T moves and listens whether it changes the sound. About a minute. "
               "Don't touch the synth meanwhile.";
        mainL = proc.mapping.load() ? "STOP" : "START MAP CHECK";
        mainC = proc.mapping.load() ? RED : CY;
        mainOn = !run || proc.mapping.load();
        s2 = mapGood ? "NEXT" : "SKIP";
        s2On = !run;
        break;
    case 3:
        title = proc.waiting() ? "Your turn" : (run ? "Recording" : "Record your synth");
        text = proc.waiting() ? juce::String("Do as it says below, then press GO.")
                              : proc.twinOn() ? juce::String("TWIN SCAN is the one run that brings everything: the untouched sound, every voice, every knob, real sounds. "
                                                             "It finds by itself where to look closer. Help it at the start, then leave it alone.")
                              : proc.matchOn() ? juce::String("SOUND MATCH records the synth as it really sounds: the INIT untouched, then real sounds, then a few knobs moving. "
                                                              "A short first impression; TWIN SCAN has all of it and every knob.")
                              : (proc.value("deep") > 0.5f
                                 ? juce::String("DEEP SCAN turns many knobs at once: pairs on a grid, hundreds of random patches, knobs moving. "
                                                "Do a normal recording first. Only knobs sent by MIDI, nothing by hand.")
                                 : juce::String("C0PYC4T plays your synth and records every step by itself. QUICK is enough for most synths. "
                                                "When it needs a knob turned by hand it stops and asks."));
        mainL = proc.waiting() ? "GO" : (run ? "RECORDING..." : "START RECORDING");
        mainOn = proc.waiting() || !run;
        if (run) {
            s2 = proc.runner.isPaused() ? "GO ON" : "PAUSE";
            s3 = "STOP";
            s2On = s3On = true;
        }
        break;
    default:
        title = recorded ? "Your package is ready" : "Nothing recorded yet";
        text = recorded ? juce::String("Send the ZIP file to the #synth-recordings channel on Discord. Thank you!")
                        : juce::String("Record your synth first (step 4).");
        mainL = "SHOW THE FILE";
        mainOn = proc.lastZip.existsAsFile();
        s2 = "DISCORD";
        s3 = "FOLDER";
        s2On = s3On = true;
        break;
    }
    g.setColour(TXT);
    g.setFont(font(34.0f, true));
    g.drawFittedText(title, head.toNearestInt(), juce::Justification::centredLeft, 1, 0.85f);
    bodyText(g, text, body, 20.0f, TXT.withAlpha(0.78f), 4);

    /* what came out */
    if (step == 0) {
        const char *num[3] = {"1", "2", "3"};
        const char *what[3] = {"MIDI", "AUDIO", "SOUND"};
        const juce::String how[3] = {"USB or a MIDI cable from your computer to the synth. Then MIDI OUT and the channel on the left.",
                                     proc.isStandalone() ? "The synth's output into your interface's input 1. Pick the interface under Options > Audio/MIDI Settings."
                                                         : "The synth's output into your interface's input 1, this track's input.",
                                     "Choose your synth on the left (not in the list: GENERIC CC). Load a basic sound on it and set it up as it says under ON THE SYNTH."};
        for (int i = 0; i < 3; ++i) {
            const juce::Rectangle<float> r(result.getX(), result.getY() - 70.0f + (float)i * 120.0f, result.getWidth(), 96.0f);
            juce::Path c;
            c.addEllipse(r.getX(), r.getY() + 4.0f, 52.0f, 52.0f);
            glowStroke(g, c, CY.withAlpha(0.8f), 1.4f);
            dotText(g, num[i], {r.getX(), r.getY() + 4.0f, 52.0f, 52.0f}, 22.0f, CY);
            dotText(g, what[i], {r.getX() + 76.0f, r.getY() + 4.0f, 300.0f, 22.0f}, 16.0f, CY, juce::Justification::centredLeft);
            bodyText(g, how[i], {r.getX() + 76.0f, r.getY() + 34.0f, r.getWidth() - 80.0f, 60.0f}, 19.0f, TXT.withAlpha(0.85f), 2);
        }
    } else if (step == 1) {
        scope(g, proc, result.withTrimmedTop(result.getHeight() - 170.0f), levelGood ? CY : YEL);
        {
            /* the level, large: the bar and its number, the lit band where it should sit */
            const float db = proc.runner.levelDb.load();
            const juce::Rectangle<float> bar(result.getX(), result.getY() - 40.0f, result.getWidth() - 220.0f, 40.0f);
            auto pos = [&](float d) { return bar.getX() + bar.getWidth() * juce::jlimit(0.0f, 1.0f, (d + 60.0f) / 60.0f); };
            g.setColour(CY.withAlpha(0.06f));
            g.fillRoundedRectangle(bar, 5.0f);
            g.setColour(CY.withAlpha(0.14f));
            g.fillRect(juce::Rectangle<float>(pos(-24.0f), bar.getY(), pos(-14.0f) - pos(-24.0f), bar.getHeight()));
            const juce::Colour lc = db > -1.0f ? RED : (db >= -24.0f && db <= -14.0f ? CY : YEL);
            if (db > -99.0f) {
                g.setColour(lc.withAlpha(0.9f));
                g.fillRoundedRectangle(juce::Rectangle<float>(bar.getX(), bar.getY() + 6.0f, pos(db) - bar.getX(), bar.getHeight() - 12.0f), 4.0f);
            }
            for (int d : {-48, -36, -24, -12, -6, 0})
                dotText(g, juce::String(d), {pos((float)d) - 20.0f, bar.getBottom() + 6.0f, 40.0f, 14.0f}, 10.0f, DIMT);
            dotText(g, db > -99.0f ? juce::String((int)std::lround(db)) + " DB" : juce::String("- DB"), {bar.getRight() + 20.0f, bar.getY() - 4.0f, 200.0f, 48.0f}, 34.0f,
                    db > -99.0f ? lc : DIMT, juce::Justification::centredRight);
        }
        if (levelLine.isNotEmpty()) {
            const auto c = levelGood ? CY : YEL;
            dotText(g, levelGood ? "GOOD" : "NOT YET", {result.getX(), result.getY() + 40.0f, 300.0f, 30.0f}, 24.0f, c, juce::Justification::centredLeft);
            bodyText(g, levelLine.fromFirstOccurrenceOf("LEVEL CHECK: ", false, false), result.withTrimmedTop(86.0f).withHeight(90.0f), 20.0f, TXT, 3);
        }
    } else if (step == 2) {
        if (proc.mapping.load()) {
            const int i = proc.runner.stepIndex.load(), n = juce::jmax(1, proc.runner.stepsTotal.load());
            const float f = ((float)i + proc.runner.stepProgress.load()) / (float)n;
            g.setColour(CY.withAlpha(0.08f));
            g.fillRoundedRectangle(result.withHeight(16.0f), 4.0f);
            g.setColour(CY.withAlpha(0.9f));
            g.fillRoundedRectangle(result.withHeight(16.0f).withWidth(result.getWidth() * juce::jlimit(0.0f, 1.0f, f)), 4.0f);
            const auto &plan = proc.runner.plan();
            if (i >= 0 && i < (int)plan.size())
                dotText(g, juce::String(plan[(size_t)i].name), {result.getX(), result.getY() + 32.0f, result.getWidth(), 20.0f}, 14.0f, CY, juce::Justification::centredLeft);
            scope(g, proc, result.withTrimmedTop(result.getHeight() - 170.0f), CY);
        } else if (mapLines.isNotEmpty()) {
            dotText(g, mapGood ? "ALL GOOD" : juce::String(proc.mapBad.load()) + " TO LOOK AT", {result.getX(), result.getY(), 500.0f, 30.0f}, 24.0f, mapGood ? CY : YEL,
                    juce::Justification::centredLeft);
            juce::StringArray ls;
            ls.addLines(mapLines.fromFirstOccurrenceOf("\n\n", false, false));
            ls.removeEmptyStrings();
            /* the ones to look at first, then the good ones, two columns */
            juce::StringArray badL, okL;
            for (auto &l : ls)
                (l.startsWith("OK") ? okL : badL).add(l);
            float y = result.getY() + 46.0f;
            g.setFont(font(17.0f, false));
            for (auto &l : badL) {
                if (y > result.getBottom() - 24.0f)
                    break;
                g.setColour(l.startsWith("SILENT") ? RED : YEL);
                const int lines = 2;
                g.drawFittedText(l.trim(), juce::Rectangle<float>(result.getX(), y, result.getWidth(), 24.0f * lines).toNearestInt(), juce::Justification::topLeft, lines, 0.9f);
                y += 48.0f;
            }
            float x = result.getX();
            const float cw = result.getWidth() / 3.0f;
            int k = 0;
            for (auto &l : okL) {
                if (y > result.getBottom() - 22.0f)
                    break;
                dotText(g, "OK " + l.substring(2).trim().upToFirstOccurrenceOf(":", false, false), {x + cw * (float)(k % 3), y, cw - 10.0f, 18.0f}, 12.0f, CY,
                        juce::Justification::centredLeft);
                if (++k % 3 == 0)
                    y += 26.0f;
            }
        }
    } else if (step == 3) {
        if (!run) {
            const bool deepOk = cc::groupNeeds(proc.device, cc::G_DEEP).empty(), twinOk = proc.twinPossible();
            const bool deep = proc.value("deep") > 0.5f, twin = proc.twinOn();
            const int cur = twin ? 5 : proc.matchOn() ? 0 : deep ? 4 : 1 + (int)proc.value("detail");
            const juce::String dn[9] = {"SOUND MATCH", "QUICK", "NORMAL", "FINE", "DEEP SCAN", "TWIN SCAN", "SHORT", "NORMAL", "LONG"};
            const juce::String dd[9] = {proc.device.isDrum() ? "synths only" : "real sounds, 8 min", "single knobs, short", "single knobs, more", "single knobs, long",
                                        deepOk ? "knobs together" : "needs knobs by MIDI",
                                        twinOk ? "everything in one run - start here" : proc.device.isDrum() ? "synths only" : !proc.device.machines.empty() ? "not for machines: SOUND MATCH, then DEEP SCAN" : "needs knobs by MIDI",
                                        "", "", ""};
            for (int i = 0; i < 9; ++i) {
                if (i >= 6 && !twin)
                    continue;
                const auto r = detailBox(i);
                const bool on = i == cur || (twin && i == 6 + (int)proc.value("detail")), over = hov.what == H_DETAIL && hov.a == i, off = i == 5 && !twinOk;
                juce::Path box;
                box.addRoundedRectangle(r, 5.0f);
                g.setColour((on ? PU : CY).withAlpha(on ? 0.18f : (over ? 0.08f : 0.03f)));
                g.fillPath(box);
                glowStroke(g, box, on ? PU : CY.withAlpha(over ? 0.6f : 0.3f), on ? 1.6f : 1.0f);
                if (i >= 6) {
                    dotText(g, dn[i], r.reduced(6.0f, 0.0f), 15.0f, on ? PU.brighter(0.4f) : CY, juce::Justification::centred, true);
                    continue;
                }
                const bool big = i == 5;
                dotText(g, dn[i], {r.getX() + 16.0f, r.getY() + (big ? 18.0f : 12.0f), r.getWidth() - 32.0f, big ? 30.0f : 24.0f}, big ? 26.0f : 17.0f,
                        on ? PU.brighter(0.4f) : off ? DIMT : CY, juce::Justification::centredLeft, !off);
                bodyText(g, dd[i], {r.getX() + 16.0f, r.getY() + (big ? 60.0f : 42.0f), r.getWidth() - 24.0f, 30.0f}, big ? 18.0f : 16.0f, DIMT, 1);
            }
            dotText(g, "OR ONE PART OF IT", {result.getX(), detailBox(0).getY() - 30.0f, 400.0f, 16.0f}, 12.0f, DIMT, juce::Justification::centredLeft);
            dotText(g, (twin ? juce::String("ABOUT ") : juce::String(proc.planSteps) + " STEPS, ABOUT ") + juce::String(juce::jmax(1, (int)std::lround(proc.planSeconds / 60.0))) + " MIN",
                    {result.getX(), detailBox(0).getBottom() + 20.0f, result.getWidth(), 20.0f}, 14.0f, CY, juce::Justification::centredLeft);
        } else {
            const int i = proc.runner.stepIndex.load(), n = juce::jmax(1, proc.runner.stepsTotal.load());
            const float f = ((float)i + proc.runner.stepProgress.load()) / (float)n;
            g.setColour(CY.withAlpha(0.08f));
            g.fillRoundedRectangle(result.withHeight(16.0f), 4.0f);
            g.setColour(CY.withAlpha(0.9f));
            g.fillRoundedRectangle(result.withHeight(16.0f).withWidth(result.getWidth() * juce::jlimit(0.0f, 1.0f, f)), 4.0f);
            const auto &plan = proc.runner.plan();
            if (!proc.waiting())
                scope(g, proc, result.withTrimmedTop(result.getHeight() - 170.0f), CY);
            dotText(g, juce::String(juce::jmin(i + 1, n)) + " / " + juce::String(n), {result.getX(), result.getY() + 30.0f, 300.0f, 22.0f}, 16.0f, CY,
                    juce::Justification::centredLeft);
            if (proc.session != nullptr && proc.session->twin) {
                /* (what it is at, and whether somebody has to stay) */
                bool hands = false;
                double left = proc.twinAhead;
                for (size_t q = (size_t)juce::jmax(0, i); q < plan.size(); ++q)
                    hands = hands || (plan[q].manual && ((int)q > i || proc.waiting()));
                left += cc::estimateSeconds({plan.begin() + juce::jlimit(0, (int)plan.size(), i + 1), plan.end()}, proc.timing());
                dotText(g, proc.twinLine, {result.getX() + 310.0f, result.getY() + 30.0f, result.getWidth() - 310.0f, 22.0f}, 16.0f, PU.brighter(0.4f), juce::Justification::centredRight);
                if (!proc.waiting() && !proc.runner.isPaused())
                    bodyText(g, "About " + juce::String(juce::jmax(1, (int)std::lround(left / 60.0))) + " min left. " + (hands ? "Stay near: it needs you again." : "It runs alone now: leave the synth alone."),
                             {result.getX(), result.getY() + 100.0f, result.getWidth(), 30.0f}, 19.0f, TXT.withAlpha(0.8f), 1);
            }
            if (i >= 0 && i < (int)plan.size()) {
                dotText(g, juce::String(plan[(size_t)i].name), {result.getX(), result.getY() + 64.0f, result.getWidth(), 22.0f}, 16.0f, CY, juce::Justification::centredLeft);
                if (proc.runner.clipStop()) {
                    g.setColour(RED.withAlpha(blink ? 1.0f : 0.7f));
                    g.setFont(font(26.0f, true));
                    g.drawFittedText("CLIPPING. Paused. Turn the input gain down a little (about 6 dB), then GO ON.",
                                     result.withTrimmedTop(110.0f).withHeight(120.0f).toNearestInt(), juce::Justification::topLeft, 3, 0.9f);
                } else if (proc.runner.wentQuiet()) {
                    g.setColour(YEL.withAlpha(blink ? 1.0f : 0.7f));
                    g.setFont(font(26.0f, true));
                    g.drawFittedText("NO SOUND FROM THE SYNTH. Paused. Check it (volume, cables), press a key on it, then GO ON.",
                                     result.withTrimmedTop(110.0f).withHeight(120.0f).toNearestInt(), juce::Justification::topLeft, 3, 0.9f);
                } else if (proc.soundChanged.load()) {
                    g.setColour(YEL.withAlpha(blink ? 1.0f : 0.7f));
                    g.setFont(font(24.0f, true));
                    g.drawFittedText("THE SAME NOTE CAME BACK DIFFERENT. Paused. A knob moved, or a wrong knob LEARNED? STOP and MAP CHECK, or GO ON.",
                                     result.withTrimmedTop(110.0f).withHeight(120.0f).toNearestInt(), juce::Justification::topLeft, 3, 0.9f);
                } else if (proc.waiting()) {
                    g.setColour(PU.withAlpha(blink ? 1.0f : 0.7f));
                    g.setFont(font(30.0f, true));
                    g.drawFittedText(juce::String(plan[(size_t)i].prompt), result.withTrimmedTop(110.0f).withHeight(120.0f).toNearestInt(), juce::Justification::topLeft, 3,
                                     0.9f);
                }
            }
        }
    } else if (step == 4 && recorded) {
        dotText(g, proc.lastZip.getFileName(), {result.getX(), result.getY(), result.getWidth(), 24.0f}, 16.0f, CY, juce::Justification::centredLeft);
    }

    /* the buttons */
    const bool pulse = mainOn && ((step == 3 && proc.waiting()) || (step == 1 && !levelGood && !run) || (step == 2 && !mapLines.isNotEmpty() && !run));
    button(g, mainBox(), mainL, mainC.withMultipliedAlpha(pulse && !blink ? 0.75f : 1.0f), true, hov.what == H_MAIN, mainOn, 22.0f);
    if (s2.isNotEmpty())
        button(g, smallBox(0), s2, CY, false, hov.what == H_SECOND, s2On, 15.0f);
    if (s3.isNotEmpty())
        button(g, smallBox(1), s3, s3 == "STOP" ? RED : CY, false, hov.what == H_THIRD, s3On, 15.0f);
}
} // namespace cui
