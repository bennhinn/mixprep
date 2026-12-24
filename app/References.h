#pragma once
#include "Compare.h"
#include <juce_events/juce_events.h>
#include <atomic>

/** Finished songs to compare the mix with. They are only listened to, and never part of an export.

    Songs and the mix are measured in the background. When a fader moves, the comparison follows
    at once. Once nothing plays, the mix is measured again, so it is exact. */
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

    References();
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

    /** Nothing is measured while this is off. */
    void setActive (bool);
    /** Call this whenever something in the mix may have changed. nullptr forgets the mix. */
    void follow (const mixprep::Session*, bool original);
    /** The part of each to compare; empty for all of it. */
    void setSections (juce::Range<double> mix, juce::Range<double> song);
    /** Then measuring takes its time, so the playback has the drive to itself. */
    void setPlaying (bool p)                    { playing = p; }

    struct Comparison
    {
        bool ready = false;
        mixprep::Sound mix, song;
        bool mixLoops = false, songLoops = false;
        double difference (int range) const     { return mix.range[(size_t) range] - song.range[(size_t) range]; }
    };
    const Comparison& get() const               { return comparison; }
    bool isMeasuring() const                    { return measuring; }
    double getProgress() const                  { return progress; }

    /** What makes the song as loud as the mix, without distorting it. */
    float getGain() const;
    /** Whether it would have to be louder than it can get. */
    bool isGainLimited() const;

    struct Carrier { juce::String path, name; };
    std::vector<Carrier> carriersOf (int range) const;

    std::function<void()> onChange;                     // any of this
    std::function<mixprep::Session()> copySession;      // for measuring in the background
    std::function<bool()> mayRead;                      // asked in the background: false while the playback needs the drive

private:
    void timerCallback() override;
    void load (const std::shared_ptr<Song>&);
    bool waitsOrStops (const std::atomic<bool>& stop) const;
    void measure();
    void compare();
    void tell()     { if (onChange) onChange(); }

    std::vector<std::shared_ptr<Song>> songs;
    int current = -1;
    bool active = false, original = false, dirty = false, measuring = false;
    std::shared_ptr<const mixprep::MixMeasurement> measurement;
    std::vector<mixprep::SideGains> gains;      // in the order of the measurement
    std::vector<juce::String> names;
    juce::StringArray paths;                    // of the session, to see when other files are there
    juce::uint32 changedAt = 0;
    juce::Range<double> mixPart, songPart;
    Comparison comparison;

    std::atomic<bool> playing { false };
    std::atomic<double> progress { 0.0 };
    std::shared_ptr<std::atomic<bool>> stopAll = std::make_shared<std::atomic<bool>> (false), stopMix;
    juce::ThreadPool pool;

    JUCE_DECLARE_WEAK_REFERENCEABLE (References)
};
