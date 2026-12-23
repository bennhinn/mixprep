#include "PlaybackSource.h"
#include <cmath>

namespace mixprep
{
namespace
{
    constexpr int zeroCrossings = 32, steps = 512;     // steps per zero crossing in the table
}

PlaybackSource::PlaybackSource (std::unique_ptr<juce::AudioFormatReader> r) : reader (std::move (r)) {}

void PlaybackSource::prepareToPlay (int, double sampleRate)
{
    const auto newRatio = sampleRate > 0 ? reader->sampleRate / sampleRate : 1.0;
    if (juce::approximatelyEqual (newRatio, ratio))
        return;
    position = (juce::int64) std::llround ((double) position * ratio / newRatio);
    ratio = newRatio;

    // One half of a sinc with a Kaiser window. When the new rate is lower, it also removes what that rate can't hold.
    cutoff = juce::jmin (1.0, 1.0 / ratio) * 0.96;
    reach = (int) std::ceil (zeroCrossings / cutoff) + 1;
    kernel.resize ((size_t) (zeroCrossings * steps + 2));
    const auto bessel = [] (double x)
    {
        double sum = 1, term = 1;
        for (int k = 1; k < 40; ++k)
            sum += term *= (x / (2.0 * k)) * (x / (2.0 * k));
        return sum;
    };
    for (size_t i = 0; i < kernel.size(); ++i)
    {
        const auto x = (double) i / steps, edge = juce::jmin (1.0, x / zeroCrossings);
        const auto sinc = i == 0 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
        kernel[i] = (float) (sinc * bessel (9.0 * std::sqrt (1.0 - edge * edge)) / bessel (9.0) * cutoff);
    }
}

void PlaybackSource::getNextAudioBlock (const juce::AudioSourceChannelInfo& info)
{
    const bool same = juce::approximatelyEqual (ratio, 1.0);
    const auto from = (double) position * ratio;
    const auto first = same ? position : (juce::int64) std::floor (from) - reach;
    const auto needed = same ? info.numSamples : (int) std::ceil (info.numSamples * ratio) + 2 * reach + 2;

    input.setSize (2, needed, false, false, true);
    input.clear();
    reader->read (&input, 0, needed, first, true, true);
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* data = input.getWritePointer (ch);
        for (int i = 0; i < needed; ++i)
            if (! std::isfinite (data[i]))
                data[i] = 0;
    }

    for (int ch = 0; ch < info.buffer->getNumChannels(); ++ch)
    {
        auto* out = info.buffer->getWritePointer (ch, info.startSample);
        const auto* in = input.getReadPointer (juce::jmin (ch, 1));
        if (same)
            juce::FloatVectorOperations::copy (out, in, info.numSamples);
        else
            convert (out, in, info.numSamples, from - (double) first);
        juce::FloatVectorOperations::clip (out, out, -1.0f, 1.0f, info.numSamples);
    }
    position += info.numSamples;
}

void PlaybackSource::convert (float* out, const float* in, int numSamples, double firstPosition) const
{
    const auto scale = cutoff * steps;
    for (int i = 0; i < numSamples; ++i)
    {
        const auto centre = firstPosition + i * ratio;
        const auto middle = (int) centre;
        double sum = 0;
        for (int j = middle - reach + 1; j <= middle + reach; ++j)
        {
            const auto place = std::abs (centre - j) * scale;
            const auto index = (size_t) place;
            if (index + 1 < kernel.size())
                sum += in[j] * (kernel[index] + (kernel[index + 1] - kernel[index]) * (float) (place - (double) index));
        }
        out[i] = (float) sum;
    }
}

} // namespace mixprep
