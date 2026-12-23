#include "NameParser.h"
#include <set>

namespace mixprep
{
using juce::String;
using juce::StringArray;

namespace
{
    using CF = juce::CharacterFunctions;

    bool isAscii (juce::juce_wchar c, char lo, char hi)  { return c >= (juce::juce_wchar) lo && c <= (juce::juce_wchar) hi; }
    bool isNumber (const String& s)                      { return s.isNotEmpty() && s.containsOnly ("0123456789"); }

    struct Match { const Instrument* instrument = nullptr; bool plural = false; };

    /** Finds a phrase, also accepting a plural ("Claps", "BVs"). */
    Match lookUp (const NamingRules& rules, const String& phrase)
    {
        if (auto* i = rules.findInstrument (phrase))
            return { i, false };

        if (phrase.length() > 2 && phrase.endsWithChar ('s') && ! phrase.endsWith ("ss"))
            if (auto* i = rules.findInstrument (phrase.dropLastCharacters (1)))
                return { i, ! i->label.endsWithChar ('s') };

        return {};
    }

    bool isKnownWord (const NamingRules& rules, const String& word)
    {
        const auto w = word.toLowerCase();
        return lookUp (rules, w).instrument != nullptr || rules.findQualifier (w) != nullptr || rules.isIgnored (w);
    }

    /** Splits "LeadVox" and "Kick01" at case and digit boundaries. */
    StringArray splitAtBoundaries (const String& word)
    {
        StringArray parts;
        String current;
        const auto n = word.length();

        for (int i = 0; i < n; ++i)
        {
            const auto c = word[i];
            if (i > 0)
            {
                const auto p = word[i - 1];
                const bool camel = CF::isLowerCase (p) && CF::isUpperCase (c);
                const bool acronymEnd = CF::isUpperCase (p) && CF::isUpperCase (c)
                                        && i + 1 < n && CF::isLowerCase (word[i + 1]);
                if (camel || acronymEnd || CF::isDigit (p) != CF::isDigit (c))
                {
                    parts.add (current);
                    current.clear();
                }
            }
            current += c;
        }
        parts.add (current);
        return parts;
    }

    /** Splits run-together lower-case words such as "kickin" or "snaretop". The first part
        must be an instrument and every part must be known, so ordinary words stay whole. */
    StringArray splitJoined (const NamingRules& rules, const String& word)
    {
        const auto w = word.toLowerCase();
        for (int len = w.length() - 2; len >= 3; --len)
        {
            const auto head = w.substring (0, len), tail = w.substring (len);
            const auto match = lookUp (rules, head);
            if (match.instrument != nullptr && match.instrument->strength != Strength::weak && isKnownWord (rules, tail))
                return { head, tail };
        }
        if (w.startsWith ("lead") && isKnownWord (rules, w.substring (4)))
            return { "lead", w.substring (4) };
        return { word };
    }

    StringArray tokenise (const NamingRules& rules, const String& text)
    {
        static const String separators ("_-–—. ()[]{},;+&~=@!\t/\\:*?\"<>|");
        StringArray tokens;

        for (auto& word : StringArray::fromTokens (text, separators, ""))
        {
            if (word.isEmpty())
                continue;
            if (isNumber (word) || isKnownWord (rules, word))
            {
                tokens.add (word);
                continue;
            }

            auto parts = splitAtBoundaries (word);
            if (parts.size() == 1)
                parts = splitJoined (rules, word);

            // Only split when it reveals something: "SM57" and "McCartney" stay whole.
            bool useful = false;
            for (auto& p : parts)
                useful = useful || isKnownWord (rules, p);

            if (useful && parts.size() > 1)
                for (auto& p : parts)
                    tokens.addArray (isNumber (p) || isKnownWord (rules, p) ? StringArray (p) : splitJoined (rules, p));
            else
                tokens.add (word);
        }
        return tokens;
    }

    bool isTempoOrVersion (const String& t)
    {
        const auto w = t.toLowerCase();
        return (w.endsWith ("bpm") && isNumber (w.dropLastCharacters (3)))
            || (w.startsWithChar ('v') && isNumber (w.substring (1)))
            || w == "bpm";
    }

    bool isKeySignature (const String& t)
    {
        static const StringArray endings { "m", "min", "maj", "minor", "major" };
        if (t.length() < 2 || ! isAscii (t[0], 'A', 'G'))
            return false;
        auto rest = t.substring (1);
        if (rest.startsWithChar ('#') || rest.startsWithChar ('b'))
            rest = rest.substring (1);
        return endings.contains (rest);
    }

    /** Drops track numbers such as "01" from the front, but not "808" or "12 String". */
    void dropLeadingNumbers (const NamingRules& rules, StringArray& t)
    {
        while (t.size() > 1 && isNumber (t[0]) && t[0].length() <= 3
               && lookUp (rules, t[0]).instrument == nullptr
               && lookUp (rules, (t[0] + " " + t[1]).toLowerCase()).instrument == nullptr)
            t.remove (0);
    }

    String displayWord (const String& t)
    {
        if (isNumber (t))
        {
            const auto trimmed = t.trimCharactersAtStart ("0");
            return trimmed.isEmpty() ? "0" : trimmed;
        }
        const bool allLower = t == t.toLowerCase();
        const bool shouting = t == t.toUpperCase() && t.length() > 4 && ! t.containsAnyOf ("0123456789");
        return allLower || shouting ? t.substring (0, 1).toUpperCase() + t.substring (1).toLowerCase() : t;
    }

    enum class Detail { normal, keepNumbers, keepEverything };

    struct Classified
    {
        String name;
        const Instrument* instrument = nullptr;
    };

    Classified classify (const NamingRules& rules, const StringArray& tokens, Detail detail)
    {
        struct Piece { String text; Match match; };
        std::vector<Piece> pieces;

        for (int i = 0; i < tokens.size();)
        {
            // Longest phrase first, so "Bass Drum" is a kick rather than a bass.
            Match match;
            int used = 0;
            for (int len = juce::jmin (rules.getLongestPhrase(), tokens.size() - i); len > 0 && used == 0; --len)
            {
                match = lookUp (rules, tokens.joinIntoString (" ", i, len).toLowerCase());
                if (match.instrument != nullptr)
                    used = len;
            }
            if (used > 0)
            {
                pieces.push_back ({ match.instrument->label + (match.plural ? "s" : ""), match });
                i += used;
                continue;
            }

            const auto& t = tokens[i++];
            const auto lower = t.toLowerCase();

            if (detail != Detail::keepEverything)
            {
                const bool tempoNumber = isNumber (t) && i < tokens.size() && tokens[i].equalsIgnoreCase ("bpm");
                if (rules.isIgnored (lower) || isTempoOrVersion (t) || isKeySignature (t) || tempoNumber)
                    continue;
                // "03" is a take or export counter; "2" in "Gtr 2" is part of the name.
                if (isNumber (t) && (t.length() > 4 || (detail == Detail::normal && t.startsWithChar ('0'))))
                    continue;
            }

            if (auto* q = rules.findQualifier (lower))
                pieces.push_back ({ *q, {} });
            else
                pieces.push_back ({ displayWord (t), {} });
        }

        Classified result;
        // The strongest word wins. On a tie the last does: a "Bass Vocal" is a vocal.
        for (auto& p : pieces)
            if (auto* inst = p.match.instrument)
                if (result.instrument == nullptr || inst->strength >= result.instrument->strength)
                    if (! (inst->generic && result.instrument != nullptr && result.instrument->group == inst->group))
                        result.instrument = inst;

        StringArray words;
        for (auto& p : pieces)
        {
            auto* inst = p.match.instrument;
            const bool redundant = inst != nullptr && inst->generic && inst != result.instrument
                                   && result.instrument->group == inst->group;
            if (! redundant && (words.isEmpty() || words[words.size() - 1] != p.text))
                words.add (p.text);
        }
        result.name = words.joinIntoString (" ");
        return result;
    }

    bool startsWith (const StringArray& t, const StringArray& prefix)
    {
        if (t.size() <= prefix.size())
            return false;
        for (int i = 0; i < prefix.size(); ++i)
            if (! t[i].equalsIgnoreCase (prefix[i]))
                return false;
        return true;
    }

    /** Finds a song or artist title that most files start with. */
    StringArray findSharedPrefix (const NamingRules& rules, const std::vector<StringArray>& all)
    {
        constexpr size_t minFiles = 4;
        if (all.size() < minFiles)
            return {};

        const auto sharedBy = [&] (const StringArray& prefix)
        {
            return (size_t) std::count_if (all.begin(), all.end(), [&] (auto& t) { return startsWith (t, prefix); });
        };
        const auto isCommon = [&] (size_t n) { return n >= minFiles && n * 5 >= all.size() * 4; };

        // Grow the prefix from any file that leads to a common one.
        StringArray prefix;
        for (auto& candidate : all)
        {
            StringArray grown;
            for (int i = 0; i + 1 < candidate.size(); ++i)
            {
                auto next = grown;
                next.add (candidate[i]);
                if (! isCommon (sharedBy (next)))
                    break;
                grown = next;
            }
            if (grown.size() > prefix.size())
                prefix = grown;
        }

        // "Vox Lead, Vox Double..." shares a real instrument word, while "Bass Down Low - Kick"
        // shares a song title. Only a title leaves names that still sort into several groups.
        while (! prefix.isEmpty())
        {
            const auto own = classify (rules, prefix, Detail::normal);
            bool hasQualifier = false;
            for (auto& t : prefix)
                hasQualifier = hasQualifier || rules.findQualifier (t.toLowerCase()) != nullptr;

            if (own.instrument == nullptr && ! hasQualifier)
                return prefix;

            std::set<String> groups;
            size_t sorted = 0, total = 0;
            for (auto t : all)
                if (startsWith (t, prefix))
                {
                    t.removeRange (0, prefix.size());
                    ++total;
                    if (auto* inst = classify (rules, t, Detail::normal).instrument)
                    {
                        ++sorted;
                        groups.insert (inst->group);
                    }
                }
            if (groups.size() >= 2 && sorted * 2 >= total)
                return prefix;

            prefix.remove (prefix.size() - 1);
        }
        return {};
    }
}

std::vector<ParsedName> parseNames (const std::vector<NameInput>& inputs, const NamingRules& rules)
{
    std::vector<StringArray> tokens;
    for (auto& in : inputs)
    {
        tokens.push_back (tokenise (rules, in.stem));
        dropLeadingNumbers (rules, tokens.back());
    }

    const auto prefix = findSharedPrefix (rules, tokens);
    if (! prefix.isEmpty())
        for (auto& t : tokens)
            if (startsWith (t, prefix))
            {
                t.removeRange (0, prefix.size());
                dropLeadingNumbers (rules, t);
            }

    std::vector<ParsedName> results;
    for (size_t i = 0; i < inputs.size(); ++i)
    {
        ParsedName r;
        r.original = inputs[i].stem;

        auto c = classify (rules, tokens[i], Detail::normal);
        r.cleanName = c.name;
        if (c.instrument != nullptr)
            r.confidence = c.instrument->strength == Strength::weak ? Confidence::guess : Confidence::sure;

        // A folder called "Drums" settles "Room 1", and is a fair hint for "Smack".
        if (r.confidence != Confidence::sure && inputs[i].folder.isNotEmpty())
            if (auto* hint = classify (rules, tokenise (rules, inputs[i].folder), Detail::normal).instrument)
            {
                const bool agrees = c.instrument != nullptr && c.instrument->group == hint->group;
                r.confidence = agrees ? Confidence::sure : Confidence::guess;
                if (! agrees)
                    c.instrument = hint;
            }

        if (c.instrument != nullptr)
        {
            r.group = c.instrument->group;
            r.order = c.instrument->order;
        }
        results.push_back (r);
    }

    // Where cleaning made two names the same, put back detail until they differ.
    const auto clashes = [&]
    {
        std::map<String, std::vector<size_t>> byName;
        for (size_t i = 0; i < results.size(); ++i)
            byName[results[i].cleanName.toLowerCase()].push_back (i);
        std::vector<size_t> out;
        for (auto& [name, indexes] : byName)
            if (indexes.size() > 1 || name.isEmpty())
                out.insert (out.end(), indexes.begin(), indexes.end());
        return out;
    };

    for (auto detail : { Detail::keepNumbers, Detail::keepEverything })
        for (auto i : clashes())
            results[i].cleanName = classify (rules, tokens[i], detail).name;

    std::set<String> taken;
    for (auto& r : results)
    {
        if (r.cleanName.isEmpty())
            r.cleanName = r.original.isEmpty() ? "Untitled" : r.original;
        const auto base = juce::File::createLegalFileName (r.cleanName);
        r.cleanName = base;
        for (int n = 2; ! taken.insert (r.cleanName.toLowerCase()).second; ++n)
            r.cleanName = base + " (" + String (n) + ")";
    }
    return results;
}

} // namespace mixprep
