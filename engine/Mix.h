#pragma once
#include "SessionScanner.h"

namespace mixprep
{

// The static mix: what the mixer window sets. None of it touches a file; the export uses it.

/** The lowest a fader goes, which is silence. */
constexpr float faderOff = -100.0f, faderTop = 10.0f, mostTrim = 24.0f;

/** 0 for silence, 1 for 0 dB. */
float faderGain (float decibels);

struct SideGains { float left = 1, right = 1; };

/** What a stem's own controls do to its two sides, polarity included. Nothing changes in the middle;
    a mono stem gets up to 3 dB louder at the side it is panned to, so it stays as loud as it was. */
SideGains gainsOf (const StemFile&);

/** Mutes don't count here. */
bool isNeutral (const MixSettings&);
bool isNeutral (const Session&);

/** Puts the whole mix back, and leaves names, groups and order. */
void clearMix (Session&);

/** The bus a stem plays through: its place in the groups, and the last one for unsorted stems. */
int busOf (const Session&, const StemFile&);

/** "Drums" becomes "Drum Bus"; names such as "Keys" and "Bass" stay as they are. */
juce::String busName (const juce::String& group);

constexpr float targetAverage = -18.0f, highestPeak = -6.0f;

struct LevelResult { int set = 0, heldBack = 0; float lowered = 0; };       // lowered: dB, all faders together

/** Trims these stems to the target average, or a little lower when their peaks would get too high.
    To keep the balance, each fader goes the other way by the same amount. If that puts one above
    0 dB, all faders come down together. */
LevelResult setLevels (Session&, const std::vector<int>& indices, bool keepBalance);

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
