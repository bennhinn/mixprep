#include "Align.h"
#include "SongFile.h"
#include "Buses.h"

namespace mixprep
{
using juce::String;

namespace
{
    // Reaper puts its own version here when it saves, so this also says that nobody has.
    const char* const madeBy = "6.0/MixPrep";

    /** Names can hold any character but the one around them. */
    String quoted (const String& text)
    {
        for (auto* mark : { "\"", "'", "`" })
            if (! text.contains (mark))
                return mark + text + mark;
        return "`" + text.replace ("`", "'") + "`";
    }

    String newId()  { return "{" + juce::Uuid().toDashedString().toUpperCase() + "}"; }

    /** "#rrggbb" the way Windows has it. */
    String colourCode (const String& code)
    {
        const auto rgb = (juce::uint32) code.removeCharacters ("#").getHexValue32() & 0xffffffu;
        return String (0x1000000u | (rgb >> 16) | (rgb & 0xff00u) | ((rgb & 0xffu) << 16));
    }

    const char* sourceKind (const String& name)
    {
        const auto end = name.fromLastOccurrenceOf (".", false, false).toLowerCase();
        return end == "flac" ? "FLAC" : end == "mp3" ? "MP3" : end == "ogg" ? "VORBIS" : "WAVE";
    }

    /** law: 1 leaves the louder side of a stereo track as it is. The square root of 2 keeps a mono track as loud as it
        was, like the mixer here. */
    void openTrack (String& out, const String& name, const String& colour, const String& volume, float pan, bool mute, int channels, float law, const char* folder)
    {
        out << "  <TRACK " << newId() << "\n"
            << "    NAME " << quoted (name) << "\n"
            << "    PEAKCOL " << colourCode (colour) << "\n"
            << "    BEAT 0\n"          // tempo changes don't move or stretch what is on it
            << "    AUTOMODE 0\n"
            << "    PANLAWFLAGS " << (law > 1.0f ? 0 : 2) << "\n"
            << "    VOLPAN " << volume << " " << String (pan, 4) << " " << String (law, 6) << " -1 1\n"
            << "    MUTESOLO " << (mute ? 1 : 0) << " 0 0\n"
            << "    IPHASE 0\n"
            << "    ISBUS " << folder << "\n"
            << "    NCHAN " << juce::jmax (2, channels + channels % 2) << "\n"
            << "    FX 1\n"
            << "    MAINSEND 1 0\n";
    }

    void addStem (String& out, const ExportedFile& f, const String& colour, bool last, int& items)
    {
        const auto& s = *f.stem;
        const auto channels = f.madeMono ? 1 : s.audio.channels;
        openTrack (out, s.name.cleanName, s.colour.isNotEmpty() ? s.colour : colour, String (faderGain (s.mix.fader), 8), s.mix.pan, s.mix.mute, channels,
                   channels == 1 ? juce::MathConstants<float>::sqrt2 : 1.0f, last ? "2 -1" : "0 0");
        // A cut end gets a very short fade, so it can't click.
        const auto fade = [] (bool isCut) { return isCut ? "0.005" : "0"; };
        for (auto& part : f.clips())
            out << "    <ITEM\n"
                << "      POSITION " << String (part.getStart(), 9) << "\n"
                << "      SNAPOFFS 0\n"
                << "      LENGTH " << String (part.getLength(), 9) << "\n"
                << "      LOOP 0\n"
                << "      ALLTAKES 0\n"
                << "      FADEIN 1 " << fade (part.getStart() > 0) << " 0 1 0 0 0\n"
                << "      FADEOUT 1 " << fade (part.getEnd() < s.audio.seconds()) << " 0 1 0 0 0\n"
                << "      MUTE 0 0\n"
                << "      IGUID " << newId() << "\n"
                << "      IID " << ++items << "\n"
                << "      NAME " << quoted (s.name.cleanName) << "\n"
                << "      VOLPAN 1 0 1 -1\n"
                << "      SOFFS " << String (part.getStart(), 9) << "\n"
                << "      PLAYRATE 1 1 0 -1 0 0.0025\n"
                << "      CHANMODE 0\n"
                << "      GUID " << newId() << "\n"
                << "      <SOURCE " << sourceKind (f.fileName) << "\n"
                << "        FILE " << quoted (f.fileName.replaceCharacter ('/', juce::File::getSeparatorChar())) << "\n"
                << "      >\n"
                << "    >\n";
        out << "  >\n";
    }

    String makeProject (const Session& session, const ExportResult& result)
    {
        const auto gainText = [] (float dB) { return String (faderGain (dB), 8); };
        String out;
        out << "<REAPER_PROJECT 0.1 \"" << madeBy << "\" " << juce::Time::currentTimeMillis() / 1000 << "\n"
            << "  PANLAW 1\n"
            << "  PANMODE 3\n";
        if (session.usualSampleRate > 0)
            out << "  SAMPLERATE " << juce::roundToInt (session.usualSampleRate) << " 1 0\n";
        out << "  TIMELOCKMODE 0\n"
            << "  TEMPO " << (session.tempo.isKnown() ? tempoText (session.tempo.bpm) : String ("120")) << " " << session.tempo.beats << " " << session.tempo.unit << "\n"
            << "  MASTER_NCH 2 2\n"
            << "  MASTER_VOLUME " << gainText (session.mainFader) << " 0 -1 -1 1\n";

        int items = 0;
        for (auto& group : shownGroups (session))
        {
            std::vector<const ExportedFile*> files;
            for (auto& f : result.files)
                if (f.error.isEmpty() && busOf (session, *f.stem) == (group.isEmpty() ? session.groups.size() : session.groups.indexOf (group)))
                    files.push_back (&f);
            if (files.empty() && ! isOwnGroup (group))
                continue;
            const auto colour = colourOfGroup (session, group);
            const auto found = session.buses.find (group);
            const auto bus = found != session.buses.end() ? found->second : BusSettings();
            openTrack (out, groupName (session, group), colour, gainText (bus.fader), bus.pan, bus.mute, 2, 1, files.empty() ? "0 0" : "1 1");
            out << "  >\n";
            for (auto* f : files)
                addStem (out, *f, colour, f == files.back(), items);
        }
        return out + ">\n";
    }
}

String writeReaperFile (const Session& session, const ExportResult& result, const juce::File& destination)
{
    const auto text = makeProject (session, result);
    if (destination.replaceWithText (text, false, false, "\r\n") && destination.loadFileAsString().removeCharacters ("\r") == text)
        return {};
    destination.deleteFile();
    return "The song file couldn't be written; check that the drive isn't full";
}

bool isSavedInReaper (const juce::File& file)
{
    juce::FileInputStream in (file);
    return in.openedOk() && ! in.readNextLine().contains (madeBy);
}

} // namespace mixprep
