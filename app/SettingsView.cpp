#include "SettingsView.h"
#include <cmath>

using juce::Colour;
using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace
{
   #if JUCE_WINDOWS
    const char* const systemName = "Windows";
   #else
    const char* const systemName = "this computer";
   #endif

    /** The app's own colour, in a row to choose from. The first is the usual one. */
    constexpr struct { const char* name; const char* code; } appColours[] {
        { "The usual colours", "" }, { "Rose", "#f29db0" }, { "Sunset", "#f9ae6e" }, { "Spring", "#a9d374" }, { "Sea", "#5fb8d9" }, { "Pale", "#a9aecb" }, { "Grey", "#9f9f9f" } };

    const char* const groups[] { "Drums", "Percussion", "Bass", "Guitars", "Keys", "Synths", "Strings", "Brass & Winds", "Vocals", "FX" };

    std::optional<Colour> colourOf (const String& code)     { return code.isEmpty() ? std::nullopt : std::optional<Colour> (look::colourFrom (code)); }

    void focusRing (Graphics& g, Rectangle<float> area, float radius)
    {
        g.setColour (look::theme().text);
        g.drawRoundedRectangle (area.expanded (3.0f), radius + 3.0f, 2.0f);
    }

    /** The background as it is with other colours. It is drawn again only when something changes. */
    struct Preview
    {
        void draw (Graphics& g, Rectangle<int> area, const look::SoftLook& l)
        {
            const auto scale = juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
            if (picture.isNull() || size != area.withZeroOrigin() || ! juce::exactlyEqual (scale, drawnAt) || drawn.dark != l.dark || drawn.tint != l.tint)
            {
                picture = look::softShapes (l, area.getWidth(), area.getHeight(), scale);
                size = area.withZeroOrigin();
                drawnAt = scale;
                drawn = l;
            }
            g.setOpacity (1.0f);
            g.drawImage (picture, area.toFloat());
        }
        juce::Image picture;
        Rectangle<int> size;
        float drawnAt = 0;
        look::SoftLook drawn;
    };

    /** What the app looks like, as a small picture. */
    struct LookTile final : juce::Button
    {
        LookTile (const String& name, SettingsView::Look l) : Button (name), kind (l)     { setToggleable (true); }

        void paintButton (Graphics& g, bool over, bool down) override
        {
            const auto& t = look::theme();
            const bool on = getToggleState();
            const auto area = getLocalBounds().reduced (6);
            look::clay (g, area, 21.0f, on ? look::mint : over ? t.key.interpolatedWith (juce::Colours::white, t.dark ? 0.12f : 0.3f) : t.key, on || down, 0.8f);
            if (hasKeyboardFocus (false))
                focusRing (g, area.toFloat().reduced (3.0f), 18.0f);
            auto inside = area.reduced (12, 12);
            g.setFont (look::font (15.0f, true));
            g.setColour (on ? look::ink : t.text);
            g.drawFittedText (getName(), inside.removeFromBottom (20), juce::Justification::centred, 1, 0.8f);
            const auto screen = inside.withTrimmedBottom (7);

            Graphics::ScopedSaveState state (g);
            juce::Path shape;
            shape.addRoundedRectangle (screen.toFloat(), 13.0f);
            g.reduceClipRegion (shape);
            if (kind != SettingsView::Look::dark)
                half (g, screen, false);
            if (kind == SettingsView::Look::system)
            {
                juce::Path right;
                right.startNewSubPath ((float) screen.getX() + (float) screen.getWidth() * 0.62f, (float) screen.getY());
                right.lineTo (screen.getTopRight().toFloat());
                right.lineTo (screen.getBottomRight().toFloat());
                right.lineTo ((float) screen.getX() + (float) screen.getWidth() * 0.38f, (float) screen.getBottom());
                right.closeSubPath();
                g.reduceClipRegion (right);
            }
            if (kind != SettingsView::Look::light)
                half (g, screen, true);
        }

        void half (Graphics& g, Rectangle<int> screen, bool dark)
        {
            (dark ? darkOne : lightOne).draw (g, screen, { dark, tint });
            const auto card = screen.toFloat().withSizeKeepingCentre ((float) screen.getWidth() * 0.66f, (float) screen.getHeight() * 0.56f);
            const auto glass = dark ? Colour (0xb8322f60) : Colour (0xb8fbfaff);
            g.setColour (tint.has_value() ? glass.withHue (tint->getHue()).withMultipliedSaturation (juce::jmin (1.0f, 1.4f * tint->getSaturation())) : glass);
            g.fillRoundedRectangle (card, 10.0f);
            for (int i = 0; i < 2; ++i)
            {
                g.setColour (i == 0 ? look::coral : look::sun);
                g.fillRoundedRectangle (card.getX() + 12, card.getCentreY() - 11 + 14.0f * (float) i, (card.getWidth() - 24) * (i == 0 ? 0.85f : 0.6f), 8, 4);
            }
        }

        const SettingsView::Look kind;
        std::optional<Colour> tint;
        Preview lightOne, darkOne;
    };

    /** A ball with a piece of the background in it. */
    struct ColourBall final : juce::Button
    {
        ColourBall (const String& name, const String& c) : Button (name), code (c)      { setTooltip (name); setToggleable (true); }

        void paintButton (Graphics& g, bool over, bool down) override
        {
            const auto area = getLocalBounds().reduced (6);
            const auto radius = (float) area.getHeight() / 2;
            look::clay (g, area, radius, look::theme().key, down, 0.8f);
            {
                Graphics::ScopedSaveState state (g);
                juce::Path shape;
                shape.addEllipse (area.toFloat().reduced (over && ! down ? 1.0f : 2.5f));
                g.reduceClipRegion (shape);
                // The middle of it has the most colours.
                preview.draw (g, area.withSizeKeepingCentre (area.getWidth() * 2, area.getHeight() * 14 / 10), { look::theme().dark, colourOf (code) });
            }
            if (getToggleState() || hasKeyboardFocus (false))
            {
                g.setColour (look::theme().text);
                g.drawEllipse (area.toFloat().expanded (getToggleState() ? 2.5f : 3.5f), getToggleState() ? 3.5f : 1.5f);
            }
        }

        const String code;
        Preview preview;
    };

    /** A group, in its colour. */
    struct GroupChip final : juce::Button
    {
        explicit GroupChip (const String& name) : Button (name)     { setTooltip ("Choose a colour for " + name); }

        void paintButton (Graphics& g, bool over, bool down) override
        {
            const auto colour = look::groupColour (getName(), true);
            const auto area = getLocalBounds().reduced (6);
            look::clay (g, area, 16.0f, over && ! down ? colour.clay.interpolatedWith (juce::Colours::white, 0.2f) : colour.clay, down, 0.8f);
            g.setFont (look::font (15.0f, true));
            g.setColour (colour.ink);
            g.drawFittedText (getName(), area.reduced (6, 0).translated (0, down ? 1 : 0), juce::Justification::centred, 1, 0.75f);
            if (hasKeyboardFocus (false))
                focusRing (g, area.toFloat().reduced (3.0f), 13.0f);
        }
    };
}

//==============================================================================
/** One of the four, with everything under each other. It can be higher than the window. */
struct SettingsView::Page : juce::Component
{
    explicit Page (SettingsView& v) : view (v)          { setInterceptsMouseClicks (false, true); }

    /** Takes the values over. */
    virtual void update() = 0;
    /** Gives everything its place, from the top down. */
    virtual void place() = 0;
    /** The settings were opened. */
    virtual void begin()                                {}
    /** While it can be seen. False when that isn't needed any more. */
    virtual bool tick()                                 { return false; }

    void layOut (int width, int room)
    {
        setSize (width, juce::jmax (room, height (width, 0)));
        const auto spare = room - height (width, 0);
        // A larger window puts some of its room between the parts.
        height (width, spare > 0 && gaps > 0 ? juce::jmin (26, spare / gaps) : 0);
        repaint();
    }

    void paint (Graphics& g) override
    {
        for (auto& w : wells)
            look::well (g, w, 20.0f, look::theme().groove);
        for (auto& w : words)
        {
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
    }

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
    void remove (juce::Component& c)
    {
        things.erase (std::remove_if (things.begin(), things.end(), [&] (auto& t) { return t.get() == &c; }), things.end());
    }

    Rectangle<int> row (int h)                          { const Rectangle<int> r (margin, y, getWidth() - 2 * margin, h); y += h; return r; }
    void gap (int usual)                                { y += usual; }
    /** Between two parts, where there can be more of it. */
    void parting (int usual)                            { y += usual + extra; ++gaps; }

    void title (const String& text, Rectangle<int> area)                    { words.push_back ({ text, area, 21.0f, look::Tone::text }); }
    void heading (const String& text, Rectangle<int> area)                  { words.push_back ({ text, area, 17.0f, look::Tone::text }); }
    void plain (const String& text, Rectangle<int> area, look::Tone tone = look::Tone::soft)    { words.push_back ({ text, area, 15.0f, tone }); }
    void well (Rectangle<int> area)                     { wells.push_back (area); }

    static int widthOf (const juce::TextButton& b)      { return 40 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (look::font (15.0f, true), b.getButtonText())); }

    SettingsView& view;

private:
    int height (int width, int e)
    {
        juce::ignoreUnused (width);
        extra = e;
        gaps = 0;
        y = margin;
        words.clear();
        wells.clear();
        place();
        return y + margin;
    }

    static constexpr int margin = 16;           // for the shadows
    struct Words { String text; Rectangle<int> area; float size; look::Tone tone; };
    std::vector<Words> words;
    std::vector<Rectangle<int>> wells;
    std::vector<std::unique_ptr<juce::Component>> things;
    int y = 0, extra = 0, gaps = 0;
};

//==============================================================================
struct SettingsView::SoundPage final : Page
{
    explicit SoundPage (SettingsView& v) : Page (v), test (make<juce::TextButton> ("Play a test sound"))
    {
        test.setTooltip ("A few notes from the left, the right and both sides");
        test.onClick = [this]
        {
            problem = view.player.playTest();
            view.startTimerHz (20);
            view.layOutPage();
        };
        test.setExplicitFocusOrder (100);
    }

    void update() override
    {
        auto& output = view.player.getOutput();
        const auto names = output.getNames();
        const auto chosen = output.getChoice();
        const auto target = output.getTarget();
        const bool missing = output.isMissing();

        // The first one follows the system. One that isn't connected stays in the list while it is chosen.
        juce::StringArray wanted { String() };
        wanted.addArray (names);
        if (missing)
            wanted.add (chosen.name);
        if (wanted != shown)
        {
            // Whoever clicked one of these may still be on its way back from it.
            for (auto* c : choices)
                c->setVisible (false);
            juce::MessageManager::callAsync ([safe = SafePointer<Page> (this), old = std::exchange (choices, {})]
            {
                if (safe != nullptr)
                    for (auto* c : old)
                        static_cast<SoundPage*> (safe.getComponent())->remove (*c);
            });
            shown = wanted;
            infos.clear();
            for (auto& name : wanted)
            {
                auto& c = make<Choice> (name.isEmpty() ? "The same as " + String (systemName) : name);
                c.setExplicitFocusOrder ((int) choices.size() + 1);
                c.onClick = [this, name] { choose ({ name, 0 }); };
                choices.push_back (&c);
            }
            problem = {};
        }
        for (size_t i = 0; i < choices.size(); ++i)
        {
            const auto& name = shown[(int) i];
            choices[i]->setToggleState (name == chosen.name, juce::dontSendNotification);
            if (i == 0)
                choices[i]->setDetail (names.isEmpty() ? String ("No sound output was found") : names[0] + " right now. Changes along with " + systemName + ".");
            else if (! names.contains (name))
                choices[i]->setDetail ("Not connected now, so you hear " + (target.name.isEmpty() ? String ("nothing") : target.name));
            else if (const auto known = infos.find (name); known != infos.end())
                choices[i]->setDetail (known->second);
        }

        const auto numPairs = target.name.isEmpty() ? 0 : output.describe (target.name).channels / 2;
        if ((int) pairs.size() != (numPairs > 1 ? numPairs : 0))
        {
            for (auto* b : std::exchange (pairs, {}))
                remove (*b);
            for (int i = 0; numPairs > 1 && i < numPairs; ++i)
            {
                auto& b = make<juce::TextButton> (String (2 * i + 1) + " + " + String (2 * i + 2));
                b.setTitle ("Outputs " + b.getButtonText());
                b.setExplicitFocusOrder (50 + i);
                b.onClick = [this, i] { choose ({ view.player.getOutput().getChoice().name, i }); };
                pairs.push_back (&b);
            }
        }
        for (size_t i = 0; i < pairs.size(); ++i)
        {
            pairs[i]->setColour (juce::TextButton::buttonOnColourId, look::mint);
            pairs[i]->setColour (juce::TextButton::textColourOnId, look::ink);
            pairs[i]->setToggleState ((int) i == target.pair, juce::dontSendNotification);
        }
    }

    void begin() override
    {
        infos.clear();
        problem = {};
    }

    void choose (const SoundOutput::Choice& c)
    {
        problem = view.onOutput ? view.onOutput (c) : String();
        update();
        view.layOutPage();
    }

    bool tick() override
    {
        // What each of them can do takes a moment to ask, so it is one at a time.
        bool more = false;
        auto& output = view.player.getOutput();
        const auto names = output.getNames();
        for (size_t i = 1; i < choices.size() && ! more; ++i)
            if (const auto& name = shown[(int) i]; names.contains (name) && infos.count (name) == 0)
            {
                const auto info = output.describe (name);
                infos[name] = (info.channels == 0 ? String ("Can't be opened now") : info.channels == 1 ? String ("Mono") : info.channels == 2 ? String ("Stereo") : String (info.channels) + " outputs")
                              + (info.rate > 0 ? ", " + String (info.rate / 1000.0) + " kHz" : String());
                choices[i]->setDetail (infos[name]);
                more = true;
            }

        const auto part = view.player.getTestPart();
        test.setButtonText (part == Player::TestPart::none ? "Play a test sound" : part == Player::TestPart::left ? "Left" : part == Player::TestPart::right ? "Right" : "Both sides");
        return more || part != Player::TestPart::none;
    }

    void place() override
    {
        auto top = row (46);
        placeClay (test, top.removeFromRight (180));
        title ("Where do you listen?", top);
        gap (14);
        for (auto* c : choices)
        {
            placeClay (*c, row (66));
            gap (12);
        }
        if (! pairs.empty())
        {
            parting (10);
            auto line = row (46);
            const int each = 84, between = 10, columns = juce::jmax (1, (line.getWidth() * 62 / 100 + between) / (each + between));
            auto about = line;
            for (size_t i = 0; i < pairs.size(); ++i)
            {
                const auto column = (int) i % columns;
                if (i > 0 && column == 0)
                {
                    gap (10);
                    line = row (46);
                }
                const auto inRow = juce::jmin (columns, (int) pairs.size());
                placeClay (*pairs[i], { line.getRight() - (inRow - column) * (each + between) + between, line.getY(), each, 46 });
                if (i == 0)
                    about.setRight (pairs[0]->getX());
            }
            heading ("Outputs", about.removeFromTop (24));
            plain ("The pair your speakers are on", about);
        }
        parting (14);
        const auto note = row (56);
        well (note);
        plain (problem.isNotEmpty() ? problem + "." : String ("This is only for listening. It never changes your export."), note.reduced (20, 6),
               problem.isNotEmpty() ? look::Tone::warning : look::Tone::text);
    }

    juce::TextButton& test;
    std::vector<Choice*> choices;
    std::vector<juce::TextButton*> pairs;
    juce::StringArray shown;
    std::map<String, String> infos;
    String problem;
};

//==============================================================================
struct SettingsView::LookPage final : Page
{
    explicit LookPage (SettingsView& v) : Page (v)
    {
        for (const auto& [name, kind] : { std::pair { String ("Light"), Look::light }, { String ("Dark"), Look::dark }, { "Same as " + String (systemName), Look::system } })
        {
            auto& tile = make<LookTile> (name, kind);
            tile.onClick = [this, k = kind] { if (view.onLook) view.onLook (k); };
            tiles.push_back (&tile);
        }
        for (auto& c : appColours)
        {
            auto& ball = make<ColourBall> (c.name, c.code);
            ball.onClick = [this, &ball] { if (view.onAppColour) view.onAppColour (colourOf (ball.code)); };
            balls.push_back (&ball);
        }
        another.setTooltip ("Every colour there is");
        another.onClick = [this]
        {
            ColourPicker::Subject app { "Colour of the app", look::theme().accent, view.values.appColour.isEmpty(), [safe = SafePointer<SettingsView> (&view)] (std::optional<Colour> c, bool done)
            {
                // Everything is drawn again for this, so it waits until the mouse lets go.
                if (safe == nullptr || ! done)
                    return c.value_or (look::coral);
                if (safe->onAppColour)
                    safe->onAppColour (c);
                return look::theme().accent;
            } };
            ColourPicker::show (view, view.getLocalArea (this, another.getBounds().reduced (6)), { app });
        };
        for (auto* name : groups)
        {
            auto& chip = make<GroupChip> (name);
            chip.onClick = [this, &chip]
            {
                const String group (chip.getName());
                ColourPicker::Subject subject { group, look::groupColour (group, true).clay, view.values.groupColours.count (group) == 0, [safe = SafePointer<SettingsView> (&view), group] (std::optional<Colour> c, bool done)
                {
                    if (safe != nullptr && safe->onGroupColour)
                        safe->onGroupColour (group, c, done);
                    return look::groupColour (group, true).clay;
                } };
                ColourPicker::show (view, view.getLocalArea (this, chip.getBounds().reduced (6)), { subject });
            };
            chips.push_back (&chip);
        }
        usual.onClick = [this] { if (view.onUsualGroupColours) view.onUsualGroupColours(); };
        opening.onClick = [this] { if (view.onOpening) view.onOpening (opening.getToggleState()); };
    }

    void update() override
    {
        const auto& v = view.values;
        const auto tint = colourOf (v.appColour);
        for (auto* t : tiles)
        {
            t->tint = tint;
            t->setToggleState (t->kind == v.look, juce::dontSendNotification);
        }
        bool found = false;
        for (auto* b : balls)
        {
            b->setToggleState (colourOf (b->code) == tint, juce::dontSendNotification);
            found = found || b->getToggleState();
        }
        another.setColour (juce::TextButton::buttonOnColourId, look::mint);
        another.setColour (juce::TextButton::textColourOnId, look::ink);
        another.setToggleState (! found, juce::dontSendNotification);
        usual.setEnabled (! v.groupColours.empty());
        opening.setToggleState (v.opening, juce::dontSendNotification);
        opening.detail = systemWantsAnimations() ? String ("The drops that become the logo when MixPrep starts") : "Animations are off in " + String (systemName) + ", so it doesn't play";
        repaint();
    }

    void place() override
    {
        title ("Light or dark?", row (28));
        gap (12);
        auto line = row (132);
        for (auto* t : tiles)
        {
            placeClay (*t, line.removeFromLeft (168));
            line.removeFromLeft (18);
        }
        parting (22);
        heading ("Colour of the app", row (24));
        gap (12);
        line = row (48);
        for (auto* b : balls)
        {
            placeClay (*b, line.removeFromLeft (48));
            line.removeFromLeft (14);
        }
        line.removeFromLeft (2);
        placeClay (another, line.removeFromLeft (juce::jmin (line.getWidth(), widthOf (another))).withSizeKeepingCentre (juce::jmin (line.getWidth() + widthOf (another), widthOf (another)), 46));
        parting (22);
        line = row (44);
        placeClay (usual, line.removeFromRight (widthOf (usual)));
        heading ("Colour of each group, in every song", line);
        gap (12);
        for (int r = 0; r < 2; ++r)
        {
            line = row (46);
            for (int i = 0; i < 5; ++i)
            {
                placeClay (*chips[(size_t) (r * 5 + i)], line.removeFromLeft ((line.getWidth() - (4 - i) * 12) / (5 - i)));
                line.removeFromLeft (12);
            }
            gap (r == 0 ? 12 : 0);
        }
        parting (20);
        opening.setBounds (row (46));
    }

    std::vector<LookTile*> tiles;
    std::vector<ColourBall*> balls;
    std::vector<GroupChip*> chips;
    juce::TextButton& another { make<juce::TextButton> ("Another colour") };
    juce::TextButton& usual { make<juce::TextButton> ("Back to the usual colours") };
    Switch& opening { make<Switch> ("Opening animation") };
};

//==============================================================================
struct SettingsView::ExportPage final : Page
{
    explicit ExportPage (SettingsView& v) : Page (v)
    {
        for (auto& d : mixprep::daws())
        {
            auto& tile = make<DawTile> (view.icons, d);
            tile.setDescription (d.detail);
            tile.onClick = [this, &d] { if (view.onDaw) view.onDaw (d.id); };
            tiles.push_back (&tile);
        }
        nextTo.setDetail ("In a folder of their own, such as \"Night Drive - Mix Prep\"");
        nextTo.onClick = [this] { if (view.onExportNextToStems) view.onExportNextToStems(); };
        same.onClick = [this]
        {
            if (view.values.exportFolder == juce::File() && view.onChooseExportFolder)
                view.onChooseExportFolder();
        };
        change.setTooltip ("Choose another folder for all exports");
        change.onClick = [this] { if (view.onChooseExportFolder) view.onChooseExportFolder(); };
    }

    void update() override
    {
        const auto& v = view.values;
        for (auto* t : tiles)
            t->setToggleState (&mixprep::findDaw (v.daw) == &t->daw, juce::dontSendNotification);
        const bool chosen = v.exportFolder != juce::File();
        nextTo.setToggleState (! chosen, juce::dontSendNotification);
        same.setToggleState (chosen, juce::dontSendNotification);
        same.setDetail (! chosen ? String ("You choose which one. Every song gets a folder in it.")
                                 : v.exportFolderIsThere ? v.exportFolder.getFullPathName() : v.exportFolder.getFullPathName() + " isn't there now, so they go next to the stems");
        same.setTooltip (chosen ? v.exportFolder.getFullPathName() : String());
        change.setVisible (chosen);
        same.room = chosen ? 110 : 0;
        same.repaint();
    }

    void place() override
    {
        title ("Where do you usually mix?", row (28));
        gap (12);
        for (size_t i = 0; i < tiles.size();)
        {
            auto line = row (104);
            const auto width = (line.getWidth() - 4 * 14) / 5;
            for (int c = 0; c < 5 && i < tiles.size(); ++c)
            {
                placeClay (*tiles[i++], line.removeFromLeft (width));
                line.removeFromLeft (14);
            }
            gap (i < tiles.size() ? 14 : 10);
        }
        plain ("The export window starts with this one. When you pick another there, that one stays.", row (24));
        parting (22);
        title ("Where do exports go?", row (28));
        gap (12);
        placeClay (nextTo, row (66));
        gap (12);
        const auto last = row (66);
        placeClay (same, last);
        placeClay (change, last.withTrimmedLeft (last.getWidth() - 110).withSizeKeepingCentre (90, 40));
    }

    std::vector<DawTile*> tiles;
    Choice& nextTo { make<Choice> ("Next to the stems") };
    Choice& same { make<Choice> ("Always in the same folder") };
    juce::TextButton& change { make<juce::TextButton> ("Change") };
};

//==============================================================================
struct SettingsView::SongsPage final : Page
{
    explicit SongsPage (SettingsView& v) : Page (v)
    {
        last.detail = "Opens it when MixPrep starts, instead of the list";
        last.onClick = [this] { if (view.onLastSong) view.onLastSong (last.getToggleState()); };
        folder.onClick = [this] { if (view.onShowSongFolder) view.onShowSongFolder(); };
        clear.onClick = [this]
        {
            if (! std::exchange (asking, true))
                return view.layOutPage();
            asking = false;
            if (view.onClearSongs)
                view.onClearSongs();
        };
        keep.onClick = [this]
        {
            asking = false;
            view.layOutPage();
        };
    }

    void update() override
    {
        asking = false;
        last.setToggleState (view.values.lastSong, juce::dontSendNotification);
        clear.setEnabled (view.values.numSongs > 0);
    }

    void block (const String& name, const String& text, juce::TextButton& button, juce::TextButton* second = nullptr)
    {
        const auto area = row (86);
        well (area);
        auto inside = area.reduced (20, 0);
        for (auto* b : { &button, second })
            if (b != nullptr)
            {
                const auto width = juce::jmax (110, widthOf (*b));
                placeClay (*b, inside.removeFromRight (width).withSizeKeepingCentre (width, 46));
                inside.removeFromRight (12);
            }
        inside = inside.withSizeKeepingCentre (inside.getWidth(), 24 + 40);
        const bool oneLine = juce::GlyphArrangement::getStringWidth (look::font (15.0f), text) < (float) inside.getWidth();
        if (oneLine)
            inside = inside.withSizeKeepingCentre (inside.getWidth(), 24 + 22);
        heading (name, inside.removeFromTop (24));
        plain (text, inside, look::Tone::text);
    }

    void place() override
    {
        const auto n = view.values.numSongs;
        title ("Songs and folders", row (28));
        gap (18);
        last.setBounds (row (46));
        parting (20);
        block ("Your names and mixes", "They are kept apart from the stems, on this computer.", folder);
        gap (18);
        clear.setButtonText (asking ? "Clear it" : "Clear the list");
        keep.setVisible (asking);
        block ("The list of songs on Home", asking ? "Take " + (n == 1 ? String ("this song") : "all " + String (n) + " songs") + " off the list? Your mixes stay."
                                                   : n == 0 ? String ("There are no songs on it now.") : String ("Clearing it deletes no stems, exports or mixes."),
               asking ? keep : clear, asking ? &clear : nullptr);       // a double click keeps it
    }

    Switch& last { make<Switch> ("Go on with the last song") };
    juce::TextButton& folder { make<juce::TextButton> ("Open the folder") };
    juce::TextButton& clear { make<juce::TextButton> ("Clear the list") };
    juce::TextButton& keep { make<juce::TextButton> ("Keep it") };
    bool asking = false;
};

//==============================================================================
SettingsView::Tab::Tab (const String& name, const char* drawing) : Button (name), icon (juce::Drawable::parseSVGPath (drawing))
{
    setToggleable (true);
    setMouseClickGrabsKeyboardFocus (false);
    setPaintingIsUnclipped (true);
}

void SettingsView::Tab::paintButton (Graphics& g, bool over, bool down)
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
        focusRing (g, area.toFloat().reduced (3.0f), 15.0f);
}

//==============================================================================
SettingsView::SettingsView (DawIcons& i, Player& p) : icons (i), player (p)
{
    addAndMakeVisible (viewport);       // first, so the header and the tabs come before it with the Tab key only by their order
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (12);
    for (const auto& [name, drawing] : { std::pair { "Sound", "M4 9.5v5h3.6L13 19V5L7.6 9.5zM16.4 9a4.4 4.4 0 0 1 0 6M19 6.4a8 8 0 0 1 0 11.2" },
                                         { "Look", "M12 3.4c3.6 4 6 7 6 10.2a6 6 0 0 1-12 0c0-3.2 2.4-6.2 6-10.2zM9.4 14a2.7 2.7 0 0 0 2.6 2.7" },
                                         { "Export", "M12 15V4M7.8 8L12 3.8L16.2 8M5 13.6V19h14v-5.4" },
                                         { "Songs", "M3.6 7.2A1.8 1.8 0 0 1 5.4 5.4h4l2 2.4h7.2a1.8 1.8 0 0 1 1.8 1.8v7.2a1.8 1.8 0 0 1-1.8 1.8H5.4a1.8 1.8 0 0 1-1.8-1.8z" } })
    {
        tabs.push_back (std::make_unique<Tab> (name, drawing));
        tabs.back()->onClick = [this, n = (int) tabs.size() - 1] { show (n); };
        tabs.back()->setExplicitFocusOrder ((int) tabs.size());
        addAndMakeVisible (*tabs.back());
    }
    viewport.setExplicitFocusOrder (10);
    backButton.setExplicitFocusOrder (20);
    themeSwitch.setExplicitFocusOrder (21);
    pages.push_back (std::make_unique<SoundPage> (*this));
    pages.push_back (std::make_unique<LookPage> (*this));
    pages.push_back (std::make_unique<ExportPage> (*this));
    pages.push_back (std::make_unique<SongsPage> (*this));

    backButton.setMouseClickGrabsKeyboardFocus (false);
    backButton.setPaintingIsUnclipped (true);
    backButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (backButton);
    addAndMakeVisible (themeSwitch);
    themeSwitch.onClick = [this] { if (onLook) onLook (themeSwitch.getToggleState() ? Look::dark : Look::light); };

    setTitle ("Settings");
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    setOpaque (true);
}

SettingsView::~SettingsView()       { viewport.setViewedComponent (nullptr, false); }

void SettingsView::open (const Values& v)
{
    values = v;
    for (auto& p : pages)
        p->begin();
    show (current);
    if (isShowing())
        grabKeyboardFocus();
}

void SettingsView::setValues (const Values& v)
{
    values = v;
    themeSwitch.setToggleState (look::theme().dark, juce::dontSendNotification);
    pages[(size_t) current]->update();
    resized();
    repaint();
}

void SettingsView::outputsChanged()
{
    if (current != 0 || ! isVisible())
        return;
    pages[0]->update();
    layOutPage();
    startTimerHz (20);
}

void SettingsView::show (int page)
{
    current = page;
    for (int i = 0; i < (int) tabs.size(); ++i)
        tabs[(size_t) i]->setToggleState (i == page, juce::dontSendNotification);
    if (viewport.getViewedComponent() != pages[(size_t) page].get())
    {
        viewport.setViewedComponent (pages[(size_t) page].get(), false);
        viewport.setViewPosition (0, 0);
    }
    setValues (values);
    startTimerHz (20);
}

void SettingsView::timerCallback()
{
    if (! isVisible() || ! pages[(size_t) current]->tick())
        stopTimer();
}

void SettingsView::lookAndFeelChanged()     { backdrop.forget(); }

bool SettingsView::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
        backButton.triggerClick();
    else if (key == juce::KeyPress::pageDownKey || key == juce::KeyPress::pageUpKey)
        viewport.setViewPosition (0, viewport.getViewPositionY() + (key == juce::KeyPress::pageDownKey ? 1 : -1) * viewport.getViewHeight() * 3 / 4);
    else
    {
        stepWithin (*this, key);
        // What has the keyboard now can be further down.
        const auto& page = *pages[(size_t) current];
        if (const auto* c = getCurrentlyFocusedComponent(); c != nullptr && page.isParentOf (c))
        {
            const auto area = page.getLocalArea (c, c->getLocalBounds()).expanded (0, 10);
            const auto top = viewport.getViewPositionY(), room = viewport.getViewHeight();
            viewport.setViewPosition (0, juce::jmax (0, area.getY() < top ? area.getY() : area.getBottom() > top + room ? area.getBottom() - room : top));
        }
    }
    // Space goes on to the playback. The other keys are for what is behind this page.
    return ! (key == juce::KeyPress::spaceKey);
}

void SettingsView::layOutPage()
{
    auto& page = *pages[(size_t) current];
    const auto width = viewport.getWidth(), room = viewport.getHeight();
    page.layOut (width, room);
    if (page.getHeight() > room)
        page.layOut (width - viewport.getScrollBarThickness(), room);
}

void SettingsView::resized()
{
    // The header is where it is in the rest of the app.
    auto area = getLocalBounds().reduced (24, 20);
    header = area.removeFromTop (52);
    auto top = header;
    themeSwitch.setBounds (top.removeFromRight (58).withSizeKeepingCentre (58, 32));
    top.removeFromRight (18);
    backButton.setButtonText (values.back);
    const auto wanted = 44 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (look::font (15.0f, true), values.back));
    placeClay (backButton, top.removeFromRight (juce::jmin (wanted, top.getWidth() - 230)).withSizeKeepingCentre (juce::jmin (wanted, top.getWidth() - 230), 40));
    header.setRight (top.getRight() - 12);
    area.removeFromTop (16);

    glass.clear();
    auto left = area.removeFromLeft (getWidth() < 1140 ? 204 : 236);
    area.removeFromLeft (20);
    const int height = juce::jlimit (46, 60, (left.getHeight() - 36) / 4 - 12);
    auto nav = left.removeFromTop (36 + 4 * height + 3 * 12);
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

void SettingsView::paint (Graphics& g)
{
    backdrop.draw (g, glass);
    auto top = header;
    look::logo (g, top.removeFromLeft (52));
    top.removeFromLeft (16);
    g.setFont (look::font (32.0f, true));
    look::embossedText (g, "Settings", top, juce::Justification::centredLeft);
}
