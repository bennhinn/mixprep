#include "MainComponent.h"

using namespace mixprep;
using juce::File;
using juce::String;

MainComponent::MainComponent (juce::PropertiesFile& p) : settings (p)
{
    title.setText ("MixPrep", juce::dontSendNotification);
    title.setFont (look::font (22.0f, true));
    summary.setFont (look::font (15.0f));
    summary.setColour (juce::Label::textColourId, look::dim);
    details.setFont (look::font (14.0f));
    details.setJustificationType (juce::Justification::topLeft);
    target.setFont (look::font (14.0f));
    target.setColour (juce::Label::textColourId, look::dim);
    status.setFont (look::font (15.0f));
    for (auto* l : { &title, &summary, &details, &target, &status })
        addAndMakeVisible (l);

    exportButton.setColour (juce::TextButton::buttonColourId, look::accent.darker (0.25f));
    exportButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    for (auto* b : { &openButton, &targetButton, &exportButton, &showButton, &stopButton })
        addAndMakeVisible (b);
    openButton.onClick = [this] { chooseStems(); };
    targetButton.onClick = [this] { chooseDestination(); };
    exportButton.onClick = [this] { startExport(); };
    showButton.onClick = [this] { lastExport.startAsProcess(); };
    stopButton.onClick = [this]
    {
        worker.signalThreadShouldExit();
        setStatus ("Stopping after this file...", look::dim);
    };

    const auto addToggle = [this] (juce::ToggleButton& t, const char* key, bool initially, const String& tip)
    {
        t.setToggleState (settings.getBoolValue (key, initially), juce::dontSendNotification);
        t.setTooltip (tip);
        t.onClick = [this, &t, key] { settings.setValue (key, t.getToggleState()); };
        addAndMakeVisible (t);
    };
    addToggle (songToggle, "songFile", true, "Also writes a .dawproject file with a folder track and a bus for each group. "
                                             "It needs about as much disk space again as the stems.");
    addToggle (monoToggle, "mono", false, "Only for stereo files whose two sides are the same.\nSome DAWs play a mono file in the centre a little quieter.");
    addToggle (muteToggle, "mute", false, "Silences hiss or hum in gaps of 1 second or more. Nothing moves, and it skips a file when it isn't sure.");

    stems.onSelectionChange = [this] { updateDetails(); };
    addAndMakeVisible (stems);
    addAndMakeVisible (progressBar);
    progressBar.setPercentageDisplay (false);

    setSize (1120, 740);
    updateControls();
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
    setStatus (text, look::text);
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
            safe->setStatus (verb + " " + String (done + 1) + " of " + String (total) + ":  " + name, look::text);
        });
    };
}

void MainComponent::openFolder (const File& folder)
{
    if (busy)
        return;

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
                safe->setStatus ("Stopped.", look::dim);
            else if (result->files.empty())
                safe->setStatus ("There are no audio files in " + result->folder.getFileName() + ".", look::warning);
            else
                safe->showSession (std::move (*result));
            safe->finish();
            if (! stopped)
                safe->stems.scrollToTop();      // only works once the list has its size
        });
    });
}

void MainComponent::showSession (Session&& s)
{
    stems.setSession (nullptr);
    session = std::make_unique<Session> (std::move (s));
    stems.setSession (session.get());
    destination = suggestExportFolder (*session);

    int flagged = 0, unusable = 0, unsure = 0, fakeStereo = 0;
    for (auto& f : session->files)
    {
        flagged += f.audio.readable && ! f.issues.empty();
        unusable += ! f.audio.readable;
        unsure += f.audio.readable && f.name.confidence != Confidence::sure;
        fakeStereo += f.audio.stereo == StereoKind::identical;
    }
    juce::StringArray parts { String ((int) session->files.size()) + (session->files.size() == 1 ? " stem" : " stems") };
    if (flagged > 0)    parts.add (String (flagged) + " with notes");
    if (unsure > 0)     parts.add (String (unsure) + " to check for the right group");
    if (unusable > 0)   parts.add (String (unusable) + " can't be used");
    summary.setText (session->folder.getFileName() + ":  " + parts.joinIntoString (", "), juce::dontSendNotification);
    monoToggle.setButtonText ("Fake stereo to mono (" + String (fakeStereo) + ")");

    if (session->issues.empty())
        setStatus ("Ready to export. Your original files are never changed.", look::dim);
    else
        setStatus (session->issues.front().message, look::warning);
    updateDetails();
}

void MainComponent::startExport()
{
    if (busy || ! hasSession())
        return;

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
        setStatus (r.error + ".", r.error.startsWith ("Stopped") ? look::dim : look::error);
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

    setStatus (text, r.succeeded() ? (r.previousInUse ? look::warning : look::good) : look::error);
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

void MainComponent::setStatus (const String& text, juce::Colour colour)
{
    status.setColour (juce::Label::textColourId, colour);
    status.setText (text, juce::dontSendNotification);
    status.setTooltip (text);
}

void MainComponent::updateDetails()
{
    juce::StringArray lines;
    auto colour = look::dim;
    if (auto* s = stems.getSelected())
    {
        for (auto& i : s->issues)
            lines.add (i.message);
        if (s->audio.readable && s->name.confidence == Confidence::guess)
            lines.add ("The group is a guess");
        if (s->audio.readable && s->name.confidence == Confidence::unsorted)
            lines.add ("No known instrument in the name");
        if (! lines.isEmpty())
            colour = look::text;
        lines.insert (0, s->relativePath + (lines.isEmpty() ? ":  no problems found" : ":"));
    }
    else if (hasSession())
        lines.add ("Click a stem to see all its notes.");
    details.setColour (juce::Label::textColourId, colour);
    details.setText (lines.joinIntoString ("  -  ").replace (":  -  ", ":  "), juce::dontSendNotification);
}

void MainComponent::updateControls()
{
    const bool loaded = hasSession();
    for (auto* c : std::initializer_list<juce::Component*> { &stems, &summary, &details, &target, &targetButton, &exportButton, &songToggle, &monoToggle, &muteToggle })
        c->setVisible (loaded);
    for (auto* c : std::initializer_list<juce::Component*> { &openButton, &targetButton, &exportButton, &songToggle, &monoToggle, &muteToggle })
        c->setEnabled (! busy);

    progressBar.setVisible (busy);
    stopButton.setVisible (busy);
    showButton.setVisible (! busy && lastExport.isDirectory());
    target.setText ("Exports to:  " + destination.getFullPathName() + (destination.isDirectory() ? "   (replaces the last export)" : ""),
                    juce::dontSendNotification);
    resized();
    repaint();
}

//==============================================================================
void MainComponent::resized()
{
    auto area = getLocalBounds().reduced (20, 16);
    auto top = area.removeFromTop (36);
    title.setBounds (top.removeFromLeft (120));

    if (! hasSession())
    {
        auto bottom = area.removeFromBottom (36);
        if (busy)
        {
            stopButton.setBounds (bottom.removeFromRight (90));
            bottom.removeFromRight (12);
            progressBar.setBounds (bottom.removeFromRight (220).withSizeKeepingCentre (220, 14));
            bottom.removeFromRight (12);
        }
        status.setBounds (bottom);
        openButton.setBounds (area.withSizeKeepingCentre (200, 38).translated (0, 56));
        return;
    }

    openButton.setBounds (top.removeFromRight (170));
    top.removeFromRight (12);
    summary.setBounds (top);
    area.removeFromTop (12);

    auto bottom = area.removeFromBottom (38);
    exportButton.setBounds (bottom.removeFromRight (130));
    bottom.removeFromRight (12);
    if (stopButton.isVisible())
    {
        stopButton.setBounds (bottom.removeFromRight (90));
        bottom.removeFromRight (12);
        progressBar.setBounds (bottom.removeFromRight (200).withSizeKeepingCentre (200, 14));
        bottom.removeFromRight (12);
    }
    else if (showButton.isVisible())
    {
        showButton.setBounds (bottom.removeFromRight (180));
        bottom.removeFromRight (12);
    }
    status.setBounds (bottom);

    area.removeFromBottom (8);
    auto options = area.removeFromBottom (30);
    songToggle.setBounds (options.removeFromLeft (390));
    monoToggle.setBounds (options.removeFromLeft (230));
    muteToggle.setBounds (options.removeFromLeft (300));

    auto where = area.removeFromBottom (32);
    targetButton.setBounds (where.removeFromRight (100).reduced (0, 2));
    target.setBounds (where);

    area.removeFromBottom (4);
    details.setBounds (area.removeFromBottom (44));
    area.removeFromBottom (4);
    stems.setBounds (area);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (look::background);

    if (! hasSession())
    {
        const auto zone = getLocalBounds().reduced (20, 16).withTrimmedTop (48).withTrimmedBottom (48).toFloat();
        g.setColour (dragging ? look::accent.withAlpha (0.12f) : look::panel);
        g.fillRoundedRectangle (zone, 10.0f);

        juce::Path outline, dashed;
        outline.addRoundedRectangle (zone.reduced (1.0f), 10.0f);
        const float dashes[] = { 7.0f, 6.0f };
        juce::PathStrokeType (1.5f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (dragging ? look::accent : look::dim.withAlpha (0.6f));
        g.fillPath (dashed);

        g.setColour (look::text);
        g.setFont (look::font (26.0f, true));
        const auto middle = zone.toNearestInt();
        g.drawText ("Drop a folder of stems here", middle.withSizeKeepingCentre (middle.getWidth(), 40).translated (0, -40), juce::Justification::centred);
        g.setColour (look::dim);
        g.setFont (look::font (16.0f));
        g.drawText ("Your original files are never changed", middle.withSizeKeepingCentre (middle.getWidth(), 24).translated (0, -4), juce::Justification::centred);
    }
    else if (dragging)
    {
        g.setColour (look::accent);
        g.drawRect (getLocalBounds(), 3);
    }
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
void MainComponent::fileDragEnter (const juce::StringArray&, int, int)      { dragging = true;  repaint(); }
void MainComponent::fileDragExit (const juce::StringArray&)                 { dragging = false; repaint(); }

void MainComponent::filesDropped (const juce::StringArray& paths, int, int)
{
    dragging = false;
    repaint();
    openFolder (folderFrom (paths));
}
