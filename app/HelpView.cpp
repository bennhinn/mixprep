#include "HelpView.h"
#include "About.h"
#include "Pictures.h"
#include <cmath>

using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace
{
    const char* const madeBy = "bennhinn";
    const char* const issues = "https://github.com/bennhinn/mixprep/issues";

    /** Keys with a + between them go together. With a space, each of them does something. */
    struct Shortcut { const char* keys; const char* what; };
    struct ShortcutGroup { const char* name; std::vector<Shortcut> shortcuts; };

    const std::vector<ShortcutGroup>& shortcutGroups()
    {
        static const std::vector<ShortcutGroup> all {
            { "Listen", { { "Space", "Play and pause" },
                          { "M S", "Mute or solo" },
                          { "L", "Loop on or off" },
                          { "[ ]", "Loop from here, or up to here" },
                          { "Shift+Space", "Back to the start of the loop" },
                          { "R", "Mix or reference, in the mixer" } } },
            { "Everywhere", { { "F3", "Stems or mixer" },
                              { "Ctrl+E", "Export" },
                              { "Ctrl+Z", "Undo" },
                              { "Ctrl+Y", "Redo" },
                              { "Ctrl+O", "Open another folder" },
                              { "Ctrl+,", "Settings" },
                              { "F1", "Help" } } },
            { "Mixer", { { "left right", "The strip next to it" },
                         { "up down", "Move the fader by 1 dB" },
                         { "Shift+Drag", "Move it in small steps" },
                         { "Double-click", "Back to zero, or change a name" },
                         { "Drag", "A name to a bus, or an edge for its width" },
                         { "Ctrl+Wheel", "All strips wider or narrower" },
                         { "Ctrl+A", "Select every strip" } } },
            { "Stems", { { "F2", "Change the name" },
                         { "Drag", "Reorder, or change group" },
                         { "Ctrl+Click", "Select one more" },
                         { "Shift+Click", "Select all in between" },
                         { "Right-click", "Names, colours, groups and buses" },
                         { "left right", "Move a sound by one sample, in Align" },
                         { "Ctrl+Wheel", "Zoom, in Align" } } }
        };
        return all;
    }

    /** An arrow in a square of 16. */
    juce::Path arrow (const String& way)
    {
        juce::Path p;
        p.startNewSubPath (8.0f, 13.0f);
        p.lineTo (8.0f, 3.0f);
        p.startNewSubPath (3.8f, 7.2f);
        p.lineTo (8.0f, 3.0f);
        p.lineTo (12.2f, 7.2f);
        const auto turns = way == "right" ? 1 : way == "down" ? 2 : way == "left" ? 3 : 0;
        p.applyTransform (juce::AffineTransform::rotation ((float) turns * juce::MathConstants<float>::halfPi, 8.0f, 8.0f));
        return p;
    }
    bool isArrow (const String& key)        { return key == "left" || key == "right" || key == "up" || key == "down"; }

    /** Keys as they are on a keyboard, from the left. */
    void drawKeys (Graphics& g, const String& keys, Rectangle<int> area)
    {
        const auto& t = look::theme();
        const bool together = keys.containsChar ('+');
        const auto font = look::font (14.0f, true);
        bool first = true;
        for (auto& key : juce::StringArray::fromTokens (keys, together ? "+" : " ", {}))
        {
            if (! std::exchange (first, false))
            {
                const auto between = area.removeFromLeft (together ? 16 : 7);
                g.setFont (font);
                g.setColour (t.soft);
                if (together)
                    g.drawText ("+", between, juce::Justification::centred);
            }
            const auto width = isArrow (key) ? 34 : juce::jmax (34, 20 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, key)));
            const auto cap = area.removeFromLeft (width).withSizeKeepingCentre (width, 32);
            look::clay (g, cap, 10.0f, t.key, false, 0.6f);
            g.setColour (t.text);
            if (isArrow (key))
                g.strokePath (arrow (key), juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                              juce::AffineTransform::translation ((float) cap.getCentreX() - 8.0f, (float) cap.getCentreY() - 8.0f));
            else
            {
                g.setFont (font);
                g.drawText (key, cap, juce::Justification::centred);
            }
        }
    }

    constexpr int titleHeight = 46;         // with a button next to it

    void styleEditor (juce::TextEditor& e, float size)
    {
        e.setMultiLine (true);
        e.setReturnKeyStartsNewLine (true);
        e.setScrollbarsShown (true);
        e.setScrollBarThickness (12);
        e.setFont (look::font (size));
        e.setBorder ({ 12, 14, 12, 6 });
        e.setIndents (0, 0);
        e.setMouseClickGrabsKeyboardFocus (true);
        e.setPaintingIsUnclipped (false);
    }
}

//==============================================================================
struct HelpView::ShortcutsPage final : Page
{
    ShortcutsPage()
    {
        setTitle ("Shortcuts");
        String all;
        for (auto& group : shortcutGroups())
        {
            all << group.name << ". ";
            for (auto& s : group.shortcuts)
                all << (String (s.keys).containsChar ('+') ? String (s.keys).replace ("+", " and ") : String (s.keys).replace (" ", " or ")) << ": " << s.what << ". ";
        }
        setDescription (all);
    }

    void place() override
    {
        title ("Shortcuts", row (28));
        gap (16);
        rows.clear();
        const auto& groups = shortcutGroups();
        const int columns = getWidth() < 740 ? 1 : 2;
        // In a large window the rows get more room.
        size_t inAll = 0;
        for (size_t i = 0; i < groups.size(); i += (size_t) columns)
            inAll += mostRows (i, columns);
        const auto lines = (int) groups.size() / columns;
        const auto pitch = juce::jlimit (35, 46, (roomAbove (0) - (lines - 1) * between - lines * around) / (int) inAll);
        for (size_t i = 0; i < groups.size(); i += (size_t) columns)
        {
            if (i > 0)
                gap (between);
            auto line = row (around + pitch * (int) mostRows (i, columns));
            const auto width = (line.getWidth() - (columns - 1) * between) / columns;
            for (size_t j = i; j < i + (size_t) columns; ++j)
            {
                auto area = line.removeFromLeft (width);
                line.removeFromLeft (between);
                well (area);
                area.reduce (18, 16);
                heading (groups[j].name, area.removeFromTop (24));
                area.removeFromTop (6);
                for (auto& s : groups[j].shortcuts)
                {
                    auto r = area.removeFromTop (pitch);
                    rows.push_back ({ s.keys, r.removeFromLeft (156) });
                    plain (s.what, r.withTrimmedLeft (8), look::Tone::text);
                }
            }
        }
    }

    void paint (Graphics& g) override
    {
        Page::paint (g);
        for (auto& r : rows)
            if (g.clipRegionIntersects (r.area.expanded (8)))
                drawKeys (g, r.keys, r.area);
    }

    static size_t mostRows (size_t from, int columns)
    {
        size_t most = 0;
        for (size_t i = from; i < from + (size_t) columns; ++i)
            most = juce::jmax (most, shortcutGroups()[i].shortcuts.size());
        return most;
    }

    static constexpr int between = 18, around = 2 * 16 + 24 + 6;
    struct Keys { String keys; Rectangle<int> area; };
    std::vector<Keys> rows;
};

//==============================================================================
struct HelpView::StepsPage final : Page
{
    StepsPage()                         { setTitle ("How it works"); }

    void place() override
    {
        title ("How it works", row (28));
        gap (16);
        steps = row (juce::jlimit (3 * 128 + 2 * 16, 3 * 230, roomAbove (0)));
    }

    void paint (Graphics& g) override
    {
        Page::paint (g);
        pictures::steps (g, steps);
    }

    Rectangle<int> steps;
};

//==============================================================================
struct HelpView::AboutPage final : Page
{
    explicit AboutPage (HelpView& v) : view (v)
    {
        setTitle ("About");
        setDescription (version());
        report.setColour (juce::TextButton::buttonColourId, look::theme().accent);
        report.onClick = [this] { view.show (view.report); };
        news.onClick = [this] { view.show (view.news); };
        licences.onClick = [this] { view.show (view.licences); };
    }

    static String version()             { return "Version " MIXPREP_VERSION ", by " + String (madeBy); }

    void update() override
    {
        report.setColour (juce::TextButton::buttonColourId, look::theme().accent);
        report.setColour (juce::TextButton::textColourOffId, look::theme().accentInk);
    }

    void place() override
    {
        using juce::Justification;
        const String credits ("Made with JUCE and the font Nunito. The drawings of DAW logos are based on fontaudio by @fefanto (CC BY 4.0) and Simple Icons (CC0). The names and logos of DAWs belong to their owners.");
        const auto wide = widthOf (licences);
        const auto lines = heightOf (credits, row (0).getWidth() - 2 * 22 - wide - 18, 14.0f), foot = juce::jmax (78, lines + 32);
        // The logo and what is under it stand in the middle of the room above the last part.
        const auto spare = roomAbove (foot + 26) - 396;
        gap (juce::jlimit (0, 90, spare / 2));
        logo = row (96).withSizeKeepingCentre (96, 96);
        gap (14);
        name = row (48);
        gap (4);
        const auto line = [&] (const String& text, float size, look::Tone tone, int widest)
        {
            const auto area = row (0);
            gap (paragraph (text, area.withSizeKeepingCentre (juce::jmin (widest, area.getWidth()), 0), size, tone, Justification::centredTop));
        };
        line (version(), 17.0f, look::Tone::soft, 600);
        gap (18);
        line ("Turns a folder of stems into a song that is ready to mix. Your original files are never changed.", 18.0f, look::Tone::text, 470);
        gap (24);
        auto buttons = row (56);
        const auto first = widthOf (report) + 56, second = widthOf (news) + 56;
        buttons = buttons.withSizeKeepingCentre (juce::jmin (buttons.getWidth(), first + 14 + second), 56);
        placeClay (report, buttons.removeFromLeft (first));
        buttons.removeFromLeft (14);
        placeClay (news, buttons.removeFromLeft (second));
        gap (14);
        line ("A report says what went wrong. There is no audio in it, and you decide who gets it.", 15.0f, look::Tone::soft, 470);

        gap (juce::jmax (26, roomAbove (foot)));
        const auto box = row (foot);
        well (box);
        auto inside = box.reduced (22, 0);
        placeClay (licences, inside.removeFromRight (wide).withSizeKeepingCentre (wide, 46));
        inside.removeFromRight (18);
        paragraph (credits, inside.withSizeKeepingCentre (inside.getWidth(), lines), 14.0f, look::Tone::text);
    }

    void paint (Graphics& g) override
    {
        Page::paint (g);
        look::logo (g, logo);
        g.setFont (look::font (40.0f, true));
        look::embossedText (g, "MixPrep", name, juce::Justification::centred);
    }

    HelpView& view;
    juce::TextButton& report { make<juce::TextButton> ("Report a problem") };
    juce::TextButton& news { make<juce::TextButton> ("What's new") };
    juce::TextButton& licences { make<juce::TextButton> ("Licences") };
    Rectangle<int> logo, name;
};

//==============================================================================
/** Nothing leaves the app from here. People take the text along themselves. */
struct HelpView::ReportPage final : Page
{
    explicit ReportPage (HelpView& v) : view (v)
    {
        setTitle ("Report a problem");
        done.onClick = [this] { view.show (view.about); };
        styleEditor (text, 15.0f);
        text.setTitle ("The report");
        text.onEscapeKey = [this] { view.goBack(); };
        copy.setTooltip ("Then paste it where you want, with Ctrl+V");
        copy.onClick = [this]
        {
            juce::SystemClipboard::copyTextToClipboard (text.getText());
            say ("Copied. Paste it where you want, with Ctrl+V.");
        };
        web.setTooltip ("Copies the report and opens " + String (issues));
        web.onClick = [this]
        {
            juce::SystemClipboard::copyTextToClipboard (text.getText());
            const auto page = juce::URL (String (issues) + "/new").withParameter ("title", "Problem in MixPrep " MIXPREP_VERSION)
                                                                  .withParameter ("body", "(Click here and press Ctrl+V to paste your report.)");
            say (page.launchInDefaultBrowser() ? String ("Copied. Paste it into the page that opened, with Ctrl+V.")
                                               : "Copied, but no browser opened. The page is " + String (issues));
        };
    }

    void say (const String& what)
    {
        said = what;
        view.layOutPage();
    }

    void opened() override
    {
        say ({});
        text.grabKeyboardFocus();
    }

    void update() override
    {
        // What was typed stays, also after a look at something else. What is under it is as it is now, until someone changes that.
        if (const auto now = view.getFacts ? view.getFacts() : String(); text.isEmpty())
        {
            const String first ("What went wrong?\n");
            text.setText (first + "\n\nWhat did you do just before?\n\n\n" + now, false);
            text.setCaretPosition (first.length());
            facts = now;
        }
        else if (now != facts && text.getText().endsWith (facts))
        {
            const auto caret = text.getCaretPosition();
            text.setText (text.getText().dropLastCharacters (facts.length()) + now, false);
            text.setCaretPosition (caret);
            facts = now;
        }
        text.setColour (juce::TextEditor::textColourId, look::theme().text);
        text.applyColourToAllText (look::theme().text);
        text.setColour (juce::CaretComponent::caretColourId, look::theme().text);
    }

    void place() override
    {
        auto top = row (titleHeight);
        const auto wide = widthOf (done);
        placeClay (done, top.removeFromRight (wide).withSizeKeepingCentre (wide, 40));
        title ("Report a problem", top);
        gap (6);
        gap (paragraph ("Say what went wrong. Read the rest too: a message can name a song or a file, and you can delete anything.", row (0), 15.0f, look::Tone::text));
        gap (14);
        const auto box = row (juce::jmax (190, roomAbove (16 + 46 + 12 + 42)));
        well (box);
        text.setBounds (box.reduced (3));
        gap (16);
        auto buttons = row (46);
        placeClay (copy, buttons.removeFromLeft (widthOf (copy)));
        buttons.removeFromLeft (14);
        placeClay (web, buttons.removeFromLeft (widthOf (web)));
        gap (12);
        const auto line = row (42);
        paragraph (said.isNotEmpty() ? said : String ("Nothing is sent from here. On GitHub everyone can read it, and you need an account."), line, 15.0f, said.isNotEmpty() ? look::Tone::text : look::Tone::soft);
    }

    HelpView& view;
    juce::TextButton& done { make<juce::TextButton> ("Done") };
    juce::TextEditor& text { make<juce::TextEditor>() };
    juce::TextButton& copy { make<juce::TextButton> ("Copy the report") };
    juce::TextButton& web { make<juce::TextButton> ("Copy it and open GitHub") };
    String facts, said;
};

//==============================================================================
struct HelpView::NewsPage final : Page
{
    explicit NewsPage (HelpView& v) : view (v)
    {
        setTitle ("What's new");
        done.onClick = [this] { view.show (view.about); };
        String all;
        for (auto& r : releases)
            all << r.version << ". " << r.changes.joinIntoString (" ") << " ";
        setDescription (all);
    }

    void place() override
    {
        auto top = row (titleHeight);
        const auto wide = widthOf (done);
        placeClay (done, top.removeFromRight (wide).withSizeKeepingCentre (wide, 40));
        title ("What's new", top);
        gap (12);
        dots.clear();
        for (auto& r : releases)
        {
            const auto start = row (0);
            gap (16);
            heading (r.version, row (24).reduced (20, 0));
            for (auto& c : r.changes)
            {
                gap (6);
                const auto line = row (0).reduced (20, 0);
                dots.push_back ({ line.getX() + 3, line.getY() + 8 });
                gap (paragraph (c, line.withTrimmedLeft (20), 15.0f, look::Tone::text));
            }
            gap (16);
            well (start.withBottom (row (0).getY()));
            gap (14);
        }
    }

    void paint (Graphics& g) override
    {
        Page::paint (g);
        g.setColour (look::mint);
        for (auto& d : dots)
            g.fillEllipse ((float) d.x, (float) d.y, 7.0f, 7.0f);
    }

    HelpView& view;
    const std::vector<mixprep::Release> releases = mixprep::releases();
    juce::TextButton& done { make<juce::TextButton> ("Done") };
    std::vector<juce::Point<int>> dots;
};

//==============================================================================
struct HelpView::LicencesPage final : Page
{
    explicit LicencesPage (HelpView& v) : view (v)
    {
        setTitle ("Licences");
        done.onClick = [this] { view.show (view.about); };
        styleEditor (text, 14.0f);
        text.setReadOnly (true);
        text.setTitle ("The licences");
        text.onEscapeKey = [this] { view.goBack(); };
    }

    void opened() override              { text.grabKeyboardFocus(); }      // the arrow keys scroll

    void update() override
    {
        if (text.isEmpty())             // long, so only when someone wants to see it
            text.setText (mixprep::licences(), false);
        text.applyColourToAllText (look::theme().text);
    }

    void place() override
    {
        auto top = row (titleHeight);
        const auto wide = widthOf (done);
        placeClay (done, top.removeFromRight (wide).withSizeKeepingCentre (wide, 40));
        title ("Licences", top);
        gap (12);
        const auto box = row (juce::jmax (260, roomAbove (0)));
        well (box);
        text.setBounds (box.reduced (3));
    }

    HelpView& view;
    juce::TextButton& done { make<juce::TextButton> ("Done") };
    juce::TextEditor& text { make<juce::TextEditor>() };
};

//==============================================================================
HelpView::HelpView() : PageView ("Help")
{
    addTab ("Shortcuts", "M4.6 6h14.8A1.6 1.6 0 0 1 21 7.6v8.8a1.6 1.6 0 0 1-1.6 1.6H4.6A1.6 1.6 0 0 1 3 16.4V7.6A1.6 1.6 0 0 1 4.6 6zM8 14.4h8M7 10h.1M10.4 10h.1M13.8 10h.1M17 10h.1", std::make_unique<ShortcutsPage>());
    addTab ("How it works", "M5 6h.1M5 12h.1M5 18h.1M9.4 6H20M9.4 12H20M9.4 18H20", std::make_unique<StepsPage>());
    addTab ("About", "M12 3.6a8.4 8.4 0 1 0 0 16.8a8.4 8.4 0 0 0 0-16.8zM12 11.4v4.8M12 8v.1", std::make_unique<AboutPage> (*this));
    about = 2;
    report = addPage (std::make_unique<ReportPage> (*this), about);
    news = addPage (std::make_unique<NewsPage> (*this), about);
    licences = addPage (std::make_unique<LicencesPage> (*this), about);
}

void HelpView::open (const String& back)
{
    setBack (back);
    if (getCurrent() > about)
        show (about);
    begin();
}

void HelpView::goBack()
{
    if (getCurrent() > about)
        show (about);
    else
        PageView::goBack();
}
