#include "MainComponent.h"
#include "Buses.h"
#include "NameBubble.h"
#include "RowParts.h"
#include "About.h"
#include "DemoSong.h"
#include "Report.h"

using namespace mixprep;
using juce::File;
using juce::String;

static ExportView::Options exportOptions (juce::PropertiesFile& settings)
{
    ExportView::Options o;
    o.daw = settings.getValue ("daw");
    o.printMix = settings.getBoolValue ("printMix", o.printMix);
    o.roughMix = settings.getBoolValue ("roughMix", o.roughMix);
    o.mixSheet = settings.getBoolValue ("mixSheet", o.mixSheet);
    o.mono = settings.getBoolValue ("mono", o.mono);
    o.cuts = settings.getBoolValue ("cuts", o.cuts);
    return o;
}

static String codeOf (std::optional<juce::Colour> c)      { return c.has_value() ? "#" + c->toDisplayString (false).toLowerCase() : String(); }

MainComponent::MainComponent (juce::PropertiesFile& p) : settings (p), memory (p.getFile().getParentDirectory()), home (dawIcons), exportView (dawIcons, exportOptions (p), progress), settingsView (dawIcons, player)
{
    title.setText ("MixPrep", juce::dontSendNotification);
    title.setFont (look::font (32.0f, true));
    title.setMinimumHorizontalScale (0.75f);
    stemName.setFont (look::font (26.0f, true));
    stemInfo.setFont (look::font (14.0f));
    notes.setFont (look::font (15.0f));
    notes.setMinimumHorizontalScale (1.0f);
    playTime.setFont (look::font (14.0f));
    target.setFont (look::font (14.0f));
    target.setMinimumHorizontalScale (0.9f);
    status.setFont (look::font (14.0f));
    status.setJustificationType (juce::Justification::centredTop);
    status.setMinimumHorizontalScale (1.0f);
    for (auto* l : { &stemInfo, &notes })
        l->setJustificationType (juce::Justification::topLeft);
    for (auto* l : std::initializer_list<juce::Label*> { &title, &stemName, &stemInfo, &notes, &playTime, &target, &status })
    {
        l->setBorderSize ({});
        addAndMakeVisible (l);
    }

    for (auto* b : { &stemsButton, &mixerButton, &levelsButton, &panButton, &polarityButton, &monoButton, &originalButton, &referenceButton, &finalButton, &busButton, &flipButton, &leaveButton, &checkButton, &cutButton, &alignButton, &selectedButton, &songButton, &undoButton, &resetButton, &confirmButton, &renameButton, &groupButton,
                     &targetButton, &showButton, &exportButton, &stopButton })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setPaintingIsUnclipped (true);       // shadows fade out beyond the button
        addAndMakeVisible (b);
    }
    for (auto* b : { &stemsButton, &mixerButton })
    {
        b->getProperties().set ("tab", true);
        b->setRadioGroupId (1);
        b->setClickingTogglesState (true);
    }
    stemsButton.setToggleState (true, juce::dontSendNotification);
    mixerButton.onStateChange = [this]
    {
        if (mixer.isVisible() != mixing())
            showView();
    };
    mixerButton.setTooltip ("Set levels, polarity, pan and faders (F3)");
    checkButton.setClickingTogglesState (true);
    cutButton.setTooltip ("Cuts out where nothing plays, for all stems or the ones you select. You see and hear it first, and the files stay whole.");
    cutButton.setTitle ("Cut silence");      // the button itself can be shorter
    cutButton.onClick = [this] { chooseCuts(); };
    alignButton.setTooltip ("Zoom into stems on a grid, and line up the ones that recorded the same thing, such as two microphones on one drum. The files keep their start and length.");
    alignButton.setColour (juce::TextButton::buttonOnColourId, look::mint);
    alignButton.setColour (juce::TextButton::textColourOnId, look::ink);
    alignButton.onClick = [this] { chooseAlign(); };
    checkButton.onClick = [this] { stems.setOnlyToCheck (checkButton.getToggleState()); };
    for (auto* b : { &monoButton, &originalButton })
    {
        b->setClickingTogglesState (true);
        b->onClick = [this]
        {
            player.setMono (monoButton.getToggleState());
            mixer.forgetPeak();
            player.forgetTrim();
            updateMix();
        };
    }
    monoButton.setTooltip ("Listen in mono, to check that nothing disappears. The export stays the same.");
    originalButton.setTooltip ("Listen to the stems exactly as they arrived, without your mix");
    levelsButton.setTooltip ("Suggests a trim for every stem, or the ones you select, from what kind of instrument it is");
    polarityButton.setTooltip ("Finds stems in the same group that work against each other");
    levelsButton.onClick = [this] { chooseLevels(); };
    panButton.setTooltip ("Suggests a place between left and right for every stem, or the ones you select, and lets you change how wide stereo ones are");
    panButton.onClick = [this] { choosePlaces(); };
    polarityButton.onClick = [this] { checkPolarity(); };
    referenceButton.setTooltip ("Compare your mix with a finished song. R changes between the two.");
    referenceButton.setClickingTogglesState (true);
    referenceButton.onClick = [this]
    {
        if (! referenceButton.getToggleState())
            listenToReference (false);
        else
            finalButton.setToggleState (false, juce::dontSendNotification);
        mixer.setHighlighted ({});
        referenceView.forgetRow();
        updateControls();
    };
    finalButton.setTooltip ("Is the song ready to be mixed with plug-ins? One last look at levels, lead vocal, low end, mono and more. It only makes suggestions.");
    finalButton.setClickingTogglesState (true);
    busButton.setTooltip ("An empty bus. Then drag strips onto it by their name, or right-click them. It becomes a folder with its own bus in your DAW.");
    busButton.onClick = [this] { nameNewBus ({}, busButton.getScreenBounds().reduced (6, 0)); };
    finalButton.onClick = [this]
    {
        if (finalButton.getToggleState())
        {
            listenToReference (false);
            referenceButton.setToggleState (false, juce::dontSendNotification);
            if (! busy)
                setStatus ("Click a line to see what it is about, and to listen to it. Nothing moves by itself.", look::Tone::text);
        }
        mixer.setHighlighted ({});
        markedPoint = {};
        finalCheck.forgetChoice();
        updateControls();
    };
    flipButton.onClick = [this] { answerPolarity (true); };
    leaveButton.onClick = [this] { answerPolarity (false); };
    for (auto* b : { &selectedButton, &songButton })
    {
        b->getProperties().set ("tab", true);
        b->setRadioGroupId (2);
        b->setClickingTogglesState (true);
    }
    (settings.getBoolValue ("wholeSong") ? songButton : selectedButton).setToggleState (true, juce::dontSendNotification);
    stems.setWholeSong (wholeSong());
    cuts.setWholeSong (wholeSong());
    songButton.onStateChange = [this]
    {
        const bool song = songButton.getToggleState();
        if (settings.getBoolValue ("wholeSong") == song)
            return;
        settings.setValue ("wholeSong", song);
        stems.setWholeSong (song);
        cuts.setWholeSong (song);
        updateDetails();
    };
    selectedButton.setTooltip ("Play only the stems you select in the list");
    songButton.setTooltip ("Play all stems together, with mute and solo in the list");
    checkButton.setTooltip ("Stems with a note, or where MixPrep isn't sure of the group");
    targetButton.onClick = [this] { chooseDestination(); };
    exportButton.setButtonText ("Export");
    exportButton.setTooltip ("Choose where you mix, and what goes along (Ctrl+E)");
    exportButton.onClick = [this] { showExport(); };
    showButton.onClick = [this] { (lastExport.isDirectory() ? lastExport : destination).startAsProcess(); };
    confirmButton.onClick = [this]
    {
        if (const auto files = stems.getSelectedFiles(); files.size() == 1)
            moveStems (files, session->files[(size_t) files[0]].name.group, -1);
    };
    renameButton.onClick = [this] { stems.startRenaming(); };
    groupButton.onClick = [this] { stems.showGroupMenu(); };
    undoButton.onClick = [this] { swapSession (undoSteps, redoSteps); };
    resetButton.onClick = [this] { resetEdits(); };
    renameButton.setTooltip ("Or double-click a name");
    groupButton.setTooltip ("Or right-click, or drag stems to another group");
    undoButton.setTooltip ("Ctrl+Z, and Ctrl+Y to redo");
    showButton.setTooltip ("Opens the export folder");
    stopButton.onClick = [this]
    {
        worker.signalThreadShouldExit();
        setStatus ("Stopping after this file...", look::Tone::soft);
    };

    stems.onSelectionChange = [this] { updateDetails(); };
    stems.onRename = [this] (int file, const String& name) { renameStem (file, name); };
    stems.onMove = mixer.onMove = [this] (const std::vector<int>& files, const String& group, int before) { moveStems (files, group, before); };
    stems.onGroupMenu = mixer.onGroupMenu = [this] (const String& group, juce::Rectangle<int> at) { showGroupMenu (group, at); };
    stems.onNewGroup = mixer.onNewBus = [this] (const std::vector<int>& files, juce::Rectangle<int> at) { nameNewBus (files, at); };
    mixer.onRenameGroup = [this] (const String& group, juce::Rectangle<int> at) { nameGroup (group, at); };
    mixer.onMoveGroup = [this] (const String& group, const String& before)
    {
        editBuses ([&] (Session& s) { return moveBus (s, group, before); });
    };
    mixer.onRenameStem = [this] (int file, juce::Rectangle<int> at) { nameStem (file, at); };
    stems.onSoloChange = [this]
    {
        mixer.refresh();
        updateListening();
    };
    stems.onMute = [this] (const std::vector<int>& files) { toggleMute (files); };
    addAndMakeVisible (stems);

    mixer.isSoloed = [this] (const StemFile& s) { return stems.isSoloed (s); };
    mixer.isHeard = [this] (const StemFile& s) { return stems.isHeard (s); };
    mixer.onSolo = [this] (const std::vector<int>& files) { stems.toggleSolo (files); };
    mixer.onStart = [this] { beforeChange = std::make_unique<Session> (*session); };
    mixer.onStep = [this] { updateMix(); };
    mixer.onEnd = [this]
    {
        if (beforeChange != nullptr)
            mixEdited (std::move (*beforeChange));
        beforeChange = nullptr;
    };
    addChildComponent (mixer);
    addChildComponent (levels);
    targets = LevelTargets::fromText (settings.getValue ("levelTargets"));
    mixer.targetOf = [this] (const StemFile& s) { return targets.get (instrumentOf (s, targets.genre).id); };
    levels.onChange = [this] { applyTrying(); };
    levels.onUse = [this] { stopTrying (true); };
    levels.onCancel = [this] { stopTrying (false); };
    levels.onSolo = [this] (int file) { stems.toggleSolo ({ file }); };
    levels.isSoloed = [this] (int file) { return stems.isSoloed (session->files[(size_t) file]); };
    addChildComponent (places);
    addChildComponent (cuts);
    addChildComponent (cutPanel);
    cuts.onChange = [this] { applyTrying(); };
    cuts.onSelect = [this] (int file)
    {
        stems.setSession (session.get(), { file });
        updateDetails();
    };
    cuts.onListen = [this] (int, double seconds) { player.seek (seconds); };
    cuts.onSolo = levels.onSolo;
    cuts.isSoloed = levels.isSoloed;
    cutPanel.onSettings = [this]
    {
        session->cutting = cutPanel.getSettings();
        updateParts (*session);
        cuts.repaint();
        applyTrying();
    };
    cutPanel.onHear = [this] { applyTrying(); };
    cutPanel.onUse = [this] { stopTrying (true); };
    cutPanel.onCancel = [this] { stopTrying (false); };
    for (auto* c : std::initializer_list<juce::Component*> { &align.timeline, &align.panel, &align.list })
        addChildComponent (c);
    align.timeline.mayRead = [this] { return player.hasPlenty(); };
    align.timeline.onGrid = [this] { settings.setValue ("alignTime", align.timeline.showsTime()); };
    align.timeline.onSeek = [this] (double seconds) { player.seek (seconds); updatePlayback(); };
    align.timeline.onSolo = [this] (int file) { stems.toggleSolo ({ file }); align.timeline.repaint(); };
    align.timeline.isSoloed = levels.isSoloed;
    align.timeline.onTempo = [this]
    {
        // A fact about the song, so it stays, whatever happens to the moves.
        beforeTrying->tempo = session->tempo;
        memory.save (*beforeTrying, editsToJson (*beforeTrying) != editsToJson (*suggested));
    };
    align.onSound = [this] { applyTrying(); };
    align.onListen = [this] { updateListening(); };
    align.onLoop = [this] (juce::Range<double> r) { loopSection (r.getStart(), r.getEnd()); };
    align.onUse = [this] { stopTrying (true); };
    align.onCancel = [this] { stopTrying (false); };
    addChildComponent (referenceView);
    addChildComponent (finalCheck);
    finalCheck.onChoose = [this] { markPoint (true); };
    finalCheck.onListen = [this] (const CheckPoint& point) { listenToPoint (point); };
    finalCheck.onLevels = [this] (const juce::StringArray& paths) { chooseLevels (indicesOf (paths)); };
    finalCheck.onFine = [this] (const CheckPoint& point, bool fine) { setFine (point, fine); };
    references.fromText (settings.getValue ("references"));
    follower.copySession = [this] { return hasSession() ? *session : Session(); };
    follower.mayRead = references.mayRead = [this] { return player.hasPlenty(); };
    follower.onChange = [this]
    {
        references.mixChanged();
        updateFinalCheck();
    };
    follower.onProgress = [this]
    {
        if (follower.get() != nullptr)      // it is only made exact, so what is there stays
            return;
        referenceView.refresh();
        updateFinalCheck();
    };
    references.onChange = [this] { updateReference(); };
    referenceView.onListen = [this] (bool on) { listenToReference (on); };
    referenceView.onAdd = [this] { addReference(); };
    referenceView.onChoose = [this] (int i) { chooseReference ([this, i] { references.choose (i); }); };
    referenceView.onRemove = [this] (int i) { chooseReference ([this, i] { references.remove (i); }); };
    referenceView.onStems = [this] (const juce::StringArray& paths)
    {
        mixer.setHighlighted (paths);
        if (const auto files = indicesOf (paths); ! files.empty())
            mixer.scrollTo (files.front(), true);
    };
    places.onChange = [this] { applyTrying(); };
    places.onUse = [this] { stopTrying (true); };
    places.onCancel = [this] { stopTrying (false); };
    places.onMono = [this] (bool on) { monoButton.setToggleState (on, juce::sendNotificationSync); };
    places.onSolo = levels.onSolo;
    places.isSoloed = levels.isSoloed;
    stems.onColour = mixer.onColour = [this] (const std::vector<int>& files, const String& group, bool wholeGroup, juce::Rectangle<int> at)
    {
        chooseColour (files, group, wholeGroup, at);
    };
    stemColour.setTooltip ("Choose a colour for this stem or its group. It goes into the song file too.");
    stemColour.onClick = [this]
    {
        if (const auto files = selectedFiles(); ! files.empty())
            chooseColour (files, session->files[(size_t) files[0]].name.group, false, stemColour.getScreenBounds());
    };
    addChildComponent (stemColour);
    menuButton.onClick = [this] { showMenu(); };
    addAndMakeVisible (menuButton);
    addAndMakeVisible (progressBar);
    addAndMakeVisible (themeSwitch);
    themeSwitch.onClick = [this] { setLook (themeSwitch.getToggleState() ? SettingsView::Look::dark : SettingsView::Look::light); };
    settingsButton.onClick = [this] { showSettings(); };
    settingsButton.setTooltip ("Sound, look, exports and songs");
    addChildComponent (settingsButton);
    helpButton.onClick = [this] { showHelp(); };
    helpButton.setTooltip ("Shortcuts, how it works and about MixPrep (F1)");
    addChildComponent (helpButton);
    addChildComponent (wave);
    addChildComponent (playButton);     // in front of the waveform
    playButton.onClick = [this] { togglePlayback(); };
    wave.onSeek = [this] (double where)
    {
        player.seek (where * listenLength);
    };
    wave.onLoop = [this] (juce::Range<double> part) { loopSection (part.getStart() * listenLength, part.getEnd() * listenLength); };
    addChildComponent (loopButton);
    addChildComponent (waveFold);
    waveFold.setToggleState (settings.getBoolValue ("waveFolded"), juce::dontSendNotification);
    waveFold.onClick = [this]
    {
        settings.setValue ("waveFolded", waveFold.getToggleState());
        resized();
        repaint();
    };
    mixer.setUsualWidth (settings.getIntValue ("stripWidth", MixerView::normalWidth));
    mixer.onView = [this]
    {
        settings.setValue ("stripWidth", mixer.getUsualWidth());        // for every song; the rest belongs to this one
        if (hasSession())
            memory.save (*session, editsToJson (*session) != editsToJson (*suggested));
    };
    addChildComponent (volume);
    volume.setDecibels (settings.getDoubleValue ("listeningVolume", 0.0));
    player.setVolume (volume.getGain());
    volume.onChange = [this] (double decibels)
    {
        settings.setValue ("listeningVolume", decibels);
        player.setVolume (volume.getGain());
    };
    loopButton.onClick = [this] { toggleLoop (loopButton.getToggleState()); };
    player.onMove = [this] { updatePlayback(); };
    player.onProblem = [this] (const String& text) { setStatus (text + ".", look::Tone::warning); };
    player.onTurnedDown = [this] (double decibels)
    {
        const String start ("Playing ");
        const bool showing = status.getText().startsWith (start);
        const bool important = statusTone != look::Tone::soft && statusTone != look::Tone::text;     // such as an export's result
        if (busy || (! showing && (decibels <= 0 || important)))
            return;
        if (! showing)
        {
            statusBefore = status.getText();
            toneBefore = statusTone;
        }
        if (decibels > 0)
            setStatus (start + String (juce::jmax (0.1, decibels), 1) + " dB quieter, so it doesn't distort. Your files stay the same.", look::Tone::soft);
        else
            setStatus (statusBefore, toneBefore);
    };
    progressBar.setPercentageDisplay (false);

    home.onOpen = [this] (const File& song) { load (song); };
    home.onFind = [this] (const File& song) { findSong (song); };
    home.onRemove = [this] (const File& song)
    {
        memory.remove (song);
        setStatus (song.getFileName() + " is off the list. Its stems, exports and mix are still there.", look::Tone::text);
        showSongs();
        grabKeyboardFocus();
    };
    home.onChoose = [this] { chooseStems(); };
    home.onDemo = [this] { openDemo(); };
    addChildComponent (home);
    home.toBehind (&stopButton);        // the progress goes in front of it
    addChildComponent (exportView);     // in front of everything
    exportView.onClose = [this] { closeExport(); };
    exportView.onExport = [this] { startExport(); };
    exportView.onStop = stopButton.onClick;
    exportView.onChangeFolder = targetButton.onClick;
    exportView.onOpenFolder = showButton.onClick;
    exportView.onOpenInDaw = [this] { openInDaw(); };
    exportView.onDragSong = [this] { watchLoading (LoadingCard::When::soon); };
    loadingCard.onReady = [this] (const String& program)
    {
        if (exportView.isVisible() && exportView.getResult() != nullptr)
            exportView.tell (program + " is ready.", look::Tone::good);
    };
    exportView.onFinalCheck = [this]
    {
        closeExport();
        mixerButton.setToggleState (true, juce::sendNotificationSync);
        if (! finalButton.getToggleState())
            finalButton.setToggleState (true, juce::sendNotificationSync);
    };
    exportView.onOptions = [this]
    {
        const auto& o = exportView.getOptions();
        settings.setValue ("daw", o.daw);
        settings.setValue ("printMix", o.printMix);
        settings.setValue ("roughMix", o.roughMix);
        settings.setValue ("mixSheet", o.mixSheet);
        settings.setValue ("mono", o.mono);
        settings.setValue ("cuts", o.cuts);
    };
    dawIcons.onChange = [this]
    {
        // The first time, it starts with one that is on this computer.
        if (settings.getValue ("daw").isEmpty() && ! busy && dawIcons.getFirstInstalled().isNotEmpty())
            exportView.setDaw (dawIcons.getFirstInstalled());
        exportView.repaint();
        home.repaint();
        updateSettings();
    };

    addChildComponent (settingsView);   // this one too
    player.getOutput().choose ({ settings.getValue ("output"), settings.getIntValue ("outputPair") });
    player.getOutput().onChange = [this] { settingsView.outputsChanged(); };
    settingsView.onClose = [this] { closeSettings(); };
    addChildComponent (helpView);
    helpView.onClose = [this] { closeHelp(); };
    helpView.onDark = [this] (bool dark) { setLook (dark ? SettingsView::Look::dark : SettingsView::Look::light); };
    helpView.getFacts = [this] { return describeProblems(); };
    settingsView.onOutput = [this] (const SoundOutput::Choice& c)
    {
        settings.setValue ("output", c.name);
        settings.setValue ("outputPair", c.pair);
        return player.getOutput().choose (c);
    };
    settingsView.onLook = [this] (SettingsView::Look l) { setLook (l); };
    settingsView.onAppColour = [this] (std::optional<juce::Colour> c)
    {
        settings.setValue ("appColour", codeOf (c));
        applyTheme();
        updateSettings();
    };
    settingsView.onGroupColour = [this] (const String& group, std::optional<juce::Colour> c, bool done)
    {
        changeGroupColours ([&] (Session& s)
        {
            if (c.has_value())
                s.groupColours[group] = codeOf (c);
            else
                s.groupColours.erase (group);
        }, done);
    };
    settingsView.onUsualGroupColours = [this] { changeGroupColours ([] (Session& s) { setSharedColours (s, {}); }, true); };
    settingsView.onOpening = [this] (bool on) { settings.setValue ("opening", on); };
    settingsView.onLastSong = [this] (bool on) { settings.setValue ("lastSong", on); };
    settingsView.onDaw = [this] (const String& daw)
    {
        settings.setValue ("daw", daw);
        exportView.setDaw (daw);
        updateSettings();
    };
    settingsView.onExportNextToStems = [this] { setExportFolder ({}); };
    settingsView.onChooseExportFolder = [this] { chooseExportFolder(); };
    settingsView.onShowSongFolder = [this]
    {
        const auto folder = settings.getFile().getParentDirectory();
        folder.createDirectory();
        folder.startAsProcess();
    };
    settingsView.onClearSongs = [this]
    {
        memory.clear();
        if (! hasSession())
            setStatus ({}, look::Tone::soft);       // it can be about one of them
        showSongs();
        updateSettings();
    };

    setWantsKeyboardFocus (true);
    setOpaque (true);
    auto size = juce::Rectangle<int> (1280, 860);
    if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        size = size.getIntersection (display->userBounds.toNearestInt().withZeroOrigin().withTrimmedBottom (40));
    setSize (size.getWidth(), size.getHeight());
    applyTheme();
    juce::Desktop::getInstance().addDarkModeSettingListener (this);
    Session colours;
    applyGroupColours (colours, settings.getValue ("groupColours"));
    look::setGroupColours (colours.groupColours);
    showSongs();
    updateControls();
}

SettingsView::Look MainComponent::chosenLook() const
{
    const auto look = settings.getValue ("look", settings.getBoolValue ("dark", false) ? "dark" : "light");      // it was only a switch before
    return look == "dark" ? SettingsView::Look::dark : look == "system" ? SettingsView::Look::system : SettingsView::Look::light;
}

void MainComponent::setLook (SettingsView::Look l)
{
    stems.finishRenaming (true);
    settings.setValue ("look", l == SettingsView::Look::dark ? "dark" : l == SettingsView::Look::system ? "system" : "light");
    applyTheme();
    updateSettings();
}

void MainComponent::darkModeSettingChanged()
{
    if (chosenLook() != SettingsView::Look::system || juce::Desktop::getInstance().isDarkModeActive() == look::theme().dark)
        return;
    applyTheme();
    updateSettings();
}

void MainComponent::applyTheme()
{
    const auto colour = mixprep::colourFrom (settings.getValue ("appColour"));
    const auto chosen = chosenLook();
    themeSwitch.setToggleState (chosen == SettingsView::Look::dark || (chosen == SettingsView::Look::system && juce::Desktop::getInstance().isDarkModeActive()), juce::dontSendNotification);
    look::setTheme (themeSwitch.getToggleState(), colour.isEmpty() ? std::nullopt : std::optional<juce::Colour> (look::colourFrom (colour)));
    if (auto* l = dynamic_cast<MixPrepLook*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
        l->applyTheme();

    stemInfo.setColour (juce::Label::textColourId, look::theme().soft);
    status.setColour (juce::Label::textColourId, look::colourFor (statusTone));
    for (auto* b : { &exportButton, &confirmButton })
    {
        b->setColour (juce::TextButton::buttonColourId, b == &exportButton ? look::theme().accent : look::mint);
        b->setColour (juce::TextButton::textColourOffId, b == &exportButton ? look::theme().accentInk : look::ink);
    }
    backdrop.forget();
    applyThemeToWindow();
    if (auto* top = getTopLevelComponent())
    {
        top->sendLookAndFeelChange();
        top->repaint();
    }
}

void MainComponent::changeGroupColours (const std::function<void (Session&)>& change, bool keep)
{
    Session colours;
    applyGroupColours (colours, settings.getValue ("groupColours"));
    if (hasSession())
        setSharedColours (colours, *session);
    change (colours);
    look::setGroupColours (colours.groupColours);
    if (keep)
        settings.setValue ("groupColours", groupColoursToJson (colours));
    if (hasSession())
    {
        for (auto* s : { session.get(), suggested.get(), beforeTrying.get(), beforeChange.get() })
            if (s != nullptr)
                setSharedColours (*s, colours);
        for (auto* steps : { &undoSteps, &redoSteps })
            for (auto& s : *steps)
                setSharedColours (s, colours);
        showColours();
    }
    updateSettings();
}

/** For these stems, or for a whole group. The other one is a click away. */
void MainComponent::chooseColour (const std::vector<int>& files, const String& group, bool wholeGroup, juce::Rectangle<int> onScreen)
{
    if (busy || ! hasSession())
        return;
    juce::StringArray paths;
    for (auto f : files)
        if (session->files[(size_t) f].audio.readable)
            paths.add (session->files[(size_t) f].relativePath);
    if (paths.isEmpty() && ! wholeGroup)
        return;

    // Dragging through colours is one step to undo.
    const auto before = std::make_shared<std::unique_ptr<Session>>();
    const auto change = [safe = SafePointer<MainComponent> (this), before] (bool done, const std::function<void (Session&)>& what)
    {
        if (safe == nullptr || safe->busy || ! safe->hasSession())
            return;
        auto& s = *safe->session;
        if (*before == nullptr)
            *before = std::make_unique<Session> (s);
        what (s);
        safe->showColours();
        if (! done)
            return;
        auto previous = std::move (**before);
        *before = nullptr;
        if (editsToJson (previous) == editsToJson (s) && previous.groupColours == s.groupColours)
            return;
        safe->undoSteps.push_back (std::move (previous));
        safe->redoSteps.clear();
        safe->saveEdits();
        safe->updateControls();
    };

    const auto& stem = session->files[(size_t) (paths.isEmpty() ? 0 : indicesOf (paths).front())];
    const SafePointer<MainComponent> safe (this);
    ColourPicker::Subject own { paths.size() == 1 ? stem.name.cleanName : String (paths.size()) + " stems", StemList::colourOf (stem).clay, stem.colour.isEmpty(),
                                [safe, change, paths, group] (std::optional<juce::Colour> c, bool done)
                                {
                                    change (done, [&] (Session& s)
                                    {
                                        for (auto& f : s.files)
                                            if (paths.contains (f.relativePath))
                                                f.colour = codeOf (c);
                                    });
                                    return c.value_or (look::groupColour (group, true).clay);
                                } };
    ColourPicker::Subject all { "All of " + groupName (*session, group), look::groupColour (group, true).clay, session->groupColours.count (group) == 0,
                                [change, group] (std::optional<juce::Colour> c, bool done)
                                {
                                    change (done, [&] (Session& s)
                                    {
                                        if (c.has_value())
                                            s.groupColours[group] = codeOf (c);
                                        else
                                            s.groupColours.erase (group);
                                    });
                                    return look::groupColour (group, true).clay;
                                } };
    if (paths.isEmpty())
        all.name = groupName (*session, group);
    ColourPicker::show (*this, getLocalArea (nullptr, onScreen), paths.isEmpty() ? std::vector<ColourPicker::Subject> { all } : std::vector<ColourPicker::Subject> { own, all },
                        wholeGroup && ! paths.isEmpty() ? 1 : 0);
}

/** After any change to the colours of stems or groups. */
void MainComponent::showColours()
{
    look::setGroupColours (coloursOfGroups (*session));
    stems.repaint();
    mixer.refresh();
    showWave();
    const auto files = selectedFiles();
    stemColour.setColour (files.empty() ? look::cream : StemList::colourOf (session->files[(size_t) files[0]]).clay);
}

void MainComponent::applyThemeToWindow()
{
    if (auto* window = findParentComponentOfClass<juce::ResizableWindow>())
    {
        window->setBackgroundColour (look::theme().base);
        if (window->isOnDesktop())
            setTitleBarDark (*window, look::theme().dark);
    }
}

MainComponent::~MainComponent()
{
    juce::Desktop::getInstance().removeDarkModeSettingListener (this);
    worker.stopThread (-1);
    stems.setSession (nullptr);
    mixer.setSession (nullptr);
}

//==============================================================================
void MainComponent::start (const String& text, std::function<void()> job)
{
    worker.stopThread (-1);
    busy = true;
    progress = 0;
    setStatus (text, look::Tone::text);
    worker.job = std::move (job);
    updateControls();
    worker.startThread();
}

/** For the worker. Playback goes first when both need the drive, but with a slow one this still has to get done. */
bool MainComponent::waitsOrStops() const
{
    for (int k = 0; k < 50 && ! worker.threadShouldExit() && ! player.hasPlenty(); ++k)
        juce::Thread::sleep (20);
    return worker.threadShouldExit();
}

void MainComponent::finish()
{
    busy = false;
    updateControls();
    // The button that was clicked may be gone, and the keyboard with it.
    const auto* peer = getPeer();
    if (exportView.isVisible() && peer != nullptr && peer->isFocused())
        exportView.grabKeyboardFocus();
    else if (mixing() && splash == nullptr && peer != nullptr && peer->isFocused())
        mixer.grabKeyboardFocus();
}

std::function<void (int, int, const String&)> MainComponent::progressReporter (const String& verb)
{
    return [safe = SafePointer<MainComponent> (this), verb] (int done, int total, const String& name)
    {
        juce::MessageManager::callAsync ([=]
        {
            if (safe == nullptr || ! safe->busy || safe->worker.threadShouldExit())
                return;
            safe->progress = (double) done / juce::jmax (1, total);
            safe->setStatus (verb + ", " + String (100 * done / juce::jmax (1, total)) + "%" + (name.isEmpty() ? String() : ":  " + name), look::Tone::text);
        });
    };
}

void MainComponent::begin()
{
    if (settings.getBoolValue ("lastSong", false))
        if (const auto songs = memory.getSongs(); ! songs.empty())
            return load (songs.front().folder);
    playOpening();
    if (splash == nullptr && isShowing())
        grabKeyboardFocus();
}

void MainComponent::playOpening()
{
    if (! settings.getBoolValue ("opening", true) || ! systemWantsAnimations() || hasSession() || busy)
        return;
    splash = std::make_unique<Splash>();
    const SafePointer<MainComponent> safe (this);
    splash->onFinish = [safe]
    {
        juce::MessageManager::callAsync ([safe]
        {
            if (safe == nullptr || safe->splash == nullptr)
                return;
            safe->splash = nullptr;
            if (safe->isShowing())
                safe->grabKeyboardFocus();
        });
    };
    addAndMakeVisible (*splash);
    resized();
    if (isShowing())
        splash->grabKeyboardFocus();
}

void MainComponent::openFolder (const File& folder)     { load (folder); }

void MainComponent::stopListening()
{
    stopTrying (false);
    listenToReference (false);
    follower.follow (nullptr, false);
    finalCheck.forgetChoice();
    stems.finishRenaming (true);
    exportView.setVisible (false);
    exportView.forgetResult();
    loopStart = loopEnd = 0;
    loopButton.setToggleState (false, juce::dontSendNotification);
    applyLoop();
    player.reset();
    lastExport = File();
}

void MainComponent::load (const File& folder, const File& was, std::function<bool()> prepare)
{
    if (busy)
        return;
    splash = nullptr;
    settingsView.setVisible (false);
    helpView.setVisible (false);
    stopListening();
    dawIcons.find();
    ScanOptions options;
    options.onProgress = progressReporter ("Checking");
    options.shouldStop = [this] { return worker.threadShouldExit(); };

    start (prepare ? "Making the demo song..." : "Looking for stems...", [safe = SafePointer<MainComponent> (this), this, folder, was, prepare, options]
    {
        const bool ready = prepare == nullptr || prepare();
        auto result = std::make_shared<Loaded>();
        if (ready)
            result->session = scanFolder (folder, NamingRules::builtIn(), options);
        const bool stopped = worker.threadShouldExit();
        result->suggested = result->session;
        result->was = was;
        if (! stopped && ! result->session.files.empty())
        {
            result->found = memory.open (result->session, was);
            result->destination = usualDestination (result->session);
        }
        const bool isThere = ! result->session.files.empty() || folder.isDirectory();
        juce::MessageManager::callAsync ([safe, result, stopped, ready, isThere, folder]
        {
            if (safe == nullptr)
                return;
            if (stopped)
                safe->setStatus ("Stopped.", look::Tone::soft);
            else if (! ready)
                safe->setStatus ("The demo song can't be written to " + folder.getFullPathName() + ".", look::Tone::error);
            else if (! isThere)
                safe->setStatus (folder.getFileName() + " isn't where it was. Its drive may not be connected.", look::Tone::warning);
            else if (result->session.files.empty())
                safe->setStatus ("There are no audio files in " + folder.getFileName() + ".", look::Tone::warning);
            else
                safe->showSession (std::move (*result));
            safe->finish();
            if (! stopped)
                safe->stems.scrollToTop();      // only works once the list has its size
            if (safe->isShowing() && safe->hasSession() && ! safe->mixing())
                safe->stems.focusList();        // so Space and the arrow keys work right away
            else if (safe->isShowing() && ! safe->hasSession())
                safe->grabKeyboardFocus();
        });
    });
}

void MainComponent::showSession (Loaded&& loaded)
{
    stems.setSession (nullptr);
    mixer.setSession (nullptr);
    stems.forgetSolos();
    problems.clear();
    pairsFound.reset();
    mixer.setHighlighted ({});
    mixer.forgetPeak();
    session = std::make_unique<Session> (std::move (loaded.session));
    suggested = std::make_unique<Session> (std::move (loaded.suggested));
    for (auto* s : { session.get(), suggested.get() })
        applyGroupColours (*s, settings.getValue ("groupColours"));
    look::setGroupColours (coloursOfGroups (*session));
    undoSteps.clear();
    redoSteps.clear();
    checkButton.setToggleState (false, juce::dontSendNotification);
    stems.setOnlyToCheck (false);
    toldTooLoud = false;
    stems.setSession (session.get(), { 0 });
    mixer.setSession (session.get(), { 0 });
    destination = loaded.destination;
    updateCounts();

    const bool hasChanges = editsToJson (*session) != editsToJson (*suggested);
    if (! session->issues.empty())
        setStatus (session->issues.front().message, look::Tone::warning);
    else if (loaded.found == SongMemory::Found::anotherSong)
        setStatus ("These aren't the stems of " + loaded.was.getFileName() + ", so they start without its names and mix.", look::Tone::warning);
    else if (loaded.found == SongMemory::Found::moved && hasChanges)
        setStatus ("This song had another name or place. Your names and mix came along.", look::Tone::good);
    else if (hasChanges)
        setStatus ("Your earlier changes to this folder are back. Reset removes them.", look::Tone::text);
    else
        setStatus ("Ready to export.\nYour original files are never changed.", look::Tone::soft);
    updateDetails();
}

//==============================================================================
void MainComponent::showSongs()
{
    auto songs = memory.getSongs();
    if (std::any_of (songs.begin(), songs.end(), [] (auto& s) { return s.isExported(); }))
        dawIcons.find();
    home.setSongs (std::move (songs));
}

void MainComponent::goHome()
{
    if (busy || ! hasSession())
        return;
    stopListening();
    stemsButton.setToggleState (true, juce::sendNotificationSync);      // where the next song starts
    stems.setSession (nullptr);
    mixer.setSession (nullptr);
    stems.forgetSolos();
    problems.clear();
    pairsFound.reset();
    mixer.setHighlighted ({});
    mixer.forgetPeak();
    beforeChange = nullptr;
    undoSteps.clear();
    redoSteps.clear();
    session = nullptr;
    suggested = nullptr;
    destination = File();
    title.setText ("MixPrep", juce::dontSendNotification);
    title.setTooltip ({});
    setStatus ({}, look::Tone::soft);
    showSongs();
    updateControls();
    if (isShowing())
        grabKeyboardFocus();
}

void MainComponent::findSong (const File& song)
{
    auto start = song.getParentDirectory();
    while (! start.isDirectory() && start != start.getParentDirectory())
        start = start.getParentDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Where is " + song.getFileName() + " now?", start);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this, song] (const juce::FileChooser& c)
    {
        if (const auto folder = c.getResult(); folder.isDirectory())
            load (folder, song);
    });
}

void MainComponent::openDemo()
{
    const auto folder = File::getSpecialLocation (File::userMusicDirectory).getChildFile ("MixPrep demo song");
    load (folder, {}, [folder, onProgress = progressReporter ("Making the demo song"), this]
    {
        return writeDemoSong (folder, [&] (int done, int total) { onProgress (done, total, {}); }, [this] { return worker.threadShouldExit(); });
    });
}

void MainComponent::showMenu()
{
    juce::PopupMenu menu;
    const SafePointer<MainComponent> safe (this);
    const auto item = [&] (const String& name, void (MainComponent::*what)(), const String& key = {})
    {
        juce::PopupMenu::Item i (name);
        i.shortcutKeyDescription = key;
        i.action = [safe, what] { if (safe != nullptr) (*safe.*what)(); };
        menu.addItem (std::move (i));
    };
    item ("Your songs", &MainComponent::goHome);
    item ("Open another folder", &MainComponent::chooseStems, "Ctrl+O");
    menu.addSeparator();
    item ("Settings", &MainComponent::showSettings, "Ctrl+,");
    item ("Help", &MainComponent::showHelp, "F1");
    menuButton.setToggleState (true, juce::dontSendNotification);
    menu.showMenuAsync (look::menuOptions (*this).withTargetComponent (menuButton).withMinimumWidth (230).withStandardItemHeight (34),
                        [safe] (int) { if (safe != nullptr) safe->menuButton.setToggleState (false, juce::dontSendNotification); });
}

//==============================================================================
SettingsView::Values MainComponent::settingsValues() const
{
    SettingsView::Values v;
    v.back = hasSession() ? "Back to " + session->folder.getFileName() : String ("Back to your songs");
    v.look = chosenLook();
    v.appColour = mixprep::colourFrom (settings.getValue ("appColour"));
    Session colours;
    applyGroupColours (colours, settings.getValue ("groupColours"));
    if (hasSession())
        setSharedColours (colours, *session);
    v.groupColours = colours.groupColours;
    v.opening = settings.getBoolValue ("opening", true);
    v.lastSong = settings.getBoolValue ("lastSong", false);
    v.daw = exportView.getOptions().daw;
    if (const auto folder = settings.getValue ("exportFolder"); File::isAbsolutePath (folder))
    {
        v.exportFolder = File (folder);
        v.exportFolderIsThere = v.exportFolder.isDirectory();
    }
    v.numSongs = (int) memory.getSongs().size();
    return v;
}

void MainComponent::updateSettings()
{
    if (settingsView.isVisible())
        settingsView.setValues (settingsValues());
    if (helpView.isVisible())
        helpView.refresh();
}

void MainComponent::showSettings()
{
    if (busy || splash != nullptr || settingsView.isVisible())
        return;
    stems.finishRenaming (true);
    dawIcons.find();
    settingsView.setVisible (true);
    settingsView.open (settingsValues());
}

void MainComponent::closeSettings()
{
    settingsView.setVisible (false);
    updateControls();
    giveKeyboardBack();
}

void MainComponent::showHelp()
{
    if (busy || splash != nullptr || helpView.isVisible())
        return;
    stems.finishRenaming (true);
    helpView.setVisible (true);
    helpView.open (settingsView.isVisible() ? String ("Back to Settings") : exportView.isVisible() ? String ("Back to the export")
                   : hasSession() ? "Back to " + session->folder.getFileName() : String ("Back to your songs"));
}

void MainComponent::closeHelp()
{
    helpView.setVisible (false);
    giveKeyboardBack();
}

void MainComponent::giveKeyboardBack()
{
    if (! isShowing())
        return;
    if (settingsView.isVisible())
        settingsView.grabKeyboardFocus();
    else if (exportView.isVisible())
        exportView.grabKeyboardFocus();
    else if (mixing())
        mixer.grabKeyboardFocus();
    else if (hasSession())
        stems.focusList();
    else
        grabKeyboardFocus();
}

void MainComponent::activated()
{
    if (! hasSession() && ! busy)
        home.lookForFolders();      // maybe a drive was connected, or a folder moved back
}

void MainComponent::updateCounts()
{
    const auto toCheck = std::count_if (session->files.begin(), session->files.end(), [] (auto& f) { return StemList::needsCheck (f); });
    title.setText (session->folder.getFileName(), juce::dontSendNotification);
    title.setTooltip (session->folder.getFullPathName());
    checkButton.setButtonText ("To check " + String ((int) toCheck));
}

//==============================================================================
void MainComponent::renameStem (int file, const String& name)
{
    if (busy || ! hasSession())
        return;
    auto previous = *session;
    const auto result = mixprep::renameStem (*session, file, name);
    if (result.isEmpty())
        return;
    edited (std::move (previous), { file });
    if (result != name.trim())
        setStatus ("Named \"" + result + "\", because "
                   + (result.startsWith (name.trim() + " ") ? "that name is already used." : "some characters can't be in a file name."), look::Tone::text);
}

/** Changes to groups and their buses. Returns false when nothing changed. */
bool MainComponent::editBuses (const std::function<bool (Session&)>& change)
{
    if (busy || trying() || ! hasSession())
        return false;
    const auto paths = selectedPaths();
    auto previous = *session;
    if (! change (*session))
        return false;
    edited (std::move (previous), indicesOf (paths));
    return true;
}

void MainComponent::nameStem (int file, juce::Rectangle<int> onScreen)
{
    if (busy || trying() || ! hasSession())
        return;
    const auto& stem = session->files[(size_t) file];
    NameBubble::show (*this, onScreen, "Name of the stem", stem.name.cleanName, "Rename", [safe = SafePointer<MainComponent> (this), path = stem.relativePath] (const String& name)
    {
        if (safe != nullptr && safe->hasSession())
            for (auto f : safe->indicesOf (path))
                safe->renameStem (f, name);
    });
}

void MainComponent::nameGroup (const String& group, juce::Rectangle<int> onScreen)
{
    if (busy || trying() || ! hasSession())
        return;
    NameBubble::show (*this, onScreen, mixing() ? "Name of the bus" : "Name of the group", mixing() ? busName (*session, group) : groupName (*session, group), "Rename",
                      [safe = SafePointer<MainComponent> (this), group] (const String& name) { if (safe != nullptr) safe->renameGroup (group, name); });
}

void MainComponent::renameGroup (const String& group, const String& name)
{
    if (editBuses ([&] (Session& s) { return renameBus (s, group, name).isNotEmpty(); }) && name.isNotEmpty())
        tellBusName (group, name);
}

/** Only when it isn't what was typed. Returns whether it said something. */
bool MainComponent::tellBusName (const String& group, const String& name)
{
    const auto result = groupName (*session, group);
    if (name == result || name == busName (*session, group))
        return false;
    setStatus ("Named \"" + result + "\", because " + (result.startsWith (name + " ") ? "that name is already used." : "some characters can't be in the name of a folder."), look::Tone::text);
    return true;
}

/** With these stems, or an empty one. */
void MainComponent::nameNewBus (const std::vector<int>& files, juce::Rectangle<int> onScreen)
{
    if (busy || trying() || ! hasSession())
        return;
    juce::StringArray paths;
    String after;
    for (auto f : files)
        if (const auto& s = session->files[(size_t) f]; s.audio.readable)
        {
            paths.add (s.relativePath);
            after = s.name.group;
        }
    auto next = *session;
    const auto suggestion = busName (next, mixprep::addBus (next));
    NameBubble::show (*this, onScreen, mixing() ? "Name of the new bus" : "Name of the new group", suggestion, "Add", [safe = SafePointer<MainComponent> (this), paths, after] (const String& name)
    {
        if (safe != nullptr)
            safe->addBus (paths, after, name);
    });
}

void MainComponent::addBus (const juce::StringArray& paths, const String& after, const String& name)
{
    String group;
    const auto change = [&] (Session& s)
    {
        group = mixprep::addBus (s, {}, after);
        if (group.isEmpty())
            return false;
        if (! paths.isEmpty())
            mixprep::moveStems (s, indicesOf (paths), group, -1);
        renameBus (s, group, name);         // now a group that has become empty doesn't hold its name any more
        return true;
    };
    if (! editBuses (change))
        return;
    mixer.scrollToGroup (group);
    if (! tellBusName (group, name) && paths.isEmpty())
        setStatus ("\"" + busName (*session, group) + "\" is ready. Drag strips onto it by their name, or right-click them.", look::Tone::text);
}

void MainComponent::showGroupMenu (const String& group, juce::Rectangle<int> onScreen)
{
    if (busy || trying() || ! hasSession())
        return;
    const SafePointer<MainComponent> safe (this);
    rowparts::GroupActions actions;
    actions.rename = [safe, group, onScreen] { if (safe != nullptr) safe->nameGroup (group, onScreen); };
    actions.usualName = [safe, group] { if (safe != nullptr) safe->renameGroup (group, {}); };
    actions.colour = [safe, group, onScreen]
    {
        if (safe == nullptr || ! safe->hasSession())
            return;
        std::vector<int> files;
        for (int i = 0; i < (int) safe->session->files.size(); ++i)
            if (safe->session->files[(size_t) i].name.group == group)
                files.push_back (i);
        safe->chooseColour (files, group, true, onScreen);
    };
    actions.move = [safe, group] (const String& before) { if (safe != nullptr && safe->editBuses ([&] (Session& s) { return moveBus (s, group, before); })) safe->mixer.scrollToGroup (group); };
    if (mixing())
        actions.add = [safe, onScreen] { if (safe != nullptr) safe->nameNewBus ({}, onScreen); };
    if (mixing())
    {
        actions.isFolded = mixer.isFolded (group);
        actions.isAllFolded = ! mixer.isAnyUnfolded();
        actions.hasUsualWidth = ! mixer.hasOwnWidth (group) && mixer.getUsualWidth() == MixerView::normalWidth;
        actions.fold = [safe, group] { if (safe != nullptr) safe->mixer.setFolded (group, ! safe->mixer.isFolded (group)); };
        actions.foldAll = [safe] { if (safe != nullptr) safe->mixer.setAllFolded (safe->mixer.isAnyUnfolded()); };
        actions.usualWidth = [safe, group]
        {
            if (safe == nullptr)
                return;
            if (safe->mixer.hasOwnWidth (group))
                safe->mixer.setWidth (group, 0);
            else
                safe->mixer.setAllWidths (MixerView::normalWidth);
        };
    }
    actions.remove = [safe, group]
    {
        if (safe == nullptr || ! safe->hasSession())
            return;
        const auto name = groupName (*safe->session, group);
        const bool hadStems = std::any_of (safe->session->files.begin(), safe->session->files.end(), [&] (auto& s) { return s.name.group == group; });
        if (safe->editBuses ([&] (Session& s) { return removeBus (s, group); }))
            safe->setStatus ("Removed \"" + name + "\"." + (hadStems ? " Its stems are back in the groups they came from." : ""), look::Tone::text);
    };
    rowparts::showGroupMenu (*this, *session, group, mixing(), std::move (actions));
}

void MainComponent::moveStems (const std::vector<int>& files, const String& group, int before)
{
    if (busy || ! hasSession())
        return;

    // The files that will move, to keep them selected.
    juce::StringArray paths;
    for (auto f : files)
        paths.add (session->files[(size_t) f].relativePath);

    auto previous = *session;
    if (mixprep::moveStems (*session, files, group, before) < 0)
        return;
    edited (std::move (previous), indicesOf (paths));
}

juce::StringArray MainComponent::selectedPaths() const
{
    juce::StringArray paths;
    for (auto f : selectedFiles())
        paths.add (session->files[(size_t) f].relativePath);
    return paths;
}

std::vector<int> MainComponent::indicesOf (const juce::StringArray& paths) const
{
    std::vector<int> indices;
    for (int i = 0; i < (int) session->files.size(); ++i)
        if (paths.contains (session->files[(size_t) i].relativePath))
            indices.push_back (i);
    return indices;
}

void MainComponent::edited (Session previous, const std::vector<int>& selection)
{
    undoSteps.push_back (std::move (previous));
    redoSteps.clear();
    sessionChanged (selection);
}

void MainComponent::swapSession (std::vector<Session>& from, std::vector<Session>& to)
{
    stems.finishRenaming (true);
    if (trying())
        return stopTrying (false);
    if (busy || ! hasSession() || from.empty())
        return;
    const auto paths = selectedPaths();
    stems.setSession (nullptr);
    mixer.setSession (nullptr);
    to.push_back (std::move (*session));
    *session = std::move (from.back());
    session->groupViews = to.back().groupViews;     // how it looks isn't undone, and neither is the tempo
    session->tempo = to.back().tempo;
    from.pop_back();
    sessionChanged (indicesOf (paths));
}

void MainComponent::resetEdits()
{
    stems.finishRenaming (false);
    if (busy || trying() || ! hasSession() || ! resetButton.isEnabled())
        return;
    const auto paths = selectedPaths();
    auto previous = *session;
    if (mixing())
        clearMix (*session);
    else
    {
        *session = *suggested;
        for (auto& [group, bus] : previous.buses)
            if (! isOwnGroup (group))
                session->buses[group] = bus;
        session->mainFader = previous.mainFader;
        session->fine = previous.fine;
        session->groupViews = previous.groupViews;
        session->tempo = previous.tempo;
        setSharedColours (*session, previous);
        for (auto& s : session->files)
            for (auto& p : previous.files)
                if (p.relativePath == s.relativePath)
                {
                    s.mix = p.mix;
                    s.instrument = p.instrument;
                    s.link = p.link;
                }
    }
    edited (std::move (previous), indicesOf (paths));
    setStatus (mixing() ? "Everything in the mixer is back at zero. Undo brings your mix back."
                        : "Back to the suggested names, groups, order and colours, without cuts or moves. Undo brings your changes back.", look::Tone::text);
}

void MainComponent::saveEdits()
{
    settings.setValue ("groupColours", groupColoursToJson (*session));     // these count for every song
    look::setGroupColours (coloursOfGroups (*session));
    if (memory.save (*session, editsToJson (*session) != editsToJson (*suggested)))
        setStatus (mixing() ? "Your mix is saved for this folder. Your original files are never changed."
                            : "Ready to export.\nYour original files are never changed.", look::Tone::soft);
    else
        setStatus ("Your changes will be exported, but couldn't be saved for the next time you open this folder.", look::Tone::warning);
}

void MainComponent::sessionChanged (const std::vector<int>& selection)
{
    saveEdits();
    player.forgetTrim();
    stems.setSession (session.get(), selection);
    mixer.setSession (session.get(), selection);
    updateCounts();
    updateDetails();
    updateControls();
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    const auto command = juce::ModifierKeys::commandModifier;
    if (key == juce::KeyPress::F1Key && ! isCurrentlyBlockedByAnotherModalComponent())
    {
        showHelp();
        return true;
    }
    if (helpView.isVisible() && ! (key == juce::KeyPress::spaceKey))
        return helpView.keyPressed (key);
    if (exportView.isVisible() && ! (key == juce::KeyPress::spaceKey))
        return exportView.keyPressed (key);
    if (settingsView.isVisible() && ! (key == juce::KeyPress::spaceKey))
        return settingsView.keyPressed (key);
    if (home.isVisible() && ! settingsView.isVisible() && home.keyPressed (key))
        return true;
    if (aligning() && align.keyPressed (key))
        return true;
    if (key == juce::KeyPress ('o', command, 0) && ! busy)
        chooseStems();
    else if (key == juce::KeyPress ('z', command, 0))
        swapSession (undoSteps, redoSteps);
    else if (key == juce::KeyPress ('y', command, 0) || key == juce::KeyPress ('z', command | juce::ModifierKeys::shiftModifier, 0))
        swapSession (redoSteps, undoSteps);
    else if (key == juce::KeyPress::escapeKey && trying())
        stopTrying (false);
    else if (key == juce::KeyPress (',', command, 0))
        showSettings();
    else if (key == juce::KeyPress ('e', command, 0))
        showExport();
    else if (key == juce::KeyPress::F3Key && hasSession())
        (mixing() ? stemsButton : mixerButton).setToggleState (true, juce::sendNotificationSync);
    else if (key == juce::KeyPress::spaceKey && hasSession())
        togglePlayback();
    else if (key == juce::KeyPress (juce::KeyPress::spaceKey, juce::ModifierKeys::shiftModifier, 0) && hasSession())
        replay();
    else if (key == juce::KeyPress ('r') && mixing() && ! trying())
    {
        if (showsReference() && references.getCurrent() != nullptr)
            listenToReference (! hearsReference());
        else
            referenceButton.setToggleState (true, juce::sendNotificationSync);
    }
    else if (loopButton.isShowing() || playButton.isShowing())
    {
        const auto now = juce::jmin (player.getPosition(), listenLength);
        if (key == juce::KeyPress ('l'))
            toggleLoop (! loopButton.getToggleState());
        else if (key.getTextCharacter() == '[')
            loopSection (now, loopEnd > now + SongMixer::shortestLoop ? loopEnd : listenLength);
        else if (key.getTextCharacter() == ']')
            loopSection (loopStart < now - SongMixer::shortestLoop ? loopStart : 0.0, now);
        else
            return false;
    }
    else
        return false;
    return true;
}

//==============================================================================
std::vector<const StemFile*> MainComponent::stemsToPlay() const
{
    std::vector<const StemFile*> found;
    if (! hasSession())
        return found;
    const auto selected = stems.getSelectedFiles();
    for (int i = 0; i < (int) session->files.size(); ++i)
        if (session->files[(size_t) i].audio.readable && (aligning() ? align.isShown (i) : wholeSong() || std::find (selected.begin(), selected.end(), i) != selected.end()))
            found.push_back (&session->files[(size_t) i]);
    return found;
}

void MainComponent::togglePlayback()
{
    if (player.isPlaying())
        player.pause();
    else
        play();
}

void MainComponent::play()
{
    const auto wanted = playerStems();
    if (wanted.empty())
        return player.pause();
    updateMix();
    if (const auto error = player.play (wanted, wholeSong()); error.isNotEmpty())
        setStatus ("Can't play this. " + error + ".", look::Tone::warning);
}

void MainComponent::loopSection (double from, double to)
{
    if (to - from < SongMixer::shortestLoop)
        return;
    loopStart = from;
    loopEnd = to;
    toggleLoop (true);
}

void MainComponent::toggleLoop (bool on)
{
    if (on && aligning() && align.timeline.getSeen().getIntersectionWith ({ loopStart, loopEnd }).isEmpty())
    {
        const auto here = align.loopHere (1.0);     // what is seen now
        loopStart = here.getStart();
        loopEnd = juce::jmin (listenLength, here.getEnd());
    }
    if (on && loopEnd <= loopStart)
    {
        // Nothing was chosen yet, so it starts with what is playing now.
        constexpr double usual = 10.0;
        loopStart = juce::jmax (0.0, juce::jmin (player.getPosition(), listenLength - usual));
        loopEnd = juce::jmin (listenLength, loopStart + usual);
    }
    loopButton.setToggleState (on, juce::dontSendNotification);
    applyLoop();
    if (const auto now = player.getPosition(); on && (now < loopStart || now >= loopEnd))
        player.seek (loopStart);
    updatePlayback();
}

/** A section that starts after the end of what there is to hear is left alone, but doesn't loop. */
void MainComponent::applyLoop()
{
    const bool on = loopButton.getToggleState() && loopStart < listenLength - SongMixer::shortestLoop;
    player.setLoop (on ? loopStart : 0.0, on ? loopEnd : 0.0);
    updateReference();
}

void MainComponent::replay()
{
    player.seek (loopButton.getToggleState() && loopStart < listenLength ? loopStart : 0.0);
    if (! player.isPlaying())
        play();
}

/** In the order of the list, which is also the order of the mixer's strips. */
Player::Stems MainComponent::playerStems() const
{
    if (hearsReference())
    {
        const auto* song = references.getCurrent();
        return song != nullptr && song->ready ? Player::Stems { { song->file, song->facts.seconds(), true, 1.0f, 1.0f, 0 } } : Player::Stems();
    }
    const bool original = originalButton.getToggleState();
    Player::Stems wanted;
    const auto toPlay = stemsToPlay();
    // Lining up a pair, solo is about those two.
    const bool soloed = wholeSong() ? stems.isAnySoloed() : aligning() && std::any_of (toPlay.begin(), toPlay.end(), [this] (auto* s) { return stems.isSoloed (*s); });
    const bool recorded = original || (aligning() && align.hearsBefore());
    for (auto* s : toPlay)
    {
        auto gains = original ? SideGains() : gainsOf (*s);
        if (recorded && ! original && s->mix.flipLeft && (s->mix.flipRight || s->audio.channels == 1))
            gains = { -gains.left, -gains.right, -gains.leftFromRight, -gains.rightFromLeft };
        const bool gaps = cutting() && cutPanel.hearsGaps();
        const bool heard = soloed ? stems.isSoloed (*s) : ! wholeSong() || original || ! s->mix.mute;
        wanted.push_back ({ s->file, s->audio.seconds(), heard, gains.left, gains.right, playerBus (*session, s->name.group), gains.leftFromRight, gains.rightFromLeft,
                            false, original ? Parts() : recorded ? s->parts : partsInSong (*s), gaps, recorded ? 0 : s->shift });
    }
    if (! wanted.empty())       // the others stay ready, so nothing has to load when they are chosen
        for (auto& s : session->files)
            if (s.audio.readable && std::none_of (wanted.begin(), wanted.end(), [&] (auto& w) { return w.file == s.file; }))
                wanted.push_back ({ s.file, s.audio.seconds(), false, 0.0f, 0.0f, 0, 0.0f, 0.0f, true });
    return wanted;
}

/** Playback follows what the mixer says. */
void MainComponent::updateMix()
{
    if (! hasSession())
        return;
    const bool original = originalButton.getToggleState();
    std::vector<SongMixer::BusGain> buses ((size_t) numPlayerBuses (*session));
    for (auto& [group, bus] : session->buses)
        if (! original)
        {
            auto heard = bus;
            heard.mute = bus.mute && wholeSong() && ! stems.isAnySoloed();
            const auto gains = gainsOf (heard);
            buses[(size_t) playerBus (*session, group)] = { gains.left, gains.right };
        }
    player.setBuses (buses, original ? 1.0f : faderGain (session->mainFader));
    player.update (playerStems());
    follower.follow (session.get(), original && ! showsFinalCheck());
}

void MainComponent::mixEdited (Session previous)
{
    if (editsToJson (previous) == editsToJson (*session))
        return;
    undoSteps.push_back (std::move (previous));
    redoSteps.clear();
    auto open = std::exchange (problems, {});       // the polarity question stays while the mix is changed
    saveEdits();
    problems = std::move (open);
    if (! problems.empty())
        showPolarityProblem();
    player.forgetTrim();
    mixer.forgetPeak();
    mixer.refresh();
    stems.repaint();
    undoButton.setEnabled (! busy);
    resetButton.setEnabled (! busy && (mixing() ? ! isNeutral (*session) : editsToJson (*session, false) != editsToJson (*suggested, false)));
    updateMix();
    updateFinalCheck();
}

void MainComponent::toggleMute (const std::vector<int>& files)
{
    if (busy || ! hasSession())
        return;
    auto previous = *session;
    const bool allOn = std::all_of (files.begin(), files.end(), [this] (int f) { return session->files[(size_t) f].mix.mute; });
    for (auto f : files)
        session->files[(size_t) f].mix.mute = ! allOn && session->files[(size_t) f].audio.readable;
    mixEdited (std::move (previous));
}

/** Changes between the list and the mixer. The selection and the playback go along. */
void MainComponent::showView()
{
    stopTrying (false);
    listenToReference (false);
    stems.finishRenaming (true);
    const auto selection = mixer.isVisible() ? mixer.getSelectedFiles() : stems.getSelectedFiles();
    player.setMixing (mixing());
    toldTooLoud = false;
    if (! mixing())
    {
        monoButton.setToggleState (false, juce::dontSendNotification);
        originalButton.setToggleState (false, juce::dontSendNotification);
        player.setMono (false);
        problems.clear();
        mixer.setHighlighted ({});
    }
    stems.setSession (session.get(), selection);
    mixer.setSession (session.get(), selection);
    mixer.setVisible (mixing());
    updateControls();
    if (isShowing())
    {
        if (mixing())
            mixer.grabKeyboardFocus();
        else
            stems.focusList();
    }
    if (mixing() && ! selection.empty())
        mixer.scrollTo (selection.front());
}

//==============================================================================
/** For the stems that are named, or else for the selected ones, or all of them. */
void MainComponent::chooseLevels (std::vector<int> files)
{
    if (busy || ! mixing() || trying())
        return;
    problems.clear();
    mixer.setHighlighted ({});
    listenToReference (false);
    originalButton.setToggleState (false, juce::dontSendNotification);      // or nothing of this would be heard
    beforeTrying = std::make_unique<Session> (*session);
    tool = Tool::levels;
    levels.setTargets (targets);
    levels.setKeepsBalance (settings.getBoolValue ("keepBalance", true));
    if (files.empty() && mixer.getSelectedFiles().size() > 1)
        files = mixer.getSelectedFiles();
    levels.setSession (session.get(), files);
    updateControls();
    applyTrying();
}

void MainComponent::choosePlaces()
{
    if (busy || ! mixing() || trying())
        return;
    problems.clear();
    mixer.setHighlighted ({});
    listenToReference (false);
    originalButton.setToggleState (false, juce::dontSendNotification);      // or nothing of this would be heard
    beforeTrying = std::make_unique<Session> (*session);
    tool = Tool::places;
    places.setStyle (panStyleIn (*session, { settings.getBoolValue ("panAudience"), settings.getBoolValue ("panHard") }, targets.genre));
    places.setMono (monoButton.getToggleState());
    auto files = mixer.getSelectedFiles();
    if (files.size() < 2)
        files.clear();
    places.setSession (session.get(), files, targets.genre);
    updateControls();
    applyTrying();
}

/** Shows what a cut leaves, and lets it be heard. For the selected stems, or all of them. */
void MainComponent::chooseCuts()
{
    if (busy || mixing() || trying() || ! hasSession())
        return;
    stems.finishRenaming (true);
    checkButton.setToggleState (false, juce::dontSendNotification);
    stems.setOnlyToCheck (false);
    beforeTrying = std::make_unique<Session> (*session);
    tool = Tool::cuts;
    auto files = stems.getSelectedFiles();
    if (! isAnyCut (*session))
    {
        const CutSettings usual;
        session->cutting = { juce::jlimit (shortestPause, longestPause, settings.getDoubleValue ("cutPause", usual.pause)),
                             juce::jlimit (0.0, mostBefore, settings.getDoubleValue ("cutBefore", usual.before)),
                             juce::jlimit (0.0, mostAfter, settings.getDoubleValue ("cutAfter", usual.after)) };
        cutSilence (*session, files.size() > 1 ? files : std::vector<int>());
    }
    for (auto& f : session->files)      // so the others show what they would get
        if (canCut (f) && ! f.cut.on && ! f.cut.own)
            f.cut.below = suggestSilence (f.audio);
    cutPanel.setSettings (session->cutting);
    cutPanel.hearParts();
    cuts.setSession (session.get());
    updateControls();
    if (! files.empty())
    {
        cuts.setSelected (files.front());
        cuts.onSelect (files.front());
    }
    applyTrying();
    if (isShowing())
        cuts.grabKeyboardFocus();
}

void MainComponent::chooseAlign()
{
    if (aligning())
        return stopTrying (true);
    if (busy || mixing() || trying() || ! hasSession())
        return;
    stems.finishRenaming (true);
    if (pairsFound)
        return openAlign();
    start ("Looking for stems that recorded the same thing...", [safe = SafePointer<MainComponent> (this), this, checked = session.get(), report = progressReporter ("Looking for stems that recorded the same thing")]
    {
        Searching how;
        int last = -1;
        how.onProgress = [&] (double p)
        {
            if (const auto now = (int) (p * 100); std::exchange (last, now) != now)
                report (now, 100, {});
        };
        how.shouldStop = [this] { return waitsOrStops(); };
        how.numThreads = [] { return juce::jmax (1, (int) std::thread::hardware_concurrency() - 1); };
        auto found = std::make_shared<std::vector<Together>> (findTogether (*checked, how));
        const bool stopped = worker.threadShouldExit();
        juce::MessageManager::callAsync ([safe, found, stopped]
        {
            if (safe == nullptr)
                return;
            safe->finish();
            safe->setStatus (stopped ? "Stopped looking, so there are no pairs yet." : "", look::Tone::soft);
            if (! stopped)
                safe->pairsFound = std::move (*found);
            safe->openAlign();
        });
    });
}

void MainComponent::openAlign()
{
    if (busy || mixing() || trying() || ! hasSession())
        return;
    checkButton.setToggleState (false, juce::dontSendNotification);
    stems.setOnlyToCheck (false);
    originalButton.setToggleState (false, juce::dontSendNotification);      // or nothing of this would be heard
    beforeTrying = std::make_unique<Session> (*session);
    tool = Tool::align;
    loopBefore = { loopStart, loopEnd, loopButton.getToggleState() };
    const auto files = stems.getSelectedFiles();
    align.open (session.get(), pairsFound.value_or (std::vector<Together>()), files.size() == 1 ? files[0] : -1);
    align.timeline.setTimeGrid (settings.getBoolValue ("alignTime"));
    updateControls();
    applyTrying();
    if (isShowing())
        align.timeline.grabKeyboardFocus();
}

String MainComponent::cutsText() const
{
    const auto count = countCuts (*session);
    return count.stems == 0 ? String()
                            : String (count.clips) + (count.clips == 1 ? " clip on " : " clips on ") + String (count.stems) + (count.stems == 1 ? " stem" : " stems");
}

void MainComponent::applyCuts()
{
    const auto text = cutsText();
    cutPanel.setText (cutPanel.hearsGaps() ? "You hear only what is cut away." : text.isEmpty() ? String ("There is no silence to cut.")
                                           : text + ", " + formatTime (countCuts (*session).seconds) + " of silence gone");
    if (const auto files = selectedFiles(); files.size() == 1)
        stemInfo.setText (infoAbout (session->files[(size_t) files[0]]), juce::dontSendNotification);
    player.forgetTrim();
    showWave();
    updateMix();
}

/** Always from the mix as it was, so nothing adds up. */
void MainComponent::applyTrying()
{
    if (cutting())
        return applyCuts();
    if (aligning())
        return updateMix();
    for (size_t i = 0; i < session->files.size(); ++i)
        session->files[i].mix = beforeTrying->files[i].mix;
    if (placing())
    {
        if (! places.isHearingBefore())
            places.apply (*session);
        settings.setValue ("panAudience", places.getStyle().audience);
        settings.setValue ("panHard", places.getStyle().hard);
        setStatus (places.isHearingBefore() ? "This is the mix as it was." : "You hear the new places. They are starting points, so trust your ears.", look::Tone::text);
        places.forgetLevels();
        mixer.forgetPeak();
        updateMix();
        return;
    }
    if (! levels.isHearingBefore())
        setTrims (*session, levels.getTrims(), levels.keepsBalance());
    targets = levels.getTargets();
    settings.setValue ("levelTargets", targets.toText());
    settings.setValue ("keepBalance", levels.keepsBalance());
    setStatus (levels.isHearingBefore() ? "This is the mix as it was."
               : levels.keepsBalance() ? "You hear the same mix. Only the level into your plug-ins changes, stem by stem."
                                       : "You hear a new starting balance. These are starting points, so trust your ears.", look::Tone::text);
    player.forgetTrim();
    mixer.forgetPeak();
    updateMix();
}

void MainComponent::stopTrying (bool keep)
{
    if (! trying())
        return;
    levels.hearAfter();
    places.hearAfter();
    cutPanel.hearParts();
    if (keep)
        applyTrying();
    auto previous = std::move (*beforeTrying);
    beforeTrying = nullptr;
    const bool wereCuts = tool == Tool::cuts, wereMoves = tool == Tool::align;
    if (wereMoves)
    {
        if (pairsFound)
            pairsFound = align.getPairs();
        align.close();
        previous.tempo = session->tempo;
        loopStart = loopBefore.start;
        loopEnd = loopBefore.end;
        loopButton.setToggleState (loopBefore.on, juce::dontSendNotification);
    }
    const auto count = wereCuts || wereMoves ? 0 : placing() ? places.apply (*session) : (int) levels.getTrims().size();
    levels.setSession (nullptr);
    places.setSession (nullptr);
    cuts.setSession (nullptr);
    if (keep)
        mixEdited (std::move (previous));
    else
    {
        // The session object stays where it is, because others point to it.
        *session = std::move (previous);
        updateMix();
    }
    updateControls();
    if (wereCuts || wereMoves)
    {
        stems.setSession (session.get(), stems.getSelectedFiles());
        updateDetails();
        showWave();
        if (wereMoves)
        {
            const auto moved = (int) std::count_if (session->files.begin(), session->files.end(), [] (auto& s) { return s.shift != 0; });
            setStatus (! keep ? String ("Nothing was changed.") : moved == 0 ? String ("Every sound is where it was recorded.")
                       : String (moved) + (moved == 1 ? " stem has its sound" : " stems have their sound") + " moved inside the file. Every file keeps its start and its length.", keep ? look::Tone::good : look::Tone::soft);
            if (isShowing() && ! mixing())
                stems.focusList();
            return;
        }
        if (keep)
        {
            settings.setValue ("cutPause", session->cutting.pause);     // for the next song
            settings.setValue ("cutBefore", session->cutting.before);
            settings.setValue ("cutAfter", session->cutting.after);
        }
        const auto text = cutsText();
        setStatus (! keep ? String ("Nothing was changed.") : text.isEmpty() ? String ("Every stem is whole.") : text + ". The audio files stay whole. Undo takes the cuts back.", keep ? look::Tone::good : look::Tone::soft);
        if (isShowing() && ! mixing())
            stems.focusList();
        return;
    }
    setStatus (keep ? String (placing() ? "Panning is set for " : "Levels are set for ") + String (count) + (count == 1 ? " stem." : " stems.") + " Undo puts them back." : String ("Nothing was changed."), keep ? look::Tone::good : look::Tone::soft);
    if (isShowing() && mixing())
        mixer.grabKeyboardFocus();
}

int MainComponent::sidePanelWidth() const   { return getWidth() < 1100 ? 272 : 312; }

void MainComponent::listenToReference (bool on)
{
    auto* song = references.getCurrent();
    if (on == hearsReference() || (on && (song == nullptr || ! song->ready)))
        return referenceView.setListening (hearsReference());
    const bool goesOn = player.isPlaying();
    const Loop now { loopStart, loopEnd, loopButton.getToggleState() };
    if (on)
        mixLoop = now;
    else if (song != nullptr)
    {
        song->loopStart = now.start;
        song->loopEnd = now.end;
        song->loops = now.on;
        settings.setValue ("references", references.toText());
    }
    player.useReference (on);
    const auto next = on ? Loop { song->loopStart, song->loopEnd, song->loops } : mixLoop;
    loopStart = next.start;
    loopEnd = next.end;
    loopButton.setToggleState (next.on, juce::dontSendNotification);
    showWave();
    applyLoop();
    if (on && lastReference != song->file)
    {
        lastReference = song->file;
        player.seek (next.on ? next.start : 0.0);
    }
    if (goesOn)
        play();
    updatePlayback();
    referenceView.setListening (on);
    if (mixing() && ! busy)
        setStatus (on ? "You hear " + song->name + ". Press R for your mix." : String ("You hear your mix."), look::Tone::text);
}

void MainComponent::addReference()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a finished song to compare with",
                                                   File (settings.getValue ("referenceFolder", File::getSpecialLocation (File::userMusicDirectory).getFullPathName())),
                                                   "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
    {
        if (const auto file = c.getResult(); file.existsAsFile())
        {
            settings.setValue ("referenceFolder", file.getParentDirectory().getFullPathName());
            chooseReference ([this, file] { references.add (file); });
        }
    });
}

/** Another song, or another list of them. */
void MainComponent::chooseReference (const std::function<void()>& change)
{
    listenToReference (false);
    mixer.setHighlighted ({});
    referenceView.forgetRow();
    change();
    settings.setValue ("references", references.toText());
}

void MainComponent::updateReference()
{
    const auto part = [] (double from, double to, bool on) { return on && to > from ? juce::Range<double> (from, to) : juce::Range<double>(); };
    const auto* song = references.getCurrent();
    const auto now = part (loopStart, loopEnd, loopButton.getToggleState());
    references.setSections (hearsReference() ? part (mixLoop.start, mixLoop.end, mixLoop.on) : now,
                            hearsReference() ? now : song != nullptr ? part (song->loopStart, song->loopEnd, song->loops) : juce::Range<double>());
    player.setReferenceGain (references.getGain());
    follower.setActive (exportView.isVisible() ? ! busy : showsFinalCheck() || (showsReference() && song != nullptr));
    referenceView.refresh();
}

//==============================================================================
void MainComponent::updateFinalCheck()
{
    if (exportView.isVisible() && hasSession())
    {
        if (const auto* measured = follower.get())
        {
            const auto checks = checkMix (*session, *measured, targets);
            exportView.setFinalCheck ((int) std::count_if (checks.begin(), checks.end(), [this] (auto& c) { return pointsToLookAt (c, session->fine) > 0; }), 1.0);
        }
        else if (! busy)
            exportView.setFinalCheck ({}, follower.getProgress());
    }
    if (! showsFinalCheck())
    {
        markedPoint = {};
        return;
    }
    if (const auto* measured = follower.get())
        finalCheck.show (checkMix (*session, *measured, targets), session->fine);
    else
        finalCheck.showProgress (follower.getProgress());
    // Once it is solved, its stems aren't marked any more.
    if (const auto* p = finalCheck.getPoint(); markedPoint.isNotEmpty() && (p == nullptr || p->id != markedPoint))
        markPoint (false);
}

/** Shows in the mixer which stems the chosen point is about. */
void MainComponent::markPoint (bool scroll)
{
    const auto* p = finalCheck.getPoint();
    markedPoint = p != nullptr ? p->id : String();
    mixer.setHighlighted (p != nullptr ? p->stems : juce::StringArray());
    if (p != nullptr && scroll)
        if (const auto files = indicesOf (p->stems); ! files.empty())
            mixer.scrollTo (files.front(), true);
}

void MainComponent::listenToPoint (const CheckPoint& p)
{
    if (p.to <= p.from)
        return;
    if (originalButton.getToggleState())        // it is about the mix
        originalButton.setToggleState (false, juce::sendNotificationSync);
    markPoint (true);
    loopSection (p.from, juce::jmin (p.to, listenLength));
    player.seek (loopStart);
    play();
}

/** This can be undone like any other change. */
void MainComponent::setFine (const CheckPoint& p, bool fine)
{
    if (busy || ! hasSession())
        return;
    auto previous = *session;
    if (fine)
        session->fine.addIfNotAlreadyThere (p.id);
    else
        session->fine.removeString (p.id);
    mixEdited (std::move (previous));
}

void MainComponent::checkPolarity()
{
    if (busy || ! hasSession())
        return;
    listenToReference (false);
    problems.clear();
    mixer.setHighlighted ({});
    start ("Checking polarity...", [safe = SafePointer<MainComponent> (this), this, checked = session.get(), report = progressReporter ("Checking polarity")]
    {
        auto found = std::make_shared<std::vector<PolarityProblem>> (findPolarityProblems (*checked, report, [this] { return waitsOrStops(); }));
        const bool stopped = worker.threadShouldExit();
        juce::MessageManager::callAsync ([safe, found, stopped]
        {
            if (safe == nullptr)
                return;
            safe->finish();
            safe->problems = std::move (*found);
            if (stopped)
                safe->setStatus ("Stopped.", look::Tone::soft);     // also forgets what was found so far
            else if (safe->problems.empty())
                safe->setStatus ("No stems in the same group work against each other.", look::Tone::good);
            else
                safe->showPolarityProblem();
        });
    });
}

void MainComponent::showPolarityProblem()
{
    juce::StringArray marked;
    if (! problems.empty())
    {
        const auto& p = problems.front();
        const auto stem = indicesOf (p.stem), other = indicesOf (p.other);
        if (stem.empty() || other.empty())
        {
            problems.erase (problems.begin());
            return showPolarityProblem();
        }
        marked.add (p.stem);
        const auto name = session->files[(size_t) stem[0]].name.cleanName, against = session->files[(size_t) other[0]].name.cleanName;
        askingPolarity = true;
        setStatus (name + " works against " + against + ": together they can lose up to " + String (juce::jmin (30.0, p.loss), 1) + " dB. Flip " + name + "?"
                   + (problems.size() > 1 ? "  (" + String ((int) problems.size() - 1) + " more)" : String()), look::Tone::warning);
        mixer.scrollTo (stem[0], true);
    }
    mixer.setHighlighted (marked);
    resized();
}

void MainComponent::answerPolarity (bool flip)
{
    if (busy || problems.empty())
        return;
    const auto stem = indicesOf (problems.front().stem);
    problems.erase (problems.begin());
    if (flip && ! stem.empty())
    {
        auto previous = *session;
        auto& m = session->files[(size_t) stem[0]].mix;
        m.flipLeft = ! m.flipLeft;
        m.flipRight = session->files[(size_t) stem[0]].audio.channels == 2 && ! m.flipRight;
        mixEdited (std::move (previous));
    }
    if (problems.empty())
        setStatus ("That was the last one. Your ears decide: the polarity button on a strip turns it back.", look::Tone::good);
    showPolarityProblem();
}

/** One waveform for several stems: the loudest of them everywhere. */
static std::vector<juce::Range<float>> combine (const std::vector<const StemFile*>& files, double seconds)
{
    std::vector<juce::Range<float>> all ((size_t) AudioFacts::overviewSize);
    for (auto* s : files)
    {
        const auto& own = s->audio.overview;
        const auto step = own.empty() || s->audio.seconds() <= 0 ? 0.0 : seconds / (double) all.size() / s->audio.seconds() * (double) own.size();
        for (size_t i = 0; step > 0 && i < all.size(); ++i)
        {
            const auto from = (size_t) ((double) i * step), to = juce::jmax (from + 1, (size_t) ((double) (i + 1) * step));
            for (auto k = from; k < juce::jmin (to, own.size()); ++k)
                all[i] = all[i].getUnionWith (own[k]);
        }
    }
    return all;
}

/** All that can be heard, in the large waveform. */
void MainComponent::showWave()
{
    if (hearsReference())
    {
        const auto* song = references.getCurrent();
        listenLength = song != nullptr ? song->facts.seconds() : 0.0;
        if (song != nullptr)
            wave.show (song->facts.overview, look::groupColour ("Reference", true), "reference" + song->file.getFullPathName());
        return;
    }
    const auto files = stemsToPlay();
    listenLength = 0;
    String id;
    bool sameGroup = true;
    for (auto* s : files)
    {
        listenLength = juce::jmax (listenLength, s->audio.seconds());
        sameGroup = sameGroup && s->name.group == files.front()->name.group;
        id << String::toHexString ((juce::int64) s->audio.audioHash);
    }
    if (files.size() == 1)
        wave.show (files.front()->audio.overview, StemList::colourOf (*files.front()), id, StemList::partsOf (*files.front()));
    else if (! files.empty())
        wave.show (combine (files, listenLength), look::groupColour (sameGroup ? files.front()->name.group : String(), true), "all" + String (id.hashCode64()));
}

/** Call this when what there is to hear may have changed. Playback goes on from the same moment. */
void MainComponent::updateListening()
{
    showWave();
    applyLoop();
    if (player.isPlaying())
        play();
    updatePlayback();
}

void MainComponent::updatePlayback()
{
    playButton.setPlaying (player.isPlaying());
    follower.setPlaying (player.isPlaying());
    if (exportView.isVisible())
        return;         // the rest can't be seen
    if (player.isPlaying() && ! hearsReference())
    {
        meterFall.stopTimer();
        if (const auto levels = player.takeLevels(); mixing() && levels.main.samples > 0)
        {
            mixer.setLevels (levels);
            if (trying() && placing())
                places.addLevels (levels);
            if (mixer.isTooLoud() && ! toldTooLoud)
            {
                toldTooLoud = true;
                setStatus ("Main is too loud, so you may hear it distort, just as in your DAW. " + String (trying() ? "You can pull it down when you are done here." : "Pull Main or the loudest faders down."), look::Tone::warning);
            }
        }
        else if (mixing() && player.isWaiting())
            mixer.setLevels ({});       // they fall, as nothing is heard
    }
    else if (mixing() && ! meterFall.isTimerRunning())
        meterFall.startTimerHz (30);
    const auto now = juce::jmin (player.getPosition(), listenLength);
    wave.setPlayhead (listenLength > 0 ? now / listenLength : 0.0);
    wave.setLength (listenLength);
    const auto place = [this] (double seconds) { return listenLength > 0 ? juce::jlimit (0.0, 1.0, seconds / listenLength) : 0.0; };
    wave.setLoop ({ place (loopStart), place (loopEnd) }, loopButton.getToggleState());
    stems.setPlayhead (listenLength > 0 && (player.isPlaying() || now > 0) ? now : -1.0);
    cuts.setPlayhead (listenLength > 0 && (player.isPlaying() || now > 0) ? now : -1.0);
    if (aligning())
    {
        align.timeline.setPlayhead (listenLength > 0 && (player.isPlaying() || now > 0) ? now : -1.0, player.isPlaying());
        align.timeline.setLoop ({ loopStart, juce::jmax (loopStart, loopEnd) }, loopButton.getToggleState());
    }
    playTime.setText (player.isWaiting() ? String ("Loading...") : formatTime (now) + " / " + formatTime (listenLength), juce::dontSendNotification);
}

ExportView::Song MainComponent::songToExport() const
{
    ExportView::Song song;
    song.name = session->folder.getFileName();
    song.folder = destination;
    song.replaces = destination.isDirectory();
    for (auto& f : session->files)
        if (f.audio.readable)
        {
            song.stems.push_back ({ StemList::colourOf (f).clay, f.audio.seconds() });
            song.fakeStereo += f.audio.stereo == StereoKind::identical;
            song.moved += f.shift != 0;
        }
    const auto count = countCuts (*session);
    song.cutStems = count.stems;
    song.clips = count.clips;
    return song;
}

void MainComponent::showExport()
{
    if (busy || trying() || ! hasSession() || exportView.isVisible())
        return;
    stems.finishRenaming (true);
    exportView.setVisible (true);
    exportView.open (songToExport());
    updateControls();
}

void MainComponent::closeExport()
{
    if (busy)
        return;
    exportView.setVisible (false);
    updateControls();
    updatePlayback();
    if (! isShowing())
        return;
    if (mixing())
        mixer.grabKeyboardFocus();
    else
        stems.focusList();
}

void MainComponent::startExport()
{
    if (busy || trying() || ! hasSession())
        return;

    const auto wanted = exportView.getOptions();
    const auto gets = findDaw (wanted.daw).gets;
    ExportOptions options;
    options.songFile = gets == Daw::Gets::dawproject;
    options.reaperFile = gets == Daw::Gets::reaperFile;
    options.printMix = wanted.printMix && gets == Daw::Gets::stems;
    options.roughMix = wanted.roughMix;
    options.mixSheet = wanted.mixSheet;
    options.fakeStereoToMono = wanted.mono;
    options.cuts = wanted.cuts;
    options.onProgress = progressReporter ("Exporting");
    options.shouldStop = [this] { return waitsOrStops(); };

    // What the final check noted for later goes on the mix sheet.
    const bool listens = options.mixSheet && follower.get() == nullptr;
    if (listens)
        follower.follow (nullptr, false);       // the export does it now
    else if (options.mixSheet)
        options.notes = notesForLater (checkMix (*session, *follower.get(), targets));

    // Nothing replaces the session while busy, so the worker can read it safely.
    start ("Exporting...", [safe = SafePointer<MainComponent> (this), stemsToExport = session.get(), to = destination, options, listens,
                            onListen = progressReporter ("Listening to your mix"), levelTargets = targets]
    {
        auto now = options;
        if (listens)
        {
            const auto measured = measureMix (*stemsToExport, false, [&] (double p) { onListen (juce::roundToInt (p * 100.0), 100, {}); }, options.shouldStop);
            if (! options.shouldStop())
                now.notes = notesForLater (checkMix (*stemsToExport, measured, levelTargets));
        }
        auto result = std::make_shared<ExportResult> (exportSession (*stemsToExport, to, now));
        juce::MessageManager::callAsync ([safe, result]
        {
            if (safe == nullptr)
                return;
            safe->showExportResult (*result);
            safe->finish();
        });
    });
}

void MainComponent::showExportResult (const ExportResult& r)
{
    if (r.error.isNotEmpty())
        return setStatus (r.error + ".", r.error.startsWith ("Stopped") ? look::Tone::soft : look::Tone::error);

    lastExport = r.folder;
    ExportView::Result shown;
    shown.daw = exportView.getOptions().daw;
    if (r.succeeded())
        memory.wasExported (*session, findDaw (shown.daw).id);
    shown.folder = r.folder;
    shown.songFile = r.songFile;
    shown.roughMix = r.roughMix;
    shown.mixSheet = r.mixSheet;

    int mono = 0, silenced = 0, cutStems = 0, clips = 0, trimmed = 0, widths = 0, flipped = 0, moved = 0, off = 0;
    for (auto& f : r.files)
    {
        mono += f.madeMono;
        trimmed += ! juce::exactlyEqual (f.trim, 0.0f);
        widths += f.changesWidth();
        flipped += f.flippedLeft || f.flippedRight;
        moved += f.shift != 0;
        silenced += ! f.muted.empty();
        cutStems += ! f.parts.empty();
        clips += (int) f.parts.size();
        off += f.off;
        if (f.error.isEmpty() && ! f.off)
            shown.stems.add (r.folder.getChildFile (f.fileName).getFullPathName());
    }
    const auto failed = r.numFailed(), all = (int) r.files.size();
    shown.title << (failed > 0 ? String (all - failed) + " of " : String()) << all << (all == 1 ? " stem" : " stems") << " exported";

    // What needs attention comes first.
    String& text = shown.text;
    if (r.songFileError.isNotEmpty())   text << "No song file: " << r.songFileError << ". ";
    if (r.roughMixError.isNotEmpty())   text << "No rough mix: " << r.roughMixError << ". ";
    if (failed > 0)                     text << "See \"MixPrep report.txt\" for the ones that failed. ";
    if (r.previousInUse)                text << "The last export is still open in another program, so this one is in \"" << r.folder.getFileName() << "\". ";
    if (r.songFile.hasFileExtension ("rpp") && r.songFile.getFileNameWithoutExtension() != session->folder.getFileName())
        text << "You saved the last song in Reaper, so that one stays, and this one is \"" << r.songFile.getFileName() << "\". ";
    if (off > 0)                        text << off << (off == 1 ? " muted stem is" : " muted stems are") << " in the folder \"Muted\". ";

    juce::StringArray changes;
    if (trimmed > 0)    changes.add (String (trimmed) + " trimmed");
    if (widths > 0)     changes.add (String (widths) + " with another width");
    if (flipped > 0)    changes.add (String (flipped) + " with polarity flipped");
    if (moved > 0)      changes.add (String (moved) + " lined up");
    if (mono > 0)       changes.add (String (mono) + " made mono");
    if (silenced > 0)   changes.add (String (silenced) + " with silence between the parts");
    if (cutStems > 0)   changes.add (String (cutStems) + " cut into " + String (clips) + (clips == 1 ? " clip" : " clips"));
    if (! changes.isEmpty())
        text << changes.joinIntoString (", ") << ". ";
    if (r.replacedPrevious)
        text << "The last export was replaced.";
    text = text.trim();
    if (text.isEmpty())
        text = r.folder.getFileName();
    shown.tone = ! r.succeeded() ? look::Tone::error : r.previousInUse ? look::Tone::warning : look::Tone::good;

    setStatus (shown.title + ". " + (text == r.folder.getFileName() ? String() : text), shown.tone);
    busy = false;       // the view shows the result from here on
    exportView.setWorking (false);
    exportView.show (shown);
    watchLoading (LoadingCard::When::later);        // it can also be opened from its folder
}

/** A song file has all its audio inside. The other kinds load as fast as a DAW opens anything. */
void MainComponent::watchLoading (LoadingCard::When when)
{
    if (const auto* r = exportView.getResult(); r != nullptr && findDaw (r->daw).gets == Daw::Gets::dawproject && r->songFile != File())
        loadingCard.watch (r->songFile, r->songFile.getFileNameWithoutExtension(), findDaw (r->daw), when);
}

void MainComponent::openInDaw()
{
    const auto* r = exportView.getResult();
    if (r == nullptr)
        return;
    const auto name = findDaw (r->daw).inText();
    if (! r->songFile.existsAsFile())
        return exportView.tell ("The song file isn't there any more. Export it again.", look::Tone::error);
    if (! findDaw (r->daw).opensSong)
        return r->songFile.revealToUser();
    player.pause();
    const auto program = dawIcons.getShortcut (r->daw);
    const bool started = program != File() ? juce::Process::openDocument (program.getFullPathName(), r->songFile.getFullPathName().quoted())
                                           : r->songFile.startAsProcess();
    if (started)
        watchLoading (LoadingCard::When::now);
    exportView.tell (started ? "Opening it in " + name + "..." : "It didn't open. Drag it into " + name + " instead.", started ? look::Tone::text : look::Tone::warning);
}

//==============================================================================
void MainComponent::chooseStems()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose the folder with your stems",
                                                   File (settings.getValue ("lastFolder", File::getSpecialLocation (File::userMusicDirectory).getFullPathName())));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& c)
    {
        if (const auto folder = c.getResult(); folder.isDirectory())
        {
            settings.setValue ("lastFolder", folder.getParentDirectory().getFullPathName());
            openFolder (folder);
        }
    });
}

void MainComponent::chooseDestination()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose where to put the export folder", destination.getParentDirectory());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& c)
    {
        // A folder of its own inside the chosen one, so an export never spreads over, say, the Desktop.
        if (const auto parent = c.getResult(); parent.isDirectory() && hasSession())
        {
            destination = exportFolderIn (parent, *session);
            updateControls();
        }
    });
}

File MainComponent::usualDestination (const Session& s) const
{
    // Exports can't go into the folder with the stems, so then they go next to it.
    if (const auto path = settings.getValue ("exportFolder"); File::isAbsolutePath (path))
        if (const File parent (path); parent.isDirectory() && parent != s.folder && ! parent.isAChildOf (s.folder))
            return exportFolderIn (parent, s);
    return suggestExportFolder (s);
}

void MainComponent::chooseExportFolder()
{
    const auto now = settings.getValue ("exportFolder");
    chooser = std::make_unique<juce::FileChooser> ("Choose a folder for all exports", File::isAbsolutePath (now) ? File (now) : File::getSpecialLocation (File::userMusicDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& c)
    {
        if (const auto folder = c.getResult(); folder.isDirectory())
            setExportFolder (folder);
    });
}

void MainComponent::setExportFolder (const File& folder)
{
    settings.setValue ("exportFolder", folder == File() ? String() : folder.getFullPathName());
    if (hasSession() && ! busy)
    {
        destination = usualDestination (*session);
        updateControls();
    }
    updateSettings();
}

String MainComponent::describeProblems()
{
    ProblemDetails d;
    d.window << getWidth() << " x " << getHeight();
    if (const auto* screen = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()))
    {
        const auto size = screen->userBounds * screen->scale;
        d.window << ", on a screen of " << juce::roundToInt (size.getWidth()) << " x " << juce::roundToInt (size.getHeight()) << " at " << juce::roundToInt (screen->scale * 100) << "%";
    }
    auto& output = player.getOutput();
    if (const auto now = output.getTarget(); now.name.isNotEmpty())
    {
        const auto info = output.describe (now.name);
        d.sound << now.name << ", " << info.channels << " outputs" << (info.rate > 0 ? ", " + formatRate (info.rate) : String());
    }
    else
        d.sound = "no output was found";
    d.song = session.get();
    d.daw = findDaw (exportView.getOptions().daw).name;
    d.messages = lastProblems;
    return describeProblem (d);
}

void MainComponent::setStatus (const String& text, look::Tone tone)
{
    // The polarity question shares this line, so its buttons go away together with it.
    if (! problems.empty() && ! std::exchange (askingPolarity, false))
    {
        problems.clear();
        mixer.setHighlighted ({});
        resized();
    }
    statusTone = tone;
    if (tone == look::Tone::warning || tone == look::Tone::error)
    {
        // It can be the one from before, back after something else was shown for a moment.
        if (lastProblems.isEmpty() || ! lastProblems[lastProblems.size() - 1].endsWith ("  " + text))
            lastProblems.add (juce::Time::getCurrentTime().formatted ("%H:%M  ") + text);
        if (lastProblems.size() > 20)
            lastProblems.remove (0);
    }
    if (busy)
        exportView.setMessage (text, tone);
    home.setMessage (hasSession() ? String() : text, tone);
    status.setColour (juce::Label::textColourId, look::colourFor (tone));
    status.setText (text, juce::dontSendNotification);
    status.setTooltip (text);
    if (mixing())
        repaint (status.getBounds().expanded (16, 2));      // the glass behind it is as wide as the text
}

String MainComponent::infoAbout (const StemFile& s) const
{
    auto info = "From " + s.relativePath;
    if (s.audio.readable)
        info << "\n" << formatTime (s.audio.seconds()) << ", " << formatRate (s.audio.sampleRate) << ", " << s.audio.bitDepth
             << (s.audio.isFloat ? "-bit float, " : "-bit, ")
             << (s.audio.channels == 1 ? String ("mono") : s.audio.channels == 2 ? String ("stereo") : String (s.audio.channels) + " channels");
    if (! s.parts.empty())
        info << ", " << (int) s.parts.size() << (s.parts.size() == 1 ? " clip" : " clips");
    if (s.shift != 0)
        info << ", " << shiftText (s.shift, s.audio.sampleRate);
    return info;
}

void MainComponent::updateDetails()
{
    const auto selected = selectedFiles();
    const auto* s = selected.size() == 1 ? &session->files[(size_t) selected[0]] : nullptr;
    int usable = 0;
    for (auto f : selected)
        usable += session->files[(size_t) f].audio.readable;

    String name, info, text;
    const bool guess = s != nullptr && s->audio.readable && s->name.confidence == Confidence::guess;
    if (s != nullptr)
    {
        juce::StringArray lines;
        for (auto& i : s->issues)
            lines.add (i.message + (i.message.endsWithChar ('.') ? "" : "."));
        if (guess)
            lines.add ("MixPrep put this in " + groupName (*session, s->name.group) + ", but isn't sure.");
        if (s->audio.readable && s->name.confidence == Confidence::unsorted)
            lines.add ("There's no instrument in the name that MixPrep knows.");
        name = s->audio.readable ? s->name.cleanName : s->file.getFileName();
        info = infoAbout (*s);
        text = lines.isEmpty() ? String ("No problems found.") : lines.joinIntoString ("\n");
    }
    else if (hasSession())
    {
        name = selected.empty() ? String ("Pick a stem") : String ((int) selected.size()) + " stems";
        text = selected.empty() ? "Click one to see its details. Double-click a name to change it, and drag stems to reorder them or move them to another group."
                                : "Drag them to another place, or change their group.";
    }
    updateListening();

    stemName.setText (name, juce::dontSendNotification);
    stemName.setTooltip (name);
    stemInfo.setText (info, juce::dontSendNotification);
    stemInfo.setTooltip (s != nullptr ? s->relativePath : String());
    notes.setText (text, juce::dontSendNotification);
    notes.setTooltip (s != nullptr && ! s->issues.empty() ? text : String());
    confirmButton.setButtonText (guess ? "Yes, " + groupName (*session, s->name.group) + " is right" : String());
    confirmButton.setVisible (guess && ! mixing() && ! aligning());
    confirmButton.setEnabled (! busy && ! trying());
    stemColour.setVisible (hasSession() && ! mixing() && ! aligning() && usable > 0);
    stemColour.setEnabled (! busy && ! trying());
    if (usable > 0)
        stemColour.setColour (StemList::colourOf (session->files[(size_t) selected[0]]).clay);
    renameButton.setEnabled (! busy && ! trying() && usable == 1 && selected.size() == 1);
    groupButton.setEnabled (! busy && ! trying() && usable > 0);
    resized();
    repaint();
}

void MainComponent::updateControls()
{
    const bool loaded = hasSession();
    for (auto* c : std::initializer_list<juce::Component*> { &stemsButton, &mixerButton, &undoButton, &resetButton })
        c->setVisible (loaded);
    menuButton.setVisible (loaded);
    settingsButton.setVisible (! loaded && ! busy);
    helpButton.setVisible (! loaded && ! busy);
    home.setVisible (! loaded);
    home.setWorking (busy);
    for (auto* c : std::initializer_list<juce::Component*> { &stemName, &stemInfo, &notes, &renameButton, &groupButton })
        c->setVisible (loaded && ! mixing() && ! aligning());
    for (auto* c : std::initializer_list<juce::Component*> { &stems, &target, &targetButton, &showButton })
        c->setVisible (loaded && ! mixing() && ! cutting() && ! aligning());
    for (auto* c : std::initializer_list<juce::Component*> { &checkButton, &cutButton, &alignButton })
        c->setVisible (loaded && ! mixing() && ! cutting());
    for (auto* c : std::initializer_list<juce::Component*> { &align.timeline, &align.panel, &align.list })
        c->setVisible (aligning());
    cuts.setVisible (cutting());
    cutPanel.setVisible (cutting());
    status.setVisible (loaded && ! cutting() && ! aligning());
    checkButton.setEnabled (! aligning());
    cutButton.setEnabled (! busy && ! aligning());
    alignButton.setEnabled (! busy);
    alignButton.setToggleState (aligning(), juce::dontSendNotification);
    for (auto* b : { &levelsButton, &panButton, &polarityButton, &monoButton, &originalButton, &referenceButton, &finalButton, &busButton })
    {
        b->setVisible (mixing() && ! trying());
        b->setEnabled (! busy);
    }
    mixer.setVisible (mixing());
    mixer.setEditable (! busy && ! trying());
    mixer.setOnlyMain (trying());
    levels.setVisible (trying() && tool == Tool::levels);
    places.setVisible (trying() && placing());
    referenceView.setVisible (showsReference());
    finalCheck.setVisible (showsFinalCheck());
    finalCheck.setEditable (! busy);
    if (exportView.isVisible() ? ! busy : showsReference() || showsFinalCheck())
        follower.follow (session.get(), originalButton.getToggleState() && ! showsFinalCheck() && ! exportView.isVisible());
    references.setActive (showsReference());
    updateReference();
    updateFinalCheck();
    exportView.setWorking (busy);
    if (exportView.isVisible() && ! busy)
        exportView.setSong (songToExport());
    for (auto* c : std::initializer_list<juce::Component*> { &menuButton, &targetButton, &exportButton })
        c->setEnabled (! busy);
    undoButton.setEnabled (! busy && ! trying() && ! undoSteps.empty());
    resetButton.setEnabled (! busy && ! trying() && loaded && (mixing() ? ! isNeutral (*session) : editsToJson (*session, false) != editsToJson (*suggested, false)));
    resetButton.setTooltip (mixing() ? "Puts everything in the mixer back at zero" : "Goes back to the names, groups, order and colours that MixPrep suggests for this folder, without cuts or moves");
    stems.setEditable (! busy);

    progressBar.setVisible (busy);
    stopButton.setVisible (busy);
    exportButton.setVisible (loaded && ! busy && ! trying());
    showButton.setEnabled (! busy && (lastExport.isDirectory() || destination.isDirectory()));
    target.setText ("Exports to " + destination.getFileName(), juce::dontSendNotification);
    target.setTooltip (destination.getFullPathName() + (destination.isDirectory() ? "\nReplaces the last export" : ""));
    updateDetails();
}

//==============================================================================
void MainComponent::resized()
{
    glass.clear();
    logo = tabs = listenTabs = {};
    const bool canListen = ! stemsToPlay().empty();
    for (auto* c : std::initializer_list<juce::Component*> { &wave, &playButton, &loopButton, &volume, &playTime })
        c->setVisible (canListen);
    for (auto* b : { &selectedButton, &songButton })
        b->setVisible (canListen && ! mixing() && ! aligning());
    playTime.setVisible (false);
    waveFold.setVisible (canListen && mixing());
    flipButton.setVisible (false);
    leaveButton.setVisible (false);
    status.setJustificationType (mixing() ? juce::Justification::centredLeft : juce::Justification::centredTop);
    exportView.setBounds (getLocalBounds());
    settingsView.setBounds (getLocalBounds());
    helpView.setBounds (getLocalBounds());
    auto area = getLocalBounds().reduced (24, 20);

    // Buttons are larger than they look, because they hold their own shadow.
    auto top = area.removeFromTop (52);
    logo = top.removeFromLeft (52);
    top.removeFromLeft (16);
    if (hasSession())
    {
        menuButton.setBounds (top.removeFromRight (50).expanded (6, 0));
        top.removeFromRight (12);
    }
    themeSwitch.setBounds (top.removeFromRight (58).withSizeKeepingCentre (58, 32));
    top.removeFromRight (14);
    if (! hasSession())
    {
        placeClay (helpButton, top.removeFromRight (108).withSizeKeepingCentre (108, 44));
        top.removeFromRight (14);
        placeClay (settingsButton, top.removeFromRight (136).withSizeKeepingCentre (136, 44));
        top.removeFromRight (14);
        title.setBounds (top);
        home.setBounds (area.withTrimmedTop (16));
        for (auto& panel : home.getPanels())
            glass.push_back (panel.translated (home.getX(), home.getY()));
        auto working = home.getWorkingArea().translated (home.getX(), home.getY()).reduced (6, 0);
        stopButton.setBounds (working.removeFromRight (100).withSizeKeepingCentre (106, 56));
        progressBar.setBounds (working.withSizeKeepingCentre (working.getWidth(), 34));
        if (splash != nullptr)
        {
            splash->setBounds (getLocalBounds());
            splash->setPlaces (glass, logo);
        }
        return;
    }

    const bool narrow = getWidth() < 1100;
    const int stepWidth = narrow ? 72 : 84;
    resetButton.setBounds (top.removeFromRight (stepWidth).expanded (6, 0));
    top.removeFromRight (narrow ? 6 : 10);
    undoButton.setBounds (top.removeFromRight (stepWidth).expanded (6, 0));
    top.removeFromRight (narrow ? 8 : 14);
    const auto titleWidth = (int) std::ceil (juce::GlyphArrangement::getStringWidth (title.getFont(), title.getText())) + 6;
    const bool cutIsShort = getWidth() < 1180;
    const int checkWidth = narrow ? 102 : 116, cutWidth = cutIsShort ? 62 : 120, alignWidth = narrow ? 70 : 84, gap = narrow ? 6 : 10;
    cutButton.setButtonText (cutIsShort ? "Cut" : "Cut silence");
    title.setBounds (top.removeFromLeft (juce::jmin (titleWidth, top.getWidth() - (mixing() || cutting() ? 186 : 186 + checkWidth + cutWidth + alignWidth + 3 * gap))));
    top.removeFromLeft (16);
    tabs = top.removeFromLeft (170).withSizeKeepingCentre (170, 46);
    auto inTabs = tabs;
    stemsButton.setBounds (inTabs.removeFromLeft (85).withTrimmedBottom (-2));
    mixerButton.setBounds (inTabs.withTrimmedBottom (-2));
    top.removeFromLeft (gap);
    checkButton.setBounds (top.removeFromLeft (checkWidth).expanded (6, 0));
    top.removeFromLeft (gap);
    cutButton.setBounds (top.removeFromLeft (cutWidth).expanded (6, 0));
    top.removeFromLeft (gap);
    alignButton.setBounds (top.removeFromLeft (alignWidth).expanded (6, 0));
    if (mixing())
        return layOutMixer (area);

    area.removeFromTop (16);
    auto right = area.removeFromRight (344);
    area.removeFromRight (18);
    glass.push_back (area);
    stems.setBounds (area.reduced (10, 12));
    cuts.setBounds (area.reduced (14, 12));

    if (aligning())
    {
        align.timeline.setBounds (area.reduced (14, 12));
        auto below = right.removeFromBottom (juce::jlimit (184, juce::jmax (184, juce::jmin (330, right.getHeight() - 486)), align.list.wantedHeight() + 28));
        right.removeFromBottom (16);
        glass.push_back (right);
        glass.push_back (below);
        align.list.setBounds (below.reduced (18, 14).withTrimmedBottom (-4));
        align.panel.setBounds (right.reduced (18, right.getHeight() < 420 ? 12 : 18));
        wave.setVisible (false);
        auto row = align.panel.getListenArea();
        const auto size = juce::jmin (54, row.getHeight());
        playButton.setBounds (row.removeFromLeft (size).withSizeKeepingCentre (size + 6, size + 6));
        row.removeFromLeft (8);
        loopButton.setBounds (row.removeFromLeft (40).withSizeKeepingCentre (40, 40));
        volume.setBounds (row.removeFromRight (108).withSizeKeepingCentre (108, 32));
        playTime.setBounds (row.withTrimmedLeft (8).withSizeKeepingCentre (row.getWidth() - 8, 22));
        playTime.setVisible (canListen);
        return;
    }

    auto bottom = right.removeFromBottom (juce::jlimit (206, 232, right.getHeight() - 220));
    right.removeFromBottom (16);
    glass.push_back (right);
    glass.push_back (bottom);

    bottom = bottom.reduced (20, 14);
    cutPanel.setBounds (bottom);
    target.setBounds (bottom.removeFromTop (22).reduced (4, 0));
    const auto pair = [] (juce::Rectangle<int> row, juce::Button& a, juce::Button& b, float share)
    {
        a.setBounds (row.removeFromLeft (row.proportionOfWidth (share)).withTrimmedRight (5).expanded (6, 0));
        b.setBounds (row.withTrimmedLeft (5).expanded (6, 0));
    };
    const bool tight = bottom.getHeight() < 180;
    pair (bottom.removeFromTop (tight ? 46 : 50), showButton, targetButton, 0.5f);
    const auto action = bottom.removeFromTop (tight ? 64 : 70);
    exportButton.setBounds (action.expanded (6, 0));
    auto working = action;
    stopButton.setBounds (working.removeFromRight (96).withSizeKeepingCentre (96, 56));
    progressBar.setBounds (working.withSizeKeepingCentre (working.getWidth(), 36));
    bottom.removeFromTop (4);
    status.setBounds (bottom);

    right = right.reduced (18, 18);
    // In a low window the question comes first; a double-click still renames.
    const bool replaceRename = confirmButton.isVisible() && right.getHeight() < 200;
    renameButton.setVisible (! replaceRename);
    pair (right.removeFromBottom (54), replaceRename ? confirmButton : renameButton, groupButton, replaceRename ? 0.54f : 0.44f);
    if (confirmButton.isVisible() && ! replaceRename)
        confirmButton.setBounds (right.removeFromBottom (54).expanded (6, 0));

    auto infoHeight = stemInfo.getText().isEmpty() ? 0 : 40;
    if (canListen)
    {
        // The button lies half on the waveform. In a low window they are side by side instead.
        const int room = right.getHeight() - (44 + 36 + infoHeight + 10 + 44);
        if (room >= 60)
        {
            const auto large = right.removeFromTop (juce::jmin (132, room));
            wave.setBounds (large);
            playButton.setBounds (large.getX() + 14, large.getBottom() - 32, 64, 64);
            loopButton.setBounds (playButton.getRight() + 8, large.getBottom() - 32, 40, 40);
            volume.setBounds (large.getRight() - 10 - 140, large.getBottom() - 34, 140, 32);
            const auto below = right.removeFromTop (44);
            listenTabs = below.withTrimmedLeft (below.getWidth() - 144).withTrimmedTop (6).withHeight (32);
            playTime.setBounds (below.withTrimmedLeft (86).withTrimmedRight (144 + 4).withTrimmedTop (11).withHeight (22));
            playTime.setVisible (true);
        }
        else
        {
            auto row = right.removeFromTop (46);
            loopButton.setVisible (false);      // no room; L still works
            volume.setVisible (false);
            playButton.setBounds (row.removeFromLeft (46));
            listenTabs = row.removeFromRight (144).withSizeKeepingCentre (144, 32);
            wave.setBounds (row.withTrimmedLeft (10).withTrimmedRight (10));
            right.removeFromTop (4);
            right.removeFromBottom (6);
            if (right.getHeight() < 36 + 40 + 10 + 22)
                infoHeight = 0;
        }
    }
    auto inListenTabs = listenTabs;
    selectedButton.setBounds (inListenTabs.removeFromLeft (84).withTrimmedBottom (-2));
    songButton.setBounds (inListenTabs.withTrimmedBottom (-2));
    auto nameRow = right.removeFromTop (juce::jlimit (32, 36, right.getHeight() / 2));
    if (stemColour.isVisible())
    {
        stemColour.setBounds (nameRow.removeFromRight (34).withSizeKeepingCentre (30, 30));
        nameRow.removeFromRight (8);
    }
    stemName.setBounds (nameRow);
    stemInfo.setBounds (right.removeFromTop (infoHeight));
    right.removeFromTop (juce::jlimit (0, 10, right.getHeight() - 24));
    notes.setBounds (right);
}

void MainComponent::layOutMixer (juce::Rectangle<int> area)
{
    repaint();      // buttons that go away leave their shadows otherwise
    area.removeFromTop (8);
    const auto toolsTop = area.getY();
    auto tools = area.removeFromTop (52);
    const auto place = [&tools] (juce::Button& b, int width)
    {
        b.setBounds (tools.removeFromLeft (width).expanded (6, 0));
        tools.removeFromLeft (10);
    };
    const bool narrow = getWidth() < 1200;
    levelsButton.setButtonText (narrow ? "Levels" : "Set levels");
    panButton.setButtonText (narrow ? "Panning" : "Set panning");
    polarityButton.setButtonText (narrow ? "Polarity" : "Check polarity");
    originalButton.setButtonText (narrow ? "Original" : "Compare original");
    place (levelsButton, narrow ? 82 : 112);
    place (panButton, narrow ? 92 : 124);
    place (polarityButton, narrow ? 92 : 140);
    place (monoButton, 72);
    place (originalButton, narrow ? 94 : 162);
    place (referenceButton, 108);
    place (finalButton, 116);
    place (busButton, narrow ? 84 : 96);
    exportButton.setBounds (tools.removeFromRight (juce::jmin (190, tools.getWidth())).expanded (6, 0));
    auto working = exportButton.getBounds().withLeft (juce::jmax (tools.getX(), exportButton.getRight() - 340));
    stopButton.setBounds (working.removeFromRight (96));
    progressBar.setBounds (working.withSizeKeepingCentre (working.getWidth(), 34));

    const bool tight = getHeight() < 740;
    const bool folded = waveFold.getToggleState() && playButton.isVisible();
    waveFold.setTitle (folded ? "Show the song" : "Hide the song");
    waveFold.setTooltip (folded ? "Show the song, to go to another place in it or to choose a loop" : "Hide the song, for longer faders. The Stems view shows it too.");
    auto message = area.removeFromBottom (folded ? 46 : tight ? 34 : 40);
    if (folded)
    {
        // What is needed to listen lies next to the message.
        playButton.setBounds (message.removeFromLeft (46));
        message.removeFromLeft (6);
        loopButton.setBounds (message.removeFromLeft (40).withSizeKeepingCentre (40, 40));
        message.removeFromLeft (6);
        playTime.setBounds (message.removeFromLeft (92).withSizeKeepingCentre (92, 22));
        playTime.setVisible (true);
        message.removeFromLeft (6);
        volume.setBounds (message.removeFromRight (MixerView::mainWidth).withSizeKeepingCentre (MixerView::mainWidth, 34));
        message.removeFromRight (8);
        waveFold.setBounds (message.removeFromRight (34).withSizeKeepingCentre (46, 46));
        message.removeFromRight (8);
        wave.setVisible (false);
    }
    if (! problems.empty() && ! busy)
    {
        for (auto* b : { &leaveButton, &flipButton })
        {
            b->setVisible (true);
            b->setBounds (message.removeFromRight (96).withSizeKeepingCentre (108, 50));
            message.removeFromRight (8);
        }
    }
    status.setBounds (message.withTrimmedLeft (14).withTrimmedRight (4));

    if (! folded)
    {
        auto listen = area.removeFromBottom (tight ? 48 : 60).withTrimmedBottom (tight ? 0 : 4);
        playButton.setBounds (listen.removeFromLeft (listen.getHeight()));
        listen.removeFromLeft (8);
        loopButton.setBounds (listen.removeFromLeft (44).withSizeKeepingCentre (44, 44));
        listen.removeFromLeft (12);
        volume.setBounds (listen.removeFromRight (MixerView::mainWidth).withSizeKeepingCentre (MixerView::mainWidth, 34));
        listen.removeFromRight (8);
        waveFold.setBounds (listen.removeFromRight (34).withSizeKeepingCentre (46, 46));
        listen.removeFromRight (2);
        playTime.setBounds (listen.removeFromRight (92).withSizeKeepingCentre (92, 22));
        playTime.setVisible (playButton.isVisible());
        wave.setBounds (listen.withTrimmedRight (12).reduced (0, 4));
    }

    area.removeFromTop (tight ? 4 : 8);
    area.removeFromBottom (tight ? 8 : 14);
    auto strips = area;
    glass.push_back (strips.removeFromRight (MixerView::mainWidth));
    strips.removeFromRight (16);
    if (showsReference() || showsFinalCheck())
    {
        glass.push_back (strips.removeFromRight (sidePanelWidth()));
        referenceView.setBounds (glass.back());
        finalCheck.setBounds (glass.back());
        strips.removeFromRight (16);
    }
    glass.push_back (strips);
    mixer.setRoom (showsReference() || showsFinalCheck() ? sidePanelWidth() + 16 : 0);
    mixer.setBounds (area.withTrimmedLeft (12).withTrimmedTop (10).withTrimmedBottom (8));
    if (trying())
        (placing() ? (juce::Component&) places : levels).setBounds (glass.back().withTop (toolsTop));
}

void MainComponent::paint (juce::Graphics& g)
{
    backdrop.draw (g, glass);

    look::logo (g, logo);

    if (! hasSession())
        return;

    look::well (g, tabs, 23.0f, look::theme().groove);
    if (mixing() && status.getText().isNotEmpty())
    {
        // The message is outside the panels here, so it gets a piece of glass to be read on.
        int width = 0;
        for (auto& line : juce::StringArray::fromLines (status.getText()))
            width = juce::jmax (width, (int) std::ceil (juce::GlyphArrangement::getStringWidth (status.getFont(), line)));
        const auto area = status.getBounds().withWidth (juce::jmin (width, status.getWidth())).expanded (14, 0).toFloat();
        g.setColour (look::theme().glass);
        g.fillRoundedRectangle (area, 14.0f);
    }
    if (! listenTabs.isEmpty())
        look::well (g, listenTabs, 16.0f, look::theme().groove);
}

void MainComponent::paintOverChildren (juce::Graphics& g)
{
    if (! dragging || ! (hasSession() || settingsView.isVisible() || helpView.isVisible()))
        return;
    g.setColour (look::theme().accent);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (6.0f), look::glassRadius - 2.0f, 4.0f);
}

//==============================================================================
/** Dropping files instead of their folder is an easy slip, so that opens the folder they are in. */
static File folderFrom (const juce::StringArray& paths)
{
    if (paths.isEmpty())
        return {};
    const File f (paths[0]);
    return f.isDirectory() ? f : f.getParentDirectory();
}

bool MainComponent::isInterestedInFileDrag (const juce::StringArray& paths)  { return ! busy && ! paths.isEmpty() && ! exportView.isDraggingOut(); }
void MainComponent::setDragging (bool is)
{
    dragging = is;
    home.setDragging (is);
    repaint();
}

void MainComponent::fileDragEnter (const juce::StringArray&, int, int)
{
    splash = nullptr;
    setDragging (true);
}

void MainComponent::fileDragExit (const juce::StringArray&)     { setDragging (false); }

void MainComponent::filesDropped (const juce::StringArray& paths, int, int)
{
    setDragging (false);
    openFolder (folderFrom (paths));
}
