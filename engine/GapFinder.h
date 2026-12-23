#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <optional>
#include <vector>

namespace mixprep
{

using SampleRange = juce::Range<juce::int64>;

/** Finds stretches that hold only steady background noise (hiss, hum, amp noise).

    It is deliberately cautious. There must be a steady, quiet stretch to learn the noise from,
    far below the loud parts, or nothing is found. Quiet playing, reverb tails and headphone
    bleed rise above that noise and are left alone.
    Returns nullopt if the file couldn't be read. */
std::optional<std::vector<SampleRange>> findNoiseGaps (juce::AudioFormatReader&);

} // namespace mixprep
