#pragma once
#include "Exporter.h"
#include "StemList.h"

class MainComponent final : public juce::Component,
                            public juce::FileDragAndDropTarget
{
public:
    explicit MainComponent (juce::PropertiesFile&);
    ~MainComponent() override;

    void openFolder (const juce::File&);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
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
    std::function<void (int, int, const juce::String&)> progressReporter (const juce::String& verb);
    void showSession (mixprep::Session&&);
    void startExport();
    void showExportResult (const mixprep::ExportResult&);
    void chooseStems();
    void chooseDestination();
    void updateControls();
    void updateDetails();
    void setStatus (const juce::String&, juce::Colour);
    bool hasSession() const  { return session != nullptr; }

    juce::PropertiesFile& settings;
    std::unique_ptr<mixprep::Session> session;
    juce::File destination, lastExport;
    bool dragging = false, busy = false;
    double progress = 0;

    juce::Label title, summary, details, target, status;
    StemList stems;
    juce::TextButton openButton { "Choose a folder..." }, targetButton { "Change..." }, exportButton { "Export" },
                     showButton { "Open export folder" }, stopButton { "Stop" };
    juce::ToggleButton songToggle { "Song file for Studio One, with folders and buses" },
                       monoToggle { "Fake stereo to mono" },
                       muteToggle { "Silence steady noise between parts" };
    juce::ProgressBar progressBar { progress };
    juce::TooltipWindow tooltips { this };
    std::unique_ptr<juce::FileChooser> chooser;
    Worker worker;      // last, so it stops before anything it uses goes away

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
