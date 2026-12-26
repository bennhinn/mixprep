#include "PlaybackSource.h"
#include "AudioFile.h"
#include <cmath>
#include <map>
#include <numeric>

#if defined (__SSE__) || defined (_M_X64)
 #include <xmmintrin.h>
 #define MIXPREP_SSE 1
#endif

namespace mixprep
{
namespace
{
    constexpr int zeroCrossings = 32;

    float multiplyAndAdd (const float* a, const float* b, int num)      // num is a multiple of 4
    {
       #if MIXPREP_SSE
        auto sum = _mm_setzero_ps();
        for (int i = 0; i < num; i += 4)
            sum = _mm_add_ps (sum, _mm_mul_ps (_mm_loadu_ps (a + i), _mm_loadu_ps (b + i)));
        alignas (16) float parts[4];
        _mm_store_ps (parts, sum);
        return parts[0] + parts[1] + parts[2] + parts[3];
       #else
        float parts[4] {};
        for (int i = 0; i < num; i += 4)
            for (int k = 0; k < 4; ++k)
                parts[k] += a[i + k] * b[i + k];
        return parts[0] + parts[1] + parts[2] + parts[3];
       #endif
    }

    double bessel (double x)
    {
        double sum = 1, term = 1;
        for (int k = 1; k < 40; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    }

    std::shared_ptr<const RateConverter> make (double from, double to)
    {
        auto c = std::make_shared<RateConverter>();
        c->ratio = from / to;
        const auto in = (juce::int64) std::llround (from), out = (juce::int64) std::llround (to);
        const auto common = std::gcd (in, out);
        c->exact = juce::approximatelyEqual (from, (double) in) && juce::approximatelyEqual (to, (double) out) && out / common <= 4096;
        c->phases = c->exact ? (int) (out / common) : 2048;
        c->step = c->exact ? in / common : 0;

        // A sinc with a Kaiser window. When the new rate is lower, it also removes what that rate can't hold.
        const auto cutoff = juce::jmin (1.0, to / from) * 0.96;
        c->reach = ((int) std::ceil (zeroCrossings / cutoff) + 2) / 2 * 2;
        const auto edge = bessel (9.0);
        c->factors.resize ((size_t) c->phases * (size_t) c->reach * 2);
        for (int phase = 0; phase < c->phases; ++phase)
        {
            auto* f = c->factors.data() + (size_t) phase * (size_t) c->reach * 2;
            double sum = 0;
            for (int k = 0; k < 2 * c->reach; ++k)
            {
                const auto x = std::abs ((double) phase / c->phases + c->reach - 1 - k) * cutoff;
                const auto angle = juce::MathConstants<double>::pi * x, w = x / zeroCrossings;
                const auto value = w >= 1.0 ? 0.0 : (x < 1.0e-9 ? 1.0 : std::sin (angle) / angle) * bessel (9.0 * std::sqrt (1.0 - w * w)) / edge;
                f[k] = (float) value;
                sum += value;
            }
            for (int k = 0; k < 2 * c->reach; ++k)
                f[k] = (float) (f[k] / sum);
        }
        return c;
    }
}

std::shared_ptr<const RateConverter> RateConverter::get (double from, double to)
{
    static juce::CriticalSection lock;
    static std::map<std::pair<double, double>, std::weak_ptr<const RateConverter>> known;
    const juce::ScopedLock sl (lock);
    auto& entry = known[{ from, to }];
    auto converter = entry.lock();
    if (converter == nullptr)
        entry = converter = make (from, to);
    return converter;
}

juce::int64 RateConverter::place (juce::int64 n, int& phase) const
{
    if (exact)
    {
        const auto total = n * step;
        const auto whole = total >= 0 ? total / phases : -((-total + phases - 1) / phases);
        phase = (int) (total - whole * phases);
        return whole;
    }
    const auto position = (double) n * ratio;
    auto whole = (juce::int64) std::floor (position);
    phase = juce::roundToInt ((position - (double) whole) * phases);
    if (phase == phases)
    {
        phase = 0;
        ++whole;
    }
    return whole;
}

//==============================================================================
PlaybackSource::PlaybackSource (std::unique_ptr<juce::AudioFormatReader> r) : reader (std::move (r)) {}

void PlaybackSource::prepareToPlay (int, double sampleRate)
{
    converter = sampleRate <= 0 || juce::approximatelyEqual (sampleRate, reader->sampleRate) ? nullptr
                                                                                             : RateConverter::get (reader->sampleRate, sampleRate);
}

juce::int64 PlaybackSource::getTotalLength() const
{
    return converter == nullptr ? reader->lengthInSamples : (juce::int64) std::ceil ((double) reader->lengthInSamples / converter->ratio);
}

void PlaybackSource::getNextAudioBlock (const juce::AudioSourceChannelInfo& info)
{
    const auto n = info.numSamples;
    if (n <= 0)
        return;
    auto first = position;
    auto needed = n;
    int phase = 0;
    if (converter != nullptr)
    {
        first = converter->place (position, phase) - converter->reach + 1;
        needed = (int) (converter->place (position + n - 1, phase) + converter->reach - first) + 1;
    }

    const auto channels = juce::jmin (2, (int) reader->numChannels);
    input.setSize (channels, needed, false, false, true);
    input.clear();
    expectToRead (*reader, needed);
    reader->read (&input, 0, needed, first - shift, true, true);

    for (int ch = 0; ch < channels; ++ch)
    {
        auto* in = input.getWritePointer (ch);
        for (int i = 0; i < needed; ++i)
            in[i] = std::isfinite (in[i]) ? juce::jlimit (-loudest, loudest, in[i]) : 0.0f;

        if (ch >= info.buffer->getNumChannels())
            break;
        auto* out = info.buffer->getWritePointer (ch, info.startSample);
        if (converter == nullptr)
            juce::FloatVectorOperations::copy (out, in, n);
        else
            for (int i = 0; i < n; ++i)
            {
                const auto start = (int) (converter->place (position + i, phase) - converter->reach + 1 - first);
                out[i] = multiplyAndAdd (in + start, converter->factors.data() + (size_t) phase * (size_t) converter->reach * 2, converter->reach * 2);
            }
    }
    for (int ch = channels; ch < info.buffer->getNumChannels(); ++ch)
        info.buffer->copyFrom (ch, info.startSample, *info.buffer, channels - 1, info.startSample, n);
    position += n;
}

} // namespace mixprep
