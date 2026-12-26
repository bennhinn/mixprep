#include "AlignView.h"
#include "Buses.h"
#include "Controls.h"
#include "Report.h"
#include "RowParts.h"
#include "StemList.h"
#include <cmath>

using namespace mixprep;
using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace
{
    String minus()                          { return juce::CharPointer_UTF8 ("\xe2\x88\x92"); }
    String letterO()                        { return juce::CharPointer_UTF8 ("\xc3\x98"); }
    String percent (float fit)              { const auto p = juce::roundToInt (fit * 100.0f); return (p < 0 ? minus() : String()) + String (std::abs (p)) + "%"; }

    /** Such as "Kick In + Out". */
    String namesOf (const String& a, const String& b)
    {
        const auto x = juce::StringArray::fromTokens (a, " ", {}), y = juce::StringArray::fromTokens (b, " ", {});
        int same = 0;
        while (same < juce::jmin (x.size(), y.size()) - 1 && x[same] == y[same])
            ++same;
        return a + " + " + y.joinIntoString (" ", same);
    }
}

//==============================================================================
void AlignPanel::OtherButton::paintButton (Graphics& g, bool over, bool)
{
    const auto font = look::font (15.0f);
    g.setFont (font);
    g.setColour (over ? look::theme().text : look::theme().soft);
    const auto area = getLocalBounds();
    const auto width = juce::jmin (area.getWidth() - 18, (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, getButtonText())));
    g.drawFittedText (getButtonText(), area.withWidth (width), juce::Justification::centredLeft, 1, 0.75f);
    juce::Path arrow;
    arrow.addTriangle (-4.0f, -2.0f, 4.0f, -2.0f, 0.0f, 3.0f);
    g.fillPath (arrow, juce::AffineTransform::translation ((float) width + 10.0f, (float) area.getCentreY() + 1.0f));
    if (hasKeyboardFocus (false))
        ringAround (g, area.toFloat().reduced (1.0f), 8.0f);
}

AlignPanel::AlignPanel()
{
    for (auto* b : std::initializer_list<juce::Button*> { &otherButton, &earlierButton, &laterButton, &lineUpButton, &beforeButton, &flipButton })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setPaintingIsUnclipped (true);
        addAndMakeVisible (b);
    }
    otherButton.setTooltip ("Choose which stem it lines up with, or which of the two moves");
    otherButton.onClick = [this] { onChooseOther (otherButton.getScreenBounds()); };
    earlierButton.setTitle ("One sample earlier");
    laterButton.setTitle ("One sample later");
    earlierButton.setTooltip ("One sample earlier (left arrow). With Shift, ten.");
    laterButton.setTooltip ("One sample later (right arrow). With Shift, ten.");
    for (auto* b : { &earlierButton, &laterButton })
        b->setRepeatSpeed (380, 60);
    earlierButton.onClick = [this] { onStep (juce::ModifierKeys::currentModifiers.isShiftDown() ? -10 : -1); };
    laterButton.onClick = [this] { onStep (juce::ModifierKeys::currentModifiers.isShiftDown() ? 10 : 1); };
    lineUpButton.setTooltip ("Moves the sound to where the two fit best, and turns it around when that is needed");
    lineUpButton.onClick = [this] { onLineUp(); };
    beforeButton.setClickingTogglesState (true);
    beforeButton.setTooltip ("Listen to everything as it was recorded, to compare");
    beforeButton.onClick = [this] { onHear(); };
    flipButton.setButtonText ("Flip " + letterO());
    flipButton.setTitle ("Flip the polarity");
    flipButton.setTooltip ("Turns the polarity around");
    flipButton.onClick = [this] { onFlip(); };
    lookAndFeelChanged();
}

void AlignPanel::lookAndFeelChanged()
{
    lineUpButton.setColour (juce::TextButton::buttonColourId, state.canLineUp && ! state.isGentle ? look::mint : look::theme().key);
    lineUpButton.setColour (juce::TextButton::textColourOffId, state.canLineUp && ! state.isGentle ? look::ink : look::theme().text);
    for (auto* b : { &beforeButton, &flipButton })
    {
        b->setColour (juce::TextButton::buttonOnColourId, look::mint);
        b->setColour (juce::TextButton::textColourOnId, look::ink);
    }
}

void AlignPanel::hearNow()      { beforeButton.setToggleState (false, juce::dontSendNotification); }

void AlignPanel::setState (const State& s)
{
    state = s;
    otherButton.setButtonText (s.name.isEmpty() ? String() : s.against.isEmpty() ? String ("Choose what it lines up with") : "against " + s.against + ", which stays");
    otherButton.setEnabled (s.usable);
    otherButton.setVisible (s.name.isNotEmpty());
    const bool free = s.usable && ! hearsBefore();
    earlierButton.setEnabled (free);
    laterButton.setEnabled (free);
    flipButton.setEnabled (free);
    flipButton.setToggleState (s.isFlipped, juce::dontSendNotification);
    lineUpButton.setButtonText (s.comparing ? "Comparing..." : s.isLinedUp ? "Lined up" : "Line them up");
    lineUpButton.setEnabled (s.canLineUp && free);
    beforeButton.setButtonText (hearsBefore() ? "Hear now" : "Hear before");
    lookAndFeelChanged();
    repaint();
}

void AlignPanel::resized()
{
    auto area = getLocalBounds();
    const auto h = area.getHeight();
    const bool tight = h < 400;
    const int gap = juce::jlimit (4, 14, (h - 330) / 9);
    nameArea = area.removeFromTop (tight ? 30 : 36);
    otherButton.setBounds (area.removeFromTop (24));
    area.removeFromTop (gap);
    offset = area.removeFromTop (juce::jlimit (48, 64, h / 7));
    auto inOffset = offset.reduced (6);
    const auto size = juce::jmin (46, inOffset.getHeight());
    placeClay (earlierButton, inOffset.removeFromLeft (size).withSizeKeepingCentre (size, size - 4));
    placeClay (laterButton, inOffset.removeFromRight (size).withSizeKeepingCentre (size, size - 4));
    area.removeFromTop (gap);
    placeClay (lineUpButton, area.removeFromTop (tight ? 38 : 46));
    listen = area.removeFromBottom (tight ? 48 : 58);
    area.removeFromBottom (tight ? 2 : gap);
    auto pair = area.removeFromBottom (tight ? 36 : 42);
    placeClay (beforeButton, pair.removeFromLeft (pair.getWidth() / 2 - 5));
    placeClay (flipButton, pair.withTrimmedLeft (10));
    area.removeFromBottom (tight ? 2 : 8);
    area.removeFromTop (tight ? 6 : gap);
    heading = h >= 440 ? area.removeFromTop (24) : Rectangle<int>();
    bars = area.removeFromTop (tight ? 42 : 50);
    words = area.withTrimmedTop (4);
}

void AlignPanel::paint (Graphics& g)
{
    const auto& t = look::theme();
    g.setFont (look::font (26.0f, true));
    look::embossedText (g, state.name, nameArea, juce::Justification::centredLeft, t.text, 0.85f, 1, 0.6f);

    look::well (g, offset, 18.0f, t.groove);
    auto middle = offset.reduced (56, offset.getHeight() > 54 ? 6 : 3);
    const auto ms = state.rate > 0 ? state.shift / state.rate * 1000.0 : 0.0;
    g.setFont (look::font (juce::jmin (24.0f, (float) middle.getHeight() * 0.5f), true));
    g.setColour (t.text.withMultipliedAlpha (state.usable ? 1.0f : 0.5f));
    g.drawText ((state.shift < 0 ? minus() : state.shift > 0 ? String ("+") : String()) + String (std::abs (ms), 2) + " ms", middle.removeFromTop (middle.getHeight() * 11 / 20), juce::Justification::centred, false);
    g.setFont (look::font (14.0f));
    g.setColour (t.soft);
    const auto n = std::abs (state.shift);
    g.drawFittedText (n == 0 ? String ("as it was recorded") : String (n) + (n == 1 ? " sample " : " samples ") + (state.shift < 0 ? "earlier" : "later"), middle, juce::Justification::centred, 1, 0.8f);

    if (state.hasFit)
    {
        if (! heading.isEmpty())
        {
            g.setFont (look::font (16.0f, true));
            g.setColour (t.text);
            g.drawText ("How well they fit", heading, juce::Justification::centredLeft, false);
        }
        auto area = bars;
        const auto row = [&] (const String& name, float fit, juce::Colour colour)
        {
            auto r = area.removeFromTop (bars.getHeight() / 2);
            g.setFont (look::font (15.0f));
            g.setColour (t.soft);
            g.drawFittedText (name, r.removeFromLeft (64), juce::Justification::centredLeft, 1, 0.8f);
            g.setFont (look::font (15.0f, true));
            g.setColour (fit < -0.005f ? t.warning : t.text);
            g.drawText (percent (fit), r.removeFromRight (48), juce::Justification::centredRight, false);
            const auto lane = r.reduced (4, 0).withSizeKeepingCentre (r.getWidth() - 8, 16);
            look::well (g, lane, 8.0f, t.groove);
            if (const auto width = juce::roundToInt (juce::jlimit (0.0f, 1.0f, fit) * (float) lane.getWidth()); width > 2)
                look::clay (g, lane.withWidth (juce::jmax (16, width)), 8.0f, colour, false, 0.3f);
        };
        row ("Before", state.before, look::sun);
        row (state.nowIs, state.now, look::mint);
    }
    g.setFont (look::font (14.0f));
    g.setColour (look::colourFor (state.tone));
    const auto area = state.hasFit ? words : words.withTop (heading.isEmpty() ? bars.getY() : heading.getY());
    g.drawFittedText (state.words, area, juce::Justification::topLeft, juce::jmax (1, area.getHeight() / 17), 0.85f);
}

void AlignPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (offset.contains (e.getPosition()) && state.usable && ! hearsBefore())
        onReset();
}

//==============================================================================
struct PairList::Rows final : public juce::Component
{
    explicit Rows (PairList& l) : owner (l)
    {
        setMouseClickGrabsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    static constexpr int rowHeight = 28;

    void paint (Graphics& g) override
    {
        const auto& t = look::theme();
        for (int i = 0; i < (int) owner.rows.size(); ++i)
        {
            auto r = Rectangle<int> (0, i * rowHeight, getWidth(), rowHeight);
            const auto& row = owner.rows[(size_t) i];
            if (i == owner.chosen || i == over)
            {
                g.setColour (i == owner.chosen ? t.selection : t.hover.withMultipliedAlpha (0.5f));
                g.fillRoundedRectangle (r.reduced (0, 1).toFloat(), 12.0f);
            }
            r = r.reduced (10, 0);
            g.setFont (look::font (14.0f));
            g.setColour (look::colourFor (row.tone));
            const auto width = (int) std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), row.state)) + 2;
            auto right = r.removeFromRight (width);
            g.drawText (row.state, right, juce::Justification::centredRight, false);
            if (row.isDone)
                look::tick (g, { (float) r.removeFromRight (22).getCentreX() + 2.0f, (float) r.getCentreY() }, 0.8f, look::colourFor (row.tone));
            g.setFont (look::font (15.0f, i == owner.chosen));
            g.setColour (t.text);
            g.drawFittedText (row.name, r.withTrimmedRight (8), juce::Justification::centredLeft, 1, 0.75f);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override     { setOver (e.y / rowHeight); }
    void mouseExit (const juce::MouseEvent&) override       { setOver (-1); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (const auto i = e.y / rowHeight; e.y >= 0 && i < (int) owner.rows.size() && getLocalBounds().contains (e.getPosition()))
            owner.onChoose (i);
    }
    void setOver (int i)
    {
        if (std::exchange (over, i) != i)
            repaint();
    }

    PairList& owner;
    int over = -1;
};

PairList::PairList()
{
    list = std::make_unique<Rows> (*this);
    viewport.setViewedComponent (list.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    viewport.setWantsKeyboardFocus (false);
    addAndMakeVisible (viewport);
    for (auto* b : { &allButton, &cancelButton, &useButton })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setPaintingIsUnclipped (true);
        addAndMakeVisible (b);
    }
    allButton.setTooltip ("Lines up every pair that is to do. Room microphones, and pairs that aren't sure, stay as they are.");
    allButton.onClick = [this] { onAll(); };
    cancelButton.setTooltip ("Puts everything back as it was (Esc)");
    cancelButton.onClick = [this] { onCancel(); };
    useButton.onClick = [this] { onUse(); };
    lookAndFeelChanged();
}

PairList::~PairList() = default;

void PairList::lookAndFeelChanged()
{
    useButton.setColour (juce::TextButton::buttonColourId, look::theme().accent);
    useButton.setColour (juce::TextButton::textColourOffId, look::theme().accentInk);
}

void PairList::setRows (std::vector<Row> r, int c, int n)
{
    const bool sameSize = r.size() == rows.size();
    rows = std::move (r);
    toDo = n;
    const bool other = std::exchange (chosen, c) != c;
    if (! sameSize)
        resized();
    allButton.setVisible (toDo > 1);
    if (other)
        scrollToChosen();
    repaint();
}

void PairList::scrollToChosen()
{
    if (chosen >= 0)
    {
        const auto y = chosen * Rows::rowHeight;
        const auto area = viewport.getViewArea();
        if (y < area.getY() || y + Rows::rowHeight > area.getBottom())
            viewport.setViewPosition (0, y < area.getY() ? y : y + Rows::rowHeight - area.getHeight());
    }
}

int PairList::wantedHeight() const      { return 28 + juce::jmax (2, (int) rows.size()) * Rows::rowHeight + 8 + 40 + 54; }

void PairList::resized()
{
    auto area = getLocalBounds();
    heading = area.removeFromTop (28);
    placeClay (allButton, heading.removeFromRight (100).reduced (0, 1));
    auto buttons = area.removeFromBottom (50);
    cancelButton.setBounds (buttons.removeFromLeft (buttons.proportionOfWidth (0.42f)).withTrimmedRight (5).expanded (6, 0));
    useButton.setBounds (buttons.withTrimmedLeft (5).expanded (6, 0));
    words = area.getHeight() >= 40 + 2 * Rows::rowHeight ? area.removeFromBottom (40) : Rectangle<int>();
    viewport.setBounds (area.withTrimmedBottom (2));
    const auto all = (int) rows.size() * Rows::rowHeight;
    list->setSize (viewport.getWidth() - (all > viewport.getHeight() ? 12 : 0), all);
    viewport.setViewPosition (0, 0);
    scrollToChosen();
}

void PairList::paint (Graphics& g)
{
    const auto& t = look::theme();
    g.setFont (look::font (16.0f, true));
    g.setColour (t.text);
    const auto n = (int) rows.size();
    g.drawFittedText (n == 0 ? String ("No pairs found") : n == 1 ? String ("1 pair belongs together") : String (n) + " pairs belong together", toDo > 1 ? heading : heading.withRight (getWidth()),
                      juce::Justification::centredLeft, 1, 0.75f);
    g.setFont (look::font (14.0f));
    g.setColour (t.soft);
    if (n == 0)
        g.drawFittedText ("No stems seem to have recorded the same thing. You can still choose any stem, and what it lines up with.", viewport.getBounds(), juce::Justification::topLeft, 3, 0.9f);
    g.drawFittedText ("Every file keeps its start and its length. Only the sound inside moves.", words, juce::Justification::centredLeft, 2, 0.9f);
}

//==============================================================================
AlignTool::AlignTool() : Thread ("MixPrep comparing")
{
    timeline.laneOf = [this] (int f) { return laneOf (f); };
    timeline.onSelect = [this] (int f) { select (f); };
    timeline.onDragStart = [this] (int f) { changing (f); };
    timeline.onDrag = [this] (int f, int shift) { move (f, shift); };
    timeline.onDragEnd = [this] { changed(); };
    timeline.onReset = [this] (int f)
    {
        changing (f);
        move (f, 0);
    };
    timeline.onFlip = [this] (int f)
    {
        if (hearsBefore() || ! stem (f).audio.readable)
            return;
        changing (f);
        flip (stem (f));
        changed();
    };
    timeline.onAll = [this]
    {
        showEverything();
        timeline.showAll();
    };
    timeline.onLoop = [this] (juce::Range<double> r) { if (onLoop) onLoop (r); };
    timeline.onLoaded = [this] { if (session != nullptr) panel.setState (stateNow()); };
    panel.onChooseOther = [this] (Rectangle<int> r) { chooseOther (r); };
    panel.onStep = [this] (int n)
    {
        if (file < 0)
            return;
        changing (file);
        move (file, stem (file).shift + n);
    };
    panel.onReset = [this] { timeline.onReset (file); };
    panel.onLineUp = [this] { lineUp (current); };
    panel.onFlip = [this] { timeline.onFlip (file); };
    panel.onHear = [this] { changed(); };
    list.onChoose = [this] (int i)
    {
        // The same one again goes back to all of them.
        if (alone && i == current)
            timeline.onAll();
        else
            choosePair (i);
    };
    list.onAll = [this] { lineUpAll(); };
    list.onUse = [this] { onUse(); };
    list.onCancel = [this] { onCancel(); };
}

AlignTool::~AlignTool()     { stopThread (-1); }

void AlignTool::open (Session* s, std::vector<Together> p, int wanted)
{
    session = s;
    pairs = std::move (p);
    // The groups and names may have changed since they were found, but not the files.
    pairs.erase (std::remove_if (pairs.begin(), pairs.end(), [this] (auto& t) { return indexOf (t.stays) < 0 || indexOf (t.moves) < 0; }), pairs.end());
    steps.clear();
    current = file = -1;
    alone = comparing = false;
    panel.hearNow();
    timeline.setSession (session);
    showEverything();
    // The one that was selected, when there is something to do for it.
    const auto isInPair = [this] (int f) { for (int i = 0; i < (int) pairs.size(); ++i) if (moverOf (i) == f || stayerOf (i) == f) return true; return false; };
    int first = isInPair (wanted) ? wanted : -1;
    if (first < 0)
        for (int i = 0; i < (int) pairs.size() && first < 0; ++i)
            if (! needsNothing (pairs[(size_t) i]))
                first = moverOf (i);
    if (first < 0)
        first = ! pairs.empty() ? moverOf (0) : isShown (wanted) ? wanted : ! timeline.getShown().empty() ? timeline.getShown().front() : -1;
    if (first >= 0)
        select (first);
    updateAll();
}

void AlignTool::close()
{
    stopThread (-1);
    soundLater.stopTimer();
    session = nullptr;
    steps.clear();
    alone = comparing = false;
    current = file = -1;
    panel.hearNow();
    timeline.setSession (nullptr);
}

int AlignTool::indexOf (const String& path) const
{
    for (int i = 0; i < (int) session->files.size(); ++i)
        if (session->files[(size_t) i].relativePath == path)
            return i;
    return -1;
}

bool AlignTool::isShown (int f) const
{
    const auto& all = timeline.getShown();
    return std::find (all.begin(), all.end(), f) != all.end();
}

/** To within a sample, or what nobody can hear or see. */
bool AlignTool::isLinedUp (const Together& t) const
{
    const auto &a = stem (indexOf (t.stays)), &b = stem (indexOf (t.moves));
    return std::abs (distanceNow (t, a, b)) < juce::jmax (1.01 / b.audio.sampleRate, 0.00003) && ! needsFlip (t, a, b);
}

bool AlignTool::needsNothing (const Together& t) const      { return t.distant || ! t.clear || isLinedUp (t); }

int AlignTool::numMoved() const
{
    return session == nullptr ? 0 : (int) std::count_if (session->files.begin(), session->files.end(), [] (auto& s) { return s.shift != 0; });
}

juce::Range<double> AlignTool::loopHere (double shortest) const
{
    const auto seen = timeline.getSeen();
    if (seen.getLength() >= shortest)
        return seen;
    // A little before the hit, and then what follows it.
    const auto start = juce::jmax (0.0, seen.getStart() + seen.getLength() / 2 - shortest * 0.12);
    return { start, start + shortest };
}

//==============================================================================
void AlignTool::select (int f)
{
    if (session == nullptr || f < 0)
        return;
    const auto belongs = [&] (int pair) { return moverOf (pair) == f || stayerOf (pair) == f; };
    if (current < 0 || ! belongs (current))
    {
        current = -1;
        for (int i = 0; i < (int) pairs.size() && current < 0; ++i)
            if (moverOf (i) == f)
                current = i;
        for (int i = 0; i < (int) pairs.size() && current < 0; ++i)
            if (stayerOf (i) == f)
                current = i;
    }
    if (isThreadRunning())
    {
        signalThreadShouldExit();
        comparing = false;
    }
    file = current >= 0 ? moverOf (current) : f;
    timeline.setSelected (f);
    if (alone)
        showPair();
    updateAll();
}

void AlignTool::choosePair (int i)
{
    if (session == nullptr || ! juce::isPositiveAndBelow (i, (int) pairs.size()))
        return;
    current = i;
    file = moverOf (i);
    alone = true;
    showPair();
    timeline.setSelected (file);
    const auto& t = pairs[(size_t) i];
    // From just before the hit in one of them, to long enough after it in the other.
    const auto delay = std::abs (t.delay);
    const auto size = juce::jlimit (0.016, 0.09, delay * 3.0 + 0.012);
    const auto hit = t.moment + shiftSeconds (stem (stayerOf (i)));
    timeline.show (juce::Range<double>::withStartAndLength (hit - (t.delay < 0 ? delay : 0.0) - size * 0.22, size));
    updateAll();
    if (onListen)
        onListen();
    if (onLoop)
        onLoop (loopHere (1.0));
}

/** The two under each other, and nothing else. */
void AlignTool::showPair()
{
    const std::vector<int> two = current >= 0 ? std::vector<int> { stayerOf (current), file } : std::vector<int> { file };
    if (timeline.getShown() != two)
        timeline.setShown (two);
}

void AlignTool::showEverything()
{
    const bool was = std::exchange (alone, false);
    std::vector<int> all;
    for (int i = 0; i < (int) session->files.size(); ++i)
        if (session->files[(size_t) i].audio.readable)
            all.push_back (i);
    if (timeline.getShown() != all)
        timeline.setShown (std::move (all));
    timeline.setSelected (file);
    updateAll();
    if (was && onListen)
        onListen();
}

//==============================================================================
void AlignTool::changing (int f)
{
    // Many small steps after each other are one.
    const auto now = juce::Time::getMillisecondCounter();
    if (! steps.empty() && steps.back().file == f && now - steps.back().time < 900)
    {
        steps.back().time = now;
        return;
    }
    Step s;
    for (auto& x : session->files)
        s.stems.push_back ({ x.shift, x.mix.flipLeft });
    s.file = f;
    s.time = now;
    steps.push_back (std::move (s));
}

bool AlignTool::keyPressed (const juce::KeyPress& k)
{
    if (session == nullptr)
        return false;
    const auto code = k.getKeyCode();
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0))
        undo();
    else if ((code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey) && ! k.getModifiers().isCommandDown())
        panel.onStep ((code == juce::KeyPress::leftKey ? -1 : 1) * (k.getModifiers().isShiftDown() ? 10 : 1));
    else
        return timeline.keyPressed (k);
    return true;
}

void AlignTool::undo()
{
    if (steps.empty() || hearsBefore())
        return;
    const auto s = std::move (steps.back());
    steps.pop_back();
    for (size_t i = 0; i < session->files.size() && i < s.stems.size(); ++i)
    {
        auto& x = session->files[i];
        if (x.mix.flipLeft != s.stems[i].second)
            flip (x);
        if (std::exchange (x.shift, s.stems[i].first) != x.shift && (int) i == file)
            timeline.glide (file, x.shift);
    }
    changed();
}

void AlignTool::move (int f, int shift)
{
    if (session == nullptr || f < 0 || hearsBefore() || ! stem (f).audio.readable)
        return;
    auto& s = stem (f);
    shift = juce::jlimit (-mostShiftOf (s), mostShiftOf (s), shift);
    if (s.shift == shift)
        return;
    s.shift = shift;
    changed (false);
}

void AlignTool::lineUp (int i)
{
    if (session == nullptr || i < 0 || hearsBefore())
        return;
    const auto& t = pairs[(size_t) i];
    const auto f = moverOf (i);
    auto& s = stem (f);
    const auto& other = stem (stayerOf (i));
    changing (-1);
    if (! alone || i != current)
        choosePair (i);
    timeline.glide (f, s.shift);
    s.shift = shiftToFit (t, other, s);
    if (needsFlip (t, other, s))
        flip (s);
    changed();
}

void AlignTool::lineUpAll()
{
    if (session == nullptr || hearsBefore())
        return;
    changing (-1);
    for (auto& t : pairs)
        if (! needsNothing (t))
        {
            auto& s = stem (indexOf (t.moves));
            const auto& other = stem (indexOf (t.stays));
            s.shift = shiftToFit (t, other, s);
            if (needsFlip (t, other, s))
                flip (s);
        }
    changed();
}

void AlignTool::hearSoon()
{
    soundLater.stopTimer();
    if (session != nullptr && onSound)
        onSound();
}

void AlignTool::changed (bool atOnce)
{
    updateAll();
    if (! atOnce)
    {
        if (! soundLater.isTimerRunning())
            soundLater.startTimer (110);
        return;
    }
    soundLater.stopTimer();
    if (onSound)
        onSound();
}

//==============================================================================
void AlignTool::chooseOther (Rectangle<int> onScreen)
{
    if (session == nullptr || file < 0 || isThreadRunning())
        return;
    juce::PopupMenu menu, others;
    const juce::WeakReference<AlignTool> safe (this);
    const auto mover = file;
    const auto stays = current >= 0 ? stayerOf (current) : -1;
    if (current >= 0)
    {
        menu.addItem (stem (stays).name.cleanName + " moves instead", [safe, pair = pairs[(size_t) current].moves]
        {
            if (safe == nullptr || safe->session == nullptr)
                return;
            for (auto& t : safe->pairs)
                if (t.moves == pair)
                {
                    // What had moved goes back, because it stays from now on.
                    safe->changing (-1);
                    safe->stem (safe->indexOf (t.moves)).shift = 0;
                    t = turnedAround (std::move (t));
                    safe->file = safe->indexOf (t.moves);
                    safe->timeline.setSelected (safe->file);
                    if (safe->alone)
                        safe->showPair();
                    safe->changed();
                    return;
                }
        });
        menu.addSeparator();
    }
    menu.addSectionHeader ("Line " + stem (mover).name.cleanName + " up with");
    const auto kind = soundOf (stem (mover));
    for (int i = 0; i < (int) session->files.size(); ++i)
    {
        const auto& s = stem (i);
        if (i == mover || ! s.audio.readable)
            continue;
        (soundOf (s) == kind ? menu : others).addItem (s.name.cleanName, ! s.audio.isSilent(), i == stays, [safe, i, mover]
        {
            if (safe != nullptr && safe->session != nullptr)
                safe->compareWith (i, mover);
        });
    }
    if (others.getNumItems() > 0)
        menu.addSubMenu ("Another kind of stem", others);
    menu.showMenuAsync (look::menuOptions (timeline).withTargetScreenArea (onScreen).withStandardItemHeight (32));
}

void AlignTool::compareWith (int stays, int moves)
{
    for (int i = 0; i < (int) pairs.size(); ++i)
        if (moverOf (i) == moves && stayerOf (i) == stays)
        {
            select (moves);
            return;
        }
    stopThread (-1);
    toStay = std::make_unique<StemFile> (stem (stays));
    toMove = std::make_unique<StemFile> (stem (moves));
    comparing = true;
    updateAll();
    startThread();
}

void AlignTool::run()
{
    auto result = std::make_shared<std::optional<Together>> (compareStems (*toStay, *toMove, [this] { return threadShouldExit(); }));
    if (threadShouldExit())
        return;
    juce::MessageManager::callAsync ([safe = juce::WeakReference<AlignTool> (this), result, a = toStay->relativePath, b = toMove->relativePath]
    {
        if (safe != nullptr && safe->session != nullptr && safe->comparing)
            safe->compared (std::move (*result), a, b);
    });
}

void AlignTool::compared (std::optional<Together> t, const String& stays, const String& moves)
{
    comparing = false;
    if (t && indexOf (stays) >= 0 && indexOf (moves) >= 0)
    {
        // A stem lines up with one other at a time, and two never with each other.
        pairs.erase (std::remove_if (pairs.begin(), pairs.end(), [&] (auto& p) { return p.moves == moves || (p.moves == stays && p.stays == moves); }), pairs.end());
        pairs.push_back (std::move (*t));
        current = -1;
        choosePair ((int) pairs.size() - 1);
    }
    updateAll();
}

//==============================================================================
AlignTimeline::Lane AlignTool::laneOf (int f) const
{
    AlignTimeline::Lane lane;
    const auto& s = stem (f);
    lane.moves = true;
    const auto moved = s.shift == 0 || hearsBefore() ? String() : shiftText (s.shift, s.audio.sampleRate);
    lane.text = moved;
    if (s.audio.isSilent())
        lane.text = "Silent";
    int pair = -1;
    for (int i = 0; i < (int) pairs.size() && pair < 0; ++i)
        if (moverOf (i) == f)
            pair = i;
    if (pair < 0)
    {
        const bool stays = std::any_of (pairs.begin(), pairs.end(), [&] (auto& t) { return t.stays == s.relativePath; });
        if (stays && moved.isEmpty())
            lane.text = "stays";
        lane.moves = ! (stays && alone);
        return lane;
    }
    const auto& t = pairs[(size_t) pair];
    if (isLinedUp (t) && ! hearsBefore())
    {
        lane.text = moved.isEmpty() ? String ("fits") : moved;
        lane.tone = look::Tone::good;
        return lane;
    }
    auto &a = stem (stayerOf (pair));
    const auto apart = hearsBefore() ? t.delay : distanceNow (t, a, s);
    lane.text = std::abs (apart) < 0.000005 ? String() : millisecondsText (apart) + (apart > 0 ? " late" : " early");
    if (hearsBefore() ? t.flip : needsFlip (t, a, s))
        lane.text << (lane.text.isEmpty() ? "" : ", ") << letterO();
    lane.tone = needsNothing (t) ? look::Tone::soft : look::Tone::error;
    return lane;
}

AlignPanel::State AlignTool::stateNow()
{
    AlignPanel::State p;
    if (session == nullptr || file < 0)
        return p;
    const auto& s = stem (file);
    p.name = s.name.cleanName;
    p.usable = s.audio.readable && ! s.audio.isSilent();
    p.shift = hearsBefore() ? 0 : s.shift;
    p.rate = s.audio.sampleRate;
    p.isFlipped = s.mix.flipLeft && ! hearsBefore();
    p.comparing = comparing;
    const bool isPair = current >= 0 && ! comparing;
    if (comparing)
    {
        p.against = toStay->name.cleanName;
        return p;
    }
    if (! isPair)
    {
        p.words = p.usable ? "MixPrep found no stem that recorded the same. You can choose one, or move this one yourself: zoom in and drag its wave."
                           : String ("There is nothing to hear in this stem.");
        return p;
    }
    const auto& t = pairs[(size_t) current];
    const auto& other = stem (stayerOf (current));
    p.against = other.name.cleanName;
    p.isLinedUp = isLinedUp (t) && ! hearsBefore();
    p.canLineUp = ! p.isLinedUp;
    p.isGentle = t.distant || ! t.clear;

    // As they are in the files, now, and as good as it gets.
    const auto before = t.likeness.at (0), now = hearsBefore() ? before : fitNow (t, other, s), best = t.likeness.at (t.delay) * (t.flip ? -1.0f : 1.0f);
    const bool touched = ! hearsBefore() && (s.shift != 0 || other.shift != 0 || s.mix.flipLeft != other.mix.flipLeft);
    p.hasFit = t.clear;
    p.before = before;
    p.now = touched ? now : best;
    p.nowIs = touched ? "Now" : "Lined up";
    const auto shown = touched ? now : best;
    const auto gain = 10.0 * std::log10 (juce::jmax (0.02, 1.0 + (double) shown) / juce::jmax (0.02, 1.0 + (double) before));

    // What is pushed out of the file can't be heard any more.
    if (p.shift != 0)
        if (const auto lost = timeline.peakIn (file, p.shift < 0 ? 0 : s.audio.lengthInSamples - p.shift, std::abs (p.shift)); lost && *lost > audibleLoss)
        {
            p.words = "This pushes some sound out at the " + String (p.shift < 0 ? "start" : "end") + " of the file.";
            p.tone = look::Tone::warning;
            return p;
        }

    if (t.distant)
        p.words = "This microphone is further away. Its delay is what makes the room sound large, so it is often best as it is. Try both, and trust your ears.";
    else if (! t.clear)
        p.words = "They heard different things, so this goes by when the hits arrive. It is a start: check it with your ears.";
    else if (std::abs (gain) < 0.1)
        p.words = touched ? String ("Together they are as loud as before.") : "They fit as they are. There is nothing to line up.";
    else
    {
        p.words = "Just as loud on their own, together they " + String (touched ? "are " : "would be ") + String (std::abs (gain), 1) + (gain > 0 ? " dB stronger." : " dB weaker.");
        if (best < 0.9f)
            p.words << " Two recordings never fit completely.";
        if (gain < 0)
            p.tone = look::Tone::warning;
    }
    return p;
}

void AlignTool::updateAll()
{
    if (session == nullptr)
        return;
    std::vector<PairList::Row> rows;
    int toDo = 0;
    for (auto& t : pairs)
    {
        const auto &a = stem (indexOf (t.stays)), &b = stem (indexOf (t.moves));
        PairList::Row r;
        r.name = namesOf (a.name.cleanName, b.name.cleanName);
        const bool done = isLinedUp (t), moved = a.shift != 0 || b.shift != 0 || needsFlip (t, a, b) == t.flip;
        const auto apart = distanceNow (t, a, b);
        if (done)
        {
            r.state = b.shift == 0 && a.shift == 0 && ! t.flip ? "fits" : "lined up";
            r.tone = look::Tone::good;
            r.isDone = true;
        }
        else if (t.distant)
            r.state = (b.shift != 0 ? "moved, " : "") + millisecondsText (apart) + (apart < 0 ? " early" : " late");
        else if (! t.clear)
            r.state = b.shift != 0 ? "by ear" : "not sure";
        else
        {
            r.state = b.shift != 0 && moved ? "by ear" : "to do";
            toDo += b.shift == 0 || ! moved;
        }
        rows.push_back (std::move (r));
    }
    list.setRows (std::move (rows), current, toDo);
    if (current >= 0)
    {
        const auto& t = pairs[(size_t) current];
        timeline.setMark (t.moment + (hearsBefore() ? 0.0 : shiftSeconds (stem (stayerOf (current)))), t.moment + t.delay);
    }
    else
        timeline.setMark ({});
    const auto seconds = timeline.getSeen().getLength();
    timeline.setHint (seconds < 1.0 ? "Drag a wave to move its sound. With Shift it goes sample by sample."
                                    : "Click to listen from there. Zoom with Ctrl and the wheel.");
    timeline.update (hearsBefore());
    panel.setState (stateNow());
}
