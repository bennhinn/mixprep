#pragma once
#include "GapFinder.h"
#include "Mix.h"
#include <optional>

namespace mixprep
{

struct ExportOptions
{
    bool fakeStereoToMono = false;
    bool muteGaps = false;
    bool cuts = false;                  // the silence that is cut from the stems: clips in a song file, or else silence in the audio
    bool groupFolders = true;           // "01 Drums/01_Kick In.wav"
    bool songFile = false;              // also write a .dawproject with folder tracks
    bool groupBuses = true;             // in the song file, route each folder through its own bus
    bool reaperFile = false;            // also write a song file for Reaper, which plays the stems in the folder
    bool printMix = false;              // faders, pan, buses and Main go into the stems too; not together with a song file
    bool roughMix = false;              // also write the whole mix as one stereo file
    bool mixSheet = false;              // also write down where every fader, pan and mute is
    juce::StringArray notes;            // for the mix sheet: what is left to do with plug-ins
    std::function<void (int done, int total, const juce::String& name)> onProgress;     // in steps; a song file doubles them
    std::function<bool()> shouldStop;   // checked often; stopping leaves any earlier export as it was
};

struct ExportedFile
{
    const StemFile* stem = nullptr;     // points into the Session that was exported
    juce::String fileName;              // relative to the export folder; may end in .wav where the source did not
    bool madeMono = false;
    std::vector<SampleRange> muted;
    std::vector<juce::Range<double>> parts;     // its clips in the song file; none = one clip of the whole file
    float trim = 0;                     // dB, already in the exported audio, which is then 32-bit float
    float width = 1;                    // of a stereo file; also in the audio, and also 32-bit float
    bool flippedLeft = false, flippedRight = false;
    int shift = 0;                      // samples that its sound moved inside the file; negative = earlier
    std::optional<SideGains> printed;   // everything the mix does to it, when all of that is in the audio
    bool off = false;                   // it can't be heard in the mix, so it isn't printed and has its own folder
    juce::String note;                  // something the user asked for that couldn't be done
    juce::String error;                 // not empty = this file was not exported

    std::vector<juce::Range<double>> clips() const
    {
        return parts.empty() ? std::vector<juce::Range<double>> { { 0.0, stem->audio.seconds() } } : parts;
    }
    bool isExactCopy() const { return ! madeMono && muted.empty() && shift == 0 && ! changesLevel(); }
    bool changesWidth() const { return ! juce::exactlyEqual (width, 1.0f); }
    bool becomesFloat() const { return printed.has_value() || ! juce::exactlyEqual (trim, 0.0f) || changesWidth(); }
    bool changesLevel() const { return becomesFloat() || flippedLeft || flippedRight; }
    /** A mono stem that isn't in the middle needs two sides when its pan is printed. */
    int channelsFrom (int source) const
    {
        return madeMono ? 1 : source == 1 && printed && ! juce::exactlyEqual (printed->left, printed->right) ? 2 : source;
    }
};

struct ExportResult
{
    juce::File folder;                  // where it ended up
    bool replacedPrevious = false;
    bool previousInUse = false;         // it couldn't be replaced, so this export got its own folder
    juce::String error;                 // not empty = nothing was exported
    std::vector<ExportedFile> files;
    juce::File songFile, roughMix, mixSheet;    // set when they were written
    juce::String songFileError, roughMixError;
    bool printedMix = false;

    int numFailed() const;
    bool succeeded() const { return error.isEmpty() && songFileError.isEmpty() && roughMixError.isEmpty() && numFailed() == 0; }
};

/** The usual folder next to the stems, such as "My Song - Mix Prep". It may hold an earlier export. */
juce::File suggestExportFolder (const Session&);

/** The same folder, but inside this one. Many songs have a folder called "Stems", so when another song's
    export is there already, this one gets a number and nothing of the other is replaced. */
juce::File exportFolderIn (const juce::File& parent, const Session&);

/** Writes the session to a folder, replacing any earlier export there.

    The new files are finished and checked first, and only then swapped in. Files that MixPrep
    exported before are removed, files with the same names are replaced, and anything else in the
    folder is left alone. If an old file is in use, both exports are kept.

    Every stem keeps its start point and length. Trim, polarity, width and where its sound was moved to go into the exported files;
    faders, pan, mutes and clips only into the song file, unless the mix is printed. Then the stems add up to
    the mix, and those that can't be heard in it are left as they are, in a folder "Muted". Files are
    copied byte for byte unless an option or the mix changes them, and every written file is read back
    and compared with its source. */
ExportResult exportSession (const Session&, const juce::File& destination, const ExportOptions& = {});

} // namespace mixprep
