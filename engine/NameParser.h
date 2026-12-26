#pragma once
#include "NamingRules.h"

namespace mixprep
{

enum class Confidence { unsorted, guess, sure };

struct ParsedName
{
    juce::String original;      // file name without its extension
    juce::String cleanName;     // unique within the session
    juce::String group;         // empty when unsorted
    juce::String kind;          // in a group that the user made: the one it was in before, which says what it sounds like
    int order = 0;
    Confidence confidence = Confidence::unsorted;
};

struct NameInput
{
    juce::String stem;          // file name without its extension
    juce::String folder;        // nearest sub-folder name, or empty
};

/** Names a whole session at once: shared song titles and clashing names can only be
    spotted by looking at every file together. Results are in input order. */
std::vector<ParsedName> parseNames (const std::vector<NameInput>&, const NamingRules&);

} // namespace mixprep
