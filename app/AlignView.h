#pragma once
#include "Align.h"
#include "Look.h"
#include "WaveTiles.h"

/** Stems under each other on one timeline with a grid, as far zoomed in as you like. */
class AlignTimeline final : public juce::Component
{
public:
    AlignTimeline();
    ~AlignTimeline() override;

    /** The session has to outlive this, or be replaced with nullptr first. */
    void setSession (mixprep::Session*);
    /** Only these, in this order. */
    void setShown (std::vector<int> files);
    const std::vector<int>& getShown() const    { return shown; }
    void setSelected (int file);
    int getSelected() const                     { return selected; }
    /** The files changed their place or polarity. Shows them as they were recorded, when wanted. */
    void update (bool asRecorded);
    /** Lets the sound of a file slide to where it is now, so it can be seen that it moved. */
    void glide (int file, int fromShift);
    void setPlayhead (double seconds, bool playing);
    void setLoop (juce::Range<double>, bool on);
    /** A hit to line up with, in seconds of the song. */
    void setMark (std::optional<double> hit, double was = 0);

    juce::Range<double> getSeen() const         { return seen; }
    void show (juce::Range<double>);
    void showAll();
    bool isAll() const                          { return seen.getLength() >= length * 0.999; }

    void setTimeGrid (bool);
    bool showsTime() const                      { return timeButton.getToggleState(); }
    /** The loudest sample in this part of a file. Nothing when that isn't known yet; then onLoaded follows. */
    std::optional<float> peakIn (int file, juce::int64 first, int num);

    struct Lane
    {
        juce::String text;              // under its name
        look::Tone tone = look::Tone::soft;
        bool moves = true;              // or it stays, and dragging moves the view
    };
    std::function<Lane (int file)> laneOf;
    std::function<bool (int file)> isSoloed;
    std::function<void (int file)> onSelect, onSolo, onFlip, onDragStart, onReset;
    std::function<void (int file, int shift)> onDrag;
    std::function<void()> onDragEnd, onAll, onTempo, onLoaded, onGrid;
    std::function<void (double seconds)> onSeek;
    std::function<void (juce::Range<double>)> onLoop;
    std::function<bool()> mayRead;      // called from another thread

    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    bool keyPressed (const juce::KeyPress&) override;
    void tap();

private:
    struct Lanes;
    struct Ruler;
    struct Strip;
    struct ZoomSlider;
    void zoom (double factor, std::optional<double> around = {});
    void askForTiles();
    void chooseTempo();
    void setTempo (mixprep::Tempo);
    void updateTools();
    void setHint (const juce::String&);
    void glided();
    void layOutLanes();
    void scrollToSelected();
    int namesWidth() const              { return getWidth() < 640 ? 122 : 152; }
    double secondsPerPixel() const;
    double xOf (double seconds) const;          // in the lanes and in the ruler
    double secondsAt (double x) const;
    std::vector<mixprep::GridLine> grid() const;
    int shiftOf (int file) const;               // as it is shown now
    bool isFlipped (int file) const;
    double shortestView() const;
    bool needsTiles (const mixprep::StemFile&) const;       // the overview isn't fine enough any more

    mixprep::Session* session = nullptr;
    std::vector<int> shown;
    int selected = -1;
    double length = 0, playhead = -1;
    juce::Range<double> seen, loop;
    bool looping = false, asRecorded = false;
    std::optional<double> mark;
    double markWas = 0;                 // where the same hit was in the one that moves, when nothing had moved
    struct { int file = -1, from = 0; double start = 0; } gliding;
    std::vector<double> taps;
    juce::String hint;

    std::vector<WaveTiles::Want> alsoWanted;
    WaveTiles tiles;
    juce::TextButton barsButton { "Bars" }, timeButton { "Time" }, tempoButton, tapButton { "Tap" }, outButton, inButton { "+" }, allButton { "All" };
    std::unique_ptr<ZoomSlider> slider;
    std::unique_ptr<Strip> strip;
    std::unique_ptr<Ruler> ruler;
    struct Scroller final : juce::Viewport
    {
        std::function<void()> onMove;
        void visibleAreaChanged (const juce::Rectangle<int>&) override      { if (onMove) onMove(); }
    };
    Scroller viewport;
    std::unique_ptr<Lanes> lanes;
    juce::Rectangle<int> gridTabs, gridWord, zoomWord, hintArea;
    juce::TimedCallback glideTimer { [this] { glided(); } };
};

/** Two stems against each other: how far one is moved, and how well they fit. */
class AlignPanel final : public juce::Component
{
public:
    AlignPanel();

    struct State
    {
        juce::String name, against;     // against = empty when it isn't known what it belongs to
        bool usable = false;            // it can move
        bool comparing = false;
        int shift = 0;
        double rate = 48000;
        bool hasFit = false;
        float before = 0, now = 0;
        juce::String nowIs;             // "Now" or "Lined up"
        bool canLineUp = false, isLinedUp = false, isFlipped = false, isGentle = false;     // gentle = it is only a suggestion to try
        juce::String words;
        look::Tone tone = look::Tone::soft;
    };
    void setState (const State&);
    bool hearsBefore() const            { return beforeButton.getToggleState(); }
    void hearNow();
    /** Where the owner puts what is needed to listen. */
    juce::Rectangle<int> getListenArea() const      { return listen + getPosition(); }

    std::function<void (juce::Rectangle<int> onScreen)> onChooseOther;
    std::function<void (int samples)> onStep;
    std::function<void()> onReset, onLineUp, onFlip, onHear;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void lookAndFeelChanged() override;

private:
    struct OtherButton final : juce::Button
    {
        OtherButton() : Button ("Another stem") {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
    };
    State state;
    OtherButton otherButton;
    juce::TextButton earlierButton { "<" }, laterButton { ">" }, lineUpButton { "Line them up" }, beforeButton { "Hear before" }, flipButton;
    juce::Rectangle<int> nameArea, offset, heading, bars, words, listen;
};

/** The stems that recorded the same thing, two by two, and whether to keep what was moved. */
class PairList final : public juce::Component
{
public:
    PairList();
    ~PairList() override;

    struct Row
    {
        juce::String name, state;
        look::Tone tone = look::Tone::soft;
        bool isDone = false;
    };
    void setRows (std::vector<Row>, int chosen, int toDo);
    int wantedHeight() const;

    std::function<void (int)> onChoose;
    std::function<void()> onAll, onUse, onCancel;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    struct Rows;
    void scrollToChosen();
    std::vector<Row> rows;
    int chosen = -1, toDo = 0;
    juce::Viewport viewport;
    std::unique_ptr<Rows> list;
    juce::TextButton allButton { "Line up all" }, cancelButton { "Cancel" }, useButton { "Use this" };
    juce::Rectangle<int> heading, words;
};

/** Lining up stems that recorded the same thing. It moves the sound of stems in the session, and turns their polarity
    around. The owner shows its three parts, and lets what changes be heard. */
class AlignTool final : private juce::Thread
{
public:
    AlignTool();
    ~AlignTool() override;

    AlignTimeline timeline;
    AlignPanel panel;
    PairList list;

    /** Begins with this file, or with the first pair. */
    void open (mixprep::Session*, std::vector<mixprep::Together>, int first);
    void close();
    /** Also with those that were compared by hand. */
    const std::vector<mixprep::Together>& getPairs() const      { return pairs; }

    /** Only the two of a pair are shown and heard. */
    bool showsPair() const              { return alone; }
    bool isShown (int f) const;
    /** Everything as it was recorded: without moves and flips. */
    bool hearsBefore() const            { return panel.hearsBefore(); }
    /** One key at a time: the ones for moving, and undo. */
    bool keyPressed (const juce::KeyPress&);
    /** What is seen, or a little more so that it is long enough to listen to. */
    juce::Range<double> loopHere (double shortest) const;
    int numMoved() const;
    void updateAll();

    std::function<void()> onSound;                  // something moved or flipped, or it is heard as it was
    std::function<void()> onListen;                 // other stems are heard
    std::function<void (juce::Range<double>)> onLoop;
    std::function<void()> onUse, onCancel;

private:
    void run() override;
    void compared (std::optional<mixprep::Together>, const juce::String& stays, const juce::String& moves);
    mixprep::StemFile& stem (int f) const           { return session->files[(size_t) f]; }
    int indexOf (const juce::String& path) const;
    int moverOf (int pair) const        { return indexOf (pairs[(size_t) pair].moves); }
    int stayerOf (int pair) const       { return indexOf (pairs[(size_t) pair].stays); }
    bool isLinedUp (const mixprep::Together&) const;
    bool needsNothing (const mixprep::Together&) const;
    void select (int file);
    void choosePair (int pair);
    void showPair();
    void showEverything();
    void changing (int file);           // before a change, for undo
    void undo();
    void move (int file, int shift);
    void lineUp (int pair);
    void lineUpAll();
    void chooseOther (juce::Rectangle<int> onScreen);
    void compareWith (int stays, int moves);
    void changed (bool atOnce = true);
    void hearSoon();
    AlignTimeline::Lane laneOf (int file) const;
    AlignPanel::State stateNow();

    mixprep::Session* session = nullptr;
    std::vector<mixprep::Together> pairs;
    int current = -1, file = -1;        // the pair, and the stem that moves
    bool alone = false, comparing = false;
    struct Step
    {
        std::vector<std::pair<int, bool>> stems;    // the shift, and whether it is flipped
        int file = -1;
        juce::uint32 time = 0;
    };
    std::vector<Step> steps;
    juce::TimedCallback soundLater { [this] { hearSoon(); } };      // while something is dragged, not for every sample
    std::unique_ptr<mixprep::StemFile> toStay, toMove;      // for the comparison in the background
    JUCE_DECLARE_WEAK_REFERENCEABLE (AlignTool)
};
