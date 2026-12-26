#include "Buses.h"
#include "Mix.h"
#include "SessionEditor.h"
#include "SongFile.h"
#include <algorithm>

namespace mixprep
{
using juce::String;

static constexpr const char* ownPrefix = "own:";

static constexpr int mostOwnGroups = 999;

static int numberOf (const String& id)      { return id.substring (4).getIntValue(); }        // from 1

bool isOwnGroup (const String& id)
{
    const auto n = numberOf (id);
    return n > 0 && n <= mostOwnGroups && id == ownPrefix + String (n);
}

static String givenName (const Session& session, const String& id)
{
    const auto found = session.groupNames.find (id);
    return found != session.groupNames.end() ? found->second : String();
}

String groupName (const Session& session, const String& id)
{
    if (const auto given = givenName (session, id); given.isNotEmpty())
        return given;
    return id.isEmpty() ? String ("Unsorted") : isOwnGroup (id) ? "Bus " + String (numberOf (id)) : id;
}

String busName (const Session& session, const String& id)
{
    return isOwnGroup (id) || givenName (session, id).isNotEmpty() ? groupName (session, id) : busName (id);
}

String usualColourOf (const String& id)
{
    // Between the colours of MixPrep's own groups, so that a new bus stands out.
    static const char* const colours[] { "#b79cf0", "#8fdba0", "#f7a08c", "#7fd3f0", "#f0d06a", "#f293c0", "#9db4c9", "#c9d873" };
    return isOwnGroup (id) ? String (colours[(size_t) juce::jmax (0, numberOf (id) - 1) % std::size (colours)]) : String();
}

String colourOfGroup (const Session& session, const String& id)
{
    if (const auto chosen = session.groupColours.find (id); chosen != session.groupColours.end())
        return chosen->second;
    if (isOwnGroup (id))
        return usualColourOf (id);
    return groupColour ((session.usualGroups.isEmpty() ? session.groups : session.usualGroups).indexOf (id));
}

std::map<String, String> coloursOfGroups (const Session& session)
{
    auto colours = session.groupColours;
    for (auto& g : session.groups)
        if (isOwnGroup (g))
            colours[g] = colourOfGroup (session, g);
    return colours;
}

void setSharedColours (Session& session, const Session& from)
{
    auto colours = session.groupColours;
    for (auto c = colours.begin(); c != colours.end();)
        c = isOwnGroup (c->first) ? std::next (c) : colours.erase (c);
    for (auto& [group, colour] : from.groupColours)
        if (! isOwnGroup (group))
            colours[group] = colour;
    session.groupColours = std::move (colours);
}

juce::StringArray shownGroups (const Session& session)
{
    juce::StringArray used, shown;
    for (auto& s : session.files)
        if (s.audio.readable)
            used.addIfNotAlreadyThere (s.name.group);
    for (auto& g : session.groups)
        if (isOwnGroup (g) || used.contains (g))
            shown.add (g);
    // Those that aren't in the list are unsorted, whatever they say.
    if (std::any_of (session.files.begin(), session.files.end(), [&] (auto& s) { return s.audio.readable && busOf (session, s) == session.groups.size(); }))
        shown.add ({});
    return shown;
}

juce::StringArray groupsToChoose (const Session& session)
{
    const auto shown = shownGroups (session);
    juce::StringArray names, all;
    for (auto& g : shown)
        names.add (groupName (session, g));
    for (auto& g : session.groups)
        if (shown.contains (g) || ! names.contains (groupName (session, g), true))      // or there would be two with one name
            all.add (g);
    all.add ({});
    return all;
}

int playerBus (const Session& session, const String& id)
{
    const auto& usual = session.usualGroups.isEmpty() ? session.groups : session.usualGroups;
    const auto found = usual.indexOf (id);
    return found >= 0 ? found : usual.size() + (isOwnGroup (id) && session.groups.contains (id) ? numberOf (id) : 0);
}

int numPlayerBuses (const Session& session)
{
    int most = playerBus (session, {});
    for (auto& g : session.groups)
        most = juce::jmax (most, playerBus (session, g));
    return most + 1;
}

const String& soundOf (const StemFile& s)   { return isOwnGroup (s.name.group) ? s.name.kind : s.name.group; }

//==============================================================================
/** Brings the stems in the order of their groups. */
static void sortByGroup (Session& session)
{
    std::stable_sort (session.files.begin(), session.files.end(), [&] (auto& a, auto& b)
    {
        const auto rank = [&] (const StemFile& s) { return s.audio.readable ? busOf (session, s) : session.groups.size() + 1; };
        return rank (a) < rank (b);
    });
    renumber (session);
}

static String uniqueGroupName (const Session& session, const String& id, const String& wanted)
{
    juce::StringArray taken;
    for (auto& g : shownGroups (session))
        if (g != id)
        {
            taken.add (groupName (session, g));
            taken.add (busName (session, g));
        }
    auto name = wanted;
    for (int n = 2; taken.contains (name, true); ++n)
        name = wanted + " " + String (n);
    return name;
}

void keepNamesApart (Session& session)
{
    const auto shown = shownGroups (session);
    juce::StringArray taken;
    for (const bool own : { true, false })          // what the user has called something stays
        for (auto& g : shown)
            if (own == (isOwnGroup (g) || session.groupNames.count (g) > 0))
            {
                if (taken.contains (groupName (session, g), true))
                    session.groupNames[g] = uniqueGroupName (session, g, groupName (session, g));
                taken.add (groupName (session, g));
            }
}

String addBus (Session& session, const String& name, const String& after)
{
    int n = 1;
    while (session.groups.contains (ownPrefix + String (n)))
        ++n;
    if (n > mostOwnGroups)
        return {};
    const auto id = ownPrefix + String (n);
    session.groupViews.erase (id);
    const auto place = session.groups.indexOf (after);
    session.groups.insert (place < 0 ? -1 : place + 1, id);
    renameBus (session, id, name.isEmpty() ? "Bus " + String (n) : name);
    return id;
}

String renameBus (Session& session, const String& id, const String& name)
{
    if (id.isNotEmpty() && ! session.groups.contains (id))
        return {};
    const auto before = session.groupNames;
    session.groupNames.erase (id);
    const auto usual = groupName (session, id), usualBus = busName (session, id);
    const auto typed = legalName (name).substring (0, 40).trim();
    if (const auto unique = uniqueGroupName (session, id, typed.isEmpty() || typed == usualBus ? usual : typed); unique != usual)
        session.groupNames[id] = unique;
    return session.groupNames == before ? String() : busName (session, id);
}

bool moveBus (Session& session, const String& id, const String& before)
{
    const auto from = session.groups.indexOf (id);
    if (from < 0 || id == before)
        return false;
    const auto shown = shownGroups (session);
    auto groups = session.groups;
    groups.remove (from);
    auto place = groups.indexOf (before);
    if (place < 0)
        for (auto& g : shown)
            if (g != id)
                place = juce::jmax (place, groups.indexOf (g) + 1);         // right behind the last one that can be seen
    groups.insert (place, id);
    std::swap (session.groups, groups);
    if (shownGroups (session) == shown)
    {
        std::swap (session.groups, groups);
        return false;
    }
    sortByGroup (session);
    return true;
}

bool removeBus (Session& session, const String& id)
{
    if (! isOwnGroup (id) || ! session.groups.contains (id))
        return false;
    for (auto& s : session.files)
        if (s.name.group == id)
        {
            s.name.group = session.groups.contains (s.name.kind) ? s.name.kind : String();
            s.name.kind = {};
            s.name.confidence = s.name.group.isEmpty() ? Confidence::unsorted : Confidence::sure;
        }
    session.groups.removeString (id);
    session.groupNames.erase (id);
    session.groupColours.erase (id);
    session.buses.erase (id);
    sortByGroup (session);
    keepNamesApart (session);
    return true;
}

//==============================================================================
juce::var groupsToVar (const Session& session)
{
    if (session.groupNames.empty() && session.groups == session.usualGroups)
        return {};
    juce::Array<juce::var> all;
    auto groups = session.groups;
    groups.add ({});
    for (auto& g : groups)
    {
        auto* o = new juce::DynamicObject();
        const juce::var held (o);
        o->setProperty ("id", g);
        if (const auto given = givenName (session, g); given.isNotEmpty())
            o->setProperty ("name", given);
        if (const auto chosen = session.groupColours.find (g); isOwnGroup (g) && chosen != session.groupColours.end())
            o->setProperty ("colour", chosen->second);          // those of the others count for every song
        if (g.isNotEmpty() || o->hasProperty ("name"))
            all.add (held);
    }
    return all;
}

void groupsFromVar (Session& session, const juce::var& saved)
{
    if (session.usualGroups.isEmpty())
        session.usualGroups = session.groups;
    session.groups = session.usualGroups;
    session.groupNames.clear();
    for (auto c = session.groupColours.begin(); c != session.groupColours.end();)
        c = isOwnGroup (c->first) ? session.groupColours.erase (c) : std::next (c);
    const auto* all = saved.getArray();
    if (all == nullptr)
        return;

    juce::StringArray groups;
    for (auto& entry : *all)
    {
        const auto id = entry["id"].toString();
        if (id.isNotEmpty() && ! isOwnGroup (id) && ! session.usualGroups.contains (id))
            continue;
        if (id.isNotEmpty())
            groups.addIfNotAlreadyThere (id);
        if (const auto name = legalName (entry["name"].toString()); name.isNotEmpty() && name != id)
            session.groupNames[id] = name;
        if (const auto colour = colourFrom (entry["colour"].toString()); isOwnGroup (id) && colour.isNotEmpty())
            session.groupColours[id] = colour;
    }
    for (auto& g : session.usualGroups)
        groups.addIfNotAlreadyThere (g);
    session.groups = groups;
}

} // namespace mixprep
