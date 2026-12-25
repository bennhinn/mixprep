#pragma once
#include "ColourPicker.h"
#include "PageView.h"
#include "Player.h"

/** The settings, in four pages. Whoever owns it keeps the values and does what is asked. */
class SettingsView final : public PageView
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

    void open (const Values&);
    void setValues (const Values&);
    /** Outputs came or went. */
    void outputsChanged();

    std::function<void()> onUsualGroupColours, onExportNextToStems, onChooseExportFolder, onShowSongFolder, onClearSongs;
    std::function<void (Look)> onLook;
    std::function<void (std::optional<juce::Colour>)> onAppColour;
    /** While dragging through colours, done is false. */
    std::function<void (const juce::String& group, std::optional<juce::Colour>, bool done)> onGroupColour;
    std::function<void (bool)> onOpening, onLastSong;
    std::function<void (const juce::String& daw)> onDaw;
    /** Returns what went wrong, or an empty string. */
    std::function<juce::String (const SoundOutput::Choice&)> onOutput;

private:
    struct Page;
    struct SoundPage;
    struct LookPage;
    struct ExportPage;
    struct SongsPage;

    DawIcons& icons;
    Player& player;
    Values values;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsView)
};
