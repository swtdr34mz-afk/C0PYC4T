#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

/* Dialogs (synth name, NRPN, waves, save device) open inside the plugin window, centred, and block the panel
   behind them until OK/Cancel. As separate desktop windows they slipped behind the host's window in some DAWs:
   the panel stayed clickable and the dialog kept turning up again later. */
namespace ccdlg
{
inline void show(juce::Component &from, juce::AlertWindow &w, std::function<void(int)> done)
{
    auto *top = from.getTopLevelComponent();
    if (top != nullptr) {
        top->addAndMakeVisible(w);
        w.setCentrePosition(top->getLocalBounds().getCentre());
    }
    juce::Component::SafePointer<juce::AlertWindow> safe(&w);
    w.enterModalState(true, juce::ModalCallbackFunction::create([safe, done = std::move(done)](int r) {
        if (done)
            done(r);
        if (safe != nullptr)
            safe->setVisible(false);
    }), false);
}
} // namespace ccdlg
