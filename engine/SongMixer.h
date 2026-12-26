#pragma once
#include "Cuts.h"
#include "PlaybackSource.h"
#include <atomic>
#include <functional>

namespace mixprep
{

/** Plays any number of files together, all from the same start and exactly in step.

    A thread of its own reads ahead for every file, also for silent ones, so a file can be
    heard or silenced at once. But only the files that are heard can hold up the others. If the drive
    can't keep up with them, they wait together until enough was read to go on without another break.
    How much that is depends on how fast the drive turns out to be.
    The sum can go over full scale. Then either the playback, and only that, is turned down,
    or it distorts like the output of a DAW. */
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
        float leftFromRight = 0, rightFromLeft = 0;     // what each side gets of the other
        bool standby = false;           // not part of what plays, only kept ready so it can start at once
        Parts parts {};                 // only these are heard; none = all of it
        bool onlyGaps = false;          // the other way around: only what isn't in a part
        int shift = 0;                  // moves the sound, in samples of the file; negative = earlier. The parts stay where they are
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
        double left = 0, right = 0, shared = 0;     // main's energy on each side, and the sum of left x right
    };

    using Opener = std::function<std::unique_ptr<juce::AudioFormatReader> (const juce::File&)>;
    /** Files can be opened in another way, such as from a slow drive in a test. */
    explicit SongMixer (Opener = {});
    ~SongMixer() override;

    /** Files that were there already keep playing without a break. The ones on standby come last. One that moves
        is heard where it was until it can be heard where it goes, and blends over. */
    void setStems (const std::vector<Stem>&);
    struct BusGain
    {
        BusGain (float both = 1.0f) : left (both), right (both) {}
        BusGain (float l, float r) : left (l), right (r) {}
        float left, right;
    };
    /** Every bus has a gain, and so has everything together. */
    void setBuses (const std::vector<BusGain>& gains, float main);
    /** Both sides together in the middle, only for listening. */
    void setMono (bool m)               { mono = m; }
    Levels takeLevels();

    void start();
    void stop();                        // fades out quickly
    /** Closes the files, so other programs can do with them what they like. What was read ahead stays,
        so it can go on at once, unless a file has changed. */
    void rest();
    bool isRunning() const              { return running; }
    bool hasFinished() const            { return finished; }

    void setPosition (double seconds);
    double getPosition() const;

    /** Plays this section again and again, without a gap and exactly as long as it is. A place
        before it plays on into it, and one after it plays on to the end. Sections that are too
        short to loop count as off. */
    void setLoop (double startSeconds, double endSeconds, bool on);
    static constexpr double shortestLoop = 0.1;     // seconds

    /** How much the playback is turned down, 1 = not at all. */
    float getTrim() const               { return trim; }
    void setTrim (float t)              { trim = t; }

    /** On: what is over full scale is cut off, as it is when it leaves a DAW, so it can be heard and
        fixed. Off: the playback is turned down instead. */
    void setClips (bool c)              { clips = c; }
    /** How loud it comes out in the end. It doesn't change what is measured or cut off. */
    void setVolume (float gain)         { listening = gain; }

    /** Goes up every time the sound card asks for audio. */
    int getActivity() const             { return activity; }
    int getNumUnreadable() const;
    /** It plays, but nothing can be heard until more was read. */
    bool isWaiting() const              { return waiting; }
    struct DriveSpeed
    {
        int breaks = 0;                 // how often it had to wait in the middle of playing
        int numHeard = 0;
        double inTime = 0;              // how many files like these the drive can read as fast as they play
        double partSeconds = 0;         // what one part of a file takes
    };
    /** Since it was started. */
    DriveSpeed getDriveSpeed() const;
    /** Enough was read ahead to go on for this long. */
    bool isReady (int numSamples) const;
    /** Other things can use the drive now, without the risk of a break in what plays. */
    bool hasPlenty() const;

    void prepareToPlay (int, double sampleRate) override;
    void releaseResources() override {}
    void getNextAudioBlock (const juce::AudioSourceChannelInfo&) override;

private:
    /** Which place in the files is heard at which moment. The moments count on while the places
        go around in the loop, so reading ahead goes through its end as if nothing was there. */
    struct Timeline
    {
        juce::int64 moment = 0, place = 0;      // these belong together, and everything after follows from them
        juce::int64 loopStart = 0, loopEnd = 0; // the same when there is no loop
        bool loops() const                      { return place < loopEnd; }
        juce::int64 placeAt (juce::int64 atMoment) const;
        /** How long it goes straight on from here, until the end of the loop starts to blend into its start. */
        juce::int64 straightFor (juce::int64 fromMoment) const;
        juce::int64 blend() const;
        /** The moment when a file of this length is over. */
        juce::int64 endOf (juce::int64 length) const;
    };

    struct Track;
    using Tracks = std::vector<std::shared_ptr<Track>>;

    void run() override;
    Timeline timelineFrom (juce::int64 moment, juce::int64 place) const;
    void goTo (juce::int64 place);
    void read (PlaybackSource&, const Timeline&, juce::int64 moment, int num);
    bool fillOne (const Tracks&);
    void mix (juce::AudioBuffer<float>&, int start, int num, bool soundOn);
    bool canPlay (juce::int64 from, int num);
    bool openTrack (Track&, double currentRate);
    /** Samples that pass while a part of every file that is heard is read. */
    juce::int64 roundTime() const       { return (juce::int64) (readTime * juce::jmax (1, numHeard) * rate); }
    /** What a file needs before it can start: more than it takes to read some for all the others. */
    juce::int64 neededToStart (int num) const;
    void learnReadTime (double seconds, int num);

    Opener open;
    juce::AudioFormatManager formats;
    juce::CriticalSection lock;                 // for everything below; never held while reading files
    Tracks tracks;
    juce::int64 position = 0, seekTo = -1;      // position is a moment, seekTo a place in the files
    Timeline timeline;
    int timelineVersion = 0;                    // goes up when what was read ahead may be wrong
    bool plain = true;                          // everything that was read has its moment equal to its place
    double loopFrom = 0, loopTo = 0;            // seconds; the same when off
    double rate = 0, length = 0;
    struct Bus
    {
        BusGain target, gain;
        juce::AudioBuffer<float> sum;
        Level level;
    };
    std::vector<Bus> buses { Bus() };
    float mainTarget = 1, mainGain = 1;
    Level mainLevel;
    double mainLeft = 0, mainRight = 0, mainShared = 0;
    int numStems = 0;                           // without the ones on standby
    float fade = 0, volume = 1;                 // where the last block ended
    bool together = true;                       // wait until every file is ready
    double readTime = 0;                        // seconds for one part of a file
    int timesRead = 0, numHeard = 0, breaks = 0;
    double secondsRead = 0, secondsReading = 0; // of audio, and what that took
    bool resting = false;

    std::atomic<bool> running { false }, finished { false }, waiting { false }, mono { false }, clips { false };
    std::atomic<float> trim { 1.0f }, listening { 1.0f };
    float heard = 1.0f;                         // the volume where the last block ended
    std::atomic<int> activity { 0 };
    juce::AudioBuffer<float> chunk, blended, scratch, single;
};

} // namespace mixprep
