#pragma once
#include "Compare.h"
#include "Levels.h"

namespace mixprep
{

// The last look at the whole mix before it is exported. It only says what it finds, where, and in
// which stems. Nothing here changes the mix.

/** One thing to listen to. */
struct CheckPoint
{
    juce::String id;            // stays the same until other stems are involved, so "it's fine" can be remembered
    juce::String text;
    juce::StringArray stems;    // relative paths
    double from = 0, to = 0;    // seconds; the same twice means the whole song
};

struct Check
{
    enum class State { good, look, fix, skipped };
    juce::String name, value;   // value: a word or two
    State state = State::good;
    juce::String text;          // when there is nothing to listen to
    std::vector<CheckPoint> points;
};

enum class CheckKind { headroom, vocal, buried, lowEnd, mono, sides, looseEnds };
constexpr int numChecks = 7;

/** All of them, in the order of CheckKind. The measurement can be from before the last changes to the mix:
    everything follows, but the highest peak is then only about right. */
std::vector<Check> checkMix (const Session&, const MixMeasurement&, Genre);

/** How much louder or quieter than everything else together the lead vocal usually is, in dB. */
double usualVocalLevel (Genre);

} // namespace mixprep
