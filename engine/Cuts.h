#pragma once
#include "GapFinder.h"
#include "SessionScanner.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace mixprep
{

// Cutting the silence out of stems. The audio files stay whole: a song file shows a clip for every part
// with sound, each at its own place, so the end of a clip can still be dragged out in the DAW.

using Parts = std::vector<juce::Range<double>>;     // seconds, in order; none = all of it

constexpr float lowestSilence = -80.0f, highestSilence = -20.0f;                        // dB
constexpr double longestPause = 10.0, shortestPause = 0.2, mostBefore = 1.0, mostAfter = 3.0;   // seconds

/** Below this level a stem counts as silent: just above its noise, when there are pauses to learn that from,
    and low enough to keep quiet playing and the ends of notes. */
float suggestSilence (const AudioFacts&);

/** The parts with sound. Nothing when there is no silence to cut, or nothing else. */
Parts findParts (const AudioFacts&, float below, const CutSettings&);

/** Call this after a change to a cut or to the settings. */
void updateParts (StemFile&, const CutSettings&);
void updateParts (Session&);

bool canCut (const StemFile&);
/** Cuts these stems, or all of them. Levels that the user chose stay. */
void cutSilence (Session&, const std::vector<int>& files = {});
bool isAnyCut (const Session&);

struct CutCount
{
    int stems = 0, clips = 0;       // of the stems that lose something
    double seconds = 0;             // that are gone, of all these stems together
};
CutCount countCuts (const Session&);

/** What lies between the parts, without what is digital silence already. */
std::vector<SampleRange> gapsBetween (const Parts&, const AudioFacts&);

/** Fades a stem in and out at the ends of its parts while it plays. Every part is heard completely. */
struct CutGate
{
    /** This audio starts at a place in the stem. onlyGaps: just what is cut away is heard. */
    void apply (juce::AudioBuffer<float>&, int start, int num, double seconds, double rate, const Parts&, bool onlyGaps = false);
    /** Without a fade, for when nothing was heard yet. */
    void jumpTo (double seconds, double rate, const Parts&, bool onlyGaps = false);
    float gain = 1;
};

} // namespace mixprep
