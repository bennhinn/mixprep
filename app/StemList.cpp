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
    addAndMakeVisible (list);
}

void StemList::setSession (const Session* session)
{
    rows.clear();
    if (session != nullptr)
        for (auto& s : session->files)
        {
            const auto heading = ! s.audio.readable ? String ("Can't be used")
                                 : s.name.group.isEmpty() ? String ("Unsorted") : s.name.group;
            const auto colour = ! s.audio.readable ? look::error
                                                   : juce::Colour::fromString ("ff" + groupColour (session->groups.indexOf (s.name.group)).substring (1));
            const Row* last = nullptr;
            for (auto& r : rows)
                if (r.stem == nullptr)
                    last = &r;
            if (last == nullptr || last->heading != heading)
                rows.push_back ({ nullptr, heading, colour, 0 });
            rows.push_back ({ &s, {}, colour, 0 });

            for (auto it = rows.rbegin(); it != rows.rend(); ++it)
                if (it->stem == nullptr)
                {
                    ++it->count;
                    break;
                }
        }
    list.updateContent();
    list.deselectAllRows();
    list.repaint();
    repaint();
}

void StemList::scrollToTop()
{
    list.getViewport()->setViewPosition (0, 0);
}

const StemFile* StemList::getSelected() const
{
    const auto row = list.getSelectedRow();
    return juce::isPositiveAndBelow (row, (int) rows.size()) ? rows[(size_t) row].stem : nullptr;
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

    if (row.stem == nullptr)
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

    const auto& s = *row.stem;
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
    if (juce::isPositiveAndBelow (index, (int) rows.size()) && rows[(size_t) index].stem != nullptr)
        for (auto& i : rows[(size_t) index].stem->issues)
            lines.add (i.message);
    return lines.joinIntoString ("\n");
}

String StemList::getNameForRow (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) rows.size()))
        return {};
    const auto& row = rows[(size_t) index];
    return row.stem == nullptr ? row.heading : row.stem->name.cleanName + ", from " + row.stem->relativePath;
}
