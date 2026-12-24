#pragma once
#include "Levels.h"

namespace mixprep
{

// A starting place between left and right for every stem, by what kind of instrument it is.

struct PanStyle
{
    bool audience = false;      // the drums as seen from the front; otherwise as the drummer sits
    bool hard = false;          // only fully left, the middle and fully right
    bool operator== (const PanStyle& o) const   { return audience == o.audience && hard == o.hard; }
};

struct PanAdvice
{
    int file = 0;
    InstrumentGuess instrument;
    bool silent = false;
    bool stereo = false;        // its two sides differ, so it has a width
    float pan = 0, width = 1;
    std::vector<LevelNote> notes;
};

/** For every readable stem, in order. Two sides of one thing go opposite each other, stems of one
    kind spread out evenly, and what stands alone goes where there is the most room. Several
    microphones on one instrument, and linked stems, get the same place. Real stereo stays in the
    middle with its own sides, a bit narrower when it would lose too much in mono. */
std::vector<PanAdvice> advisePanning (const Session&, PanStyle, Genre);

/** The style that most of the stems were placed with, or the usual one. */
PanStyle panStyleIn (const Session&, PanStyle usual, Genre);

/** The two sides of this stem are not the same. */
bool hasSides (const StemFile&);

/** How many dB quieter it gets when both sides are played together in the middle, polarity included.
    0 = both sides are the same, 3 = they have nothing in common. */
double monoLoss (const StemFile&, float width);
double monoLoss (double left, double right, double shared, double width = 1);
constexpr double muchMonoLoss = 4.5;

} // namespace mixprep
