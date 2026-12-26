#pragma once
#include "Compare.h"
#include <juce_events/juce_events.h>
#include <atomic>

/** Measures the whole mix in the background, for everything that says something about it. When a
    fader moves, the result follows at once. Once nothing plays, the mix is measured again, so it
    is exact. */
class MixFollower final : private juce::Timer
{
public:
    MixFollower();
    ~MixFollower() override;

    /** Nothing is measured while this is off. */
    void setActive (bool);
    /** Call this whenever something in the mix may have changed. nullptr forgets the mix. */
    void follow (const mixprep::Session*, bool original);
    /** Then measuring takes its time, so the playback has the drive to itself. */
    void setPlaying (bool p)                    { playing = p; }

    /** nullptr until it is measured for the first time. */
    const mixprep::MixMeasurement* get() const  { return gains.empty() ? nullptr : measurement.get(); }
    /** Of the mix as it is now, in the order of the stems in the measurement. */
    const std::vector<mixprep::SideGains>& getGains() const     { return gains; }
    const juce::String& nameOf (int stem) const { return names[(size_t) stem]; }
    bool isMeasuring() const                    { return measuring; }
    double getProgress() const                  { return progress; }

    std::function<void()> onChange;                     // another mix, or another measurement
    std::function<void()> onProgress;
    std::function<mixprep::Session()> copySession;      // for measuring in the background
    std::function<bool()> mayRead;                      // asked in the background: false while the playback needs the drive

private:
    void timerCallback() override;
    void measure();
    void forget();
    void tell();

    bool active = false, original = false, dirty = false, measuring = false;
    std::shared_ptr<const mixprep::MixMeasurement> measurement;
    std::vector<int> shifts;
    std::vector<mixprep::SideGains> gains;
    std::vector<juce::String> names;
    juce::StringArray paths;                    // of the session, to see when other files are there
    juce::uint32 changedAt = 0;

    std::atomic<bool> playing { false };
    std::atomic<double> progress { 0.0 };
    std::shared_ptr<std::atomic<bool>> stop;
    juce::ThreadPool pool;

    JUCE_DECLARE_WEAK_REFERENCEABLE (MixFollower)
};
