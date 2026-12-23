#pragma once
#include "Exporter.h"

namespace mixprep
{

juce::String formatRate (double hz);
juce::String formatTime (double seconds, bool withTenths = false);

juce::String makeTextReport (const Session&, bool useColour);
juce::String makeExportReport (const Session&, const ExportResult&);
juce::String makeJsonReport (const Session&);

} // namespace mixprep
