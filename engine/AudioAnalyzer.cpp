#include "AudioAnalyzer.h"
#include <cmath>
#include <cstring>

namespace mixprep
{
namespace
{
    constexpr float silencePeak = 1.0e-4f;          // -80 dBFS: leaves room for dither
    constexpr float fullScale   = 0.9999f;

    /** The average level while there is something to hear: pauses don't count, as in a loudness meter. */
    class AverageLevel
    {
    public:
        explicit AverageLevel (double sampleRate) : length (juce::jmax (1, (int) (sampleRate * 0.3))) {}

        void push (float x)
        {
            sum += (double) x * x;
            if (++count == length)
                next();
        }
        float finish()
        {
            if (count > length / 4 || parts.empty())
                next();
            const auto over = [this] (double least)
            {
                double all = 0;
                int num = 0;
                for (auto p : parts)
                    if (p > least)
                    {
                        all += p;
                        ++num;
                    }
                return num > 0 ? all / num : 0.0;
            };
            const auto mean = over (over (1.0e-7) * 0.1);
            return mean > 0 ? (float) juce::jmax (-100.0, 10.0 * std::log10 (mean)) : -100.0f;
        }

    private:
        void next()
        {
            parts.push_back (sum / juce::jmax (1, count));
            sum = 0;
            count = 0;
        }
        std::vector<double> parts;
        double sum = 0;
        int length, count = 0;
    };

    /** Finds flat tops at full scale.

        A few equal samples aren't enough proof: a clean 808 normalised to 0 dB also rests at
        its peak briefly. A clipped wave arrives there at speed, so the step into the flat part
        tells them apart. Very long flat parts count either way. */
    class ClipDetector
    {
    public:
        /** Returns true once per clipped place, when it is recognised. */
        bool push (float x)
        {
            bool found = false;
            if (std::abs (x) >= fullScale && juce::exactlyEqual (x, previous) && run > 0)
            {
                ++run;
                if (! reported && ((run >= 3 && arrivedFast) || run >= 32))
                    found = reported = true;
            }
            else if (std::abs (x) >= fullScale)
            {
                run = 1;
                arrivedFast = std::abs (x - previous) > 2.0e-4f;
                reported = false;
            }
            else
            {
                run = 0;
            }
            previous = x;
            return found;
        }

    private:
        float previous = 0;
        int run = 0;
        bool arrivedFast = false, reported = false;
    };
}

bool AudioFacts::isSilent() const  { return peak < silencePeak; }

AudioFacts analyzeFile (const juce::File& file, juce::AudioFormatManager& formats)
{
    AudioFacts facts;

    if (file.getSize() == 0)
    {
        facts.error = "The file is empty (0 bytes)";
        return facts;
    }

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        facts.error = formats.findFormatForFileExtension (file.getFileExtension()) == nullptr
                          ? "This format isn't supported yet; convert it to WAV"
                          : "Couldn't be opened; the file may be damaged";
        return facts;
    }

    facts.sampleRate = reader->sampleRate;
    facts.bitDepth = (int) reader->bitsPerSample;
    facts.channels = (int) reader->numChannels;
    facts.isFloat = reader->usesFloatingPointData;
    facts.lengthInSamples = reader->lengthInSamples;

    if (facts.lengthInSamples <= 0 || facts.channels <= 0 || facts.sampleRate <= 0)
    {
        facts.error = "No audio could be read; the file may be cut off or damaged";
        return facts;
    }

    constexpr int blockSize = 65536;
    const auto numChannels = (size_t) facts.channels;
    juce::AudioBuffer<float> buffer (facts.channels, blockSize);

    const auto columns = juce::jmin ((juce::int64) AudioFacts::overviewSize, facts.lengthInSamples);
    std::vector<juce::Range<float>> overview ((size_t) columns);
    std::vector<bool> started ((size_t) columns, false);
    std::vector<double> sums (numChannels, 0.0);
    std::vector<float> channelPeaks (numChannels, 0.0f);
    std::vector<ClipDetector> clips (numChannels);
    std::vector<AverageLevel> averages (numChannels, AverageLevel (facts.sampleRate));
    double sumSquares = 0, differenceSquares = 0;
    float differencePeak = 0;
    juce::int64 firstClip = -1;
    juce::uint64 hash = 14695981039346656037ull;    // FNV-1a

    for (juce::int64 pos = 0; pos < facts.lengthInSamples; pos += blockSize)
    {
        const int n = (int) juce::jmin ((juce::int64) blockSize, facts.lengthInSamples - pos);
        if (! reader->read (buffer.getArrayOfWritePointers(), facts.channels, pos, n))
        {
            facts.error = "Reading stopped at " + juce::String ((double) pos / facts.sampleRate, 1)
                          + " s; the file may be damaged";
            return facts;
        }

        for (size_t ch = 0; ch < numChannels; ++ch)
        {
            auto* data = buffer.getWritePointer ((int) ch);
            for (int i = 0; i < n; ++i)
            {
                auto& x = data[i];
                if (! std::isfinite (x))
                {
                    ++facts.invalidSamples;
                    x = 0;
                }
                x += 0.0f;      // turns -0 into +0 so equal audio hashes equally

                juce::uint32 bits;
                std::memcpy (&bits, &x, sizeof (bits));
                hash = (hash ^ bits) * 1099511628211ull;

                sums[ch] += x;
                averages[ch].push (x);
                channelPeaks[ch] = juce::jmax (channelPeaks[ch], std::abs (x));

                if (clips[ch].push (x))
                {
                    ++facts.clippedPlaces;
                    if (firstClip < 0 || pos + i < firstClip)
                        firstClip = pos + i;
                }
            }
        }

        for (auto column = pos * columns / facts.lengthInSamples; column < columns; ++column)
        {
            // Rounded up, so every sample belongs to exactly one column.
            const auto edge = [&] (juce::int64 c) { return (c * facts.lengthInSamples + columns - 1) / columns; };
            const auto from = juce::jmax (edge (column), pos), to = juce::jmin (edge (column + 1), pos + n);
            if (from >= pos + n)
                break;
            for (int ch = 0; from < to && ch < facts.channels; ++ch)
            {
                const auto range = juce::FloatVectorOperations::findMinAndMax (buffer.getReadPointer (ch, (int) (from - pos)), (int) (to - from));
                auto& all = overview[(size_t) column];
                all = started[(size_t) column] ? all.getUnionWith (range) : range;
                started[(size_t) column] = true;
            }
        }

        if (numChannels == 2)
        {
            auto* l = buffer.getReadPointer (0);
            auto* r = buffer.getReadPointer (1);
            for (int i = 0; i < n; ++i)
            {
                const auto d = l[i] - r[i];
                differencePeak = juce::jmax (differencePeak, std::abs (d));
                differenceSquares += (double) d * d;
                sumSquares += (double) l[i] * l[i];
            }
        }
    }

    facts.readable = true;
    facts.audioHash = hash;
    facts.overview = std::move (overview);
    for (size_t ch = 0; ch < numChannels; ++ch)
    {
        facts.peak = juce::jmax (facts.peak, channelPeaks[ch]);
        facts.average = juce::jmax (facts.average, averages[ch].finish());
        facts.dcOffset.push_back (sums[ch] / (double) facts.lengthInSamples);
    }
    if (firstClip >= 0)
        facts.firstClipSeconds = (double) firstClip / facts.sampleRate;

    if (numChannels == 2)
    {
        facts.stereo = StereoKind::wide;
        if (! facts.isSilent())
        {
            // Dither makes otherwise identical sides differ by a few of the smallest steps,
            // so allow a difference that is both tiny and 60 dB below the audio itself.
            const bool same = juce::exactlyEqual (differencePeak, 0.0f)
                              || (differencePeak < silencePeak && differenceSquares < sumSquares * 1.0e-6);
            if (same)                                 facts.stereo = StereoKind::identical;
            else if (channelPeaks[1] < silencePeak)   facts.stereo = StereoKind::leftOnly;
            else if (channelPeaks[0] < silencePeak)   facts.stereo = StereoKind::rightOnly;
        }
    }
    return facts;
}

} // namespace mixprep
