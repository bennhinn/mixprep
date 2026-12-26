#include "SessionEditor.h"
#include "Align.h"
#include "Buses.h"
#include "Cuts.h"
#include "Mix.h"
#include "Levels.h"
#include <algorithm>
#include <cmath>

namespace mixprep
{
using juce::String;

String legalName (const String& text)
{
    String out;
    for (auto c : text.replaceCharacters ("/\\", "--"))
        if (c >= 32 && c != 127 && ! String ("<>:\"|?*").containsChar (c))
            out << String::charToString (c);
    return out.trim().substring (0, 100).trim();
}

namespace
{
    String uniqueName (const Session& session, const StemFile* self, const String& wanted)
    {
        auto name = wanted;
        const auto taken = [&]
        {
            return std::any_of (session.files.begin(), session.files.end(), [&] (auto& s)
                                { return &s != self && s.audio.readable && s.name.cleanName.equalsIgnoreCase (name); });
        };
        for (int n = 2; taken(); ++n)
            name = wanted + " " + String (n);
        return name;
    }

    int groupRank (const Session& session, const StemFile& s)
    {
        if (! s.audio.readable)
            return session.groups.size() + 1;
        const auto g = session.groups.indexOf (s.name.group);
        return g < 0 ? session.groups.size() : g;
    }

    void setGroup (StemFile& s, const String& group)
    {
        s.name.kind = isOwnGroup (group) ? soundOf (s) : String();
        s.name.group = group;
        s.name.confidence = group.isEmpty() ? Confidence::unsorted : Confidence::sure;
    }
}

// Only what isn't at its usual place is written.
static juce::var mixToVar (const MixSettings& m)
{
    auto* o = new juce::DynamicObject();
    const MixSettings usual;
    if (! juce::exactlyEqual (m.trim, usual.trim))      o->setProperty ("trim", m.trim);
    if (! juce::exactlyEqual (m.fader, usual.fader))    o->setProperty ("fader", m.fader);
    if (! juce::exactlyEqual (m.pan, usual.pan))        o->setProperty ("pan", m.pan);
    if (! juce::exactlyEqual (m.width, usual.width))    o->setProperty ("width", m.width);
    if (m.flipLeft)     o->setProperty ("flipLeft", true);
    if (m.flipRight)    o->setProperty ("flipRight", true);
    if (m.mute)         o->setProperty ("mute", true);
    return juce::var (o);
}

/** Anything that isn't a sensible number is left out. */
static float numberFrom (const juce::var& v, float lowest, float highest)
{
    const auto x = (double) v;
    return std::isfinite (x) ? (float) juce::jlimit ((double) lowest, (double) highest, x) : 0.0f;
}

static MixSettings mixFromVar (const juce::var& v)
{
    MixSettings m;
    m.trim = numberFrom (v["trim"], -mostTrim, mostTrim);
    m.fader = numberFrom (v["fader"], faderOff, faderTop);
    m.pan = numberFrom (v["pan"], -1.0f, 1.0f);
    if (v.hasProperty ("width"))
        m.width = numberFrom (v["width"], 0.0f, mostWidth);
    m.flipLeft = v["flipLeft"];
    m.flipRight = v["flipRight"];
    m.mute = v["mute"];
    return m;
}

static String audioId (const StemFile& s)     { return String::toHexString ((juce::int64) s.audio.audioHash); }

static constexpr const char* unsortedKey = "(unsorted)";
static juce::Identifier keyFor (const String& group)    { return group.isEmpty() ? unsortedKey : group; }

String colourFrom (const String& text)
{
    const auto t = text.trim().toLowerCase();
    return t.length() == 7 && t[0] == '#' && t.substring (1).containsOnly ("0123456789abcdef") ? t : String();
}

String groupColoursToJson (const Session& session)
{
    auto* o = new juce::DynamicObject();
    const juce::var held (o);
    for (auto& [group, colour] : session.groupColours)
        if (! isOwnGroup (group))           // these belong to their song
            o->setProperty (keyFor (group), colour);
    return juce::JSON::toString (held, true);
}

void applyGroupColours (Session& session, const String& json)
{
    for (auto c = session.groupColours.begin(); c != session.groupColours.end();)
        c = isOwnGroup (c->first) ? std::next (c) : session.groupColours.erase (c);
    const auto saved = juce::JSON::parse (json);
    if (auto* o = saved.getDynamicObject())
        for (auto& p : o->getProperties())
            if (const auto colour = colourFrom (p.value.toString()); colour.isNotEmpty() && ! isOwnGroup (p.name.toString()))
                session.groupColours[p.name == keyFor ({}) ? String() : p.name.toString()] = colour;
}

void renumber (Session& session)
{
    const auto usable = std::count_if (session.files.begin(), session.files.end(), [] (auto& s) { return s.audio.readable; });
    int number = 0;
    for (auto& s : session.files)
        if (s.audio.readable)
        {
            s.number = ++number;
            s.proposedFileName = String (number).paddedLeft ('0', usable > 99 ? 3 : 2) + "_" + s.name.cleanName
                                 + s.file.getFileExtension().toLowerCase();
        }
}

String renameStem (Session& session, int index, const String& newName)
{
    if (! juce::isPositiveAndBelow (index, (int) session.files.size()))
        return {};
    auto& s = session.files[(size_t) index];
    auto name = legalName (newName);
    if (! s.audio.readable || name.isEmpty() || name == s.name.cleanName)
        return {};
    name = uniqueName (session, &s, name);
    if (name == s.name.cleanName)
        return {};
    s.name.cleanName = name;
    renumber (session);
    return name;
}

int moveStems (Session& session, std::vector<int> indices, const String& group, int before)
{
    auto& files = session.files;
    if (group.isNotEmpty() && ! session.groups.contains (group))
        return -1;

    int confirmed = -1;
    if (before < 0 && group.isNotEmpty())
        for (auto i : indices)
            if (juce::isPositiveAndBelow (i, (int) files.size()) && files[(size_t) i].audio.readable
                && files[(size_t) i].name.group == group && files[(size_t) i].name.confidence == Confidence::guess)
            {
                files[(size_t) i].name.confidence = Confidence::sure;
                confirmed = confirmed < 0 ? i : confirmed;
            }

    std::vector<bool> moving (files.size(), false);
    for (auto i : indices)
        if (juce::isPositiveAndBelow (i, (int) files.size()) && files[(size_t) i].audio.readable
            && (before >= 0 || files[(size_t) i].name.group != group))
            moving[(size_t) i] = true;

    std::vector<StemFile> moved, rest;
    size_t place = 0;
    bool changed = false;
    std::vector<size_t> movedFrom, restFrom;    // old positions, to see whether anything really changed
    for (size_t i = 0; i < files.size(); ++i)
    {
        if (moving[i])
        {
            changed = changed || files[i].name.group != group;
            moved.push_back (files[i]);
            movedFrom.push_back (i);
        }
        else
        {
            if (before >= 0 && (int) i < before)
                ++place;
            rest.push_back (files[i]);
            restFrom.push_back (i);
        }
    }
    if (moved.empty())
        return confirmed;
    for (auto& s : moved)
        if (s.name.group != group)
            setGroup (s, group);

    // The group's own stretch of the list, or the empty place where it belongs.
    const auto rank = groupRank (session, moved.front());
    size_t first = 0;
    while (first < rest.size() && groupRank (session, rest[first]) < rank)
        ++first;
    auto last = first;
    while (last < rest.size() && groupRank (session, rest[last]) == rank)
        ++last;
    place = before < 0 ? last : juce::jlimit (first, last, place);

    restFrom.insert (restFrom.begin() + (std::ptrdiff_t) place, movedFrom.begin(), movedFrom.end());
    if (! changed && std::is_sorted (restFrom.begin(), restFrom.end()))
        return -1;

    rest.insert (rest.begin() + (std::ptrdiff_t) place, moved.begin(), moved.end());
    files = std::move (rest);
    renumber (session);
    keepNamesApart (session);
    return (int) place;
}

String editsToJson (const Session& session, bool withMix, bool withView)
{
    juce::Array<juce::var> stems;
    for (auto& s : session.files)
        if (s.audio.readable)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("file", s.relativePath);
            o->setProperty ("name", s.name.cleanName);
            o->setProperty ("group", s.name.group);
            if (s.name.kind.isNotEmpty())
                o->setProperty ("kind", s.name.kind);
            o->setProperty ("sure", s.name.confidence == Confidence::sure);
            if (s.audio.audioHash != 0)
                o->setProperty ("audio", audioId (s));
            if (s.colour.isNotEmpty())
                o->setProperty ("colour", s.colour);
            if (s.cut.on)
            {
                auto* cut = new juce::DynamicObject();
                cut->setProperty ("below", s.cut.below);
                if (s.cut.own)
                    cut->setProperty ("own", true);
                o->setProperty ("cut", juce::var (cut));
            }
            if (s.shift != 0)
                o->setProperty ("shift", shiftSeconds (s));
            if (withMix && s.instrument.isNotEmpty())
                o->setProperty ("instrument", s.instrument);
            if (withMix && s.link > 0)
                o->setProperty ("link", s.link);
            if (withMix && ! (s.mix == MixSettings()))
                o->setProperty ("mix", mixToVar (s.mix));
            stems.add (juce::var (o));
        }
    auto* root = new juce::DynamicObject();
    root->setProperty ("folder", session.folder.getFullPathName());
    root->setProperty ("stems", stems);
    if (const auto groups = groupsToVar (session); ! groups.isVoid())
        root->setProperty ("groups", groups);
    if (isAnyCut (session))
    {
        auto* cutting = new juce::DynamicObject();
        cutting->setProperty ("pause", session.cutting.pause);
        cutting->setProperty ("before", session.cutting.before);
        cutting->setProperty ("after", session.cutting.after);
        root->setProperty ("cutting", juce::var (cutting));
    }
    if (withMix)
    {
        auto* buses = new juce::DynamicObject();
        const juce::var held (buses);
        for (auto& [group, bus] : session.buses)
            if (! (bus == BusSettings()))
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("fader", bus.fader);
                o->setProperty ("mute", bus.mute);
                if (! juce::exactlyEqual (bus.pan, 0.0f))
                    o->setProperty ("pan", bus.pan);
                buses->setProperty (keyFor (group), juce::var (o));
            }
        if (buses->getProperties().size() > 0)
            root->setProperty ("buses", held);
        if (! juce::exactlyEqual (session.mainFader, 0.0f))
            root->setProperty ("mainFader", session.mainFader);
        if (! session.fine.isEmpty())
            root->setProperty ("fine", juce::var (session.fine));
    }
    if (withView)
    {
        auto* views = new juce::DynamicObject();
        const juce::var held (views);
        for (auto& [group, view] : session.groupViews)
            if (! (view == GroupView()))
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("width", view.width);
                o->setProperty ("folded", view.folded);
                views->setProperty (keyFor (group), juce::var (o));
            }
        if (views->getProperties().size() > 0)
            root->setProperty ("view", held);
        if (session.tempo.isKnown())
        {
            auto* tempo = new juce::DynamicObject();
            tempo->setProperty ("bpm", session.tempo.bpm);
            tempo->setProperty ("beats", session.tempo.beats);
            tempo->setProperty ("unit", session.tempo.unit);
            root->setProperty ("tempo", juce::var (tempo));
        }
    }
    return juce::JSON::toString (juce::var (root));
}

bool applyEdits (Session& session, const String& json)
{
    const auto root = juce::JSON::parse (json);
    const auto* saved = root["stems"].getArray();
    if (saved == nullptr)
        return false;

    const auto groupsBefore = session.groups;
    const auto namesBefore = session.groupNames;
    const auto coloursBefore = session.groupColours;
    groupsFromVar (session, root["groups"]);
    auto files = session.files;
    std::vector<StemFile> known, fresh, unusable;
    juce::StringArray paths;
    for (auto& entry : *saved)
        paths.add (entry["file"].toString());
    for (auto& entry : *saved)
    {
        auto it = std::find_if (files.begin(), files.end(), [&] (auto& s)
                                { return s.audio.readable && s.relativePath == entry["file"].toString(); });
        // A file with another name or place is still the same stem when it has the same audio.
        if (const auto audio = entry["audio"].toString(); it == files.end() && audio.isNotEmpty())
            it = std::find_if (files.begin(), files.end(), [&] (auto& s)
                               { return s.audio.readable && audioId (s) == audio && ! paths.contains (s.relativePath); });
        if (it == files.end())
            continue;
        const auto group = entry["group"].toString();
        if (group != it->name.group && (group.isEmpty() || session.groups.contains (group)))
            setGroup (*it, group);
        if (const auto kind = entry["kind"].toString(); isOwnGroup (it->name.group))
            it->name.kind = session.usualGroups.contains (kind) ? kind : String();
        if ((bool) entry["sure"] && group.isNotEmpty() && group == it->name.group)
            it->name.confidence = Confidence::sure;
        if (const auto name = legalName (entry["name"].toString()); name.isNotEmpty())
            it->name.cleanName = name;
        it->mix = mixFromVar (entry["mix"]);
        it->colour = colourFrom (entry["colour"].toString());
        it->instrument = {};
        if (const auto id = entry["instrument"].toString(); id == instrumentationOf (id).id)
            it->instrument = id;
        it->link = juce::jmax (0, (int) entry["link"]);
        it->cut = {};
        if (const auto cut = entry["cut"]; cut.isObject())
        {
            // A level that MixPrep chose is chosen again when the audio is another one.
            const bool own = (bool) cut["own"], same = entry["audio"].toString() == audioId (*it);
            it->cut = { true, own || same ? numberFrom (cut["below"], lowestSilence, highestSilence) : suggestSilence (it->audio), own };
        }
        it->shift = shiftFrom (*it, (double) entry["shift"]);       // microphones stay where they were, also when the audio is another one
        known.push_back (*it);
        files.erase (it);
    }
    if (known.empty())
    {
        session.groups = groupsBefore;
        session.groupNames = namesBefore;
        session.groupColours = coloursBefore;
        return false;
    }
    for (auto& s : files)
        (s.audio.readable ? fresh : unusable).push_back (s);

    session.buses.clear();
    if (auto* buses = root["buses"].getDynamicObject())
        for (auto& b : buses->getProperties())
        {
            const auto group = b.name == keyFor ({}) ? String() : b.name.toString();
            if (group.isEmpty() || session.groups.contains (group))
                session.buses[group] = { numberFrom (b.value["fader"], faderOff, faderTop), (bool) b.value["mute"], numberFrom (b.value["pan"], -1.0f, 1.0f) };
        }
    session.mainFader = numberFrom (root["mainFader"], faderOff, faderTop);
    session.groupViews.clear();
    if (auto* views = root["view"].getDynamicObject())
        for (auto& v : views->getProperties())
        {
            const auto group = v.name == keyFor ({}) ? String() : v.name.toString();
            const auto width = (int) numberFrom (v.value["width"], 0.0f, (float) widestStrip);
            if (group.isEmpty() || session.groups.contains (group))
                session.groupViews[group] = { width < narrowestStrip ? 0 : width, (bool) v.value["folded"] };
        }
    session.tempo = {};
    if (const auto tempo = root["tempo"]; tempo.isObject())
        session.tempo = legalTempo ({ (double) tempo["bpm"], (int) tempo["beats"], (int) tempo["unit"] });
    session.fine.clear();
    if (auto* fine = root["fine"].getArray())
        for (auto& id : *fine)
            session.fine.addIfNotAlreadyThere (id.toString());

    session.cutting = {};
    if (const auto cutting = root["cutting"]; cutting.isObject())
        session.cutting = { juce::jlimit (shortestPause, longestPause, (double) cutting["pause"]), juce::jlimit (0.0, mostBefore, (double) cutting["before"]),
                            juce::jlimit (0.0, mostAfter, (double) cutting["after"]) };

    session.files = std::move (known);
    for (auto& s : fresh)
    {
        s.name.cleanName = uniqueName (session, nullptr, s.name.cleanName);
        session.files.push_back (s);
    }
    session.files.insert (session.files.end(), unusable.begin(), unusable.end());
    std::stable_sort (session.files.begin(), session.files.end(), [&] (auto& a, auto& b)
                      { return groupRank (session, a) < groupRank (session, b); });
    renumber (session);
    keepNamesApart (session);
    updateParts (session);
    return true;
}

} // namespace mixprep
