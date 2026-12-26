#pragma once
#include "AudioAnalyzer.h"
#include "Mix.h"
#include <array>

namespace mixprep
{

// Comparing the mix with a finished song. Every stem is measured once, in short moments and a few
// ranges of pitch. From that, the sound of the whole mix follows at once when a fader moves.

struct Range
{
    const char* name;
    const char* where;
    double from, to;        // Hz
};
constexpr int numRanges = 5;
const std::array<Range, numRanges>& ranges();

/** The mean power of both sides, and what they have in common (the mean of left x right). */
struct Power
{
    float left = 0, right = 0, shared = 0;
    float sum() const                   { return left + right; }
    Power through (const SideGains&) const;
    Power& operator+= (const Power& o)  { left += o.left; right += o.right; shared += o.shared; return *this; }
};

/** What sounds in each moment of a file or a mix. */
struct SoundMap
{
    static constexpr double momentSeconds = 0.4;
    static constexpr int loudness = numRanges;          // the whole, weighted the way the ear does (ITU-R BS.1770)
    struct Moment
    {
        std::array<Power, numRanges + 1> power;
        float peak = 0;
    };
    std::vector<Moment> moments;
};

/** Makes a SoundMap from audio that arrives in blocks. */
class SoundMeter
{
public:
    explicit SoundMeter (double sampleRate);
    ~SoundMeter();
    SoundMeter (SoundMeter&&) noexcept;
    void push (const float* left, const float* right, int num);
    SoundMap finish();

private:
    struct Pimpl;
    std::unique_ptr<Pimpl> pimpl;
};

/** Reads a whole file. Empty when it can't be read or was stopped. */
SoundMap mapOfFile (const juce::File&, juce::AudioFormatManager&, const std::function<bool()>& shouldStop = {});

//==============================================================================
/** How far the sound of every stem is moved, in samples of its file. */
std::vector<int> shiftsInMix (const Session&, bool original = false);

/** What every stem does to each side in the end: its own controls, its bus and the main fader. Muted
    ones have no gain. */
std::vector<SideGains> gainsInMix (const Session&, bool original = false);

/** Reads stems together, a block at a time, and adds them up with these gains. Every block of every stem goes to
    onStem, which many threads call at once; then their sum goes to onSum. Without onStem, stems that have no gain
    aren't read. Returns false when it was stopped, or when onSum returned false. */
struct AddingUp
{
    double rate = 48000;
    std::function<void (juce::int64 length)> onStart;                                   // in samples, before the first block
    std::function<void (size_t stem, const juce::AudioBuffer<float>&, int num)> onStem;
    std::function<bool (const juce::AudioBuffer<float>&, int num)> onSum;
    std::function<void (double)> onProgress;
    std::function<bool()> shouldStop;
    std::function<int()> numThreads;        // asked now and then, so it can hold back while something plays
    bool cuts = false;                      // without the silence that is cut from the stems
    bool shifts = true;                     // with the sound of a stem where it was moved to
};
bool addUp (const Session&, const std::vector<SideGains>&, const AddingUp&);

/** The usual sample rate of the stems, or 48 kHz when there is none. */
double rateOfMix (const Session&);

/** Writes the mix as one stereo file, in 32-bit float so it can't clip, and reads it back. Returns an error, or nothing. */
juce::String writeMix (const Session&, const std::vector<SideGains>&, const juce::File&, const std::function<void (double)>& onProgress = {}, const std::function<bool()>& shouldStop = {}, bool cuts = false);

struct MixMeasurement
{
    struct Stem
    {
        juce::String path, name;
        SoundMap map;                   // as it is in the file
    };
    std::vector<Stem> stems;            // in the order of the session it was made from; empty maps for silent ones
    std::vector<SideGains> gains;       // when it was measured
    std::vector<int> shifts;            // and where the sound of each stem was then: StemFile::shift
    SoundMap mix;                       // the stems really added up with those gains
};

/** Reads all stems and adds them up. An empty result when it was stopped. numThreads is asked now
    and then, so it can hold back while something plays. */
MixMeasurement measureMix (const Session&, bool original = false, const std::function<void (double)>& onProgress = {},
                           const std::function<bool()>& shouldStop = {}, const std::function<int()>& numThreads = {});

/** The mix with other gains. Exact for the gains it was measured with. For others, what the stems do to
    each other when they are added up is carried over, so it is very close, but not exact. The gains are
    in the order of the stems in the measurement. */
SoundMap mapOfMix (const MixMeasurement&, const std::vector<SideGains>& gains);

//==============================================================================
struct Sound
{
    bool any = false;
    double loudness = -100;                     // LUFS
    std::array<double, numRanges> range {};     // dB, compared with the loudness
    double width = 0;                           // 0 = mono, 1 = the sides have nothing in common
    double peakAbove = 0;                       // dB from the loudness up to the highest peak
    double peak = 0;
    std::vector<bool> counts;                   // the moments that aren't pauses
};

/** From one second to another; the same twice means all of it. Quiet passages don't count. */
Sound soundOf (const SoundMap&, double from = 0, double to = 0);

struct Share { int stem = 0; double part = 0; };
/** The stems that make up most of a range in these moments, the strongest first. */
std::vector<Share> strongestIn (const MixMeasurement&, const std::vector<SideGains>&, int range, const std::vector<bool>& counts);

} // namespace mixprep
