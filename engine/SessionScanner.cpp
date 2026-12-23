#include "SessionScanner.h"
#include "Report.h"
#include <algorithm>

namespace mixprep
{
using juce::File;
using juce::String;

namespace
{
    constexpr double dcLimit = 0.005;           // 0.5% of full scale

    bool looksLikeAudio (const File& f)
    {
        // Includes formats that can't be read yet, so they are reported and not silently lost.
        return f.hasFileExtension ("wav;wave;bwf;aif;aiff;aifc;flac;ogg;mp3;m4a;aac;caf;rf64;w64;wma;opus");
    }

    bool isHidden (const File& f, const File& root)
    {
        // "._Kick.wav" is macOS metadata that looks like audio; "__MACOSX" is a folder of them.
        for (auto p = f; p != root; p = p.getParentDirectory())
            if (p.getFileName().startsWithChar ('.') || p.getFileName() == "__MACOSX")
                return true;
        return false;
    }

    String percent (double x)  { return String (std::abs (x) * 100.0, 1) + "%"; }

    void checkFile (StemFile& s)
    {
        const auto add = [&s] (const char* code, Severity sev, const String& text) { s.issues.push_back ({ code, sev, text }); };
        const auto& a = s.audio;

        if (! a.readable)
        {
            add ("unreadable", Severity::error, a.error);
            return;
        }
        if (a.invalidSamples > 0)
            add ("invalid_samples", Severity::error, "Contains " + String (a.invalidSamples) + " corrupt samples; export it again");
        if (a.isSilent())
        {
            add ("silent", Severity::warning, "Silent from start to end");
            return;
        }
        if (a.clippedPlaces > 0)
            add ("clipping", Severity::warning, "Clipped in " + String (a.clippedPlaces)
                 + (a.clippedPlaces == 1 ? " place" : " places") + ", first at " + formatTime (a.firstClipSeconds, true));
        else if (a.isOverZero())
            add ("over_zero", Severity::info, "Peaks at +" + String (juce::Decibels::gainToDecibels (a.peak), 1)
                 + " dBFS; safe while it stays a float file");

        double worst = 0;
        for (auto dc : a.dcOffset)
            if (std::abs (dc) > std::abs (worst))
                worst = dc;
        // A low note cut off mid-cycle also has a non-zero average. That can reach
        // peak / (pi * f * length), so short files need a larger offset to count (f = 20 Hz).
        const auto partialCycle = a.peak / (juce::MathConstants<double>::pi * 20.0 * a.seconds());
        if (std::abs (worst) > dcLimit + partialCycle)
            add ("dc_offset", Severity::warning, "DC offset of " + percent (worst));

        if (a.stereo == StereoKind::identical)
            add ("fake_stereo", Severity::info, "Stereo file, but both sides are the same; could be mono");
        else if (a.stereo == StereoKind::leftOnly)
            add ("one_sided", Severity::warning, "Stereo file with audio only on the left");
        else if (a.stereo == StereoKind::rightOnly)
            add ("one_sided", Severity::warning, "Stereo file with audio only on the right");
    }

    /** Groups values that sit within a tolerance of each other, largest group first. */
    std::vector<std::pair<double, int>> countValues (std::vector<double> values, double tolerance)
    {
        std::vector<std::pair<double, int>> counts;
        std::sort (values.begin(), values.end());
        for (auto v : values)
        {
            if (! counts.empty() && v - counts.back().first <= tolerance)
                ++counts.back().second;
            else
                counts.push_back ({ v, 1 });
        }
        std::stable_sort (counts.begin(), counts.end(), [] (auto& x, auto& y) { return x.second > y.second; });
        return counts;
    }

    void compareFiles (Session& session)
    {
        // Lengths are not compared: stems that stop at different times are normal.
        std::vector<double> rates;
        for (auto& s : session.files)
            if (s.audio.readable)
                rates.push_back (s.audio.sampleRate);

        const auto rateCounts = countValues (rates, 0.5);
        const auto hasMajority = [] (auto& counts, size_t total) { return ! counts.empty() && (size_t) counts[0].second * 2 > total; };

        if (hasMajority (rateCounts, rates.size()))
            session.usualSampleRate = rateCounts[0].first;
        else if (rateCounts.size() > 1)
        {
            juce::StringArray parts;
            for (auto& [rate, count] : rateCounts)
                parts.add (String (count) + " at " + formatRate (rate));
            session.issues.push_back ({ "mixed_sample_rates", Severity::warning,
                                        "Mixed sample rates with no clear majority: " + parts.joinIntoString (", ") });
        }

        for (auto& s : session.files)
        {
            if (! s.audio.readable)
                continue;
            if (session.usualSampleRate > 0 && std::abs (s.audio.sampleRate - session.usualSampleRate) > 0.5)
                s.issues.push_back ({ "sample_rate", Severity::warning,
                                      formatRate (s.audio.sampleRate) + ", but most files are " + formatRate (session.usualSampleRate) });
        }

        for (size_t i = 0; i < session.files.size(); ++i)
        {
            auto& s = session.files[i];
            if (! s.audio.readable || s.audio.isSilent())
                continue;
            for (size_t j = 0; j < i; ++j)
            {
                auto& first = session.files[j];
                if (first.audio.readable && first.audio.audioHash == s.audio.audioHash
                    && first.audio.lengthInSamples == s.audio.lengthInSamples
                    && first.audio.channels == s.audio.channels
                    && juce::approximatelyEqual (first.audio.sampleRate, s.audio.sampleRate))
                {
                    s.issues.push_back ({ "duplicate", Severity::warning, "Same audio as " + first.relativePath });
                    break;
                }
            }
        }
    }
}

Session scanFolder (const File& folder, const NamingRules& rules, const ScanOptions& options)
{
    Session session;
    session.folder = folder;
    session.groups = rules.getGroups();

    for (auto& f : folder.findChildFiles (File::findFiles, options.includeSubfolders))
    {
        if (isHidden (f, folder))
            continue;
        if (! looksLikeAudio (f))
        {
            ++session.otherFiles;
            continue;
        }
        StemFile s;
        s.file = f;
        s.relativePath = f.getRelativePathFrom (folder).replaceCharacter ('\\', '/');
        session.files.push_back (std::move (s));
    }
    // Directory order differs between systems; a fixed order keeps results repeatable.
    std::sort (session.files.begin(), session.files.end(), [] (auto& a, auto& b)
    {
        const auto c = a.relativePath.compareNatural (b.relativePath);
        return c != 0 ? c < 0 : a.relativePath < b.relativePath;
    });

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    int done = 0;
    for (auto& s : session.files)
    {
        if (options.shouldStop && options.shouldStop())
            return session;
        if (options.onProgress)
            options.onProgress (done++, (int) session.files.size(), s.relativePath);
        s.audio = analyzeFile (s.file, formats);
        checkFile (s);
    }

    std::vector<NameInput> inputs;
    for (auto& s : session.files)
    {
        const auto parent = s.file.getParentDirectory();
        inputs.push_back ({ s.file.getFileNameWithoutExtension(), parent == folder ? String() : parent.getFileName() });
    }
    const auto names = parseNames (inputs, rules);
    for (size_t i = 0; i < names.size(); ++i)
        session.files[i].name = names[i];

    const auto rank = [&] (const StemFile& s)
    {
        const auto g = session.groups.indexOf (s.name.group);
        // Files of the same instrument keep the order of any track numbers they came with.
        const auto digits = s.name.original.initialSectionContainingOnly ("0123456789");
        const auto trackNumber = digits.isEmpty() || digits.length() > 3 ? 1000 : digits.getIntValue();
        return std::make_tuple (! s.audio.readable, g < 0 ? session.groups.size() : g, s.name.order, trackNumber);
    };
    std::stable_sort (session.files.begin(), session.files.end(), [&] (auto& a, auto& b)
    {
        const auto ra = rank (a), rb = rank (b);
        return ra != rb ? ra < rb : a.name.cleanName.compareNatural (b.name.cleanName) < 0;
    });

    const auto usable = std::count_if (session.files.begin(), session.files.end(), [] (auto& s) { return s.audio.readable; });
    int number = 0;
    for (auto& s : session.files)
        if (s.audio.readable)
        {
            s.number = ++number;
            s.proposedFileName = String (number).paddedLeft ('0', usable > 99 ? 3 : 2) + "_" + s.name.cleanName
                                 + s.file.getFileExtension().toLowerCase();
        }

    // Runs last so "same audio as" always points to the earlier track.
    compareFiles (session);
    return session;
}

} // namespace mixprep
