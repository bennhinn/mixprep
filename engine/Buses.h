#pragma once
#include "SessionScanner.h"

namespace mixprep
{

// A group is a folder of stems with a bus of its own. That is one thing here, because Studio Pro only takes
// a bus from a song file when it is a folder's. There are the groups that MixPrep sorts stems into, and those
// that the user makes. Stems remember their group by its id, which stays the same when it gets another name.
// None of this touches a file on disk. Every change keeps the stems of a group together and in order.

/** Made by the user. These are there without any stems too. */
bool isOwnGroup (const juce::String& id);

/** What it is called: "Drums", or the name the user gave it. "Unsorted" for the empty id. */
juce::String groupName (const Session&, const juce::String& id);
/** The same for its bus: "Drum Bus", or exactly the name the user gave it. */
juce::String busName (const Session&, const juce::String& id);
/** "#rrggbb" */
juce::String colourOfGroup (const Session&, const juce::String& id);
/** The colour of one that the user made, as long as they don't choose another. Empty for the others. */
juce::String usualColourOf (const juce::String& id);

/** The colours of all groups that don't have their usual one, and of those that the user made. */
std::map<juce::String, juce::String> coloursOfGroups (const Session&);
/** Takes over the chosen colours of MixPrep's own groups, which count for every song, and leaves the others. */
void setSharedColours (Session&, const Session& from);

/** The ids of those that have stems or were made by the user, in track order. */
juce::StringArray shownGroups (const Session&);

/** Where stems can go: all groups, and unsorted. */
juce::StringArray groupsToChoose (const Session&);

/** The place of its bus in the player. It stays the same when buses are added or moved, so nothing jumps while the song plays. */
int playerBus (const Session&, const juce::String& id);
int numPlayerBuses (const Session&);

/** The group that says what kind of sound it is, also when the stem is in one that the user made. */
const juce::String& soundOf (const StemFile&);

/** Makes a new one behind this group, or at the end. Returns its id. A name that is already used gets a number;
    without a name it is "Bus 1". */
juce::String addBus (Session&, const juce::String& name = {}, const juce::String& after = {});

/** Returns the name that its bus ended up with, or empty when nothing changed. No name brings the usual one back. */
juce::String renameBus (Session&, const juce::String& id, const juce::String& name);

/** Puts it in front of another one, or at the end when that is empty. Unsorted stems always stay last. */
bool moveBus (Session&, const juce::String& id, const juce::String& before);

/** When stems come back to a group and its name was given to another one, it gets a number. */
void keepNamesApart (Session&);

/** Only for those that the user made. Their stems go back to where MixPrep would put them. */
bool removeBus (Session&, const juce::String& id);

/** The order and the names, as they go into the changes that are kept for a song. Nothing when all is as usual. */
juce::var groupsToVar (const Session&);
void groupsFromVar (Session&, const juce::var&);

} // namespace mixprep
