#include "Report.h"
#include "Align.h"
#include "Buses.h"

namespace mixprep
{
using juce::String;

String formatRate (double hz)
{
    const auto k = hz / 1000.0;
    return String (k, juce::approximatelyEqual (k, std::floor (k)) ? 0 : 1) + " kHz";
}

String formatTime (double seconds, bool withTenths)
{
    const auto tenths = (juce::int64) (withTenths ? std::floor (seconds * 10.0) : std::round (seconds) * 10.0);
    const auto s = tenths / 10;
    return String (s / 60) + ":" + String (s % 60).paddedLeft ('0', 2)
           + (withTenths ? "." + String (tenths % 10) : String());
}

static String formatOf (const AudioFacts& a)
{
    const auto channels = a.channels == 1 ? String ("mono") : a.channels == 2 ? String ("stereo") : String (a.channels) + " ch";
    return formatRate (a.sampleRate) + "  " + String (a.bitDepth) + (a.isFloat ? "f" : "") + "  "
           + channels.paddedRight (' ', 6) + "  " + formatTime (a.seconds());
}

static const char* severityName (Severity s)
{
    return s == Severity::error ? "error" : s == Severity::warning ? "warning" : "info";
}

String makeTextReport (const Session& session, bool useColour)
{
    const auto paint = [useColour] (const char* code, const String& text)
    {
        return useColour ? "\x1b[" + String (code) + "m" + text + "\x1b[0m" : text;
    };
    const auto issueLine = [&] (const Issue& i)
    {
        const auto colour = i.severity == Severity::error ? "31" : i.severity == Severity::warning ? "33" : "36";
        return paint (colour, String (i.severity == Severity::info ? "i " : "! ") + i.message) + "\n";
    };

    int nameWidth = 0, originalWidth = 0, guesses = 0, unsorted = 0, flagged = 0, unreadable = 0;
    for (auto& s : session.files)
    {
        nameWidth = juce::jmax (nameWidth, s.proposedFileName.length());
        originalWidth = juce::jmax (originalWidth, s.relativePath.length());
        flagged += ! s.issues.empty();
        unreadable += ! s.audio.readable;
        if (s.audio.readable)
        {
            guesses += s.name.confidence == Confidence::guess;
            unsorted += s.name.confidence == Confidence::unsorted;
        }
    }
    nameWidth = juce::jmin (nameWidth, 40);
    originalWidth = juce::jmin (originalWidth, 50);

    String out;
    String heading;
    for (auto& s : session.files)
    {
        const auto section = ! s.audio.readable ? String ("CAN'T BE USED")
                             : groupName (session, s.name.group).toUpperCase();
        if (section != heading)
        {
            heading = section;
            out << "\n" << paint ("1", section) << "\n";
        }

        if (s.audio.readable)
            out << "  " << s.proposedFileName.paddedRight (' ', nameWidth)
                << (s.name.confidence == Confidence::guess ? " ? " : "   ")
                << paint ("2", "from " + s.relativePath.paddedRight (' ', originalWidth) + "  " + formatOf (s.audio)) << "\n";
        else
            out << "  " << s.relativePath << "\n";

        for (auto& i : s.issues)
            out << "       " << issueLine (i);
    }

    if (! session.issues.empty())
    {
        out << "\n" << paint ("1", "WHOLE SESSION") << "\n";
        for (auto& i : session.issues)
            out << "  " << issueLine (i);
    }

    out << "\n" << (int) session.files.size() << (session.files.size() == 1 ? " audio file, " : " audio files, ")
        << flagged << " with notes";
    if (unreadable > 0)         out << ", " << unreadable << " can't be used";
    if (guesses > 0)            out << ", " << guesses << (guesses == 1 ? " group is a guess (?)" : " groups are guesses (?)");
    if (unsorted > 0)           out << ", " << unsorted << " unsorted";
    if (session.otherFiles > 0) out << ", " << session.otherFiles << " other files skipped";
    out << ".\nNothing was changed on disk.\n";
    return out;
}

static String faderText (float dB)
{
    return dB <= faderOff ? String ("off") : (dB >= 0.05f ? "+" : "") + String (std::abs (dB) < 0.05f ? 0.0f : dB, 1);
}

/** In lines that can be read without scrolling sideways. */
static String wrapped (const String& text, const String& first, const String& others, int width = 92)
{
    String out, line = first;
    bool empty = true;
    for (auto& word : juce::StringArray::fromTokens (text, " ", {}))
    {
        if (! empty && line.length() + 1 + word.length() > width)
        {
            out << line << "\n";
            line = others;
            empty = true;
        }
        line << (empty ? "" : " ") << word;
        empty = false;
    }
    return out + line + "\n";
}

String makeMixSheet (const Session& session, const ExportResult& result, const juce::StringArray& notes)
{
    int width = 24;
    for (auto& f : result.files)
        width = juce::jmax (width, f.fileName.fromLastOccurrenceOf ("/", false, false).length() + 2);
    for (auto& g : shownGroups (session))
        width = juce::jmax (width, busName (session, g).length());

    String out;
    out << "Mix sheet: " << session.folder.getFileName() << "\n"
        << "Made with MixPrep " << MIXPREP_VERSION << " on " << juce::Time::getCurrentTime().toString (true, false) << "\n\n"
        << "Every stem starts at zero, so put them all at the very start of your song.\n"
        << wrapped (result.printedMix ? "Everything below is in the audio already. Leave the faders at 0 and the pans in the middle to hear this mix."
                    : result.songFile != juce::File() || result.songFileError.isNotEmpty()
                        ? "Trims, polarity and width are in the audio already. The faders, pans and mutes below are in the song file too."
                        : "Trims, polarity and width are in the audio already. Set the faders, pans and mutes below by hand.", {}, {});

    const auto row = [&] (const String& name, const String& fader, const String& pan, const String& note)
    {
        out << (name.paddedRight (' ', width) + fader.paddedLeft (' ', 8) + pan.paddedLeft (' ', 8) + (note.isEmpty() ? String() : "    " + note)).trimEnd() << "\n";
    };
    out << "\n";
    row ({}, "Fader", "Pan", {});
    row ("Main", faderText (session.mainFader), {}, {});
    String group;
    bool first = true;
    for (auto& f : result.files)
    {
        if (f.error.isNotEmpty())
            continue;
        const auto& s = *f.stem;
        if (std::exchange (first, false) || s.name.group != group)
        {
            group = s.name.group;
            const auto found = session.buses.find (group);
            const auto bus = found != session.buses.end() ? found->second : BusSettings();
            out << "\n";
            row (busName (session, group), faderText (bus.fader), juce::exactlyEqual (bus.pan, 0.0f) ? String() : panText (bus.pan), bus.mute ? "muted" : "");
        }
        row ("  " + f.fileName.fromLastOccurrenceOf ("/", false, false), faderText (s.mix.fader), panText (s.mix.pan), f.off ? "muted, in the folder \"Muted\"" : s.mix.mute ? "muted" : "");
    }
    if (! notes.isEmpty())
    {
        out << "\nFor later, with plug-ins\n";
        for (auto& n : notes)
            out << wrapped (n, "  - ", "    ");
    }
    return out;
}

String makeExportReport (const Session& session, const ExportResult& result)
{
    int width = 0, copied = 0;
    for (auto& f : result.files)
    {
        width = juce::jmax (width, f.fileName.length());
        copied += f.error.isEmpty() && f.isExactCopy();
    }
    const auto failed = result.numFailed(), changed = (int) result.files.size() - copied - failed;

    String out;
    out << "MixPrep " << MIXPREP_VERSION << " export report\n"
        << "From: " << session.folder.getFullPathName() << "\n"
        << "To:   " << result.folder.getFullPathName() << "\n\n"
        << copied << " copied exactly, " << changed << " changed as listed below";
    if (failed > 0)
        out << ", " << failed << " FAILED";
    if (result.songFile != juce::File())
        out << (result.songFile.hasFileExtension ("rpp") ? ".\nSong file for Reaper: " : ".\nSong file with folder tracks: ") << result.songFile.getFileName();
    else if (result.songFileError.isNotEmpty())
        out << ".\nSONG FILE NOT MADE: " << result.songFileError;
    if (result.roughMix != juce::File())
        out << ".\nRough mix: " << result.roughMix.getFileName();
    else if (result.roughMixError.isNotEmpty())
        out << ".\nROUGH MIX NOT MADE: " << result.roughMixError;
    if (result.mixSheet != juce::File())
        out << ".\nMix sheet: " << result.mixSheet.getFileName();
    if (result.printedMix)
        out << ".\nThe mix is in the audio: with every fader at 0, the stems add up to it";
    out << ".\nEvery exported file keeps the start point and length of its original.\n";

    String heading;
    for (auto& f : result.files)
    {
        const auto section = groupName (session, f.stem->name.group).toUpperCase();
        if (section != heading)
        {
            heading = section;
            out << "\n" << section << "\n";
        }
        out << "  " << f.fileName.paddedRight (' ', width) << "   from " << f.stem->relativePath << "\n";

        const auto line = [&out] (const String& text) { out << "       " << text << "\n"; };
        if (f.error.isNotEmpty())
        {
            line ("NOT EXPORTED: " + f.error);
            continue;
        }
        if (f.madeMono)
            line ("Changed: stereo to mono (both sides were the same)");
        if (f.printed)
            line ("Changed: fader " + faderText (f.stem->mix.fader) + (f.stem->mix.fader > faderOff ? " dB" : "") + " and pan " + panText (f.stem->mix.pan) + " are in the audio, with its bus and Main, as 32-bit float");
        if (f.off)
            line ("Muted in the mix, so it is in a folder of its own, without its fader and pan");
        if (! juce::exactlyEqual (f.trim, 0.0f))
            line ("Changed: trimmed by " + String (f.trim, 1) + " dB, and saved as 32-bit float so nothing is lost");
        if (f.changesWidth())
            line ("Changed: stereo width " + String (juce::roundToInt (f.width * 100.0f)) + "%" + (juce::exactlyEqual (f.trim, 0.0f) ? ", and saved as 32-bit float so nothing is lost" : ""));
        if (f.shift != 0)
            line ("Changed: its sound is " + shiftText (f.shift, f.stem->audio.sampleRate) + " in the file, to line up with another stem. The file's start and length are the same");
        if (f.flippedLeft || f.flippedRight)
            line (String ("Changed: polarity flipped") + (f.stem->audio.channels != 2 || f.flippedLeft == f.flippedRight ? "" : f.flippedLeft ? " on the left side" : " on the right side"));
        if (! f.parts.empty())
        {
            juce::StringArray places;
            for (auto& p : f.parts)
                places.add (formatTime (p.getStart(), true) + "-" + formatTime (p.getEnd(), true));
            line ("In the song file: " + String ((int) f.parts.size()) + (f.parts.size() == 1 ? " clip" : " clips") + ", at " + places.joinIntoString (", ") + ". This file is still whole");
        }
        if (! f.muted.empty())
        {
            const auto rate = f.stem->audio.sampleRate;
            double seconds = 0;
            juce::StringArray places;
            for (auto& g : f.muted)
            {
                seconds += (double) g.getLength() / rate;
                places.add (formatTime ((double) g.getStart() / rate, true) + "-" + formatTime ((double) g.getEnd() / rate, true));
            }
            line ("Changed: silenced " + String (seconds, 1) + " s between the parts, at " + places.joinIntoString (", "));
        }
        if (f.note.isNotEmpty())
            line ("Note: " + f.note);
        for (auto& i : f.stem->issues)
            if (! (f.madeMono && i.code == "fake_stereo"))
                line ("Check: " + i.message);
    }

    bool any = false;
    for (auto& s : session.files)
        if (s.number == 0)
        {
            if (! std::exchange (any, true))
                out << "\nLEFT OUT\n";
            out << "  " << s.relativePath << "\n       " << s.issues.front().message << "\n";
        }
    if (! session.issues.empty())
    {
        out << "\nWHOLE SESSION\n";
        for (auto& i : session.issues)
            out << "  Check: " << i.message << "\n";
    }
    return out;
}

String makeJsonReport (const Session& session)
{
    const auto issuesToVar = [] (const std::vector<Issue>& issues)
    {
        juce::Array<juce::var> list;
        for (auto& i : issues)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("code", i.code);
            o->setProperty ("severity", severityName (i.severity));
            o->setProperty ("message", i.message);
            list.add (juce::var (o));
        }
        return juce::var (list);
    };

    juce::Array<juce::var> files;
    for (auto& s : session.files)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("source", s.relativePath);
        o->setProperty ("usable", s.audio.readable);
        if (s.audio.readable)
        {
            o->setProperty ("number", s.number);
            o->setProperty ("proposedName", s.proposedFileName);
            o->setProperty ("group", s.name.group.isEmpty() ? juce::var() : juce::var (groupName (session, s.name.group)));
            o->setProperty ("confidence", s.name.confidence == Confidence::sure ? "sure"
                                          : s.name.confidence == Confidence::guess ? "guess" : "unsorted");
            o->setProperty ("sampleRate", s.audio.sampleRate);
            o->setProperty ("bitDepth", s.audio.bitDepth);
            o->setProperty ("float", s.audio.isFloat);
            o->setProperty ("channels", s.audio.channels);
            o->setProperty ("lengthInSamples", s.audio.lengthInSamples);
            o->setProperty ("peakDb", s.audio.peak > 0 ? juce::var (20.0 * std::log10 ((double) s.audio.peak)) : juce::var());
        }
        o->setProperty ("issues", issuesToVar (s.issues));
        files.add (juce::var (o));
    }

    auto* root = new juce::DynamicObject();
    root->setProperty ("mixprepVersion", MIXPREP_VERSION);
    root->setProperty ("folder", session.folder.getFullPathName());
    root->setProperty ("issues", issuesToVar (session.issues));
    root->setProperty ("files", files);
    return juce::JSON::toString (juce::var (root)) + "\n";
}

} // namespace mixprep
