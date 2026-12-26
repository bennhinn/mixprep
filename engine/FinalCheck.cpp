#include "FinalCheck.h"
#include "Buses.h"
#include "Panning.h"
#include "Report.h"
#include <cmath>

namespace mixprep
{
using juce::String;
using juce::StringArray;

namespace
{
    constexpr double moment = SoundMap::momentSeconds;
    constexpr size_t all = (size_t) SoundMap::loudness;

    double decibels (double power)      { return power > 1.0e-20 ? 10.0 * std::log10 (power) : -200.0; }
    String number (double x, int places = 0)   { return places > 0 ? String (x, places) : String (juce::roundToInt (x)); }

    /** "Kick, Snare and 3 others" */
    String listed (const StringArray& names, int most = 3)
    {
        String text;
        const auto shown = names.size() <= most + 1 ? names.size() : most;
        for (int i = 0; i < shown; ++i)
            text << (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") << names[i];
        if (shown < names.size())
            text << " and " << names.size() - shown << " others";
        return text;
    }

    struct Heard
    {
        Heard (const StemFile& f, const SoundMap& map, const SideGains& g, const String& k)
            : file (&f), gains (g), kind (k), plays (soundOf (map).counts), moments (map.moments.size()), hits (map.moments.size())
        {
            for (size_t t = 0; t < moments.size(); ++t)
            {
                double left = 0, right = 0;
                for (size_t r = 0; r < moments[t].size(); ++r)
                {
                    const auto& power = map.moments[t].power[r];
                    moments[t][r] = power.through (gains);
                    if (r < (size_t) numRanges)
                    {
                        left += power.left;
                        right += power.right;
                    }
                }
                // A hit is over long before the moment is, so its average says too little. 12 dB is usual for what is held.
                const auto peak = (double) map.moments[t].peak;
                hits[t] = (float) juce::jlimit (0.0, 12.0, decibels (peak * peak) - decibels (juce::jmax (left, right)) - 12.0);
            }
        }

        const StemFile* file;
        SideGains gains;
        String kind;                    // of instrument
        std::vector<bool> plays;        // the moments in which it isn't paused
        std::vector<std::array<Power, (size_t) numRanges + 1>> moments;     // as it sounds in the mix
        std::vector<float> hits;        // dB that short hits stand out more than their average says

        bool isKind (std::initializer_list<const char*> kinds) const
        {
            return std::any_of (kinds.begin(), kinds.end(), [this] (auto* k) { return kind == k; });
        }
        Power at (size_t t, size_t range) const     { return t < moments.size() ? moments[t][range] : Power(); }
        bool playsAt (size_t t) const               { return t < plays.size() && plays[t]; }
        /** How much there is of it, without weighing it like the ear does. */
        double plain (size_t t) const
        {
            double sum = 0;
            for (size_t r = 0; r < (size_t) numRanges; ++r)
                sum += at (t, r).sum();
            return sum;
        }
    };

    struct Mix
    {
        const Session& session;
        std::vector<Heard> stems;       // only those that can be heard
        SoundMap map;
        Sound sound;
        size_t length = 0;              // moments
        Genre genre;

        double seconds() const          { return (double) length * moment; }

        StringArray pathsOf (const std::vector<const Heard*>& some) const
        {
            StringArray paths;
            for (auto* h : some)
                paths.add (h->file->relativePath);
            return paths;
        }

        /** Somewhat longer than what it is about, so there is something to listen to. */
        void place (CheckPoint& p, double from, double to) const
        {
            const auto more = juce::jmax (0.0, 6.0 - (to - from)) / 2;
            p.from = juce::jlimit (0.0, juce::jmax (0.0, seconds() - 1.0), from - juce::jmax (1.0, more));
            p.to = juce::jlimit (p.from + 1.0, juce::jmax (p.from + 1.0, seconds()), to + juce::jmax (1.0, more));
        }

        /** The part of this many moments in which there is the most of something. */
        void placeAtMost (CheckPoint& p, const std::vector<double>& amount, size_t size = 15) const
        {
            size = juce::jmin (size, amount.size());
            double sum = 0, most = -1;
            size_t best = 0;
            for (size_t t = 0; t < amount.size(); ++t)
            {
                sum += amount[t] - (t >= size ? amount[t - size] : 0.0);
                if (t + 1 >= size && sum > most * 1.0000001)
                {
                    most = sum;
                    best = t + 1 - size;
                }
            }
            place (p, (double) best * moment, (double) (best + size) * moment);
        }

        /** The stems with the most of something, as long as they matter. */
        std::vector<const Heard*> most (const std::function<double (const Heard&)>& amount, size_t limit = 2) const
        {
            std::vector<std::pair<double, const Heard*>> found;
            double total = 0;
            for (auto& h : stems)
                if (const auto x = amount (h); x > 0)
                {
                    found.push_back ({ x, &h });
                    total += x;
                }
            std::stable_sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.first > b.first; });
            std::vector<const Heard*> result;
            for (auto& f : found)
                if (result.size() < limit && (result.empty() || f.first > total * 0.12))
                    result.push_back (f.second);
            return result;
        }
    };

    StringArray namesOf (const std::vector<const Heard*>& some)
    {
        StringArray names;
        for (auto* h : some)
            names.add (h->file->name.cleanName);
        return names;
    }

    String idOf (const char* check, StringArray paths)
    {
        paths.sort (false);
        return String (check) + ":" + paths.joinIntoString ("|");
    }

    //==============================================================================
    /** Points for later aren't problems. */
    void setState (Check& c)
    {
        std::stable_sort (c.points.begin(), c.points.end(), [] (auto& a, auto& b) { return ! a.later && b.later; });
        c.state = c.points.empty() ? Check::State::good : c.points.front().later ? Check::State::later : Check::State::look;
    }

    /** What the plug-ins get. They come before the fader, so only the trim counts. */
    Check levels (const Session& session, const LevelTargets& targets)
    {
        constexpr float limit = 6.0f;
        Check c;
        c.name = "Level into plug-ins";
        struct Side { StringArray paths, names; float most = 0; } loud, quiet;
        for (auto& a : adviseLevels (session, targets))
        {
            const auto& s = session.files[(size_t) a.file];
            const auto bus = session.buses.find (s.name.group);
            if (a.silent || s.mix.mute || s.mix.fader <= faderOff || (bus != session.buses.end() && (bus->second.mute || bus->second.fader <= faderOff)))
                continue;
            const auto above = s.mix.trim - a.trim;
            if (std::abs (above) <= limit)
                continue;
            auto& side = above > 0 ? loud : quiet;
            side.paths.add (s.relativePath);
            side.names.add (s.name.cleanName);
            side.most = juce::jmax (side.most, std::abs (above));
        }
        for (auto* side : { &loud, &quiet })
        {
            if (side->paths.isEmpty())
                continue;
            const bool one = side->paths.size() == 1, tooLoud = side == &loud;
            CheckPoint p;
            p.id = idOf (tooLoud ? "hot" : "quiet", side->paths);
            p.stems = side->paths;
            p.levels = true;
            p.text << listed (side->names) << (one ? " is " : " are up to ") << number (side->most) << " dB " << (tooLoud ? "louder" : "quieter") << " than plug-ins expect from "
                   << (one ? "its" : "their") << " kind, so a compressor would " << (tooLoud ? "work too hard" : "hardly react") << ". Set levels fixes that; the faders come after the plug-ins.";
            c.points.push_back (p);
        }
        setState (c);
        const auto num = loud.paths.size() + quiet.paths.size();
        c.value = num == 0 ? String ("Right") : String (num) + (quiet.paths.isEmpty() ? " too loud" : loud.paths.isEmpty() ? " too quiet" : " are off");
        if (num == 0)
            c.text = "Every stem is within 6 dB of the usual level for its kind, so compressors, EQs and amp sims get what they expect.";
        return c;
    }

    /** What plug-ins on Main get. They come before its fader. */
    Check headroom (const Mix& mix, bool stemsTooLoud)
    {
        Check c;
        c.name = "Room on Main";
        float peak = 0;
        size_t where = 0;
        for (size_t t = 0; t < mix.length; ++t)
            if (mix.map.moments[t].peak > peak)
            {
                peak = mix.map.moments[t].peak;
                where = t;
            }
        const auto after = juce::Decibels::gainToDecibels ((double) peak, -200.0);
        const auto before = after - mix.session.mainFader;
        const bool over = after > 0, tight = before > -5.0;
        const auto shown = tight || ! over ? before : after;
        c.value = shown > 0 ? number (juce::jmax (0.1, shown), 1) + " dB over" : number (juce::jmax (0.0, -shown), 1) + " dB left";
        if (! over && ! tight)
        {
            c.text << "The highest peak stays " << number (-before, 1) << " dB below the top" << (juce::exactlyEqual (mix.session.mainFader, 0.0f) ? "" : ", before the Main fader") << ". "
                   << (before < -30 ? "That is very quiet, but it does no harm." : "That leaves room for what your plug-ins add.");
            return c;
        }
        c.state = over ? Check::State::fix : Check::State::look;
        const auto minus = String (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
        const auto loudest = mix.most ([&] (const Heard& h) { return h.plain (where); });
        CheckPoint p;
        p.id << (! tight ? "main " : over ? "over " : "tight ") << (int) std::ceil (shown);     // when it gets worse, it counts again
        p.stems = mix.pathsOf (loudest);
        mix.place (p, (double) where * moment, (double) (where + 1) * moment);
        if (! tight)
            p.text << "The stems leave enough room, but the Main fader pushes the loudest moment " << number (juce::jmax (0.1, after), 1) << " dB over the top, so it can distort. Pull Main down to "
                   << number (juce::jmax (-99.0, mix.session.mainFader - std::ceil (after + 1.0)), 1).replace ("-", minus) << " dB.";
        else
        {
            p.text << "The loudest moment " << (before > 0 ? "goes " + number (juce::jmax (0.1, before), 1) + " dB over the top" : "leaves only " + number (juce::jmax (0.0, -before), 1) + " dB of room")
                   << ", mostly from " << listed (namesOf (loudest)) << ". " << (over ? "It can distort. " : before > 0 ? "The Main fader comes after the plug-ins, so it doesn't help them. " : "About 6 dB is a good start. ")
                   << (stemsTooLoud ? "Use Set levels first, for the stems that are too loud." : "Press Ctrl+A and pull one stem's fader down " + number (std::ceil (before + 6.0)) + " dB: all follow, so the balance stays.");
        }
        c.points.push_back (p);
        return c;
    }

    Check vocal (const Mix& mix)
    {
        Check c;
        c.name = "Lead vocal";
        std::vector<const Heard*> voices;
        for (auto& h : mix.stems)
            if (h.isKind ({ "lead_vocal" }))
                voices.push_back (&h);
        if (voices.empty())
        {
            c.state = Check::State::skipped;
            c.value = "None";
            c.text = "No lead vocal can be heard in this mix. If there is one, choose \"Lead vocal\" for it in Set levels.";
            return c;
        }

        // How loud the voices and all the others are, in every moment in which there is singing.
        std::vector<double> voice (mix.length), others (mix.length);
        SoundMap sung;
        sung.moments.resize (mix.length);
        for (size_t t = 0; t < mix.length; ++t)
            for (auto& h : mix.stems)
            {
                const auto power = h.at (t, all);
                if (h.isKind ({ "lead_vocal" }))
                {
                    voice[t] += power.sum();
                    sung.moments[t].power[all] += power;
                }
                else
                    others[t] += power.sum();
            }
        const auto sings = soundOf (sung).counts;
        double voiceSum = 0, othersSum = 0;
        for (size_t t = 0; t < mix.length; ++t)
            if (sings[t])
            {
                voiceSum += voice[t];
                othersSum += others[t];
            }
        if (voiceSum <= 0)
        {
            c.state = Check::State::skipped;
            c.value = "Silent";
            c.text = "The lead vocal is too quiet to hear.";
            return c;
        }
        // How far the voice is above the rest in parts of 4 seconds, and most of the time.
        constexpr size_t part = 10;
        std::vector<std::pair<size_t, double>> parts;
        for (size_t t = 0; t + part <= mix.length; ++t)
        {
            double v = 0, o = 0;
            int num = 0;
            for (auto k = t; k < t + part; ++k)
                if (sings[k])
                {
                    v += voice[k];
                    o += others[k];
                    ++num;
                }
            if (num >= 6)
                parts.push_back ({ t, juce::jlimit (-60.0, 60.0, decibels (v) - decibels (o)) });
        }
        auto level = juce::jlimit (-60.0, 60.0, decibels (voiceSum) - decibels (othersSum));
        if (! parts.empty())
        {
            auto sorted = parts;
            const auto middle = sorted.begin() + (std::ptrdiff_t) (sorted.size() / 2);
            std::nth_element (sorted.begin(), middle, sorted.end(), [] (auto& a, auto& b) { return a.second < b.second; });
            level = middle->second;
        }
        const auto usual = usualVocalLevel (mix.genre);
        const auto names = listed (namesOf (voices), 1);
        const String isAre (voices.size() == 1 ? " is " : " are ");
        const auto competing = [&] (size_t from, size_t to)
        {
            return mix.most ([&] (const Heard& h)
            {
                double sum = 0;
                // Where words are: 500 Hz to 6 kHz.
                if (! h.isKind ({ "lead_vocal" }))
                    for (auto t = from; t < to; ++t)
                        if (sings[t])
                            sum += h.at (t, 2).sum() + h.at (t, 3).sum();
                return sum;
            });
        };
        const auto pointWith = [&] (const char* id, const std::vector<const Heard*>& against)
        {
            CheckPoint p;
            auto stems = voices;
            stems.insert (stems.end(), against.begin(), against.end());
            p.id = idOf (id, mix.pathsOf (voices));
            p.stems = mix.pathsOf (stems);
            return p;
        };

        if (level < usual - 5.0)
        {
            c.state = Check::State::look;
            c.value = "Behind";
            const auto against = competing (0, mix.length);
            auto p = pointWith ("behind", against);
            p.text << names << isAre << number (-level) << " dB quieter than everything else together, most of the time. A good start is "
                   << (usual < -1 ? "about 2 dB quieter." : "about equally loud.") << " Push " << (voices.size() == 1 ? "it" : "them") << " up"
                   << (against.empty() ? String (".") : ", or pull down what covers the words most: " + listed (namesOf (against)) + ".");
            mix.placeAtMost (p, voice);
            c.points.push_back (p);
            return c;
        }
        if (level > usual + 9.0)
        {
            c.state = Check::State::look;
            c.value = "Far in front";
            if (level >= 59)
            {
                c.state = Check::State::good;
                c.value = "Alone";
                c.text = "Nothing else plays while the lead vocal sings.";
                return c;
            }
            auto p = pointWith ("in front", {});
            p.text << names << isAre << number (level) << " dB louder than everything else together, so the band sounds small. A good start is about equally loud, so pull " << (voices.size() == 1 ? "it" : "them") << " down.";
            mix.placeAtMost (p, voice);
            c.points.push_back (p);
            return c;
        }

        // The parts in which it is much further behind than in the rest of the song.
        // No fader solves that, because it stays where it is for the whole song.
        struct Sink { size_t from, to; double worst; };
        std::vector<Sink> sinks;
        for (auto [t, here] : parts)
        {
            if (here > usual - 6.0 || here > level - 4.0)
                continue;
            if (! sinks.empty() && t <= sinks.back().to + 5)
            {
                sinks.back().to = t + part;
                sinks.back().worst = juce::jmin (sinks.back().worst, here);
            }
            else
                sinks.push_back ({ t, t + part, here });
        }
        if (! sinks.empty())
        {
            std::stable_sort (sinks.begin(), sinks.end(), [] (auto& a, auto& b) { return a.worst < b.worst; });
            sinks.resize (juce::jmin ((size_t) 4, sinks.size()));
            std::sort (sinks.begin(), sinks.end(), [] (auto& a, auto& b) { return a.from < b.from; });
            c.value = "Sinks";
            const auto sungAt = [&] (size_t from, size_t to)
            {
                double sum = 0;
                int num = 0;
                for (auto t = from; t < to; ++t)
                    if (sings[t])
                    {
                        sum += voice[t];
                        ++num;
                    }
                return decibels (sum / juce::jmax (1, num));
            };
            const auto usually = sungAt (0, mix.length);
            for (auto& s : sinks)
            {
                const auto against = competing (s.from, s.to);
                auto p = pointWith ("sinks", against);
                p.id << "@" << (int) (s.from * moment / 10);
                p.text << "At " << formatTime ((double) s.from * moment) << " " << names << (voices.size() == 1 ? " drops to " : " drop to ") << number (-s.worst)
                       << " dB below the rest; most of the time it is " << (level < -0.5 ? number (-level) + " dB below." : level > 0.5 ? number (level) + " dB above." : String ("just as loud."))
                       << " For later: ";
                if (usually - sungAt (s.from, s.to) > 3.0)
                    p.text << "the singing itself is quieter there, so clip gain or compression evens it out.";
                else
                    p.text << "volume automation, or some EQ on " << (against.empty() ? String ("what covers it.") : listed (namesOf (against)) + ".");
                p.later = true;
                p.from = juce::jmax (0.0, (double) s.from * moment - 1.0);
                p.to = juce::jmin (mix.seconds(), (double) s.to * moment + 1.0);
                c.points.push_back (p);
            }
            setState (c);
            return c;
        }
        c.value = "Clear";
        c.text << names << (level > 1.0 ? isAre + number (level) + " dB louder than" : level < -1.0 ? isAre + number (-level) + " dB quieter than" : isAre + "about as loud as")
               << " everything else together, and it never drops far below that. That is a good start.";
        return c;
    }

    //==============================================================================
    /** Whether two of them are layers of one sound, such as backing vocals or the microphones on a drum. */
    bool sameKind (const Heard& a, const Heard& b)      { return a.kind == b.kind && soundOf (*a.file) == soundOf (*b.file); }

    Check buried (const Mix& mix)
    {
        Check c;
        c.name = "Buried stems";
        constexpr double limit = -18.0, covered = -14.0;

        std::vector<std::array<double, (size_t) numRanges>> total (mix.length);
        for (size_t t = 0; t < mix.length; ++t)
        {
            total[t].fill (0);
            for (auto& h : mix.stems)
                for (size_t r = 0; r < (size_t) numRanges; ++r)
                    total[t][r] += h.at (t, r).sum();
        }
        std::vector<std::pair<double, const Heard*>> found;
        std::vector<const Heard*> layers;
        for (auto& h : mix.stems)
        {
            layers.clear();
            for (auto& o : mix.stems)
                if (sameKind (h, o))
                    layers.push_back (&o);
            std::vector<double> clear;      // for every moment, how far it stands out in the range where it does so most
            for (size_t t = 0; t < mix.length; ++t)
            {
                if (! h.playsAt (t))
                    continue;
                const auto own = h.plain (t);
                double best = -200;
                for (size_t r = 0; r < (size_t) numRanges; ++r)
                {
                    const auto here = h.at (t, r).sum();
                    if (here < own * 0.01 || here <= 0)     // nobody hears a stem by this
                        continue;
                    best = juce::jmax (best, decibels (here) - decibels (juce::jmax (0.0, total[t][r] - here)));
                    // Layers are heard as one, so one of twenty voices isn't buried when the choir isn't. It
                    // still is when it is much quieter than the others.
                    double together = 0;
                    int num = 0;
                    for (auto* l : layers)
                        if (const auto x = l->at (t, r).sum(); x > 0)
                        {
                            together += x;
                            num += l->playsAt (t);
                        }
                    if (num > 1)
                        best = juce::jmax (best, decibels (together) - decibels (juce::jmax (0.0, total[t][r] - together))
                                                     + juce::jmin (0.0, decibels (here) - decibels (together / num)));
                }
                clear.push_back (best + h.hits[t]);
            }
            if (clear.empty())
                continue;
            // Its best moments count, so a short solo or an intro is enough.
            const auto place = clear.begin() + (std::ptrdiff_t) ((double) (clear.size() - 1) * 0.9);
            std::nth_element (clear.begin(), place, clear.end());
            if (*place < covered)
                found.push_back ({ *place, &h });
        }
        if (found.empty())
        {
            c.value = "None";
            c.text = "Every stem comes through somewhere. None is far below the others all the time.";
            return c;
        }
        std::stable_sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        int num = 0, notes = 0;
        for (auto& [clear, h] : found)
        {
            CheckPoint p;
            p.later = clear >= limit;
            if (p.later && ++notes > 3)
                break;
            num += ! p.later;
            p.id = idOf (p.later ? "covered" : "buried", { h->file->relativePath });
            p.stems.add (h->file->relativePath);
            if (p.later)
            {
                // Who is there, in the ranges that it needs most.
                const auto over = mix.most ([&, own = h] (const Heard& o)
                {
                    double sum = 0;
                    if (! sameKind (o, *own))
                        for (size_t t = 0; t < mix.length; ++t)
                            if (own->playsAt (t))
                                if (const auto whole = own->plain (t); whole > 0)
                                    for (size_t r = 0; r < (size_t) numRanges; ++r)
                                        sum += o.at (t, r).sum() * own->at (t, r).sum() / whole;
                    return sum;
                });
                p.stems.addArray (mix.pathsOf (over));
                p.text << h->file->name.cleanName << " comes through, but only just: even at its clearest it is " << number (-clear) << " dB below what plays around it. For later: some EQ on "
                       << (over.empty() ? String ("what covers it") : listed (namesOf (over))) << " makes room.";
            }
            else
                p.text << h->file->name.cleanName << " hardly comes through. Even at its clearest it is " << number (juce::jmin (60.0, -clear))
                       << " dB below what plays around it. Push it up, or mute it if the song doesn't need it.";
            std::vector<double> amount (mix.length);
            for (size_t t = 0; t < mix.length; ++t)
                amount[t] = h->plain (t);
            mix.placeAtMost (p, amount);
            c.points.push_back (p);
        }
        c.value = num > 0 ? String (num) : String ("None");
        setState (c);
        return c;
    }

    //==============================================================================
    Check lowEnd (const Mix& mix)
    {
        Check c;
        c.name = "Kick and bass";
        std::vector<const Heard*> kicks, basses, rest;
        for (auto& h : mix.stems)
        {
            if (h.isKind ({ "kick" }))                      kicks.push_back (&h);
            else if (h.isKind ({ "bass", "synth_bass" }))   basses.push_back (&h);
            // The other microphones on a kit hear the kick as well.
            else if (! h.isKind ({ "snare", "toms", "cymbals", "percussion", "drum_loop" }))
                rest.push_back (&h);
        }
        const auto lowOf = [] (const std::vector<const Heard*>& some, size_t t)
        {
            double sum = 0;
            for (auto* h : some)
                sum += h->at (t, 0).sum();
            return sum;
        };
        double kick = 0, bass = 0, both = 0, others = 0;
        std::vector<double> together (mix.length), other (mix.length);
        for (size_t t = 0; t < mix.length; ++t)
        {
            const auto k = lowOf (kicks, t), b = lowOf (basses, t);
            other[t] = lowOf (rest, t);
            both += k + b;
            others += other[t];
            const auto plays = [t] (auto* h) { return h->playsAt (t); };
            if (std::any_of (kicks.begin(), kicks.end(), plays) && std::any_of (basses.begin(), basses.end(), plays))
            {
                kick += k;
                bass += b;
                together[t] = juce::jmin (k * 4.0, b);      // where there is much of both
            }
        }
        const bool comparable = kick > 0 && bass > 0;
        // A kick only sounds for part of the time, so its average is lower when both feel the same.
        const auto difference = comparable ? decibels (kick) - decibels (bass) : 0.0;
        auto stems = kicks;
        stems.insert (stems.end(), basses.begin(), basses.end());
        const auto kickNames = listed (namesOf (kicks), 1), bassNames = listed (namesOf (basses), 1);
        if (comparable && (difference < -14.0 || difference > 8.0))
        {
            const bool kickHides = difference < 0;
            c.value = kickHides ? "Kick hidden" : "Bass hidden";
            CheckPoint p;
            p.id = idOf (kickHides ? "kick hidden" : "bass hidden", mix.pathsOf (stems));
            p.stems = mix.pathsOf (stems);
            p.text << "Below 120 Hz, " << (kickHides ? bassNames + (basses.size() == 1 ? " is " : " are ") : kickNames + (kicks.size() == 1 ? " is " : " are "))
                   << number (std::abs (difference)) << " dB stronger on average than " << (kickHides ? kickNames : bassNames) << ", so you may not feel "
                   << (kickHides ? "the kick" : "the bass") << ". Get close with the faders now; EQ can do the rest later.";
            mix.placeAtMost (p, together);
            c.points.push_back (p);
        }
        if (others > both && both > 0 && others > 0)
        {
            const auto loudest = mix.most ([&] (const Heard& h)
            {
                double sum = 0;
                if (std::find (rest.begin(), rest.end(), &h) != rest.end())
                    for (size_t t = 0; t < mix.length; ++t)
                        sum += h.at (t, 0).sum();
                return sum;
            });
            if (c.points.empty())
                c.value = "Crowded";
            CheckPoint p;
            p.later = true;         // a fader would take away the rest of the sound as well
            p.id = idOf ("crowded", mix.pathsOf (loudest));
            p.stems = mix.pathsOf (loudest);
            p.text << "More of the low end comes from " << listed (namesOf (loudest)) << " than from the kick and the bass. For later: if that isn't on purpose, a low cut makes room.";
            mix.placeAtMost (p, other);
            c.points.push_back (p);
        }
        setState (c);
        if (! c.points.empty())
            return c;
        if (! comparable)
        {
            c.state = Check::State::skipped;
            c.value = "Not both";
            c.text = "There is no kick and bass that play together in this mix.";
            return c;
        }
        c.value = "Even";
        c.text << "Below 120 Hz neither covers the other: " << (std::abs (difference) < 1.0 ? String ("on average they are equally strong.")
                                                                 : "on average the " + String (difference < 0 ? "bass" : "kick") + " is " + number (std::abs (difference)) + " dB stronger"
                                                                       + (difference < 0 ? ", because a kick is short." : "."));
        return c;
    }

    //==============================================================================
    double lossOf (const Power& p)      { return monoLoss (p.left, p.right, p.shared); }

    Check mono (const Mix& mix)
    {
        Check c;
        c.name = "In mono";
        Power whole;
        std::array<Power, (size_t) numRanges> parts;
        for (size_t t = 0; t < mix.length; ++t)
        {
            whole += mix.map.moments[t].power[all];
            for (size_t r = 0; r < parts.size(); ++r)
                parts[r] += mix.map.moments[t].power[r];
        }
        const auto loss = lossOf (whole);
        for (auto& h : mix.stems)
        {
            Power own;
            std::vector<double> amount (mix.length);
            for (size_t t = 0; t < mix.length; ++t)
            {
                Power now;
                for (size_t r = 0; r < (size_t) numRanges; ++r)
                    now += h.at (t, r);
                own += now;
                amount[t] = now.sum();
            }
            const auto lost = lossOf (own);
            if (lost <= muchMonoLoss)
                continue;
            CheckPoint p;
            p.id = idOf ("mono", { h.file->relativePath });
            p.stems.add (h.file->relativePath);
            p.text << h.file->name.cleanName << (lost > 12 ? " almost disappears" : " gets " + number (lost, 1) + " dB quieter") << " in mono, as on many phones, because its two sides work against each other. Press Mono to hear it. "
                   << (h.gains.left * h.gains.right < 0 && h.file->mix.flipLeft != h.file->mix.flipRight ? "Only one of its sides is flipped: check that." : lost > 12 ? "Try flipping one side." : "A smaller width in Set panning helps.");
            mix.placeAtMost (p, amount);
            c.points.push_back (p);
        }
        // Two stems can also cancel each other, such as the two sides of one thing.
        for (size_t r = 0; r < parts.size() && c.points.empty(); ++r)
            if (const auto lost = lossOf (parts[r]); lost > 4.0 && decibels (parts[r].sum()) > decibels (whole.sum()) - 20.0)
            {
                const auto loudest = mix.most ([&] (const Heard& h)
                {
                    double sum = 0;
                    for (size_t t = 0; t < mix.length; ++t)
                        sum += std::abs (h.at (t, r).left - h.at (t, r).right);     // away from the middle
                    return sum;
                });
                CheckPoint p;
                p.id = "mono range " + String ((int) r);
                p.stems = mix.pathsOf (loudest);
                p.text << "The " << String (ranges()[r].name).toLowerCase() << (r == 0 ? " gets " : " get ") << number (lost, 1) << " dB quieter in mono, so stems on the left cancel stems on the right"
                       << (loudest.empty() ? String (".") : ". " + listed (namesOf (loudest)) + (loudest.size() == 1 ? " is" : " are") + " strongest there.") << " Press Mono to hear it, and try Check polarity.";
                std::vector<double> amount (mix.length);
                for (size_t t = 0; t < mix.length; ++t)
                    amount[t] = mix.map.moments[t].power[r].sum();
                mix.placeAtMost (p, amount);
                c.points.push_back (p);
            }
        if (! c.points.empty())
        {
            c.state = Check::State::look;
            c.value = c.points.front().stems.size() == 1 ? String ((int) c.points.size()) + (c.points.size() == 1 ? " stem" : " stems") : String ("Loses some");
            return c;
        }
        c.value = "Holds";
        c.text << (loss < 0.25 ? String ("The mix is almost the same in mono,") : "In mono the mix gets " + number (loss, 1) + " dB quieter, which is normal,") << " and no stem disappears.";
        return c;
    }

    //==============================================================================
    Check sides (const Mix& mix)
    {
        Check c;
        c.name = "Left and right";
        double left = 0, right = 0;
        for (size_t t = 0; t < mix.length; ++t)
            if (mix.sound.counts[t])
            {
                left += mix.map.moments[t].power[all].left;
                right += mix.map.moments[t].power[all].right;
            }
        const auto difference = juce::jlimit (-40.0, 40.0, decibels (right) - decibels (left));
        const bool toRight = difference > 0;
        if (std::abs (difference) < 1.5)
        {
            c.value = "Even";
            c.text = std::abs (difference) < 0.75 ? String ("Both sides are equally loud over the whole song.")
                                                  : String (toRight ? "Right" : "Left") + " is only " + number (std::abs (difference), 1) + " dB louder over the whole song.";
            return c;
        }
        c.state = Check::State::look;
        c.value = String (toRight ? "Right +" : "Left +") + number (std::abs (difference), 1);
        const auto lean = [toRight] (const Power& p) { return toRight ? (double) p.right - p.left : (double) p.left - p.right; };
        const auto loudest = mix.most ([&] (const Heard& h)
        {
            double sum = 0;
            for (size_t t = 0; t < mix.length; ++t)
                if (mix.sound.counts[t])
                    sum += lean (h.at (t, all));
            return sum;
        });
        CheckPoint p;
        p.id = idOf (toRight ? "right" : "left", mix.pathsOf (loudest));
        p.stems = mix.pathsOf (loudest);
        p.text << "Over the whole song the " << (toRight ? "right" : "left") << " side is " << number (std::abs (difference), 1) << " dB louder. "
               << (loudest.empty() ? String() : "Most of that comes from " + listed (namesOf (loudest)) + ". ") << "Bring "
               << (loudest.size() == 1 ? "it" : "them") << " down or in a little, or give the other side something to answer.";
        std::vector<double> amount (mix.length);
        for (size_t t = 0; t < mix.length; ++t)
            amount[t] = juce::jmax (0.0, lean (mix.map.moments[t].power[all]));
        mix.placeAtMost (p, amount);
        c.points.push_back (p);
        return c;
    }

    //==============================================================================
    Check looseEnds (const Session& session)
    {
        Check c;
        c.name = "Loose ends";
        const auto add = [&] (const char* id, const StringArray& paths, const String& text)
        {
            c.points.push_back ({ idOf (id, paths), text, paths });
        };
        const auto collect = [&] (const std::function<bool (const StemFile&)>& fits)
        {
            std::pair<StringArray, StringArray> found;
            for (auto& s : session.files)
                if (s.audio.readable && fits (s))
                {
                    found.first.add (s.relativePath);
                    found.second.add (s.name.cleanName);
                }
            return found;
        };
        const auto isAre = [] (const StringArray& a) { return String (a.size() == 1 ? " is " : " are "); };

        for (auto& [group, bus] : session.buses)
            if (bus.mute || bus.fader <= faderOff)
                if (const auto [paths, names] = collect ([g = group] (auto& s) { return s.name.group == g; }); ! paths.isEmpty())
                    add ("bus", paths, "The bus of " + (group.isEmpty() && groupName (session, group) == "Unsorted" ? String ("the unsorted stems") : groupName (session, group)) + (bus.mute ? " is muted" : " is all the way down")
                                           + ", so nothing of it is heard. It goes into the song file like that.");
        if (const auto [paths, names] = collect ([] (auto& s) { return s.mix.mute; }); ! paths.isEmpty())
            add ("muted", paths, listed (names) + isAre (names) + "muted. " + (names.size() == 1 ? "It goes" : "They go") + " into the song file muted.");
        if (const auto [paths, names] = collect ([] (auto& s) { return ! s.mix.mute && s.mix.fader <= faderOff && ! s.audio.isSilent(); }); ! paths.isEmpty())
            add ("down", paths, "The fader of " + listed (names) + " is all the way down.");

        StringArray broken, brokenNames;
        for (auto& s : session.files)
            if (! s.audio.readable)
            {
                broken.add (s.relativePath);
                brokenNames.add (s.file.getFileName());
            }
        if (! broken.isEmpty())
            add ("unreadable", broken, listed (brokenNames) + " can't be read, so " + (broken.size() == 1 ? "it isn't" : "they aren't") + " in the mix or the export.");

        struct Note { const char* code; const char* one; const char* several; };
        for (auto& note : { Note { "invalid_samples", " has corrupt samples. Export it again from where it came from.", " have corrupt samples. Export them again from where they came from." },
                            Note { "clipping", " was clipped when it was recorded or exported. A fader can't repair that, so listen to it alone.", " were clipped when they were recorded or exported. A fader can't repair that, so listen to them alone." },
                            Note { "silent", " is silent from start to end, so you may not need it.", " are silent from start to end, so you may not need them." },
                            Note { "duplicate", " has the same audio as another stem, which makes that part louder. Mute one of them.", " have the same audio as other stems, which makes those parts louder. Mute the extra ones." },
                            Note { "dc_offset", " has a DC offset. For later: a low cut removes it.", " have a DC offset. For later: a low cut removes it." } })
            if (const auto [paths, names] = collect ([&] (auto& s)
                {
                    return ! s.mix.mute && std::any_of (s.issues.begin(), s.issues.end(), [&] (auto& i) { return i.code == note.code; });
                }); ! paths.isEmpty())
            {
                add (note.code, paths, listed (names) + (names.size() == 1 ? note.one : note.several));
                c.points.back().later = String (note.code) == "dc_offset";
            }

        setState (c);
        const auto num = (int) std::count_if (c.points.begin(), c.points.end(), [] (auto& p) { return ! p.later; });
        c.value = num == 0 ? String ("None") : String (num);
        if (c.points.empty())
            c.text = "No stem is muted, silent, clipped or broken, and none is in here twice.";
        return c;
    }
}

//==============================================================================
double usualVocalLevel (Genre genre)
{
    // A balance to start from. Lead vocal against everything else in finished songs, after K. Gerdes and K. Siedenburg, "Lead-vocal level in
    // recordings of popular music 1946-2020": about 1 dB above since 1975, around 0 for rock, and below that for metal.
    return genre == Genre::metal ? -2.0 : genre == Genre::rock ? 0.0 : 1.0;
}

int pointsToLookAt (const Check& c, const juce::StringArray& fine)
{
    return (int) std::count_if (c.points.begin(), c.points.end(), [&] (auto& p) { return ! p.later && ! fine.contains (p.id); });
}

juce::StringArray notesForLater (const std::vector<Check>& checks)
{
    juce::StringArray notes;
    for (auto& c : checks)
        for (auto& p : c.points)
            if (p.later)
            {
                const juce::String later (" For later: ");
                const auto todo = p.text.fromFirstOccurrenceOf (later, false, false);
                notes.add ((p.to > p.from && ! p.text.startsWith ("At ") ? "Around " + formatTime (p.from) + ": " : juce::String())
                           + p.text.upToFirstOccurrenceOf (later, false, false) + " " + todo.substring (0, 1).toUpperCase() + todo.substring (1));
            }
    return notes;
}

std::vector<Check> checkMix (const Session& session, const MixMeasurement& measured, const LevelTargets& targets)
{
    const auto genre = targets.genre;
    const auto now = gainsInMix (session);
    std::vector<SideGains> gains (measured.stems.size(), SideGains { 0, 0 });
    Mix mix { session, {}, {}, {}, 0, genre };
    for (size_t i = 0; i < measured.stems.size(); ++i)
        for (size_t k = 0; k < session.files.size(); ++k)
            if (auto& file = session.files[k]; file.relativePath == measured.stems[i].path)
            {
                gains[i] = now[k];
                const auto& g = gains[i];
                if (std::abs (g.left) + std::abs (g.right) + std::abs (g.leftFromRight) + std::abs (g.rightFromLeft) <= 1.0e-5f)
                    break;
                Heard h (file, measured.stems[i].map, g, instrumentOf (file, genre).id);
                if (std::find (h.plays.begin(), h.plays.end(), true) != h.plays.end())
                    mix.stems.push_back (std::move (h));
                break;
            }
    mix.map = mapOfMix (measured, gains);
    mix.length = mix.map.moments.size();
    mix.sound = soundOf (mix.map);

    std::vector<Check> checks;
    if (mix.sound.any && ! mix.stems.empty())
    {
        const auto level = levels (session, targets);
        const bool tooLoud = std::any_of (level.points.begin(), level.points.end(), [] (auto& p) { return p.id.startsWith ("hot"); });
        checks = { level, headroom (mix, tooLoud), vocal (mix), buried (mix), lowEnd (mix), mono (mix), sides (mix) };
    }
    else
        for (auto* name : { "Level into plug-ins", "Room on Main", "Lead vocal", "Buried stems", "Kick and bass", "In mono", "Left and right" })
            checks.push_back ({ name, "", Check::State::skipped, "Nothing can be heard in this mix.", {} });
    checks.push_back (looseEnds (session));
    return checks;
}

} // namespace mixprep
