#pragma once
#include "Cuts.h"
#include "Look.h"
#include <functional>

/** Cutting the silence: every stem with what a cut leaves of it, and the level that counts as silence.

    It changes the cuts in the session. The owner lets them be heard right away. */
class CutView final : public juce::Component
{
public:
    CutView();
    ~CutView() override;

    /** The session has to outlive this, or be replaced with nullptr first. */
    void setSession (mixprep::Session*);
    /** The listening is for all stems together, where solo says something. */
    void setWholeSong (bool);
    void setSelected (int file);
    int getSelected() const             { return selected; }
    /** Nowhere: -1. */
    void setPlayhead (double seconds);

    std::function<void()> onChange;
    std::function<void (int file)> onSelect;
    std::function<void (int file, double seconds)> onListen;
    std::function<void (int file)> onSolo;
    std::function<bool (int file)> isSoloed;

    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Columns;
    struct Row;
    struct Rows;
    void changed (const std::vector<int>& files);
    std::vector<int> usable() const;
    bool areAllOn() const;
    bool isAnySoloed() const;
    void select (int file, bool tell);

    mixprep::Session* session = nullptr;
    double length = 0, playhead = -1;
    int selected = -1;
    bool wholeSong = false;
    juce::Viewport viewport;
    std::unique_ptr<Rows> rows;
    juce::Rectangle<int> headings;
};

/** What goes with it: the settings for all stems, and whether to keep the cuts. */
class CutPanel final : public juce::Component
{
public:
    CutPanel();
    ~CutPanel() override;

    void setSettings (const mixprep::CutSettings&);
    const mixprep::CutSettings& getSettings() const     { return settings; }
    bool hearsGaps() const                              { return gapsButton.getToggleState(); }
    void hearParts()                                    { gapsButton.setToggleState (false, juce::dontSendNotification); }
    void setText (const juce::String&);

    std::function<void()> onSettings, onHear, onUse, onCancel;

    void resized() override;
    void lookAndFeelChanged() override;

private:
    struct Value;
    mixprep::CutSettings settings;
    std::unique_ptr<Value> pause, before, after;
    juce::ToggleButton gapsButton { "Hear what's cut" };
    juce::TextButton cancelButton { "Cancel" }, useButton { "Use these cuts" };
    juce::Label words;
};
