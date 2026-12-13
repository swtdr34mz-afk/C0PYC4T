/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
#include "Dialog.h"
#include "Panel.h"
#include "BinaryData.h"
#include <cmath>

using dfui::renderKnob;
using dfui::renderRectButton;
using dfui::shadowMargin;

namespace cui
{
/* The fonts: held while a window is open, let go with the last one - never in statics (FL Studio hung on closing,
 * waiting on the system's font service, when they lived until the library was unloaded). */
Shared::Shared()
    : semi(juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize)),
      bold(juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansBold_ttf, BinaryData::FiraSansBold_ttfSize)),
      cond(juce::Typeface::createSystemTypefaceFor(BinaryData::BarlowCondensedBold_ttf, BinaryData::BarlowCondensedBold_ttfSize))
{
}

juce::Font font(float size, bool bold)
{
    juce::SharedResourcePointer<Shared> sh;
    return juce::Font(juce::FontOptions(bold ? sh->bold : sh->semi).withHeight(size));
}
juce::Font lcdFont(float size)
{
    juce::SharedResourcePointer<Shared> sh;
    return juce::Font(juce::FontOptions(sh->cond).withHeight(size));
}

juce::Colour col::series(int i)
{
    static const juce::uint32 c[8] = {0xffffb24a, 0xff57d0c7, 0xffef7f6c, 0xffc6b3ff, 0xff9fd36b, 0xfff0d36b, 0xff6fb2ff, 0xffff8fcf};
    return juce::Colour(c[(i % 8 + 8) % 8]);
}

namespace
{
constexpr float KNOB_ARC = 2.618f;   /* +-150 degrees */
/* the print's size, all in one place: at the window's first size on a laptop the smallest legends still come out at
 * about 9 - 10 pixels (Prophet-5-like readability) */
constexpr float PRINT = 1.14f;
/* the layout (panel units) */
constexpr float SX0 = 50.0f, SX1 = 620.0f, MX0 = 640.0f, MX1 = 1010.0f, RX0 = 1030.0f, RX1 = 1550.0f;
constexpr float TOP = 30.0f, BOT = 892.0f, TESTS_BOT = 560.0f, INPUT_TOP = 580.0f;
constexpr float ROW0 = 200.0f, ROWH = 40.5f;
constexpr float TG_X[2] = {676.0f, 846.0f};
constexpr float TG_Y[5] = {92.0f, 164.0f, 236.0f, 308.0f, 380.0f};
float rowY(int r) { return ROW0 + ROWH * (float)r; }
float physScale(juce::Graphics &g) { return g.getInternalContext().getPhysicalPixelScaleFactor(); }

void text(juce::Graphics &g, const juce::String &s, float cx, float cy, float size, juce::Colour c, bool bold = true, float w = 160.0f,
          juce::Justification j = juce::Justification::centred)
{
    size *= PRINT;
    g.setColour(c);
    g.setFont(font(size, bold));
    float x = j.testFlags(juce::Justification::left) ? cx : (j.testFlags(juce::Justification::right) ? cx - w : cx - w * 0.5f);
    auto r = juce::Rectangle<float>(x, cy - size, w, size * 2.0f);
    g.drawFittedText(s, r.toNearestInt(), j, 1, 0.8f);
}

void openHostMenu(juce::Component &c, juce::RangedAudioParameter *p)
{
    if (auto *ed = c.findParentComponentOfClass<juce::AudioProcessorEditor>())
        if (auto *ctx = ed->getHostContext())
            if (auto menu = ctx->getContextMenuForParameter(p))
                menu->showNativeMenu(ed->getMouseXYRelative());
}

juce::String drumRowName(const cc::Device &d, int r) { return r < (int)d.drums.size() ? juce::String(d.drums[(size_t)r].name) : juce::String(); }

juce::String controlText(const cc::Device &d, int r)
{
    if (d.isDrum()) {
        if (r >= (int)d.drums.size())
            return {};
        const auto &v = d.drums[(size_t)r];
        juce::StringArray k;
        for (auto &p : v.params)
            k.add(juce::String(p.name) + (p.ctl.kind == cc::K_MANUAL ? "" : " (" + juce::String(cc::kindName(p.ctl.kind)) + " " + juce::String(p.ctl.number) + ")"));
        return "NOTE " + juce::String(v.note) + "   " + (k.isEmpty() ? juce::String("NO KNOBS") : k.joinIntoString(", "));
    }
    const auto &c = d.ctl[(size_t)r];
    switch (c.kind) {
    case cc::K_CC: return "CC " + juce::String(c.number) + (r == cc::R_WAVE && !d.waves.empty() ? "  " + juce::String((int)d.waves.size()) + " WAVES" : juce::String());
    case cc::K_NRPN:
        return "NRPN " + juce::String(c.number) + "   " + juce::String(c.lo) + " - " + juce::String(c.hi) +
               (r == cc::R_WAVE && !d.waves.empty() ? "   " + juce::String((int)d.waves.size()) + " WAVES" : juce::String());
    case cc::K_MANUAL: return "BY HAND";
    default: return juce::String::fromUTF8("\xe2\x80\x94   NOT ON THIS SYNTH");
    }
}

juce::String baseText(const cc::Device &d, int r)
{
    if (d.isDrum())
        return r < (int)d.drums.size() ? juce::MidiMessage::getMidiNoteName(d.drums[(size_t)r].note, true, true, 3) : juce::String();
    const auto &c = d.ctl[(size_t)r];
    if (!c.used())
        return juce::String::fromUTF8("\xe2\x80\x94");
    if (r == cc::R_WAVE && !d.waves.empty())
        return juce::String(d.waves[(size_t)juce::jlimit(0, (int)d.waves.size() - 1, (int)std::lround(c.base))].name);
    if (c.bipolar)
        return juce::String((int)std::lround((c.base - 0.5f) * 200.0f)) + " %";
    return juce::String((int)std::lround(c.base * 100.0f)) + " %";
}

juce::String minutes(double s)
{
    if (s < 90.0)
        return juce::String((int)std::lround(s)) + " S";
    return juce::String((int)std::lround(s / 60.0)) + " MIN";
}
} // namespace

/* ========================================================================================= Knob === */
struct Panel::Knob : juce::Component
{
    juce::RangedAudioParameter *param;
    std::unique_ptr<juce::ParameterAttachment> att;
    float d;
    dfui::KnobStyle style;
    uint32_t seed;
    float value = 0.0f, dragStart = 0.0f;
    int dragY = 0;
    juce::Image cache;
    float cacheAngle = -100.0f, cacheScale = 0.0f;
    std::function<void()> touched;

    Knob(juce::RangedAudioParameter *p, float cx, float cy, float dia, dfui::KnobStyle st, uint32_t sd) : param(p), d(dia), style(st), seed(sd)
    {
        float m = shadowMargin(d);
        setBounds(juce::Rectangle<float>(cx - d * 0.5f - m, cy - d * 0.5f - m, d + 2 * m, d + 2 * m).getSmallestIntegerContainer());
        att = std::make_unique<juce::ParameterAttachment>(*param, [this](float v) {
            value = param->convertTo0to1(v);
            repaint();
        });
        att->sendInitialUpdate();
    }
    float angle() const { return (value * 2.0f - 1.0f) * KNOB_ARC; }
    void paint(juce::Graphics &g) override
    {
        const float density = physScale(g);
        float a = angle();
        if (dfui::stale(cache, cacheScale, density) || std::fabs(a - cacheAngle) > 0.004f) {
            const float sc = dfui::madeAt(cache, cacheScale, density);
            cache = renderKnob(d, style, seed, sc, a);
            cacheAngle = a;
            cacheScale = sc;
        }
        float m = shadowMargin(d);
        g.drawImage(cache, juce::Rectangle<float>(0, 0, d + 2 * m, d + 2 * m).withCentre(getLocalBounds().toFloat().getCentre()));
    }
    bool hitTest(int x, int y) override { return getLocalBounds().toFloat().getCentre().getDistanceFrom({(float)x, (float)y}) < d * 0.6f; }
    void show()
    {
        if (touched)
            touched();
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (e.mods.isPopupMenu()) {
            openHostMenu(*this, param);
            return;
        }
        dragStart = value;
        dragY = e.getScreenY();
        att->beginGesture();
        show();
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (e.mods.isPopupMenu())
            return;
        float range = e.mods.isShiftDown() ? 900.0f : 220.0f;
        float v = juce::jlimit(0.0f, 1.0f, dragStart + (float)(dragY - e.getScreenY()) / range);
        att->setValueAsPartOfGesture(param->convertFrom0to1(v));
        show();
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!e.mods.isPopupMenu())
            att->endGesture();
    }
    void mouseDoubleClick(const juce::MouseEvent &e) override
    {
        if (!e.mods.isPopupMenu()) {
            att->setValueAsCompleteGesture(param->convertFrom0to1(param->getDefaultValue()));
            show();
        }
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        const int steps = param->getNumSteps();
        float step = steps > 1 && steps < 200 ? 1.0f / (float)(steps - 1) : 0.02f;
        float v = juce::jlimit(0.0f, 1.0f, value + (w.deltaY > 0 ? step : -step) * (steps > 1 && steps < 200 ? 1.0f : std::fabs(w.deltaY) * 5.0f));
        att->setValueAsCompleteGesture(param->convertFrom0to1(v));
        show();
    }
};

/* ======================================================================================= Switch === */
/* a bat-handle toggle (Render.h's traced chrome switch): a click on its upper or lower half moves it there */
struct Panel::Switch : juce::Component
{
    juce::RangedAudioParameter *param;
    std::unique_ptr<juce::ParameterAttachment> att;
    int n, pos = 0;
    uint32_t seed;
    bool invert;
    float shownScale = 0.0f;
    juce::SharedResourcePointer<Shared> shared;
    static constexpr float SIZE = 1.15f;
    Switch(juce::RangedAudioParameter *p, int positions, float cx, float cy, uint32_t sd)
        : param(p), n(positions), seed(sd), invert(dynamic_cast<juce::AudioParameterBool *>(p) != nullptr)
    {
        setBounds(juce::Rectangle<float>(cx - 24.0f, cy - 32.0f, 48.0f, 64.0f).getSmallestIntegerContainer());
        att = std::make_unique<juce::ParameterAttachment>(*param, [this](float v) {
            pos = juce::jlimit(0, n - 1, (int)std::lround(param->convertTo0to1(v) * (float)(n - 1)));
            if (invert)
                pos = n - 1 - pos;
            repaint();
        });
        att->sendInitialUpdate();
    }
    void paint(juce::Graphics &g) override
    {
        const float want = dfui::bucket(juce::jmin(7.2f, physScale(g) * SIZE));
        if (shownScale <= 0.0f || !dfui::inMotion())
            shownScale = want;
        auto &img = picture(shownScale, pos, n, (int)(seed % 3u));
        auto c = getLocalBounds().toFloat().getCentre();
        g.drawImage(img, juce::Rectangle<float>(40.0f * SIZE, 54.0f * SIZE).withCentre(c.translated(0.0f, 5.0f * SIZE)));
    }
    const juce::Image &picture(float sc, int position, int positions, int variant)
    {
        auto &cache = shared->toggles;
        auto key = std::make_tuple((int)std::lround(sc * 20.0f), position, positions, variant);
        auto it = cache.find(key);
        if (it == cache.end())
            it = cache.emplace(key, dfui::renderToggle(sc, position, positions, variant, col::COAT)).first;
        return it->second;
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (e.mods.isPopupMenu()) {
            openHostMenu(*this, param);
            return;
        }
        float y = e.position.y / (float)getHeight();
        int want = n == 3 ? (y < 0.38f ? 0 : (y > 0.62f ? 2 : 1)) : (y < 0.5f ? 0 : 1);
        if (want == pos && n == 2)
            want = 1 - pos;
        const int v = invert ? n - 1 - want : want;
        att->setValueAsCompleteGesture(param->convertFrom0to1((float)v / (float)(n - 1)));
    }
};

/* ====================================================================================== Buttons === */
/* a rubber button, lit through by its LED colour */
struct Panel::Btn : juce::Component
{
    float w, h;
    uint32_t seed;
    juce::Colour ledColour = col::AMBER;
    std::function<float()> lit;
    std::function<void()> onDown;
    std::function<bool()> enabled;
    juce::String legend;
    juce::Image cache;
    float cacheLit = -1.0f, cacheScale = 0.0f, litNow = 0.0f;
    bool on = true;
    Btn(float cx, float cy, float bw, float bh, uint32_t sd) : w(bw), h(bh), seed(sd)
    {
        float m = shadowMargin(h) + h * 0.35f;
        setBounds(juce::Rectangle<float>(cx - w * 0.5f - m, cy - h * 0.5f - m, w + 2 * m, h + 2 * m).getSmallestIntegerContainer());
    }
    void paint(juce::Graphics &g) override
    {
        const float density = physScale(g);
        float l = std::round(litNow * 10.0f) / 10.0f;
        if (dfui::stale(cache, cacheScale, density) || l != cacheLit) {
            const float sc = dfui::madeAt(cache, cacheScale, density);
            cache = renderRectButton(w, h, seed, sc, ledColour, l * 0.85f, true);
            cacheLit = l;
            cacheScale = sc;
        }
        auto ctr = getLocalBounds().toFloat().getCentre();
        g.drawImage(cache, juce::Rectangle<float>((float)cache.getWidth() / cacheScale, (float)cache.getHeight() / cacheScale).withCentre(ctr));
        if (legend.isNotEmpty()) {
            g.setFont(font(juce::jmin(h * 0.5f, 15.0f), true));
            g.setColour(litNow > 0.3f ? juce::Colour(0xff1a1510).withAlpha(0.85f) : col::PRINT.withAlpha(on ? 0.85f : 0.35f));
            g.drawFittedText(legend, juce::Rectangle<float>(w - 6.0f, h).withCentre(ctr.translated(0.0f, -0.3f)).toNearestInt(), juce::Justification::centred, 1, 0.8f);
        }
    }
    bool hitTest(int x, int y) override
    {
        auto c = getLocalBounds().toFloat().getCentre();
        return std::fabs((float)x - c.x) < w * 0.6f && std::fabs((float)y - c.y) < h * 0.75f;
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (e.mods.isPopupMenu())
            return;
        if (onDown)
            onDown();
    }
    void update()
    {
        float l = lit ? lit() : 0.0f;
        bool o = enabled ? enabled() : true;
        if (std::fabs(l - litNow) > 0.05f || o != on) {
            litNow = l;
            on = o;
            repaint();
        }
    }
};

/* ========================================================================================== LEDs === */
struct Panel::Led : juce::Component
{
    std::function<float()> level;
    juce::Colour c;
    std::function<juce::Colour()> colour;
    float shown = 0.0f, size;
    Led(float cx, float cy, juce::Colour colour0, float d = 6.0f) : c(colour0), size(d)
    {
        setBounds((int)(cx - d * 2.0f), (int)(cy - d * 2.0f), (int)(d * 4.0f), (int)(d * 4.0f));
        setInterceptsMouseClicks(false, false);
    }
    void paint(juce::Graphics &g) override
    {
        auto ctr = getLocalBounds().toFloat().getCentre();
        auto r = juce::Rectangle<float>(size, size).withCentre(ctr);
        g.setColour(juce::Colour(0xff120707));
        g.fillEllipse(r.expanded(size * 0.25f));
        if (shown > 0.02f) {
            g.setColour(c.withAlpha(0.22f * shown));
            g.fillEllipse(r.expanded(size * 0.9f));
        }
        g.setColour(c.withMultipliedBrightness(0.22f).interpolatedWith(c, shown));
        g.fillEllipse(r);
        g.setColour(juce::Colours::white.withAlpha(0.2f + 0.5f * shown));
        g.fillEllipse(juce::Rectangle<float>(size * 0.3f, size * 0.24f).withCentre(ctr.translated(-size * 0.2f, -size * 0.22f)));
    }
    void update()
    {
        float l = level ? juce::jlimit(0.0f, 1.0f, level()) : 0.0f;
        auto nc = colour ? colour() : c;
        if (std::fabs(l - shown) > 0.03f || nc != c) {
            shown = l;
            c = nc;
            repaint();
        }
    }
};

/* ======================================================================================= Displays === */
/* a small LCD behind smoked glass: amber, condensed type, one or two lines; a bar under the text if asked */
struct Panel::Lcd : juce::Component
{
    std::function<juce::String()> line1, line2;
    std::function<float()> bar;
    std::function<void(const juce::MouseEvent &)> click;
    std::function<void(int)> wheel;
    std::function<bool()> active;
    std::function<juce::Colour()> colour;
    juce::String s1, s2;
    float b = -1.0f;
    bool on = true;
    juce::Colour c = col::AMBER;
    float size1 = 17.0f, size2 = 15.0f;
    juce::Justification just = juce::Justification::centredLeft;
    juce::Image glass;
    float glassScale = 0.0f;
    uint32_t seed;
    Lcd(juce::Rectangle<float> r, uint32_t sd) : seed(sd) { setBounds(r.getSmallestIntegerContainer()); }
    void paint(juce::Graphics &g) override
    {
        auto bnd = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff080404));
        g.fillRoundedRectangle(bnd, 3.0f);
        auto win = bnd.reduced(2.5f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff17110c), win.getX(), win.getY(), juce::Colour(0xff0a0705), win.getX(), win.getBottom(), false));
        g.fillRoundedRectangle(win, 2.0f);
        auto in = win.reduced(7.0f, 2.0f);
        const bool two = line2 || bar;
        auto r1 = two ? in.removeFromTop(in.getHeight() * 0.5f) : in;
        const float dimA = on ? 1.0f : 0.38f;
        auto drawLine = [&](const juce::String &s, juce::Rectangle<float> r, float sz) {
            g.setFont(lcdFont(sz));
            g.setColour(c.withAlpha(0.22f * dimA));
            g.drawFittedText(s, r.translated(0.0f, 0.6f).toNearestInt(), just, 1, 0.75f);
            g.setColour(c.withAlpha(dimA));
            g.drawFittedText(s, r.toNearestInt(), just, 1, 0.75f);
        };
        drawLine(s1, r1, size1);
        if (two) {
            auto r2 = in;
            if (b >= 0.0f) {
                if (s2.isNotEmpty()) {
                    auto tr = r2.removeFromRight(juce::jmin(150.0f, r2.getWidth() * 0.4f));
                    auto keep = just;
                    just = juce::Justification::centredRight;
                    drawLine(s2, tr, size2);
                    just = keep;
                }
                auto barR = r2.reduced(0.0f, r2.getHeight() * 0.28f).withTrimmedRight(8.0f);
                g.setColour(col::AMBER_DIM);
                g.fillRect(barR);
                const int segs = juce::jmax(8, (int)(barR.getWidth() / 4.0f));
                const float sw = barR.getWidth() / (float)segs;
                for (int i = 0; i < segs; ++i)
                    if ((float)(i + 1) / (float)segs <= b + 0.5f / (float)segs) {
                        g.setColour(c.withMultipliedAlpha(dimA));
                        g.fillRect(barR.getX() + sw * (float)i + 0.6f, barR.getY(), sw - 1.2f, barR.getHeight());
                    }
            } else
                drawLine(s2, r2, size2);
        }
        const float density = physScale(g);
        if (dfui::stale(glass, glassScale, density)) {
            glassScale = dfui::bucket(density);
            glass = dfui::renderGlass(win.getWidth(), win.getHeight(), glassScale, seed);
        }
        g.drawImage(glass, win);
        g.setColour(juce::Colours::white.withAlpha(0.07f));
        g.drawLine(win.getX() + 2.0f, win.getY() + 0.8f, win.getRight() - 2.0f, win.getY() + 0.8f, 0.8f);
    }
    void update()
    {
        auto a = line1 ? line1() : juce::String();
        auto d = line2 ? line2() : juce::String();
        float nb = bar ? juce::jlimit(0.0f, 1.0f, bar()) : -1.0f;
        bool o = active ? active() : true;
        auto nc = colour ? colour() : col::AMBER;
        if (a != s1 || d != s2 || o != on || nc != c || std::fabs(nb - b) > 0.002f) {
            s1 = a, s2 = d, b = nb, on = o, c = nc;
            repaint();
        }
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (click)
            click(e);
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        if (wheel)
            wheel(w.deltaY > 0 ? 1 : -1);
    }
};

/* a strip of masking tape with the synth's name in marker, as people label their gear (a click: rename it) */
struct Panel::Tape : juce::Component
{
    std::function<juce::String()> name;
    std::function<void()> click;
    juce::String shown;
    uint32_t seed;
    float rot;
    Tape(juce::Rectangle<float> r, uint32_t sd) : seed(sd)
    {
        setBounds(r.expanded(4.0f).getSmallestIntegerContainer());
        rot = dfui::jitter(seed, 5) * 0.02f;
    }
    void paint(juce::Graphics &g) override
    {
        auto b = getLocalBounds().toFloat().reduced(4.0f);
        g.addTransform(juce::AffineTransform::rotation(rot, b.getCentreX(), b.getCentreY()));
        juce::Path p;
        const float x0 = b.getX(), x1 = b.getRight(), y0 = b.getY(), y1 = b.getBottom();
        p.startNewSubPath(x0, y0);
        p.lineTo(x1, y0);
        for (int i = 1; i <= 8; ++i)
            p.lineTo(x1 + (i % 2 ? -2.2f : 0.4f) + dfui::jitter(seed, i) * 0.8f, y0 + (y1 - y0) * (float)i / 8.0f);
        p.lineTo(x0, y1);
        for (int i = 7; i >= 1; --i)
            p.lineTo(x0 + (i % 2 ? 2.2f : -0.4f) + dfui::jitter(seed, 20 + i) * 0.8f, y0 + (y1 - y0) * (float)i / 8.0f);
        p.closeSubPath();
        g.setColour(juce::Colours::black.withAlpha(0.3f));
        g.fillPath(p, juce::AffineTransform::translation(0.8f, 1.3f));
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe4d9b8), x0, y0, juce::Colour(0xffd2c49c), x0, y1, false));
        g.fillPath(p);
        juce::Random rnd((juce::int64)seed);
        for (int i = 0; i < 40; ++i) {
            float x = x0 + rnd.nextFloat() * (x1 - x0);
            g.setColour(juce::Colour(0xff8a7a55).withAlpha(0.06f + 0.06f * rnd.nextFloat()));
            g.drawLine(x, y0 + 1.0f, x + rnd.nextFloat() * 1.5f - 0.75f, y1 - 1.0f, 0.5f);
        }
        g.setColour(juce::Colour(0xff6f6046).withAlpha(0.12f));
        g.fillEllipse(x0 + (x1 - x0) * (0.25f + 0.5f * rnd.nextFloat()), y0 + 3.0f, 30.0f, 13.0f);
        g.setColour(juce::Colour(0xff1d1c22).withAlpha(0.92f));
        g.setFont(lcdFont(23.0f).withExtraKerningFactor(0.02f));
        g.drawFittedText(shown, b.reduced(10.0f, 1.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }
    void update()
    {
        auto s = name ? name() : juce::String();
        if (s != shown) {
            shown = s;
            repaint();
        }
    }
    void mouseDown(const juce::MouseEvent &) override
    {
        if (click)
            click();
    }
};

/* the input's level: 24 LEDs from -60 to 0 dB, green - amber - red; the target (-18 .. -6 dB) a bracket above */
struct Panel::Meter : juce::Component
{
    std::function<float()> db;
    float shown = -100.0f, held = -100.0f;
    juce::uint32 heldAt = 0;
    Meter(juce::Rectangle<float> r)
    {
        setBounds(r.getSmallestIntegerContainer());
        setInterceptsMouseClicks(false, false);
    }
    static float pos(float d) { return juce::jlimit(0.0f, 1.0f, (d + 60.0f) / 60.0f); }
    void paint(juce::Graphics &g) override
    {
        auto row = getLocalBounds().toFloat();
        const int n = 24;
        const float w = row.getWidth() / (float)n;
        for (int i = 0; i < n; ++i) {
            auto r = juce::Rectangle<float>(row.getX() + w * (float)i + 1.5f, row.getY() + 3.0f, w - 3.0f, row.getHeight() - 6.0f);
            const float top = (float)(i + 1) / (float)n;
            float on = pos(shown) >= top - 0.001f ? 1.0f : 0.0f;
            if (std::fabs(pos(held) - top) < 0.5f / (float)n)
                on = juce::jmax(on, 0.7f);
            const float dbAt = -60.0f + 60.0f * top;
            juce::Colour c = dbAt <= -12.0f ? col::GREEN : (dbAt <= -3.0f ? col::AMBER : col::RED);
            g.setColour(juce::Colour(0xff0a0505));
            g.fillRoundedRectangle(r.expanded(1.0f), 1.5f);
            if (on > 0.0f) {
                g.setColour(c.withAlpha(0.25f * on));
                g.fillRoundedRectangle(r.expanded(2.5f), 3.0f);
            }
            g.setColour(c.withMultipliedBrightness(0.2f).interpolatedWith(c, on));
            g.fillRoundedRectangle(r, 1.2f);
            g.setColour(juce::Colours::white.withAlpha(0.15f + 0.3f * on));
            g.fillRect(r.getX() + 1.0f, r.getY() + 1.0f, r.getWidth() - 2.0f, 1.2f);
        }
    }
    void update()
    {
        float d = db ? db() : -100.0f;
        auto now = juce::Time::getMillisecondCounter();
        if (d >= held || now - heldAt > 1500) {
            held = d;
            heldAt = now;
        }
        if (std::fabs(pos(d) - pos(shown)) > 0.01f || now - heldAt < 40) {
            shown = d;
            repaint();
        }
    }
};

/* ======================================================================================= Screen === */
/* the big screen behind glass: LIVE (the input, the step, the last measurement), CURVES (what was measured so far),
 * STEPS (the plan, and what came out of each step) */
struct Panel::Screen : juce::Component
{
    CopycatProcessor &proc;
    enum { LIVE, CURVES, STEPS };
    int page = LIVE, chart = ccp::C_FILTER;
    bool chartPicked = false;
    juce::uint32 notesUntil = 0;
    juce::Image glass;
    float glassScale = 0.0f;
    int lastPos = -1, lastDone = -2, lastStep = -2;
    Screen(CopycatProcessor &p, juce::Rectangle<float> r) : proc(p) { setBounds(r.getSmallestIntegerContainer()); }

    juce::Rectangle<float> win() const { return getLocalBounds().toFloat().reduced(9.0f); }
    juce::Rectangle<float> tab(int i) const { return {win().getX() + 12.0f + 86.0f * (float)i, win().getY() + 6.0f, 80.0f, 22.0f}; }
    juce::Rectangle<float> arrow(int d) const
    {
        auto w = win();
        return d < 0 ? juce::Rectangle<float>(w.getX() + 280.0f, w.getY() + 6.0f, 24.0f, 22.0f) : juce::Rectangle<float>(w.getRight() - 30.0f, w.getY() + 6.0f, 24.0f, 22.0f);
    }

    void paint(juce::Graphics &g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff070303));
        g.fillRoundedRectangle(b, 6.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff2a2120), b.getX(), b.getY(), juce::Colour(0xff0e0a0a), b.getX(), b.getBottom(), false));
        g.drawRoundedRectangle(b.reduced(1.5f), 6.0f, 3.0f);
        auto w = win();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff15100c), w.getCentreX(), w.getCentreY(), juce::Colour(0xff070504), w.getX(), w.getY(), true));
        g.fillRoundedRectangle(w, 3.0f);
        /* the tabs */
        static const char *names[3] = {"LIVE", "CURVES", "STEPS"};
        for (int i = 0; i < 3; ++i) {
            auto t = tab(i);
            g.setColour(i == page ? col::AMBER.withAlpha(0.18f) : juce::Colours::transparentBlack);
            g.fillRoundedRectangle(t, 3.0f);
            g.setColour(i == page ? col::AMBER : col::AMBER.withAlpha(0.45f));
            g.setFont(lcdFont(18.0f));
            g.drawText(names[i], t, juce::Justification::centred);
        }
        auto body = w.withTrimmedTop(36.0f).reduced(14.0f, 8.0f);
        if (page == LIVE)
            paintLive(g, body);
        else if (page == CURVES)
            paintCurves(g, body);
        else
            paintSteps(g, body);
        const float density = physScale(g);
        if (dfui::stale(glass, glassScale, density)) {
            glassScale = dfui::bucket(density);
            glass = dfui::renderGlass(w.getWidth(), w.getHeight(), glassScale, 9187u);
        }
        g.drawImage(glass, w);
    }

    void lines(juce::Graphics &g, juce::Rectangle<float> r, const juce::StringArray &ls, float size, juce::Colour c)
    {
        g.setFont(lcdFont(size));
        for (auto &l : ls) {
            if (r.getHeight() < size)
                break;
            auto lr = r.removeFromTop(size * 1.22f);
            g.setColour(c);
            g.drawFittedText(l, lr.toNearestInt(), juce::Justification::centredLeft, 1, 0.85f);
        }
    }

    void paintLive(juce::Graphics &g, juce::Rectangle<float> body)
    {
        const int si = proc.runner.stepIndex.load();
        const auto &plan = proc.runner.plan();
        const bool run = proc.running();
        auto head = body.removeFromTop(26.0f);
        g.setFont(lcdFont(20.0f));
        g.setColour(col::AMBER);
        juce::String h;
        if (proc.checking.load())
            h = "LEVEL CHECK";
        else if (proc.waiting() && si >= 0 && si < (int)plan.size())
            h = juce::String(plan[(size_t)si].prompt).toUpperCase() + ", THEN GO";
        else if (run && si >= 0 && si < (int)plan.size())
            h = juce::String(si + 1) + " / " + juce::String((int)plan.size()) + "   " + juce::String(plan[(size_t)si].name);
        else
            h = "READY  " + juce::String::fromUTF8("\xc2\xb7") + "  " + proc.label.toUpperCase();
        g.drawFittedText(h, head.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        /* the input, the last two seconds */
        auto plot = body.removeFromTop(body.getHeight() * 0.48f).reduced(0.0f, 6.0f);
        g.setColour(juce::Colour(0xff2a1f18));
        for (int i = 0; i <= 4; ++i)
            g.drawHorizontalLine((int)(plot.getY() + plot.getHeight() * (float)i / 4.0f), plot.getX(), plot.getRight());
        for (int i = 0; i <= 8; ++i)
            g.drawVerticalLine((int)(plot.getX() + plot.getWidth() * (float)i / 8.0f), plot.getY(), plot.getBottom());
        const int N = CopycatProcessor::kScope, pos = proc.scopePos.load();
        juce::Path p;
        const float cy = plot.getCentreY(), hh = plot.getHeight() * 0.5f;
        for (int i = 0; i < N; ++i) {
            const int k = (pos + 1 + i) % N;
            const float x = plot.getX() + plot.getWidth() * (float)i / (float)(N - 1);
            const float hi = juce::jlimit(-1.0f, 1.0f, proc.scopeHi[(size_t)k].load()), lo = juce::jlimit(-1.0f, 1.0f, proc.scopeLo[(size_t)k].load());
            p.addRectangle(x - 0.35f, cy - hi * hh, 0.7f, juce::jmax(0.7f, (hi - lo) * hh));
        }
        g.setColour(col::AMBER.withAlpha(0.85f));
        g.fillPath(p);
        g.setFont(lcdFont(13.0f));
        g.setColour(col::AMBER.withAlpha(0.45f));
        g.drawText("INPUT  -2 S", plot.withHeight(14.0f).translated(2.0f, 2.0f), juce::Justification::centredLeft);
        g.drawText("NOW", plot.withHeight(14.0f).translated(-2.0f, 2.0f), juce::Justification::centredRight);
        body.removeFromTop(8.0f);
        /* below: the device's notes (idle, or NOTES), or the last measurement */
        auto s = proc.session;
        const bool notes = juce::Time::getMillisecondCounter() < notesUntil || (s == nullptr && !run);
        if (notes) {
            juce::StringArray ls;
            ls.add(juce::String(proc.device.name) + ":");
            auto words = juce::StringArray::fromTokens(juce::String(proc.device.notes), " ", "");
            juce::String line;
            for (auto &wd : words) {
                if (line.length() + wd.length() > 58) {
                    ls.add(line);
                    line.clear();
                }
                line << (line.isEmpty() ? "" : " ") << wd;
            }
            if (line.isNotEmpty())
                ls.add(line);
            ls.add("");
            ls.add("1  SYNTH AUDIO TO THIS TRACK'S INPUT, MIDI TO THE SYNTH");
            ls.add("2  CHECK: ONE NOTE, THE LEVEL (BEST -18 TO -6 DB)");
            ls.add("3  START. THE ZIP IS MADE BY ITSELF AT THE END");
            lines(g, body, ls, 17.0f, col::AMBER.withAlpha(0.9f));
            return;
        }
        if (s == nullptr)
            return;
        const int d = s->lastDone();
        if (d < 0 || d >= (int)s->plan.size())
            return;
        const auto &st = s->plan[(size_t)d];
        const auto r = s->result(d);
        const auto &a = r.a;
        juce::StringArray ls;
        ls.add("LAST:  " + juce::String(st.name));
        if (a.silent)
            ls.add(st.test == cc::T_NOISE ? "NOISE FLOOR " + juce::String(a.rmsDb, 1) + " DB" : juce::String("SILENT  -  NOTHING CAME BACK"));
        else {
            ls.add("PEAK " + juce::String(a.peakDb, 1) + " DB    LEVEL " + juce::String(a.rmsDb, 1) + " DB    LATENCY " + juce::String((int)a.latencyMs) + " MS");
            if (a.f0 > 0.0f)
                ls.add("PITCH " + juce::String(a.f0, 2) + " HZ  (" + (a.cents >= 0.0f ? "+" : "") + juce::String(a.cents, 1) + " CENTS)    BRIGHTNESS " +
                       juce::String((int)a.centroidHz) + " HZ");
            const float v = cc::curveValue(a, st.test);
            if (st.test != cc::T_WAVE && st.test != cc::T_DRIFT && v != 0.0f)
                ls.add(juce::String("RESULT  ") + juce::String(v, v < 10.0f ? 2 : 1) + " " + juce::String(cc::curveUnit(st.test)).toUpperCase() +
                       (a.truncated ? "   (NOT SETTLED: MAX TAIL LONGER?)" : ""));
        }
        if (s->clipped.load())
            ls.add("!  SOME RECORDINGS CLIPPED: INPUT GAIN DOWN");
        lines(g, body, ls, 17.0f, col::AMBER.withAlpha(0.9f));
    }

    void paintCurves(juce::Graphics &g, juce::Rectangle<float> body)
    {
        auto s = proc.session;
        /* the chart's name and its arrows */
        auto w = win();
        g.setFont(lcdFont(17.0f));
        g.setColour(col::AMBER.withAlpha(0.8f));
        g.drawText(juce::String::fromUTF8("\xe2\x97\x80"), arrow(-1), juce::Justification::centred);
        g.drawText(juce::String::fromUTF8("\xe2\x96\xb6"), arrow(1), juce::Justification::centred);
        g.setColour(col::AMBER);
        g.drawFittedText(ccp::Session::chartName(chart), juce::Rectangle<float>(w.getX() + 306.0f, w.getY() + 6.0f, w.getWidth() - 340.0f, 22.0f).toNearestInt(),
                         juce::Justification::centred, 1, 0.8f);
        if (s == nullptr) {
            lines(g, body, {"NOTHING MEASURED YET.", "", "THE CURVES GROW HERE WHILE THE TESTS RUN."}, 18.0f, col::AMBER.withAlpha(0.8f));
            return;
        }
        auto c = s->chart(chart);
        auto plot = body.withTrimmedLeft(46.0f).withTrimmedBottom(26.0f).withTrimmedTop(22.0f);
        auto X = [&](float x) {
            const float a = c.xPercent ? 0.0f : c.xMin, b2 = c.xPercent ? 1.0f : c.xMax;
            return plot.getX() + plot.getWidth() * (x - a) / juce::jmax(1e-6f, b2 - a);
        };
        auto Y = [&](float y) {
            float t = c.logY ? (std::log10(juce::jmax(1e-4f, y)) - std::log10(c.yMin)) / (std::log10(c.yMax) - std::log10(c.yMin)) : (y - c.yMin) / juce::jmax(1e-6f, c.yMax - c.yMin);
            return plot.getBottom() - plot.getHeight() * juce::jlimit(-0.02f, 1.02f, t);
        };
        g.setFont(lcdFont(13.0f));
        juce::Array<float> ys;
        if (c.logY) {
            for (float d = std::pow(10.0f, std::floor(std::log10(c.yMin))); d <= c.yMax * 1.001f; d *= 10.0f)
                for (float m : {1.0f, 3.0f})
                    if (d * m >= c.yMin * 0.999f && d * m <= c.yMax * 1.001f)
                        ys.add(d * m);
        } else
            for (int i = 0; i <= 4; ++i)
                ys.add(c.yMin + (c.yMax - c.yMin) * (float)i / 4.0f);
        for (auto y : ys) {
            g.setColour(juce::Colour(0xff2a1f18));
            g.drawHorizontalLine((int)Y(y), plot.getX(), plot.getRight());
            juce::String t = y >= 1000.0f ? juce::String(y / 1000.0f, 0) + "K" : (std::fabs(y) < 1.0f && y != 0.0f ? juce::String(y, 1) : juce::String((int)std::lround(y)));
            g.setColour(col::AMBER.withAlpha(0.5f));
            g.drawText(t, juce::Rectangle<float>(plot.getX() - 46.0f, Y(y) - 7.0f, 42.0f, 14.0f), juce::Justification::centredRight);
        }
        for (int i = 0; i <= 4; ++i) {
            const float xv = c.xPercent ? (float)i / 4.0f : c.xMin + (c.xMax - c.xMin) * (float)i / 4.0f;
            g.setColour(juce::Colour(0xff2a1f18));
            g.drawVerticalLine((int)X(xv), plot.getY(), plot.getBottom());
            g.setColour(col::AMBER.withAlpha(0.5f));
            g.drawText(c.xPercent ? juce::String(i * 25) + "%" : juce::String((int)std::lround(xv)), juce::Rectangle<float>(X(xv) - 24.0f, plot.getBottom() + 4.0f, 48.0f, 14.0f),
                       juce::Justification::centred);
        }
        g.drawText(c.xLabel + "   " + juce::String::fromUTF8("\xc2\xb7") + "   " + c.yLabel.toUpperCase(), juce::Rectangle<float>(plot.getX(), plot.getBottom() + 16.0f, plot.getWidth(), 14.0f),
                   juce::Justification::centred);
        if (c.empty()) {
            g.setFont(lcdFont(18.0f));
            g.setColour(col::AMBER.withAlpha(0.7f));
            g.drawText("NOTHING HERE YET", plot, juce::Justification::centred);
            return;
        }
        int k = 0;
        float lx = plot.getX();
        for (auto &sr : c.series) {
            if (sr.pts.empty())
                continue;
            auto pts = sr.pts;
            std::sort(pts.begin(), pts.end());
            juce::Path p;
            for (size_t i = 0; i < pts.size(); ++i) {
                const float x = X(pts[i].first), y = Y(pts[i].second);
                if (i == 0)
                    p.startNewSubPath(x, y);
                else
                    p.lineTo(x, y);
            }
            auto cl = col::series(k);
            g.setColour(cl.withAlpha(0.18f));
            g.strokePath(p, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(cl);
            g.strokePath(p, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            for (auto &q : pts)
                g.fillEllipse(X(q.first) - 2.2f, Y(q.second) - 2.2f, 4.4f, 4.4f);
            g.setFont(lcdFont(14.0f));
            const float tw = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), sr.name) + 22.0f;
            if (lx + tw < plot.getRight()) {
                g.fillRoundedRectangle(lx, body.getY() + 4.0f, 10.0f, 6.0f, 1.5f);
                g.setColour(col::AMBER.withAlpha(0.8f));
                g.drawText(sr.name, juce::Rectangle<float>(lx + 13.0f, body.getY() - 1.0f, tw, 16.0f), juce::Justification::centredLeft);
            }
            lx += tw;
            ++k;
        }
    }

    void paintSteps(juce::Graphics &g, juce::Rectangle<float> body)
    {
        auto s = proc.session;
        const bool fromSession = s != nullptr && (proc.running() || s->finished.load() > 0);
        const auto plan = fromSession ? s->plan : proc.previewPlan();
        const int cur = proc.running() ? proc.runner.stepIndex.load() : -1;
        const float lh = 19.0f;
        const int rows = (int)(body.getHeight() / lh);
        int first = juce::jmax(0, (cur >= 0 ? cur : (fromSession ? s->lastDone() : 0)) - rows / 3);
        first = juce::jmin(first, juce::jmax(0, (int)plan.size() - rows));
        g.setFont(lcdFont(16.0f));
        for (int i = first; i < (int)plan.size() && i < first + rows; ++i) {
            auto r = body.removeFromTop(lh);
            const auto &st = plan[(size_t)i];
            juce::String state = "   ", val;
            if (fromSession) {
                auto res = s->result(i);
                if (res.done) {
                    state = juce::String::fromUTF8("\xe2\x9c\x93  ");
                    if (res.a.silent)
                        val = st.test == cc::T_NOISE ? juce::String(res.a.rmsDb, 1) + " DB" : juce::String("SILENT");
                    else {
                        const float v = cc::curveValue(res.a, st.test);
                        val = juce::String(v, std::fabs(v) < 10.0f ? 2 : 1) + " " + juce::String(cc::curveUnit(st.test)).toUpperCase();
                    }
                }
            }
            if (i == cur) {
                g.setColour(col::AMBER.withAlpha(0.16f));
                g.fillRect(r);
                state = juce::String::fromUTF8("\xe2\x96\xb6  ");
            }
            g.setColour(col::AMBER.withAlpha(i == cur ? 1.0f : 0.8f));
            g.drawText(state + juce::String(i).paddedLeft('0', 3) + "  " + juce::String(st.name) + (st.manual ? "  (BY HAND)" : ""),
                       r.withTrimmedRight(110.0f), juce::Justification::centredLeft);
            g.drawText(val, r, juce::Justification::centredRight);
        }
        if (plan.size() <= 1)
            lines(g, body, {"NO TEST CAN RUN:", "MAP THE SYNTH'S CUTOFF AT LEAST (SYNTH, LEFT)."}, 18.0f, col::AMBER);
    }

    void mouseDown(const juce::MouseEvent &e) override
    {
        for (int i = 0; i < 3; ++i)
            if (tab(i).contains(e.position)) {
                page = i;
                repaint();
                return;
            }
        if (page == CURVES)
            for (int d : {-1, 1})
                if (arrow(d).expanded(6.0f).contains(e.position)) {
                    /* (to the next chart that has something) */
                    auto s = proc.session;
                    int c = chart;
                    for (int k = 0; k < ccp::kCharts; ++k) {
                        c = (c + d + ccp::kCharts) % ccp::kCharts;
                        if (s == nullptr || !s->chart(c).empty())
                            break;
                    }
                    chart = c;
                    chartPicked = true;
                    repaint();
                    return;
                }
    }
    void update()
    {
        const int p = proc.scopePos.load();
        auto s = proc.session;
        const int d = s != nullptr ? s->lastDone() : -1;
        const int st = proc.runner.stepIndex.load();
        if (d != lastDone && s != nullptr && d >= 0 && d < (int)s->plan.size() && !chartPicked) {
            const int t = s->plan[(size_t)d].test;
            if (t != cc::T_NOISE && t != cc::T_FREF && t != cc::T_FNOISE_REF)
                chart = ccp::Session::chartFor(t);
        }
        if ((page == LIVE && p != lastPos) || d != lastDone || st != lastStep) {
            lastPos = p, lastDone = d, lastStep = st;
            repaint();
        }
    }
};

/* =========================================================================================== Panel === */
Panel::Panel(CopycatProcessor &p) : proc(p)
{
    setSize(W, H);
    build();
    startTimerHz(30);
}

Panel::~Panel() { stopTimer(); }

Panel::Knob *Panel::knob(const juce::String &id, float cx, float cy, float d, dfui::KnobStyle st, uint32_t seed)
{
    auto *prm = proc.param(id);
    auto *k = add<Knob>(prm, cx + dfui::jitter(seed, 3) * 0.4f, cy + dfui::jitter(seed, 4) * 0.4f, d, st, seed);
    k->touched = [this, prm] {
        if (say)
            say(prm->getName(40).toUpperCase() + "  " + prm->getCurrentValueAsText());
    };
    knobs.push_back(k);
    return k;
}

Panel::Switch *Panel::toggle(const juce::String &id, int positions, float cx, float cy, uint32_t seed)
{
    auto *s = add<Switch>(proc.param(id), positions, cx, cy, seed);
    switches.push_back(s);
    return s;
}

void Panel::build()
{
    uint32_t seed = 701u;
    auto next = [&] { return seed = seed * 1664525u + 1013904223u; };

    /* ---------------- SYNTH */
    tape = add<Tape>(juce::Rectangle<float>(70.0f, 56.0f, 260.0f, 34.0f), 913u);
    tape->name = [this] { return proc.label.toUpperCase(); };
    tape->click = [this] { rename(); };
    labels[tape] = "SYNTH NAME";
    auto *outL = add<Lcd>(juce::Rectangle<float>(352.0f, 60.0f, 166.0f, 28.0f), next());
    outL->size1 = 16.0f;
    outL->line1 = [this] { return proc.outPort.isEmpty() ? juce::String("THROUGH THE DAW") : (proc.outFailed() ? "! " : "") + proc.outPort.toUpperCase(); };
    outL->colour = [this] { return proc.outFailed() ? col::RED : col::AMBER; };
    outL->click = [this, outL](const juce::MouseEvent &) { outMenu(outL); };
    labels[outL] = "MIDI OUT";
    lcds.push_back(outL);
    auto *chL = add<Lcd>(juce::Rectangle<float>(526.0f, 60.0f, 74.0f, 28.0f), next());
    chL->size1 = 16.0f;
    chL->just = juce::Justification::centred;
    chL->line1 = [this] { return "CH " + juce::String(proc.channel.load()); };
    chL->click = [this, chL](const juce::MouseEvent &) { channelMenu(chL); };
    chL->wheel = [this](int d) { proc.channel = juce::jlimit(1, 16, proc.channel.load() + d); };
    labels[chL] = "CHANNEL";
    lcds.push_back(chL);
    auto *inL = add<Lcd>(juce::Rectangle<float>(352.0f, 112.0f, 214.0f, 28.0f), next());
    inL->size1 = 16.0f;
    inL->line1 = [this] { return proc.inPort.isEmpty() ? juce::String("THROUGH THE DAW") : (proc.inFailed() ? "! " : "") + proc.inPort.toUpperCase(); };
    inL->colour = [this] { return proc.inFailed() ? col::RED : col::AMBER; };
    inL->click = [this, inL](const juce::MouseEvent &) { inMenu(inL); };
    labels[inL] = "MIDI IN";
    lcds.push_back(inL);
    auto *inLed = add<Led>(586.0f, 126.0f, col::GREEN, 6.0f);
    inLed->level = [this, last = 0, t = 0u]() mutable {
        const int k = proc.midiIn.load();
        const auto now = juce::Time::getMillisecondCounter();
        if (k != last)
            last = k, t = now;
        return juce::jmax(0.0f, 1.0f - (float)(now - t) / 150.0f);
    };
    leds.push_back(inLed);
    auto *notes = add<Btn>(108.0f, 126.0f, 76.0f, 24.0f, next());
    notes->legend = "NOTES";
    notes->onDown = [this] {
        screen->page = Screen::LIVE;
        screen->notesUntil = juce::Time::getMillisecondCounter() + 15000;
        screen->repaint();
    };
    labels[notes] = "NOTES";
    buttons.push_back(notes);
    auto *saveB = add<Btn>(200.0f, 126.0f, 76.0f, 24.0f, next());
    saveB->legend = "LOAD";
    saveB->onDown = [this, saveB] {
        juce::PopupMenu m;
        for (int i = 0; i < (int)proc.devices.size(); ++i) {
            if (i == proc.numBuiltIn)
                m.addSeparator();
            m.addItem(1 + i, proc.getProgramName(i), !proc.running(), proc.getCurrentProgram() == i);
        }
        m.addSeparator();
        m.addItem(1000, "Load a device file (.c0pyc4t)...");
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(saveB), [this](int r) {
            if (r >= 1 && r < 1000)
                proc.setCurrentProgram(r - 1);
            else if (r == 1000) {
                chooser = std::make_unique<juce::FileChooser>("A C0PYC4T device", juce::File::getSpecialLocation(juce::File::userHomeDirectory), "*.c0pyc4t");
                chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser &fc) {
                    auto f = fc.getResult();
                    if (f.existsAsFile() && say)
                        say(proc.importFile(f) ? "Loaded: " + proc.deviceName() : "Not a C0PYC4T device: " + f.getFileName());
                });
            }
        });
    };
    labels[saveB] = "LOAD";
    buttons.push_back(saveB);
    /* PRESETS: the synth's own patches, as they are (to rebuild them) */
    auto *pr = add<Btn>(292.0f, 126.0f, 76.0f, 24.0f, next());
    pr->legend = "PRESETS";
    pr->ledColour = col::CYAN;
    pr->lit = [this] { return proc.presetMode.load() && proc.running() ? ((juce::Time::getMillisecondCounter() / 220) % 2 ? 1.0f : 0.35f) : 0.0f; };
    pr->enabled = [this] { return !proc.running() || proc.presetMode.load(); };
    pr->onDown = [this] {
        if (proc.presetMode.load() && proc.running())
            proc.stop();
        else
            presetsDialog();
    };
    labels[pr] = "PRESETS";
    buttons.push_back(pr);

    auto *mc = add<Btn>(428.0f, 171.0f, 66.0f, 20.0f, next());
    mc->legend = "MAP CHECK";
    mc->lit = [this] { return proc.mapping.load() ? ((juce::Time::getMillisecondCounter() / 220) % 2 ? 1.0f : 0.35f) : 0.0f; };
    mc->onDown = [this] {
        if (proc.mapping.load())
            proc.stop();
        else if (say)
            say(proc.mapCheck());
    };
    labels[mc] = "MAP CHECK";
    buttons.push_back(mc);
    auto *la = add<Btn>(570.0f, 171.0f, 62.0f, 20.0f, next());
    la->legend = "LEARN ALL";
    la->lit = [this] { return proc.learnAllOn.load() ? ((juce::Time::getMillisecondCounter() / 220) % 2 ? 1.0f : 0.35f) : 0.0f; };
    la->onDown = [this] {
        proc.learnAll();
        if (say)
            say(proc.takeMessage());
    };
    labels[la] = "LEARN ALL";
    buttons.push_back(la);
    /* the map: a row per control */
    for (int r = 0; r < cc::kRoles; ++r) {
        const float y = rowY(r);
        auto *l = add<Lcd>(juce::Rectangle<float>(236.0f, y - 14.0f, 218.0f, 28.0f), next());
        l->size1 = 16.0f;
        l->line1 = [this, r] { return controlText(proc.device, r); };
        l->active = [this, r] { return proc.device.isDrum() ? r < (int)proc.device.drums.size() : proc.device.ctl[(size_t)r].used(); };
        l->colour = [this, r] { return !proc.device.isDrum() && proc.device.ctl[(size_t)r].kind == cc::K_MANUAL ? col::CYAN : col::AMBER; };
        l->click = [this, r, l](const juce::MouseEvent &) { roleMenu(r, l); };
        labels[l] = cc::roleName(r);
        lcds.push_back(l);
        auto *bl = add<Lcd>(juce::Rectangle<float>(462.0f, y - 14.0f, 64.0f, 28.0f), next());
        bl->size1 = 15.0f;
        bl->just = juce::Justification::centred;
        bl->line1 = [this, r] { return baseText(proc.device, r); };
        bl->active = [this, r] { return proc.device.isDrum() ? r < (int)proc.device.drums.size() : proc.device.ctl[(size_t)r].used(); };
        bl->wheel = [this, r](int d) {
            if (proc.device.isDrum()) {
                if (r < (int)proc.device.drums.size())
                    proc.device.drums[(size_t)r].note = juce::jlimit(0, 127, proc.device.drums[(size_t)r].note + d);
                return;
            }
            auto &c = proc.device.ctl[(size_t)r];
            if (r == cc::R_WAVE && !proc.device.waves.empty())
                c.base = (float)juce::jlimit(0, (int)proc.device.waves.size() - 1, (int)std::lround(c.base) + d);
            else
                c.base = juce::jlimit(0.0f, 1.0f, std::round((c.base + 0.05f * (float)d) * 20.0f) / 20.0f);
        };
        bl->click = [this, r, bl](const juce::MouseEvent &) { roleMenu(r, bl); };
        labels[bl] = "REST";
        lcds.push_back(bl);
        auto *lb = add<Btn>(570.0f, y, 52.0f, 22.0f, next());
        lb->legend = "LEARN";
        lb->lit = [this, r] {
            const bool on = proc.device.isDrum() ? proc.learnNoteVoice.load() == r : proc.learnRole.load() == r;
            return on ? ((juce::Time::getMillisecondCounter() / 220) % 2 ? 1.0f : 0.35f) : 0.0f;
        };
        lb->enabled = [this, r] { return !proc.device.isDrum() || r < (int)proc.device.drums.size(); };
        lb->onDown = [this, r] {
            if (proc.device.isDrum() && r >= (int)proc.device.drums.size())
                return;
            if (proc.device.isDrum())
                proc.learnNote(r);
            else
                proc.learn(r);
            if (say)
                say(proc.takeMessage());
        };
        labels[lb] = "LEARN";
        buttons.push_back(lb);
    }

    /* ---------------- TESTS */
    for (int gi = 0; gi < cc::kGroups; ++gi) {
        const float cx = TG_X[gi / 5], cy = TG_Y[gi % 5];
        auto *sw = toggle(CopycatProcessor::gid(gi), 2, cx, cy, next());
        juce::ignoreUnused(sw);
        auto *led = add<Led>(cx + 36.0f, cy - 10.0f, col::GREEN, 6.0f);
        led->level = [this, gi] { return proc.device.isDrum() && gi > cc::G_SWEEP ? 0.0f : (proc.value(CopycatProcessor::gid(gi)) > 0.5f ? 1.0f : 0.15f); };
        led->colour = [this, gi] { return cc::groupNeeds(proc.device, gi).empty() ? col::GREEN : col::RED; };
        leds.push_back(led);
        auto *st = add<Lcd>(juce::Rectangle<float>(cx + 28.0f, cy + 2.0f, 132.0f, 22.0f), next());
        st->size1 = 14.0f;
        st->line1 = [this, gi] {
            if (proc.device.isDrum() && gi > cc::G_SWEEP)
                return juce::String();   /* (a drum machine: three tests) */
            auto need = cc::groupNeeds(proc.device, gi);
            if (!need.empty())
                return "NEEDS " + juce::String(need);
            return proc.value(CopycatProcessor::gid(gi)) > 0.5f ? juce::String("READY") : juce::String("OFF");
        };
        st->colour = [this, gi] { return cc::groupNeeds(proc.device, gi).empty() || (proc.device.isDrum() && gi > cc::G_SWEEP) ? col::AMBER : col::RED; };
        st->active = [this, gi] { return !(proc.device.isDrum() && gi > cc::G_SWEEP) && proc.value(CopycatProcessor::gid(gi)) > 0.5f; };
        st->click = [this, gi](const juce::MouseEvent &) { proc.setParam(CopycatProcessor::gid(gi), proc.value(CopycatProcessor::gid(gi)) > 0.5f ? 0.0f : 1.0f); };
        labels[st] = cc::groupName(gi, proc.device.isDrum());
        lcds.push_back(st);
    }
    toggle("detail", 3, 684.0f, 492.0f, next());
    knob("hold", 818.0f, 498.0f, 38.0f, dfui::KS_BLACK_POINTER, next());
    knob("settle", 888.0f, 498.0f, 38.0f, dfui::KS_BLACK_POINTER, next());
    knob("tail", 958.0f, 498.0f, 38.0f, dfui::KS_BLACK_POINTER, next());

    /* ---------------- INPUT */
    meter = add<Meter>(juce::Rectangle<float>(664.0f, 618.0f, 326.0f, 26.0f));
    meter->db = [this] { return proc.runner.levelDb.load(); };
    auto *check = add<Btn>(708.0f, 716.0f, 84.0f, 30.0f, next());
    check->legend = "CHECK";
    check->ledColour = col::GREEN;
    check->lit = [this] { return proc.checking.load() ? 1.0f : 0.0f; };
    check->enabled = [this] { return !proc.running() || proc.checking.load(); };
    check->onDown = [this] {
        if (say)
            say(proc.levelCheck());
    };
    labels[check] = "LEVEL CHECK";
    buttons.push_back(check);
    auto *fl = add<Lcd>(juce::Rectangle<float>(776.0f, 700.0f, 214.0f, 32.0f), next());
    fl->size1 = 16.0f;
    fl->line1 = [this] {
        auto s = proc.session;
        juce::String f = s != nullptr && s->finished.load() > 0 ? "FLOOR " + juce::String((int)std::lround(s->floorDb.load())) + " DB" : juce::String("FLOOR  -");
        return f + "    PEAK " + (proc.runner.levelDb.load() < -99.0f ? juce::String("-") : juce::String((int)std::lround(proc.runner.levelDb.load())) + " DB");
    };
    labels[fl] = "FLOOR";
    lcds.push_back(fl);
    toggle("monitor", 2, 692.0f, 818.0f, next());
    auto *clip = add<Led>(812.0f, 812.0f, col::RED, 8.0f);
    clip->level = [this] {
        auto s = proc.session;
        return proc.runner.levelDb.load() > -0.5f || proc.runner.clipped.load() || (s != nullptr && s->clipped.load()) ? 1.0f : 0.0f;
    };
    leds.push_back(clip);
    auto *mo = add<Led>(882.0f, 812.0f, col::AMBER, 8.0f);
    mo->level = [this, last = 0, t = 0u]() mutable {
        const int k = proc.midiOutCount.load();
        const auto now = juce::Time::getMillisecondCounter();
        if (k != last)
            last = k, t = now;
        return juce::jmax(0.0f, 1.0f - (float)(now - t) / 120.0f);
    };
    leds.push_back(mo);
    auto *mi = add<Led>(952.0f, 812.0f, col::GREEN, 8.0f);
    mi->level = inLed->level;
    leds.push_back(mi);

    /* ---------------- RUN */
    screen = add<Screen>(proc, juce::Rectangle<float>(1046.0f, 48.0f, 488.0f, 462.0f));
    auto *stepL = add<Lcd>(juce::Rectangle<float>(1046.0f, 522.0f, 488.0f, 48.0f), next());
    stepL->size1 = 18.0f;
    stepL->line1 = [this] {
        const int i = proc.runner.stepIndex.load(), n = proc.runner.stepsTotal.load();
        const auto &plan = proc.runner.plan();
        if (proc.checking.load())
            return juce::String("LEVEL CHECK");
        if (proc.waiting() && i >= 0 && i < (int)plan.size())
            return juce::String(plan[(size_t)i].prompt).toUpperCase() + ", THEN GO";
        if (proc.running() && i >= 0 && i < (int)plan.size())
            return juce::String(i + 1) + " / " + juce::String(n) + "   " + juce::String(plan[(size_t)i].name) + (proc.runner.isPaused() ? "   (PAUSED)" : "");
        if (proc.runner.state.load() == cc::Runner::DONE && proc.session != nullptr)
            return juce::String(proc.session->stopped.load() ? "STOPPED" : "DONE") + "   " + juce::String(proc.session->finished.load()) + " RECORDINGS";
        return juce::String("READY   ") + juce::String(proc.planSteps) + " STEPS, ABOUT " + minutes(proc.planSeconds);
    };
    stepL->colour = [this] { return proc.waiting() ? col::CYAN : col::AMBER; };
    stepL->bar = [this] {
        const int i = proc.runner.stepIndex.load(), n = proc.runner.stepsTotal.load();
        if (!proc.running() || n <= 0)
            return proc.runner.state.load() == cc::Runner::DONE ? 1.0f : 0.0f;
        return ((float)i + proc.runner.stepProgress.load()) / (float)n;
    };
    stepL->line2 = [this] {
        if (!proc.running())
            return juce::String();
        const int i = proc.runner.stepIndex.load();
        double left = 0.0;
        const auto &plan = proc.runner.plan();
        std::vector<cc::Step> rest(plan.begin() + juce::jlimit(0, (int)plan.size(), i + 1), plan.end());
        left = cc::estimateSeconds(rest, proc.timing());
        return minutes(left) + " LEFT";
    };
    labels[stepL] = "PROGRESS";
    lcds.push_back(stepL);

    auto button = [&](float cx, float cy, float w, float h, const char *legend, juce::Colour c, std::function<void()> f, std::function<float()> lit,
                      std::function<bool()> en) {
        auto *b = add<Btn>(cx, cy, w, h, next());
        b->legend = legend;
        b->ledColour = c;
        b->onDown = std::move(f);
        b->lit = std::move(lit);
        b->enabled = std::move(en);
        labels[b] = legend;
        buttons.push_back(b);
        return b;
    };
    button(1100.0f, 626.0f, 92.0f, 34.0f, "START", col::GREEN, [this] { if (say) say(proc.start()); },
           [this] { return proc.running() && !proc.checking.load() ? 1.0f : 0.0f; }, [this] { return !proc.running(); });
    button(1218.0f, 626.0f, 92.0f, 34.0f, "PAUSE", col::AMBER, [this] { proc.togglePause(); if (say) say(proc.runner.isPaused() ? "PAUSE: after this step" : "Going on"); },
           [this] { return proc.runner.isPaused() && proc.running() ? 1.0f : 0.0f; }, [this] { return proc.running(); });
    button(1336.0f, 626.0f, 92.0f, 34.0f, "SKIP", col::AMBER, [this] { proc.skip(); }, [] { return 0.0f; }, [this] { return proc.running(); });
    button(1454.0f, 626.0f, 92.0f, 34.0f, "STOP", col::RED, [this] { proc.stop(); if (say) say("STOP: the finished steps are packed"); }, [] { return 0.0f; },
           [this] { return proc.running(); });
    button(1130.0f, 726.0f, 150.0f, 52.0f, "GO", col::CYAN, [this] { proc.go(); },
           [this] { return proc.waiting() ? ((juce::Time::getMillisecondCounter() / 300) % 2 ? 1.0f : 0.35f) : 0.0f; }, [this] { return proc.waiting(); });
    button(1318.0f, 726.0f, 92.0f, 34.0f, "PACK", col::AMBER,
           [this] {
               auto s = proc.session;
               if (s == nullptr || s->finished.load() == 0) {
                   if (say)
                       say("Nothing measured yet");
                   return;
               }
               if (proc.running()) {
                   if (say)
                       say("PACK: after the run (or STOP)");
                   return;
               }
               s->packed = false;
               if (say)
                   say("Packing again...");
           },
           [this] { auto s = proc.session; return s != nullptr && s->packing.load() ? 1.0f : 0.0f; }, [this] { return proc.session != nullptr && !proc.running(); });
    button(1446.0f, 726.0f, 92.0f, 34.0f, "FOLDER", col::AMBER,
           [this] {
               if (proc.lastZip.existsAsFile())
                   proc.lastZip.revealToUser();
               else {
                   auto f = ccp::packageFolder();
                   f.createDirectory();
                   f.startAsProcess();
               }
           },
           [] { return 0.0f; }, [] { return true; });
    auto *zipL = add<Lcd>(juce::Rectangle<float>(1046.0f, 800.0f, 488.0f, 30.0f), next());
    zipL->size1 = 16.0f;
    zipL->line1 = [this] { return proc.lastZip.getFullPathName().isEmpty() ? juce::String("NO PACKAGE YET") : "LAST: " + proc.lastZip.getFileName().toUpperCase(); };
    zipL->active = [this] { return proc.lastZip.existsAsFile(); };
    zipL->click = [this](const juce::MouseEvent &) {
        if (proc.lastZip.existsAsFile())
            proc.lastZip.revealToUser();
    };
    labels[zipL] = "LAST PACKAGE";
    lcds.push_back(zipL);
    poll();
}

void Panel::showMapReport()
{
    dialog = std::make_unique<juce::AlertWindow>(proc.mapBad.load() == 0 ? "MAP CHECK: ALL GOOD" : "MAP CHECK", "", juce::MessageBoxIconType::NoIcon);
    dialog->addTextBlock(proc.mapReport);
    dialog->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
    ccdlg::show(*this, *dialog, [](int) {});
}

void Panel::poll()
{
    if (mapSerialSeen < 0)
        mapSerialSeen = proc.mapReportSerial.load();
    else if (mapSerialSeen != proc.mapReportSerial.load()) {
        mapSerialSeen = proc.mapReportSerial.load();
        if (showReports)
            showMapReport();
    }
    const bool moving = sharp.moving || dfui::inMotion();
    if (wasMoving && !moving)
        repaint();
    wasMoving = moving;
    for (auto *b : buttons)
        b->update();
    for (auto *l : leds)
        l->update();
    for (auto *l : lcds)
        l->update();
    tape->update();
    meter->update();
    screen->update();
    auto m = proc.takeMessage();
    if (m.isNotEmpty() && say)
        say(m);
}

void Panel::showPage(int page, int chart)
{
    screen->page = juce::jlimit(0, 2, page);
    if (chart >= 0) {
        screen->chart = juce::jlimit(0, ccp::kCharts - 1, chart);
        screen->chartPicked = true;
    }
    screen->repaint();
}

std::pair<juce::RangedAudioParameter *, juce::String> Panel::tipAt(juce::Component &c) const
{
    for (juce::Component *p = &c; p != nullptr && p != this; p = p->getParentComponent()) {
        if (auto *k = dynamic_cast<Knob *>(p))
            return {k->param, {}};
        if (auto *s = dynamic_cast<Switch *>(p)) {
            if (s->param->getParameterID().startsWith("g_"))
                return {s->param, s->param->getName(40).fromFirstOccurrenceOf("Test ", false, false).toUpperCase()};
            return {s->param, {}};
        }
        auto it = labels.find(p);
        if (it != labels.end())
            return {nullptr, it->second};
        if (p == screen)
            return {nullptr, "SCREEN"};
    }
    return {nullptr, {}};
}

/* ============================================================================= the menus === */
void Panel::roleMenu(int r, juce::Component *target)
{
    if (proc.device.isDrum()) {
        drumMenu(r, target);
        return;
    }
    auto &c = proc.device.ctl[(size_t)r];
    juce::PopupMenu m;
    m.addSectionHeader(juce::String(cc::roleName(r)) + ": HOW C0PYC4T MOVES IT");
    m.addItem(1, "LEARN: turn it on the synth", true, proc.learnRole.load() == r);
    juce::PopupMenu ccm;
    for (int g = 0; g < 8; ++g) {
        juce::PopupMenu sub;
        for (int k = g * 16; k < g * 16 + 16; ++k)
            sub.addItem(100 + k, "CC " + juce::String(k), true, c.kind == cc::K_CC && c.number == k);
        ccm.addSubMenu("CC " + juce::String(g * 16) + " - " + juce::String(g * 16 + 15), sub, true, juce::Image(), c.kind == cc::K_CC && c.number / 16 == g);
    }
    m.addSubMenu("CC (its number from the synth's manual)", ccm, true, juce::Image(), c.kind == cc::K_CC);
    m.addItem(2, "NRPN...", true, c.kind == cc::K_NRPN);
    m.addItem(3, "BY HAND (C0PYC4T asks you to turn it, then GO)", true, c.kind == cc::K_MANUAL);
    m.addItem(4, "NOT ON THIS SYNTH (its tests are left out)", true, c.kind == cc::K_NONE);
    m.addSeparator();
    juce::PopupMenu bm;
    if (r == cc::R_WAVE && !proc.device.waves.empty()) {
        for (int w = 0; w < (int)proc.device.waves.size(); ++w)
            bm.addItem(300 + w, juce::String(proc.device.waves[(size_t)w].name), true, (int)std::lround(c.base) == w);
        m.addSubMenu("Between tests", bm);
    } else {
        for (int p = 0; p <= 10; ++p)
            bm.addItem(200 + p, juce::String(p * 10) + " %", true, std::lround(c.base * 10.0f) == p);
        m.addSubMenu("Between tests (where it rests)", bm);
    }
    if (r == cc::R_WAVE)
        m.addItem(5, "Waves... (their names and values)");
    if (c.kind == cc::K_NRPN)
        m.addItem(6, "Seven-bit value (CC 6 alone)", true, c.msbOnly);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target), [this, r](int res) {
        auto &cl = proc.device.ctl[(size_t)r];
        if (res == 1) {
            proc.learn(r);
            if (say)
                say(proc.takeMessage());
        } else if (res == 2)
            nrpnDialog(r);
        else if (res == 3)
            cl.kind = cc::K_MANUAL;
        else if (res == 4)
            cl.kind = cc::K_NONE;
        else if (res == 5)
            wavesDialog();
        else if (res == 6) {
            cl.msbOnly = !cl.msbOnly;
            if (cl.msbOnly)
                cl.hi = juce::jmin(cl.hi, 127);
        } else if (res >= 100 && res < 228) {
            cl.kind = cc::K_CC, cl.number = res - 100, cl.lo = 0, cl.hi = 127, cl.msbOnly = false;
        } else if (res >= 200 && res <= 210)
            cl.base = (float)(res - 200) / 10.0f;
        else if (res >= 300 && res < 400)
            cl.base = (float)(res - 300);
        if (res > 0)
            proc.deviceChanged();
    });
}

void Panel::presetsDialog()
{
    dialog = std::make_unique<juce::AlertWindow>("PRESETS",
                                                 "The synth's own patches, as they are: each one as low and middle notes, soft and hard, and three chords "
                                                 "(about 40 s a patch). Nothing on the synth is changed.\n"
                                                 "BANK empty: choose the bank on the synth first. With a SysEx dump C0PYC4T also asks for each patch's data "
                                                 "(needs SYNTH MIDI OUT and MIDI IN on ports).",
                                                 juce::MessageBoxIconType::NoIcon);
    dialog->addTextEditor("first", juce::String(proc.presetFirst), "First program (0 = the bank's first):");
    dialog->addTextEditor("count", juce::String(proc.presetCount), "How many:");
    dialog->addTextEditor("bank", proc.presetBank < 0 ? juce::String() : juce::String(proc.presetBank), "Bank (CC 32, empty: none):");
    juce::StringArray kinds;
    for (int k = 0; k < cc::kDumpKinds; ++k)
        kinds.add(cc::dumpName(k));
    dialog->addComboBox("dump", kinds, "SysEx dump:");
    if (auto *cb = dialog->getComboBoxComponent("dump"))
        cb->setSelectedItemIndex(proc.presetDump, juce::dontSendNotification);
    dialog->addTextEditor("hex", proc.presetHex, "OWN (HEX): request, BB = bank, PP = program:");
    dialog->addButton("START", 1, juce::KeyPress(juce::KeyPress::returnKey));
    dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    ccdlg::show(*this, *dialog, [this](int res) {
        if (res != 1 || dialog == nullptr)
            return;
        auto numOr = [this](const char *id, int dflt) {
            const auto t = dialog->getTextEditorContents(id).trim();
            return t.isNotEmpty() && t.containsOnly("0123456789") ? t.getIntValue() : dflt;
        };
        const int first = numOr("first", 0), count = numOr("count", 10), bank = numOr("bank", -1);
        auto *cb = dialog->getComboBoxComponent("dump");
        const int dump = cb != nullptr ? juce::jmax(0, cb->getSelectedItemIndex()) : 0;
        if (say)
            say(proc.presets(first, count, bank, dump, dialog->getTextEditorContents("hex")));
    });
}

void Panel::nrpnDialog(int r)
{
    auto &c = proc.device.ctl[(size_t)r];
    dialog = std::make_unique<juce::AlertWindow>(juce::String(cc::roleName(r)) + " AS NRPN", "The parameter's number and its range (the synth's manual has them):",
                                                 juce::MessageBoxIconType::NoIcon);
    dialog->addTextEditor("num", c.kind == cc::K_NRPN ? juce::String(c.number) : juce::String(), "NRPN number:");
    dialog->addTextEditor("lo", juce::String(c.lo), "Lowest value:");
    dialog->addTextEditor("hi", juce::String(c.hi), "Highest value:");
    dialog->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
    dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    ccdlg::show(*this, *dialog, [this, r](int res) {
        if (res == 1 && dialog != nullptr) {
            auto &cl = proc.device.ctl[(size_t)r];
            const int n = dialog->getTextEditorContents("num").trim().getIntValue();
            const int lo = juce::jlimit(0, 16383, dialog->getTextEditorContents("lo").trim().getIntValue());
            const int hi = juce::jlimit(lo + 1, 16383, dialog->getTextEditorContents("hi").trim().getIntValue());
            if (dialog->getTextEditorContents("num").trim().containsOnly("0123456789") && n >= 0 && n <= 16383) {
                cl.kind = cc::K_NRPN, cl.number = n, cl.lo = lo, cl.hi = hi;
                if (cl.msbOnly)
                    cl.hi = juce::jmin(cl.hi, 127);
                proc.deviceChanged();
            } else if (say)
                say("NRPN: a number from 0 to 16383, please");
        }
    });
}

void Panel::wavesDialog()
{
    juce::StringArray ls;
    for (auto &w : proc.device.waves)
        ls.add(juce::String(w.name) + " = " + juce::String(w.value));
    dialog = std::make_unique<juce::AlertWindow>("THE SYNTH'S WAVES", "One per line: its name = the value the WAVE control takes for it (OFF: the oscillator off).",
                                                 juce::MessageBoxIconType::NoIcon);
    dialog->addTextEditor("w", ls.joinIntoString("\n"), "");
    if (auto *te = dialog->getTextEditor("w")) {
        te->setMultiLine(true, false);
        te->setReturnKeyStartsNewLine(true);
        te->setSize(320, 150);
    }
    dialog->addButton("OK", 1);
    dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    ccdlg::show(*this, *dialog, [this](int res) {
        if (res == 1 && dialog != nullptr) {
            std::vector<cc::Wave> w;
            for (auto &l : juce::StringArray::fromLines(dialog->getTextEditorContents("w")))
                if (l.contains("=")) {
                    auto n = l.upToFirstOccurrenceOf("=", false, false).trim().toUpperCase().substring(0, 16);
                    auto v = l.fromFirstOccurrenceOf("=", false, false).trim();
                    if (n.isNotEmpty() && v.containsOnly("0123456789") && v.isNotEmpty())
                        w.push_back({n.toStdString(), juce::jlimit(0, 16383, v.getIntValue())});
                }
            proc.device.waves = w;
            proc.device.ctl[cc::R_WAVE].base = (float)juce::jlimit(0, juce::jmax(0, (int)w.size() - 1), (int)std::lround(proc.device.ctl[cc::R_WAVE].base));
            proc.deviceChanged();
        }
    });
}

void Panel::outMenu(juce::Component *target)
{
    juce::PopupMenu m;
    m.addSectionHeader("WHERE C0PYC4T SENDS THE SYNTH'S MIDI");
    m.addItem(1, "Through the DAW (C0PYC4T's MIDI out)", !proc.running(), proc.outPort.isEmpty());
    auto ports = ccp::PortOut::available();
    m.addSeparator();
    m.addSectionHeader("STRAIGHT TO A MIDI PORT (best: SysEx and timing)");
    if (ports.isEmpty())
        m.addItem(-1, "(no MIDI outputs found)", false);
    for (int p = 0; p < ports.size(); ++p)
        m.addItem(100 + p, ports[p], !proc.running(), proc.outPort == ports[p]);
    auto rig = ccp::br41nrodDevices();
    if (!rig.isEmpty()) {
        juce::PopupMenu br;
        for (int d = 0; d < rig.size(); ++d)
            br.addItem(300 + d, rig[d].port + "   (CH " + juce::String(rig[d].channel) + ", " + rig[d].role + ")");
        m.addSeparator();
        m.addSubMenu("A synth from BR41NROD's rig", br, !proc.running());
    }
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target), [this, ports, rig](int r) {
        if (r == 1)
            proc.setOutPort({});
        else if (r >= 100 && r - 100 < ports.size()) {
            proc.setOutPort(ports[r - 100]);
            if (say)
                say(proc.outFailed() ? ports[r - 100] + " could not be opened (in use by the DAW?)" : "MIDI out: " + ports[r - 100]);
        } else if (r >= 300 && r - 300 < rig.size()) {
            proc.takeFromRig(rig[r - 300]);
            if (proc.outPort.isEmpty())
                proc.setOutPort(rig[r - 300].port);
            if (say)
                say(rig[r - 300].port + ", channel " + juce::String(rig[r - 300].channel));
        }
    });
}

void Panel::inMenu(juce::Component *target)
{
    juce::PopupMenu m;
    m.addSectionHeader("WHERE THE SYNTH'S KNOBS COME IN (LEARN)");
    m.addItem(1, "Through the DAW (C0PYC4T's MIDI in)", true, proc.inPort.isEmpty());
    auto ports = ccp::PortIn::available();
    m.addSeparator();
    if (ports.isEmpty())
        m.addItem(-1, "(no MIDI inputs found)", false);
    for (int p = 0; p < ports.size(); ++p)
        m.addItem(100 + p, ports[p], true, proc.inPort == ports[p]);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target), [this, ports](int r) {
        if (r == 1)
            proc.setInPort({});
        else if (r >= 100 && r - 100 < ports.size()) {
            proc.setInPort(ports[r - 100]);
            if (say)
                say(proc.inFailed() ? ports[r - 100] + " could not be opened (in use by the DAW?)" : "MIDI in: " + ports[r - 100]);
        }
    });
}

void Panel::channelMenu(juce::Component *target)
{
    juce::PopupMenu m;
    for (int c = 1; c <= 16; ++c)
        m.addItem(c, "Channel " + juce::String(c), !proc.running(), proc.channel.load() == c);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target), [this](int r) {
        if (r >= 1)
            proc.channel = r;
    });
}

void Panel::rename()
{
    dialog = std::make_unique<juce::AlertWindow>("THE SYNTH'S NAME", "Its name in the package (the model, and which one if you have two: \"REV2 16 VOICE #2\"):",
                                                 juce::MessageBoxIconType::NoIcon);
    dialog->addTextEditor("name", proc.label, "Name:");
    dialog->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
    dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    ccdlg::show(*this, *dialog, [this](int r) {
        if (r == 1 && dialog != nullptr) {
            auto s = dialog->getTextEditorContents("name").trim().substring(0, 28);
            if (s.isNotEmpty())
                proc.label = s;
        }
    });
}

void Panel::drumMenu(int r, juce::Component *target)
{
    auto &d = proc.device;
    const bool isVoice = r < (int)d.drums.size();
    juce::PopupMenu m;
    if (isVoice) {
        auto &v = d.drums[(size_t)r];
        m.addSectionHeader(juce::String(v.name) + ": NOTE " + juce::String(v.note) + " (TURN THE WHEEL ON THE NOTE TO CHANGE IT)");
        m.addItem(1, "LEARN THE NOTE: hit its pad", true, proc.learnNoteVoice.load() == r);
        m.addItem(2, "Add a knob, turned BY HAND...");
        m.addItem(3, "Add a knob, sent as CC...");
        for (int i = 0; i < (int)v.params.size(); ++i)
            m.addItem(100 + i, "Remove the knob " + juce::String(v.params[(size_t)i].name));
        m.addSeparator();
        m.addItem(4, "Rename this voice...");
        m.addItem(5, "Remove this voice");
    }
    if ((int)d.drums.size() < cc::kRoles)
        m.addItem(6, "Add a voice...");
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target), [this, r](int res) {
        auto &dev = proc.device;
        if (res == 0 || proc.running())
            return;
        auto ask = [this](const juce::String &title, const juce::String &what, bool withCC, std::function<void(juce::String, int)> done) {
            dialog = std::make_unique<juce::AlertWindow>(title, what, juce::MessageBoxIconType::NoIcon);
            dialog->addTextEditor("name", "", "Name:");
            if (withCC)
                dialog->addTextEditor("cc", "", "CC (0-127):");
            dialog->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
            dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
            ccdlg::show(*this, *dialog, [this, withCC, done](int k) {
                if (k != 1 || dialog == nullptr)
                    return;
                auto n = dialog->getTextEditorContents("name").trim().toUpperCase().substring(0, 16);
                const int c = withCC ? dialog->getTextEditorContents("cc").getIntValue() : -1;
                if (n.isNotEmpty())
                    done(n, c);
            });
        };
        if (res == 1)
            proc.learnNote(r);
        else if (res == 2 || res == 3)
            ask(res == 2 ? "A KNOB BY HAND" : "A KNOB BY CC", "Its name as on the panel (TUNE, DECAY, TONE ...): PITCH / TUNE are measured as pitch, DECAY as length, the rest as tone.",
                res == 3, [this, r](juce::String n, int c) {
                    if (r >= (int)proc.device.drums.size())
                        return;
                    cc::DrumParam p;
                    p.name = n.toStdString();
                    p.ctl.base = 0.5f;
                    if (c >= 0)
                        p.ctl.kind = cc::K_CC, p.ctl.number = juce::jlimit(0, 127, c);
                    else
                        p.ctl.kind = cc::K_MANUAL;
                    proc.device.drums[(size_t)r].params.push_back(p);
                    proc.deviceChanged();
                });
        else if (res >= 100 && r < (int)dev.drums.size()) {
            auto &ps = dev.drums[(size_t)r].params;
            if (res - 100 < (int)ps.size())
                ps.erase(ps.begin() + (res - 100));
            proc.deviceChanged();
        } else if (res == 4)
            ask("THE VOICE'S NAME", "As on the drum machine (KICK, SNARE 1 ...):", false, [this, r](juce::String n, int) {
                if (r < (int)proc.device.drums.size())
                    proc.device.drums[(size_t)r].name = n.toStdString();
                proc.deviceChanged();
            });
        else if (res == 5 && r < (int)dev.drums.size() && dev.drums.size() > 1) {
            dev.drums.erase(dev.drums.begin() + r);
            proc.deviceChanged();
        } else if (res == 6)
            ask("A NEW VOICE", "Its name (then LEARN its note: hit its pad):", false, [this](juce::String n, int) {
                cc::DrumVoice v;
                v.name = n.toStdString();
                v.note = proc.device.drums.empty() ? 36 : juce::jmin(127, proc.device.drums.back().note + 1);
                proc.device.drums.push_back(v);
                proc.deviceChanged();
            });
        repaint();
    });
}

/* ============================================================================= the background === */
juce::Image Panel::makeBackground(juce::Rectangle<float> area, float sc)
{
    std::vector<juce::Point<float>> hot;
    for (auto *k : knobs)
        hot.push_back(k->getBounds().toFloat().getCentre());
    for (auto *b : buttons)
        hot.push_back(b->getBounds().toFloat().getCentre());
    juce::Image face = dfui::renderFace((float)W, (float)H, sc, hot, area);
    dfui::addFingerprints(face, sc, {{170, 110}, {420, 300}, {560, 520}, {150, 700}, {760, 140}, {900, 420}, {700, 760}, {1130, 640}, {1350, 760}, {1480, 640},
                                   {1200, 860}, {960, 860}, {320, 860}},
                          131u, area.getTopLeft());

    juce::Image ink(juce::Image::ARGB, face.getWidth(), face.getHeight(), true);
    {
        juce::Graphics g(ink);
        g.addTransform(juce::AffineTransform::translation(-area.getX(), -area.getY()).scaled(sc));
        const juce::Colour P = col::PRINT, PS = col::PRINT_SOFT;
        auto frame = [&](juce::Rectangle<float> r, const juce::String &name) {
            g.setColour(P.withAlpha(0.55f));
            g.setFont(font(15.0f, true));
            float nw = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), name) + 16.0f;
            juce::Path p;
            p.addRoundedRectangle(r, 6.0f);
            g.saveState();
            g.excludeClipRegion(juce::Rectangle<float>(r.getX() + 12.0f, r.getY() - 8.0f, nw, 16.0f).toNearestInt());
            g.strokePath(p, juce::PathStrokeType(1.2f));
            g.restoreState();
            text(g, name, r.getX() + 12.0f + nw * 0.5f, r.getY() + 0.5f, 15.0f, P, true, nw);
        };
        frame({SX0, TOP, SX1 - SX0, BOT - TOP}, "SYNTH");
        frame({MX0, TOP, MX1 - MX0, TESTS_BOT - TOP}, "TESTS");
        frame({MX0, INPUT_TOP, MX1 - MX0, BOT - INPUT_TOP}, "INPUT");
        frame({RX0, TOP, RX1 - RX0, BOT - TOP}, "RUN");

        /* SYNTH */
        text(g, "NAME  (CLICK)", 200.0f, 102.0f, 10.0f, PS);
        text(g, "MIDI OUT", 435.0f, 50.0f, 10.5f, P);
        text(g, "CHANNEL", 563.0f, 50.0f, 10.5f, P);
        text(g, "MIDI IN  (FOR LEARN)", 459.0f, 102.0f, 10.5f, P);
        g.setColour(P.withAlpha(0.35f));
        g.drawLine(66.0f, 156.0f, 604.0f, 156.0f, 1.0f);
        text(g, "MAP", 70.0f, 170.0f, 12.0f, P, true, 60.0f, juce::Justification::centredLeft);
        const bool drum = proc.device.isDrum();
        text(g, drum ? "THE VOICES" : "WHAT C0PYC4T MOVES", 112.0f, 170.0f, 10.0f, PS, true, 140.0f, juce::Justification::centredLeft);
        text(g, drum ? "NOTE, KNOBS  (CLICK)" : "SENT AS  (CLICK)", 240.0f, 170.0f, 10.0f, PS, true, 140.0f, juce::Justification::centredLeft);
        text(g, drum ? "NOTE" : "REST", 494.0f, 170.0f, 10.0f, PS, true, 60.0f);
        for (int r = 0; r < cc::kRoles; ++r) {
            text(g, drum ? drumRowName(proc.device, r) : juce::String(cc::roleName(r)), 68.0f, rowY(r), 11.5f, P, true, 164.0f, juce::Justification::centredLeft);
            if (r > 0) {
                g.setColour(P.withAlpha(0.12f));
                g.drawLine(66.0f, rowY(r) - ROWH * 0.5f, 604.0f, rowY(r) - ROWH * 0.5f, 0.8f);
            }
        }

        /* TESTS */
        for (int gi = 0; gi < cc::kGroups; ++gi) {
            const float cx = TG_X[gi / 5], cy = TG_Y[gi % 5];
            text(g, cc::groupName(gi, proc.device.isDrum()), cx + 46.0f, cy - 10.0f, 12.0f, P, true, 120.0f, juce::Justification::centredLeft);
        }
        g.setColour(P.withAlpha(0.35f));
        g.drawLine(656.0f, 424.0f, 994.0f, 424.0f, 1.0f);
        text(g, "DETAIL", 684.0f, 446.0f, 11.0f, P);
        text(g, "QUICK", 712.0f, 474.0f, 10.0f, PS, true, 60.0f, juce::Justification::centredLeft);
        text(g, "NORMAL", 712.0f, 494.0f, 10.0f, PS, true, 60.0f, juce::Justification::centredLeft);
        text(g, "FINE", 712.0f, 514.0f, 10.0f, PS, true, 60.0f, juce::Justification::centredLeft);
        text(g, "HOLD", 818.0f, 458.0f, 11.0f, P);
        text(g, "SETTLE", 888.0f, 458.0f, 11.0f, P);
        text(g, "MAX TAIL", 958.0f, 458.0f, 11.0f, P);
        auto ticks = [&](float cx, float cy, float r0, int n = 10) {
            for (int k = 0; k <= n; ++k) {
                float a = ((float)k / (float)n * 2.0f - 1.0f) * KNOB_ARC;
                float r1 = r0 + ((k == 0 || k == n || k * 2 == n) ? 3.6f : 2.2f);
                g.drawLine(cx + std::sin(a) * r0, cy - std::cos(a) * r0, cx + std::sin(a) * r1, cy - std::cos(a) * r1, 0.9f);
            }
        };
        g.setColour(P.withAlpha(0.8f));
        for (float x : {818.0f, 888.0f, 958.0f})
            ticks(x, 498.0f, 23.5f);
        text(g, "0.5X", 800.0f, 534.0f, 9.0f, PS, true, 30.0f);
        text(g, "2X", 838.0f, 534.0f, 9.0f, PS, true, 30.0f);
        text(g, "50", 870.0f, 534.0f, 9.0f, PS, true, 30.0f);
        text(g, "1000", 908.0f, 534.0f, 9.0f, PS, true, 30.0f);
        text(g, "2 S", 940.0f, 534.0f, 9.0f, PS, true, 30.0f);
        text(g, "30 S", 978.0f, 534.0f, 9.0f, PS, true, 30.0f);

        /* INPUT */
        text(g, "LEVEL", 664.0f, 604.0f, 11.0f, P, true, 60.0f, juce::Justification::centredLeft);
        const char *dbs[6] = {"-60", "-40", "-24", "-12", "-6", "0"};
        const float dbv[6] = {-60.0f, -40.0f, -24.0f, -12.0f, -6.0f, 0.0f};
        for (int i = 0; i < 6; ++i)
            text(g, dbs[i], 664.0f + 326.0f * (dbv[i] + 60.0f) / 60.0f, 656.0f, 9.5f, PS, true, 30.0f);
        {
            /* the target: -18 .. -6 dB */
            const float x0 = 664.0f + 326.0f * 42.0f / 60.0f, x1 = 664.0f + 326.0f * 54.0f / 60.0f;
            g.setColour(col::GREEN.withAlpha(0.8f));
            g.drawLine(x0, 610.0f, x1, 610.0f, 1.6f);
            g.drawLine(x0, 610.0f, x0, 615.0f, 1.6f);
            g.drawLine(x1, 610.0f, x1, 615.0f, 1.6f);
            text(g, "BEST", (x0 + x1) * 0.5f, 600.0f, 9.0f, col::GREEN.withAlpha(0.9f), true, 40.0f);
        }
        text(g, "LEVEL CHECK", 708.0f, 686.0f, 10.5f, P, true, 100.0f);
        text(g, "ONE NOTE", 708.0f, 746.0f, 9.5f, PS, true, 100.0f);
        text(g, "MONITOR", 692.0f, 774.0f, 10.5f, P);
        text(g, "ON", 714.0f, 802.0f, 9.5f, PS, true, 30.0f, juce::Justification::centredLeft);
        text(g, "OFF", 714.0f, 830.0f, 9.5f, PS, true, 30.0f, juce::Justification::centredLeft);
        text(g, "CLIP", 812.0f, 790.0f, 10.5f, P);
        text(g, "MIDI OUT", 882.0f, 790.0f, 10.5f, P);
        text(g, "MIDI IN", 952.0f, 790.0f, 10.5f, P);
        text(g, "THE SYNTH'S AUDIO ON THIS TRACK'S INPUT", 825.0f, 868.0f, 9.5f, PS, true, 340.0f);

        /* RUN */
        text(g, "A KNOB TURNED BY HAND: THEN", 1130.0f, 692.0f, 9.5f, PS, true, 220.0f);
        text(g, "ZIP NOW", 1318.0f, 704.0f, 9.5f, PS, true, 90.0f);
        text(g, "SHOW", 1446.0f, 704.0f, 9.5f, PS, true, 90.0f);
        text(g, "SEND THE ZIP TO SWTDR34MZ ON DISCORD: THE PLUGINS GET CLOSER TO YOUR SYNTH", 1290.0f, 852.0f, 9.5f, PS, true, 480.0f);

        /* the name, the maker */
        g.setFont(lcdFont(30.0f));
        g.setColour(P);
        g.drawText("C0PYC4T", juce::Rectangle<float>(58.0f, 898.0f, 140.0f, 34.0f), juce::Justification::centredLeft);
        text(g, juce::String::fromUTF8("SYNTH PROFILER  \xc2\xb7  MEASURES YOUR HARDWARE FOR ITS PLUGIN"), 168.0f, 916.0f, 10.5f, PS, true, 420.0f, juce::Justification::centredLeft);
        text(g, "SWTD AUDIO", 800.0f, 916.0f, 10.5f, PS, true, 160.0f);
        g.setFont(font(13.0f, true).withExtraKerningFactor(0.12f));
        g.setColour(P.withAlpha(0.9f));
        g.drawText("SWTDR34MZ", juce::Rectangle<float>(1340.0f, 902.0f, 206.0f, 26.0f), juce::Justification::centredRight);
    }
    {
        /* the print's wear: thinner where fingers rub, never gone */
        juce::Image::BitmapData bd(ink, juce::Image::BitmapData::readWrite);
        dfui::parallelRows(ink.getHeight(), [&](int y) {
            for (int x = 0; x < ink.getWidth(); ++x) {
                auto c = bd.getPixelColour(x, y);
                if (c.getAlpha() == 0)
                    continue;
                float ux = area.getX() + (float)x / sc, uy = area.getY() + (float)y / sc;
                float n = 0.5f + 0.5f * std::sin(ux * 0.11f + std::sin(uy * 0.07f) * 3.0f) * std::sin(uy * 0.13f + ux * 0.02f);
                int px = (int)(ux * 2.0f), py = (int)(uy * 2.0f);
                float speck = (float)((juce::uint32)((juce::uint32)px * 73856093u ^ (juce::uint32)py * 19349663u) % 1000u) / 1000.0f;
                float keep = 0.88f + 0.12f * n - (speck > 0.996f ? 0.35f : 0.0f);
                bd.setPixelColour(x, y, c.withMultipliedAlpha(juce::jlimit(0.3f, 1.0f, keep)));
            }
        });
    }
    juce::Graphics g(face);
    g.drawImageAt(ink, 0, 0);
    g.addTransform(juce::AffineTransform::translation(-area.getX(), -area.getY()).scaled(sc));
    {
        uint32_t ds = 557u;
        auto ringAt = [&](juce::Point<float> c, float rad, float strength) {
            float j = dfui::jitter(ds, 1), k = dfui::jitter(ds, 2);
            ds = ds * 1664525u + 1013904223u;
            juce::ColourGradient cg(juce::Colour(0x00000000), c.x + j * 2.0f, c.y + k * 2.0f, juce::Colour(0x00000000), c.x + j * 2.0f + rad + 9.0f, c.y, true);
            cg.addColour(rad / (rad + 9.0f), juce::Colour::fromFloatRGBA(0.04f, 0.02f, 0.02f, 0.0f));
            cg.addColour((rad + 1.5f) / (rad + 9.0f), juce::Colour::fromFloatRGBA(0.04f, 0.02f, 0.02f, strength * (0.7f + 0.3f * j)));
            g.setGradientFill(cg);
            g.fillEllipse(juce::Rectangle<float>((rad + 9.0f) * 2.0f, (rad + 9.0f) * 2.0f).withCentre(c.translated(j * 2.0f, k * 2.0f)));
        };
        for (auto *k : knobs)
            ringAt(k->getBounds().toFloat().getCentre(), k->d * 0.5f, 0.35f);
        for (auto *sw : switches)
            ringAt(sw->getBounds().toFloat().getCentre(), 7.6f * Switch::SIZE, 0.2f);
        for (auto *b : buttons) {
            auto r = juce::Rectangle<float>(b->w, b->h).withCentre(b->getBounds().toFloat().getCentre());
            for (int i = 0; i < 3; ++i) {
                g.setColour(juce::Colour::fromFloatRGBA(0.03f, 0.015f, 0.015f, 0.22f / (float)(i + 1)));
                g.drawRoundedRectangle(r.expanded(1.0f + 1.6f * (float)i), 3.0f + (float)i, 1.6f);
            }
        }
        for (auto *l : lcds) {
            auto r = l->getBounds().toFloat();
            g.setColour(juce::Colour::fromFloatRGBA(0.03f, 0.0f, 0.0f, 0.35f));
            g.drawRoundedRectangle(r.expanded(1.2f), 4.0f, 1.8f);
            g.setColour(juce::Colours::white.withAlpha(0.06f));
            g.drawLine(r.getX() + 2.0f, r.getBottom() + 1.8f, r.getRight() - 2.0f, r.getBottom() + 1.8f, 0.8f);
        }
        auto sr = screen->getBounds().toFloat();
        g.setColour(juce::Colour::fromFloatRGBA(0.03f, 0.0f, 0.0f, 0.4f));
        g.drawRoundedRectangle(sr.expanded(1.5f), 7.0f, 2.5f);
        auto mr = meter->getBounds().toFloat();
        g.setColour(juce::Colour(0xff0a0404));
        g.fillRoundedRectangle(mr.expanded(3.0f), 3.0f);
    }
    /* the scratches, the dust (on the front, between the parts - they stand above it) */
    auto front = juce::Rectangle<float>(dfui::WOOD, 0.0f, (float)W - 2.0f * dfui::WOOD, (float)H);
    dfui::drawScratches(g, front, 60, 4327u, false);
    dfui::drawDust(g, front, 1300, 1239u, sc);
    return face;
}

void Panel::paint(juce::Graphics &g)
{
    const float density = physScale(g);
    if (sharp.moving || (lastDensity > 0.0f && std::fabs(density - lastDensity) > 0.001f))
        dfui::markMotion();
    lastDensity = density;
    {
        /* (the printed names follow the device: a drum machine's voices, its tests) */
        juce::String sig = proc.device.isDrum() ? "D" : "S";
        for (auto &v : proc.device.drums)
            sig << v.name << "|";
        if (sig != bgSig)
            bgSig = sig, bg = {};
    }
    const float full = dfui::bucket(juce::jlimit(0.5f, 3.0f, sharp.full(density)));
    if (bg.isNull() || (!dfui::inMotion() && std::fabs(full - bgScale) > 0.01f)) {
        bgScale = full;
        bg = makeBackground({0.0f, 0.0f, (float)W, (float)H}, full);
    }
    g.drawImage(bg, getLocalBounds().toFloat());
    sharp.draw(g, density, bgScale, [this](juce::Graphics &zg, float zd) {
        auto part = sharp.r.expanded(4.0f).getIntersection({0.0f, 0.0f, (float)W, (float)H});
        auto img = makeBackground(part, juce::jmin(zd, 6.0f));
        zg.drawImage(img, part);
    }, dfui::inMotion());
}

std::vector<szoom::Section> Panel::zoomSections() const
{
    std::vector<szoom::Section> v;
    auto f = font(15.0f, true);
    auto addS = [&](juce::Rectangle<float> area, const char *name, float x, float y) {
        v.push_back({area, szoom::tabFor(name, f, x, y, 18.0f, juce::Justification::centredLeft, 0.0f)});
    };
    addS({SX0, TOP - 8.0f, SX1 - SX0, BOT - TOP + 8.0f}, "SYNTH", SX0 + 20.0f, TOP - 0.5f);
    addS({MX0, TOP - 8.0f, MX1 - MX0, TESTS_BOT - TOP + 8.0f}, "TESTS", MX0 + 20.0f, TOP - 0.5f);
    addS({MX0, INPUT_TOP - 8.0f, MX1 - MX0, BOT - INPUT_TOP + 8.0f}, "INPUT", MX0 + 20.0f, INPUT_TOP - 0.5f);
    addS({RX0, TOP - 8.0f, RX1 - RX0, BOT - TOP + 8.0f}, "RUN", RX0 + 20.0f, TOP - 0.5f);
    return v;
}
} // namespace cui
