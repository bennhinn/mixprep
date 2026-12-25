#include "About.h"
#include "BinaryData.h"
#include "Report.h"
#include <set>

using juce::File;
using juce::String;
using juce::SystemStats;

namespace mixprep
{

std::vector<Release> parseChanges (const String& text)
{
    std::vector<Release> found;
    for (auto& line : juce::StringArray::fromLines (text))
    {
        if (line.startsWith ("## "))
            found.push_back ({ line.substring (3).trim(), {} });
        else if (line.startsWith ("- ") && ! found.empty())
            found.back().changes.add (line.substring (2).trim());
    }
    return found;
}

std::vector<Release> releases()     { return parseChanges (String::fromUTF8 (MixPrepData::CHANGES_md, MixPrepData::CHANGES_mdSize)); }
String licences()                   { return String::fromUTF8 (MixPrepData::Licences_txt, MixPrepData::Licences_txtSize); }

/** Such as "62 stems, 3:45, 44.1 kHz and 48 kHz, 24-bit". */
static String describe (const Session& song)
{
    std::set<double> rates;
    std::set<int> bits;
    double longest = 0;
    int unreadable = 0;
    for (auto& f : song.files)
    {
        if (! f.audio.readable)
        {
            ++unreadable;
            continue;
        }
        rates.insert (f.audio.sampleRate);
        bits.insert (f.audio.bitDepth);
        longest = juce::jmax (longest, (double) f.audio.lengthInSamples / f.audio.sampleRate);
    }
    juce::StringArray rateNames, bitNames;
    for (auto r : rates)
        rateNames.add (formatRate (r));
    for (auto b : bits)
        bitNames.add (String (b) + "-bit");
    const auto num = (int) song.files.size();
    juce::StringArray parts { String (num) + (num == 1 ? " stem" : " stems"), formatTime (longest), rateNames.joinIntoString (" and "), bitNames.joinIntoString (" and ") };
    if (unreadable > 0)
        parts.add (String (unreadable) + " can't be read");
    if (song.folder.isOnRemovableDrive())
        parts.add ("on a removable drive");
    parts.removeEmptyStrings();
    return parts.joinIntoString (", ");
}

String describeProblem (const ProblemDetails& d)
{
    String text;
    text << "MixPrep " << MIXPREP_VERSION << ", " << SystemStats::getOperatingSystemName() << (SystemStats::isOperatingSystem64Bit() ? " 64-bit" : " 32-bit")
         << ", " << SystemStats::getNumCpus() << " processors, " << juce::roundToInt (SystemStats::getMemorySizeInMegabytes() / 1024.0) << " GB of memory\n";
    const auto line = [&] (const char* name, const String& value)
    {
        if (value.isNotEmpty())
            text << name << ": " << value << "\n";
    };
    line ("Window", d.window);
    line ("Sound", d.sound);
    line ("Song", d.song != nullptr ? describe (*d.song) : String ("none open"));
    line ("Exports for", d.daw);
    if (! d.messages.isEmpty())
        text << "\nWhat MixPrep said:\n" << d.messages.joinIntoString ("\n") << "\n";

    // The name of the user is in the path of their own folder.
    const auto home = File::getSpecialLocation (File::userHomeDirectory).getFullPathName();
    return home.length() > 3 ? text.replace (home, "~", true) : text;
}

} // namespace mixprep
