#pragma once
#include "Look.h"
#include "References.h"

/** The panel next to the mixer that compares the mix with a finished song. The faders stay in
    reach, and the bars follow them. */
class ReferenceView final : public juce::Component,
                            public juce::SettableTooltipClient
{
public:
    ReferenceView (References&, const MixFollower&);

    void setListening (bool toReference);
    /** Call this when the comparison has changed. */
    void refresh();
    /** Goes back to the largest difference. */
    void forgetRow()                    { row = -1; }

    std::function<void()> onAdd;
    std::function<void (int)> onChoose, onRemove;
    std::function<void (bool toReference)> onListen;
    /** The stems that a clicked row is about. */
    std::function<void (const juce::StringArray& paths)> onStems;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    enum { widthRow = mixprep::numRanges, peakRow, numRows };
    struct Difference
    {
        juce::String name, value, words;
        float bar = 0;          // -1 to 1
        bool close = false, far = false, counts = true;
    };
    Difference differenceOf (int which) const;
    int shownRow() const;
    void showMenu();
    juce::Rectangle<int> rowArea (int) const;

    References& references;
    const MixFollower& follower;
    int row = -1;
    juce::TextButton addButton { "Add a song" }, mixButton { "Your mix" }, songButton { "Reference" };
    juce::Rectangle<int> choice, tabs, rows, words;
};
