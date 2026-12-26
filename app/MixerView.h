#pragma once
#include "Look.h"
#include "Mix.h"
#include "SongMixer.h"

/** The mixer: a strip for every stem, with its group's bus in front of it, and the main output.

    It changes only the mix in the session. For names, order and buses it asks through its callbacks. */
class MixerView final : public juce::Component,
                        private juce::Timer
{
public:
    MixerView();
    ~MixerView() override;

    /** The session has to outlive the view, or be replaced with nullptr first. */
    void setSession (mixprep::Session*, const std::vector<int>& selectedFiles = {});
    /** Shows changes to the mix that were made elsewhere. */
    void refresh()                                      { repaint(); }
    void setEditable (bool);
    /** Leaves only the main output, so there is room for something else. */
    void setOnlyMain (bool only)                        { viewport.setVisible (! only); }
    /** Leaves this much free between the strips and the main output. */
    void setRoom (int width)                            { if (std::exchange (room, width) != width) resized(); }
    void setLevels (const mixprep::SongMixer::Levels&);
    /** Starts again with the room that is left on the main output. */
    void forgetPeak();
    /** Since the last change, the main output has gone over full scale. */
    bool isTooLoud() const;
    /** Lets the meters fall. Returns false when they are down. */
    bool rest();
    void setHighlighted (const juce::StringArray& paths);
    /** When only its bus is shown, it goes there, or it opens the bus first. */
    void scrollTo (int file, bool unfold = false);
    void scrollToGroup (const juce::String& group);

    /** Only the bus of this group, without its stems. */
    bool isFolded (const juce::String& group) const;
    void setFolded (const juce::String& group, bool);
    bool isAnyUnfolded() const;
    void setAllFolded (bool);
    /** How wide the strips are that don't have a width of their own. */
    int getUsualWidth() const                           { return usualWidth; }
    void setUsualWidth (int);
    bool hasOwnWidth (const juce::String& group) const;
    /** For one group, with 0 for the usual width. */
    void setWidth (const juce::String& group, int);
    /** For all of them. */
    void setAllWidths (int);
    /** Some time after a width or a fold changed, to save it. */
    std::function<void()> onView;
    static constexpr int normalWidth = 84;

    const std::vector<int>& getSelectedFiles() const    { return selected; }

    /** Around every change: before the first one, on every step, and when the mouse lets go. */
    std::function<void()> onStart, onStep, onEnd;
    std::function<void()> onSelectionChange;
    std::function<bool (const mixprep::StemFile&)> isSoloed, isHeard;
    /** The level this stem's trim should bring it to. */
    std::function<float (const mixprep::StemFile&)> targetOf;
    std::function<void (const std::vector<int>& files)> onSolo;

    /** For names there is a bubble at this place on the screen. */
    std::function<void (int file, juce::Rectangle<int> at)> onRenameStem;
    std::function<void (const juce::String& group, juce::Rectangle<int> at)> onRenameGroup;
    std::function<void (const juce::String& group, juce::Rectangle<int> at)> onGroupMenu;
    /** To move stems into a group, in front of this file or at its end (-1). */
    std::function<void (const std::vector<int>& files, const juce::String& group, int before)> onMove;
    /** To move a group in front of another one, or behind all of them when that is empty. */
    std::function<void (const juce::String& group, const juce::String& before)> onMoveGroup;
    /** A new bus with these stems. */
    std::function<void (const std::vector<int>& files, juce::Rectangle<int> at)> onNewBus;

    /** To choose a colour for these files or for a whole group, with a bubble at this place on the screen. */
    std::function<void (const std::vector<int>& files, const juce::String& group, bool wholeGroup, juce::Rectangle<int> at)> onColour;

    void resized() override;
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

    static constexpr int mainWidth = 124;

private:
    enum class Part { none, trim, flipLeft, flipRight, pan, mute, solo, value, fader, name, fold };
    struct Meter
    {
        void add (const mixprep::SongMixer::Level&);
        double average = 0;     // squared, and slow like a needle
        float peak = 0, held = 0, highest = 0;
        int holding = 0;
    };
    /** Stems or a bus on their way to another place, held by their name. */
    struct Carried
    {
        std::vector<int> files;
        juce::String bus;
        bool isBus = false;
        juce::String name;
        look::GroupColour colour;
        juce::Point<int> at;
        // Where they land:
        juce::String group, before;     // stems go into group, and a bus in front of another one
        int file = -1;
        bool found = false;
        juce::Rectangle<int> mark;
    };
    struct Strips;
    struct Strip;

    void carry (std::vector<int> files, const juce::String& bus, bool isBus);
    void carryTo (juce::Point<int> onScreen);
    void drop();

    void change (const std::function<void()>&);
    int widthOf (const juce::String& group) const;
    void viewChanged();
    void forgetHidden();
    void timerCallback() override;
    void zoomAt (int x, float factor);
    void select (int file, juce::ModifierKeys);
    void showStemMenu (int file, juce::Rectangle<int> onScreen);
    std::vector<int> targetsFor (int file) const;       // the selection, when the strip is part of it

    mixprep::Session* session = nullptr;
    std::vector<int> selected;
    int anchor = -1;
    juce::StringArray highlighted;
    juce::Viewport viewport;
    std::unique_ptr<Strips> strips;
    std::unique_ptr<Carried> carried;
    std::unique_ptr<Strip> mainStrip;
    bool editable = true;
    int room = 0, usualWidth = normalWidth;
    float exactWidth = 0;       // while the wheel turns
};
