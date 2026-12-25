#pragma once
#include "SessionScanner.h"
#include <optional>

namespace mixprep
{

/** What changed in a version. */
struct Release
{
    juce::String version;
    juce::StringArray changes;
};
/** From CHANGES.md: a "## " with the version, and a "- " for each change. */
std::vector<Release> parseChanges (const juce::String&);
/** All of them, the newest first. */
std::vector<Release> releases();

/** The licences of what is in the app and was made by others. */
juce::String licences();

/** For a report about a problem. There are no names of songs or stems in it, but a message can have one. */
struct ProblemDetails
{
    juce::String window, sound, daw;            // each as a line for people, or empty
    const Session* song = nullptr;
    juce::StringArray messages;                 // what the app said was wrong, the last one at the end
};
juce::String describeProblem (const ProblemDetails&);

} // namespace mixprep
