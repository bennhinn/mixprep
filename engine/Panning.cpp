#include "Panning.h"
#include "Buses.h"
#include "Mix.h"
#include <cmath>

namespace mixprep
{
using juce::String;
using juce::StringArray;

bool hasSides (const StemFile& s)   { return s.audio.channels == 2 && s.audio.stereo != StereoKind::identical; }

double monoLoss (double left, double right, double shared, double width)
{
    const auto middle = left + right + 2.0 * shared, sides = juce::jmax (0.0, left + right - 2.0 * shared) * width * width;
    if (middle + sides <= 1.0e-14)
        return 0;
    return middle <= sides * 1.0e-4 ? 40.0 : 10.0 * std::log10 (1.0 + sides / middle);
}

double monoLoss (const StemFile& s, float width)
{
    if (s.audio.channels != 2)
        return 0;
    return monoLoss (s.audio.leftPower, s.audio.rightPower, s.mix.flipLeft == s.mix.flipRight ? s.audio.sharedPower : -s.audio.sharedPower, width);
}

namespace
{
    StringArray wordsOf (const StemFile& s)
    {
        auto words = StringArray::fromTokens (s.name.cleanName.toLowerCase().replaceCharacters ("-_/.()", "      "), " ", "");
        words.removeEmptyStrings();
        return words;
    }

    bool has (const StringArray& words, const char* list)
    {
        for (auto& w : StringArray::fromTokens (list, " ", ""))
            if (words.contains (w) || words.contains (w + "s"))
                return true;
        return false;
    }

    /** The first number in a name, or -1. */
    int numberIn (const StringArray& words)
    {
        for (auto& w : words)
            if (w.containsOnly ("0123456789"))
                return w.getIntValue();
        return -1;
    }

    /** The name without what only tells which microphone or output it was, so that several of one
        instrument share a name. */
    String sourceName (StringArray words)
    {
        static const StringArray microphones { "di", "amp", "mic", "mike", "cab", "line", "close", "far", "top", "bottom", "btm", "bot", "in", "out", "inside", "outside",
                                               "ribbon", "dynamic", "condenser", "57", "58", "87", "121", "414", "421", "sm57", "sm58", "u87", "r121", "c414", "md421", "e609", "dry", "wet" };
        for (int i = words.size(); --i > 0;)        // the first word always stays
            if (microphones.contains (words[i]))
                words.remove (i);
        return words.joinIntoString (" ");
    }

    int sideOf (const StringArray& words)
    {
        for (int i = words.size(); --i > 0;)
            if (words[i] == "l" || words[i] == "left")          return -1;
            else if (words[i] == "r" || words[i] == "right")    return 1;
        return 0;
    }

    /** How far out the stems of one kind go: the two sides of one thing, the outermost of several, and one alone. */
    struct Reach { float pair, several, alone; };

    Reach reachOf (const String& kind)
    {
        if (kind == "percussion")       return { 0.8f, 0.6f, 0.4f };
        if (kind == "gtr_dist")         return { 1.0f, 1.0f, 0.4f };
        if (kind == "gtr_clean")        return { 0.8f, 0.6f, 0.35f };
        if (kind == "keys")             return { 0.8f, 0.4f, 0.25f };
        if (kind == "organ")            return { 0.8f, 0.4f, 0.3f };
        if (kind == "synth")            return { 0.8f, 0.6f, 0.3f };
        if (kind == "brass_strings")    return { 0.8f, 0.6f, 0.3f };
        if (kind == "backing_vocal")    return { 0.8f, 0.7f, 0.25f };
        if (kind == "doubles")          return { 0.6f, 0.5f, 0.0f };
        if (kind == "lead_vocal")       return { 0.6f, 0.0f, 0.0f };
        return { 1.0f, 0.0f, 0.0f };        // drums have their own places; bass and everything unknown stay in the middle
    }

    /** Where it stands in a drum kit, as the drummer sits. Toms are placed together. */
    float placeInKit (const StringArray& words)
    {
        const auto n = numberIn (words);
        if (has (words, "hat hihat"))       return -0.4f;
        if (has (words, "ride"))            return 0.4f;
        if (has (words, "crash"))           return n > 1 && n % 2 == 0 ? 0.6f : -0.6f;
        if (has (words, "splash"))          return -0.2f;
        if (has (words, "china"))           return 0.7f;
        return 0;
    }

    /** Low numbers for high toms. */
    int tomRank (const StringArray& words, int order)
    {
        if (has (words, "floor"))           return 2000 + juce::jmax (0, numberIn (words));
        if (has (words, "low lo"))          return 1000;
        if (has (words, "mid middle"))      return 500;
        if (has (words, "high hi small"))   return 1;
        if (numberIn (words) >= 0)          return 10 + numberIn (words);
        return 300 + order;
    }

    bool isLow (const String& kind)     { return kind == "kick" || kind == "bass" || kind == "synth_bass"; }
}

//==============================================================================
std::vector<PanAdvice> advisePanning (const Session& session, PanStyle style, Genre genre)
{
    std::vector<PanAdvice> all;
    std::vector<StringArray> words;
    const auto stemOf = [&] (const PanAdvice& a) -> const StemFile& { return session.files[(size_t) a.file]; };
    for (int i = 0; i < (int) session.files.size(); ++i)
    {
        auto& s = session.files[(size_t) i];
        if (! s.audio.readable)
            continue;
        PanAdvice a;
        a.file = i;
        a.instrument = instrumentOf (s, genre);
        a.silent = s.audio.isSilent();
        a.stereo = hasSides (s);
        all.push_back (a);
        words.push_back (wordsOf (s));
    }

    const float front = style.audience ? -1.0f : 1.0f;
    float lean = 0;                                     // where what stands alone pulls the mix so far
    bool kitHasSides = false;
    std::map<String, std::vector<size_t>> kinds;        // what still needs a place, in track order
    std::vector<String> order;
    for (size_t i = 0; i < all.size(); ++i)
    {
        auto& a = all[i];
        if (a.silent || a.stereo || soundOf (stemOf (a)) == "Reference")
            continue;
        auto kind = a.instrument.id;
        if (kind == "lead_vocal" && has (words[i], "double dbl dub doubler doubled"))
            kind = "doubles";
        // Two sides of one thing, unless the other one has sides of its own.
        if (const auto other = otherSideOf (session, a.file); other >= 0 && ! hasSides (session.files[(size_t) other]))
        {
            a.pan = (float) sideOf (words[i]) * reachOf (kind).pair;
            continue;
        }
        if (kind == "cymbals")
        {
            a.pan = placeInKit (words[i]) * front;
            lean += a.pan;
            kitHasSides = kitHasSides || ! juce::exactlyEqual (a.pan, 0.0f);
            continue;
        }
        if (has (words[i], "solo") || (kind.startsWith ("gtr") && has (words[i], "lead")))
            continue;                                   // stays in front
        if (kind != "toms" && reachOf (kind).several <= 0)
            continue;
        if (kinds.count (kind) == 0)
            order.push_back (kind);
        kinds[kind].push_back (i);
    }

    // What stands alone goes last, when it is known where there is room.
    std::vector<std::pair<std::vector<size_t>, float>> alone;
    for (auto& kind : order)
    {
        // One place for every instrument, however many microphones it had.
        std::vector<std::vector<size_t>> places;
        std::map<String, size_t> known;
        for (auto i : kinds[kind])
        {
            const auto link = stemOf (all[i]).link;
            const auto name = link > 0 ? "link " + String (link) : sourceName (words[i]);
            if (known.count (name) == 0)
            {
                known[name] = places.size();
                places.push_back ({});
            }
            places[known[name]].push_back (i);
        }
        const auto n = (int) places.size();
        const auto put = [&] (int place, float pan)
        {
            for (auto i : places[(size_t) place])
                all[i].pan = pan;
        };
        if (kind == "toms")
        {
            std::vector<int> ranks;
            for (int p = 0; p < n; ++p)
                ranks.push_back (tomRank (words[places[(size_t) p][0]], p));
            std::vector<int> sorted;
            for (int p = 0; p < n; ++p)
                sorted.push_back (p);
            std::stable_sort (sorted.begin(), sorted.end(), [&] (int x, int y) { return ranks[(size_t) x] < ranks[(size_t) y]; });
            for (int k = 0; k < n; ++k)
                put (sorted[(size_t) k], front * (n == 1 ? (ranks[0] >= 2000 ? 0.5f : 0.0f) : -0.4f + 0.9f * (float) k / (float) (n - 1)));
            kitHasSides = kitHasSides || n > 1;
            continue;
        }
        const auto reach = reachOf (kind);
        if (n == 1)
        {
            if (reach.alone > 0)
                alone.push_back ({ places[0], reach.alone });
            continue;
        }
        // Outside first: the first two go furthest, and an odd one out stays in the middle.
        const auto pairs = n / 2;
        for (int p = 0; p < pairs * 2; ++p)
            put (p, (p % 2 == 0 ? -1.0f : 1.0f) * reach.several * (float) (pairs - p / 2) / (float) pairs);
    }
    for (auto& [stems, reach] : alone)
    {
        const auto pan = lean > 0.01f ? -reach : lean < -0.01f ? reach : -reach;
        lean += pan;
        for (auto i : stems)
            all[i].pan = pan;
    }

    for (size_t i = 0; i < all.size(); ++i)
    {
        auto& a = all[i];
        const auto& s = stemOf (a);
        a.pan = std::abs (a.pan) < 0.005f ? 0.0f : style.hard ? (std::abs (a.pan) < 0.15f ? 0.0f : a.pan < 0 ? -1.0f : 1.0f) : std::round (a.pan * 100.0f) / 100.0f;
        if (a.silent)
            continue;
        if (a.stereo)
        {
            const auto loss = monoLoss (s, 1.0f);
            if (s.audio.stereo == StereoKind::leftOnly || s.audio.stereo == StereoKind::rightOnly)
                a.notes.push_back ({ "One side is silent", "This stereo file only has audio on one side. Width 0 puts it in the middle, 6 dB quieter." });
            else if (loss > muchMonoLoss)
            {
                // As wide as it can be without losing more than 3 dB.
                const auto shared = s.mix.flipLeft == s.mix.flipRight ? s.audio.sharedPower : -s.audio.sharedPower;
                const auto middle = s.audio.leftPower + s.audio.rightPower + 2.0 * shared, sides = s.audio.leftPower + s.audio.rightPower - 2.0 * shared;
                const auto fits = middle > 0 ? std::floor (std::sqrt (middle / sides) * 20.0) / 20.0 : 0.0;
                if (fits < 0.3)
                    a.notes.push_back ({ "Almost gone in mono", "Its two sides cancel each other: in mono it gets " + String (juce::roundToInt (loss)) + " dB quieter. Flip the polarity of one side in the mixer, and listen in mono." });
                else
                {
                    a.width = (float) fits;
                    a.notes.push_back ({ "Narrower for mono", "As it is, it gets " + String (loss, 1) + " dB quieter in mono. At this width it is no more than 3 dB.", false });
                }
            }
            if (isLow (a.instrument.id) && loss > 0.5)
                a.notes.push_back ({ "Low end is wide", "Kick and bass usually work best near the middle. Try a smaller width, and listen in mono.", false });
        }
        if (kitHasSides && has (words[i], "overhead oh room") && (a.stereo || std::abs (a.pan) > 0))
            a.notes.push_back ({ "Same side as the hi-hat?", "Solo this with the hi-hat. If you hear the hi-hat on the other side here, switch between drummer and audience.", false });
    }
    return all;
}

PanStyle panStyleIn (const Session& session, PanStyle usual, Genre genre)
{
    auto best = usual;
    int most = 0;
    for (auto style : { usual, PanStyle { ! usual.audience, usual.hard }, PanStyle { usual.audience, ! usual.hard }, PanStyle { ! usual.audience, ! usual.hard } })
    {
        int same = 0;
        for (auto& a : advisePanning (session, style, genre))
            if (const auto pan = session.files[(size_t) a.file].mix.pan; ! juce::exactlyEqual (pan, 0.0f) && std::abs (pan - a.pan) < 0.005f)
                ++same;
        if (same > most)
        {
            most = same;
            best = style;
        }
    }
    return best;
}

} // namespace mixprep
