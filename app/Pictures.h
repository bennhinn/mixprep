#pragma once
#include "Look.h"

/** Drawings that are used in more than one place. */
namespace pictures
{
    void bar (juce::Graphics&, float x, float y, float w, float h, juce::Colour);
    /** A yellow folder with three stems in it, 210 by 160. */
    void folder (juce::Graphics&);
    /** How it all works, in three steps under each other. */
    void steps (juce::Graphics&, juce::Rectangle<int>);
}
