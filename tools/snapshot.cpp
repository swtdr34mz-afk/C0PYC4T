/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* CopycatShot: the processor's self test against a simulated synth, and the editor as PNGs without a window.
 *   CopycatShot --selftest
 *   CopycatShot out.png [scale]      the whole window (a run's curves on the screen), and one picture per section
 *   CopycatShot bench                the GUI's speed (resize, zoom)
 *   CopycatShot film <dir>           the homepage's film as frames (ffmpeg makes the mp4)
 * The simulated synth (tests/SynthModel.h) listens to the processor's MIDI out and plays into its input. */
#include "../tests/SynthModel.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "ui/Render.h"
#include <cstdio>
#include <set>

static int fails = 0;
static void check(bool ok, const char *what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++fails;
}

/* one block: the synth plays what came out of the last block, its audio goes in */
struct Rig {
    CopycatProcessor &p;
    cc::Model synth;
    juce::AudioBuffer<float> buf{2, 256};
    int64_t t = 0;
    explicit Rig(CopycatProcessor &pp) : p(pp) {}
    void block(juce::MidiBuffer *in = nullptr)
    {
        for (int i = 0; i < 256; ++i) {
            const float v = synth.tick();
            buf.setSample(0, i, v);
            buf.setSample(1, i, v);
        }
        juce::MidiBuffer m;
        if (in != nullptr)
            m = *in;
        p.processBlock(buf, m);
        for (const auto e : m) {
            const auto &msg = e.getMessage();
            if (msg.getRawDataSize() == 3) {
                cc::Msg x{{msg.getRawData()[0], msg.getRawData()[1], msg.getRawData()[2]}};
                synth.queue.push_back({t + e.samplePosition + 144, x});
            }
        }
        t += 256;
    }
    /* until the run is over and its package written (the worker's thread) */
    bool runToEnd(double maxSeconds)
    {
        int64_t limit = (int64_t)(maxSeconds * 48000.0);
        int b = 0;
        while (t < limit) {
            block();
            if (++b % 16 == 0)
                p.messageThreadWork();
            auto s = p.session;
            if (!p.running() && s != nullptr && s->packed.load() && p.lastZip.existsAsFile())
                return true;
            if (!p.running() && s != nullptr && !s->packed.load())
                juce::Thread::sleep(1);
        }
        return false;
    }
};

static void quickPlan(CopycatProcessor &p, std::initializer_list<int> groups)
{
    p.setParam("match", 0.0f), p.setParam("twin", 0.0f);
    for (int g = 0; g < cc::kTestGroups; ++g)
        p.setParam(CopycatProcessor::gid(g), 0.0f);
    for (int g : groups)
        p.setParam(CopycatProcessor::gid(g), 1.0f);
    p.setParam("detail", 0.0f);
    p.setParam("tail", 4.0f);
}

/* START: MAP CHECK first, then the run by itself (the last line said) */
static juce::String startRun(CopycatProcessor &p, Rig &rig)
{
    auto msg = p.start();
    for (int k = 0; k < 2 && !msg.startsWith("Running"); ++k) {
        for (int i = 0; i < 48000 * 400 / 256 && p.mapping.load(); ++i) {
            rig.block();
            if (i % 8 == 0)
                p.messageThreadWork();
        }
        msg = p.takeMessage().fromFirstOccurrenceOf("Running", true, false);
        if (msg.isEmpty())
            msg = p.start();   /* (held: the simulated synth lacks a knob; again records anyway) */
    }
    return msg;
}

static int selftest()
{
    {
        CopycatProcessor p;
        p.setPlayConfigDetails(2, 2, 48000.0, 256);
        p.prepareToPlay(48000.0, 256);
        p.label = "SELFTEST REV2";
        quickPlan(p, {cc::G_WAVES, cc::G_FILTER, cc::G_AMP});
        Rig rig(p);
        /* LEVEL CHECK: one note, a good level */
        check(p.levelCheck().startsWith("LEVEL CHECK"), "level check starts");
        for (int i = 0; i < 48000 * 20 / 256 && (p.running() || p.checking.load()); ++i) {   /* (a second of noise floor first, then the note, a chord, full resonance) */
            rig.block();
            if (i % 8 == 0)
                p.messageThreadWork();
        }
        p.messageThreadWork();
        check(p.checkResult.contains("dB") && !p.checkResult.contains("nothing heard"), ("level check: " + p.checkResult).toRawUTF8());

        /* a whole (quick) run: every step recorded, the package written */
        auto msg = startRun(p, rig);
        check(msg.startsWith("Running"), ("start: " + msg).toRawUTF8());
        const bool done = rig.runToEnd(60.0 * 8.0);
        check(done, "the run finished and its ZIP was written");
        auto s = p.session;
        if (s != nullptr) {
            check(s->finished.load() == (int)s->plan.size(), "every step recorded");
            auto prof = juce::JSON::parse(s->folder.getChildFile("profile.json"));
            check(prof.getProperty("format", "").toString() == "c0pyc4t-profile", "profile.json written");
            auto *steps = prof.getProperty("steps", {}).getArray();
            check(steps != nullptr && steps->size() == (int)s->plan.size(), "profile.json: every step");
            check(s->folder.getChildFile("report.html").existsAsFile(), "report.html written");
            check(s->folder.getChildFile("wav").findChildFiles(juce::File::findFiles, false, "*.wav").size() == (int)s->plan.size(), "a WAV for every step");
            juce::ZipFile z(p.lastZip);
            check(z.getNumEntries() == (int)s->plan.size() + 3, "the ZIP holds the WAVs, profile.json, report.html, README.txt");
            auto f = s->chart(ccp::C_FILTER);
            check(!f.empty(), "the filter's curve is there");
            /* the cutoff rises with the knob (reso 0) */
            bool up = true;
            for (auto &sr : f.series)
                if (sr.name == "RESO 0 %") {
                    auto pts = sr.pts;
                    std::sort(pts.begin(), pts.end());
                    for (size_t i = 1; i < pts.size(); ++i)
                        if (pts[i].first > 0.2f && pts[i].second < pts[i - 1].second * 0.97f)
                            up = false;
                }
            check(up, "the cutoff rises with the knob");
            check(!s->chart(ccp::C_AMP).empty(), "the amp envelope's curve is there");
            /* (the test's own files go again) */
            s->folder.deleteRecursively();
            p.lastZip.deleteFile();
        }

        /* LEARN: an NRPN turned on the synth becomes the role's */
        p.learn(cc::R_DRIVE);
        juce::MidiBuffer m;
        for (int v = 0; v <= 200; v += 20) {
            m.clear();
            m.addEvent(juce::MidiMessage::controllerEvent(1, 99, 1), 0);
            m.addEvent(juce::MidiMessage::controllerEvent(1, 98, 7), 1);
            m.addEvent(juce::MidiMessage::controllerEvent(1, 6, v >> 7), 2);
            m.addEvent(juce::MidiMessage::controllerEvent(1, 38, v & 127), 3);
            rig.block(&m);
        }
        juce::Thread::sleep(1600);
        p.messageThreadWork();
        const auto &d = p.device.ctl[cc::R_DRIVE];
        check(d.kind == cc::K_NRPN && d.number == 135 && d.hi == 200 && !d.msbOnly, "LEARN: NRPN 135 (0 - 200) taken");
        check(p.learnRole.load() < 0, "LEARN: done");
        check(p.edited(), "the device shows itself edited");

        /* the state: saved, loaded into another, saved again - the same */
        p.channel = 5;
        juce::MemoryBlock a, b;
        p.getStateInformation(a);
        CopycatProcessor q;
        q.setStateInformation(a.getData(), (int)a.getSize());
        q.getStateInformation(b);
        check(a == b, "state: round trip");
        check(q.channel.load() == 5 && q.label == "SELFTEST REV2" && q.device.ctl[cc::R_DRIVE].number == 135, "state: the synth and its device come back");
        {
            auto *g = q.param(CopycatProcessor::gid(0));
            g->setValueNotifyingHost(0.69f);
            juce::MemoryBlock m1;
            q.getStateInformation(m1);
            g->setValueNotifyingHost(0.71f);
            q.setStateInformation(m1.getData(), (int)m1.getSize());
            check(std::fabs(g->getValue() - 1.0f) < 0.01f, "state: an on / off parameter restored exactly");
        }
        {
            /* a project saved with 3.0: its Take 5 went half the way, and DRIVE was learned on OVERDRIVE */
            cc::Device t5;
            for (auto &x : cc::builtInDevices())
                if (x.name == "SEQUENTIAL TAKE 5")
                    t5 = x;
            auto v = ccp::deviceToVar(t5);
            v.getDynamicObject()->setProperty("version", 1);
            v.getDynamicObject()->removeProperty("panelBuiltIn");
            v.getDynamicObject()->setProperty("panel", juce::Array<juce::var>{"REST: 31@0", "FILTER/RESONANCE: 31 0-127"});
            v["controls"]["resonance"].getDynamicObject()->setProperty("hi", 127);
            v["controls"]["drive"].getDynamicObject()->setProperty("number", 35);
            cc::Device got;
            check(ccp::deviceFromVar(v, got) && got.mended && got.ctl[cc::R_RESO].hi == 255 && got.ctl[cc::R_DRIVE].number == 32 && got.panelText == t5.panelText,
                  "an old project's Take 5 comes back with today's numbers");
            t5.panelText = {"REST: 31@0", "FILTER/RESONANCE: 31 0-200"};
            check(ccp::deviceFromVar(ccp::deviceToVar(t5), got) && got.panelText == t5.panelText, "a table of one's own stays");
        }
    }
    {
        /* SOUND MATCH: the INIT after a GO, the programs, the moving knobs; a package marked as such */
        CopycatProcessor p;
        p.setPlayConfigDetails(2, 2, 48000.0, 256);
        p.prepareToPlay(48000.0, 256);
        p.label = "SELFTEST MATCH";
        p.setParam("match", 1.0f), p.setParam("twin", 0.0f);
        p.presetFirst = 3, p.presetCount = 2;
        Rig rig(p);
        const auto msg = p.start();
        check(msg.startsWith("SOUND MATCH"), ("sound match: " + msg).toRawUTF8());
        int gos = 0;
        for (int i = 0; i < 48000 * 300 / 256 && !(p.session != nullptr && p.session->packed.load()); ++i) {
            rig.block();
            if (i % 8 == 0)
                p.messageThreadWork();
            if (p.waiting() && i % 64 == 0)
                p.go(), ++gos;
            if (!p.running())
                juce::Thread::sleep(1);
        }
        auto s = p.session;
        check(s != nullptr && s->packed.load() && s->finished.load() == (int)s->plan.size(), "sound match: every step recorded and packed");
        check(gos >= 1, "sound match: waits for the INIT to be loaded");
        if (s != nullptr) {
            auto prof = juce::JSON::parse(s->folder.getChildFile("profile.json"));
            check(prof.getProperty("mode", "").toString() == "sound_match", "sound match: marked in profile.json");
            s->folder.deleteRecursively();
            p.lastZip.deleteFile();
        }
    }
    {
        /* TWIN SCAN: MAP CHECK, the INIT after a GO, the voices, every knob, looking closer, checks and sounds */
        CopycatProcessor p;
        p.setPlayConfigDetails(2, 2, 48000.0, 256);
        p.prepareToPlay(48000.0, 256);
        p.label = "SELFTEST TWIN";
        check(p.twinOn(), "twin scan: what a new C0PYC4T offers first");
        p.setParam("detail", 0.0f), p.setParam("hold", 0.5f), p.setParam("tail", 2.0f);
        p.presetFirst = 3, p.presetCount = 1;
        Rig rig(p);
        juce::String msg = p.start();
        for (int k = 0; k < 2 && !msg.startsWith("TWIN SCAN"); ++k) {
            for (int i = 0; i < 48000 * 400 / 256 && p.mapping.load(); ++i) {
                rig.block();
                if (i % 8 == 0)
                    p.messageThreadWork();
            }
            msg = p.takeMessage().fromFirstOccurrenceOf("TWIN SCAN", true, false);
            if (msg.isEmpty())
                msg = p.start();
        }
        check(msg.startsWith("TWIN SCAN"), ("twin scan: " + msg).toRawUTF8());
        int gos = 0;
        std::set<juce::String> lines;
        const std::vector<juce::uint8> rest{0xF0, 1, 0x35, 3, 0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2, 3, 4, 5, 6, 7, 0xF7};
        auto other = rest;
        other[7] = 99;
        for (int i = 0; i < 48000 * 3000 / 256 && !(p.session != nullptr && p.session->packed.load()); ++i) {
            rig.block();
            if (i % 8 == 0)
                p.messageThreadWork(), lines.insert(p.twinLine);
            if (p.waiting() && i % 64 == 0) {
                p.go();
                if (++gos == 1)   /* (what a synth with SysEx would have sent: at rest, one number taken, one not) */
                    p.session->addDump(1000, rest), p.session->addDump(1001, other), p.session->addDump(1002, rest);
            }
            if (!p.running() || p.runner.hungry())
                juce::Thread::sleep(1);
        }
        auto s = p.session;
        check(s != nullptr && s->packed.load() && s->finished.load() == (int)s->plan.size(), "twin scan: every step recorded and packed");
        check(gos == 1 && lines.size() >= 4, "twin scan: one GO, then through all its parts by itself");
        if (s != nullptr) {
            auto prof = juce::JSON::parse(s->folder.getChildFile("profile.json"));
            auto tw = prof.getProperty("twin", {});
            check(prof.getProperty("mode", "").toString() == "twin_scan" && tw.getProperty("knobs", {}).size() > 25, "twin scan: every knob in profile.json");
            auto rb = tw.getProperty("readBack", {});
            check(rb.size() == 2 && rb[0].getProperty("bytes", {}).size() == 1 && (int)rb[0].getProperty("bytes", {})[0][0] == 2 && (int)rb[0].getProperty("bytes", {})[0][2] == 99,
                  "twin scan: READ BACK finds a number's byte");
            juce::String checks;
            for (auto &c : s->checks)
                checks << juce::String(c) << "\n";
            check(checks.contains("NOT TAKEN: OSC 2 FINE BESIDE OSC 1"), "twin scan: a number the synth did not take is named");
            juce::int64 bytes = 0, samples = 0;
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            for (auto &f : s->folder.getChildFile("wav").findChildFiles(juce::File::findFiles, false)) {
                std::unique_ptr<juce::AudioFormatReader> r(fm.createReaderFor(f));
                if (r != nullptr)
                    bytes += f.getSize(), samples += r->lengthInSamples;
            }
            std::printf("      %d steps, %.0f s recorded, ZIP %.0f MB\n", (int)s->plan.size(), (double)samples / 48000.0, (double)s->zipFile.getSize() / 1.0e6);
            check(samples > 48000 * 200, "twin scan: its recordings can be read");
            if (std::getenv("KEEP") == nullptr)
                s->folder.deleteRecursively(), p.lastZip.deleteFile();
        }
    }
    {
        /* STOP in the middle: idle, the finished steps packed */
        CopycatProcessor p;
        p.setPlayConfigDetails(2, 2, 48000.0, 256);
        p.prepareToPlay(48000.0, 256);
        p.label = "SELFTEST STOP";
        quickPlan(p, {cc::G_FILTER});
        Rig rig(p);
        startRun(p, rig);
        for (int i = 0; i < 48000 * 6 / 256; ++i) {
            rig.block();
            if (i % 16 == 0)
                p.messageThreadWork();
        }
        p.stop();
        rig.block();
        bool packed = false;
        for (int i = 0; i < 400 && !packed; ++i) {
            p.messageThreadWork();
            juce::Thread::sleep(5);
            packed = p.session != nullptr && p.session->packed.load() && p.lastZip.existsAsFile();
        }
        check(!p.running(), "STOP: idle");
        check(packed && p.session->stopped.load() && p.lastZip.existsAsFile(), "STOP: the finished steps packed");
        if (p.session != nullptr)
            p.session->folder.deleteRecursively();
        p.lastZip.deleteFile();
    }
    {
        /* the editor opened and closed a few times (no hang, nothing left behind) */
        CopycatProcessor p;
        for (int i = 0; i < 3; ++i) {
            std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
            auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 0.5f);
            ed.reset();
        }
        check(true, "editor: opened and closed three times");
    }
    std::printf(fails ? "SELFTEST FAILED (%d)\n" : "SELFTEST OK\n", fails);
    return fails ? 1 : 0;
}

static bool writePng(const juce::Image &img, const juce::String &path)
{
    juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(path);
    f.deleteFile();
    juce::FileOutputStream os(f);
    return juce::PNGImageFormat().writeImageToStream(img, os);
}

/* a processor that has measured something: a quick run against the simulated synth, stopped part way (the screen
 * shows a run going on) */
static void demo(CopycatProcessor &proc, Rig &rig, double seconds)
{
    proc.label = "REV2 16 #2041";
    proc.setParam("match", 0.0f), proc.setParam("twin", 0.0f);
    proc.setParam("detail", 1.0f);
    for (int g = 0; g < cc::kTestGroups; ++g)
        proc.setParam(CopycatProcessor::gid(g), g == cc::G_DRIVE ? 0.0f : 1.0f);
    proc.setParam(CopycatProcessor::gid(cc::G_WAVES), 0.0f);
    startRun(proc, rig);
    const int blocks = (int)(seconds * 48000.0 / 256.0);
    for (int i = 0; i < blocks; ++i) {
        rig.block();
        if (i % 16 == 0)
            proc.messageThreadWork();
    }
    for (int i = 0; i < 200 && proc.session != nullptr && proc.session->pending.load() > 0; ++i)
        juce::Thread::sleep(5);
    proc.messageThreadWork();
}

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 1 && juce::String(argv[1]) == "--selftest")
        return selftest();

    CopycatProcessor proc;
    proc.setPlayConfigDetails(2, 2, 48000.0, 256);
    proc.prepareToPlay(48000.0, 256);
    Rig rig(proc);

    if (argc > 1 && juce::String(argv[1]) == "bench") {
        std::unique_ptr<juce::AudioProcessorEditor> be(proc.createEditor());
        auto &pn = dynamic_cast<CopycatEditor *>(be.get())->getPanel();
        auto frame = [&](float sc, juce::Rectangle<float> view) {
            juce::Image img(juce::Image::ARGB, juce::jmax(1, (int)(view.getWidth() * sc)), juce::jmax(1, (int)(view.getHeight() * sc)), true);
            juce::Graphics g(img);
            g.addTransform(juce::AffineTransform::translation(-view.getX(), -view.getY()).scaled(sc));
            auto t0 = juce::Time::getMillisecondCounterHiRes();
            pn.paintEntireComponent(g, true);
            return juce::Time::getMillisecondCounterHiRes() - t0;
        };
        const juce::Rectangle<float> all(0, 0, (float)cui::Panel::W, (float)cui::Panel::H);
        double first = frame(1.0f, all), worst = 0, sum = 0;
        for (int i = 0; i < 20; ++i) {
            double ms = frame(1.0f + 0.05f * (float)i, all);
            worst = juce::jmax(worst, ms), sum += ms;
        }
        std::printf("first paint %.0f ms; resize: avg %.0f ms, worst %.0f ms a frame\n", first, sum / 20, worst);
        juce::Thread::sleep(400);
        frame(1.0f, all);
        double s2 = 0;
        for (int i = 0; i < 10; ++i)
            s2 += frame(1.0f, all);
        std::printf("a repaint at rest, the same size: %.1f ms\n", s2 / 10);
        return 0;
    }

    if (argc > 2 && juce::String(argv[1]) == "manshot") {
        /* the manual's pictures: full.png (the editor at 1.25x) and sections.json (each section's area and its name's tab,
         * in full.png's pixels); TIPALL=1: every control's tooltip */
        demo(proc, rig, 40.0);
        juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
        dir.createDirectory();
        if (auto *dv = getenv("DEVICE")) /* (a device by its index: the panel for a drum machine) */
        {
            proc.stop();
            proc.device = cc::builtInDevices()[(size_t)juce::String(dv).getIntValue()];
            proc.deviceChanged();
        }
        std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
        ed->setSize(cui::Panel::W, cui::Panel::H + cui::Bar::H);
        auto *ce = dynamic_cast<CopycatEditor *>(ed.get());
        auto &pn = ce->getPanel();
        pn.poll();
        const float sc = 1.25f;
        auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, sc);
        writePng(img, juce::String(argv[2]) + "/full.png");
        juce::String js = "{\"sections\": [";
        auto secs = pn.zoomSections();
        for (size_t i = 0; i < secs.size(); ++i) {
            auto a = secs[i].area.translated(0.0f, (float)cui::Bar::H) * sc, t = secs[i].tab.translated(0.0f, (float)cui::Bar::H) * sc;
            js << (i ? ", " : "") << "{\"area\": [" << a.getX() << ", " << a.getY() << ", " << a.getWidth() << ", " << a.getHeight() << "], \"tab\": [" << t.getX() << ", "
               << t.getY() << ", " << t.getWidth() << ", " << t.getHeight() << "]}";
        }
        js << "]}";
        dir.getChildFile("sections.json").replaceWithText(js);
        if (getenv("TIPALL")) {
            auto &tw = ce->getTips();
            int all = 0, lined = 0;
            std::function<void(juce::Component &)> walk = [&](juce::Component &k) {
                for (auto *ch : k.getChildren()) {
                    auto t = tw.getTipFor(*ch);
                    if (t.isNotEmpty()) {
                        ++all;
                        if (t.containsChar('\n'))
                            ++lined;
                        std::printf("TIP %s\n", t.replace("\n", " | ").toRawUTF8());
                    }
                    walk(*ch);
                }
            };
            walk(*ed);
            std::printf("TIPS %d with a line of %d\n", lined, all);
        }
        proc.stop();
        if (auto s = proc.session)
            s->folder.deleteRecursively();
        return 0;
    }
    const bool film = argc > 2 && juce::String(argv[1]) == "film";
    if (!film)
        demo(proc, rig, 95.0);
    if (film) {
        /* the homepage's film: 16 s, 30 fps, 1280 wide - the simple view's five steps:
         * SETUP 0 s, LEVEL 2.5 s, MAP CHECK 5.5 s, RECORD 8.5 s, SEND 13 s */
        juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
        out.createDirectory();
        proc.label = "REV2 16 #2041";
        proc.setParam("detail", 0.0f);
        for (int g = 0; g < cc::kTestGroups; ++g)
            proc.setParam(CopycatProcessor::gid(g), (g == cc::G_FILTER || g == cc::G_AMP || g == cc::G_LFO) ? 1.0f : 0.0f);
        std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
        auto *pe = dynamic_cast<CopycatEditor *>(ed.get());
        auto &pn = pe->getPanel();
        const float VW = 1280.0f, VH = 2.0f * std::round(VW * (float)ed->getHeight() / (float)ed->getWidth() * 0.5f);
        const int fps = 30, frames = 16 * fps;
        for (int f = 0; f < frames; ++f) {
            const float t = (float)f / (float)fps;
            if (f == (int)(2.5f * fps))
                proc.levelCheck();
            if (f == (int)(5.5f * fps)) {
                proc.stop();
                for (int b = 0; b < 40; ++b) {
                    rig.block();
                    proc.messageThreadWork();
                }
                proc.mapCheck();
            }
            if (f == (int)(8.5f * fps)) {   /* (MAP CHECK to its end; RECORD: what there is to choose, then TWIN SCAN) */
                for (int b = 0; b < 48000 * 400 / 256 && proc.mapping.load(); ++b) {
                    rig.block();
                    if (b % 8 == 0)
                        proc.messageThreadWork();
                }
                proc.setParam("twin", 1.0f), proc.setParam("hold", 0.5f), proc.setParam("tail", 2.0f);
                proc.presetCount = 1;
                proc.deviceChanged();
            }
            if (f == (int)(9.7f * fps))
                for (int k = 0; k < 3 && !(proc.running() && !proc.mapping.load()); ++k) {
                    proc.start();
                    for (int b = 0; b < 48000 * 400 / 256 && proc.mapping.load(); ++b) {
                        rig.block();
                        if (b % 8 == 0)
                            proc.messageThreadWork();
                    }
                }
            if (proc.waiting() && t > 10.5f)
                proc.go();
            if (f == 13 * fps)
                for (int b = 0; b < 48000 * 1500 / 256 && !(proc.session != nullptr && proc.session->packed.load()); ++b) {
                    rig.block();
                    if (b % 8 == 0)
                        proc.messageThreadWork();
                    if (!proc.running() || proc.runner.hungry())
                        juce::Thread::sleep(1);
                }
            const int step = t < 2.5f ? 0 : (t < 5.5f ? 1 : (t < 8.5f ? 2 : (t < 13.0f || !proc.lastZip.existsAsFile() ? 3 : 4)));
            pe->getFlow().refresh();   /* (the view's own timer: the results it shows) */
            pe->getFlow().showStep(step);
            /* the synth plays faster than the film runs */
            const int per = t < 2.5f ? 4 : (t >= 10.5f && t < 13.0f ? 1700 : 30);   /* (the run: about a quarter of an hour in 2.5 s) */
            for (int b = 0; b < per; ++b) {
                rig.block();
                if (per > 100 && b % 8 == 0) {
                    proc.messageThreadWork();
                    if (proc.runner.hungry())
                        juce::Thread::sleep(1);
                }
            }
            proc.messageThreadWork();
            juce::Thread::sleep(2);
            pn.poll();
            juce::Image img(juce::Image::RGB, (int)VW, (int)VH, true);
            {
                juce::Graphics g(img);
                g.addTransform(juce::AffineTransform::scale(VW / (float)ed->getWidth()));
                ed->paintEntireComponent(g, true);
            }
            writePng(img, juce::String(argv[2]) + "/f" + juce::String(f).paddedLeft('0', 4) + ".png");
        }
        std::printf("wrote %d frames into %s\n", frames, out.getFullPathName().toRawUTF8());
        proc.stop();
        return 0;
    }

    juce::String out = argc > 1 ? argv[1] : "c0pyc4t.png";
    float scale = argc > 2 ? (float)std::atof(argv[2]) : 1.0f;
    if (std::getenv("MATCH") != nullptr)
        proc.setParam("match", 1.0f), proc.deviceChanged();
    if (std::getenv("TWIN") != nullptr)
        proc.setParam("twin", 1.0f), proc.deviceChanged();
    if (std::getenv("DEEP") != nullptr) {   /* (RECORD with DEEP SCAN chosen) */
        proc.setParam("deep", 1.0f);
        proc.setParam("detail", 2.0f);
        proc.deviceChanged();
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    ed->setSize(cui::Panel::W, cui::Panel::H + cui::Bar::H);
    auto &pn = dynamic_cast<CopycatEditor *>(ed.get())->getPanel();
    pn.poll();
    if (std::getenv("EXPERT") != nullptr)   /* (the expert view) */
        dynamic_cast<CopycatEditor *>(ed.get())->setView(true);
    if (std::getenv("IDLE") != nullptr)   /* (not running) */
        proc.runner.state = cc::Runner::IDLE;
    if (auto *fs = std::getenv("FLOWSTEP"))   /* (the simple view at a step) */
        dynamic_cast<CopycatEditor *>(ed.get())->getFlow().showStep(std::atoi(fs));
    auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, scale);
    bool ok = writePng(img, out);
    std::printf("%s %s (%dx%d)\n", ok ? "wrote" : "FAILED", out.toRawUTF8(), img.getWidth(), img.getHeight());
    const char *tag[4] = {"synth", "tests", "input", "run"};
    auto secs = pn.zoomSections();
    for (size_t i = 0; i < secs.size() && i < 4; ++i) {
        auto r = secs[i].area.getUnion(secs[i].tab).expanded(10.0f);
        const float z = juce::jmin(2.2f, 1500.0f / r.getWidth());
        juce::Image si(juce::Image::ARGB, (int)(r.getWidth() * z), (int)(r.getHeight() * z), true);
        juce::Graphics g(si);
        g.addTransform(juce::AffineTransform::translation(-r.getX(), -r.getY()).scaled(z));
        pn.paintEntireComponent(g, true);
        auto name = out.upToLastOccurrenceOf(".png", false, false) + "-" + tag[i] + ".png";
        writePng(si, name);
        std::printf("wrote %s\n", name.toRawUTF8());
    }
    /* the screen's other pages, on the RUN section */
    {
        auto r = secs[3].area.getUnion(secs[3].tab).expanded(10.0f);
        for (int page : {1, 2}) {
            pn.showPage(page);
            const float z = 1.6f;
            juce::Image si(juce::Image::ARGB, (int)(r.getWidth() * z), (int)(r.getHeight() * z), true);
            juce::Graphics g(si);
            g.addTransform(juce::AffineTransform::translation(-r.getX(), -r.getY()).scaled(z));
            pn.paintEntireComponent(g, true);
            auto name = out.upToLastOccurrenceOf(".png", false, false) + (page == 1 ? "-curves.png" : "-steps.png");
            writePng(si, name);
            std::printf("wrote %s\n", name.toRawUTF8());
        }
    }
    proc.stop();
    if (auto s = proc.session)
        s->folder.deleteRecursively();
    ed.reset();
    return ok ? 0 : 1;
}
