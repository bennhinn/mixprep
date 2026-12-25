#include "HomeView.h"

using namespace mixprep;
using juce::Colour;
using juce::Graphics;
using juce::Path;
using juce::Rectangle;
using juce::String;

namespace
{
    constexpr int rowHeight = 92, rowGap = 13, margin = 16, above = 8;     // the margins are for the shadows and the ring around the chosen one

    const juce::Colour lilac { 0xffe7a2e2 }, lime { 0xffa9d374 };

    void bar (Graphics& g, float x, float y, float w, float h, Colour c)
    {
        g.setColour (c);
        g.fillRoundedRectangle (x, y, w, h, juce::jmin (w, h) / 2);
    }

    void focusRing (Graphics& g, Rectangle<int> area, float radius)
    {
        g.setColour (look::theme().text);
        g.drawRoundedRectangle (area.toFloat().expanded (2.0f), radius + 2.0f, 2.0f);
    }

    /** A yellow folder with three stems in it, 210 by 160. */
    void folder (Graphics& g)
    {
        Path back;
        back.addRoundedRectangle (14.0f, 24.0f, 78.0f, 60.0f, 16.0f);
        back.addRoundedRectangle (14.0f, 44.0f, 182.0f, 114.0f, 16.0f);
        g.setColour (Colour (0xffe9a93a));
        g.fillPath (back);
        bar (g, 38, 14, 126, 30, look::coral);
        bar (g, 60, 38, 116, 30, look::mint);
        bar (g, 34, 60, 104, 30, lilac);
        Path front;
        front.addRoundedRectangle (14.0f, 84.0f, 182.0f, 74.0f, 16.0f, 16.0f, false, false, true, true);
        g.setColour (look::sun);
        g.fillPath (front);
        bar (g, 22, 90, 166, 5, Colour (0xffffe3a3));
    }

    /** What happens in this step, 216 by 150. */
    void picture (Graphics& g, int step)
    {
        const auto card = [&] (float x, float w)
        {
            look::clay (g, Rectangle<float> (x, 10, w, 130).toNearestInt(), 21.0f, look::cream, false, 0.7f);
        };
        if (step == 0)
        {
            card (8, 200);
            bar (g, 26, 28, 150, 18, look::coral);
            bar (g, 26, 53, 110, 18, look::sun);
            bar (g, 26, 78, 164, 18, lime);
            bar (g, 26, 103, 128, 18, lilac);
        }
        else if (step == 1)
        {
            card (8, 200);
            const Colour colours[] { look::coral, look::sun, look::mint, lilac };
            const float heights[] { 52, 74, 44, 86 };
            for (int i = 0; i < 4; ++i)
            {
                const auto x = 38.0f + 44.0f * (float) i;
                bar (g, x, 28, 8, 94, Colour (0xffc5c3e6));
                look::clay (g, Rectangle<float> (x - 13, heights[i], 34, 22).toNearestInt(), 8.0f, colours[i], false, 0.4f);
            }
        }
        else
        {
            card (86, 122);
            const Colour colours[] { look::coral, look::sun, lime, look::mint, lilac };
            for (int i = 0; i < 5; ++i)
                bar (g, 98, 30.0f + 21.0f * (float) i, 98, 13, colours[i]);
            Graphics::ScopedSaveState state (g);
            g.addTransform (juce::AffineTransform::rotation (-0.157f, 52, 76));
            g.setColour (look::ink.withAlpha (0.18f));
            g.fillRoundedRectangle (9, 43, 88, 76, 18);
            g.setColour (look::coral);
            g.fillRoundedRectangle (8, 38, 88, 76, 18);
            for (const auto& [y, w] : { std::pair { 56.0f, 48.0f }, { 72.0f, 34.0f }, { 88.0f, 42.0f } })
                bar (g, 28, y, w, 9, look::cream);
        }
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
        bar (g, lines.getX() + juce::jmin (p.start * lines.getWidth(), lines.getWidth() - width), lines.getCentreY() - 3.5f + gap * ((float) i - (n - 1) / 2), width, 7.0f, look::groupColour (p.group, true).clay);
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
        paintSteps (g);
    paintDrop (g);
}

void HomeView::paintSteps (Graphics& g)
{
    struct Step { const char* name; const char* text; };
    static const Step steps[] { { "Drop your stems", "MixPrep names them, sorts them into groups and marks what needs a look." },
                                { "Set the mix", "Levels, panning, polarity and a final check. You hear every change, and nothing moves by itself." },
                                { "Drag it into your DAW", "Folders, colours, buses, faders and pan come along." } };
    const auto& t = look::theme();
    auto area = left.reduced (24, 0).withTrimmedTop (62).withTrimmedBottom (24);
    const auto height = (area.getHeight() - 2 * 16) / 3;
    for (int i = 0; i < 3; ++i)
    {
        auto row = area.removeFromTop (height);
        area.removeFromTop (16);
        look::well (g, row, 20.0f, t.groove);
        row = row.reduced (18, 8);
        const auto scale = juce::jmin (1.0f, (float) row.getHeight() / 150.0f, (float) row.getWidth() * 0.36f / 216.0f);
        const auto art = row.removeFromLeft (juce::roundToInt (216.0f * scale)).toFloat();
        {
            Graphics::ScopedSaveState state (g);
            g.addTransform (juce::AffineTransform::scale (scale).translated (art.getX(), art.getCentreY() - 75.0f * scale));
            picture (g, i);
        }
        row.removeFromLeft (24);

        juce::AttributedString explanation (steps[i].text);
        explanation.setFont (look::font (16.0f));
        explanation.setColour (t.text);
        juce::TextLayout layout;
        layout.createLayout (explanation, (float) row.getWidth());
        auto text = row.withSizeKeepingCentre (row.getWidth(), 34 + 8 + (int) std::ceil (layout.getHeight()));
        auto head = text.removeFromTop (34);
        const auto number = head.removeFromLeft (34);
        look::clay (g, number, 17.0f, look::mint, false, 0.5f);
        g.setFont (look::font (17.0f, true));
        g.setColour (look::ink);
        g.drawText (String (i + 1), number, juce::Justification::centred);
        head.removeFromLeft (12);
        g.setFont (look::font (20.0f, true));
        look::embossedText (g, steps[i].name, head, juce::Justification::centredLeft, t.text, 0.6f, 1, 0.8f);
        text.removeFromTop (8);
        layout.draw (g, text.toFloat());
    }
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
        folder (g);
    }
    g.setFont (look::font (25.0f, true));
    look::embossedText (g, working ? "One moment" : dragging ? "Let go\nto open it" : "Drop a folder\nof stems here", middle.removeFromTop (62), juce::Justification::centred, t.text, 0.85f, 2);
    middle.removeFromTop (10);
    words = middle;
    Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (words);
    layout.draw (g, words.toFloat());
}
