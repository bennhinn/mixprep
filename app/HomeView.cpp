#include "HomeView.h"
#include "Pictures.h"

using namespace mixprep;
using juce::Colour;
using juce::Graphics;
using juce::Path;
using juce::Rectangle;
using juce::String;

namespace
{
    constexpr int rowHeight = 92, rowGap = 13, margin = 16, above = 8;     // the margins are for the shadows and the ring around the chosen one

    void focusRing (Graphics& g, Rectangle<int> area, float radius)
    {
        g.setColour (look::theme().text);
        g.drawRoundedRectangle (area.toFloat().expanded (2.0f), radius + 2.0f, 2.0f);
    }
}

//==============================================================================
HomeView::Row::Row (HomeView& o, const KnownSong& s) : Button (s.folder.getFileName()), owner (o)
{
    setMouseClickGrabsKeyboardFocus (false);
    setPaintingIsUnclipped (true);
    onClick = [this] { open(); };
    setSong (s);
}

void HomeView::Row::setSong (const KnownSong& s)
{
    song = s;
    today = juce::Time::getCurrentTime();
    setTooltip (song.folder.getFullPathName() + "\nRight-click for more");
    setDescription (about() + ". " + state());
    repaint();
}

String HomeView::Row::about() const
{
    return String (song.numStems) + (song.numStems == 1 ? " stem, " : " stems, ") + (song.missing ? String ("its folder isn't where it was") : "opened " + dayText (song.opened, today));
}

String HomeView::Row::state() const
{
    return song.missing ? "Find the folder" : song.changedSinceExport() ? "Changed since export" : song.isExported() ? "Exported" : "Not exported yet";
}

void HomeView::Row::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = look::theme();
    const auto area = getLocalBounds().withTrimmedLeft (margin).withTrimmedRight (margin).withTrimmedBottom (rowGap);
    constexpr float radius = 22.0f;
    look::clay (g, area, radius, over && ! down ? t.key.interpolatedWith (juce::Colours::white, t.dark ? 0.08f : 0.6f) : t.key, down, 0.8f);
    if (hasKeyboardFocus (false))
        focusRing (g, area, radius);
    auto inside = area.withTrimmedLeft (14).withTrimmedRight (18).translated (0, down ? 1 : 0);

    // When each group plays, as in a song in a DAW.
    const auto screen = inside.removeFromLeft (84).withSizeKeepingCentre (84, 62);
    look::well (g, screen, 15.0f, t.groove);
    const auto lines = screen.toFloat().reduced (9.0f, 8.0f);
    const auto n = (float) song.parts.size(), gap = juce::jmin (9.75f, n > 1 ? (lines.getHeight() - 7.0f) / (n - 1) : 0.0f);
    for (size_t i = 0; i < song.parts.size(); ++i)
    {
        const auto& p = song.parts[i];
        const auto width = juce::jmax (8.0f, (p.end - p.start) * lines.getWidth());
        pictures::bar (g, lines.getX() + juce::jmin (p.start * lines.getWidth(), lines.getWidth() - width), lines.getCentreY() - 3.5f + gap * ((float) i - (n - 1) / 2), width, 7.0f, p.colour.isNotEmpty() ? look::colourFrom (p.colour) : look::groupColour (p.group, true).clay);
    }
    inside.removeFromLeft (18);

    const auto chip = inside.removeFromRight (52).withSizeKeepingCentre (52, 44);
    if (song.isExported() && ! song.missing && song.daw.isNotEmpty())
        owner.icons.drawChip (g, chip, song.daw);
    inside.removeFromRight (18);

    const auto font = look::font (14.0f, true);
    const auto label = state();
    const auto labelWidth = (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, label)) + 26;
    const auto colour = song.missing ? look::coral : ! song.isExported() ? t.groove : song.changedSinceExport() ? look::sun : look::mint;
    const auto pill = inside.removeFromRight (labelWidth).withSizeKeepingCentre (labelWidth, 32);
    look::well (g, pill, 16.0f, colour);
    g.setFont (font);
    g.setColour (song.missing ? look::coralInk : song.isExported() ? look::ink : t.text);
    g.drawText (label, pill, juce::Justification::centred, false);
    inside.removeFromRight (14);

    auto both = inside.withSizeKeepingCentre (inside.getWidth(), 46);
    g.setFont (look::font (18.0f, true));
    look::embossedText (g, song.folder.getFileName(), both.removeFromTop (25), juce::Justification::centredLeft, t.text, 0.6f, 1, 0.85f);
    g.setFont (look::font (14.0f));
    g.setColour (t.soft);
    g.drawFittedText (about(), both, juce::Justification::centredLeft, 1, 0.8f);
}

void HomeView::Row::open()
{
    if (owner.working)
        return;
    if (const auto& what = song.missing ? owner.onFind : owner.onOpen)
        what (juce::File (song.folder));        // a copy, because this row may go away
}

void HomeView::Row::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showMenu();
    else
        Button::mouseDown (e);
}

void HomeView::Row::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        Button::mouseUp (e);
}

void HomeView::Row::showMenu()
{
    if (owner.working)
        return;
    const auto folder = song.folder;
    const SafePointer<HomeView> view (&owner);
    const auto later = [view, folder] (std::function<void (const juce::File&)> HomeView::* what)
    {
        return [view, folder, what] { if (view != nullptr && ! view->working && (view->*what)) (view->*what) (folder); };
    };
    juce::PopupMenu menu;
    if (song.missing)
        menu.addItem ("Find the folder", later (&HomeView::onFind));
    else
    {
        menu.addItem ("Open", later (&HomeView::onOpen));
        menu.addItem ("Show the folder", [folder] { folder.revealToUser(); });
    }
    menu.addItem ("Take it off this list", later (&HomeView::onRemove));
    menu.showMenuAsync (look::menuOptions (owner).withMousePosition());
}

bool HomeView::Row::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
        owner.step (*this, key == juce::KeyPress::upKey ? -1 : 1);
    else if (key == juce::KeyPress::deleteKey && ! owner.working && owner.onRemove)
        owner.onRemove (juce::File (song.folder));
    else
        return Button::keyPressed (key);
    return true;
}

void HomeView::Row::focusGained (FocusChangeType)
{
    auto& v = owner.viewport;
    const auto top = getY() - 8, bottom = getBottom() + 4;
    if (top < v.getViewPositionY())
        v.setViewPosition (0, top);
    else if (bottom > v.getViewPositionY() + v.getViewHeight())
        v.setViewPosition (0, bottom - v.getViewHeight());
    repaint();
}

//==============================================================================
HomeView::HomeView (DawIcons& i) : icons (i), pool (juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("MixPrep songs").withDesiredThreadPriority (juce::Thread::Priority::low))
{
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (12);
    addAndMakeVisible (viewport);
    for (auto* b : { &chooseButton, &demoButton })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setPaintingIsUnclipped (true);
        addAndMakeVisible (b);
    }
    chooseButton.setTooltip ("Or drop a folder anywhere in this window (Ctrl+O)");
    chooseButton.onClick = [this] { if (onChoose) onChoose(); };
    demoButton.setTooltip ("Makes a short song with 17 stems in your Music folder");
    demoButton.onClick = [this] { if (onDemo) onDemo(); };
    setTitle ("Home");
    lookAndFeelChanged();
}

void HomeView::setSongs (std::vector<KnownSong> songs)
{
    // A song that is missing stays that way until it is found out again, so the list doesn't flicker.
    for (auto& s : songs)
        for (auto& r : rows)
            if (r->song.folder == s.folder)
                s.missing = r->song.missing;

    const bool same = songs.size() == rows.size() && std::equal (songs.begin(), songs.end(), rows.begin(), [] (auto& s, auto& r) { return s.folder == r->song.folder; });
    if (same)
        for (size_t i = 0; i < rows.size(); ++i)
            rows[i]->setSong (songs[i]);
    else
    {
        rows.clear();
        for (auto& s : songs)
        {
            rows.push_back (std::make_unique<Row> (*this, s));
            content.addAndMakeVisible (*rows.back());
        }
        viewport.setViewPosition (0, 0);
        updateRows();
    }
    repaint();
    lookForFolders();
}

void HomeView::lookForFolders()
{
    std::vector<KnownSong> songs;
    for (auto& r : rows)
        songs.push_back (r->song);
    if (songs.empty())
        return;
    pool.addJob ([safe = SafePointer<HomeView> (this), songs, id = ++lookup]() mutable
    {
        for (auto& s : songs)
        {
            if (const auto* job = juce::ThreadPoolJob::getCurrentThreadPoolJob(); job != nullptr && job->shouldExit())
                return;
            SongMemory::look (s);
        }
        juce::MessageManager::callAsync ([safe, songs = std::move (songs), id]
        {
            if (safe == nullptr || safe->lookup != id)
                return;
            for (auto& r : safe->rows)
                for (auto& s : songs)
                    if (r->song.folder == s.folder && (r->song.missing != s.missing || r->song.exported != s.exported))
                        r->setSong (s);
        });
    });
}

void HomeView::setMessage (const String& text, look::Tone t)
{
    if (message == text && tone == t)
        return;
    message = text;
    tone = t;
    repaint (right);
}

String HomeView::getTooltip()       { return words.contains (getMouseXYRelative()) ? message : String(); }

void HomeView::setWorking (bool is)
{
    if (std::exchange (working, is) == is)
        return;
    chooseButton.setVisible (! is);
    demoButton.setVisible (! is);
    content.setEnabled (! is);
    repaint();
}

void HomeView::setDragging (bool is)
{
    if (std::exchange (dragging, is) != is)
        repaint();
}

void HomeView::lookAndFeelChanged()
{
    chooseButton.setColour (juce::TextButton::buttonColourId, look::theme().accent);
    chooseButton.setColour (juce::TextButton::textColourOffId, look::theme().accentInk);
}

bool HomeView::keyPressed (const juce::KeyPress& key)
{
    // From wherever the keyboard is, the arrows go to the list.
    if ((key == juce::KeyPress::upKey || key == juce::KeyPress::downKey) && ! rows.empty())
    {
        rows.front()->grabKeyboardFocus();
        return true;
    }
    return false;
}

void HomeView::step (const Row& from, int by)
{
    for (int i = 0; i < (int) rows.size(); ++i)
        if (rows[(size_t) i].get() == &from && juce::isPositiveAndBelow (i + by, (int) rows.size()))
            return rows[(size_t) (i + by)]->grabKeyboardFocus();
}

void HomeView::updateRows()
{
    viewport.setVisible (! rows.empty());
    const auto width = viewport.getWidth(), height = above + (rowHeight + rowGap) * (int) rows.size() + 6;
    const bool scrolls = height > viewport.getHeight();
    content.setSize (width - (scrolls ? viewport.getScrollBarThickness() : 0), juce::jmax (height, viewport.getHeight()));
    for (int i = 0; i < (int) rows.size(); ++i)
        rows[(size_t) i]->setBounds (0, above + (rowHeight + rowGap) * i, width - (scrolls ? 6 : 0), rowHeight + rowGap);
}

void HomeView::resized()
{
    auto area = getLocalBounds();
    right = area.removeFromRight (juce::jlimit (330, 404, area.getWidth() * 35 / 100));
    left = area.withTrimmedRight (20);

    auto list = left.reduced (24, 0).withTrimmedTop (20);
    title = list.removeFromTop (30);
    list.removeFromTop (16 - above);
    viewport.setBounds (list.expanded (margin, 0).withTrimmedBottom (8));
    updateRows();

    const bool low = getHeight() < 620;
    auto inside = right.reduced (28, low ? 20 : 26);
    demoButton.setBounds (inside.removeFromBottom (60).expanded (6, 0));
    inside.removeFromBottom (low ? 2 : 6);
    chooseButton.setBounds (inside.removeFromBottom (68).expanded (6, 0));
    inside.removeFromBottom (low ? 10 : 18);
    drop = inside;
}

void HomeView::paint (Graphics& g)
{
    const auto& t = look::theme();
    g.setFont (look::font (21.0f, true));
    g.setColour (t.text);
    look::embossedText (g, rows.empty() ? "How it works" : "Your songs", title, juce::Justification::centredLeft);
    if (rows.empty())
        pictures::steps (g, left.reduced (24, 0).withTrimmedTop (62).withTrimmedBottom (24));
    paintDrop (g);
}

void HomeView::paintDrop (Graphics& g)
{
    const auto& t = look::theme();
    const auto edge = drop.toFloat().reduced (1.5f);
    Path outline;
    outline.addRoundedRectangle (edge, 24.0f);
    if (dragging)
    {
        g.setColour (t.accent.withAlpha (0.25f));
        g.fillPath (outline);
        g.setColour (t.accent);
        g.strokePath (outline, juce::PathStrokeType (4.0f));
    }
    else
    {
        Path dashes;
        const float lengths[] { 9.0f, 7.0f };
        juce::PathStrokeType (3.0f).createDashedStroke (dashes, outline, lengths, 2);
        g.setColour (t.soft.withAlpha (0.8f));
        g.fillPath (dashes);
    }

    // Everything is in the middle, and the picture takes what the words leave.
    const auto text = message.isNotEmpty() ? message : String ("Your original files are never changed.");
    juce::AttributedString lines (text);
    lines.setFont (look::font (15.0f));
    lines.setColour (look::colourFor (message.isNotEmpty() ? tone : look::Tone::soft));
    lines.setJustification (juce::Justification::centredTop);
    juce::TextLayout layout;
    const auto room = drop.reduced (18, 12);
    layout.createLayout (lines, (float) room.getWidth());
    const auto textHeight = juce::jlimit (22, 80, (int) std::ceil (layout.getHeight()));
    const auto art = juce::jlimit (0.0f, 1.0f, (float) (room.getHeight() - 62 - 10 - textHeight - 8) / 172.0f);
    const bool hasArt = art > 0.3f;
    auto middle = room.withSizeKeepingCentre (room.getWidth(), juce::jmin (room.getHeight(), (hasArt ? juce::roundToInt (172.0f * art) + 8 : 0) + 62 + 10 + textHeight));
    if (hasArt)
    {
        const auto place = middle.removeFromTop (juce::roundToInt (172.0f * art) + 8).toFloat();
        Graphics::ScopedSaveState state (g);
        g.addTransform (juce::AffineTransform::scale (art).translated (place.getCentreX() - 105.0f * art, place.getY()));
        pictures::folder (g);
    }
    g.setFont (look::font (25.0f, true));
    look::embossedText (g, working ? "One moment" : dragging ? "Let go\nto open it" : "Drop a folder\nof stems here", middle.removeFromTop (62), juce::Justification::centred, t.text, 0.85f, 2);
    middle.removeFromTop (10);
    words = middle;
    Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (words);
    layout.draw (g, words.toFloat());
}
