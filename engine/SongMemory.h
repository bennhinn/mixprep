#pragma once
#include "SessionScanner.h"

namespace mixprep
{

/** A song that was opened before. */
struct KnownSong
{
    juce::File folder;
    int numStems = 0;
    juce::Time opened;
    juce::String content;           // the same for a folder with the same audio
    juce::String now, exported;     // exportId() as it is, and as it was when the song was last exported
    juce::String daw;               // that it was last exported for

    /** Where the largest groups play, from 0 to 1 of the song. */
    struct Part
    {
        juce::String group;
        float start = 0, end = 1;
        juce::String colour;            // of a group that the user made
        bool operator== (const Part& o) const   { return group == o.group && colour == o.colour && juce::exactlyEqual (start, o.start) && juce::exactlyEqual (end, o.end); }
    };
    std::vector<Part> parts;
    bool missing = false;           // its folder isn't there; only known after SongMemory::look()

    bool isExported() const         { return exported.isNotEmpty(); }
    bool changedSinceExport() const { return isExported() && exported != now; }
};

/** Changes with everything that makes the export of a song different. */
juce::String exportId (const Session&);

/** Such as "today", "on Monday" or "on 14 December". */
juce::String dayText (juce::Time then, juce::Time now);

/** What stays between two runs: the songs that were opened, and the changes to each of them. None of it is
    in the folders with stems. The files are read again every time, because MixPrep can be open twice.
    Looking for a folder can take long when its drive isn't there, so look() and open() are for a background thread. */
class SongMemory final
{
public:
    explicit SongMemory (const juce::File& folderToKeepThemIn);

    /** The last one that was opened comes first. */
    std::vector<KnownSong> getSongs() const;
    /** Finds out whether the song is still where it was. */
    static void look (KnownSong&);

    /** Puts the user's earlier changes back into a song that was just scanned, and the song at the top of the list.
        A folder that is new here, with the stems of a song whose own folder is gone, was moved or renamed. Then
        everything comes along. "Was" is the song that the user says it is. */
    enum class Found
    {
        nothing,
        changes,
        moved,              // it had another name or place, and maybe changes
        anotherSong         // these are not the stems of "was"
    };
    Found open (Session&, const juce::File& was = {}) const;

    /** Keeps the changes, or forgets them when there are none. False when they can't be written. */
    bool save (const Session&, bool hasChanges) const;
    void wasExported (const Session&, const juce::String& daw) const;
    /** Takes a song off the list. Its stems, exports and changes stay. */
    void remove (const juce::File& song) const;
    /** The same for all of them. */
    void clear() const;

    juce::File editsFile (const juce::File& song) const;

private:
    void write (const std::vector<KnownSong>&) const;
    std::vector<KnownSong> fromEdits() const;
    juce::File findMoved (const Session&, const std::vector<KnownSong>&) const;

    juce::File list, edits;
};

} // namespace mixprep
