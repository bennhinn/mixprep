#pragma once
#include "Cuts.h"
#include <functional>
#include <optional>

namespace mixprep
{

// Lining up stems that recorded the same thing, such as two microphones on one drum, or a bass with its amp.
// The sound that comes later moves by some samples inside its file. The file keeps its start and its length.

constexpr double mostShift = 0.1;               // seconds, either way
constexpr double farthest = 0.035;              // seconds that are looked at for a delay: sound goes 12 metres in that time

int mostShiftOf (const StemFile&);              // in samples of that file
double shiftSeconds (const StemFile&);
/** As many samples as fit, within what is possible. */
int shiftFrom (const StemFile&, double seconds);
/** Such as "1.42 ms earlier". */
juce::String shiftText (int samples, double sampleRate);
juce::String millisecondsText (double seconds);

/** What a cut leaves, where it is heard in the song. Without a move it is the same as StemFile::parts. */
Parts partsInSong (const StemFile&);

/** The loudest sample that this move pushes out of the file, 1 = full scale. It reads a small part of the file. */
float lostBy (const StemFile&, int shift);
constexpr float audibleLoss = 0.001f;           // quieter ones don't matter

//==============================================================================
/** How well two files fit together at every distance between them. */
struct Likeness
{
    double rate = 0;                // values for each second
    std::vector<float> values;      // from -mostShift * 2 to mostShift * 2: 1 = the same, 0 = nothing in common, -1 = upside down
    float at (double seconds) const;        // the second one is behind by this much
    bool isEmpty() const            { return values.empty(); }
};

/** Two stems that recorded the same thing, as they are in their files. */
struct Together
{
    juce::String stays, moves;      // StemFile::relativePath
    Likeness likeness;
    double delay = 0;               // seconds that the one that moves is behind the other
    bool flip = false;              // they fit best with one of them upside down
    bool clear = false;             // the delay can be trusted. Otherwise it is only about when hits arrive
    bool distant = false;           // a microphone for the whole room or kit, which often sounds best with its own delay
    double moment = 0;              // seconds in the file of the one that stays: a hit that is easy to see in both
};

/** The same two, but the other one moves. */
Together turnedAround (Together);
/** For the stems as they are now: what is still between them, and how well they fit, from -1 to 1. */
double distanceNow (const Together&, const StemFile& stays, const StemFile& moves);
float fitNow (const Together&, const StemFile& stays, const StemFile& moves);
/** Where the one that moves has to go. */
int shiftToFit (const Together&, const StemFile& stays, const StemFile& moves);
/** Turned the right way around already, or not. */
bool needsFlip (const Together&, const StemFile& stays, const StemFile& moves);
/** Both sides. */
void flip (StemFile&);

struct Searching
{
    std::function<void (double)> onProgress;
    std::function<bool()> shouldStop;
    std::function<int()> numThreads;
};
/** Every stem that recorded the same as another one of its kind, each with the one it fits best. What is clear comes first.
    Empty when it was stopped. */
std::vector<Together> findTogether (const Session&, const Searching& = {});
/** Any two stems. Nothing when they can't be read, are silent, or it was stopped. */
std::optional<Together> compareStems (const StemFile& stays, const StemFile& moves, const std::function<bool()>& shouldStop = {});

//==============================================================================
/** Within what is possible, or unknown. */
Tempo legalTempo (Tempo);
juce::String tempoText (double bpm);            // "96" or "96.5"

/** Lines to see where things are, either in bars and beats or in time. */
struct GridLine
{
    double seconds = 0;
    int level = 0;                  // 0 = the strongest
    juce::String text;              // empty for most
};
/** For this part of the song, on something this wide. Without a tempo, bars can't be shown. */
std::vector<GridLine> gridFor (juce::Range<double> seconds, double pixels, const Tempo*);

/** The tempo from taps, in seconds. 0 until there are enough. */
double tempoFromTaps (const std::vector<double>&);

} // namespace mixprep
