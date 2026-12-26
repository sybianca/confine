// SPDX-License-Identifier: AGPL-3.0-only
#include "Knob.h"

#include <cmath>

#include "Layout.h"
#include "SourceSwitch.h"
#include "Strings.h"
#include "Tempo.h"
#include "Theme.h"

namespace confine::ui
{
namespace
{
constexpr juce::juce_wchar kLockKey = 'l';      // on the focused Mix knob
constexpr float kClickSlopPx = 3.0f;      // a press that moves less is a click
constexpr float kSmallestArc = 0.002f;    // of the sweep; below it no arc is drawn
constexpr float kWheelDeltaPerStep = 0.05f; // of a smooth wheel (trackpad), for one 0.5 % step
constexpr int kEntryPadPx = 2;            // the entry field over the value is that much larger
constexpr float kLockWidthPx = 8.0f, kLockBodyHeightPx = 6.0f, kLockShackleHeightPx = 4.0f;
constexpr float kLockShackleInsetPx = 1.5f, kLockStrokePx = 1.4f, kLockGapPx = 5.0f;

float degreesOfSweep (float position) noexcept
{
    return layout::kKnobStartDegrees + layout::kKnobSweepDegrees * position;
}

// JUCE measures arcs clockwise from twelve o'clock, Layout.h from three o'clock.
float juceAngle (float position) noexcept { return juce::degreesToRadians (degreesOfSweep (position) + 90.0f); }

juce::Point<float> onCircle (juce::Point<float> centre, float radius, float position) noexcept
{
    const float angle = juce::degreesToRadians (degreesOfSweep (position));
    return centre + juce::Point<float> (std::cos (angle), std::sin (angle)) * radius;
}

void strokeArc (juce::Graphics& g, juce::Point<float> centre, float radius, float width, float from, float to)
{
    juce::Path arc;
    arc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, juceAngle (from), juceAngle (to), true);
    g.strokePath (arc, juce::PathStrokeType (width));
}

juce::String fromStd (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
} // namespace

Knob::Knob (const Context& c, Param p, Style s)
    : context_ (c), param_ (p), style_ (s), gesture_ (c.parameters, p)
{
    addChildComponent (entry_);
    entry_.onCommit = [this] (const juce::String& typed) { commitEntry (typed); };
    entry_.onCancel = [this]
    {
        entry_.close();
        if (isShowing())
            grabKeyboardFocus();
    };
    setWantsKeyboardFocus (true);
    setExplicitFocusOrder (focusOrderOf (p));
    refresh();
}

int Knob::syncNote() const noexcept
{
    if (param_ != Param::preDelay && param_ != Param::size)
        return 0;
    const auto sync = param_ == Param::preDelay ? Param::preDelaySync : Param::sizeSync;
    return juce::roundToInt (context_.parameters.get (sync));
}

Param Knob::hostParameter() const noexcept
{
    if (syncNote() == 0)
        return param_;
    return param_ == Param::preDelay ? Param::preDelaySync : Param::sizeSync;
}

void Knob::refresh()
{
    const auto& info = infoOf (param_);
    const double value = context_.parameters.get (param_);
    Shown now;

    if (const int note = syncNote(); note > 0)
    {
        const auto duration = tempo::noteDuration (note, context_.bpm.load(), info.min, info.max);
        now.text = text (strings::kSyncedValue)
                       .replace ("{0}", fromStd (params::toText (infoOf (hostParameter()), note)))
                       .replace ("{1}", fromStd (params::toText (info, duration.ms)));
    }
    else if (param_ == Param::modDepth)
    {
        now.text = depthText (value);
    }
    else
    {
        now.text = fromStd (params::toText (info, value));
    }

    now.position = static_cast<float> (gesture_.position());
    now.endless = param_ == Param::decay && value >= params::kDecayInfiniteFromS;
    now.locked = param_ == Param::mix && context_.presets.isMixLocked();
    now.dimmed = ((param_ == Param::sweepRate || param_ == Param::sweepRes) && context_.parameters.get (Param::sweep) <= 0.0)
              || ((param_ == Param::duckThreshold || param_ == Param::duckRelease) && ! isDucking (context_.parameters));

    if (! (now == shown_))
    {
        shown_ = now;
        repaint();
        if (auto* handler = getAccessibilityHandler())
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
    }
}

// SPEC.md rule 9: a slow Rate or a short line may not leave room for the whole Depth.
juce::String Knob::depthText (double cents) const
{
    const auto obtained = shortfallDepth (context_.parameters.read(), context_.bpm.load());
    if (! obtained)
        return fromStd (params::toText (infoOf (Param::modDepth), cents));
    return text (strings::kDepthShort).replace ("{0}", juce::String (juce::roundToInt (cents)))
                                      .replace ("{1}", juce::String (juce::roundToInt (*obtained)));
}

bool Knob::isEndless() const noexcept { return shown_.endless; }
juce::String Knob::valueText() const { return shown_.text; }

juce::String Knob::getTooltip()
{
    if (param_ != Param::mix || ! nameArea().contains (getMouseXYRelative()))
        return {};
    return text (context_.presets.isMixLocked() ? strings::kMixUnlock : strings::kMixLock);
}

juce::Rectangle<int> Knob::nameArea() const noexcept
{
    if (style_ == Style::big)
        return { 0, layout::bigKnob::kLabelY, getWidth(), layout::bigKnob::kLabelHeight };
    return { layout::smallKnob::kTextX, 0, getWidth() - layout::smallKnob::kTextX, layout::smallKnob::kLineHeight };
}

juce::Rectangle<int> Knob::valueArea() const noexcept
{
    if (style_ == Style::big)
        return { 0, layout::bigKnob::kValueY, getWidth(), layout::bigKnob::kValueHeight };
    return nameArea().translated (0, layout::smallKnob::kLineHeight);
}

void Knob::resized() { entry_.setBounds (valueArea().expanded (0, kEntryPadPx).getIntersection (getLocalBounds())); }

juce::String Knob::label() const
{
    if (param_ == Param::sweep)
        return text (strings::kSweepAmountLabel);
    if (param_ == Param::sweepRate)
        return text (strings::kSweepRateLabel);
    if (param_ == Param::duck)
        return text (strings::kDuckEffectLabel);
    if (param_ == Param::duckDry)
        return text (strings::kDuckDryLabel);
    return text (strings::kParamNames[indexOf (param_)]);
}

void Knob::paintDial (juce::Graphics& g) const
{
    const bool big = style_ == Style::big;
    const float dial = static_cast<float> (big ? layout::bigKnob::kDialSize : layout::smallKnob::kDialSize);
    const juce::Point<float> centre (big ? static_cast<float> (getWidth()) * 0.5f : dial * 0.5f,
                                     (big ? static_cast<float> (layout::bigKnob::kDialY) : 0.0f) + dial * 0.5f);
    const float face = big ? layout::bigKnob::kFaceRadius : layout::smallKnob::kFaceRadius;
    const float track = big ? layout::bigKnob::kTrackRadius : layout::smallKnob::kTrackRadius;
    const float trackWidth = big ? layout::bigKnob::kTrackWidth : layout::smallKnob::kTrackWidth;
    const float inner = big ? layout::bigKnob::kPointerInner : layout::smallKnob::kPointerInner;
    const float outer = big ? layout::bigKnob::kPointerOuter : layout::smallKnob::kPointerOuter;
    const float pointerWidth = big ? layout::bigKnob::kPointerWidth : layout::smallKnob::kPointerWidth;

    g.setColour (lit_ ? theme::kKnobFaceHot : theme::kKnobFace);
    g.fillEllipse (juce::Rectangle<float> (face * 2.0f, face * 2.0f).withCentre (centre));

    g.setColour (theme::kKnobTrack);
    strokeArc (g, centre, track, trackWidth, 0.0f, 1.0f);

    // A range that goes both ways around zero starts its arc there.
    const auto& info = infoOf (param_);
    const float origin = info.min < 0.0 && info.max > 0.0 ? static_cast<float> (params::toNormalized (info, 0.0)) : 0.0f;
    if (std::abs (shown_.position - origin) >= kSmallestArc)
    {
        g.setColour (shown_.dimmed ? theme::kTextSecondary : shown_.endless ? theme::kEndless : theme::kEffect);
        strokeArc (g, centre, track, trackWidth, juce::jmin (origin, shown_.position),
                   juce::jmax (origin, shown_.position));
    }

    juce::Path pointer;
    pointer.startNewSubPath (onCircle (centre, inner, shown_.position));
    pointer.lineTo (onCircle (centre, outer, shown_.position));
    g.setColour (theme::kKnobPointer);
    g.strokePath (pointer, juce::PathStrokeType (pointerWidth, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

    if (keyboardFocus_ && isEnabled())
    {
        const float ring = dial - theme::kFocusRingWidthPx;
        g.setColour (theme::kFocusRing);
        g.drawEllipse (juce::Rectangle<float> (ring, ring).withCentre (centre), theme::kFocusRingWidthPx);
    }
}

void Knob::paintTexts (juce::Graphics& g) const
{
    const bool big = style_ == Style::big;
    const auto just = big ? juce::Justification::centred : juce::Justification::centredLeft;
    const auto name = label();
    const auto nameFont = fonts_->semiBold (big ? theme::kFontLargePx : theme::kFontBodyPx);

    g.setColour (lit_ ? theme::kTextHot : shown_.dimmed ? theme::kTextSecondary : theme::kText);
    g.setFont (nameFont);
    g.drawText (name, nameArea(), just, false);

    if (shown_.locked) // a padlock right of the name
    {
        const float width = juce::GlyphArrangement::getStringWidth (nameFont, name);
        const auto area = nameArea().toFloat();
        const float x = (big ? area.getCentreX() + width * 0.5f : area.getX() + width) + kLockGapPx;
        const juce::Rectangle<float> body (x, area.getCentreY() - (kLockBodyHeightPx - kLockShackleHeightPx) * 0.5f,
                                           kLockWidthPx, kLockBodyHeightPx);
        juce::Path shackle;
        shackle.startNewSubPath (body.getX() + kLockShackleInsetPx, body.getY());
        shackle.lineTo (body.getX() + kLockShackleInsetPx, body.getY() - kLockShackleHeightPx * 0.5f);
        shackle.quadraticTo (body.getCentreX(), body.getY() - kLockShackleHeightPx * 1.5f,
                             body.getRight() - kLockShackleInsetPx, body.getY() - kLockShackleHeightPx * 0.5f);
        shackle.lineTo (body.getRight() - kLockShackleInsetPx, body.getY());
        g.strokePath (shackle, juce::PathStrokeType (kLockStrokePx));
        g.fillRect (body);
    }

    g.setColour (shown_.dimmed ? theme::kTextSecondary : shown_.endless ? theme::kEndless : theme::kText);
    g.setFont (fonts_->regular (big ? theme::kFontValuePx : theme::kFontBodyPx));
    g.drawText (shown_.text, valueArea(), just, false);
}

void Knob::paint (juce::Graphics& g)
{
    if (! isEnabled())
        g.beginTransparencyLayer (theme::kDisabledAlpha);
    paintDial (g);
    paintTexts (g);
    if (! isEnabled())
        g.endTransparencyLayer();
}

void Knob::updateLit()
{
    const bool lit = isEnabled() && (hovered_ || dragging_ || keyboardFocus_);
    if (lit != lit_)
    {
        lit_ = lit;
        if (onHighlight)
            onHighlight (param_, lit);
    }
    repaint();
}

template <typename Action>
void Knob::writeAndTell (Action&& action)
{
    const auto before = context_.parameters.read();
    action();
    refresh();
    if (context_.parameters.read() != before && onValueChanged)
        onValueChanged();
}

void Knob::mouseEnter (const juce::MouseEvent&)
{
    hovered_ = true;
    updateLit();
}

void Knob::mouseExit (const juce::MouseEvent&)
{
    hovered_ = false;
    updateLit();
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled())
        return;

    if (e.mods.isPopupMenu()) // the host's menu, where the format offers one (plan J3, B6)
    {
        if (auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>())
            if (auto* host = editor->getHostContext())
                if (auto menu = host->getContextMenuForParameter (&context_.parameters.parameter (hostParameter())))
                    menu->showNativeMenu (editor->getLocalPoint (this, e.getPosition()));
        return;
    }
    if (! e.mods.isLeftButtonDown())
        return;

    pressedAt_ = e.position;
    moved_ = false;
    dragging_ = true;
    keyboardFocus_ = false;
    gesture_.beginDrag (e.position.y);
    updateLit();
}

void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging_)
        return;
    moved_ = moved_ || e.position.getDistanceFrom (pressedAt_) > kClickSlopPx;
    if (moved_)
        writeAndTell ([&] { gesture_.drag (e.position.y, e.mods.isShiftDown()); });
}

void Knob::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging_)
        return;
    gesture_.endDrag();
    dragging_ = false;
    updateLit();

    if (moved_)
        return;
    const auto at = pressedAt_.toInt();
    // The second click of a double click does not open the field (it resets), but does turn the lock back.
    if (valueArea().contains (at) && e.getNumberOfClicks() == 1)
    {
        openEntry();
    }
    else if (param_ == Param::mix && nameArea().contains (at))
    {
        toggleMixLock();
    }
}

void Knob::toggleMixLock()
{
    context_.presets.setMixLocked (! context_.presets.isMixLocked());
    refresh();
}

void Knob::finishEditing()
{
    if (entry_.isOpen())
        entry_.commitNow();
}

void Knob::mouseDoubleClick (const juce::MouseEvent& e)
{
    // On the Mix name a double click is two clicks on the lock, not a reset.
    if (! isEnabled() || ! e.mods.isLeftButtonDown() || (param_ == Param::mix && nameArea().contains (e.getPosition())))
        return;
    writeAndTell ([this] { gesture_.reset(); });
}

void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! isEnabled() || wheel.isInertial)
        return;
    // Shift turns a vertical wheel into a horizontal one on macOS.
    const float delta = (std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? -wheel.deltaX : wheel.deltaY)
                        * (wheel.isReversed ? -1.0f : 1.0f);
    if (juce::exactlyEqual (delta, 0.0f))
        return;
    const double steps = wheel.isSmooth ? static_cast<double> (delta / kWheelDeltaPerStep)
                                        : (delta > 0.0f ? 1.0 : -1.0);
    writeAndTell ([&] { gesture_.nudge (steps, e.mods.isShiftDown()); });
}

bool Knob::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    if (! isEnabled() || mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown())
        return false;

    if (param_ == Param::mix && juce::CharacterFunctions::toLowerCase (key.getTextCharacter()) == kLockKey)
    {
        keyboardFocus_ = true;
        updateLit();
        toggleMixLock();
        return true;
    }

    double steps = 0.0;
    if (key.isKeyCode (juce::KeyPress::upKey) || key.isKeyCode (juce::KeyPress::rightKey))
        steps = 1.0;
    else if (key.isKeyCode (juce::KeyPress::downKey) || key.isKeyCode (juce::KeyPress::leftKey))
        steps = -1.0;
    else
        return false; // left to the host

    keyboardFocus_ = true;
    updateLit();
    writeAndTell ([&] { gesture_.nudge (steps, mods.isShiftDown()); });
    return true;
}

void Knob::focusGained (FocusChangeType cause)
{
    keyboardFocus_ = cause != focusChangedByMouseClick;
    updateLit();
}

void Knob::focusLost (FocusChangeType)
{
    keyboardFocus_ = false;
    updateLit();
}

void Knob::enablementChanged()
{
    if (! isEnabled())
    {
        gesture_.close();
        dragging_ = false;
        entry_.close();
    }
    updateLit();
}

void Knob::openEntry()
{
    gesture_.close();
    const int note = syncNote();
    // Depth may be shown as "set, obtained", which cannot be typed back: the field opens with the set one.
    auto initial = shown_.text;
    if (note > 0)
        initial = fromStd (params::toText (infoOf (hostParameter()), note));
    else if (param_ == Param::modDepth)
        initial = fromStd (params::toText (infoOf (param_), context_.parameters.get (param_)));
    entryText_ = initial;
    entry_.open (initial, text (strings::kValueEntryName).replace ("{0}", text (strings::kParamNames[indexOf (param_)])));
}

void Knob::commitEntry (const juce::String& typed)
{
    const bool hadKeyboard = entry_.hasKeyboardFocus (true);
    // An untouched field writes nothing: the rounded text is not the value.
    const auto writes = typed == entryText_ ? std::nullopt
                                            : parseEntry (param_, typed, context_.parameters.read(), context_.bpm.load());
    entry_.close();
    if (writes.has_value())
        writeAndTell ([&]
        {
            ControlGesture::closeAll (context_.parameters);
            const ParameterSet::ScopedAction action (context_.parameters);
            for (const auto& w : *writes)
                context_.parameters.write (w.param, w.value);
        });
    if (hadKeyboard && isShowing())
        grabKeyboardFocus();
}

std::unique_ptr<juce::AccessibilityHandler> Knob::createAccessibilityHandler()
{
    std::function<void()> lock;
    if (param_ == Param::mix)
        lock = [this] { toggleMixLock(); };
    return makeKnobHandler (*this, param_, context_.parameters, context_.bpm, [this] (double position)
    {
        if (isEnabled())
            writeAndTell ([&] { gesture_.commitPosition (position); });
    }, std::move (lock));
}

} // namespace confine::ui
