#pragma once
#include "DawIcons.h"
#include "Look.h"
#include <optional>

/** The window for taking the song to a DAW: first what goes along, then the finished files to drag into it.
    It covers everything else. Whoever owns it does the exporting. */
class ExportView final : public juce::Component
{
public:
    struct Options
    {
        juce::String daw;
        bool printMix = false, roughMix = true, mixSheet = true, mono = false, silence = false;
    };
    struct Song
    {
        struct Stem { juce::Colour colour; double seconds = 0; };
        juce::String name;
        std::vector<Stem> stems;        // that can be exported
        int fakeStereo = 0;
        juce::File folder;              // to export to
        bool replaces = false;          // there is an export already
        bool operator== (const Song&) const;
    };
    /** What there is to drag now. */
    struct Result
    {
        juce::String daw;
        juce::File folder, songFile, roughMix, mixSheet;
        juce::StringArray stems;        // whole paths, in the order of the song
        juce::String title, text;
        look::Tone tone = look::Tone::text;
    };

    /** The progress is watched while it works. */
    ExportView (DawIcons&, Options, double& progress);

    /** From the first page. */
    void open (const Song&);
    void setSong (const Song&);
    /** How many points of the final check need a look. Without a number it is still being measured. */
    void setFinalCheck (std::optional<int> points, double progress);
    void setWorking (bool);
    void setMessage (const juce::String&, look::Tone);
    void show (const Result&);
    /** The files belong to another song. */
    void forgetResult();
    const Result* getResult() const     { return result ? &*result : nullptr; }
    /** Instead of the text of the result. */
    void tell (const juce::String&, look::Tone);
    /** Without telling the owner. */
    void setDaw (const juce::String& id);

    const Options& getOptions() const   { return options; }
    bool isDraggingOut() const          { return draggingOut; }

    std::function<void()> onClose, onExport, onStop, onChangeFolder, onOpenFolder, onOpenInDaw, onFinalCheck, onOptions;

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct DawTile final : juce::Button
    {
        DawTile (const DawIcons& i, const mixprep::Daw& d) : Button (d.name), icons (i), daw (d) {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
        const DawIcons& icons;
        const mixprep::Daw& daw;
    };
    /** A switch with a line about what it does. */
    struct Switch final : juce::Button
    {
        explicit Switch (const juce::String& name) : Button (name)   { setClickingTogglesState (true); }
        void paintButton (juce::Graphics&, bool over, bool down) override;
        juce::String detail;
    };
    /** Something to drag out of the window. */
    struct Piece final : juce::Component, juce::SettableTooltipClient
    {
        enum class Kind { song, stems, mix, sheet, folder };
        Piece (ExportView&, bool isLarge);
        void set (Kind, const juce::String& name, const juce::String& detail, const juce::StringArray& paths);
        void paint (juce::Graphics&) override;
        void mouseEnter (const juce::MouseEvent&) override   { repaint(); }
        void mouseExit (const juce::MouseEvent&) override    { repaint(); }
        void mouseDrag (const juce::MouseEvent&) override;
        ExportView& owner;
        const bool large;
        Kind kind = Kind::song;
        juce::String name, detail;
        juce::StringArray paths;
    };
    struct Row { enum class State { yes, partly, no } state; juce::String name, text; };

    const mixprep::Daw& daw() const     { return mixprep::findDaw (options.daw); }
    const mixprep::Daw& shownDaw() const { return done && result ? mixprep::findDaw (result->daw) : daw(); }
    std::vector<Row> rows() const;
    juce::String choiceText() const;
    void choose (const juce::String& daw);
    void changed();
    void update();
    void goTo (bool resultPage);
    void drag (const juce::StringArray& paths, juce::Component& from);
    void layOutChoices (juce::Rectangle<int> left, juce::Rectangle<int> right, float room);
    void layOutResult (juce::Rectangle<int> left, juce::Rectangle<int> right, float room);
    void paintChoices (juce::Graphics&);
    void paintResult (juce::Graphics&);
    void paintDawWindow (juce::Graphics&, juce::Rectangle<int>);

    DawIcons& icons;
    Options options;
    Song song;
    std::optional<Result> result;
    bool done = false, working = false, draggingOut = false, narrow = false, readyToMix = false;
    juce::String message;
    look::Tone messageTone = look::Tone::soft;

    std::vector<std::unique_ptr<DawTile>> tiles;
    juce::TextButton checkButton, backButton, cleanButton { "Clean stems" }, printButton { "Mix printed in" },
                     folderButton { "Change folder" }, lastButton { "Last export" }, exportButton, stopButton { "Stop" },
                     showButton { "Open folder" }, openButton;
    Switch rough { "Rough mix" }, sheet { "Mix sheet" }, mono { "Fake stereo to mono" }, silence { "Silence noise between parts" };
    juce::Label folderName;
    juce::ProgressBar progressBar;
    Piece main { *this, true };
    std::vector<std::unique_ptr<Piece>> pieces;

    look::Backdrop backdrop { *this };
    std::vector<juce::Rectangle<int>> glass;
    juce::Rectangle<int> header, dawTitle, songLabel, stemsLabel, listTitle, list, choice, choiceWords, extrasTitle, footerWords,
                         dragTitle, dragHint, arrow, dawWindow, piecesTitle, trouble;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ExportView)
};
