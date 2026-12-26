#pragma once
#include "SessionScanner.h"

namespace mixprep
{

// Changes to what a session proposes. None of these touch a file on disk. Every change keeps
// the stems of a group together and the numbers in track order; stems that can't be
// exported stay where they are, at the end.

/** Without what can't be in a file name. */
juce::String legalName (const juce::String&);

/** Gives every usable stem its track number and file name, from its place in the list. */
void renumber (Session&);

/** Returns the name the stem ended up with: characters that can't be in a file name are
    taken out, and a name that is already used gets a number. Empty = nothing changed. */
juce::String renameStem (Session&, int index, const juce::String& newName);

/** Moves stems, in their current order, into a group (empty = unsorted), in front of the stem
    that is now at the index "before". Without one, stems that are new to the group go to its end,
    and for stems that are in it already, a guessed group is confirmed.
    Returns the first moved stem's new index, or -1 if nothing changed. */
int moveStems (Session&, std::vector<int> indices, const juce::String& group, int before = -1);

/** The colour as "#rrggbb" in small letters, or empty when the text isn't one. */
juce::String colourFrom (const juce::String& text);

/** The colours the user chose for groups, as text and back. They count for every song,
    so they aren't among the edits of one folder. */
juce::String groupColoursToJson (const Session&);
void applyGroupColours (Session&, const juce::String& json);

/** The names, groups, order, colours, cuts, moves and mix as text, to keep for the next time this folder is opened.
    withView: also how it is shown, and the tempo, which are no steps to undo. */
juce::String editsToJson (const Session&, bool withMix = true, bool withView = false);

/** Puts saved names, groups and order back, also for files that were moved or renamed. Files that are new
    since then keep their proposed name and group. Returns false, changing nothing, if the text can't be used. */
bool applyEdits (Session&, const juce::String& json);

} // namespace mixprep
