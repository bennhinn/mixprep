#include "About.h"
#include "Align.h"
#include "AudioFile.h"
#include "Buses.h"
#include "Levels.h"
#include "Mix.h"
#include "Panning.h"
#include "Compare.h"
#include "Cuts.h"
#include "Daws.h"
#include "DemoSong.h"
#include "FinalCheck.h"
#include "Loading.h"
#include "SongFile.h"
#include "PlaybackSource.h"
#include "Report.h"
#include "SessionEditor.h"
#include "SongMemory.h"
#include "SongMixer.h"
#include "SoundOutput.h"
#include <functional>
#include <iostream>
#include <limits>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

using namespace mixprep;
using juce::File;
using juce::String;

struct AboutTests : juce::UnitTest
{
    AboutTests() : UnitTest ("About") {}

    void runTest() override
    {
        beginTest ("What's new");
        {
            const auto some = parseChanges ("# Title\n- not one of them\n\n## 1.2.0\r\n- One.\n-Not this\n- Two.\n## 1.1.0\n");
            expect (some.size() == 2 && some[0].version == "1.2.0" && some[0].changes == juce::StringArray { "One.", "Two." });
            expect (some.size() == 2 && some[1].version == "1.1.0" && some[1].changes.isEmpty());

            const auto all = releases();
            expect (! all.empty() && all.front().version == MIXPREP_VERSION, "this version has to be in CHANGES.md");
            for (size_t i = 0; i < all.size(); ++i)
            {
                expect (! all[i].changes.isEmpty(), all[i].version);
                const auto number = [] (const String& v) { return v.upToFirstOccurrenceOf (".", false, false).getIntValue() * 1000000 + v.fromFirstOccurrenceOf (".", false, false).getIntValue() * 1000 + v.fromLastOccurrenceOf (".", false, false).getIntValue(); };
                expect (i == 0 || number (all[i].version) < number (all[i - 1].version), all[i].version + " is in the wrong place");
            }
        }

        beginTest ("Licences");
        {
            const auto text = licences();
            for (auto* part : { "JUCE 9.", "SIL OPEN FONT LICENSE", "FLAC", "Xiph.Org Foundation", "Opus", "HarfBuzz", "Apache License", "PNG Reference Library", "Google Inc.", "Independent JPEG Group", "Jean-loup Gailly", "@fefanto" })
                expect (text.contains (part), part);
        }

        beginTest ("A report about a problem");
        {
            ProblemDetails d;
            auto text = describeProblem (d);
            expect (text.startsWith ("MixPrep " MIXPREP_VERSION ", ") && text.contains ("Song: none open") && ! text.contains ("What MixPrep said"));
            expect (! text.contains ("Window:") && ! text.contains ("Sound:"));

            const auto home = File::getSpecialLocation (File::userHomeDirectory);
            Session s;
            s.folder = home.getChildFile ("Secret Song");
            s.files.resize (3);
            for (auto& f : s.files)
            {
                f.name.cleanName = "Secret Stem";
                f.audio.readable = true;
                f.audio.sampleRate = 44100;
                f.audio.bitDepth = 24;
                f.audio.lengthInSamples = 44100 * 60;
            }
            s.files[1].audio.sampleRate = 48000;
            s.files[1].audio.lengthInSamples = 48000 * 125;
            s.files[2].audio.readable = false;
            d.song = &s;
            d.window = "1280 x 860";
            d.sound = "Speakers, 2 outputs, 48 kHz";
            d.daw = "Reaper";
            d.messages = { "14:02  Can't open " + home.getChildFile ("a.wav").getFullPathName() + ".", "14:05  Something else." };
            text = describeProblem (d);
            expect (text.contains ("Song: 3 stems, 2:05, 44.1 kHz and 48 kHz, 24-bit, 1 can't be read\n"), text);
            expect (text.contains ("Window: 1280 x 860\n") && text.contains ("Sound: Speakers, 2 outputs, 48 kHz\n") && text.contains ("Exports for: Reaper\n"));
            expect (text.endsWith ("What MixPrep said:\n14:02  Can't open ~" + File::getSeparatorString() + "a.wav.\n14:05  Something else.\n"), text);
            expect (! text.contains ("Secret") && ! text.contains (home.getFullPathName()), "no names of songs, stems or people");
        }
    }
};

struct NameTests : juce::UnitTest
{
    NameTests() : UnitTest ("Names") {}
    const NamingRules rules = NamingRules::builtIn();

    ParsedName one (const String& s, const String& folder = {})  { return parseNames ({ { s, folder } }, rules)[0]; }

    void check (const String& in, const String& expected, const String& group)
    {
        const auto r = one (in);
        expectEquals (r.cleanName, expected, "name of " + in);
        expectEquals (r.group, group, "group of " + in);
    }

    /** Pairs of original and expected names, parsed together. */
    void session (const std::vector<std::pair<String, String>>& files)
    {
        std::vector<NameInput> in;
        for (auto& f : files)
            in.push_back ({ f.first, {} });
        const auto out = parseNames (in, rules);
        for (size_t i = 0; i < files.size(); ++i)
            expectEquals (out[i].cleanName, files[i].second, "name of " + files[i].first);
    }

    void runTest() override
    {
        beginTest ("Which DAW a shortcut starts");
        {
            struct Case { const char* name; const char* id; double version; };
            for (auto& c : std::initializer_list<Case> { { "Studio One 7", "studio", 7 }, { "Studio One 6.5 Professional", "studio", 6.5 }, { "Studio One 5", "", 0 },
                                                         { "Fender Studio Pro 8", "studio", 8 }, { "Studio Pro", "studio", 0 }, { "Fender Studio", "", 0 }, { "Studio One 7 Help", "", 0 },
                                                         { "Visual Studio Pro 2022", "", 0 }, { "Cubase 14", "cubase", 14 }, { "Cubase Artist 13", "", 0 }, { "Nuendo 14", "cubase", 14 },
                                                         { "Cubasis 3", "", 0 }, { "Bitwig Studio", "bitwig", 0 }, { "Bitwig Studio 5.2", "bitwig", 5.2 }, { "REAPER (x64)", "reaper", 0 },
                                                         { "REAPER (x64) (create new project)", "", 0 }, { "ReaperBlog", "", 0 }, { "Pro Tools", "protools", 0 }, { "Pro Tools Intro", "protools", 0 },
                                                         { "Ableton Live 12 Suite", "ableton", 12 }, { "FL Studio 2024", "fl", 2024 }, { "FL Studio 20 (64bit)", "fl", 20 },
                                                         { "Uninstall REAPER", "", 0 }, { "", "", 0 } })
            {
                double version = 0;
                const auto id = dawOfShortcut (c.name, &version);
                expect (id == c.id && (id.isEmpty() || juce::exactlyEqual (version, c.version)), String (c.name) + ": " + id + " " + String (version));
            }
            juce::StringArray ids;
            for (auto& d : daws())
            {
                ids.add (d.id);
                expect (&findDaw (d.id) == &d && String (d.hint).isNotEmpty() && (! d.opensSong || d.takesSong()));
            }
            ids.removeDuplicates (false);
            expectEquals (ids.size(), (int) daws().size());
            expect (daws().back().isOther() && &findDaw ("nothing") == &daws().front());
        }

        beginTest ("Common names");
        check ("KIK_in_03", "Kick In", "Drums");
        check ("01_Kick", "Kick", "Drums");
        check ("Kick_01-01", "Kick", "Drums");
        check ("kickin", "Kick In", "Drums");
        check ("snaretop", "Snare Top", "Drums");
        check ("SnareTop", "Snare Top", "Drums");
        check ("Bass Drum", "Kick", "Drums");
        check ("HiHat", "Hi-Hat", "Drums");
        check ("Drum OH L", "Overhead L", "Drums");
        check ("Drum Bus", "Drum Bus", "Drums");
        check ("Drums", "Drums", "Drums");
        check ("Claps", "Claps", "Drums");
        check ("Perc Shaker", "Shaker", "Percussion");
        check ("Bass DI", "Bass DI", "Bass");
        check ("808_Bass", "808", "Bass");
        check ("Kick 808", "Kick 808", "Drums");
        check ("Kick SM57", "Kick SM57", "Drums");
        check ("AC GTR L", "Acoustic Guitar L", "Guitars");
        check ("12 String", "12-String Guitar", "Guitars");
        check ("Gtr Room", "Guitar Room", "Guitars");
        check ("Synth Bass", "Synth Bass", "Bass");
        check ("Pno.L", "Piano L", "Keys");
        check ("37_Hammond", "Hammond", "Keys");
        check ("26_ElecGtr2DT", "Electric Guitar 2 DT", "Guitars");
        check ("LeadVox", "Lead Vocal", "Vocals");
        check ("leadvox_02", "Lead Vocal", "Vocals");
        check ("Vox Lead Dbl", "Lead Vocal Double", "Vocals");
        check ("BVs", "Backing Vocals", "Vocals");
        check ("BGV2", "Backing Vocal 2", "Vocals");
        check ("Bass Vocal", "Bass Vocal", "Vocals");
        check ("Snare Verb", "Snare Reverb", "FX");
        check ("Scratch Vox", "Scratch Vocal", "Reference");
        check ("Rough Mix v3", "Rough Mix", "Reference");
        check ("Vox 120bpm Am", "Vocal", "Vocals");
        check ("Vox 120 BPM F#min", "Vocal", "Vocals");

        beginTest ("Unknown names stay readable and unsorted");
        check ("Smack", "Smack", "");
        check ("McCartney", "McCartney", "");
        check ("weird thing", "Weird Thing", "");
        check (String::fromUTF8 ("ギター"), String::fromUTF8 ("ギター"), "");
        check ("03", "3", "");
        check ("___", "___", "");
        check ("bounce", "Bounce", "");

        beginTest ("Song titles are removed");
        session ({ { "Midnight Run_Kick", "Kick" }, { "Midnight Run_Snare", "Snare" },
                   { "Midnight Run_Bass", "Bass" }, { "Midnight Run_Vox", "Vocal" }, { "Midnight Run", "Midnight Run" } });
        session ({ { "Bass Down Low - Kick", "Kick" }, { "Bass Down Low - Snare", "Snare" },
                   { "Bass Down Low - Gtr", "Guitar" }, { "Bass Down Low - Vox", "Vocal" } });
        session ({ { "Song 01 Kick", "Kick" }, { "Song 02 Snare", "Snare" }, { "Song 03 Gtr", "Guitar" }, { "Song 04 Vox", "Vocal" } });

        beginTest ("Shared instrument words are not mistaken for a title");
        session ({ { "Vox Lead", "Lead Vocal" }, { "Vox Double", "Vocal Double" }, { "Vox Whisper", "Vocal Whisper" }, { "Vox Shout", "Vocal Shout" } });
        session ({ { "Gtr 1", "Guitar 1" }, { "Gtr 2", "Guitar 2" }, { "Gtr 3", "Guitar 3" }, { "Gtr 4", "Guitar 4" } });

        beginTest ("Names never clash");
        session ({ { "Tom_01", "Tom 1" }, { "Tom_02", "Tom 2" } });
        session ({ { "Kick v1", "Kick V1" }, { "Kick v2", "Kick V2" } });
        session ({ { "Vox", "Vocal" }, { "vocal", "Vocal (2)" }, { "VOC", "Vocal (3)" } });
        session ({ { "Gtr 1 Clean", "Guitar 1 Clean" }, { "Gtr 2", "Guitar 2" } });

        beginTest ("Folder names help");
        expect (one ("Room").confidence == Confidence::guess);
        expect (one ("Room", "Drums").confidence == Confidence::sure);
        expectEquals (one ("Smack", "Drums").group, String ("Drums"));
        expect (one ("Smack", "Drums").confidence == Confidence::guess);
        expectEquals (one ("Vox", "Drums").group, String ("Vocals"));

        beginTest ("Rules files are checked");
        String error;
        expect (! NamingRules::fromJson ("{ nope", error) && error.isNotEmpty());
        expect (! NamingRules::fromJson ("{}", error) && error.isNotEmpty());
        expect (! NamingRules::fromJson (R"({"groups":["A"],"instruments":[{"label":"X","group":"B","aliases":["x"]}]})", error));
        expect (error.contains ("\"B\""));
        const auto custom = NamingRules::fromJson (R"({"groups":["Beats"],"instruments":[{"label":"Smack","group":"Beats","aliases":["smack"]}]})", error);
        expect (custom.has_value());
        expectEquals (parseNames ({ { "smack", {} } }, *custom)[0].group, String ("Beats"));
    }
};

/** Reads like a drive that needs a while to find its place, however little is read. One head for all files. */
struct SlowReader final : juce::AudioFormatReader
{
    SlowReader (std::unique_ptr<juce::AudioFormatReader> r, int ms) : AudioFormatReader (nullptr, "Slow"), reader (std::move (r)), milliseconds (ms)
    {
        sampleRate = reader->sampleRate;
        bitsPerSample = reader->bitsPerSample;
        lengthInSamples = reader->lengthInSamples;
        numChannels = reader->numChannels;
        usesFloatingPointData = reader->usesFloatingPointData;
    }
    bool readSamples (int* const* to, int channels, int offset, juce::int64 start, int num) override
    {
        juce::Thread::sleep (milliseconds);
        return reader->readSamples (to, channels, offset, start, num);
    }
    std::unique_ptr<juce::AudioFormatReader> reader;
    int milliseconds;
};

struct ScanTests : juce::UnitTest
{
    explicit ScanTests (const String& name = "Scanning") : UnitTest (name) {}

    using Signal = std::function<float (int channel, int sample)>;
    juce::TemporaryFile temp;
    File dir = temp.getFile();
    juce::Random random { 7 };

    void write (const String& path, int channels, int length, const Signal& signal, double rate = 48000, int bits = 24)
    {
        juce::AudioBuffer<float> buffer (channels, length);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < length; ++i)
                buffer.setSample (c, i, signal (c, i));

        const auto file = dir.getChildFile (path);
        file.getParentDirectory().createDirectory();
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions()
                          .withSampleRate (rate).withNumChannels (channels).withBitsPerSample (bits)
                          .withSampleFormat (bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                        : juce::AudioFormatWriterOptions::SampleFormat::integral));
        expect (writer != nullptr && writer->writeFromAudioSampleBuffer (buffer, 0, length));
    }

    static Signal sine (double hz, double level, double rate = 48000)
    {
        return [=] (int, int i) { return (float) (level * std::sin (juce::MathConstants<double>::twoPi * hz * i / rate)); };
    }
    static Signal hardClip (Signal s, float limit = 1.0f)
    {
        return [=] (int c, int i) { return juce::jlimit (-limit, limit, s (c, i)); };
    }
    Signal noise()  { return [this] (int, int) { return random.nextFloat() * 0.4f - 0.2f; }; }

    /** A sound card is much slower than this, so it waits until enough was read ahead. */
    static void nextBlock (SongMixer& mixer, juce::AudioBuffer<float>& block)
    {
        for (int i = 0; i < 5000 && ! mixer.isReady (block.getNumSamples()); ++i)
            juce::Thread::sleep (1);
        mixer.getNextAudioBlock ({ &block, 0, block.getNumSamples() });
    }

    void fresh()        { dir.deleteRecursively(); dir.createDirectory(); }
    Session scan()      { return scanFolder (dir, NamingRules::builtIn()); }

    StemFile& find (Session& s, const String& path)     { return const_cast<StemFile&> (find (std::as_const (s), path)); }
    const StemFile& find (const Session& s, const String& path)
    {
        for (auto& f : s.files)
            if (f.relativePath == path)
                return f;
        expect (false, "missing " + path);
        return s.files.front();
    }

    static String codes (const StemFile& f)
    {
        juce::StringArray c;
        for (auto& i : f.issues)
            c.add (i.code);
        return c.joinIntoString (",");
    }

    void runTest() override
    {
        constexpr int n = 96000;

        beginTest ("Clipping");
        for (int bits : { 16, 24, 32 })
            for (double hz : { 30.0, 60.0, 440.0, 3000.0 })
            {
                fresh();
                const auto label = String (hz) + " Hz, " + String (bits) + " bit";
                write ("clean.wav", 1, n, sine (hz, 0.99999), 48000, bits);
                write ("clean96.wav", 1, n, sine (hz, 0.99999, 96000), 96000, bits);
                write ("clipped.wav", 1, n, hardClip (sine (hz, 2.0)), 48000, bits);
                const auto s = scan();
                expectEquals (find (s, "clean.wav").audio.clippedPlaces, 0, "clean " + label);
                expectEquals (find (s, "clean96.wav").audio.clippedPlaces, 0, "clean 96k " + label);
                // Two seconds of a sine has 2 * hz peaks each way.
                expectWithinAbsoluteError (find (s, "clipped.wav").audio.clippedPlaces, (int) (4 * hz), 2, "clipped " + label);
            }

        beginTest ("Float peaks over zero are not clipping");
        fresh();
        write ("Vox.wav", 1, n, sine (440, 1.6), 48000, 32);
        expectEquals (codes (scan().files[0]), String ("over_zero"));

        beginTest ("Stereo checks");
        fresh();
        write ("same.wav", 2, n, sine (200, 0.4));
        write ("wide.wav", 2, n, noise());
        write ("inverted.wav", 2, n, [] (int c, int i) { return (c ? -0.4f : 0.4f) * std::sin ((float) i * 0.02f); });
        write ("left.wav", 2, n, [] (int c, int i) { return c ? 0.0f : 0.3f * std::sin ((float) i * 0.03f); });
        write ("right.wav", 2, n, [] (int c, int i) { return c ? 0.3f * std::sin ((float) i * 0.04f) : 0.0f; });
        write ("dithered.wav", 2, n, [this] (int, int i) { return 0.3f * std::sin ((float) i * 0.05f) + (random.nextFloat() - 0.5f) / 32768.0f; }, 48000, 16);
        write ("quiet wide.wav", 2, n, [this] (int, int) { return (random.nextFloat() - 0.5f) * 0.0004f; });
        {
            const auto s = scan();
            expectEquals (codes (find (s, "same.wav")), String ("fake_stereo"));
            expectEquals (codes (find (s, "dithered.wav")), String ("fake_stereo"));
            expectEquals (codes (find (s, "wide.wav")), String());
            expectEquals (codes (find (s, "inverted.wav")), String());
            expectEquals (codes (find (s, "quiet wide.wav")), String());
            expect (find (s, "left.wav").audio.stereo == StereoKind::leftOnly);
            expect (find (s, "right.wav").audio.stereo == StereoKind::rightOnly);
        }

        beginTest ("Silence, DC offset and corrupt samples");
        fresh();
        write ("silent.wav", 2, n, [] (int, int) { return 0.0f; });
        write ("silent too.wav", 2, n, [] (int, int) { return 0.0f; });
        write ("dc.wav", 1, n, [] (int, int i) { return -0.02f + 0.3f * std::sin ((float) i * 0.02f); });
        write ("nan.wav", 1, n, [] (int, int i) { return i == 50 ? std::nanf ("") : 0.3f * std::sin ((float) i * 0.03f); }, 48000, 32);
        {
            const auto s = scan();
            expectEquals (codes (find (s, "silent.wav")), String ("silent"));
            expectEquals (codes (find (s, "silent too.wav")), String ("silent"));
            expectEquals (codes (find (s, "dc.wav")), String ("dc_offset"));
            expectEquals (codes (find (s, "nan.wav")), String ("invalid_samples"));
        }

        beginTest ("Short bass notes don't look like DC offset");
        for (int length : { 1000, 5000, 20000, 48000 })
        {
            fresh();
            write ("Sub.wav", 1, length, sine (31, 0.99));
            expectEquals (codes (scan().files[0]), String(), String (length) + " samples");
        }

        beginTest ("Playback converts the sample rate cleanly and protects ears");
        fresh();
        {
            const auto play = [this] (const File& f, double rate, juce::int64 from, int numSamples)
            {
                juce::AudioFormatManager formats;
                formats.registerBasicFormats();
                PlaybackSource source (std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (f)));
                source.prepareToPlay (512, rate);
                source.setNextReadPosition (from);
                juce::AudioBuffer<float> all (2, numSamples);
                for (int done = 0; done < numSamples; done += 500)      // not a multiple of the block size
                    source.getNextAudioBlock ({ &all, done, juce::jmin (500, numSamples - done) });
                expectEquals (source.getNextReadPosition(), from + numSamples);
                return all;
            };
            const auto tone = [] (double hz, double rate, double i) { return 0.5 * std::sin (juce::MathConstants<double>::twoPi * hz * i / rate); };

            for (auto rates : { std::pair<int, int> { 44100, 48000 }, { 48000, 44100 }, { 96000, 48000 }, { 48000, 48000 } })
                for (double hz : { 100.0, 1000.0, 10000.0, 18000.0 })
                {
                    write ("Tone.wav", 1, rates.first, [&] (int, int i) { return (float) tone (hz, rates.first, i); }, rates.first);
                    const auto heard = play (dir.getChildFile ("Tone.wav"), rates.second, 5000, 4000);
                    double worst = 0;
                    for (int i = 0; i < heard.getNumSamples(); ++i)
                        for (int ch = 0; ch < 2; ++ch)
                            worst = juce::jmax (worst, std::abs (heard.getSample (ch, i) - tone (hz, rates.second, 5000.0 + i)));
                    expect (worst < 0.0005, String (rates.first) + " to " + String (rates.second) + " at " + String (hz) + ": " + String (worst, 6));
                }

            // What the lower rate can't hold is removed, not folded back as a wrong tone.
            write ("Tone.wav", 1, 96000, [&] (int, int i) { return (float) tone (30000, 96000, i); }, 96000);
            expect (play (dir.getChildFile ("Tone.wav"), 48000, 5000, 4000).getMagnitude (0, 4000) < 0.0005f);

            // Before the start and after the end is silence.
            write ("Tone.wav", 2, 1000, [] (int ch, int) { return ch == 0 ? 0.5f : -0.25f; });
            const auto end = play (dir.getChildFile ("Tone.wav"), 48000, 0, 2000);
            expect (std::abs (end.getSample (0, 999) - 0.5f) < 0.001f && std::abs (end.getSample (1, 0) + 0.25f) < 0.001f);
            expectEquals (end.getMagnitude (1000, 1000), 0.0f);

            // Damaged and far too loud samples.
            write ("Tone.wav", 1, 48000, [] (int, int i) { return i % 100 == 0 ? std::numeric_limits<float>::quiet_NaN() : i % 100 == 50 ? 90.0f : 0.1f; }, 48000, 32);
            for (double rate : { 44100.0, 48000.0 })
            {
                const auto loud = play (dir.getChildFile ("Tone.wav"), rate, 100, 4000);
                bool safe = true;
                for (int i = 0; i < 4000; ++i)
                    safe = safe && std::isfinite (loud.getSample (0, i)) && std::abs (loud.getSample (0, i)) < 1.4f * PlaybackSource::loudest;
                expect (safe);
            }
        }
        fresh();

        beginTest ("Many stems from a slow drive play on after a jump");
        fresh();
        {
            const int numStems = 40, rate = 44100;
            std::vector<SongMixer::Stem> stems;
            write ("Slow.wav", 1, 30 * rate, [] (int, int i) { return (i & 32) != 0 ? 0.01f : -0.01f; }, rate);
            for (int k = 0; k < numStems; ++k)
                stems.push_back ({ dir.getChildFile ("Slow " + String (k) + ".wav"), 30.0, true });
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            // One part of every stem takes more than 0.3 seconds, and the first parts are shorter than that.
            SongMixer mixer ([&] (const juce::File&) { return std::make_unique<SlowReader> (std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (dir.getChildFile ("Slow.wav"))), 8); });
            juce::AudioBuffer<float> block (2, 512);
            double waited = 0;
            /** As a sound card would ask for it. Returns how often there was a break. */
            const auto play = [&] (double seconds)
            {
                int breaks = 0, heard = 0;
                bool sounding = false;
                const auto begin = juce::Time::getMillisecondCounterHiRes();
                waited = seconds;
                for (int n = 0; n * 512 < (int) (seconds * rate); ++n)
                {
                    while (juce::Time::getMillisecondCounterHiRes() - begin < n * 512 * 1000.0 / rate)
                        juce::Thread::sleep (1);
                    mixer.getNextAudioBlock ({ &block, 0, 512 });
                    const bool sounds = block.getMagnitude (0, 512) > 0.1f;
                    if (sounds && heard++ == 0)
                        waited = n * 512.0 / rate;
                    breaks += sounding && ! sounds;
                    sounding = sounds;
                }
                return breaks;
            };
            mixer.prepareToPlay (512, rate);
            mixer.setStems (stems);
            mixer.start();
            expect (play (3.0) <= 1);
            expect (waited < 2.5, "waited " + String (waited));
            expect (mixer.hasPlenty());
            mixer.setPosition (20.0);       // far beyond what was read ahead
            expect (! mixer.hasPlenty());
            play (0.05);                        // fades out
            const auto breaks = play (3.5);
            expect (breaks <= 1, String (breaks) + " breaks");
            expect (waited < 2.0, "waited " + String (waited));
        }

        beginTest ("Large requests to the drive, and still the same bytes");
        fresh();
        {
            const int rate = 48000, length = 20 * rate;
            write ("Large.wav", 2, length, [this] (int, int) { return random.nextFloat() - 0.5f; }, rate);
            const auto file = dir.getChildFile ("Large.wav");
            juce::MemoryBlock all;
            expect (file.loadFileAsData (all));
            LargeReads stream (file);
            expectEquals (stream.getTotalLength(), (juce::int64) all.getSize());
            juce::HeapBlock<char> part (3000000);
            int wrong = 0;
            for (int k = 0; k < 300; ++k)
            {
                if (k % 3 != 0)
                    stream.setPosition (random.nextInt ((int) all.getSize() + 1000));
                if (k % 5 == 0)
                    stream.expect (random.nextInt (2000000));
                const auto at = stream.getPosition();
                const auto wanted = k % 7 == 0 ? 2500000 : random.nextInt (20000);
                const auto n = stream.read (part, wanted);
                wrong += n != (int) juce::jmin ((juce::int64) wanted, stream.getTotalLength() - at)
                         || std::memcmp (part, juce::addBytesToPointer (all.getData(), at), (size_t) n) != 0 || stream.getPosition() != at + n;
            }
            expectEquals (wrong, 0);
            expect (! LargeReads (dir.getChildFile ("Not there.wav")).isOpen());

            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            expect (openAudioFile (dir.getChildFile ("Not there.wav"), formats) == nullptr);
            auto reader = openAudioFile (file, formats);
            auto* requests = dynamic_cast<LargeReads*> (reader->input);
            expect (requests != nullptr);
            PlaybackSource source (std::move (reader));
            source.prepareToPlay (0, rate);
            juce::AudioBuffer<float> chunk (2, 98304);
            // What playback reads at a time is one request. As small ones it would be a hundred.
            for (const auto place : { 500000, 100000, 598304 })
            {
                const auto before = requests->getNumRequests();
                source.setNextReadPosition (place);
                source.getNextAudioBlock (juce::AudioSourceChannelInfo (chunk));
                expect (requests->getNumRequests() - before <= 2, String (requests->getNumRequests() - before) + " requests");
            }
            const auto before = requests->getNumRequests();
            openAudioFile (file, formats);
            auto whole = openAudioFile (file, formats);
            juce::AudioBuffer<float> block (2, 65536);
            for (int pos = 0; pos + 65536 <= length; pos += 65536)
                whole->read (block.getArrayOfWritePointers(), 2, pos, 65536);
            expect (dynamic_cast<LargeReads*> (whole->input)->getNumRequests() < 20);
            expectEquals (requests->getNumRequests(), before);
        }

        beginTest ("Stems that aren't heard are kept ready, and hold up nobody");
        fresh();
        {
            const int rate = 48000;
            std::atomic<int> reads { 0 }, opened { 0 }, milliseconds { 0 };
            /** Counts, and can be slow. */
            struct Counted final : juce::AudioFormatReader
            {
                Counted (std::unique_ptr<juce::AudioFormatReader> r, std::atomic<int>& n, std::atomic<int>& o, std::atomic<int>& ms)
                    : AudioFormatReader (nullptr, "Counted"), reader (std::move (r)), reads (n), opened (o), milliseconds (ms)
                {
                    sampleRate = reader->sampleRate;
                    bitsPerSample = reader->bitsPerSample;
                    lengthInSamples = reader->lengthInSamples;
                    numChannels = reader->numChannels;
                    usesFloatingPointData = reader->usesFloatingPointData;
                    ++opened;
                }
                ~Counted() override     { --opened; }
                bool readSamples (int* const* to, int channels, int offset, juce::int64 start, int num) override
                {
                    ++reads;
                    juce::Thread::sleep (milliseconds);
                    return reader->readSamples (to, channels, offset, start, num);
                }
                std::unique_ptr<juce::AudioFormatReader> reader;
                std::atomic<int> &reads, &opened, &milliseconds;
            };
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            // The level tells which stems play: 0.01, 0.02, 0.04 and 0.08.
            std::vector<SongMixer::Stem> all;
            for (int k = 0; k < 4; ++k)
            {
                write ("Ready " + String (k) + ".wav", 1, 40 * rate, [k] (int, int) { return 0.01f * (float) (1 << k); }, rate, 32);
                all.push_back ({ dir.getChildFile ("Ready " + String (k) + ".wav"), 40.0, true });
            }
            auto one = all;
            for (size_t k = 0; k < 4; ++k)
            {
                one[k].audible = k == 1;
                one[k].standby = k != 1;
            }
            SongMixer mixer ([&] (const File& f) { return std::make_unique<Counted> (std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (f)), reads, opened, milliseconds); });
            juce::AudioBuffer<float> block (2, 480);
            const auto level = [&] { mixer.getNextAudioBlock ({ &block, 0, 480 }); return block.getSample (0, 479); };
            const auto waitFor = [&] (float wanted)     // in seconds
            {
                const auto begin = juce::Time::getMillisecondCounterHiRes();
                while (std::abs (level() - wanted) > 0.0005f && juce::Time::getMillisecondCounterHiRes() - begin < 5000)
                    juce::Thread::sleep (1);
                return (juce::Time::getMillisecondCounterHiRes() - begin) / 1000.0;
            };
            /** Until nothing more is read. */
            const auto settle = [&]
            {
                for (int before = -1, k = 0; before != reads && k < 100; ++k)
                {
                    before = reads;
                    juce::Thread::sleep (120);
                }
            };
            mixer.prepareToPlay (480, rate);
            mixer.setStems (one);
            mixer.start();
            expect (waitFor (0.02f) < 2.0);
            expectEquals ((int) mixer.takeLevels().stems.size(), 1);
            settle();

            // All of them at once: they are there already.
            milliseconds = 400;
            mixer.setStems (all);
            expect (waitFor (0.15f) < 0.2, "the others weren't ready");
            mixer.setStems (one);
            expect (waitFor (0.02f) < 0.2);
            expectEquals (mixer.getDriveSpeed().breaks, 0);

            // After a jump the drive is so slow that the others aren't there yet. The one that is heard starts all the same.
            settle();
            milliseconds = 250;
            mixer.setPosition (30.0);
            level();
            expect (waitFor (0.0f) < 0.1);
            expect (mixer.isWaiting());
            const auto waited = waitFor (0.02f);
            expect (waited < 1.2, "waited " + String (waited));
            expect (! mixer.isWaiting());

            // Closed for a while: the files are free, and it goes on at once.
            milliseconds = 0;
            settle();
            mixer.stop();
            level();
            mixer.rest();
            for (int k = 0; k < 100 && opened > 0; ++k)
                juce::Thread::sleep (10);
            expectEquals (opened.load(), 0);
            milliseconds = 400;
            mixer.setStems (one);
            mixer.start();
            expect (waitFor (0.02f) < 0.2, "what was read is gone");
            mixer.stop();
            level();
            mixer.rest();
            for (int k = 0; k < 100 && opened > 0; ++k)
                juce::Thread::sleep (10);
            // One that was replaced meanwhile isn't played from memory.
            milliseconds = 0;
            write ("Ready 1.wav", 1, 40 * rate, [] (int, int) { return 0.05f; }, rate, 32);
            dir.getChildFile ("Ready 1.wav").setLastModificationTime (juce::Time::getCurrentTime() + juce::RelativeTime::seconds (5));
            mixer.setStems (one);
            mixer.start();
            juce::Thread::sleep (300);
            expect (waitFor (0.05f) < 2.0);
        }

        beginTest ("Stems play together, exactly in step");
        fresh();
        {
            // Every sample is different, so any slip shows.
            const auto value = [] (int stem, juce::int64 i) { return (float) ((i * (7919 + 104 * stem) + 31 * stem) % 20011) / 20011.0f * 0.2f - 0.1f; };
            const int rate = 48000, lengths[] = { 400000, 250000, 3000 };
            std::vector<SongMixer::Stem> stems;
            for (int k = 0; k < 3; ++k)
            {
                const auto file = "Stem " + String (k) + ".wav";
                write (file, k == 1 ? 1 : 2, lengths[k], [&] (int, int i) { return value (k, i); }, rate, 32);
                stems.push_back ({ dir.getChildFile (file), (double) lengths[k] / rate, true });
            }
            SongMixer mixer;
            juce::AudioBuffer<float> block (2, 512);
            const auto position = [&] { return (juce::int64) std::llround (mixer.getPosition() * rate); };
            /** Renders until this many blocks have sounded, and counts samples that aren't the expected sum. */
            const auto play = [&] (int blocks, std::vector<int> heard, bool checkFirst)
            {
                int wrong = 0;
                for (int done = 0, tries = 0; done < blocks && tries < 20000 && ! mixer.hasFinished(); ++tries)
                {
                    const auto at = position();
                    nextBlock (mixer, block);
                    if (position() == at && ! mixer.hasFinished())
                    {
                        juce::Thread::sleep (1);        // still reading
                        continue;
                    }
                    for (int i = 0; i < 512 && (done > 0 || checkFirst); ++i)
                    {
                        double sum = 0;
                        for (auto k : heard)
                            sum += at + i < lengths[k] ? value (k, at + i) : 0.0f;
                        wrong += std::abs (sum * mixer.getTrim() - block.getSample (0, i)) > 1.0e-6 || std::abs (block.getSample (0, i) - block.getSample (1, i)) > 0;
                    }
                    ++done;
                }
                return wrong;
            };

            mixer.prepareToPlay (512, rate);
            mixer.setStems (stems);
            nextBlock (mixer, block);
            expect (block.getMagnitude (0, 512) <= 0 && position() == 0);
            mixer.start();
            expectEquals (play (600, { 0, 1, 2 }, false), 0);        // beyond the end of the shortest and once around the buffer
            expectEquals (position(), (juce::int64) 600 * 512);

            stems[0].audible = false;                               // mute
            mixer.setStems (stems);
            expectEquals (play (20, { 1, 2 }, false), 0);
            stems[0].audible = true;
            stems[1].audible = false;
            mixer.setStems (stems);
            expectEquals (play (20, { 0, 2 }, false), 0);
            expectEquals (position(), (juce::int64) 640 * 512);

            mixer.setStems ({ stems[0] });                           // from the song to one stem, and back
            expectEquals (play (20, { 0 }, false), 0);
            stems[1].audible = true;
            mixer.setStems (stems);
            for (int i = 0; i < 40; ++i)                            // the first one goes on while the others load
            {
                mixer.getNextAudioBlock ({ &block, 0, 512 });
                juce::Thread::sleep (5);
            }
            expectEquals (position(), (juce::int64) 700 * 512);
            expectEquals (play (20, { 0, 1, 2 }, true), 0);

            mixer.setPosition (1.0);
            nextBlock (mixer, block);           // fades out first
            expectEquals (position(), (juce::int64) 48000);
            expectEquals (play (10, { 0, 1, 2 }, false), 0);
            expectEquals (position(), (juce::int64) 48000 + 10 * 512);

            mixer.stop();
            nextBlock (mixer, block);
            expect (std::abs (block.getSample (0, 300)) <= 0);
            const auto stoppedAt = position();
            nextBlock (mixer, block);
            expect (block.getMagnitude (0, 512) <= 0 && position() == stoppedAt);

            mixer.setPosition (8.3);
            mixer.start();
            play (100, {}, false);
            expect (mixer.hasFinished() && ! mixer.isRunning());

            // A missing file doesn't hold up the others.
            stems[1].file = dir.getChildFile ("Missing.wav");
            mixer.setStems (stems);
            mixer.setPosition (0);
            mixer.start();
            expectEquals (play (20, { 0, 2 }, false), 0);
            expectEquals (mixer.getNumUnreadable(), 1);
            expectEquals (mixer.getTrim(), 1.0f);
            mixer.stop();

            // Three loud stems go over full scale together. That must not distort.
            stems.clear();
            for (int k = 0; k < 3; ++k)
            {
                const auto file = "Loud " + String (k) + ".wav";
                write (file, 1, 48000, [] (int, int i) { return 0.8f * std::sin ((float) i * 0.05f); }, rate);
                stems.push_back ({ dir.getChildFile (file), 1.0, true });
            }
            SongMixer loud;
            loud.prepareToPlay (512, rate);
            loud.setStems (stems);
            loud.start();
            int sounded = 0, flat = 0;
            for (int tries = 0; sounded < 40 && tries < 5000; ++tries)
            {
                const auto before = loud.getPosition();
                nextBlock (loud, block);
                if (loud.getPosition() <= before)
                {
                    juce::Thread::sleep (1);
                    continue;
                }
                ++sounded;
                for (int i = 0; i < 512; ++i)
                    flat += std::abs (block.getSample (0, i)) >= 1.0f;
            }
            expectEquals (flat, 0);
            expectWithinAbsoluteError (loud.getTrim(), 0.98f / 2.4f, 0.002f);

            // While mixing it is cut off instead, always at the same level, and the volume comes after that.
            loud.setClips (true);
            loud.setTrim (1.0f);
            loud.setPosition (0);
            nextBlock (loud, block);
            loud.takeLevels();
            const auto renderLoud = [&] (int blocks)
            {
                for (int tries = 0; blocks > 0 && tries < 5000; ++tries)
                {
                    const auto was = loud.getPosition();
                    nextBlock (loud, block);
                    if (loud.getPosition() > was)
                        --blocks;
                    else
                        juce::Thread::sleep (1);
                }
            };
            renderLoud (4);
            int differ = 0;
            const auto from = (int) std::llround (loud.getPosition() * rate) - 512;
            for (int i = 0; i < 512; ++i)
                differ += std::abs (block.getSample (0, i) - juce::jlimit (-1.0f, 1.0f, 2.4f * std::sin ((float) (from + i) * 0.05f))) > 1.0e-3f;
            expectEquals (differ, 0);
            expectEquals (loud.getTrim(), 1.0f);
            loud.setVolume (0.25f);
            renderLoud (2);
            expectWithinAbsoluteError (block.getMagnitude (0, 512), 0.25f, 1.0e-5f);
            expectWithinAbsoluteError (loud.takeLevels().main.peak, 2.4f, 0.01f);       // the meters don't change
            loud.setVolume (1.0f);
            loud.setClips (false);

            // Then one of them alone isn't too loud any more.
            loud.setTrim (1.0f);
            loud.setStems ({ stems[0] });
            for (int k = 0; k < 4; ++k)
                nextBlock (loud, block);
            expectEquals (loud.getTrim(), 1.0f);
            expectWithinAbsoluteError (block.getMagnitude (0, 512), 0.8f, 0.001f);

            // Another sample rate keeps the place.
            const auto before = loud.getPosition();
            loud.prepareToPlay (512, 44100);
            expectWithinAbsoluteError (loud.getPosition(), before, 0.0001);
        }
        fresh();

        beginTest ("A loop is exact, has no gap, and can change while it plays");
        fresh();
        {
            const auto value = [] (int stem, juce::int64 i) { return i < 0 ? 0.0f : (float) ((i * (7919 + 104 * stem) + 31 * stem) % 20011) / 20011.0f * 0.2f - 0.1f; };
            const int rate = 48000, lengths[] = { 600000, 100000 };      // the second one ends inside some of the loops
            std::vector<SongMixer::Stem> stems;
            for (int k = 0; k < 2; ++k)
            {
                const auto file = "Stem " + String (k) + ".wav";
                write (file, 1, lengths[k], [&] (int, int i) { return value (k, i); }, rate, 32);
                stems.push_back ({ dir.getChildFile (file), (double) lengths[k] / rate, true });
            }
            const auto song = [&] (juce::int64 i) { return (i < lengths[0] ? value (0, i) : 0.0f) + (i < lengths[1] ? value (1, i) : 0.0f); };
            SongMixer mixer;
            juce::AudioBuffer<float> block (2, 512);
            juce::int64 from = 0, to = 0, place = 0;
            const auto secondsAt = [&] (juce::int64 i) { return (double) i / rate; };
            const auto loop = [&] (juce::int64 a, juce::int64 b)
            {
                from = a;
                to = b;
                mixer.setLoop (secondsAt (a), secondsAt (b), b > a);
            };
            int waits = 0;
            /** Counts samples that aren't what the loop should sound like. The first block may still fade. */
            const auto play = [&] (int blocks)
            {
                int wrong = 0;
                waits = 0;
                for (int done = 0, tries = 0; done < blocks && tries < 20000; ++tries)
                {
                    nextBlock (mixer, block);
                    const auto now = (juce::int64) std::llround (mixer.getPosition() * rate);
                    if (now == place)
                    {
                        ++waits;
                        juce::Thread::sleep (1);
                        continue;
                    }
                    for (int i = 0; i < 512; ++i)
                    {
                        auto expected = (double) song (place);
                        if (to > from && place < to && place >= to - 256)
                        {
                            const auto share = (double) (place - (to - 256)) / 256.0;
                            expected = expected * (1 - share) + (double) song (place - (to - from)) * share;
                        }
                        if (done > 0)
                            wrong += std::abs (expected - block.getSample (0, i)) > 2.0e-6;
                        place = place + 1 == to && to > from ? from : place + 1;
                    }
                    wrong += now != place;
                    if (done++ % 8 == 0)
                        juce::Thread::sleep (1);        // this is much faster than a sound card
                }
                return wrong;
            };

            mixer.prepareToPlay (512, rate);
            mixer.setStems (stems);
            loop (30011, 95003);
            mixer.start();
            expectEquals (play (900), 0);               // plays into it, then around it about six times
            expect (place >= from && place < to);

            const auto settle = [&] { for (int i = 0; i < 40; ++i) juce::Thread::sleep (5); };
            settle();
            loop (30011, 170000);                       // longer, while it plays: goes on without a break
            expect (mixer.isReady (2048));
            expectEquals (play (300), 0);
            expectEquals (waits, 0);
            settle();
            loop (0, 0);                                // off: plays on
            expect (mixer.isReady (2048));
            expectEquals (play (100), 0);
            expectEquals (waits, 0);

            // Going to another place: one fade, and right from there.
            const auto jump = [&] (juce::int64 where)
            {
                mixer.setPosition (secondsAt (where));
                nextBlock (mixer, block);
                place = where;
                expectEquals ((juce::int64) std::llround (mixer.getPosition() * rate), where);
            };
            jump (200000);
            expectEquals (play (100), 0);
            loop (90000, 96000);                        // a place after the loop plays on
            expectEquals (play (100), 0);
            expect (place > to);
            jump (92000);
            expectEquals (play (200), 0);
            expect (place >= from && place < to);

            // Changed right in front of its end, and to a loop that is behind the place already.
            for (int i = 0; i < 12; ++i)
            {
                mixer.setLoop (secondsAt (from), secondsAt (to - 100 * i - 1), true);
                to -= 100 * i + 1;
                nextBlock (mixer, block);
                juce::Thread::sleep (3);
            }
            jump (from);
            expectEquals (play (100), 0);
            loop (200, 1000);                           // much too short is the same as off
            to = from = 0;
            jump (590000);
            for (int i = 0; i < 200 && ! mixer.hasFinished(); ++i, juce::Thread::sleep (1))
                nextBlock (mixer, block);
            expect (mixer.hasFinished());

            // Set while paused, right from the start of the file, and at another sample rate.
            mixer.setPosition (0);
            place = 0;
            loop (0, 50000);
            mixer.start();
            expectEquals (play (300), 0);
            mixer.prepareToPlay (512, 44100);
            const auto at = mixer.getPosition();
            for (int i = 0; i < 400; ++i)
            {
                nextBlock (mixer, block);
                expect (mixer.getPosition() < secondsAt (50000));
                if (i % 8 == 0)
                    juce::Thread::sleep (1);
            }
            expect (at < secondsAt (50000));

            // A steady tone doesn't click where the loop turns back.
            write ("Tone.wav", 1, 200000, sine (100, 0.5), rate, 32);
            SongMixer tone;
            tone.prepareToPlay (512, rate);
            tone.setStems ({ { dir.getChildFile ("Tone.wav"), 200000.0 / rate, true } });
            tone.setLoop (0.5, 1.0037, true);           // turns back in the middle of a wave
            tone.setPosition (0.5);
            tone.start();
            float last = 0, most = 0;
            for (int done = 0, tries = 0; done < 200 && tries < 5000; ++tries)
            {
                const auto before = tone.getPosition();
                tone.getNextAudioBlock ({ &block, 0, 512 });    // without waiting, so it also runs dry and fades
                if (juce::exactlyEqual (before, tone.getPosition()))
                {
                    juce::Thread::sleep (1);
                    continue;
                }
                for (int i = 0; i < 512; ++i)
                {
                    const auto x = block.getSample (0, i);
                    if (done > 0)
                        most = juce::jmax (most, std::abs (x - last));
                    last = x;
                }
                ++done;
            }
            expect (most < 0.012f, String (most));      // the tone itself moves up to 0.0065 per sample
        }

        beginTest ("Playback follows the mix, and measures it");
        fresh();
        {
            const int rate = 48000;
            write ("A.wav", 1, 200000, [] (int, int) { return 0.25f; }, rate, 32);
            write ("B.wav", 2, 200000, [] (int c, int) { return c ? 0.1f : 0.3f; }, rate, 32);
            StemFile a, b;
            a.audio.channels = 1;
            b.audio.channels = 2;
            a.mix.pan = -1.0f;
            b.mix.trim = -6.0f;
            b.mix.fader = -6.0f;
            b.mix.flipRight = true;
            const auto ga = gainsOf (a), gb = gainsOf (b);
            expectWithinAbsoluteError (ga.left, std::sqrt (2.0f), 1.0e-5f);
            expectWithinAbsoluteError (ga.right, 0.0f, 1.0e-5f);
            expect (gb.right < 0 && std::abs (gb.left + gb.right) < 1.0e-6f);
            StemFile middle;
            middle.audio.channels = 1;
            middle.mix.flipLeft = true;
            expect (juce::exactlyEqual (gainsOf (middle).left, -1.0f) && juce::exactlyEqual (gainsOf (middle).right, -1.0f));

            SongMixer mixer;
            juce::AudioBuffer<float> block (2, 512);
            const auto render = [&] (int blocks)
            {
                for (int tries = 0; blocks > 0 && tries < 20000; ++tries)
                {
                    const auto at = mixer.getPosition();
                    nextBlock (mixer, block);
                    if (mixer.getPosition() > at)
                        --blocks;
                    else
                        juce::Thread::sleep (1);
                }
            };
            mixer.prepareToPlay (512, rate);
            std::vector<SongMixer::Stem> stems { { dir.getChildFile ("A.wav"), 200000.0 / rate, true, ga.left, ga.right, 0 },
                                                 { dir.getChildFile ("B.wav"), 200000.0 / rate, true, gb.left, gb.right, 2 } };
            mixer.setBuses ({ 0.5f, 1.0f, 2.0f }, 0.8f);
            mixer.setStems (stems);
            mixer.start();
            render (4);
            mixer.takeLevels();
            render (4);
            const auto left = 0.8f * (0.5f * 0.25f * ga.left + 2.0f * 0.3f * gb.left), right = 0.8f * 2.0f * 0.1f * gb.right;
            expectWithinAbsoluteError (block.getSample (0, 100), left, 1.0e-5f);
            expectWithinAbsoluteError (block.getSample (1, 100), right, 1.0e-5f);
            const auto levels = mixer.takeLevels();
            expect (levels.stems.size() == 2 && levels.buses.size() == 3);
            expectWithinAbsoluteError (levels.stems[0].peak, 0.25f * ga.left, 1.0e-5f);
            expectWithinAbsoluteError (std::sqrt (levels.stems[1].average()), 0.3 * gb.left, 1.0e-5);
            expectWithinAbsoluteError (levels.buses[2].peak, 2.0f * 0.3f * gb.left, 1.0e-5f);
            expectWithinAbsoluteError (levels.main.peak, left, 1.0e-5f);
            expect (levels.buses[1].peak <= 0 && mixer.takeLevels().main.samples == 0);

            // A change glides instead of jumping, also through zero when the polarity flips.
            stems[0].left = -ga.left;
            mixer.setStems (stems);
            const auto before = block.getSample (0, 511);
            render (1);
            auto last = before, most = 0.0f;
            for (int i = 0; i < 512; ++i)
                most = juce::jmax (most, std::abs (block.getSample (0, i) - std::exchange (last, block.getSample (0, i))));
            expect (most < 0.002f);
            render (1);
            expectWithinAbsoluteError (block.getSample (0, 100), 0.8f * (0.5f * -0.25f * ga.left + 2.0f * 0.3f * gb.left), 1.0e-5f);
            mixer.setMono (true);
            render (1);
            expect (juce::exactlyEqual (block.getSample (0, 9), block.getSample (1, 9)));
        }

        beginTest ("The waveform overview covers every sample");
        fresh();
        for (int length : { 5, 800, 801, 65536 * 2 + 123 })
        {
            // Silence with one high sample first, one low sample last, and one in the middle.
            const auto middle = length / 2;
            write ("Bass.wav", 2, length, [=] (int ch, int i) { return i == 0 ? 0.5f : i == length - 1 ? -0.25f : i == middle && ch == 1 ? 0.75f : 0.0f; });
            const auto facts = scan().files[0].audio;
            const auto& o = facts.overview;
            const auto isClose = [] (float x, double y) { return std::abs (x - y) < 0.001; };
            expectEquals ((int) o.size(), juce::jmin (length, AudioFacts::overviewSize));
            expect (isClose (o.front().getEnd(), 0.5) && isClose (o.back().getStart(), -0.25));
            expect (isClose (o[(size_t) ((juce::int64) middle * (int) o.size() / length)].getEnd(), 0.75), String (length));
            int busy = 0;
            for (auto& column : o)
                busy += ! column.isEmpty() || ! isClose (column.getStart(), 0);
            expectEquals (busy, 3);
        }

        beginTest ("Duplicates and rates; different lengths are fine");
        fresh();
        write ("Kick.wav", 1, n, sine (50, 0.4));
        write ("Kick copy.wav", 1, n, sine (50, 0.4), 48000, 32);   // 24-bit rounding makes this differ
        write ("Snare.wav", 1, n, sine (60, 0.4));
        dir.getChildFile ("Snare.wav").copyFileTo (dir.getChildFile ("Snare again.wav"));
        write ("Bass.wav", 1, n + 100, sine (70, 0.4));
        write ("Gtr.wav", 1, n / 2, sine (80, 0.4));
        write ("Vox.wav", 1, 88200, sine (90, 0.4), 44100);         // same duration, other rate
        {
            const auto s = scan();
            expectEquals (codes (find (s, "Kick.wav")) + codes (find (s, "Kick copy.wav")), String());
            expectEquals (codes (find (s, "Snare.wav")) + codes (find (s, "Snare again.wav")), String ("duplicate"));
            expectEquals (codes (find (s, "Bass.wav")), String());
            expectEquals (codes (find (s, "Gtr.wav")), String());
            expectEquals (codes (find (s, "Vox.wav")), String ("sample_rate"));
            expect (s.issues.empty());
        }

        beginTest ("No majority is a session note, not a note on every file");
        fresh();
        write ("Kick.wav", 1, 1000, sine (50, 0.4));
        write ("Bass.wav", 1, 9000, sine (60, 0.4), 44100);
        {
            const auto s = scan();
            expectEquals ((int) s.issues.size(), 1);
            expect (s.files[0].issues.empty() && s.files[1].issues.empty());
        }

        beginTest ("Bad, hidden and unrelated files");
        fresh();
        write ("Kick.wav", 1, n, sine (50, 0.4));
        write ("Cut.wav", 1, n, sine (60, 0.4));
        {
            const auto cut = dir.getChildFile ("Cut.wav");
            juce::MemoryBlock data;
            cut.loadFileAsData (data);
            cut.replaceWithData (data.getData(), data.getSize() / 2);
        }
        dir.getChildFile ("Empty.wav").create();
        dir.getChildFile ("Garbage.wav").replaceWithText ("not audio");
        dir.getChildFile ("Old.wma").replaceWithText ("unsupported");
        dir.getChildFile ("._Kick.wav").replaceWithText ("mac metadata");
        dir.getChildFile ("__MACOSX/Kick.wav").create();
        dir.getChildFile ("notes.txt").replaceWithText ("hi");
        {
            const auto s = scan();
            expectEquals ((int) s.files.size(), 5);
            expectEquals (s.otherFiles, 1);
            expectEquals (s.files[0].proposedFileName, String ("01_Kick.wav"));
            for (auto* bad : { "Cut.wav", "Empty.wav", "Garbage.wav", "Old.wma" })
                expect (codes (find (s, bad)) == "unreadable" && find (s, bad).proposedFileName.isEmpty(), bad);
        }

        beginTest ("Order, numbering, sub-folders and the JSON report");
        fresh();
        write ("Vox.wav", 1, n, sine (90, 0.4));
        write ("Zzz.wav", 1, n, sine (95, 0.4));
        write ("Gtr 10.wav", 1, n, sine (80, 0.4));
        write ("Gtr 2.wav", 1, n, sine (85, 0.4));
        write ("Drums/Snare.wav", 1, n, sine (60, 0.4));
        write ("Drums/Kick.wav", 1, n, sine (50, 0.4));
        {
            const auto s = scan();
            juce::StringArray names;
            for (auto& f : s.files)
                names.add (f.proposedFileName);
            expectEquals (names.joinIntoString (" "),
                          String ("01_Kick.wav 02_Snare.wav 03_Guitar 2.wav 04_Guitar 10.wav 05_Vocal.wav 06_Zzz.wav"));

            const auto json = juce::JSON::parse (makeJsonReport (s));
            expectEquals (json["files"].size(), 6);
            expectEquals (json["files"][0]["source"].toString(), String ("Drums/Kick.wav"));
            expect (json["files"][5]["group"].isVoid());

            ScanOptions top;
            top.includeSubfolders = false;
            expectEquals ((int) scanFolder (dir, NamingRules::builtIn(), top).files.size(), 4);
        }

        beginTest ("Same instrument keeps its original order");
        fresh();
        write ("04_SnareUp.wav", 1, n, sine (90, 0.4));
        write ("05_SnareDown.wav", 1, n / 3, sine (95, 0.4));
        {
            const auto s = scan();
            expectEquals (s.files[0].proposedFileName, String ("01_Snare Up.wav"));
            expectEquals (s.files[1].proposedFileName, String ("02_Snare Down.wav"));
            expect (s.issues.empty() && s.files[1].issues.empty());
        }

        fresh();
        write ("kickout.wav", 1, n, sine (90, 0.4));
        write ("KIK_in.wav", 1, n, sine (95, 0.4));
        expectEquals (scan().files[0].proposedFileName, String ("01_Kick In.wav"));
        write ("Snare.wav", 1, n, sine (95, 0.2));
        write ("Vox.wav", 1, n, sine (90, 0.3));

        beginTest ("Scanning leaves files alone");
        {
            const auto file = dir.getChildFile ("Vox.wav");
            juce::MemoryBlock before, after;
            file.loadFileAsData (before);
            scan();
            file.loadFileAsData (after);
            expect (before == after);
            expectEquals (dir.getNumberOfChildFiles (File::findFiles), 4);
        }
        dir.deleteRecursively();
        runExportTests();
        dir.deleteRecursively();
    }

    //==============================================================================
    /** The raw stored samples of a file, one list per channel. */
    static std::vector<std::vector<int>> raw (const File& f)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
        if (r == nullptr)
            return {};
        std::vector<std::vector<int>> data (r->numChannels, std::vector<int> ((size_t) r->lengthInSamples));
        std::vector<int*> p;
        for (auto& d : data)
            p.push_back (d.data());
        r->read (p.data(), (int) p.size(), 0, (int) r->lengthInSamples, false);
        return data;
    }

    /** A part that plays from 3 s to 5 s and 8 s to 9 s of a 12 s file, over constant noise. */
    Signal playedOverNoise (float noiseLevel, float tail = 0.0f)
    {
        return [=] (int, int i)
        {
            const auto t = i / 48000.0;
            float level = (t >= 3 && t < 5) || (t >= 8 && t < 9) ? 0.5f : 0.0f;
            if (t >= 5 && t < 8)
                level = tail * (float) std::exp (-(t - 5) * 6.0);
            return level * (float) std::sin (t * 1400.0) + noiseLevel * (random.nextFloat() * 2.0f - 1.0f);
        };
    }

    void runExportTests()
    {
        constexpr int n = 96000, longFile = 48000 * 12;
        const auto rules = NamingRules::builtIn();
        juce::TemporaryFile outTemp;
        const auto out = outTemp.getFile();
        const auto freshBoth = [&] { fresh(); out.deleteRecursively(); };
        ExportOptions everything;
        everything.fakeStereoToMono = everything.muteGaps = true;

        beginTest ("Export copies byte for byte");
        freshBoth();
        write ("KickIn.wav", 1, n, sine (50, 0.4));
        write ("sub/Vox.wav", 2, n / 3, noise(), 44100, 32);
        write ("Gtr.wav", 2, n, sine (200, 0.4), 48000, 16);
        dir.getChildFile ("Broken Pad.wav").replaceWithText ("nope");
        {
            const auto s = scan();
            const auto r = exportSession (s, out);
            expect (r.succeeded(), r.error);
            expectEquals ((int) r.files.size(), 3);
            for (auto& f : r.files)
                expect (f.isExactCopy() && f.stem->file.hasIdenticalContentTo (out.getChildFile (f.fileName)), f.fileName);
            expect (out.getChildFile ("01 Drums/01_Kick In.wav").existsAsFile());
            expect (out.getChildFile ("02 Guitars/02_Guitar.wav").existsAsFile());
            expect (out.getChildFile ("03 Vocals/03_Vocal.wav").existsAsFile());
            expectEquals (out.getNumberOfChildFiles (File::findFiles), 1);   // the report
            const auto report = out.getChildFile ("MixPrep report.txt").loadFileAsString();
            expect (report.contains ("3 copied exactly, 0 changed") && report.contains ("Broken Pad.wav"));

            expect (exportSession (s, dir).error.isNotEmpty(), "must not write into the stems folder");
            expect (exportSession (s, dir.getChildFile ("new")).error.isNotEmpty(), "must not write inside the stems folder");
            expect (! dir.getChildFile ("new").exists());
            expect (exportSession (s, dir.getParentDirectory()).error.isNotEmpty(), "must not write around the stems folder");
            expect (suggestExportFolder (s).getParentDirectory() == dir.getParentDirectory());
        }

        beginTest ("Exporting again replaces the last export and nothing else");
        {
            const auto work = out.getSiblingFile (out.getFileName() + " (working)");
            const auto second = out.getSiblingFile (out.getFileName() + " 2");
            const auto tree = [] (const File& root)
            {
                juce::StringArray names;
                for (auto& f : root.findChildFiles (File::findFilesAndDirectories, true))
                    names.add (f.getRelativePathFrom (root).replaceCharacter ('\\', '/'));
                names.sort (false);
                return names.joinIntoString ("|");
            };

            out.getChildFile ("my notes.txt").replaceWithText ("mine");
            out.getChildFile ("01 Drums/my sample.wav").replaceWithText ("mine too");
            dir.getChildFile ("sub/Vox.wav").deleteFile();
            write ("Bass.wav", 1, n, sine (70, 0.4));
            ExportOptions song;
            song.songFile = true;
            auto r = exportSession (scan(), out, song);
            expect (r.succeeded() && r.replacedPrevious && r.folder == out, r.error);
            const auto songName = r.songFile.getFileName();
            expectEquals (tree (out), String ("01 Drums|01 Drums/01_Kick In.wav|01 Drums/my sample.wav|02 Bass|02 Bass/02_Bass.wav|"
                                              "03 Guitars|03 Guitars/03_Guitar.wav|MixPrep report.txt|my notes.txt|") + songName);
            expect (out.getChildFile ("02 Bass/02_Bass.wav").hasIdenticalContentTo (dir.getChildFile ("Bass.wav")));
            expectEquals (out.getChildFile ("01 Drums/my sample.wav").loadFileAsString(), String ("mine too"));
            expect (! work.exists() && ! second.exists());

            // Stopping half-way leaves the earlier export as it was.
            {
                const auto complete = tree (out);
                ExportOptions stopped;
                int calls = 0;
                stopped.shouldStop = [&] { return ++calls > 1; };
                expect (exportSession (scan(), out, stopped).error.isNotEmpty());
                expectEquals (tree (out), complete);
                expect (! work.exists() && ! second.exists());

                // The same while the song file is being written.
                bool writingSong = false;
                stopped.songFile = true;
                stopped.onProgress = [&] (int, int, const String& step) { writingSong = step.startsWith ("song file"); };
                stopped.shouldStop = [&] { return writingSong; };
                expect (exportSession (scan(), out, stopped).error.isNotEmpty() && writingSong);
                expectEquals (tree (out), complete);
                expect (! work.exists() && ! second.exists());
            }

            // Without the option, the old song file would no longer match, so it goes too.
            expect (exportSession (scan(), out).succeeded());
            expect (! out.getChildFile (songName).exists() && ! second.exists());

            // Left over from an export that was closed half-way.
            work.getChildFile ("MixPrep is working here.txt").create();
            expect (exportSession (scan(), out).succeeded() && ! work.exists());
            work.getChildFile ("something else.txt").create();
            expect (exportSession (scan(), out).succeeded() && work.getChildFile ("something else.txt").exists(), "not our folder");
            work.deleteRecursively();

            // An incomplete export must not replace a complete one.
            const auto before = tree (out);
            const auto s = scan();
            dir.getChildFile ("Bass.wav").deleteFile();
            r = exportSession (s, out);
            expect (r.numFailed() == 1 && r.folder == second && ! r.previousInUse);
            expectEquals (tree (out), before);
            second.deleteRecursively();

           #if JUCE_WINDOWS
            {
                // Like a stem that is open in a DAW: both exports have to survive whole.
                const auto stem = out.getChildFile ("03 Guitars/03_Guitar.wav");
                const auto open = [&] (DWORD share) { return CreateFileW (stem.getFullPathName().toWideCharPointer(), GENERIC_READ, share, nullptr, OPEN_EXISTING, 0, nullptr); };
                auto handle = open (FILE_SHARE_READ);
                expect (handle != INVALID_HANDLE_VALUE);
                write ("Bass.wav", 1, n, sine (70, 0.4));
                r = exportSession (scan(), out);
                expect (r.succeeded() && r.previousInUse && r.folder == second);
                expectEquals (tree (out), before);
                expect (second.getChildFile ("01 Drums/01_Kick In.wav").existsAsFile() && ! work.exists());
                CloseHandle (handle);
                second.deleteRecursively();

                // Some programs allow an open file to be moved. Then it is replaced, and what can't
                // be cleaned up yet must not get in the way of the next exports.
                handle = open (FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE);
                for (int i = 0; i < 2; ++i)
                {
                    r = exportSession (scan(), out);
                    expect (r.succeeded() && r.replacedPrevious && r.folder == out, r.error);
                    expectEquals (tree (out), before);
                }
                CloseHandle (handle);
                expect (exportSession (scan(), out).succeeded() && ! work.exists());
                dir.getChildFile ("Bass.wav").deleteFile();
            }
           #endif
            write ("sub/Vox.wav", 2, n / 3, noise(), 44100, 32);
        }

        beginTest ("One flat folder on request");
        out.deleteRecursively();
        {
            ExportOptions flat;
            flat.groupFolders = false;
            expect (exportSession (scan(), out, flat).succeeded());
            expectEquals (out.getNumberOfChildFiles (File::findFiles), 4);
            expectEquals (out.getNumberOfChildFiles (File::findDirectories), 0);
        }

        beginTest ("Song file has folder tracks and identical audio");
        out.deleteRecursively();
        write ("Smack & Go.wav", 1, n + 1, sine (333, 0.2));
        {
            ExportOptions song;
            song.songFile = true;
            const auto s = scan();
            const auto r = exportSession (s, out, song);
            expect (r.succeeded() && r.songFile.existsAsFile(), r.songFileError);

            juce::ZipFile zip (r.songFile);
            const auto text = [&] (const char* entry)
            {
                std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (*zip.getEntry (entry)));
                return in->readEntireStreamAsString();
            };
            const auto xml = juce::parseXML (text ("project.xml"));
            expect (xml != nullptr && juce::parseXML (text ("metadata.xml")) != nullptr);
            juce::StringArray layout;
            for (auto* folder : xml->getChildByName ("Structure")->getChildWithTagNameIterator ("Track"))
            {
                layout.add (folder->getStringAttribute ("name") + ":");
                for (auto* t : folder->getChildWithTagNameIterator ("Track"))
                    layout.add (t->getStringAttribute ("name"));
            }
            expectEquals (layout.joinIntoString (" "), String ("Drums: Kick In Guitars: Guitar Vocals: Vocal Unsorted: ") + s.files[3].name.cleanName + " Master:");

            // Every stem goes to its own group's bus, and every bus to the main output.
            std::map<String, String> busNames;
            String mainOut;
            for (auto* t : xml->getChildByName ("Structure")->getChildWithTagNameIterator ("Track"))
                if (t->getStringAttribute ("name") == "Master")
                    mainOut = t->getChildByName ("Channel")->getStringAttribute ("id");
            for (auto* folder : xml->getChildByName ("Structure")->getChildWithTagNameIterator ("Track"))
            {
                if (folder->getStringAttribute ("contentType") != "tracks")
                    continue;
                auto* bus = folder->getFirstChildElement();     // the folder's own channel, ahead of its tracks
                expect (bus->hasTagName ("Channel") && bus->getStringAttribute ("role") == "submix");
                busNames[bus->getStringAttribute ("id")] = bus->getStringAttribute ("name");
                expect (mainOut.isNotEmpty() && bus->getStringAttribute ("destination") == mainOut);
            }
            juce::StringArray routing;
            for (auto* folder : xml->getChildByName ("Structure")->getChildWithTagNameIterator ("Track"))
                for (auto* t : folder->getChildWithTagNameIterator ("Track"))
                    routing.add (folder->getStringAttribute ("name") + ">" + busNames[t->getChildByName ("Channel")->getStringAttribute ("destination")]);
            expectEquals (routing.joinIntoString (", "), String ("Drums>Drum Bus, Guitars>Guitar Bus, Vocals>Vocal Bus, Unsorted>Unsorted Bus"));

            for (auto& f : r.files)
            {
                juce::MemoryBlock original, packed;
                f.stem->file.loadFileAsData (original);
                std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (*zip.getEntry ("audio/" + f.fileName.fromLastOccurrenceOf ("/", false, false))));
                in->readIntoMemoryBlock (packed);
                expect (original == packed, f.fileName);
            }
        }
        dir.getChildFile ("Smack & Go.wav").deleteFile();

        beginTest ("Mono conversion keeps every sample");
        for (int bits : { 16, 24, 32 })
        {
            freshBoth();
            write ("Gtr.wav", 2, n, sine (200, 0.4), 44100, bits);
            write ("Pad.wav", 2, n, noise(), 44100, bits);
            write ("Rhodes.wav", 2, n, [] (int c, int i) { return c ? 0.0f : 0.3f * std::sin ((float) i * 0.03f); }, 44100, bits);
            ExportOptions mono;
            mono.fakeStereoToMono = true;
            const auto s = scan();
            const auto r = exportSession (s, out, mono);
            expect (r.succeeded());
            for (auto& f : r.files)
            {
                const auto before = raw (f.stem->file), after = raw (out.getChildFile (f.fileName));
                const bool isGtr = f.stem->relativePath == "Gtr.wav";
                expect (f.madeMono == isGtr, f.fileName);
                expectEquals ((int) after.size(), isGtr ? 1 : 2);
                expect (after[0] == before[0]);
            }
        }

        beginTest ("Muting removes noise, moves nothing and keeps the playing exact");
        for (int bits : { 16, 24, 32 })
        {
            freshBoth();
            write ("Gtr.wav", 2, longFile, playedOverNoise (0.001f, 0.5f), 48000, bits);
            const auto s = scan();
            const auto r = exportSession (s, out, everything);
            expect (r.succeeded());
            const auto& f = r.files[0];
            expectEquals ((int) f.muted.size(), 3, String (bits) + " bit");
            const auto before = raw (f.stem->file), after = raw (out.getChildFile (f.fileName));
            expectEquals (after[0].size(), before[0].size());

            const auto same = [&] (double from, double to)
            {
                for (auto c : { 0u, 1u })
                    if (! std::equal (before[c].begin() + (int) (from * 48000), before[c].begin() + (int) (to * 48000), after[c].begin() + (int) (from * 48000)))
                        return false;
                return true;
            };
            const auto silent = [&] (double from, double to)
            {
                return std::all_of (after[0].begin() + (int) (from * 48000), after[0].begin() + (int) (to * 48000), [] (int x) { return x == 0; });
            };
            expect (same (2.8, 5.5) && same (7.8, 9.5), "playing changed");
            expect (same (5.0, 6.0), "tail was cut");
            expect (silent (0, 2.7) && silent (7.2, 7.6) && silent (9.6, 12), "noise left");
        }

        beginTest ("Muting leaves these alone");
        const auto expectNoGaps = [&] (const char* what, const Signal& signal)
        {
            freshBoth();
            write ("Pad.wav", 1, longFile, signal);
            const auto r = exportSession (scan(), out, everything);
            expect (r.succeeded() && r.files[0].isExactCopy(), what);
        };
        expectNoGaps ("steady loud part", sine (200, 0.3));
        expectNoGaps ("quiet part throughout", sine (200, 0.001));
        expectNoGaps ("loud noise that could be bleed", playedOverNoise (0.02f));
        expectNoGaps ("already silent gaps", playedOverNoise (0.0f));
        expectNoGaps ("quiet verse, loud chorus", [] (int, int i) { return (i < 48000 * 6 ? 0.008f : 0.8f) * std::sin ((float) i * 0.03f); });
        expectNoGaps ("short rests", [this] (int, int i)
        {
            return ((i / 24000) % 2 ? 0.5f * std::sin ((float) i * 0.03f) : 0.0f) + 0.001f * (random.nextFloat() - 0.5f);
        });

        beginTest ("Quiet notes inside a noisy gap survive");
        freshBoth();
        write ("Gtr.wav", 1, longFile, [base = playedOverNoise (0.0005f)] (int c, int i)
        {
            return base (c, i) + (i > 48000 * 10 && i < 48000 * 10.3 ? 0.004f * std::sin ((float) i * 0.05f) : 0.0f);
        });
        {
            const auto r = exportSession (scan(), out, everything);
            expect (r.files[0].muted.size() > 0);
            for (auto& g : r.files[0].muted)
                expect (! g.intersects ({ 48000 * 10, (juce::int64) (48000 * 10.3) }));
        }

        beginTest ("A file that changes after the scan is reported");
        freshBoth();
        write ("Kick.wav", 1, n, sine (50, 0.4));
        write ("Gtr.wav", 2, n, sine (50, 0.4));
        {
            const auto s = scan();
            dir.getChildFile ("Kick.wav").deleteFile();
            write ("Gtr.wav", 2, n / 2, sine (50, 0.4));
            const auto r = exportSession (s, out, everything);
            expectEquals (r.numFailed(), 2);
            expectEquals (out.getNumberOfChildFiles (File::findFiles), 1);  // just the report
            expect (out.getChildFile ("MixPrep report.txt").loadFileAsString().contains ("NOT EXPORTED"));
        }
        out.deleteRecursively();

        beginTest ("The mix goes into the export: trim and polarity in the audio, the rest in the song");
        for (int bits : { 16, 24, 32 })
        {
            freshBoth();
            write ("Kick.wav", 1, n, sine (50, 0.9), 44100, bits);
            write ("Snare.wav", 2, n, noise(), 44100, bits);
            write ("Bass.wav", 2, n, noise(), 44100, bits);
            write ("Gtr.wav", 2, n, sine (200, 0.4), 44100, bits);
            write ("Vox.wav", 1, n, sine (90, 0.4), 44100, bits);
            auto s = scan();
            const auto find = [&] (const String& path) -> StemFile& { return *std::find_if (s.files.begin(), s.files.end(), [&] (auto& f) { return f.relativePath == path; }); };
            find ("Kick.wav").mix.trim = 6.0f;          // would clip in an integer file
            find ("Snare.wav").mix.flipRight = true;
            find ("Gtr.wav").mix.flipLeft = true;       // no longer the same on both sides
            auto& vox = find ("Vox.wav").mix;
            vox.pan = -0.5f;
            vox.fader = -6.0f;
            vox.mute = true;
            s.buses["Drums"] = { -3.0f, false };
            s.buses["Vocals"] = { faderOff, true };
            s.mainFader = 8.0f;
            ExportOptions options;
            options.songFile = options.fakeStereoToMono = true;
            const auto r = exportSession (s, out, options);
            expect (r.succeeded(), r.error);
            for (auto& f : r.files)
            {
                const auto path = f.stem->relativePath;
                const auto written = out.getChildFile (f.fileName);
                const auto before = raw (f.stem->file), after = raw (written);
                expect (f.isExactCopy() == (path == "Bass.wav" || path == "Vox.wav"), path);
                expect (! f.madeMono && after.size() == before.size() && after[0].size() == before[0].size(), path);
                int wrong = 0;
                for (size_t c = 0; c < before.size(); ++c)
                    for (size_t i = 0; i < before[c].size(); ++i)
                    {
                        const auto value = [] (int x, bool isFloat) { float y; std::memcpy (&y, &x, 4); return isFloat ? (double) y : x / 2147483648.0; };
                        const auto was = value (before[c][i], bits == 32), is = value (after[c][i], bits == 32 || path == "Kick.wav");
                        const bool flipped = (path == "Snare.wav" && c == 1) || (path == "Gtr.wav" && c == 0);
                        const auto wanted = path == "Kick.wav" ? was * std::pow (10.0, 0.3) : flipped ? -was : was;
                        wrong += std::abs (is - wanted) > (path == "Kick.wav" ? 1.0e-6 : 1.0e-9);
                    }
                expectEquals (wrong, 0, path + " " + String (bits));
            }
            const auto report = out.getChildFile ("MixPrep report.txt").loadFileAsString();
            expect (report.contains ("trimmed by 6.0 dB") && report.contains ("polarity flipped on the right side"));

            juce::ZipFile zip (r.songFile);
            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (*zip.getEntry ("project.xml")));
            const auto xml = juce::parseXML (in->readEntireStreamAsString());
            std::map<String, String> channels;
            const std::function<void (const juce::XmlElement&, const String&)> collect = [&] (const juce::XmlElement& e, const String& parent)
            {
                for (auto* c : e.getChildIterator())
                    if (c->hasTagName ("Channel"))
                    {
                        const auto get = [&] (const char* tag) { return c->getChildByName (tag)->getDoubleAttribute ("value"); };
                        channels[c->getStringAttribute ("name", parent)] = String (get ("Volume"), 3) + " " + String (get ("Pan"), 2) + " " + c->getChildByName ("Mute")->getStringAttribute ("value");
                    }
                    else
                        collect (*c, c->getStringAttribute ("name"));
            };
            collect (*xml->getChildByName ("Structure"), {});
            expectEquals (channels["Kick"], String ("1.000 0.50 false"));      // the trim is in the file already
            expectEquals (channels["Vocal"], String ("0.501 0.25 true"));
            expectEquals (channels["Drum Bus"], String ("0.708 0.50 false"));
            expectEquals (channels["Vocal Bus"], String ("0.000 0.50 true"));
            expectEquals (channels["Master"], String ("2.512 0.50 false"));

            // Saved and put back
            auto again = scan();
            const auto neutral = editsToJson (again);
            expect (isNeutral (again) && ! isNeutral (s) && editsToJson (s) != neutral && editsToJson (s, false) == neutral);
            expect (applyEdits (again, editsToJson (s)));
            expectEquals (editsToJson (again), editsToJson (s));
            expect (applyEdits (again, neutral) && isNeutral (again));
            expect (applyEdits (again, editsToJson (s).replace ("6.0", "1e999").replace ("8.0", "\"x\"")));
            for (auto& f : again.files)
                expect (std::abs (f.mix.trim) <= mostTrim && f.mix.fader <= faderTop && std::isfinite (f.mix.fader));
            clearMix (s);
            expect (isNeutral (s));
        }

        beginTest ("Printed stems add up to the rough mix, and to what the mixer plays");
        {
            freshBoth();
            write ("Kick.wav", 1, n, sine (50, 0.9), 48000, 16);
            write ("Snare.wav", 1, n / 2, noise(), 48000, 24);
            write ("Bass.wav", 2, n, sine (70, 0.5), 48000, 24);        // the same on both sides
            write ("Gtr.wav", 2, n, noise(), 48000, 32);
            write ("Keys.wav", 2, n + 777, noise(), 48000, 24);
            write ("Vox.wav", 1, n, sine (90, 0.4), 48000, 24);
            write ("Synth.wav", 2, n, noise(), 48000, 24);
            auto s = scan();
            const auto find = [&] (const String& path) -> StemFile& { return *std::find_if (s.files.begin(), s.files.end(), [&] (auto& f) { return f.relativePath == path; }); };
            find ("Snare.wav").mix = { 3.0f, -4.0f, -0.5f, 1.0f, true };
            find ("Bass.wav").mix.fader = 2.0f;
            find ("Gtr.wav").mix = { -2.0f, 1.0f, 0.25f, 1.3f, false, true };
            find ("Vox.wav").mix.mute = true;
            find ("Vox.wav").mix.fader = -3.0f;
            find ("Synth.wav").mix.fader = faderOff;
            s.buses["Drums"] = { -1.5f, false };
            s.buses["Keys"] = { -6.0f, false };
            s.mainFader = 1.0f;
            const auto expected = gainsInMix (s);

            ExportOptions options;
            options.printMix = options.roughMix = options.mixSheet = options.fakeStereoToMono = true;
            options.notes.add ("Automate the vocal.");
            std::vector<int> steps;
            int total = 0;
            options.onProgress = [&] (int done, int of, const String&) { steps.push_back (done); total = of; };
            auto r = exportSession (s, out, options);
            expect (r.succeeded() && r.printedMix, r.error + r.roughMixError);
            expect (std::is_sorted (steps.begin(), steps.end()) && steps.front() == 0 && steps.back() == total - 1 && total == 8);

            const auto values = [&] (const File& f)
            {
                juce::AudioFormatManager formats;
                formats.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
                juce::AudioBuffer<float> b;
                if (reader != nullptr)
                {
                    b.setSize ((int) reader->numChannels, (int) reader->lengthInSamples);
                    reader->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples());
                }
                return b;
            };
            const auto rough = values (r.roughMix);
            expectEquals (rough.getNumChannels(), 2);
            expectEquals (rough.getNumSamples(), n + 777);
            juce::AudioBuffer<float> sum (2, n + 777);
            sum.clear();
            std::map<String, String> places;
            for (auto& f : r.files)
            {
                const auto path = f.stem->relativePath;
                places[path] = f.fileName;
                const auto before = values (f.stem->file), after = values (out.getChildFile (f.fileName));
                expectEquals (after.getNumSamples(), before.getNumSamples(), path);
                if (f.off)
                {
                    expect (f.fileName.startsWith ("Muted/") && f.stem->file.hasIdenticalContentTo (out.getChildFile (f.fileName)), path);
                    continue;
                }
                expectEquals (after.getNumChannels(), path == "Kick.wav" || path == "Bass.wav" ? 1 : 2, path);
                // Worked out here once more, without the exporter.
                const auto g = expected[(size_t) (f.stem - s.files.data())];
                float worst = 0;
                for (int i = 0; i < before.getNumSamples(); ++i)
                {
                    const float left = before.getSample (0, i), right = before.getSample (before.getNumChannels() - 1, i);
                    worst = juce::jmax (worst, std::abs (after.getSample (0, i) - (left * g.left + right * g.leftFromRight)),
                                        std::abs (after.getSample (after.getNumChannels() - 1, i) - (right * g.right + left * g.rightFromLeft)));
                }
                expect (worst < 1.0e-6f, path + " " + String (worst));
                for (int c = 0; c < 2; ++c)
                    sum.addFrom (c, 0, after, juce::jmin (c, after.getNumChannels() - 1), 0, after.getNumSamples());
            }
            expectEquals (places["Vox.wav"], String ("Muted/07_Vocal.wav"));
            expectEquals (places["Synth.wav"].upToFirstOccurrenceOf ("/", false, false), String ("Muted"));
            expect (places["Gtr.wav"].startsWith ("03 Guitars/") && places["Keys.wav"].startsWith ("04 Keys/"), "folders of muted groups leave no gap");
            const auto worstDifference = [&]
            {
                float worst = 0;
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < sum.getNumSamples(); ++i)
                        worst = juce::jmax (worst, std::abs (sum.getSample (c, i) - rough.getSample (c, i)));
                return worst;
            };
            expect (worstDifference() < 1.0e-5f && rough.getMagnitude (0, n) > 0.5f, String (worstDifference()));

            // What the mixer plays is the same again.
            {
                SongMixer mixer;
                std::vector<SongMixer::Stem> playing;
                for (size_t i = 0; i < s.files.size(); ++i)
                    playing.push_back ({ s.files[i].file, s.files[i].audio.seconds(), true, expected[i].left, expected[i].right, 0, expected[i].leftFromRight, expected[i].rightFromLeft });
                mixer.prepareToPlay (480, 48000);
                mixer.setStems (playing);
                mixer.setBuses ({ 1.0f }, 0.125f);      // or it would turn itself down
                mixer.start();
                sum.clear();
                juce::AudioBuffer<float> block (2, 480);
                for (int pos = 0; pos + 480 <= n;)
                {
                    nextBlock (mixer, block);
                    for (int c = 0; c < 2; ++c)
                        sum.copyFrom (c, pos, block, c, 0, 480);
                    pos += 480;
                }
                float worst = 0;
                for (int i = 4800; i < n; ++i)      // it fades in
                    worst = juce::jmax (worst, std::abs (sum.getSample (0, i) - rough.getSample (0, i) / 8), std::abs (sum.getSample (1, i) - rough.getSample (1, i) / 8));
                expect (worst < 1.0e-5f, String (worst));
            }

            const auto sheet = r.mixSheet.loadFileAsString();
            const auto has = [&] (const String& text, const juce::StringArray& parts)
            {
                for (auto& line : juce::StringArray::fromLines (text))
                    if (std::all_of (parts.begin(), parts.end(), [&] (auto& p) { return line.contains (p); }))
                        return true;
                return false;
            };
            expect (has (sheet, { "Main", "+1.0" }) && has (sheet, { "Drum Bus", "-1.5" }) && has (sheet, { "Snare", "-4.0", "L50" }) && has (sheet, { "Guitar", "+1.0", "R25" })
                    && has (sheet, { "Vocal.wav", "-3.0", "Muted" }) && has (sheet, { "Synth", "off", "Muted" }) && has (sheet, { "- Automate the vocal." }), sheet);
            expect (sheet.contains ("in the audio already. Leave the faders at 0"));
            const auto report = out.getChildFile ("MixPrep report.txt").loadFileAsString();
            expect (report.contains ("The mix is in the audio") && has (report, { "Rough mix: Rough mix.wav" }) && has (report, { "Mix sheet: Mix sheet.txt" }));

            // A Main fader that is all the way down doesn't make everything silent.
            s.mainFader = faderOff;
            r = exportSession (s, out, options);
            expect (r.succeeded() && r.replacedPrevious);
            expect (values (r.roughMix).getMagnitude (0, n) > 0.5f);
            expectEquals (out.getChildFile ("Muted").getNumberOfChildFiles (File::findFiles), 2);

            // Stopping while the rough mix is made leaves everything as it was.
            bool mixingDown = false;
            options.onProgress = [&] (int, int, const String& step) { mixingDown = mixingDown || step == "rough mix"; };
            options.shouldStop = [&] { return mixingDown; };
            const auto lengthBefore = r.roughMix.getLastModificationTime();
            r = exportSession (s, out, options);
            expect (r.error.isNotEmpty() && mixingDown && out.getChildFile ("Rough mix.wav").getLastModificationTime() == lengthBefore);
            expect (! out.getSiblingFile (out.getFileName() + " (working)").exists());

            // Without the options, nothing of that is left.
            r = exportSession (s, out);
            expect (r.succeeded() && r.replacedPrevious && ! r.printedMix);
            expect (! out.getChildFile ("Rough mix.wav").exists() && ! out.getChildFile ("Mix sheet.txt").exists() && ! out.getChildFile ("Muted").exists());
            for (auto& f : r.files)
                expect (! f.printed && ! f.off, f.fileName);

            // Clean stems get a sheet that says what to set.
            ExportOptions clean;
            clean.mixSheet = true;
            r = exportSession (s, out, clean);
            expect (r.succeeded() && r.mixSheet.loadFileAsString().contains ("Set the faders") && has (r.mixSheet.loadFileAsString(), { "Vocal.wav", "muted" }));
        }

        beginTest ("The rough mix of stems with different sample rates");
        {
            freshBoth();
            write ("Kick.wav", 1, 48000, sine (100, 0.5), 48000);
            write ("Bass.wav", 1, 48000, sine (100, 0.25), 48000);
            write ("Gtr.wav", 1, 44100, sine (100, 0.25, 44100), 44100);
            const auto s = scan();
            ExportOptions options;
            options.roughMix = true;
            const auto r = exportSession (s, out, options);
            expect (r.succeeded(), r.roughMixError);
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (r.roughMix));
            expect (reader != nullptr && juce::exactlyEqual (reader->sampleRate, 48000.0) && reader->lengthInSamples == 48000 && reader->bitsPerSample == 32);
            juce::AudioBuffer<float> b (2, 48000);
            reader->read (&b, 0, 48000, 0, true, true);
            expect (std::abs (b.getMagnitude (0, 5000, 30000) - 1.0f) < 0.01f, String (b.getMagnitude (0, 5000, 30000)));
        }

        beginTest ("The song file for Reaper");
        {
            freshBoth();
            write ("Kick.wav", 1, n, sine (50, 0.9));
            write ("Snare.wav", 1, n / 2, noise());
            write ("Gtr L.wav", 2, n, noise());
            write ("Vox.wav", 1, n, sine (90, 0.4));
            auto s = scan();
            for (auto& f : s.files)
                if (f.name.group == "Drums")
                    f.mix = { 0, -6.0f, -0.5f };
                else if (f.name.group == "Guitars")
                    f.name.cleanName = "Gtr 6\" L";        // Windows allows no file with such a name
            s.files.back().mix.mute = true;
            s.buses["Drums"] = { -3.0f, false };
            s.mainFader = 2.0f;
            s.groupColours["Drums"] = "#102030";
            ExportOptions options;
            options.reaperFile = true;
            auto r = exportSession (s, out, options);
            expect (r.succeeded() && r.songFile.existsAsFile() && r.songFile.hasFileExtension ("rpp"), r.songFileError);
            const auto lines = juce::StringArray::fromLines (r.songFile.loadFileAsString());
            juce::StringArray tracks;
            int depth = 0, openTracks = 0;
            for (auto& l : lines)
            {
                const auto word = l.trim().upToFirstOccurrenceOf (" ", false, false), rest = l.trim().fromFirstOccurrenceOf (" ", false, false);
                depth += word.startsWith ("<");
                depth -= word == ">";
                const auto values = juce::StringArray::fromTokens (rest, " ", {});
                if (word == "NAME" && depth == 2)
                    tracks.add (rest);
                else if (word == "VOLPAN" && depth == 2)
                    tracks.getReference (tracks.size() - 1) << " " << String (values[0].getDoubleValue(), 3) << " " << String (values[1].getDoubleValue(), 2) << " " << String (values[2].getDoubleValue(), 2);
                else if (word == "MUTESOLO")
                    tracks.getReference (tracks.size() - 1) << (values[0] == "1" ? " muted" : "");
                else if (word == "ISBUS")
                {
                    openTracks += values[1].getIntValue();
                    tracks.getReference (tracks.size() - 1) << " " << rest;
                }
                else if (word == "FILE")
                    expect (r.songFile.getSiblingFile (rest.unquoted()).existsAsFile(), rest);
                else if (word == "LENGTH")
                    expect (rest.startsWith ("2.000") || rest.startsWith ("1.000"), rest);
                expect (openTracks >= 0 && openTracks <= 1 && depth >= 0);
            }
            expectEquals (depth, 0);
            expectEquals (openTracks, 0);
            expectEquals (tracks.joinIntoString (", "), String ("\"Drums\" 0.708 0.00 1.00 1 1, \"Kick\" 0.501 -0.50 1.41 0 0, \"Snare\" 0.501 -0.50 1.41 2 -1, "
                                                                "\"Guitars\" 1.000 0.00 1.00 1 1, ") + tracks[4] + ", \"Vocals\" 1.000 0.00 1.00 1 1, \"Vocal\" 1.000 0.00 1.41 muted 2 -1");
            expect (tracks[4].startsWith ("'Gtr 6\" L'"), tracks[4]);
            expect (lines.contains ("  MASTER_VOLUME 1.25892544 0 -1 -1 1") || lines.joinIntoString ("|").contains ("MASTER_VOLUME 1.2589"));
            expect (lines.contains ("    PEAKCOL " + String (0x1302010)), "red and blue change places");

            // Exporting again replaces it, but not once somebody has worked on it in Reaper.
            const auto name = r.songFile.getFileName();
            r = exportSession (s, out, options);
            expect (r.succeeded() && r.songFile.getFileName() == name);
            const String theirs ("<REAPER_PROJECT 0.1 \"7.22/win64\" 1700000000\r\n>\r\n");
            r.songFile.replaceWithText (theirs, false, false, nullptr);
            for (int i = 0; i < 2; ++i)
            {
                r = exportSession (s, out, options);
                expect (r.succeeded() && r.songFile.getFileName() == name.upToLastOccurrenceOf (".", false, false) + " 2.rpp", r.songFile.getFileName());
                expectEquals (out.getChildFile (name).loadFileAsString(), theirs);
            }
            r = exportSession (s, out);
            expect (r.succeeded() && out.getChildFile (name).existsAsFile() && out.findChildFiles (File::findFiles, false, "*.rpp").size() == 1);
        }

        beginTest ("Chosen colours are kept, and go into the song");
        {
            for (auto* good : { "#4f7fd9", " #4F7FD9 " })
                expectEquals (colourFrom (good), String ("#4f7fd9"));
            for (auto* bad : { "", "4f7fd9", "#4f7fd", "#4f7fd99", "#4f7fdg", "red" })
                expect (colourFrom (bad).isEmpty(), bad);

            freshBoth();
            write ("Kick.wav", 1, n, sine (50, 0.4));
            write ("Snare.wav", 1, n, sine (60, 0.4));
            write ("Bass.wav", 1, n, sine (70, 0.4));
            write ("Zzz.wav", 1, n, sine (95, 0.4));
            auto s = scan();
            const auto plain = editsToJson (s);
            s.files[1].colour = "#112233";
            s.groupColours["Drums"] = "#4f7fd9";
            s.groupColours[""] = "#abcdef";
            expect (editsToJson (s) != plain && editsToJson (s, false) != plain);

            auto again = scan();
            expect (applyEdits (again, editsToJson (s)));
            expectEquals (again.files[1].colour, String ("#112233"));
            expect (again.files[0].colour.isEmpty() && again.groupColours.empty());     // groups are kept apart from the folder
            applyGroupColours (again, groupColoursToJson (s));
            expect (again.groupColours == s.groupColours);
            for (auto* useless : { "", "[]", "{\"Drums\":\"blue\"}", "{\"Drums\":7}" })
            {
                applyGroupColours (again, useless);
                expect (again.groupColours.empty(), useless);
            }
            expect (applyEdits (again, editsToJson (s).replace ("#112233", "#11223x")) && again.files[1].colour.isEmpty());

            ExportOptions options;
            options.songFile = true;
            const auto r = exportSession (s, out, options);
            expect (r.succeeded() && r.songFileError.isEmpty(), r.error + r.songFileError);
            juce::ZipFile zip (r.songFile);
            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (*zip.getEntry ("project.xml")));
            const auto xml = juce::parseXML (in->readEntireStreamAsString());
            std::map<String, String> colours;
            const std::function<void (const juce::XmlElement&)> collect = [&] (const juce::XmlElement& e)
            {
                for (auto* c : e.getChildIterator())
                {
                    if (c->hasAttribute ("color"))
                        colours[c->getStringAttribute ("name")] = c->getStringAttribute ("color");
                    collect (*c);
                }
            };
            collect (*xml->getChildByName ("Structure"));
            for (auto* name : { "Drums", "Drum Bus", "Kick" })
                expectEquals (colours[name], String ("#4f7fd9"), name);
            expectEquals (colours["Snare"], String ("#112233"));
            expectEquals (colours["Unsorted"], String ("#abcdef"));
            expectEquals (colours["Bass"], groupColour (s.groups.indexOf ("Bass")));
        }

        beginTest ("Measuring levels, and the trims that follow");
        freshBoth();
        {
            constexpr int second = 48000;
            const auto at = [] (double db) { return std::pow (10.0, db / 20.0); };
            const auto tone = [&] (double db) { return sine (1000, at (db)); };
            const auto kicks = [&] (double db, double tenth)
            {
                return [=] (int, int i)
                {
                    const auto t = (double) (i % (second / 2)) / second;
                    return t < 0.3 ? (float) (at (i / (second / 2) == 9 ? tenth : db) * std::exp (-t / 0.06) * std::cos (juce::MathConstants<double>::twoPi * 60.0 * t)) : 0.0f;
                };
            };
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            const auto measure = [&] (int channels, int length, const Signal& signal)
            {
                write ("Level.wav", channels, length, signal, second, 32);
                return analyzeFile (dir.getChildFile ("Level.wav"), formats);
            };
            const auto advise = [] (const AudioFacts& a, const String& id) { return adviceFor (a, id, LevelTargets().get (id)); };
            const auto noted = [] (const LevelAdvice& a, const String& words) { return std::any_of (a.notes.begin(), a.notes.end(), [&] (auto& n) { return n.text.contains (words); }); };
            const auto near_ = [&] (double now, double wanted, double tolerance, const String& what) { expectWithinAbsoluteError (now, wanted, tolerance + 1.0e-4, what); };
            const auto peakOf = [] (const AudioFacts& a) { return 20.0 * std::log10 ((double) a.peak); };

            const auto one = measure (1, 10 * second, tone (-20));
            near_ (peakOf (one), -20.0, 0.05, "1 peak");
            near_ (one.average, -23.01, 0.05, "1 average");
            near_ (advise (one, "bass").trim, 5.0, 0.1, "1 trim");
            const auto both = measure (2, 10 * second, tone (-20)), left = measure (2, 10 * second, [&] (int c, int i) { return c == 0 ? tone (-20) (0, i) : 0.0f; });
            near_ (both.average, -23.01, 0.05, "2");
            near_ (left.average, -23.01, 0.05, "3");
            near_ (advise (both, "bass").trim, 5.0, 0.1, "2 trim");
            near_ (advise (left, "bass").trim, 5.0, 0.1, "3 trim");

            const auto half = measure (1, 10 * second, [&] (int, int i) { return i < 5 * second ? tone (-20) (0, i) : 0.0f; });
            near_ (half.average, -23.10, 0.05, "4 average");
            near_ (advise (half, "bass").trim, 5.1, 0.1, "4 trim");
            const auto silent = advise (measure (1, 5 * second, [] (int, int) { return 0.0f; }), "bass");
            expect (silent.silent && juce::exactlyEqual (silent.trim, 0.0f) && silent.notes.empty());

            const auto spike = measure (1, 10 * second, [&] (int, int i) { return i == 240012 ? (float) at (-10) : tone (-20) (0, i); });
            near_ (spike.average, -23.01, 0.05, "6 average");
            near_ (advise (spike, "bass").trim, 2.0, 0.1, "6 trim");
            expect (advise (spike, "bass").limited);

            const auto even = measure (1, 10 * second, kicks (-14, -14)), oneLoud = measure (1, 10 * second, kicks (-14, -8));
            expectEquals (even.hits, 20);
            near_ (even.hitLevel, -14.0, 0.05, "7 hits");
            near_ (advise (even, "kick").trim, 6.0, 0.1, "7 trim");
            near_ (oneLoud.hitLevel, -14.0, 0.05, "8 hits");
            near_ (advise (oneLoud, "kick").trim, 2.0, 0.1, "8 trim");
            expect (advise (oneLoud, "kick").limited && noted (advise (oneLoud, "kick"), "much louder") && ! noted (advise (even, "kick"), "much louder"));

            const auto jump = measure (1, 20 * second, [&] (int, int i) { return tone (i < 10 * second ? -30 : -12) (0, i); });
            near_ (jump.average, -15.05, 0.05, "9 average");
            near_ (jump.range, 18.0, 0.05, "9 range");
            near_ (advise (jump, "lead_vocal").trim, -2.9, 0.1, "9 trim");
            expect (noted (advise (jump, "lead_vocal"), "Big jumps"));

            const auto fine = measure (1, 10 * second, tone (-14.5)), quiet = measure (1, 10 * second, tone (-50));
            near_ (fine.average, -17.51, 0.05, "10 average");
            expect (juce::exactlyEqual (advise (fine, "bass").trim, 0.0f));
            near_ (quiet.average, -53.01, 0.05, "11 average");
            near_ (advise (quiet, "bass").trim, 24.0, 0.1, "11 trim");
            expect (noted (advise (quiet, "bass"), "hiss"));

            const auto offset = measure (1, 10 * second, [&] (int, int i) { return tone (-20) (0, i) + 0.05f; });
            near_ (offset.average, -23.01, 0.05, "12 average");
            near_ (peakOf (offset), -16.48, 0.05, "12 peak");
            near_ (advise (offset, "bass").trim, 5.0, 0.1, "12 trim");
            expect (noted (advise (offset, "bass"), "DC offset") && ! noted (advise (one, "bass"), "DC offset"));

            expect (measure (1, second, hardClip (tone (6))).clippedPlaces > 0);
            expectEquals (measure (1, second, tone (-1)).clippedPlaces, 0);
            // Other sample rates and very short files.
            write ("Level.wav", 1, 441000, sine (1000, at (-20), 44100), 44100, 24);
            near_ (analyzeFile (dir.getChildFile ("Level.wav"), formats).average, -23.01, 0.05, "44.1");
            near_ (measure (1, 4800, tone (-20)).average, -23.01, 0.05, "short");
            expect (std::isfinite (measure (1, 3, tone (-20)).average) && std::isfinite (measure (1, 1, tone (-3)).hitLevel));
        }

        beginTest ("Every stem has its own target");
        freshBoth();
        {
            for (auto* name : { "Kick In", "Snare Top", "OH L", "OH R", "808", "Bass DI", "Lead Gtr 1", "Acoustic Gtr", "Hammond", "Pad", "LeadVox", "BGV_Alto", "Choir", "Zzz" })
                write (String (name) + ".wav", 1, 48000, sine (300, String (name) == "OH R" ? 0.05 : 0.1));
            write ("Vox Silent.wav", 1, 48000, [] (int, int) { return 0.0f; });
            auto s = scan();
            const auto index = [&] (const String& file) { return (int) (&find (s, file + ".wav") - s.files.data()); };
            const auto kind = [&] (const String& file) { return instrumentOf (s.files[(size_t) index (file)], Genre::pop).id; };
            expectEquals (kind ("Kick In"), String ("kick"));
            expectEquals (kind ("Snare Top"), String ("snare"));
            expectEquals (kind ("OH L"), String ("cymbals"));
            expectEquals (kind ("808"), String ("synth_bass"));
            expectEquals (kind ("Bass DI"), String ("bass"));
            expectEquals (kind ("Lead Gtr 1"), String ("gtr_clean"));
            expectEquals (instrumentOf (s.files[(size_t) index ("Lead Gtr 1")], Genre::metal).id, String ("gtr_dist"));
            expectEquals (kind ("Acoustic Gtr"), String ("gtr_clean"));
            expectEquals (kind ("Hammond"), String ("organ"));
            expectEquals (kind ("Pad"), String ("synth"));
            expectEquals (kind ("LeadVox"), String ("lead_vocal"));
            expectEquals (kind ("BGV_Alto"), String ("backing_vocal"));
            expectEquals (kind ("Choir"), String ("backing_vocal"));
            expect (kind ("Zzz") == "other" && ! instrumentOf (s.files[(size_t) index ("Zzz")], Genre::pop).sure);

            LevelTargets targets;
            const auto trimOf = [&] (const String& file)
            {
                for (auto& a : adviseLevels (s, targets))
                    if (a.file == index (file))
                        return a.trim;
                return 99.0f;
            };
            const auto average = 20.0f * std::log10 (0.1f) - 3.01f;
            expectWithinAbsoluteError (trimOf ("LeadVox"), -18.0f - average, 0.11f);
            expectWithinAbsoluteError (trimOf ("BGV_Alto"), 0.0f, 0.01f + 1.0f);
            targets.genre = Genre::gospel;
            expectWithinAbsoluteError (targets.get ("backing_vocal"), -24.0f, 0.001f);
            targets.set ("backing_vocal", -30.0f);
            expectWithinAbsoluteError (trimOf ("BGV_Alto"), -30.0f - average, 0.11f);
            const auto again = LevelTargets::fromText (targets.toText());
            expect (again.genre == Genre::gospel && again.own == targets.own);
            targets.set ("backing_vocal", -24.0f);
            expect (! targets.isOwn ("backing_vocal"));
            expect (LevelTargets::fromText ("nonsense").own.empty());

            // Two sides of one thing: suggested, and only linked when asked.
            const int l = index ("OH L"), r = index ("OH R");
            expect (otherSideOf (s, l) == r && otherSideOf (s, r) == l && otherSideOf (s, index ("Pad")) == -1);
            expectWithinAbsoluteError (trimOf ("OH R") - trimOf ("OH L"), 2.0f, 0.6f + 4.1f);
            const auto lowest = juce::jmin (trimOf ("OH L"), trimOf ("OH R"));
            linkLevels (s, l, r);
            expect (juce::exactlyEqual (trimOf ("OH L"), lowest) && juce::exactlyEqual (trimOf ("OH R"), lowest));
            s.files[(size_t) l].instrument = "toms";
            auto restored = scan();
            expect (applyEdits (restored, editsToJson (s)));
            expect (restored.files[(size_t) l].link > 0 && restored.files[(size_t) l].link == restored.files[(size_t) r].link && restored.files[(size_t) l].instrument == "toms");
            s.files[(size_t) l].instrument = {};
            unlinkLevels (s, l);
            expect (s.files[(size_t) r].link == 0 && trimOf ("OH R") > trimOf ("OH L"));

            // The balance stays, and nothing goes over 0 dB on a fader.
            targets.set ("backing_vocal", -30.0f);      // so one is turned down
            const auto trims = [&]
            {
                std::vector<std::pair<int, float>> t;
                for (auto& a : adviseLevels (s, targets))
                    t.push_back ({ a.file, a.trim });
                return t;
            };
            auto kept = s;
            const auto result = setTrims (kept, trims(), true);
            expect (result.set == (int) s.files.size() && result.lowered > 0);
            for (auto& f : kept.files)
                expect (std::abs (f.mix.trim + f.mix.fader + result.lowered) < 0.06f && f.mix.fader <= 0.001f);
            const auto once = kept.files;
            setTrims (kept, trims(), true);
            for (size_t i = 0; i < once.size(); ++i)
                expect (once[i].mix == kept.files[i].mix);          // doing it twice changes nothing
            setTrims (s, trims(), false);
            expect (juce::exactlyEqual (s.files[0].mix.fader, 0.0f) && ! juce::exactlyEqual (s.files[0].mix.trim, 0.0f));
        }

        beginTest ("The exported file has the level that was shown");
        freshBoth();
        write ("LeadVox.wav", 1, 96000, sine (300, 0.05));
        {
            auto s = scan();
            const auto advice = adviseLevels (s, {});
            setTrims (s, { { 0, advice[0].trim } }, false);
            const auto r = exportSession (s, out);
            expect (r.error.isEmpty(), r.error);
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            const auto found = out.findChildFiles (File::findFiles, true, "*Lead Vocal*.wav");
            expectEquals (found.size(), 1);
            const auto a = analyzeFile (found[0], formats);
            expectWithinAbsoluteError (a.average, advice[0].level + advice[0].trim, 0.1f);
            expectEquals (a.lengthInSamples, s.files[0].audio.lengthInSamples);
        }

        beginTest ("Stereo width, heard and exported");
        for (int bits : { 16, 24, 32 })
        {
            freshBoth();
            write ("Pad.wav", 2, n, [] (int c, int i) { return c ? 0.5f * std::sin ((float) i * 0.02f) : 0.4f * std::sin ((float) i * 0.031f); }, 44100, bits);
            write ("Keys.wav", 2, n, sine (200, 0.4), 44100, bits);
            write ("Organ.wav", 2, n, sine (200, 0.4), 44100, bits);
            write ("Synth.wav", 2, n, [] (int c, int i) { return c ? 0.5f * std::sin ((float) i * 0.02f) : 0.4f * std::sin ((float) i * 0.031f); }, 44100, bits);
            auto s = scan();
            find (s, "Pad.wav").mix.width = 0.5f;
            find (s, "Pad.wav").mix.trim = -6.0f;
            find (s, "Pad.wav").mix.flipRight = true;
            find (s, "Keys.wav").mix.width = 0;         // the same on both sides, so nothing changes
            find (s, "Synth.wav").mix.width = 0;
            ExportOptions options;
            options.fakeStereoToMono = false;
            const auto r = exportSession (s, out, options);
            expect (r.succeeded(), r.error);
            for (auto& f : r.files)
            {
                const auto path = f.stem->relativePath;
                const auto before = raw (f.stem->file), after = raw (out.getChildFile (f.fileName));
                expect (after.size() == before.size() && after[0].size() == before[0].size(), path);
                expect (f.isExactCopy() == (path == "Keys.wav" || path == "Organ.wav"), path);
                if (f.isExactCopy())
                    continue;
                const auto value = [] (int x, bool isFloat) { float y; std::memcpy (&y, &x, 4); return isFloat ? (double) y : x / 2147483648.0; };
                const auto g = gainsOf (*f.stem);       // what is heard has to be what is exported
                int wrong = 0;
                for (size_t i = 0; i < before[0].size(); ++i)
                {
                    const auto left = value (before[0][i], bits == 32), right = value (before[1][i], bits == 32);
                    wrong += std::abs (value (after[0][i], true) - (left * g.left + right * g.leftFromRight)) > 1.0e-6;
                    wrong += std::abs (value (after[1][i], true) - (right * g.right + left * g.rightFromLeft)) > 1.0e-6;
                    if (path == "Synth.wav")
                        wrong += after[0][i] != after[1][i] || std::abs (value (after[0][i], true) - (left + right) / 2) > 1.0e-6;
                }
                expectEquals (wrong, 0, path + " " + String (bits));
            }
            expect (out.getChildFile ("MixPrep report.txt").loadFileAsString().contains ("stereo width 50%"));

            auto again = scan();
            expect (juce::exactlyEqual (find (again, "Pad.wav").mix.width, 1.0f) && applyEdits (again, editsToJson (s)));
            expect (juce::exactlyEqual (find (again, "Pad.wav").mix.width, 0.5f) && juce::exactlyEqual (find (again, "Synth.wav").mix.width, 0.0f) && juce::exactlyEqual (find (again, "Organ.wav").mix.width, 1.0f));

            // The same through the speakers.
            if (bits == 32)
            {
                SongMixer mixer;
                juce::AudioBuffer<float> block (2, 512);
                mixer.prepareToPlay (512, 44100);
                const auto& pad = find (s, "Pad.wav");
                auto g = gainsOf (pad);
                std::vector<SongMixer::Stem> stems { { pad.file, pad.audio.seconds(), true, g.left, g.right, 0, g.leftFromRight, g.rightFromLeft } };
                mixer.setStems (stems);
                mixer.start();
                const auto render = [&] (int blocks)
                {
                    for (int tries = 0; blocks > 0 && tries < 20000; ++tries)
                    {
                        const auto at = mixer.getPosition();
                        nextBlock (mixer, block);
                        if (mixer.getPosition() > at)
                            --blocks;
                        else
                            juce::Thread::sleep (1);
                    }
                    return (int) std::llround (mixer.getPosition() * 44100) - 512;
                };
                const auto check = [&] (int from)
                {
                    float most = 0;
                    for (int i = 0; i < 512; ++i)
                    {
                        const auto l = 0.4f * std::sin ((float) (from + i) * 0.031f), r2 = 0.5f * std::sin ((float) (from + i) * 0.02f);
                        most = juce::jmax (most, std::abs (block.getSample (0, i) - (l * g.left + r2 * g.leftFromRight)), std::abs (block.getSample (1, i) - (r2 * g.right + l * g.rightFromLeft)));
                    }
                    return most;
                };
                expect (check (render (4)) < 1.0e-5f);
                auto wider = pad;
                wider.mix.width = 1.5f;
                wider.mix.pan = 0.3f;
                g = gainsOf (wider);
                stems[0].left = g.left;
                stems[0].right = g.right;
                stems[0].leftFromRight = g.leftFromRight;
                stems[0].rightFromLeft = g.rightFromLeft;
                mixer.setStems (stems);
                render (1);             // glides
                mixer.takeLevels();
                expect (check (render (1)) < 1.0e-5f);
                const auto levels = mixer.takeLevels();
                double l = 0, r2 = 0, both = 0;
                for (int i = 0; i < 512; ++i)
                {
                    l += std::pow (block.getSample (0, i), 2.0);
                    r2 += std::pow (block.getSample (1, i), 2.0);
                    both += (double) block.getSample (0, i) * block.getSample (1, i);
                }
                expect (std::abs (levels.left - l) < 1.0e-3 && std::abs (levels.right - r2) < 1.0e-3 && std::abs (levels.shared - both) < 1.0e-3);
            }
        }

        beginTest ("What a stereo stem loses in mono");
        freshBoth();
        {
            const auto two = [] (float shared, float own) { return Signal ([=] (int c, int i) { return shared * std::sin ((float) i * 0.05f) + (c ? own : -own) * std::sin ((float) i * 0.0831f); }); };
            write ("Same.wav", 2, 96000, two (0.4f, 0.0f));
            write ("Even.wav", 2, 96000, two (0.3f, 0.3f));
            write ("Wide Pad.wav", 2, 96000, two (0.2f, 0.4f));
            write ("Gone Pad.wav", 2, 96000, two (0.02f, 0.4f));
            write ("Left Pad.wav", 2, 96000, [] (int c, int i) { return c ? 0.0f : 0.4f * std::sin ((float) i * 0.05f); });
            write ("Mono Pad.wav", 1, 96000, two (0.4f, 0.0f));
            auto s = scan();
            const auto loss = [&] (const String& file, float width = 1.0f) { return monoLoss (find (s, file), width); };
            expectWithinAbsoluteError (loss ("Same.wav"), 0.0, 0.001);
            expectWithinAbsoluteError (loss ("Mono Pad.wav"), 0.0, 0.001);
            expectWithinAbsoluteError (loss ("Even.wav"), 3.01, 0.02);
            expectWithinAbsoluteError (loss ("Left Pad.wav"), 3.01, 0.02);
            expectWithinAbsoluteError (loss ("Wide Pad.wav"), 6.99, 0.02);
            expectWithinAbsoluteError (loss ("Wide Pad.wav", 0.5f), 3.01, 0.02);
            expectWithinAbsoluteError (loss ("Wide Pad.wav", 0.0f), 0.0, 0.001);
            expect (loss ("Gone Pad.wav") > 25);
            find (s, "Gone Pad.wav").mix.flipRight = true;
            expect (loss ("Gone Pad.wav") < 0.1);
            find (s, "Gone Pad.wav").mix.flipRight = false;

            for (auto& a : advisePanning (s, {}, Genre::pop))
            {
                const auto path = s.files[(size_t) a.file].relativePath;
                const auto brief = a.notes.empty() ? String() : a.notes[0].brief;
                expect (juce::exactlyEqual (a.width, path == "Wide Pad.wav" ? 0.5f : 1.0f), path + " " + String (a.width));
                expectEquals (brief, String (path == "Wide Pad.wav" ? "Narrower for mono" : path == "Gone Pad.wav" ? "Almost gone in mono" : path == "Left Pad.wav" ? "One side is silent" : ""), path);
                expect (a.stereo == (path != "Same.wav" && path != "Mono Pad.wav"), path);
                if (a.stereo)
                    expect (juce::exactlyEqual (a.pan, 0.0f));
            }
        }

        beginTest ("Every stem gets its own place between left and right");
        freshBoth();
        {
            const auto noise2 = [] (int c, int i) { return 0.3f * std::sin ((float) i * (c ? 0.05f : 0.0831f)); };
            for (auto* file : { "Kick In", "Kick Out", "Snare Top", "Hi-Hat", "Ride", "Rack Tom", "Floor Tom", "OH L", "OH R", "Shaker", "Bass DI", "Bass Amp", "Rhodes",
                                "Rhythm Gtr L", "Rhythm Gtr R", "Lead Gtr", "Gtr 1 DI", "Gtr 1 SM57", "Gtr 2 DI", "Gtr 2 SM57", "Lead Vox", "Lead Vox Dbl 1", "Lead Vox Dbl 2", "BGV 1", "BGV 2", "BGV 3", "BGV 4", "BGV 5", "Riser" })
                write (String (file) + ".wav", 1, 24000, sine (300, 0.1));
            write ("Pad.wav", 2, 24000, noise2);
            auto s = scan();
            PanStyle style;
            const auto panOf = [&] (const String& file)
            {
                for (auto& a : advisePanning (s, style, Genre::pop))
                    if (s.files[(size_t) a.file].relativePath == file + ".wav")
                        return a.pan;
                return 99.0f;
            };
            const auto is = [&] (const String& file, float wanted) { expectWithinAbsoluteError (panOf (file), wanted, 0.001f, file); };
            for (auto* file : { "Kick In", "Kick Out", "Snare Top", "Bass DI", "Bass Amp", "Lead Gtr", "Lead Vox", "Riser", "Pad", "BGV 5" })
                is (file, 0);
            is ("Hi-Hat", -0.4f);
            is ("Ride", 0.4f);
            is ("Rack Tom", -0.4f);
            is ("Floor Tom", 0.5f);
            is ("OH L", -1);
            is ("OH R", 1);
            is ("Rhythm Gtr L", -0.8f);
            is ("Rhythm Gtr R", 0.8f);
            is ("Gtr 1 DI", -0.6f);         // two microphones, one guitar, one place
            is ("Gtr 1 SM57", -0.6f);
            is ("Gtr 2 DI", 0.6f);
            is ("Gtr 2 SM57", 0.6f);
            is ("Lead Vox Dbl 1", -0.5f);
            is ("Lead Vox Dbl 2", 0.5f);
            is ("BGV 1", -0.7f);
            is ("BGV 2", 0.7f);
            is ("BGV 3", -0.35f);
            is ("BGV 4", 0.35f);
            expect (panOf ("Shaker") * panOf ("Rhodes") < 0);       // opposite each other

            style.audience = true;
            is ("Hi-Hat", 0.4f);
            is ("Rack Tom", 0.4f);
            is ("Floor Tom", -0.5f);
            is ("OH L", -1);                // the file says so itself
            is ("Rhythm Gtr L", -0.8f);
            style.hard = true;
            for (auto& a : advisePanning (s, style, Genre::pop))
                expect (juce::exactlyEqual (a.pan, 0.0f) || juce::exactlyEqual (std::abs (a.pan), 1.0f));

            // Linked stems stay together, and stems can be told what they are.
            style = {};
            linkLevels (s, (int) (&find (s, "BGV 1.wav") - s.files.data()), (int) (&find (s, "BGV 2.wav") - s.files.data()));
            expect (juce::exactlyEqual (panOf ("BGV 1"), panOf ("BGV 2")));
            find (s, "Shaker.wav").instrument = "kick";
            is ("Shaker", 0);

            // The style that was used before is found again.
            for (auto& used : { PanStyle { true, false }, PanStyle { false, true }, PanStyle { true, true }, PanStyle { false, false } })
            {
                for (auto& a : advisePanning (s, used, Genre::pop))
                    s.files[(size_t) a.file].mix.pan = a.pan;
                expect (panStyleIn (s, { ! used.audience, false }, Genre::pop) == used);
            }
            clearMix (s);
            expect (panStyleIn (s, { true, true }, Genre::pop) == PanStyle { true, true });
        }

        beginTest ("How loud, how bright and how wide something sounds");
        freshBoth();
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            const auto sound = [&] (const String& file, double from = 0, double to = 0) { return soundOf (mapOfFile (dir.getChildFile (file), formats), from, to); };
            const auto tone = [] (double hz, float level, double rate, int i) { return level * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / rate); };
            for (int rate : { 44100, 48000, 96000 })
            {
                write ("Tone.wav", 2, rate * 4, [&] (int, int i) { return tone (997, 0.1f, rate, i); }, rate, 32);
                write ("One side.wav", 2, rate * 4, [&] (int c, int i) { return c ? 0.0f : tone (997, 0.1f, rate, i); }, rate, 32);
                write ("Two.wav", 2, rate * 4, [&] (int c, int i) { return tone (60, 0.2f, rate, i) + tone (c ? 1100 : 1300, 0.1f, rate, i) + tone (9000, 0.02f, rate, i); }, rate, 32);
                write ("Pause.wav", 2, rate * 12, [&] (int, int i) { return i < rate * 4 ? tone (997, 0.1f, rate, i) : i < rate * 8 ? tone (997, 0.0001f, rate, i) : tone (997, 0.05f, rate, i); }, rate, 32);
                // By definition: 997 Hz at 0 dBFS on one side is -3.01 LUFS, and on both 0.
                expectWithinAbsoluteError (sound ("Tone.wav").loudness, -20.0, 0.05);
                expectWithinAbsoluteError (sound ("One side.wav").loudness, -23.01, 0.05);
                expectWithinAbsoluteError (sound ("Tone.wav").width, 0.0, 0.01);
                expectWithinAbsoluteError (sound ("One side.wav").width, 1.0, 0.01);
                expectWithinAbsoluteError (sound ("Tone.wav").peakAbove, 0.0, 0.1);
                const auto two = sound ("Two.wav");
                expectWithinAbsoluteError (two.range[0] - two.range[2], 6.02, 0.1);
                expectWithinAbsoluteError (two.range[4] - two.range[2], -13.98, 0.1);
                expect (two.range[1] < two.range[2] - 30 && two.range[3] < two.range[4] - 20, String (two.range[1] - two.range[2]) + " " + String (two.range[3] - two.range[4]));
                expectWithinAbsoluteError (two.width, 0.96, 0.03);          // the low end doesn't count here, the shared highs do
                // The pause doesn't count, and a section only has what is in it.
                expectWithinAbsoluteError (sound ("Pause.wav").loudness, 10.0 * std::log10 ((0.01 + 0.0025) / 2), 0.15);
                expectWithinAbsoluteError (sound ("Pause.wav", 8, 12).loudness, -26.02, 0.15);
                expect (! sound ("Pause.wav", 5, 7).any);
            }
            expect (! sound ("Missing.wav").any);
        }

        beginTest ("The mix is measured as it is heard, and follows the faders");
        freshBoth();
        {
            const int rate = 44100;
            const auto tone = [] (double hz, double level, double fileRate) { return Signal ([=] (int, int i) { return (float) (level * std::sin (juce::MathConstants<double>::twoPi * hz * i / fileRate)); }); };
            write ("Kick In.wav", 1, rate * 6, tone (60, 0.2, rate), rate, 24);
            write ("Kick Out.wav", 1, rate * 6, tone (60, 0.1, rate), rate, 24);      // adds up with the other one
            write ("Bass.wav", 1, rate * 6, tone (90, 0.05, rate), rate, 24);
            write ("Rhodes.wav", 1, 48000 * 6, tone (800, 0.1, 48000), 48000, 24);
            write ("Pad.wav", 2, rate * 4, [=] (int c, int i) { return (float) (0.1 * std::sin (i * (c ? 0.31 : 0.27))); }, rate, 24);
            write ("Silent.wav", 1, rate * 6, [] (int, int) { return 0.0f; }, rate, 24);
            auto s = scan();
            const auto measured = measureMix (s);
            const auto now = [&] { return soundOf (mapOfMix (measured, gainsInMix (s))); };
            const auto really = [&] { return soundOf (measureMix (s).mix); };
            const auto same = [&] (const Sound& a, const Sound& b, double close, const String& when)
            {
                expectWithinAbsoluteError (a.loudness, b.loudness, close, when);
                for (size_t r : { (size_t) 0, (size_t) 2 })
                    expectWithinAbsoluteError (a.range[r], b.range[r], close, when);
                expectWithinAbsoluteError (a.width, b.width, close / 20, when);
            };
            expectWithinAbsoluteError (measured.mix.moments[3].power[0].left, (float) (0.3 * 0.3 / 2 + 0.05 * 0.05 / 2), 1.0e-3f);
            same (now(), soundOf (measured.mix), 0.0001, "as measured");

            // Everything together, one group, places, widths and mutes.
            s.mainFader = -7;
            same (now(), really(), 0.02, "main");
            s.buses["Keys"] = { 4.0f, false };
            find (s, "Rhodes.wav").mix.pan = -0.6f;
            find (s, "Pad.wav").mix.width = 0.4f;
            find (s, "Pad.wav").mix.trim = 5;
            find (s, "Bass.wav").mix.mute = true;
            same (now(), really(), 0.1, "several");
            find (s, "Kick In.wav").mix.fader = find (s, "Kick Out.wav").mix.fader = -5;
            same (now(), really(), 0.3, "both kicks");
            find (s, "Kick Out.wav").mix.fader = -12;
            same (now(), really(), 1.0, "one of two that belong together");

            clearMix (s);
            const auto shares = strongestIn (measured, gainsInMix (s), 0, now().counts);
            expect (! shares.empty() && measured.stems[(size_t) shares[0].stem].path == "Kick In.wav" && shares[0].part > 0.7);
            find (s, "Kick In.wav").mix.mute = true;
            const auto others = strongestIn (measured, gainsInMix (s), 0, now().counts);
            expect (others.size() >= 1 && measured.stems[(size_t) others[0].stem].path == "Kick Out.wav");
            expectEquals ((int) gainsInMix (s, true).size(), (int) s.files.size());
            expect (measureMix (s, false, {}, [] { return true; }).stems.empty());      // stopped
        }

        beginTest ("The final check finds what is wrong, and only that");
        freshBoth();
        {
            static constexpr int rate = 44100, length = rate * 40;
            const auto sine = [] (double hz, int i) { return std::sin (juce::MathConstants<double>::twoPi * hz * i / rate); };
            // A kick on every half second, a bass, and a voice that sings 4 seconds out of 5.
            write ("Kick.wav", 1, length, [&] (int, int i) { const auto t = i % 22050; return (float) (0.4 * std::exp (-t / 5000.0) * sine (55, t)); }, rate, 24);
            write ("Bass.wav", 1, length, [&] (int, int i) { return (float) (0.11 * sine (82, i) + 0.03 * sine (246, i)); }, rate, 24);
            write ("Lead Vox.wav", 1, length, [&] (int, int i) { return i % (rate * 5) < rate * 4 ? (float) (0.1 * sine (440, i) + 0.06 * sine (1500, i) + 0.03 * sine (3100, i)) : 0.0f; }, rate, 24);
            write ("Rhodes L.wav", 1, length, [&] (int, int i) { return (float) (0.05 * sine (330, i) + 0.03 * sine (990, i)); }, rate, 24);
            write ("Rhodes R.wav", 1, length, [&] (int, int i) { return (float) (0.05 * sine (333, i) + 0.03 * sine (1010, i)); }, rate, 24);
            write ("Shaker.wav", 1, length, [&] (int, int i) { return i % 5512 < 1500 ? (float) (0.04 * sine (8000, i)) : 0.0f; }, rate, 24);
            write ("Pad.wav", 2, length, [&] (int c, int i) { return (float) (0.03 * sine (c ? 520 : 500, i)); }, rate, 24);
            for (int k = 1; k <= 12; ++k)
                write ("BGV " + String (k) + ".wav", 1, length, [&, k] (int, int i) { return (float) (0.012 * sine (600 + 7 * k, i)); }, rate, 24);
            auto s = scan();
            find (s, "Rhodes L.wav").mix.pan = -1;
            find (s, "Rhodes R.wav").mix.pan = 1;
            for (auto& f : s.files)
                s.buses[f.name.group].fader = -6;       // so there is room on Main
            LevelTargets targets;                       // these stems are quieter than usual
            for (auto [kind, level] : std::vector<std::pair<const char*, float>> { { "keys", -28.0f }, { "percussion", -28.0f }, { "synth", -33.0f }, { "backing_vocal", -40.0f }, { "brass_strings", -34.0f } })
                targets.set (kind, level);
            const auto measured = measureMix (s);
            const auto clean = s;
            const auto run = [&] { return checkMix (s, measured, targets); };
            const auto one = [&] (CheckKind kind) { return run()[(size_t) kind]; };
            const auto on = [&] (CheckKind kind, const juce::StringArray& stems, const String& when)
            {
                const auto all = run();
                for (int i = 0; i < numChecks; ++i)
                {
                    const auto& c = all[(size_t) i];
                    if (i != (int) kind)
                        continue;
                    expect (c.state == Check::State::look || c.state == Check::State::fix, when + ": " + c.name + " " + c.value + " " + c.text);
                    expect (! c.points.empty(), when);
                    if (! c.points.empty())
                    {
                        auto found = c.points.front().stems;
                        found.sort (false);
                        expectEquals (found.joinIntoString (", "), stems.joinIntoString (", "), when);
                    }
                }
                for (auto& c : all)
                {
                    expect (c.name.isNotEmpty() && c.value.isNotEmpty(), when);
                    expect (c.points.empty() == c.text.isNotEmpty(), when + ": " + c.name);
                    const auto later = [] (auto& p) { return p.later; };
                    expect (std::is_partitioned (c.points.begin(), c.points.end(), [] (auto& p) { return ! p.later; }), when + ": " + c.name);
                    expect (c.points.empty() || (c.state == Check::State::later) == std::all_of (c.points.begin(), c.points.end(), later), when + ": " + c.name);
                    for (auto& p : c.points)
                    {
                        expect (p.id.isNotEmpty() && p.text.isNotEmpty() && p.text.length() < 260 && ! p.text.contains ("nan") && ! p.text.contains ("inf"), when + ": " + p.text);
                        expect (p.from >= 0 && p.to >= p.from && p.to <= 40.5, when + ": " + String (p.from) + " to " + String (p.to));
                    }
                }
            };

            expectEquals ((int) run().size(), numChecks);
            for (auto& c : run())
                expect (c.state == Check::State::good && c.points.empty(), "clean: " + c.name + " " + c.value + (c.points.empty() ? "" : ": " + c.points.front().text));

            // What the plug-ins get: only the trim counts, and what isn't heard doesn't.
            find (s, "Kick.wav").mix.fader = -10;
            find (s, "Pad.wav").mix.fader = 5;
            expect (one (CheckKind::levels).state == Check::State::good, one (CheckKind::levels).value);
            s = clean;
            find (s, "Kick.wav").mix.trim = 10;
            find (s, "Kick.wav").mix.fader = -10;       // it sounds the same
            on (CheckKind::levels, { "Kick.wav" }, "hot");
            expect (one (CheckKind::levels).value == "1 too loud" && one (CheckKind::levels).points[0].levels && one (CheckKind::headroom).state == Check::State::good, one (CheckKind::levels).value);
            expect (one (CheckKind::levels).points[0].text.contains ("is 10 dB louder than plug-ins expect from its kind"), one (CheckKind::levels).points[0].text);
            find (s, "Pad.wav").mix.trim = -9;
            find (s, "BGV 3.wav").mix.trim = -8;
            {
                const auto c = one (CheckKind::levels);
                expect (c.value == "3 are off" && c.points.size() == 2 && c.points[1].stems.size() == 2 && c.points[1].text.contains (" are up to 9 dB quieter than "), c.value);
            }
            find (s, "Kick.wav").mix.mute = true;
            expectEquals (one (CheckKind::levels).value, String ("2 too quiet"));
            find (s, "Kick.wav").mix.mute = false;
            {
                std::vector<std::pair<int, float>> trims;
                for (auto& a : adviseLevels (s, targets))
                    trims.push_back ({ a.file, a.trim });
                setTrims (s, trims, true);
                expect (one (CheckKind::levels).state == Check::State::good, "after Set levels");
            }
            s = clean;
            expect (checkMix (s, measured, LevelTargets())[(size_t) CheckKind::levels].value.endsWith ("too quiet"), "the usual targets");

            // Room on Main, before its fader: pulling that down helps nothing on Main.
            s.mainFader = -20;
            expect (one (CheckKind::headroom).state == Check::State::good && one (CheckKind::headroom).value == run()[(size_t) CheckKind::headroom].value);
            s = clean;
            const auto quieter = one (CheckKind::headroom).value;
            const auto moveAll = [&] (float by) { for (auto& f : s.files) f.mix.fader += by; };
            moveAll (10);
            s.mainFader = -20;
            expect (one (CheckKind::headroom).state == Check::State::look && one (CheckKind::headroom).value.endsWith (" over"), one (CheckKind::headroom).value);
            expect (one (CheckKind::headroom).points[0].text.contains ("doesn't help them"), one (CheckKind::headroom).points[0].text);
            s.mainFader = 0;
            on (CheckKind::headroom, { "Kick.wav", "Lead Vox.wav" }, "stems too loud");       // the bass is a bit quieter than the voice
            expect (one (CheckKind::headroom).state == Check::State::fix);
            {
                const auto text = one (CheckKind::headroom).points[0].text;
                const auto by = text.fromFirstOccurrenceOf ("fader down ", false, false).getFloatValue();
                expect (by > 5 && by < 20, text);
                moveAll (-by);
                expect (one (CheckKind::headroom).state == Check::State::good, "as advised: " + one (CheckKind::headroom).value);
                moveAll (by);
                find (s, "Kick.wav").mix.trim = 10;
                expect (one (CheckKind::headroom).points[0].text.contains ("Set levels first"), one (CheckKind::headroom).points[0].text);
            }
            s = clean;
            moveAll (5);
            expect (one (CheckKind::headroom).state == Check::State::look && one (CheckKind::headroom).value.endsWith (" left"), one (CheckKind::headroom).value + " / " + quieter);
            s = clean;

            // Main itself can also be what pushes it over.
            s.mainFader = 10;
            on (CheckKind::headroom, { "Kick.wav", "Lead Vox.wav" }, "Main too loud");
            expect (one (CheckKind::headroom).state == Check::State::fix);
            const auto peakOf = [] (const SoundMap& map) { float p = 0; for (auto& m : map.moments) p = juce::jmax (p, m.peak); return juce::Decibels::gainToDecibels (p); };
            const auto advised = -std::ceil (peakOf (measureMix (s).mix) + 1.0) + 10.0;
            expect (one (CheckKind::headroom).points[0].text.contains ("Pull Main down to " + String (std::abs (advised), 1) + " dB"), one (CheckKind::headroom).points[0].text + " / " + String (advised));
            s.mainFader = (float) advised;
            expect (one (CheckKind::headroom).state == Check::State::good, "as advised");
            s = clean;

            // The lead vocal: behind all the time, sinking for a while, far in front, muted.
            find (s, "Lead Vox.wav").mix.fader = -9;
            expectEquals (one (CheckKind::vocal).value, String ("Behind"));
            find (s, "Lead Vox.wav").mix.fader = 10;
            find (s, "Lead Vox.wav").mix.trim = 6;
            expectEquals (one (CheckKind::vocal).value, String ("Far in front"));
            find (s, "Lead Vox.wav").mix.mute = true;
            expect (one (CheckKind::vocal).state == Check::State::skipped);
            on (CheckKind::looseEnds, { "Lead Vox.wav" }, "muted");
            s = clean;
            find (s, "Lead Vox.wav").instrument = "other";
            expect (one (CheckKind::vocal).state == Check::State::skipped);
            s = clean;

            // Buried stems. One of twelve voices isn't one, although it is as quiet as a buried shaker.
            find (s, "Shaker.wav").mix.fader = -30;
            find (s, "BGV 7.wav").mix.fader = -24;
            {
                const auto c = one (CheckKind::buried);
                juce::StringArray found;
                for (auto& p : c.points)
                    found.add (p.stems.joinIntoString ("+"));
                found.sort (false);
                expectEquals (found.joinIntoString (", "), String ("BGV 7.wav"));       // nothing else is up there, so the shaker is still heard
            }
            s = clean;
            find (s, "Pad.wav").mix.fader = -32;
            on (CheckKind::buried, { "Pad.wav" }, "buried");
            // As it comes up, it is first a job for EQ, and then fine.
            {
                String states;
                for (float fader = -36; fader <= 0; fader += 1)
                {
                    find (s, "Pad.wav").mix.fader = fader;
                    const auto c = one (CheckKind::buried);
                    const String state (c.state == Check::State::look ? "buried" : c.state == Check::State::later ? "covered" : "clear");
                    if (! states.endsWith (state))
                        states << " " << state;
                    if (c.state == Check::State::later)
                        expect (c.value == "None" && c.points.size() == 1 && c.points[0].stems[0] == "Pad.wav" && c.points[0].stems.size() > 1 && c.points[0].text.contains ("For later: some EQ on "), c.value + " " + c.points[0].text);
                }
                expectEquals (states, String (" buried covered clear"));
            }
            s = clean;

            // A hit that is short is heard at a level at which something that is held isn't.
            {
                write ("Snare.wav", 1, length, [&] (int, int i) { const auto t = i % 44100; return (float) (0.3 * std::exp (-t / 700.0) * sine (700, t)); }, rate, 24);
                write ("Horn.wav", 1, length, [&] (int, int i) { return (float) (0.027 * sine (700, i)); }, rate, 24);       // the same average in the moments of a hit
                auto more = scan();
                find (more, "Rhodes L.wav").mix.pan = -1;
                find (more, "Rhodes R.wav").mix.pan = 1;
                find (more, "Snare.wav").mix.fader = find (more, "Horn.wav").mix.fader = -15;
                const auto found = checkMix (more, measureMix (more), targets)[(size_t) CheckKind::buried];
                expect (found.points.size() == 1 && found.points[0].stems == juce::StringArray ("Horn.wav"), found.value + " " + (found.points.empty() ? String() : found.points[0].text));
            }

            // Kick and bass, both ways.
            find (s, "Kick.wav").mix.fader = -16;
            on (CheckKind::lowEnd, { "Bass.wav", "Kick.wav" }, "kick");
            expectEquals (one (CheckKind::lowEnd).value, String ("Kick hidden"));
            s = clean;
            find (s, "Bass.wav").mix.fader = -14;
            expectEquals (one (CheckKind::lowEnd).value, String ("Bass hidden"));
            find (s, "Bass.wav").mix.mute = true;
            expect (one (CheckKind::lowEnd).state == Check::State::skipped);
            s = clean;

            // Others in the low end are for a low cut, and a DC offset too.
            {
                write ("Drone Synth.wav", 1, length, [&] (int, int i) { return (float) (0.4 * sine (60, i) + 0.02 * sine (700, i)); }, rate, 24);
                write ("Tuba.wav", 1, length, [&] (int, int i) { return (float) (0.02 + 0.05 * sine (400, i)); }, rate, 24);
                const auto more = scan();
                const auto all = checkMix (more, measureMix (more), targets);
                const auto &low = all[(size_t) CheckKind::lowEnd], &loose = all[(size_t) CheckKind::looseEnds];
                expect (low.state == Check::State::later && low.value == "Crowded" && low.points[0].stems == juce::StringArray ("Drone Synth.wav") && low.points[0].text.contains ("low cut"), low.value + " " + low.text);
                expect (loose.state == Check::State::later && loose.value == "None" && loose.points[0].stems == juce::StringArray ("Tuba.wav"), loose.value + " " + loose.text);
            }

            // Mono: one side of a stereo stem flipped is only a problem when both sides are alike, and then it is a large one.
            expectEquals (one (CheckKind::mono).value, String ("Holds"));
            find (s, "Pad.wav").mix.flipRight = true;
            expectEquals (one (CheckKind::mono).value, String ("Holds"));
            s = clean;

            // One side louder.
            find (s, "Rhodes L.wav").mix.mute = true;
            find (s, "Lead Vox.wav").mix.pan = 0.5f;
            on (CheckKind::sides, { "Lead Vox.wav", "Rhodes R.wav" }, "leaning");
            expect (one (CheckKind::sides).value.startsWith ("Right +"), one (CheckKind::sides).value);
            s = clean;

            // Loose ends.
            find (s, "Shaker.wav").mix.fader = faderOff;
            on (CheckKind::looseEnds, { "Shaker.wav" }, "down");
            s = clean;
            s.buses[find (s, "BGV 1.wav").name.group].mute = true;
            expect (one (CheckKind::looseEnds).points.front().stems.size() >= 12);
            s = clean;
            for (auto& f : s.files)
                f.mix.mute = true;
            for (int i = 0; i + 1 < numChecks; ++i)
                expect (run()[(size_t) i].state == Check::State::skipped, "nothing to hear");
            s = clean;
            dir.getChildFile ("Broken.wav").replaceWithText ("nope");
            {
                const auto broken = scan();
                const auto c = checkMix (broken, measureMix (broken), targets)[(size_t) CheckKind::looseEnds];
                expect (c.points.size() == 2 && c.points[1].later && c.points[0].stems == juce::StringArray ("Broken.wav") && c.points[0].text.startsWith ("Broken.wav can't be read"), c.value);
            }
            s.files.clear();
            expectEquals ((int) checkMix (s, {}, targets).size(), numChecks);

            // What the user is fine with is kept for the next time.
            s = clean;
            s.fine = { "buried:Pad.wav", String (juce::CharPointer_UTF8 ("mono:\xc3\x89t\xc3\xa9 \"x\".wav")) };
            auto again = clean;
            expect (applyEdits (again, editsToJson (s)) && again.fine == s.fine, again.fine.joinIntoString (", "));
            expect (editsToJson (s) != editsToJson (clean) && editsToJson (s, false) == editsToJson (clean, false));
            expect (applyEdits (again, editsToJson (clean)) && again.fine.isEmpty());
        }

        beginTest ("What the final check leaves for later goes on the mix sheet");
        {
            Check c;
            const auto add = [&] (const char* id, const char* text, double from, double to, bool later)
            {
                c.points.push_back ({ id, text, {}, from, to, later, false });
            };
            add ("a", "Lead Vocal is far behind.", 10, 20, false);
            add ("b", "Kick is too loud.", 0, 0, false);
            add ("c", "Lead Vocal sinks. For later: ride it with automation.", 62, 70, true);
            add ("d", "At 0:12, Bass covers Kick. For later: EQ.", 12, 20, true);
            add ("e", "Bass has a DC offset. For later: a low cut.", 0, 0, true);
            const juce::StringArray expected { "Around 1:02: Lead Vocal sinks. Ride it with automation.", "At 0:12, Bass covers Kick. EQ.", "Bass has a DC offset. A low cut." };
            const auto notes = notesForLater ({ Check(), c });
            expect (notes == expected, notes.joinIntoString (" | "));
            expectEquals (pointsToLookAt (c, {}), 2);
            expectEquals (pointsToLookAt (c, { "b", "c" }), 1);
        }

        beginTest ("Finding the DAWs on this computer");
        freshBoth();
        {
            const auto places = dir.getChildFile ("start menu"), other = dir.getChildFile ("desktop");
            for (auto* path : { "Studio One 6/Studio One 6.lnk", "Fender/Fender Studio Pro 8.lnk", "Fender/Uninstall Fender Studio Pro 8.lnk", "Fender/Studio Pro 9 Manual.lnk",
                                "REAPER (x64)/REAPER (x64).lnk", "REAPER (x64)/REAPER (x64) (reset configuration).lnk", "Steinberg/Cubase 13.lnk", "Notes.txt" })
            {
                const auto file = places.getChildFile (path);
                file.getParentDirectory().createDirectory();
                file.replaceWithText ("x");
            }
            other.createDirectory();
            other.getChildFile ("Studio One 7.lnk").replaceWithText ("x");
            const auto found = findInstalledDaws ({ places, other, dir.getChildFile ("missing") });
            expectEquals ((int) found.size(), 2);
            if (found.size() == 2)
            {
                expect (found[0].id == "studio" && found[0].shortcut.getFileName() == "Fender Studio Pro 8.lnk", found[0].shortcut.getFileName());
                expect (found[1].id == "reaper" && found[1].shortcut.getFileName() == "REAPER (x64).lnk", found[1].shortcut.getFileName());
            }
        }

        beginTest ("The final check knows when it happens");
        freshBoth();
        {
            static constexpr int rate = 44100, length = rate * 60;
            const auto sine = [] (double hz, int i) { return std::sin (juce::MathConstants<double>::twoPi * hz * i / rate); };
            // The guitars come in for the chorus, from 0:20 to 0:40, and cover the voice. One guitar has its sides against each other.
            write ("Lead Vox.wav", 1, length, [&] (int, int i) { return (float) (0.1 * sine (700, i)); }, rate, 24);
            write ("Piano.wav", 1, length, [&] (int, int i) { return (float) (0.07 * sine (900, i)); }, rate, 24);
            write ("EGTR 1.wav", 2, length, [&] (int c, int i) { return i > rate * 20 && i < rate * 40 ? (float) ((c ? -0.2 : 0.2) * sine (1100, i)) : 0.0f; }, rate, 24);
            write ("EGTR 2.wav", 1, length, [&] (int, int i) { return i > rate * 20 && i < rate * 40 ? (float) (0.2 * sine (1300, i)) : 0.0f; }, rate, 24);
            write ("Triangle.wav", 1, length, [&] (int, int i) { return i > rate * 50 && i < rate * 51 ? (float) (0.05 * sine (6500, i)) : 0.0f; }, rate, 24);
            auto s = scan();
            const auto measured = measureMix (s);
            const LevelTargets targets;
            auto all = checkMix (s, measured, targets);
            const auto& vocal = all[(size_t) CheckKind::vocal];
            expectEquals (vocal.value, String ("Sinks"));
            expect (vocal.state == Check::State::later);        // no fader solves one part of the song
            if (! vocal.points.empty())
            {
                const auto& p = vocal.points.front();
                expect (p.from > 14 && p.from < 21 && p.to > 39 && p.to < 46, p.text + " " + String (p.from) + " " + String (p.to));
                expect (p.stems.contains ("Lead Vox.wav") && p.stems.contains ("EGTR 1.wav") && p.stems.contains ("EGTR 2.wav") && ! p.stems.contains ("Piano.wav"), p.stems.joinIntoString (", "));
                expect (p.text.contains ("volume automation, or some EQ on Electric Guitar 2 and Electric Guitar 1."), p.text);
            }
            const auto& mono = all[(size_t) CheckKind::mono];
            expect (mono.points.size() == 1 && mono.points[0].stems == juce::StringArray ("EGTR 1.wav") && mono.points[0].text.contains ("almost disappears"), mono.value + " " + mono.text);
            expect (all[(size_t) CheckKind::buried].points.empty());        // once is enough for the triangle
            // Flipping one side is the way out, and it shows.
            find (s, "EGTR 1.wav").mix.flipRight = true;
            expect (checkMix (s, measured, targets)[(size_t) CheckKind::mono].state == Check::State::good);
            find (s, "EGTR 1.wav").mix.fader = find (s, "EGTR 2.wav").mix.fader = -12;
            expect (checkMix (s, measured, targets)[(size_t) CheckKind::vocal].state == Check::State::good);
            // It can also be the singing itself.
            write ("Lead Vox.wav", 1, length, [&] (int, int i) { return (float) ((i > rate * 42 && i < rate * 52 ? 0.035 : 0.1) * sine (700, i)); }, rate, 24);
            s = scan();
            find (s, "EGTR 1.wav").mix.mute = find (s, "EGTR 2.wav").mix.mute = true;
            {
                const auto c = checkMix (s, measureMix (s), targets)[(size_t) CheckKind::vocal];
                expect (c.state == Check::State::later && c.points.size() == 1 && c.points[0].from > 38 && c.points[0].to < 56 && c.points[0].text.contains ("clip gain or compression"), c.value + (c.points.empty() ? c.text : c.points[0].text));
            }
            // Metal has its voice further back.
            s = scan();
            expect (usualVocalLevel (Genre::metal) < usualVocalLevel (Genre::rock) && usualVocalLevel (Genre::rock) < usualVocalLevel (Genre::pop));
        }

        beginTest ("Finding stems that work against each other");
        freshBoth();
        {
            const auto hit = [] (int i) { const auto t = (float) (i % 11025); return std::exp (-t / 2000.0f) * std::sin (t * 0.012f); };
            const auto other = [] (int i) { const auto t = (float) ((i + 3000) % 14000); return std::exp (-t / 2500.0f) * std::sin (t * 0.031f); };
            write ("Kick In.wav", 1, 88200, [&] (int, int i) { return 0.6f * hit (i); }, 44100);
            write ("Kick Out.wav", 1, 96000, [&] (int, int i) { return -0.3f * hit ((int) (i * 44100.0 / 48000.0)); }, 48000);
            write ("Snare Top.wav", 1, 88200, [&] (int, int i) { return 0.6f * other (i); }, 44100);
            write ("Snare Bottom.wav", 2, 88200, [&] (int, int i) { return -0.4f * other (i); }, 44100);
            write ("Overhead.wav", 2, 88200, [&] (int, int i) { return 0.2f * hit (i) + 0.2f * other (i); }, 44100);
            write ("Bass.wav", 1, 88200, [&] (int, int i) { return -0.6f * hit (i); }, 44100);      // another group
            auto s = scan();
            const auto found = findPolarityProblems (s);
            expectEquals ((int) found.size(), 2);
            juce::StringArray names;
            for (auto& p : found)
            {
                names.add (p.stem);
                expect (p.loss > 3.0 && std::isfinite (p.loss));
            }
            names.sort (false);
            expectEquals (names.joinIntoString (", "), String ("Kick Out.wav, Snare Bottom.wav"));
            for (auto& f : s.files)
                if (names.contains (f.relativePath))
                    f.mix.flipLeft = f.mix.flipRight = true;
            expect (findPolarityProblems (s).empty());
            expect (findPolarityProblems (s, {}, [] { return true; }).empty());
        }

        beginTest ("Editing names, groups and order");
        freshBoth();
        write ("Kick.wav", 1, n, sine (50, 0.4));
        write ("Snare.wav", 1, n, sine (60, 0.4));
        write ("Bass.wav", 1, n, sine (70, 0.4));
        write ("Gtr.wav", 1, n, sine (80, 0.4));
        write ("Vox.wav", 1, n, sine (90, 0.4));
        write ("Zzz.wav", 1, n, sine (95, 0.4));
        dir.getChildFile ("Broken.wav").replaceWithText ("nope");
        {
            auto s = scan();
            const auto asScanned = editsToJson (s);
            const auto list = [] (const Session& x)
            {
                juce::StringArray all;
                for (auto& f : x.files)
                    all.add (f.audio.readable ? f.proposedFileName.upToLastOccurrenceOf (".", false, false) + "/" + f.name.group : String ("bad"));
                return all.joinIntoString (" ");
            };
            expectEquals (list (s), String ("01_Kick/Drums 02_Snare/Drums 03_Bass/Bass 04_Guitar/Guitars 05_Vocal/Vocals 06_Zzz/ bad"));

            // Names
            expectEquals (renameStem (s, 0, "  Kick: Main?/2 "), String ("Kick Main-2"));
            expectEquals (s.files[0].proposedFileName, String ("01_Kick Main-2.wav"));
            expectEquals (renameStem (s, 1, "kick main-2"), String ("kick main-2 2"));
            for (auto* useless : { "", "   ", "???", "kick main-2 2" })
                expect (renameStem (s, 1, useless).isEmpty(), useless);
            expect (renameStem (s, 6, "Fixed").isEmpty() && renameStem (s, 99, "x").isEmpty() && renameStem (s, -1, "x").isEmpty());
            expectEquals (renameStem (s, 0, "Kick"), String ("Kick"));
            expectEquals (renameStem (s, 1, "Snare"), String ("Snare"));
            expectEquals (editsToJson (s), asScanned);

            // Order, within a group and beyond its edges
            expectEquals (moveStems (s, { 1 }, "Drums", 0), 0);
            expectEquals (list (s), String ("01_Snare/Drums 02_Kick/Drums 03_Bass/Bass 04_Guitar/Guitars 05_Vocal/Vocals 06_Zzz/ bad"));
            expectEquals (moveStems (s, { 0 }, "Drums", 5), 1);
            expectEquals (editsToJson (s), asScanned);
            for (auto before : { 0, 1 })
                expectEquals (moveStems (s, { 0 }, "Drums", before), -1);
            expectEquals (moveStems (s, { 0, 1 }, "Drums"), -1);
            expectEquals (moveStems (s, { 0 }, "Nonsense"), -1);
            expectEquals (moveStems (s, { 6 }, "Drums", 0), -1);
            expectEquals (editsToJson (s), asScanned);

            // Groups: into one that exists, one that is empty, and out of all of them
            expectEquals (moveStems (s, { 3, 5 }, "Drums", 1), 1);
            expectEquals (list (s), String ("01_Kick/Drums 02_Guitar/Drums 03_Zzz/Drums 04_Snare/Drums 05_Bass/Bass 06_Vocal/Vocals bad"));
            expect (s.files[2].name.confidence == Confidence::sure);
            expectEquals (moveStems (s, { 1 }, "Keys"), 4);
            expectEquals (moveStems (s, { 0 }, ""), 5);
            expectEquals (list (s), String ("01_Zzz/Drums 02_Snare/Drums 03_Bass/Bass 04_Guitar/Keys 05_Vocal/Vocals 06_Kick/ bad"));
            expect (s.files[5].name.confidence == Confidence::unsorted);
            renameStem (s, 0, "Boom");

            // The export follows the edits, and the audio stays the same.
            ExportOptions withSong;
            withSong.songFile = true;
            const auto r = exportSession (s, out, withSong);
            expect (r.succeeded(), r.error);
            for (auto& [exported, source] : std::vector<std::pair<const char*, const char*>> {
                     { "01 Drums/01_Boom.wav", "Zzz.wav" }, { "01 Drums/02_Snare.wav", "Snare.wav" }, { "02 Bass/03_Bass.wav", "Bass.wav" },
                     { "03 Keys/04_Guitar.wav", "Gtr.wav" }, { "04 Vocals/05_Vocal.wav", "Vox.wav" }, { "05 Unsorted/06_Kick.wav", "Kick.wav" } })
                expect (dir.getChildFile (source).hasIdenticalContentTo (out.getChildFile (exported)), exported);

            // A guess can be confirmed, once, and that is kept too.
            {
                auto g = scan();
                g.files[2].name.confidence = Confidence::guess;
                const auto guessed = g;
                expectEquals (moveStems (g, { 2 }, "Bass"), 2);
                expect (g.files[2].name.confidence == Confidence::sure && list (g) == list (guessed));
                expectEquals (moveStems (g, { 2 }, "Bass"), -1);
                auto later = guessed;
                expect (applyEdits (later, editsToJson (g)) && later.files[2].name.confidence == Confidence::sure);
                expect (editsToJson (g) != editsToJson (guessed));
            }

            // Kept for next time, also when files came and went.
            const auto edits = editsToJson (s);
            auto again = scan();
            expect (applyEdits (again, edits));
            expectEquals (list (again), list (s));
            dir.getChildFile ("Bass.wav").deleteFile();
            write ("Boom.wav", 1, n, sine (75, 0.4));
            write ("Kick Out.wav", 1, n, sine (55, 0.4));
            again = scan();
            expect (applyEdits (again, edits));
            expectEquals (list (again), String ("01_Boom/Drums 02_Snare/Drums 03_Kick Out/Drums 04_Guitar/Keys 05_Vocal/Vocals 06_Boom 2/FX 07_Kick/ bad"));

            again = scan();
            const auto untouched = editsToJson (again);
            for (auto* useless : { "", "{", "[]", "{\"stems\":[]}", "{\"stems\":[{\"file\":\"Gone.wav\"}]}", "{\"stems\":[1,null]}" })
                expect (! applyEdits (again, useless), useless);
            expectEquals (editsToJson (again), untouched);
            expect (applyEdits (again, "{\"stems\":[{\"file\":\"Gtr.wav\",\"name\":\"a/b\",\"group\":\"Nonsense\"}]}"));
            for (auto& f : again.files)
                if (f.relativePath == "Gtr.wav")
                    expect (f.name.cleanName == "a-b" && f.name.group == "Guitars");
        }
    }
};

//==============================================================================
/** Buses that the user makes, names, moves and removes. */
struct BusTests final : ScanTests
{
    BusTests() : ScanTests ("Buses") {}

    juce::TemporaryFile tempOut;
    File out = tempOut.getFile();

    /** "Drums: Kick Snare | own:1: Bass" */
    static String layout (const Session& s)
    {
        juce::StringArray all;
        for (auto& g : shownGroups (s))
        {
            juce::StringArray names { (g.isEmpty() ? String ("-") : g) + ":" };
            for (auto& f : s.files)
                if (f.audio.readable && f.name.group == g)
                    names.add (f.name.cleanName);
            all.add (names.joinIntoString (" "));
        }
        return all.joinIntoString (" | ");
    }
    static int indexOf (const Session& s, const String& name)
    {
        for (int i = 0; i < (int) s.files.size(); ++i)
            if (s.files[(size_t) i].name.cleanName == name)
                return i;
        return -1;
    }
    /** The strips of a mixer come from the order of the files, so these have to agree. */
    void check (const Session& s)
    {
        int last = -1, number = 0;
        for (auto& f : s.files)
        {
            const auto group = s.groups.indexOf (f.name.group);
            const auto rank = ! f.audio.readable ? 1000 : group < 0 ? 999 : group;
            expect (rank >= last, "sorted by group");
            expect (! f.audio.readable || f.number == ++number, "numbered");
            expect (isOwnGroup (f.name.group) || f.name.kind.isEmpty(), "a kind only in an own bus");
            expect (f.name.group.isEmpty() || group >= 0, "a group that is there");
            last = rank;
        }
        juce::StringArray names;
        for (auto& g : shownGroups (s))
            names.add (groupName (s, g).toLowerCase());
        auto once = names;
        once.removeDuplicates (true);
        expectEquals (once.size(), names.size(), names.joinIntoString (", "));
        juce::StringArray groups (s.groups);
        groups.removeDuplicates (false);
        expect (groups.size() == s.groups.size());
        for (auto& g : s.usualGroups)
            expect (s.groups.contains (g));
    }

    void stems()
    {
        fresh();
        constexpr int n = 24000;
        write ("Kick.wav", 1, n, sine (50, 0.4));
        write ("Snare.wav", 1, n, noise());
        write ("Bass.wav", 1, n, sine (70, 0.4));
        write ("Gtr.wav", 2, n, noise());
        write ("Vox.wav", 1, n, sine (90, 0.4));
        write ("Zzz.wav", 1, n, sine (95, 0.4));
        dir.getChildFile ("Broken.wav").replaceWithText ("nope");
    }

    void runTest() override
    {
        beginTest ("Adding, naming, moving and removing");
        stems();
        {
            auto s = scan();
            const auto asScanned = editsToJson (s);
            expectEquals (layout (s), String ("Drums: Kick Snare | Bass: Bass | Guitars: Guitar | Vocals: Vocal | -: Zzz"));
            expect (! asScanned.contains ("groups"), "nothing new in the file as long as nothing is changed");

            const auto rhythm = addBus (s, "Rhythm", "Bass");
            expect (isOwnGroup (rhythm) && ! isOwnGroup ("Drums") && ! isOwnGroup ("") && ! isOwnGroup ("own:") && ! isOwnGroup ("own:x"));
            expectEquals (layout (s), String ("Drums: Kick Snare | Bass: Bass | own:1: | Guitars: Guitar | Vocals: Vocal | -: Zzz"));
            expect (groupName (s, rhythm) == "Rhythm" && busName (s, rhythm) == "Rhythm" && busName (s, "Drums") == "Drum Bus" && groupName (s, "Drums") == "Drums" && groupName (s, {}) == "Unsorted");
            check (s);

            expect (moveStems (s, { indexOf (s, "Bass"), indexOf (s, "Kick") }, rhythm, -1) >= 0);
            expectEquals (layout (s), String ("Drums: Snare | own:1: Kick Bass | Guitars: Guitar | Vocals: Vocal | -: Zzz"));
            expectEquals (soundOf (s.files[(size_t) indexOf (s, "Bass")]), String ("Bass"));
            expectEquals (soundOf (s.files[(size_t) indexOf (s, "Kick")]), String ("Drums"));
            check (s);

            // From one own bus to another it stays what it is, and in one of MixPrep's it becomes that.
            const auto low = addBus (s);
            expectEquals (groupName (s, low), String ("Bus 2"));
            moveStems (s, { indexOf (s, "Bass") }, low, -1);
            expectEquals (soundOf (s.files[(size_t) indexOf (s, "Bass")]), String ("Bass"));
            moveStems (s, { indexOf (s, "Zzz") }, low, 0);
            expectEquals (soundOf (s.files[(size_t) indexOf (s, "Zzz")]), String());
            check (s);
            moveStems (s, { indexOf (s, "Zzz") }, "Keys", -1);
            expect (soundOf (s.files[(size_t) indexOf (s, "Zzz")]) == "Keys" && s.files[(size_t) indexOf (s, "Zzz")].name.kind.isEmpty());
            moveStems (s, { indexOf (s, "Zzz") }, {}, -1);

            // Names
            expectEquals (renameBus (s, "Drums", "Kit"), String ("Kit"));
            expect (groupName (s, "Drums") == "Kit" && busName (s, "Drums") == "Kit" && layout (s).startsWith ("Drums: Snare"));
            expectEquals (renameBus (s, low, "kit"), String ("kit 2"));
            expectEquals (renameBus (s, low, " Gtr/Bus:? "), String ("Gtr-Bus"));
            expectEquals (renameBus (s, low, "Guitar Bus"), String ("Guitar Bus 2"), "two buses with one name would be confusing");
            expectEquals (renameBus (s, low, "Guitar Bus 2"), String());
            expectEquals (renameBus (s, "Drums", "Drum Bus"), String ("Drum Bus"));
            expect (s.groupNames.count ("Drums") == 0 && groupName (s, "Drums") == "Drums", "back to the usual one");
            expectEquals (renameBus (s, {}, "Rest"), String ("Rest"));
            expect (groupName (s, {}) == "Rest" && busName (s, {}) == "Rest");
            expectEquals (renameBus (s, {}, {}), String ("Unsorted Bus"));
            expect (renameBus (s, "Nonsense", "x").isEmpty() && renameBus (s, "Drums", "???").isEmpty());
            expectEquals (renameBus (s, low, String::repeatedString ("a", 90)), String::repeatedString ("a", 40));
            expectEquals (renameBus (s, low, {}), String ("Bus 2"));
            expectEquals (renameBus (s, rhythm, "Bus 2"), String ("Bus 2 2"));
            expectEquals (renameBus (s, rhythm, "Rhythm"), String ("Rhythm"));
            renameBus (s, rhythm, "Low");
            renameBus (s, low, "Bus 1");
            expectEquals (renameBus (s, rhythm, {}), String ("Bus 1 2"), "its usual name is taken");
            renameBus (s, low, {});
            renameBus (s, rhythm, "Rhythm");
            check (s);

            // Places. Unsorted stays last.
            expect (moveBus (s, "Vocals", "Drums"));
            expectEquals (layout (s), String ("Vocals: Vocal | Drums: Snare | own:1: Kick | Guitars: Guitar | own:2: Bass | -: Zzz"));
            expect (moveBus (s, "Vocals", {}));
            expectEquals (layout (s), String ("Drums: Snare | own:1: Kick | Guitars: Guitar | own:2: Bass | Vocals: Vocal | -: Zzz"));
            const auto before = editsToJson (s);
            expect (! moveBus (s, "Vocals", {}) && ! moveBus (s, "Drums", rhythm) && ! moveBus (s, "Drums", "Drums") && ! moveBus (s, {}, "Drums") && ! moveBus (s, "Nonsense", "Drums"));
            expectEquals (editsToJson (s), before);
            check (s);

            // Removing: the stems go back.
            s.buses[rhythm] = { -3.0f, true, 0.5f };
            s.groupColours[rhythm] = "#123456";
            expect (! removeBus (s, "Drums") && ! removeBus (s, {}) && ! removeBus (s, "own:9"));
            expect (removeBus (s, rhythm) && removeBus (s, low));
            expectEquals (layout (s), String ("Drums: Snare Kick | Bass: Bass | Guitars: Guitar | Vocals: Vocal | -: Zzz"));
            expect (s.buses.count (rhythm) == 0 && s.groupColours.empty() && s.groupNames.empty());
            check (s);
            moveStems (s, { indexOf (s, "Kick") }, "Drums", 0);
            s.groups = s.usualGroups;           // Vocals is behind groups that have no stems now, which nobody can see
            expectEquals (editsToJson (s), asScanned, "as if nothing had happened");
            expectEquals (addBus (s), rhythm, "numbers are used again");
        }

        beginTest ("Where stems can go");
        {
            auto s = scan();
            expect (groupsToChoose (s).size() == s.groups.size() + 1 && groupsToChoose (s)[s.groups.size()].isEmpty());
            const auto keys = addBus (s, "keys");
            expectEquals (groupName (s, keys), String ("keys"), "MixPrep's own Keys has no stems, so the name is free");
            expect (groupsToChoose (s).contains (keys) && ! groupsToChoose (s).contains ("Keys"), "not twice in the list");
            const auto other = addBus (s);
            moveStems (s, { indexOf (s, "Vocal") }, other, -1);
            expectEquals (renameBus (s, keys, "Vocals"), String ("Vocals"));
            expect (removeBus (s, other));
            expect (groupName (s, "Vocals") == "Vocals 2" && groupName (s, keys) == "Vocals", "its stem comes back, and the name is taken");
        }

        beginTest ("Colours");
        {
            auto s = scan();
            const auto a = addBus (s), b = addBus (s);
            expect (colourOfGroup (s, a) != colourOfGroup (s, b) && colourFrom (colourOfGroup (s, a)).isNotEmpty() && usualColourOf ("Drums").isEmpty());
            const auto bass = colourOfGroup (s, "Bass");
            moveBus (s, "Bass", "Drums");
            expectEquals (colourOfGroup (s, "Bass"), bass, "its place doesn't change it");
            s.groupColours[a] = "#112233";
            s.groupColours["Drums"] = "#445566";
            expect (coloursOfGroups (s) == std::map<String, String> { { a, "#112233" }, { b, usualColourOf (b) }, { "Drums", "#445566" } });
            const auto shared = groupColoursToJson (s);
            expect (shared.contains ("Drums") && ! shared.contains ("own:"), "what belongs to this song doesn't go to the others");
            Session other;
            applyGroupColours (other, shared);
            expect (other.groupColours.size() == 1);
            applyGroupColours (s, "{}");
            expect (s.groupColours.size() == 1 && s.groupColours[a] == "#112233");
            setSharedColours (s, other);
            expect (s.groupColours.size() == 2 && s.groupColours[a] == "#112233" && s.groupColours["Drums"] == "#445566");
            Session none;
            setSharedColours (s, none);
            expect (s.groupColours.size() == 1 && s.groupColours.count (a) == 1);
        }

        beginTest ("How the mixer shows them is kept, and isn't a change to the mix");
        {
            auto s = scan();
            const auto asScanned = editsToJson (s), id = exportId (s);
            const auto a = addBus (s, "Rhythm");
            const auto withBus = editsToJson (s);
            s.groupViews[a] = { 60, true };
            s.groupViews["Drums"] = { 120, false };
            s.groupViews[{}] = { 0, true };
            s.groupViews["Bass"] = {};
            expectEquals (editsToJson (s), withBus);
            const auto saved = editsToJson (s, true, true);
            expect (saved != withBus && ! juce::JSON::parse (saved)["view"].hasProperty ("Bass"));
            auto again = scan();
            expect (applyEdits (again, saved) && again.groupViews.size() == 3);
            expect (again.groupViews[a] == GroupView { 60, true } && again.groupViews["Drums"] == GroupView { 120, false } && again.groupViews[{}] == GroupView { 0, true });
            expect (applyEdits (again, asScanned) && again.groupViews.empty() && exportId (again) == id);
            again.groupViews["Drums"] = { 100, true };
            expect (exportId (again) == id);
            for (auto* strange : { "5", "[]", "{\"Drums\":7}", "{\"Drums\":{\"width\":\"x\"}}", "{\"Drums\":{\"width\":1e99}}", "{\"Drums\":{\"width\":-4,\"folded\":3}}", "{\"Nonsense\":{\"width\":90}}" })
            {
                auto root = juce::JSON::parse (asScanned);
                root.getDynamicObject()->setProperty ("view", juce::JSON::parse (strange));
                expect (applyEdits (again, juce::JSON::toString (root)), strange);
                for (auto& [group, view] : again.groupViews)
                    expect (group == "Drums" && (view.width == 0 || (view.width >= narrowestStrip && view.width <= widestStrip)), strange);
            }

            // A bus that takes the place of a removed one starts as wide as usual.
            expect (removeBus (s, a) && addBus (s, "New") == a && s.groupViews.count (a) == 0);

            // With nothing but this it is saved too, and the next time it counts as nothing new.
            const juce::TemporaryFile place;
            const SongMemory memory (place.getFile().getSiblingFile (place.getFile().getFileNameWithoutExtension() + " memory"));
            auto t = scan();
            t.groupViews["Drums"] = { 70, true };
            expect (memory.save (t, false));
            auto later = scan();
            expect (memory.open (later) == SongMemory::Found::nothing && later.groupViews["Drums"] == GroupView { 70, true });
            t.groupViews["Drums"] = {};
            expect (memory.save (t, false));
            later = scan();
            expect (memory.open (later) == SongMemory::Found::nothing && later.groupViews.empty());
            place.getFile().getSiblingFile (place.getFile().getFileNameWithoutExtension() + " memory").deleteRecursively();
        }

        beginTest ("They are kept with the song");
        {
            auto s = scan();
            const auto untouched = editsToJson (s);
            const auto a = addBus (s, "Rhythm", "Drums"), empty = addBus (s, "Later");
            moveStems (s, { indexOf (s, "Kick"), indexOf (s, "Zzz") }, a, -1);
            renameBus (s, "Vocals", "Singers");
            renameBus (s, {}, "Rest");
            moveBus (s, "Vocals", "Drums");
            s.groupColours[a] = "#112233";
            s.buses[a] = { -2.5f, true, -0.25f };
            s.buses["Bass"].pan = 0.5f;
            const auto saved = editsToJson (s);
            auto again = scan();
            expect (applyEdits (again, saved));
            expectEquals (editsToJson (again), saved);
            expectEquals (layout (again), layout (s));
            expect (again.groups == s.groups && again.groupNames == s.groupNames && again.buses == s.buses && again.groupColours == s.groupColours);
            expect (soundOf (again.files[(size_t) indexOf (again, "Kick")]) == "Drums" && groupName (again, empty) == "Later");
            expect (exportId (again) == exportId (s) && exportId (s) != exportId (scan()));
            check (again);

            // Another song in between, and files that somebody has changed by hand.
            expect (applyEdits (again, untouched));
            expect (again.groups == again.usualGroups && again.groupNames.empty() && again.groupColours.empty(), "nothing is left of it");
            check (again);
            expect (! applyEdits (s, "{\"groups\":[{\"id\":\"own:5\"}],\"stems\":[{\"file\":\"Not there.wav\"}]}"));
            expectEquals (editsToJson (s), saved, "edits of another song change nothing");
            for (auto* strange : { "[]", "[5]", "\"x\"", "{}", "[{\"id\":\"Nonsense\"},{\"id\":\"own:1\"},{\"id\":\"own:1\"},{\"name\":\"a:b\"}]", "[{\"id\":\"own:12345678901\"},{\"id\":\"Drums\",\"name\":7,\"colour\":\"red\"}]",
                                   "[{\"id\":\"own:2\",\"colour\":\"red\",\"name\":\"/\"},{\"id\":\"own:3\",\"name\":\"\"}]" })
            {
                auto t = scan();
                expect (applyEdits (t, "{\"groups\":" + String (strange) + ",\"stems\":[{\"file\":\"Kick.wav\",\"group\":\"own:1\",\"kind\":\"Nonsense\"}]}"), strange);
                expect (t.files.size() == s.files.size());
                expect (soundOf (t.files[(size_t) indexOf (t, "Kick")]) != "Nonsense", strange);
                check (t);
            }
        }

        beginTest ("Anything in any order");
        for (int round = 0; round < 40; ++round)
        {
            static Session start = scan();
            auto s = round == 0 ? (start = scan()) : start;
            for (int step = 0; step < 60; ++step)
            {
                const auto shown = shownGroups (s);
                const auto any = [&] { return shown[random.nextInt (shown.size())]; };
                static const juce::StringArray names { "Kit", "kit", "Drums", "Drum Bus", "Low", "", "///", "Unsorted", "Bus 1", "Vocals" };
                switch (random.nextInt (6))
                {
                    case 0:  addBus (s, names[random.nextInt (names.size())], any()); break;
                    case 1:  renameBus (s, any(), names[random.nextInt (names.size())]); break;
                    case 2:  moveBus (s, any(), any()); break;
                    case 3:  removeBus (s, any()); break;
                    case 4:  moveStems (s, { random.nextInt (7), random.nextInt (7) }, any(), random.nextBool() ? -1 : random.nextInt (7)); break;
                    default: moveStems (s, { random.nextInt (7) }, s.usualGroups[random.nextInt (s.usualGroups.size())], -1); break;
                }
                int stems = 0;
                for (auto& f : s.files)
                    stems += f.audio.readable;
                expect (stems == 6 && s.files.size() == 7, "no stem gets lost");
            }
            juce::StringArray groups (s.groups);
            groups.removeDuplicates (false);
            expect (groups.size() == s.groups.size());
            const auto saved = editsToJson (s);
            auto again = start;
            expect (applyEdits (again, saved));
            expectEquals (editsToJson (again), saved);
            expectEquals (layout (again), layout (s));
            for (auto& g : shownGroups (s))
                if (removeBus (again, g))
                    check (again);
            expect (std::none_of (again.files.begin(), again.files.end(), [] (auto& f) { return isOwnGroup (f.name.group); }));
        }

        beginTest ("The song files, the folders and the mix sheet");
        {
            auto s = scan();
            const auto a = addBus (s, "Rhythm & <Low>", "Drums"), empty = addBus (s, "Later...", a);
            moveStems (s, { indexOf (s, "Kick"), indexOf (s, "Bass") }, a, -1);
            renameBus (s, "Vocals", "Singers");
            moveBus (s, "Vocals", "Drums");
            s.buses[a] = { -6.0f, false, -0.5f };
            s.buses[empty] = { 1.0f, true };
            s.groupColours[a] = "#112233";
            expectEquals (groupName (s, a), String ("Rhythm & Low"));
            ExportOptions options;
            options.songFile = options.mixSheet = true;
            auto r = exportSession (s, out, options);
            expect (r.succeeded() && r.songFile.existsAsFile(), r.error + r.songFileError);
            juce::ZipFile zip (r.songFile);
            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (*zip.getEntry ("project.xml")));
            const auto xml = juce::parseXML (in->readEntireStreamAsString());
            juce::StringArray all, ids;
            String master;
            for (auto* t : xml->getChildByName ("Structure")->getChildWithTagNameIterator ("Track"))
                if (t->getStringAttribute ("contentType") != "tracks")
                    master = t->getChildByName ("Channel")->getStringAttribute ("id");
            for (auto* t : xml->getChildByName ("Structure")->getChildWithTagNameIterator ("Track"))
                if (t->getStringAttribute ("contentType") == "tracks")
                {
                    const auto* bus = t->getChildByName ("Channel");
                    const auto value = [] (const juce::XmlElement* c, const char* what) { return c->getChildByName (what)->getStringAttribute ("value"); };
                    juce::StringArray line { t->getStringAttribute ("name"), bus->getStringAttribute ("name"), t->getStringAttribute ("color"), String (value (bus, "Volume").getDoubleValue(), 2), String (value (bus, "Pan").getDoubleValue(), 2), value (bus, "Mute") };
                    expect (bus->getStringAttribute ("destination") == master);
                    for (auto* stem : t->getChildWithTagNameIterator ("Track"))
                    {
                        line.add (stem->getStringAttribute ("name"));
                        expect (stem->getChildByName ("Channel")->getStringAttribute ("destination") == bus->getStringAttribute ("id"));
                    }
                    all.add (line.joinIntoString (" "));
                }
            const auto usual = [&] (const char* g) { return colourOfGroup (s, g); };
            expectEquals (all.joinIntoString ("\n"), "Singers Singers " + usual ("Vocals") + " 1.00 0.50 false Vocal\n"
                                                     "Drums Drum Bus " + usual ("Drums") + " 1.00 0.50 false Snare\n"
                                                     "Rhythm & Low Rhythm & Low #112233 0.50 0.25 false Kick Bass\n"
                                                     "Later... Later... " + usualColourOf (empty) + " 1.12 0.50 true\n"
                                                     "Guitars Guitar Bus " + usual ("Guitars") + " 1.00 0.50 false Guitar\n"
                                                     "Unsorted Unsorted Bus " + usual ("") + " 1.00 0.50 false Zzz");
            juce::StringArray folders;
            for (auto& f : out.findChildFiles (File::findDirectories, false))
                folders.add (f.getFileName());
            folders.sort (false);
            expectEquals (folders.joinIntoString (", "), String ("01 Singers, 02 Drums, 03 Rhythm & Low, 04 Guitars, 05 Unsorted"), "a folder on the drive needs stems");
            const auto sheet = out.findChildFiles (File::findFiles, false, "*ix sheet*.txt");
            expect (sheet.size() == 1);
            if (! sheet.isEmpty())
            {
                const auto lines = juce::StringArray::fromLines (sheet[0].loadFileAsString());
                const auto line = [&] (const String& start) { for (auto& l : lines) if (l.trim().startsWith (start)) return l; return String(); };
                expect (line ("Rhythm & Low").contains (panText (-0.5f)) && line ("Rhythm & Low").contains ("6.0"), line ("Rhythm & Low"));
                expect (line ("Singers").isNotEmpty() && line ("Vocal Bus").isEmpty());
            }

            // Reaper
            options.songFile = false;
            options.reaperFile = true;
            r = exportSession (s, out, options);
            expect (r.succeeded() && r.songFile.existsAsFile(), r.songFileError);
            juce::StringArray tracks;
            int open = 0;
            for (auto& l : juce::StringArray::fromLines (r.songFile.loadFileAsString()))
            {
                const auto words = juce::StringArray::fromTokens (l.trim(), " ", "\"");
                if (l.startsWith ("    NAME "))
                    tracks.add (l.fromFirstOccurrenceOf ("NAME ", false, false).unquoted());
                else if (l.startsWith ("    VOLPAN "))
                    tracks.getReference (tracks.size() - 1) << " " << String (words[1].getDoubleValue(), 2) << " " << String (words[2].getDoubleValue(), 2);
                else if (l.startsWith ("    MUTESOLO 1"))
                    tracks.getReference (tracks.size() - 1) << " muted";
                else if (l.startsWith ("    ISBUS "))
                {
                    open += words[2].getIntValue();
                    tracks.getReference (tracks.size() - 1) << (open > 0 && words[1] == "1" ? " {" : open == 0 && words[1] == "2" ? " }" : "");
                    expect (open == 0 || open == 1);
                }
            }
            expectEquals (tracks.joinIntoString (", "), String ("Singers 1.00 0.00 {, Vocal 1.00 0.00 }, Drums 1.00 0.00 {, Snare 1.00 0.00 }, Rhythm & Low 0.50 -0.50 {, Kick 1.00 0.00, Bass 1.00 0.00 }, "
                                                                "Later... 1.12 0.00 muted, Guitars 1.00 0.00 {, Guitar 1.00 0.00 }, Unsorted 1.00 0.00 {, Zzz 1.00 0.00 }"));
        }

        beginTest ("The pan of a bus, heard and exported");
        {
            auto s = scan();
            const auto a = addBus (s, "Rhythm");
            moveStems (s, { indexOf (s, "Kick"), indexOf (s, "Guitar") }, a, -1);
            s.buses[a] = { -3.0f, false, 0.4f };
            s.buses["Bass"].pan = -1.0f;
            find (s, "Kick.wav").mix.pan = -0.3f;
            find (s, "Gtr.wav").mix.width = 1.4f;
            const auto gains = gainsOf (s.buses[a]);
            expectWithinAbsoluteError (gains.left, 0.6f * faderGain (-3.0f), 1.0e-6f);
            expectWithinAbsoluteError (gains.right, faderGain (-3.0f), 1.0e-6f);
            expect (gainsOf (BusSettings { 0, true, 0.4f }).right <= 0 && juce::exactlyEqual (gainsOf (BusSettings()).left, 1.0f));

            ExportOptions options;
            options.printMix = true;
            const auto r = exportSession (s, out, options);
            expect (r.succeeded() && r.printedMix, r.error);
            juce::AudioBuffer<float> sum (2, 24000);
            sum.clear();
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            for (auto& f : r.files)
            {
                std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (out.getChildFile (f.fileName)));
                expect (reader != nullptr);
                juce::AudioBuffer<float> b ((int) reader->numChannels, 24000);
                reader->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, 24000);
                for (int ch = 0; ch < 2; ++ch)
                    sum.addFrom (ch, 0, b, juce::jmin (ch, b.getNumChannels() - 1), 0, 24000);
            }

            SongMixer mixer;
            mixer.prepareToPlay (512, 48000);
            const auto send = [&]
            {
                std::vector<SongMixer::Stem> playing;
                std::vector<SongMixer::BusGain> buses ((size_t) numPlayerBuses (s));
                for (auto& [group, bus] : s.buses)
                    buses[(size_t) playerBus (s, group)] = { gainsOf (bus).left, gainsOf (bus).right };
                for (auto& f : s.files)
                    if (f.audio.readable)
                    {
                        const auto g = gainsOf (f);
                        playing.push_back ({ f.file, f.audio.seconds(), true, g.left, g.right, playerBus (s, f.name.group), g.leftFromRight, g.rightFromLeft });
                    }
                mixer.setBuses (buses, 0.125f);         // or it would turn itself down
                mixer.setStems (playing);
            };
            send();
            mixer.start();
            juce::AudioBuffer<float> block (2, 480);
            float worst = 0, most = 0;
            for (int pos = 0; pos + 480 <= 24000; pos += 480)
            {
                if (pos == 9600)                    // while it plays: nothing may jump
                {
                    expect (addBus (s, "New", s.groups[0]).isNotEmpty());
                    send();
                }
                if (pos == 14400)
                {
                    const auto last = shownGroups (s);
                    expect (moveBus (s, last[last.size() - 2], last[0]));
                    send();
                }
                nextBlock (mixer, block);
                for (int ch = 0; ch < 2 && pos >= 4800; ++ch)       // it fades in
                    for (int i = 0; i < 480; ++i)
                    {
                        worst = juce::jmax (worst, std::abs (block.getSample (ch, i) - sum.getSample (ch, pos + i) / 8));
                        most = juce::jmax (most, std::abs (block.getSample (ch, i)));
                    }
            }
            expect (worst < 1.0e-5f && most > 0.01f, String (worst, 7) + " of " + String (most, 3));
        }

        beginTest ("What a stem sounds like doesn't depend on its bus");
        {
            auto s = scan();
            juce::StringArray before, after;
            for (auto& f : s.files)
                before.add (f.relativePath + " " + instrumentOf (f, Genre::pop).id);
            const auto a = addBus (s, "All");
            std::vector<int> all;
            for (int i = 0; i < (int) s.files.size(); ++i)
                all.push_back (i);
            moveStems (s, all, a, -1);
            expectEquals (layout (s), String ("own:1: Kick Snare Bass Guitar Vocal Zzz"));
            for (auto& f : s.files)
                after.add (f.relativePath + " " + instrumentOf (f, Genre::pop).id);
            before.sort (false);
            after.sort (false);
            expectEquals (after.joinIntoString (", "), before.joinIntoString (", "));
        }
        out.deleteRecursively();
        dir.deleteRecursively();
    }
};

//==============================================================================
/** Cutting the silence out: finding it, hearing it, keeping it and exporting it. */
struct CutTests final : ScanTests
{
    CutTests() : ScanTests ("Cutting") {}

    static constexpr int rate = 48000, seconds = 12;

    static String text (const Parts& parts)
    {
        juce::StringArray all;
        for (auto& p : parts)
            all.add (String (p.getStart(), 2) + "-" + String (p.getEnd(), 2));
        return all.joinIntoString (" ");
    }
    static juce::AudioBuffer<float> values (const File& f)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
        juce::AudioBuffer<float> b;
        if (reader != nullptr)
        {
            b.setSize ((int) reader->numChannels, (int) reader->lengthInSamples);
            reader->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples());
        }
        return b;
    }

    void runTest() override
    {
        findTheParts();
        anyRecording();
        keepThem();
        playThem();
        exportThem();
        dir.deleteRecursively();
    }

    void findTheParts()
    {
        const auto partsOf = [this] (const Signal& signal, CutSettings settings = {}, int channels = 1, double sampleRate = rate, std::optional<float> below = {})
        {
            fresh();
            write ("Stem.wav", channels, (int) (seconds * sampleRate), signal, sampleRate);
            auto s = scan();
            s.cutting = settings;
            cutSilence (s);
            if (below)
            {
                s.files[0].cut = { true, *below, true };
                updateParts (s);
            }
            return text (s.files[0].parts);
        };

        beginTest ("Finding the parts with sound");
        expectEquals (partsOf (playedOverNoise (0.0005f)), String ("2.90-5.30 7.90-9.30"));
        expectEquals (partsOf (playedOverNoise (0.0f)), String ("2.90-5.30 7.90-9.30"));
        expectEquals (partsOf (playedOverNoise (0.0005f), { 2.5, 0.25, 0.0 }), String ("2.75-5.00 7.75-9.00"));
        expectEquals (partsOf ([base = playedOverNoise (0.0005f)] (int c, int i) { return c == 0 ? 0.0f : base (c, i); }, {}, 2), String ("2.90-5.30 7.90-9.30"));
        expectEquals (partsOf ([base = playedOverNoise (0.0005f)] (int c, int i) { return 0.3f + 0.5f * base (c, i); }), String ("2.90-5.30 7.90-9.30"), "an offset is no sound");
        for (auto r : { 22050.0, 44100.0, 96000.0 })
            expectEquals (partsOf ([base = playedOverNoise (0.0005f), r] (int c, int i) { return base (c, (int) std::floor (i * (rate / r))); }, {}, 1, r), String ("2.90-5.30 7.90-9.30"), String (r));

        beginTest ("Pauses that are shorter stay in");
        expectEquals (partsOf (playedOverNoise (0.0005f), { 4.0, 0.1, 0.3 }), String());
        expectEquals (partsOf ([] (int, int i) { return i < rate * 5 || (i > rate * 6 && i < rate * 10) ? 0.4f * std::sin ((float) i * 0.03f) : 0.0f; }), String ("0.00-10.30"));
        expectEquals (partsOf ([] (int, int i) { return i < rate * 5 || (i > rate * 6 && i < rate * 10) ? 0.4f * std::sin ((float) i * 0.03f) : 0.0f; }, { 0.5, 0.1, 0.3 }), String ("0.00-5.30 5.90-10.30"));
        expectEquals (partsOf ([] (int, int i) { return i < rate * 5 || (i > rate * 6 && i < rate * 10) ? 0.4f * std::sin ((float) i * 0.03f) : 0.0f; }, { 0.5, 0.4, 0.7 }), String ("0.00-10.70"), "no room for a cut");

        beginTest ("Quiet sound is kept");
        expectEquals (partsOf ([base = playedOverNoise (0.0005f)] (int c, int i)
        {
            return base (c, i) + (i >= rate * 10.2 && i < rate * 10.4 ? 0.004f * std::sin ((float) i * 0.05f) : 0.0f);
        }, { 1.0, 0.1, 0.3 }), String ("2.90-5.30 7.90-9.30 10.10-10.70"));
        {
            fresh();
            write ("Tail.wav", 1, rate * seconds, playedOverNoise (0.0002f, 0.5f));
            auto s = scan();
            cutSilence (s);
            expect (s.files[0].parts.size() == 2 && s.files[0].parts[0].getEnd() > 6.1 && s.files[0].parts[0].getEnd() < 6.8, text (s.files[0].parts));
        }

        beginTest ("Nothing to cut");
        expectEquals (partsOf (sine (200, 0.3)), String());
        expectEquals (partsOf (sine (200, 0.003)), String(), "quiet from start to end");
        expectEquals (partsOf ([] (int, int i) { return (i < rate * 6 ? 0.008f : 0.8f) * std::sin ((float) i * 0.03f); }), String(), "a quiet verse");
        expectEquals (partsOf (playedOverNoise (0.02f)), String(), "loud noise may be bleed");
        expectEquals (partsOf (playedOverNoise (0.02f), {}, 1, rate, -30.0f), String ("2.90-5.30 7.90-9.30"), "but the user can say it isn't");
        expectEquals (partsOf (sine (200, 0.003), {}, 1, rate, -20.0f), String(), "never cut away completely");
        fresh();
        write ("Silent.wav", 1, rate, [] (int, int) { return 0.0f; });
        write ("Gtr.wav", 1, rate * seconds, playedOverNoise (0.0005f));
        write ("Vox.wav", 1, rate * seconds, playedOverNoise (0.0005f));
        dir.getChildFile ("Broken.wav").replaceWithText ("nope");
        auto s = scan();
        expect (! isAnyCut (s) && countCuts (s).stems == 0);
        cutSilence (s);
        expect (! find (s, "Silent.wav").cut.on && ! find (s, "Broken.wav").cut.on && find (s, "Gtr.wav").cut.on);
        auto count = countCuts (s);
        expect (isAnyCut (s) && count.stems == 2 && count.clips == 4);
        expectWithinAbsoluteError (count.seconds, 2 * (seconds - 3.8), 0.001);
        auto one = scan();
        for (int i = 0; i < (int) one.files.size(); ++i)
            if (one.files[(size_t) i].relativePath == "Vox.wav")
                cutSilence (one, { i });
        count = countCuts (one);
        expect (count.stems == 1 && count.clips == 2 && ! find (one, "Gtr.wav").cut.on);
        find (one, "Vox.wav").cut = { true, -33.0f, true };
        cutSilence (one);
        expect (juce::exactlyEqual (find (one, "Vox.wav").cut.below, -33.0f) && countCuts (one).stems == 2, "a level that the user chose stays");
    }

    /** Whatever the recording is like, no sound is lost, and every long pause goes. */
    void anyRecording()
    {
        beginTest ("No sound is ever cut away");
        juce::Random r (11);
        for (int round = 0; round < 400; ++round)
        {
            AudioFacts audio;
            audio.readable = true;
            audio.sampleRate = 44100;
            const auto count = 1 + r.nextInt (3000);
            audio.lengthInSamples = count * 441 - r.nextInt (441);
            auto levels = std::make_shared<std::vector<juce::uint8>> ((size_t) count);
            const auto quiet = (juce::uint8) r.nextInt (100), loud = (juce::uint8) (150 + r.nextInt (100));
            for (int i = 0; i < count;)
            {
                const bool on = r.nextBool();
                for (auto n = 1 + r.nextInt (r.nextBool() ? 20 : 500); n > 0 && i < count; --n, ++i)
                    (*levels)[(size_t) i] = on ? loud : quiet;
            }
            audio.activity = levels;
            const auto below = AudioFacts::levelOf (120);
            const CutSettings settings { 0.2 + r.nextDouble() * 3, r.nextDouble(), r.nextDouble() * 3 };
            const auto parts = findParts (audio, below, settings);

            const auto length = audio.seconds();
            double last = -1;
            bool inOrder = true;
            for (auto& p : parts)
            {
                inOrder &= p.getStart() >= 0 && p.getStart() > last && p.getLength() > 0 && p.getEnd() <= length;
                last = p.getEnd();
            }
            expect (inOrder);
            const auto isKept = [&] (double from, double to)
            {
                return parts.empty() || std::any_of (parts.begin(), parts.end(), [&] (auto& p) { return p.getStart() <= juce::jmax (0.0, from) + 0.0006 && p.getEnd() >= juce::jmin (length, to) - 0.0006; });
            };
            bool allKept = true, allCut = true;
            int longPauses = 0;
            for (int i = 0; i < count;)
            {
                auto end = i;
                while (end < count && (*levels)[(size_t) end] == (*levels)[(size_t) i])
                    ++end;
                const auto from = i * 0.01, to = end * 0.01;
                if ((*levels)[(size_t) i] == loud)
                    allKept &= isKept (from - settings.before, to + settings.after);
                else if (to - from > settings.pause + 0.011 && to - from > settings.before + settings.after + 0.07)
                {
                    ++longPauses;
                    allCut &= ! isKept (from, to);
                }
                i = end;
            }
            expect (allKept, "sound was cut");
            expect (parts.empty() ? longPauses == 0 || std::count (levels->begin(), levels->end(), loud) == 0 : allCut, "a pause was left");
        }
    }

    void keepThem()
    {
        beginTest ("Cuts are kept with the song");
        fresh();
        write ("Gtr.wav", 1, rate * seconds, playedOverNoise (0.0005f));
        write ("Vox.wav", 1, rate * seconds, playedOverNoise (0.0005f));
        write ("Bass.wav", 1, rate * seconds, playedOverNoise (0.0005f));
        auto s = scan();
        const auto whole = editsToJson (s);
        expect (! whole.contains ("cut"));
        s.cutting = { 2.0, 0.2, 0.5 };
        cutSilence (s);
        find (s, "Vox.wav").cut.below = -30;
        find (s, "Vox.wav").cut.own = true;
        find (s, "Bass.wav").cut.on = false;
        updateParts (s);
        const auto automatic = find (s, "Gtr.wav").cut.below;
        const auto edits = editsToJson (s);
        expect (edits != whole && editsToJson (s, false) == edits);

        auto again = scan();
        expect (applyEdits (again, edits));
        expect (again.cutting == s.cutting && editsToJson (again) == edits);
        expectEquals (text (find (again, "Gtr.wav").parts), String ("2.80-5.50 7.80-9.50"));
        expect (find (again, "Bass.wav").parts.empty() && juce::exactlyEqual (find (again, "Vox.wav").cut.below, -30.0f));
        expect (applyEdits (again, whole) && ! isAnyCut (again) && find (again, "Gtr.wav").parts.empty() && again.cutting == CutSettings());

        // A stem that was exported again has its own noise, but what the user chose stays.
        write ("Gtr.wav", 1, rate * seconds, playedOverNoise (0.0025f));
        write ("Vox.wav", 1, rate * seconds, [base = playedOverNoise (0.0025f)] (int c, int i) { return base (c, i + rate); });
        again = scan();
        expect (applyEdits (again, edits));
        expect (find (again, "Gtr.wav").cut.below > automatic + 5, String (find (again, "Gtr.wav").cut.below));
        expectEquals (text (find (again, "Gtr.wav").parts), String ("2.80-5.50 7.80-9.50"));
        expect (juce::exactlyEqual (find (again, "Vox.wav").cut.below, -30.0f));
        expectEquals (text (find (again, "Vox.wav").parts), String ("1.80-4.50 6.80-8.50"));

        for (auto* odd : { "{\"stems\":[{\"file\":\"Gtr.wav\",\"cut\":{\"below\":\"x\",\"own\":true}}],\"cutting\":{\"pause\":-5,\"before\":99,\"after\":\"y\"}}",
                           "{\"stems\":[{\"file\":\"Gtr.wav\",\"cut\":[1]}],\"cutting\":3}" })
        {
            again = scan();
            applyEdits (again, odd);
            const auto& c = again.cutting;
            const auto below = find (again, "Gtr.wav").cut.below;
            expect (c.pause >= shortestPause && c.pause <= longestPause && c.before >= 0 && c.before <= mostBefore && c.after >= 0 && c.after <= mostAfter
                    && below >= lowestSilence && below <= highestSilence, odd);
        }
    }

    void playThem()
    {
        beginTest ("The cuts are heard");
        fresh();
        const auto value = [] (int stem, juce::int64 i) { return 0.05f + (float) ((i * (7919 + 104 * stem) + 31 * stem) % 20011) / 20011.0f * 0.2f; };
        constexpr int length = rate * 6;
        for (int k = 0; k < 2; ++k)
            write ("Stem " + String (k) + ".wav", 1, length, [&] (int, int i) { return value (k, i); }, rate, 32);
        const Parts parts { { 0.5, 1.25 }, { 2.0, 3.0 } };
        SongMixer mixer;
        mixer.prepareToPlay (512, rate);
        const auto set = [&] (const Parts& p, bool gaps)
        {
            mixer.setStems ({ { dir.getChildFile ("Stem 0.wav"), 6.0, true, 1, 1, 0, 0, 0, false, p, gaps }, { dir.getChildFile ("Stem 1.wav"), 6.0, true } });
        };
        juce::AudioBuffer<float> block (2, 512);
        /** How much of the first stem is heard, from 0 to 1. The second one is always there. */
        const auto play = [&] (int blocks, const std::function<void (juce::int64 place, float gain)>& check)
        {
            for (int done = 0, tries = 0; done < blocks && tries < 20000; ++tries)
            {
                const auto place = (juce::int64) std::llround (mixer.getPosition() * rate);
                nextBlock (mixer, block);
                if ((juce::int64) std::llround (mixer.getPosition() * rate) == place)
                {
                    juce::Thread::sleep (1);
                    continue;
                }
                ++done;
                for (int i = 0; i < 512 && place + i < length; ++i)
                    check (place + i, (block.getSample (0, i) - value (1, place + i)) / value (0, place + i));
            }
        };
        const auto inPart = [&] (juce::int64 place, int room)
        {
            return std::any_of (parts.begin(), parts.end(), [&] (auto& p) { return place >= (juce::int64) (p.getStart() * rate) - room && place < (juce::int64) (p.getEnd() * rate) + room; });
        };
        constexpr int fade = 256 + 64;
        for (bool gaps : { false, true })
        {
            set (parts, gaps);
            mixer.setPosition (0);
            mixer.start();
            int wrong = 0, whole = 0, silent = 0;
            float last = -1, steepest = 0;
            play (rate * 4 / 512, [&] (juce::int64 place, float gain)
            {
                if (place < 512)
                    return;             // everything fades in there
                if (last >= 0)
                    steepest = juce::jmax (steepest, std::abs (gain - last));
                last = gain;
                const bool cut = ! inPart (place, fade), kept = inPart (place, 0);
                whole += gain > 0.999f;
                silent += gain < 0.001f;
                if (kept || cut)
                    wrong += std::abs (gain - (kept != gaps ? 1.0f : 0.0f)) > 0.0002f;
                else
                    wrong += gain < -0.0002f || gain > 1.0002f;     // a fade, so every part is complete
            });
            expectEquals (wrong, 0);
            expect (whole > rate && silent > rate);
            expect (steepest < 0.006f, "a click: " + String (steepest));
            mixer.stop();
        }

        // Around the loop, which starts inside a part and ends in a gap, and back to the whole stem.
        set (parts, false);
        mixer.setLoop (1.0, 1.8, true);
        mixer.setPosition (1.0);
        mixer.start();
        int wrong = 0, rounds = 0;
        juce::int64 last = 0;
        play (rate * 4 / 512, [&] (juce::int64 place, float gain)
        {
            const auto loopEnd = (juce::int64) (1.8 * rate);
            if (place >= loopEnd)
                return;             // this block goes over the end
            rounds += place < last;
            last = place;
            const auto start = (juce::int64) rate;
            if (place > start + 1024 && place < loopEnd - 512)
                wrong += inPart (place, 0) ? std::abs (gain - 1.0f) > 0.0002f : ! inPart (place, fade) && std::abs (gain) > 0.0002f;
        });
        expect (rounds >= 3);
        expectEquals (wrong, 0);
        mixer.setLoop (0, 0, false);
        set ({}, false);
        mixer.setPosition (3.5);
        wrong = 0;
        int samples = 0;
        play (60, [&] (juce::int64 place, float gain)
        {
            if (++samples > 2048 && place < length - 512)
                wrong += std::abs (gain - 1.0f) > 0.0002f;
        });
        expect (samples > 20000);
        expectEquals (wrong, 0);
        mixer.stop();
    }

    void exportThem()
    {
        beginTest ("Cut stems in a song file");
        fresh();
        juce::TemporaryFile outTemp;
        const auto out = outTemp.getFile();
        write ("Kick.wav", 1, rate * seconds, playedOverNoise (0.0005f));
        write ("Gtr.wav", 2, rate * seconds, playedOverNoise (0.0005f));
        write ("Bass.wav", 1, rate * seconds, sine (70, 0.2));
        write ("Vox.wav", 1, rate * seconds, playedOverNoise (0.0f));
        auto s = scan();
        cutSilence (s);
        const auto clipsIn = [] (const File& songFile)
        {
            std::map<String, String> clips;
            juce::ZipFile zip (songFile);
            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (*zip.getEntry ("project.xml")));
            const auto xml = juce::parseXML (in->readEntireStreamAsString());
            std::map<String, String> tracks;
            for (auto* folder : xml->getChildByName ("Structure")->getChildWithTagNameIterator ("Track"))
                for (auto* t : folder->getChildWithTagNameIterator ("Track"))
                    tracks[t->getStringAttribute ("id")] = t->getStringAttribute ("name");
            const std::function<void (const juce::XmlElement&)> look = [&] (const juce::XmlElement& e)
            {
                if (e.hasTagName ("Lanes") && tracks.count (e.getStringAttribute ("track")) > 0)
                {
                    auto& t = clips[tracks[e.getStringAttribute ("track")]];
                    for (auto* c : e.getChildByName ("Clips")->getChildWithTagNameIterator ("Clip"))
                    {
                        const auto* audio = c->getFirstChildElement();
                        const auto time = c->getDoubleAttribute ("time");
                        t << (t.isEmpty() ? "" : " ") << String (time, 2) << "-" << String (time + c->getDoubleAttribute ("duration"), 2);
                        if (! juce::approximatelyEqual (time, c->getDoubleAttribute ("playStart")) || c->getStringAttribute ("contentTimeUnit") != "seconds"
                            || ! audio->hasTagName ("Audio") || ! juce::approximatelyEqual (audio->getDoubleAttribute ("duration"), (double) seconds))
                            t << " wrong";
                    }
                }
                for (auto* child : e.getChildIterator())
                    look (*child);
            };
            look (*xml->getChildByName ("Arrangement"));
            return clips;
        };
        const String cut ("2.90-5.30 7.90-9.30"), uncut ("0.00-12.00");
        ExportOptions options;
        options.songFile = options.cuts = options.roughMix = true;
        auto r = exportSession (s, out, options);
        expect (r.succeeded(), r.error + r.songFileError + r.roughMixError);
        auto clips = clipsIn (r.songFile);
        expect (clips.size() == 4 && clips["Kick"] == cut && clips["Guitar"] == cut && clips["Vocal"] == cut && clips["Bass"] == uncut,
                clips["Kick"] + ", " + clips["Guitar"] + ", " + clips["Vocal"] + ", " + clips["Bass"]);
        for (auto& f : r.files)
            expect (f.isExactCopy() && f.stem->file.hasIdenticalContentTo (out.getChildFile (f.fileName)), f.fileName);
        const auto report = out.getChildFile ("MixPrep report.txt").loadFileAsString();
        expect (report.contains ("In the song file: 2 clips, at 0:02.9-0:05.3, 0:07.9-0:09.3. This file is still whole"), report);

        // The rough mix sounds like the song, without the noise between the parts.
        const auto rough = values (r.roughMix);
        expectEquals (rough.getNumSamples(), rate * seconds);
        const auto isOnlyBass = [&] (double from, double to)
        {
            // Bass alone is a clean tone, so every sample follows from the two before it.
            const auto k = 2.0 * std::cos (juce::MathConstants<double>::twoPi * 70 / rate);
            double most = 0;
            for (int i = (int) (from * rate); i < (int) (to * rate); ++i)
                most = juce::jmax (most, std::abs (rough.getSample (0, i) - k * rough.getSample (0, i - 1) + rough.getSample (0, i - 2)));
            return most < 2.0e-5;
        };
        expect (isOnlyBass (0.1, 2.8) && isOnlyBass (5.4, 7.8) && isOnlyBass (9.4, 11.9));
        expect (! isOnlyBass (3.5, 4.0) && rough.getMagnitude (0, rate * 3, rate) > 0.4f);

        // Without the wish for it, or without cuts, nothing changes.
        options.cuts = false;
        r = exportSession (s, out, options);
        clips = clipsIn (r.songFile);
        expect (r.succeeded() && clips["Kick"] == uncut && clips["Guitar"] == uncut);

        beginTest ("Cut stems in a Reaper song");
        ExportOptions reaper;
        reaper.reaperFile = reaper.cuts = true;
        r = exportSession (s, out, reaper);
        expect (r.succeeded(), r.songFileError);
        {
            juce::StringArray items;
            String now;
            for (auto& l : juce::StringArray::fromLines (r.songFile.loadFileAsString()))
            {
                const auto word = l.trim().upToFirstOccurrenceOf (" ", false, false);
                const auto number = String (l.trim().fromFirstOccurrenceOf (" ", false, false).getDoubleValue(), 2);
                if (word == "POSITION")     now = number;
                if (word == "LENGTH")       now << "+" << number;
                if (word == "SOFFS")        now << "@" << number;
                if (word == "FILE")         items.add (now);
            }
            const String two ("2.90+2.40@2.90 7.90+1.40@7.90");
            expectEquals (items.joinIntoString (" "), two + " 0.00+12.00@0.00 " + two + " " + two);
        }

        beginTest ("Cut stems without a song file are silent between the parts");
        for (bool printed : { false, true })
        {
            find (s, "Kick.wav").mix.fader = printed ? -6.0f : 0.0f;
            ExportOptions stems;
            stems.cuts = true;
            stems.printMix = printed;
            r = exportSession (s, out, stems);
            expect (r.succeeded(), r.error);
            for (auto& f : r.files)
            {
                const auto before = values (f.stem->file), after = values (out.getChildFile (f.fileName));
                expectEquals (after.getNumSamples(), before.getNumSamples());
                const auto name = f.stem->relativePath;
                const auto gain = printed && name == "Kick.wav" ? juce::Decibels::decibelsToGain (-6.0f) : 1.0f;
                if (name == "Bass.wav" || name == "Vox.wav")
                    expect (f.muted.empty() && (printed || f.isExactCopy()), name);
                else
                {
                    expect (f.muted.size() == 3 && f.parts.empty(), name);
                    int wrong = 0;
                    for (auto& p : f.stem->parts)
                        for (int i = (int) std::ceil (p.getStart() * rate); i < (int) (p.getEnd() * rate); ++i)
                            wrong += std::abs (after.getSample (0, i) - before.getSample (0, i) * gain) > 1.0e-6f;
                    expectEquals (wrong, 0);
                    for (auto& gap : Parts { { 0.0, 2.8 }, { 5.4, 7.8 }, { 9.4, 12.0 } })
                        expectEquals (after.getMagnitude ((int) (gap.getStart() * rate), (int) (gap.getLength() * rate)), 0.0f);
                }
            }
        }
        expect (out.getChildFile ("MixPrep report.txt").loadFileAsString().contains ("between the parts"));
        out.deleteRecursively();
    }
};

struct SongTests : juce::UnitTest
{
    SongTests() : UnitTest ("Songs") {}

    const File temp = File::getSpecialLocation (File::tempDirectory).getChildFile ("mixprep songs " + String::toHexString (juce::Random::getSystemRandom().nextInt64()));
    const NamingRules rules = NamingRules::builtIn();
    using Found = SongMemory::Found;
    using Files = std::vector<std::pair<const char*, float>>;       // a different level makes different audio

    static void write (const File& file, float level, int seconds = 1)
    {
        file.getParentDirectory().createDirectory();
        file.deleteFile();
        juce::AudioBuffer<float> audio (1, 8000 * seconds);
        for (int i = 0; i < audio.getNumSamples(); ++i)
            audio.setSample (0, i, level * std::sin ((float) i * 0.1f));
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (8000).withNumChannels (1).withBitsPerSample (16))
            ->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }

    File song (const String& name, const Files& files) const
    {
        const auto folder = temp.getChildFile (name);
        for (auto& [file, level] : files)
            write (folder.getChildFile (file), level);
        return folder;
    }

    /** Opens it, changes a name and the mix, and keeps that. */
    void prepare (const SongMemory& memory, const File& folder, const String& name)
    {
        auto s = scanFolder (folder, rules);
        memory.open (s);
        expectEquals (renameStem (s, 0, name), name);
        s.files[0].mix.fader = -6;
        s.mainFader = -1;
        expect (memory.save (s, true));
    }

    Session open (const SongMemory& memory, const File& folder, Found expected, const File& was = {})
    {
        auto s = scanFolder (folder, rules);
        const auto found = memory.open (s, was);
        expect (found == expected, folder.getFileName() + ": " + String ((int) found) + " instead of " + String ((int) expected));
        return s;
    }

    bool has (const SongMemory& memory, const File& folder) const
    {
        const auto songs = memory.getSongs();
        return std::any_of (songs.begin(), songs.end(), [&] (auto& s) { return s.folder == folder; });
    }

    void runTest() override
    {
        const auto data = temp.getChildFile ("data");
        const SongMemory memory (data);
        const Files band { { "Kick.wav", 0.5f }, { "Bass.wav", 0.4f }, { "Lead Vox.wav", 0.3f } };

        beginTest ("The list of songs");
        {
            expect (memory.getSongs().empty());
            const auto one = song ("One", band), two = song ("Two", { { "Gtr.wav", 0.2f } });
            open (memory, one, Found::nothing);
            open (memory, two, Found::nothing);
            auto songs = memory.getSongs();
            expect (songs.size() == 2 && songs[0].folder == two && songs[1].folder == one);
            expectEquals (songs[1].numStems, 3);
            expect (songs[1].parts.size() == 3 && songs[1].parts[0].group == "Drums" && songs[1].parts[2].group == "Vocals");
            expect (! songs[0].isExported() && dayText (songs[0].opened, juce::Time::getCurrentTime()) == "today");

            auto s = open (memory, one, Found::nothing);
            memory.wasExported (s, "reaper");
            songs = memory.getSongs();
            expect (songs.size() == 2 && songs[0].folder == one && songs[0].isExported() && ! songs[0].changedSinceExport() && songs[0].daw == "reaper");
            s.files[1].mix.pan = 0.5f;
            expect (memory.save (s, true) && memory.getSongs()[0].changedSinceExport());
            s.files[1].mix.pan = 0;
            expect (memory.save (s, false) && ! memory.getSongs()[0].changedSinceExport(), "put back");
            s.fine.add ("something");       // makes no difference to the export
            expect (memory.save (s, true) && ! memory.getSongs()[0].changedSinceExport());
            write (one.getChildFile ("Bass.wav"), 0.45f);
            open (memory, one, Found::changes);
            expect (memory.getSongs()[0].changedSinceExport(), "another file");

            memory.remove (one);
            expect (! has (memory, one) && has (memory, two) && one.getChildFile ("Kick.wav").existsAsFile());
            data.getChildFile ("Songs.json").replaceWithText ("{ not a list");
            expect (has (memory, one) && ! has (memory, two), "what it knows from the changes");
        }

        beginTest ("Stopping while it is still looking for stems");
        {
            ScanOptions options;
            int asked = 0;
            options.shouldStop = [&] { return ++asked > 2; };
            const auto s = scanFolder (song ("Stopped", band), rules, options);
            expect (s.files.size() == 2 && ! s.files[0].audio.readable && asked == 3);
        }

        beginTest ("The names of days");
        {
            const juce::Time now (2026, 11, 25, 9, 30);         // a Friday; months count from 0
            expectEquals (dayText (juce::Time (2026, 11, 25, 0, 5), now), String ("today"));
            expectEquals (dayText (juce::Time (2026, 11, 26, 0, 5), now), String ("today"), "a clock that was wrong");
            expectEquals (dayText (juce::Time (2026, 11, 24, 23, 55), now), String ("yesterday"));
            expectEquals (dayText (juce::Time (2026, 11, 21, 12, 0), now), String ("on Monday"));
            expectEquals (dayText (juce::Time (2026, 11, 19, 1, 0), now), String ("on Saturday"));
            expectEquals (dayText (juce::Time (2026, 11, 18, 23, 0), now), String ("on 18 December"));
            expectEquals (dayText (juce::Time (2025, 11, 31, 23, 0), now), String ("on 31 December 2025"));
        }

        beginTest ("A folder that was moved or renamed keeps its names and mix");
        {
            const auto before = song ("Old name", band);
            prepare (memory, before, "Big kick");
            memory.wasExported (open (memory, before, Found::changes), "studio");
            const auto renamed = temp.getChildFile ("New name");
            expect (before.moveFileTo (renamed));
            const auto s = open (memory, renamed, Found::moved);
            expect (s.files[0].name.cleanName == "Big kick" && juce::exactlyEqual (s.files[0].mix.fader, -6.0f) && juce::exactlyEqual (s.mainFader, -1.0f));
            expect (! has (memory, before) && has (memory, renamed) && memory.getSongs()[0].isExported() && ! memory.getSongs()[0].changedSinceExport());
            open (memory, renamed, Found::changes);

            // Undoing them all counts too: they don't come back from the old place.
            expect (memory.save (scanFolder (renamed, rules), false));
            open (memory, renamed, Found::nothing);

            // The old folder comes back, on a drive that wasn't connected for example. It has its own changes still.
            const auto back = song ("Old name", band);
            expectEquals (open (memory, back, Found::changes).files[0].name.cleanName, String ("Big kick"));
        }

        beginTest ("A copy, or another song with the same names, stays on its own");
        {
            const auto original = song ("Original", { { "Kick.wav", 0.11f }, { "Bass.wav", 0.12f } });
            prepare (memory, original, "Mine");
            expect (original.copyDirectoryTo (temp.getChildFile ("Copy")));
            expectEquals (open (memory, temp.getChildFile ("Copy"), Found::nothing).files[0].name.cleanName, String ("Kick"));

            expect (temp.getChildFile ("Away").createDirectory() && original.moveFileTo (temp.getChildFile ("Away").getChildFile ("Original")));
            open (memory, song ("Same names", { { "Kick.wav", 0.21f }, { "Bass.wav", 0.22f } }), Found::nothing);
            open (memory, song ("Mostly new", { { "Kick.wav", 0.11f }, { "Bass.wav", 0.12f }, { "a.wav", 0.31f }, { "b.wav", 0.32f }, { "c.wav", 0.33f } }), Found::nothing);
            expect (has (memory, original));

            // The user can say where it is. Then it only has to be the same song.
            open (memory, song ("Not it", { { "Pad.wav", 0.41f } }), Found::anotherSong, original);
            expect (has (memory, original) && has (memory, temp.getChildFile ("Not it")));
            const auto there = song ("There", { { "Drums/Kick.wav", 0.11f }, { "Bass 2.wav", 0.12f } });
            const auto s = open (memory, there, Found::moved, original);
            expect (s.files[0].name.cleanName == "Mine" && juce::exactlyEqual (s.files[0].mix.fader, -6.0f), "files with another name are known by their audio");
            expect (! has (memory, original));
        }

        beginTest ("Songs from before there was a list");
        {
            const SongMemory old (temp.getChildFile ("old data"));
            const auto first = song ("First", band), second = song ("Second", { { "Kick.wav", 0.6f }, { "Gtr.wav", 0.7f } });
            for (auto& folder : { first, second })
            {
                auto s = scanFolder (folder, rules);
                s.files[0].mix.trim = 3;
                auto text = juce::JSON::parse (editsToJson (s));
                for (auto& stem : *text["stems"].getArray())
                    stem.getDynamicObject()->removeProperty ("audio");       // it wasn't written then
                expect (old.editsFile (folder).getParentDirectory().createDirectory() && old.editsFile (folder).replaceWithText (juce::JSON::toString (text)));
            }
            expect (suggestExportFolder (scanFolder (first, rules)).createDirectory());
            auto songs = old.getSongs();
            expect (songs.size() == 2 && ! songs[0].isExported() && ! songs[1].isExported());
            for (auto& s : songs)
            {
                SongMemory::look (s);
                expect (! s.missing && s.isExported() == (s.folder == first) && ! s.changedSinceExport(), s.folder.getFileName());
            }
            open (old, first, Found::changes);
            songs = old.getSongs();
            expect (songs.size() == 2 && songs[0].folder == first && songs[0].isExported() && ! songs[0].changedSinceExport());

            // Without the audio, the name of the folder has to be the same.
            expect (second.moveFileTo (temp.getChildFile ("Renamed")));
            auto gone = old.getSongs()[1];
            SongMemory::look (gone);
            expect (gone.folder == second && gone.missing);
            const auto copy = temp.getChildFile ("Renamed for later");
            expect (temp.getChildFile ("Renamed").copyDirectoryTo (copy));
            open (old, temp.getChildFile ("Renamed"), Found::nothing);
            expect (temp.getChildFile ("Elsewhere").createDirectory() && copy.moveFileTo (temp.getChildFile ("Elsewhere").getChildFile ("Second")));
            expect (juce::exactlyEqual (open (old, temp.getChildFile ("Elsewhere").getChildFile ("Second"), Found::moved).files[0].mix.trim, 3.0f));
        }

        beginTest ("Clearing the list");
        {
            const SongMemory other (temp.getChildFile ("cleared data"));
            const auto folder = song ("Cleared", { { "Kick.wav", 0.61f }, { "Bass.wav", 0.62f } });
            prepare (other, folder, "Mine");
            other.clear();
            expect (other.getSongs().empty(), "also not from the changes");
            expectEquals (open (other, folder, Found::changes).files[0].name.cleanName, String ("Mine"), "names and mix stay");
            expect (has (other, folder));
        }

        beginTest ("All exports in one folder");
        {
            const auto all = temp.getChildFile ("All exports");
            Session one, two;
            one.folder = temp.getChildFile ("Song A/Stems");
            two.folder = temp.getChildFile ("Song B/Stems");
            const auto name = String ("Stems - Mix Prep");
            const auto export_ = [&] (const Session& s, const File& to)
            {
                expect (to.createDirectory());
                ExportResult r;
                r.folder = to;
                expect (to.getChildFile ("MixPrep report.txt").replaceWithText (makeExportReport (s, r)));
            };
            expect (exportFolderIn (all, one) == all.getChildFile (name) && exportFolderIn (all, two) == all.getChildFile (name));
            export_ (one, exportFolderIn (all, one));
            expect (exportFolderIn (all, one) == all.getChildFile (name), "it replaces its own");
            expect (exportFolderIn (all, two) == all.getChildFile (name + " 2"), "but not another song's");
            export_ (two, exportFolderIn (all, two));
            expect (exportFolderIn (all, two) == all.getChildFile (name + " 2"));

            // Something else with that name isn't ours to replace. An empty folder is fine.
            Session three;
            three.folder = temp.getChildFile ("Three");
            const auto usual = all.getChildFile ("Three - Mix Prep");
            expect (usual.createDirectory() && exportFolderIn (all, three) == usual);
            expect (usual.getChildFile ("mine.txt").replaceWithText ("x") && exportFolderIn (all, three) == all.getChildFile ("Three - Mix Prep 2"));
        }

        beginTest ("The demo song");
        {
            const auto folder = temp.getChildFile ("Demo");
            expect (! writeDemoSong (folder, {}, [] { return true; }) && writeDemoSong (folder));
            const auto s = scanFolder (folder, rules);
            expectEquals ((int) s.files.size(), 17);
            const auto stem = [&] (const char* name) -> const StemFile&
            {
                for (auto& f : s.files)
                    if (f.name.cleanName == name)
                        return f;
                expect (false, String ("no ") + name);
                return s.files.front();
            };
            for (auto& f : s.files)
            {
                expect (f.audio.readable && ! f.audio.isSilent() && f.audio.peak < 0.9f && f.audio.clippedPlaces == 0, f.relativePath);
                expect (f.issues.empty() == (f.name.cleanName != "Rhodes Stereo"), f.relativePath + (f.issues.empty() ? String() : ": " + f.issues.front().message));
            }
            expect (stem ("Rhodes Stereo").audio.stereo == StereoKind::identical && stem ("Strings").audio.stereo == StereoKind::wide);
            expect (stem ("Lead Vocal").name.group == "Vocals" && stem ("Strings").name.group == "Strings" && stem ("Snare Bottom").name.group == "Drums");
            const auto problems = findPolarityProblems (s, {});
            expect (problems.size() == 1);

            write (folder.getChildFile ("01_KICK_IN.wav"), 0.5f);       // what is there stays
            const auto time = folder.getChildFile ("01_KICK_IN.wav").getSize();
            folder.getChildFile ("02_snare top.wav").deleteFile();
            expect (writeDemoSong (folder) && folder.getChildFile ("01_KICK_IN.wav").getSize() == time && folder.getChildFile ("02_snare top.wav").existsAsFile());
        }
        temp.deleteRecursively();
    }
};

/** Outputs that can be plugged in and out here. */
struct MadeUpOutputs final : juce::AudioIODeviceType
{
    struct Output { String name; int channels = 2; double rate = 48000; bool busy = false; };
    struct Device final : juce::AudioIODevice
    {
        Device (MadeUpOutputs& o, const Output& u) : AudioIODevice (u.name, o.getTypeName()), owner (o), output (u) {}
        ~Device() override { close(); }
        juce::StringArray getOutputChannelNames() override      { juce::StringArray n; for (int i = 0; i < output.channels; ++i) n.add (String (i + 1)); return n; }
        juce::StringArray getInputChannelNames() override       { return {}; }
        juce::Array<double> getAvailableSampleRates() override  { return { 44100.0, 48000.0, 96000.0 }; }
        juce::Array<int> getAvailableBufferSizes() override     { return { getDefaultBufferSize() }; }
        int getDefaultBufferSize() override                     { return juce::roundToInt (output.rate / 100.0); }
        String open (const juce::BigInteger&, const juce::BigInteger& outputs, double r, int) override
        {
            if (output.busy)
                return "Couldn't open the output device!";
            channels = outputs;
            rate = r;
            isIt = true;
            return {};
        }
        void close() override                                   { stop(); isIt = false; }
        bool isOpen() override                                  { return isIt; }
        void start (juce::AudioIODeviceCallback* c) override    { callback = c; if (c != nullptr) { c->audioDeviceAboutToStart (this); owner.playing = this; } }
        void stop() override
        {
            if (auto* c = std::exchange (callback, nullptr))
                c->audioDeviceStopped();
            if (owner.playing == this)
                owner.playing = nullptr;
        }
        bool isPlaying() override                               { return callback != nullptr; }
        String getLastError() override                          { return {}; }
        int getCurrentBufferSizeSamples() override              { return getDefaultBufferSize(); }
        double getCurrentSampleRate() override                  { return rate; }
        int getCurrentBitDepth() override                       { return 32; }
        juce::BigInteger getActiveOutputChannels() const override   { return channels; }
        juce::BigInteger getActiveInputChannels() const override    { return {}; }
        int getOutputLatencyInSamples() override                { return 0; }
        int getInputLatencyInSamples() override                 { return 0; }
        MadeUpOutputs& owner;
        const Output output;
        juce::AudioIODeviceCallback* callback = nullptr;
        juce::BigInteger channels;
        double rate = 0;            // 0 until it is opened, as on Windows
        bool isIt = false;
    };

    MadeUpOutputs() : AudioIODeviceType ("Made up") {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames (bool inputs) const override
    {
        juce::StringArray names;
        for (auto& o : there)
            if (! inputs)
                names.add (o.name);
        return names;
    }
    int getDefaultDeviceIndex (bool) const override             { return usual; }
    int getIndexOfDevice (juce::AudioIODevice*, bool) const override    { return 0; }
    bool hasSeparateInputsAndOutputs() const override           { return true; }
    juce::AudioIODevice* createDevice (const String& name, const String&) override
    {
        for (auto& o : there)
            if (o.name == name)
                return new Device (*this, o);
        return nullptr;
    }
    void change (std::vector<Output> now, int first = 0)
    {
        there = std::move (now);
        usual = first;
        callDeviceChangeListeners();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);     // for those that are told later
    }

    std::vector<Output> there;
    int usual = 0;
    Device* playing = nullptr;
};

struct OutputTests : juce::UnitTest
{
    OutputTests() : UnitTest ("Sound output") {}

    struct Listener final : juce::AudioIODeviceCallback
    {
        void audioDeviceAboutToStart (juce::AudioIODevice*) override    { ++starts; }
        void audioDeviceStopped() override                              { ++stops; }
        int starts = 0, stops = 0;
    };

    void runTest() override
    {
        const juce::ScopedJuceInitialiser_GUI juceIsReady;
        using Output = MadeUpOutputs::Output;
        const Output speakers { "Speakers", 2, 48000 }, phones { "Headphones", 2, 44100 }, box { "USB interface", 8, 96000 }, busy { "Busy", 2, 48000, true };
        auto own = std::make_unique<MadeUpOutputs>();
        auto& outputs = *own;
        outputs.there = { speakers, phones };
        Listener listener;
        SoundOutput output (listener, std::move (own));
        int changes = 0;
        output.onChange = [&] { ++changes; };
        const auto plays = [&] (const char* name, int firstChannel, double rate)
        {
            const auto* d = outputs.playing;
            expect (d != nullptr && d->output.name == name && d->channels.countNumberOfSetBits() == 2 && d->channels[firstChannel] && d->channels[firstChannel + 1]
                    && juce::exactlyEqual (d->rate, rate), d == nullptr ? String ("nothing is open instead of ") + name : d->output.name + " at " + String (d->rate) + ", channels " + d->channels.toString (2));
        };

        beginTest ("The output that the system uses");
        expect (! output.isOpen() && output.getNames() == juce::StringArray ({ "Speakers", "Headphones" }) && outputs.playing == nullptr);
        expect (output.open().isEmpty() && output.isOpen());
        plays ("Speakers", 0, 48000);           // at its own rate
        const auto before = listener.starts;
        expect (output.open().isEmpty() && listener.starts == before, "it goes on");
        outputs.change ({ speakers, phones }, 1);
        plays ("Headphones", 0, 44100);
        expect (changes > 0 && output.getNames()[0] == "Headphones" && output.getTarget().name == "Headphones" && ! output.isMissing());
        outputs.change ({ speakers });
        plays ("Speakers", 0, 48000);

        beginTest ("One that was chosen");
        outputs.change ({ speakers, box });
        plays ("Speakers", 0, 48000);
        expect (output.describe ("USB interface").channels == 8 && juce::exactlyEqual (output.describe ("USB interface").rate, 96000.0) && output.describe ("Nothing").channels == 0);
        output.choose ({ "USB interface", 1 });
        plays ("USB interface", 2, 96000);
        outputs.change ({ speakers, phones, box }, 1);
        plays ("USB interface", 2, 96000);      // whatever the system uses
        outputs.change ({ speakers });
        plays ("Speakers", 0, 48000);
        expect (output.isMissing() && output.getChoice().name == "USB interface");
        outputs.change ({ speakers, box });
        plays ("USB interface", 2, 96000);
        expect (! output.isMissing());
        output.choose ({ "USB interface", 4 });
        plays ("USB interface", 0, 96000);      // it has no such pair
        output.choose ({});
        plays ("Speakers", 0, 48000);

        beginTest ("When it can't be opened");
        outputs.change ({ speakers, busy });
        output.choose ({ "Busy", 0 });
        expect (! output.isOpen() && outputs.playing == nullptr && output.open().startsWith ("Busy can't be opened"));
        outputs.change ({});
        expect (output.isMissing() && output.open() == "No sound output was found" && ! output.isOpen());
        outputs.change ({ speakers });
        expect (outputs.playing == nullptr, "it doesn't open anything by itself");
        expect (output.open().isEmpty() && listener.starts == listener.stops + 1);
        output.close();
        expect (outputs.playing == nullptr && listener.starts == listener.stops);
    }
};

static AboutTests aboutTests;
static NameTests nameTests;
static ScanTests scanTests;
static BusTests busTests;
static CutTests cutTests;

struct AlignTests final : ScanTests
{
    AlignTests() : ScanTests ("Aligning") {}

    static constexpr int rate = 48000;
    using Sound = std::vector<float>;

    void runTest() override
    {
        findThem();
        keepThem();
        playThem();
        exportThem();
        drawTheGrid();
        dir.deleteRecursively();
    }

    /** Notes or hits that never repeat exactly, with something of the room around them. */
    Sound play (double hz, double noisy, double seconds, double decay, int seed)
    {
        juce::Random r (seed);
        Sound s ((size_t) (seconds * rate), 0.0f);
        for (double at = 0.3; at < seconds - 0.5; at += 0.35 + 0.3 * r.nextDouble())
        {
            const auto pitch = hz * std::pow (2.0, r.nextInt (8) / 12.0), level = 0.4 + 0.4 * r.nextDouble();
            for (size_t i = (size_t) (at * rate), k = 0; k < (size_t) (0.4 * rate) && i < s.size(); ++i, ++k)
            {
                const auto t = (double) k / rate;
                double v = 0;
                for (int h = 1; h < 9; ++h)
                    v += std::sin (juce::MathConstants<double>::twoPi * pitch * h * t) / h * std::exp (-t * h * 2.0);
                s[i] += (float) (level * std::exp (-t / decay) * juce::jmin (1.0, t / 0.001) * ((1.0 - noisy) * v + noisy * (2.0 * r.nextDouble() - 1.0)));
            }
        }
        for (auto& v : s)
            v = 0.35f * v + 0.0002f * (r.nextFloat() - 0.5f);
        return s;
    }

    static Signal from (Sound s, int late = 0, float gain = 1.0f, double soft = 0.0, double drive = 0.0)
    {
        if (soft > 0)
        {
            const auto k = (float) std::exp (-juce::MathConstants<double>::twoPi * soft / rate);
            float held = 0;
            for (auto& v : s)
                v = held = v + k * (held - v);
        }
        for (auto& v : s)
            v = gain * (drive > 0 ? (float) (std::tanh (drive * v) / drive) : v);
        return [s = std::move (s), late] (int, int i) { return i >= late && i - late < (int) s.size() ? s[(size_t) (i - late)] : 0.0f; };
    }

    const Together* pairOf (const std::vector<Together>& all, const String& moves)
    {
        for (auto& t : all)
            if (t.moves == moves)
                return &t;
        return nullptr;
    }

    void findThem()
    {
        beginTest ("Finding stems that recorded the same");
        fresh();
        const int length = 12 * rate;
        const auto bass = play (55, 0.02, 12, 0.3, 1), kick = play (50, 0.1, 12, 0.08, 2), snare = play (190, 0.6, 12, 0.07, 3), keys = play (330, 0.0, 12, 0.5, 4),
                   guitar = play (110, 0.05, 12, 0.5, 5), other = play (110, 0.05, 12, 0.5, 6);
        write ("Bass DI.wav", 1, length, from (bass));
        write ("Bass Amp.wav", 1, length, from (bass, 197, 0.8f, 2500, 4.0));
        write ("Kick In.wav", 1, length, from (kick));
        write ("Kick Out.wav", 2, length, from (kick, 68, 0.6f, 1500));
        write ("Snare Top.wav", 1, length, from (snare));
        write ("Snare Bottom.wav", 1, length, from (snare, 29, -0.5f));
        write ("Gtr Rhythm L.wav", 1, length, from (guitar));
        write ("Gtr Rhythm R.wav", 1, length, from (guitar, 40));         // two sides are meant to be different
        write ("Gtr Lead.wav", 1, length, from (other));
        write ("Keys.wav", 1, length, from (keys));
        write ("Vox.wav", 1, length, [] (int, int) { return 0.0f; });
        write ("Vox Double.wav", 1, length, from (play (220, 0.1, 12, 0.3, 7)));
        dir.getChildFile ("Broken Vox.wav").replaceWithText ("nope");
        auto s = scan();
        double progress = 0;
        Searching how;
        how.onProgress = [&] (double p) { expect (p >= progress && p <= 1.0001); progress = p; };
        const auto found = findTogether (s, how);
        juce::StringArray names;
        for (auto& t : found)
            names.add (t.moves + "<" + t.stays);
        names.sort (false);
        expectEquals (names.joinIntoString (" "), String ("Bass Amp.wav<Bass DI.wav Kick Out.wav<Kick In.wav Snare Bottom.wav<Snare Top.wav"));
        expect (progress > 0.99);
        const auto check = [&] (const String& moves, int samples, double exact, bool upsideDown, float least)
        {
            const auto* t = pairOf (found, moves);
            if (t == nullptr)
                return;
            expectWithinAbsoluteError (t->delay * rate, (double) samples, exact, moves);
            expect (t->flip == upsideDown && t->clear && ! t->distant, moves);
            auto &a = find (s, t->stays), &b = find (s, moves);
            const auto before = fitNow (*t, a, b);
            b.shift = shiftToFit (*t, a, b);
            expectWithinAbsoluteError (b.shift, -samples, (int) exact + 1);
            expect (std::abs (distanceNow (*t, a, b)) < 0.6 / rate, String (distanceNow (*t, a, b)));
            expect (needsFlip (*t, a, b) == upsideDown);
            if (upsideDown)
                flip (b);
            expect (! needsFlip (*t, a, b) && b.mix.flipRight == (upsideDown && b.audio.channels == 2));
            expect (fitNow (*t, a, b) > least && fitNow (*t, a, b) > before + 0.1f, moves + ": " + String (before) + " to " + String (fitNow (*t, a, b)));
            // Moving both changes nothing.
            const auto now = fitNow (*t, a, b);
            a.shift += 50;
            b.shift += 50;
            expectWithinAbsoluteError (fitNow (*t, a, b), now, 0.001f);
            // There is a hit in the stem that stays, right after its moment.
            const auto sound = values (a.file);
            const auto at = (int) (t->moment * rate);
            expect (at > 0 && at < length && sound.getMagnitude (0, at, 480) > 20.0f * sound.getMagnitude (0, juce::jmax (0, at - 480), 432), moves + " has its hit at " + String (t->moment));
        };
        check ("Bass Amp.wav", 197, 12, false, 0.7f);           // the filter turns the sound a little too
        check ("Kick Out.wav", 68, 6, false, 0.8f);
        check ("Snare Bottom.wav", 29, 1, true, 0.95f);

        beginTest ("Stopping, and any two stems");
        expect (findTogether (s, { {}, [] { return true; }, {} }).empty());
        s = scan();
        const auto &di = find (s, "Bass DI.wav"), &amp = find (s, "Bass Amp.wav");
        expect (! compareStems (di, amp, [] { return true; }).has_value());
        const auto there = compareStems (di, amp), back = compareStems (amp, di);
        expect (there.has_value() && back.has_value());
        if (there && back)
        {
            expectWithinAbsoluteError (there->delay, 197.0 / rate, 0.0003);
            expectWithinAbsoluteError (back->delay, -there->delay, 0.0001);
            expect (there->stays == "Bass DI.wav" && there->moves == "Bass Amp.wav");
        }
        if (there)
        {
            const auto turned = turnedAround (*there);
            expect (turned.stays == there->moves && turned.moves == there->stays && juce::exactlyEqual (turned.delay, -there->delay));
            expectWithinAbsoluteError (fitNow (turned, amp, di), fitNow (*there, di, amp), 0.0001f);
            expectWithinAbsoluteError (turned.likeness.at (turned.delay), there->likeness.at (there->delay), 0.0001f);
        }
        expect (! compareStems (di, find (s, "Vox.wav")).has_value() && ! compareStems (find (s, "Broken Vox.wav"), di).has_value());
        if (const auto none = compareStems (di, find (s, "Keys.wav")))
            expect (! none->clear && std::abs (none->likeness.at (none->delay)) < 0.35f);
        else
            expect (false);

        beginTest ("Stems with different rates, and the one that comes first stays");
        fresh();
        write ("Snare Top.wav", 1, length, from (snare, 100));
        write ("Snare Bottom.wav", 1, length * 2, [f = from (snare)] (int c, int i) { return i % 2 == 0 ? f (c, i / 2) : 0.5f * (f (c, i / 2) + f (c, i / 2 + 1)); }, 2.0 * rate);
        s = scan();
        const auto two = findTogether (s);
        expect (two.size() == 1 && two[0].stays == "Snare Bottom.wav");
        if (two.size() == 1)
            expectWithinAbsoluteError (two[0].delay, 100.0 / rate, 0.00003);
    }

    static juce::AudioBuffer<float> values (const File& f)     { return CutTests::values (f); }

    void keepThem()
    {
        beginTest ("Moves and the tempo are kept with the song");
        fresh();
        write ("Kick In.wav", 1, rate * 3, sine (60, 0.4));
        write ("Kick Out.wav", 1, rate * 3, sine (60, 0.3));
        auto s = scan();
        const auto as = editsToJson (s);
        expect (! as.contains ("shift") && ! as.contains ("tempo"));
        find (s, "Kick Out.wav").shift = -68;
        const auto moved = editsToJson (s);
        expect (moved != as && editsToJson (s, false) == moved);
        s.tempo = { 96.5, 6, 8 };
        expect (editsToJson (s) == moved, "the tempo isn't a step to undo");
        const auto all = editsToJson (s, true, true);

        auto again = scan();
        expect (applyEdits (again, all) && again.tempo == s.tempo && find (again, "Kick Out.wav").shift == -68 && find (again, "Kick In.wav").shift == 0);
        expect (applyEdits (again, moved) && ! again.tempo.isKnown() && find (again, "Kick Out.wav").shift == -68);

        // The same recording at another rate moves by the same time.
        write ("Kick Out.wav", 1, rate * 6, sine (60, 0.3, 2.0 * rate), 2.0 * rate);
        again = scan();
        applyEdits (again, all);
        expectEquals (find (again, "Kick Out.wav").shift, -136);

        for (auto* odd : { "{\"stems\":[{\"file\":\"Kick In.wav\",\"shift\":1e30}],\"tempo\":{\"bpm\":1e9,\"beats\":4,\"unit\":4}}", "{\"stems\":[{\"file\":\"Kick In.wav\",\"shift\":\"x\"}],\"tempo\":{\"bpm\":-5}}",
                           "{\"stems\":[{\"file\":\"Kick In.wav\",\"shift\":[-3]}],\"tempo\":7}", "{\"stems\":[{\"file\":\"Kick In.wav\",\"shift\":-1e30}],\"tempo\":{\"bpm\":120,\"beats\":900,\"unit\":3}}" })
        {
            again = scan();
            applyEdits (again, odd);
            const auto& f = find (again, "Kick In.wav");
            expect (std::abs (f.shift) <= mostShiftOf (f) && (! again.tempo.isKnown() || again.tempo == Tempo { 120, 4, 4 }), odd);
        }

        juce::TemporaryFile songs;
        const SongMemory memory (songs.getFile());
        again = scan();
        again.tempo = { 101, 3, 4 };
        expect (memory.save (again, false));
        auto next = scan();
        memory.open (next, {});
        expect (next.tempo == again.tempo, "also when nothing else was changed");
        songs.getFile().deleteRecursively();

        beginTest ("What moves, and what a move pushes out");
        auto& f = find (s, "Kick In.wav");
        expect (juce::exactlyEqual (lostBy (f, 0), 0.0f) && lostBy (f, -400) > 0.2f && lostBy (f, 400) > 0.2f);
        fresh();
        write ("Quiet ends.wav", 1, rate * 3, [] (int, int i) { return i > rate / 2 && i < rate * 2 ? 0.5f * std::sin ((float) i * 0.05f) : 0.0f; });
        s = scan();
        expect (lostBy (s.files[0], -4000) < audibleLoss && lostBy (s.files[0], 4000) < audibleLoss);
        s.files[0].parts = { { 0.0, 0.5 }, { 1.0, 2.0 }, { 2.5, 3.0 } };
        s.files[0].shift = -4800;
        expectEquals (CutTests::text (partsInSong (s.files[0])), String ("0.00-0.40 0.90-1.90 2.40-3.00"));
        s.files[0].shift = 4800;
        expectEquals (CutTests::text (partsInSong (s.files[0])), String ("0.00-0.60 1.10-2.10 2.60-3.00"));
        expectEquals (shiftText (-68, 48000), String ("1.42 ms earlier"));
        expectEquals (shiftText (441, 44100), String ("10.00 ms later"));

        beginTest ("The polarity check hears stems where they are");
        fresh();
        const auto kick = play (50, 0.1, 8, 0.1, 9);
        write ("Kick In.wav", 1, rate * 8, from (kick));
        write ("Kick Out.wav", 1, rate * 8, from (kick, 400, 0.9f));        // about half a wave late
        s = scan();
        const auto problems = findPolarityProblems (s);
        for (auto& p : s.files)
            if (p.relativePath == "Kick Out.wav")
                p.shift = -400;
        expect (problems.size() == 1 && findPolarityProblems (s).empty(), String ((int) problems.size()));
    }

    void playThem()
    {
        beginTest ("The move is heard");
        for (const double fileRate : { 48000.0, 44100.0 })
        {
            fresh();
            // A slow tone, so that a place can be read from it at any rate, and one that says when.
            const auto value = [fileRate] (double seconds, int) { return seconds < 0 || seconds > 4.0 ? 0.0 : 0.4 * std::sin (seconds * 700.0) + 0.2 * std::sin (seconds * 3111.0); };
            const auto length = (int) (4 * fileRate);
            write ("Moves.wav", 1, length, [&] (int, int i) { return (float) value (i / fileRate, 0); }, fileRate, 32);
            const auto file = dir.getChildFile ("Moves.wav");
            SongMixer mixer;
            mixer.prepareToPlay (512, rate);
            juce::AudioBuffer<float> block (2, 512);
            const auto set = [&] (int shift, Parts parts = {}) { mixer.setStems ({ { file, 4.0, true, 1, 1, 0, 0, 0, false, std::move (parts), false, shift } }); };
            /** The largest difference from the sound at that shift. */
            const auto play = [&] (int blocks, int shift, int skip, double until = 4.0)
            {
                double most = 0;
                int samples = 0;
                for (int done = 0, tries = 0; done < blocks && tries < 20000; ++tries)
                {
                    const auto place = (juce::int64) std::llround (mixer.getPosition() * rate);
                    nextBlock (mixer, block);
                    if ((juce::int64) std::llround (mixer.getPosition() * rate) == place)
                    {
                        juce::Thread::sleep (1);
                        continue;
                    }
                    ++done;
                    for (int i = 0; i < 512; ++i)
                        if (const auto t = (double) (place + i) / rate; ++samples > skip && t < until - 0.03 && t > 0.03)
                            most = juce::jmax (most, std::abs (block.getSample (0, i) - value (t - shift / fileRate, 0)));
                }
                return most;
            };
            for (const int shift : { 0, -68, 197, -4000, 4000 })
            {
                set (shift);
                mixer.setPosition (0);
                mixer.start();
                expect (play (60, shift, 600) < 0.002, "moved by " + String (shift) + " at " + String (fileRate));
                mixer.stop();
                mixer.setPosition (1.5);
                mixer.start();
                expect (play (30, shift, 600) < 0.002, "after a jump, moved by " + String (shift));
                mixer.stop();
            }

            // While it plays it blends over to the new place, without a hole or a click.
            set (0);
            mixer.setPosition (0.5);
            mixer.start();
            play (20, 0, 600);
            float last = block.getSample (0, 511), steepest = 0, quietest = 1;
            for (int n = 0; n < 60; ++n)
            {
                if (n % 6 == 3)
                    set (n % 12 == 3 ? -300 : 200);
                nextBlock (mixer, block);
                quietest = juce::jmin (quietest, block.getMagnitude (0, 512));
                for (int i = 0; i < 512; ++i)
                {
                    steepest = juce::jmax (steepest, std::abs (block.getSample (0, i) - last));
                    last = block.getSample (0, i);
                }
            }
            expect (steepest < 0.03f && quietest > 0.1f, String (steepest) + ", " + String (quietest));
            set (-68);
            expect (play (60, -68, 512 * 40) < 0.002, "after many changes");

            // Around a loop, and cut.
            mixer.setLoop (1.0, 1.5, true);
            mixer.setPosition (1.0);
            set (-68, { { 0.5, 1.2 } });
            double wrong = 0;
            int heard = 0;
            for (int n = 0; n < 200; ++n)
            {
                const auto place = mixer.getPosition();
                nextBlock (mixer, block);
                if (n < 80 || place > 1.45 || place < 1.02)
                    continue;
                for (int i = 0; i < 512; ++i)
                    if (const auto t = place + (double) i / rate; t < 1.19 || t > 1.22)
                    {
                        wrong = juce::jmax (wrong, std::abs (block.getSample (0, i) - (t < 1.2 ? value (t + 68 / fileRate, 0) : 0.0)));
                        heard += t < 1.2;
                    }
            }
            expect (wrong < 0.002 && heard > 5000, String (wrong) + ", " + String (heard));
            mixer.setLoop (0, 0, false);
            mixer.stop();
        }
    }

    void exportThem()
    {
        beginTest ("The move goes into the export, and nothing else changes");
        fresh();
        juce::TemporaryFile outTemp;
        const auto out = outTemp.getFile();
        const auto number = [] (int c, int i) { return (float) (((i * 7919 + c * 311) % 20011) - 10005) / 20011.0f * 0.6f; };
        constexpr int length = rate * 2 + 333;
        write ("Kick In.wav", 1, length, number);
        write ("Kick Out.wav", 2, length, number);
        write ("Snare.wav", 1, length, number, rate, 32);
        write ("Tom.wav", 1, length, number, 44100, 16);
        write ("Bass.wav", 1, length, [&] (int c, int i) { return i > 24000 && i < 48000 ? number (c, i) : 0.0f; });
        auto s = scan();
        find (s, "Kick Out.wav").shift = -68;
        find (s, "Snare.wav").shift = 197;
        find (s, "Tom.wav").shift = -4000;
        find (s, "Bass.wav").shift = -480;
        s.tempo = { 96.5, 3, 4 };
        ExportOptions options;
        options.songFile = options.roughMix = true;
        auto r = exportSession (s, out, options);
        expect (r.succeeded(), r.error + r.songFileError + r.roughMixError);
        const auto compare = [&] (float gain, const String& only = {})
        {
            for (auto& f : r.files)
            {
                const auto before = values (f.stem->file), after = values (out.getChildFile (f.fileName));
                expect (after.getNumSamples() == before.getNumSamples() && after.getNumChannels() == before.getNumChannels(), f.fileName);
                expect (f.shift == f.stem->shift && f.isExactCopy() == (f.stem->shift == 0 && juce::exactlyEqual (gain, 1.0f)), f.fileName);
                if (only.isNotEmpty() && f.stem->relativePath != only)
                    continue;
                int wrong = 0;
                for (int c = 0; c < before.getNumChannels(); ++c)
                    for (int i = 0; i < before.getNumSamples(); ++i)
                    {
                        const auto k = i - f.stem->shift;
                        const auto wanted = k >= 0 && k < before.getNumSamples() ? before.getSample (c, k) * gain : 0.0f;
                        wrong += juce::exactlyEqual (gain, 1.0f) ? ! juce::exactlyEqual (wanted, after.getSample (c, i)) : std::abs (wanted - after.getSample (c, i)) > 1.0e-6f;
                    }
                expectEquals (wrong, 0, f.fileName);
            }
        };
        compare (1.0f);
        const auto report = out.getChildFile ("MixPrep report.txt").loadFileAsString();
        expect (report.contains ("1.42 ms earlier") && report.contains ("4.10 ms later"), report);

        // The rough mix is the sum of the stems as they were exported.
        {
            juce::AudioBuffer<float> sum (2, length);
            sum.clear();
            for (auto& f : r.files)
                if (f.stem->audio.sampleRate == rate)
                {
                    const auto stem = values (out.getChildFile (f.fileName));
                    for (int c = 0; c < 2; ++c)
                        sum.addFrom (c, 0, stem, juce::jmin (c, stem.getNumChannels() - 1), 0, length);
                }
            find (s, "Tom.wav").mix.mute = true;
            const auto second = exportSession (s, out, options);
            const auto rough = values (second.roughMix);
            double most = 0;
            const auto gain = rough.getRMSLevel (0, 0, length) / sum.getRMSLevel (0, 0, length);        // it may be turned down
            for (int i = 0; i < length; ++i)
                most = juce::jmax (most, (double) std::abs (rough.getSample (0, i) - gain * sum.getSample (0, i)));
            expect (most < 0.001, String (most) + " with " + String (gain));
            find (s, "Tom.wav").mix.mute = false;
        }

        beginTest ("The tempo goes into the song files");
        const auto projectOf = [] (const File& songFile)
        {
            juce::ZipFile zip (songFile);
            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (*zip.getEntry ("project.xml")));
            return in->readEntireStreamAsString();
        };
        r = exportSession (s, out, options);
        auto xml = juce::parseXML (projectOf (r.songFile));
        const auto* transport = xml->getChildByName ("Transport");
        expect (transport->getChildByName ("Tempo")->getStringAttribute ("value") == "96.5" && transport->getChildByName ("TimeSignature")->getIntAttribute ("numerator") == 3
                && transport->getChildByName ("TimeSignature")->getIntAttribute ("denominator") == 4);
        ExportOptions reaper;
        reaper.reaperFile = true;
        r = exportSession (s, out, reaper);
        expect (r.songFile.loadFileAsString().contains ("  TEMPO 96.5 3 4\r\n"));
        s.tempo = {};
        r = exportSession (s, out, reaper);
        expect (r.songFile.loadFileAsString().contains ("  TEMPO 120 4 4\r\n"));
        r = exportSession (s, out, options);
        expect (projectOf (r.songFile).contains ("value=\"120\""));

        beginTest ("A move together with a trim, a cut or silenced gaps");
        for (auto& f : s.files)
            f.mix.trim = -6.0f;
        r = exportSession (s, out, options);
        compare (juce::Decibels::decibelsToGain (-6.0f));
        for (auto& f : s.files)
            f.mix.trim = 0;
        auto& bass = find (s, "Bass.wav");
        bass.cut = { true, -50, true };
        bass.parts = { { 0.45, 1.05 } };
        options.cuts = true;
        r = exportSession (s, out, options);
        for (auto& f : r.files)
            if (f.stem->relativePath == "Bass.wav")
                expectEquals (CutTests::text (f.parts), String ("0.44-1.04"));
        ExportOptions stems;
        stems.cuts = true;
        r = exportSession (s, out, stems);
        compare (1.0f, "Bass.wav");         // there was silence already

        beginTest ("Playing the export is the same as playing the song");
        mixIsTheSame (s, out);
    }

    /** Measured, the exported stems add up to what the song says. */
    void mixIsTheSame (Session& s, const File& out)
    {
        for (auto& f : s.files)
            f.cut = {}, f.parts.clear();
        const auto r = exportSession (s, out, {});
        expect (r.succeeded());
        const auto inside = measureMix (s).mix, outside = measureMix (scanFolder (out, NamingRules::builtIn())).mix;
        expect (! inside.moments.empty() && inside.moments.size() == outside.moments.size());
        for (size_t i = 0; i < juce::jmin (inside.moments.size(), outside.moments.size()); ++i)
        {
            const auto a = inside.moments[i].power[SoundMap::loudness].sum(), b = outside.moments[i].power[SoundMap::loudness].sum();
            expect (std::abs (a - b) < 0.002f * (a + b) + 1.0e-9f, String (a) + " and " + String (b));
        }
    }

    void drawTheGrid()
    {
        beginTest ("The grid");
        const auto texts = [] (juce::Range<double> seen, double pixels, const Tempo* tempo)
        {
            juce::StringArray all;
            for (auto& l : gridFor (seen, pixels, tempo))
                if (l.text.isNotEmpty())
                    all.add (l.text);
            return all.joinIntoString (" ");
        };
        const Tempo usual { 96, 4, 4 }, waltz { 120, 3, 4 }, eights { 120, 6, 8 };
        expectEquals (texts ({ 22.5, 30.0 }, 660, &usual), String ("10 11 12 13"));
        expectEquals (texts ({ 22.5, 25.0 }, 660, &usual), String ("10 10.2 10.3 10.4 11"));
        expectEquals (texts ({ 0, 6 }, 700, &waltz), String ("1 2 3 4 5").replace ("5", "5"));
        expectEquals (texts ({ 0, 3 }, 200, &eights), String ("1 2 3"));
        expectEquals (texts ({ 0, 90 }, 660, nullptr), String ("0:00 0:10 0:20 0:30 0:40 0:50 1:00 1:10 1:20 1:30"));
        expectEquals (texts ({ 59.5, 61.0 }, 300, nullptr), String ("0:59.5 1:00.0 1:00.5 1:01.0"));
        expectEquals (texts ({ 25.0, 25.02 }, 700, nullptr).upToFirstOccurrenceOf (" ", false, false), String ("0:25.000"));
        for (const auto* tempo : { static_cast<const Tempo*> (nullptr), &usual, &waltz, &eights })
            for (double length = 0.0005; length < 8000; length *= 1.37)
                for (const double pixels : { 200.0, 700.0, 2500.0 })
                {
                    const auto lines = gridFor ({ 3.0, 3.0 + length }, pixels, tempo);
                    double last = -1.0e9, lastText = -1.0e9, nearest = 1.0e9, nearestText = 1.0e9;
                    for (auto& l : lines)
                    {
                        const auto x = (l.seconds - 3.0) / length * pixels;
                        nearest = juce::jmin (nearest, x - last);
                        last = x;
                        if (l.text.isNotEmpty())
                        {
                            nearestText = juce::jmin (nearestText, x - lastText);
                            lastText = x;
                        }
                    }
                    expect (nearest > 8 && nearestText > 60 && lines.size() < 400, String (length) + " s on " + String (pixels) + ": " + String (nearest) + ", " + String (nearestText));
                }
        expect (gridFor ({ 1, 1 }, 500, nullptr).empty() && gridFor ({ 0, 1 }, 0, &usual).empty());

        beginTest ("The tempo");
        expect (juce::exactlyEqual (tempoFromTaps ({ 0, 0.62, 1.26, 1.87, 2.5 }), 96.0) && juce::exactlyEqual (tempoFromTaps ({ 0, 0.5, 1 }), 0.0)
                && juce::exactlyEqual (tempoFromTaps ({ 0, 0.001, 0.002, 0.003 }), 0.0) && juce::exactlyEqual (tempoFromTaps ({ 1, 1, 1, 1 }), 0.0));
        expect (tempoText (96) == "96" && tempoText (96.5) == "96.5" && tempoText (100) == "100" && tempoText (127.123) == "127.12");
        expect (! legalTempo ({ 5, 4, 4 }).isKnown() && ! legalTempo ({ std::nan (""), 4, 4 }).isKnown() && legalTempo ({ 100, 7, 8 }) == Tempo { 100, 7, 8 } && legalTempo ({ 100, 0, 7 }) == Tempo { 100, 4, 4 });
    }
};
static AlignTests alignTests;

//==============================================================================
/** How far a DAW is with a song, from what can be seen from outside. */
struct LoadingTests final : juce::UnitTest
{
    LoadingTests() : UnitTest ("Loading") {}

    using Phase = LoadProgress::Phase;
    static constexpr juce::int64 mega = 1024 * 1024;

    /** Goes on from the last sample, with a look every 0.3 seconds. Per second it reads and writes so many MB. */
    struct Daw
    {
        LoadProgress progress;
        LoadSample s;
        double time = 100;
        bool sawBack = false;

        explicit Daw (juce::int64 size) : progress (size) {}
        void go (double duration, double read = 0, double write = 0)
        {
            for (const auto end = time + duration - 0.001; time < end;)
            {
                time += 0.3;
                s.read += (juce::int64) (read * 0.3 * (double) mega);
                s.written += (juce::int64) (write * 0.3 * (double) mega);
                const auto before = progress.getBytes();
                progress.add (time, s);
                sawBack = sawBack || progress.getBytes() < before;
            }
        }
        void open (bool freezes)        { s.open = s.running = true; s.frozen = freezes; }
    };

    void runTest() override
    {
        beginTest ("A DAW that copies the audio out of the song");
        {
            Daw d (1000 * mega);
            d.go (10);
            expect (d.progress.getPhase() == Phase::waiting && ! d.progress.isWorking() && d.progress.getText().isEmpty());
            d.open (true);
            d.go (4.5, 100, 95);
            expect (d.progress.getPhase() == Phase::reading && d.progress.isWorking() && ! d.progress.isUnclear());
            expectWithinAbsoluteError (d.progress.getShare(), 0.4275, 0.01);
            expect (d.progress.getSecondsLeft().has_value());
            if (const auto left = d.progress.getSecondsLeft())
                expectWithinAbsoluteError (*left, 6.0, 0.5);
            expectEquals (d.progress.getText(), juce::String ("0.4 of 1.0 GB, about 5 seconds left"));
            d.go (6.3, 100, 95);
            expect (d.progress.getPhase() == Phase::finishing && d.progress.isWorking());
            expectEquals (d.progress.getBytes(), 1000 * mega);
            d.go (5);
            expect (d.progress.getPhase() == Phase::finishing, "it still doesn't answer");
            expect (d.progress.getText().contains ("builds"));
            d.s.frozen = d.s.open = false;
            d.go (1.2);
            expect (d.progress.getPhase() == Phase::finishing, "it may have been just a moment");
            d.go (0.9);
            expect (d.progress.getPhase() == Phase::done && ! d.progress.isWorking());
            expectEquals (d.progress.getText(), juce::String ("It took 0:16."));
            d.go (20, 5);
            expect (d.progress.getPhase() == Phase::done, "the song plays now");
            expect (! d.sawBack);
        }
        beginTest ("One that only reads, and answers all the time");
        {
            Daw d (3000 * mega);
            d.open (false);
            d.go (9, 100);
            expect (d.progress.getPhase() == Phase::reading && d.progress.isWorking());
            expectEquals (d.progress.getText(), juce::String ("0.9 of 2.9 GB, about 20 seconds left"));
            d.go (21.6, 100);
            expect (d.progress.getPhase() == Phase::finishing);
            d.go (4.5);
            expect (d.progress.getPhase() == Phase::done, "also when it keeps the file open");
        }
        beginTest ("One whose start was missed");
        {
            Daw d (1000 * mega);
            d.open (true);
            d.go (9, 100, 100);
            expectWithinAbsoluteError (d.progress.getShare(), 0.9, 0.01);
            d.go (2);
            expect (d.progress.getPhase() == Phase::reading, "the file is still open");
            d.s.open = false;
            d.go (1.2);
            expect (d.progress.getPhase() == Phase::finishing);
            expectEquals (d.progress.getBytes(), 1000 * mega);
        }
        {
            Daw d (1000 * mega);
            d.open (true);
            d.go (3, 100, 100);
            d.s.open = false;
            d.go (3);
            expect (d.progress.getPhase() == Phase::reading, "it opens the file for every stem");
        }
        beginTest ("One that asks something first");
        {
            Daw d (1000 * mega);
            d.open (false);
            d.go (0.6, 1);
            d.go (6);
            expect (d.progress.getPhase() == Phase::done && ! d.progress.isWorking());
            d.go (3, 100);
            expect (d.progress.getPhase() == Phase::reading && d.progress.isWorking(), "it got its answer");
            d.s.frozen = true;
            d.go (12, 100);
            d.s.frozen = d.s.open = false;
            d.go (2.1);
            expect (d.progress.getPhase() == Phase::done);
        }
        beginTest ("One that can't be measured, and one that is closed");
        {
            Daw d (1000 * mega);
            d.open (true);
            d.go (2.7);
            expect (! d.progress.isUnclear());
            d.go (9.3);
            expect (d.progress.isUnclear() && d.progress.isWorking() && ! d.progress.getSecondsLeft());
            expectEquals (d.progress.getText(), juce::String ("Busy for 0:12."));
            d.s = {};
            d.go (0.3);
            expect (d.progress.getPhase() == Phase::gone && ! d.progress.isWorking());
        }
        beginTest ("How long it still takes, in words");
        {
            const auto after = [] (double size, double speed)
            {
                Daw d ((juce::int64) size * mega);
                d.open (true);
                d.go (6, speed);
                return d.progress.getText().fromFirstOccurrenceOf (", ", false, false);
            };
            expectEquals (after (700, 100), juce::String ("a few seconds left"));
            expectEquals (after (2200, 100), juce::String ("about 15 seconds left"));
            expectEquals (after (4000, 100), juce::String ("about 30 seconds left"));
            expectEquals (after (4000, 50), juce::String ("about a minute left"));
            expectEquals (after (4000, 30), juce::String ("about 2 minutes left"));
            expectEquals (after (4000, 1), juce::String(), "too early to say");
            Daw empty (0);
            empty.open (true);
            empty.go (3);
            expect (empty.progress.getShare() <= 1.0);
        }
        beginTest ("Looking takes no time");
        {
            const juce::TemporaryFile temporary (".dawproject");
            expect (temporary.getFile().replaceWithText ("song"));
            LoadSampler sampler (temporary.getFile());
            const auto began = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 10; ++i)
                expect (! sampler.look().open);
            const auto each = (juce::Time::getMillisecondCounterHiRes() - began) / 10;
            logMessage ("One look takes " + juce::String (each, 1) + " ms");
            expect (each < 200);
        }
       #if JUCE_LINUX
        beginTest ("Another program is seen with the file");
        {
            const juce::TemporaryFile temporary (".dawproject");
            const auto file = temporary.getFile();
            expect (file.replaceWithText (juce::String::repeatedString ("0123456789", 200000)));
            LoadSampler sampler (file);
            expect (! sampler.look().open);
            {
                juce::FileInputStream own (file);
                expect (! sampler.look().open, "MixPrep itself doesn't count");
            }
            juce::ChildProcess other;
            expect (other.start (juce::StringArray { "sh", "-c", "exec 3<'" + file.getFullPathName() + "'; sleep 0.6; cat <&3 >/dev/null; exec 3<&-; read x" }));
            LoadSample s;
            for (int i = 0; i < 50 && ! s.open; ++i)
            {
                juce::Thread::sleep (10);
                s = sampler.look();
            }
            expect (s.open && s.running && s.read < 100000);
            juce::Thread::sleep (900);
            other.kill();
            juce::Thread::sleep (100);
            expect (! sampler.look().open);
        }
       #endif
    }
};
static LoadingTests loadingTests;
static SongTests songTests;
static OutputTests outputTests;

struct ConsoleRunner : juce::UnitTestRunner
{
    void logMessage (const String& m) override  { std::cout << m << "\n"; }
};

/** For a computer with sound: plays silence through every output that it has, and says how fast that goes. */
static int tryOutputs()
{
    struct Counter final : juce::AudioIODeviceCallback
    {
        void audioDeviceAboutToStart (juce::AudioIODevice* d) override
        {
            rate = d->getCurrentSampleRate();
            size = d->getCurrentBufferSizeSamples();
            channels = d->getActiveOutputChannels().toString (2);
        }
        void audioDeviceStopped() override {}
        void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int numOut, int num, const juce::AudioIODeviceCallbackContext&) override
        {
            for (int i = 0; i < numOut; ++i)
                juce::FloatVectorOperations::clear (out[i], num);
            samples += num;
        }
        std::atomic<double> rate { 0 };
        std::atomic<int> size { 0 }, samples { 0 };
        String channels;
    };
    const juce::ScopedJuceInitialiser_GUI juceIsReady;
    Counter counter;
    SoundOutput output (counter);
    int problems = 0;
    const auto listen = [&] (const SoundOutput::Choice& c)
    {
        const auto start = juce::Time::getMillisecondCounterHiRes();
        counter.samples = 0;
        auto error = output.choose (c);
        if (error.isEmpty())
            error = output.open();
        while (counter.samples == 0 && juce::Time::getMillisecondCounterHiRes() - start < 3000)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        const auto took = juce::Time::getMillisecondCounterHiRes() - start;
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        const auto from = counter.samples.load();
        const auto since = juce::Time::getMillisecondCounterHiRes();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1500);
        const auto speed = 1000.0 * (counter.samples - from) / (juce::Time::getMillisecondCounterHiRes() - since);
        const auto own = output.describe (output.getTarget().name).rate;
        const bool fine = error.isEmpty() && std::abs (speed / counter.rate - 1) < 0.1 && (own <= 0 || juce::exactlyEqual (own, counter.rate.load()));
        problems += ! fine;
        std::cout << "  " << (c.name.isEmpty() ? String ("the usual one") : "outputs " + String (2 * c.pair + 1) + " + " + String (2 * c.pair + 2)) << ": "
                  << (error.isEmpty() ? String (counter.rate, 0) + " Hz, " + String (counter.size) + " samples at a time, channels " + counter.channels + ", " + String (speed, 0) + " samples a second, after "
                                         + String (took, 0) + " ms" : error) << (fine ? "" : "   <-- not right") << std::endl;
    };
    const auto names = output.getNames();
    std::cout << names.size() << " outputs\n";
    if (! names.isEmpty())
        listen ({});
    for (auto& name : names)
    {
        const auto info = output.describe (name);
        std::cout << name << ": " << info.channels << " channels, " << info.rate << " Hz of its own\n";
        for (int pair = 0; pair < juce::jmax (1, info.channels / 2); ++pair)
            listen ({ name, pair });
    }
    output.close();
    return names.isEmpty() || problems > 0 ? 1 : 0;
}

int main (int argc, char* argv[])
{
    if (argc > 1 && String (argv[1]) == "outputs")
        return tryOutputs();
    if (argc > 1 && String (argv[1]) == "names")
    {
        const juce::ScopedJuceInitialiser_GUI juceIsReady;
        juce::AudioSourcePlayer nothing;
        std::cout << SoundOutput (nothing).getNames().joinIntoString ("\n") << "\n";
        return 0;
    }
    ConsoleRunner runner;
    runner.setAssertOnFailure (false);
    juce::Array<juce::UnitTest*> tests { &aboutTests, &nameTests, &scanTests, &busTests, &cutTests, &alignTests, &loadingTests, &songTests, &outputTests };
    if (argc > 1)           // only these, such as "Cutting"
        tests.removeIf ([&] (auto* t) { return ! juce::StringArray (argv + 1, argc - 1).contains (t->getName()); });
    if (argc > 1 && tests.size() != argc - 1)
    {
        std::cout << "There is no such group of tests\n";
        return 1;
    }
    runner.runTests (tests);

    int passes = 0, failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        passes += runner.getResult (i)->passes;
        failures += runner.getResult (i)->failures;
    }
    std::cout << passes << " checks passed, " << failures << " failed\n";
    return failures == 0 ? 0 : 1;
}
