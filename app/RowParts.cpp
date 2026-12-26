#include "RowParts.h"
#include "Buses.h"
#include "Mix.h"
#include "Levels.h"
#include "StemList.h"

using namespace mixprep;
using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace rowparts
{

void tickBox (Graphics& g, Rectangle<int> area, bool on)
{
    const auto box = Rectangle<int> (20, 20).withCentre (area.getCentre());
    look::well (g, box, 7.0f, on ? look::mint : look::theme().off);
    if (on)
        look::tick (g, box.toFloat().getCentre(), 1.0f, look::ink);
}

void namePill (Graphics& g, Rectangle<int> area, const StemFile& stem)
{
    const auto colours = StemList::colourOf (stem);
    const auto pill = area.reduced (0, 5);
    look::clay (g, pill, 13.0f, colours.clay, false, 0.5f);
    g.setFont (look::font (14.0f, true));
    look::embossedText (g, stem.name.cleanName, pill.reduced (10, 0), juce::Justification::centredLeft, colours.ink, 0.5f, 1, 0.8f);
}

juce::Colour clayOf (const StemFile& stem)     { return StemList::colourOf (stem).clay; }

void choice (Graphics& g, Rectangle<int> area, const String& text)
{
    const auto r = area.reduced (0, 6);
    look::clay (g, r, 12.0f, look::theme().key, false, 0.5f);
    g.setFont (look::font (13.0f));
    g.setColour (look::theme().text);
    g.drawFittedText (text, r.withTrimmedLeft (10).withTrimmedRight (22), juce::Justification::centredLeft, 1, 0.75f);
    juce::Path arrow;
    arrow.addTriangle (-4.0f, -2.0f, 4.0f, -2.0f, 0.0f, 3.0f);
    g.fillPath (arrow, juce::AffineTransform::translation ((float) r.getRight() - 13.0f, (float) r.getCentreY()));
}

void soloKey (Graphics& g, Rectangle<int> area, bool on)
{
    const auto r = area.withSizeKeepingCentre (30, 24);
    look::clay (g, r, 11.0f, on ? look::sun : look::theme().key, on, 0.5f);
    g.setFont (look::font (13.0f, true));
    g.setColour (on ? look::ink : look::theme().text);
    g.drawText ("S", r, juce::Justification::centred, false);
}

void showInstrumentMenu (juce::Component& owner, Rectangle<int> onScreen, const Session& session, int file, const String& current,
                         const String& linkTitle, std::function<void (const String&)> choose, std::function<void (int, bool)> link)
{
    juce::PopupMenu menu, others;
    for (auto& kind : instrumentations())
        menu.addItem (kind.label, true, current == kind.id, [choose, id = String (kind.id)] { choose (id); });
    const auto& stem = session.files[(size_t) file];
    for (int i = 0; i < (int) session.files.size(); ++i)
    {
        const auto& s = session.files[(size_t) i];
        if (i == file || ! s.audio.readable || s.name.group != stem.name.group)
            continue;
        const bool linked = stem.link > 0 && s.link == stem.link;
        others.addItem (s.name.cleanName, true, linked, [link, i, linked] { link (i, linked); });
    }
    menu.addSeparator();
    menu.addSubMenu (linkTitle, others, others.getNumItems() > 0);
    menu.showMenuAsync (look::menuOptions (owner).withTargetScreenArea (onScreen));
}

void addGroups (juce::PopupMenu& menu, const Session& session, const std::vector<int>& files, bool asBuses,
                std::function<void (const String&)> choose, std::function<void()> makeNew)
{
    std::vector<const StemFile*> usable;
    for (auto f : files)
        if (const auto& s = session.files[(size_t) f]; s.audio.readable)
            usable.push_back (&s);
    menu.addSectionHeader ((usable.size() < 2 ? String (asBuses ? "Send" : "Move") : String (asBuses ? "Send " : "Move ") + String ((int) usable.size()) + " stems") + (asBuses ? " to" : " to group"));
    for (auto& group : groupsToChoose (session))
    {
        const bool here = std::all_of (usable.begin(), usable.end(), [&] (auto* s) { return s->name.group == group; });
        menu.addItem (asBuses ? busName (session, group) : groupName (session, group), ! usable.empty(), here && ! usable.empty(), [choose, group] { choose (group); });
    }
    menu.addSeparator();
    menu.addItem (asBuses ? "New bus..." : "New group...", ! usable.empty(), false, std::move (makeNew));
}

void showGroupMenu (juce::Component& owner, const Session& session, const String& group, bool inMixer, GroupActions actions)
{
    juce::PopupMenu menu;
    menu.addItem ("Rename...", actions.rename);
    menu.addItem ("Colour...", actions.colour);
    if (session.groupNames.count (group) > 0 && ! isOwnGroup (group))
    {
        auto usual = session;
        usual.groupNames.clear();
        menu.addItem ("Call it \"" + (inMixer ? busName (usual, group) : groupName (usual, group)) + "\" again", actions.usualName);
    }
    menu.addSeparator();

    // Unsorted stems stay last.
    auto shown = shownGroups (session);
    if (shown[shown.size() - 1].isEmpty())
        shown.remove (shown.size() - 1);
    const auto at = shown.indexOf (group);
    menu.addItem (inMixer ? "Move left" : "Move up", at > 0, false, [move = actions.move, before = shown[at - 1]] { move (before); });
    menu.addItem (inMixer ? "Move right" : "Move down", at >= 0 && at < shown.size() - 1, false, [move = actions.move, before = shown[at + 2]] { move (before); });
    menu.addSeparator();
    if (actions.fold)
    {
        const bool hasStems = std::any_of (session.files.begin(), session.files.end(), [&] (auto& s) { return s.audio.readable && s.name.group == group; });
        menu.addItem (actions.isFolded ? "Show its stems" : "Show only the bus", hasStems, false, actions.fold);
        menu.addItem (actions.isAllFolded ? "Show all stems" : "Show only buses", actions.foldAll);
        menu.addItem ("Usual width", ! actions.hasUsualWidth, false, actions.usualWidth);
        menu.addSeparator();
    }
    if (actions.add)
        menu.addItem ("Add bus", actions.add);
    if (isOwnGroup (group))
        menu.addItem (inMixer ? "Remove bus" : "Remove group", actions.remove);
    menu.showMenuAsync (look::menuOptions (owner).withMousePosition());
}

String partnersOf (const Session& session, const StemFile& stem)
{
    juce::StringArray names;
    for (auto& s : session.files)
        if (&s != &stem && s.link == stem.link)
            names.add (s.name.cleanName);
    return names.joinIntoString (", ");
}

}
