#include "ExportView.h"

using namespace mixprep;
using juce::File;
using juce::Graphics;
using juce::Rectangle;
using juce::String;

namespace
{
    String count (int n, const String& thing)       { return String (n) + " " + thing + (n == 1 ? "" : "s"); }

    /** Between the smallest window and one with enough room. */
    int between (float room, int smallest, int usual) { return juce::roundToInt (juce::jmap (room, (float) smallest, (float) usual)); }

    /** A sheet of paper with what is in the file on it. */
    void drawPaper (Graphics& g, Rectangle<int> area, int kind)
    {
        const auto r = area.toFloat();
        const auto unit = r.getHeight() / 44.0f;
        look::clay (g, area, 9.0f * unit, look::cream, false, 0.5f);
        const juce::Colour colours[] { look::coral, look::sun, look::mint };
        const auto bar = [&] (float x, float y, float w, float h, juce::Colour c)
        {
            g.setColour (c);
            g.fillRoundedRectangle (r.getX() + x * unit, r.getY() + y * unit, w * unit, h * unit, juce::jmin (w, h) * unit / 2);
        };
        const auto width = r.getWidth() / unit - 14;
        if (kind == 0)              // clips on tracks
            for (int i = 0; i < 3; ++i)
                bar (7, 8 + 10.0f * (float) i, width * (i == 1 ? 0.66f : i == 2 ? 0.85f : 1.0f), 7, colours[i]);
        else if (kind == 1)         // a wave
            for (int i = 0; i < 6; ++i)
            {
                static const float heights[] { 9, 20, 28, 14, 23, 8 };
                bar (7 + (width - 3.4f) * (float) i / 5.0f, 22 - heights[i] / 2, 3.4f, heights[i], colours[i / 2]);
            }
        else                        // lines of text
            for (int i = 0; i < 4; ++i)
                bar (7, 9 + 7.6f * (float) i, width * (i == 3 ? 0.6f : 1.0f), 3.4f, i == 0 ? look::coral : look::ink.withAlpha (0.45f));
    }

    void focusRing (Graphics& g, Rectangle<int> area, float radius)
    {
        g.setColour (look::theme().text);
        g.drawRoundedRectangle (area.toFloat().reduced (1.0f), radius, 2.0f);
    }
}

bool ExportView::Song::operator== (const Song& o) const
{
    return name == o.name && fakeStereo == o.fakeStereo && folder == o.folder && replaces == o.replaces
           && std::equal (stems.begin(), stems.end(), o.stems.begin(), o.stems.end(), [] (auto& a, auto& b) { return a.colour == b.colour && juce::exactlyEqual (a.seconds, b.seconds); });
}

//==============================================================================
void ExportView::DawTile::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = look::theme();
    const bool on = getToggleState();
    const auto area = getLocalBounds().reduced (6);         // the rest is for its shadow
    const auto clay = on ? look::mint : over ? t.key.interpolatedWith (juce::Colours::white, t.dark ? 0.12f : 0.3f) : t.key;
    look::clay (g, area, 20.0f, clay, on || down, 0.8f);

    const bool detailed = juce::CharPointer_UTF8 (daw.detail).isEmpty() == false;
    const auto lines = detailed ? 34 : 19;
    auto inside = area.reduced (4, 0).withSizeKeepingCentre (area.getWidth() - 8, juce::jmin (area.getHeight() - 8, 50 + 5 + lines));
    const auto chip = inside.removeFromTop (inside.getHeight() - lines - 4);
    icons.drawChip (g, chip.withSizeKeepingCentre (juce::roundToInt ((float) chip.getHeight() * 1.2f), chip.getHeight()), daw.id);
    inside.removeFromTop (4);
    g.setColour (on ? look::ink : t.text);
    g.setFont (look::font (14.0f, true));
    g.drawFittedText (daw.name, inside.removeFromTop (18), juce::Justification::centred, 1, 0.8f);
    if (detailed)
    {
        g.setFont (look::font (12.0f));
        g.setColour (on ? look::ink.withAlpha (0.85f) : t.soft);
        g.drawFittedText (daw.detail, inside, juce::Justification::centredTop, 1, 0.8f);
    }
    if (hasKeyboardFocus (false))
        focusRing (g, area, 19.0f);
}

void ExportView::Switch::paintButton (Graphics& g, bool, bool)
{
    auto area = getLocalBounds();
    const auto track = area.removeFromLeft (52).withSizeKeepingCentre (52, 28);
    const bool on = getToggleState();
    Graphics::ScopedSaveState state (g);
    if (! isEnabled())
        g.beginTransparencyLayer (0.5f);
    look::well (g, track, 14.0f, on ? look::mint : look::theme().off);
    look::clay (g, Rectangle<int> (22, 22).withPosition (on ? track.getRight() - 25 : track.getX() + 3, track.getY() + 3), 11.0f, look::cream, false, 0.4f);
    area.removeFromLeft (14);
    area = area.withSizeKeepingCentre (area.getWidth(), juce::jmin (area.getHeight(), 40));
    g.setColour (look::theme().text);
    g.setFont (look::font (15.0f, true));
    g.drawFittedText (getName(), area.removeFromTop (area.getHeight() / 2), juce::Justification::centredLeft, 1, 0.8f);
    g.setColour (look::theme().soft);
    g.setFont (look::font (13.0f));
    g.drawFittedText (detail, area, juce::Justification::centredLeft, 1, 0.8f);
    if (! isEnabled())
        g.endTransparencyLayer();
    if (hasKeyboardFocus (false))
        focusRing (g, track, 13.0f);
}

//==============================================================================
ExportView::Piece::Piece (ExportView& o, bool isLarge) : owner (o), large (isLarge)
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setPaintingIsUnclipped (true);
    setTooltip ("Hold the mouse button and drag this out of the window");
}

void ExportView::Piece::set (Kind k, const String& newName, const String& newDetail, const juce::StringArray& newPaths)
{
    kind = k;
    name = newName;
    detail = newDetail;
    paths = newPaths;
    setTitle (name);
    setDescription (detail + ". To drag into another program. The same files are in the export folder.");
    repaint();
}

void ExportView::Piece::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isLeftButtonDown() && e.mouseWasDraggedSinceMouseDown())
        owner.drag (paths, *this);
}

void ExportView::Piece::paint (Graphics& g)
{
    const auto& t = look::theme();
    const bool over = isMouseOver();
    const auto paper = kind == Kind::mix ? 1 : kind == Kind::sheet ? 2 : 0;
    if (! large)
    {
        auto area = getLocalBounds().reduced (6);
        look::clay (g, area, 18.0f, over ? t.key.interpolatedWith (juce::Colours::white, t.dark ? 0.12f : 0.3f) : t.key, false, 0.8f);
        area = area.reduced (14, 0);
        const auto size = juce::jmin (40, area.getHeight() - 14);
        drawPaper (g, area.removeFromLeft (juce::roundToInt ((float) size * 0.86f)).withSizeKeepingCentre (juce::roundToInt ((float) size * 0.86f), size), paper);
        area.removeFromLeft (14);
        area = area.withSizeKeepingCentre (area.getWidth(), 38);
        g.setColour (t.text);
        g.setFont (look::font (16.0f, true));
        g.drawFittedText (name, area.removeFromTop (20), juce::Justification::centredLeft, 1, 0.75f);
        g.setColour (t.soft);
        g.setFont (look::font (13.0f));
        g.drawFittedText (detail, area, juce::Justification::centredLeft, 1, 0.8f);
        return;
    }

    auto area = getLocalBounds().reduced (18);
    look::clay (g, area, 28.0f, over ? t.accent.interpolatedWith (juce::Colours::white, 0.16f) : t.accent, false, over ? 2.0f : 1.6f);
    area = area.reduced (18, 0).withSizeKeepingCentre (area.getWidth() - 36, juce::jmin (area.getHeight() - 28, 200));
    const auto size = juce::jlimit (44, 76, area.getHeight() - 116);
    drawPaper (g, area.removeFromTop (size).withSizeKeepingCentre (juce::roundToInt ((float) size * 0.86f), size), paper);
    area.removeFromTop (12);
    // Dots, as on things that can be held.
    const auto grip = area.removeFromBottom (32).toFloat();
    g.setColour (t.accentInk.withAlpha (0.55f));
    for (int i = 0; i < 6; ++i)
        g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre ({ grip.getCentreX() + 12.0f * (float) (i % 3 - 1), grip.getBottom() - (i < 3 ? 13.0f : 3.0f) }));
    g.setFont (look::font (14.0f));
    g.setColour (t.accentInk);
    g.drawFittedText (detail, area.removeFromBottom (20), juce::Justification::centred, 1, 0.8f);
    g.setFont (look::font (20.0f, true));
    look::embossedText (g, name, area, juce::Justification::centred, t.accentInk, 0.4f, 2, 0.7f);
}

//==============================================================================
ExportView::ExportView (DawIcons& i, Options o, double& progress) : icons (i), options (std::move (o)), progressBar (progress)
{
    if (options.daw.isEmpty())
        options.daw = daws().front().id;
    options.daw = daw().id;
    for (auto& d : daws())
    {
        auto tile = std::make_unique<DawTile> (icons, d);
        tile->setClickingTogglesState (true);
        tile->setRadioGroupId (1);
        tile->setDescription (d.detail);
        tile->setToggleState (options.daw == d.id, juce::dontSendNotification);
        tile->onClick = [this, &d] { choose (d.id); };
        addAndMakeVisible (*tile);
        tiles.push_back (std::move (tile));
    }
    for (auto* b : { &checkButton, &backButton, &folderButton, &lastButton, &exportButton, &stopButton, &showButton, &openButton })
        addChildComponent (b);
    backButton.setVisible (true);
    for (auto* b : { &cleanButton, &printButton })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (2);
        b->onClick = [this]
        {
            if (std::exchange (options.printMix, printButton.getToggleState()) != options.printMix)
                changed();
        };
        addChildComponent (b);
    }
    (options.printMix ? printButton : cleanButton).setToggleState (true, juce::dontSendNotification);
    const auto addSwitch = [this] (Switch& s, bool& value)
    {
        s.setToggleState (value, juce::dontSendNotification);
        s.onClick = [this, &s, &value]
        {
            value = s.getToggleState();
            changed();
        };
        addChildComponent (s);
    };
    addSwitch (rough, options.roughMix);
    addSwitch (sheet, options.mixSheet);
    addSwitch (mono, options.mono);
    addSwitch (silence, options.silence);
    rough.detail = "One stereo file, to compare with";
    sheet.detail = "Faders, pan and notes for later";
    silence.detail = "Hiss and hum in the gaps";
    rough.setTooltip ("Your mix as it is now, as \"Rough mix.wav\"");
    sheet.setTooltip ("Where every fader, pan and mute is, and what the final check noted for later, as \"Mix sheet.txt\"");
    mono.setTooltip ("Only for stereo files whose two sides are the same.\nSome DAWs play a mono file in the centre a little quieter.");
    silence.setTooltip ("Silences hiss or hum in gaps of 1 second or more. Nothing moves, and it skips a file when it isn't sure.");
    cleanButton.setTooltip ("Trims, polarity and width are in the audio. Faders, pan and mutes aren't.");
    printButton.setTooltip ("Faders, pan, buses and Main are in the audio too. Muted stems go into a folder of their own, without the mix.");

    checkButton.setTooltip ("Opens the final check");
    folderButton.setTooltip ("Choose where to put the export folder");
    lastButton.setTooltip ("Shows the files of the last export again, to drag them");
    showButton.setTooltip ("Opens the export folder");
    const auto on = [this] (juce::Button& b, std::function<void()> ExportView::* what)
    {
        b.onClick = [this, what]
        {
            if (this->*what)
                (this->*what)();
        };
    };
    on (checkButton, &ExportView::onFinalCheck);
    on (folderButton, &ExportView::onChangeFolder);
    on (exportButton, &ExportView::onExport);
    on (stopButton, &ExportView::onStop);
    on (showButton, &ExportView::onOpenFolder);
    on (openButton, &ExportView::onOpenInDaw);
    lastButton.onClick = [this] { goTo (true); };
    backButton.onClick = [this]
    {
        if (done)
            goTo (false);
        else if (onClose)
            onClose();
    };

    folderName.setFont (look::font (16.0f, true));
    folderName.setBorderSize ({});
    folderName.setMinimumHorizontalScale (0.75f);
    addChildComponent (folderName);
    progressBar.setPercentageDisplay (false);
    addChildComponent (progressBar);
    addChildComponent (main);
    for (auto* c : getChildren())
    {
        c->setMouseClickGrabsKeyboardFocus (false);
        if (auto* b = dynamic_cast<juce::Button*> (c))
            b->setPaintingIsUnclipped (true);       // shadows fade out beyond it
    }
    setTitle ("Export");
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    setOpaque (true);
    lookAndFeelChanged();
}

void ExportView::lookAndFeelChanged()
{
    const auto& t = look::theme();
    for (auto* b : { &exportButton, &openButton })
    {
        b->setColour (juce::TextButton::buttonColourId, t.accent);
        b->setColour (juce::TextButton::textColourOffId, t.accentInk);
    }
    for (auto* b : { &cleanButton, &printButton })
    {
        b->setColour (juce::TextButton::buttonOnColourId, look::mint);
        b->setColour (juce::TextButton::textColourOnId, look::ink);
    }
    backdrop.forget();
    update();
}

//==============================================================================
void ExportView::open (const Song& s)
{
    message = {};
    setSong (s);
    goTo (false);
}

void ExportView::setSong (const Song& s)
{
    if (song == s && folderName.getText().isNotEmpty())
        return;
    song = s;
    update();
}

void ExportView::setFinalCheck (std::optional<int> points, double progress)
{
    readyToMix = points.has_value() && *points == 0;
    const auto text = ! points.has_value() ? "Final check: " + String (juce::roundToInt (progress * 100.0)) + "%"
                                           : readyToMix ? String ("Final check: ready") : "Final check: " + count (*points, "thing");
    const auto clay = ! points.has_value() ? look::theme().key : readyToMix ? look::mint : look::sun;
    if (checkButton.getButtonText() == text && checkButton.findColour (juce::TextButton::buttonColourId) == clay)
        return;
    checkButton.setColour (juce::TextButton::buttonColourId, clay);
    checkButton.setColour (juce::TextButton::textColourOffId, points.has_value() ? look::ink : look::theme().text);
    checkButton.setButtonText (text);
}

void ExportView::setWorking (bool w)
{
    if (std::exchange (working, w) == w)
        return;
    if (working)
        done = false;
    update();
}

void ExportView::setMessage (const String& text, look::Tone tone)
{
    message = text;
    messageTone = tone;
    repaint (footerWords);
}

void ExportView::show (const Result& r)
{
    result = r;
    message = {};
    goTo (true);
}

void ExportView::forgetResult()
{
    result.reset();
    done = false;
    update();
}

void ExportView::tell (const String& text, look::Tone tone)
{
    if (! result)
        return;
    result->text = text;
    result->tone = tone;
    repaint (footerWords);
}

void ExportView::goTo (bool resultPage)
{
    done = resultPage && result.has_value();
    update();
    if (isShowing())
        grabKeyboardFocus();
}

void ExportView::setDaw (const String& id)
{
    options.daw = findDaw (id).id;
    update();
}

void ExportView::choose (const String& id)
{
    if (options.daw == id)
        return;
    options.daw = id;
    changed();
}

void ExportView::changed()
{
    message = {};
    update();
    if (onOptions)
        onOptions();
}

void ExportView::drag (const juce::StringArray& paths, juce::Component& from)
{
    if (draggingOut)
        return;
    juce::StringArray there;
    for (auto& p : paths)
        if (File (p).exists())
            there.add (p);
    if (there.isEmpty())
    {
        tell ("These files aren't there any more. Export them again.", look::Tone::error);
        return;
    }
    draggingOut = juce::DragAndDropContainer::performExternalDragDropOfFiles (there, false, &from, [safe = SafePointer<ExportView> (this)]
    {
        if (safe != nullptr)
            safe->draggingOut = false;
    });
}

bool ExportView::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey && ! working)
        backButton.triggerClick();
    else if (key.isKeyCode (juce::KeyPress::tabKey))
    {
        // It never goes to what is behind this window.
        if (const auto all = createKeyboardFocusTraverser()->getAllComponents (this); ! all.empty())
        {
            const auto num = (int) all.size(), now = (int) (std::find (all.begin(), all.end(), getCurrentlyFocusedComponent()) - all.begin());
            const bool back = key.getModifiers().isShiftDown();
            all[(size_t) (now == num ? (back ? num - 1 : 0) : (now + (back ? num - 1 : 1)) % num)]->grabKeyboardFocus();
        }
    }
    // Space goes on to the playback. The other keys are for what is behind this window.
    return ! (key == juce::KeyPress::spaceKey);
}

//==============================================================================
std::vector<ExportView::Row> ExportView::rows() const
{
    using State = Row::State;
    const auto& d = daw();
    const bool print = options.printMix;
    const String byHand = options.mixSheet ? String ("On the mix sheet, to set by hand") : "You set them by hand in " + d.inText();
    if (d.takesSong())
        return { { State::yes, "Names, starts, lengths", "Exactly as they are now" },
                 { State::yes, "Trims, polarity, width", "In the audio, so your plug-ins get the right level" },
                 { State::yes, "Folders and colours", "As folder tracks" },
                 { State::yes, "Group buses", "Every folder plays through its own bus" },
                 { State::yes, "Faders, pan, mutes", "Where your mixer has them now" } };
    return { { State::yes, "Names, starts, lengths", "Exactly as they are now" },
             { print ? State::partly : State::yes, "Trims, polarity, width", print ? "In the audio, but so are the faders" : "In the audio, so your plug-ins get the right level" },
             { State::partly, "Folders", "On your drive, but not as tracks in the song" },
             { State::no, "Group buses", "You make those in " + d.inText() },
             { print ? State::yes : State::no, "Faders, pan, mutes", print ? String ("In the audio, so you hear your mix right away") : byHand } };
}

String ExportView::choiceText() const
{
    const auto& d = daw();
    if (d.gets == Daw::Gets::dawproject)
        return String ("One file with everything in it, audio included. ") + (d.opensSong ? "When it's done, drag it into " + d.inText() + "." : "When it's done, import it in " + d.inText() + ".");
    if (d.gets == Daw::Gets::reaperFile)
        return "It plays the stems in the export folder, so keep them together. When it's done, drag it into " + d.inText() + ".";
    return options.printMix ? "All faders stay at 0, but the level into your plug-ins changes."
                            : String ("Best for plug-ins. You set the faders") + (options.mixSheet ? " with the mix sheet." : " by hand.");
}

/** Everything that depends on the choices and the song. */
void ExportView::update()
{
    const auto& d = daw();
    for (auto& t : tiles)
    {
        t->setVisible (! done);
        t->setEnabled (! working);
        t->setToggleState (options.daw == t->daw.id, juce::dontSendNotification);
    }
    for (auto* b : { &cleanButton, &printButton })
        b->setVisible (! done && ! d.takesSong());
    for (auto* s : { &rough, &sheet, &mono, &silence })
        s->setVisible (! done);
    mono.detail = song.fakeStereo > 0 ? count (song.fakeStereo, "stem") + (song.fakeStereo == 1 ? " has" : " have") + " two equal sides" : String ("Not needed for these stems");
    for (auto* c : std::initializer_list<juce::Component*> { &cleanButton, &printButton, &rough, &sheet, &mono, &silence, &backButton, &checkButton })
        c->setEnabled (! working);

    checkButton.setVisible (! done);
    folderName.setVisible (! done && ! working);
    folderName.setText (song.folder.getFileName(), juce::dontSendNotification);
    folderName.setTooltip (song.folder.getFullPathName());
    folderButton.setVisible (! done && ! working);
    lastButton.setVisible (! done && ! working && result.has_value());
    exportButton.setVisible (! done && ! working);
    exportButton.setButtonText (d.isOther() ? String ("Export stems") : "Export for " + d.inText());
    exportButton.setEnabled (! song.stems.empty());
    stopButton.setVisible (! done && working);
    progressBar.setVisible (! done && working);

    showButton.setVisible (done);
    openButton.setVisible (done && result->songFile != File());
    openButton.setButtonText (shownDaw().opensSong ? "Open in " + shownDaw().inText() : "Show the file");
    main.setVisible (done);
    pieces.clear();
    if (done)
    {
        using Kind = Piece::Kind;
        const auto& r = *result;
        const auto stems = r.stems.size() == 1 ? String ("1 stem") : "All " + String (r.stems.size()) + " stems";
        const auto add = [this] (Kind kind, const String& name, const String& detail, const juce::StringArray& paths)
        {
            auto piece = std::make_unique<Piece> (*this, false);
            piece->set (kind, name, detail, paths);
            piece->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (*piece);
            pieces.push_back (std::move (piece));
        };
        const bool wholeFolder = String (shownDaw().id) == "logic";
        if (r.songFile != File())
        {
            main.set (Kind::song, r.songFile.getFileName(), "The whole song", { r.songFile.getFullPathName() });
            add (Kind::stems, stems, "As separate audio files", r.stems);
        }
        else if (wholeFolder)
            main.set (Kind::folder, r.folder.getFileName(), "The whole folder", { r.folder.getFullPathName() });
        else
            main.set (Kind::stems, stems, "Same start for every one", r.stems);
        if (r.roughMix != File())
            add (Kind::mix, r.roughMix.getFileName(), "Your balance in one stereo file", { r.roughMix.getFullPathName() });
        if (r.mixSheet != File())
            add (Kind::sheet, r.mixSheet.getFileName(), "Faders, pan and notes for later", { r.mixSheet.getFullPathName() });
        if (! wholeFolder && pieces.size() < 3)
            add (Kind::folder, "The whole folder", "For another drive or computer", { r.folder.getFullPathName() });
    }
    resized();
    repaint();
}

//==============================================================================
void ExportView::resized()
{
    glass.clear();
    auto area = getLocalBounds().reduced (24, 20);
    area = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 1440), juce::jmin (area.getHeight(), 920));
    narrow = getWidth() < 1140;
    const auto room = juce::jlimit (0.0f, 1.0f, (float) (getHeight() - 640) / 200.0f);

    header = area.removeFromTop (between (room, 48, 56));
    auto top = header.withSizeKeepingCentre (header.getWidth(), 46);
    backButton.setButtonText (done ? "Back to the options" : "Back to the song");
    backButton.setBounds (top.removeFromRight (178).expanded (6, 2));
    top.removeFromRight (14);
    checkButton.setBounds (top.removeFromRight (194).expanded (6, 2));
    top.removeFromRight (12);
    if (! done)
        header.setRight (top.getRight());
    else
        header.setRight (backButton.getX() - 12);

    area.removeFromTop (between (room, 12, 18));
    auto footer = area.removeFromBottom (between (room, 70, 84));
    area.removeFromBottom (between (room, 12, 18));
    glass.push_back (footer);
    if (done)
    {
        auto right = area.removeFromRight (narrow ? 312 : 340);
        area.removeFromRight (20);
        glass.push_back (area);
        glass.push_back (right);
        layOutResult (area.reduced (28, between (room, 16, 24)), right.reduced (20, between (room, 16, 22)), room);
    }
    else
    {
        const auto left = area.removeFromLeft (narrow ? 344 : 372);
        area.removeFromLeft (20);
        glass.push_back (left);
        glass.push_back (area);
        layOutChoices (left.reduced (20, between (room, 12, 20)), area.reduced (24, between (room, 12, 20)), room);
    }

    footer = footer.reduced (24, 0);
    const auto button = [&footer] (juce::Component& b, int width, int height)
    {
        if (! b.isVisible())
            return;
        b.setBounds (footer.removeFromRight (width).withSizeKeepingCentre (width + 12, height));
        footer.removeFromRight (14);
    };
    const auto widthFor = [] (const String& text) { return 56 + juce::roundToInt (juce::GlyphArrangement::getStringWidth (look::font (21.0f, true), text)); };
    if (done)
    {
        button (openButton, widthFor (openButton.getButtonText()), 64);
        button (showButton, 132, 54);
    }
    else if (working)
    {
        button (stopButton, 96, 54);
        progressBar.setBounds (footer.removeFromRight (juce::jmin (420, footer.getWidth() / 2)).withSizeKeepingCentre (juce::jmin (420, footer.getWidth() / 2), 36));
    }
    else
    {
        button (exportButton, widthFor (exportButton.getButtonText()), 64);
        auto words = footer.withSizeKeepingCentre (footer.getWidth(), 44).withTrimmedTop (20);
        const auto wanted = (int) std::ceil (juce::GlyphArrangement::getStringWidth (folderName.getFont(), folderName.getText())) + 4;
        const auto buttons = 144 + (lastButton.isVisible() ? 118 : 0);
        folderName.setBounds (words.withWidth (juce::jlimit (120, juce::jmax (120, footer.getWidth() - buttons - 200), wanted)));
        footer.removeFromLeft (juce::jmax (folderName.getWidth(), 120) + 16);
        folderButton.setBounds (footer.removeFromLeft (134).withSizeKeepingCentre (146, 52));
        footer.removeFromLeft (10);
        if (lastButton.isVisible())
        {
            lastButton.setBounds (footer.removeFromLeft (108).withSizeKeepingCentre (120, 52));
            footer.removeFromLeft (10);
        }
    }
    footerWords = footer;
}

void ExportView::layOutChoices (Rectangle<int> left, Rectangle<int> right, float room)
{
    // Tiles are laid out larger than they look, because they hold their own shadow.
    const auto gap = between (room, 8, 12);
    dawTitle = left.removeFromTop (between (room, 26, 32));
    const auto label = between (room, 22, 28);
    const auto forTiles = left.getHeight() - 2 * label - 2 * gap - between (room, 0, 6);
    const auto tall = juce::jlimit (40, 116, juce::roundToInt ((float) forTiles * 0.265f)), low = juce::jlimit (40, 100, (forTiles - 2 * tall) / 2);
    const auto spare = juce::jlimit (0, 20, (forTiles - 2 * tall - 2 * low) / 3);
    left.removeFromTop (spare);
    songLabel = left.removeFromTop (label);
    size_t next = 0;
    const auto placeRow = [&] (int height, int columns, int last)
    {
        auto row = left.removeFromTop (height);
        const auto width = (row.getWidth() - (columns - 1) * gap) / columns;
        for (int i = 0; i < last && next < tiles.size(); ++i)
        {
            const bool wide = i == last - 1 && last < columns;
            tiles[next++]->setBounds ((wide ? row : row.removeFromLeft (width)).expanded (6));
            row.removeFromLeft (gap);
        }
    };
    placeRow (tall, 2, 2);
    left.removeFromTop (gap);
    placeRow (tall, 2, 2);
    left.removeFromTop (between (room, 0, 6) + spare);
    stemsLabel = left.removeFromTop (label);
    placeRow (low, 3, 3);
    left.removeFromTop (gap);
    placeRow (low, 3, 2);

    const auto rowHeight = between (room, 31, 43), titleHeight = between (room, 42, 50), extrasHeight = between (room, 20, 26),
               switchHeight = between (room, 42, 50), choiceHeight = narrow && ! daw().takesSong() ? between (room, 88, 104) : between (room, 72, 104);
    const auto used = titleHeight + 5 * rowHeight + choiceHeight + extrasHeight + 2 * switchHeight;
    const auto space = juce::jlimit (2, 24, (right.getHeight() - used) / 4);
    listTitle = right.removeFromTop (titleHeight);
    right.removeFromTop (space / 2);
    list = right.removeFromTop (5 * rowHeight);
    right.removeFromTop (space);
    choice = right.removeFromTop (choiceHeight);
    choiceWords = choice.reduced (18, 8);
    if (! daw().takesSong())
    {
        auto buttons = narrow ? choiceWords.removeFromTop (choiceWords.getHeight() - 24) : choiceWords.removeFromLeft (300);
        buttons = buttons.withSizeKeepingCentre (buttons.getWidth(), juce::jmin (52, buttons.getHeight() + 6));
        cleanButton.setBounds (buttons.removeFromLeft (130).expanded (6, 0));
        buttons.removeFromLeft (10);
        printButton.setBounds (buttons.removeFromLeft (146).expanded (6, 0));
        choiceWords.removeFromLeft (narrow ? 4 : 12);
    }
    right.removeFromTop (space);
    extrasTitle = right.removeFromTop (extrasHeight);
    right.removeFromTop (juce::jmin (6, space / 3));
    for (int r = 0; r < 2; ++r)
    {
        auto line = right.removeFromTop (switchHeight);
        (r == 0 ? rough : mono).setBounds (line.removeFromLeft (line.getWidth() / 2).withTrimmedRight (12));
        (r == 0 ? sheet : silence).setBounds (line);
        right.removeFromTop (juce::jmin (12, space / 2));
    }
}

void ExportView::layOutResult (Rectangle<int> left, Rectangle<int> right, float room)
{
    dragTitle = left.removeFromTop (between (room, 32, 38));
    dragHint = left.removeFromTop (44);
    left.removeFromTop (between (room, 4, 16));
    auto body = left.withSizeKeepingCentre (left.getWidth(), juce::jmin (left.getHeight(), 470));
    const auto width = juce::jlimit (190, 292, body.getWidth() * 40 / 100);
    const auto tile = body.removeFromLeft (width).withSizeKeepingCentre (width, juce::jmin (body.getHeight() - 20, 272));
    main.setTransform (juce::AffineTransform::rotation (-0.05f, (float) tile.getCentreX(), (float) tile.getCentreY()));
    main.setBounds (tile.expanded (18));
    arrow = body.removeFromLeft (narrow ? 66 : 112).withSizeKeepingCentre (narrow ? 54 : 88, 60);
    dawWindow = body.withSizeKeepingCentre (body.getWidth(), juce::jmin (body.getHeight(), 460, juce::jmax (240, 88 + 40 * (int) song.stems.size())));

    piecesTitle = right.removeFromTop (between (room, 30, 34));
    right.removeFromTop (between (room, 6, 12));
    trouble = right.removeFromBottom (between (room, 92, 100));
    const auto num = juce::jmax (1, (int) pieces.size());
    const auto gap = between (room, 8, 14);
    const auto height = juce::jlimit (46, 68, (right.getHeight() - num * gap) / num);
    for (auto& p : pieces)
    {
        p->setBounds (right.removeFromTop (height).expanded (6));
        right.removeFromTop (gap);
    }
}

//==============================================================================
void ExportView::paint (Graphics& g)
{
    const auto& t = look::theme();
    backdrop.draw (g, glass);

    auto top = header;
    look::logo (g, top.removeFromLeft (juce::jmin (52, top.getHeight())).withSizeKeepingCentre (juce::jmin (52, top.getHeight()), juce::jmin (52, top.getHeight())));
    top.removeFromLeft (16);
    g.setFont (look::font (31.0f, true));
    look::embossedText (g, done ? song.name + " is ready" : "Export " + song.name, top, juce::Justification::centredLeft, t.text, 0.85f, 1, 0.7f);

    if (done)
        paintResult (g);
    else
        paintChoices (g);

    if (footerWords.isEmpty())
        return;
    if (done)
    {
        auto words = footerWords;
        const bool oneLine = juce::GlyphArrangement::getStringWidth (look::font (13.0f), result->text) < (float) words.getWidth();
        words = words.withSizeKeepingCentre (words.getWidth(), juce::jmin (words.getHeight() - 6, oneLine ? 44 : 62));
        g.setFont (look::font (17.0f, true));
        g.setColour (t.text);
        g.drawFittedText (result->title, words.removeFromTop (24), juce::Justification::centredLeft, 1, 0.8f);
        g.setFont (look::font (13.0f));
        g.setColour (look::colourFor (result->tone == look::Tone::good ? look::Tone::soft : result->tone));
        g.drawFittedText (result->text, words, juce::Justification::topLeft, 2, 0.8f);
        return;
    }
    g.setFont (look::font (14.0f));
    if (working)
    {
        g.setColour (t.text);
        g.drawFittedText (message, footerWords.withTrimmedRight (16), juce::Justification::centredLeft, 2, 0.8f);
        return;
    }
    g.setFont (look::font (13.0f));
    g.setColour (t.soft);
    g.drawText ("Exports " + count ((int) song.stems.size(), "stem") + " to", folderName.getBounds().translated (0, -20).withHeight (20).withWidth (240), juce::Justification::centredLeft);
    const auto text = message.isNotEmpty() ? message : String (song.replaces ? "Replaces the last export.\n" : "") + "Your original files are never changed.";
    g.setFont (look::font (14.0f));
    g.setColour (message.isNotEmpty() ? look::colourFor (messageTone) : t.soft);
    g.drawFittedText (text, footerWords.withTrimmedRight (8).reduced (0, 8), juce::Justification::centredRight, 3, 0.8f);
}

void ExportView::paintChoices (Graphics& g)
{
    const auto& t = look::theme();
    const auto& d = daw();
    g.setFont (look::font (21.0f, true));
    look::embossedText (g, "Where do you mix?", dawTitle, juce::Justification::centredLeft, t.text, 0.85f, 1, 0.8f);
    auto title = listTitle;
    const auto chip = title.getHeight();
    icons.drawChip (g, title.removeFromRight (juce::roundToInt ((float) chip * 1.2f)), d.id);
    look::embossedText (g, "What goes along to " + d.inText(), title, juce::Justification::centredLeft, t.text, 0.85f, 1, 0.7f);
    g.setFont (look::font (17.0f, true));
    look::embossedText (g, "Also in the folder", extrasTitle, juce::Justification::centredLeft, t.text, 0.85f, 1, 0.8f);
    g.setFont (look::font (14.0f));
    g.setColour (t.soft);
    g.drawText ("Opens as a whole song", songLabel, juce::Justification::centredLeft);
    g.drawText ("Gets your stems", stemsLabel, juce::Justification::centredLeft);

    auto area = list;
    const auto all = rows();
    for (auto& r : all)
    {
        auto line = area.removeFromTop (list.getHeight() / (int) all.size());
        const auto dot = line.removeFromLeft (24).withSizeKeepingCentre (24, 24);
        const auto middle = dot.toFloat().getCentre();
        using State = Row::State;
        look::well (g, dot, 12.0f, r.state == State::yes ? look::mint : r.state == State::partly ? look::sun : t.off);
        if (r.state == State::yes)
            look::tick (g, middle, 1.1f, look::ink);
        else if (r.state == State::partly)
            look::exclamation (g, middle, 1.1f, look::ink);
        else
            look::dash (g, middle, 1.1f, t.text);
        line.removeFromLeft (12);
        g.setFont (look::font (narrow ? 15.0f : 16.0f, true));
        g.setColour (t.text);
        g.drawFittedText (r.name, line.removeFromLeft (narrow ? 178 : 210), juce::Justification::centredLeft, 1, 0.8f);
        g.setFont (look::font (15.0f));
        g.setColour (t.soft);
        g.drawFittedText (r.text, line, juce::Justification::centredLeft, 1, 0.75f);
    }

    look::well (g, choice, 20.0f, t.groove);
    auto words = choiceWords;
    if (! d.takesSong())
    {
        g.setFont (look::font (15.0f));
        g.setColour (t.text);
        g.drawFittedText (choiceText(), words, juce::Justification::centredLeft, narrow ? 1 : 3, 0.8f);
        return;
    }
    const auto size = juce::jmin (52, words.getHeight() - 4);
    drawPaper (g, words.removeFromLeft (juce::roundToInt ((float) size * 0.86f)).withSizeKeepingCentre (juce::roundToInt ((float) size * 0.86f), size), 0);
    words.removeFromLeft (16);
    words = words.withSizeKeepingCentre (words.getWidth(), 62);
    g.setFont (look::font (17.0f, true));
    g.setColour (t.text);
    g.drawFittedText (song.name + (d.gets == Daw::Gets::reaperFile ? ".rpp" : ".dawproject"), words.removeFromTop (24), juce::Justification::centredLeft, 1, 0.75f);
    g.setFont (look::font (14.0f));
    g.setColour (t.soft);
    g.drawFittedText (choiceText(), words, juce::Justification::topLeft, 2, 0.8f);
}

void ExportView::paintResult (Graphics& g)
{
    const auto& t = look::theme();
    const auto& d = shownDaw();
    const bool whole = result->songFile != File();
    const bool lost = d.takesSong() && ! whole;         // the song file didn't work out, so there are only stems
    g.setFont (look::font (26.0f, true));
    look::embossedText (g, *d.title != 0 && ! lost ? String (d.title) : (whole ? "Drag it into " : "Drag the stems into ") + d.inText(), dragTitle, juce::Justification::centredLeft, t.text, 0.85f, 1, 0.7f);
    g.setFont (look::font (16.0f));
    g.setColour (t.soft);
    g.drawFittedText (lost ? "Drop them at the very start of your song." : d.hint, dragHint, juce::Justification::topLeft, 2, 0.85f);

    // From the piece to the DAW.
    const auto a = arrow.toFloat();
    juce::Path curve, head;
    curve.startNewSubPath (a.getX(), a.getY() + a.getHeight() * 0.62f);
    curve.quadraticTo (a.getCentreX(), a.getY() - a.getHeight() * 0.1f, a.getRight() - 6, a.getY() + a.getHeight() * 0.56f);
    const float dashes[] { 0.1f, 11.0f };
    juce::Path dots;
    const juce::PathStrokeType pen (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    pen.createDashedStroke (dots, curve, dashes, 2);
    head.startNewSubPath (a.getRight() - 19, a.getY() + a.getHeight() * 0.52f);
    head.lineTo (a.getRight() - 4, a.getY() + a.getHeight() * 0.62f);
    head.lineTo (a.getRight() - 1, a.getY() + a.getHeight() * 0.3f);
    g.setColour (t.text.withAlpha (0.6f));
    g.fillPath (dots);
    g.strokePath (head, pen);

    paintDawWindow (g, dawWindow);

    g.setFont (look::font (21.0f, true));
    look::embossedText (g, "You can drag these too", piecesTitle, juce::Justification::centredLeft, t.text, 0.85f, 1, 0.8f);
    g.setFont (look::font (14.0f));
    g.setColour (t.soft);
    g.drawFittedText ("If nothing happens when you drop something, use the folder instead. Windows blocks dragging into a program that runs as administrator.", trouble, juce::Justification::bottomLeft, 5, 0.85f);
}

/** The song as it will look there, more or less: its own colours and lengths. */
void ExportView::paintDawWindow (Graphics& g, Rectangle<int> area)
{
    if (area.getWidth() < 60 || area.getHeight() < 80)
        return;
    const auto& t = look::theme();
    look::clay (g, area, 20.0f, t.dark ? t.menu : t.menu.interpolatedWith (juce::Colours::white, 0.4f), false, 1.0f);
    area = area.reduced (14, 10);
    auto top = area.removeFromTop (52);
    const auto& d = shownDaw();
    const auto name = d.isOther() ? String ("Your DAW") : String (d.name);
    const auto font = look::font (17.0f, true);
    const auto width = juce::jmin (top.getWidth(), 54 + 12 + (int) std::ceil (juce::GlyphArrangement::getStringWidth (font, name)) + 4);
    top = top.withSizeKeepingCentre (width, 44);
    icons.drawChip (g, top.removeFromLeft (53), d.id);
    top.removeFromLeft (12);
    g.setFont (font);
    g.setColour (t.text);
    g.drawFittedText (name, top, juce::Justification::centredLeft, 1, 0.7f);
    area.removeFromTop (8);

    double longest = 0;
    for (auto& s : song.stems)
        longest = juce::jmax (longest, s.seconds);
    const auto num = juce::jmin ((int) song.stems.size(), juce::jmax (1, (area.getHeight() + 7) / 40));
    for (int i = 0; i < num; ++i)
    {
        const auto& stem = song.stems[(size_t) i * song.stems.size() / (size_t) num];       // from the whole song
        auto lane = area.removeFromTop (33);
        area.removeFromTop (7);
        look::clay (g, lane.removeFromLeft (juce::jmin (54, lane.getWidth() / 4)), 9.0f, result->songFile != File() ? stem.colour : t.key, false, 0.3f);
        lane.removeFromLeft (7);
        look::well (g, lane, 9.0f, t.groove);
        const auto length = longest > 0 ? stem.seconds / longest : 1.0;
        look::clay (g, lane.withWidth (juce::jmax (18, juce::roundToInt (length * lane.getWidth()))), 9.0f, stem.colour, false, 0.3f);
    }
}
