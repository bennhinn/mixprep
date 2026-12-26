#include "Mix.h"
#include "Buses.h"
#include "SongFile.h"
#include "Align.h"
#include "StoredZip.h"

namespace mixprep
{
using juce::String;
using juce::XmlElement;

String groupColour (int groupIndex)
{
    static const char* const colours[] = { "#d9534f", "#e8833a", "#e0b83c", "#7fb548", "#3fae8a", "#3aa6c9",
                                           "#4f7fd9", "#8a6bd1", "#c85fb0", "#8c97a5", "#6b7280" };
    return groupIndex < 0 ? String ("#a0a0a0") : String (colours[groupIndex % (int) std::size (colours)]);
}

namespace
{
    struct Ids
    {
        String next()  { return "id" + String (count++); }
        int count = 0;
    };

    XmlElement* addTrack (XmlElement& parent, Ids& ids, const String& name, const String& content, const String& colour)
    {
        auto* t = parent.createNewChildElement ("Track");
        t->setAttribute ("contentType", content);
        t->setAttribute ("loaded", "true");
        t->setAttribute ("id", ids.next());
        t->setAttribute ("name", name);
        if (colour.isNotEmpty())
            t->setAttribute ("color", colour);
        return t;
    }

    XmlElement* addChannel (XmlElement& parent, Ids& ids, int audioChannels, const String& role, const String& id, const String& destination,
                            float fader = 0, float pan = 0, bool mute = false)
    {
        auto* c = parent.createNewChildElement ("Channel");
        c->setAttribute ("audioChannels", audioChannels);
        if (destination.isNotEmpty())
            c->setAttribute ("destination", destination);
        c->setAttribute ("role", role);
        c->setAttribute ("solo", "false");
        c->setAttribute ("id", id);

        const auto addValue = [&] (const char* tag, const char* min, const char* max, const char* unit, const String& value)
        {
            auto* e = c->createNewChildElement (tag);
            if (max != nullptr)
            {
                e->setAttribute ("max", max);
                e->setAttribute ("min", min);
                e->setAttribute ("unit", unit);
            }
            e->setAttribute ("value", value);
            e->setAttribute ("id", ids.next());
            e->setAttribute ("name", tag);
        };
        addValue ("Mute", nullptr, nullptr, nullptr, mute ? "true" : "false");
        addValue ("Pan", "0", "1", "normalized", String ((pan + 1.0f) / 2.0f));
        const auto volume = faderGain (fader);
        addValue ("Volume", "0", volume > 2.0f ? "3.1623" : "2", "linear", String (volume));
        return c;
    }

    String audioPath (const ExportedFile& f)
    {
        // Always forward slashes, on Windows too.
        return "audio/" + f.fileName.fromLastOccurrenceOf ("/", false, false);
    }

    void addStem (XmlElement& folder, XmlElement& lanes, Ids& ids, const ExportedFile& f, const String& colour, const String& output)
    {
        const auto& audio = f.stem->audio;
        auto* track = addTrack (folder, ids, f.stem->name.cleanName, "audio", f.stem->colour.isNotEmpty() ? f.stem->colour : colour);
        const auto channels = f.madeMono ? 1 : audio.channels;
        addChannel (*track, ids, channels, "regular", ids.next(), output, f.stem->mix.fader, f.stem->mix.pan, f.stem->mix.mute);

        auto* lane = lanes.createNewChildElement ("Lanes");
        lane->setAttribute ("track", track->getStringAttribute ("id"));
        lane->setAttribute ("id", ids.next());
        auto* clips = lane->createNewChildElement ("Clips");
        clips->setAttribute ("id", ids.next());
        for (auto& part : f.clips())
        {
            // Every clip has the whole file behind it, and starts as far into it as into the song.
            auto* clip = clips->createNewChildElement ("Clip");
            clip->setAttribute ("time", part.getStart());
            clip->setAttribute ("duration", part.getLength());
            clip->setAttribute ("contentTimeUnit", "seconds");
            clip->setAttribute ("playStart", part.getStart());
            clip->setAttribute ("name", f.stem->name.cleanName);

            auto* content = clip->createNewChildElement ("Audio");
            content->setAttribute ("timeUnit", "seconds");
            content->setAttribute ("channels", channels);
            content->setAttribute ("duration", audio.seconds());
            content->setAttribute ("sampleRate", juce::roundToInt (audio.sampleRate));
            content->setAttribute ("id", ids.next());
            auto* file = content->createNewChildElement ("File");
            file->setAttribute ("path", audioPath (f));
            file->setAttribute ("external", "false");
        }
    }

    std::unique_ptr<XmlElement> makeProject (const Session& session, const ExportResult& result, bool withBuses)
    {
        auto project = std::make_unique<XmlElement> ("Project");
        project->setAttribute ("version", "1.0");
        auto* app = project->createNewChildElement ("Application");
        app->setAttribute ("name", "MixPrep");
        app->setAttribute ("version", MIXPREP_VERSION);

        Ids ids;
        auto* transport = project->createNewChildElement ("Transport");
        auto* tempo = transport->createNewChildElement ("Tempo");
        tempo->setAttribute ("max", "666");
        tempo->setAttribute ("min", "20");
        tempo->setAttribute ("unit", "bpm");
        tempo->setAttribute ("value", session.tempo.isKnown() ? tempoText (session.tempo.bpm) : String ("120"));
        tempo->setAttribute ("id", ids.next());
        tempo->setAttribute ("name", "Tempo");
        auto* signature = transport->createNewChildElement ("TimeSignature");
        signature->setAttribute ("denominator", session.tempo.unit);
        signature->setAttribute ("numerator", session.tempo.beats);
        signature->setAttribute ("id", ids.next());

        auto* structure = project->createNewChildElement ("Structure");
        auto* arrangement = project->createNewChildElement ("Arrangement");
        arrangement->setAttribute ("id", ids.next());
        auto* lanes = arrangement->createNewChildElement ("Lanes");
        lanes->setAttribute ("timeUnit", "seconds");    // so the tempo has no say in where clips sit
        lanes->setAttribute ("id", ids.next());

        const auto masterId = ids.next();
        for (auto& group : shownGroups (session))
        {
            std::vector<const ExportedFile*> stems;
            for (auto& f : result.files)
                if (f.error.isEmpty() && busOf (session, *f.stem) == (group.isEmpty() ? session.groups.size() : session.groups.indexOf (group)))
                    stems.push_back (&f);
            if (stems.empty() && ! isOwnGroup (group))
                continue;               // an empty one that the user made is there for a reason

            const auto colour = colourOfGroup (session, group);
            auto* folder = addTrack (*structure, ids, groupName (session, group), "tracks", colour);
            auto output = masterId;
            if (withBuses)
            {
                // The bus has to be the folder's own channel. Studio One doesn't pick up
                // buses written as separate top-level channels, though the format allows it.
                output = ids.next();
                const auto found = session.buses.find (group);
                const auto busMix = found != session.buses.end() ? found->second : BusSettings();
                auto* bus = addChannel (*folder, ids, 2, "submix", output, masterId, busMix.fader, busMix.pan, busMix.mute);
                bus->setAttribute ("name", busName (session, group));
                bus->setAttribute ("color", colour);
            }
            for (auto* f : stems)
                addStem (*folder, *lanes, ids, *f, colour, output);
        }

        auto* master = addTrack (*structure, ids, "Master", "audio", {});
        addChannel (*master, ids, 2, "master", masterId, {}, session.mainFader);
        project->createNewChildElement ("Scenes");
        return project;
    }
}

String writeSongFile (const Session& session, const ExportResult& result, const juce::File& destination, const ExportOptions& options)
{
    juce::int64 bytes = 0;
    for (auto& f : result.files)
        if (f.error.isEmpty())
            bytes += result.folder.getChildFile (f.fileName).getSize();
    if (bytes > StoredZip::maxSize)
        return "The song is over 4 GB, which is too big for one song file; use the folders instead";

    StoredZip zip (destination);
    const auto addXml = [&] (const XmlElement& xml, const char* name)
    {
        juce::MemoryOutputStream text;
        xml.writeTo (text, XmlElement::TextFormat().withoutHeader());
        const auto full = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" + text.toUTF8() + "\n";
        juce::MemoryInputStream in (full.toRawUTF8(), full.getNumBytesAsUTF8(), false);
        return zip.add (name, in);
    };

    XmlElement meta ("MetaData");
    meta.createNewChildElement ("Title")->addTextElement (session.folder.getFileName());
    bool ok = addXml (*makeProject (session, result, options.groupBuses), "project.xml") && addXml (meta, "metadata.xml");
    const auto total = (int) result.files.size();
    for (int i = 0; ok && i < total; ++i)
    {
        const auto& f = result.files[(size_t) i];
        if (options.onProgress)
            options.onProgress (i, total, "song file, " + f.stem->name.cleanName);
        if (f.error.isEmpty())
            ok = zip.add (audioPath (f), result.folder.getChildFile (f.fileName), options.shouldStop);
    }
    ok = zip.finish() && ok;

    // Every entry has to be there again, at its full size, before calling it done.
    const juce::ZipFile check (destination);
    int found = 0, expected = 0;
    for (auto& f : result.files)
        if (f.error.isEmpty())
        {
            ++expected;
            if (auto* entry = check.getEntry (audioPath (f)))
                found += entry->uncompressedSize == result.folder.getChildFile (f.fileName).getSize();
        }
    if (! ok || found != expected || check.getEntry ("project.xml") == nullptr)
    {
        destination.deleteFile();
        return "The song file couldn't be written; check that the drive isn't full";
    }
    return {};
}

} // namespace mixprep
