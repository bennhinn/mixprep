#include "PageView.h"
#include <cmath>

using juce::Graphics;
using juce::Rectangle;
using juce::String;

//==============================================================================
void PageView::Page::layOut (int width, int roomForIt)
{
    room = roomForIt;
    setSize (width, juce::jmax (room, getHeight()));
    setSize (width, juce::jmax (room, height (0)));
    const auto spare = room - height (0);
    // A larger window puts some of its room between the parts.
    height (spare > 0 && gaps > 0 ? juce::jmin (26, spare / gaps) : 0);
    repaint();
}

int PageView::Page::height (int e)
{
    extra = e;
    gaps = 0;
    y = margin;
    words.clear();
    paragraphs.clear();
    wells.clear();
    place();
    return y + margin;
}

Rectangle<int> PageView::Page::row (int h)
{
    const Rectangle<int> r (margin, y, getWidth() - 2 * margin, h);
    y += h;
    return r;
}

void PageView::Page::title (const String& text, Rectangle<int> area)                    { words.push_back ({ text, area, 21.0f, look::Tone::text }); }
void PageView::Page::heading (const String& text, Rectangle<int> area)                  { words.push_back ({ text, area, 17.0f, look::Tone::text }); }
void PageView::Page::plain (const String& text, Rectangle<int> area, look::Tone tone)   { words.push_back ({ text, area, 15.0f, tone }); }

static juce::TextLayout makeLayout (const String& text, int width, float size, look::Tone tone, juce::Justification where)
{
    juce::AttributedString all (text);
    all.setFont (look::font (size));
    all.setColour (look::colourFor (tone));
    all.setJustification (where);
    juce::TextLayout layout;
    layout.createLayout (all, (float) width);
    return layout;
}

int PageView::Page::heightOf (const String& text, int width, float size)
{
    return (int) std::ceil (makeLayout (text, width, size, look::Tone::text, juce::Justification::topLeft).getHeight());
}

int PageView::Page::paragraph (const String& text, Rectangle<int> area, float size, look::Tone tone, juce::Justification where)
{
    auto layout = makeLayout (text, area.getWidth(), size, tone, where);
    const auto needed = (int) std::ceil (layout.getHeight());
    paragraphs.push_back ({ std::move (layout), area.withHeight (needed) });
    return needed;
}

int PageView::Page::widthOf (const juce::TextButton& b)
{
    return 40 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (look::font (15.0f, true), b.getButtonText()));
}

void PageView::Page::remove (juce::Component& c)
{
    things.erase (std::remove_if (things.begin(), things.end(), [&] (auto& t) { return t.get() == &c; }), things.end());
}

void PageView::Page::paint (Graphics& g)
{
    // Most of a long page can't be seen.
    const auto isSeen = [&] (Rectangle<int> area) { return g.clipRegionIntersects (area.expanded (4)); };
    for (auto& w : wells)
        if (isSeen (w))
            look::well (g, w, 20.0f, look::theme().groove);
    for (auto& w : words)
    {
        if (! isSeen (w.area))
            continue;
        g.setFont (look::font (w.size, w.size > 15.5f));
        const auto colour = look::colourFor (w.tone);
        if (w.size > 15.5f)
            look::embossedText (g, w.text, w.area, juce::Justification::centredLeft, colour, 0.75f, 1, 0.8f);
        else
        {
            g.setColour (colour);
            g.drawFittedText (w.text, w.area, juce::Justification::centredLeft, juce::jmax (1, w.area.getHeight() / 19), 0.85f);
        }
    }
    for (auto& p : paragraphs)
        if (isSeen (p.area))
            p.layout.draw (g, p.area.toFloat());
}

//==============================================================================
PageView::Tab::Tab (const String& name, const char* drawing) : Button (name), icon (juce::Drawable::parseSVGPath (drawing))
{
    setToggleable (true);
    setMouseClickGrabsKeyboardFocus (false);
    setPaintingIsUnclipped (true);
}

void PageView::Tab::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = look::theme();
    const bool on = getToggleState();
    const auto area = getLocalBounds().reduced (6);
    look::clay (g, area, 18.0f, on ? look::mint : over ? t.key.interpolatedWith (juce::Colours::white, t.dark ? 0.12f : 0.3f) : t.key, on || down, 0.8f);
    g.setColour (on ? look::ink : t.text);
    const auto place = area.withTrimmedLeft (18).removeFromLeft (24).withSizeKeepingCentre (24, 24);
    g.strokePath (icon, juce::PathStrokeType (2.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (place.getPosition().toFloat()));
    g.setFont (look::font (16.0f, true));
    g.drawFittedText (getName(), area.withTrimmedLeft (18 + 24 + 14), juce::Justification::centredLeft, 1, 0.8f);
    if (hasKeyboardFocus (false))
        ringAround (g, area.toFloat().reduced (3.0f), 15.0f);
}

//==============================================================================
PageView::PageView (const String& title)
{
    addAndMakeVisible (viewport);       // first, so the header and the tabs come before it with the Tab key only by their order
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (12);
    viewport.setExplicitFocusOrder (10);
    backButton.setExplicitFocusOrder (20);
    themeSwitch.setExplicitFocusOrder (21);

    backButton.setMouseClickGrabsKeyboardFocus (false);
    backButton.setPaintingIsUnclipped (true);
    backButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (backButton);
    addAndMakeVisible (themeSwitch);
    themeSwitch.onClick = [this] { if (onDark) onDark (themeSwitch.getToggleState()); };

    setTitle (title);
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    setOpaque (true);
}

PageView::~PageView()       { viewport.setViewedComponent (nullptr, false); }

void PageView::addTab (const String& name, const char* drawing, std::unique_ptr<Page> page)
{
    const auto tab = (int) tabs.size();
    const auto number = addPage (std::move (page), tab);
    tabs.push_back (std::make_unique<Tab> (name, drawing));
    tabs.back()->onClick = [this, number] { show (number); };
    tabs.back()->setExplicitFocusOrder (tab + 1);
    addAndMakeVisible (*tabs.back());
}

int PageView::addPage (std::unique_ptr<Page> page, int tab)
{
    pages.push_back ({ std::move (page), tab });
    return (int) pages.size() - 1;
}

void PageView::setBack (const String& text)     { back = text; }

void PageView::begin()
{
    for (auto& p : pages)
        p.page->begin();
    show (current);
    if (isShowing())
        grabKeyboardFocus();
}

void PageView::updatePage()
{
    themeSwitch.setToggleState (look::theme().dark, juce::dontSendNotification);
    currentPage().update();
    resized();
    repaint();
}

void PageView::show (int page)
{
    current = page;
    for (int i = 0; i < (int) tabs.size(); ++i)
        tabs[(size_t) i]->setToggleState (i == pages[(size_t) page].tab, juce::dontSendNotification);
    const bool another = viewport.getViewedComponent() != &currentPage();
    if (another)
    {
        viewport.setViewedComponent (&currentPage(), false);
        viewport.setViewPosition (0, 0);
    }
    updatePage();
    watchPage();
    if (another && isShowing())
    {
        if (! hasKeyboardFocus (true))      // it was in the page that went away
            grabKeyboardFocus();
        currentPage().opened();
    }
}

void PageView::timerCallback()
{
    if (! isVisible() || ! currentPage().tick())
        stopTimer();
}

void PageView::lookAndFeelChanged()     { backdrop.forget(); }

void PageView::goBack()                 { backButton.triggerClick(); }

bool PageView::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
        goBack();
    else if (key == juce::KeyPress::pageDownKey || key == juce::KeyPress::pageUpKey)
        viewport.setViewPosition (0, viewport.getViewPositionY() + (key == juce::KeyPress::pageDownKey ? 1 : -1) * viewport.getViewHeight() * 3 / 4);
    else
    {
        stepWithin (*this, key);
        // What has the keyboard now can be further down.
        const auto& page = currentPage();
        if (const auto* c = getCurrentlyFocusedComponent(); c != nullptr && page.isParentOf (c))
        {
            const auto area = page.getLocalArea (c, c->getLocalBounds()).expanded (0, 10);
            const auto top = viewport.getViewPositionY(), room = viewport.getViewHeight();
            viewport.setViewPosition (0, juce::jmax (0, area.getY() < top ? area.getY() : area.getBottom() > top + room ? area.getBottom() - room : top));
        }
    }
    // Space goes on to the playback, F1 to the help. The other keys are for what is behind this page.
    return ! (key == juce::KeyPress::spaceKey || key == juce::KeyPress::F1Key);
}

void PageView::layOutPage()
{
    auto& page = currentPage();
    const auto width = viewport.getWidth(), room = viewport.getHeight();
    page.layOut (width, room);
    if (page.getHeight() > room)
        page.layOut (width - viewport.getScrollBarThickness(), room);
}

void PageView::resized()
{
    // The header is where it is in the rest of the app.
    auto area = getLocalBounds().reduced (24, 20);
    header = area.removeFromTop (52);
    auto top = header;
    themeSwitch.setBounds (top.removeFromRight (58).withSizeKeepingCentre (58, 32));
    top.removeFromRight (18);
    backButton.setButtonText (back);
    const auto wanted = 44 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (look::font (15.0f, true), back));
    placeClay (backButton, top.removeFromRight (juce::jmin (wanted, top.getWidth() - 230)).withSizeKeepingCentre (juce::jmin (wanted, top.getWidth() - 230), 40));
    header.setRight (top.getRight() - 12);
    area.removeFromTop (16);

    glass.clear();
    const auto num = (int) tabs.size();
    auto left = area.removeFromLeft (getWidth() < 1140 ? 204 : 236);
    area.removeFromLeft (20);
    const int height = juce::jlimit (46, 60, (left.getHeight() - 36) / num - 12);
    auto nav = left.removeFromTop (36 + num * height + (num - 1) * 12);
    glass.push_back (nav);
    glass.push_back (area);
    nav = nav.reduced (16, 18);
    for (auto& t : tabs)
    {
        t->setBounds (nav.removeFromTop (height).expanded (6));
        nav.removeFromTop (12);
    }
    viewport.setBounds (area.reduced (10, 10));
    layOutPage();
}

void PageView::paint (Graphics& g)
{
    backdrop.draw (g, glass);
    auto top = header;
    look::logo (g, top.removeFromLeft (52));
    top.removeFromLeft (16);
    g.setFont (look::font (32.0f, true));
    look::embossedText (g, getTitle(), top, juce::Justification::centredLeft);
}
