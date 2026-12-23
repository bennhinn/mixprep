#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace look
{
    const juce::Colour background { 0xff17191d }, panel { 0xff1f2228 }, line { 0xff31353d },
                       text { 0xffe8eaed }, dim { 0xff9aa1ac }, accent { 0xff4f9cf0 },
                       warning { 0xfff0b429 }, error { 0xffff6b5e }, good { 0xff5cc98a };

    inline juce::Font font (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }
}

class MixPrepLook final : public juce::LookAndFeel_V4
{
public:
    MixPrepLook();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override  { return look::font (15.0f, true); }
};
