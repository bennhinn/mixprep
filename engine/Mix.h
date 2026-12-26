#pragma once
#include "SessionScanner.h"

namespace mixprep
{

// The static mix: what the mixer window sets. None of it touches a file; the export uses it.

/** The lowest a fader goes, which is silence. */
constexpr float faderOff = -100.0f, faderTop = 10.0f, mostTrim = 24.0f, mostWidth = 1.5f;

/** 0 for silence, 1 for 0 dB. */
float faderGain (float decibels);

struct SideGains
{
    float left = 1, right = 1;
    float leftFromRight = 0, rightFromLeft = 0;     // what each side gets of the other, when the width changes
};

/** Nothing comes through. */
inline bool isOff (const SideGains& g)
{
    return juce::exactlyEqual (g.left, 0.0f) && juce::exactlyEqual (g.right, 0.0f)
           && juce::exactlyEqual (g.leftFromRight, 0.0f) && juce::exactlyEqual (g.rightFromLeft, 0.0f);
}

/** Nothing changes. */
inline bool isUnity (const SideGains& g)
{
    return juce::exactlyEqual (g.left, 1.0f) && juce::exactlyEqual (g.right, 1.0f)
           && juce::exactlyEqual (g.leftFromRight, 0.0f) && juce::exactlyEqual (g.rightFromLeft, 0.0f);
}

/** The part of its own and of the other side that each side of a stereo stem gets. At width 1 that is
    all of its own and nothing of the other. */
struct WidthShares
{
    explicit WidthShares (float width) : own ((1.0f + width) / 2.0f), other ((1.0f - width) / 2.0f) {}
    float own, other;
};

/** What a stem's own controls do to its two sides, polarity and width included. Nothing changes in the middle;
    a mono stem gets up to 3 dB louder at the side it is panned to, so it stays as loud as it was. */
SideGains gainsOf (const StemFile&);

/** The same for a bus, which is always stereo. A mute counts. */
SideGains gainsOf (const BusSettings&);

/** Mutes don't count here. */
bool isNeutral (const MixSettings&);
bool isNeutral (const Session&);

/** Puts the whole mix back, and leaves names, groups and order. */
void clearMix (Session&);

/** How wide a strip of the mixer can be. */
constexpr int narrowestStrip = 48, widestStrip = 170;

/** The bus a stem plays through: its place in the groups, and the last one for unsorted stems. */
int busOf (const Session&, const StemFile&);

/** "C" for the middle, "L30" for a bit to the left. */
juce::String panText (float pan);

/** "Drums" becomes "Drum Bus"; names such as "Keys" and "Bass" stay as they are. */
juce::String busName (const juce::String& group);

struct PolarityProblem
{
    juce::String stem, other;       // relative paths; flipping the first one helps
    double loss = 0;                // dB that the two lose together, compared with one of them flipped
};

/** Finds stems of the same group that work against each other, as two microphones on one drum can.
    It takes the current polarity into account. Reads the files, so it takes a moment. */
std::vector<PolarityProblem> findPolarityProblems (const Session&, const std::function<void (int done, int total, const juce::String& name)>& onProgress = {},
                                                   const std::function<bool()>& shouldStop = {});

} // namespace mixprep
