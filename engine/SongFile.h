#pragma once
#include "Exporter.h"

namespace mixprep
{

/** The usual colour of a group as "#rrggbb", by its position in the group list; -1 is unsorted. */
juce::String groupColour (int groupIndex);

/** Writes the exported stems as one .dawproject file: every group is a folder track in its colour,
    and every stem is an unstretched clip that starts at zero.
    With options.groupBuses, each group plays through its own bus at 0 dB into the main output.

    Studio One 6.5+, Fender Studio Pro, Cubase 14 and Bitwig can open the format; see
    https://github.com/bitwig/dawproject. Returns an error message, or an empty string.
    When options.shouldStop returns true it gives up and returns an error. */
juce::String writeSongFile (const Session&, const ExportResult&, const juce::File& destination, const ExportOptions&);

/** The same as a .rpp project for Reaper, which plays the exported stems from the folder it is in. Every group
    is a folder track, which is also its bus. Items stay where they are when the tempo changes. */
juce::String writeReaperFile (const Session&, const ExportResult&, const juce::File& destination);
/** Reaper has saved something over it since then. False when there is no file. */
bool isSavedInReaper (const juce::File&);

} // namespace mixprep
