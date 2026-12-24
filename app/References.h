#pragma once
#include "MixFollower.h"
#include <juce_events/juce_events.h>
#include <atomic>

/** Finished songs to compare the mix with. They are only listened to, and never part of an export.

    Songs are measured in the background, and the mix comes from the follower. */
class References final : private juce::Timer
{
public:
    struct Song
    {
        juce::File file;
        juce::String name, error;
        mixprep::AudioFacts facts;
        mixprep::SoundMap map;
        bool asked = false, ready = false;
        double loopStart = 0, loopEnd = 0;      // seconds
        bool loops = false;
    };

    explicit References (MixFollower&);
    ~References() override;

    juce::String toText() const;
    void fromText (const juce::String&);

    const std::vector<std::shared_ptr<Song>>& getSongs() const  { return songs; }
    /** nullptr when there is none. */
    Song* getCurrent() const                    { return current >= 0 && current < (int) songs.size() ? songs[(size_t) current].get() : nullptr; }
    int getCurrentIndex() const                 { return current; }
    void add (const juce::File&);               // and chooses it
    void remove (int);
    void choose (int);

    /** Nothing is read while this is off. */
    void setActive (bool);
    /** Call this when the follower has something new. */
    void mixChanged()                           { compare(); }
    /** The part of each to compare; empty for all of it. */
    void setSections (juce::Range<double> mix, juce::Range<double> song);

    struct Comparison
    {
        bool ready = false;
        mixprep::Sound mix, song;
        bool mixLoops = false, songLoops = false;
        double difference (int range) const     { return mix.range[(size_t) range] - song.range[(size_t) range]; }
    };
    const Comparison& get() const               { return comparison; }

    /** What makes the song as loud as the mix, without distorting it. */
    float getGain() const;
    /** Whether it would have to be louder than it can get. */
    bool isGainLimited() const;

    struct Carrier { juce::String path, name; };
    std::vector<Carrier> carriersOf (int range) const;

    std::function<void()> onChange;                     // any of this
    std::function<bool()> mayRead;                      // asked in the background: false while the playback needs the drive

private:
    void timerCallback() override;
    void load (const std::shared_ptr<Song>&);
    bool waitsOrStops (const std::atomic<bool>& stop) const;
    void compare();
    void tell()     { if (onChange) onChange(); }

    MixFollower& follower;
    std::vector<std::shared_ptr<Song>> songs;
    int current = -1;
    bool active = false, dirty = false;
    juce::Range<double> mixPart, songPart;
    Comparison comparison;

    std::shared_ptr<std::atomic<bool>> stopAll = std::make_shared<std::atomic<bool>> (false);
    juce::ThreadPool pool;

    JUCE_DECLARE_WEAK_REFERENCEABLE (References)
};
