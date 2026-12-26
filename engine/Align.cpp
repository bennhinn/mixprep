#include "Align.h"
#include "AudioFile.h"
#include "Buses.h"
#include "Levels.h"
#include "PlaybackSource.h"
#include <atomic>
#include <cmath>
#include <complex>
#include <map>
#include <thread>

namespace mixprep
{
using juce::String;

int mostShiftOf (const StemFile& s)             { return (int) (s.audio.sampleRate * mostShift); }
double shiftSeconds (const StemFile& s)         { return s.audio.sampleRate > 0 ? s.shift / s.audio.sampleRate : 0.0; }

int shiftFrom (const StemFile& s, double seconds)
{
    return std::isfinite (seconds) ? juce::jlimit (-mostShiftOf (s), mostShiftOf (s), (int) std::llround (juce::jlimit (-1.0, 1.0, seconds) * s.audio.sampleRate)) : 0;
}

String millisecondsText (double seconds)        { return String (std::abs (seconds) * 1000.0, 2) + " ms"; }

String shiftText (int samples, double rate)
{
    return rate > 0 ? millisecondsText (samples / rate) + (samples < 0 ? " earlier" : " later") : String();
}

Parts partsInSong (const StemFile& s)
{
    auto parts = s.parts;
    if (s.shift == 0)
        return parts;
    const auto length = s.audio.seconds(), by = shiftSeconds (s);
    // What reaches an end of the file still does, so there is no new edge.
    for (auto& p : parts)
        p = { p.getStart() <= 0 ? 0.0 : juce::jlimit (0.0, length, p.getStart() + by), p.getEnd() >= length ? length : juce::jlimit (0.0, length, p.getEnd() + by) };
    parts.erase (std::remove_if (parts.begin(), parts.end(), [] (auto& p) { return p.isEmpty(); }), parts.end());
    return parts;
}

float lostBy (const StemFile& s, int shift)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const auto num = (int) juce::jmin ((juce::int64) std::abs (shift), s.audio.lengthInSamples);
    const auto reader = num > 0 ? openAudioFile (s.file, formats) : nullptr;
    if (reader == nullptr)
        return 0;
    juce::AudioBuffer<float> lost (juce::jmax (1, (int) reader->numChannels), num);
    return reader->read (lost.getArrayOfWritePointers(), lost.getNumChannels(), shift < 0 ? 0 : reader->lengthInSamples - num, num) ? lost.getMagnitude (0, num) : 0.0f;
}

//==============================================================================
float Likeness::at (double seconds) const
{
    const auto place = seconds * rate + (double) (values.size() / 2);
    if (values.empty() || place < 0 || place > (double) values.size() - 1)
        return 0;
    const auto first = (size_t) place, next = juce::jmin (first + 1, values.size() - 1);
    return values[first] + (values[next] - values[first]) * (float) (place - (double) first);
}

static bool isFlipped (const StemFile& s)       { return s.mix.flipLeft; }

double distanceNow (const Together& t, const StemFile& stays, const StemFile& moves)    { return t.delay + shiftSeconds (moves) - shiftSeconds (stays); }

float fitNow (const Together& t, const StemFile& stays, const StemFile& moves)
{
    return t.likeness.at (shiftSeconds (stays) - shiftSeconds (moves)) * (isFlipped (stays) != isFlipped (moves) ? -1.0f : 1.0f);
}

Together turnedAround (Together t)
{
    std::swap (t.stays, t.moves);
    std::reverse (t.likeness.values.begin(), t.likeness.values.end());
    t.moment = juce::jmax (0.0, t.moment + t.delay);
    t.delay = -t.delay;
    return t;
}

int shiftToFit (const Together& t, const StemFile& stays, const StemFile& moves)        { return shiftFrom (moves, shiftSeconds (stays) - t.delay); }
bool needsFlip (const Together& t, const StemFile& stays, const StemFile& moves)        { return t.flip != (isFlipped (stays) != isFlipped (moves)); }

void flip (StemFile& s)
{
    s.mix.flipLeft = ! s.mix.flipLeft;
    s.mix.flipRight = s.audio.channels == 2 && ! s.mix.flipRight;       // also when only one side was turned around before
}

//==============================================================================
namespace
{
    using Complex = std::complex<float>;

    constexpr double listenRate = 12000.0;          // enough for everything that matters here, which is below 6 kHz
    constexpr int reach = (int) (listenRate * mostShift * 2);
    constexpr int levelStep = 48;                   // 4 ms, for the levels
    constexpr int hop = 240 * levelStep, spectrumSize = 16384, numBins = spectrumSize / 2 + 1;
    static_assert (hop + 2 * reach <= spectrumSize && reach % levelStep == 0);
    constexpr int partsAtOnce = 4;                  // or starting the threads would take longer than what they do
    constexpr int envelopeStep = 4;                 // samples for each value that says where hits start
    constexpr double envelopeRate = listenRate / envelopeStep;

    /** The plain Fourier transform, for sizes that are powers of two. */
    struct Transform
    {
        explicit Transform (int s) : size (s)
        {
            // For each step after the other, so that the loops below go straight through them.
            for (int half = 1; half < size; half *= 2)
                for (int i = 0; i < half; ++i)
                {
                    const auto t = std::polar (1.0, -juce::MathConstants<double>::pi * i / half);
                    turnsReal.push_back ((float) t.real());
                    turnsImaginary.push_back ((float) t.imag());
                }
        }

        void run (std::vector<Complex>& x) const
        {
            const auto n = (size_t) size;
            static thread_local std::vector<float> reals, imaginaries;
            reals.resize (n);
            imaginaries.resize (n);
            for (size_t i = 0, j = 0; i < n; ++i)
            {
                reals[j] = x[i].real();
                imaginaries[j] = x[i].imag();
                auto bit = n >> 1;
                for (; (j & bit) != 0; bit >>= 1)
                    j ^= bit;
                j ^= bit;
            }
            for (size_t half = 1; half < n; half *= 2)
            {
                const auto* turnReal = turnsReal.data() + half - 1;
                const auto* turnImaginary = turnsImaginary.data() + half - 1;
                for (size_t from = 0; from < n; from += 2 * half)
                    step (reals.data() + from, imaginaries.data() + from, reals.data() + from + half, imaginaries.data() + from + half, turnReal, turnImaginary, half);
            }
            for (size_t i = 0; i < n; ++i)
                x[i] = { reals[i], imaginaries[i] };
        }

        const int size;

    private:
        /** On its own and this plain, because then a compiler makes it do four at a time. */
        static void step (float* __restrict aReal, float* __restrict aImaginary, float* __restrict bReal, float* __restrict bImaginary,
                          const float* __restrict turnReal, const float* __restrict turnImaginary, size_t num)
        {
            for (size_t i = 0; i < num; ++i)
            {
                const auto real = turnReal[i] * bReal[i] - turnImaginary[i] * bImaginary[i], imaginary = turnReal[i] * bImaginary[i] + turnImaginary[i] * bReal[i];
                bReal[i] = aReal[i] - real;
                bImaginary[i] = aImaginary[i] - imaginary;
                aReal[i] += real;
                aImaginary[i] += imaginary;
            }
        }

        std::vector<float> turnsReal, turnsImaginary;
    };

    /** How much each pitch counts. Low notes have so much more power that they would drown out the start of a hit. */
    std::vector<float> weights()
    {
        std::vector<float> all;
        for (int k = 0; k < numBins; ++k)
        {
            const auto hz = k * listenRate / spectrumSize;
            const auto low = juce::jlimit (0.0, 1.0, (hz - 20.0) / 20.0), high = juce::jlimit (0.0, 1.0, (5800.0 - hz) / 1200.0);
            all.push_back ((float) (hz / 1000.0 * low * low * high * high));       // of the power, so this is 3 dB for each octave
        }
        return all;
    }

    struct Spectrum
    {
        Spectrum() = default;
        explicit Spectrum (int num)     { setSize ((size_t) num); }
        void setSize (size_t num)       { real.resize (num); imaginary.resize (num); }
        Complex at (size_t k) const     { return { real[k], imaginary[k] }; }
        std::vector<float> real, imaginary;
    };

    /** A short part of a stem, from reach before it to reach after it. */
    struct Heard
    {
        std::vector<float> held;
        std::vector<float> levels;              // the power of every levelStep of those
        Spectrum part, around;                  // the pitches of the part itself, and with what is around it
    };

    /** Both of these at once, two real signals for the price of one. */
    void transformBoth (const Transform& t, std::vector<Complex>& both, Spectrum& real, Spectrum& imaginary)
    {
        t.run (both);
        const auto n = (size_t) t.size;
        real.setSize (n / 2 + 1);
        imaginary.setSize (n / 2 + 1);
        for (size_t k = 0; k <= n / 2; ++k)
        {
            const auto a = both[k], b = both[(n - k) % n];
            real.real[k] = 0.5f * (a.real() + b.real());
            real.imaginary[k] = 0.5f * (a.imag() - b.imag());
            imaginary.real[k] = 0.5f * (a.imag() + b.imag());
            imaginary.imaginary[k] = 0.5f * (b.real() - a.real());
        }
    }

    /** Adds how these two go together, for every pitch. This is most of the work, so it is as plain as Transform::step. */
    void addProducts (float* __restrict sumReal, float* __restrict sumImaginary, const float* __restrict aReal, const float* __restrict aImaginary,
                      const float* __restrict bReal, const float* __restrict bImaginary, size_t num)
    {
        for (size_t k = 0; k < num; ++k)
        {
            sumReal[k] += aReal[k] * bReal[k] + aImaginary[k] * bImaginary[k];
            sumImaginary[k] += aReal[k] * bImaginary[k] - aImaginary[k] * bReal[k];
        }
    }

    void addShared (Spectrum& shared, const Spectrum& part, const Spectrum& around)
    {
        addProducts (shared.real.data(), shared.imaginary.data(), part.real.data(), part.imaginary.data(), around.real.data(), around.imaginary.data(), shared.real.size());
    }

    /** A stem at the rate that is used here, both sides together. */
    struct Listener
    {
        Listener() = default;
        Listener (const StemFile& s, juce::AudioFormatManager& formats)
        {
            auto reader = openAudioFile (s.file, formats);
            if (reader == nullptr || reader->lengthInSamples != s.audio.lengthInSamples)
                return;
            source = std::make_unique<PlaybackSource> (std::move (reader));
            source->prepareToPlay (0, listenRate);
            length = source->getTotalLength();
            heard.resize ((size_t) partsAtOnce);
        }

        void read (Heard& h, juce::int64 start)
        {
            // Some of it was read for the part before it.
            h.held.resize ((size_t) (hop + 2 * reach));
            std::copy (last.begin(), last.end(), h.held.begin());
            const auto keep = last.size();
            const auto num = (int) (h.held.size() - keep);
            const auto from = start - reach + (juce::int64) keep;
            block.setSize (2, num, false, false, true);
            source->setNextReadPosition (from);
            source->getNextAudioBlock ({ &block, 0, num });
            for (int i = 0; i < num; ++i)
            {
                const auto place = from + i;
                h.held[keep + (size_t) i] = place >= 0 && place < length ? 0.5f * (block.getSample (0, i) + block.getSample (1, i)) : 0.0f;
            }
            last.assign (h.held.end() - 2 * reach, h.held.end());

            h.levels.resize (h.held.size() / levelStep);
            for (size_t i = 0; i < h.levels.size(); ++i)
            {
                float sum = 0;
                for (size_t k = i * levelStep; k < (i + 1) * levelStep; ++k)
                    sum += h.held[k] * h.held[k];
                h.levels[i] = sum / (float) levelStep;
            }
        }

        void transform (const Transform& t, Heard& h)
        {
            both.assign ((size_t) spectrumSize, {});
            for (size_t i = 0; i < h.held.size(); ++i)
                both[i] = { i >= (size_t) reach && i < (size_t) (reach + hop) ? h.held[i] : 0.0f, h.held[i] };
            transformBoth (t, both, h.part, h.around);
        }

        /** Where the level jumps up, which is where a hit starts. */
        void followHits (const Heard& h)
        {
            for (size_t i = (size_t) reach; i < (size_t) (reach + hop); i += envelopeStep)
            {
                float sum = 0;
                for (size_t k = i; k < i + envelopeStep; ++k)
                {
                    const auto bright = h.held[k] - 0.9f * h.held[k - 1];
                    sum += bright * bright;
                }
                envelope.push_back (sum);
            }
        }

        std::unique_ptr<PlaybackSource> source;
        juce::int64 length = 0;
        std::vector<Heard> heard;               // the parts that are looked at now
        std::vector<float> last, envelope;
        std::vector<Complex> both;
        juce::AudioBuffer<float> block;
    };

    /** The rises of the level, so that both how loud and which way up a stem is don't matter. */
    struct Rises
    {
        std::vector<float> all;     // every hit counts the same
        std::vector<float> own;     // loud ones count for more: those are what the microphone is there for, not what spills into it
    };

    Rises risesOf (const std::vector<float>& envelope)
    {
        const auto n = envelope.size();
        std::vector<float> smooth (n, 0.0f), out (n, 0.0f), loudOnes (n, 0.0f);
        const auto soften = [n] (const std::vector<float>& from, std::vector<float>& to)
        {
            static constexpr float shape[] = { 0.1f, 0.24f, 0.32f, 0.24f, 0.1f };
            for (size_t i = 2; i + 2 < n; ++i)
                to[i] = shape[0] * from[i - 2] + shape[1] * from[i - 1] + shape[2] * from[i] + shape[3] * from[i + 1] + shape[4] * from[i + 2];
        };
        soften (envelope, smooth);
        if (n < 16)
            return { out, loudOnes };
        auto sorted = smooth;
        const auto loud = sorted.begin() + (std::ptrdiff_t) (n * 98 / 100);
        std::nth_element (sorted.begin(), loud, sorted.end());
        const auto floor = *loud * 0.001f + 1.0e-12f;
        const auto top = *loud + 1.0e-12f;
        std::vector<float> rises (n, 0.0f), weighted (n, 0.0f);
        for (size_t i = 3; i + 3 < n; ++i)
        {
            rises[i] = juce::jmax (0.0f, std::log10 ((smooth[i + 3] + floor) / (smooth[i - 3] + floor)));
            weighted[i] = rises[i] * juce::jmin (1.0f, smooth[i + 3] / top);
        }
        soften (rises, out);
        soften (weighted, loudOnes);
        for (auto* list : { &out, &loudOnes })
        {
            double sum = 0;
            for (auto v : *list)
                sum += v;
            for (auto& v : *list)
                v -= (float) (sum / (double) n);
        }
        return { out, loudOnes };
    }

    struct Pair
    {
        size_t first, second;
        Spectrum shared { numBins };        // of all parts
        float bestHit = 0;
        double moment = 0;
        Likeness likeness {};
        float peak = 0;             // the strongest value within reach of sound, with its sign
        double peakAt = 0;

        /** Looks for a hit that both have, with as little as possible before it. */
        void lookForHit (const Heard& a, const Heard& b, juce::int64 start)
        {
            constexpr size_t after = (size_t) (farthest * listenRate + levelStep - 1) / levelStep;
            for (size_t i = reach / levelStep; i < (size_t) (reach + hop) / levelStep; ++i)
            {
                const auto now = a.levels[i];
                if (now <= bestHit)
                    continue;
                const auto rise = [i] (const Heard& h, float level) { return level - 2.0f * (h.levels[i - 4] + h.levels[i - 3] + h.levels[i - 2] + h.levels[i - 1]); };
                float other = 0;
                for (size_t k = i; k < i + after; ++k)
                    other = juce::jmax (other, b.levels[k]);
                const auto score = juce::jmin (rise (a, now), now * juce::jlimit (0.0f, 1.0f, rise (b, other) / juce::jmax (1.0e-12f, other)));
                if (score > bestHit)
                {
                    bestHit = score;
                    // The first sample that is part of it.
                    const int here = (int) i * levelStep;
                    float most = 0;
                    for (int k = here - levelStep; k < here + levelStep; ++k)
                        most = juce::jmax (most, std::abs (a.held[(size_t) k]));
                    int onset = here - levelStep;
                    while (onset < here + levelStep && std::abs (a.held[(size_t) onset]) < 0.15f * most)
                        ++onset;
                    moment = (double) (start + onset - reach) / listenRate;
                }
            }
        }

        /** From all that was added up, for all values between the samples. The powers are of the two stems on their own. */
        void finish (const std::vector<float>& weight, const Transform& large, double powerA, double powerB)
        {
            const auto finer = large.size / spectrumSize;
            peak = 0;
            peakAt = 0;
            // Zeros above what is known give the values between the samples.
            std::vector<Complex> spectrum ((size_t) large.size);
            for (size_t k = 1; k < (size_t) numBins; ++k)
                spectrum[(size_t) large.size - k] = shared.at (k) * weight[k];      // the other way around, so that this transform goes back
            large.run (spectrum);
            likeness.rate = listenRate * finer;
            const auto most = reach * finer;
            const auto scale = powerA > 0 && powerB > 0 ? 1.0 / std::sqrt (powerA * powerB) : 0.0;
            likeness.values.resize ((size_t) (2 * most + 1));
            for (int lag = -most; lag <= most; ++lag)
            {
                const auto at = (size_t) ((lag + large.size) % large.size);
                likeness.values[(size_t) (lag + most)] = (float) juce::jlimit (-1.0, 1.0, 2.0 * spectrum[at].real() * scale);
            }
            const auto within = (int) (farthest * likeness.rate);
            for (int lag = -within; lag <= within; ++lag)
                // Nearly as good and much nearer is more likely to be right.
                if (const auto v = likeness.values[(size_t) (lag + most)]; std::abs (v) * (1.0f - 0.1f * (float) std::abs (lag) / (float) within) > std::abs (peak))
                {
                    peak = v * (1.0f - 0.1f * (float) std::abs (lag) / (float) within);
                    peakAt = lag / likeness.rate;
                }
            peak = likeness.at (peakAt);
        }

        /** What is known about the delay between them. The arrival is when the hits of the one that stays reach the other. */
        Together decide (double arrival) const
        {
            Together t;
            t.likeness = likeness;
            t.moment = moment;
            t.clear = std::abs (peak) >= clearly;
            t.delay = peakAt;
            t.flip = peak < 0;
            if (! t.clear)
            {
                // Then the hits say more or less where it is, and the likeness says the rest.
                double best = -1;
                for (int i = -300; i <= 300; ++i)
                {
                    const auto d = arrival + i * 0.00001;
                    const auto v = likeness.at (d);
                    const auto off = (d - arrival) / 0.0012;
                    if (const auto score = std::abs (v) * std::exp (-0.5 * off * off); score > best)
                    {
                        best = score;
                        t.delay = d;
                        t.flip = v < -0.15f;        // less than that can be chance
                    }
                }
            }
            return t;
        }

        static constexpr float clearly = 0.35f;
    };

    /** Runs this for every number up to that, on a few threads. */
    template <typename Fn>
    void spread (size_t num, int threads, Fn&& fn)
    {
        std::atomic<size_t> next { 0 };
        const auto work = [&]
        {
            for (auto i = next++; i < num; i = next++)
                fn (i);
        };
        std::vector<std::thread> helpers;
        for (int t = (int) juce::jmin (num, (size_t) juce::jlimit (1, 8, threads)); --t > 0;)
            helpers.emplace_back (work);
        work();
        for (auto& h : helpers)
            h.join();
    }

    using FromTo = std::pair<size_t, size_t>;           // two stems
    struct Arrival { double delay = 0, sure = 0; };     // sure: 0 to 1
    /** When the loud hits of one stem reach another one, in seconds, for all of these. */
    std::map<FromTo, Arrival> arrivalsOf (const std::vector<Rises>& hits, const std::vector<FromTo>& wanted, int threads)
    {
        constexpr int most = (int) (farthest * envelopeRate), size = 2048, step = 1792;
        static_assert (step + 2 * most <= size);
        const Transform transform (size);
        std::vector<char> used (hits.size(), 0);
        size_t length = 0;
        for (auto& [from, to] : wanted)
        {
            used[from] = used[to] = 1;
            length = juce::jmax (length, hits[from].own.size(), hits[to].all.size());
        }

        // Always as many, so the numbers don't depend on the computer.
        constexpr size_t numShares = 4;
        using Spectra = std::vector<Spectrum>;
        std::vector<Spectra> shared (numShares, Spectra (wanted.size(), Spectrum (size / 2 + 1)));
        const auto numSteps = (length + step - 1) / step;
        spread (numShares, threads, [&] (size_t share)
        {
            Spectra part (hits.size()), around (hits.size());
            std::vector<Complex> both;
            for (size_t n = numSteps * share / numShares; n < numSteps * (share + 1) / numShares; ++n)
            {
                for (size_t i = 0; i < hits.size(); ++i)
                {
                    if (! used[i])
                        continue;
                    both.assign ((size_t) size, {});
                    for (int k = 0; k < step + 2 * most; ++k)
                        if (const auto at = (std::ptrdiff_t) (n * (size_t) step) + k - most; at >= 0 && at < (std::ptrdiff_t) hits[i].all.size())
                            both[(size_t) k] = { k >= most && k < most + step ? hits[i].own[(size_t) at] : 0.0f, hits[i].all[(size_t) at] };
                    transformBoth (transform, both, part[i], around[i]);
                }
                for (size_t w = 0; w < wanted.size(); ++w)
                    addShared (shared[share][w], part[wanted[w].first], around[wanted[w].second]);
            }
        });

        const auto powerOf = [] (const std::vector<float>& values)
        {
            double sum = 0;
            for (auto v : values)
                sum += (double) v * v;
            return sum;
        };
        std::map<FromTo, Arrival> all;
        for (size_t w = 0; w < wanted.size(); ++w)
        {
            // Back from pitches to time.
            std::vector<Complex> x ((size_t) size);
            for (size_t k = 0; k <= (size_t) size / 2; ++k)
            {
                Complex sum {};
                for (auto& s : shared)
                    sum += s[w].at (k);
                x[((size_t) size - k) % (size_t) size] = sum;
                x[k] = k == 0 ? sum : std::conj (sum);
            }
            transform.run (x);
            const auto at = [&] (int lag) { return x[(size_t) ((lag + size) % size)].real() / (float) size; };
            int best = -most;
            for (int lag = -most; lag <= most; ++lag)
                if (at (lag) > at (best))
                    best = lag;
            const auto power = std::sqrt (powerOf (hits[wanted[w].first].own) * powerOf (hits[wanted[w].second].all));
            all[wanted[w]] = { (double) best / envelopeRate, power > 0 ? at (best) / power : 0.0 };
        }
        return all;
    }

    juce::StringArray wordsOf (const StemFile& s)
    {
        auto words = juce::StringArray::fromTokens (s.name.cleanName.toLowerCase(), " -_.()", {});
        words.removeEmptyStrings();
        return words;
    }

    /** A microphone for more than one thing, or for the room. */
    bool isDistant (const StemFile& s)
    {
        static const juce::StringArray signs { "overhead", "overheads", "oh", "ohs", "room", "rooms", "amb", "ambience", "ambient", "far", "hall", "mono", "crush", "kit", "mid", "decca", "audience", "crowd" };
        const auto words = wordsOf (s);
        return std::any_of (words.begin(), words.end(), [] (auto& w) { return signs.contains (w.trimCharactersAtEnd ("0123456789")) || signs.contains (w); });
    }

    struct Compared
    {
        std::vector<Pair> pairs;
        std::vector<Rises> hits;                    // of each stem
    };

    /** All pairs of these stems. Nothing when it was stopped. */
    std::optional<Compared> compare (const std::vector<const StemFile*>& stems, const Searching& how)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const auto stopped = [&] { return how.shouldStop && how.shouldStop(); };
        const auto threads = [&] { return how.numThreads ? how.numThreads() : (int) std::thread::hardware_concurrency(); };
        std::vector<Listener> all;
        juce::int64 length = 0;
        for (auto* s : stems)
        {
            if (stopped())
                return {};
            all.emplace_back (*s, formats);
            length = juce::jmax (length, all.back().length);
        }
        const auto n = all.size();
        Compared result;
        for (size_t i = 0; i < n; ++i)
            for (size_t k = i + 1; k < n; ++k)
                if (all[i].source != nullptr && all[k].source != nullptr)
                    result.pairs.push_back ({ i, k });

        const Transform transform (spectrumSize), quick (spectrumSize * 2), large (spectrumSize * 8);
        const auto weight = weights();
        std::vector<std::vector<double>> own (n, std::vector<double> ((size_t) numBins, 0.0));      // how much of each pitch there is
        for (juce::int64 start = 0; start < length; start += hop * partsAtOnce)
        {
            if (stopped())
                return {};
            const auto parts = (size_t) juce::jmin ((juce::int64) partsAtOnce, (length - start + hop - 1) / hop);
            spread (n, threads(), [&] (size_t i)
            {
                auto& l = all[i];
                if (l.source == nullptr)
                    return;
                for (size_t p = 0; p < parts; ++p)
                {
                    auto& h = l.heard[p];
                    l.read (h, start + (juce::int64) p * hop);
                    l.transform (transform, h);
                    l.followHits (h);
                    for (size_t k = 0; k < (size_t) numBins; ++k)
                        own[i][k] += (double) (h.part.real[k] * h.around.real[k] + h.part.imaginary[k] * h.around.imaginary[k]);
                }
            });
            spread (result.pairs.size(), threads(), [&] (size_t i)
            {
                auto& pair = result.pairs[i];
                for (size_t p = 0; p < parts; ++p)
                {
                    const auto &a = all[pair.first].heard[p], &b = all[pair.second].heard[p];
                    addShared (pair.shared, a.part, b.around);
                    pair.lookForHit (a, b, start + (juce::int64) p * hop);
                }
            });
            if (how.onProgress)
                how.onProgress ((double) juce::jmin (length, start + hop * partsAtOnce) / (double) juce::jmax ((juce::int64) 1, length));
        }

        std::vector<double> powers (n, 0.0);
        for (size_t i = 0; i < n; ++i)
            for (size_t k = 1; k < (size_t) numBins; ++k)
                powers[i] += 2.0 * own[i][k] * weight[k];
        spread (result.pairs.size(), threads(), [&] (size_t i)
        {
            auto& p = result.pairs[i];
            p.finish (weight, quick, powers[p.first], powers[p.second]);
            // Most stems have nothing to do with each other.
            if (std::abs (p.peak) > 0.1f || n == 2 || isDistant (*stems[p.first]) != isDistant (*stems[p.second]))
                p.finish (weight, large, powers[p.first], powers[p.second]);
            p.shared = {};
        });
        result.hits.resize (n);
        spread (n, threads(), [&] (size_t i)
        {
            result.hits[i] = risesOf (all[i].envelope);
            all[i] = {};
        });
        return result;
    }

    /** Two sides of one thing, which are meant to be different. */
    bool areTwoSides (const StemFile& a, const StemFile& b)
    {
        static const juce::StringArray sides { "l", "r", "left", "right", "lt", "rt", "hi", "lo" };
        auto x = wordsOf (a), y = wordsOf (b);
        for (int i = x.size(); --i >= 0;)
            if (y.contains (x[i]))
            {
                y.remove (y.indexOf (x[i]));
                x.remove (i);
            }
        return x.size() == 1 && y.size() == 1 && sides.contains (x[0]) && sides.contains (y[0]);
    }

    /** Of the same instrument, so it is very likely that they were recorded together when they are alike. */
    bool areOneInstrument (const StemFile& a, const StemFile& b)
    {
        const auto x = instrumentOf (a, Genre::pop), y = instrumentOf (b, Genre::pop);
        return x.id == y.id && x.id != "other" && wordsOf (a)[0] == wordsOf (b)[0];
    }
}

std::vector<Together> findTogether (const Session& session, const Searching& how)
{
    // Only stems of one kind can have recorded the same thing. Unsorted ones are left alone.
    std::vector<std::vector<const StemFile*>> kinds;
    size_t total = 0;
    for (auto& group : session.usualGroups)
    {
        std::vector<const StemFile*> stems;
        for (auto& s : session.files)
            if (soundOf (s) == group && s.audio.readable && ! s.audio.isSilent())
                stems.push_back (&s);
        if (stems.size() > 1)
        {
            total += stems.size();
            kinds.push_back (std::move (stems));
        }
    }

    std::vector<Together> found;
    size_t done = 0;
    for (auto& stems : kinds)
    {
        auto part = how;
        if (how.onProgress)
            part.onProgress = [&] (double p) { how.onProgress (((double) done + p * (double) stems.size()) / (double) total); };
        const auto compared = compare (stems, part);
        if (! compared)
            return {};
        done += stems.size();

        // The strongest first, and every stem only once.
        auto pairs = compared->pairs;
        std::vector<int> role (stems.size(), 0);        // 1 = others line up with it, 2 = it lines up with another
        /** The arrival is at the second of the pair, whichever of them stays. */
        const auto add = [&] (const Pair& p, size_t first, double arrival, bool distant)
        {
            const bool turned = first == p.second;
            const auto second = turned ? p.first : p.second;
            auto t = p.decide (arrival);
            t.stays = stems[p.first]->relativePath;
            t.moves = stems[p.second]->relativePath;
            t.distant = distant;
            role[first] = 1;
            role[second] = 2;
            found.push_back (turned ? turnedAround (std::move (t)) : std::move (t));
        };
        const auto isAlike = [&] (const Pair& p)
        {
            const auto &a = *stems[p.first], &b = *stems[p.second];
            return ! isDistant (a) && ! isDistant (b) && ! areTwoSides (a, b) && std::abs (p.peak) >= (areOneInstrument (a, b) ? 0.2f : 0.4f);
        };
        std::vector<FromTo> wanted;
        for (auto& p : pairs)
        {
            const bool first = isDistant (*stems[p.first]), second = isDistant (*stems[p.second]);
            if (! first && (second || isAlike (p)))
                wanted.push_back ({ p.first, p.second });
            if (! second && (first || isAlike (p)))
                wanted.push_back ({ p.second, p.first });
        }
        const auto arrivals = arrivalsOf (compared->hits, wanted, how.numThreads ? how.numThreads() : (int) std::thread::hardware_concurrency());
        const auto from = [&] (size_t stem, size_t to) { return arrivals.at ({ stem, to }); };

        std::stable_sort (pairs.begin(), pairs.end(), [] (auto& a, auto& b) { return std::abs (a.peak) > std::abs (b.peak); });
        for (auto& p : pairs)
        {
            if (role[p.first] == 2 || role[p.second] == 2 || (role[p.first] == 1 && role[p.second] == 1) || ! isAlike (p))
                continue;
            const auto there = from (p.first, p.second), back = from (p.second, p.first);
            const auto arrival = there.sure >= back.sure ? there.delay : -back.delay;
            // What gets the sound first stays, unless something lines up with the other one already.
            const bool turned = role[p.first] == role[p.second] ? p.decide (arrival).delay < 0 : role[p.second] == 1;
            add (p, turned ? p.second : p.first, arrival, false);
        }

        // What is further away hears more than one of them. It goes with the one whose hits it hears best.
        for (size_t i = 0; i < stems.size(); ++i)
        {
            if (! isDistant (*stems[i]))
                continue;
            const Pair* best = nullptr;
            Arrival arrival;
            for (auto& p : pairs)
                if (const auto other = p.first == i ? p.second : p.first; (p.first == i || p.second == i) && role[other] != 2 && ! isDistant (*stems[other]))
                    if (const auto heard = from (other, i); heard.sure > juce::jmax (0.12, arrival.sure) && heard.delay >= 0.001)
                    {
                        best = &p;
                        arrival = heard;
                    }
            if (best != nullptr)
                add (*best, best->first == i ? best->second : best->first, best->first == i ? -arrival.delay : arrival.delay, true);
        }
    }
    std::stable_sort (found.begin(), found.end(), [] (auto& a, auto& b) { return ! a.distant && b.distant; });
    return found;
}

std::optional<Together> compareStems (const StemFile& stays, const StemFile& moves, const std::function<bool()>& shouldStop)
{
    if (! stays.audio.readable || ! moves.audio.readable || stays.audio.isSilent() || moves.audio.isSilent())
        return {};
    Searching how;
    how.shouldStop = shouldStop;
    how.numThreads = [] { return 2; };
    const auto compared = compare ({ &stays, &moves }, how);
    if (! compared || compared->pairs.empty())
        return {};
    auto t = compared->pairs.front().decide (arrivalsOf (compared->hits, { { 0, 1 } }, 2).at ({ 0, 1 }).delay);
    t.stays = stays.relativePath;
    t.moves = moves.relativePath;
    t.distant = isDistant (stays) != isDistant (moves);
    return t;
}

//==============================================================================
Tempo legalTempo (Tempo t)
{
    if (! std::isfinite (t.bpm) || t.bpm < slowestTempo || t.bpm > fastestTempo)
        t.bpm = 0;
    if (t.beats < 1 || t.beats > 16 || (t.unit != 2 && t.unit != 4 && t.unit != 8 && t.unit != 16))
        t.beats = t.unit = 4;
    return t;
}

String tempoText (double bpm)
{
    auto text = String (bpm, 2);
    return text.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
}

double tempoFromTaps (const std::vector<double>& taps)
{
    if (taps.size() < 4)
        return 0;
    // The line that fits all taps best, so that one that is a little off hardly matters.
    const auto n = (double) taps.size();
    double sumI = 0, sumT = 0, sumIT = 0, sumII = 0;
    for (size_t i = 0; i < taps.size(); ++i)
    {
        sumI += (double) i;
        sumT += taps[i];
        sumIT += (double) i * taps[i];
        sumII += (double) i * (double) i;
    }
    const auto beat = (n * sumIT - sumI * sumT) / (n * sumII - sumI * sumI);
    if (beat <= 0)
        return 0;
    // Nobody taps better than to a tenth; most songs have a whole number.
    const auto bpm = 60.0 / beat, whole = std::round (bpm);
    return legalTempo ({ std::abs (bpm - whole) < 0.35 ? whole : std::round (bpm * 10.0) / 10.0, 4, 4 }).bpm;
}

std::vector<GridLine> gridFor (juce::Range<double> seen, double pixels, const Tempo* tempo)
{
    std::vector<GridLine> lines;
    if (seen.isEmpty() || pixels < 1)
        return lines;
    constexpr double nearest = 11.0, words = 72.0;          // pixels between lines, and between numbers
    const auto perSecond = pixels / seen.getLength();

    if (tempo != nullptr && tempo->isKnown())
    {
        // A beat is a quarter for the tempo, whatever the bar counts in.
        const auto step = 60.0 / tempo->bpm * 4.0 / tempo->unit, bar = step * tempo->beats;
        int bars = 1, parts = 1;                            // bars between lines, or parts of a count
        while (bar * bars * perSecond < nearest)
            bars *= 2;
        const bool counts = step * perSecond >= nearest;
        while (counts && parts < 32 && step / (parts * 2) * perSecond >= nearest * 1.5)
            parts *= 2;
        const auto between = ! counts ? bar * bars : step / parts;
        int every = bars;
        while (bar * every * perSecond < words)
            every *= 2;
        const bool numberCounts = counts && step * perSecond >= words;
        for (auto i = (juce::int64) std::ceil (seen.getStart() / between - 1.0e-6); (double) i * between <= seen.getEnd() + 1.0e-9; ++i)
        {
            GridLine l { (double) i * between, 0, {} };
            const auto inCounts = counts ? i : i * bars * tempo->beats;             // counts, or parts of them
            const auto perCount = (juce::int64) (counts ? parts : 1);
            const bool isCount = inCounts % perCount == 0;
            const auto count = inCounts / perCount;
            const auto number = count / tempo->beats + 1;
            const bool isBar = isCount && count % tempo->beats == 0;
            l.level = isBar ? ((number - 1) % every == 0 ? 0 : 1) : isCount ? (counts && parts > 1 ? 1 : 2) : 2;
            if (isBar && (number - 1) % every == 0)
                l.text = String (number);
            else if (isCount && ! isBar && numberCounts)
                l.text = String (number) + "." + String (count % tempo->beats + 1);
            lines.push_back (std::move (l));
        }
        return lines;
    }

    // Steps of 1, 2 and 5, and above a second what a clock has.
    static constexpr double steps[] = { 0.00001, 0.00002, 0.00005, 0.0001, 0.0002, 0.0005, 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5,
                                        1, 2, 5, 10, 30, 60, 120, 300, 600, 1800, 3600 };
    const auto* fine = std::begin (steps);
    while (fine + 1 != std::end (steps) && *fine * perSecond < nearest)
        ++fine;
    const auto isWhole = [fine] (double bold) { return std::abs (bold / *fine - std::round (bold / *fine)) < 1.0e-6; };
    const auto* bold = fine;
    while (bold + 1 != std::end (steps) && (*bold * perSecond < words || ! isWhole (*bold)))
        ++bold;
    const auto every = (juce::int64) std::llround (*bold / *fine);
    const int decimals = *bold >= 0.999 ? 0 : *bold >= 0.0999 ? 1 : *bold >= 0.00999 ? 2 : *bold >= 0.000999 ? 3 : *bold >= 0.0000999 ? 4 : 5;
    for (auto i = (juce::int64) std::ceil (seen.getStart() / *fine - 1.0e-6); (double) i * *fine <= seen.getEnd() + *fine * 1.0e-6; ++i)
    {
        GridLine l { (double) i * *fine, 2, {} };
        if (i % every == 0)
        {
            const auto minutes = (int) (l.seconds / 60.0 + 1.0e-9);
            const auto rest = juce::jmax (0.0, l.seconds - minutes * 60.0);
            l.level = 0;
            l.text = String (minutes) + ":" + (decimals > 0 ? String (rest, decimals) : String (juce::roundToInt (rest))).paddedLeft ('0', decimals > 0 ? decimals + 3 : 2);
        }
        lines.push_back (std::move (l));
    }
    return lines;
}

} // namespace mixprep
