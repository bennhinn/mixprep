#pragma once
#include "Controls.h"
#include "ThemeSwitch.h"

/** A few pages with tabs next to them, such as the settings and the help. It covers everything else. */
class PageView : public juce::Component,
                 private juce::Timer
{
public:
    ~PageView() override;

    std::function<void()> onClose;
    std::function<void (bool dark)> onDark;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;
    bool keyPressed (const juce::KeyPress&) override;

protected:
    /** One of them, with everything under each other. It can be higher than the window. */
    class Page : public juce::Component
    {
    public:
        Page()                                              { setInterceptsMouseClicks (false, true); }

        /** Takes over what changed, also the colours of the app. */
        virtual void update()                               {}
        /** Gives everything its place, from the top down. */
        virtual void place() = 0;
        /** This page came in front of another one. */
        virtual void opened()                               {}
        /** The pages were opened. */
        virtual void begin()                                {}
        /** While it can be seen. False when that isn't needed any more. */
        virtual bool tick()                                 { return false; }

        void layOut (int width, int roomForIt);
        void paint (juce::Graphics&) override;

    protected:
        template <typename Kind, typename... Args>
        Kind& make (Args&&... args)
        {
            auto thing = std::make_unique<Kind> (std::forward<Args> (args)...);
            auto& made = *thing;
            made.setMouseClickGrabsKeyboardFocus (false);
            made.setPaintingIsUnclipped (true);
            addAndMakeVisible (made);
            things.push_back (std::move (thing));
            return made;
        }
        void remove (juce::Component&);

        juce::Rectangle<int> row (int height);
        void gap (int usual)                                { y += usual; }
        /** Between two parts, where there can be more of it. */
        void parting (int usual)                            { y += usual + extra; ++gaps; }
        /** How high the next row can be, with so much under it, before the page has to scroll. */
        int roomAbove (int under) const                     { return room - margin - under - y; }

        void title (const juce::String&, juce::Rectangle<int>);
        void heading (const juce::String&, juce::Rectangle<int>);
        void plain (const juce::String&, juce::Rectangle<int>, look::Tone = look::Tone::soft);
        /** As many lines as it needs, from the top of this area. Returns how high that is. */
        int paragraph (const juce::String&, juce::Rectangle<int>, float size, look::Tone, juce::Justification = juce::Justification::topLeft);
        void well (juce::Rectangle<int> area)               { wells.push_back (area); }

        static int widthOf (const juce::TextButton&);
        static int heightOf (const juce::String& paragraph, int width, float size);

    private:
        int height (int extraBetweenParts);

        static constexpr int margin = 16;           // for the shadows
        struct Words { juce::String text; juce::Rectangle<int> area; float size; look::Tone tone; };
        struct Paragraph { juce::TextLayout layout; juce::Rectangle<int> area; };
        std::vector<Words> words;
        std::vector<Paragraph> paragraphs;
        std::vector<juce::Rectangle<int>> wells;
        std::vector<std::unique_ptr<juce::Component>> things;
        int y = 0, room = 0, extra = 0, gaps = 0;
    };

    explicit PageView (const juce::String& title);

    /** The drawing is 24 x 24, as in an SVG path. */
    void addTab (const juce::String& name, const char* drawing, std::unique_ptr<Page>);
    /** One without a tab. That of the page that leads to it stays lit. */
    int addPage (std::unique_ptr<Page>, int tab);

    /** What the button at the top says. */
    void setBack (const juce::String&);
    /** It is on the screen again, on the page where it was. */
    void begin();
    void show (int page);
    int getCurrent() const                                  { return current; }
    void updatePage();
    void layOutPage();
    /** Asks the page every now and then, for as long as it wants that. */
    void watchPage()                                        { startTimerHz (20); }
    /** The Escape key. */
    virtual void goBack();

private:
    struct Tab final : juce::Button
    {
        Tab (const juce::String& name, const char* drawing);
        void paintButton (juce::Graphics&, bool over, bool down) override;
        juce::Path icon;
    };
    struct Entry { std::unique_ptr<Page> page; int tab; };

    void timerCallback() override;
    Page& currentPage() const                               { return *pages[(size_t) current].page; }

    juce::String back;
    juce::TextButton backButton;
    ThemeSwitch themeSwitch;
    std::vector<std::unique_ptr<Tab>> tabs;
    std::vector<Entry> pages;
    int current = 0;
    juce::Viewport viewport;

    look::Backdrop backdrop { *this };
    std::vector<juce::Rectangle<int>> glass;
    juce::Rectangle<int> header;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PageView)
};
