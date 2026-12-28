#include "Widgets.h"

#include "BinaryData.h"

namespace p = gristo::params;
using namespace theme;

// ---------------------------------------------------------------------------------
// Look and feel

GristoLookAndFeel::GristoLookAndFeel()
{
    regular_ = juce::Typeface::createSystemTypefaceFor(GristoFonts::InterRegular_ttf, GristoFonts::InterRegular_ttfSize);
    semibold_ = juce::Typeface::createSystemTypefaceFor(GristoFonts::InterSemiBold_ttf, GristoFonts::InterSemiBold_ttfSize);
    setColour(juce::ResizableWindow::backgroundColourId, colours::background);
    setColour(juce::Slider::textBoxTextColourId, colours::text);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Label::textColourId, colours::text);
    setColour(juce::ComboBox::backgroundColourId, colours::surface);
    setColour(juce::ComboBox::outlineColourId, colours::outline);
    setColour(juce::ComboBox::textColourId, colours::text);
    setColour(juce::ComboBox::arrowColourId, colours::dim);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff1b1c21));
    setColour(juce::PopupMenu::textColourId, colours::text);
    setColour(juce::PopupMenu::headerTextColourId, colours::dim);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, colours::accent.withAlpha(0.16f));
    setColour(juce::PopupMenu::highlightedTextColourId, colours::accent);
    setColour(juce::ToggleButton::textColourId, colours::text);
    setColour(juce::TextButton::buttonColourId, colours::surface);
    setColour(juce::TextButton::textColourOffId, colours::text);
    setColour(juce::TextEditor::backgroundColourId, colours::surface);
    setColour(juce::TextEditor::outlineColourId, colours::outline);
    setColour(juce::TextEditor::focusedOutlineColourId, colours::accent.withAlpha(0.6f));
    setColour(juce::TextEditor::textColourId, colours::text);
    setColour(juce::TextEditor::highlightColourId, colours::accent.withAlpha(0.3f));
    setColour(juce::CaretComponent::caretColourId, colours::accent);
    setColour(juce::TooltipWindow::backgroundColourId, juce::Colour(0xff1b1c21));
    setColour(juce::TooltipWindow::textColourId, colours::text);
    setColour(juce::ScrollBar::thumbColourId, colours::outline);
    setColour(juce::AlertWindow::backgroundColourId, colours::panel);
    setColour(juce::AlertWindow::textColourId, colours::text);
    juce::LookAndFeel::setDefaultLookAndFeel(this); // so fonts made anywhere resolve to Inter
}

GristoLookAndFeel::~GristoLookAndFeel()
{
    if (&juce::LookAndFeel::getDefaultLookAndFeel() == this)
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
}

juce::Typeface::Ptr GristoLookAndFeel::getTypefaceForFont(const juce::Font& font)
{
    if (font.getTypefaceName() == juce::Font::getDefaultSansSerifFontName() && regular_ != nullptr)
        return font.isBold() ? semibold_ : regular_;
    return LookAndFeel_V4::getTypefaceForFont(font);
}

void GristoLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float pos,
                                         float startAngle, float endAngle, juce::Slider& slider)
{
    const bool isRandom = slider.getProperties()["random"];
    const auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(3.0f);
    const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    auto angleOf = [&](float proportion) { return startAngle + juce::jlimit(0.0f, 1.0f, proportion) * (endAngle - startAngle); };
    const float angle = angleOf(pos);
    const bool small = radius < 18.0f;
    const float stroke = small ? 2.0f : 2.6f;
    const juce::Colour valueColour = isRandom ? colours::random : colours::accent;
    const bool over = slider.isMouseOverOrDragging() && slider.isEnabled();

    // The track and the value: thin arcs.
    const float arcR = radius - stroke * 0.5f;
    // "centred" knobs (50% = as designed) draw their value out from the top.
    const bool centred = slider.getProperties()["centred"];
    const float from = centred ? angleOf(0.5f) : startAngle;
    juce::Path track, value;
    track.addCentredArc(centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    value.addCentredArc(centre.x, centre.y, arcR, arcR, 0.0f, std::min(from, angle), std::max(from, angle), true);
    const juce::PathStrokeType arcStroke(stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour(colours::outline);
    g.strokePath(track, arcStroke);
    g.setColour(slider.isEnabled() ? valueColour : valueColour.withAlpha(0.35f));
    if (centred ? std::abs(pos - 0.5f) > 0.004f : pos > 0.001f)
        g.strokePath(value, arcStroke);
    if (centred) // the design's own setting: a small mark at the top
    {
        g.setColour(colours::outline.brighter(0.5f));
        const auto top = centre.getPointOnCircumference(arcR, from);
        g.fillEllipse(juce::Rectangle<float>(stroke * 1.4f, stroke * 1.4f).withCentre(top));
    }

    // The cap: a quiet disc, lit softly from above.
    const float capR = radius * (small ? 0.58f : 0.66f);
    const auto cap = juce::Rectangle<float>(capR * 2.0f, capR * 2.0f).withCentre(centre);
    g.setGradientFill(juce::ColourGradient(colours::surface.brighter(over ? 0.22f : 0.12f), centre.x, cap.getY(),
                                           colours::surface.darker(0.25f), centre.x, cap.getBottom(), false));
    g.fillEllipse(cap);
    g.setColour(juce::Colours::white.withAlpha(0.05f));
    g.drawEllipse(cap.reduced(0.5f), 1.0f);

    // Modulation rings (between the cap and the track), one per routed lane, plus the live value.
    if (auto* ms = dynamic_cast<ModSlider*>(&slider))
    {
        float r = arcR - stroke - 1.5f;
        for (const ModRing& ring : ms->rings)
        {
            if (r < capR + 1.0f)
                break;
            juce::Path arc;
            const float a0 = angleOf(std::min(ring.from, ring.to));
            const float a1 = angleOf(std::max(ring.from, ring.to));
            arc.addCentredArc(centre.x, centre.y, r, r, 0.0f, a0, std::max(a1, a0 + 0.02f), true);
            g.setColour(ring.colour);
            g.strokePath(arc, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            r -= 2.4f;
        }
        if (ms->live >= 0.0f)
        {
            const auto dot = centre.getPointOnCircumference(arcR, angleOf(ms->live));
            g.setColour(juce::Colours::white);
            g.fillEllipse(dot.x - 2.2f, dot.y - 2.2f, 4.4f, 4.4f);
        }
    }

    // The pointer: a short line on the cap.
    g.setColour(slider.isEnabled() ? colours::text : colours::dim);
    g.drawLine({ centre.getPointOnCircumference(capR * 0.35f, angle), centre.getPointOnCircumference(capR * 0.85f, angle) },
               small ? 1.6f : 2.0f);
}

void GristoLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                         float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle style,
                                         juce::Slider& slider)
{
    if (style != juce::Slider::LinearBar)
    {
        LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
        return;
    }
    const auto area = juce::Rectangle<int>(x, y, width, height).toFloat();
    g.setColour(colours::surface);
    g.fillRoundedRectangle(area, 7.0f);
    const juce::Colour fill = slider.findColour(juce::Slider::trackColourId);
    const bool bipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0;
    const float from = bipolar ? area.getCentreX() : area.getX();
    const float lo = std::min(from, sliderPos), hi = std::max(from, sliderPos);
    {
        juce::Graphics::ScopedSaveState clip(g);
        juce::Path rounded;
        rounded.addRoundedRectangle(area, 7.0f);
        g.reduceClipRegion(rounded);
        if (hi - lo > 0.75f || !bipolar) // at rest a two-way bar is empty: no line through its "0 %"
        {
            g.setColour(fill.withAlpha(0.32f));
            g.fillRect(juce::Rectangle<float>(lo, area.getY(), std::max(1.0f, hi - lo), area.getHeight()));
            g.setColour(fill.withAlpha(0.9f));
            g.fillRect(juce::Rectangle<float>(sliderPos - 1.0f, area.getY(), 2.0f, area.getHeight()));
        }
    }
    g.setColour(colours::outline);
    g.drawRoundedRectangle(area.reduced(0.5f), 7.0f, 1.0f);
    if (bipolar) // the centre: two small ticks, clear of the value text
    {
        g.setColour(colours::dim.withAlpha(0.6f));
        g.drawVerticalLine(juce::roundToInt(area.getCentreX()), area.getY() + 2.0f, area.getY() + 5.0f);
        g.drawVerticalLine(juce::roundToInt(area.getCentreX()), area.getBottom() - 5.0f, area.getBottom() - 2.0f);
    }
}

void GristoLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down)
{
    // A soft pill: off is a quiet surface; on glows in its colour without shouting.
    auto area = b.getLocalBounds().toFloat().reduced(1.5f);
    const bool on = b.getToggleState();
    const juce::Colour colour = b.isColourSpecified(juce::TextButton::buttonOnColourId) ? b.findColour(juce::TextButton::buttonOnColourId) : colours::accent;
    const float corner = std::min(7.0f, area.getHeight() * 0.5f);
    g.setColour(on ? colour.withAlpha(down ? 0.32f : 0.2f) : (highlighted ? colours::surface.brighter(0.08f) : colours::surface));
    g.fillRoundedRectangle(area, corner);
    g.setColour(on ? colour.withAlpha(0.65f) : colours::outline);
    g.drawRoundedRectangle(area.reduced(0.5f), corner, 1.0f);
    g.setColour(on ? colour.brighter(0.15f) : (highlighted ? colours::text : colours::dim.brighter(0.25f)));
    g.setFont(juce::FontOptions(area.getHeight() < 22.0f ? 11.0f : 12.0f, juce::Font::bold));
    const juce::String kind = b.getProperties()["kind"].toString();
    if (kind == "power" || kind == "led")
    {
        // A part's on switch: a light, and (with room) the state it is in, not the word "On" while off.
        const bool text = kind == "power";
        const auto light = juce::Rectangle<float>(8.0f, 8.0f).withCentre({ text ? area.getX() + 13.0f : area.getCentreX(), area.getCentreY() });
        g.setColour(on ? colour.brighter(0.2f) : colours::faint);
        if (on)
            g.fillEllipse(light);
        else
            g.drawEllipse(light.reduced(0.6f), 1.2f);
        if (text)
        {
            g.setColour(on ? colour.brighter(0.15f) : colours::text.withAlpha(0.75f));
            g.drawText(on ? "On" : "Off", area.toNearestInt().withTrimmedLeft(20).withTrimmedRight(3), juce::Justification::centred);
        }
        return;
    }
    if (kind == "play")
    {
        g.setColour(on ? colour.brighter(0.15f) : colours::text);
        const float cy = area.getCentreY(), x = area.getX() + 11.0f;
        juce::Path icon;
        icon.addTriangle(x, cy - 5.0f, x, cy + 5.0f, x + 8.5f, cy);
        g.fillPath(icon);
        g.drawText(b.getButtonText(), area.toNearestInt().withTrimmedLeft(22), juce::Justification::centredLeft);
        return;
    }
    g.drawFittedText(b.getButtonText(), area.toNearestInt().reduced(4, 0), juce::Justification::centred, 1, 0.8f);
}

void GristoLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour& background, bool highlighted, bool down)
{
    auto area = b.getLocalBounds().toFloat().reduced(1.0f);
    const float corner = std::min(8.0f, area.getHeight() * 0.5f);
    const bool on = b.getToggleState();
    if (on)
    {
        // Active: tinted in its own colour (the part's, or amber), not a solid block.
        const juce::Colour colour = b.findColour(juce::TextButton::buttonOnColourId);
        g.setColour(colours::surface.interpolatedWith(colour, down ? 0.36f : (highlighted ? 0.3f : 0.24f)));
        g.fillRoundedRectangle(area, corner);
        g.setColour(colour.withAlpha(0.6f));
        g.drawRoundedRectangle(area.reduced(0.5f), corner, 1.0f);
        return;
    }
    g.setColour(highlighted ? background.brighter(down ? 0.12f : 0.07f) : background);
    g.fillRoundedRectangle(area, corner);
    g.setColour(juce::Colours::white.withAlpha(highlighted ? 0.09f : 0.05f));
    g.drawRoundedRectangle(area.reduced(0.5f), corner, 1.0f);
}

juce::Font GristoLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
{
    return juce::Font(juce::FontOptions(std::min(13.5f, static_cast<float>(buttonHeight) * 0.5f), juce::Font::bold));
}

void GristoLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool highlighted, bool)
{
    const bool on = b.getToggleState();
    juce::Colour colour = on ? b.findColour(juce::TextButton::buttonOnColourId).brighter(0.35f) : b.findColour(juce::TextButton::textColourOffId);
    if (!b.isEnabled())
        colour = colours::faint;
    else if (!on && !highlighted)
        colour = colour.withMultipliedAlpha(0.88f);
    g.setColour(colour);
    g.setFont(getTextButtonFont(b, b.getHeight()));
    g.drawFittedText(b.getButtonText(), b.getLocalBounds().reduced(6, 2), juce::Justification::centred, 1, 0.75f);
}

void GristoLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto area = juce::Rectangle<int>(width, height).toFloat().reduced(0.5f);
    const bool over = box.isMouseOver(true) && box.isEnabled();
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId).brighter(over ? 0.07f : 0.0f));
    g.fillRoundedRectangle(area, 7.0f);
    g.setColour(juce::Colours::white.withAlpha(over ? 0.09f : 0.05f));
    g.drawRoundedRectangle(area, 7.0f, 1.0f);
    // A thin chevron.
    const float cx = static_cast<float>(width) - 13.0f, cy = static_cast<float>(height) * 0.5f;
    juce::Path chevron;
    chevron.startNewSubPath(cx - 4.0f, cy - 1.8f);
    chevron.lineTo(cx, cy + 2.2f);
    chevron.lineTo(cx + 4.0f, cy - 1.8f);
    g.setColour(box.isEnabled() ? box.findColour(juce::ComboBox::arrowColourId) : colours::faint);
    g.strokePath(chevron, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font GristoLookAndFeel::getComboBoxFont(juce::ComboBox& box)
{
    return juce::Font(juce::FontOptions(std::min(13.5f, static_cast<float>(box.getHeight()) * 0.55f)));
}

void GristoLookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    label.setBounds(4, 1, box.getWidth() - 24, box.getHeight() - 2);
    label.setFont(getComboBoxFont(box));
}

void GristoLookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height)
{
    g.fillAll(findColour(juce::PopupMenu::backgroundColourId));
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.drawRect(0, 0, width, height);
}

juce::Font GristoLookAndFeel::getPopupMenuFont() { return juce::Font(juce::FontOptions(14.0f)); }

void GristoLookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height)
{
    const auto area = juce::Rectangle<int>(width, height).toFloat();
    g.setColour(findColour(juce::TooltipWindow::backgroundColourId));
    g.fillRoundedRectangle(area, 6.0f);
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawRoundedRectangle(area.reduced(0.5f), 6.0f, 1.0f);
    g.setColour(findColour(juce::TooltipWindow::textColourId));
    g.setFont(juce::FontOptions(12.5f));
    g.drawFittedText(text, area.toNearestInt().reduced(8, 4), juce::Justification::centredLeft, 4);
}

// ---------------------------------------------------------------------------------
// Drop targets

bool ModDropTarget::isInterestedInDragSource(const SourceDetails& details)
{
    return onLaneDropped != nullptr && details.description.toString().startsWith(kDragPrefix);
}

void ModDropTarget::itemDropped(const SourceDetails& details)
{
    setDropHover(false);
    const int lane = details.description.toString().fromFirstOccurrenceOf(kDragPrefix, false, false).getIntValue();
    const bool lfo = lane >= gristo::kLfoSourceBase && lane < gristo::kNumModSources;
    if (onLaneDropped && ((lane >= 0 && lane < gristo::kNumModLanes) || lfo))
        onLaneDropped(lane);
}

void ModSlider::paint(juce::Graphics& g)
{
    juce::Slider::paint(g);
    if (dropHover)
    {
        g.setColour(colours::text.withAlpha(0.8f));
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.0f), 6.0f, 1.5f);
    }
}

void ModSlider::setDropHover(bool hover)
{
    dropHover = hover;
    repaint();
}

// ---------------------------------------------------------------------------------
// Note selector

NoteSelector::NoteSelector(juce::RangedAudioParameter& parameter)
    : attachment_(parameter, [this](float value) {
          note_ = juce::roundToInt(value);
          repaint();
      })
{
    attachment_.sendInitialUpdate();
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void NoteSelector::setNote(int note)
{
    attachment_.setValueAsCompleteGesture(static_cast<float>(juce::jlimit(0, 127, note)));
}

void NoteSelector::paint(juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(colours::background);
    g.fillRoundedRectangle(area, 4.0f);
    g.setColour(isMouseOver() ? colours::text : colours::outline);
    g.drawRoundedRectangle(area, 4.0f, 1.0f);
    g.setColour(colours::text);
    g.setFont(juce::FontOptions(12.0f));
    g.drawText(p::noteDisplayName(note_), area, juce::Justification::centred);
}

void NoteSelector::mouseDown(const juce::MouseEvent&)
{
    juce::PopupMenu menu;
    for (int octave = -2; octave <= 8; ++octave)
    {
        juce::PopupMenu sub;
        bool containsCurrent = false;
        for (int pc = 0; pc < 12; ++pc)
        {
            const int n = (octave + 2) * 12 + pc;
            if (n > 127)
                break;
            juce::String text = p::noteDisplayName(n);
            if (const char* gm = juce::MidiMessage::getRhythmInstrumentName(n))
                text << "   " << gm;
            sub.addItem(n + 1, text, true, n == note_);
            containsCurrent |= n == note_;
        }
        menu.addSubMenu("Octave " + juce::String(octave), sub, true, nullptr, containsCurrent);
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                       [safe = juce::Component::SafePointer<NoteSelector>(this)](int result) {
                           if (safe != nullptr && result > 0)
                               safe->setNote(result - 1);
                       });
}

void NoteSelector::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const float delta = std::abs(wheel.deltaY) > std::abs(wheel.deltaX) ? wheel.deltaY : -wheel.deltaX;
    if (delta > 0.0f)
        setNote(note_ + 1);
    else if (delta < 0.0f)
        setNote(note_ - 1);
}

// ---------------------------------------------------------------------------------
// Number selector

NumberSelector::NumberSelector(juce::RangedAudioParameter& parameter, juce::String prefix, int minValue, int maxValue,
                               juce::String suffix, int menuStep, bool showSign)
    : attachment_(parameter, [this](float v) { value_ = juce::roundToInt(v); repaint(); }),
      prefix_(std::move(prefix)), suffix_(std::move(suffix)), min_(minValue), max_(maxValue),
      menuStep_(std::max(1, menuStep)), showSign_(showSign)
{
    attachment_.sendInitialUpdate();
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void NumberSelector::setValue(int value)
{
    attachment_.setValueAsCompleteGesture(static_cast<float>(juce::jlimit(min_, max_, value)));
}

juce::String NumberSelector::text(int value) const
{
    return prefix_ + (showSign_ && value > 0 ? "+" : "") + juce::String(value) + suffix_;
}

void NumberSelector::paint(juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(colours::background);
    g.fillRoundedRectangle(area, 4.0f);
    g.setColour(isMouseOver() ? colours::text : colours::outline);
    g.drawRoundedRectangle(area, 4.0f, 1.0f);
    g.setColour(colours::text);
    g.setFont(juce::FontOptions(11.5f));
    g.drawText(text(value_), area, juce::Justification::centred);
}

void NumberSelector::mouseDown(const juce::MouseEvent&)
{
    juce::PopupMenu menu;
    if (!preferred_.empty())
    {
        juce::PopupMenu other;
        for (int v = min_; v <= max_; ++v)
            if (std::find(preferred_.begin(), preferred_.end(), v) != preferred_.end())
                menu.addItem(v - min_ + 1, text(v), true, v == value_);
            else
                other.addItem(v - min_ + 1, text(v), true, v == value_);
        menu.addSubMenu("Other", other);
    }
    else
        for (int v = min_; v <= max_; ++v)
            if ((v - min_) % menuStep_ == 0 || v == value_)
                menu.addItem(v - min_ + 1, text(v), true, v == value_);
    juce::Component::SafePointer<NumberSelector> safe(this);
    const int base = min_;
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [safe, base](int result) {
        if (safe != nullptr && result > 0)
            safe->setValue(base + result - 1);
    });
}

void NumberSelector::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const float delta = std::abs(wheel.deltaY) > std::abs(wheel.deltaX) ? wheel.deltaY : -wheel.deltaX;
    if (delta > 0.0f)
        setValue(value_ + 1);
    else if (delta < 0.0f)
        setValue(value_ - 1);
}

// ---------------------------------------------------------------------------------
// Arp view

void ArpView::paint(juce::Graphics& g)
{
    using namespace gristo;
    const auto bounds = getLocalBounds().toFloat();
    const auto colour = arpColours[arp_];
    g.setColour(colours::background);
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(dropHover_ ? colours::accent : colours::outline);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, dropHover_ ? 2.0f : 1.0f);

    // Lanes routed to Transpose: a dot per lane and the current offset.
    if (!transposeLanes.empty())
    {
        auto tag = bounds.reduced(8.0f, 5.0f).removeFromTop(12.0f);
        g.setFont(juce::FontOptions(10.0f));
        g.setColour(colours::dim);
        const juce::String text = showLive ? "Transpose " + juce::String(liveTranspose > 0 ? "+" : "") + juce::String(liveTranspose)
                                           : juce::String("Transpose");
        g.drawText(text, tag, juce::Justification::centredRight);
        float x = tag.getRight() - static_cast<float>(text.length()) * 5.6f - 8.0f;
        for (const auto& c : transposeLanes)
        {
            g.setColour(c);
            g.fillEllipse(x - 6.0f, tag.getCentreY() - 3.0f, 6.0f, 6.0f);
            x -= 9.0f;
        }
    }

    const auto a = static_cast<size_t>(arp_);
    std::array<int, kMaxHeldNotes> held {};
    const int heldCount = std::clamp(processor_.displayArpInputCount[a].load(), 0, kMaxHeldNotes);
    for (int i = 0; i < heldCount; ++i)
        held[static_cast<size_t>(i)] = processor_.displayArpInput[a][static_cast<size_t>(i)].load();
    const ArpPool pool = Arp::pool(params_, held.data(), heldCount);

    auto area = bounds.reduced(8.0f, 6.0f);
    auto caption = area.removeFromBottom(14.0f);
    g.setFont(juce::FontOptions(10.5f));
    g.setColour(colours::dim);
    juce::String text;
    if (!params_.enabled)
        text = "Off - switch On to play";
    else if (heldCount > 0)
        text = juce::String(heldCount) + (heldCount == 1 ? " note" : " notes") + " from MIDI in";
    else if (params_.mode == ArpMode::Generate)
        text = juce::MidiMessage::getMidiNoteName(params_.root, true, true, 3) + " " + arpScaleName(params_.scale);
    else
        text = "Hold notes on Gristo's MIDI input";
    g.drawText(text, caption, juce::Justification::centredLeft);
    if (pool.size == 0)
        return;

    const bool playing = processor_.displayPlaying.load();
    const std::int64_t count = processor_.displayArpCount[a].load();
    const int resetLen = Engine::resetSteps(params_);
    const auto step = static_cast<std::int64_t>(std::floor(processor_.heardPpq() * kStepsPerBeat));
    const std::int64_t cycle = playing ? floorDiv(step, resetLen) : 0;
    const ArpPattern pattern = Arp::pattern(params_.seed, params_.mutate, cycle);
    const bool generate = params_.mode == ArpMode::Generate;
    // Arp mode: one column per step of the order's cycle (Up/Down: each note once,
    // Up/Down: there and back), showing the window that holds the current step.
    const int period = params_.order == ArpOrder::UpDown ? std::max(1, 2 * pool.size - 2) : pool.size;
    const int columns = std::min(generate ? std::clamp(params_.length, 1, kMaxArpSteps) : period, kMaxArpSteps);
    const std::int64_t k = playing && count > 0 ? count - 1 : -1;
    const std::int64_t base = k >= 0 && !generate ? k - k % columns : 0;
    const int current = k >= 0 ? static_cast<int>(k % columns) : -1;
    const float colW = area.getWidth() / static_cast<float>(columns);
    // As played keeps the held order, so the range comes from the notes themselves.
    const auto [loIt, hiIt] = std::minmax_element(pool.notes.begin(), pool.notes.begin() + pool.size);
    const int lo = *loIt, hi = *hiIt;
    auto heightOf = [lo, hi](int note) {
        return hi > lo ? 0.15f + 0.85f * static_cast<float>(note - lo) / static_cast<float>(hi - lo) : 0.6f;
    };

    juce::Point<float> lastTop;
    bool lastSlide = false;
    for (int i = 0; i < columns; ++i)
    {
        const auto col = juce::Rectangle<float>(area.getX() + i * colW + 1.0f, area.getY(), colW - 2.0f, area.getHeight());
        if (i == current)
        {
            g.setColour(juce::Colours::white.withAlpha(0.12f));
            g.fillRect(col);
        }
        const ArpNote n = Arp::noteFor(params_, pool, pattern, generate ? i : base + i, cycle);
        if (!n.play)
        {
            g.setColour(colour.withAlpha(0.35f));
            g.drawRect(col.withTop(col.getBottom() - 4.0f), 1.0f);
            lastSlide = false;
            continue;
        }
        const float h = col.getHeight() * heightOf(n.note);
        // With Gate Var a bar is as wide as its note is long (the gate itself a bit under full).
        const float length = juce::jlimit(0.3f, 1.0f, 1.0f - 0.3f * params_.gateVariation + 0.17f * std::log2(n.gateScale));
        const auto bar = col.withTop(col.getBottom() - h).withWidth(generate ? col.getWidth() * length : col.getWidth());
        g.setColour(colour.withAlpha(n.accent ? 1.0f : 0.6f));
        g.fillRoundedRectangle(bar, 2.0f);
        if (n.accent)
        {
            g.setColour(juce::Colours::white);
            g.fillEllipse(bar.getCentreX() - 2.0f, bar.getY() - 6.0f, 4.0f, 4.0f);
        }
        if (lastSlide)
        {
            g.setColour(colours::text);
            g.drawLine({ lastTop, { bar.getX(), bar.getY() } }, 1.5f);
        }
        lastTop = { bar.getRight(), bar.getY() };
        lastSlide = n.slide;
    }
}

// ---------------------------------------------------------------------------------
// Velocity range

VelocityRange::VelocityRange(juce::RangedAudioParameter& minParam, juce::RangedAudioParameter& maxParam, juce::Colour colour)
    : colour_(colour),
      minAttachment_(minParam, [this](float v) { min_ = juce::roundToInt(v); repaint(); }),
      maxAttachment_(maxParam, [this](float v) { max_ = juce::roundToInt(v); repaint(); })
{
    minAttachment_.sendInitialUpdate();
    maxAttachment_.sendInitialUpdate();
}

juce::Rectangle<float> VelocityRange::barArea() const
{
    return getLocalBounds().toFloat().reduced(4.0f, 2.0f);
}

int VelocityRange::velocityAt(float x) const
{
    const auto bar = barArea();
    return juce::jlimit(1, 127, 1 + juce::roundToInt((x - bar.getX()) / bar.getWidth() * 126.0f));
}

void VelocityRange::paint(juce::Graphics& g)
{
    const auto bar = barArea();
    g.setColour(colours::background);
    g.fillRoundedRectangle(bar, 4.0f);
    auto xOf = [&](int v) { return bar.getX() + bar.getWidth() * static_cast<float>(v - 1) / 126.0f; };
    const int lo = std::min(min_, max_), hi = std::max(min_, max_);
    const auto range = juce::Rectangle<float>(xOf(lo), bar.getY(), std::max(2.0f, xOf(hi) - xOf(lo)), bar.getHeight());
    g.setColour(colour_.withAlpha(0.55f));
    g.fillRoundedRectangle(range, 3.0f);
    g.setColour(colour_);
    g.fillRect(range.withWidth(2.0f));
    g.fillRect(range.withX(range.getRight() - 2.0f).withWidth(2.0f));

    if (showLive && !rings.empty())
    {
        const float pos = juce::jlimit(0.0f, 1.0f, gristo::kNormalVelocity + liveOffset);
        const float x = range.getX() + range.getWidth() * pos;
        g.setColour(juce::Colours::white);
        g.drawVerticalLine(juce::roundToInt(x), bar.getY() + 1.0f, bar.getBottom() - 1.0f);
    }

    g.setColour(colours::text);
    g.setFont(juce::FontOptions(11.0f));
    g.drawText(juce::String(lo) + juce::String::fromUTF8(" \xe2\x80\x93 ") + juce::String(hi), bar, juce::Justification::centred);

    float dx = bar.getRight() - 5.0f;
    for (const ModRing& ring : rings)
    {
        g.setColour(ring.colour);
        g.fillEllipse(dx - 2.5f, bar.getY() + 2.0f, 5.0f, 5.0f);
        dx -= 7.0f;
    }
    g.setColour(dropHover_ ? colours::text : colours::outline);
    g.drawRoundedRectangle(bar, 4.0f, dropHover_ ? 1.5f : 1.0f);
}

void VelocityRange::mouseDown(const juce::MouseEvent& e)
{
    const int v = velocityAt(e.position.x);
    dragging_ = std::abs(v - min_) <= std::abs(v - max_) ? 0 : 1;
    if (min_ == max_)
        dragging_ = v < min_ ? 0 : 1;
    (dragging_ == 0 ? minAttachment_ : maxAttachment_).beginGesture();
    mouseDrag(e);
}

void VelocityRange::mouseDrag(const juce::MouseEvent& e)
{
    if (dragging_ < 0)
        return;
    const int v = velocityAt(e.position.x);
    if (dragging_ == 0)
        minAttachment_.setValueAsPartOfGesture(static_cast<float>(std::min(v, max_)));
    else
        maxAttachment_.setValueAsPartOfGesture(static_cast<float>(std::max(v, min_)));
}

void VelocityRange::mouseUp(const juce::MouseEvent&)
{
    if (dragging_ >= 0)
        (dragging_ == 0 ? minAttachment_ : maxAttachment_).endGesture();
    dragging_ = -1;
}

void VelocityRange::mouseDoubleClick(const juce::MouseEvent&)
{
    minAttachment_.setValueAsCompleteGesture(1.0f);
    maxAttachment_.setValueAsCompleteGesture(127.0f);
}

void VelocityRange::setDropHover(bool hover)
{
    dropHover_ = hover;
    repaint();
}

// ---------------------------------------------------------------------------------
// Map pad

MapPad::MapPad(juce::AudioProcessorValueTreeState& state, const gristo::DrumMap& map) : state_(state), map_(map)
{
    onLaneDropped = [this](int lane) {
        juce::PopupMenu menu;
        menu.addSectionHeader("Route lane " + juce::String(lane + 1) + " to");
        menu.addItem(1, "Map X (straight - syncopated)");
        menu.addItem(2, "Map Y (four on the floor - broken)");
        // (MSVC rejects init-captures in nested lambdas, so build the pointer first.)
        juce::Component::SafePointer<MapPad> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                           [safe, lane](int result) {
                               if (safe != nullptr && result > 0 && safe->onLaneAxisChosen)
                                   safe->onLaneAxisChosen(lane, result == 1 ? gristo::mod::kMapX : gristo::mod::kMapY);
                           });
    };
}

void MapPad::setRandomDisplay(float radius, std::optional<juce::Point<float>> livePosition)
{
    randomRadius_ = radius;
    livePosition_ = livePosition;
}

void MapPad::setDropHover(bool hover)
{
    dropHover_ = hover;
    repaint();
}

void MapPad::refreshHeat(const gristo::EngineParams& params)
{
    // Only recompute when something that changes density changed.
    juce::String key;
    pattern_ = params.pattern;
    pattern_.mode = gristo::PatternMode::Map;
    for (int v = 0; v < gristo::kNumVoices; ++v)
        key << juce::String(params.pattern.fill[static_cast<size_t>(v)], 3) << ",";
    key << (params.pattern.linear ? "L" : "");
    if (key == heatKey_ && heat_.isValid())
        return;
    // It takes a while (tens of ms on a tablet): while Fill knobs are being dragged or
    // a preset loads, redraw at most a few times a second instead of every frame.
    const auto now = juce::Time::getMillisecondCounter();
    if (heat_.isValid() && now - heatTime_ < 350)
        return;
    heatTime_ = now;
    heatKey_ = key;

#if JUCE_ANDROID || JUCE_IOS
    constexpr int res = 40;
#else
    constexpr int res = 64;
#endif
    gristo::PatternGenerator gen(map_);
    gristo::PatternParams pp = params.pattern;
    pp.mode = gristo::PatternMode::Map; // the map's own terrain, whichever mode plays
    pp.chaos = 0.0f;
    pp.mapRandom = 0.0f;
    pp.fillRandom = {};
    pp.probability.fill(1.0f);
    pp.probabilityRandom = {};

    std::vector<float> density(res * res);
    float maxDensity = 1e-3f;
    for (int iy = 0; iy < res; ++iy)
        for (int ix = 0; ix < res; ++ix)
        {
            pp.mapX = ix / float(res - 1);
            pp.mapY = iy / float(res - 1);
            int count = 0;
            for (int s = 0; s < gristo::kPatternSteps; ++s)
                for (const auto& h : gen.evaluate(pp, s))
                    count += h.on ? 1 : 0;
            const float d = count / float(gristo::kPatternSteps * gristo::kNumVoices);
            density[static_cast<size_t>(iy * res + ix)] = d;
            maxDensity = std::max(maxDensity, d);
        }

    // A topographic map of how busy the pattern gets: a quiet field from deep slate
    // (sparse) to warm umber (dense), with fine contour lines every tenth of the range
    // and a stronger one every half. The field is smoothed first, like terrain.
    for (int pass = 0; pass < 2; ++pass)
    {
        std::vector<float> blurred(density.size());
        for (int y = 0; y < res; ++y)
            for (int x = 0; x < res; ++x)
            {
                float sum = 0.0f, weight = 0.0f;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                    {
                        const int xx = std::clamp(x + dx, 0, res - 1), yy = std::clamp(y + dy, 0, res - 1);
                        const float w = (dx == 0 ? 2.0f : 1.0f) * (dy == 0 ? 2.0f : 1.0f);
                        sum += density[static_cast<size_t>(yy * res + xx)] * w;
                        weight += w;
                    }
                blurred[static_cast<size_t>(y * res + x)] = sum / weight;
            }
        density.swap(blurred);
    }
    maxDensity = 1e-3f;
    for (float d : density)
        maxDensity = std::max(maxDensity, d);
    constexpr int scale = 5;
    const int size = res * scale;
    auto densityAt = [&](float fx, float fy) {
        const int x0 = std::clamp(static_cast<int>(fx), 0, res - 1), y0 = std::clamp(static_cast<int>(fy), 0, res - 1);
        const int x1 = std::min(x0 + 1, res - 1), y1 = std::min(y0 + 1, res - 1);
        const float ax = fx - static_cast<float>(x0), ay = fy - static_cast<float>(y0);
        auto d = [&](int x, int y) { return density[static_cast<size_t>(y * res + x)]; };
        const float top = d(x0, y0) + (d(x1, y0) - d(x0, y0)) * ax, bottom = d(x0, y1) + (d(x1, y1) - d(x0, y1)) * ax;
        return std::sqrt(std::max(0.0f, top + (bottom - top) * ay) / maxDensity);
    };
    const juce::Colour stops[4] = { juce::Colour(0xff101217), juce::Colour(0xff1a2332), juce::Colour(0xff35312a), juce::Colour(0xff6b4c27) };
    auto ramp = [&](float t) {
        t = std::clamp(t, 0.0f, 1.0f) * 3.0f;
        const int i = std::min(2, static_cast<int>(t));
        return stops[i].interpolatedWith(stops[i + 1], t - static_cast<float>(i));
    };
    std::vector<float> field(static_cast<size_t>(size * size));
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            field[static_cast<size_t>(y * size + x)] = densityAt((static_cast<float>(x) + 0.5f) / scale - 0.5f, (static_cast<float>(y) + 0.5f) / scale - 0.5f);
    const juce::Colour line(0xffe9dcc3);
    heat_ = juce::Image(juce::Image::RGB, size, size, false);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            auto f = [&](int xx, int yy) { return field[static_cast<size_t>(std::clamp(yy, 0, size - 1) * size + std::clamp(xx, 0, size - 1))]; };
            const float t = f(x, y);
            juce::Colour c = ramp(t);
            // Antialiased contours: the distance to the nearest level, in pixels, from the slope.
            const float levels = t * 10.0f;
            const float slope = 10.0f * std::hypot(f(x + 1, y) - f(x - 1, y), f(x, y + 1) - f(x, y - 1)) * 0.5f;
            const float frac = levels - std::floor(levels);
            const float distance = std::min(frac, 1.0f - frac) / std::max(slope, 1e-4f);
            const float alpha = std::clamp(1.0f - distance, 0.0f, 1.0f);
            if (alpha > 0.0f)
            {
                const bool major = static_cast<int>(std::lround(levels)) % 5 == 0;
                c = c.interpolatedWith(line, alpha * (major ? 0.34f : 0.15f));
            }
            heat_.setPixelAt(x, y, c);
        }
    repaint();
}

juce::String MapPad::nearestNodeName() const
{
    const float x = state_.getRawParameterValue(p::mapX)->load();
    const float y = state_.getRawParameterValue(p::mapY)->load();
    const int nx = juce::roundToInt(x * float(map_.width() - 1));
    const int ny = juce::roundToInt(y * float(map_.height() - 1));
    return juce::String(map_.nodeName(nx, ny)).replace("_", " ");
}

juce::Rectangle<float> MapPad::field() const { return getLocalBounds().toFloat().withTrimmedTop(14.0f).withTrimmedBottom(14.0f); }

void MapPad::paint(juce::Graphics& g)
{
    const auto area = field();
    if (heat_.isValid())
    {
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(heat_, area);
    }

    // The grooves the map is made of, as landmarks: a dot and its name (the one the puck
    // is nearest to brighter).
    const int nearX = juce::roundToInt(state_.getRawParameterValue(p::mapX)->load() * float(map_.width() - 1));
    const int nearY = juce::roundToInt(state_.getRawParameterValue(p::mapY)->load() * float(map_.height() - 1));
    const bool roomy = area.getWidth() >= 240.0f;
    g.setFont(juce::FontOptions(area.getWidth() >= 360.0f ? 10.5f : 9.0f));
    for (int ny = 0; ny < map_.height(); ++ny)
        for (int nx = 0; nx < map_.width(); ++nx)
        {
            const float px = area.getX() + area.getWidth() * nx / float(map_.width() - 1);
            const float py = area.getY() + area.getHeight() * ny / float(map_.height() - 1);
            const bool near = nx == nearX && ny == nearY;
            g.setColour(colours::text.withAlpha(near ? 0.8f : 0.3f));
            g.fillEllipse(px - 1.5f, py - 1.5f, 3.0f, 3.0f);
            const auto label = grooveName(map_.nodeName(nx, ny));
            if (roomy && (near || nx == 0 || label != grooveName(map_.nodeName(nx - 1, ny)))) // a run of one groove: named once
            {
                const float w = area.getWidth() / float(map_.width() - 1) - 4.0f;
                auto box = juce::Rectangle<float>(w, 12.0f).withCentre({ px, ny == map_.height() - 1 ? py - 9.0f : py + 9.0f });
                box = box.withX(juce::jlimit(area.getX() + 2.0f, area.getRight() - w - 2.0f, box.getX()))
                          .withY(juce::jlimit(area.getY() + 2.0f, area.getBottom() - 14.0f, box.getY()));
                g.setColour(colours::text.withAlpha(near ? 0.85f : 0.34f));
                g.drawFittedText(label, box.toNearestInt(), juce::Justification::centred, 1, 0.65f);
            }
        }

    const float x = state_.getRawParameterValue(p::mapX)->load();
    const float y = state_.getRawParameterValue(p::mapY)->load();
    const juce::Point<float> c { area.getX() + x * area.getWidth(), area.getY() + y * area.getHeight() };
    g.setColour(colours::accent.withAlpha(0.28f));
    g.drawHorizontalLine(juce::roundToInt(c.y), area.getX(), area.getRight());
    g.drawVerticalLine(juce::roundToInt(c.x), area.getY(), area.getBottom());
    if (randomRadius_ > 0.0f)
    {
        // Map Random range: X and Y each move up to +-radius around the crosshair.
        const auto range = juce::Rectangle<float>(randomRadius_ * 2.0f * area.getWidth(), randomRadius_ * 2.0f * area.getHeight())
                               .withCentre(c)
                               .getIntersection(area);
        g.setColour(colours::random.withAlpha(0.12f));
        g.fillRoundedRectangle(range, 6.0f);
        g.setColour(colours::random.withAlpha(0.6f));
        g.drawRoundedRectangle(range, 6.0f, 1.0f);
    }
    if (livePosition_.has_value())
    {
        const juce::Point<float> lp { area.getX() + livePosition_->x * area.getWidth(), area.getY() + livePosition_->y * area.getHeight() };
        g.setColour(juce::Colours::white);
        g.fillEllipse(lp.x - 4.0f, lp.y - 4.0f, 8.0f, 8.0f);
    }
    // The puck: a soft halo and a ring.
    g.setColour(colours::accent.withAlpha(0.18f));
    g.fillEllipse(c.x - 13.0f, c.y - 13.0f, 26.0f, 26.0f);
    g.setColour(colours::accent);
    g.drawEllipse(c.x - 7.0f, c.y - 7.0f, 14.0f, 14.0f, 2.0f);
    g.fillEllipse(c.x - 2.0f, c.y - 2.0f, 4.0f, 4.0f);

    g.setColour(dropHover_ ? colours::text : juce::Colours::white.withAlpha(0.06f));
    g.drawRect(area, dropHover_ ? 2.0f : 1.0f);
    // The four directions, in the bands above and below the map.
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    {
        const auto top = getLocalBounds().toFloat().removeFromTop(13.0f), bottom = getLocalBounds().toFloat().removeFromBottom(13.0f);
        g.drawText(juce::String::fromUTF8("\xe2\x86\x91 four on the floor"), top, juce::Justification::centred);
        g.drawText(juce::String::fromUTF8("\xe2\x86\x90 straight"), bottom, juce::Justification::centredLeft);
        g.drawText(juce::String::fromUTF8("broken \xe2\x86\x93"), bottom, juce::Justification::centred);
        g.drawText(juce::String::fromUTF8("syncopated \xe2\x86\x92"), bottom, juce::Justification::centredRight);
    }
    if (hover_.has_value()) // what plays there: a card with the groove's name and its first bar
    {
        const auto h = *hover_;
        const int hx = juce::roundToInt(juce::jlimit(0.0f, 1.0f, h.x) * float(map_.width() - 1));
        const int hy = juce::roundToInt(juce::jlimit(0.0f, 1.0f, h.y) * float(map_.height() - 1));
        gristo::PatternParams pp = pattern_;
        pp.mapX = juce::jlimit(0.0f, 1.0f, h.x);
        pp.mapY = juce::jlimit(0.0f, 1.0f, h.y);
        pp.chaos = 0.0f;
        pp.mapRandom = 0.0f;
        pp.probability.fill(1.0f);
        const gristo::PatternGenerator gen(map_);
        const float cell = 5.0f, w = 16.0f * cell + 16.0f, hgt = gristo::kNumVoices * cell + 30.0f;
        const juce::Point<float> at { area.getX() + h.x * area.getWidth(), area.getY() + h.y * area.getHeight() };
        auto card = juce::Rectangle<float>(w, hgt).withPosition(at.x + 12.0f, at.y + 12.0f);
        if (card.getRight() > area.getRight()) card.setX(at.x - 12.0f - w);
        if (card.getBottom() > area.getBottom()) card.setY(at.y - 12.0f - hgt);
        g.setColour(colours::panel.withAlpha(0.94f));
        g.fillRoundedRectangle(card, 5.0f);
        g.setColour(juce::Colours::white.withAlpha(0.12f));
        g.drawRoundedRectangle(card, 5.0f, 1.0f);
        g.setColour(colours::text);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(grooveName(map_.nodeName(hx, hy)), card.reduced(8.0f, 4.0f).removeFromTop(16.0f), juce::Justification::centredLeft);
        for (int s = 0; s < 16; ++s)
        {
            const auto hits = gen.evaluate(pp, s);
            for (int v = 0; v < gristo::kNumVoices; ++v)
            {
                const auto r = juce::Rectangle<float>(cell - 1.0f, cell - 1.0f)
                                   .withPosition(card.getX() + 8.0f + s * cell, card.getY() + 22.0f + v * cell);
                g.setColour(hits[static_cast<size_t>(v)].on ? voiceColours[v] : juce::Colours::white.withAlpha(s % 4 == 0 ? 0.1f : 0.05f));
                g.fillRect(r);
            }
        }
    }
}

juce::String MapPad::grooveName(const char* nodeName)
{
    // "boombap_a" -> "Boom bap": the family, readable; the a / b / c variants share it.
    static const std::pair<const char*, const char*> names[] = {
        { "boombap", "Boom bap" }, { "garage_2step", "2-step" }, { "afrobeat", "Afrobeat" }, { "newjack", "New jack" },
        { "lofi", "Lo-fi" }, { "one_drop", "One drop" }, { "rock_half", "Half-time" }, { "dembow", "Dembow" },
        { "footwork", "Footwork" }, { "motorik", "Motorik" }, { "minimal", "Minimal" }, { "electro", "Electro" },
        { "techno", "Techno" }, { "house", "House" }, { "funk", "Funk" }, { "break", "Breaks" }, { "jungle", "Jungle" },
        { "trap", "Trap" }, { "samba", "Samba" }, { "bossa", "Bossa" },
    };
    const juce::String raw(nodeName);
    for (const auto& [prefix, name] : names)
        if (raw.startsWith(prefix))
            return name;
    return raw.replace("_", " ");
}

void MapPad::mouseMove(const juce::MouseEvent& e)
{
    const auto f = field();
    hover_ = juce::Point<float>((e.position.x - f.getX()) / f.getWidth(), (e.position.y - f.getY()) / f.getHeight());
    repaint();
}

void MapPad::mouseExit(const juce::MouseEvent&)
{
    hover_.reset();
    repaint();
}

void MapPad::setFromMouse(juce::Point<float> pos)
{
    const auto f = field();
    const float x = juce::jlimit(0.0f, 1.0f, (pos.x - f.getX()) / f.getWidth());
    const float y = juce::jlimit(0.0f, 1.0f, (pos.y - f.getY()) / f.getHeight());
    state_.getParameter(p::mapX)->setValueNotifyingHost(x);
    state_.getParameter(p::mapY)->setValueNotifyingHost(y);
    repaint();
}

void MapPad::mouseDown(const juce::MouseEvent& e)
{
    hover_.reset();
    state_.getParameter(p::mapX)->beginChangeGesture();
    state_.getParameter(p::mapY)->beginChangeGesture();
    setFromMouse(e.position);
}

void MapPad::mouseDrag(const juce::MouseEvent& e)
{
    hover_.reset();
    setFromMouse(e.position);
}

void MapPad::mouseUp(const juce::MouseEvent&)
{
    state_.getParameter(p::mapX)->endChangeGesture();
    state_.getParameter(p::mapY)->endChangeGesture();
}

// ---------------------------------------------------------------------------------
// Pattern view

void PatternView::setPlayhead(double ppq, double bpm, bool playing)
{
    ppq_ = ppq;
    bpm_ = bpm;
    playing_ = playing;
    repaint();
}

void PatternView::paint(juce::Graphics& g)
{
    using namespace gristo;
    auto area = getLocalBounds().toFloat();
    const float labelW = 64.0f;
    auto grid = area.withTrimmedLeft(labelW);
    const float laneH = grid.getHeight() / kNumVoices;
    const float stepW = grid.getWidth() / kPatternSteps;

    // Show the pattern cycle that is currently playing (cycle 0 when stopped).
    const std::int64_t cycle = playing_ ? floorDiv(static_cast<std::int64_t>(std::floor(ppq_ * kStepsPerBeat)), kPatternSteps) : 0;
    const double cycleStartBeats = static_cast<double>(cycle * kPatternSteps) / kStepsPerBeat;
    auto xOfBeats = [&](double beats) { return grid.getX() + float((beats - cycleStartBeats) * kStepsPerBeat) * stepW; };

    for (int s = 0; s <= kPatternSteps; ++s)
    {
        const bool bar = s % kStepsPerBar == 0;
        const bool beat = s % kStepsPerBeat == 0;
        g.setColour(colours::outline.withAlpha(bar ? 1.0f : beat ? 0.6f : 0.2f));
        const float x = grid.getX() + s * stepW;
        g.drawVerticalLine(juce::roundToInt(x), grid.getY(), grid.getBottom());
    }

    for (int v = 0; v < kNumVoices; ++v)
    {
        auto lane = grid.withY(grid.getY() + v * laneH).withHeight(laneH);
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(11.0f));
        g.drawText(voiceName(v), juce::Rectangle<float>(area.getX(), lane.getY(), labelW - 6.0f, laneH),
                   juce::Justification::centredRight);
        g.setColour(colours::outline.withAlpha(0.35f));
        g.drawHorizontalLine(juce::roundToInt(lane.getBottom()), grid.getX(), grid.getRight());

        for (int s = 0; s < kPatternSteps; ++s)
        {
            const std::int64_t step = cycle * kPatternSteps + s;
            const HitInfo h = engine_.describe(step, v, bpm_, true);
            if (h.dropped)
            {
                // Removed by Probability this time round: hollow outline at the groove slot.
                const float x = xOfBeats(h.timeBeats);
                const float barH = (laneH - 8.0f) * (0.3f + 0.7f * h.level);
                g.setColour(voiceColours[v].withAlpha(0.45f));
                g.drawRoundedRectangle(x, lane.getBottom() - 5.0f - barH, std::max(3.0f, stepW * 0.55f), barH, 2.0f, 1.0f);
                continue;
            }
            if (!h.on)
                continue;

            // Straight position tick.
            const float straightX = grid.getX() + s * stepW;
            g.setColour(colours::dim.withAlpha(0.5f));
            g.fillRect(straightX + 1.0f, lane.getBottom() - 3.0f, stepW - 2.0f, 2.0f);

            const auto colour = voiceColours[v].withAlpha(h.accent ? 1.0f : 0.45f + 0.4f * h.velocity);
            for (int k = 0; k < h.rollCount; ++k)
            {
                const float x = xOfBeats(h.timeBeats + k * h.rollSpacingBeats);
                const float barW = h.rollCount > 1 ? std::max(2.0f, stepW * 0.25f) : std::max(3.0f, stepW * 0.55f);
                const float barH = (laneH - 8.0f) * (0.3f + 0.7f * h.velocity);
                g.setColour(colour);
                g.fillRoundedRectangle(x, lane.getBottom() - 5.0f - barH, barW, barH, 2.0f);
            }
        }
    }

    if (playing_)
    {
        const float x = xOfBeats(ppq_);
        g.setColour(colours::accent);
        g.drawVerticalLine(juce::roundToInt(x), grid.getY(), grid.getBottom());
    }
}

// ---------------------------------------------------------------------------------
// Lane editor

LaneEditor::LaneEditor(GristoProcessor& processor) : processor_(processor)
{
    setMouseCursor(juce::MouseCursor::CrosshairCursor);
}

void LaneEditor::setLane(int lane)
{
    lane_ = juce::jlimit(0, gristo::kNumModLanes - 1, lane);
    repaint();
}

int LaneEditor::numPoints() const
{
    const int choice = static_cast<int>(processor_.state.getRawParameterValue(p::laneId(p::modBars, lane_))->load());
    return p::barsForChoice(choice) * gristo::kModPointsPerBar;
}

juce::Rectangle<float> LaneEditor::drawArea() const
{
    return getLocalBounds().toFloat().reduced(1.0f, 4.0f);
}

juce::PopupMenu LaneEditor::shapeMenu()
{
    juce::PopupMenu menu;
    for (const char* group : { "Basic", "Rhythm", "Movement", "Builds", "Random" })
    {
        juce::PopupMenu sub;
        for (int s = 0; s < static_cast<int>(gristo::ModShape::Count); ++s)
        {
            const auto shape = static_cast<gristo::ModShape>(s);
            if (juce::String(gristo::modShapeGroup(shape)) == group)
                sub.addItem(s + 1, gristo::modShapeName(shape));
        }
        menu.addSubMenu(group, sub);
    }
    return menu;
}

void LaneEditor::applyShape(gristo::ModShape shape)
{
    // A pattern written for two or four bars sets the lane to that length.
    if (const int bars = gristo::modShapeBars(shape); bars > 0)
        if (auto* param = processor_.state.getParameter(p::laneId(p::modBars, lane_)))
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(bars == 2 ? 1 : bars == 4 ? 2 : 0)));
    float pts[gristo::kMaxModPoints] {};
    const int n = numPoints();
    gristo::fillModShape(pts, n, shape, static_cast<std::uint32_t>(juce::Random::getSystemRandom().nextInt()));
    // Fill all 4 bars, repeating the lane, so changing the length later keeps the curve.
    for (int k = 0; k < gristo::kMaxModPoints; ++k)
        p::lanePoint(processor_.modPoints, lane_, k).store(pts[k % n]);
    repaint();
}

void LaneEditor::paintAt(juce::Point<float> pos, bool connectToLast)
{
    const auto area = drawArea();
    const int n = numPoints();
    const int index = juce::jlimit(0, n - 1, static_cast<int>((pos.x - area.getX()) / area.getWidth() * static_cast<float>(n)));
    const float value = juce::jlimit(0.0f, 1.0f, (area.getBottom() - pos.y) / area.getHeight());
    auto set = [&](int i, float v) {
        // Write the point in every repetition of the lane inside the 4-bar store.
        for (int k = i; k < gristo::kMaxModPoints; k += n)
            p::lanePoint(processor_.modPoints, lane_, k).store(v);
    };
    if (connectToLast && lastIndex_ >= 0 && lastIndex_ != index)
    {
        // Fast mouse moves skip steps: interpolate so the drawn curve has no holes.
        const int dir = index > lastIndex_ ? 1 : -1;
        for (int i = lastIndex_ + dir; i != index; i += dir)
        {
            const float t = static_cast<float>(i - lastIndex_) / static_cast<float>(index - lastIndex_);
            set(i, lastValue_ + (value - lastValue_) * t);
        }
    }
    set(index, value);
    lastIndex_ = index;
    lastValue_ = value;
    repaint();
}

void LaneEditor::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        shapeMenu().showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                           [safe = juce::Component::SafePointer<LaneEditor>(this)](int result) {
                               if (safe != nullptr && result > 0)
                                   safe->applyShape(static_cast<gristo::ModShape>(result - 1));
                           });
        return;
    }
    lastIndex_ = -1;
    if (!drawn())
        return;
    paintAt(e.position, false);
}

void LaneEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (!e.mods.isPopupMenu() && drawn())
        paintAt(e.position, true);
}

bool LaneEditor::drawn() const
{
    return static_cast<int>(processor_.state.getRawParameterValue(p::laneId(p::modWave, lane_))->load()) == 0;
}

void LaneEditor::mouseUp(const juce::MouseEvent&) { lastIndex_ = -1; }

void LaneEditor::paint(juce::Graphics& g)
{
    const auto area = drawArea();
    const auto colour = laneColours[lane_];
    const int n = numPoints();
    const float stepW = area.getWidth() / static_cast<float>(n);

    g.setColour(colours::background);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);

    for (int i = 0; i <= n; ++i)
    {
        const bool bar = i % gristo::kStepsPerBar == 0;
        const bool beat = i % gristo::kStepsPerBeat == 0;
        if (!beat && n > 32)
            continue;
        g.setColour(colours::outline.withAlpha(bar ? 1.0f : beat ? 0.55f : 0.2f));
        g.drawVerticalLine(juce::roundToInt(area.getX() + i * stepW), area.getY(), area.getBottom());
    }
    g.setColour(colours::outline.withAlpha(0.4f));
    g.drawHorizontalLine(juce::roundToInt(area.getCentreY()), area.getX(), area.getRight());

    // An LFO lane shows its wave over the same bars (read-only).
    gristo::ModLane lfo;
    lfo.wave = static_cast<gristo::LaneWave>(static_cast<int>(processor_.state.getRawParameterValue(p::laneId(p::modWave, lane_))->load()));
    lfo.lfoRate = static_cast<int>(processor_.state.getRawParameterValue(p::laneId(p::modRate, lane_))->load());
    const auto playStep = static_cast<std::int64_t>(std::floor(processor_.heardPpq() * gristo::kStepsPerBeat));
    const std::int64_t windowStart = processor_.displayPlaying.load() ? gristo::floorDiv(playStep, n) * n : 0;
    juce::Path line;
    for (int i = 0; i < n; ++i)
    {
        const float v = lfo.wave == gristo::LaneWave::Drawn ? p::lanePoint(processor_.modPoints, lane_, i).load() : lfo.lfoAt(windowStart + i);
        const float x = area.getX() + i * stepW;
        const float y = area.getBottom() - v * area.getHeight();
        g.setColour(colour.withAlpha(0.28f));
        g.fillRect(juce::Rectangle<float>(x + 1.0f, y, std::max(1.0f, stepW - 2.0f), area.getBottom() - y));
        if (i == 0)
            line.startNewSubPath(x, y);
        else
            line.lineTo(x, y);
        line.lineTo(x + stepW, y);
    }
    g.setColour(colour);
    g.strokePath(line, juce::PathStrokeType(2.0f));

    if (processor_.displayPlaying.load())
    {
        const auto step = static_cast<std::int64_t>(std::floor(processor_.heardPpq() * gristo::kStepsPerBeat));
        const int i = gristo::floorMod(step, n);
        g.setColour(juce::Colours::white.withAlpha(0.18f));
        g.fillRect(juce::Rectangle<float>(area.getX() + i * stepW, area.getY(), stepW, area.getHeight()));
    }

    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(10.0f));
    g.drawText(lfo.wave == gristo::LaneWave::Drawn ? "draw with the mouse  -  right-click for shapes" : "LFO: set to Drawn to draw",
               getLocalBounds().reduced(8, 4), juce::Justification::topRight);
}

// ---------------------------------------------------------------------------------
// Lane handle

void LaneHandle::setLane(int lane)
{
    lane_ = lane;
    repaint();
}

juce::Colour modSourceColour(int source)
{
    if (source >= gristo::kLfoSourceBase && source < gristo::kNumModSources)
        return lfoColours[source - gristo::kLfoSourceBase];
    return source >= 0 && source < gristo::kNumModLanes ? laneColours[source] : colours::accent;
}

void LfoView::paint(juce::Graphics& g)
{
    namespace p = gristo::params;
    auto raw = [this](const juce::String& base) { return processor_.state.getRawParameterValue(p::laneId(base, lfo_))->load(); };
    gristo::LfoParams lfo;
    lfo.wave = static_cast<gristo::LfoWave>(juce::jlimit(0, static_cast<int>(gristo::LfoWave::Count) - 1, juce::roundToInt(raw(p::lfoWave))));
    lfo.sync = raw(p::lfoSync) < 0.5f;
    lfo.rate = juce::roundToInt(raw(p::lfoRate));
    lfo.hz = raw(p::lfoHz);
    lfo.dejaVu = raw(p::lfoDejaVu);
    lfo.length = juce::roundToInt(raw(p::lfoLength));
    lfo.seed = 0x1F0u + static_cast<std::uint32_t>(lfo_) * 7919u; // as the reader seeds it
    lfo.bpm = processor_.displayBpm.load();

    const auto area = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(colours::background);
    g.fillRoundedRectangle(area, 6.0f);
    // Four bars, starting at the bar group the song is in (the same window as it plays).
    constexpr int kSteps = 4 * gristo::kStepsPerBar;
    const bool playing = processor_.displayPlaying.load();
    const double heard = processor_.heardPpq() * gristo::kStepsPerBeat;
    const double start = playing ? std::floor(heard / kSteps) * kSteps : 0.0;
    const auto inner = area.reduced(4.0f, 5.0f);
    for (int bar = 0; bar <= 4; ++bar)
    {
        g.setColour(colours::outline.withAlpha(bar == 0 || bar == 4 ? 0.0f : 0.8f));
        g.drawVerticalLine(juce::roundToInt(inner.getX() + inner.getWidth() * bar / 4.0f), inner.getY(), inner.getBottom());
    }
    g.setColour(colours::outline.withAlpha(0.5f));
    g.drawHorizontalLine(juce::roundToInt(inner.getCentreY()), inner.getX(), inner.getRight());
    juce::Path wave;
    const int points = juce::jmax(2, static_cast<int>(inner.getWidth()));
    for (int i = 0; i < points; ++i)
    {
        const double step = start + kSteps * static_cast<double>(i) / (points - 1);
        const float y = inner.getCentreY() - 0.5f * inner.getHeight() * gristo::lfoValue(lfo, step);
        const float x = inner.getX() + static_cast<float>(i);
        if (i == 0)
            wave.startNewSubPath(x, y);
        else
            wave.lineTo(x, y);
    }
    const auto colour = lfoColours[juce::jlimit(0, gristo::kNumLfos - 1, lfo_)];
    g.setColour(colour);
    g.strokePath(wave, juce::PathStrokeType(1.8f));
    if (playing)
    {
        const float x = inner.getX() + static_cast<float>((heard - start) / kSteps) * inner.getWidth();
        g.setColour(juce::Colours::white.withAlpha(0.5f));
        g.drawVerticalLine(juce::roundToInt(x), inner.getY(), inner.getBottom());
        g.setColour(colour);
        g.fillEllipse(x - 3.5f, inner.getCentreY() - 0.5f * inner.getHeight() * gristo::lfoValue(lfo, heard) - 3.5f, 7.0f, 7.0f);
    }
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(10.0f));
    g.drawText("4 bars", area.reduced(8.0f, 3.0f), juce::Justification::topRight);
}

void LaneHandle::paint(juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced(1.0f);
    const auto colour = modSourceColour(lane_);
    const bool lfo = lane_ >= gristo::kLfoSourceBase;
    const int number = (lfo ? lane_ - gristo::kLfoSourceBase : lane_) + 1;
    g.setColour(colour.withAlpha(armed_ ? 0.9f : isMouseOver() ? 0.35f : 0.2f));
    g.fillRoundedRectangle(area, 12.0f);
    g.setColour(colour);
    g.drawRoundedRectangle(area, 12.0f, 1.5f);
    const auto dot = area.withWidth(area.getHeight()).reduced(5.0f);
    g.fillEllipse(dot);
    g.setColour(colours::text);
    g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    if (compact_)
    {
        g.drawText((lfo ? "O" : "L") + juce::String(number), area.withTrimmedLeft(area.getHeight() - 4.0f), juce::Justification::centredLeft);
        return;
    }
    g.drawText("Drag to a knob", area.withTrimmedLeft(area.getHeight()), juce::Justification::centredLeft);
}

void LaneHandle::mouseUp(const juce::MouseEvent& e)
{
    if (!e.mouseWasDraggedSinceMouseDown() && onTap)
        onTap(lane_);
}

void LaneHandle::mouseDrag(const juce::MouseEvent&)
{
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this))
        if (!container->isDragAndDropActive())
            container->startDragging(juce::String(ModDropTarget::kDragPrefix) + juce::String(lane_), this);
}

// ---------------------------------------------------------------------------------
// Harmony pad

namespace {
constexpr int kHalfColumns = (gristo::kHarmonyColumns - 1) / 2;

gristo::HarmonyCell decodeCell(int code) { return gristo::Chords::cellFromCode(code); }
} // namespace

HarmonyPad::HarmonyPad(juce::AudioProcessorValueTreeState& state) : state_(state) {}

void HarmonyPad::setBold(const std::vector<int>& cells)
{
    if (cells != bold_)
    {
        bold_ = cells;
        repaint();
    }
}

void HarmonyPad::setSuggestions(const std::vector<float>& weights)
{
    if (weights != suggestions_)
    {
        suggestions_ = weights;
        repaint();
    }
}

void HarmonyPad::update(const gristo::ChordParams& params, int playing)
{
    // Repaint only when something drawn changed (it is polled at the UI rate).
    const bool same = playing == playing_ && params.progression == params_.progression && params.mode == params_.mode && params.key == params_.key
                      && params.minor == params_.minor && params.enabled == params_.enabled && params.homeX == params_.homeX
                      && params.homeY == params_.homeY && params.lowestNote == params_.lowestNote;
    params_ = params;
    if (same)
        return;
    if (playing != playing_)
    {
        if (playing_ >= 0)
        {
            trail_[2] = trail_[1];
            trail_[1] = trail_[0];
            trail_[0] = playing_;
        }
        if (playing < 0)
            trail_.fill(-1);
        playing_ = playing;
    }
    repaint();
}

juce::String HarmonyPad::playingName() const
{
    return gristo::Chords::name(params_, playing_ >= 0 ? decodeCell(playing_) : gristo::Chords::homeCell(params_));
}

// The tension row only plays in progressions; home and Wander don't go there.
int HarmonyPad::rows() const
{
    return params_.mode == gristo::HarmonyMode::Progression ? gristo::kMapRows : gristo::kHarmonyRows;
}

juce::Rectangle<float> HarmonyPad::cellArea(gristo::HarmonyCell cell) const
{
    const float w = static_cast<float>(getWidth()) / gristo::kHarmonyColumns;
    const float h = static_cast<float>(getHeight()) / static_cast<float>(rows());
    return { static_cast<float>(cell.column + kHalfColumns) * w, static_cast<float>(rows() - 1 - cell.row) * h, w, h };
}

void HarmonyPad::paint(juce::Graphics& g)
{
    using namespace gristo;
    g.fillAll(colours::background);
    const HarmonyCell home = Chords::homeCell(params_);
    const bool on = params_.enabled;
    const bool keys = params_.mode == HarmonyMode::Keys;
    for (int column = -kHalfColumns; column <= kHalfColumns; ++column)
        for (int row = 0; row < rows(); ++row)
        {
            const HarmonyCell cell { column, row };
            const auto area = cellArea(cell).reduced(1.5f);
            // Dark and cool on the flat side, warm and bright on the sharp side; richer rows glow more.
            const float t = static_cast<float>(column + kHalfColumns) / static_cast<float>(kHarmonyColumns - 1);
            juce::Colour colour = juce::Colour::fromHSV(0.68f - 0.58f * t, 0.36f, 0.24f + 0.12f * t + 0.04f * static_cast<float>(row), 1.0f);
            if (row == kTensionRow) // the chords that don't rest: a warmer red, whatever the side
                colour = juce::Colour::fromHSV(0.98f, 0.42f, 0.26f + 0.08f * t, 1.0f);
            if (!on)
                colour = colour.withSaturation(0.2f).withMultipliedBrightness(0.8f);
            const int code = cellCode(column, row);
            float glow = code == playing_ ? 1.0f : 0.0f;
            for (int k = 0; k < 3; ++k)
                if (trail_[static_cast<size_t>(k)] == code)
                    glow = std::max(glow, 0.45f - 0.14f * static_cast<float>(k));
            if (glow > 0.0f)
                colour = colour.interpolatedWith(colours::accent, glow);
            g.setColour(colour);
            g.fillRoundedRectangle(area, 6.0f);
            if (column == 0) // the tonic's column
            {
                g.setColour(colours::text.withAlpha(0.16f));
                g.drawRoundedRectangle(area.reduced(0.5f), 6.0f, 1.0f);
            }
            if (cell == home && params_.mode != HarmonyMode::Progression)
            {
                g.setColour(colours::text);
                g.drawRoundedRectangle(area.reduced(1.0f), 6.0f, 2.0f);
            }
            if (static_cast<size_t>(code) < suggestions_.size() && suggestions_[static_cast<size_t>(code)] > 0.05f) // where the style goes next
            {
                const float w = suggestions_[static_cast<size_t>(code)];
                g.setColour(colours::random.withAlpha(0.25f + 0.6f * w));
                g.drawRoundedRectangle(area.reduced(2.5f), 5.0f, 1.0f + 1.5f * w);
            }
            if (std::find(bold_.begin(), bold_.end(), code) != bold_.end()) // a bolder move: dashed, with a spark
            {
                juce::Path outline;
                outline.addRoundedRectangle(area.reduced(2.5f), 5.0f);
                juce::Path dashed;
                const float dashes[] = { 4.0f, 3.0f };
                juce::PathStrokeType(1.4f).createDashedStroke(dashed, outline, dashes, 2);
                g.setColour(colours::hot.withAlpha(0.85f));
                g.fillPath(dashed);
                const auto spark = juce::Point<float>(area.getX() + 7.0f, area.getY() + 7.0f);
                juce::Path star;
                star.addStar(spark, 4, 1.2f, 3.6f);
                g.fillPath(star);
            }
            if (code == candidate_ && params_.mode == HarmonyMode::Progression) // the chord last heard
            {
                g.setColour(colours::accent);
                g.drawRoundedRectangle(area.reduced(1.0f), 6.0f, 2.0f);
            }
            if (keys && on) // the two octaves of chord keys
            {
                const int first = Chords::keyCell(params_, 0).column;
                if (column >= first && column < first + 7 && (row == home.row || row == home.row + 1))
                {
                    g.setColour(colours::text.withAlpha(0.6f));
                    g.fillEllipse(area.getCentreX() - 2.0f, area.getBottom() - 8.0f, 4.0f, 4.0f);
                }
            }
            if (params_.mode == HarmonyMode::Progression) // the slots this chord fills, as small numbers
            {
                juce::String slots;
                for (int k = 0; k < kMaxProgression; ++k)
                    if (params_.progression[static_cast<size_t>(k)] == code)
                        slots << (slots.isEmpty() ? "" : " ") << (k + 1);
                if (slots.isNotEmpty())
                {
                    g.setColour(colours::accent);
                    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
                    g.drawText(slots, area.reduced(4.0f, 2.0f).toNearestInt(), juce::Justification::topRight);
                }
            }
            g.setColour(glow > 0.6f ? colours::background : juce::Colours::white.withAlpha(on ? 0.86f : 0.5f));
            g.setFont(juce::FontOptions(area.getWidth() < 34.0f ? 9.5f : 11.0f, juce::Font::bold));
            g.drawFittedText(Chords::name(params_, cell), area.reduced(1.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.55f);
        }
    // The progression as a path across the map: where it walks, in order (and back to the start).
    if (params_.mode == HarmonyMode::Progression)
    {
        const int n = Chords::progressionLength(params_);
        if (n > 1)
        {
            juce::Path path;
            for (int k = 0; k <= n; ++k)
            {
                const auto c = cellArea(Chords::cellFromCode(params_.progression[static_cast<size_t>(k % n)])).getCentre();
                if (k == 0)
                    path.startNewSubPath(c);
                else
                    path.lineTo(c);
            }
            g.setColour(colours::accent.withAlpha(0.32f));
            g.strokePath(path, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const auto first = cellArea(Chords::cellFromCode(params_.progression[0])).getCentre();
            g.setColour(colours::accent.withAlpha(0.6f));
            g.fillEllipse(first.x - 3.5f, first.y - 3.5f, 7.0f, 7.0f); // where it starts
        }
    }
    if (cellArea({ 0, 0 }).getHeight() < 44.0f) // small chords: the words would sit on their names
        return;
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(10.0f));
    g.drawText("darker", 6, getHeight() - 14, 60, 12, juce::Justification::bottomLeft);
    g.drawText("brighter", getWidth() - 66, getHeight() - 14, 60, 12, juce::Justification::bottomRight);
    const bool tension = rows() > kHarmonyRows;
    if (tension)
        g.drawText("tension", 6, 2, 60, 12, juce::Justification::topLeft);
    g.drawText("richer", 6, tension ? static_cast<int>(cellArea({ 0, kHarmonyRows - 1 }).getY()) + 2 : 2, 60, 12, juce::Justification::topLeft);
}

void HarmonyPad::setFromMouse(juce::Point<float> pos)
{
    const int column = juce::jlimit(0, gristo::kHarmonyColumns - 1, static_cast<int>(pos.x / (static_cast<float>(getWidth()) / gristo::kHarmonyColumns)));
    const int row = rows() - 1 - juce::jlimit(0, rows() - 1, static_cast<int>(pos.y / (static_cast<float>(getHeight()) / static_cast<float>(rows()))));
    auto set = [this](const juce::String& id, float value) {
        auto* param = state_.getParameter(id);
        const float normalised = param->convertTo0to1(value);
        if (std::abs(param->getValue() - normalised) > 1e-4f)
            param->setValueNotifyingHost(normalised);
    };
    set(p::chordHomeX, gristo::Chords::columnToX(column - kHalfColumns));
    set(p::chordHomeY, gristo::Chords::rowToY(row));
}

gristo::HarmonyCell HarmonyPad::cellAt(juce::Point<float> pos) const
{
    const int column = juce::jlimit(0, gristo::kHarmonyColumns - 1, static_cast<int>(pos.x / (static_cast<float>(getWidth()) / gristo::kHarmonyColumns)));
    const int row = rows() - 1 - juce::jlimit(0, rows() - 1, static_cast<int>(pos.y / (static_cast<float>(getHeight()) / static_cast<float>(rows()))));
    return { column - kHalfColumns, row };
}

void HarmonyPad::setCandidate(int cellCode)
{
    if (cellCode != candidate_)
    {
        candidate_ = cellCode;
        repaint();
    }
}

void HarmonyPad::mouseDown(const juce::MouseEvent& e)
{
    if (onTouched)
        onTouched();
    dragged_ = false;
    if (onCellPressed)
    {
        const auto cell = cellAt(e.position);
        pressedCode_ = gristo::cellCode(cell.column, cell.row);
        if (onCellPressed(cell))
        {
            taken_ = true;
            return;
        }
    }
    taken_ = false;
    state_.getParameter(p::chordHomeX)->beginChangeGesture();
    state_.getParameter(p::chordHomeY)->beginChangeGesture();
    setFromMouse(e.position);
}

void HarmonyPad::mouseDrag(const juce::MouseEvent& e)
{
    if (!taken_)
    {
        setFromMouse(e.position);
        return;
    }
    // A taken press dragged away: carry the chord to the progression.
    if (!dragged_ && e.getDistanceFromDragStart() > 8)
        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor(this))
        {
            dragged_ = true;
            const auto area = cellArea(gristo::Chords::cellFromCode(pressedCode_)).reduced(1.5f).toNearestInt();
            container->startDragging(juce::String(kChordDragPrefix) + juce::String(pressedCode_), this,
                                     juce::ScaledImage(createComponentSnapshot(area, true)));
        }
}

void HarmonyPad::mouseUp(const juce::MouseEvent&)
{
    if (taken_)
    {
        if (onCellReleased)
            onCellReleased();
        return;
    }
    if (onCellReleased)
        onCellReleased();
    state_.getParameter(p::chordHomeX)->endChangeGesture();
    state_.getParameter(p::chordHomeY)->endChangeGesture();
}

void HarmonyPad::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (taken_ && onCellDoubleClicked)
        onCellDoubleClicked(cellAt(e.position));
}

// ---------------------------------------------------------------------------------
// Progression strip

void ProgressionStrip::update(const gristo::ChordParams& params, const Slots& slots, const Slots& beats, bool editable, int playing, float playFraction,
                              int holdBeats)
{
    if (slots == slots_ && beats == beats_ && editable == editable_ && playing == playing_ && std::abs(playFraction - playFraction_) < 0.004f
        && params.key == params_.key && params.minor == params_.minor && holdBeats == holdBeats_)
        return;
    holdBeats_ = holdBeats;
    params_ = params;
    slots_ = slots;
    beats_ = beats;
    editable_ = editable;
    playing_ = playing;
    playFraction_ = playFraction;
    if (!editable_)
        selected_ = -1;
    repaint();
}

void ProgressionStrip::clearSelection()
{
    selected_ = -1;
    repaint();
}

juce::String ProgressionStrip::lengthName(int beats)
{
    if (beats % 4 == 0)
        return juce::String(beats / 4) + (beats == 4 ? " bar" : " bars");
    return juce::String(beats) + "/4";
}

int ProgressionStrip::count() const
{
    int n = 0;
    while (n < gristo::kMaxProgression && slots_[static_cast<size_t>(n)] >= 0)
        ++n;
    return n;
}

float ProgressionStrip::beatWidth() const
{
    // Every slot at least kMinSlot wide, the rest shared by their beats; at most a
    // four-bar strip's scale, so short progressions don't stretch.
    const int n = count();
    int total = holdBeats_;
    for (int k = 0; k < n; ++k)
        total += beats_[static_cast<size_t>(k)];
    const float plus = editable_ && n < gristo::kMaxProgression ? kPlusSlot : 0.0f;
    const float free = static_cast<float>(getWidth()) - plus - kMinSlot * static_cast<float>(n);
    const float cap = (static_cast<float>(getWidth()) - plus) / 16.0f - kMinSlot / 4.0f;
    return total > 0 ? juce::jlimit(0.0f, std::max(0.0f, cap), free / static_cast<float>(total)) : 0.0f;
}

juce::Rectangle<float> ProgressionStrip::slotArea(int slot) const
{
    const float scale = beatWidth();
    float x = 0.0f;
    for (int k = 0; k < slot; ++k)
        x += kMinSlot + scale * static_cast<float>(beats_[static_cast<size_t>(k)]);
    if (slot >= count()) // the "+" slot comes after the hold
        x += scale * static_cast<float>(holdBeats_);
    const float w = slot < count() ? kMinSlot + scale * static_cast<float>(beats_[static_cast<size_t>(slot)]) : kPlusSlot;
    return { x, 0.0f, w, static_cast<float>(getHeight()) };
}

void ProgressionStrip::paint(juce::Graphics& g)
{
    const int n = count();
    const float scale = beatWidth();
    if (n == 0 && !editable_)
    {
        g.setColour(colours::faint);
        g.setFont(juce::FontOptions(12.0f));
        g.drawText("No chords yet", getLocalBounds(), juce::Justification::centredLeft);
        return;
    }
    for (int k = 0; k < n; ++k)
    {
        const auto area = slotArea(k).reduced(1.5f, 0.0f);
        const int code = slots_[static_cast<size_t>(k)];
        const bool lit = k == playing_;
        const bool chosen = k == selected_ || k == dropSlot_ || k == resizing_;
        g.setColour(lit ? colours::accent.withAlpha(0.2f) : colours::surface);
        g.fillRoundedRectangle(area, 5.0f);
        if (lit) // the playhead
        {
            const float px = area.getX() + area.getWidth() * juce::jlimit(0.0f, 1.0f, playFraction_);
            g.setColour(colours::accent.withAlpha(0.18f));
            g.fillRoundedRectangle(area.withRight(px), 5.0f);
            g.setColour(colours::accent);
            g.fillRect(px - 0.75f, area.getY() + 3.0f, 1.5f, area.getHeight() - 6.0f);
        }
        g.setColour(chosen ? colours::accent : lit ? colours::accent.withAlpha(0.55f) : juce::Colours::white.withAlpha(0.06f));
        g.drawRoundedRectangle(area.reduced(0.5f), 5.0f, chosen ? 1.6f : 1.0f);
        // Beat ticks along the bottom: the quarter-note grid.
        const int beats = beats_[static_cast<size_t>(k)];
        const float beatW = (area.getWidth() - 2.0f) / static_cast<float>(std::max(1, beats));
        if (beatW >= 5.0f)
            for (int b = 1; b < beats; ++b)
            {
                g.setColour(juce::Colours::white.withAlpha(b % 4 == 0 ? 0.3f : 0.16f));
                const float tx = area.getX() + 1.0f + beatW * static_cast<float>(b);
                g.fillRect(tx - 0.5f, area.getBottom() - (b % 4 == 0 ? 9.0f : 6.0f), 1.0f, b % 4 == 0 ? 7.0f : 4.0f);
            }
        const auto text = area.toNearestInt().reduced(5, 2);
        g.setColour(editable_ ? colours::text : colours::dim);
        g.setFont(juce::FontOptions(std::clamp(area.getHeight() * 0.36f, 10.5f, 16.0f), juce::Font::bold));
        g.drawFittedText(gristo::Chords::name(params_, gristo::Chords::cellFromCode(code)), text.withTrimmedBottom(text.getHeight() / 3),
                         juce::Justification::centred, 1, 0.55f);
        if (area.getWidth() > 40.0f && area.getHeight() > 30.0f)
        {
            g.setColour(colours::dim);
            g.setFont(juce::FontOptions(10.0f));
            g.drawText(lengthName(beats), text.withTop(text.getBottom() - 14).translated(0, -4), juce::Justification::centred);
        }
        if (editable_ && (chosen || area.getWidth() > 44.0f)) // the handle to drag the length
        {
            g.setColour(chosen ? colours::accent : juce::Colours::white.withAlpha(0.18f));
            g.fillRoundedRectangle(area.getRight() - 4.0f, area.getCentreY() - 7.0f, 2.0f, 14.0f, 1.0f);
        }
    }
    if (n > 0 && holdBeats_ > 0) // the last chord held to the bar line
    {
        const auto last = slotArea(n - 1);
        const auto hold = juce::Rectangle<float>(last.getRight(), last.getY() + 6.0f, scale * static_cast<float>(holdBeats_), last.getHeight() - 12.0f);
        g.setColour(colours::surface.withAlpha(0.5f));
        g.fillRoundedRectangle(hold.reduced(1.5f, 0.0f), 4.0f);
        if (hold.getWidth() > 34.0f)
        {
            g.setColour(colours::faint);
            g.setFont(juce::FontOptions(9.5f));
            g.drawText("hold", hold, juce::Justification::centred);
        }
    }
    if (moving_ && moveTo_ >= 0) // where the dragged chord would land
    {
        const float x = moveTo_ < n ? slotArea(moveTo_).getX() : slotArea(n - 1).getRight();
        g.setColour(colours::accent);
        g.fillRoundedRectangle(x - 1.5f, 0.0f, 3.0f, static_cast<float>(getHeight()), 1.5f);
    }
    juce::ignoreUnused(scale);
    if (editable_ && n < gristo::kMaxProgression) // where the next chord goes
    {
        const auto area = slotArea(n).reduced(1.5f, 0.0f);
        g.setColour(n == dropSlot_ ? colours::accent.withAlpha(0.2f) : colours::background);
        g.fillRoundedRectangle(area, 5.0f);
        g.setColour(n == dropSlot_ ? colours::accent : juce::Colours::white.withAlpha(0.08f));
        g.drawRoundedRectangle(area.reduced(0.5f), 5.0f, 1.0f);
        g.setColour(colours::faint);
        g.setFont(juce::FontOptions(16.0f));
        g.drawText("+", area, juce::Justification::centred);
    }
}

int ProgressionStrip::slotAt(float x) const
{
    const int n = count();
    for (int k = 0; k < n; ++k)
        if (x < slotArea(k).getRight())
            return k;
    return std::min(n, gristo::kMaxProgression - 1);
}

int ProgressionStrip::edgeAt(float x) const
{
    if (!editable_)
        return -1;
    for (int k = 0; k < count(); ++k)
        if (std::abs(x - slotArea(k).getRight()) < 6.0f)
            return k;
    return -1;
}

bool ProgressionStrip::isInterestedInDragSource(const SourceDetails& details)
{
    return editable_ && details.description.toString().startsWith(HarmonyPad::kChordDragPrefix);
}

void ProgressionStrip::itemDragMove(const SourceDetails& details)
{
    const int slot = slotAt(static_cast<float>(details.localPosition.x));
    if (slot != dropSlot_)
    {
        dropSlot_ = slot;
        repaint();
    }
}

void ProgressionStrip::itemDragExit(const SourceDetails&)
{
    dropSlot_ = -1;
    repaint();
}

void ProgressionStrip::itemDropped(const SourceDetails& details)
{
    const int slot = slotAt(static_cast<float>(details.localPosition.x));
    dropSlot_ = -1;
    repaint();
    const int code = details.description.toString().fromFirstOccurrenceOf(HarmonyPad::kChordDragPrefix, false, false).getIntValue();
    if (onDrop)
        onDrop(slot, code);
}

void ProgressionStrip::mouseMove(const juce::MouseEvent& e)
{
    setMouseCursor(edgeAt(e.position.x) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void ProgressionStrip::mouseDown(const juce::MouseEvent& e)
{
    if (!editable_)
        return;
    const int n = count();
    if (!e.mods.isPopupMenu())
        if (const int edge = edgeAt(e.position.x); edge >= 0)
        {
            resizing_ = edge;
            resizeStartBeats_ = beats_[static_cast<size_t>(edge)];
            resizeScale_ = std::max(4.0f, beatWidth());
            repaint();
            return;
        }
    const int slot = slotAt(e.position.x);
    if (e.mods.isPopupMenu())
    {
        showSlotMenu(slot);
        return;
    }
    pressedSlot_ = slot < n ? slot : -1;
    moving_ = false;
    moveTo_ = -1;
    if (slot >= n) // the "+" slot: nothing to pick
    {
        selected_ = -1;
        if (onSelect)
            onSelect(-1);
        repaint();
    }
}

int ProgressionStrip::insertionAt(float x) const
{
    const int n = count();
    for (int k = 0; k < n; ++k)
        if (x < slotArea(k).getCentreX())
            return k;
    return n;
}

void ProgressionStrip::showSlotMenu(int slot)
{
    const int n = count();
    if (slot < 0 || slot >= n)
        return;
    selected_ = slot;
    repaint();
    juce::PopupMenu lengths;
    const int current = beats_[static_cast<size_t>(slot)];
    for (int b : { 1, 2, 3, 4, 5, 6, 7, 8, 12, 16 })
        lengths.addItem(100 + b, lengthName(b) + (b < 4 ? "  (" + juce::String(b) + (b == 1 ? " beat)" : " beats)") : juce::String()), true, b == current);
    juce::PopupMenu menu;
    menu.addSectionHeader(gristo::Chords::name(params_, gristo::Chords::cellFromCode(slots_[static_cast<size_t>(slot)])));
    menu.addSubMenu("Length", lengths);
    menu.addItem(2, "Duplicate", n < gristo::kMaxProgression);
    menu.addItem(4, "Fit the neighbours to it", n > 1);
    menu.addItem(3, "Remove");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(), [this, slot, safe = juce::Component::SafePointer<ProgressionStrip>(this)](int result) {
        if (safe == nullptr)
            return;
        if (result >= 100 && onLength)
            onLength(slot, result - 100);
        else if (result == 2 && onDuplicate)
            onDuplicate(slot);
        else if (result == 4 && onFit)
            onFit(slot);
        else if (result == 3 && onRemove)
        {
            onRemove(slot);
            selected_ = -1;
        }
        repaint();
    });
}

void ProgressionStrip::mouseDrag(const juce::MouseEvent& e)
{
    if (resizing_ < 0 && pressedSlot_ >= 0)
    {
        // Dragging a chord: it moves to where it is dropped.
        if (!moving_ && std::abs(e.getDistanceFromDragStartX()) < 6)
            return;
        moving_ = true;
        const int to = insertionAt(e.position.x);
        if (to != moveTo_)
        {
            moveTo_ = to;
            repaint();
        }
        return;
    }
    if (resizing_ < 0)
        return;
    const int beats = juce::jlimit(1, gristo::kMaxSlotBeats,
                                   resizeStartBeats_ + juce::roundToInt(static_cast<float>(e.getDistanceFromDragStartX()) / resizeScale_));
    if (beats != beats_[static_cast<size_t>(resizing_)] && onLength)
    {
        beats_[static_cast<size_t>(resizing_)] = beats; // at once, before the parameter comes back
        onLength(resizing_, beats);
        repaint();
    }
}

void ProgressionStrip::mouseUp(const juce::MouseEvent& e)
{
    if (resizing_ >= 0)
    {
        resizing_ = -1;
        repaint();
        return;
    }
    if (pressedSlot_ < 0)
        return;
    if (moving_)
    {
        // An insertion point: the chord goes before the slot there (after removing it from its place).
        int to = moveTo_ > pressedSlot_ ? moveTo_ - 1 : moveTo_;
        to = juce::jlimit(0, count() - 1, to);
        if (to != pressedSlot_ && onMove)
            onMove(pressedSlot_, to);
        selected_ = -1;
    }
    else if (e.getLengthOfMousePress() > 600) // touch has no right-click: a long press opens the menu
        showSlotMenu(pressedSlot_);
    else
    {
        selected_ = selected_ == pressedSlot_ ? -1 : pressedSlot_;
        if (onSelect)
            onSelect(selected_);
    }
    pressedSlot_ = -1;
    moving_ = false;
    moveTo_ = -1;
    repaint();
}

// ---------------------------------------------------------------------------------
// Circles

void CircleView::update(const Rings& rings, const std::array<int, gristo::kNumVoices>& playing, int selected)
{
    if (rings == rings_ && playing == playing_ && selected == selected_)
        return;
    rings_ = rings;
    playing_ = playing;
    selected_ = selected;
    repaint();
}

void CircleView::setEdit(Edit edit)
{
    edit_ = edit;
    repaint();
}

float CircleView::editValue(const gristo::CircleStep& s, Edit edit)
{
    switch (edit)
    {
        case Edit::Chance: return static_cast<float>(s.chance) / 100.0f;
        case Edit::Nudge: return 0.5f + 0.5f * static_cast<float>(s.nudge) / static_cast<float>(gristo::kMaxNudge);
        case Edit::Repeat: return static_cast<float>(s.repeat) / static_cast<float>(gristo::kMaxRepeat);
        case Edit::Velocity: break;
    }
    return static_cast<float>(s.velocity) / 127.0f;
}

void CircleView::ringRadii(int voice, float& inner, float& outer) const
{
    const float radius = std::min(getWidth(), getHeight()) * 0.5f - 4.0f;
    const float hole = radius * 0.2f;
    const float band = (radius - hole) / static_cast<float>(gristo::kNumVoices);
    outer = radius - band * static_cast<float>(voice);
    inner = outer - band + std::max(2.0f, band * 0.12f);
}

void CircleView::paint(juce::Graphics& g)
{
    const auto centre = getLocalBounds().toFloat().getCentre();
    const float twoPi = juce::MathConstants<float>::twoPi;
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        const Ring& ring = rings_[static_cast<size_t>(v)];
        float inner = 0.0f, outer = 0.0f;
        ringRadii(v, inner, outer);
        const int n = std::clamp(ring.length, 1, gristo::kPatternSteps);
        const float gap = std::min(0.06f, 0.35f * twoPi / static_cast<float>(n)); // radians between steps
        const juce::Colour colour = voiceColours[v].withMultipliedAlpha(ring.muted ? 0.35f : 1.0f);
        const bool selected = v == selected_;
        for (int k = 0; k < n; ++k)
        {
            const float a0 = twoPi * static_cast<float>(k) / static_cast<float>(n) + gap * 0.5f;
            const float a1 = twoPi * static_cast<float>(k + 1) / static_cast<float>(n) - gap * 0.5f;
            auto segment = [&](float r0, float r1) {
                juce::Path path;
                path.addPieSegment(centre.x - r1, centre.y - r1, r1 * 2.0f, r1 * 2.0f, a0, a1, r0 / r1);
                return path;
            };
            const gristo::CircleStep step = gristo::decodeCircleStep(ring.steps[static_cast<size_t>(k)]);
            const bool playing = k == playing_[static_cast<size_t>(v)];
            g.setColour(selected ? colours::surface.brighter(0.12f) : colours::surface.withAlpha(0.6f));
            g.fillPath(segment(inner, outer));
            if (step.on)
            {
                // A set step: the drum's colour, as bright as it is loud; a step that may
                // not play is hollow in proportion; in the other edit modes, its value
                // as a band along the inner edge.
                const float loud = 0.45f + 0.55f * static_cast<float>(step.velocity) / 127.0f;
                const float sure = static_cast<float>(step.chance) / 100.0f;
                g.setColour(colour.withMultipliedAlpha(loud));
                g.fillPath(segment(inner + (outer - inner) * 0.5f * (1.0f - sure), outer));
                if (sure < 1.0f)
                {
                    g.setColour(colour.withMultipliedAlpha(0.5f));
                    g.strokePath(segment(inner, outer), juce::PathStrokeType(1.0f));
                }
                if (edit_ == Edit::Nudge && step.nudge != 0) // a white tick off the centre: early or late
                {
                    const float mid = (a0 + a1) * 0.5f + (a1 - a0) * 0.5f * static_cast<float>(step.nudge) / static_cast<float>(gristo::kMaxNudge);
                    juce::Path tick;
                    tick.addPieSegment(centre.x - outer, centre.y - outer, outer * 2.0f, outer * 2.0f, mid - 0.015f, mid + 0.015f, inner / outer);
                    g.setColour(juce::Colours::white.withAlpha(0.9f));
                    g.fillPath(tick);
                }
                if (step.repeat > 1) // repeats: small dots
                    for (int r = 0; r < step.repeat; ++r)
                    {
                        const float a = a0 + (a1 - a0) * (static_cast<float>(r) + 0.5f) / static_cast<float>(step.repeat) - juce::MathConstants<float>::halfPi;
                        const float rr = inner + 3.5f;
                        g.setColour(colours::background.withAlpha(0.85f));
                        g.fillEllipse(centre.x + rr * std::cos(a) - 1.5f, centre.y + rr * std::sin(a) - 1.5f, 3.0f, 3.0f);
                    }
            }
            if (k == 0) // where the ring starts: a notch
            {
                g.setColour(colours::text.withAlpha(0.5f));
                g.fillRect(centre.x - 0.75f, centre.y - outer - 3.0f, 1.5f, 3.0f);
            }
            if (playing)
            {
                g.setColour(step.on ? juce::Colours::white.withAlpha(0.85f) : colour.withAlpha(0.6f));
                g.strokePath(segment(inner, outer), juce::PathStrokeType(step.on ? 2.0f : 1.2f));
            }
        }
        if (selected) // the selected ring: a thin line just outside it
        {
            juce::Path arc;
            arc.addCentredArc(centre.x, centre.y, outer + 1.5f, outer + 1.5f, 0.0f, 0.0f, twoPi, true);
            g.setColour(colour.withAlpha(0.7f));
            g.strokePath(arc, juce::PathStrokeType(1.0f));
        }
    }
    // The centre: what the drag changes.
    float inner = 0.0f, outer = 0.0f;
    ringRadii(gristo::kNumVoices - 1, inner, outer);
    const char* names[] = { "velocity", "chance", "nudge", "repeat" };
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(std::clamp(inner * 0.32f, 9.0f, 13.0f)));
    g.drawText(names[static_cast<int>(edit_)], juce::Rectangle<float>(inner * 2.0f, 20.0f).withCentre(centre), juce::Justification::centred);
}

CircleView::Hit CircleView::hitAt(juce::Point<float> p) const
{
    const auto centre = getLocalBounds().toFloat().getCentre();
    const float distance = p.getDistanceFrom(centre);
    Hit hit;
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        float inner = 0.0f, outer = 0.0f;
        ringRadii(v, inner, outer);
        if (distance <= outer + 1.0f && distance >= inner - 2.0f)
        {
            const int n = std::clamp(rings_[static_cast<size_t>(v)].length, 1, gristo::kPatternSteps);
            float angle = std::atan2(p.x - centre.x, centre.y - p.y); // 0 at 12 o'clock, clockwise
            if (angle < 0.0f)
                angle += juce::MathConstants<float>::twoPi;
            hit.voice = v;
            hit.step = std::clamp(static_cast<int>(angle / juce::MathConstants<float>::twoPi * static_cast<float>(n)), 0, n - 1);
            return hit;
        }
    }
    return hit;
}

void CircleView::mouseDown(const juce::MouseEvent& e)
{
    pressed_ = hitAt(e.position);
    dragged_ = false;
    if (pressed_.voice < 0)
        return;
    if (pressed_.voice != selected_)
    {
        selected_ = pressed_.voice;
        if (onSelect)
            onSelect(selected_);
    }
    pressedStep_ = gristo::decodeCircleStep(rings_[static_cast<size_t>(pressed_.voice)].steps[static_cast<size_t>(pressed_.step)]);
    wasOn_ = pressedStep_.on;
    if (!wasOn_) // set it at once (clearing waits for the mouse up: a drag edits instead)
    {
        pressedStep_.on = true;
        rings_[static_cast<size_t>(pressed_.voice)].steps[static_cast<size_t>(pressed_.step)] = gristo::encodeCircleStep(pressedStep_);
        if (onStep)
            onStep(pressed_.voice, pressed_.step, gristo::encodeCircleStep(pressedStep_));
    }
    repaint();
}

void CircleView::mouseDrag(const juce::MouseEvent& e)
{
    if (!dragEdits_ || pressed_.voice < 0 || (!dragged_ && std::abs(e.getDistanceFromDragStartY()) < 3))
        return;
    dragged_ = true;
    const float delta = -static_cast<float>(e.getDistanceFromDragStartY()) / 120.0f; // up: more
    gristo::CircleStep s = pressedStep_;
    const gristo::CircleStep from = gristo::decodeCircleStep(rings_[static_cast<size_t>(pressed_.voice)].steps[static_cast<size_t>(pressed_.step)]);
    s.on = true;
    s.velocity = from.velocity;
    s.chance = from.chance;
    s.nudge = from.nudge;
    s.repeat = from.repeat;
    switch (edit_)
    {
        case Edit::Velocity: s.velocity = juce::jlimit(1, 127, juce::roundToInt(pressedStep_.velocity + delta * 127.0f)); break;
        case Edit::Chance: s.chance = juce::jlimit(0, 100, juce::roundToInt(pressedStep_.chance + delta * 100.0f)); break;
        case Edit::Nudge: s.nudge = juce::jlimit(-gristo::kMaxNudge, gristo::kMaxNudge, juce::roundToInt(pressedStep_.nudge + delta * 2.0f * gristo::kMaxNudge)); break;
        case Edit::Repeat: s.repeat = juce::jlimit(1, gristo::kMaxRepeat, juce::roundToInt(pressedStep_.repeat + delta * 4.0f)); break;
    }
    const int code = gristo::encodeCircleStep(s);
    if (code != rings_[static_cast<size_t>(pressed_.voice)].steps[static_cast<size_t>(pressed_.step)])
    {
        rings_[static_cast<size_t>(pressed_.voice)].steps[static_cast<size_t>(pressed_.step)] = code;
        if (onStep)
            onStep(pressed_.voice, pressed_.step, code);
        repaint();
    }
}

void CircleView::mouseUp(const juce::MouseEvent&)
{
    if (pressed_.voice >= 0 && wasOn_ && !dragged_) // a click on a set step clears it
    {
        gristo::CircleStep s = pressedStep_;
        s.on = false;
        const int code = gristo::encodeCircleStep(s);
        rings_[static_cast<size_t>(pressed_.voice)].steps[static_cast<size_t>(pressed_.step)] = code;
        if (onStep)
            onStep(pressed_.voice, pressed_.step, code);
        repaint();
    }
    pressed_ = {};
}

// ---------------------------------------------------------------------------------
// Loops

void LoopPad::update(const State& state)
{
    const bool same = state.state == s_.state && state.bars == s_.bars && state.layers == s_.layers && state.kept == s_.kept
                      && state.aim == s_.aim && state.last == s_.last && state.playing == s_.playing && state.muted == s_.muted
                      && std::abs(state.position - s_.position) < 0.002f && state.wave == s_.wave;
    s_ = state;
    if (!same)
        repaint();
}

juce::Rectangle<int> LoopPad::layerArea(int layer) const
{
    const auto row = getLocalBounds().removeFromBottom(kLayerRow - 4);
    const int n = std::max(1, s_.kept), x0 = row.getWidth() * layer / n, x1 = row.getWidth() * (layer + 1) / n;
    return { row.getX() + x0, row.getY(), x1 - x0 - 2, row.getHeight() };
}

void LoopPad::paint(juce::Graphics& g)
{
    using L = gristo::sound::LoopState;
    const auto pad = getLocalBounds().withTrimmedBottom(kLayerRow).toFloat();
    const juce::Colour play(0xff81c784);
    const auto colour = s_.state == L::Recording ? colours::hot : s_.state == L::Overdubbing || s_.state == L::Armed ? colours::accent
                      : s_.state == L::Playing && !s_.muted ? play : colours::dim;
    const bool taking = s_.state == L::Recording;
    g.setColour(colours::background);
    g.fillRoundedRectangle(pad, 8.0f);
    if (s_.state != L::Empty)
    {
        g.setColour(colour.withAlpha(taking ? 0.22f : 0.10f));
        g.fillRoundedRectangle(pad, 8.0f);
    }
    const auto inner = pad.reduced(8.0f, 6.0f).withTrimmedTop(20.0f);
    if (taking) // how much of it is in
    {
        if (s_.aim > 0)
        {
            g.setColour(colour.withAlpha(0.45f));
            g.fillRoundedRectangle(inner.withWidth(inner.getWidth() * s_.position).reduced(0.0f, inner.getHeight() * 0.3f), 3.0f);
        }
    }
    else if (s_.bars > 0 && s_.state != L::Empty && s_.state != L::Armed)
    {
        const float w = inner.getWidth() / static_cast<float>(s_.wave.size());
        g.setColour(colour.withAlpha(0.8f));
        for (size_t k = 0; k < s_.wave.size(); ++k)
        {
            const float h = std::max(1.5f, std::min(1.0f, std::sqrt(s_.wave[k])) * inner.getHeight());
            g.fillRect(inner.getX() + static_cast<float>(k) * w, inner.getCentreY() - h * 0.5f, std::max(1.0f, w - 0.7f), h);
        }
        g.setColour(colours::outline.brighter(0.2f));
        for (int bar = 1; bar < s_.bars; ++bar)
            g.fillRect(inner.getX() + inner.getWidth() * static_cast<float>(bar) / static_cast<float>(s_.bars), inner.getBottom() - 4.0f, 1.0f, 4.0f);
        if (s_.playing)
        {
            g.setColour(colours::text);
            g.fillRect(inner.getX() + inner.getWidth() * s_.position - 1.0f, inner.getY() - 2.0f, 2.0f, inner.getHeight() + 4.0f);
        }
    }
    auto line = pad.reduced(10.0f, 4.0f).withHeight(20.0f);
    juce::String text;
    switch (s_.state)
    {
        case L::Empty: text = {}; break;
        case L::Armed: text = s_.playing ? "Waits for the bar" : "Starts with Play"; break;
        case L::Recording: text = "Recording"; break;
        case L::Playing: text = s_.muted ? "Muted" : s_.playing ? "Playing" : "Ready"; break;
        case L::Overdubbing: text = s_.last ? "One round" : "Overdub"; break;
    }
    g.setFont(juce::FontOptions(12.5f, juce::Font::bold));
    if (s_.state == L::Empty)
    {
        g.setColour(colours::dim);
        g.drawText(s_.kept > 0 ? "Cleared (Undo)" : "Tap to record", pad, juce::Justification::centred);
    }
    else
    {
        g.setColour(colour.brighter(0.2f));
        g.drawText(text, line, juce::Justification::centredLeft);
        g.setColour(colours::text);
        const auto bars = juce::String(std::max(1, s_.bars));
        g.drawText(s_.state == L::Armed ? juce::String() : taking && s_.aim > 0 ? bars + " / " + juce::String(s_.aim) : bars + (s_.bars == 1 ? " bar" : " bars"),
                   line, juce::Justification::centredRight);
    }
    g.setColour(s_.state == L::Empty ? colours::outline : colour.withAlpha(0.7f));
    g.drawRoundedRectangle(pad.reduced(0.75f), 8.0f, 1.5f);

    for (int layer = 0; layer < s_.kept && s_.state != L::Empty; ++layer)
    {
        const auto r = layerArea(layer).toFloat();
        const bool on = layer < s_.layers;
        g.setColour(on ? colour.withAlpha(0.55f) : colours::surface);
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(on ? colours::text : colours::dim);
        g.setFont(juce::FontOptions(10.5f));
        g.drawText(juce::String(layer + 1), r, juce::Justification::centred);
    }
}

void LoopPad::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return; // MIDI learn
    if (e.y >= getHeight() - kLayerRow)
    {
        for (int layer = 0; layer < s_.kept; ++layer)
            if (layerArea(layer).expanded(1, 4).contains(e.getPosition()) && onLayer)
                onLayer(layer + 1);
        return;
    }
    if (onPress)
        onPress();
}

// ---------------------------------------------------------------------------------
// Variations

VariationBar::VariationBar()
{
    for (int k = 0; k < 4; ++k)
    {
        auto& b = takes_[k];
        b.setButtonText(juce::String(k + 1));
        b.setClickingTogglesState(false);
        b.setColour(juce::TextButton::buttonOnColourId, colours::accent);
        b.setColour(juce::TextButton::textColourOnId, colours::background);
        b.onClick = [this, k] {
            setPicked(k);
            if (onPick)
                onPick(k);
        };
        addAndMakeVisible(b);
    }
    distance_.setSliderStyle(juce::Slider::LinearBar);
    distance_.setRange(0.05, 1.0, 0.01);
    distance_.setValue(0.6, juce::dontSendNotification);
    distance_.textFromValueFunction = [](double v) { return v < 0.35 ? juce::String("Near") : v < 0.75 ? juce::String("Medium") : juce::String("Far"); };
    distance_.updateText();
    distance_.onDragEnd = [this] {
        if (onDistance)
            onDistance(distance());
    };
    addAndMakeVisible(distance_);
    more_.onClick = [this] { if (onMore) onMore(); };
    keep_.onClick = [this] { if (onKeep) onKeep(); };
    back_.onClick = [this] { if (onBack) onBack(); };
    keep_.setColour(juce::TextButton::buttonColourId, colours::accent.withAlpha(0.85f));
    keep_.setColour(juce::TextButton::textColourOffId, colours::background);
    for (auto* b : { &more_, &keep_, &back_ })
        addAndMakeVisible(*b);
}

void VariationBar::setPicked(int index)
{
    for (int k = 0; k < 4; ++k)
        takes_[k].setToggleState(k == index, juce::dontSendNotification);
}

void VariationBar::setTitle(const juce::String& title)
{
    title_ = title;
    repaint();
}

void VariationBar::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour(juce::Colours::black.withAlpha(0.35f)); // a soft shadow: it floats
    g.fillRoundedRectangle(r.translated(0.0f, 2.0f), 8.0f);
    g.setColour(colours::panel.brighter(0.08f));
    g.fillRoundedRectangle(r.reduced(0.0f, 1.0f), 8.0f);
    g.setColour(colours::accent.withAlpha(0.6f));
    g.drawRoundedRectangle(r.reduced(0.5f, 1.5f), 8.0f, 1.0f);
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText(title_, getLocalBounds().reduced(10, 0).removeFromLeft(92), juce::Justification::centredLeft);
}

void VariationBar::resized()
{
    auto r = getLocalBounds().reduced(6, 5);
    r.removeFromLeft(92);
    for (auto& b : takes_)
    {
        b.setBounds(r.removeFromLeft(30));
        r.removeFromLeft(3);
    }
    r.removeFromLeft(6);
    back_.setBounds(r.removeFromRight(48));
    r.removeFromRight(4);
    keep_.setBounds(r.removeFromRight(52));
    r.removeFromRight(4);
    more_.setBounds(r.removeFromRight(44));
    r.removeFromRight(6);
    distance_.setBounds(r);
}

// ---------------------------------------------------------------------------------
// Lock

void drawPadlock(juce::Graphics& g, juce::Rectangle<float> area, bool closed, juce::Colour colour)
{
    const float s = std::min(area.getWidth(), area.getHeight());
    const auto box = juce::Rectangle<float>(s, s).withCentre(area.getCentre());
    const auto body = box.withTrimmedTop(s * 0.45f).reduced(s * 0.12f, 0.0f);
    juce::Path shackle;
    const float r = body.getWidth() * 0.32f;
    const float cx = closed ? body.getCentreX() : body.getCentreX() + r * 0.9f;
    shackle.startNewSubPath(cx - r, body.getY());
    shackle.lineTo(cx - r, body.getY() - s * 0.16f);
    shackle.addCentredArc(cx, body.getY() - s * 0.16f, r, r, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
    shackle.lineTo(cx + r, closed ? body.getY() : body.getY() - s * 0.12f);
    g.setColour(colour);
    g.strokePath(shackle, juce::PathStrokeType(std::max(1.2f, s * 0.1f)));
    if (closed)
        g.fillRoundedRectangle(body, s * 0.08f);
    else
        g.drawRoundedRectangle(body, s * 0.08f, std::max(1.0f, s * 0.08f));
}

LockToggle::LockToggle(juce::RangedAudioParameter& parameter, juce::Colour colour)
    : attachment_(parameter, [this](float v) { locked_ = v > 0.5f; repaint(); }), colour_(colour)
{
    attachment_.sendInitialUpdate();
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void LockToggle::paint(juce::Graphics& g)
{
    drawPadlock(g, getLocalBounds().toFloat().reduced(1.0f), locked_,
                locked_ ? colour_ : colours::dim.withAlpha(isMouseOver() ? 0.9f : 0.45f));
}

void LockToggle::mouseDown(const juce::MouseEvent&)
{
    if (onToggle)
        onToggle(!locked_);
}

// ---------------------------------------------------------------------------------
// Chips, steppers, the ring list and the step lane

void ChipRow::setCurrent(int value)
{
    if (value != current_)
    {
        current_ = value;
        repaint();
    }
}

void ChipRow::paint(juce::Graphics& g)
{
    const float w = static_cast<float>(getWidth()) / static_cast<float>(values_.size());
    for (size_t i = 0; i < values_.size(); ++i)
    {
        const auto r = juce::Rectangle<float>(w * static_cast<float>(i), 0.0f, w, static_cast<float>(getHeight())).reduced(2.0f, 0.0f);
        const bool on = values_[i] == current_;
        g.setColour(on ? colours::accent : colours::surface);
        g.fillRoundedRectangle(r, 5.0f);
        g.setColour(on ? colours::background : colours::text);
        g.setFont(juce::FontOptions(12.0f, on ? juce::Font::bold : juce::Font::plain));
        g.drawText(label_(values_[i]), r, juce::Justification::centred);
    }
}

void ChipRow::mouseDown(const juce::MouseEvent& e)
{
    const int i = juce::jlimit(0, static_cast<int>(values_.size()) - 1, static_cast<int>(e.position.x / (static_cast<float>(getWidth()) / static_cast<float>(values_.size()))));
    if (onPick)
        onPick(values_[static_cast<size_t>(i)]);
}

void Stepper::setValue(int value)
{
    if (value != value_)
    {
        value_ = value;
        repaint();
    }
}

void Stepper::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(colours::surface);
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(colours::dim);
    g.setFont(juce::FontOptions(15.0f));
    g.drawText(juce::String::fromUTF8("\xe2\x88\x92"), r.withWidth(26.0f), juce::Justification::centred);
    g.drawText("+", r.withTrimmedLeft(r.getWidth() - 26.0f), juce::Justification::centred);
    g.setColour(colours::text);
    g.setFont(juce::FontOptions(12.0f));
    g.drawText(name_.isEmpty() ? juce::String(value_) : name_ + "  " + juce::String(value_), r.reduced(26.0f, 0.0f), juce::Justification::centred);
}

void Stepper::mouseDown(const juce::MouseEvent& e)
{
    if (onStep)
        onStep(e.position.x < static_cast<float>(getWidth()) * 0.5f ? -1 : 1);
}

void RingList::update(const CircleView::Rings& rings, const std::array<int, gristo::kNumVoices>& playing, int selected)
{
    if (rings == rings_ && playing == playing_ && selected == selected_)
        return;
    rings_ = rings;
    playing_ = playing;
    selected_ = selected;
    repaint();
}

void RingList::paint(juce::Graphics& g)
{
    const float rowH = static_cast<float>(getHeight()) / gristo::kNumVoices;
    for (int v = 0; v < gristo::kNumVoices; ++v)
    {
        const auto row = juce::Rectangle<float>(0.0f, rowH * static_cast<float>(v), static_cast<float>(getWidth()), rowH).reduced(0.0f, 1.5f);
        const auto& ring = rings_[static_cast<size_t>(v)];
        const bool selected = v == selected_;
        g.setColour(selected ? colours::surface.brighter(0.1f) : colours::surface.withAlpha(0.5f));
        g.fillRoundedRectangle(row, 5.0f);
        if (selected)
        {
            g.setColour(voiceColours[v]);
            g.drawRoundedRectangle(row.reduced(0.5f), 5.0f, 1.2f);
        }
        g.setColour(voiceColours[v].withMultipliedAlpha(ring.muted ? 0.4f : 1.0f));
        g.fillRoundedRectangle(row.withWidth(4.0f).reduced(0.0f, 4.0f), 2.0f);
        g.setFont(juce::FontOptions(12.0f, selected ? juce::Font::bold : juce::Font::plain));
        g.setColour(selected ? colours::text : colours::dim);
        g.drawText(gristo::voiceName(v), row.withX(row.getX() + 12.0f).withWidth(70.0f), juce::Justification::centredLeft);
        g.setFont(juce::FontOptions(10.5f));
        g.drawText(juce::String(ring.length), row.withX(row.getRight() - 30.0f).withWidth(24.0f), juce::Justification::centredRight);
        // The ring unrolled.
        const int n = std::clamp(ring.length, 1, gristo::kPatternSteps);
        const auto strip = row.withTrimmedLeft(86.0f).withTrimmedRight(36.0f).reduced(0.0f, 6.0f);
        const float w = strip.getWidth() / gristo::kPatternSteps; // the same scale for every ring
        for (int k = 0; k < n; ++k)
        {
            const auto cell = juce::Rectangle<float>(strip.getX() + w * static_cast<float>(k), strip.getY(), w, strip.getHeight()).reduced(0.6f, 0.0f);
            const auto s = gristo::decodeCircleStep(ring.steps[static_cast<size_t>(k)]);
            if (s.on)
                g.setColour(voiceColours[v].withMultipliedAlpha((0.35f + 0.65f * static_cast<float>(s.velocity) / 127.0f) * (ring.muted ? 0.4f : 1.0f)));
            else
                g.setColour(juce::Colours::white.withAlpha(k % 4 == 0 ? 0.11f : 0.05f));
            g.fillRect(cell);
            if (k == playing_[static_cast<size_t>(v)])
            {
                g.setColour(juce::Colours::white.withAlpha(0.8f));
                g.drawRect(cell, 1.0f);
            }
        }
    }
}

void RingList::mouseDown(const juce::MouseEvent& e)
{
    const int v = juce::jlimit(0, gristo::kNumVoices - 1, static_cast<int>(e.position.y / (static_cast<float>(getHeight()) / gristo::kNumVoices)));
    selected_ = v;
    if (onSelect)
        onSelect(v);
    repaint();
}

void StepLane::update(const CircleView::Ring& ring, int playing, CircleView::Edit edit, juce::Colour colour)
{
    if (ring == ring_ && playing == playing_ && edit == edit_ && colour == colour_)
        return;
    ring_ = ring;
    playing_ = playing;
    edit_ = edit;
    colour_ = colour;
    repaint();
}

int StepLane::stepAt(float x) const
{
    const int n = std::clamp(ring_.length, 1, gristo::kPatternSteps);
    return juce::jlimit(0, n - 1, static_cast<int>(x / (static_cast<float>(getWidth()) / static_cast<float>(n))));
}

void StepLane::paint(juce::Graphics& g)
{
    const int n = std::clamp(ring_.length, 1, gristo::kPatternSteps);
    const float w = static_cast<float>(getWidth()) / static_cast<float>(n);
    const auto bars = getLocalBounds().toFloat().withTrimmedTop(kToggleH + 4.0f);
    g.setColour(colours::background);
    g.fillRoundedRectangle(bars, 4.0f);
    if (edit_ == CircleView::Edit::Nudge) // the centre line: on the step
    {
        g.setColour(juce::Colours::white.withAlpha(0.12f));
        g.drawHorizontalLine(juce::roundToInt(bars.getCentreY()), bars.getX(), bars.getRight());
    }
    for (int k = 0; k < n; ++k)
    {
        const auto s = gristo::decodeCircleStep(ring_.steps[static_cast<size_t>(k)]);
        const auto toggle = juce::Rectangle<float>(w * static_cast<float>(k), 0.0f, w, kToggleH).reduced(1.0f, 0.0f);
        g.setColour(s.on ? colour_ : juce::Colours::white.withAlpha(k % 4 == 0 ? 0.13f : 0.06f));
        g.fillRoundedRectangle(toggle, 3.0f);
        if (k == playing_)
        {
            g.setColour(juce::Colours::white);
            g.drawRoundedRectangle(toggle, 3.0f, 1.4f);
        }
        const auto column = juce::Rectangle<float>(w * static_cast<float>(k), bars.getY(), w, bars.getHeight()).reduced(1.5f, 3.0f);
        if (k % 4 == 0 && k > 0)
        {
            g.setColour(juce::Colours::white.withAlpha(0.07f));
            g.drawVerticalLine(juce::roundToInt(column.getX() - 1.5f), bars.getY() + 2.0f, bars.getBottom() - 2.0f);
        }
        const float value = CircleView::editValue(s, edit_);
        g.setColour(s.on ? colour_.withMultipliedAlpha(0.85f) : juce::Colours::white.withAlpha(0.08f));
        if (edit_ == CircleView::Edit::Nudge)
        {
            const float y = column.getBottom() - column.getHeight() * value, mid = column.getCentreY();
            g.fillRect(column.withY(std::min(y, mid)).withHeight(std::max(1.5f, std::abs(y - mid))));
        }
        else
            g.fillRect(column.withTrimmedTop(column.getHeight() * (1.0f - value)));
        if (s.on && column.getWidth() > 14.0f) // the value, in words, on wide bars
        {
            juce::String text = edit_ == CircleView::Edit::Velocity ? juce::String(s.velocity)
                              : edit_ == CircleView::Edit::Chance  ? juce::String(s.chance) + "%"
                              : edit_ == CircleView::Edit::Nudge   ? (s.nudge > 0 ? "+" : "") + juce::String(s.nudge)
                                                                   : "x" + juce::String(s.repeat);
            g.setColour(colours::text.withAlpha(0.8f));
            g.setFont(juce::FontOptions(9.0f));
            g.drawText(text, column.withHeight(12.0f), juce::Justification::centred);
        }
    }
}

void StepLane::apply(juce::Point<float> p, bool first)
{
    const int k = stepAt(p.x);
    gristo::CircleStep s = gristo::decodeCircleStep(ring_.steps[static_cast<size_t>(k)]);
    if (toggleRow_)
    {
        if (first)
            paintOn_ = !s.on; // the first click decides: set or clear, then paint that
        s.on = paintOn_;
    }
    else
    {
        const auto bars = getLocalBounds().toFloat().withTrimmedTop(kToggleH + 4.0f).reduced(0.0f, 3.0f);
        const float value = juce::jlimit(0.0f, 1.0f, (bars.getBottom() - p.y) / bars.getHeight());
        s.on = true; // drawing a value sets the step
        switch (edit_)
        {
            case CircleView::Edit::Velocity: s.velocity = juce::jlimit(1, 127, juce::roundToInt(value * 127.0f)); break;
            case CircleView::Edit::Chance: s.chance = juce::roundToInt(value * 100.0f); break;
            case CircleView::Edit::Nudge: s.nudge = juce::roundToInt((value - 0.5f) * 2.0f * gristo::kMaxNudge); break;
            case CircleView::Edit::Repeat: s.repeat = juce::jlimit(1, gristo::kMaxRepeat, 1 + static_cast<int>(value * gristo::kMaxRepeat * 0.999f)); break;
        }
    }
    const int code = gristo::encodeCircleStep(s);
    if (code != ring_.steps[static_cast<size_t>(k)])
    {
        ring_.steps[static_cast<size_t>(k)] = code;
        if (onStep)
            onStep(k, code);
        repaint();
    }
}

void StepLane::mouseDown(const juce::MouseEvent& e)
{
    toggleRow_ = e.position.y < kToggleH + 2.0f;
    apply(e.position, true);
}

void StepLane::mouseDrag(const juce::MouseEvent& e) { apply(e.position, false); }

// ---------------------------------------------------------------------------------
// Style list

void StyleList::setItems(std::vector<Item> items)
{
    items_ = std::move(items);
    picked_ = hover_ = -1;
    scroll_ = 0.0f;
    repaint();
}

void StyleList::setPicked(int index)
{
    picked_ = index;
    repaint();
}

void StyleList::scrollTo(float offset)
{
    const float most = std::max(0.0f, static_cast<float>(items_.size()) * kRowH - static_cast<float>(getHeight()));
    scroll_ = juce::jlimit(0.0f, most, offset);
    repaint();
}

void StyleList::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    scrollTo(scroll_ - wheel.deltaY * 120.0f);
}

int StyleList::rowAt(float y) const
{
    const int row = static_cast<int>((y + scroll_) / kRowH);
    return row >= 0 && row < static_cast<int>(items_.size()) ? row : -1;
}

void StyleList::paint(juce::Graphics& g)
{
    for (int i = 0; i < static_cast<int>(items_.size()); ++i)
    {
        const auto r = juce::Rectangle<float>(0.0f, kRowH * static_cast<float>(i) - scroll_, static_cast<float>(getWidth()), kRowH).reduced(0.0f, 2.0f);
        if (r.getBottom() < 0.0f || r.getY() > static_cast<float>(getHeight()))
            continue;
        const bool lit = i == picked_, over = i == hover_;
        g.setColour(lit ? colours::accent.withAlpha(0.2f) : over ? colours::surface.brighter(0.1f) : colours::surface.withAlpha(0.6f));
        g.fillRoundedRectangle(r, 5.0f);
        if (lit)
        {
            g.setColour(colours::accent);
            g.drawRoundedRectangle(r.reduced(0.5f), 5.0f, 1.2f);
        }
        const auto text = r.reduced(8.0f, 4.0f);
        g.setColour(colours::text);
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.drawFittedText(items_[static_cast<size_t>(i)].name, text.withHeight(16.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        g.setColour(colours::dim);
        g.setFont(juce::FontOptions(10.5f));
        g.drawFittedText(items_[static_cast<size_t>(i)].chords, text.withTrimmedTop(18.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
    }
    // More below or above: a fade and a thin bar.
    const float total = static_cast<float>(items_.size()) * kRowH, h = static_cast<float>(getHeight());
    if (total > h)
    {
        const float bar = h * h / total, y = (h - bar) * scroll_ / (total - h);
        g.setColour(juce::Colours::white.withAlpha(0.18f));
        g.fillRoundedRectangle(static_cast<float>(getWidth()) - 3.0f, y, 3.0f, bar, 1.5f);
    }
}

void StyleList::mouseMove(const juce::MouseEvent& e)
{
    if (const int row = rowAt(e.position.y); row != hover_)
    {
        hover_ = row;
        repaint();
    }
}

void StyleList::mouseExit(const juce::MouseEvent&)
{
    hover_ = -1;
    repaint();
}

void StyleList::mouseDown(const juce::MouseEvent& e)
{
    pressed_ = rowAt(e.position.y);
    dragStartScroll_ = scroll_;
    dragged_ = false;
}

void StyleList::mouseDrag(const juce::MouseEvent& e)
{
    if (std::abs(e.getDistanceFromDragStartY()) > 6)
        dragged_ = true;
    if (dragged_)
        scrollTo(dragStartScroll_ - static_cast<float>(e.getDistanceFromDragStartY()));
}

void StyleList::mouseUp(const juce::MouseEvent&)
{
    // A tap picks; a drag only scrolls.
    if (!dragged_ && pressed_ >= 0)
    {
        picked_ = pressed_;
        repaint();
        if (onPick)
            onPick(pressed_);
    }
    pressed_ = -1;
}

void DragOutHandle::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(colours::panel.brighter(isMouseOver() ? 0.12f : 0.05f));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(colours::accent.withAlpha(0.8f));
    g.drawRoundedRectangle(r, 5.0f, 1.0f);
    // Grip dots, then the label.
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col)
            g.fillEllipse(7.0f + col * 5.0f, r.getCentreY() - 6.0f + row * 5.0f, 2.5f, 2.5f);
    g.setColour(colours::text);
    g.setFont(juce::FontOptions(12.0f));
    g.drawFittedText(text, getLocalBounds().withTrimmedLeft(20).withTrimmedRight(4), juce::Justification::centredLeft, 1, 0.8f);
}

// ---------------------------------------------------------------------------------

void TimelineView::update(double ppq, bool playing, int bars, int selectedPart)
{
    bars = std::max(1, bars);
    const double length = bars * 4.0;
    const double windowStart = playing ? std::floor(ppq / length) * length : 0.0;
    // Notes held on MIDI in change what the arps play.
    std::int64_t inputKey = 0;
    for (int a = 0; a < gristo::kNumArps; ++a)
    {
        const int count = processor_.displayArpInputCount[static_cast<size_t>(a)].load();
        inputKey = inputKey * 31 + count;
        for (int i = 0; i < std::min(count, static_cast<int>(gristo::kMaxHeldNotes)); ++i)
            inputKey = inputKey * 131 + processor_.displayArpInput[static_cast<size_t>(a)][static_cast<size_t>(i)].load();
    }
    const auto generation = processor_.parameterGeneration();
    if (generation != generation_ || inputKey != inputKey_ || bars != bars_ || !juce::exactlyEqual(windowStart, windowStart_))
        stale_ = true;
    generation_ = generation;
    inputKey_ = inputKey;
    const bool moved = !juce::exactlyEqual(ppq, ppq_) || playing != playing_ || selectedPart != selectedPart_;
    ppq_ = ppq;
    playing_ = playing;
    bars_ = bars;
    selectedPart_ = selectedPart;
    windowStart_ = windowStart;
    // Re-rendering the window is cheap but not free: at most a few times a second
    // while knobs move (a new window while playing is rendered at once).
    const auto now = juce::Time::getMillisecondCounter();
    if (stale_ && (now - renderedAt_ > 200 || spans_.empty()))
    {
        spans_ = processor_.renderSpans(windowStart_, windowStart_ + length);
        renderedAt_ = now;
        stale_ = false;
        repaint();
    }
    else if (moved)
        repaint();
}

bool TimelineView::cellAt(juce::Point<float> pos, int& voice, std::int64_t& step) const
{
    const auto grid = getLocalBounds().toFloat().withTrimmedLeft(static_cast<float>(kLabelWidth));
    if (!grid.contains(pos))
        return false;
    voice = static_cast<int>((pos.y - grid.getY()) / (grid.getHeight() / gristo::kNumParts));
    if (voice < 0 || voice >= gristo::kNumVoices)
        return false;
    const int steps = bars_ * gristo::kStepsPerBar;
    const int cell = juce::jlimit(0, steps - 1, static_cast<int>((pos.x - grid.getX()) / grid.getWidth() * static_cast<float>(steps)));
    step = static_cast<std::int64_t>(std::llround(windowStart_ * gristo::kStepsPerBeat)) + cell;
    return true;
}

bool TimelineView::hitAt(int voice, std::int64_t step) const
{
    const double start = static_cast<double>(step) / gristo::kStepsPerBeat;
    for (const auto& span : spans_) // a hit near its step (the groove moves it a little)
        if (span.part == voice && span.start > start - 0.12 && span.start < start + 0.2)
            return true;
    return false;
}

// Drum rows: click a step to force a hit there (or a rest, where one plays); drag to
// paint the same; right-click clears the step back to what the map generates.
void TimelineView::mouseDown(const juce::MouseEvent& e)
{
    const int part = juce::jlimit(0, gristo::kNumParts - 1, e.y * gristo::kNumParts / std::max(1, getHeight()));
    if (onSelect)
        onSelect(part);
    int voice = -1;
    std::int64_t step = 0;
    dragEdit_ = -1;
    if (!cellAt(e.position, voice, step))
        return;
    // The step in the drum's own loop (its Length and clock divider); none off its clock.
    const int loopStep = loopStepOf(voice, step);
    if (loopStep < 0)
        return;
    if (ringEdits(voice)) // a locked drum, or Circles: the click sets or clears the ring's step
    {
        auto s = gristo::decodeCircleStep(processor_.circleStep(voice, loopStep));
        s.on = e.mods.isPopupMenu() ? false : !s.on;
        dragEdit_ = s.on ? 11 : 10; // 10 / 11: clear / set ring steps while dragging
        processor_.setCircleStep(voice, loopStep, gristo::encodeCircleStep(s));
        dragVoice_ = voice;
        dragStep_ = loopStep;
        stale_ = true;
        renderedAt_ = 0;
        return;
    }
    const int current = processor_.stepEdit(voice, loopStep);
    if (e.mods.isPopupMenu())
        dragEdit_ = 0;
    else if (current != 0)
        dragEdit_ = current == 1 ? 2 : 1; // flip a hand edit
    else
        dragEdit_ = hitAt(voice, step) ? 2 : 1;
    dragVoice_ = voice;
    dragStep_ = loopStep;
    processor_.setStepEdit(voice, loopStep, dragEdit_);
    stale_ = true;
    renderedAt_ = 0;
}

void TimelineView::mouseDrag(const juce::MouseEvent& e)
{
    int voice = -1;
    std::int64_t step = 0;
    if (dragEdit_ < 0 || !cellAt(e.position, voice, step) || voice != dragVoice_)
        return;
    const int loopStep = loopStepOf(voice, step);
    if (loopStep < 0 || loopStep == dragStep_)
        return;
    dragStep_ = loopStep;
    if (dragEdit_ >= 10)
    {
        auto s = gristo::decodeCircleStep(processor_.circleStep(voice, loopStep));
        s.on = dragEdit_ == 11;
        processor_.setCircleStep(voice, loopStep, gristo::encodeCircleStep(s));
    }
    else
        processor_.setStepEdit(voice, loopStep, dragEdit_);
    stale_ = true;
    renderedAt_ = 0;
}

bool TimelineView::ringEdits(int voice) const
{
    return voice >= 0 && voice < gristo::kNumVoices
           && (processor_.state.getRawParameterValue(p::patternMode)->load() > 0.5f
               || processor_.state.getRawParameterValue(p::voiceId(p::voiceLock, voice))->load() > 0.5f);
}

int TimelineView::loopStepOf(int voice, std::int64_t step) const
{
    auto value = [&](const juce::String& id) { return static_cast<int>(processor_.state.getRawParameterValue(gristo::params::voiceId(id, voice))->load()); };
    return gristo::voiceLoopStep(step, value(gristo::params::voiceLength), value(gristo::params::voiceDivide));
}

void TimelineView::paint(juce::Graphics& g)
{
    using namespace gristo;
    const auto area = getLocalBounds().toFloat();
    const auto grid = area.withTrimmedLeft(static_cast<float>(kLabelWidth));
    const float rowH = grid.getHeight() / kNumParts;
    const double length = bars_ * 4.0;
    auto xOf = [&](double beats) { return grid.getX() + static_cast<float>((beats - windowStart_) / length) * grid.getWidth(); };
    auto colourOf = [](int part) {
        return part < kNumVoices ? voiceColours[part] : part < kChordVoice ? arpColours[part - kNumVoices] : colours::random;
    };

    g.setColour(colours::background.brighter(0.02f));
    g.fillRect(grid);
    for (int part = 0; part < kNumParts; ++part)
    {
        const auto row = grid.withY(grid.getY() + part * rowH).withHeight(rowH);
        if (part == selectedPart_)
        {
            g.setColour(colourOf(part).withAlpha(0.10f));
            g.fillRect(row);
        }
        g.setColour(part == selectedPart_ ? colourOf(part) : colours::dim);
        g.setFont(juce::FontOptions(std::min(10.5f, rowH + 1.5f)));
        g.drawText(partName(part), juce::Rectangle<float>(area.getX(), row.getY(), kLabelWidth - 6.0f, rowH), juce::Justification::centredRight);
        if (part < kNumVoices && ringEdits(part)) // a locked drum (or Circles): it plays its ring
            drawPadlock(g, juce::Rectangle<float>(area.getX() + 2.0f, row.getY(), rowH, rowH), true, colourOf(part).withAlpha(0.8f));
        if (part == kNumVoices || part == kChordVoice)
        {
            g.setColour(colours::outline.withAlpha(0.6f));
            g.drawHorizontalLine(juce::roundToInt(row.getY()), grid.getX(), grid.getRight());
        }
    }
    const int steps = bars_ * kStepsPerBar;
    for (int s = 0; s <= steps; ++s)
    {
        const bool bar = s % kStepsPerBar == 0, beat = s % kStepsPerBeat == 0;
        if (!beat && bars_ > 2)
            continue;
        g.setColour(colours::outline.withAlpha(bar ? 1.0f : beat ? 0.55f : 0.18f));
        g.drawVerticalLine(juce::roundToInt(grid.getX() + grid.getWidth() * static_cast<float>(s) / static_cast<float>(steps)), grid.getY(), grid.getBottom());
    }

    const float minW = std::max(2.0f, grid.getWidth() / static_cast<float>(steps) * 0.45f);
    for (const auto& span : spans_)
    {
        if (span.part < 0 || span.part >= kNumParts)
            continue;
        const float y = grid.getY() + span.part * rowH;
        const float x = xOf(span.start);
        const bool drum = span.part < kNumVoices;
        const float w = drum ? minW : std::max(minW, xOf(span.end) - x - 1.0f);
        g.setColour(colourOf(span.part).withAlpha(0.4f + 0.6f * juce::jlimit(0.0f, 1.0f, span.velocity)));
        g.fillRoundedRectangle(juce::Rectangle<float>(x, y + 1.0f, w, std::max(2.0f, rowH - 2.0f)).getIntersection(grid), 1.5f);
    }

    // Hand-edited drum steps: a ring on a forced hit, a cross on a forced rest.
    for (int v = 0; v < kNumVoices; ++v)
    {
        const auto first = static_cast<std::int64_t>(std::llround(windowStart_ * kStepsPerBeat));
        for (int s = 0; s < steps; ++s)
        {
            const int loopStep = loopStepOf(v, first + s);
            const int edit = loopStep < 0 || ringEdits(v) ? 0 : processor_.stepEdit(v, loopStep);
            if (edit == 0)
                continue;
            const float x = grid.getX() + grid.getWidth() * static_cast<float>(s) / static_cast<float>(steps);
            const float w = grid.getWidth() / static_cast<float>(steps);
            const auto cell = juce::Rectangle<float>(x, grid.getY() + v * rowH, w, rowH).reduced(1.0f, 0.5f);
            g.setColour(edit == 1 ? colours::text : colours::hot);
            if (edit == 1)
                g.drawRoundedRectangle(cell, 1.5f, 1.2f);
            else
            {
                g.drawLine(cell.getX(), cell.getY(), cell.getRight(), cell.getBottom(), 1.2f);
                g.drawLine(cell.getX(), cell.getBottom(), cell.getRight(), cell.getY(), 1.2f);
            }
        }
    }

    if (playing_)
    {
        g.setColour(colours::accent);
        g.drawVerticalLine(juce::roundToInt(xOf(ppq_)), grid.getY(), grid.getBottom());
    }
}

void DrumPad::flash(float level)
{
    const float next = std::max(glow_ * 0.8f, level > 0.0f ? 0.4f + 0.6f * level : 0.0f);
    if (std::abs(next - glow_) > 0.01f)
        repaint();
    glow_ = next < 0.02f ? 0.0f : next;
}

void DrumPad::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced(2.0f);
    g.setColour(colours::panel.brighter(down_ ? 0.25f : 0.08f));
    g.fillRoundedRectangle(r, 7.0f);
    if (glow_ > 0.0f)
    {
        g.setColour(colour_.withAlpha(0.15f + 0.6f * glow_));
        g.fillRoundedRectangle(r, 7.0f);
    }
    g.setColour(colour_.withAlpha(0.9f));
    g.drawRoundedRectangle(r, 7.0f, 1.5f);
}

void DrumPad::mouseDown(const juce::MouseEvent& e)
{
    down_ = true;
    repaint();
    // The top edge is the hardest hit, the bottom a ghost note.
    const float height = static_cast<float>(std::max(1, getHeight()));
    const float velocity = juce::jlimit(0.15f, 1.0f, 1.0f - 0.85f * static_cast<float>(e.getPosition().y) / height);
    if (onPress)
        onPress(velocity);
}

void DrumPad::mouseUp(const juce::MouseEvent&)
{
    down_ = false;
    repaint();
    if (onRelease)
        onRelease();
}
