// SPDX-License-Identifier: AGPL-3.0-only
#include "PresetFile.h"

#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>

#include "Strings.h"

namespace confine::presetfile
{
namespace
{
constexpr auto kParamTag = "PARAM";
constexpr int kValueDigits = 9; // enough for a float to survive a text round trip
constexpr juce::juce_wchar kFirstPrintable = 0x20, kDelete = 0x7f;

bool isStored (Param p) noexcept { return p != Param::bypass && p != Param::freeze; }

juce::String idOf (const params::Info& info) { return juce::String (info.id.data(), info.id.size()); }

juce::String categoryName (int index)
{
    const auto last = static_cast<int> (ui::strings::kCategoryNames.size()) - 1;
    return juce::String::fromUTF8 (ui::strings::kCategoryNames[static_cast<std::size_t> (juce::jlimit (0, last, index))]);
}

// An unknown category is the user one, the last.
int categoryIndex (const juce::String& name)
{
    const auto last = static_cast<int> (ui::strings::kCategoryNames.size()) - 1;
    for (int i = 0; i < last; ++i)
        if (name == categoryName (i))
            return i;
    return last;
}

// The same rule as the session state (ADR 0002): classic locale, the whole text, finite.
std::optional<double> parseNumber (const juce::String& text)
{
    std::istringstream input (text.trim().toStdString());
    input.imbue (std::locale::classic());
    double value = 0.0;
    if (! (input >> value) || ! input.eof() || ! std::isfinite (value))
        return std::nullopt;
    return value;
}

// Checks made before the parser sees an untrusted text: a DTD can expand without bound, and every level
// of nesting is one level of recursion.
bool isSafeToParse (const juce::String& text)
{
    if (text.getNumBytesAsUTF8() > static_cast<std::size_t> (kMaxFileBytes))
        return false;
    if (text.containsIgnoreCase ("<!DOCTYPE") || text.containsIgnoreCase ("<!ENTITY"))
        return false;
    int tags = 0;
    for (auto c = text.getCharPointer(); ! c.isEmpty(); ++c)
        if (*c == '<' && ++tags > kMaxTags)
            return false;
    return true;
}
} // namespace

juce::String cleanName (const juce::String& name)
{
    juce::String clean;
    for (auto c = name.getCharPointer(); ! c.isEmpty(); ++c)
        if (*c >= kFirstPrintable && *c != kDelete)
            clean += juce::String::charToString (*c);
    return clean.trim();
}

void writeValues (juce::XmlElement& parent, const ParameterValues& values)
{
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        if (! isStored (static_cast<Param> (i)))
            continue;
        auto* e = parent.createNewChildElement (kParamTag);
        e->setAttribute ("id", idOf (params::kAll[i]));
        e->setAttribute ("value", juce::String::toDecimalStringWithSignificantFigures (values[i], kValueDigits));
    }
}

ParameterValues readValues (const juce::XmlElement& parent)
{
    auto values = defaultValues();
    for (auto* e : parent.getChildWithTagNameIterator (kParamTag))
    {
        const auto id = e->getStringAttribute ("id");
        for (std::size_t i = 0; i < kNumParams; ++i)
        {
            const auto& info = params::kAll[i];
            if (! isStored (static_cast<Param> (i)) || id != idOf (info))
                continue;
            if (const auto value = parseNumber (e->getStringAttribute ("value")))
            {
                const double clamped = std::clamp (*value, info.min, info.max);
                values[i] = info.kind == params::Kind::Float ? clamped : std::round (clamped);
            }
        }
    }
    return values;
}

juce::String toText (const Preset& preset)
{
    juce::XmlElement root (kRootTag);
    root.setAttribute ("version", kVersion);
    root.setAttribute ("name", preset.name);
    root.setAttribute ("category", categoryName (preset.category));
    writeValues (root, preset.values);
    return root.toString();
}

std::optional<Preset> fromText (const juce::String& text)
{
    if (! isSafeToParse (text))
        return std::nullopt;
    const auto xml = juce::parseXML (text);
    if (xml == nullptr || ! xml->hasTagName (kRootTag) || xml->getStringAttribute ("version") != juce::String (kVersion))
        return std::nullopt;
    // The parser accepts a document that stops before its closing tag.
    const bool closed = text.trimEnd().endsWith (juce::String ("</") + kRootTag + ">")
                     || (xml->getNumChildElements() == 0 && text.trimEnd().endsWith ("/>"));
    if (! closed)
        return std::nullopt;

    const auto written = xml->getStringAttribute ("name");
    const auto name = cleanName (written);
    if (name.isEmpty() || name != written.trim() || name.length() > kMaxNameLength)
        return std::nullopt;

    Preset preset;
    preset.name = name;
    preset.category = categoryIndex (xml->getStringAttribute ("category"));
    preset.values = readValues (*xml);
    return preset;
}

std::optional<Preset> fromFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return std::nullopt;
    const auto size = file.getSize(); // 0 for a pipe or a device: never opened
    if (size <= 0 || size > kMaxFileBytes)
        return std::nullopt;

    juce::FileInputStream input (file);
    if (! input.openedOk())
        return std::nullopt;
    juce::MemoryBlock bytes;
    input.readIntoMemoryBlock (bytes, kMaxFileBytes + 1); // the file may have grown since getSize()
    const auto* data = static_cast<const char*> (bytes.getData());
    const auto length = static_cast<int> (bytes.getSize());
    if (length > kMaxFileBytes || std::find (data, data + length, '\0') != data + length
        || ! juce::CharPointer_UTF8::isValidString (data, length))
        return std::nullopt;
    return fromText (juce::String::fromUTF8 (data, length));
}

} // namespace confine::presetfile
