// SPDX-License-Identifier: AGPL-3.0-only
// Presets (CONF-36). PresetStore is the list: factory presets then user files. PresetSession is what one
// plug-in instance does with it: current preset, "modified" mark and Mix lock, saved with the session.
// Never used on the audio thread. PresetSession::save and restore may run on any host thread while the
// editor is open: every PresetSession method takes lock_.
#pragma once

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include <juce_core/juce_core.h>

#include "PresetFile.h"

namespace confine
{

class PresetStore
{
public:
    enum class Error { none, emptyName, nameTooLong, nameTaken, readOnly, cannotWrite, cannotDelete };

    explicit PresetStore (juce::File userDirectory); // tests give a temporary one
    static juce::File defaultUserDirectory();

    void rescan();
    int size() const noexcept;
    const Preset& get (int index) const; // factory first, then user presets sorted by name
    bool isFactory (int index) const noexcept;
    int indexOfName (const juce::String& name) const noexcept; // ignores case; -1 when absent
    int unreadableCount() const noexcept { return unreadable_; } // files the last scan skipped

    // Writes a user preset with category "User". `overwrite` replaces a user preset of the same name.
    Error saveUser (const juce::String& name, const ParameterValues&, bool overwrite);
    Error rename (int index, const juce::String& newName);
    Error remove (int index);

private:
    Error write (const juce::File&, const Preset&) const;
    juce::File freeFileFor (const juce::String& name) const;
    juce::File directory_;
    std::vector<Preset> presets_;
    std::vector<juce::File> files_; // of the user presets, in the order of presets_
    int factoryCount_ = 0;
    int unreadable_ = 0;
};

class PresetSession
{
public:
    static constexpr const char* kStateTag = "PRESETS";

    PresetSession (PresetStore&, ParameterSet&);

    PresetStore& store() noexcept { return store_; }

    // Set once by the owner: the preset choice or the Mix lock changed. Called with no lock held.
    std::function<void()> onChanged;

    // A (0) and B (1) each have their preset. A slot shown for the first time is a copy of the other.
    void showSlot (int slot);

    // Loads as one user action. Freeze is switched off, Bypass is left alone, Mix is kept when locked.
    void load (int index);
    void next();     // over the whole list, wrapping (plan J3, D7)
    void previous();

    int currentIndex() const;          // -1: none
    juce::String currentName() const;  // empty: none
    void setCurrent (int index);       // after "Save current"
    void forget (const juce::String& name); // the preset was deleted: neither slot keeps it
    void replaced (const juce::String& name, const ParameterValues&); // saved over: both slots compare to it
    void renameCurrent (const juce::String& from, const juce::String& to); // no-op when `from` is not current
    bool isModified() const;           // any value that a preset holds differs, Output included

    bool isMixLocked() const;
    void setMixLocked (bool);

    // Child of the session state.
    std::unique_ptr<juce::XmlElement> save() const;
    // nullptr: none selected, Mix unlocked. `activeSlot` is the one the session was saved on.
    void restore (const juce::XmlElement*, int activeSlot = 0);

private:
    PresetStore& store_;
    ParameterSet& parameters_;
    mutable juce::CriticalSection lock_;
    struct Choice
    {
        juce::String name; // empty: none
        ParameterValues loaded = defaultValues();
    };
    Choice& current() noexcept { return choices_[static_cast<std::size_t> (slot_)]; }
    const Choice& current() const noexcept { return choices_[static_cast<std::size_t> (slot_)]; }
    static Choice readChoice (const juce::XmlElement&);
    void changed() const;

    std::array<Choice, 2> choices_;
    std::array<bool, 2> made_ { true, false };
    int slot_ = 0;
    unsigned generation_ = 0; // of the session: restore() starts a new one
    bool mixLocked_ = false;
};

} // namespace confine
