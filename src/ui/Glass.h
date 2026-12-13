/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* the dark glass look of the SWTD tools (the simple view, the expert panel): lit lines, dot-matrix type */
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace cui
{
namespace glass
{
const juce::Colour CY(0xff00d4ff), PU(0xffc04dff), YEL(0xffffd84a), RED(0xffff5a4a), TXT(0xffe9eef0), DIMT(0xff8a929c), CARD(0xff16181e);
const char *glyph(juce::juce_wchar ch);
/* text in lit dots (5 x 7), h the letters' height */
void dotText(juce::Graphics &g, const juce::String &t, juce::Rectangle<float> r, float h, juce::Colour col,
             juce::Justification j = juce::Justification::centred, bool on = true);
void glowStroke(juce::Graphics &g, const juce::Path &p, juce::Colour col, float w);
/* a section's frame: its title in a gap of the top line */
void frame(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &title, juce::Colour col, float th = 14.0f);
/* a button: a lit box (filled when it is the one to press), its label in dots */
void button(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &label, juce::Colour col, bool primary, bool over, bool enabled, float th);
/* the background: dark, a faint sheen */
void background(juce::Graphics &g, float W, float H);
} // namespace glass
} // namespace cui
