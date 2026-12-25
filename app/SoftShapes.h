#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>
#include <vector>

/** The background: soft, rounded shapes with colours that melt into each other, light along their edges,
    and some of them out of focus. It is painted for the size and the pixels it is shown at. */
namespace look
{
    struct SoftLook
    {
        bool dark = false;
        std::optional<juce::Colour> tint;       // everything stays near this colour
    };

    /** The whole picture, and this many pixels of what is around it. */
    juce::Image softShapes (const SoftLook&, int width, int height, float scale, int margin = 0);

    /** Its parts, for moving them: first the space behind, which fills the window, then every shape with its shadow. */
    struct SoftShape
    {
        juce::Image image;
        juce::Point<float> position;
    };
    std::vector<SoftShape> softParts (const SoftLook&, int width, int height, float scale);
}
