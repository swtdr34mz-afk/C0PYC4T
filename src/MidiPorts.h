/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (C0PYC4T · SWTD AUDIO) */
/* The synth's MIDI straight through a port, past the DAW: for DAWs that do not pass a plugin's MIDI on (Ableton with
 * an audio effect, for one), for SysEx (most DAWs drop it), and for the app.
 *
 * Out: the audio thread only drops messages (with the time they are due) into a lock-free queue; a thread of its own
 * sends them on time, in order. In: the synth's own knobs (LEARN) come in on the MIDI input's thread and go to a
 * callback. Ports are opened on the message thread. On Windows a port can be open in one program only: one the DAW
 * holds cannot be opened here (the panel shows it). */
#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace ccp
{
/* a short message as JUCE takes it: two bytes for a program change or channel pressure, three for the rest (a third
   byte after a program change would be read as a second one: running status) */
inline juce::MidiMessage toMidi(juce::uint8 a, juce::uint8 b, juce::uint8 c)
{
    const int st = a & 0xF0;
    if (st == 0xC0 || st == 0xD0)
        return juce::MidiMessage(a, b);
    return juce::MidiMessage(a, b, c);
}

class PortOut : private juce::Thread
{
public:
    PortOut() : juce::Thread("C0PYC4T MIDI out") {}
    ~PortOut() override { close(); }

    static juce::StringArray available()
    {
        juce::StringArray s;
        for (auto &d : juce::MidiOutput::getAvailableDevices())
            s.add(d.name);
        return s;
    }
    /* (message thread) the port by its name; empty: none. Returns whether it is open */
    bool use(const juce::String &name)
    {
        if (name == name_ && (out != nullptr || name.isEmpty()))
            return out != nullptr;
        {
            const juce::ScopedLock sl(lock);
            out.reset();
            name_ = name;
            if (name.isNotEmpty())
                for (auto &d : juce::MidiOutput::getAvailableDevices())
                    if (d.name == name) {
                        out = juce::MidiOutput::openDevice(d.identifier);
                        break;
                    }
        }
        if (out != nullptr && !isThreadRunning())
            startThread(juce::Thread::Priority::highest);
        return out != nullptr;
    }
    bool isOpen() const { return out != nullptr; }
    const juce::String &name() const { return name_; }

    /* (audio thread) a message due at ms (juce::Time::getMillisecondCounterHiRes) */
    void push(double ms, juce::uint8 a, juce::uint8 b, juce::uint8 c)
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite(1, s1, n1, s2, n2);
        if (n1 + n2 < 1)
            return;
        buf[(size_t)(n1 > 0 ? s1 : s2)] = {ms, {a, b, c}};
        fifo.finishedWrite(1);
    }
    /* (message thread) a SysEx message, now */
    bool sendSysex(const std::vector<juce::uint8> &data)
    {
        const juce::ScopedLock sl(lock);
        if (out == nullptr || data.size() < 3)
            return false;
        out->sendMessageNow(juce::MidiMessage(data.data(), (int)data.size()));
        return true;
    }
    void close()
    {
        stopThread(2000);
        const juce::ScopedLock sl(lock);
        out.reset();
        name_.clear();
    }

private:
    struct Msg {
        double ms;
        juce::uint8 d[3];
    };
    static constexpr int kQueue = 8192;
    juce::AbstractFifo fifo{kQueue};
    std::array<Msg, kQueue> buf{};
    std::vector<Msg> pending;
    juce::CriticalSection lock;
    std::unique_ptr<juce::MidiOutput> out;
    juce::String name_;

    void run() override
    {
        pending.reserve(kQueue);
        while (!threadShouldExit()) {
            int s1, n1, s2, n2;
            fifo.prepareToRead(fifo.getNumReady(), s1, n1, s2, n2);
            for (int i = 0; i < n1; ++i)
                pending.push_back(buf[(size_t)(s1 + i)]);
            for (int i = 0; i < n2; ++i)
                pending.push_back(buf[(size_t)(s2 + i)]);
            fifo.finishedRead(n1 + n2);
            if (!pending.empty()) {
                const double now = juce::Time::getMillisecondCounterHiRes();
                const juce::ScopedLock sl(lock);
                /* (in order: everything due goes, up to the first that is not; an NRPN's four stay together) */
                /* paced: at most 8 messages a millisecond (two NRPNs); a burst of a step's settings (100 and more) at once
                   is partly lost on some synths (a Take 5 kept its filter open) */
                size_t k = 0;
                for (; k < pending.size() && k < 8; ++k) {
                    auto &m = pending[k];
                    if (m.ms > now + 0.3 && m.ms < now + 2000.0)
                        break;
                    if (out != nullptr)
                        out->sendMessageNow(toMidi(m.d[0], m.d[1], m.d[2]));
                }
                pending.erase(pending.begin(), pending.begin() + (std::ptrdiff_t)k);
            }
            wait(1);
        }
    }
};

class PortIn : private juce::MidiInputCallback
{
public:
    ~PortIn() override { close(); }
    static juce::StringArray available()
    {
        juce::StringArray s;
        for (auto &d : juce::MidiInput::getAvailableDevices())
            s.add(d.name);
        return s;
    }
    std::function<void(const juce::MidiMessage &)> onMessage;   /* (on the MIDI input's thread) */
    bool use(const juce::String &name)
    {
        if (name == name_ && (in != nullptr || name.isEmpty()))
            return in != nullptr;
        close();
        name_ = name;
        if (name.isNotEmpty())
            for (auto &d : juce::MidiInput::getAvailableDevices())
                if (d.name == name) {
                    in = juce::MidiInput::openDevice(d.identifier, this);
                    if (in != nullptr)
                        in->start();
                    break;
                }
        return in != nullptr;
    }
    bool isOpen() const { return in != nullptr; }
    const juce::String &name() const { return name_; }
    void close()
    {
        if (in != nullptr)
            in->stop();
        in.reset();
        name_.clear();
    }

private:
    std::unique_ptr<juce::MidiInput> in;
    juce::String name_;
    void handleIncomingMidiMessage(juce::MidiInput *, const juce::MidiMessage &m) override
    {
        if (onMessage)
            onMessage(m);
    }
};
} // namespace ccp
