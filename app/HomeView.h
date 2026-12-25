#pragma once
#include "DawIcons.h"
#include "Look.h"
#include "SongMemory.h"
#include <optional>

/** The start screen under the header: the songs that were opened before, or how it all works when there are none,
    and a place to drop a folder. The glass behind it is drawn by whoever owns it. */
class HomeView final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    explicit HomeView (DawIcons&);

    /** Whether their folders are still there is looked up in the background. */
    void setSongs (std::vector<mixprep::KnownSong>);
    void lookForFolders();

    /** Instead of the line about the original files. */
    void setMessage (const juce::String&, look::Tone);
    /** Makes room for the progress and hides the buttons. */
    void setWorking (bool);
    void setDragging (bool);

    std::vector<juce::Rectangle<int>> getPanels() const     { return { left, right }; }
    /** In this component, for what shows the progress. */
    juce::Rectangle<int> getWorkingArea() const             { return chooseButton.getBounds(); }

    std::function<void (const juce::File&)> onOpen, onFind, onRemove;
    std::function<void()> onChoose, onDemo;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;
    bool keyPressed (const juce::KeyPress&) override;
    juce::String getTooltip() override;

private:
    struct Row final : juce::Button
    {
        Row (HomeView&, const mixprep::KnownSong&);
        void setSong (const mixprep::KnownSong&);
        void paintButton (juce::Graphics&, bool over, bool down) override;
        void open();
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        bool keyPressed (const juce::KeyPress&) override;
        void focusGained (FocusChangeType) override;
        void showMenu();
        juce::String about() const, state() const;
        HomeView& owner;
        mixprep::KnownSong song;
        juce::Time today;           // when the text was made
    };

    void paintSteps (juce::Graphics&);
    void paintDrop (juce::Graphics&);
    void updateRows();
    void step (const Row&, int by);

    DawIcons& icons;
    std::vector<std::unique_ptr<Row>> rows;
    juce::Component content;
    juce::Viewport viewport;
    juce::TextButton chooseButton { "Choose a folder" }, demoButton { "Try the demo song" };
    juce::Rectangle<int> left, right, title, drop, words;
    juce::String message;
    look::Tone tone = look::Tone::soft;
    bool working = false, dragging = false;
    int lookup = 0;                 // the last one that was asked for
    juce::ThreadPool pool;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HomeView)
};
