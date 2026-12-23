#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>

/** The app's three materials: clay for what you press, frosted glass for panels, and
    embossing for waveforms and lettering. */
namespace look
{
    const juce::Colour base { 0xfff9d5c4 }, text { 0xff3a2630 }, soft { 0xff5e4450 }, key { 0xfffff3ee },
                       coral { 0xffff8f73 }, coralInk { 0xff5c1a0b }, mint { 0xff6fd0c7 },
                       warning { 0xff7a4100 }, error { 0xff9c2116 }, good { 0xff1c5a2b };

    /** Height is the size of the letters, as in a design program. */
    juce::Font font (float height, bool heavy = false);

    struct GroupColour { juce::Colour clay, ink; };
    GroupColour groupColour (const juce::String& group, bool usable);

    /** A soft, rounded, solid shape with a shadow under it. */
    void clay (juce::Graphics&, juce::Rectangle<int>, float radius, juce::Colour, bool pressed = false, float lift = 1.0f);
    /** A dent for things to sit in. */
    void well (juce::Graphics&, juce::Rectangle<int>, float radius, juce::Colour);
    void embossedText (juce::Graphics&, const juce::String&, juce::Rectangle<int>, juce::Justification,
                       juce::Colour = text, float highlight = 0.85f, int maxLines = 1, float minimumScale = 1.0f);
    /** A clay strip with the waveform pressed into it. The id says which waveform it is. */
    void clip (juce::Graphics&, juce::Rectangle<int>, float radius, GroupColour, const std::vector<juce::Range<float>>&, const juce::String& id);

    /** Where in a clip the song is, from 0 to 1. */
    void playhead (juce::Graphics&, juce::Rectangle<float> clip, float radius, double where);

    /** The coloured shapes behind everything, with panels of frosted glass over them. */
    juce::Image scene (int width, int height, float scale, const std::vector<juce::Rectangle<int>>& glass);

    constexpr float glassRadius = 28.0f;

    /** Set while the window changes size: soft shapes that aren't ready yet are drawn plainly. */
    extern bool quick;
}

class MixPrepLook final : public juce::LookAndFeel_V4
{
public:
    MixPrepLook();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawProgressBar (juce::Graphics&, juce::ProgressBar&, int, int, double, const juce::String&) override;
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    juce::Font getPopupMenuFont() override  { return look::font (15.0f); }
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void fillTextEditorBackground (juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override;
};
