#pragma once
#include "AlignView.h"
#include "ColourPicker.h"
#include "CutView.h"
#include "Exporter.h"
#include "ExportView.h"
#include "LoadingCard.h"
#include "FinalCheckView.h"
#include "HelpView.h"
#include "HomeView.h"
#include "LevelsView.h"
#include "PanView.h"
#include "ReferenceView.h"
#include "MixerView.h"
#include "Player.h"
#include "SessionEditor.h"
#include "SettingsView.h"
#include "Splash.h"
#include "StemList.h"
#include "ThemeSwitch.h"
#include "WaveView.h"

class MainComponent final : public juce::Component,
                            public juce::FileDragAndDropTarget,
                            private juce::DarkModeSettingListener
{
public:
    explicit MainComponent (juce::PropertiesFile&);
    ~MainComponent() override;

    void openFolder (const juce::File&);
    /** Goes on with the last song when that is wanted, or shows the songs. */
    void begin();
    /** The window came back to the front. */
    void activated();

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    /** Lettering that stands out of the glass a little. */
    struct Heading final : juce::Label
    {
        void paint (juce::Graphics& g) override
        {
            g.setFont (getFont());
            look::embossedText (g, getText(), getLocalBounds(), getJustificationType(), look::theme().text, 0.85f, 1, getMinimumHorizontalScale() > 0 ? getMinimumHorizontalScale() : 1.0f);
        }
    };

    /** Runs scans and exports away from the window, so it stays responsive. */
    struct Worker final : juce::Thread
    {
        Worker() : Thread ("MixPrep worker") {}
        ~Worker() override      { stopThread (-1); }
        void run() override     { job(); }
        std::function<void()> job;
    };

    void start (const juce::String& status, std::function<void()> job);
    void finish();
    bool waitsOrStops() const;
    std::function<void (int, int, const juce::String&)> progressReporter (const juce::String& verb);
    /** What comes from the background when a folder was opened. */
    struct Loaded
    {
        mixprep::Session session, suggested;
        mixprep::SongMemory::Found found = mixprep::SongMemory::Found::nothing;
        juce::File was, destination;
    };
    /** Opens a folder. It can be the new place of a song, and something may have to be done first. */
    void load (const juce::File& folder, const juce::File& was = {}, std::function<bool()> prepare = {});
    void showSession (Loaded&&);
    /** Everything that plays or listens to this song ends. */
    void stopListening();
    /** Back to the start screen. The song is already saved. */
    void goHome();
    void showSongs();
    void findSong (const juce::File& song);
    void openDemo();
    void showMenu();
    /** The opening animation, unless it is turned off here or in the system. */
    void playOpening();
    /** The settings cover everything else too. */
    void showSettings();
    void closeSettings();
    /** The help goes in front of the settings, too. */
    void showHelp();
    void closeHelp();
    /** To what can be seen now. */
    void giveKeyboardBack();
    juce::String describeProblems();
    SettingsView::Values settingsValues() const;
    void updateSettings();
    /** The window for exporting covers everything else. */
    void showExport();
    void closeExport();
    ExportView::Song songToExport() const;
    void startExport();
    void openInDaw();
    void watchLoading (LoadingCard::When);
    void togglePlayback();
    void play();
    void updatePlayback();
    /** Turns the loop on for this section, and goes there. */
    void loopSection (double startSeconds, double endSeconds);
    void toggleLoop (bool on);
    void applyLoop();
    /** From the start of the loop, or of the song. */
    void replay();
    void updateListening();
    void showWave();
    std::vector<const mixprep::StemFile*> stemsToPlay() const;      // all, or the selected ones
    bool mixing() const     { return hasSession() && mixerButton.getToggleState(); }
    bool wholeSong() const  { return mixing() || (aligning() ? ! align.showsPair() : songButton.getToggleState()); }
    std::vector<int> selectedFiles() const  { return mixing() ? mixer.getSelectedFiles() : stems.getSelectedFiles(); }
    Player::Stems playerStems() const;
    void updateMix();
    void showView();
    void mixEdited (mixprep::Session previous);
    void toggleMute (const std::vector<int>& files);
    void chooseLevels (std::vector<int> stems = {});
    void choosePlaces();
    void chooseCuts();
    /** Looks for stems that recorded the same thing, and opens the window for lining them up. */
    void chooseAlign();
    void openAlign();
    void applyTrying();
    /** Keeps the levels or puts everything back. Does nothing when they aren't being set. */
    void stopTrying (bool keep);
    bool trying() const  { return beforeTrying != nullptr; }
    bool cutting() const { return trying() && tool == Tool::cuts; }
    bool aligning() const { return trying() && tool == Tool::align; }
    bool placing() const { return tool == Tool::places; }
    void applyCuts();
    juce::String cutsText() const;
    juce::String infoAbout (const mixprep::StemFile&) const;
    /** Changes what plays to the reference song, or back to the mix. Both keep their place and loop. */
    void listenToReference (bool);
    void addReference();
    void chooseReference (const std::function<void()>& change);
    bool hearsReference() const         { return player.isReference(); }
    bool showsReference() const         { return mixing() && ! trying() && referenceButton.getToggleState(); }
    bool showsFinalCheck() const        { return mixing() && ! trying() && finalButton.getToggleState(); }
    void updateFinalCheck();
    void markPoint (bool scroll);
    void listenToPoint (const mixprep::CheckPoint&);
    void setFine (const mixprep::CheckPoint&, bool fine);
    void updateReference();
    int sidePanelWidth() const;
    void checkPolarity();
    void showPolarityProblem();
    void answerPolarity (bool flip);
    void layOutMixer (juce::Rectangle<int>);
    void showExportResult (const mixprep::ExportResult&);
    void chooseStems();
    void chooseDestination();
    /** Where a song is exported to until the user picks another place for it. This can take a while. */
    juce::File usualDestination (const mixprep::Session&) const;
    void chooseExportFolder();
    void setExportFolder (const juce::File&);
    void renameStem (int file, const juce::String& name);
    bool editBuses (const std::function<bool (mixprep::Session&)>& change);
    void nameStem (int file, juce::Rectangle<int> onScreen);
    void nameGroup (const juce::String& group, juce::Rectangle<int> onScreen);
    void renameGroup (const juce::String& group, const juce::String& name);
    bool tellBusName (const juce::String& group, const juce::String& name);
    void nameNewBus (const std::vector<int>& files, juce::Rectangle<int> onScreen);
    void addBus (const juce::StringArray& paths, const juce::String& after, const juce::String& name);
    void showGroupMenu (const juce::String& group, juce::Rectangle<int> onScreen);
    void moveStems (const std::vector<int>& files, const juce::String& group, int before);
    void edited (mixprep::Session previous, const std::vector<int>& selection);
    void swapSession (std::vector<mixprep::Session>& from, std::vector<mixprep::Session>& to);
    void resetEdits();
    juce::StringArray selectedPaths() const;
    std::vector<int> indicesOf (const juce::StringArray& paths) const;
    void sessionChanged (const std::vector<int>& selection);
    void saveEdits();
    void updateCounts();
    void updateControls();
    void updateDetails();
    void setStatus (const juce::String&, look::Tone);
    void setDragging (bool);
    SettingsView::Look chosenLook() const;
    void setLook (SettingsView::Look);
    void darkModeSettingChanged() override;
    void applyTheme();
    /** For every song, also the one that is open. It isn't a step to undo. */
    void changeGroupColours (const std::function<void (mixprep::Session&)>&, bool keep);
    void chooseColour (const std::vector<int>& files, const juce::String& group, bool wholeGroup, juce::Rectangle<int> onScreen);
    void showColours();
    void applyThemeToWindow();
    void parentHierarchyChanged() override  { applyThemeToWindow(); }
    bool hasSession() const  { return session != nullptr; }

    juce::PropertiesFile& settings;
    const mixprep::SongMemory memory;
    std::unique_ptr<mixprep::Session> session, suggested;   // suggested = as scanned, before any edits
    std::vector<mixprep::Session> undoSteps, redoSteps;
    juce::File destination, lastExport;
    bool dragging = false, busy = false;
    double progress = 0;

    Heading title, stemName;
    juce::Label stemInfo, notes, playTime, target, status;
    StemList stems;
    MixerView mixer;
    std::unique_ptr<mixprep::Session> beforeChange;     // while a knob or fader moves
    LevelsView levels;
    PanView places;
    CutView cuts;
    CutPanel cutPanel;
    AlignTool align;
    std::optional<std::vector<mixprep::Together>> pairsFound;       // for this song
    enum class Tool { levels, places, cuts, align } tool = Tool::levels;      // what is being tried
    mixprep::LevelTargets targets;
    std::unique_ptr<mixprep::Session> beforeTrying;     // while levels, places, cuts or moves are being set
    std::vector<mixprep::PolarityProblem> problems;     // the first one is being shown
    bool askingPolarity = false;
    juce::TimedCallback meterFall { [this] { if (! mixer.rest()) meterFall.stopTimer(); } };
    Player player;
    MixFollower follower;       // these two come after the player, which they ask in the background
    References references { follower };
    ReferenceView referenceView { references, follower };
    FinalCheckView finalCheck;
    juce::String markedPoint;   // the one whose stems are marked in the mixer
    struct Loop { double start = 0, end = 0; bool on = false; } mixLoop, loopBefore;      // kept here while the reference plays, or stems are lined up
    juce::File lastReference;
    WaveView wave;
    PlayButton playButton;
    LoopButton loopButton;
    VolumeControl volume;
    FoldButton waveFold { "Song" };         // in the mixer: away with the waveform, for longer faders
    bool toldTooLoud = false;
    ThemeSwitch themeSwitch;
    MenuButton menuButton;
    SignButton settingsButton { "Settings", SignButton::gear }, helpButton { "Help", SignButton::question };      // on the start screen, where there is no menu
    ColourDot stemColour { "Colour" };
    look::Tone statusTone = look::Tone::text, toneBefore = look::Tone::text;
    juce::String statusBefore;
    juce::TextButton stemsButton { "Stems" }, mixerButton { "Mixer" }, checkButton, selectedButton { "Selected" }, songButton { "Song" }, undoButton { "Undo" }, resetButton { "Reset" },
                     confirmButton, renameButton { "Rename" }, groupButton { "Change group" },
                     targetButton { "Change folder" }, showButton { "Open folder" }, exportButton, stopButton { "Stop" },
                     cutButton { "Cut silence" }, alignButton { "Align" }, levelsButton { "Set levels" }, panButton { "Set panning" }, polarityButton { "Check polarity" }, monoButton { "Mono" }, originalButton { "Compare original" }, referenceButton { "Reference" }, finalButton { "Final check" }, busButton { "Add bus" },
                     flipButton { "Flip it" }, leaveButton { "Leave it" };
    juce::ProgressBar progressBar { progress };
    juce::TooltipWindow tooltips { this };

    double listenLength = 0;        // seconds
    double loopStart = 0, loopEnd = 0;      // seconds; stays when the loop is off
    juce::Rectangle<int> logo, tabs, listenTabs;
    std::vector<juce::Rectangle<int>> glass;
    look::Backdrop backdrop { *this };
    DawIcons dawIcons;
    HomeView home;
    ExportView exportView;
    LoadingCard loadingCard;
    SettingsView settingsView;
    HelpView helpView;
    juce::StringArray lastProblems;     // for a report, with the time
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<Splash> splash;
    Worker worker;      // last, so it stops before anything it uses goes away

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
