#pragma once
#include <juce_core/juce_core.h>
#include <functional>

namespace mixprep
{

/** Writes the stems of a short song to try MixPrep with, all of it made up here. They have what real ones often
    have: untidy names, a microphone with its polarity flipped, a stereo file that is really mono.
    Files that are there already stay as they are. False when a file can't be written, or when it was stopped. */
bool writeDemoSong (const juce::File& folder, const std::function<void (int done, int total)>& onProgress = {}, const std::function<bool()>& shouldStop = {});

} // namespace mixprep
