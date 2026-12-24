#include "ReferenceView.h"
#include "RowParts.h"
#include <cmath>

using namespace mixprep;
using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace
{
    String signedText (double x, int places)
    {
        const auto text = places > 0 ? String (std::abs (x), places) : String (juce::roundToInt (std::abs (x)));
        return text.getDoubleValue() <= 0 ? text : (x < 0 ? String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) : String ("+")) + text;
    }

    String listed (const std::vector<References::Carrier>& all)
    {
        String text;
        for (size_t i = 0; i < all.size(); ++i)
            text << (i == 0 ? "" : i + 1 == all.size() ? " and " : ", ") << all[i].name;
        return text;
    }
}

ReferenceView::ReferenceView (References& r, const MixFollower& f) : references (r), follower (f)
{
    for (auto* b : { &mixButton, &songButton })
    {
        b->getProperties().set ("tab", true);
        b->setRadioGroupId (6);
        b->setClickingTogglesState (true);
        b->setTooltip ("Changes between your mix and the reference (R). Each has its own place and loop.");
    }
    mixButton.setToggleState (true, juce::dontSendNotification);
    // The one that is switched off reports a click as well.
    mixButton.onClick = [this] { if (onListen && mixButton.getToggleState()) onListen (false); };
    songButton.onClick = [this] { if (onListen && songButton.getToggleState()) onListen (true); };
    addButton.setTooltip ("A finished song that you want your mix to come close to. It is only for listening, and never exported.");
    addButton.onClick = [this] { if (onAdd) onAdd(); };
    for (auto* b : { &addButton, &mixButton, &songButton })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setPaintingIsUnclipped (true);
        addAndMakeVisible (b);
    }
    setTitle ("Reference");
    lookAndFeelChanged();
}

void ReferenceView::lookAndFeelChanged()
{
    addButton.setColour (juce::TextButton::buttonColourId, look::theme().accent);
    addButton.setColour (juce::TextButton::textColourOffId, look::theme().accentInk);
}

void ReferenceView::setListening (bool toReference)
{
    (toReference ? songButton : mixButton).setToggleState (true, juce::dontSendNotification);
}

void ReferenceView::refresh()
{
    const auto* song = references.getCurrent();
    addButton.setVisible (song == nullptr);
    mixButton.setVisible (song != nullptr);
    songButton.setVisible (song != nullptr);
    songButton.setEnabled (song != nullptr && song->ready);
    repaint();
}

//==============================================================================
ReferenceView::Difference ReferenceView::differenceOf (int which) const
{
    const auto& c = references.get();
    Difference d;
    if (which < numRanges)
    {
        const auto& range = ranges()[(size_t) which];
        const auto by = c.difference (which);
        d.name = range.name;
        d.value = signedText (by, 1);
        d.bar = (float) juce::jlimit (-1.0, 1.0, by / 12.0);
        d.close = std::abs (by) < 2.0;
        d.far = std::abs (by) >= 6.0;
        const auto carriers = references.carriersOf (which);
        d.words << range.name << " (" << range.where << (which == 0 ? ") is " : ") are ");
        if (d.close)
            d.words << "about as loud as in the reference.";
        else
            d.words << String (std::abs (by), 1) << " dB " << (by > 0 ? "louder" : "quieter") << " than in the reference.";
        if (! carriers.empty())
            d.words << (by >= 2.0 ? " Most of it comes from " : by <= -2.0 ? " What you have there is mostly " : " It is mostly ") << listed (carriers) << ".";
        if (which >= 3 && by <= -2.0)
            d.words << " Mastering also makes a song brighter.";
    }
    else if (which == widthRow)
    {
        const auto mix = c.mix.width * 100.0, song = c.song.width * 100.0;
        d.name = "Width";
        d.value = signedText (mix - song, 0) + "%";
        d.bar = (float) juce::jlimit (-1.0, 1.0, (mix - song) / 60.0);
        d.close = std::abs (mix - song) < 12.0;
        d.far = std::abs (mix - song) >= 35.0;
        d.words << "Above the low end, your mix is " << juce::roundToInt (mix) << "% wide and the reference " << juce::roundToInt (song) << "%. "
                << (d.close ? "That is close." : mix < song ? "Set panning can spread it out." : "Check that it still sounds good in mono.");
    }
    else
    {
        d.name = "Punch";
        d.value = signedText (c.mix.peakAbove - c.song.peakAbove, 1);
        d.bar = (float) juce::jlimit (-1.0, 1.0, (c.mix.peakAbove - c.song.peakAbove) / 12.0);
        d.counts = false;
        d.words << "Your peaks stand " << String (c.mix.peakAbove, 1) << " dB above the average, the reference's " << String (c.song.peakAbove, 1)
                << ". Compression and mastering bring them down later, so leave this as it is.";
    }
    return d;
}

/** The chosen one, or the range that is furthest off. */
int ReferenceView::shownRow() const
{
    if (row >= 0)
        return row;
    int most = 0;
    for (int i = 1; i < numRanges; ++i)
        if (std::abs (references.get().difference (i)) > std::abs (references.get().difference (most)))
            most = i;
    return most;
}

Rectangle<int> ReferenceView::rowArea (int i) const
{
    const auto height = rows.getHeight() / (int) numRows;
    return { rows.getX(), rows.getY() + i * height, rows.getWidth(), height };
}

void ReferenceView::resized()
{
    auto area = getLocalBounds().reduced (14, 12);
    const bool tight = getHeight() < 480;
    choice = area.removeFromTop (38);
    area.removeFromTop (tight ? 4 : 10);
    tabs = area.removeFromTop (42);
    auto inside = tabs;
    mixButton.setBounds (inside.removeFromLeft (tabs.getWidth() / 2).withTrimmedBottom (-2));
    songButton.setBounds (inside.withTrimmedBottom (-2));
    area.removeFromTop (tight ? 6 : 14);
    words = area.removeFromBottom (tight ? 122 : 156);
    rows = area.withHeight (juce::jmin (area.getHeight(), 40 * numRows));
    addButton.setBounds (getLocalBounds().withSizeKeepingCentre (172, 54).translated (0, tight ? 60 : 50));
}

void ReferenceView::paint (Graphics& g)
{
    const auto& t = look::theme();
    const auto* song = references.getCurrent();
    if (song == nullptr)
    {
        auto area = getLocalBounds().reduced (22, 0).withBottom (addButton.getY() - 8);
        g.setColour (t.text);
        g.setFont (look::font (18.0f, true));
        g.drawFittedText ("Compare with a finished song", area.removeFromTop (area.getHeight() - 92), juce::Justification::centredBottom, 2, 0.9f);
        g.setFont (look::font (14.0f));
        g.setColour (t.soft);
        g.drawFittedText ("Choose one that sounds the way you want your mix to sound. You hear both equally loud, and see where they differ.", area, juce::Justification::centred, 4, 0.9f);
        return;
    }
    rowparts::choice (g, choice, song->name);
    look::well (g, tabs, 21.0f, t.groove);

    const auto& c = references.get();
    if (! c.ready)
    {
        g.setFont (look::font (14.0f));
        g.setColour (song->error.isNotEmpty() ? t.warning : t.soft);
        const auto text = song->error.isNotEmpty() ? "Can't use this song. " + song->error + "."
                        : ! song->ready            ? String ("Listening to the reference...")
                        : follower.get() == nullptr ? "Listening to your mix... " + String (juce::roundToInt (follower.getProgress() * 100.0)) + "%"
                        : c.mix.any                ? String ("This part of the reference is silent")
                                                   : String ("This part of your mix is silent");
        g.drawFittedText (text, rows, juce::Justification::centred, 3, 0.9f);
        return;
    }

    const auto shown = shownRow();
    for (int i = 0; i < numRows; ++i)
    {
        const auto d = differenceOf (i);
        auto r = rowArea (i);
        if (i == shown)
        {
            g.setColour (t.key.withMultipliedAlpha (0.75f));
            g.fillRoundedRectangle (r.toFloat().reduced (0, 1.0f), 11.0f);
        }
        r.reduce (8, 0);
        g.setFont (look::font (14.0f, i == shown));
        g.setColour (t.text);
        g.drawText (d.name, r.removeFromLeft (72), juce::Justification::centredLeft, false);
        g.setFont (look::font (14.0f, true));
        g.drawText (d.value, r.removeFromRight (48), juce::Justification::centredRight, false);
        const auto bar = r.reduced (4, 0).withSizeKeepingCentre (r.getWidth() - 8, 14);
        look::well (g, bar, 7.0f, t.groove);
        const auto inner = bar.toFloat().reduced (3.0f, 3.0f);
        const auto middle = inner.getCentreX(), end = middle + d.bar * inner.getWidth() / 2;
        if (std::abs (end - middle) > 1.0f)
        {
            g.setColour (! d.counts ? t.soft.withMultipliedAlpha (0.6f) : d.close ? look::mint : d.far ? juce::Colour (0xffe2492f) : look::sun);
            g.fillRoundedRectangle (juce::jmin (middle, end), inner.getY(), std::abs (end - middle), inner.getHeight(), inner.getHeight() / 2);
        }
        g.setColour (t.text);
        g.fillRect (middle - 1.0f, (float) bar.getY() + 1.0f, 2.0f, (float) bar.getHeight() - 2.0f);
    }

    auto text = words.withTrimmedTop (8);
    auto small = text.removeFromBottom (words.getHeight() < 130 ? 42 : 58);
    g.setFont (look::font (14.0f));
    g.setColour (t.text);
    g.drawFittedText (differenceOf (shown).words, text, juce::Justification::topLeft, 6, 0.85f);
    g.setFont (look::font (12.0f));
    g.setColour (t.soft);
    const bool limited = references.isGainLimited();
    String about;
    if (! limited || small.getHeight() > 40)
        about << (c.mixLoops && c.songLoops ? "Your loop against the loop in the reference. " : c.mixLoops ? "Your loop against the whole reference. "
                  : c.songLoops ? "Your whole mix against the loop in the reference. " : "Whole song against whole song. ");
    const auto gain = juce::Decibels::gainToDecibels ((double) references.getGain());
    if (limited)
        about << "Your mix is louder than the reference can get. Pull Main down to hear both equally loud.";
    else
        about << "The reference plays " << String (std::abs (gain), 1) << " dB " << (gain > 0 ? "louder" : "quieter") << " to match.";
    g.drawFittedText (about, small, juce::Justification::bottomLeft, 4, 0.95f);
}

//==============================================================================
void ReferenceView::mouseDown (const juce::MouseEvent& e)
{
    if (references.getCurrent() == nullptr)
        return;
    if (choice.contains (e.getPosition()) || e.mods.isPopupMenu())
        return showMenu();
    if (! references.get().ready)
        return;
    for (int i = 0; i < numRows; ++i)
        if (rowArea (i).contains (e.getPosition()))
        {
            const bool off = row == i;
            row = off ? -1 : i;
            juce::StringArray paths;
            if (! off && i < numRanges)
                for (auto& carrier : references.carriersOf (i))
                    paths.add (carrier.path);
            if (onStems)
                onStems (paths);
            repaint();
        }
}

void ReferenceView::mouseMove (const juce::MouseEvent& e)
{
    const bool overRows = references.get().ready && rows.contains (e.getPosition()), overChoice = references.getCurrent() != nullptr && choice.contains (e.getPosition());
    setMouseCursor (overRows || overChoice ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    setTooltip (overChoice ? references.getCurrent()->file.getFullPathName() + "\nClick for another song"
                : overRows ? String ("How your mix differs, when both are equally loud. Right of the middle is more, left is less.\nClick to see which stems it is about.") : String());
}

void ReferenceView::showMenu()
{
    juce::PopupMenu menu;
    const auto safe = SafePointer<ReferenceView> (this);
    const auto& songs = references.getSongs();
    for (int i = 0; i < (int) songs.size(); ++i)
        menu.addItem (songs[(size_t) i]->name, true, i == references.getCurrentIndex(), [safe, i] { if (safe != nullptr && safe->onChoose) safe->onChoose (i); });
    menu.addSeparator();
    menu.addItem ("Add a song...", [safe] { if (safe != nullptr && safe->onAdd) safe->onAdd(); });
    menu.addItem ("Take this one off the list", [safe, i = references.getCurrentIndex()] { if (safe != nullptr && safe->onRemove) safe->onRemove (i); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (choice)).withDeletionCheck (*this));
}
