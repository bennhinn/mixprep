#pragma once
#include "ColourPicker.h"
#include "Controls.h"
#include "Player.h"
#include "ThemeSwitch.h"

/** The settings, in four pages. It covers everything else. Whoever owns it keeps the values and does what is asked. */
class SettingsView final : public juce::Component,
                           private juce::Timer
{
public:
    enum class Look { light, dark, system };
    struct Values
    {
        juce::String back;              // what the button at the top says
        Look look = Look::light;
        juce::String appColour;         // "#rrggbb", or none for the usual one
        std::map<juce::String, juce::String> groupColours;      // the same, by group
        bool opening = true, lastSong = false;
        juce::String daw;
        juce::File exportFolder;        // none: next to the stems
        bool exportFolderIsThere = true;
        int numSongs = 0;
    };

    SettingsView (DawIcons&, Player&);
    ~SettingsView() override;

    void open (const Values&);
    void setValues (const Values&);
    /** Outputs came or went. */
    void outputsChanged();

    std::function<void()> onClose, onUsualGroupColours, onExportNextToStems, onChooseExportFolder, onShowSongFolder, onClearSongs;
    std::function<void (Look)> onLook;
    std::function<void (std::optional<juce::Colour>)> onAppColour;
    /** While dragging through colours, done is false. */
    std::function<void (const juce::String& group, std::optional<juce::Colour>, bool done)> onGroupColour;
    std::function<void (bool)> onOpening, onLastSong;
    std::function<void (const juce::String& daw)> onDaw;
    /** Returns what went wrong, or an empty string. */
    std::function<juce::String (const SoundOutput::Choice&)> onOutput;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Page;
    struct SoundPage;
    struct LookPage;
    struct ExportPage;
    struct SongsPage;

    /** Goes to one of the pages. */
    struct Tab final : juce::Button
    {
        Tab (const juce::String& name, const char* drawing);
        void paintButton (juce::Graphics&, bool over, bool down) override;
        juce::Path icon;
    };

    void timerCallback() override;
    void show (int page);
    void layOutPage();

    DawIcons& icons;
    Player& player;
    Values values;

    juce::TextButton backButton;
    ThemeSwitch themeSwitch;
    std::vector<std::unique_ptr<Tab>> tabs;
    std::vector<std::unique_ptr<Page>> pages;
    int current = 0;
    juce::Viewport viewport;

    look::Backdrop backdrop { *this };
    std::vector<juce::Rectangle<int>> glass;
    juce::Rectangle<int> header;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsView)
};
