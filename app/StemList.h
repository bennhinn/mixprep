#pragma once
#include "Look.h"
#include "SessionScanner.h"

/** The clips, with a clay block beside them for every group. It shows the session and asks for
    changes through its callbacks, but never changes the session itself. */
class StemList final : public juce::Component,
                       public juce::DragAndDropContainer,
                       public juce::DragAndDropTarget,
                       private juce::ListBoxModel
{
public:
    StemList();
    ~StemList() override;

    /** The session has to outlive the list, or be replaced with nullptr first.
        Shows it with these files selected, without scrolling away. */
    void setSession (const mixprep::Session*, const std::vector<int>& selectedFiles = {});
    /** Shows only the stems that need a look. */
    void setOnlyToCheck (bool);
    void setEditable (bool);
    void scrollToTop();
    void focusList()  { list.grabKeyboardFocus(); }
    /** Shows the place in the song on this file's clip, from 0 to 1. No file: -1. */
    void setPlayhead (int file, double where);

    /** Indices into the session's files. */
    std::vector<int> getSelectedFiles() const;

    void startRenaming();
    void finishRenaming (bool keep);
    void showGroupMenu();

    static bool needsCheck (const mixprep::StemFile&);
    static look::GroupColour colourOf (const mixprep::StemFile&);
    /** The name on the group's block. */
    static juce::String headingOf (const mixprep::StemFile&);

    std::function<void()> onSelectionChange;
    std::function<void (int file, const juce::String& name)> onRename;
    std::function<void (const std::vector<int>& files, const juce::String& group, int before)> onMove;

    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Row { int file; int first, count; };     // first and count: the rows of its group
    struct Columns { juce::Rectangle<int> group, row, number, name, clip; };
    struct Drop
    {
        int row = -1;       // next to this row, in its group
        bool after = false;
        bool operator== (const Drop& o) const { return row == o.row && after == o.after; }
    };

    int getNumRows() override  { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void selectedRowsChanged (int) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override;
    void returnKeyPressed (int) override;
    void listWasScrolled() override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>&) override;
    bool mayDragToExternalWindows() const override  { return false; }
    juce::String getTooltipForRow (int) override;
    juce::String getNameForRow (int) override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

    const mixprep::StemFile* stemAt (int row) const;
    void setDrop (Drop);
    static Columns columnsFor (juce::Rectangle<int>);

    const mixprep::Session* session = nullptr;
    std::vector<Row> rows;
    juce::ListBox list;
    juce::TextEditor nameEditor;
    int renaming = -1;      // file index
    Drop drop;
    int playheadFile = -1;
    double playheadPlace = 0;
    bool editable = true, onlyToCheck = false, takingDragImage = false;
};
