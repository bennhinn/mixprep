#pragma once
#include "AudioAnalyzer.h"
#include "NameParser.h"
#include <functional>
#include <map>

namespace mixprep
{

enum class Severity { info, warning, error };

struct Issue
{
    juce::String code;      // stable id for the JSON report and the app
    Severity severity;
    juce::String message;
};

/** What the mixer sets for a stem. Trim comes before the fader, for gain staging. */
struct MixSettings
{
    float trim = 0, fader = 0;      // dB
    float pan = 0;                  // -1 = left, 1 = right
    float width = 1;                // of a stereo stem: 0 = mono, 1 = as it is
    bool flipLeft = false, flipRight = false;       // polarity; a mono stem only uses the left one
    bool mute = false;

    bool operator== (const MixSettings& o) const
    {
        return juce::exactlyEqual (trim, o.trim) && juce::exactlyEqual (fader, o.fader) && juce::exactlyEqual (pan, o.pan)
               && juce::exactlyEqual (width, o.width)
               && flipLeft == o.flipLeft && flipRight == o.flipRight && mute == o.mute;
    }
};

struct BusSettings
{
    float fader = 0;
    bool mute = false;
    float pan = 0;
    bool operator== (const BusSettings& o) const  { return juce::exactlyEqual (fader, o.fader) && juce::exactlyEqual (pan, o.pan) && mute == o.mute; }
};

/** Whether the silence is cut out of a stem. */
struct StemCut
{
    bool on = false;
    float below = -60;              // dB; what is quieter counts as silence
    bool own = false;               // the user chose that level
};

/** For all stems. In seconds. */
struct CutSettings
{
    double pause = 1.5;             // shorter ones stay in, so a slow beat stays in one piece
    double before = 0.1, after = 0.3;       // left on both sides of a part
    bool operator== (const CutSettings& o) const
    {
        return juce::exactlyEqual (pause, o.pause) && juce::exactlyEqual (before, o.before) && juce::exactlyEqual (after, o.after);
    }
};

struct StemFile
{
    juce::File file;
    juce::String relativePath;
    ParsedName name;
    int number = 0;                 // 0 = can't be exported
    juce::String proposedFileName;  // empty when it can't be exported
    AudioFacts audio;
    std::vector<Issue> issues;
    MixSettings mix;
    juce::String colour;            // "#rrggbb", or empty for its group's
    juce::String instrument;        // for setting levels: an id from Levels.h, or empty to go by the name
    int link = 0;                   // stems with the same number keep their balance when levels are set; 0 = none
    StemCut cut;
    std::vector<juce::Range<double>> parts;     // in seconds of the file, what the cut leaves; none = all of it. Follows from the cut: see Cuts.h
    int shift = 0;                  // how far its sound moves inside the file, in samples of that file; negative = earlier: see Align.h
};

/** How the mixer shows a group. It has nothing to do with how the mix sounds. */
struct GroupView
{
    int width = 0;              // of each of its strips; 0 = as wide as usual
    bool folded = false;        // only its bus
    bool operator== (const GroupView& o) const      { return width == o.width && folded == o.folded; }
};

/** As far as the user said it. It never changes the audio: grids follow it, here and in a song file. */
struct Tempo
{
    double bpm = 0;                 // 0 = not known
    int beats = 4, unit = 4;        // in a bar, such as 6 and 8
    bool isKnown() const                        { return bpm > 0; }
    bool operator== (const Tempo& o) const      { return juce::exactlyEqual (bpm, o.bpm) && beats == o.beats && unit == o.unit; }
};
constexpr double slowestTempo = 20.0, fastestTempo = 400.0;

struct Session
{
    juce::File folder;
    juce::StringArray groups;       // in track order, with those that the user made: see Buses.h
    juce::StringArray usualGroups;  // as they come from the rules
    std::map<juce::String, juce::String> groupNames;        // only those that the user gave
    std::vector<StemFile> files;    // in track order; unreadable files last
    std::vector<Issue> issues;      // about the session as a whole
    double usualSampleRate = 0;   // 0 = no clear majority
    std::map<juce::String, BusSettings> buses;      // by group
    float mainFader = 0;
    std::map<juce::String, juce::String> groupColours;      // "#rrggbb" by group; only those the user chose
    std::map<juce::String, GroupView> groupViews;           // by group
    juce::StringArray fine;         // what the final check found and the user is fine with, by CheckPoint::id
    CutSettings cutting;
    Tempo tempo;
    int otherFiles = 0;             // non-audio files that were skipped
};

struct ScanOptions
{
    bool includeSubfolders = true;
    std::function<void (int done, int total, const juce::String& name)> onProgress;
    std::function<bool()> shouldStop;       // checked between files; the result is then incomplete
};

/** Reads a folder of stems and proposes names, groups and an order. Changes nothing on disk. */
Session scanFolder (const juce::File& folder, const NamingRules&, const ScanOptions& = {});

} // namespace mixprep
