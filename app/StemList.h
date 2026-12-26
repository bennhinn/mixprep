#pragma once
#include "Look.h"
#include "SessionScanner.h"
#include <set>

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
    /** Shows the place in the song, on the selected clips or as a line through all of them. Nowhere: -1. */
    void setPlayhead (double seconds);

    /** Listening to the whole song: every row has a mute and a solo button. Mutes belong to the
        mix, so they are asked for; solo only changes what you hear. */
    void setWholeSong (bool);
    bool isHeard (const mixprep::StemFile&) const;
    bool isSoloed (const mixprep::StemFile& s) const    { return soloed.count (s.relativePath) > 0; }
    bool isAnySoloed() const                            { return ! soloed.empty(); }
    void toggleSolo (const std::vector<int>& files);
    void forgetSolos();
    std::function<void()> onSoloChange;
    std::function<void (const std::vector<int>& files)> onMute;

    /** Indices into the session's files. */
    std::vector<int> getSelectedFiles() const;

    void startRenaming();
    void finishRenaming (bool keep);
    void showGroupMenu();

    static bool needsCheck (const mixprep::StemFile&);
    static look::GroupColour colourOf (const mixprep::StemFile&);
    /** What a cut leaves of it, from 0 to 1. */
    static std::vector<juce::Range<double>> partsOf (const mixprep::StemFile&);

    std::function<void()> onSelectionChange;
    std::function<void (int file, const juce::String& name)> onRename;
    std::function<void (const std::vector<int>& files, const juce::String& group, int before)> onMove;
    /** For the group itself: its name, colour and place. */
    std::function<void (const juce::String& group, juce::Rectangle<int> at)> onGroupMenu;
    /** A new group with these stems. */
    std::function<void (const std::vector<int>& files, juce::Rectangle<int> at)> onNewGroup;
    /** To choose a colour for these files or for a whole group, with a bubble at this place on the screen. */
    std::function<void (const std::vector<int>& files, const juce::String& group, bool wholeGroup, juce::Rectangle<int> at)> onColour;

    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Row { int file; int first, count; };     // first and count: the rows of its group
    struct Columns { juce::Rectangle<int> group, row, number, name, mute, solo, clip; };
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
    /** The name on the group's block. */
    juce::String headingOf (const mixprep::StemFile&) const;
    void setDrop (Drop);
    void mute (const std::vector<int>& files);
    Columns columnsFor (juce::Rectangle<int>) const;
    juce::Rectangle<int> clipFor (const mixprep::StemFile&, juce::Rectangle<int> lane) const;

    const mixprep::Session* session = nullptr;
    std::vector<Row> rows;
    juce::ListBox list;
    juce::TextEditor nameEditor;
    int renaming = -1;      // file index
    Drop drop;
    std::set<juce::String> soloed;       // by path in the stems folder
    double playhead = -1, songLength = 0;
    bool wholeSong = false;
    bool editable = true, onlyToCheck = false, takingDragImage = false;
};
