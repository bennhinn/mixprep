#pragma once
#include "Look.h"
#include "SessionScanner.h"

/** The table of stems, with a heading row for every group. */
class StemList final : public juce::Component,
                       private juce::ListBoxModel
{
public:
    StemList();

    /** The session has to outlive the list, or be replaced with nullptr first. */
    void setSession (const mixprep::Session*);
    void scrollToTop();
    const mixprep::StemFile* getSelected() const;
    std::function<void()> onSelectionChange;

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Row { const mixprep::StemFile* stem = nullptr; juce::String heading; juce::Colour colour; int count = 0; };
    struct Columns { juce::Rectangle<int> number, name, original, format, length, notes; };

    int getNumRows() override  { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void selectedRowsChanged (int) override;
    juce::String getTooltipForRow (int) override;
    juce::String getNameForRow (int) override;
    static Columns columnsFor (juce::Rectangle<int>);

    std::vector<Row> rows;
    juce::ListBox list;
};
