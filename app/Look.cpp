#include "Look.h"

MixPrepLook::MixPrepLook()
{
   #if JUCE_WINDOWS
    setDefaultSansSerifTypefaceName ("Segoe UI");
   #endif
    setColour (juce::ResizableWindow::backgroundColourId, look::background);
    setColour (juce::ListBox::backgroundColourId, look::panel);
    setColour (juce::Label::textColourId, look::text);
    setColour (juce::TextButton::buttonColourId, look::line);
    setColour (juce::TextButton::textColourOffId, look::text);
    setColour (juce::TextButton::textColourOnId, look::text);
    setColour (juce::ToggleButton::textColourId, look::text);
    setColour (juce::ToggleButton::tickColourId, look::accent);
    setColour (juce::ToggleButton::tickDisabledColourId, look::dim);
    setColour (juce::ScrollBar::thumbColourId, look::dim.withAlpha (0.5f));
    setColour (juce::ProgressBar::backgroundColourId, look::line);
    setColour (juce::ProgressBar::foregroundColourId, look::accent);
    setColour (juce::TooltipWindow::backgroundColourId, look::line);
    setColour (juce::TooltipWindow::textColourId, look::text);
}

void MixPrepLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
{
    auto colour = b.isEnabled() ? base : base.withMultipliedAlpha (0.4f);
    if (down)       colour = colour.darker (0.2f);
    else if (over)  colour = colour.brighter (0.12f);

    const auto area = b.getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (colour);
    g.fillRoundedRectangle (area, 6.0f);
    if (b.hasKeyboardFocus (false))
    {
        g.setColour (look::text);
        g.drawRoundedRectangle (area, 6.0f, 1.5f);
    }
}
