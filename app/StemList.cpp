#include "StemList.h"
#include "Report.h"

using namespace mixprep;
using juce::String;

static constexpr int rowHeight = 40;

StemList::StemList()
{
    list.setModel (this);
    list.setRowHeight (rowHeight);
    list.setTitle ("Stems");
    list.setMultipleSelectionEnabled (true);
    addAndMakeVisible (list);

    nameEditor.setTitle ("New name");
    nameEditor.setFont (look::font (15.0f));
    nameEditor.setInputRestrictions (100);
    nameEditor.setIndents (10, 5);
    nameEditor.onReturnKey = [this] { finishRenaming (true); };
    nameEditor.onEscapeKey = [this] { finishRenaming (false); };
    nameEditor.onFocusLost = [this] { finishRenaming (true); };
    // Inside the scrolled area, so it stays on its row.
    list.getViewport()->getViewedComponent()->addChildComponent (nameEditor);
}

StemList::~StemList()
{
    renaming = -1;
    list.setModel (nullptr);
}

void StemList::setSession (const Session* newSession, const std::vector<int>& selectedFiles)
{
    finishRenaming (false);
    session = newSession;
    rows.clear();
    songLength = 0;
    if (session != nullptr)
        for (auto& s : session->files)
            songLength = juce::jmax (songLength, s.audio.readable ? s.audio.seconds() : 0.0);
    juce::SparseSet<int> selection;

    for (int i = 0; session != nullptr && i < (int) session->files.size(); ++i)
    {
        const auto& s = session->files[(size_t) i];
        if (onlyToCheck && ! needsCheck (s))
            continue;
        const auto row = (int) rows.size();
        const bool sameGroup = row > 0 && headingOf (*stemAt (row - 1)) == headingOf (s);
        rows.push_back ({ i, sameGroup ? rows.back().first : row, 0 });
        for (auto j = (size_t) rows.back().first; j < rows.size(); ++j)
            rows[j].count = row + 1 - rows[j].first;
        if (std::find (selectedFiles.begin(), selectedFiles.end(), i) != selectedFiles.end())
            selection.addRange ({ row, row + 1 });
    }
    list.updateContent();
    list.setSelectedRows (selection, juce::dontSendNotification);
    if (! selection.isEmpty())
        list.scrollToEnsureRowIsOnscreen (selection[0]);
    list.repaint();
    repaint();
}

void StemList::setOnlyToCheck (bool only)
{
    if (onlyToCheck == only)
        return;
    finishRenaming (true);
    const auto selected = getSelectedFiles();
    onlyToCheck = only;
    setSession (session, selected);
    if (getSelectedFiles().empty())
        scrollToTop();
    if (onSelectionChange)
        onSelectionChange();
}

bool StemList::needsCheck (const StemFile& s)
{
    return ! s.issues.empty() || ! s.audio.readable || s.name.confidence != Confidence::sure;
}

look::GroupColour StemList::colourOf (const StemFile& s)
{
    return s.audio.readable && s.colour.isNotEmpty() ? look::clayWithInk (look::colourFrom (s.colour)) : look::groupColour (s.name.group, s.audio.readable);
}

std::vector<juce::Range<double>> StemList::partsOf (const StemFile& s)
{
    auto parts = s.parts;
    for (auto& p : parts)
        p = { p.getStart() / s.audio.seconds(), p.getEnd() / s.audio.seconds() };
    return parts;
}

static look::GroupColour blockColour (const StemFile& s)  { return look::groupColour (s.name.group, s.audio.readable); }

String StemList::headingOf (const StemFile& s)
{
    return ! s.audio.readable ? String ("Can't use") : s.name.group.isEmpty() ? String ("Unsorted") : s.name.group;
}

void StemList::setEditable (bool shouldBe)
{
    if (! shouldBe)
        finishRenaming (false);
    editable = shouldBe;
}

void StemList::scrollToTop()
{
    list.getViewport()->setViewPosition (0, 0);
}

void StemList::setPlayhead (double seconds)
{
    if (juce::approximatelyEqual (seconds, playhead))
        return;
    const auto refresh = [this]
    {
        if (playhead < 0 || songLength <= 0)
            return;
        const auto lane = columnsFor ({ list.getVisibleRowWidth(), rowHeight }).clip;
        list.repaint (lane.getX() + juce::roundToInt (playhead / songLength * lane.getWidth()) - 6, 0, 12, list.getHeight());
    };
    refresh();
    playhead = seconds;
    refresh();
}

void StemList::setWholeSong (bool shouldBe)
{
    finishRenaming (true);
    wholeSong = shouldBe;
    list.repaint();
}

bool StemList::isHeard (const StemFile& s) const  { return soloed.empty() ? ! s.mix.mute : isSoloed (s); }

void StemList::forgetSolos()  { soloed.clear(); }

/** Solo for all these stems, or for none of them when they all have it. */
void StemList::toggleSolo (const std::vector<int>& files)
{
    std::vector<String> paths;
    for (auto f : files)
        if (session->files[(size_t) f].audio.readable)
            paths.push_back (session->files[(size_t) f].relativePath);
    const bool allOn = std::all_of (paths.begin(), paths.end(), [&] (auto& p) { return soloed.count (p) > 0; });
    for (auto& p : paths)
        if (allOn)
            soloed.erase (p);
        else
            soloed.insert (p);
    list.repaint();
    if (onSoloChange)
        onSoloChange();
}

const StemFile* StemList::stemAt (int row) const
{
    return session != nullptr && juce::isPositiveAndBelow (row, (int) rows.size())
             ? &session->files[(size_t) rows[(size_t) row].file] : nullptr;
}

std::vector<int> StemList::getSelectedFiles() const
{
    std::vector<int> files;
    const auto selected = list.getSelectedRows();
    for (int i = 0; i < selected.size(); ++i)
        if (stemAt (selected[i]) != nullptr)
            files.push_back (rows[(size_t) selected[i]].file);
    return files;
}

//==============================================================================
void StemList::startRenaming()
{
    finishRenaming (true);
    const auto files = getSelectedFiles();
    if (! editable || files.size() != 1 || ! session->files[(size_t) files[0]].audio.readable)
        return;

    const auto row = (int) (std::find_if (rows.begin(), rows.end(), [&] (auto& r) { return r.file == files[0]; }) - rows.begin());
    list.scrollToEnsureRowIsOnscreen (row);
    const auto height = list.getRowHeight();
    nameEditor.setBounds (columnsFor ({ 0, row * height, list.getVisibleRowWidth(), height }).name.expanded (12, 0).reduced (0, 4));
    nameEditor.setText (session->files[(size_t) files[0]].name.cleanName, false);
    nameEditor.setVisible (true);
    nameEditor.toFront (false);
    nameEditor.grabKeyboardFocus();
    nameEditor.selectAll();
    renaming = files[0];
}

void StemList::finishRenaming (bool keep)
{
    if (renaming < 0)
        return;
    const auto file = std::exchange (renaming, -1);     // hiding the editor calls this again
    const auto text = nameEditor.getText();
    const bool hadFocus = nameEditor.hasKeyboardFocus (true);
    nameEditor.setVisible (false);
    if (hadFocus)
        list.grabKeyboardFocus();
    if (keep && onRename)
        onRename (file, text);
}

void StemList::showGroupMenu()
{
    const auto files = getSelectedFiles();
    if (! editable || files.empty())
        return;

    juce::PopupMenu menu;
    menu.addItem ("Rename", files.size() == 1 && session->files[(size_t) files[0]].audio.readable, false,
                  [safe = SafePointer<StemList> (this)] { if (safe != nullptr) safe->startRenaming(); });
    if (const auto* s = &session->files[(size_t) files[0]]; s->audio.readable)
        menu.addItem ("Colour...", [safe = SafePointer<StemList> (this), files, group = s->name.group, at = juce::Rectangle<int> (juce::Desktop::getMousePosition(), juce::Desktop::getMousePosition()).expanded (4)]
        {
            if (safe != nullptr && safe->editable && safe->onColour)
                safe->onColour (files, group, false, at);
        });
    menu.addSectionHeader (files.size() == 1 ? String ("Move to group") : "Move " + String ((int) files.size()) + " stems to group");

    auto groups = session->groups;
    groups.add ({});
    for (auto& group : groups)
    {
        int usable = 0, here = 0;
        for (auto f : files)
        {
            usable += session->files[(size_t) f].audio.readable;
            here += session->files[(size_t) f].audio.readable && session->files[(size_t) f].name.group == group;
        }
        menu.addItem (group.isEmpty() ? String ("Unsorted") : group, usable > 0, usable > 0 && here == usable,
                      [safe = SafePointer<StemList> (this), files, group]
                      {
                          if (safe != nullptr && safe->editable && safe->onMove)
                              safe->onMove (files, group, -1);
                      });
    }
    menu.showMenuAsync (look::menuOptions (*this).withMousePosition());
}

void StemList::mute (const std::vector<int>& files)
{
    if (editable && onMute && ! files.empty())
        onMute (files);
}

void StemList::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (stemAt (row) == nullptr)
        return;
    const auto c = columnsFor ({ list.getVisibleRowWidth(), rowHeight });
    if (e.mods.isPopupMenu() && c.group.contains (e.getPosition()))
    {
        if (const auto* s = stemAt (row); s->audio.readable && editable && onColour)
            onColour (getSelectedFiles(), s->name.group, true, juce::Rectangle<int> (e.getScreenPosition(), e.getScreenPosition()).expanded (4));
    }
    else if (e.mods.isPopupMenu())
        showGroupMenu();
    else if (wholeSong && c.mute.expanded (2, 6).contains (e.getPosition()))
        mute ({ rows[(size_t) row].file });
    else if (wholeSong && c.solo.expanded (2, 6).contains (e.getPosition()))
        toggleSolo ({ rows[(size_t) row].file });
}

void StemList::listBoxItemDoubleClicked (int, const juce::MouseEvent& e)
{
    const auto c = columnsFor ({ list.getVisibleRowWidth(), rowHeight });
    if (! wholeSong || ! c.mute.getUnion (c.solo).expanded (4, 6).contains (e.getPosition()))
        startRenaming();
}

void StemList::returnKeyPressed (int)  { startRenaming(); }

bool StemList::keyPressed (const juce::KeyPress& key)
{
    const auto letter = key.getModifiers().isAnyModifierKeyDown() ? 0 : juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) key.getKeyCode());
    if (key == juce::KeyPress::F2Key)
        startRenaming();
    else if (wholeSong && letter == 'm')
        mute (getSelectedFiles());
    else if (wholeSong && letter == 's')
        toggleSolo (getSelectedFiles());
    else
        return false;
    return true;
}

//==============================================================================
juce::var StemList::getDragSourceDescription (const juce::SparseSet<int>& selected)
{
    if (! editable)
        return {};
    for (int i = 0; i < selected.size(); ++i)
        if (auto* s = stemAt (selected[i]); s != nullptr && s->audio.readable)
        {
            // The list takes a picture of the rows next, and that shouldn't show pieces of their blocks.
            takingDragImage = true;
            juce::MessageManager::callAsync ([safe = SafePointer<StemList> (this)] { if (safe != nullptr) safe->takingDragImage = false; });
            return "stems";
        }
    return {};
}

bool StemList::isInterestedInDragSource (const SourceDetails& d)  { return editable && d.description == "stems"; }

void StemList::itemDragEnter (const SourceDetails& d)
{
    beginDragAutoRepeat (40);       // keeps the list scrolling while the mouse rests at an edge
    itemDragMove (d);
}

void StemList::itemDragMove (const SourceDetails& d)
{
    const auto p = list.getLocalPoint (this, d.localPosition);
    list.getViewport()->autoScroll (p.x, p.y, 24, 12);

    if (rows.empty())
        return;
    const auto y = juce::jmax (0, p.y + list.getViewport()->getViewPositionY());
    Drop next { juce::jmin (y / rowHeight, (int) rows.size() - 1), y % rowHeight >= rowHeight / 2 || y / rowHeight >= (int) rows.size() };

    // Stems that can't be used stay at the end, so nothing goes below or between them.
    while (next.row >= 0 && ! stemAt (next.row)->audio.readable)
        next = { next.row - 1, true };
    setDrop (next);
}

void StemList::itemDragExit (const SourceDetails&)  { setDrop ({}); }

void StemList::itemDropped (const SourceDetails&)
{
    const auto where = drop;
    setDrop ({});
    if (auto* s = stemAt (where.row); s != nullptr && onMove)
        onMove (getSelectedFiles(), s->name.group, rows[(size_t) where.row].file + (where.after ? 1 : 0));
}

void StemList::setDrop (Drop d)
{
    if (! (std::exchange (drop, d) == d))
        repaint();
}

void StemList::paintOverChildren (juce::Graphics& g)
{
    if (stemAt (drop.row) == nullptr)
        return;
    const auto row = list.getRowPosition (drop.row, true).translated (list.getX(), list.getY());
    const auto y = drop.after ? row.getBottom() : row.getY();
    if (y < 0 || y > getHeight())
        return;
    const auto c = columnsFor (row);
    const juce::Rectangle<int> line (c.row.getX(), juce::jlimit (0, getHeight() - 6, y - 3), c.row.getWidth(), 6);
    g.setColour (look::cream);
    g.fillRoundedRectangle (line.expanded (2, 1).toFloat(), 4.0f);
    g.setColour (blockColour (*stemAt (drop.row)).clay.darker (0.6f));
    g.fillRoundedRectangle (line.toFloat(), 3.0f);
}

StemList::Columns StemList::columnsFor (juce::Rectangle<int> area) const
{
    Columns c;
    area.removeFromLeft (4);
    c.group = area.removeFromLeft (92);
    area.removeFromLeft (8);
    c.row = area.withTrimmedRight (4);
    area = c.row.reduced (5, 0);
    area.removeFromLeft (10);
    c.number = area.removeFromLeft (30);
    c.name = area.removeFromLeft (juce::jlimit (150, 280, area.proportionOfWidth (0.31f)));
    area.removeFromLeft (wholeSong ? 6 : 12);
    if (wholeSong)
    {
        c.mute = area.removeFromLeft (26).withSizeKeepingCentre (26, 26);
        area.removeFromLeft (4);
        c.solo = area.removeFromLeft (26).withSizeKeepingCentre (26, 26);
        area.removeFromLeft (10);
    }
    c.clip = area.withSizeKeepingCentre (area.getWidth(), 30);
    return c;
}

/** As long as the stem is, compared with the longest one. */
juce::Rectangle<int> StemList::clipFor (const StemFile& s, juce::Rectangle<int> lane) const
{
    const auto share = s.audio.readable && songLength > 0 ? s.audio.seconds() / songLength : 1.0;
    return lane.withWidth (juce::jlimit (juce::jmin (30, lane.getWidth()), lane.getWidth(), juce::roundToInt (share * lane.getWidth())));
}

void StemList::resized()
{
    list.setBounds (getLocalBounds());
}

void StemList::paint (juce::Graphics& g)
{
    if (session == nullptr || ! rows.empty())
        return;
    g.setFont (look::font (24.0f, true));
    look::embossedText (g, "Nothing left to check", getLocalBounds(), juce::Justification::centred);
}

/** The few words that fit on a clip. The whole message is beside the list. */
static String shortNote (const StemFile& s)
{
    static const std::map<String, String> notes {
        { "silent", "Silent" }, { "clipping", "Clipped" }, { "over_zero", "Over 0 dB" }, { "dc_offset", "DC offset" },
        { "fake_stereo", "Both sides the same" }, { "one_sided", "One side silent" }, { "duplicate", "Duplicate" },
        { "invalid_samples", "Damaged audio" }, { "unreadable", "Can't be read" } };

    String note;
    if (! s.issues.empty())
    {
        const auto& i = s.issues.front();
        const auto found = notes.find (i.code);
        note = i.code == "sample_rate" ? mixprep::formatRate (s.audio.sampleRate) + " file" : found != notes.end() ? found->second : i.message;
        if (s.issues.size() > 1)
            note << "  +" << (int) s.issues.size() - 1;
    }
    else if (s.audio.readable && s.name.confidence == Confidence::guess)
        note = s.name.group + "?";
    else if (s.audio.readable && s.name.confidence == Confidence::unsorted)
        note = "Which group?";
    return note;
}

void StemList::paintListBoxItem (int index, juce::Graphics& g, int width, int height, bool selected)
{
    auto* s = stemAt (index);
    if (s == nullptr)
        return;
    const auto& row = rows[(size_t) index];
    const auto c = columnsFor ({ width, height });
    const auto left = juce::Justification::centredLeft;
    const auto colours = colourOf (*s);

    // Every row draws its own slice of the group's block.
    const auto drawBlock = [&] (int ofRow)
    {
        const auto& r = rows[(size_t) ofRow];
        const auto area = c.group.withY ((r.first - index) * height).withHeight (r.count * height).reduced (0, 4);
        look::clay (g, area, 18.0f, blockColour (*stemAt (ofRow)).clay, false, 0.6f);
        return area;
    };
    if (! takingDragImage)
    {
        if (index > 0 && index == row.first)
            drawBlock (index - 1);              // its shadow falls on this row
        const auto block = drawBlock (index);

        // The name stays in the part of the block that is on the screen.
        const auto view = list.getViewport()->getViewArea().translated (0, -index * height);
        const auto seen = block.getIntersection (block.withY (view.getY()).withHeight (view.getHeight()));
        const auto label = seen.getHeight() >= 32 ? seen : seen.getY() > block.getY() ? block.withTop (block.getBottom() - 32) : block.withHeight (32);
        g.setFont (look::font (16.0f, true));
        look::embossedText (g, headingOf (*s), label.reduced (5, 0), juce::Justification::centred, blockColour (*s).ink, 0.5f, row.count > 1 ? 2 : 1, 0.7f);
    }

    if (selected)
    {
        g.setColour (look::theme().selection);
        g.fillRoundedRectangle (c.row.reduced (0, 1).toFloat(), (float) height / 2 - 1.0f);
    }

    g.setFont (look::font (15.0f));
    g.setColour (look::theme().soft);
    if (s->audio.readable)
        g.drawText (s->proposedFileName.upToFirstOccurrenceOf ("_", false, false), c.number, left);
    look::embossedText (g, s->audio.readable ? s->name.cleanName : s->file.getFileName(), c.name, left);

    const auto clip = clipFor (*s, c.clip);
    if (clip.getWidth() < c.clip.getWidth() - 2 || ! s->parts.empty())
        look::well (g, c.clip, 15.0f, look::theme().groove);
    const bool silenced = wholeSong && s->audio.readable && ! isHeard (*s);
    if (silenced)
        g.beginTransparencyLayer (0.3f);
    look::clip (g, clip, 15.0f, colours, s->audio.overview, String::toHexString ((juce::int64) s->audio.audioHash), partsOf (*s));
    if (silenced)
        g.endTransparencyLayer();

    if (wholeSong && s->audio.readable)
        for (const bool solo : { false, true })
        {
            const auto area = solo ? c.solo : c.mute;
            const bool on = solo ? isSoloed (*s) : s->mix.mute;
            look::clay (g, area, 10.0f, on ? (solo ? look::sun : look::coral) : look::theme().key, false, 0.3f);
            g.setFont (look::font (14.0f, true));
            g.setColour (on ? look::ink : look::theme().text.withAlpha (0.8f));
            g.drawText (solo ? "S" : "M", area, juce::Justification::centred);
        }

    if (playhead >= 0 && songLength > 0)
    {
        if (wholeSong)
            look::songLine (g, (float) c.clip.getX() + (float) (playhead / songLength) * (float) c.clip.getWidth(), juce::Rectangle<int> (width, height).toFloat());
        else if (selected && s->audio.readable && playhead <= s->audio.seconds())
            look::playhead (g, clip.toFloat(), 15.0f, playhead / juce::jmax (0.001, s->audio.seconds()));
    }

    if (const auto note = shortNote (*s); note.isNotEmpty())
    {
        const auto font = look::font (13.0f);
        g.setFont (font);
        const auto w = juce::jmin (c.clip.getWidth() - 8, (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, note)) + 24);
        const auto tag = c.clip.withTrimmedRight (4).removeFromRight (w).reduced (0, 4);
        g.setColour (look::ink.withAlpha (0.25f));
        g.fillRoundedRectangle (tag.toFloat().translated (0, 1.0f), 11.0f);
        g.setColour (look::cream);
        g.fillRoundedRectangle (tag.toFloat(), 11.0f);
        g.setColour (look::ink);
        g.drawText (note, tag.reduced (10, 0), juce::Justification::centred);
    }
}

void StemList::listWasScrolled()  { list.repaint(); }       // for the names on the blocks

void StemList::selectedRowsChanged (int)
{
    if (onSelectionChange)
        onSelectionChange();
}

String StemList::getTooltipForRow (int index)
{
    const auto mouse = list.getMouseXYRelative().x;
    if (const auto c = columnsFor ({ list.getVisibleRowWidth(), rowHeight }); wholeSong && mouse >= c.mute.getX() - 2 && mouse < c.solo.getRight() + 2)
        return mouse < c.solo.getX() - 2 ? "Mute (M). Also muted in the song file."
                                         : "Solo (S). Only for listening.";

    if (mouse < columnsFor ({ list.getVisibleRowWidth(), rowHeight }).group.getRight() && stemAt (index) != nullptr && stemAt (index)->audio.readable)
        return "Right-click to choose a colour for " + headingOf (*stemAt (index));

    juce::StringArray lines;
    if (auto* s = stemAt (index))
        for (auto& i : s->issues)
            lines.add (i.message);
    return lines.joinIntoString ("\n");
}

String StemList::getNameForRow (int index)
{
    auto* s = stemAt (index);
    if (s == nullptr)
        return {};
    auto name = headingOf (*s) + ": " + s->name.cleanName + ", from " + s->relativePath;
    if (wholeSong)
        name << (soloed.count (s->relativePath) > 0 ? ", solo" : isHeard (*s) ? "" : ", silent while listening");
    return name;
}
