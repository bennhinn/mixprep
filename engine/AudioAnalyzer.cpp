#include "AudioAnalyzer.h"
#include "AudioFile.h"
#include "Levels.h"
#include <cmath>
#include <cstring>

namespace mixprep
{
namespace
{
    constexpr float silencePeak = 1.0e-4f;          // -80 dBFS: leaves room for dither
    constexpr float fullScale   = 0.9999f;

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

    /** Measures one channel in steps of a hundredth of a second. */
    class ActivityMeter
    {
    public:
        ActivityMeter (double rate, juce::int64 length) : samplesInStep (rate * AudioFacts::activityStep)
        {
            steps.resize (samplesInStep >= 1.0 ? (size_t) std::ceil ((double) length / samplesInStep) : 0);
        }
        void push (const float* data, juce::int64 position, int num)
        {
            for (int done = 0; done < num;)
            {
                const auto index = (size_t) ((double) (position + done) / samplesInStep);
                if (index >= steps.size())
                    return;
                const auto end = (juce::int64) std::ceil ((double) (index + 1) * samplesInStep);
                const auto n = (int) juce::jlimit ((juce::int64) 1, (juce::int64) (num - done), end - position - done);
                double sum = 0, squares = 0;
                for (int i = done; i < done + n; ++i)
                {
                    sum += data[i];
                    squares += (double) data[i] * data[i];
                }
                auto& s = steps[index];
                s.sum += sum;
                s.squares += squares;
                s.samples += n;
                done += n;
            }
        }
        /** Adds what is louder here. */
        void addTo (std::vector<juce::uint8>& levels, double offset) const
        {
            levels.resize (steps.size(), 0);
            for (size_t i = 0; i < steps.size(); ++i)
                if (const auto& s = steps[i]; s.samples > 0 && s.squares > 0)
                {
                    const auto power = s.squares / s.samples - 2.0 * offset * s.sum / s.samples + offset * offset;
                    const auto level = power > 0 ? juce::roundToInt ((10.0 * std::log10 (power) + 120.5) * 2.0) : 0;
                    levels[i] = juce::jmax (levels[i], (juce::uint8) juce::jlimit (1, 255, level));     // there is something, however quiet
                }
        }

    private:
        struct Step { double sum = 0, squares = 0; int samples = 0; };
        const double samplesInStep;
        std::vector<Step> steps;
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

    const auto reader = openAudioFile (file, formats);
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
    LevelMeter meter (facts.sampleRate, facts.channels);
    std::vector<ActivityMeter> activity (numChannels, { facts.sampleRate, facts.lengthInSamples });
    double sumSquares = 0, sumSquaresRight = 0, sumProducts = 0, differenceSquares = 0;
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
                channelPeaks[ch] = juce::jmax (channelPeaks[ch], std::abs (x));

                if (clips[ch].push (x))
                {
                    ++facts.clippedPlaces;
                    if (firstClip < 0 || pos + i < firstClip)
                        firstClip = pos + i;
                }
            }
            meter.push ((int) ch, data, n);
            activity[ch].push (data, pos, n);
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
                sumSquaresRight += (double) r[i] * r[i];
                sumProducts += (double) l[i] * r[i];
            }
        }
    }

    facts.readable = true;
    facts.audioHash = hash;
    facts.overview = std::move (overview);
    for (size_t ch = 0; ch < numChannels; ++ch)
    {
        facts.peak = juce::jmax (facts.peak, channelPeaks[ch]);
        facts.dcOffset.push_back (sums[ch] / (double) facts.lengthInSamples);
    }
    meter.finish (facts);
    std::vector<juce::uint8> levels;
    for (size_t ch = 0; ch < numChannels; ++ch)
        activity[ch].addTo (levels, facts.dcOffset[ch]);
    facts.activity = std::make_shared<const std::vector<juce::uint8>> (std::move (levels));
    if (firstClip >= 0)
        facts.firstClipSeconds = (double) firstClip / facts.sampleRate;

    if (numChannels == 2)
    {
        const auto length = (double) facts.lengthInSamples;
        facts.leftPower = juce::jmax (0.0, sumSquares / length - facts.dcOffset[0] * facts.dcOffset[0]);
        facts.rightPower = juce::jmax (0.0, sumSquaresRight / length - facts.dcOffset[1] * facts.dcOffset[1]);
        facts.sharedPower = sumProducts / length - facts.dcOffset[0] * facts.dcOffset[1];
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
