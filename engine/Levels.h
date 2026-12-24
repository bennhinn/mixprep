#pragma once
#include "SessionScanner.h"

namespace mixprep
{

// Gain staging: a starting level for each kind of instrument, and the trim that gets a stem there.
// Every stem has its own target, so they don't all end up equally loud. A trim is one steady gain
// for the whole file, so it never changes the dynamics inside it.

enum class Genre { gospel, metal, rock, pop };

struct Instrumentation
{
    const char* id;
    const char* label;
    bool byHits;            // drums go by their hits, everything else by its average
    float target, ceiling;  // dBFS; no peak goes above the ceiling
};
const std::vector<Instrumentation>& instrumentations();
const Instrumentation& instrumentationOf (const juce::String& id);

/** The targets to use, with the user's own ones on top. */
struct LevelTargets
{
    Genre genre = Genre::pop;
    std::map<juce::String, float> own;      // by "genre/id"

    float usual (const juce::String& id) const;
    float get (const juce::String& id) const;
    bool isOwn (const juce::String& id) const           { return own.count (key (id)) > 0; }
    void set (const juce::String& id, std::optional<float>);
    juce::String toText() const;
    static LevelTargets fromText (const juce::String&);

private:
    juce::String key (const juce::String& id) const     { return juce::String ((int) genre) + "/" + id; }
};

struct InstrumentGuess { juce::String id; bool sure = false; };
/** What the user chose, or what the name and group say. */
InstrumentGuess instrumentOf (const StemFile&, Genre);

struct LevelNote { juce::String brief, text; bool warning = true; };

struct LevelAdvice
{
    int file = 0;
    InstrumentGuess instrument;
    bool silent = false, limited = false;
    float level = 0, target = 0;        // of the file as it is; by hits or by average
    float trim = 0;
    std::vector<LevelNote> notes;
};

/** The trim for one stem on its own. */
LevelAdvice adviceFor (const AudioFacts&, const juce::String& instrument, float target);

/** For every readable stem, in order. Linked stems all get the lowest trim among them, so their
    balance stays. */
std::vector<LevelAdvice> adviseLevels (const Session&, const LevelTargets&);

/** The stem that this one seems to be the other side of, such as "Overhead L" and "Overhead R", or -1. */
int otherSideOf (const Session&, int index);
void linkLevels (Session&, int a, int b);
void unlinkLevels (Session&, int index);

struct LevelResult { int set = 0; float lowered = 0; };       // lowered: dB, all faders together

/** To keep the balance, each fader goes the other way by the same amount. If that puts one above
    0 dB, all faders come down together. */
LevelResult setTrims (Session&, const std::vector<std::pair<int, float>>& trims, bool keepBalance);

/** Collects what is needed to measure a file while it is read once. */
class LevelMeter
{
public:
    LevelMeter (double sampleRate, int channels);
    void push (int channel, const float*, int num);
    void finish (AudioFacts&) const;

private:
    struct Sum { double plain = 0, squared = 0; };
    int step, block;
    std::vector<std::vector<Sum>> steps;            // per channel, one for every 100 ms
    std::vector<juce::int64> done;
    std::vector<float> blocks;                      // the highest sample in every 10 ms, of any channel
};

} // namespace mixprep
