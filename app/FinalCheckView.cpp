#include "FinalCheckView.h"

using namespace mixprep;
using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace
{
    const juce::Colour red (0xffcf3a21), lilac (0xffd8b4ee);

    void tick (Graphics& g, juce::Point<float> middle, float size, juce::Colour colour)
    {
        juce::Path p;
        p.startNewSubPath (-4.5f, 0.5f);
        p.lineTo (-1.2f, 3.8f);
        p.lineTo (4.8f, -3.6f);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::scale (size).translated (middle));
    }

    void clock (Graphics& g, juce::Point<float> middle, float size, juce::Colour colour)
    {
        juce::Path p;
        p.startNewSubPath (0.0f, -5.0f);
        p.lineTo (0.0f, 0.6f);
        p.lineTo (3.6f, 2.6f);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                      juce::AffineTransform::scale (size).translated (middle));
    }

    void mark (Graphics& g, juce::Point<float> middle, float size, juce::Colour colour)
    {
        g.setColour (colour);
        g.fillRoundedRectangle (Rectangle<float> (2.6f, 6.4f).withCentre (middle.translated (0, -1.9f * size)).withSizeKeepingCentre (2.6f * size, 6.4f * size), 1.3f * size);
        g.fillEllipse (Rectangle<float> (3.0f * size, 3.0f * size).withCentre (middle.translated (0, 4.3f * size)));
    }
}

void FinalCheckView::Arrow::paintButton (Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().withSizeKeepingCentre (26, 26);
    look::clay (g, r, 11.0f, over ? look::theme().key.brighter (0.05f) : look::theme().key, down, 0.5f);
    juce::Path p;
    const auto x = next ? 1.0f : -1.0f;
    p.startNewSubPath (-2.0f * x, -4.0f);
    p.lineTo (2.2f * x, 0.0f);
    p.lineTo (-2.0f * x, 4.0f);
    g.setColour (look::theme().text);
    g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (r.toFloat().getCentre()));
}

FinalCheckView::FinalCheckView()
{
    listenButton.setTooltip ("Plays this part of the song in a loop, while you listen and move the faders");
    listenButton.onClick = [this] { if (const auto* p = getPoint(); p != nullptr && onListen) onListen (CheckPoint (*p)); };
    fineButton.setTooltip ("Your ears decide. MixPrep remembers it for this song.");
    fineButton.onClick = [this]
    {
        const auto* p = getPoint();
        if (p == nullptr || ! onFine)
            return;
        point = shownPoint();
        row = shownRow();       // it stays, although it doesn't need a look any more
        const bool nowFine = ! isFine (*p);
        onFine (CheckPoint (*p), nowFine);
        if (nowFine && row < (int) checks.size() && openIn (checks[(size_t) row]) > 0)
            chooseOpen();
    };
    levelsButton.setTooltip ("Opens Set levels for the stems that are far off");
    levelsButton.onClick = [this]
    {
        juce::StringArray stems;
        if (getPoint() != nullptr)
            for (auto& p : checks[(size_t) shownRow()].points)
                if (p.levels && ! isFine (p))
                    stems.addArray (p.stems);
        if (stems.isEmpty() && getPoint() != nullptr)
            stems = getPoint()->stems;
        if (onLevels)
            onLevels (stems);
    };
    back.onClick = [this] { step (-1); };
    forward.onClick = [this] { step (1); };
    for (auto* b : std::initializer_list<juce::Button*> { &listenButton, &fineButton, &levelsButton, &back, &forward })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setPaintingIsUnclipped (true);
        addChildComponent (b);
    }
    setTitle ("Final check");
}

//==============================================================================
void FinalCheckView::show (std::vector<Check> now, const juce::StringArray& nowFine)
{
    // The same point stays, even when others come before it now.
    if (const auto* p = getPoint(); p != nullptr && row >= 0 && row < (int) now.size())
    {
        const auto& points = now[(size_t) row].points;
        for (int i = 0; i < (int) points.size(); ++i)
            if (points[(size_t) i].id == p->id)
                point = i;
    }
    checks = std::move (now);
    fine = nowFine;
    update();
}

void FinalCheckView::showProgress (double p)
{
    checks.clear();
    progress = p;
    update();
}

void FinalCheckView::forgetChoice()
{
    row = -1;
    point = 0;
    update();
}

int FinalCheckView::openIn (const Check& c) const
{
    return (int) std::count_if (c.points.begin(), c.points.end(), [this] (auto& p) { return ! p.later && ! isFine (p); });
}

bool FinalCheckView::hasLater (const Check& c)
{
    return std::any_of (c.points.begin(), c.points.end(), [] (auto& p) { return p.later; });
}

/** The chosen one, or the first that needs a look. */
int FinalCheckView::shownRow() const
{
    if (row >= 0 && row < (int) checks.size())
        return row;
    for (int i = 0; i < (int) checks.size(); ++i)
        if (openIn (checks[(size_t) i]) > 0)
            return i;
    return -1;
}

/** The first one of this check that still needs a look. */
int FinalCheckView::firstOpen (const Check& c) const
{
    const auto found = std::find_if (c.points.begin(), c.points.end(), [this] (auto& p) { return ! p.later && ! isFine (p); });
    return found != c.points.end() ? (int) (found - c.points.begin()) : 0;
}

/** Of the shown row, or -1. */
int FinalCheckView::shownPoint() const
{
    const auto shown = shownRow();
    if (shown < 0 || checks[(size_t) shown].points.empty())
        return -1;
    const auto& c = checks[(size_t) shown];
    return row < 0 ? firstOpen (c) : juce::jlimit (0, (int) c.points.size() - 1, point);
}

const CheckPoint* FinalCheckView::getPoint() const
{
    const auto shown = shownPoint();
    return shown < 0 ? nullptr : &checks[(size_t) shownRow()].points[(size_t) shown];
}

void FinalCheckView::chooseOpen()
{
    point = firstOpen (checks[(size_t) row]);
    update();
    if (onChoose)
        onChoose();
}

void FinalCheckView::step (int by)
{
    const auto shown = shownRow();
    if (getPoint() == nullptr)
        return;
    const auto num = (int) checks[(size_t) shown].points.size();
    point = (shownPoint() + by + num) % num;
    row = shown;
    update();
    if (onChoose)
        onChoose();
}

void FinalCheckView::update()
{
    const auto* p = getPoint();
    const bool several = p != nullptr && checks[(size_t) shownRow()].points.size() > 1;
    back.setVisible (several);
    forward.setVisible (several);
    listenButton.setVisible (p != nullptr && p->to > p->from);
    levelsButton.setVisible (p != nullptr && p->levels);
    fineButton.setVisible (p != nullptr && ! p->later);
    fineButton.setButtonText (p != nullptr && isFine (*p) ? "Not fine" : "It's fine");
    resized();
    repaint();
}

//==============================================================================
Rectangle<int> FinalCheckView::rowArea (int i) const
{
    const auto height = rows.getHeight() / numChecks;
    return { rows.getX(), rows.getY() + i * height, rows.getWidth(), height };
}

void FinalCheckView::resized()
{
    auto area = getLocalBounds().reduced (14, 12);
    const bool tight = getHeight() < 480;
    verdict = area.removeFromTop (tight ? 38 : 46);
    area.removeFromTop (tight ? 4 : 12);
    rows = area.removeFromTop (juce::jmin (area.getHeight() - (tight ? 142 : 196), 38 * numChecks));
    words = area;
    counter = {};
    if (getPoint() == nullptr)
        return;
    auto line = words.removeFromBottom (tight ? 40 : 46);
    if (forward.isVisible())
    {
        back.setBounds (line.removeFromLeft (30));
        counter = line.removeFromLeft (44);
        forward.setBounds (line.removeFromLeft (30));
    }
    if (fineButton.isVisible())
    {
        fineButton.setBounds (line.removeFromRight (84).expanded (6, 2));
        line.removeFromRight (8);
    }
    // There is nothing to listen to when it is about a level.
    listenButton.setBounds (line.removeFromRight (80).expanded (6, 2));
    levelsButton.setBounds (listenButton.getBounds().withLeft (listenButton.getX() - (line.getWidth() >= 14 ? 14 : 0)));
}

void FinalCheckView::paint (Graphics& g)
{
    const auto& t = look::theme();
    if (checks.empty())
    {
        g.setFont (look::font (18.0f, true));
        g.setColour (t.text);
        auto area = getLocalBounds().reduced (24, 0).withSizeKeepingCentre (getWidth() - 48, 120);
        g.drawFittedText ("Listening to your mix... " + String (juce::roundToInt (progress * 100.0)) + "%", area.removeFromTop (50), juce::Justification::centredBottom, 2, 0.9f);
        g.setFont (look::font (14.0f));
        g.setColour (t.soft);
        g.drawFittedText ("The whole song, from start to end", area.removeFromTop (30), juce::Justification::centred, 2, 0.9f);
        return;
    }

    int open = 0;
    bool serious = false;
    for (auto& c : checks)
        if (openIn (c) > 0)
        {
            ++open;
            serious = serious || c.state == Check::State::fix;
        }
    const bool silent = checks[(size_t) CheckKind::headroom].state == Check::State::skipped;
    const auto pill = verdict.reduced (0, 3);
    const auto clay = silent ? t.key : open == 0 ? look::mint : serious ? red : look::sun;
    const auto ink = silent ? t.text : serious && open > 0 ? juce::Colours::white : look::ink;
    look::clay (g, pill, 16.0f, clay, false, 0.8f);
    g.setFont (look::font (17.0f, true));
    look::embossedText (g, silent ? "Nothing to hear" : open == 0 ? String ("Ready to export") : open == 1 ? String ("1 thing to look at") : String (open) + " things to look at",
                        pill.reduced (12, 0), juce::Justification::centred, ink, serious && open > 0 ? 0.0f : 0.4f, 1, 0.8f);

    const auto shown = shownRow();
    for (int i = 0; i < (int) checks.size(); ++i)
    {
        const auto& c = checks[(size_t) i];
        auto r = rowArea (i);
        if (i == shown)
        {
            g.setColour (t.key.withMultipliedAlpha (0.75f));
            g.fillRoundedRectangle (r.toFloat().reduced (0, 1.0f), 11.0f);
        }
        r.reduce (8, 0);
        const auto dot = r.removeFromLeft (20).withSizeKeepingCentre (20, 20).toFloat().reduced (juce::jmax (0.0f, (20.0f - (float) r.getHeight()) / 2));
        const auto size = dot.getWidth() / 20.0f;
        const bool needs = openIn (c) > 0, later = ! needs && hasLater (c), accepted = ! needs && ! later && ! c.points.empty(), skipped = c.state == Check::State::skipped;
        look::well (g, dot.toNearestInt(), dot.getWidth() / 2, skipped ? t.off : needs ? (c.state == Check::State::fix ? red : look::sun) : later ? lilac : accepted ? t.off : look::mint);
        if (needs)
            mark (g, dot.getCentre(), size, c.state == Check::State::fix ? juce::Colours::white : look::ink);
        else if (later)
            clock (g, dot.getCentre(), size, look::ink);
        else if (skipped)
        {
            g.setColour (t.soft);
            g.fillRoundedRectangle (Rectangle<float> (8.0f * size, 2.2f * size).withCentre (dot.getCentre()), 1.1f * size);
        }
        else
            tick (g, dot.getCentre(), size, accepted ? t.text : look::ink);
        r.removeFromLeft (8);
        g.setFont (look::font (14.0f, true));
        const auto value = later ? String ("For later") : needs && c.value.containsOnly ("0123456789") ? String (openIn (c)) : c.value;
        const auto width = juce::jmin (r.getWidth() / 2, (int) std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), value)) + 2);
        g.setColour (needs ? t.text : t.soft);
        g.drawFittedText (value, r.removeFromRight (width), juce::Justification::centredRight, 1, 0.8f);
        g.setFont (look::font (14.0f, i == shown));
        g.setColour (t.text);
        g.drawFittedText (c.name, r.withTrimmedRight (6), juce::Justification::centredLeft, 1, 0.8f);
    }

    String text;
    if (const auto* p = getPoint())
        text = p->text;
    else if (shown >= 0)
        text = checks[(size_t) shown].text;
    else
        text = silent ? checks[(size_t) CheckKind::headroom].text
                      : std::any_of (checks.begin(), checks.end(), hasLater)
                            ? "There is nothing left to do here. What says \"For later\" is for EQ, compression or automation in Studio Pro. Listen to the whole song once more before you export."
                            : "Everything is ready for mixing with plug-ins. Listen to the whole song once more before you export: your ears decide.";
    g.setFont (look::font (14.0f));
    g.setColour (t.text);
    g.drawFittedText (text, words.withTrimmedTop (getHeight() < 480 ? 4 : 16), juce::Justification::topLeft, 8, 0.85f);
    if (! counter.isEmpty())
    {
        const auto num = (int) checks[(size_t) shown].points.size();
        g.setFont (look::font (13.0f));
        g.setColour (t.soft);
        g.drawFittedText (String (shownPoint() + 1) + " of " + String (num), counter, juce::Justification::centred, 1, 0.7f);
    }
}

//==============================================================================
void FinalCheckView::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < (int) checks.size(); ++i)
        if (rowArea (i).contains (e.getPosition()))
        {
            row = i;
            chooseOpen();
        }
}

void FinalCheckView::mouseMove (const juce::MouseEvent& e)
{
    const bool over = ! checks.empty() && rows.contains (e.getPosition());
    setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    const auto* p = getPoint();
    setTooltip (over ? String ("Click to see what it is about. The stems are marked in the mixer.")
                : p != nullptr && words.contains (e.getPosition()) ? p->text : String());       // in case it doesn't fit
}
