#pragma once
#include "PlaybackSource.h"
#include <atomic>

namespace mixprep
{

/** Plays any number of files together, all from the same start and exactly in step.

    A thread of its own reads ahead for every file, also for silent ones, so a file can be
    heard or silenced at once. If the drive can't keep up, everything waits together.
    The sum can go over full scale; then the playback, and only that, is turned down. */
class SongMixer final : public juce::AudioSource,
                        private juce::Thread
{
public:
    struct Stem
    {
        juce::File file;
        double seconds = 0;
        bool audible = true;
        float left = 1, right = 1;      // gains; negative turns the polarity around
        int bus = 0;
    };

    /** What went through since the last time this was asked. */
    struct Level
    {
        float peak = 0;                 // 1 = full scale
        double energy = 0;              // of the louder side
        int samples = 0;
        double average() const          { return samples > 0 ? energy / samples : 0.0; }     // squared
    };
    struct Levels
    {
        std::vector<Level> stems, buses;    // stems in the order they were given
        Level main;                         // before the playback is turned down
    };

    SongMixer();
    ~SongMixer() override;

    /** Files that were there already keep playing without a break. */
    void setStems (const std::vector<Stem>&);
    /** Every bus has a gain, and so has everything together. */
    void setBuses (const std::vector<float>& gains, float main);
    /** Both sides together in the middle, only for listening. */
    void setMono (bool m)               { mono = m; }
    Levels takeLevels();

    void start();
    void stop();                        // fades out quickly
    bool isRunning() const              { return running; }
    bool hasFinished() const            { return finished; }

    void setPosition (double seconds);
    double getPosition() const;

    /** How much the playback is turned down, 1 = not at all. */
    float getTrim() const               { return trim; }
    void setTrim (float t)              { trim = t; }

    /** Goes up every time the sound card asks for audio. */
    int getActivity() const             { return activity; }
    int getNumUnreadable() const;

    void prepareToPlay (int, double sampleRate) override;
    void releaseResources() override {}
    void getNextAudioBlock (const juce::AudioSourceChannelInfo&) override;

private:
    struct Track;
    using Tracks = std::vector<std::shared_ptr<Track>>;

    void run() override;
    bool fillOne (const Tracks&);
    void mix (juce::AudioBuffer<float>&, int start, int num, bool soundOn);
    bool canPlay (juce::int64 from, int num);

    juce::AudioFormatManager formats;
    juce::CriticalSection lock;                 // for everything below; never held while reading files
    Tracks tracks;
    juce::int64 position = 0, seekTo = -1;
    double rate = 0, length = 0;
    struct Bus
    {
        float target = 1, gain = 1;
        juce::AudioBuffer<float> sum;
        Level level;
    };
    std::vector<Bus> buses { Bus() };
    float mainTarget = 1, mainGain = 1;
    Level mainLevel;
    int numStems = 0;
    float fade = 0, volume = 1;                 // where the last block ended
    bool together = true;                       // wait until every file is ready

    std::atomic<bool> running { false }, finished { false }, mono { false };
    std::atomic<float> trim { 1.0f };
    std::atomic<int> activity { 0 };
    juce::AudioBuffer<float> chunk, scratch, single;
};

} // namespace mixprep
