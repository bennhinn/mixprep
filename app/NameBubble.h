#pragma once
#include "Look.h"

/** Asks for a name, in a bubble that points at what it is for. Escape or a click beside it changes nothing. */
class NameBubble final : public juce::Component
{
public:
    static void show (juce::Component& parent, juce::Rectangle<int> onScreen, const juce::String& title, const juce::String& name,
                      const juce::String& button, std::function<void (const juce::String&)> onDone);

    NameBubble (const juce::String& title, const juce::String& name, const juce::String& button, std::function<void (const juce::String&)> onDone);
    ~NameBubble() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;
    void parentHierarchyChanged() override;

private:
    void finish();

    const juce::String title;
    juce::TextEditor field;
    juce::TextButton button;
    bool shown = false;
    const SafePointer<juce::Component> hadKeyboard { getCurrentlyFocusedComponent() };
    std::function<void (const juce::String&)> onDone;
};
