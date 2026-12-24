#pragma once
#include "GapFinder.h"
#include "SessionScanner.h"

namespace mixprep
{

struct ExportOptions
{
    bool fakeStereoToMono = false;
    bool muteGaps = false;
    bool groupFolders = true;           // "01 Drums/01_Kick In.wav"
    bool songFile = false;              // also write a .dawproject with folder tracks
    bool groupBuses = true;             // in the song file, route each folder through its own bus
    std::function<void (int done, int total, const juce::String& name)> onProgress;     // in steps; a song file doubles them
    std::function<bool()> shouldStop;   // checked often; stopping leaves any earlier export as it was
};

struct ExportedFile
{
    const StemFile* stem = nullptr;     // points into the Session that was exported
    juce::String fileName;              // relative to the export folder; may end in .wav where the source did not
    bool madeMono = false;
    std::vector<SampleRange> muted;
    float trim = 0;                     // dB, already in the exported audio, which is then 32-bit float
    float width = 1;                    // of a stereo file; also in the audio, and also 32-bit float
    bool flippedLeft = false, flippedRight = false;
    juce::String note;                  // something the user asked for that couldn't be done
    juce::String error;                 // not empty = this file was not exported

    bool isExactCopy() const { return ! madeMono && muted.empty() && ! changesLevel(); }
    bool changesWidth() const { return ! juce::exactlyEqual (width, 1.0f); }
    bool becomesFloat() const { return ! juce::exactlyEqual (trim, 0.0f) || changesWidth(); }
    bool changesLevel() const { return becomesFloat() || flippedLeft || flippedRight; }
};

struct ExportResult
{
    juce::File folder;                  // where it ended up
    bool replacedPrevious = false;
    bool previousInUse = false;         // it couldn't be replaced, so this export got its own folder
    juce::String error;                 // not empty = nothing was exported
    std::vector<ExportedFile> files;
    juce::File songFile;                // set when one was written
    juce::String songFileError;

    int numFailed() const;
    bool succeeded() const { return error.isEmpty() && songFileError.isEmpty() && numFailed() == 0; }
};

/** The usual folder next to the stems, such as "My Song - Mix Prep". It may hold an earlier export. */
juce::File suggestExportFolder (const Session&);

/** Writes the session to a folder, replacing any earlier export there.

    The new files are finished and checked first, and only then swapped in. Files that MixPrep
    exported before are removed, files with the same names are replaced, and anything else in the
    folder is left alone. If an old file is in use, both exports are kept.

    Every stem keeps its start point and length. Trim, polarity and width go into the exported files;
    faders, pan and mutes only into the song file. Files are copied byte for byte unless an option
    or the mix changes them, and every written file is read back and compared with its source. */
ExportResult exportSession (const Session&, const juce::File& destination, const ExportOptions& = {});

} // namespace mixprep
