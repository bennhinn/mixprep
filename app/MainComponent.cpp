#include "MainComponent.h"
#include "Report.h"

using namespace mixprep;
using juce::File;
using juce::String;

MainComponent::MainComponent (juce::PropertiesFile& p) : settings (p)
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

    for (auto* b : { &openButton, &allButton, &checkButton, &selectedButton, &songButton, &undoButton, &resetButton, &confirmButton, &renameButton, &groupButton,
                     &targetButton, &showButton, &exportButton, &stopButton })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setPaintingIsUnclipped (true);       // shadows fade out beyond the button
        addAndMakeVisible (b);
    }
    for (auto* b : { &allButton, &checkButton })
    {
        b->getProperties().set ("tab", true);
        b->setRadioGroupId (1);
        b->setClickingTogglesState (true);
        b->onClick = [this] { stems.setOnlyToCheck (checkButton.getToggleState()); };
    }
    allButton.setToggleState (true, juce::dontSendNotification);
    for (auto* b : { &selectedButton, &songButton })
    {
        b->getProperties().set ("tab", true);
        b->setRadioGroupId (2);
        b->setClickingTogglesState (true);
    }
    (settings.getBoolValue ("wholeSong") ? songButton : selectedButton).setToggleState (true, juce::dontSendNotification);
    stems.setWholeSong (wholeSong());
    songButton.onStateChange = [this]
    {
        if (settings.getBoolValue ("wholeSong") == wholeSong())
            return;
        settings.setValue ("wholeSong", wholeSong());
        stems.setWholeSong (wholeSong());
        updateDetails();
    };
    selectedButton.setTooltip ("Play only the stems you select in the list");
    songButton.setTooltip ("Play all stems together, with mute and solo in the list");
    checkButton.setTooltip ("Stems with a note, or where MixPrep isn't sure of the group");
    openButton.onClick = [this] { chooseStems(); };
    targetButton.onClick = [this] { chooseDestination(); };
    exportButton.onClick = [this] { startExport(); };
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
    resetButton.setTooltip ("Goes back to the names, groups and order that MixPrep suggests for this folder");
    showButton.setTooltip ("Opens the export folder");
    stopButton.onClick = [this]
    {
        worker.signalThreadShouldExit();
        setStatus ("Stopping after this file...", look::Tone::soft);
    };

    const auto addToggle = [this] (juce::ToggleButton& t, const char* key, bool initially, const String& tip)
    {
        t.setToggleState (settings.getBoolValue (key, initially), juce::dontSendNotification);
        t.setTooltip (tip);
        t.setMouseClickGrabsKeyboardFocus (false);
        t.onClick = [this, &t, key] { settings.setValue (key, t.getToggleState()); };
        addAndMakeVisible (t);
    };
    addToggle (songToggle, "songFile", true, "Also writes a .dawproject file with a folder track and a bus for each group. "
                                             "It needs about as much disk space again as the stems.");
    addToggle (monoToggle, "mono", false, "Only for stereo files whose two sides are the same.\nSome DAWs play a mono file in the centre a little quieter.");
    addToggle (muteToggle, "mute", false, "Silences hiss or hum in gaps of 1 second or more. Nothing moves, and it skips a file when it isn't sure.");

    addToggle (openingToggle, "opening", true, "Plays when MixPrep starts. A click or a key skips it.");
    openingToggle.onClick = [this]
    {
        settings.setValue ("opening", openingToggle.getToggleState());
        playOpening();      // turning it on shows it
    };

    stems.onSelectionChange = [this] { updateDetails(); };
    stems.onRename = [this] (int file, const String& name) { renameStem (file, name); };
    stems.onMove = [this] (const std::vector<int>& files, const String& group, int before) { moveStems (files, group, before); };
    stems.onHeardChange = [this] { updateListening(); };
    addAndMakeVisible (stems);
    addAndMakeVisible (progressBar);
    addAndMakeVisible (themeSwitch);
    themeSwitch.onClick = [this]
    {
        stems.finishRenaming (true);
        settings.setValue ("dark", themeSwitch.getToggleState());
        applyTheme();
    };
    themeSwitch.setToggleState (settings.getBoolValue ("dark", false), juce::dontSendNotification);
    addChildComponent (wave);
    addChildComponent (playButton);     // in front of the waveform
    playButton.onClick = [this] { togglePlayback(); };
    wave.onSeek = [this] (double where)
    {
        player.seek (where * listenLength);
    };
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

    setWantsKeyboardFocus (true);
    setOpaque (true);
    auto size = juce::Rectangle<int> (1280, 860);
    if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        size = size.getIntersection (display->userBounds.toNearestInt().withZeroOrigin().withTrimmedBottom (40));
    setSize (size.getWidth(), size.getHeight());
    applyTheme();
    updateControls();
}

void MainComponent::applyTheme()
{
    look::setDark (themeSwitch.getToggleState());
    if (auto* l = dynamic_cast<MixPrepLook*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
        l->applyTheme();

    stemInfo.setColour (juce::Label::textColourId, look::theme().soft);
    status.setColour (juce::Label::textColourId, look::colourFor (statusTone));
    for (auto* b : { &exportButton, &confirmButton })
    {
        b->setColour (juce::TextButton::buttonColourId, b == &exportButton ? look::coral : look::mint);
        b->setColour (juce::TextButton::textColourOffId, b == &exportButton ? look::coralInk : look::ink);
    }
    scene = {};
    applyThemeToWindow();
    if (auto* top = getTopLevelComponent())
    {
        top->sendLookAndFeelChange();
        top->repaint();
    }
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
    worker.stopThread (-1);
    stems.setSession (nullptr);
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

void MainComponent::finish()
{
    busy = false;
    updateControls();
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
            safe->setStatus (verb + ", " + String (100 * done / juce::jmax (1, total)) + "%:  " + name, look::Tone::text);
        });
    };
}

void MainComponent::playOpening()
{
    if (! openingToggle.getToggleState() || ! systemWantsAnimations() || hasSession() || busy)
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

void MainComponent::openFolder (const File& folder)
{
    if (busy)
        return;
    splash = nullptr;

    stems.finishRenaming (true);
    player.reset();
    lastExport = File();
    ScanOptions options;
    options.onProgress = progressReporter ("Checking");
    options.shouldStop = [this] { return worker.threadShouldExit(); };

    start ("Looking for stems...", [safe = SafePointer<MainComponent> (this), this, folder, options]
    {
        auto result = std::make_shared<Session> (scanFolder (folder, NamingRules::builtIn(), options));
        const bool stopped = worker.threadShouldExit();
        juce::MessageManager::callAsync ([safe, result, stopped]
        {
            if (safe == nullptr)
                return;
            if (stopped)
                safe->setStatus ("Stopped.", look::Tone::soft);
            else if (result->files.empty())
                safe->setStatus ("There are no audio files in " + result->folder.getFileName() + ".", look::Tone::warning);
            else
                safe->showSession (std::move (*result));
            safe->finish();
            if (! stopped)
                safe->stems.scrollToTop();      // only works once the list has its size
            if (safe->isShowing())
                safe->stems.focusList();        // so Space and the arrow keys work right away
        });
    });
}

void MainComponent::showSession (Session&& s)
{
    stems.setSession (nullptr);
    stems.forgetMutes();
    session = std::make_unique<Session> (std::move (s));
    suggested = std::make_unique<Session> (*session);
    undoSteps.clear();
    redoSteps.clear();
    const bool restored = editsFile().existsAsFile() && applyEdits (*session, editsFile().loadFileAsString())
                            && editsToJson (*session) != editsToJson (*suggested);
    hasEdits = restored;
    allButton.setToggleState (true, juce::dontSendNotification);
    stems.setOnlyToCheck (false);
    stems.setSession (session.get(), { 0 });
    openButton.setButtonText ("Open another folder");
    destination = suggestExportFolder (*session);
    updateCounts();

    if (! session->issues.empty())
        setStatus (session->issues.front().message, look::Tone::warning);
    else if (restored)
        setStatus ("Your earlier changes to this folder are back. Reset removes them.", look::Tone::text);
    else
        setStatus ("Ready to export.\nYour original files are never changed.", look::Tone::soft);
    updateDetails();
}

void MainComponent::updateCounts()
{
    int toCheck = 0, usable = 0, fakeStereo = 0;
    for (auto& f : session->files)
    {
        toCheck += StemList::needsCheck (f);
        usable += f.audio.readable;
        fakeStereo += f.audio.stereo == StereoKind::identical;
    }
    title.setText (session->folder.getFileName(), juce::dontSendNotification);
    title.setTooltip (session->folder.getFullPathName());
    allButton.setButtonText ("All " + String ((int) session->files.size()));
    checkButton.setButtonText ("To check " + String (toCheck));
    exportButton.setButtonText ("Export " + String (usable) + (usable == 1 ? " stem" : " stems"));
    monoToggle.setButtonText ("Fake stereo to mono" + (fakeStereo > 0 ? " (" + String (fakeStereo) + ")" : String()));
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
    for (auto f : stems.getSelectedFiles())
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
    if (busy || ! hasSession() || from.empty())
        return;
    const auto paths = selectedPaths();
    stems.setSession (nullptr);
    to.push_back (std::move (*session));
    *session = std::move (from.back());
    from.pop_back();
    sessionChanged (indicesOf (paths));
}

void MainComponent::resetEdits()
{
    stems.finishRenaming (false);
    if (busy || ! hasSession() || ! hasEdits)
        return;
    const auto paths = selectedPaths();
    auto previous = *session;
    *session = *suggested;
    edited (std::move (previous), indicesOf (paths));
    setStatus ("Back to the suggested names, groups and order. Undo brings your changes back.", look::Tone::text);
}

void MainComponent::sessionChanged (const std::vector<int>& selection)
{
    const auto edits = editsToJson (*session);
    hasEdits = edits != editsToJson (*suggested);

    const auto file = editsFile();
    const bool saved = hasEdits ? file.getParentDirectory().createDirectory() && file.replaceWithText (edits)
                                : file.deleteFile();
    if (saved)
        setStatus ("Ready to export.\nYour original files are never changed.", look::Tone::soft);
    else
        setStatus ("Your changes will be exported, but couldn't be saved for the next time you open this folder.", look::Tone::warning);

    stems.setSession (session.get(), selection);
    updateCounts();
    updateDetails();
    updateControls();
}

File MainComponent::editsFile() const
{
    const auto id = String::toHexString (session->folder.getFullPathName().hashCode64());
    return settings.getFile().getSiblingFile ("Edits").getChildFile (id + ".json");
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    const auto command = juce::ModifierKeys::commandModifier;
    if (key == juce::KeyPress ('z', command, 0))
        swapSession (undoSteps, redoSteps);
    else if (key == juce::KeyPress ('y', command, 0) || key == juce::KeyPress ('z', command | juce::ModifierKeys::shiftModifier, 0))
        swapSession (redoSteps, undoSteps);
    else if (key == juce::KeyPress::spaceKey && hasSession())
        togglePlayback();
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
        if (session->files[(size_t) i].audio.readable && (wholeSong() || std::find (selected.begin(), selected.end(), i) != selected.end()))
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
    Player::Stems wanted;
    for (auto* s : stemsToPlay())
        wanted.push_back ({ s->file, s->audio.seconds(), ! wholeSong() || stems.isHeard (*s) });
    if (wanted.empty())
        return player.pause();
    if (const auto error = player.play (wanted, wholeSong()); error.isNotEmpty())
        setStatus ("Can't play this. " + error + ".", look::Tone::warning);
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

/** Call this when what there is to hear may have changed. Playback goes on from the same moment. */
void MainComponent::updateListening()
{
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
        wave.show (files.front()->audio.overview, StemList::colourOf (*files.front()), id);
    else if (! files.empty())
        wave.show (combine (files, listenLength), look::groupColour (sameGroup ? files.front()->name.group : String(), true), "all" + String (id.hashCode64()));

    if (player.isPlaying())
        play();
    updatePlayback();
}

void MainComponent::updatePlayback()
{
    playButton.setPlaying (player.isPlaying());
    const auto now = juce::jmin (player.getPosition(), listenLength);
    wave.setPlayhead (listenLength > 0 ? now / listenLength : 0.0);
    stems.setPlayhead (listenLength > 0 && (player.isPlaying() || now > 0) ? now : -1.0);
    playTime.setText (formatTime (now) + " / " + formatTime (listenLength), juce::dontSendNotification);
}

void MainComponent::startExport()
{
    if (busy || ! hasSession())
        return;

    stems.finishRenaming (true);
    ExportOptions options;
    options.songFile = songToggle.getToggleState();
    options.fakeStereoToMono = monoToggle.getToggleState();
    options.muteGaps = muteToggle.getToggleState();
    options.onProgress = progressReporter ("Exporting");
    options.shouldStop = [this] { return worker.threadShouldExit(); };

    // Nothing replaces the session while busy, so the worker can read it safely.
    start ("Exporting...", [safe = SafePointer<MainComponent> (this), stemsToExport = session.get(), to = destination, options]
    {
        auto result = std::make_shared<ExportResult> (exportSession (*stemsToExport, to, options));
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
    {
        setStatus (r.error + ".", r.error.startsWith ("Stopped") ? look::Tone::soft : look::Tone::error);
        return;
    }

    lastExport = r.folder;
    int mono = 0, muted = 0;
    for (auto& f : r.files)
    {
        mono += f.madeMono;
        muted += ! f.muted.empty();
    }
    const auto failed = r.numFailed();
    String text;
    text << "Exported " << (int) r.files.size() - failed << " of " << (int) r.files.size() << " stems";
    if (mono > 0)               text << ", " << mono << " made mono";
    if (muted > 0)              text << ", " << muted << " with noise silenced";
    text << ".";
    if (r.replacedPrevious)     text << " The last export was replaced.";
    if (failed > 0)             text << " See \"MixPrep report.txt\" for the ones that failed.";
    if (r.songFileError.isNotEmpty())
        text << " No song file: " << r.songFileError << ".";
    if (r.previousInUse)
        text << " The last export is still open in another program, so this one is in \"" << r.folder.getFileName() << "\".";

    setStatus (text, r.succeeded() ? (r.previousInUse ? look::Tone::warning : look::Tone::good) : look::Tone::error);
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
            destination = parent.getChildFile (suggestExportFolder (*session).getFileName());
            updateControls();
        }
    });
}

void MainComponent::setStatus (const String& text, look::Tone tone)
{
    statusTone = tone;
    status.setColour (juce::Label::textColourId, look::colourFor (tone));
    status.setText (text, juce::dontSendNotification);
    status.setTooltip (text);
}

void MainComponent::updateDetails()
{
    const auto selected = stems.getSelectedFiles();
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
            lines.add ("MixPrep put this in " + s->name.group + ", but isn't sure.");
        if (s->audio.readable && s->name.confidence == Confidence::unsorted)
            lines.add ("There's no instrument in the name that MixPrep knows.");
        name = s->audio.readable ? s->name.cleanName : s->file.getFileName();
        info = "From " + s->relativePath;
        if (s->audio.readable)
            info << "\n" << formatTime (s->audio.seconds()) << ", " << formatRate (s->audio.sampleRate) << ", " << s->audio.bitDepth
                 << (s->audio.isFloat ? "-bit float, " : "-bit, ")
                 << (s->audio.channels == 1 ? String ("mono") : s->audio.channels == 2 ? String ("stereo") : String (s->audio.channels) + " channels");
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
    confirmButton.setButtonText (guess ? "Yes, " + s->name.group + " is right" : String());
    confirmButton.setVisible (guess);
    confirmButton.setEnabled (! busy);
    renameButton.setEnabled (! busy && usable == 1 && selected.size() == 1);
    groupButton.setEnabled (! busy && usable > 0);
    resized();
    repaint();
}

void MainComponent::updateControls()
{
    const bool loaded = hasSession();
    for (auto* c : std::initializer_list<juce::Component*> { &title, &stems, &allButton, &checkButton, &undoButton, &resetButton, &stemName, &stemInfo, &notes,
                                                             &renameButton, &groupButton, &target, &targetButton, &showButton, &songToggle, &monoToggle, &muteToggle })
        c->setVisible (loaded);
    for (auto* c : std::initializer_list<juce::Component*> { &openButton, &targetButton, &exportButton, &songToggle, &monoToggle, &muteToggle })
        c->setEnabled (! busy);
    undoButton.setEnabled (! busy && ! undoSteps.empty());
    resetButton.setEnabled (! busy && hasEdits);
    stems.setEditable (! busy);

    progressBar.setVisible (busy);
    stopButton.setVisible (busy);
    openButton.setVisible (loaded || ! busy);
    openingToggle.setVisible (! loaded && ! busy);
    exportButton.setVisible (loaded && ! busy);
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
    for (auto* c : std::initializer_list<juce::Component*> { &wave, &playButton, &playTime, &selectedButton, &songButton })
        c->setVisible (canListen);
    playTime.setVisible (false);
    auto area = getLocalBounds().reduced (24, 20);
    themeSwitch.setBounds (area.getRight() - 58, area.getY() + 10, 58, 32);

    if (! hasSession())
    {
        const auto panel = area.withSizeKeepingCentre (juce::jmin (620, area.getWidth()), juce::jmin (400, area.getHeight()));
        glass.push_back (panel);
        auto inside = panel.reduced (40, 34);
        logo = inside.removeFromTop (72).withSizeKeepingCentre (72, 72);
        inside.removeFromTop (106);             // the two lines of text
        openButton.setBounds (inside.removeFromTop (66).withSizeKeepingCentre (240, 66));
        auto working = openButton.getBounds().withSizeKeepingCentre (400, 60);
        stopButton.setBounds (working.removeFromRight (100));
        progressBar.setBounds (working.withSizeKeepingCentre (working.getWidth(), 34));
        inside.removeFromTop (14);
        status.setBounds (inside);
        openingToggle.setBounds (area.removeFromBottom (36).removeFromRight (222));
        if (splash != nullptr)
        {
            splash->setBounds (getLocalBounds());
            splash->setPlaces (panel, logo);
        }
        return;
    }

    // Buttons are larger than they look, because they hold their own shadow.
    auto top = area.removeFromTop (52);
    logo = top.removeFromLeft (52);
    top.removeFromLeft (16);
    top.removeFromRight (58 + 14);          // the theme switch
    openButton.setBounds (top.removeFromRight (198).expanded (6, 4));
    top.removeFromRight (14);
    resetButton.setBounds (top.removeFromRight (84).expanded (6, 0));
    top.removeFromRight (10);
    undoButton.setBounds (top.removeFromRight (84).expanded (6, 0));
    top.removeFromRight (14);
    const auto titleWidth = (int) std::ceil (juce::GlyphArrangement::getStringWidth (title.getFont(), title.getText())) + 6;
    title.setBounds (top.removeFromLeft (juce::jmin (titleWidth, top.getWidth() - 236)));
    top.removeFromLeft (16);
    tabs = top.removeFromLeft (220).withSizeKeepingCentre (220, 46);
    auto inTabs = tabs.reduced (0, 0);
    allButton.setBounds (inTabs.removeFromLeft (88).withTrimmedBottom (-2));
    checkButton.setBounds (inTabs.withTrimmedBottom (-2));

    area.removeFromTop (16);
    auto right = area.removeFromRight (344);
    area.removeFromRight (18);
    glass.push_back (area);
    stems.setBounds (area.reduced (10, 12));

    auto bottom = right.removeFromBottom (juce::jlimit (316, 346, right.getHeight() - 220));
    right.removeFromBottom (16);
    glass.push_back (right);
    glass.push_back (bottom);

    bottom = bottom.reduced (20, 12);
    for (auto* t : { &songToggle, &monoToggle, &muteToggle })
        t->setBounds (bottom.removeFromTop (36));
    bottom.removeFromTop (6);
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
            const auto below = right.removeFromTop (44);
            listenTabs = below.withTrimmedLeft (below.getWidth() - 144).withTrimmedTop (6).withHeight (32);
            playTime.setBounds (below.withTrimmedLeft (86).withTrimmedRight (144 + 4).withTrimmedTop (11).withHeight (22));
            playTime.setVisible (true);
        }
        else
        {
            auto row = right.removeFromTop (46);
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
    stemName.setBounds (right.removeFromTop (juce::jlimit (32, 36, right.getHeight() / 2)));
    stemInfo.setBounds (right.removeFromTop (infoHeight));
    right.removeFromTop (juce::jlimit (0, 10, right.getHeight() - 24));
    notes.setBounds (right);
}

void MainComponent::paint (juce::Graphics& g)
{
    // A new size means drawing every soft shape again, so while the size changes they are drawn plainly.
    if (! scene.isNull() && sceneSize != getLocalBounds() && ! look::quick)
        look::quick = true;
    if (look::quick && sceneSize != getLocalBounds())
        startTimer (120);

    const auto scale = juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor()) * (look::quick ? 0.5f : 1.0f);
    if (scene.isNull() || ! juce::approximatelyEqual (scale, sceneScale) || sceneGlass != glass || sceneSize != getLocalBounds())
    {
        scene = look::scene (getWidth(), getHeight(), scale, glass);
        sceneScale = scale;
        sceneGlass = glass;
        sceneSize = getLocalBounds();
    }
    g.drawImageTransformed (scene, juce::AffineTransform::scale (1.0f / scale));

    look::logo (g, logo);

    if (! hasSession())
    {
        auto text = glass.front().reduced (24, 0).withY (logo.getBottom() + 18).withHeight (46);
        g.setFont (look::font (32.0f, true));
        look::embossedText (g, dragging ? "Let go to open it" : "Drop a folder of stems here", text, juce::Justification::centred);
        g.setFont (look::font (16.0f));
        g.setColour (look::theme().soft);
        g.drawText ("Your original files are never changed", text.translated (0, 40).withHeight (26), juce::Justification::centred);
        return;
    }

    look::well (g, tabs, 23.0f, look::theme().groove);
    if (! listenTabs.isEmpty())
        look::well (g, listenTabs, 16.0f, look::theme().groove);
}

void MainComponent::timerCallback()
{
    stopTimer();
    look::quick = false;
    repaint();
}

void MainComponent::paintOverChildren (juce::Graphics& g)
{
    if (! dragging)
        return;
    g.setColour (look::coral);
    for (auto& panel : hasSession() ? std::vector<juce::Rectangle<int>> { getLocalBounds().reduced (4) } : glass)
        g.drawRoundedRectangle (panel.toFloat().reduced (2.0f), look::glassRadius - 2.0f, 4.0f);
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

bool MainComponent::isInterestedInFileDrag (const juce::StringArray& paths)  { return ! busy && ! paths.isEmpty(); }
void MainComponent::fileDragEnter (const juce::StringArray&, int, int)      { splash = nullptr; dragging = true; repaint(); }
void MainComponent::fileDragExit (const juce::StringArray&)                 { dragging = false; repaint(); }

void MainComponent::filesDropped (const juce::StringArray& paths, int, int)
{
    dragging = false;
    repaint();
    openFolder (folderFrom (paths));
}
