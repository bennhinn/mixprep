#pragma once
#include "Daws.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>

/** The DAWs on this computer, with the icons they have here. The others get a drawing of theirs. */
class DawIcons final
{
public:
    DawIcons();
    ~DawIcons();

    /** Looks for them in the background, once. */
    void find();
    std::function<void()> onChange;

    bool isInstalled (const juce::String& id) const     { return shortcuts.count (id) > 0; }
    juce::File getShortcut (const juce::String& id) const;
    /** The first one that is on this computer, or "". */
    juce::String getFirstInstalled() const;

    /** On a white piece of clay, because most of them are made for that. */
    void drawChip (juce::Graphics&, juce::Rectangle<int>, const juce::String& id) const;

private:
    std::map<juce::String, juce::File> shortcuts;
    std::map<juce::String, juce::Image> icons;
    bool looked = false;
    juce::ThreadPool pool;
    JUCE_DECLARE_WEAK_REFERENCEABLE (DawIcons)
};
