#include "Align.h"
#include "AudioFile.h"
#include "Cuts.h"
#include "Exporter.h"
#include "Report.h"
#include "SongMixer.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <unistd.h>
#endif

using juce::String;

static const char* const usage =
    "MixPrep " MIXPREP_VERSION " - names, groups, orders and checks a folder of stems\n"
    "\n"
    "  mixprep <folder>            show the report, then ask whether to export.\n"
    "                              On Windows, drop a folder onto the program to do this\n"
    "  mixprep scan <folder>       only show the report\n"
    "  mixprep export <folder>     export without asking; replaces the last export\n"
    "      --to <folder>           where to export (default: next to the stems)\n"
    "      --song                  also make a .dawproject song file with folder tracks, for\n"
    "                              Studio One 6.5+, Fender Studio Pro, Cubase 14 and Bitwig\n"
    "      --reaper                also make a song file for Reaper\n"
    "      --rough-mix             also write the stems together as one stereo file\n"
    "      --mix-sheet             also write down where every fader, pan and mute is\n"
    "      --flat                  one folder for everything, instead of one per group\n"
    "      --no-buses              leave the group buses out of the song file\n"
    "      --mono                  turn stereo files with two identical sides into mono\n"
    "      --cut-silence           cut the silence out: clips in a song file, or else silence in the files\n"
    "      --mute-gaps             silence steady background noise between parts\n"
    "  mixprep align <folder>      show which stems recorded the same thing, and how far apart they are\n"
    "  mixprep drive <folder>      check whether the drive is fast enough to play all stems\n"
    "                              together. Takes half a minute, and makes no sound\n"
    "  mixprep rules               print the built-in naming rules, to save and edit\n"
    "\n"
    "  Options for all of them:\n"
    "      --rules <file>          use your own naming rules\n"
    "      --json <file>           also save the scan report as JSON\n"
    "      --no-subfolders         only look at files directly in the folder\n"
    "\n"
    "Your original files are never changed, and stems keep their start point and length.\n";

static void print (std::FILE* to, const String& text)  { std::fputs (text.toRawUTF8(), to); }

static int fail (const String& message)
{
    print (stderr, "mixprep: " + message + "\n");
    return 2;
}

#if JUCE_WINDOWS
/** Older Windows consoles print colour codes as text unless this is switched on. */
static bool enableColour (DWORD stream)
{
    const auto handle = GetStdHandle (stream);
    DWORD mode = 0;
    return GetConsoleMode (handle, &mode)
           && SetConsoleMode (handle, mode | 0x0004 /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */);
}

/** True when double-clicked or given a dropped folder, where the window closes on exit. */
static bool ownsConsoleWindow()
{
    DWORD ids[2];
    return GetConsoleProcessList (ids, 2) == 1;
}
#endif

enum class Mode { scan, exportNow, ask };

/** Anything except a clear yes counts as no, including a closed input. */
static bool askYesNo (const String& question)
{
    print (stdout, question + " [y/N] ");
    std::fflush (stdout);
    String answer;
    for (int c = std::getchar(); c != EOF && c != '\n'; c = std::getchar())
        answer << (char) c;
    return answer.trim().equalsIgnoreCase ("y") || answer.trim().equalsIgnoreCase ("yes");
}

static std::function<void (int, int, const String&)> progressPrinter (const char* verb)
{
    return [verb] (int done, int total, const String& name)
    {
        print (stderr, "\r\x1b[K" + String (verb) + " " + String (done + 1) + " of " + String (total) + "  " + name.substring (0, 50));
    };
}

static String clipsText (const mixprep::Session& session)
{
    const auto cuts = mixprep::countCuts (session);
    return cuts.stems == 0 ? String ("There was no silence to cut.\n")
                           : "Silence cut from " + String (cuts.stems) + (cuts.stems == 1 ? " stem: " : " stems: ") + String (cuts.clips) + (cuts.clips == 1 ? " clip.\n" : " clips.\n");
}

static int process (Mode mode, const juce::StringArray& args)
{
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    juce::File folder, jsonFile, destination;
    auto rules = mixprep::NamingRules::builtIn();
    mixprep::ScanOptions scanOptions;
    mixprep::ExportOptions exportOptions;

    for (int i = 0; i < args.size(); ++i)
    {
        const auto& a = args[i];
        if (mode != Mode::exportNow && (a == "--to" || a == "--song" || a == "--reaper" || a == "--rough-mix" || a == "--mix-sheet" || a == "--flat" || a == "--no-buses" || a == "--mono" || a == "--mute-gaps" || a == "--cut-silence"))
            return fail (a + " only works with: mixprep export");

        if (a == "--no-subfolders")
            scanOptions.includeSubfolders = false;
        else if (a == "--song")
            exportOptions.songFile = true;
        else if (a == "--reaper")
            exportOptions.reaperFile = true;
        else if (a == "--rough-mix")
            exportOptions.roughMix = true;
        else if (a == "--mix-sheet")
            exportOptions.mixSheet = true;
        else if (a == "--no-buses")
            exportOptions.groupBuses = false;
        else if (a == "--flat")
            exportOptions.groupFolders = false;
        else if (a == "--mono")
            exportOptions.fakeStereoToMono = true;
        else if (a == "--cut-silence")
            exportOptions.cuts = true;
        else if (a == "--mute-gaps")
            exportOptions.muteGaps = true;
        else if (a == "--rules" || a == "--json" || a == "--to")
        {
            if (++i >= args.size())
                return fail (a + " needs a path after it");
            const auto file = cwd.getChildFile (args[i]);
            if (a == "--json")
                jsonFile = file;
            else if (a == "--to")
                destination = file;
            else
            {
                if (! file.existsAsFile())
                    return fail ("can't find the rules file " + file.getFullPathName());
                String error;
                auto loaded = mixprep::NamingRules::fromJson (file.loadFileAsString(), error);
                if (! loaded)
                    return fail ("problem in " + file.getFileName() + ": " + error);
                rules = *loaded;
            }
        }
        else if (a.startsWith ("--"))
            return fail ("unknown option " + a);
        else if (folder != juce::File())
            return fail ("give one folder at a time (put quotes around a path with spaces)");
        else
            folder = cwd.getChildFile (a);
    }

    if (exportOptions.songFile && exportOptions.reaperFile)
        return fail ("choose one kind of song file: --song or --reaper");
    if (folder == juce::File())
        return fail ("which folder? Try: mixprep scan \"path/to/stems\"");
    if (! folder.isDirectory())
        return fail ("not a folder: " + folder.getFullPathName());

   #if JUCE_WINDOWS
    const bool liveProgress = enableColour (STD_ERROR_HANDLE), canColour = enableColour (STD_OUTPUT_HANDLE);
   #else
    const bool liveProgress = isatty (fileno (stderr)) != 0, canColour = isatty (fileno (stdout)) != 0;
   #endif
    if (liveProgress)
    {
        scanOptions.onProgress = progressPrinter ("Checking");
        exportOptions.onProgress = progressPrinter ("Exporting");
    }
    const auto clearProgress = [liveProgress] { if (liveProgress) print (stderr, "\r\x1b[K"); };

    auto session = mixprep::scanFolder (folder, rules, scanOptions);
    clearProgress();
    if (session.files.empty())
        return fail ("no audio files in " + folder.getFullPathName());

    if (mode != Mode::exportNow)
        print (stdout, mixprep::makeTextReport (session, canColour && std::getenv ("NO_COLOR") == nullptr));

    if (jsonFile != juce::File())
    {
        if (! jsonFile.replaceWithText (mixprep::makeJsonReport (session), false, false, "\n"))
            return fail ("couldn't write " + jsonFile.getFullPathName());
        print (stdout, "Report saved to " + jsonFile.getFullPathName() + "\n");
    }
    if (mode == Mode::scan)
        return 0;

    if (destination == juce::File())
        destination = mixprep::suggestExportFolder (session);

    if (mode == Mode::ask)
    {
        const auto fakeStereo = std::count_if (session.files.begin(), session.files.end(),
                                               [] (auto& s) { return s.audio.stereo == mixprep::StereoKind::identical; });
        print (stdout, "\nExport goes to this folder and leaves your originals alone:\n  " + destination.getFullPathName() + "\n"
               + (destination.isDirectory() ? "It already exists, so the last export in it will be replaced.\n\n" : "\n"));
        if (! askYesNo ("Export with these names?"))
        {
            print (stdout, "\nNothing was exported.\n");
            return 0;
        }
        exportOptions.songFile = askYesNo ("Also make a song file with folder tracks and group buses, for Studio One / Studio Pro?");
        if (fakeStereo > 0)
            exportOptions.fakeStereoToMono = askYesNo ("Turn " + String ((int) fakeStereo) + " fake stereo file(s) into mono?");
        exportOptions.muteGaps = askYesNo ("Silence steady background noise between parts? Nothing moves.");
        print (stdout, "\n");
    }

    if (exportOptions.cuts)
        mixprep::cutSilence (session);
    const auto result = mixprep::exportSession (session, destination, exportOptions);
    clearProgress();
    if (result.error.isNotEmpty())
        return fail (result.error);

    int copied = 0, mono = 0, muted = 0;
    for (auto& f : result.files)
    {
        if (f.error.isNotEmpty())
        {
            print (stdout, "NOT EXPORTED: " + f.stem->relativePath + ": " + f.error + "\n");
            continue;
        }
        copied += f.isExactCopy();
        mono += f.madeMono;
        muted += ! f.muted.empty();
    }
    print (stdout, "Exported " + String ((int) result.files.size() - result.numFailed()) + " of " + String ((int) session.files.size())
                   + " files: " + String (copied) + " exact copies, " + String (mono) + " made mono, "
                   + String (muted) + " with gaps silenced.\n"
                   + (exportOptions.cuts && result.songFile != juce::File() ? clipsText (session) : String())
                   + (result.songFile != juce::File() ? "Song file: " + result.songFile.getFileName() + "\n" : String())
                   + "Folder: " + result.folder.getFullPathName() + "\n"
                   + (result.replacedPrevious ? "The previous export there was replaced.\n" : "")
                   + "Details are in \"MixPrep report.txt\" there.\n");
    if (result.previousInUse)
        print (stdout, "\nNOTE: the previous export couldn't be replaced because one of its files is open.\n"
                       "Close your DAW and export again to replace it. For now, this export has its own folder (above).\n");
    else if (result.folder != destination)
        print (stdout, "\nNOTE: this export is incomplete, so the previous one was kept and this one has its own folder (above).\n");

   #if JUCE_WINDOWS
    if (mode == Mode::ask && ownsConsoleWindow())
        result.folder.startAsProcess();     // shows the folder in Explorer
   #endif
    if (result.songFileError.isNotEmpty())
        print (stdout, "SONG FILE NOT MADE: " + result.songFileError + "\n");
    if (result.roughMixError.isNotEmpty())
        print (stdout, "ROUGH MIX NOT MADE: " + result.roughMixError + "\n");
    return result.succeeded() ? 0 : 1;
}

/** Plays all stems together the way the app does, but to nowhere, and jumps around in them.
    Returns 1 when playback would have breaks. */
static int checkDrive (const juce::StringArray& args)
{
    if (args.size() != 1)
        return fail ("which folder? Try: mixprep drive \"path/to/stems\"");
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (args[0]);
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::vector<mixprep::SongMixer::Stem> stems;
    double seconds = 0, rate = 48000;
    for (auto& f : folder.findChildFiles (juce::File::findFiles, true, formats.getWildcardForAllFormats()))
        if (const auto reader = mixprep::openAudioFile (f, formats); reader != nullptr && reader->sampleRate > 0 && reader->lengthInSamples > 0)
        {
            rate = reader->sampleRate;
            stems.push_back ({ f, (double) reader->lengthInSamples / rate, true });
            seconds = juce::jmax (seconds, stems.back().seconds);
        }
    if (stems.empty())
        return fail ("no audio files in " + folder.getFullPathName());

    constexpr int blockSize = 480;
    mixprep::SongMixer mixer;
    juce::AudioBuffer<float> block (2, blockSize);
    mixer.prepareToPlay (blockSize, rate);
    mixer.setStems (stems);
    int breaks = 0;
    double longest = 0;
    print (stdout, String ((int) stems.size()) + " stems, " + String (seconds, 0) + " seconds\n");
    for (const auto place : { 0.0, 0.5, 0.2, 0.8, 0.4 })
    {
        mixer.setPosition (place * seconds);
        mixer.start();
        const auto begin = juce::Time::getMillisecondCounterHiRes();
        const auto now = [&] { return (juce::Time::getMillisecondCounterHiRes() - begin) / 1000.0; };
        double started = -1, silent = 0;
        for (int n = 0; n * blockSize / rate < 6.0; ++n)
        {
            while (now() < n * blockSize / rate)        // no sooner than a sound card would ask for it
                juce::Thread::sleep (1);
            mixer.getNextAudioBlock ({ &block, 0, blockSize });
            if (! mixer.isWaiting() && started < 0)
                started = now();
            else if (mixer.isWaiting() && started >= 0)
                silent += blockSize / rate;
        }
        const auto speed = mixer.getDriveSpeed();
        breaks += speed.breaks + (started < 0);
        longest = juce::jmax (longest, started < 0 ? 6.0 : started);
        print (stdout, "From " + String (place * seconds, 1) + " s: " + (started < 0 ? String ("never started") : "started after " + String (started, 2) + " s")
                       + ", " + String (speed.breaks) + " breaks" + (silent > 0 ? " of " + String (silent, 1) + " s together" : String())
                       + ". One part of a stem took " + String (speed.partSeconds * 1000.0, 1) + " ms; it could read " + String ((int) juce::jmin (9999.0, speed.inTime)) + " stems in time\n");
        std::fflush (stdout);
        mixer.stop();
        mixer.getNextAudioBlock ({ &block, 0, blockSize });
    }
    print (stdout, breaks > 0 ? "This drive is too slow for these stems: playback would have breaks. Copy them to a faster one\n"
                              : "Fast enough: no breaks, and at most " + String (longest, 2) + " s until it starts\n");
    return breaks > 0 ? 1 : 0;
}

/** Lists what the window for lining up stems would offer. */
static int findPairs (const juce::StringArray& args)
{
    if (args.size() != 1)
        return fail ("which folder? Try: mixprep align \"path/to/stems\"");
    const auto rules = mixprep::NamingRules::builtIn();
    const auto session = mixprep::scanFolder (juce::File::getCurrentWorkingDirectory().getChildFile (args[0]), rules);
    const auto stem = [&] (const String& path) -> const mixprep::StemFile&
    {
        return *std::find_if (session.files.begin(), session.files.end(), [&] (auto& s) { return s.relativePath == path; });
    };
    const auto pairs = mixprep::findTogether (session);
    if (pairs.empty())
        print (stdout, "No stems recorded the same thing.\n");
    for (auto& p : pairs)
    {
        const auto &stays = stem (p.stays), &moves = stem (p.moves);
        auto moved = moves;
        moved.shift = mixprep::shiftToFit (p, stays, moves);
        if (mixprep::needsFlip (p, stays, moved))
            mixprep::flip (moved);
        const auto percent = [] (float fit) { return String (juce::roundToInt (fit * 100.0f)) + "%"; };
        print (stdout, moves.name.cleanName + ": " + mixprep::millisecondsText (p.delay) + (p.delay < 0 ? " before " : " behind ") + stays.name.cleanName
                       + (p.flip ? ", and upside down" : "") + ". They fit " + percent (mixprep::fitNow (p, stays, moves)) + ", lined up " + percent (mixprep::fitNow (p, stays, moved))
                       + (p.distant ? ". A room or kit microphone, which often sounds best as it is" : p.clear ? "" : ". Not sure: check it by ear") + ". A hit is at " + mixprep::formatTime (p.moment) + "\n");
    }
    return 0;
}

static int run (juce::StringArray args)
{
    if (args.isEmpty() || args[0] == "--help" || args[0] == "-h" || args[0] == "help")
    {
        print (stdout, usage);
        return args.isEmpty() ? 2 : 0;
    }

    const auto command = args[0];
    if (command == "scan" || command == "export")
    {
        args.remove (0);
        return process (command == "scan" ? Mode::scan : Mode::exportNow, args);
    }
    if (command == "align")
    {
        args.remove (0);
        return findPairs (args);
    }
    if (command == "drive")
    {
        args.remove (0);
        return checkDrive (args);
    }
    if (command == "rules")
    {
        print (stdout, mixprep::NamingRules::builtInJson());
        return 0;
    }
    // A folder dropped onto the program arrives without a command.
    if (juce::File::getCurrentWorkingDirectory().getChildFile (command).isDirectory())
        return process (Mode::ask, args);
    return fail ("unknown command \"" + command + "\". Run mixprep --help");
}

int main (int argc, char* argv[])
{
   #if JUCE_WINDOWS
    SetConsoleOutputCP (CP_UTF8);
    // Plain argv loses characters outside the system code page.
    juce::StringArray args = juce::StringArray::fromTokens (String (GetCommandLineW()), true);
    for (auto& a : args)
        a = a.unquoted();
    args.removeEmptyStrings();
    juce::ignoreUnused (argc, argv);
   #else
    juce::StringArray args;
    for (int i = 0; i < argc; ++i)
        args.add (String::fromUTF8 (argv[i]));
   #endif
    args.remove (0);

    const auto result = run (args);

   #if JUCE_WINDOWS
    if (ownsConsoleWindow())
    {
        print (stdout, "\nPress Enter to close.");
        std::getchar();
    }
   #endif
    return result;
}
