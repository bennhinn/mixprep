#include "LoadingCard.h"

using namespace mixprep;
using juce::String;

namespace
{
    constexpr int margin = 22;              // for the shadow
    constexpr double longestWait = 30 * 60, longestStart = 60;

    double seconds()    { return juce::Time::getMillisecondCounterHiRes() / 1000.0; }
}

LoadingCard::LoadingCard() : Thread ("MixPrep loading")
{
    setAlwaysOnTop (true);
    addAndMakeVisible (closeButton);
    closeButton.setTooltip ("Hide this. The DAW goes on.");
    closeButton.onClick = [this] { closed = true; vanish(); };
    setSize (cardWidth, cardHeight);
}

LoadingCard::~LoadingCard()
{
    signalThreadShouldExit();
    stopThread (-1);
    cancelPendingUpdate();
}

void LoadingCard::watch (const juce::File& f, const String& songName, const Daw& daw, When w)
{
    if (! LoadSampler::isPossible() || ! f.existsAsFile())
        return;
    // Another drag while it still loads doesn't change anything.
    if (w != When::now && f == file && isThreadRunning() && progress && (progress->getPhase() == Phase::reading || progress->getPhase() == Phase::finishing))
        return;

    signalThreadShouldExit();
    stopThread (-1);
    cancelPendingUpdate();
    file = f;
    song = songName;
    name = daw.isOther() ? String ("Your DAW") : String (daw.name);
    when = w;
    asked = phaseSince = seconds();
    progress.reset();
    news.reset();
    closed = told = false;
    shownShare = 0;
    lastPhase = Phase::waiting;
    lastLoad = 0;
    startThread (Priority::low);
    updateName();
    if (when == When::now)
        appear();
    else
        vanish();
}

//==============================================================================
/** Only looks. What it sees is shown by the message thread. */
void LoadingCard::run()
{
    const auto watched = file;
    const auto began = asked;
    const bool hurry = when != When::later;

    for (int load = 1; ! threadShouldExit(); ++load)
    {
        LoadSampler sampler (watched);
        LoadProgress seen (watched.getSize());
        double over = 0;

        while (! threadShouldExit())
        {
            const auto sample = sampler.look();
            const auto now = seconds();
            seen.add (now, sample);
            const auto phase = seen.getPhase();
            {
                const juce::ScopedLock sl (lock);
                news.emplace (seen);
                newsProgram = sample.program;
                newsLoad = load;
            }
            if (phase != Phase::waiting)
                triggerAsyncUpdate();
            else if (now - began > longestWait)
                return;

            // Then the song may be opened once more.
            if (phase != Phase::done && phase != Phase::gone)
                over = 0;
            else if (juce::exactlyEqual (over, 0.0))
                over = now;
            else if (now - over > 10.0 && ! sample.open)
                break;
            wait (phase == Phase::waiting && (! hurry || now - began > 120) ? 1000 : 300);
        }
    }
}

void LoadingCard::handleAsyncUpdate()
{
    String program;
    int load = 0;
    {
        const juce::ScopedLock sl (lock);
        if (! news)
            return;
        progress.emplace (*news);
        program = newsProgram;
        load = newsLoad;
    }
    if (program.endsWithIgnoreCase (".exe"))
        program = program.dropLastCharacters (4);
    // Usually it is the DAW the song was made for, but it can be dragged into any.
    if (const auto known = dawOfShortcut (program); known.isNotEmpty())
        name = findDaw (known).name;
    else if (program.isNotEmpty())
        name = program;

    const auto phase = progress->getPhase();
    if (load != lastLoad)
    {
        if (load > 1)
            closed = told = false;
        shownShare = 0;
        lastLoad = load;
    }
    if (phase != lastPhase)
    {
        lastPhase = phase;
        phaseSince = seconds();
    }
    const bool busy = phase == Phase::reading || phase == Phase::finishing;
    if (! closed && ! isVisible() && busy && progress->isWorking() && progress->getSecondsBusy() > 1.0)
        appear();
    if (phase == Phase::done && ! told)
    {
        told = true;
        if (onReady)
            onReady (name);
    }
    updateName();
    repaint();
}

//==============================================================================
void LoadingCard::appear()
{
    if (isOnDesktop())
        return;
    // Where the user looks: on the screen where it was dropped, at the top, so that a question of the DAW stays free.
    auto& displays = juce::Desktop::getInstance().getDisplays();
    const auto* screen = displays.getDisplayForPoint (juce::Desktop::getMousePosition().toFloat());
    if (screen == nullptr)
        screen = displays.getPrimaryDisplay();
    if (screen == nullptr)
        return;
    const auto area = screen->userBounds.toNearestInt();
    setBounds (area.getCentreX() - cardWidth / 2, area.getY() + juce::jmin (90, area.getHeight() / 10), cardWidth, cardHeight);

    using Peer = juce::ComponentPeer;
    const bool soft = juce::Desktop::canUseSemiTransparentWindows();
    setOpaque (! soft);
    // Without the keyboard, so that the DAW stays in front and keeps it.
    addToDesktop (Peer::windowIsTemporary | Peer::windowIgnoresKeyPresses | (soft ? (int) Peer::windowIsSemiTransparent : 0));
    setVisible (true);
    toFront (false);
    clock.startTimerHz (30);
}

void LoadingCard::vanish()
{
    clock.stopTimer();
    setVisible (false);
    if (isOnDesktop())
        removeFromDesktop();
}

void LoadingCard::step()
{
    const auto now = seconds();
    const auto phase = progress ? progress->getPhase() : Phase::waiting;
    if ((phase == Phase::waiting && now - asked > longestStart)
        || (phase == Phase::done && now - phaseSince > 4.0)
        || (phase == Phase::gone && now - phaseSince > 6.0))
        return vanish();
    const auto share = progress ? (phase == Phase::done ? 1.0 : progress->getShare()) : 0.0;
    shownShare += (share - shownShare) * 0.12;
    repaint();
}

String LoadingCard::title() const
{
    const auto phase = progress ? progress->getPhase() : Phase::waiting;
    return phase == Phase::waiting ? "Opening " + song
         : phase == Phase::done    ? name + " is ready"
         : phase == Phase::gone    ? name + " was closed"
                                   : name + " is loading " + song;
}

String LoadingCard::detail() const
{
    const auto phase = progress ? progress->getPhase() : Phase::waiting;
    return phase == Phase::waiting ? "Waiting for " + name + "..."
         : phase == Phase::gone    ? String ("The song wasn't loaded completely.")
                                   : progress->getText();
}

/** For screen readers. */
void LoadingCard::updateName()
{
    const auto text = title() + ". " + detail();
    setName (text);
    setTitle (text);
}

void LoadingCard::resized()
{
    closeButton.setBounds (getWidth() - margin - 38, margin + 8, 30, 30);
}

void LoadingCard::paint (juce::Graphics& g)
{
    auto& t = look::theme();
    const auto card = getLocalBounds().reduced (margin);
    if (isOpaque())
        g.fillAll (t.base);
    juce::Path shape;
    shape.addRoundedRectangle (card.toFloat(), 24.0f);
    if (! isOpaque())
    {
        juce::DropShadow (juce::Colours::black.withAlpha (t.dark ? 0.55f : 0.32f), 18, { 0, 5 }).drawForPath (g, shape);
        g.setColour (t.menu.withAlpha (1.0f));
        g.fillPath (shape);
        look::glassEdge (g, card.toFloat());
    }

    auto r = card.reduced (18, 14);
    const auto phase = progress ? progress->getPhase() : Phase::waiting;
    auto top = r.removeFromTop (46);
    look::logo (g, top.removeFromLeft (42).withSizeKeepingCentre (42, 42));
    top.removeFromLeft (13);
    top.removeFromRight (30);
    top = top.withSizeKeepingCentre (top.getWidth(), 42);
    g.setFont (look::font (16.5f, true));
    look::embossedText (g, title(), top.removeFromTop (23), juce::Justification::centredLeft, phase == Phase::gone ? t.error : phase == Phase::done ? t.good : t.text, 0.6f, 1, 0.75f);
    g.setFont (look::font (13.0f));
    g.setColour (t.soft);
    g.drawFittedText (detail(), top, juce::Justification::centredLeft, 1, 0.8f);

    r.removeFromTop (7);
    const auto bar = r.removeFromTop (16);
    look::well (g, bar, 8.0f, t.groove);
    const auto inside = bar.reduced (3);
    const bool unclear = phase == Phase::waiting || (progress && progress->isUnclear());
    if (unclear)
    {
        const auto width = inside.getWidth() / 5;
        const auto where = 0.5 - 0.5 * std::cos (seconds() * 1.6);
        look::clay (g, inside.withWidth (width).translated (juce::roundToInt ((inside.getWidth() - width) * where), 0), 5.0f, t.accent, false, 0.3f);
    }
    else if (phase != Phase::gone)
        look::clay (g, inside.withWidth (juce::jmax (inside.getHeight(), juce::roundToInt (inside.getWidth() * shownShare))), 5.0f, phase == Phase::done ? look::mint : t.accent, false, 0.3f);

    if (phase == Phase::reading || phase == Phase::finishing)
    {
        g.setFont (look::font (12.0f));
        g.setColour (t.soft);
        g.drawFittedText ("It doesn't answer until it's done. That's normal, so leave it open.", r.removeFromBottom (17), juce::Justification::centredLeft, 1, 0.8f);
    }
}

void LoadingCard::mouseDown (const juce::MouseEvent& e)     { dragger.startDraggingComponent (this, e); }
void LoadingCard::mouseDrag (const juce::MouseEvent& e)     { dragger.dragComponent (this, e, nullptr); }

void LoadingCard::CloseButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto& t = look::theme();
    const auto r = getLocalBounds().toFloat().reduced (3);
    if (over || down)
    {
        g.setColour (t.hover);
        g.fillEllipse (r);
    }
    g.setColour (over ? t.text : t.soft);
    const auto c = r.reduced (7.5f);
    g.drawLine ({ c.getTopLeft(), c.getBottomRight() }, 1.8f);
    g.drawLine ({ c.getTopRight(), c.getBottomLeft() }, 1.8f);
}
