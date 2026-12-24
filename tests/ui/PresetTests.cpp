// SPDX-License-Identifier: AGPL-3.0-only
// Tests of CONF-36. Every store of these tests gets its own temporary directory. The processor they
// borrow parameters from still lists the user's preset folder, without writing to it.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <set>

#include "CompareSlots.h"
#include "FactoryPresets.h"
#include "Layout.h"
#include "PluginProcessor.h"
#include "PresetBar.h"
#include "PresetBrowser.h"
#include "PresetFile.h"
#include "PresetStore.h"
#include "Strings.h"

using namespace confine;
namespace strings = confine::ui::strings;
using Error = PresetStore::Error;

namespace
{
constexpr int kUserCategory = 4;
constexpr int kNumFactory = static_cast<int> (strings::kFactoryPresets.size());
constexpr double kTolerance = presetfile::kRoundTripTolerance;

struct TempDir
{
    juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("confine-preset-tests-" + juce::Uuid().toString());
    TempDir() { dir.createDirectory(); }
    ~TempDir() { dir.deleteRecursively(); }
    int presetFiles() const { return dir.getNumberOfChildFiles (juce::File::findFiles, "*.confinepreset"); }
    void add (const juce::String& fileName, const juce::String& content) const
    {
        REQUIRE (dir.getChildFile (fileName).replaceWithText (content));
    }
};

struct Listener final : ParameterSet::GestureListener
{
    int began = 0, ended = 0;
    void gestureBegan (const ParameterValues&) override { ++began; }
    void gestureEnded (const ParameterValues&) override { ++ended; }
};

struct Instance
{
    TempDir temp;
    ConfineProcessor processor;
    ParameterSet parameters { processor.getAPVTS() };
    PresetStore store { temp.dir };
    PresetSession session { store, parameters };
};

double valueOf (const ParameterValues& v, Param p) { return v[indexOf (p)]; }

void checkClose (double actual, double expected)
{
    CHECK (std::abs (actual - expected) <= kTolerance * std::max (1.0, std::abs (expected)));
}

juce::String presetXml (const juce::String& name, const juce::String& body = {}, const juce::String& version = "1")
{
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?><ConfinePreset version=\"" + version + "\" name=\"" + name + "\">"
         + body + "</ConfinePreset>";
}

juce::String param (const juce::String& id, const juce::String& value)
{
    return "<PARAM id=\"" + id + "\" value=\"" + value + "\"/>";
}
} // namespace

//==============================================================================
TEST_CASE ("factory presets are the 24 of Strings.h, six per category")
{
    const auto& presets = factoryPresets();
    REQUIRE (static_cast<int> (presets.size()) == kNumFactory);
    REQUIRE (kNumFactory == 24);
    for (std::size_t i = 0; i < presets.size(); ++i)
    {
        CHECK (presets[i].name == juce::String::fromUTF8 (strings::kFactoryPresets[i].name));
        CHECK (presets[i].description == juce::String::fromUTF8 (strings::kFactoryPresets[i].description));
        CHECK (presets[i].category == static_cast<int> (i / 6));
        for (std::size_t p = 0; p < kNumParams; ++p)
        {
            CHECK (presets[i].values[p] >= params::kAll[p].min);
            CHECK (presets[i].values[p] <= params::kAll[p].max);
        }
        CHECK (valueOf (presets[i].values, Param::freeze) < 0.5);
        CHECK (valueOf (presets[i].values, Param::bypass) < 0.5);
        for (std::size_t j = i + 1; j < presets.size(); ++j)
        {
            CHECK (presets[i].values != presets[j].values);
            CHECK (presets[i].name != presets[j].name);
        }
        if (i >= 18) // Endless: they never end
            CHECK (valueOf (presets[i].values, Param::decay) >= params::kDecayInfiniteFromS);
    }
}

TEST_CASE ("a preset survives its text within 1e-6, without Bypass or Freeze")
{
    Preset preset;
    preset.name = juce::String::fromUTF8 ("R\xc3\xaaverie <\"&'> / 1");
    preset.category = kUserCategory;
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        const auto& info = params::kAll[i];
        const double x = info.min + (info.max - info.min) * std::fmod (0.123456789 + 0.04 * static_cast<double> (i), 1.0);
        preset.values[i] = info.kind == params::Kind::Float ? static_cast<double> (static_cast<float> (x))
                                                            : std::round (x);
    }
    preset.values[indexOf (Param::freeze)] = 1.0;
    preset.values[indexOf (Param::bypass)] = 1.0;

    const auto text = presetfile::toText (preset);
    CHECK_FALSE (text.contains ("\"freeze\""));
    CHECK_FALSE (text.contains ("\"bypass\""));
    const auto read = presetfile::fromText (text);
    REQUIRE (read.has_value());
    CHECK (read->name == preset.name);
    CHECK (read->category == kUserCategory);
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        const auto p = static_cast<Param> (i);
        if (p == Param::freeze || p == Param::bypass)
            CHECK (read->values[i] < 0.5);
        else
            checkClose (read->values[i], preset.values[i]);
    }
}

TEST_CASE ("missing or unreadable values mean the default, unknown ids are ignored")
{
    const auto read = presetfile::fromText (presetXml (
        "A", param ("size", "500") + param ("decay", "abc") + param ("mix", "12 %") + param ("width", "nan")
                 + param ("output", "inf") + param ("spread", "1,5") + param ("shape", "-500") + param ("size_sync", "3.6")
                 + param ("unknown", "4") + param ("freeze", "1") + param ("bypass", "1") + "<OTHER/>"));
    REQUIRE (read.has_value());
    CHECK (valueOf (read->values, Param::size) == Catch::Approx (500.0));
    for (auto p : { Param::decay, Param::mix, Param::width, Param::output, Param::spread, Param::density,
                    Param::freeze, Param::bypass })
        CHECK (valueOf (read->values, p) == Catch::Approx (valueOf (defaultValues(), p)));
    CHECK (valueOf (read->values, Param::shape) == Catch::Approx (-100.0)); // clamped
    CHECK (valueOf (read->values, Param::sizeSync) == Catch::Approx (4.0)); // a choice is whole
}

TEST_CASE ("anything that is not a preset of a known version is refused")
{
    for (const auto& text : { juce::String(), juce::String ("hello"), juce::String ("<Confine stateVersion=\"1\"/>"),
                              presetXml ("A", {}, "2"), presetXml ("A", {}, "0"), presetXml ("A", {}, "1x"),
                              presetXml ("A", {}, ""), juce::String ("<ConfinePreset name=\"A\"/>"), presetXml (""),
                              presetXml ("   "), presetXml (juce::String::repeatedString ("n", 65)),
                              presetXml ("a&#10;b"), presetXml ("A").dropLastCharacters (5) })
    {
        INFO (text.substring (0, 80));
        CHECK_FALSE (presetfile::fromText (text).has_value());
    }
    CHECK (presetfile::fromText (presetXml (juce::String::repeatedString ("n", 64))).has_value());
}

TEST_CASE ("hostile files are refused: size, entities, nesting, bytes")
{
    TempDir temp;
    const auto file = temp.dir.getChildFile ("x.confinepreset");
    const auto padded = [] (int bytes)
    {
        const auto empty = presetXml ("A", "<!---->");
        return presetXml ("A", "<!--" + juce::String::repeatedString ("x", bytes - static_cast<int> (empty.getNumBytesAsUTF8())) + "-->");
    };
    REQUIRE (file.replaceWithText (padded (presetfile::kMaxFileBytes)));
    CHECK (presetfile::fromFile (file).has_value());
    REQUIRE (file.replaceWithText (padded (presetfile::kMaxFileBytes + 1)));
    CHECK_FALSE (presetfile::fromFile (file).has_value());
    CHECK_FALSE (presetfile::fromText (padded (presetfile::kMaxFileBytes + 1)).has_value());

    // Entity expansion ("billion laughs").
    CHECK_FALSE (presetfile::fromText ("<?xml version=\"1.0\"?><!DOCTYPE ConfinePreset [<!ENTITY a \"aaaaaaaaaa\">"
                                       "<!ENTITY b \"&a;&a;&a;&a;&a;&a;&a;&a;&a;&a;\">]>"
                                       "<ConfinePreset version=\"1\" name=\"&b;\"/>")
                     .has_value());
    // Deep nesting would recurse in the parser.
    constexpr int kDepth = 10000;
    CHECK_FALSE (presetfile::fromText ("<ConfinePreset version=\"1\" name=\"A\">" + juce::String::repeatedString ("<a>", kDepth)
                                       + juce::String::repeatedString ("</a>", kDepth) + "</ConfinePreset>")
                     .has_value());

    const unsigned char binary[] { '<', 'C', 0, 0xff, 0xfe, 0x80, '>' };
    REQUIRE (file.replaceWithData (binary, sizeof (binary)));
    CHECK_FALSE (presetfile::fromFile (file).has_value());
    CHECK_FALSE (presetfile::fromFile (temp.dir.getChildFile ("absent")).has_value());
    CHECK_FALSE (presetfile::fromFile (temp.dir).has_value());
}

TEST_CASE ("damaged preset text never crashes the reader")
{
    const auto valid = presetfile::toText (factoryPresets().empty() ? Preset {} : factoryPresets().front()).toStdString();
    juce::Random random (1234);
    constexpr int kRounds = 3000;
    for (int round = 0; round < kRounds && ! valid.empty(); ++round)
    {
        auto text = valid;
        for (int i = 0; i <= random.nextInt (8); ++i)
            text[static_cast<std::size_t> (random.nextInt (static_cast<int> (text.size())))]
                = "<>/\"&;=!-? x\x80"[random.nextInt (13)];
        text.resize (static_cast<std::size_t> (random.nextInt (static_cast<int> (text.size()) + 1)));
        presetfile::fromText (juce::String::fromUTF8 (text.data(), static_cast<int> (text.size())));
    }
    CHECK_FALSE (valid.empty());
}

//==============================================================================
TEST_CASE ("the default user folder is absolute and named after the product")
{
    const auto dir = PresetStore::defaultUserDirectory(); // only its name: never scanned here
    CHECK (juce::File::isAbsolutePath (dir.getFullPathName()));
    CHECK (dir.getFullPathName().contains ("Confine"));
}

TEST_CASE ("saved presets follow the factory ones, sorted by name, and survive a rescan")
{
    TempDir temp;
    const auto folder = temp.dir.getChildFile ("not yet there");
    PresetStore store (folder);
    CHECK (store.size() == kNumFactory);
    CHECK_FALSE (folder.exists());

    auto values = defaultValues();
    values[indexOf (Param::size)] = 123.0;
    CHECK (store.saveUser ("Zed 10", values, false) == Error::none);
    CHECK (store.saveUser ("  alpha  ", values, false) == Error::none);
    CHECK (store.saveUser ("Zed 2", values, false) == Error::none);

    const PresetStore again (folder);
    for (const PresetStore* s : { static_cast<const PresetStore*> (&store), &again })
    {
        REQUIRE (s->size() == kNumFactory + 3);
        CHECK (s->get (kNumFactory).name == "alpha");
        CHECK (s->get (kNumFactory + 1).name == "Zed 2");
        CHECK (s->get (kNumFactory + 2).name == "Zed 10");
        CHECK (s->get (kNumFactory).category == kUserCategory);
        CHECK_FALSE (s->isFactory (kNumFactory));
        CHECK (s->isFactory (0));
        CHECK_FALSE (s->isFactory (-1));
        CHECK (s->indexOfName ("ALPHA") == kNumFactory);
        CHECK (s->indexOfName ("nothing") == -1);
        CHECK (valueOf (s->get (kNumFactory).values, Param::size) == Catch::Approx (123.0));
    }
}

TEST_CASE ("saving refuses bad names and replaces only when asked")
{
    TempDir temp;
    PresetStore store (temp.dir);
    const auto values = defaultValues();
    CHECK (store.saveUser ("", values, false) == Error::emptyName);
    CHECK (store.saveUser (" \n ", values, false) == Error::emptyName);
    CHECK (store.saveUser (juce::String::repeatedString ("n", 65), values, false) == Error::nameTooLong);
    CHECK (store.saveUser (store.get (0).name, values, true) == Error::readOnly);
    CHECK (store.saveUser (store.get (0).name.toUpperCase(), values, true) == Error::readOnly);
    CHECK (temp.presetFiles() == 0);

    CHECK (store.saveUser ("Mine", values, false) == Error::none);
    auto other = values;
    other[indexOf (Param::mix)] = 80.0;
    CHECK (store.saveUser ("mine", other, false) == Error::nameTaken);
    CHECK (valueOf (store.get (kNumFactory).values, Param::mix) == Catch::Approx (35.0));
    CHECK (store.saveUser ("mine", other, true) == Error::none);
    CHECK (store.size() == kNumFactory + 1);
    CHECK (temp.presetFiles() == 1);
    CHECK (valueOf (store.get (kNumFactory).values, Param::mix) == Catch::Approx (80.0));
}

TEST_CASE ("any name is safe as a file, inside the folder")
{
    TempDir temp;
    const auto folder = temp.dir.getChildFile ("presets");
    PresetStore store (folder);
    const juce::StringArray names { "../escape", "a/b", "ab", ".hidden", "..", "con: *?\"<>|",
                                    juce::String::repeatedString (juce::String::fromUTF8 ("\xf0\x9f\x8c\x8a"), 64) };
    for (const auto& name : names)
    {
        INFO (name);
        CHECK (store.saveUser (name, defaultValues(), false) == Error::none);
    }
    CHECK (store.size() == kNumFactory + names.size());
    CHECK (folder.getNumberOfChildFiles (juce::File::findFiles, "*.confinepreset") == names.size());
    CHECK (temp.dir.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 1);
    for (const auto& name : names)
        CHECK (store.indexOfName (name) >= kNumFactory);
}

TEST_CASE ("rename and delete work on user presets only")
{
    TempDir temp;
    PresetStore store (temp.dir);
    auto values = defaultValues();
    values[indexOf (Param::size)] = 777.0;
    REQUIRE (store.saveUser ("One", values, false) == Error::none);
    REQUIRE (store.saveUser ("Two", defaultValues(), false) == Error::none);

    CHECK (store.rename (0, "x") == Error::readOnly);
    CHECK (store.remove (0) == Error::readOnly);
    CHECK (store.rename (store.size(), "x") == Error::cannotWrite);
    CHECK (store.remove (-1) == Error::cannotDelete);
    CHECK (store.rename (store.indexOfName ("One"), "two") == Error::nameTaken);
    CHECK (store.rename (store.indexOfName ("One"), store.get (0).name) == Error::nameTaken);
    CHECK (store.rename (store.indexOfName ("One"), " ") == Error::emptyName);
    CHECK (store.rename (store.indexOfName ("One"), juce::String::repeatedString ("n", 65)) == Error::nameTooLong);

    CHECK (store.rename (store.indexOfName ("One"), "ONE") == Error::none); // case only
    CHECK (store.get (store.indexOfName ("one")).name == "ONE");
    CHECK (store.rename (store.indexOfName ("ONE"), "Zulu") == Error::none);
    CHECK (store.indexOfName ("ONE") == -1);
    CHECK (temp.presetFiles() == 2);
    CHECK (temp.dir.getChildFile ("Zulu.confinepreset").existsAsFile());
    CHECK (valueOf (PresetStore (temp.dir).get (kNumFactory + 1).values, Param::size) == Catch::Approx (777.0));

    CHECK (store.remove (store.indexOfName ("Zulu")) == Error::none);
    CHECK (temp.presetFiles() == 1);
    CHECK (store.size() == kNumFactory + 1);
}

TEST_CASE ("a scan skips unreadable files and keeps every name unique")
{
    TempDir temp;
    temp.add ("broken.confinepreset", "<nope");
    temp.add ("big.confinepreset", juce::String::repeatedString ("x", presetfile::kMaxFileBytes + 1));
    temp.add ("notes.txt", "not a preset");
    temp.add ("a.confinepreset", presetXml ("Same"));
    temp.add ("b.confinepreset", presetXml ("same"));
    temp.add ("c.confinepreset", presetXml (juce::String::fromUTF8 (strings::kFactoryPresets[0].name)));
    PresetStore store (temp.dir);
    CHECK (store.unreadableCount() == 2);
    REQUIRE (store.size() == kNumFactory + 3);
    std::set<juce::String> names;
    for (int i = 0; i < store.size(); ++i)
        names.insert (store.get (i).name.toLowerCase());
    CHECK (static_cast<int> (names.size()) == store.size());
}

TEST_CASE ("500 user presets are read in under 100 ms")
{
    constexpr int kCount = 500;
    constexpr double kLimitMs = 100.0;
    TempDir temp;
    for (int i = 0; i < kCount; ++i)
    {
        Preset preset;
        preset.name = "Preset " + juce::String (i);
        temp.add (preset.name + ".confinepreset", presetfile::toText (preset));
    }
    PresetStore store (temp.dir);
    double best = 1.0e9;
    for (int run = 0; run < 3; ++run)
    {
        const auto start = std::chrono::steady_clock::now();
        store.rescan();
        best = std::min (best, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count());
    }
    CHECK (store.size() == kNumFactory + kCount);
    WARN ("scan of 500 presets: " << best << " ms");
    // The limit holds on a user's machine: shared CI runners read files too slowly to judge it.
    if (juce::SystemStats::getEnvironmentVariable ("CI", {}).isEmpty())
        CHECK (best < kLimitMs);
}

//==============================================================================
TEST_CASE ("loading is one action: Freeze off, Bypass untouched")
{
    Instance in;
    Listener listener;
    in.parameters.write (Param::freeze, 1.0);
    in.parameters.write (Param::bypass, 1.0);
    in.parameters.write (Param::output, -6.0);
    in.parameters.setListener (&listener);

    in.session.load (1);
    CHECK (listener.began == 1);
    CHECK (listener.ended == 1);
    const auto& wanted = in.store.get (1).values;
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (static_cast<Param> (i) != Param::bypass)
            CHECK (in.parameters.read()[i] == Catch::Approx (wanted[i]).epsilon (1.0e-5).margin (1.0e-5));
    CHECK (in.parameters.get (Param::freeze) < 0.5);
    CHECK (in.parameters.get (Param::bypass) > 0.5);
    CHECK (in.session.currentIndex() == 1);
    CHECK (in.session.currentName() == in.store.get (1).name);
    CHECK_FALSE (in.session.isModified());

    in.session.load (-1);
    in.session.load (in.store.size());
    CHECK (in.session.currentIndex() == 1);
    CHECK (listener.began == 1);
    in.parameters.setListener (nullptr);
}

TEST_CASE ("previous and next walk the whole list and wrap")
{
    Instance in;
    REQUIRE (in.store.saveUser ("Mine", defaultValues(), false) == Error::none);
    CHECK (in.session.currentIndex() == -1);
    CHECK (in.session.currentName().isEmpty());
    in.session.next();
    CHECK (in.session.currentIndex() == 0);
    in.session.previous();
    CHECK (in.session.currentIndex() == in.store.size() - 1);
    in.session.next();
    CHECK (in.session.currentIndex() == 0);
    in.session.restore (nullptr);
    in.session.previous();
    CHECK (in.session.currentIndex() == in.store.size() - 1);
}

TEST_CASE ("the preset is modified when a value it holds differs, Output included")
{
    Instance in;
    CHECK_FALSE (in.session.isModified());
    in.session.load (0);
    in.parameters.write (Param::freeze, 1.0);
    in.parameters.write (Param::bypass, 1.0);
    CHECK_FALSE (in.session.isModified());
    in.parameters.write (Param::output, -3.0);
    CHECK (in.session.isModified());
    in.parameters.write (Param::output, 0.0);
    CHECK_FALSE (in.session.isModified());

    REQUIRE (in.store.saveUser ("Mine", in.parameters.read(), false) == Error::none);
    in.parameters.write (Param::size, 900.0);
    REQUIRE (in.store.saveUser ("Mine", in.parameters.read(), true) == Error::none);
    in.session.setCurrent (in.store.indexOfName ("Mine"));
    CHECK (in.session.currentName() == "Mine");
    CHECK_FALSE (in.session.isModified());
    in.session.renameCurrent ("other", "nope");
    CHECK (in.session.currentName() == "Mine");
    in.session.renameCurrent ("Mine", "Yours");
    CHECK (in.session.currentName() == "Yours");
    in.session.setCurrent (-1);
    CHECK (in.session.currentName().isEmpty());
    CHECK_FALSE (in.session.isModified());
}

TEST_CASE ("the Mix lock keeps Mix across presets")
{
    Instance in;
    in.session.setMixLocked (true);
    in.parameters.write (Param::mix, 72.0);
    for (int i = 0; i < kNumFactory + 1; ++i)
    {
        in.session.next();
        CHECK (in.parameters.get (Param::mix) == Catch::Approx (72.0));
        CHECK_FALSE (in.session.isModified());
    }
    in.session.setMixLocked (false);
    in.session.load (0);
    CHECK (in.parameters.get (Param::mix) == Catch::Approx (35.0));
}

TEST_CASE ("current preset, mark and Mix lock are saved with the session")
{
    Instance in;
    in.session.setMixLocked (true);
    in.parameters.write (Param::mix, 72.0);
    in.session.load (3);
    const auto clean = in.session.save();
    REQUIRE (clean != nullptr);
    CHECK (clean->hasTagName (PresetSession::kStateTag));
    in.parameters.write (Param::size, 1234.0);

    PresetSession other (in.store, in.parameters);
    other.restore (clean.get());
    CHECK (other.currentIndex() == 3);
    CHECK (other.isMixLocked());
    CHECK (other.isModified());
    in.parameters.write (Param::size, valueOf (in.store.get (3).values, Param::size));
    CHECK_FALSE (other.isModified()); // Mix 72 is what was loaded

    other.restore (nullptr);
    CHECK (other.currentName().isEmpty());
    CHECK_FALSE (other.isMixLocked());
    CHECK_FALSE (other.isModified());

    juce::XmlElement wrong ("OTHER");
    wrong.setAttribute ("name", "x");
    wrong.setAttribute ("mixLocked", 1);
    other.restore (&wrong);
    CHECK (other.currentName().isEmpty());
    CHECK_FALSE (other.isMixLocked());

    juce::XmlElement huge (PresetSession::kStateTag);
    huge.setAttribute ("name", juce::String::repeatedString ("n", 100000));
    other.restore (&huge);
    CHECK (other.currentName().isEmpty());
}

//==============================================================================
namespace
{
struct Window : Instance
{
    CompareSlots compare { parameters };
    std::atomic<double> bpm { 120.0 };
    std::atomic<int> scale { 100 };
    ui::Context context { parameters, compare, session, bpm, scale };
    ui::PresetBar bar { context };
    ui::PresetBrowser browser { context };
    int closed = 0;

    Window()
    {
        bar.setBounds (ui::layout::kPresetBar);
        browser.setBounds (ui::layout::kCurve);
        browser.onClose = [this] { ++closed; };
    }
};

juce::Component* find (juce::Component& root, const juce::String& id)
{
    for (auto* child : root.getChildren())
    {
        if (! child->isVisible())
            continue;
        if (child->getComponentID() == id)
            return child;
        if (auto* found = find (*child, id))
            return found;
    }
    return nullptr;
}

void click (juce::Component& root, const juce::String& id)
{
    INFO (id);
    auto* button = dynamic_cast<juce::Button*> (find (root, id));
    REQUIRE (button != nullptr);
    REQUIRE (button->onClick != nullptr);
    button->onClick();
}

void type (juce::Component& root, const juce::String& text)
{
    auto* editor = dynamic_cast<juce::TextEditor*> (find (root, "nameEditor"));
    REQUIRE (editor != nullptr);
    editor->setText (text, false);
}

juce::String message (juce::Component& root, const juce::String& id = "message")
{
    auto* label = dynamic_cast<juce::Label*> (find (root, id));
    return label != nullptr ? label->getText() : juce::String();
}
} // namespace

TEST_CASE ("the bar shows the preset, its asterisk, and steps through the list")
{
    Window w;
    w.bar.refresh();
    CHECK (w.bar.displayName() == strings::kBrowsePresets);
    click (w.bar, "next");
    CHECK (w.bar.displayName() == w.store.get (0).name);
    w.parameters.write (Param::size, 900.0);
    w.bar.refresh();
    CHECK (w.bar.displayName() == w.store.get (0).name + " *");
    auto* name = dynamic_cast<juce::Button*> (find (w.bar, "name"));
    REQUIRE (name != nullptr);
    CHECK (name->getButtonText() == w.bar.displayName());
    click (w.bar, "previous");
    CHECK (w.session.currentIndex() == w.store.size() - 1);

    int toggled = 0;
    w.bar.onToggleBrowser = [&toggled] { ++toggled; };
    click (w.bar, "name");
    CHECK (toggled == 1);

    CHECK (find (w.bar, "previous")->getBounds() == ui::layout::kPreviousPreset - ui::layout::kPresetBar.getPosition());
    CHECK (name->getBounds() == ui::layout::kPresetName - ui::layout::kPresetBar.getPosition());
    CHECK (find (w.bar, "next")->getBounds() == ui::layout::kNextPreset - ui::layout::kPresetBar.getPosition());
    CHECK (find (w.bar, "previous")->getTitle() == strings::kPreviousPreset);
    CHECK (find (w.bar, "next")->getTitle() == strings::kNextPreset);
}

TEST_CASE ("the browser opens on the current category and a choice loads and closes")
{
    Window w;
    w.session.load (12); // the first of Swells
    w.browser.open();
    CHECK (find (w.browser, "tile:" + w.store.get (12).name) != nullptr);
    CHECK (find (w.browser, "tile:" + w.store.get (0).name) == nullptr);
    CHECK (find (w.browser, "save") == nullptr);
    for (int i = 0; i < static_cast<int> (strings::kCategoryNames.size()); ++i)
        CHECK (find (w.browser, "category" + juce::String (i)) != nullptr);
    CHECK (ui::layout::browser::kCategories.contains (find (w.browser, "category4")->getBounds()));

    click (w.browser, "category1");
    click (w.browser, "tile:" + w.store.get (7).name); // the second of Echoes
    CHECK (w.session.currentIndex() == 7);
    CHECK (w.closed == 1);

    CHECK (w.browser.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK (w.closed == 2);
}

TEST_CASE ("Save current, replace, rename and delete from the browser")
{
    Window w;
    w.browser.open();
    click (w.browser, "category4");
    CHECK (message (w.browser) == strings::kNoUserPresets);

    w.parameters.write (Param::size, 900.0);
    click (w.browser, "save");
    click (w.browser, "confirm");
    CHECK (message (w.browser) == strings::kErrorEmptyName);
    type (w.browser, w.store.get (0).name);
    click (w.browser, "confirm");
    CHECK (message (w.browser) == strings::kErrorNameTaken);
    type (w.browser, "Mine");
    click (w.browser, "confirm");
    CHECK (w.session.currentName() == "Mine");
    CHECK_FALSE (w.session.isModified());
    CHECK (find (w.browser, "tile:Mine") != nullptr);

    w.parameters.write (Param::size, 450.0);
    click (w.browser, "save");
    type (w.browser, "Mine");
    click (w.browser, "confirm");
    CHECK (message (w.browser, "question").contains ("Mine")); // asks before replacing
    CHECK (valueOf (w.store.get (kNumFactory).values, Param::size) == Catch::Approx (900.0));
    click (w.browser, "confirm");
    CHECK (valueOf (w.store.get (kNumFactory).values, Param::size) == Catch::Approx (450.0));

    click (w.browser, "rename:Mine");
    type (w.browser, "Yours");
    click (w.browser, "confirm");
    CHECK (w.session.currentName() == "Yours");
    CHECK (find (w.browser, "tile:Yours") != nullptr);

    click (w.browser, "delete:Yours");
    CHECK (message (w.browser, "question").contains ("Yours"));
    click (w.browser, "cancel");
    CHECK (w.store.size() == kNumFactory + 1);
    click (w.browser, "delete:Yours");
    CHECK (w.browser.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey))); // leaves the question only
    CHECK (w.closed == 0);
    CHECK (w.store.size() == kNumFactory + 1);
    click (w.browser, "delete:Yours");
    click (w.browser, "confirm");
    CHECK (w.store.size() == kNumFactory);
    CHECK (w.session.currentName().isEmpty());
    CHECK (find (w.browser, "tile:Yours") == nullptr);
    CHECK (w.temp.presetFiles() == 0);
}

TEST_CASE ("the browser reports unreadable files and shows files added meanwhile when it opens")
{
    Window w;
    w.temp.add ("broken.confinepreset", "<nope");
    w.temp.add ("late.confinepreset", presetXml ("Late"));
    w.browser.open();
    click (w.browser, "category4");
    CHECK (find (w.browser, "tile:Late") != nullptr);
    CHECK (message (w.browser) == strings::kErrorRead);
}

//==============================================================================
// Browser variant 4A "all on the tiles" and focus ring variant 1A "detached ring".
namespace
{
juce::Rectangle<int> areaIn (juce::Component& root, const juce::String& id)
{
    INFO (id);
    auto* c = find (root, id);
    REQUIRE (c != nullptr);
    return root.getLocalArea (c, c->getLocalBounds());
}

bool paintsSomething (juce::Component& root, const juce::String& id)
{
    INFO (id);
    auto* c = find (root, id);
    REQUIRE (c != nullptr);
    const auto image = c->createComponentSnapshot (c->getLocalBounds());
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            if (image.getPixelAt (x, y).getAlpha() > 0)
                return true;
    return false;
}

juce::MouseEvent hover (juce::Component& c)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
             &c, &c, now, {}, now, 0, false };
}

struct UserWindow : Window
{
    explicit UserWindow (const juce::StringArray& names)
    {
        for (const auto& name : names)
            REQUIRE (store.saveUser (name, defaultValues(), false) == Error::none);
        browser.open();
        click (browser, "category4");
    }
};
} // namespace

TEST_CASE ("rename and delete are icons on the current, hovered or focused user tile")
{
    UserWindow w ({ "Alpha", "Beta" });
    w.session.load (kNumFactory); // Alpha
    w.browser.open();

    CHECK (paintsSomething (w.browser, "rename:Alpha"));
    CHECK (paintsSomething (w.browser, "delete:Alpha"));
    CHECK_FALSE (paintsSomething (w.browser, "rename:Beta"));
    CHECK_FALSE (paintsSomething (w.browser, "delete:Beta"));

    auto* row = find (w.browser, "row:Beta");
    REQUIRE (row != nullptr);
    row->mouseEnter (hover (*row));
    CHECK (paintsSomething (w.browser, "rename:Beta"));
    CHECK (paintsSomething (w.browser, "delete:Beta"));
    row->mouseExit (hover (*row));
    CHECK_FALSE (paintsSomething (w.browser, "rename:Beta"));

    find (w.browser, "delete:Beta")->focusGained (juce::Component::focusChangedByTabKey);
    CHECK (paintsSomething (w.browser, "rename:Beta"));
    CHECK (paintsSomething (w.browser, "delete:Beta"));

    // Inside the tile, at its right end; shown or not, Tab reaches them and they are named.
    const auto reachable = w.browser.createKeyboardFocusTraverser()->getAllComponents (&w.browser);
    for (const auto* name : { "Alpha", "Beta" })
    {
        const auto tile = areaIn (w.browser, juce::String ("tile:") + name);
        const auto rename = areaIn (w.browser, juce::String ("rename:") + name);
        const auto remove = areaIn (w.browser, juce::String ("delete:") + name);
        CHECK (tile.contains (rename));
        CHECK (tile.contains (remove));
        CHECK (rename.getWidth() == rename.getHeight());
        CHECK (rename.getRight() < remove.getX());
        for (const auto* action : { "rename:", "delete:" })
        {
            auto* button = find (w.browser, juce::String (action) + name);
            CHECK (std::find (reachable.begin(), reachable.end(), button) != reachable.end());
        }
        CHECK (find (w.browser, juce::String ("rename:") + name)->getTitle() == juce::String (strings::kRename) + " " + name);
        CHECK (find (w.browser, juce::String ("delete:") + name)->getTitle() == juce::String (strings::kDelete) + " " + name);
    }
}

TEST_CASE ("Save current is a tile after the user presets")
{
    UserWindow w ({ "Alpha", "Beta" });
    const auto alpha = areaIn (w.browser, "tile:Alpha");
    const auto save = areaIn (w.browser, "save");
    CHECK (save.getX() == alpha.getX()); // third cell
    CHECK (save.getY() == alpha.getBottom() + ui::layout::browser::kRowGap);
    CHECK (save.getWidth() == alpha.getWidth());
    CHECK (save.getHeight() == ui::layout::browser::kTileHeight);
}

TEST_CASE ("a question takes the place of its tile, the others stay")
{
    UserWindow w ({ "Alpha", "Beta" });
    const auto beta = areaIn (w.browser, "tile:Beta");
    const auto save = areaIn (w.browser, "save");

    for (const auto* action : { "rename:Beta", "delete:Beta" })
    {
        INFO (action);
        click (w.browser, action);
        CHECK (find (w.browser, "tile:Alpha") != nullptr);
        CHECK (find (w.browser, "tile:Beta") == nullptr);
        CHECK (find (w.browser, "save") != nullptr);
        CHECK (beta.contains (areaIn (w.browser, "confirm")));
        CHECK (beta.contains (areaIn (w.browser, "cancel")));
        CHECK (areaIn (w.browser, "cancel").getRight() < areaIn (w.browser, "confirm").getX());
        click (w.browser, "cancel");
        CHECK (find (w.browser, "tile:Beta") != nullptr);
    }

    click (w.browser, "save");
    CHECK (find (w.browser, "save") == nullptr);
    CHECK (find (w.browser, "tile:Beta") != nullptr);
    CHECK (save.contains (areaIn (w.browser, "nameEditor")));
    CHECK (save.contains (areaIn (w.browser, "confirm")));
    CHECK (save.contains (areaIn (w.browser, "cancel")));

    type (w.browser, "Alpha");
    click (w.browser, "confirm");
    CHECK (save.contains (areaIn (w.browser, "question")));
    CHECK (save.contains (areaIn (w.browser, "nameEditor")));

    // Another name is another question: it must not replace "Alpha".
    auto* editor = dynamic_cast<juce::TextEditor*> (find (w.browser, "nameEditor"));
    REQUIRE (editor != nullptr);
    editor->setText ("Gamma", false);
    REQUIRE (editor->onTextChange != nullptr);
    editor->onTextChange();
    CHECK (find (w.browser, "question") == nullptr);
    click (w.browser, "confirm");
    CHECK (w.store.indexOfName ("Gamma") >= 0);
}

TEST_CASE ("the open question is scrolled into view")
{
    juce::StringArray names;
    for (int i = 10; i < 30; ++i)
        names.add ("Preset " + juce::String (i));
    UserWindow w (names);
    const auto list = ui::layout::browser::kList;

    click (w.browser, "save");
    CHECK (list.contains (areaIn (w.browser, "nameEditor")));
    CHECK (list.contains (areaIn (w.browser, "confirm")));
    click (w.browser, "cancel");

    click (w.browser, "delete:Preset 10"); // now above the view
    CHECK (list.contains (areaIn (w.browser, "question")));
    CHECK (list.contains (areaIn (w.browser, "confirm")));
    click (w.browser, "cancel");

    click (w.browser, "rename:Preset 29");
    CHECK (list.contains (areaIn (w.browser, "nameEditor")));
    CHECK (list.contains (areaIn (w.browser, "confirm")));
}

TEST_CASE ("a long name is shortened so that the question keeps its end")
{
    const auto name = juce::String::repeatedString ("Wide ", 12) + "end";
    UserWindow w ({ name });
    click (w.browser, "delete:" + name);
    const auto shown = message (w.browser, "question");
    CHECK (shown.startsWith (juce::String (strings::kConfirmDelete).substring (0, 6)));
    CHECK (shown.endsWith ("cannot be undone."));
    CHECK (shown.length() < name.length() + 30);
    CHECK (find (w.browser, "confirm")->getDescription().contains (name)); // screen readers hear it all
}

// The ring needs the real keyboard focus, hence a window on the desktop.
TEST_CASE ("the focus ring of the bar and browser buttons stands apart from their face")
{
#if ! JUCE_MAC
    SKIP ("needs a desktop window; the other platforms of the CI may have no display");
#endif
    UserWindow w ({ "Alpha" });
    w.session.load (kNumFactory);
    w.browser.open();
    w.bar.refresh();

    const auto check = [] (juce::Component& root, const juce::String& id)
    {
        INFO (id);
        root.addToDesktop (juce::ComponentPeer::windowIsTemporary);
        root.setVisible (true);
        auto* button = find (root, id);
        REQUIRE (button != nullptr);
        button->grabKeyboardFocus();
        if (! button->hasKeyboardFocus (false))
            SKIP ("this session does not give the keyboard focus");
        const auto image = button->createComponentSnapshot (button->getLocalBounds());
        const int y = image.getHeight() / 2;
        CHECK (image.getPixelAt (0, y).getAlpha() > 200); // the ring, on the edge
        CHECK (image.getPixelAt (2, y).getAlpha() == 0);  // the gap
        root.removeFromDesktop();
    };
    check (w.bar, "name");
    check (w.browser, "save");
    check (w.browser, "rename:Alpha");
    check (w.browser, "tile:Alpha");
    click (w.browser, "delete:Alpha");
    check (w.browser, "confirm");
    check (w.browser, "cancel");
}

// Pictures for a human eye: set CONFINE_SNAPSHOT_DIR and run "[.snapshot]".
TEST_CASE ("preset bar and browser pictures", "[.snapshot]")
{
    const auto target = juce::SystemStats::getEnvironmentVariable ("CONFINE_SNAPSHOT_DIR", {});
    if (target.isEmpty())
        return;
    Window w;
    const auto shoot = [&] (juce::Component& c, const juce::String& name)
    {
        const auto file = juce::File (target).getChildFile (name + ".png");
        file.deleteFile();
        juce::FileOutputStream out (file);
        REQUIRE (juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f), out));
    };
    w.session.load (0);
    w.bar.refresh();
    shoot (w.bar, "bar");
    w.browser.open();
    shoot (w.browser, "browser");
    REQUIRE (w.store.saveUser ("A rather long user preset name that will not fit in its tile ok", defaultValues(), false) == Error::none);
    w.browser.open();
    click (w.browser, "category4");
    shoot (w.browser, "user");
    click (w.browser, "save");
    shoot (w.browser, "save");
    click (w.browser, "cancel");

    // As in the mockup: several presets, the current one first.
    for (const auto* preset : { "Glass room", "Dub throw", "Night pad" })
        REQUIRE (w.store.saveUser (preset, defaultValues(), false) == Error::none);
    w.session.load (w.store.indexOfName ("Dub throw"));
    w.browser.open();
    shoot (w.browser, "rest");
    click (w.browser, "rename:Dub throw");
    shoot (w.browser, "rename");
    click (w.browser, "cancel");
    click (w.browser, "delete:Dub throw");
    shoot (w.browser, "delete");
    click (w.browser, "cancel");
    click (w.browser, "save");
    type (w.browser, "Night pad");
    click (w.browser, "confirm");
    shoot (w.browser, "replace");
}

TEST_CASE ("two instances on one folder act on the files as they are now")
{
    TempDir temp;
    PresetStore one { temp.dir }, two { temp.dir };
    auto values = defaultValues();
    const auto size = indexOf (Param::size);

    values[size] = 100.0;
    REQUIRE (one.saveUser ("Foo", values, false) == Error::none);
    two.rescan();
    values[size] = 999.0;
    REQUIRE (two.saveUser ("Foo", values, true) == Error::none);
    REQUIRE (one.rename (one.indexOfName ("Foo"), "Bar") == Error::none); // keeps what the file holds now
    checkClose (one.get (one.indexOfName ("Bar")).values[size], 999.0);

    REQUIRE (two.saveUser ("Taken", values, false) == Error::none);
    CHECK (one.saveUser ("Taken", values, false) == Error::nameTaken);

    REQUIRE (one.saveUser ("Mine?", values, false) == Error::none);
    two.rescan();
    REQUIRE (two.remove (two.indexOfName ("Mine?")) == Error::none);
    REQUIRE (two.saveUser ("Mine*", values, false) == Error::none); // the same file name
    CHECK (one.remove (one.indexOfName ("Mine?")) == Error::cannotDelete);
    two.rescan();
    CHECK (two.indexOfName ("Mine*") >= 0);
}

TEST_CASE ("a confirmation that destroys never lands under the pointer that asked for it")
{
    UserWindow w ({ "Alpha", "Beta" });
    const auto bin = areaIn (w.browser, "delete:Beta");
    click (w.browser, "delete:Beta");
    CHECK_FALSE (areaIn (w.browser, "confirm").intersects (bin));
    click (w.browser, "cancel");

    click (w.browser, "save");
    type (w.browser, "Alpha");
    const auto saveButton = areaIn (w.browser, "confirm");
    click (w.browser, "confirm"); // the name is taken: Replace?
    CHECK_FALSE (areaIn (w.browser, "confirm").intersects (saveButton));
}

TEST_CASE ("deleting or replacing a preset reaches the slot that is not shown")
{
    UserWindow w ({ "Alpha" });
    w.session.load (kNumFactory); // Alpha, in A
    w.session.showSlot (1);       // B, a copy

    w.browser.open();
    click (w.browser, "save");
    type (w.browser, "Alpha");
    w.parameters.write (Param::size, 700.0);
    click (w.browser, "confirm");
    click (w.browser, "confirm"); // replace
    w.parameters.write (Param::size, 320.0);
    w.session.showSlot (0);
    CHECK (w.session.isModified()); // the values of A are no longer those of the file

    w.session.showSlot (1);
    w.browser.open();
    click (w.browser, "delete:Alpha");
    click (w.browser, "confirm");
    CHECK (w.session.currentName().isEmpty());
    w.session.showSlot (0);
    CHECK (w.session.currentName().isEmpty());
}

TEST_CASE ("preset loading respects the infinite decay boundary within round-trip tolerance", "[j3-regression]")
{
    Instance f;
    auto values = defaultValues();
    values[indexOf (Param::decay)] = 59.49995;
    REQUIRE (f.store.saveUser ("Finite", values, false) == Error::none);
    const int index = f.store.indexOfName ("Finite");
    REQUIRE (index >= 0);
    f.parameters.write (Param::decay, 59.5);
    REQUIRE (f.parameters.get (Param::decay) >= params::kDecayInfiniteFromS);
    f.session.load (index);
    CHECK (f.parameters.get (Param::decay) < params::kDecayInfiniteFromS);
    CHECK_FALSE (f.session.isModified());
    f.parameters.write (Param::decay, 59.5);
    CHECK (f.session.isModified());

    REQUIRE (f.store.saveUser ("Endless", f.parameters.read(), false) == Error::none);
    f.session.load (f.store.indexOfName ("Finite"));
    REQUIRE (f.parameters.get (Param::decay) < params::kDecayInfiniteFromS);
    f.session.load (f.store.indexOfName ("Endless"));
    CHECK (f.parameters.get (Param::decay) >= params::kDecayInfiniteFromS);
    CHECK_FALSE (f.session.isModified());
}
