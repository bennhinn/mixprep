#include "GapFinder.h"
#include <algorithm>
#include <cmath>

namespace mixprep
{
namespace
{
    constexpr double windowSeconds   = 0.05;
    constexpr int    steadyWindows   = 20;      // 1 s of steady noise is needed to learn it
    constexpr float  steadySpreadDb  = 6.0f;
    constexpr float  loudestNoiseDb  = -54.0f;  // anything louder is treated as music
    constexpr float  quietestNoiseDb = -90.0f;  // anything quieter can't be heard anyway
    constexpr float  distanceDb      = 36.0f;   // how far noise must sit below the loud parts
    constexpr float  marginDb        = 6.0f;
    constexpr int    keepBefore      = 4;       // windows kept before a part: 0.2 s, for breaths and pick noise
    constexpr int    keepAfter       = 10;      // windows kept after a part: 0.5 s, for the end of a tail
    constexpr int    shortestGap     = 20;      // 1 s

    struct Window { float rmsDb, peak; };

    std::optional<std::vector<Window>> measure (juce::AudioFormatReader& reader, int size)
    {
        const auto channels = (int) reader.numChannels;
        juce::AudioBuffer<float> buffer (channels, size);
        std::vector<Window> windows;

        for (juce::int64 pos = 0; pos < reader.lengthInSamples; pos += size)
        {
            const auto n = (int) juce::jmin ((juce::int64) size, reader.lengthInSamples - pos);
            if (! reader.read (buffer.getArrayOfWritePointers(), channels, pos, n))
                return {};
            float rms = 0, peak = 0;
            for (int c = 0; c < channels; ++c)
            {
                rms = juce::jmax (rms, buffer.getRMSLevel (c, 0, n));
                peak = juce::jmax (peak, buffer.getMagnitude (c, 0, n));
            }
            windows.push_back ({ juce::Decibels::gainToDecibels (rms, -200.0f), peak });
        }
        return windows;
    }
}

std::optional<std::vector<SampleRange>> findNoiseGaps (juce::AudioFormatReader& reader)
{
    const auto size = juce::jmax (1, juce::roundToInt (reader.sampleRate * windowSeconds));
    const auto measured = measure (reader, size);
    if (! measured)
        return {};
    const auto& w = *measured;
    const auto count = (int) w.size();

    std::vector<SampleRange> gaps;
    float loudest = -200.0f;
    for (auto& x : w)
        loudest = juce::jmax (loudest, x.rmsDb);

    // Learn the noise from the quietest steady second.
    float noiseDb = 0, noisePeak = 0;
    bool found = false;
    for (int i = 0; i + steadyWindows <= count; ++i)
    {
        float low = 1000, high = -1000, peak = 0, sum = 0;
        for (int k = i; k < i + steadyWindows; ++k)
        {
            low = juce::jmin (low, w[(size_t) k].rmsDb);
            high = juce::jmax (high, w[(size_t) k].rmsDb);
            peak = juce::jmax (peak, w[(size_t) k].peak);
            sum += w[(size_t) k].rmsDb;
        }
        const auto level = sum / (float) steadyWindows;
        if (high - low <= steadySpreadDb && low >= quietestNoiseDb
            && high <= loudestNoiseDb && high <= loudest - distanceDb && (! found || level < noiseDb))
        {
            found = true;
            noiseDb = level;
            noisePeak = peak;
        }
    }
    if (! found)
        return gaps;

    std::vector<bool> keep ((size_t) count, false);
    for (int i = 0; i < count; ++i)
        if (w[(size_t) i].rmsDb > noiseDb + marginDb || w[(size_t) i].peak > noisePeak * 2.0f)
            for (int k = juce::jmax (0, i - keepBefore); k <= juce::jmin (count - 1, i + keepAfter); ++k)
                keep[(size_t) k] = true;

    for (int i = 0; i < count;)
    {
        if (keep[(size_t) i]) { ++i; continue; }
        int end = i;
        bool anySound = false;
        for (; end < count && ! keep[(size_t) end]; ++end)
            anySound = anySound || w[(size_t) end].peak > 0;
        // Gaps that are already digital silence need no work.
        if (end - i >= shortestGap && anySound)
            gaps.push_back ({ (juce::int64) i * size, juce::jmin ((juce::int64) end * size, reader.lengthInSamples) });
        i = end;
    }
    return gaps;
}

} // namespace mixprep
