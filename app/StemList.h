#pragma once
#include "Look.h"
#include "SessionScanner.h"

/** The table of stems, with a heading row for every group. It shows the session and asks for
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
    void setEditable (bool);
    void scrollToTop();

    /** Indices into the session's files. */
    std::vector<int> getSelectedFiles() const;

    void startRenaming();
    void finishRenaming (bool keep);
    void showGroupMenu();

    std::function<void()> onSelectionChange;
    std::function<void (int file, const juce::String& name)> onRename;
    std::function<void (const std::vector<int>& files, const juce::String& group, int before)> onMove;

    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Row { int file = -1; juce::String heading, group; juce::Colour colour; int count = 0; };
    struct Columns { juce::Rectangle<int> number, name, original, format, length, notes; };

    int getNumRows() override  { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void selectedRowsChanged (int) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override;
    void returnKeyPressed (int) override;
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
    void setDropRow (int);
    static Columns columnsFor (juce::Rectangle<int>);

    const mixprep::Session* session = nullptr;
    std::vector<Row> rows;
    juce::ListBox list;
    juce::TextEditor nameEditor;
    int renaming = -1;      // file index
    int dropRow = -1;       // a drop goes in front of this row
    bool editable = true;
};
