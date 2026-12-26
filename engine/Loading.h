#pragma once
#include <juce_core/juce_core.h>
#include <memory>
#include <optional>
#include <vector>

namespace mixprep
{

// A DAW takes a whole song in at once. With all the audio inside, that is a lot, and most DAWs show nothing and
// don't answer until they are done. This looks from the outside how far they are. It never touches the other program.

/** What another program did with a file, up to now. */
struct LoadSample
{
    bool open = false;              // a program has the file open
    bool running = false;           // one that had it open hasn't ended
    bool frozen = false;            // its window doesn't answer
    juce::int64 read = 0, written = 0;      // by that program, since it opened the file
    juce::String program;           // what it calls itself
};

/** Finds the program that opens a file, and keeps an eye on it. Only programs with a window count. */
class LoadSampler final
{
public:
    explicit LoadSampler (const juce::File&);
    ~LoadSampler();

    /** Whether this system can tell. */
    static bool isPossible();
    /** Takes a few milliseconds, or a little longer while the other program doesn't answer. */
    LoadSample look();

private:
    struct Program;
    juce::File file;
    std::vector<std::unique_ptr<Program>> programs;
};

/** Makes sense of the samples: how much is in, how long it still takes, and when it is over. */
class LoadProgress final
{
public:
    enum class Phase
    {
        waiting,        // nobody has opened the file yet
        reading,
        finishing,      // it has all of it, but isn't done
        done,
        gone            // the program was closed
    };

    explicit LoadProgress (juce::int64 fileSize) : size (juce::jmax ((juce::int64) 1, fileSize)) {}

    void add (double seconds, const LoadSample&);

    Phase getPhase() const              { return phase; }
    juce::int64 getSize() const         { return size; }
    /** How much of the file it has taken in. */
    juce::int64 getBytes() const        { return bytes; }
    double getShare() const             { return (double) bytes / (double) size; }
    /** It really is at work on it, and doesn't just have the file open. */
    bool isWorking() const              { return working; }
    /** It is at work, but how far it is can't be seen. */
    bool isUnclear() const              { return phase == Phase::reading && bytes < size / 200 && lastTime - started > 3.0; }
    double getSecondsBusy() const       { return phase == Phase::waiting ? 0.0 : lastTime - started; }
    /** Nothing until there is enough to go by. */
    std::optional<double> getSecondsLeft() const;
    /** How far it is, for people. */
    juce::String getText() const;

private:
    struct Point { double time; juce::int64 total, bytes; };
    juce::int64 size;
    Phase phase = Phase::waiting;
    juce::int64 bytes = 0;
    double started = 0, lastTime = 0, lastBusy = 0, lastOpen = 0;
    bool working = false;
    std::vector<Point> points;      // of the last seconds
};

} // namespace mixprep
