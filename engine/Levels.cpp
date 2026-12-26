#include "Levels.h"
#include "Buses.h"
#include "Mix.h"
#include <cmath>
#include <limits>

namespace mixprep
{
using juce::String;

namespace
{
    double decibels (double power)  { return power > 0 ? 10.0 * std::log10 (power) : -200.0; }

    /** With linear interpolation between the two nearest. */
    double percentile (std::vector<double> values, double share)
    {
        std::sort (values.begin(), values.end());
        const auto place = share * (double) (values.size() - 1);
        const auto low = (size_t) place, high = juce::jmin (low + 1, values.size() - 1);
        return values[low] + (values[high] - values[low]) * (place - (double) low);
    }

    double mean (const std::vector<double>& values)
    {
        double sum = 0;
        for (auto v : values)
            sum += v;
        return values.empty() ? 0.0 : sum / (double) values.size();
    }

    void dropUpTo (std::vector<double>& powers, double level, bool levelToo)
    {
        powers.erase (std::remove_if (powers.begin(), powers.end(), [&] (double p) { return levelToo ? decibels (p) <= level : decibels (p) < level; }), powers.end());
    }

    float roundTrim (double raw, bool down)
    {
        const auto tenths = raw * 10.0;
        return (float) ((down ? std::floor (tenths + 1.0e-6) : std::round (tenths)) / 10.0);
    }
}

//==============================================================================
LevelMeter::LevelMeter (double sampleRate, int channels)
    : step (juce::jmax (1, juce::roundToInt (sampleRate * 0.1))), block (juce::jmax (1, juce::roundToInt (sampleRate * 0.01))),
      steps ((size_t) channels), done ((size_t) channels, 0)
{
}

void LevelMeter::push (int channel, const float* data, int num)
{
    auto& all = steps[(size_t) channel];
    auto& at = done[(size_t) channel];
    for (int i = 0; i < num;)
    {
        // Up to the next edge of a step or a block, whichever comes first.
        const auto n = (int) juce::jmin ((juce::int64) (num - i), step - at % step, block - at % block);
        if ((size_t) (at / step) >= all.size())
            all.push_back ({});
        if ((size_t) (at / block) >= blocks.size())
            blocks.push_back (0.0f);
        double plain = 0, squared = 0;
        float most = 0;
        for (int k = i; k < i + n; ++k)
        {
            plain += data[k];
            squared += (double) data[k] * data[k];
            most = juce::jmax (most, std::abs (data[k]));
        }
        all.back().plain += plain;
        all.back().squared += squared;
        auto& highest = blocks[(size_t) (at / block)];
        highest = juce::jmax (highest, most);
        i += n;
        at += n;
    }
}

void LevelMeter::finish (AudioFacts& facts) const
{
    const auto length = done.empty() ? 0 : done[0];
    if (length <= 0)
        return;

    /** The power of the louder channel in every window, without the DC offset. */
    const auto windows = [&] (int size, int hop, bool shortFile)
    {
        std::vector<double> powers;
        const auto whole = (int) (length / step);       // steps that are complete
        const bool once = whole < size;
        if (once && ! shortFile)
            return powers;
        for (int from = 0; once ? from == 0 : from + size <= whole; from += hop)
        {
            double loudest = 0;
            for (size_t ch = 0; ch < steps.size(); ++ch)
            {
                Sum sum;
                for (int i = from; i < (once ? (int) steps[ch].size() : from + size); ++i)
                {
                    sum.plain += steps[ch][(size_t) i].plain;
                    sum.squared += steps[ch][(size_t) i].squared;
                }
                const auto num = once ? (double) length : (double) size * step;
                const auto dc = facts.dcOffset[ch];
                loudest = juce::jmax (loudest, sum.squared / num - 2.0 * dc * sum.plain / num + dc * dc);
            }
            powers.push_back (loudest);
        }
        return powers;
    };

    auto powers = windows (3, 1, true);
    dropUpTo (powers, -60.0, true);
    if (powers.empty())
        return;
    dropUpTo (powers, decibels (mean (powers)) - 10.0, false);
    facts.average = (float) decibels (mean (powers));

    auto longer = windows (30, 10, false);
    dropUpTo (longer, -60.0, true);
    dropUpTo (longer, decibels (mean (longer)) - 20.0, false);
    if (longer.size() >= 2)
    {
        for (auto& p : longer)
            p = decibels (p);
        facts.range = (float) (percentile (longer, 0.95) - percentile (longer, 0.1));
    }

    const auto level = [] (float x) { return 20.0 * std::log10 (juce::jmax (1.0e-9, (double) x)); };
    const auto threshold = level (facts.peak) - 12.0;
    std::vector<double> hits;
    for (int i = 0; i < (int) blocks.size(); ++i)
    {
        const auto here = blocks[(size_t) i];
        bool hit = level (here) >= threshold;
        for (int k = juce::jmax (0, i - 5); hit && k < juce::jmin ((int) blocks.size(), i + 6); ++k)
            hit = k == i || (k < i ? here > blocks[(size_t) k] : here >= blocks[(size_t) k]);
        if (hit)
            hits.push_back (level (here));
    }
    facts.hits = (int) hits.size();
    facts.hitLevel = (float) (hits.size() < 3 ? level (facts.peak) : percentile (hits, 0.9));
}

//==============================================================================
const std::vector<Instrumentation>& instrumentations()
{
    // General starting points, not anybody's settings.
    static const std::vector<Instrumentation> all
    {
        { "kick",          "Kick",                          true,   -8,  -6 },
        { "snare",         "Snare / clap",                  true,   -8,  -6 },
        { "toms",          "Toms",                          true,  -10,  -8 },
        { "cymbals",       "Overheads / hats / cymbals",    true,  -12, -10 },
        { "percussion",    "Percussion",                    true,  -12,  -8 },
        { "drum_loop",     "Drum loop / full kit",          true,   -8,  -6 },
        { "bass",          "Bass guitar",                   false, -18,  -8 },
        { "synth_bass",    "Synth bass / 808",              false, -18,  -8 },
        { "gtr_dist",      "Distorted guitar",              false, -19,  -8 },
        { "gtr_clean",     "Clean / acoustic guitar",       false, -19,  -8 },
        { "keys",          "Piano / keys",                  false, -19,  -8 },
        { "organ",         "Organ",                         false, -19,  -8 },
        { "synth",         "Synth / pad",                   false, -20,  -8 },
        { "brass_strings", "Brass / strings",               false, -20,  -8 },
        { "lead_vocal",    "Lead vocal",                    false, -18,  -6 },
        { "backing_vocal", "Backing vocal / choir part",    false, -22, -10 },
        { "choir_full",    "Full choir recording",          false, -20,  -8 },
        { "other",         "Other / FX",                    false, -20,  -6 },
    };
    return all;
}

const Instrumentation& instrumentationOf (const String& id)
{
    for (auto& i : instrumentations())
        if (id == i.id)
            return i;
    return instrumentations().back();
}

float LevelTargets::usual (const String& id) const
{
    if (genre == Genre::gospel && id == "backing_vocal")
        return -24;         // many stacked parts add up quickly
    if (genre == Genre::metal && id == "gtr_dist")
        return -20;         // usually layered two to four times
    return instrumentationOf (id).target;
}

float LevelTargets::get (const String& id) const
{
    const auto found = own.find (key (id));
    return found != own.end() ? found->second : usual (id);
}

void LevelTargets::set (const String& id, std::optional<float> target)
{
    if (! target || std::abs (*target - usual (id)) < 0.05f)
        own.erase (key (id));
    else
        own[key (id)] = juce::jlimit (-40.0f, -3.0f, *target);
}

String LevelTargets::toText() const
{
    auto* targets = new juce::DynamicObject();
    for (auto& [name, value] : own)
        targets->setProperty (name, value);
    auto* root = new juce::DynamicObject();
    root->setProperty ("targets", juce::var (targets));
    root->setProperty ("genre", (int) genre);
    return juce::JSON::toString (juce::var (root), true);
}

LevelTargets LevelTargets::fromText (const String& text)
{
    LevelTargets t;
    const auto root = juce::JSON::parse (text);
    if (! root.isObject())
        return t;
    t.genre = (Genre) juce::jlimit (0, 3, (int) root["genre"]);
    if (auto* targets = root["targets"].getDynamicObject())
        for (auto& p : targets->getProperties())
            if (const auto value = (double) p.value; std::isfinite (value))
                t.own[p.name.toString()] = juce::jlimit (-40.0f, -3.0f, (float) value);
    return t;
}

//==============================================================================
InstrumentGuess instrumentOf (const StemFile& s, Genre genre)
{
    if (s.instrument.isNotEmpty())
        return { s.instrument, true };

    auto words = juce::StringArray::fromTokens (s.name.cleanName.toLowerCase().replaceCharacters ("-_/.()", "      "), " ", "");
    words.removeEmptyStrings();
    const auto has = [&] (const char* list)
    {
        for (auto& w : juce::StringArray::fromTokens (list, " ", ""))
            if (words.contains (w) || words.contains (w + "s"))
                return true;
        return false;
    };
    const auto& group = soundOf (s);
    if (group == "Drums")
    {
        if (has ("kick"))                                           return { "kick", true };
        if (has ("snare clap snap rim"))                            return { "snare", true };
        if (has ("tom"))                                            return { "toms", true };
        if (has ("hat overhead cymbal crash ride hihat splash china"))   return { "cymbals", true };
        if (has ("drum loop breakbeat kit bus room beat"))          return { "drum_loop", s.name.confidence == Confidence::sure };
        return { "drum_loop", false };
    }
    if (group == "Percussion")
        return { "percussion", true };
    if (group == "Bass")
        return { has ("808 synth sub") ? "synth_bass" : "bass", true };
    if (group == "Guitars")
    {
        if (has ("acoustic clean ukulele banjo mandolin string nylon steel"))   return { "gtr_clean", true };
        if (has ("dist distorted heavy crunch drive fuzz") || genre == Genre::metal)    return { "gtr_dist", true };
        return { "gtr_clean", true };       // the target is the same, except for metal
    }
    if (group == "Keys")
        return { has ("organ hammond b3") ? "organ" : "keys", true };
    if (group == "Synths")
        return { "synth", true };
    if (group == "Strings" || group == "Brass & Winds")
        return { "brass_strings", true };
    if (group == "Vocals")
    {
        if (has ("choir") && has ("full mass bus all"))             return { "choir_full", true };
        if (has ("backing background bgv bv choir harmony harmonie harm soprano alto tenor"))     return { "backing_vocal", true };
        if (has ("ad adlib"))                                       return { "backing_vocal", false };
        return { "lead_vocal", true };
    }
    return { "other", group.isNotEmpty() };
}

//==============================================================================
static bool isGood (const AudioFacts& audio, const Instrumentation& kind, float trim)
{
    return std::abs (trim) <= 1.0f && juce::Decibels::gainToDecibels (audio.peak, -200.0f) <= kind.ceiling;
}

static LevelAdvice rawAdvice (const AudioFacts& audio, const String& instrument, float target)
{
    const auto& kind = instrumentationOf (instrument);
    LevelAdvice a;
    a.instrument = { instrument, true };
    a.target = target;
    a.silent = ! audio.readable || audio.isSilent() || audio.average <= -99.0f;
    if (a.silent)
        return a;
    a.level = kind.byHits ? audio.hitLevel : audio.average;
    const auto peak = 20.0 * std::log10 ((double) audio.peak);
    auto raw = (double) target - a.level;
    const auto room = kind.ceiling - peak;
    a.limited = raw > room;
    if (a.limited)
        raw = room;
    a.trim = roundTrim (juce::jlimit ((double) -mostTrim, (double) mostTrim, raw), a.limited);
    return a;
}

/** Once the trim is known, also from linked stems. */
static void addNotes (LevelAdvice& a, const AudioFacts& audio)
{
    if (a.silent)
        return;
    const auto& kind = instrumentationOf (a.instrument.id);
    if (audio.clippedPlaces > 0)
        a.notes.push_back ({ "Clipped", "This recording is clipped. Turning it down won't remove the distortion. Re-record or re-export if you can." });
    if (kind.byHits && audio.hits >= 3 && juce::Decibels::gainToDecibels (audio.peak) > audio.hitLevel + 3.0f)
        a.notes.push_back ({ "Loud hits", "One or more hits are much louder than the rest. Turn those hits down first, then re-check." });
    if (! kind.byHits && audio.range > 10.0f)
        a.notes.push_back ({ "Uneven", "Big jumps between quiet and loud parts. Even them out with clip gain before compressing." });
    if (a.limited)
        a.notes.push_back ({ "Held by its peaks", "Peaks stopped this from reaching the target. That's OK: a compressor can handle the peaks later.", false });
    if (a.trim > 12.0f)
        a.notes.push_back ({ "Very quiet", "Recorded very quietly. Listen for hiss after turning it up." });
    if (kind.byHits && audio.hits < 3)
        a.notes.push_back ({ "Few hits", "Few hits found, so this goes by the highest peak." });
    for (auto dc : audio.dcOffset)
        if (std::abs (dc) > 0.001)
        {
            a.notes.push_back ({ "DC offset", "Has DC offset. A high-pass filter around 20 Hz will fix it." });
            break;
        }
    if (a.instrument.id == "gtr_dist")
        a.notes.push_back ({ "Amp sim?", "If this feeds an amp sim, follow the amp sim's own input level guide: the input changes the distortion.", false });
}

LevelAdvice adviceFor (const AudioFacts& audio, const String& instrument, float target)
{
    auto a = rawAdvice (audio, instrument, target);
    if (isGood (audio, instrumentationOf (instrument), a.trim))
        a.trim = 0;
    addNotes (a, audio);
    return a;
}

std::vector<LevelAdvice> adviseLevels (const Session& session, const LevelTargets& targets)
{
    std::vector<LevelAdvice> all;
    for (int i = 0; i < (int) session.files.size(); ++i)
    {
        auto& s = session.files[(size_t) i];
        if (! s.audio.readable)
            continue;
        const auto guess = instrumentOf (s, targets.genre);
        all.push_back (rawAdvice (s.audio, guess.id, targets.get (guess.id)));
        all.back().file = i;
        all.back().instrument = guess;
    }
    const auto audioOf = [&] (const LevelAdvice& a) -> const AudioFacts& { return session.files[(size_t) a.file].audio; };
    const auto linkOf = [&] (const LevelAdvice& a) { return session.files[(size_t) a.file].link; };
    std::map<int, std::pair<float, bool>> linked;       // the lowest trim, and whether all are fine as they are
    for (auto& a : all)
        if (linkOf (a) > 0 && ! a.silent)
        {
            auto& l = linked.try_emplace (linkOf (a), std::numeric_limits<float>::max(), true).first->second;
            l.first = juce::jmin (l.first, a.trim);
        }
    for (auto& a : all)
        if (linkOf (a) > 0 && ! a.silent)
        {
            auto& l = linked[linkOf (a)];
            if (l.first < a.trim)
                a.limited = false;      // the other one decides
            a.trim = l.first;
            l.second = l.second && isGood (audioOf (a), instrumentationOf (a.instrument.id), a.trim);
        }
    for (auto& a : all)
    {
        if (! a.silent && (linkOf (a) > 0 ? linked[linkOf (a)].second : isGood (audioOf (a), instrumentationOf (a.instrument.id), a.trim)))
            a.trim = 0;
        addNotes (a, audioOf (a));
    }
    return all;
}

//==============================================================================
int otherSideOf (const Session& session, int index)
{
    /** The name without its side, and which side it is. */
    const auto split = [] (const String& name, String& rest)
    {
        auto words = juce::StringArray::fromTokens (name, " ", "");
        for (int i = words.size(); --i > 0;)
        {
            const auto side = words[i] == "L" || words[i] == "Left" ? -1 : words[i] == "R" || words[i] == "Right" ? 1 : 0;
            if (side != 0)
            {
                words.remove (i);
                rest = words.joinIntoString (" ").toLowerCase();
                return side;
            }
        }
        return 0;
    };
    const auto& s = session.files[(size_t) index];
    String rest, other;
    const auto side = split (s.name.cleanName, rest);
    if (side != 0)
        for (int i = 0; i < (int) session.files.size(); ++i)
            if (auto& o = session.files[(size_t) i]; i != index && o.audio.readable && soundOf (o) == soundOf (s)
                                                     && split (o.name.cleanName, other) == -side && other == rest)
                return i;
    return -1;
}

void linkLevels (Session& session, int a, int b)
{
    auto &first = session.files[(size_t) a], &second = session.files[(size_t) b];
    int highest = 0;
    for (auto& s : session.files)
        highest = juce::jmax (highest, s.link);
    const auto link = first.link > 0 ? first.link : second.link > 0 ? second.link : highest + 1;
    const auto old = second.link;
    for (auto& s : session.files)
        if (old > 0 && s.link == old)
            s.link = link;
    first.link = second.link = link;
}

void unlinkLevels (Session& session, int index)
{
    const auto link = std::exchange (session.files[(size_t) index].link, 0);
    StemFile* last = nullptr;
    int left = 0;
    for (auto& s : session.files)
        if (link > 0 && s.link == link)
        {
            last = &s;
            ++left;
        }
    if (left == 1)          // nobody is linked to itself
        last->link = 0;
}

LevelResult setTrims (Session& session, const std::vector<std::pair<int, float>>& trims, bool keepBalance)
{
    LevelResult result;
    for (auto [i, trim] : trims)
    {
        auto& s = session.files[(size_t) i];
        if (keepBalance && s.mix.fader > faderOff)
            s.mix.fader = juce::jmax (faderOff + 1.0f, std::round ((s.mix.fader + s.mix.trim - trim) * 10.0f) / 10.0f);
        s.mix.trim = trim;
        ++result.set;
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

} // namespace mixprep
