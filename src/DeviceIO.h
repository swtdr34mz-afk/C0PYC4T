/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* A device as a file (JSON, ".c0pyc4t"): how a synth is reached - which CC or NRPN moves what, its waves, what is set
 * before every test. Your own devices live in Documents/SWTD AUDIO/C0PYC4T Devices; one can be sent to a friend with
 * the same synth, and every package carries the device it was measured with.
 *
 * Also BR41NROD's rig (read only): a device picked from it gives its MIDI port and channel. */
#pragma once
#include "../core/Copycat.h"
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

namespace ccp
{
inline juce::String kindKey(int k)
{
    static const char *n[4] = {"none", "cc", "nrpn", "hand"};
    return n[juce::jlimit(0, 3, k)];
}
inline int kindFromKey(const juce::String &s)
{
    if (s == "cc")
        return cc::K_CC;
    if (s == "nrpn")
        return cc::K_NRPN;
    if (s == "hand")
        return cc::K_MANUAL;
    return cc::K_NONE;
}

inline juce::var controlToVar(const cc::Control &c)
{
    auto *x = new juce::DynamicObject();
    x->setProperty("kind", kindKey(c.kind));
    if (c.kind == cc::K_CC || c.kind == cc::K_NRPN)
        x->setProperty("number", c.number);
    x->setProperty("lo", c.lo);
    x->setProperty("hi", c.hi);
    x->setProperty("base", (double)c.base);
    if (c.bipolar)
        x->setProperty("bipolar", true);
    if (c.msbOnly)
        x->setProperty("msbOnly", true);
    return juce::var(x);
}

inline void controlFromVar(const juce::var &x, cc::Control &c)
{
    c.kind = kindFromKey(x.getProperty("kind", "none").toString());
    c.number = juce::jlimit(0, 16383, (int)x.getProperty("number", 0));
    if (c.kind == cc::K_CC)
        c.number = juce::jlimit(0, 127, c.number);
    c.lo = juce::jlimit(0, 16383, (int)x.getProperty("lo", 0));
    c.hi = juce::jlimit(c.lo, 16383, (int)x.getProperty("hi", 127));
    c.base = juce::jlimit(0.0f, 1.0f, (float)(double)x.getProperty("base", 0.0));
    c.bipolar = (bool)x.getProperty("bipolar", false);
    c.msbOnly = (bool)x.getProperty("msbOnly", false);
    if (c.msbOnly)
        c.hi = juce::jmin(c.hi, 127);
}

inline juce::var deviceToVar(const cc::Device &d)
{
    auto *o = new juce::DynamicObject();
    o->setProperty("format", "c0pyc4t-device");
    o->setProperty("version", 2);   /* (2: says whether its panel is the built-in one) */
    o->setProperty("name", juce::String(d.name));
    o->setProperty("notes", juce::String(d.notes));
    auto *ctl = new juce::DynamicObject();
    for (int r = 0; r < cc::kRoles; ++r) {
        const auto &c = d.ctl[(size_t)r];
        auto *x = new juce::DynamicObject();
        x->setProperty("kind", kindKey(c.kind));
        if (c.kind == cc::K_CC || c.kind == cc::K_NRPN)
            x->setProperty("number", c.number);
        x->setProperty("lo", c.lo);
        x->setProperty("hi", c.hi);
        x->setProperty("base", (double)c.base);
        if (c.bipolar)
            x->setProperty("bipolar", true);
        if (c.msbOnly)
            x->setProperty("msbOnly", true);
        ctl->setProperty(cc::roleKey(r), juce::var(x));
    }
    o->setProperty("controls", juce::var(ctl));
    juce::Array<juce::var> w;
    for (auto &wv : d.waves) {
        auto *x = new juce::DynamicObject();
        x->setProperty("name", juce::String(wv.name));
        x->setProperty("value", wv.value);
        w.add(juce::var(x));
    }
    o->setProperty("waves", w);
    juce::Array<juce::var> f;
    for (auto &fx : d.fixed) {
        auto *x = new juce::DynamicObject();
        x->setProperty("kind", kindKey(fx.kind));
        x->setProperty("number", fx.number);
        x->setProperty("value", fx.value);
        x->setProperty("label", juce::String(fx.label));
        f.add(juce::var(x));
    }
    o->setProperty("fixed", f);
    if (d.isDrum()) {
        juce::Array<juce::var> dr;
        for (auto &dv : d.drums) {
            auto *x = new juce::DynamicObject();
            x->setProperty("name", juce::String(dv.name));
            x->setProperty("note", dv.note);
            juce::Array<juce::var> ps;
            for (auto &p : dv.params) {
                auto pv = controlToVar(p.ctl);
                pv.getDynamicObject()->setProperty("name", juce::String(p.name));
                ps.add(pv);
            }
            x->setProperty("knobs", ps);
            dr.add(juce::var(x));
        }
        o->setProperty("drums", dr);
    }
    if (!d.machines.empty()) {
        juce::Array<juce::var> ms;
        for (auto &m : d.machines) {
            auto *x = new juce::DynamicObject();
            x->setProperty("name", juce::String(m.name));
            x->setProperty("prompt", juce::String(m.prompt));
            if (m.drum)
                x->setProperty("drum", true);
            juce::Array<juce::var> ps;
            for (auto &p : m.params) {
                auto pv = controlToVar(p.ctl);
                pv.getDynamicObject()->setProperty("name", juce::String(p.name));
                if (p.steps > 1)
                    pv.getDynamicObject()->setProperty("steps", p.steps);
                ps.add(pv);
            }
            x->setProperty("knobs", ps);
            juce::Array<juce::var> prs;
            for (auto &pr : m.pairs)
                prs.add(juce::String(pr.first) + "," + juce::String(pr.second));
            x->setProperty("pairs", prs);
            ms.add(juce::var(x));
        }
        o->setProperty("machines", ms);
    }
    o->setProperty("voices", d.voices);
    if (!d.panelText.empty()) {   /* (TWIN SCAN's table, its lines as in core/Panels.cpp) */
        juce::Array<juce::var> ls;
        for (auto &l : d.panelText)
            ls.add(juce::String(l));
        o->setProperty("panel", ls);
        if (d.panelText == cc::builtInPanel(d.name))
            o->setProperty("panelBuiltIn", true);   /* (read back: the table as it is then, a corrected one reaches old projects) */
    }
    if (!d.sysexInit.empty())
        o->setProperty("sysex", juce::String::toHexString(d.sysexInit.data(), (int)d.sysexInit.size()));
    return juce::var(o);
}

inline bool deviceFromVar(const juce::var &v, cc::Device &d)
{
    if (!v.isObject() || v.getProperty("format", "").toString() != "c0pyc4t-device")
        return false;
    d = cc::Device();
    d.name = v.getProperty("name", "DEVICE").toString().toUpperCase().substring(0, 32).toStdString();
    d.notes = v.getProperty("notes", "").toString().toStdString();
    auto ctl = v.getProperty("controls", {});
    for (int r = 0; r < cc::kRoles; ++r) {
        auto x = ctl.getProperty(cc::roleKey(r), {});
        if (!x.isObject())
            continue;
        auto &c = d.ctl[(size_t)r];
        c.kind = kindFromKey(x.getProperty("kind", "none").toString());
        c.number = juce::jlimit(0, 16383, (int)x.getProperty("number", 0));
        if (c.kind == cc::K_CC)
            c.number = juce::jlimit(0, 127, c.number);
        c.lo = juce::jlimit(0, 16383, (int)x.getProperty("lo", 0));
        c.hi = juce::jlimit(c.lo, 16383, (int)x.getProperty("hi", 127));
        c.base = juce::jlimit(0.0f, 1.0f, (float)(double)x.getProperty("base", 0.0));
        c.bipolar = (bool)x.getProperty("bipolar", false);
        c.msbOnly = (bool)x.getProperty("msbOnly", false);
        if (c.msbOnly)
            c.hi = juce::jmin(c.hi, 127);
    }
    if (auto *dr = v.getProperty("drums", {}).getArray())
        for (auto &x : *dr) {
            cc::DrumVoice dv;
            dv.name = x.getProperty("name", "DRUM").toString().toUpperCase().substring(0, 16).toStdString();
            dv.note = juce::jlimit(0, 127, (int)x.getProperty("note", 36));
            if (auto *ps = x.getProperty("knobs", {}).getArray())
                for (auto &p : *ps) {
                    cc::DrumParam dp;
                    dp.name = p.getProperty("name", "KNOB").toString().toUpperCase().substring(0, 16).toStdString();
                    controlFromVar(p, dp.ctl);
                    if (dp.ctl.used())
                        dv.params.push_back(dp);
                }
            d.drums.push_back(dv);
        }
    d.voices = juce::jlimit(1, 32, (int)v.getProperty("voices", 8));
    const auto own = cc::builtInPanel(d.name);
    if (!own.empty() && (!v.hasProperty("voices") || (v.hasProperty("panel") && (bool)v.getProperty("panelBuiltIn", v.getProperty("version", 1).toString() == "1")))) {
        /* (saved before 3.0, or with the built-in table of its time: the built-in table of today) */
        d.panelText = own;
        cc::parsePanel(d.panelText, d.panel);
    } else if (auto *ls = v.getProperty("panel", {}).getArray()) {
        for (auto &l : *ls)
            d.panelText.push_back(l.toString().toStdString());
        if (!cc::parsePanel(d.panelText, d.panel).empty())
            d.panelText.clear(), d.panel = {};   /* (a line that can not be read: the knobs of its controls instead) */
    }
    if (auto *ms = v.getProperty("machines", {}).getArray())
        for (auto &x : *ms) {
            cc::SynthMachine m;
            m.name = x.getProperty("name", "MACHINE").toString().toUpperCase().substring(0, 24).toStdString();
            m.prompt = x.getProperty("prompt", "").toString().toStdString();
            m.drum = (bool)x.getProperty("drum", false);
            if (auto *ps = x.getProperty("knobs", {}).getArray())
                for (auto &p : *ps) {
                    cc::MachineParam mp;
                    mp.name = p.getProperty("name", "KNOB").toString().toUpperCase().substring(0, 16).toStdString();
                    controlFromVar(p, mp.ctl);
                    mp.steps = juce::jlimit(0, 128, (int)p.getProperty("steps", 0));
                    m.params.push_back(mp);
                }
            if (auto *prs = x.getProperty("pairs", {}).getArray())
                for (auto &pr : *prs) {
                    const int a = pr.toString().upToFirstOccurrenceOf(",", false, false).getIntValue();
                    const int b = pr.toString().fromFirstOccurrenceOf(",", false, false).getIntValue();
                    if (a >= 0 && b >= 0 && a < (int)m.params.size() && b < (int)m.params.size() && a != b)
                        m.pairs.push_back({a, b});
                }
            d.machines.push_back(m);
        }
    if (auto *w = v.getProperty("waves", {}).getArray())
        for (auto &x : *w)
            d.waves.push_back({x.getProperty("name", "WAVE").toString().toUpperCase().substring(0, 16).toStdString(),
                               juce::jlimit(0, 16383, (int)x.getProperty("value", 0))});
    if (auto *f = v.getProperty("fixed", {}).getArray())
        for (auto &x : *f) {
            cc::Fixed fx;
            fx.kind = kindFromKey(x.getProperty("kind", "cc").toString());
            fx.number = juce::jlimit(0, 16383, (int)x.getProperty("number", 0));
            fx.value = juce::jlimit(0, 16383, (int)x.getProperty("value", 0));
            fx.label = x.getProperty("label", "").toString().toStdString();
            if (fx.kind == cc::K_CC || fx.kind == cc::K_NRPN)
                d.fixed.push_back(fx);
        }
    auto sx = v.getProperty("sysex", "").toString().removeCharacters(" \n\r\t");
    if (sx.length() >= 6 && sx.length() % 2 == 0) {
        juce::MemoryBlock mb;
        mb.loadFromHexString(sx);
        const auto *p = (const juce::uint8 *)mb.getData();
        if (mb.getSize() >= 3 && p[0] == 0xF0 && p[mb.getSize() - 1] == 0xF7)
            d.sysexInit.assign(p, p + mb.getSize());
    }
    cc::mendDevice(d);
    return true;
}

inline juce::File userDeviceFolder()
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("SWTD AUDIO").getChildFile("C0PYC4T Devices");
}
inline juce::File packageFolder()
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("SWTD AUDIO").getChildFile("C0PYC4T");
}

/* ---- BR41NROD's rig: its devices' port, role and channel (the shared "SWTD AUDIO" settings folder) */
struct RigDevice {
    juce::String port, role;
    int channel = 1;
};
inline juce::File swtdSettingsFolder()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "BR41NROD";
    o.folderName = "SWTD AUDIO";
    o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
    return o.getDefaultFile().getParentDirectory();
}
inline juce::Array<RigDevice> br41nrodDevices()
{
    juce::Array<RigDevice> list;
    auto f = swtdSettingsFolder().getChildFile("BR41NROD Setlist.json");
    if (!f.existsAsFile())
        return list;
    auto v = juce::JSON::parse(f.loadFileAsString());
    if (auto *arr = v.getProperty("devices", {}).getArray())
        for (auto &d : *arr) {
            RigDevice x;
            x.port = d.getProperty("port", {}).toString();
            x.role = d.getProperty("role", "Synth").toString();
            x.channel = juce::jlimit(1, 16, (int)d.getProperty("channel", 1));
            if (x.port.isNotEmpty())
                list.add(x);
        }
    return list;
}
} // namespace ccp
