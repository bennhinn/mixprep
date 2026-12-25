#pragma once
#include "Exporter.h"

namespace mixprep
{

juce::String formatRate (double hz);
juce::String formatTime (double seconds, bool withTenths = false);

juce::String makeTextReport (const Session&, bool useColour);
juce::String makeExportReport (const Session&, const ExportResult&);
/** Every fader, pan and mute in words, for DAWs that only get the stems. */
juce::String makeMixSheet (const Session&, const ExportResult&, const juce::StringArray& notes);
juce::String makeJsonReport (const Session&);

} // namespace mixprep
