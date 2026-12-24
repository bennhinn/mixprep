#include "RowParts.h"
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
    if (! on)
        return;
    juce::Path tick;
    tick.startNewSubPath (-4.5f, 0.5f);
    tick.lineTo (-1.2f, 3.8f);
    tick.lineTo (4.8f, -3.6f);
    g.setColour (look::ink);
    g.strokePath (tick, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                  juce::AffineTransform::translation (box.toFloat().getCentre()));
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
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (onScreen).withDeletionCheck (owner));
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
