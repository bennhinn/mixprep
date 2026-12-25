#pragma once
#include "Compare.h"
#include "Levels.h"

namespace mixprep
{

// The last look at the whole mix before it is exported, to be mixed with plug-ins. It only says what it
// finds, where, and in which stems. Nothing here changes the mix.
//
// Some of it can be solved here, with a trim, a fader or a mute. The rest is what EQ, compression and
// automation are for, so that is only noted for later, and isn't a problem.

/** One thing to listen to. */
struct CheckPoint
{
    juce::String id;            // stays the same until other stems are involved, so "it's fine" can be remembered
    juce::String text;
    juce::StringArray stems;    // relative paths
    double from = 0, to = 0;    // seconds; the same twice means the whole song
    bool later = false;         // for a plug-in, so there is nothing to do here
    bool levels = false;        // Set levels solves it
};

struct Check
{
    enum class State { good, later, look, fix, skipped };
    juce::String name, value;   // value: a word or two
    State state = State::good;
    juce::String text;          // when there is nothing to listen to
    std::vector<CheckPoint> points;     // those for later come last
};

enum class CheckKind { levels, headroom, vocal, buried, lowEnd, mono, sides, looseEnds };
constexpr int numChecks = 8;

/** All of them, in the order of CheckKind. The measurement can be from before the last changes to the mix:
    everything follows, but the highest peak is then only about right. */
std::vector<Check> checkMix (const Session&, const MixMeasurement&, const LevelTargets&);

/** How many of its points still need a look here. fine: the ids of those that are meant to be like that. */
int pointsToLookAt (const Check&, const juce::StringArray& fine);

/** What is left to do with plug-ins, in sentences that say when. */
juce::StringArray notesForLater (const std::vector<Check>&);

/** How much louder or quieter than everything else together the lead vocal is in a good start, in dB. */
double usualVocalLevel (Genre);

} // namespace mixprep
