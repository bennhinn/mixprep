#include "Daws.h"
#include <map>

namespace mixprep
{
using juce::File;
using juce::String;

const std::vector<Daw>& daws()
{
    using Gets = Daw::Gets;
    static const std::vector<Daw> all
    {
        { "studio", "Studio Pro", "Studio One 6.5+", Gets::dawproject, "", "Drop it on the Studio Pro window, and the song opens.", true },
        { "cubase", "Cubase", "and Nuendo, 14+", Gets::dawproject, "Import it in Cubase", "Open an empty project, then choose File, Import, DAWproject, and pick this file.", false },
        { "bitwig", "Bitwig", "5.0.9+", Gets::dawproject, "", "Drop it on the Bitwig window, and the song opens.", true },
        { "reaper", "Reaper", "Its own song file", Gets::reaperFile, "", "Drop it on the Reaper window. If Reaper asks, open it as a project.", true },
        { "protools", "Pro Tools", "", Gets::stems, "", "Drop them all at once, below the last track.", false },
        { "logic", "Logic Pro", "", Gets::stems, "Take the stems to Logic Pro", "Copy the folder to your Mac, and drop the stems at the first bar.", false },
        { "ableton", "Ableton Live", "", Gets::stems, "", "Hold Ctrl while you drop them, so every stem gets its own track.", false },
        { "fl", "FL Studio", "", Gets::stems, "", "Drop them on the Playlist, at the first bar.", false },
        { "other", "Another DAW", "", Gets::stems, "", "Drop them at the very start of your song.", false }
    };
    return all;
}

const Daw& findDaw (const String& id)
{
    for (auto& d : daws())
        if (id == d.id)
            return d;
    return daws().front();
}

String dawOfShortcut (const String& name, double* version)
{
    struct Product { const char* start; const char* id; double oldest; };
    static const Product products[]
    {
        { "fender studio pro", "studio", 0 }, { "studio pro", "studio", 0 }, { "studio one", "studio", 6 },
        { "cubase", "cubase", 14 }, { "nuendo", "cubase", 14 }, { "bitwig studio", "bitwig", 5 }, { "reaper", "reaper", 0 },
        { "pro tools", "protools", 0 }, { "ableton live", "ableton", 0 }, { "fl studio", "fl", 0 }
    };
    // Anything else in the name means that it starts something else, such as "Cubase 14 Help".
    static const auto harmless = juce::StringArray::fromTokens ("x64 64bit 64-bit pro professional artist prime elements essentials le ai suite intro "
                                                               "standard lite trial beta producer edition signature fruity first ultimate", false);

    const auto text = name.toLowerCase().trim();
    for (auto& p : products)
    {
        const auto rest = text.fromFirstOccurrenceOf (p.start, false, false);
        if (! text.startsWith (p.start) || (rest.isNotEmpty() && ! String (" (").containsChar (rest[0])))
            continue;
        double number = 0;
        for (auto& word : juce::StringArray::fromTokens (rest, " ()", {}))
        {
            if (word.isEmpty() || harmless.contains (word))
                continue;
            if (! word.containsOnly ("0123456789."))
                return {};
            if (number <= 0)
                number = word.getDoubleValue();
        }
        if (number > 0 && number < p.oldest)
            return {};
        if (version != nullptr)
            *version = number;
        return p.id;
    }
    return {};
}

std::vector<InstalledDaw> findInstalledDaws (const std::vector<File>& folders)
{
    std::map<String, std::pair<double, File>> best;
    for (auto& folder : folders)
        for (auto& shortcut : folder.findChildFiles (File::findFiles, true, "*.lnk"))
        {
            double version = 0;
            const auto id = dawOfShortcut (shortcut.getFileNameWithoutExtension(), &version);
            if (id.isEmpty())
                continue;
            if (const auto found = best.find (id); found == best.end() || version > found->second.first)
                best[id] = { version, shortcut };
        }

    std::vector<InstalledDaw> all;
    for (auto& d : daws())
        if (const auto found = best.find (d.id); found != best.end())
            all.push_back ({ d.id, found->second.second });
    return all;
}

std::vector<File> shortcutFolders()
{
    std::vector<File> folders;
   #if JUCE_WINDOWS
    for (auto place : { File::commonApplicationDataDirectory, File::userApplicationDataDirectory })
        folders.push_back (File::getSpecialLocation (place).getChildFile ("Microsoft/Windows/Start Menu/Programs"));
    folders.push_back (File::getSpecialLocation (File::userDesktopDirectory));
    folders.push_back (File::getSpecialLocation (File::commonDocumentsDirectory).getSiblingFile ("Desktop"));
   #endif
    return folders;
}

} // namespace mixprep
