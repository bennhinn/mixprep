#pragma once
#include "Look.h"
#include <optional>

/** A round piece of clay in the colour it changes. */
class ColourDot final : public juce::Button
{
public:
    explicit ColourDot (const juce::String& name);
    void setColour (juce::Colour);
    /** Several small dots, like a painter's palette, instead of one colour. */
    void setPalette()       { palette = true; }
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    juce::Colour colour = look::cream;
    bool palette = false;
};

/** Ready-made colours, any other colour, and a way back to the usual one. */
class ColourPicker final : public juce::Component
{
public:
    /** Something that can have a colour. No colour means the usual one. */
    struct Subject
    {
        juce::String name;
        juce::Colour now;
        bool usual = true;      // it still has its usual colour
        /** While dragging, done is false. Returns what it looks like now. */
        std::function<juce::Colour (std::optional<juce::Colour>, bool done)> onPick;
    };

    ColourPicker (std::vector<Subject>, int first = 0);
    /** Shows it in a bubble that points at this place. */
    static void show (juce::Component& parent, juce::Rectangle<int> at, std::vector<Subject>, int first = 0);

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    struct Swatch;
    struct Field;

    void choose (int subject);
    void pick (std::optional<juce::Colour>, bool done);
    void showNow();

    std::vector<Subject> subjects;
    int current = 0;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::OwnedArray<Swatch> swatches;
    std::unique_ptr<Field> field;
    juce::TextEditor code;
    juce::TextButton usualButton { "Usual colour" };
    juce::Rectangle<int> tabArea;
};
