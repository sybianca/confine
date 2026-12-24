// SPDX-License-Identifier: AGPL-3.0-only
// The A and B settings of one instance (CONF-37), each with its own history. The live parameters are the
// active slot; the other one is stored here. B starts as a copy of A the first time it is chosen.
// Switching is not a history step. Freeze is common to both, Bypass is never touched (plan J3, D4, D6).
// Registers itself as the gesture listener of the ParameterSet. save() and restore() may run on any host
// thread while the editor is open: every method takes lock_.
#pragma once

#include <array>
#include <functional>
#include <memory>
#include <optional>

#include <juce_core/juce_core.h>

#include "EditHistory.h"

namespace confine
{

class CompareSlots final : public ParameterSet::GestureListener
{
public:
    enum class Slot { a, b };
    static constexpr const char* kStateTag = "COMPARE";

    explicit CompareSlots (ParameterSet&);
    ~CompareSlots() override;

    // Set once by the owner; both are called on the message thread. `onSwitched` runs under lock_, so
    // that what follows the slot changes with it: it must not call the host. `onChanged` runs after the
    // switch, with no lock held.
    std::function<void (int slotIndex)> onSwitched;
    std::function<void()> onChanged;

    // What the parameters are being set to, while an A/B switch, undo or redo is writing them one by one.
    std::optional<ParameterValues> pending() const;

    Slot active() const;
    void select (Slot);

    bool canUndo() const;
    bool canRedo() const;
    void undo();
    void redo();

    // Child of the session state: both slots, not the histories.
    std::unique_ptr<juce::XmlElement> save() const;
    void restore (const juce::XmlElement*); // nullptr: slot A, B not yet made, histories empty

    void gestureBegan (const ParameterValues& before) override;
    void gestureEnded (const ParameterValues& after) override;

private:
    void step (std::optional<ParameterValues> (EditHistory::*) (const ParameterValues&)); // undo or redo
    void write (const ParameterValues&, unsigned generation); // with no lock held

    ParameterSet& parameters_;
    mutable juce::CriticalSection lock_;
    Slot active_ = Slot::a;
    std::array<std::optional<ParameterValues>, 2> stored_;
    std::array<EditHistory, 2> histories_;
    std::optional<ParameterValues> pending_;
    unsigned generation_ = 0; // of the session: restore() starts a new one
};

} // namespace confine
