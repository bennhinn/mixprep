#include "Mix.h"
#include <cmath>

namespace mixprep
{

float faderGain (float decibels)  { return decibels <= faderOff ? 0.0f : std::pow (10.0f, decibels / 20.0f); }

SideGains gainsOf (const StemFile& s)
{
    const auto& m = s.mix;
    SideGains g;
    if (s.audio.channels == 1)
    {
        const auto angle = (m.pan + 1.0f) * juce::MathConstants<float>::pi / 4.0f;
        g = { std::sqrt (2.0f) * std::cos (angle), std::sqrt (2.0f) * std::sin (angle) };
        if (juce::exactlyEqual (m.pan, 0.0f))
            g = {};
    }
    else
        g = { juce::jmin (1.0f, 1.0f - m.pan), juce::jmin (1.0f, 1.0f + m.pan) };

    const auto level = faderGain (m.trim) * faderGain (m.fader);
    const bool flipRight = s.audio.channels == 1 ? m.flipLeft : m.flipRight;
    return { juce::jmax (0.0f, g.left) * level * (m.flipLeft ? -1.0f : 1.0f), juce::jmax (0.0f, g.right) * level * (flipRight ? -1.0f : 1.0f) };
}

bool isNeutral (const MixSettings& m)
{
    auto same = m;
    same.mute = false;
    return same == MixSettings();
}

bool isNeutral (const Session& s)
{
    return juce::exactlyEqual (s.mainFader, 0.0f)
           && std::all_of (s.files.begin(), s.files.end(), [] (auto& f) { return f.mix == MixSettings(); })
           && std::all_of (s.buses.begin(), s.buses.end(), [] (auto& b) { return b.second == BusSettings(); });
}

void clearMix (Session& s)
{
    s.mainFader = 0;
    s.buses.clear();
    for (auto& f : s.files)
        f.mix = {};
}

int busOf (const Session& session, const StemFile& s)
{
    const auto g = session.groups.indexOf (s.name.group);
    return g < 0 ? session.groups.size() : g;
}

juce::String busName (const juce::String& group)
{
    static const juce::StringArray plurals { "Drums", "Guitars", "Synths", "Vocals" };
    return (group.isEmpty() ? juce::String ("Unsorted") : plurals.contains (group) ? group.dropLastCharacters (1) : group) + " Bus";
}

LevelResult setLevels (Session& session, const std::vector<int>& indices, bool keepBalance)
{
    LevelResult result;
    for (auto i : indices)
    {
        if (! juce::isPositiveAndBelow (i, (int) session.files.size()))
            continue;
        auto& s = session.files[(size_t) i];
        if (! s.audio.readable || s.audio.isSilent())
            continue;
        const auto wanted = targetAverage - s.audio.average;
        const auto most = highestPeak - juce::Decibels::gainToDecibels (s.audio.peak);
        const auto exact = juce::jlimit (-mostTrim, mostTrim, juce::jmin (wanted, most));
        const auto trim = std::floor (exact * 10.0f + 0.001f) / 10.0f;
        if (keepBalance && s.mix.fader > faderOff)
            s.mix.fader = juce::jmax (faderOff + 1.0f, std::round ((s.mix.fader + s.mix.trim - trim) * 10.0f) / 10.0f);
        s.mix.trim = trim;
        ++result.set;
        result.heldBack += most < wanted - 0.1f;
    }
    // Faders that would end up above 0 dB take all the others down with them, so the balance stays.
    float highest = 0;
    for (auto& s : session.files)
        highest = juce::jmax (highest, s.audio.readable ? s.mix.fader : 0.0f);
    if (keepBalance && highest > 0)
    {
        for (auto& s : session.files)
            if (s.mix.fader > faderOff)
                s.mix.fader = juce::jmax (faderOff + 1.0f, std::round ((s.mix.fader - highest) * 10.0f) / 10.0f);
        result.lowered = highest;
    }
    return result;
}

//==============================================================================
namespace
{
    constexpr double lowRate = 2000.0;          // polarity is about the low end

    /** Both sides together, and only the low end. Empty when it can't be read. */
    std::vector<float> readLowEnd (const StemFile& s, juce::AudioFormatManager& formats, const std::function<bool()>& shouldStop)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (s.file));
        if (reader == nullptr || reader->lengthInSamples != s.audio.lengthInSamples)
            return {};
        // By time, so files with different sample rates still line up.
        const auto step = reader->sampleRate / lowRate;
        std::vector<float> out ((size_t) ((double) reader->lengthInSamples / step) + 1, 0.0f);
        constexpr int blockSize = 65536;
        juce::AudioBuffer<float> block (juce::jmax (1, (int) reader->numChannels), blockSize);
        const int sides = juce::jmin (2, block.getNumChannels());
        const float signs[] = { s.mix.flipLeft ? -1.0f : 1.0f, s.mix.flipRight ? -1.0f : 1.0f };
        for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += blockSize)
        {
            const auto n = (int) juce::jmin ((juce::int64) blockSize, reader->lengthInSamples - pos);
            if ((shouldStop && shouldStop()) || ! reader->read (block.getArrayOfWritePointers(), block.getNumChannels(), pos, n))
                return {};
            for (int ch = 0; ch < sides; ++ch)
            {
                const auto* data = block.getReadPointer (ch);
                for (int i = 0; i < n; ++i)
                    if (std::isfinite (data[i]))
                        out[(size_t) ((double) (pos + i) / step)] += data[i] * signs[ch];
            }
        }
        return out;
    }

    double product (const std::vector<float>& a, const std::vector<float>& b)
    {
        double sum = 0;
        for (size_t i = 0; i < juce::jmin (a.size(), b.size()); ++i)
            sum += (double) a[i] * b[i];
        return sum;
    }
}

std::vector<PolarityProblem> findPolarityProblems (const Session& session, const std::function<void (int, int, const juce::String&)>& onProgress,
                                                   const std::function<bool()>& shouldStop)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::vector<PolarityProblem> found;
    const auto stopped = [&] { return shouldStop && shouldStop(); };
    int done = 0;
    const auto total = (int) session.files.size();

    for (int bus = 0; bus <= session.groups.size(); ++bus)
    {
        std::vector<const StemFile*> stems;
        std::vector<std::vector<float>> audio;
        for (auto& s : session.files)
        {
            if (busOf (session, s) != bus)
                continue;
            if (stopped())
                return {};
            if (onProgress)
                onProgress (done, total, s.name.cleanName);
            ++done;
            // Unsorted stems have nothing to do with each other.
            if (! s.audio.readable || s.audio.isSilent() || bus == session.groups.size())
                continue;
            auto low = readLowEnd (s, formats, shouldStop);
            if (low.empty())
                continue;
            stems.push_back (&s);
            audio.push_back (std::move (low));
        }

        // How much each two have in common: 1 = the same, 0 = nothing, -1 = the same but upside down.
        const auto n = stems.size();
        std::vector<double> power (n);
        for (size_t i = 0; i < n; ++i)
            power[i] = product (audio[i], audio[i]);
        std::vector<std::vector<double>> common (n, std::vector<double> (n, 0.0));
        for (size_t i = 0; i < n; ++i)
            for (size_t k = i + 1; k < n && ! stopped(); ++k)
                if (power[i] > 0 && power[k] > 0)
                    common[i][k] = common[k][i] = product (audio[i], audio[k]) / std::sqrt (power[i] * power[k]);
        if (stopped())
            return {};

        // Flips one stem at a time, the one that helps most, until no two work against each other.
        constexpr double enough = 0.2;
        for (size_t round = 0; round < n; ++round)
        {
            size_t best = n, against = n;
            double least = 0;
            for (size_t i = 0; i < n; ++i)
            {
                double sum = 0;
                size_t worst = n;
                for (size_t k = 0; k < n; ++k)
                    if (k != i && std::abs (common[i][k]) >= enough)
                    {
                        sum += common[i][k];
                        if (worst == n || common[i][k] < common[i][worst])
                            worst = k;
                    }
                // On a tie the later one flips, so the main microphone stays as it is.
                if (worst < n && common[i][worst] <= -enough && sum < least + 1.0e-9)
                {
                    least = sum;
                    best = i;
                    against = worst;
                }
            }
            if (best == n || least > -1.0e-6)
                break;
            const auto c = juce::jlimit (-0.999, 0.999, common[best][against]);
            found.push_back ({ stems[best]->relativePath, stems[against]->relativePath, 10.0 * std::log10 ((1.0 - c) / (1.0 + c)) });
            for (size_t k = 0; k < n; ++k)
                common[best][k] = common[k][best] = -common[best][k];
        }
    }
    return found;
}

} // namespace mixprep
