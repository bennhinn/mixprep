#pragma once
#include <juce_core/juce_core.h>
#include <map>
#include <optional>
#include <vector>

namespace mixprep
{

/** How firmly a word decides the group when a name contains several.
    "Gtr Room" is a guitar because Room is weak; "Snare Verb" is an effect because
    Verb is an override. */
enum class Strength { weak = 1, strong = 2, override_ = 3 };

struct Instrument
{
    juce::String label, group;
    Strength strength = Strength::strong;
    bool generic = false;   // "Drum" is dropped from "Drum Snare", but kept in "Drum Bus"
    int order = 0;          // position in the rules file; sorts files inside a group
};

/** The editable vocabulary: which words mean which instrument, and the group order. */
class NamingRules
{
public:
    static NamingRules builtIn();
    static juce::String builtInJson();

    /** Returns nullopt and fills error if the text isn't a usable rules file. */
    static std::optional<NamingRules> fromJson (const juce::String& text, juce::String& error);

    /** Looks up a space-separated lower-case phrase. */
    const Instrument* findInstrument (const juce::String& phrase) const;
    const juce::String* findQualifier (const juce::String& word) const;
    bool isIgnored (const juce::String& word) const   { return ignored.contains (word); }

    const juce::StringArray& getGroups() const        { return groups; }
    int getLongestPhrase() const                      { return longestPhrase; }

private:
    juce::StringArray groups, ignored;
    std::vector<Instrument> instruments;
    std::map<juce::String, size_t> aliases;
    std::map<juce::String, juce::String> qualifiers;
    int longestPhrase = 1;
};

} // namespace mixprep
