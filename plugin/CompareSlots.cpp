// SPDX-License-Identifier: AGPL-3.0-only
#include "CompareSlots.h"

#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>

namespace confine
{
namespace
{
// <COMPARE active="a"><SLOT id="a" pre_delay="40.0" .../><SLOT id="b" .../></COMPARE>
constexpr const char* kSlotTag = "SLOT";
constexpr const char* kIdAttribute = "id";
constexpr const char* kActiveAttribute = "active";
constexpr std::array<const char*, 2> kSlotIds { "a", "b" };

constexpr std::size_t indexOfSlot (CompareSlots::Slot s) noexcept { return static_cast<std::size_t> (s); }

// Freeze is common to both slots and Bypass is never touched: neither is saved.
bool isSaved (std::size_t i) noexcept { return i != indexOf (Param::freeze) && i != indexOf (Param::bypass); }

juce::String attributeName (std::size_t i)
{
    const auto id = params::kAll[i].id;
    return { id.data(), id.size() };
}

// A missing or unreadable value becomes the default, one out of range is clamped.
ParameterValues valuesFrom (const juce::XmlElement& slot)
{
    auto values = defaultValues();
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        if (! isSaved (i))
            continue;
        std::istringstream input (slot.getStringAttribute (attributeName (i)).trim().toStdString());
        input.imbue (std::locale::classic());
        double value = 0.0;
        if (input >> value && input.eof() && std::isfinite (value))
            values[i] = std::clamp (value, params::kAll[i].min, params::kAll[i].max);
    }
    return values;
}
} // namespace

CompareSlots::CompareSlots (ParameterSet& p) : parameters_ (p) { parameters_.setListener (this); }
CompareSlots::~CompareSlots() { parameters_.setListener (nullptr); }

CompareSlots::Slot CompareSlots::active() const
{
    const juce::ScopedLock lock (lock_);
    return active_;
}

// The three actions decide under the lock and write after it: the host is called back while we write,
// and may wait there for a thread that is asking for the state.
void CompareSlots::select (Slot slot)
{
    std::optional<ParameterValues> values;
    unsigned generation = 0;
    {
        const juce::ScopedLock lock (lock_);
        if (slot == active_)
            return;
        const auto live = parameters_.read();
        histories_[indexOfSlot (active_)].end (parameters_.actionResult()); // a gesture still open belongs to the slot left
        stored_[indexOfSlot (active_)] = live;
        active_ = slot;
        values = stored_[indexOfSlot (slot)]; // a slot not made yet is a copy of the live values
        pending_ = values;
        generation = generation_;
        if (onSwitched)
            onSwitched (static_cast<int> (indexOfSlot (slot)));
    }
    if (values)
        write (*values, generation);
    if (onChanged)
        onChanged();
}

void CompareSlots::write (const ParameterValues& values, unsigned generation)
{
    const auto current = [this, generation]
    {
        const juce::ScopedLock lock (lock_);
        return generation == generation_;
    };
    parameters_.restore (values, false, current);
    const juce::ScopedLock lock (lock_);
    pending_.reset();
}

std::optional<ParameterValues> CompareSlots::pending() const
{
    const juce::ScopedLock lock (lock_);
    return pending_;
}

bool CompareSlots::canUndo() const
{
    const juce::ScopedLock lock (lock_);
    return histories_[indexOfSlot (active_)].canUndo();
}

bool CompareSlots::canRedo() const
{
    const juce::ScopedLock lock (lock_);
    return histories_[indexOfSlot (active_)].canRedo();
}

void CompareSlots::undo() { step (&EditHistory::undo); }

void CompareSlots::redo() { step (&EditHistory::redo); }

void CompareSlots::step (std::optional<ParameterValues> (EditHistory::*take) (const ParameterValues&))
{
    std::optional<ParameterValues> values;
    unsigned generation = 0;
    {
        const juce::ScopedLock lock (lock_);
        auto& history = histories_[indexOfSlot (active_)];
        const auto live = parameters_.read();
        history.end (parameters_.actionResult()); // a gesture still open (wheel run) is the step to undo
        values = (history.*take) (live);
        pending_ = values;
        generation = generation_;
    }
    if (values)
        write (*values, generation);
}

std::unique_ptr<juce::XmlElement> CompareSlots::save() const
{
    const juce::ScopedLock lock (lock_);
    auto xml = std::make_unique<juce::XmlElement> (kStateTag);
    xml->setAttribute (kActiveAttribute, kSlotIds[indexOfSlot (active_)]);
    for (std::size_t s = 0; s < stored_.size(); ++s)
    {
        const bool isActive = s == indexOfSlot (active_);
        if (! isActive && ! stored_[s].has_value())
            continue;
        const auto values = isActive ? pending_.value_or (parameters_.read()) : *stored_[s];
        auto* slot = xml->createNewChildElement (kSlotTag);
        slot->setAttribute (kIdAttribute, kSlotIds[s]);
        for (std::size_t i = 0; i < kNumParams; ++i)
            if (isSaved (i))
                slot->setAttribute (attributeName (i), values[i]);
    }
    return xml;
}

// Writes no parameter: the live values, those of the active slot, come with the session state itself.
void CompareSlots::restore (const juce::XmlElement* xml)
{
    const juce::ScopedLock lock (lock_);
    active_ = Slot::a;
    ++generation_; // a switch in progress stops writing
    pending_.reset();
    for (auto& values : stored_)
        values.reset();
    for (auto& history : histories_)
        history.clear();

    if (xml == nullptr || ! xml->hasTagName (kStateTag))
        return;
    if (xml->getStringAttribute (kActiveAttribute) == kSlotIds[indexOfSlot (Slot::b)])
        active_ = Slot::b;
    for (const auto* slot : xml->getChildWithTagNameIterator (kSlotTag))
        for (std::size_t s = 0; s < stored_.size(); ++s)
            if (s != indexOfSlot (active_) && slot->getStringAttribute (kIdAttribute) == kSlotIds[s])
                stored_[s] = valuesFrom (*slot);
}

void CompareSlots::gestureBegan (const ParameterValues& before)
{
    const juce::ScopedLock lock (lock_);
    histories_[indexOfSlot (active_)].begin (before);
}

void CompareSlots::gestureEnded (const ParameterValues& after)
{
    const juce::ScopedLock lock (lock_);
    histories_[indexOfSlot (active_)].end (after);
}

} // namespace confine
