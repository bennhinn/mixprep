#include "SongMemory.h"
#include "Buses.h"
#include "Exporter.h"
#include "SessionEditor.h"
#include <algorithm>
#include <cmath>

namespace mixprep
{
using juce::File;
using juce::String;

namespace
{
    constexpr size_t mostSongs = 200;
    constexpr size_t mostParts = 5;
    /** Instead of an exportId, for a song from before there was a list. */
    constexpr const char* unknown = "?";

    String contentOf (const Session& session)
    {
        juce::uint64 sum = 0;
        for (auto& s : session.files)
            if (s.audio.readable)
                sum += s.audio.audioHash ^ (juce::uint64) s.audio.lengthInSamples;      // in any order
        return String::toHexString ((juce::int64) sum);
    }

    int numUsable (const Session& session)
    {
        return (int) std::count_if (session.files.begin(), session.files.end(), [] (auto& s) { return s.audio.readable; });
    }

    /** The groups with the most stems, in track order. */
    std::vector<KnownSong::Part> keepLargest (std::vector<std::pair<int, KnownSong::Part>> groups)
    {
        while (groups.size() > mostParts)
            groups.erase (std::min_element (groups.begin(), groups.end(), [] (auto& a, auto& b) { return a.first <= b.first; }));
        std::vector<KnownSong::Part> parts;
        for (auto& g : groups)
            parts.push_back (g.second);
        return parts;
    }

    std::vector<KnownSong::Part> partsOf (const Session& session)
    {
        double longest = 0;
        for (auto& s : session.files)
            longest = juce::jmax (longest, s.audio.seconds());
        std::vector<std::pair<int, KnownSong::Part>> groups;
        for (auto& s : session.files)
        {
            if (! s.audio.readable)
                continue;
            if (groups.empty() || groups.back().second.group != s.name.group)
                groups.push_back ({ 0, { s.name.group, 1, 0, isOwnGroup (s.name.group) ? colourOfGroup (session, s.name.group) : String() } });
            auto& [count, part] = groups.back();
            ++count;

            // From the first to the last place where something can be heard.
            const auto& o = s.audio.overview;
            const auto heard = [&] (const juce::Range<float>& r) { return juce::jmax (r.getEnd(), -r.getStart()) > juce::jmax (0.001f, 0.05f * s.audio.peak); };
            const auto first = std::find_if (o.begin(), o.end(), heard);
            if (first == o.end())
                continue;
            const auto last = std::find_if (o.rbegin(), o.rend(), heard).base();
            const auto whole = (float) (s.audio.seconds() / longest) / (float) o.size();
            part.start = juce::jmin (part.start, (float) (first - o.begin()) * whole);
            part.end = juce::jmax (part.end, (float) (last - o.begin()) * whole);
        }
        for (auto& [count, part] : groups)
            if (part.start >= part.end)
                part.start = part.end = 0;
            else
                for (auto* v : { &part.start, &part.end })
                    *v = std::round (*v * 100.0f) / 100.0f;
        return keepLargest (std::move (groups));
    }

    /** Whether these are the stems that the changes were made to. */
    bool belongsTo (const juce::var& saved, const Session& session, bool sure)
    {
        const auto* stems = saved["stems"].getArray();
        if (stems == nullptr || stems->isEmpty())
            return false;
        int same = 0, named = 0;
        bool heard = true;
        for (auto& entry : *stems)
        {
            const auto audio = entry["audio"].toString();
            heard = heard && audio.isNotEmpty();
            for (auto& s : session.files)
                if (s.audio.readable && s.audio.audioHash != 0 && audio == String::toHexString ((juce::int64) s.audio.audioHash))
                {
                    ++same;
                    break;
                }
            for (auto& s : session.files)
                if (s.audio.readable && s.relativePath == entry["file"].toString())
                {
                    ++named;
                    break;
                }
        }
        const auto all = stems->size(), here = numUsable (session);
        if (sure)       // the user said so, unless it is clearly something else
            return 2 * juce::jmax (same, named) >= all && 4 * juce::jmax (same, named) >= here;
        if (heard)
            return 4 * same >= 3 * all && 2 * same >= here;
        // Older versions only wrote down names. "Kick" and "Bass" are in many songs, so the folder's own name counts too.
        return named == all && here == all && File (saved["folder"].toString()).getFileName() == session.folder.getFileName();
    }

    KnownSong* find (std::vector<KnownSong>& songs, const File& folder)
    {
        const auto it = std::find_if (songs.begin(), songs.end(), [&] (auto& s) { return s.folder == folder; });
        return it != songs.end() ? &*it : nullptr;
    }

    void forget (std::vector<KnownSong>& songs, const File& folder)
    {
        songs.erase (std::remove_if (songs.begin(), songs.end(), [&] (auto& s) { return s.folder == folder; }), songs.end());
    }

    KnownSong described (const Session& session, KnownSong song)
    {
        song.folder = session.folder;
        song.numStems = numUsable (session);
        song.content = contentOf (session);
        song.now = exportId (session);
        song.parts = partsOf (session);
        return song;
    }
}

String exportId (const Session& session)
{
    String all;
    for (auto& s : session.files)
        if (s.audio.readable)
        {
            const auto& m = s.mix;
            all << s.relativePath << "\n" << s.name.cleanName << "\n" << s.name.group << "\n" << s.colour << "\n" << String::toHexString ((juce::int64) s.audio.audioHash) << "\n"
                << m.trim << " " << m.fader << " " << m.pan << " " << m.width << " " << (int) m.flipLeft << (int) m.flipRight << (int) m.mute << (s.shift != 0 ? " " + String (s.shift) : String()) << "\n";
        }
    for (auto& [group, bus] : session.buses)
        if (! (bus == BusSettings()))
            all << group << "\n" << bus.fader << " " << (int) bus.mute << (juce::exactlyEqual (bus.pan, 0.0f) ? String() : " " + String (bus.pan)) << "\n";
    if (const auto groups = groupsToVar (session); ! groups.isVoid())
        all << juce::JSON::toString (groups, true);
    all << session.mainFader;
    if (session.tempo.isKnown())
        all << " " << session.tempo.bpm << " " << session.tempo.beats << "/" << session.tempo.unit;
    return String::toHexString (all.hashCode64());
}

String dayText (juce::Time then, juce::Time now)
{
    const auto day = [] (juce::Time t)      // counted at noon, so that summer time makes no difference
    {
        return (int) std::floor ((double) (juce::Time (t.getYear(), t.getMonth(), t.getDayOfMonth(), 12, 0).toMilliseconds() + 43200000) / 86400000.0);
    };
    const auto ago = day (now) - day (then);
    if (ago <= 0)
        return "today";
    if (ago == 1)
        return "yesterday";
    if (ago < 7)
        return "on " + juce::Time::getWeekdayName (then.getDayOfWeek(), false);
    return "on " + String (then.getDayOfMonth()) + " " + juce::Time::getMonthName (then.getMonth(), false) + (then.getYear() == now.getYear() ? String() : " " + String (then.getYear()));
}

SongMemory::SongMemory (const File& folder) : list (folder.getChildFile ("Songs.json")), edits (folder.getChildFile ("Edits")) {}

File SongMemory::editsFile (const File& song) const
{
    return edits.getChildFile (String::toHexString (song.getFullPathName().hashCode64()) + ".json");
}

std::vector<KnownSong> SongMemory::getSongs() const
{
    const auto root = juce::JSON::parse (list.loadFileAsString());
    const auto* all = root["songs"].getArray();
    if (all == nullptr)     // not there, or damaged
        return fromEdits();
    std::vector<KnownSong> songs;
    for (auto& v : *all)
    {
        const auto path = v["folder"].toString();
        if (! File::isAbsolutePath (path))
            continue;
        KnownSong s;
        s.folder = File (path);
        s.numStems = v["stems"];
        s.opened = juce::Time ((juce::int64) v["opened"]);
        s.content = v["content"].toString();
        s.now = v["now"].toString();
        s.exported = v["exported"].toString();
        s.daw = v["daw"].toString();
        if (const auto* parts = v["parts"].getArray())
            for (auto& p : *parts)
                if (s.parts.size() < mostParts)
                    s.parts.push_back ({ p["group"].toString(), juce::jlimit (0.0f, 1.0f, (float) p["start"]), juce::jlimit (0.0f, 1.0f, (float) p["end"]), colourFrom (p["colour"].toString()) });
        if (find (songs, s.folder) == nullptr)
            songs.push_back (std::move (s));
    }
    return songs;
}

void SongMemory::look (KnownSong& song)
{
    song.missing = ! song.folder.isDirectory();
    if (song.now != unknown)
        return;
    Session session;
    session.folder = song.folder;
    const auto folder = suggestExportFolder (session);
    song.exported = ! folder.isDirectory() ? String() : folder.getLastModificationTime() >= song.opened ? unknown : "earlier";
}

/** Before 0.25 there was no list, but there are the changes to every song. This is also for when the list is damaged. */
std::vector<KnownSong> SongMemory::fromEdits() const
{
    std::vector<KnownSong> songs;
    for (auto& file : edits.findChildFiles (File::findFiles, false, "*.json"))
    {
        const auto root = juce::JSON::parse (file.loadFileAsString());
        const auto* stems = root["stems"].getArray();
        const auto path = root["folder"].toString();
        if (stems == nullptr || ! File::isAbsolutePath (path) || root.hasProperty ("movedTo"))
            continue;
        KnownSong s;
        s.folder = File (path);
        s.numStems = stems->size();
        s.opened = file.getLastModificationTime();
        s.now = unknown;
        std::vector<std::pair<int, KnownSong::Part>> groups;
        for (auto& stem : *stems)
        {
            const auto group = stem["group"].toString();
            const auto it = std::find_if (groups.begin(), groups.end(), [&] (auto& g) { return g.second.group == group; });
            if (it == groups.end())
                groups.push_back ({ 1, { group, 0, 1, usualColourOf (group) } });
            else
                ++it->first;
        }
        s.parts = keepLargest (std::move (groups));
        songs.push_back (std::move (s));
    }
    std::sort (songs.begin(), songs.end(), [] (auto& a, auto& b) { return a.opened > b.opened; });
    return songs;
}

void SongMemory::write (const std::vector<KnownSong>& songs) const
{
    juce::Array<juce::var> all;
    for (auto& s : songs)
    {
        if (all.size() == (int) mostSongs)
            break;
        juce::Array<juce::var> parts;
        for (auto& p : s.parts)
        {
            auto* part = new juce::DynamicObject();
            part->setProperty ("group", p.group);
            part->setProperty ("start", p.start);
            part->setProperty ("end", p.end);
            if (p.colour.isNotEmpty())
                part->setProperty ("colour", p.colour);
            parts.add (juce::var (part));
        }
        auto* o = new juce::DynamicObject();
        o->setProperty ("folder", s.folder.getFullPathName());
        o->setProperty ("stems", s.numStems);
        o->setProperty ("opened", s.opened.toMilliseconds());
        o->setProperty ("content", s.content);
        o->setProperty ("now", s.now);
        o->setProperty ("exported", s.exported);
        o->setProperty ("daw", s.daw);
        o->setProperty ("parts", parts);
        all.add (juce::var (o));
    }
    auto* root = new juce::DynamicObject();
    root->setProperty ("songs", all);
    const auto text = juce::JSON::toString (juce::var (root));
    if (list.getParentDirectory().createDirectory())
        list.replaceWithText (text);
}

/** A song with these stems whose folder isn't there any more, or nothing. */
File SongMemory::findMoved (const Session& session, const std::vector<KnownSong>& songs) const
{
    const auto content = contentOf (session);
    for (auto& s : songs)
        if (s.content == content && ! s.folder.isDirectory())
            return s.folder;

    File found;
    juce::Time latest;
    for (auto& file : edits.findChildFiles (File::findFiles, false, "*.json"))
    {
        const auto saved = juce::JSON::parse (file.loadFileAsString());
        const auto path = saved["folder"].toString();
        if (File::isAbsolutePath (path) && ! saved.hasProperty ("movedTo") && belongsTo (saved, session, false)
            && file.getLastModificationTime() > latest && ! File (path).isDirectory())
        {
            found = File (path);
            latest = file.getLastModificationTime();
        }
    }
    return found;
}

SongMemory::Found SongMemory::open (Session& session, const File& was) const
{
    auto songs = getSongs();
    const auto own = editsFile (session.folder);
    const auto suggested = editsToJson (session);
    auto found = Found::nothing;
    auto from = session.folder;

    if (! own.existsAsFile() && (was != File() || find (songs, session.folder) == nullptr))
    {
        const auto moved = was != File() ? was : findMoved (session, songs);
        if (moved != File() && moved != session.folder)
        {
            const auto file = editsFile (moved);
            const auto saved = juce::JSON::parse (file.loadFileAsString());
            const auto* listed = find (songs, moved);
            const bool same = listed != nullptr && listed->content == contentOf (session);
            if (same || belongsTo (saved, session, true))
            {
                found = Found::moved;
                from = moved;
                if (applyEdits (session, juce::JSON::toString (saved)) && editsToJson (session) != suggested && save (session, true))
                {
                    // The old ones stay, for when a drive comes back, but they don't move a second time.
                    if (auto* o = saved.getDynamicObject())
                        o->setProperty ("movedTo", session.folder.getFullPathName());
                    file.replaceWithText (juce::JSON::toString (saved));
                    songs = getSongs();
                }
            }
            else
                found = Found::anotherSong;
        }
    }
    else if (own.existsAsFile() && applyEdits (session, own.loadFileAsString()) && editsToJson (session) != suggested)
        found = Found::changes;

    KnownSong song;
    for (auto& folder : { from, session.folder })
        if (const auto* known = find (songs, folder); known != nullptr && song.folder == File())
            song = *known;
    if (song.now == unknown)
        look (song);
    const bool exportedAsIs = song.exported == unknown;
    song = described (session, song);
    if (exportedAsIs)
        song.exported = song.now;
    song.opened = juce::Time::getCurrentTime();
    forget (songs, from);
    forget (songs, session.folder);
    songs.insert (songs.begin(), song);
    write (songs);
    return found;
}

bool SongMemory::save (const Session& session, bool hasChanges) const
{
    auto songs = getSongs();
    if (auto* song = find (songs, session.folder))
    {
        const auto now = described (session, *song);
        if (now.now != song->now || ! (now.parts == song->parts))
        {
            *song = now;
            write (songs);
        }
    }
    const auto file = editsFile (session.folder);
    const bool hasView = std::any_of (session.groupViews.begin(), session.groupViews.end(), [] (auto& v) { return ! (v.second == GroupView()); }) || session.tempo.isKnown();
    return hasChanges || hasView ? edits.createDirectory() && file.replaceWithText (editsToJson (session, true, true)) : file.deleteFile();
}

void SongMemory::wasExported (const Session& session, const String& daw) const
{
    auto songs = getSongs();
    if (auto* song = find (songs, session.folder))
    {
        *song = described (session, *song);
        song->exported = song->now;
        song->daw = daw;
        write (songs);
    }
}

void SongMemory::remove (const File& folder) const
{
    auto songs = getSongs();
    forget (songs, folder);
    write (songs);
}

void SongMemory::clear() const       { write ({}); }        // without the file, the list would come from the changes

} // namespace mixprep
