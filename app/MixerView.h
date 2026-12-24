#pragma once
#include "Look.h"
#include "Mix.h"
#include "SongMixer.h"

/** The mixer: a strip for every stem, with its group's bus in front of it, and the main output.

    It changes only the mix in the session, never names, order or files. */
class MixerView final : public juce::Component
{
public:
    MixerView();
    ~MixerView() override;

    /** The session has to outlive the view, or be replaced with nullptr first. */
    void setSession (mixprep::Session*, const std::vector<int>& selectedFiles = {});
    /** Shows changes to the mix that were made elsewhere. */
    void refresh()                                      { repaint(); }
    void setEditable (bool);
    /** Leaves only the main output, so there is room for something else. */
    void setOnlyMain (bool only)                        { viewport.setVisible (! only); }
    /** Leaves this much free between the strips and the main output. */
    void setRoom (int width)                            { if (std::exchange (room, width) != width) resized(); }
    void setLevels (const mixprep::SongMixer::Levels&);
    /** Starts again with the room that is left on the main output. */
    void forgetPeak();
    /** Since the last change, the main output has gone over full scale. */
    bool isTooLoud() const;
    /** Lets the meters fall. Returns false when they are down. */
    bool rest();
    void setHighlighted (const juce::StringArray& paths);
    void scrollTo (int file);
    const std::vector<int>& getSelectedFiles() const    { return selected; }

    /** Around every change: before the first one, on every step, and when the mouse lets go. */
    std::function<void()> onStart, onStep, onEnd;
    std::function<void()> onSelectionChange;
    std::function<bool (const mixprep::StemFile&)> isSoloed, isHeard;
    /** The level this stem's trim should bring it to. */
    std::function<float (const mixprep::StemFile&)> targetOf;
    std::function<void (const std::vector<int>& files)> onSolo;

    /** To choose a colour for these files or for a whole group, with a bubble at this place on the screen. */
    std::function<void (const std::vector<int>& files, const juce::String& group, bool wholeGroup, juce::Rectangle<int> at)> onColour;

    void resized() override;
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

    static constexpr int mainWidth = 124;

private:
    enum class Part { none, trim, flipLeft, flipRight, pan, mute, solo, value, fader };
    struct Meter
    {
        void add (const mixprep::SongMixer::Level&);
        double average = 0;     // squared, and slow like a needle
        float peak = 0, held = 0, highest = 0;
        int holding = 0;
    };
    struct Strips;
    struct Strip;

    void change (const std::function<void()>&);
    void select (int file, juce::ModifierKeys);
    std::vector<int> targetsFor (int file) const;       // the selection, when the strip is part of it

    mixprep::Session* session = nullptr;
    std::vector<int> selected;
    int anchor = -1;
    juce::StringArray highlighted;
    juce::Viewport viewport;
    std::unique_ptr<Strips> strips;
    std::unique_ptr<Strip> mainStrip;
    bool editable = true;
    int room = 0;
};
