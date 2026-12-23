#pragma once
#include "AudioAnalyzer.h"
#include "NameParser.h"
#include <functional>

namespace mixprep
{

enum class Severity { info, warning, error };

struct Issue
{
    juce::String code;      // stable id for the JSON report and the app
    Severity severity;
    juce::String message;
};

struct StemFile
{
    juce::File file;
    juce::String relativePath;
    ParsedName name;
    int number = 0;                 // 0 = can't be exported
    juce::String proposedFileName;  // empty when it can't be exported
    AudioFacts audio;
    std::vector<Issue> issues;
};

struct Session
{
    juce::File folder;
    juce::StringArray groups;       // in track order
    std::vector<StemFile> files;    // in track order; unreadable files last
    std::vector<Issue> issues;      // about the session as a whole
    double usualSampleRate = 0;   // 0 = no clear majority
    int otherFiles = 0;             // non-audio files that were skipped
};

struct ScanOptions
{
    bool includeSubfolders = true;
    std::function<void (int done, int total, const juce::String& name)> onProgress;
    std::function<bool()> shouldStop;       // checked between files; the result is then incomplete
};

/** Reads a folder of stems and proposes names, groups and an order. Changes nothing on disk. */
Session scanFolder (const juce::File& folder, const NamingRules&, const ScanOptions& = {});

} // namespace mixprep
