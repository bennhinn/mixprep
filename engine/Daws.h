#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace mixprep
{

/** A program to mix in, and how a song gets there. */
struct Daw
{
    enum class Gets { dawproject, reaperFile, stems };
    const char* id;
    const char* name;
    const char* detail;         // which versions
    Gets gets;
    const char* title;          // above what there is to drag; "" for the usual one
    const char* hint;           // where to drop it
    bool opensSong;             // it can be started with the song

    bool takesSong() const      { return gets != Gets::stems; }
    bool isOther() const        { return juce::String (id) == "other"; }
    /** For in a sentence. */
    juce::String inText() const { return isOther() ? "your DAW" : name; }
};

/** Those that take a whole song come first. The last one is for every other DAW. */
const std::vector<Daw>& daws();
/** The first one when there is none with this id. */
const Daw& findDaw (const juce::String& id);

/** Which one a shortcut such as "Studio One 7" starts, or "" for anything else, such as its manual or a
    version that is too old to open the song. */
juce::String dawOfShortcut (const juce::String& name, double* version = nullptr);

struct InstalledDaw
{
    juce::String id;
    juce::File shortcut;
};
/** The newest version of each, from the folders where Windows keeps its shortcuts. */
std::vector<InstalledDaw> findInstalledDaws (const std::vector<juce::File>& folders);
std::vector<juce::File> shortcutFolders();

} // namespace mixprep
