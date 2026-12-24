// SPDX-License-Identifier: AGPL-3.0-only
#include "PresetStore.h"

#include <algorithm>
#include <cmath>

#include "FactoryPresets.h"
#include "Strings.h"

namespace confine
{
namespace
{
constexpr auto kOtherTag = "OTHER"; // in the session state: the preset of the slot not shown
constexpr std::size_t kMaxFileStemBytes = 200; // file systems stop at 255 bytes, suffix and extension included
constexpr int kUserCategory = static_cast<int> (ui::strings::kCategoryNames.size()) - 1;

bool sameName (const juce::String& a, const juce::String& b) { return a.equalsIgnoreCase (b); }

// Whether two values of a parameter are further apart than a save and a reload can make them.
bool differs (Param param, double a, double b)
{
    // Round-trip noise must never mask a change of mode.
    const auto mode = [param] (double v)
    {
        switch (param)
        {
            case Param::decay:   return v >= params::kDecayInfiniteFromS;
            case Param::lowCut:  return v < params::kLowCutOffBelowHz;
            case Param::highCut: return v > params::kHighCutOffAboveHz;
            case Param::shape:   return std::abs (v) < params::kShapeDirectBelow || v <= infoOf (param).min;
            default:             return false;
        }
    };
    if (mode (a) != mode (b))
        return true;
    return std::abs (a - b) > presetfile::kRoundTripTolerance * std::max ({ 1.0, std::abs (a), std::abs (b) });
}

PresetStore::Error checkName (const juce::String& clean)
{
    if (clean.isEmpty())
        return PresetStore::Error::emptyName;
    if (clean.length() > presetfile::kMaxNameLength)
        return PresetStore::Error::nameTooLong;
    return PresetStore::Error::none;
}

juce::String fileStem (const juce::String& name)
{
    auto stem = juce::File::createLegalFileName (name).trimCharactersAtStart (". ").trimEnd();
    while (stem.getNumBytesAsUTF8() > kMaxFileStemBytes)
        stem = stem.dropLastCharacters (1);
    return stem.isEmpty() ? juce::String ("Preset") : stem;
}

// " 2", " 3"... within the length a name may have.
juce::String numbered (const juce::String& name, int number)
{
    const auto suffix = " " + juce::String (number);
    return name.substring (0, presetfile::kMaxNameLength - suffix.length()) + suffix;
}
} // namespace

//==============================================================================
PresetStore::PresetStore (juce::File userDirectory) : directory_ (std::move (userDirectory)) { rescan(); }

juce::File PresetStore::defaultUserDirectory()
{
    const auto data = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    return data.getChildFile ("Audio/Presets/Confine Project/Confine"); // ~/Library/Audio/Presets
   #else
    return data.getChildFile ("Confine/Presets");
   #endif
}

void PresetStore::rescan()
{
    presets_ = factoryPresets();
    factoryCount_ = static_cast<int> (presets_.size());
    files_.clear();
    unreadable_ = 0;

    auto found = directory_.findChildFiles (juce::File::findFiles, false,
                                            juce::String ("*") + presetfile::kExtension);
    found.sort(); // the same file keeps the same name from one scan to the next

    juce::StringArray taken;
    for (const auto& preset : presets_)
        taken.add (preset.name.toLowerCase());

    std::vector<std::pair<Preset, juce::File>> user;
    for (const auto& file : found)
    {
        auto preset = presetfile::fromFile (file);
        if (! preset)
        {
            ++unreadable_;
            continue;
        }
        const auto wanted = preset->name;
        for (int n = 2; taken.contains (preset->name.toLowerCase()); ++n)
            preset->name = numbered (wanted, n);
        taken.add (preset->name.toLowerCase());
        preset->category = kUserCategory;
        user.emplace_back (std::move (*preset), file);
    }

    std::sort (user.begin(), user.end(),
               [] (const auto& a, const auto& b) { return a.first.name.compareNatural (b.first.name) < 0; });
    for (auto& [preset, file] : user)
    {
        presets_.push_back (std::move (preset));
        files_.push_back (file);
    }
}

int PresetStore::size() const noexcept { return static_cast<int> (presets_.size()); }
const Preset& PresetStore::get (int index) const { return presets_.at (static_cast<std::size_t> (index)); }
bool PresetStore::isFactory (int index) const noexcept { return index >= 0 && index < factoryCount_; }

int PresetStore::indexOfName (const juce::String& name) const noexcept
{
    for (int i = 0; i < size(); ++i)
        if (sameName (presets_[static_cast<std::size_t> (i)].name, name))
            return i;
    return -1;
}

juce::File PresetStore::freeFileFor (const juce::String& name) const
{
    const auto stem = fileStem (name);
    auto file = directory_.getChildFile (stem + presetfile::kExtension);
    for (int n = 2; file.exists(); ++n)
        file = directory_.getChildFile (stem + " " + juce::String (n) + presetfile::kExtension);
    return file;
}

PresetStore::Error PresetStore::write (const juce::File& file, const Preset& preset) const
{
    // replaceWithText goes through a temporary file: a failure leaves the old preset whole.
    if (directory_.createDirectory().failed() || ! file.replaceWithText (presetfile::toText (preset)))
        return Error::cannotWrite;
    return Error::none;
}

PresetStore::Error PresetStore::saveUser (const juce::String& name, const ParameterValues& values, bool overwrite)
{
    Preset preset;
    preset.name = presetfile::cleanName (name);
    preset.category = kUserCategory;
    preset.values = values;
    if (const auto error = checkName (preset.name); error != Error::none)
        return error;

    rescan(); // another instance may have written since the last one
    const int existing = indexOfName (preset.name);
    if (isFactory (existing))
        return Error::readOnly;
    if (existing >= 0 && ! overwrite)
        return Error::nameTaken;

    const auto file = existing >= 0 ? files_[static_cast<std::size_t> (existing - factoryCount_)]
                                    : freeFileFor (preset.name);
    const auto error = write (file, preset);
    if (error == Error::none)
        rescan();
    return error;
}

PresetStore::Error PresetStore::rename (int index, const juce::String& newName)
{
    if (isFactory (index))
        return Error::readOnly;
    if (index < 0 || index >= size())
        return Error::cannotWrite;

    const auto oldName = get (index).name;
    const auto newClean = presetfile::cleanName (newName);
    if (const auto error = checkName (newClean); error != Error::none)
        return error;

    // The files may have changed under another instance: find the preset again by its name.
    rescan();
    index = indexOfName (oldName);
    if (index < 0)
        return Error::cannotWrite;
    auto preset = get (index);
    preset.name = newClean;
    const int existing = indexOfName (preset.name);
    if (existing >= 0 && existing != index)
        return Error::nameTaken;

    const auto file = files_[static_cast<std::size_t> (index - factoryCount_)];
    if (! file.existsAsFile())
        return Error::cannotWrite;
    if (const auto error = write (file, preset); error != Error::none)
        return error;

    // The name is in the file; its file name only follows when it can. A change of case alone stays put,
    // as the two names are one file on macOS.
    if (! sameName (file.getFileNameWithoutExtension(), fileStem (preset.name)))
        file.moveFileTo (freeFileFor (preset.name));
    rescan();
    return Error::none;
}

PresetStore::Error PresetStore::remove (int index)
{
    if (isFactory (index))
        return Error::readOnly;
    if (index < 0 || index >= size())
        return Error::cannotDelete;
    const auto name = get (index).name;
    rescan(); // the file at this place may hold another preset by now
    index = indexOfName (name);
    if (index < 0 || ! files_[static_cast<std::size_t> (index - factoryCount_)].deleteFile())
        return Error::cannotDelete;
    rescan();
    return Error::none;
}

//==============================================================================
PresetSession::PresetSession (PresetStore& s, ParameterSet& p) : store_ (s), parameters_ (p) {}

void PresetSession::load (int index)
{
    if (index < 0 || index >= store_.size())
        return;
    const auto preset = store_.get (index);
    const bool keepMix = isMixLocked();
    const auto generation = [this]
    {
        const juce::ScopedLock guard (lock_);
        return generation_;
    };
    const auto session = generation();

    // No lock while writing: the host is called back and may ask for the state from another thread.
    {
        const ParameterSet::ScopedAction action (parameters_);
        for (std::size_t i = 0; i < kNumParams; ++i)
        {
            const auto param = static_cast<Param> (i);
            if (param == Param::bypass || (param == Param::mix && keepMix))
                continue;
            if (generation() != session)
                return; // the host restored a session from inside a callback: it wins
            const double value = param == Param::freeze ? 0.0 : preset.values[i];
            if (differs (param, parameters_.get (param), value))
                parameters_.write (param, value);
        }
    }

    {
        const juce::ScopedLock guard (lock_);
        if (generation_ != session)
            return;
        current() = { preset.name, parameters_.read() };
    }
    changed();
}

void PresetSession::changed() const
{
    if (onChanged)
        onChanged();
}

void PresetSession::showSlot (int slot)
{
    const juce::ScopedLock guard (lock_);
    const auto next = static_cast<std::size_t> (slot == 1 ? 1 : 0);
    if (! made_[next])
        choices_[next] = current();
    made_[next] = true;
    slot_ = static_cast<int> (next);
}

void PresetSession::next()
{
    const int index = currentIndex();
    load (index < 0 ? 0 : (index + 1) % store_.size());
}

void PresetSession::previous()
{
    const int index = currentIndex();
    load (index <= 0 ? store_.size() - 1 : index - 1);
}

int PresetSession::currentIndex() const
{
    const juce::ScopedLock guard (lock_);
    return current().name.isEmpty() ? -1 : store_.indexOfName (current().name);
}

juce::String PresetSession::currentName() const
{
    const juce::ScopedLock guard (lock_);
    return current().name;
}

void PresetSession::setCurrent (int index)
{
    {
        const juce::ScopedLock guard (lock_);
        if (index < 0 || index >= store_.size())
            current() = {};
        else
            current() = { store_.get (index).name, store_.get (index).values };
    }
    changed();
}

void PresetSession::forget (const juce::String& name)
{
    {
        const juce::ScopedLock guard (lock_);
        for (auto& choice : choices_)
            if (sameName (choice.name, name))
                choice = {};
    }
    changed();
}

void PresetSession::replaced (const juce::String& name, const ParameterValues& values)
{
    const juce::ScopedLock guard (lock_);
    for (auto& choice : choices_)
        if (choice.name.isNotEmpty() && sameName (choice.name, name))
            choice.loaded = values;
}

void PresetSession::renameCurrent (const juce::String& from, const juce::String& to)
{
    bool renamed = false;
    {
        const juce::ScopedLock guard (lock_);
        for (auto& choice : choices_)
            if (choice.name.isNotEmpty() && sameName (choice.name, from))
            {
                choice.name = to;
                renamed = true;
            }
    }
    if (renamed)
        changed();
}

bool PresetSession::isModified() const
{
    const juce::ScopedLock guard (lock_);
    if (current().name.isEmpty())
        return false;
    const auto now = parameters_.read();
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        const auto param = static_cast<Param> (i);
        if (param != Param::freeze && param != Param::bypass && differs (param, now[i], current().loaded[i]))
            return true;
    }
    return false;
}

bool PresetSession::isMixLocked() const
{
    const juce::ScopedLock guard (lock_);
    return mixLocked_;
}

void PresetSession::setMixLocked (bool locked)
{
    {
        const juce::ScopedLock guard (lock_);
        mixLocked_ = locked;
    }
    changed();
}

// The values that were loaded are saved too: the mark stays right with a locked Mix, or when the preset
// file has changed or gone since. The slot not shown has its own element.
std::unique_ptr<juce::XmlElement> PresetSession::save() const
{
    const juce::ScopedLock guard (lock_);
    auto state = std::make_unique<juce::XmlElement> (kStateTag);
    state->setAttribute ("mixLocked", mixLocked_ ? 1 : 0);
    const auto write = [] (juce::XmlElement& to, const Choice& choice)
    {
        if (choice.name.isEmpty())
            return;
        to.setAttribute ("name", choice.name);
        presetfile::writeValues (to, choice.loaded);
    };
    write (*state, current());
    const auto other = static_cast<std::size_t> (1 - slot_);
    if (made_[other])
        write (*state->createNewChildElement (kOtherTag), choices_[other]);
    return state;
}

PresetSession::Choice PresetSession::readChoice (const juce::XmlElement& xml)
{
    const auto name = presetfile::cleanName (xml.getStringAttribute ("name"));
    if (name.isEmpty() || name.length() > presetfile::kMaxNameLength)
        return {};
    return { name, presetfile::readValues (xml) };
}

void PresetSession::restore (const juce::XmlElement* state, int activeSlot)
{
    const juce::ScopedLock guard (lock_);
    choices_ = {};
    ++generation_;
    slot_ = activeSlot == 1 ? 1 : 0;
    made_ = { slot_ == 0, slot_ == 1 };
    mixLocked_ = false;
    if (state == nullptr || ! state->hasTagName (kStateTag))
        return;

    mixLocked_ = state->getStringAttribute ("mixLocked") == "1";
    current() = readChoice (*state);
    if (const auto* other = state->getChildByName (kOtherTag))
    {
        const auto index = static_cast<std::size_t> (1 - slot_);
        choices_[index] = readChoice (*other);
        made_[index] = true;
    }
}

} // namespace confine
