#include "Exporter.h"
#include "Align.h"
#include "Buses.h"
#include "AudioFile.h"
#include "Compare.h"
#include "Cuts.h"
#include "Report.h"
#include "SongFile.h"
#include <cmath>
#include <cstring>
#include <limits>

namespace mixprep
{
using juce::File;
using juce::int64;
using juce::String;

namespace
{
    constexpr int blockSize = 65536;
    constexpr double fadeSeconds = 0.03;

    using Reader = std::unique_ptr<juce::AudioFormatReader>;

    /** One block of samples exactly as stored: left-aligned integers, or float bits. */
    struct RawBlock
    {
        /** It can hold more channels than are read. */
        explicit RawBlock (int channels, int held = 0) : data ((size_t) juce::jmax (channels, held), std::vector<int> (blockSize)), numToRead (channels)
        {
            for (auto& d : data)
                pointers.push_back (d.data());
        }
        bool read (juce::AudioFormatReader& r, int64 pos, int n)
        {
            return r.read (pointers.data(), numToRead, pos, n, false);
        }
        std::vector<std::vector<int>> data;
        std::vector<int*> pointers;
        int numToRead;
    };

    float asFloat (int bits)    { float f; std::memcpy (&f, &bits, sizeof (f)); return f; }
    int asBits (float f)        { int b; std::memcpy (&b, &f, sizeof (b)); return b; }

    int scaleSample (int raw, double gain, bool isFloat, int bitDepth)
    {
        if (isFloat)
            return asBits ((float) (asFloat (raw) * gain) + 0.0f);   // + 0 avoids storing -0
        // Round at the file's own bit depth; the writer would otherwise just cut bits off.
        const auto step = (double) (1ll << (32 - bitDepth));
        return (int) ((int64) std::llround (raw / step * gain) * (int64) step);
    }

    /** Trim and polarity for one channel. Trimmed audio is written as float, so it can't clip or lose detail. */
    struct Level
    {
        Level (const ExportedFile& job, int channel, bool sourceIsFloat)
            : trimmed (job.becomesFloat()), isFloat (sourceIsFloat),
              flipped (channel == 1 ? job.flippedRight : job.flippedLeft), gain (faderGain (job.trim) * (flipped ? -1.0f : 1.0f)) {}

        int apply (int raw) const
        {
            if (trimmed)
                return asBits ((isFloat ? asFloat (raw) : (float) ((double) raw / 2147483648.0)) * gain + 0.0f);
            if (! flipped)
                return raw;
            if (isFloat)
                return asBits (-asFloat (raw) + 0.0f);
            return raw == std::numeric_limits<int>::min() ? std::numeric_limits<int>::max() : -raw;     // full scale has no exact opposite
        }
        bool trimmed, isFloat, flipped;
        float gain;
    };

    /** The same, with everything else the mix does. Two channels may come out of one. */
    void applyMix (const SideGains& g, std::vector<std::vector<int>>& data, int from, int to, int n, bool isFloat)
    {
        const auto value = [isFloat] (int raw) { return isFloat ? asFloat (raw) : (float) ((double) raw / 2147483648.0); };
        for (size_t i = 0; i < (size_t) n; ++i)
        {
            const float left = value (data[0][i]), right = from > 1 ? value (data[1][i]) : left;
            data[0][i] = asBits (left * g.left + right * g.leftFromRight + 0.0f);
            if (to > 1)
                data[1][i] = asBits (right * g.right + left * g.rightFromLeft + 0.0f);
            // The mixer only plays the first two. The rest follows along.
            for (int c = 2; c < to; ++c)
                data[(size_t) c][i] = asBits (value (data[(size_t) c][i]) * (std::abs (g.left) > std::abs (g.right) ? g.left : g.right) + 0.0f);
        }
    }

    /** Trim, polarity and width for a whole block, or all of the mix. Writing and checking both use this. */
    void applyLevels (const ExportedFile& job, std::vector<std::vector<int>>& data, int sourceChannels, int n, bool isFloat)
    {
        if (! job.changesLevel())
            return;
        const auto channels = job.channelsFrom (sourceChannels);
        if (job.printed)
            return applyMix (*job.printed, data, sourceChannels, channels, n, isFloat);
        for (int c = 0; c < channels; ++c)
        {
            const Level level (job, c, isFloat);
            auto& d = data[(size_t) c];
            std::transform (d.begin(), d.begin() + n, d.begin(), [&] (int raw) { return level.apply (raw); });
        }
        if (job.changesWidth() && channels == 2)
        {
            const WidthShares share (job.width);
            for (size_t i = 0; i < (size_t) n; ++i)
            {
                const float left = asFloat (data[0][i]), right = asFloat (data[1][i]);
                data[0][i] = asBits (left * share.own + right * share.other + 0.0f);
                data[1][i] = asBits (right * share.own + left * share.other + 0.0f);
            }
        }
    }

    /** Gain at a position inside a gap: a short fade at each edge, silence between.
        A gap that touches the start or end of the file needs no fade there. */
    double gapGain (const SampleRange& gap, int64 pos, int64 fileLength, int64 fade)
    {
        double gain = 0;
        if (gap.getStart() > 0 && pos - gap.getStart() < fade)
            gain = 1.0 - (double) (pos - gap.getStart() + 1) / (double) fade;
        if (gap.getEnd() < fileLength && gap.getEnd() - pos <= fade)
            gain = juce::jmax (gain, 1.0 - (double) (gap.getEnd() - pos) / (double) fade);
        return gain;
    }

    /** Calls fn (gap, first, last) for the part of every gap inside a block. */
    template <typename Fn>
    void forGapsInBlock (const std::vector<SampleRange>& gaps, int64 pos, int n, Fn&& fn)
    {
        for (auto& g : gaps)
        {
            const auto part = g.getIntersectionWith ({ pos, pos + n });
            if (! part.isEmpty())
                fn (g, (int) (part.getStart() - pos), (int) (part.getEnd() - pos));
        }
    }

    /** Like File::hasIdenticalContentTo, which is slow for big files on Windows: it reads 4 KB at a time. */
    bool sameContent (const File& a, const File& b)
    {
        juce::FileInputStream inA (a), inB (b);
        if (! inA.openedOk() || ! inB.openedOk() || inA.getTotalLength() != inB.getTotalLength())
            return false;

        constexpr int bigBlock = 1 << 20;
        juce::HeapBlock<char> dataA (bigBlock), dataB (bigBlock);
        for (auto left = inA.getTotalLength(); left > 0;)
        {
            const auto n = (int) juce::jmin ((int64) bigBlock, left);
            if (inA.read (dataA, n) != n || inB.read (dataB, n) != n || std::memcmp (dataA, dataB, (size_t) n) != 0)
                return false;
            left -= n;
        }
        return true;
    }

    String copyExactly (const File& from, const File& to)
    {
        if (! from.copyFileTo (to))
            return "Couldn't be copied; check that the drive isn't full or read-only";
        if (! sameContent (from, to))
            return "The copy didn't match the original";
        return {};
    }

    String writeProcessed (juce::AudioFormatReader& reader, const File& to, const ExportedFile& job)
    {
        const auto inChannels = (int) reader.numChannels, outChannels = job.channelsFrom (inChannels);
        const auto bits = (int) reader.bitsPerSample;
        const auto length = reader.lengthInSamples;
        const auto fade = (int64) (reader.sampleRate * fadeSeconds);
        const bool isFloat = reader.usesFloatingPointData, trimmed = job.becomesFloat();

        std::unordered_map<String, String> metadata;
        for (auto& key : reader.metadataValues.getAllKeys())
            metadata[key] = reader.metadataValues[key];

        auto options = juce::AudioFormatWriterOptions()
                           .withSampleRate (reader.sampleRate)
                           .withNumChannels (outChannels)
                           .withBitsPerSample (trimmed ? 32 : bits)
                           .withMetadataValues (metadata)
                           .withSampleFormat (isFloat || trimmed ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                      : juce::AudioFormatWriterOptions::SampleFormat::integral);
        if (outChannels > 2)
            options = options.withChannelLayout (reader.getChannelLayout());

        const String cantWrite ("Couldn't be written; check that the drive isn't full or read-only");
        auto file = to.createOutputStream();
        if (file == nullptr)
            return cantWrite;
        auto* fileStatus = file.get();
        std::unique_ptr<juce::OutputStream> stream = std::move (file);
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, options);
        if (writer == nullptr)
            return cantWrite;

        RawBlock block (inChannels, outChannels);
        for (int64 pos = 0; pos < length; pos += blockSize)
        {
            const auto n = (int) juce::jmin ((int64) blockSize, length - pos);
            const auto from = pos - job.shift;          // where this sound is in the source; there is silence around it
            if (! block.read (reader, from, n))
                return "Couldn't be read all the way through";

            forGapsInBlock (job.muted, from, n, [&] (const SampleRange& g, int first, int last)
            {
                for (int i = first; i < last; ++i)
                {
                    const auto gain = gapGain (g, from + i, length, fade);
                    for (int c = 0; c < inChannels; ++c)
                        block.data[(size_t) c][(size_t) i] = scaleSample (block.data[(size_t) c][(size_t) i], gain, isFloat, bits);
                }
            });

            applyLevels (job, block.data, inChannels, n, isFloat);

            std::vector<const int*> out (block.pointers.begin(), block.pointers.begin() + outChannels);
            out.push_back (nullptr);
            if (! writer->write (out.data(), n) || fileStatus->getStatus().failed())
                return cantWrite;
        }
        return {};
    }

    /** Reads the new file back: same length and rate, every sample outside the gaps as it should be. */
    String checkProcessed (juce::AudioFormatReader& source, const File& written, const ExportedFile& job)
    {
        const Reader result (juce::WavAudioFormat().createReaderFor (std::make_unique<LargeReads> (written).release(), true));
        const auto inChannels = (int) source.numChannels, outChannels = job.channelsFrom (inChannels);
        const bool trimmed = job.becomesFloat();

        if (result == nullptr || result->lengthInSamples != source.lengthInSamples
            || (int) result->numChannels != outChannels || result->bitsPerSample != (trimmed ? 32u : source.bitsPerSample)
            || result->usesFloatingPointData != (trimmed || source.usesFloatingPointData)
            || ! juce::approximatelyEqual (result->sampleRate, source.sampleRate))
            return "The new file didn't match the original's length or format";

        RawBlock before (inChannels, outChannels), after (outChannels);
        for (int64 pos = 0; pos < source.lengthInSamples; pos += blockSize)
        {
            const auto n = (int) juce::jmin ((int64) blockSize, source.lengthInSamples - pos);
            const auto from = pos - job.shift;
            if (! before.read (source, from, n) || ! after.read (*result, pos, n))
                return "Couldn't be read back";

            // Blank out the gaps on both sides; whatever is left has to be identical.
            forGapsInBlock (job.muted, from, n, [&] (const SampleRange&, int first, int last)
            {
                for (auto* block : { &before, &after })
                    for (auto& channel : block->data)
                        std::fill (channel.begin() + first, channel.begin() + last, 0);
            });
            applyLevels (job, before.data, inChannels, n, source.usesFloatingPointData);
            for (size_t c = 0; c < (size_t) outChannels; ++c)
            {
                const auto& expected = before.data[c];
                const auto same = [&] (int a, int b) { return a == b || (trimmed && juce::exactlyEqual (asFloat (a), asFloat (b))); };   // -0 is 0
                if (! std::equal (after.data[c].begin(), after.data[c].begin() + n, expected.begin(), same))
                    return "The audio changed where it shouldn't have";
            }
        }
        return {};
    }

    bool isSameOrInside (const File& f, const File& folder)  { return f == folder || f.isAChildOf (folder); }

    constexpr const char* reportName = "MixPrep report.txt";
    constexpr const char* workMarker = "MixPrep is working here.txt";
    constexpr const char* mutedFolder = "Muted";
    constexpr const char* roughMixName = "Rough mix.wav";
    constexpr const char* mixSheetName = "Mix sheet.txt";

    /** What an earlier export put in this folder, according to its own report. */
    juce::StringArray listPreviousExport (const File& folder)
    {
        juce::StringArray files;
        const auto report = folder.getChildFile (reportName);
        const auto lines = juce::StringArray::fromLines (report.loadFileAsString());
        if (! lines[0].startsWith ("MixPrep ") || ! lines[0].contains ("export report"))
            return files;

        files.add (reportName);
        for (auto& line : lines)
        {
            for (auto* kind : { "Song file with folder tracks: ", "Song file for Reaper: ", "Rough mix: ", "Mix sheet: " })
                if (line.startsWith (kind))
                    files.add (line.fromFirstOccurrenceOf (kind, false, false).trimCharactersAtEnd ("."));
            if (line.startsWith ("  ") && line.contains ("   from ") && (line.substring (2, 3).containsOnly ("0123456789") || line.startsWith (String ("  ") + mutedFolder + "/")))
                files.add (line.upToFirstOccurrenceOf ("   from ", false, false).trim());
        }
        // The song name loses its full stop above, so this only needs to guard against odd paths.
        for (int i = files.size(); --i >= 0;)
            if (files[i].contains ("..") || ! folder.getChildFile (files[i]).isAChildOf (folder)
                || (files[i].endsWith (".rpp") && isSavedInReaper (folder.getChildFile (files[i]))))
                files.remove (i);
        return files;
    }

    /** The song's folder, according to the report of an export, or nothing. */
    File exportedFrom (const File& folder)
    {
        const auto lines = juce::StringArray::fromLines (folder.getChildFile (reportName).loadFileAsString());
        const auto from = lines[1].fromFirstOccurrenceOf ("From: ", false, false).trim();
        return lines[0].startsWith ("MixPrep ") && File::isAbsolutePath (from) ? File (from) : File();
    }

    /** Moves files one by one and can put them all back. */
    struct Mover
    {
        bool move (const File& from, const File& to)
        {
            if (! to.getParentDirectory().createDirectory() || to.exists() || ! from.moveFileTo (to))
                return false;
            done.push_back ({ from, to });
            return true;
        }
        void undo()
        {
            for (auto it = done.rbegin(); it != done.rend(); ++it)
                it->second.moveFileTo (it->first);
            done.clear();
        }
        std::vector<std::pair<File, File>> done;
    };

    /** Swaps the finished files in. Old files are set aside first, so a file that is in use
        stops everything before any harm is done. */
    bool swapIn (const File& finished, const File& destination, const File& setAside)
    {
        if (! destination.createDirectory())
            return false;
        const auto fresh = finished.findChildFiles (File::findFiles, true);
        auto old = listPreviousExport (destination);
        for (auto& f : fresh)
            old.addIfNotAlreadyThere (f.getRelativePathFrom (finished).replaceCharacter ('\\', '/'), true);

        Mover mover;
        std::vector<File> oldFolders;
        for (auto& name : old)
        {
            const auto file = destination.getChildFile (name);
            if (! file.existsAsFile())
                continue;
            if (! mover.move (file, setAside.getChildFile (name)))
            {
                mover.undo();
                return false;
            }
            oldFolders.push_back (file.getParentDirectory());
        }
        for (auto& f : fresh)
            if (! mover.move (f, destination.getChildFile (f.getRelativePathFrom (finished))))
            {
                mover.undo();
                return false;
            }

        for (auto& folder : oldFolders)
            if (folder != destination && folder.isDirectory()
                && folder.getNumberOfChildFiles (File::findFilesAndDirectories) == 0)
                folder.deleteFile();
        return true;
    }

    /** The marker goes last: if a file is still open and the folder has to stay for now,
        the next export can recognise it and clean it up. */
    bool removeWorkFolder (const File& work)
    {
        const bool emptied = work.getChildFile ("new").deleteRecursively() && work.getChildFile ("old").deleteRecursively();
        return emptied && work.getChildFile (workMarker).deleteFile() && work.deleteFile();
    }

    /** Cleans up after an export that was closed half-way, and never touches a folder that isn't ours. */
    File chooseWorkFolder (const File& destination)
    {
        const auto base = destination.getSiblingFile (destination.getFileName() + " (working)");
        auto work = base;
        for (int n = 2; work.exists(); ++n)
        {
            if (work.getChildFile (workMarker).existsAsFile() && removeWorkFolder (work))
                break;
            work = base.getSiblingFile (base.getFileName() + " " + String (n));
        }
        return work;
    }

    File nextFreeName (const File& folder)
    {
        for (int n = 2;; ++n)
            if (const auto f = folder.getSiblingFile (folder.getFileName() + " " + String (n)); ! f.exists())
                return f;
    }

    /** With Main all the way down everything would be silent, and nobody means to export that. */
    std::vector<SideGains> gainsForExport (const Session& session)
    {
        if (session.mainFader > faderOff)
            return gainsInMix (session);
        auto other = session;
        other.mainFader = 0;
        return gainsInMix (other);
    }

    /** inMix: everything the mix does to it, when that is to be printed. */
    ExportedFile exportFile (const StemFile& stem, const File& folder, const String& subfolder, std::optional<SideGains> inMix, const ExportOptions& options, juce::AudioFormatManager& formats)
    {
        ExportedFile job;
        job.stem = &stem;
        job.off = inMix && isOff (*inMix);
        job.fileName = (job.off ? String (mutedFolder) + "/" : subfolder) + stem.proposedFileName;
        if (job.off || (inMix && isUnity (*inMix)) || stem.audio.isSilent())
            inMix.reset();

        const bool silent = stem.audio.isSilent();
        const bool flipLeft = stem.mix.flipLeft && ! silent, flipRight = stem.audio.channels == 2 && stem.mix.flipRight && ! silent;
        const auto trim = silent ? 0.0f : stem.mix.trim;
        // With the same audio on both sides, there is no width to change.
        const auto width = silent || stem.audio.channels != 2 || (stem.audio.stereo == StereoKind::identical && flipLeft == flipRight) ? 1.0f : stem.mix.width;
        const bool wantsLevel = inMix || flipLeft || flipRight || ! juce::exactlyEqual (trim, 0.0f) || ! juce::exactlyEqual (width, 1.0f);
        // With one side upside down, or louder than the other, the two aren't the same any more.
        const bool wantsMono = options.fakeStereoToMono && stem.audio.stereo == StereoKind::identical && flipLeft == flipRight
                               && (! inMix || std::abs (inMix->left + inMix->leftFromRight - inMix->right - inMix->rightFromLeft) < 1.0e-6f);
        // With a song file the audio stays whole, and only the clips are shorter.
        const bool hasClips = options.songFile || options.reaperFile;
        if (options.cuts && hasClips)
            job.parts = partsInSong (stem);
        const auto gaps = options.cuts && ! hasClips ? gapsBetween (stem.parts, stem.audio) : std::vector<SampleRange>();
        const bool wantsMute = ! gaps.empty() || (options.muteGaps && ! stem.audio.isSilent());

        const auto shift = silent ? 0 : stem.shift;
        if (wantsMono || wantsMute || wantsLevel || shift != 0)
        {
            const Reader reader = openAudioFile (stem.file, formats);
            if (reader == nullptr || reader->lengthInSamples != stem.audio.lengthInSamples)
            {
                job.error = "Changed or disappeared after it was scanned; scan again";
                return job;
            }

            if (! gaps.empty())
                job.muted = gaps;
            else if (wantsMute)
            {
                const auto noise = findNoiseGaps (*reader);
                if (! noise)
                {
                    job.error = "Couldn't be read all the way through";
                    return job;
                }
                job.muted = *noise;
            }
            job.madeMono = wantsMono;
            job.shift = shift;
            job.trim = trim;
            job.width = width;
            job.flippedLeft = flipLeft;
            job.flippedRight = flipRight;
            job.printed = inMix;

            if (! job.isExactCopy())
            {
                if (juce::WavAudioFormat().getPossibleBitDepths().contains ((int) reader->bitsPerSample))
                {
                    job.fileName = job.fileName.upToLastOccurrenceOf (".", false, false) + ".wav";
                    const auto target = folder.getChildFile (job.fileName);
                    job.error = writeProcessed (*reader, target, job);
                    if (job.error.isEmpty())
                        job.error = checkProcessed (*reader, target, job);
                    if (job.error.isNotEmpty())
                        target.deleteFile();
                    return job;
                }
                job.note = String ((int) reader->bitsPerSample) + "-bit files can't be processed, so this is an exact copy";
                job.madeMono = false;
                job.shift = 0;
                job.muted.clear();
                if (! job.parts.empty())
                    job.parts = stem.parts;
                job.trim = 0;
                job.width = 1;
                job.flippedLeft = job.flippedRight = false;
                job.printed.reset();
            }
        }

        const auto target = folder.getChildFile (job.fileName);
        job.error = copyExactly (stem.file, target);
        if (job.error.isNotEmpty())
            target.deleteFile();
        return job;
    }
}

int ExportResult::numFailed() const
{
    return (int) std::count_if (files.begin(), files.end(), [] (auto& f) { return f.error.isNotEmpty(); });
}

File suggestExportFolder (const Session& session)
{
    return session.folder.getParentDirectory().getChildFile (session.folder.getFileName() + " - Mix Prep");
}

File exportFolderIn (const File& parent, const Session& session)
{
    const auto usual = parent.getChildFile (suggestExportFolder (session).getFileName());
    File firstFree;
    for (int n = 1;; ++n)
    {
        const auto folder = n == 1 ? usual : usual.getSiblingFile (usual.getFileName() + " " + String (n));
        if (exportedFrom (folder) == session.folder)
            return folder;
        const bool isThere = folder.exists();
        if (firstFree == File() && (! isThere || (folder.isDirectory() && folder.getNumberOfChildFiles (File::findFilesAndDirectories) == 0)))
            firstFree = folder;
        if (! isThere)
            return firstFree;
    }
}

ExportResult exportSession (const Session& session, const File& destination, const ExportOptions& options)
{
    ExportResult result;
    result.folder = destination;

    // Replacing files must never be able to reach the originals.
    if (isSameOrInside (destination, session.folder) || session.folder.isAChildOf (destination))
        result.error = "Choose an export folder that isn't inside the stems folder or around it, so your originals stay safe";
    else if (destination.existsAsFile())
        result.error = "There is a file, not a folder, at " + destination.getFullPathName();
    if (result.error.isNotEmpty())
        return result;

    int total = 0;
    int64 bytes = 0;
    double longest = 0;
    const bool print = options.printMix && ! options.songFile && ! options.reaperFile;
    for (auto& s : session.files)
        if (s.number > 0)
        {
            ++total;
            // A FLAC or MP3 can grow when it is saved as WAV.
            // Trimmed files are 32-bit, and so are those with another width.
            const auto bits = ! print && juce::exactlyEqual (s.mix.trim, 0.0f) && juce::exactlyEqual (s.mix.width, 1.0f) ? s.audio.bitDepth : 32;
            bytes += juce::jmax (s.file.getSize(), s.audio.lengthInSamples * (print ? juce::jmax (2, s.audio.channels) : s.audio.channels) * bits / 8);
            longest = juce::jmax (longest, s.audio.seconds());
        }
    if (total == 0)
    {
        result.error = "There are no usable audio files to export";
        return result;
    }

    // Everything is made in a work folder next to the destination, so moving it in is instant.
    const auto work = chooseWorkFolder (destination);
    const auto finished = work.getChildFile ("new");
    if (const auto created = finished.createDirectory(); created.failed())
    {
        result.error = "Couldn't create " + finished.getFullPathName() + ": " + created.getErrorMessage();
        return result;
    }
    work.getChildFile (workMarker).replaceWithText ("This folder is temporary. MixPrep deletes it when the export is done.\n");
    result.folder = finished;

    if (options.songFile)
        bytes *= 2;     // it holds its own copy of the audio
    if (options.roughMix)
        bytes += (int64) (longest * rateOfMix (session)) * 2 * (int64) sizeof (float);
    if (const auto space = finished.getBytesFreeOnVolume(); space > 0 && space < bytes)
    {
        removeWorkFolder (work);
        result.error = "Not enough disk space: needs " + File::descriptionOfSizeInBytes (bytes)
                       + ", but only " + File::descriptionOfSizeInBytes (space) + " is free. "
                         "Older \"Mix Prep\" folders you no longer need are a good place to start";
        return result;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const auto stopIfAsked = [&]
    {
        if (! options.shouldStop || ! options.shouldStop())
            return false;
        removeWorkFolder (work);
        result.files.clear();
        result.folder = destination;
        result.error = "Stopped. Nothing was exported";
        return true;
    };
    // Steps: the stems, a few for the mix, and the stems again for a song file.
    const auto mixSteps = options.roughMix ? juce::jmax (1, total / 4) : 0, steps = total + mixSteps + (options.songFile ? total : 0);
    result.printedMix = print;
    const auto inMix = print || options.roughMix ? gainsForExport (session) : std::vector<SideGains>();
    String group, subfolder;
    int folderNumber = 0;
    for (auto& s : session.files)
        if (s.number > 0)
        {
            if (stopIfAsked())
                return result;
            if (options.onProgress)
                options.onProgress ((int) result.files.size(), steps, s.proposedFileName);

            std::optional<SideGains> own;
            if (print)
                own = inMix[(size_t) (&s - session.files.data())];
            if (own && isOff (*own))
                finished.getChildFile (mutedFolder).createDirectory();
            else if (options.groupFolders && (folderNumber == 0 || s.name.group != group))
            {
                group = s.name.group;
                const auto name = File::createLegalFileName (groupName (session, group)).trimCharactersAtEnd (". ");
                subfolder = (String (++folderNumber).paddedLeft ('0', 2) + " " + name).trimEnd() + "/";
                finished.getChildFile (subfolder.dropLastCharacters (1)).createDirectory();
            }
            result.files.push_back (exportFile (s, finished, subfolder, own, options, formats));
        }

    if (options.roughMix)
    {
        result.roughMixError = result.numFailed() > 0 ? String ("Not every stem could be read")
                                                      : writeMix (session, inMix, finished.getChildFile (roughMixName), [&] (double done)
        {
            if (options.onProgress)
                options.onProgress (total + juce::jmin (mixSteps - 1, (int) (done * mixSteps)), steps, "rough mix");
        }, options.shouldStop, options.cuts);
        if (stopIfAsked())
            return result;
        if (result.roughMixError.isNotEmpty())
            finished.getChildFile (roughMixName).deleteFile();
    }

    const auto song = File::createLegalFileName (session.folder.getFileName());
    auto songName = song + (options.songFile ? ".dawproject" : ".rpp");
    if (options.reaperFile)     // somebody's work in Reaper is never replaced
        for (int n = 2; isSavedInReaper (destination.getChildFile (songName)); ++n)
            songName = song + " " + String (n) + ".rpp";
    if (options.songFile)
    {
        auto own = options;
        own.onProgress = [&] (int done, int, const String& name)
        {
            if (options.onProgress)
                options.onProgress (total + mixSteps + done, steps, name);
        };
        result.songFileError = writeSongFile (session, result, finished.getChildFile (songName), own);
        if (stopIfAsked())
            return result;
    }
    else if (options.reaperFile)
        result.songFileError = writeReaperFile (session, result, finished.getChildFile (songName));

    if (options.mixSheet && ! finished.getChildFile (mixSheetName).replaceWithText (makeMixSheet (session, result, options.notes), false, false, "\r\n"))
    {
        removeWorkFolder (work);
        result.files.clear();
        result.folder = destination;
        result.error = "The mix sheet couldn't be written; check that the drive isn't full";
        return result;
    }

    // An incomplete export doesn't push out a complete one.
    const bool hadPrevious = ! listPreviousExport (destination).isEmpty();
    const bool mayReplace = result.succeeded() || ! hadPrevious;
    result.folder = destination;
    if (mayReplace && swapIn (finished, destination, work.getChildFile ("old")))
        result.replacedPrevious = hadPrevious;
    else
    {
        result.previousInUse = mayReplace;
        result.folder = nextFreeName (destination);
        if (! swapIn (finished, result.folder, work.getChildFile ("old")))
        {
            result.error = "The export is finished, but couldn't be moved into place. You'll find it in " + finished.getFullPathName();
            return result;
        }
    }
    removeWorkFolder (work);

    if ((options.songFile || options.reaperFile) && result.songFileError.isEmpty())
        result.songFile = result.folder.getChildFile (songName);
    if (options.roughMix && result.roughMixError.isEmpty())
        result.roughMix = result.folder.getChildFile (roughMixName);
    if (options.mixSheet)
        result.mixSheet = result.folder.getChildFile (mixSheetName);
    result.folder.getChildFile (reportName).replaceWithText (makeExportReport (session, result), false, false, "\r\n");
    return result;
}

} // namespace mixprep
