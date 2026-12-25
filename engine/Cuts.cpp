#include "Cuts.h"
#include <algorithm>
#include <cmath>

namespace mixprep
{
namespace
{
    constexpr double step = AudioFacts::activityStep;
    constexpr float usualSilence = -60.0f;
    constexpr double shortestCut = 0.05;            // seconds that have to be left after the room on both sides

    // For learning the noise.
    constexpr int   stepsInWindow   = 5;            // 50 ms
    constexpr int   steadyWindows   = 20;           // 1 s
    constexpr float steadySpread    = 6.0f;
    constexpr float quietestNoise   = -90.0f, loudestNoise = -48.0f;
    constexpr float sureNoise       = -54.0f;       // louder noise has to be there for longer
    constexpr int   windowsToBeSure = 60;           // 3 s
    constexpr float distance        = 34.0f;        // that noise is below the loud parts
    constexpr float aboveNoise      = 7.0f;

    std::vector<float> levelsOf (const std::vector<juce::uint8>& activity)
    {
        std::vector<float> levels;
        for (size_t i = 0; i < activity.size(); i += stepsInWindow)
        {
            double sum = 0;
            const auto end = juce::jmin (i + stepsInWindow, activity.size());
            for (auto k = i; k < end; ++k)
                sum += activity[k] == 0 ? 0.0 : std::pow (10.0, AudioFacts::levelOf (activity[k]) / 10.0);
            levels.push_back (sum <= 0 ? -200.0f : (float) (10.0 * std::log10 (sum / (double) (end - i))));
        }
        return levels;
    }

    bool isInside (const Parts& parts, double seconds)
    {
        auto it = std::upper_bound (parts.begin(), parts.end(), seconds, [] (double s, const juce::Range<double>& p) { return s < p.getStart(); });
        return it != parts.begin() && seconds < (--it)->getEnd();
    }

    constexpr int fadeSamples = 256, stepSamples = 32;

    float gateAt (double seconds, double rate, const Parts& parts, bool onlyGaps)
    {
        // It opens a little early, so the start of a part is complete.
        const bool open = parts.empty() || isInside (parts, seconds) || isInside (parts, seconds + fadeSamples / rate);
        return open == onlyGaps ? 0.0f : 1.0f;
    }
}

float suggestSilence (const AudioFacts& audio)
{
    if (audio.activity == nullptr || audio.activity->empty())
        return usualSilence;
    const auto w = levelsOf (*audio.activity);
    const auto count = (int) w.size();
    const auto loudest = *std::max_element (w.begin(), w.end());

    // The quietest steady second is the noise.
    float noise = 0;
    bool found = false;
    for (int i = 0; i + steadyWindows <= count; ++i)
    {
        const auto first = w.begin() + i, last = first + steadyWindows;
        const auto [low, high] = std::minmax_element (first, last);
        if (*low < quietestNoise || *high > loudestNoise || *high > loudest - distance || *high - *low > steadySpread)
            continue;
        float level = 0;
        for (auto x = first; x != last; ++x)
            level += *x / (float) steadyWindows;
        if (! found || level < noise)
            noise = level;
        found = true;
    }
    if (found && noise > sureNoise
        && std::count_if (w.begin(), w.end(), [noise] (float x) { return std::abs (x - noise) <= steadySpread / 2; }) < windowsToBeSure)
        found = false;

    // A quiet recording has its silence lower, too.
    const auto usual = juce::jmin (usualSilence, loudest - 45.0f);
    return juce::jlimit (lowestSilence, highestSilence, std::round (found ? juce::jmax (usual, noise + aboveNoise) : usual));
}

Parts findParts (const AudioFacts& audio, float below, const CutSettings& settings)
{
    if (audio.activity == nullptr)
        return {};
    const auto& levels = *audio.activity;
    const auto count = (int) levels.size();
    const auto length = audio.seconds();
    const auto shortest = juce::jmax (1, juce::roundToInt (settings.pause / step));
    const auto tidy = [] (double s) { return std::round (s * 1000.0) / 1000.0; };
    const auto isQuiet = [&] (int i) { return AudioFacts::levelOf (levels[(size_t) i]) <= below; };

    Parts parts;
    double start = 0;
    bool any = false;
    for (int i = 0; i < count;)
    {
        if (! isQuiet (i))
        {
            ++i;
            continue;
        }
        auto end = i;
        while (end < count && isQuiet (end))
            ++end;
        const auto from = i == 0 ? 0.0 : tidy (i * step + settings.after), to = end == count ? length : tidy (end * step - settings.before);
        if (end - i >= shortest && to - from >= shortestCut)
        {
            if (from > start)
                parts.push_back ({ start, from });
            start = to;
            any = true;
        }
        i = end;
    }
    if (! any || (parts.empty() && start >= length))
        return {};
    if (start < length)
        parts.push_back ({ start, length });
    return parts;
}

bool canCut (const StemFile& s)     { return s.audio.readable && ! s.audio.isSilent() && s.audio.activity != nullptr; }

void updateParts (StemFile& s, const CutSettings& settings)
{
    s.parts = s.cut.on && canCut (s) ? findParts (s.audio, s.cut.below, settings) : Parts();
}

void updateParts (Session& session)
{
    for (auto& s : session.files)
        updateParts (s, session.cutting);
}

void cutSilence (Session& session, const std::vector<int>& files)
{
    for (int i = 0; i < (int) session.files.size(); ++i)
    {
        auto& s = session.files[(size_t) i];
        if (! canCut (s) || (! files.empty() && std::find (files.begin(), files.end(), i) == files.end()))
            continue;
        s.cut.on = true;
        if (! s.cut.own)
            s.cut.below = suggestSilence (s.audio);
        updateParts (s, session.cutting);
    }
}

bool isAnyCut (const Session& session)
{
    return std::any_of (session.files.begin(), session.files.end(), [] (auto& s) { return s.cut.on; });
}

CutCount countCuts (const Session& session)
{
    CutCount all;
    for (auto& s : session.files)
        if (! s.parts.empty())
        {
            ++all.stems;
            all.clips += (int) s.parts.size();
            all.seconds += s.audio.seconds();
            for (auto& p : s.parts)
                all.seconds -= p.getLength();
        }
    return all;
}

std::vector<SampleRange> gapsBetween (const Parts& parts, const AudioFacts& audio)
{
    std::vector<SampleRange> gaps;
    if (parts.empty() || audio.activity == nullptr)
        return gaps;
    const auto add = [&] (double from, double to)
    {
        const SampleRange gap (juce::jlimit ((juce::int64) 0, audio.lengthInSamples, (juce::int64) std::llround (from * audio.sampleRate)),
                               juce::jlimit ((juce::int64) 0, audio.lengthInSamples, (juce::int64) std::llround (to * audio.sampleRate)));
        const auto& levels = *audio.activity;
        const auto first = levels.begin() + juce::jlimit ((std::ptrdiff_t) 0, (std::ptrdiff_t) levels.size(), (std::ptrdiff_t) std::floor (from / step));
        const auto last = levels.begin() + juce::jlimit ((std::ptrdiff_t) 0, (std::ptrdiff_t) levels.size(), (std::ptrdiff_t) std::ceil (to / step));
        if (! gap.isEmpty() && std::any_of (first, juce::jmax (first, last), [] (auto level) { return level > 0; }))
            gaps.push_back (gap);
    };
    double from = 0;
    for (auto& p : parts)
    {
        add (from, p.getStart());
        from = p.getEnd();
    }
    add (from, audio.seconds());
    return gaps;
}

//==============================================================================
void CutGate::jumpTo (double seconds, double rate, const Parts& parts, bool onlyGaps)
{
    gain = gateAt (seconds, rate, parts, onlyGaps);
}

void CutGate::apply (juce::AudioBuffer<float>& audio, int start, int num, double seconds, double rate, const Parts& parts, bool onlyGaps)
{
    for (int done = 0; done < num; done += stepSamples)
    {
        const auto n = juce::jmin (stepSamples, num - done);
        const auto most = (float) n / (float) fadeSamples, before = gain;
        gain = juce::jlimit (before - most, before + most, gateAt (seconds + done / rate, rate, parts, onlyGaps));
        if (before < 1.0f || gain < 1.0f)
            audio.applyGainRamp (start + done, n, before, gain);
    }
}

} // namespace mixprep
