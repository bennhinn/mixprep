#include "StemList.h"
#include "Report.h"
#include "SongFile.h"

using namespace mixprep;
using juce::String;

static constexpr int headerHeight = 28;

StemList::StemList()
{
    list.setModel (this);
    list.setRowHeight (28);
    list.setTitle ("Stems");
    list.setMultipleSelectionEnabled (true);
    addAndMakeVisible (list);

    nameEditor.setTitle ("New name");
    nameEditor.setFont (look::font (15.0f));
    nameEditor.setInputRestrictions (100);
    nameEditor.setIndents (4, 3);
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
    juce::SparseSet<int> selection;
    size_t headingRow = 0;

    for (int i = 0; session != nullptr && i < (int) session->files.size(); ++i)
    {
        const auto& s = session->files[(size_t) i];
        const auto heading = ! s.audio.readable ? String ("Can't be used")
                             : s.name.group.isEmpty() ? String ("Unsorted") : s.name.group;
        const auto colour = ! s.audio.readable ? look::error
                                               : juce::Colour::fromString ("ff" + groupColour (session->groups.indexOf (s.name.group)).substring (1));
        if (rows.empty() || rows[headingRow].heading != heading)
        {
            headingRow = rows.size();
            rows.push_back ({ -1, heading, s.name.group, colour, 0 });
        }
        ++rows[headingRow].count;
        if (std::find (selectedFiles.begin(), selectedFiles.end(), i) != selectedFiles.end())
            selection.addRange ({ (int) rows.size(), (int) rows.size() + 1 });
        rows.push_back ({ i, {}, s.name.group, colour, 0 });
    }
    list.updateContent();
    list.setSelectedRows (selection, juce::dontSendNotification);
    if (! selection.isEmpty())
        list.scrollToEnsureRowIsOnscreen (selection[0]);
    list.repaint();
    repaint();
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

const StemFile* StemList::stemAt (int row) const
{
    return session != nullptr && juce::isPositiveAndBelow (row, (int) rows.size()) && rows[(size_t) row].file >= 0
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
    nameEditor.setBounds (columnsFor ({ 0, row * height, list.getVisibleRowWidth(), height }).name.expanded (5, 0).reduced (0, 2));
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
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
}

void StemList::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && stemAt (row) != nullptr)
        showGroupMenu();
}

void StemList::listBoxItemDoubleClicked (int, const juce::MouseEvent&)  { startRenaming(); }
void StemList::returnKeyPressed (int)                                   { startRenaming(); }

bool StemList::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::F2Key)
        return false;
    startRenaming();
    return true;
}

//==============================================================================
juce::var StemList::getDragSourceDescription (const juce::SparseSet<int>& selected)
{
    if (! editable)
        return {};
    for (int i = 0; i < selected.size(); ++i)
        if (auto* s = stemAt (selected[i]); s != nullptr && s->audio.readable)
            return "stems";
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

    // Stems that can't be used stay at the end, so nothing goes below or between them.
    auto last = (int) rows.size();
    for (int i = 0; i < (int) rows.size(); ++i)
        if (auto* s = stemAt (i); s != nullptr && ! s->audio.readable)
        {
            last = i - 1;
            break;
        }
    setDropRow (juce::jlimit (1, juce::jmax (1, last), list.getInsertionIndexForPosition (p.x, juce::jmax (0, p.y))));
}

void StemList::itemDragExit (const SourceDetails&)  { setDropRow (-1); }

void StemList::itemDropped (const SourceDetails&)
{
    const auto row = dropRow;
    setDropRow (-1);
    if (row < 1 || row > (int) rows.size() || ! onMove)
        return;

    // The row above decides the group, so a stem dropped under a heading or a stem joins that group.
    const auto& above = rows[(size_t) row - 1];
    int before = above.file + 1;
    if (above.file < 0)
        before = rows[(size_t) row].file;       // a heading always has a stem below it
    onMove (getSelectedFiles(), above.group, before);
}

void StemList::setDropRow (int row)
{
    if (std::exchange (dropRow, row) != row)
        repaint();
}

void StemList::paintOverChildren (juce::Graphics& g)
{
    if (dropRow < 0)
        return;
    const auto above = list.getRowPosition (dropRow - 1, true).translated (list.getX(), list.getY());
    if (! list.getBounds().expanded (0, 2).contains (above.getBottomLeft()))
        return;
    g.setColour (rows[(size_t) dropRow - 1].colour.brighter (0.3f));
    g.fillRect (above.getX(), above.getBottom() - 2, above.getWidth(), 3);
}

StemList::Columns StemList::columnsFor (juce::Rectangle<int> area)
{
    area.reduce (12, 0);
    Columns c;
    c.number = area.removeFromLeft (38);
    c.name = area.removeFromLeft (area.proportionOfWidth (0.27f));
    c.original = area.removeFromLeft (area.proportionOfWidth (0.34f));
    c.format = area.removeFromLeft (150);
    c.length = area.removeFromLeft (52);
    c.notes = area.withTrimmedLeft (14);
    return c;
}

void StemList::resized()
{
    list.setBounds (getLocalBounds().withTrimmedTop (headerHeight));
}

void StemList::paint (juce::Graphics& g)
{
    g.fillAll (look::panel);
    const auto header = getLocalBounds().removeFromTop (headerHeight);
    g.setColour (look::line);
    g.fillRect (header.withTop (header.getBottom() - 1));

    const auto c = columnsFor (header.withWidth (list.getVisibleRowWidth()));
    g.setColour (look::dim);
    g.setFont (look::font (13.0f));
    const auto left = juce::Justification::centredLeft;
    g.drawText ("#", c.number, left);
    g.drawText ("New name", c.name, left);
    g.drawText ("Original file", c.original, left);
    g.drawText ("Format", c.format, left);
    g.drawText ("Length", c.length, juce::Justification::centredRight);
    g.drawText ("Notes", c.notes, left);
}

static juce::Colour colourOf (Severity s)
{
    return s == Severity::error ? look::error : s == Severity::warning ? look::warning : look::accent;
}

void StemList::paintListBoxItem (int index, juce::Graphics& g, int width, int height, bool selected)
{
    if (! juce::isPositiveAndBelow (index, (int) rows.size()))
        return;
    const auto& row = rows[(size_t) index];
    const juce::Rectangle<int> area (width, height);
    const auto left = juce::Justification::centredLeft;

    if (row.file < 0)
    {
        g.setColour (row.colour.withAlpha (0.16f));
        g.fillRect (area);
        g.setColour (row.colour);
        g.fillRect (area.withWidth (4));
        g.setColour (look::text);
        g.setFont (look::font (15.0f, true));
        g.drawText (row.heading + "  (" + String (row.count) + ")", area.withTrimmedLeft (12), left);
        return;
    }

    if (selected)
        g.fillAll (look::accent.withAlpha (0.22f));
    g.setColour (row.colour);
    g.fillRect (area.withWidth (4));

    const auto& s = *stemAt (index);
    const auto c = columnsFor (area);
    g.setFont (look::font (15.0f));
    if (s.audio.readable)
    {
        g.setColour (look::dim);
        g.drawText (s.proposedFileName.upToFirstOccurrenceOf ("_", false, false), c.number, left);
        g.setColour (look::text);
        g.drawText (s.name.cleanName + (s.name.confidence == Confidence::guess ? "  ?" : ""), c.name.withTrimmedRight (10), left);
    }
    g.setColour (look::dim);
    g.setFont (look::font (14.0f));
    g.drawText (s.relativePath, c.original.withTrimmedRight (10), left);
    if (s.audio.readable)
    {
        const auto channels = s.audio.channels == 1 ? String ("mono") : s.audio.channels == 2 ? String ("stereo") : String (s.audio.channels) + " ch";
        g.drawText (formatRate (s.audio.sampleRate) + "  " + String (s.audio.bitDepth) + (s.audio.isFloat ? "f  " : "  ") + channels, c.format, left);
        g.drawText (formatTime (s.audio.seconds()), c.length, juce::Justification::centredRight);
    }
    if (! s.issues.empty())
    {
        g.setColour (colourOf (s.issues.front().severity));
        const auto more = (int) s.issues.size() - 1;
        g.drawText ((more > 0 ? "(+" + String (more) + ") " : String()) + s.issues.front().message, c.notes, left);
    }
}

void StemList::selectedRowsChanged (int)
{
    if (onSelectionChange)
        onSelectionChange();
}

String StemList::getTooltipForRow (int index)
{
    juce::StringArray lines;
    if (auto* s = stemAt (index))
        for (auto& i : s->issues)
            lines.add (i.message);
    return lines.joinIntoString ("\n");
}

String StemList::getNameForRow (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) rows.size()))
        return {};
    auto* s = stemAt (index);
    return s == nullptr ? rows[(size_t) index].heading : s->name.cleanName + ", from " + s->relativePath;
}
