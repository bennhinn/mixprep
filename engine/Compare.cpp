#include "Compare.h"
#include "Align.h"
#include "Buses.h"
#include "AudioFile.h"
#include "Cuts.h"
#include "PlaybackSource.h"
#include <atomic>
#include <cmath>
#include <complex>
#include <cstring>
#include <thread>

#if defined (__SSE__) || defined (_M_X64)
 #include <xmmintrin.h>
 #define MIXPREP_SSE 1
#endif

namespace mixprep
{

const std::array<Range, numRanges>& ranges()
{
    static const std::array<Range, numRanges> all { { { "Low end",    "below 120 Hz",       20,   120 },
                                                      { "Low mids",   "120 to 500 Hz",      120,  500 },
                                                      { "Mids",       "500 Hz to 2 kHz",    500,  2000 },
                                                      { "High mids",  "2 to 6 kHz",         2000, 6000 },
                                                      { "Highs",      "above 6 kHz",        6000, 20000 } } };
    return all;
}

Power Power::through (const SideGains& g) const
{
    // left' = a left + c right, right' = b right + d left
    const auto a = g.left, b = g.right, c = g.leftFromRight, d = g.rightFromLeft;
    return { a * a * left + c * c * right + 2 * a * c * shared,
             b * b * right + d * d * left + 2 * b * d * shared,
             (a * b + c * d) * shared + a * d * left + b * c * right };
}

namespace
{
    double decibels (double power)      { return 10.0 * std::log10 (juce::jmax (1.0e-20, power)); }

    /** How much more or less the ear hears of a pitch. The two filters of ITU-R BS.1770. */
    double weightAt (double hz)
    {
        struct Filter { double b0, b1, b2, a1, a2; };
        static constexpr Filter filters[] = { { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 },
                                              { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 } };
        const auto z = std::polar (1.0, -juce::MathConstants<double>::twoPi * juce::jmin (hz, 23000.0) / 48000.0);
        double power = 1;
        for (auto& f : filters)
            power *= std::norm ((f.b0 + z * (f.b1 + z * f.b2)) / (1.0 + z * (f.a1 + z * f.a2)));
        return power;
    }

    /** The Fourier transform and everything that only depends on the sample rate; shared by all meters. */
    struct Spectrum
    {
        explicit Spectrum (double rate) : size (rate <= 50000.0 ? 4096 : rate <= 100000.0 ? 8192 : 16384)
        {
            const auto n = (size_t) size;
            window.resize (n);
            for (size_t i = 0; i < n; ++i)      // the squares of two that overlap by half add up to 1
                window[i] = (float) std::sin (juce::MathConstants<double>::pi * ((double) i + 0.5) / size);
            // The factors of every stage lie next to each other, so they can be used four at a time.
            for (int half = 1; half < size; half *= 2)
                for (int i = 0; i < half; ++i)
                {
                    const auto angle = -juce::MathConstants<double>::pi * i / half;
                    turnReal.push_back ((float) std::cos (angle));
                    turnImag.push_back ((float) std::sin (angle));
                }
            order.resize (n);
            for (size_t i = 0, j = 0; i < n; ++i)
            {
                order[i] = (int) j;
                auto bit = n >> 1;
                for (; bit > 0 && (j & bit) != 0; bit >>= 1)
                    j ^= bit;
                j ^= bit;
            }
            for (int k = 0; k < size / 2; ++k)
            {
                const auto hz = k * rate / size;
                weights.push_back ((float) weightAt (hz));
            }
            for (auto& r : ranges())
                first.push_back (juce::jlimit (1, size / 2, (int) std::ceil (r.from * size / rate)));
            first.push_back (juce::jlimit (1, size / 2, (int) std::ceil (ranges().back().to * size / rate)));
        }

        static std::shared_ptr<const Spectrum> get (double rate)
        {
            static juce::CriticalSection lock;
            static std::map<int, std::weak_ptr<const Spectrum>> known;
            const juce::ScopedLock sl (lock);
            auto& entry = known[juce::roundToInt (rate)];
            auto s = entry.lock();
            if (s == nullptr)
                entry = s = std::make_shared<const Spectrum> (rate);
            return s;
        }

        /** How much of the window's power is before this sample of it. */
        double shareBefore (juce::int64 sample) const
        {
            const auto x = juce::jlimit (0.0, 1.0, (double) sample / size);
            return x - std::sin (juce::MathConstants<double>::twoPi * x) / juce::MathConstants<double>::twoPi;
        }

        /** Real and imaginary parts, already in the shuffled order. */
        void transform (float* real, float* imag) const
        {
            for (int half = 1; half < size; half *= 2)
            {
                const float *tr = turnReal.data() + half - 1, *ti = turnImag.data() + half - 1;
                for (int from = 0; from < size; from += 2 * half)
                    butterflies (real + from, imag + from, real + from + half, imag + from + half, tr, ti, half);
            }
        }

        static void butterflies (float* ar, float* ai, float* br, float* bi, const float* tr, const float* ti, int num)
        {
            int i = 0;
           #if MIXPREP_SSE
            for (; i + 4 <= num; i += 4)
            {
                const auto t = _mm_loadu_ps (tr + i), u = _mm_loadu_ps (ti + i), x = _mm_loadu_ps (br + i), y = _mm_loadu_ps (bi + i);
                const auto pr = _mm_sub_ps (_mm_mul_ps (t, x), _mm_mul_ps (u, y)), pi = _mm_add_ps (_mm_mul_ps (t, y), _mm_mul_ps (u, x));
                const auto r = _mm_loadu_ps (ar + i), m = _mm_loadu_ps (ai + i);
                _mm_storeu_ps (ar + i, _mm_add_ps (r, pr));
                _mm_storeu_ps (ai + i, _mm_add_ps (m, pi));
                _mm_storeu_ps (br + i, _mm_sub_ps (r, pr));
                _mm_storeu_ps (bi + i, _mm_sub_ps (m, pi));
            }
           #endif
            for (; i < num; ++i)
            {
                const auto pr = tr[i] * br[i] - ti[i] * bi[i], pi = tr[i] * bi[i] + ti[i] * br[i];
                br[i] = ar[i] - pr;
                bi[i] = ai[i] - pi;
                ar[i] += pr;
                ai[i] += pi;
            }
        }

        int size;
        std::vector<float> window, weights, turnReal, turnImag;
        std::vector<int> order, first;      // first: the first bin of each range, and the end of the last one
    };
}

//==============================================================================
struct SoundMeter::Pimpl
{
    explicit Pimpl (double r) : rate (r), spectrum (Spectrum::get (r)), left ((size_t) spectrum->size), right (left), real (left), imag (left)
    {
        filled = spectrum->size / 2;            // the first window starts half before the audio
    }

    void push (const float* newLeft, const float* newRight, int num)
    {
        const auto momentLength = rate * SoundMap::momentSeconds;
        for (int i = 0; i < num;)
        {
            const auto moment = (juce::int64) ((double) total / momentLength);
            const auto end = (juce::int64) std::ceil ((double) (moment + 1) * momentLength);
            const auto n = (int) juce::jmax ((juce::int64) 1, juce::jmin ((juce::int64) juce::jmin (num - i, spectrum->size - filled), end - total));
            juce::FloatVectorOperations::copy (left.data() + filled, newLeft + i, n);
            juce::FloatVectorOperations::copy (right.data() + filled, newRight + i, n);
            if ((size_t) moment >= map.moments.size())
            {
                map.moments.resize ((size_t) moment + 1);
                windows.resize ((size_t) moment + 1);
            }
            const auto a = juce::FloatVectorOperations::findMinAndMax (newLeft + i, n), b = juce::FloatVectorOperations::findMinAndMax (newRight + i, n);
            auto& peak = map.moments[(size_t) moment].peak;
            peak = juce::jmax (peak, juce::jmax (-a.getStart(), a.getEnd(), -b.getStart(), b.getEnd()));
            filled += n;
            i += n;
            total += n;
            if (filled == spectrum->size)
                measure();
        }
    }

    void measure()
    {
        const auto n = spectrum->size, half = n / 2;
        const auto middle = done * half;        // of this window, in the audio
        ++done;
        if (! map.moments.empty())
        {
            const auto moment = juce::jmin ((size_t) ((double) middle / (rate * SoundMap::momentSeconds)), map.moments.size() - 1);
            // Only the part of the window that has audio in it counts.
            const auto audio = juce::Range<juce::int64> (0, total).getIntersectionWith ({ middle - half, middle + half });
            windows[moment] += spectrum->shareBefore (audio.getEnd() - middle + half) - spectrum->shareBefore (audio.getStart() - middle + half);
            const auto a = juce::FloatVectorOperations::findMinAndMax (left.data(), n), b = juce::FloatVectorOperations::findMinAndMax (right.data(), n);
            if (juce::jmax (-a.getStart(), a.getEnd(), -b.getStart(), b.getEnd()) > 1.0e-7f)
            {
                for (size_t i = 0; i < (size_t) n; ++i)
                {
                    const auto from = (size_t) spectrum->order[i];
                    real[i] = left[from] * spectrum->window[from];
                    imag[i] = right[from] * spectrum->window[from];
                }
                spectrum->transform (real.data(), imag.data());
                std::array<std::array<double, 3>, numRanges + 1> sums {};
                auto& all = sums[(size_t) SoundMap::loudness];
                const auto add = [&] (int from, int to, std::array<double, 3>* range)
                {
                    float plain[3] {}, weighted[3] {};
                    for (int k = from; k < to; ++k)
                    {
                        // Both sides went in as one, and come apart again here.
                        const auto k1 = (size_t) k, k2 = (size_t) (n - k);
                        const float lr = real[k1] + real[k2], li = imag[k1] - imag[k2], rr = imag[k1] + imag[k2], ri = real[k2] - real[k1];
                        const float powers[] = { lr * lr + li * li, rr * rr + ri * ri, lr * rr + li * ri };
                        for (int i = 0; i < 3; ++i)
                        {
                            plain[i] += powers[i];
                            weighted[i] += powers[i] * spectrum->weights[k1];
                        }
                    }
                    for (size_t i = 0; i < 3; ++i)
                    {
                        all[i] += weighted[i];
                        if (range != nullptr)
                            (*range)[i] += plain[i];
                    }
                };
                const auto& first = spectrum->first;
                add (1, first.front(), nullptr);
                for (size_t r = 0; r < numRanges; ++r)
                    add (first[r], first[r + 1], &sums[r]);
                add (first.back(), half, nullptr);
                // Both halves of the spectrum, the 2 from above, and the window's mean square of a half.
                const auto scale = 2.0 / 4.0 / ((double) n * n * 0.5);
                for (size_t s = 0; s < sums.size(); ++s)
                    map.moments[moment].power[s] += { (float) (sums[s][0] * scale), (float) (sums[s][1] * scale), (float) (sums[s][2] * scale) };
            }
        }
        for (auto* side : { &left, &right })
            std::copy (side->begin() + half, side->end(), side->begin());
        filled = half;
    }

    SoundMap finish()
    {
        const auto length = total;
        while ((done - 1) * (spectrum->size / 2) < length)      // what is still held, followed by silence
        {
            for (auto* side : { &left, &right })
                std::fill (side->begin() + filled, side->end(), 0.0f);
            measure();
        }
        for (size_t i = 0; i < windows.size(); ++i)
            if (const auto n = (float) windows[i]; n > 0.01f)
                for (auto& p : map.moments[i].power)
                    p = { p.left / n, p.right / n, p.shared / n };
        return std::move (map);
    }

    double rate;
    std::shared_ptr<const Spectrum> spectrum;
    std::vector<float> left, right, real, imag;
    SoundMap map;
    std::vector<double> windows;        // how many were counted in each moment
    int filled = 0;
    juce::int64 total = 0, done = 0;
};

SoundMeter::SoundMeter (double rate) : pimpl (std::make_unique<Pimpl> (rate)) {}
SoundMeter::~SoundMeter() = default;
SoundMeter::SoundMeter (SoundMeter&&) noexcept = default;
void SoundMeter::push (const float* left, const float* right, int num)  { pimpl->push (left, right, num); }
SoundMap SoundMeter::finish()   { return pimpl->finish(); }

SoundMap mapOfFile (const juce::File& file, juce::AudioFormatManager& formats, const std::function<bool()>& shouldStop)
{
    auto reader = openAudioFile (file, formats);
    if (reader == nullptr || reader->sampleRate <= 0)
        return {};
    SoundMeter meter (reader->sampleRate);
    PlaybackSource source (std::move (reader));
    juce::AudioBuffer<float> block (2, 65536);
    for (auto left = source.getTotalLength(); left > 0;)
    {
        if (shouldStop && shouldStop())
            return {};
        const auto n = (int) juce::jmin (left, (juce::int64) block.getNumSamples());
        source.getNextAudioBlock ({ &block, 0, n });
        meter.push (block.getReadPointer (0), block.getReadPointer (1), n);
        left -= n;
    }
    return meter.finish();
}

//==============================================================================
std::vector<SideGains> gainsInMix (const Session& session, bool original)
{
    std::vector<SideGains> all;
    for (auto& s : session.files)
    {
        if (original)
        {
            all.push_back ({});
            continue;
        }
        const auto found = session.buses.find (s.name.group);
        const auto bus = found != session.buses.end() ? found->second : BusSettings();
        const auto after = gainsOf (bus);
        const auto level = s.mix.mute ? 0.0f : faderGain (session.mainFader);
        const auto left = after.left * level, right = after.right * level;
        const auto g = gainsOf (s);
        all.push_back ({ g.left * left, g.right * right, g.leftFromRight * left, g.rightFromLeft * right });
    }
    return all;
}

std::vector<int> shiftsInMix (const Session& session, bool original)
{
    std::vector<int> all;
    for (auto& s : session.files)
        all.push_back (original ? 0 : s.shift);
    return all;
}

double rateOfMix (const Session& session)  { return session.usualSampleRate > 0 ? session.usualSampleRate : 48000.0; }

bool addUp (const Session& session, const std::vector<SideGains>& gains, const AddingUp& to)
{
    constexpr int blockSize = 65536;
    struct Reading
    {
        std::unique_ptr<PlaybackSource> source;
        juce::AudioBuffer<float> block;
        juce::int64 length = 0;
        CutGate gate;
        Parts parts;
    };
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::vector<Reading> all (session.files.size());
    juce::int64 length = 0;
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& s = session.files[i];
        if (! s.audio.readable || s.audio.isSilent() || (! to.onStem && isOff (gains[i])))
            continue;
        auto reader = openAudioFile (s.file, formats);
        if (reader == nullptr)
            continue;
        auto& r = all[i];
        r.source = std::make_unique<PlaybackSource> (std::move (reader));
        if (to.shifts)
            r.source->setShift (s.shift);
        if (to.cuts)
            r.parts = to.shifts ? partsInSong (s) : s.parts;
        r.source->prepareToPlay (blockSize, to.rate);
        r.length = r.source->getTotalLength();
        r.block.setSize (2, blockSize);
        length = juce::jmax (length, r.length);
    }
    if (to.onStart)
        to.onStart (length);

    juce::AudioBuffer<float> sum (2, blockSize);
    for (juce::int64 pos = 0; pos < length; pos += blockSize)
    {
        if (to.shouldStop && to.shouldStop())
            return false;
        const auto n = (int) juce::jmin ((juce::int64) blockSize, length - pos);
        std::atomic<size_t> next { 0 };
        std::atomic<bool> stopped { false };
        const auto work = [&]
        {
            for (auto i = next++; i < all.size(); i = next++)
                if (auto& r = all[i]; pos < r.length)
                {
                    if (stopped || (to.shouldStop && to.shouldStop()))
                    {
                        stopped = true;
                        return;
                    }
                    const auto own = (int) juce::jmin ((juce::int64) n, r.length - pos);
                    r.source->getNextAudioBlock ({ &r.block, 0, own });
                    if (! r.parts.empty())
                    {
                        if (pos == 0)
                            r.gate.jumpTo (0, to.rate, r.parts);
                        r.gate.apply (r.block, 0, own, (double) pos / to.rate, to.rate, r.parts);
                    }
                    if (to.onStem)
                        to.onStem (i, r.block, own);
                }
        };
        std::vector<std::thread> helpers;
        for (int t = juce::jlimit (1, 8, to.numThreads ? to.numThreads() : (int) std::thread::hardware_concurrency()); --t > 0;)
            helpers.emplace_back (work);
        work();
        for (auto& h : helpers)
            h.join();
        if (stopped)
            return false;

        sum.clear();
        for (size_t i = 0; i < all.size(); ++i)
            if (pos < all[i].length)
            {
                const auto own = (int) juce::jmin ((juce::int64) n, all[i].length - pos);
                const auto& g = gains[i];
                sum.addFrom (0, 0, all[i].block, 0, 0, own, g.left);
                sum.addFrom (1, 0, all[i].block, 1, 0, own, g.right);
                if (! juce::exactlyEqual (g.leftFromRight, 0.0f) || ! juce::exactlyEqual (g.rightFromLeft, 0.0f))
                {
                    sum.addFrom (0, 0, all[i].block, 1, 0, own, g.leftFromRight);
                    sum.addFrom (1, 0, all[i].block, 0, 0, own, g.rightFromLeft);
                }
            }
        if (! to.onSum (sum, n))
            return false;
        if (to.onProgress)
            to.onProgress ((double) (pos + n) / (double) length);
    }
    return true;
}

juce::String writeMix (const Session& session, const std::vector<SideGains>& gains, const juce::File& file, const std::function<void (double)>& onProgress, const std::function<bool()>& shouldStop, bool cuts)
{
    const juce::String cantWrite ("It couldn't be written; check that the drive isn't full");
    AddingUp mix;
    mix.rate = rateOfMix (session);
    mix.shouldStop = shouldStop;
    mix.onProgress = onProgress;
    mix.cuts = cuts;

    // Two sums over every sample, one of them going up with its place, so nothing can change or move without being seen.
    struct Trace
    {
        void add (const juce::AudioBuffer<float>& b, int num)
        {
            for (int i = 0; i < num; ++i)
                for (int c = 0; c < 2; ++c)
                {
                    juce::uint32 bits;
                    const auto value = b.getSample (c, i) + 0.0f;       // no -0
                    std::memcpy (&bits, &value, sizeof (bits));
                    plain += bits;
                    placed += plain;
                }
        }
        bool operator== (const Trace& o) const  { return plain == o.plain && placed == o.placed; }
        juce::uint64 plain = 0, placed = 0;
    } written, found;

    juce::int64 length = 0;
    mix.onStart = [&] (juce::int64 l) { length = l; };
    {
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        if (stream == nullptr)
            return cantWrite;
        auto* status = static_cast<juce::FileOutputStream*> (stream.get());
        juce::WavAudioFormat wav;
        const auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (mix.rate).withNumChannels (2).withBitsPerSample (32)
                                                             .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        if (writer == nullptr)
            return cantWrite;
        bool full = false;
        mix.onSum = [&] (const juce::AudioBuffer<float>& sum, int num)
        {
            written.add (sum, num);
            full = ! writer->writeFromAudioSampleBuffer (sum, 0, num) || status->getStatus().failed();
            return ! full;
        };
        if (! addUp (session, gains, mix))
            return full ? cantWrite : juce::String ("Stopped");
        if (! writer->flush() || status->getStatus().failed())
            return cantWrite;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const auto reader = openAudioFile (file, formats);
    juce::AudioBuffer<float> block (2, 65536);
    if (reader != nullptr && reader->lengthInSamples == length && reader->numChannels == 2)
        for (juce::int64 pos = 0; pos < length; pos += block.getNumSamples())
        {
            const auto n = (int) juce::jmin ((juce::int64) block.getNumSamples(), length - pos);
            if (! reader->read (&block, 0, n, pos, true, true))
                return "It couldn't be read back";
            found.add (block, n);
        }
    return found == written && reader != nullptr && reader->lengthInSamples == length ? juce::String() : juce::String ("What was written isn't what it should be");
}

MixMeasurement measureMix (const Session& session, bool original, const std::function<void (double)>& onProgress,
                           const std::function<bool()>& shouldStop, const std::function<int()>& numThreads)
{
    MixMeasurement result;
    result.gains = gainsInMix (session, original);
    result.shifts = shiftsInMix (session, original);
    AddingUp mix;
    mix.rate = rateOfMix (session);
    mix.onProgress = onProgress;
    mix.shouldStop = shouldStop;
    mix.numThreads = numThreads;
    mix.shifts = ! original;

    std::vector<std::unique_ptr<SoundMeter>> meters (session.files.size());     // each belongs to one stem, so to one thread at a time
    SoundMeter together (mix.rate);
    mix.onStem = [&] (size_t i, const juce::AudioBuffer<float>& block, int num)
    {
        if (meters[i] == nullptr)
            meters[i] = std::make_unique<SoundMeter> (mix.rate);
        meters[i]->push (block.getReadPointer (0), block.getReadPointer (1), num);
    };
    mix.onSum = [&] (const juce::AudioBuffer<float>& sum, int num)
    {
        together.push (sum.getReadPointer (0), sum.getReadPointer (1), num);
        return true;
    };
    if (! addUp (session, result.gains, mix))
        return {};

    for (size_t i = 0; i < meters.size(); ++i)
    {
        auto& s = session.files[i];
        result.stems.push_back ({ s.relativePath, s.name.cleanName, meters[i] != nullptr ? meters[i]->finish() : SoundMap() });
    }
    result.mix = together.finish();
    return result;
}

SoundMap mapOfMix (const MixMeasurement& m, const std::vector<SideGains>& gains)
{
    const auto length = m.mix.moments.size();
    SoundMap now, then;
    now.moments.resize (length);
    then.moments.resize (length);
    for (size_t i = 0; i < m.stems.size() && i < gains.size(); ++i)
    {
        const auto& own = m.stems[i].map.moments;
        for (size_t t = 0; t < juce::jmin (length, own.size()); ++t)
            for (size_t r = 0; r < own[t].power.size(); ++r)
            {
                now.moments[t].power[r] += own[t].power[r].through (gains[i]);
                then.moments[t].power[r] += own[t].power[r].through (m.gains[i]);
            }
    }
    for (size_t t = 0; t < length; ++t)
    {
        const auto& real = m.mix.moments[t];
        auto& out = now.moments[t];
        // What the stems add to or take from each other, such as two microphones on one drum, goes along
        // with the range it is in. For the loudness, that is mostly the range where there is most of it.
        float most = 0, sum = 0;
        for (size_t r = 0; r < out.power.size(); ++r)
        {
            auto& p = out.power[r];
            const auto& before = then.moments[t].power[r];
            auto change = before.sum() > 1.0e-14f ? p.sum() / before.sum() : 0.0f;
            if (r < (size_t) SoundMap::loudness)
            {
                static constexpr float heard[] = { 0.7f, 1.0f, 1.1f, 2.2f, 2.5f };
                const auto amount = heard[r] * std::abs (real.power[r].sum() - before.sum());
                sum += amount * change;
                most += amount;
            }
            else if (most > 1.0e-14f)
                change = sum / most;
            p.left = juce::jmax (0.0f, p.left + (real.power[r].left - before.left) * change);
            p.right = juce::jmax (0.0f, p.right + (real.power[r].right - before.right) * change);
            p.shared += (real.power[r].shared - before.shared) * change;
        }
        const auto loudBefore = real.power[(size_t) SoundMap::loudness].sum();
        out.peak = loudBefore > 1.0e-14f ? real.peak * std::sqrt (out.power[(size_t) SoundMap::loudness].sum() / loudBefore) : 0.0f;
    }
    return now;
}

//==============================================================================
Sound soundOf (const SoundMap& map, double from, double to)
{
    Sound s;
    s.counts.assign (map.moments.size(), false);
    const auto loudnessOf = [&] (size_t i) { return -0.691 + decibels (map.moments[i].power[(size_t) SoundMap::loudness].sum()); };
    // The two gates of BS.1770: first what is as good as silent, then what is 10 dB below the rest.
    const auto within = [&] (size_t i) { const auto middle = ((double) i + 0.5) * SoundMap::momentSeconds; return to <= from || (middle >= from && middle < to); };
    double gate = -70;
    for (int pass = 0; pass < 2; ++pass)
    {
        double sum = 0;
        int num = 0;
        for (size_t i = 0; i < map.moments.size(); ++i)
            if ((s.counts[i] = within (i) && loudnessOf (i) > gate))
            {
                sum += map.moments[i].power[(size_t) SoundMap::loudness].sum();
                ++num;
            }
        if (num == 0)
            return s;
        s.loudness = -0.691 + decibels (sum / num);
        gate = s.loudness - 10.0;
    }

    double num = 0;
    std::array<double, numRanges> sums {};
    double left = 0, right = 0, shared = 0;
    for (size_t i = 0; i < map.moments.size(); ++i)
        if (s.counts[i])
        {
            const auto& m = map.moments[i];
            ++num;
            for (size_t r = 0; r < sums.size(); ++r)
            {
                sums[r] += m.power[r].sum();
                // The low end is in the middle nearly always, and would hide how wide the rest is.
                if (r > 0)
                {
                    left += m.power[r].left;
                    right += m.power[r].right;
                    shared += m.power[r].shared;
                }
            }
            s.peak = juce::jmax (s.peak, (double) m.peak);
        }
    for (size_t r = 0; r < sums.size(); ++r)
        s.range[r] = juce::jmax (-80.0, decibels (sums[r] / num) - s.loudness);
    s.width = left + right > 1.0e-14 ? juce::jlimit (0.0, 2.0, 1.0 - 2.0 * shared / (left + right)) : 0.0;
    s.peakAbove = 20.0 * std::log10 (juce::jmax (1.0e-10, s.peak)) - s.loudness;
    s.any = true;
    return s;
}

std::vector<Share> strongestIn (const MixMeasurement& m, const std::vector<SideGains>& gains, int range, const std::vector<bool>& counts)
{
    std::vector<Share> all;
    double total = 0;
    for (size_t i = 0; i < m.stems.size() && i < gains.size(); ++i)
    {
        const auto& own = m.stems[i].map.moments;
        double sum = 0;
        for (size_t t = 0; t < juce::jmin (own.size(), counts.size()); ++t)
            if (counts[t])
                sum += own[t].power[(size_t) range].through (gains[i]).sum();
        if (sum > 0)
            all.push_back ({ (int) i, sum });
        total += sum;
    }
    std::stable_sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.part > b.part; });
    double named = 0;
    size_t keep = 0;
    while (keep < all.size() && keep < 3 && named < 0.6 && (keep == 0 || all[keep].part / total > 0.1))
    {
        all[keep].part /= total;
        named += all[keep++].part;
    }
    all.resize (keep);
    return all;
}

} // namespace mixprep
