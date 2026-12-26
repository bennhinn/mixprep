#pragma once
#include "Look.h"
#include "SessionScanner.h"
#include <functional>

/** What the lists for setting levels and panning have in common. */
namespace rowparts
{
    constexpr int rowHeight = 40;

    void tickBox (juce::Graphics&, juce::Rectangle<int>, bool on);
    void namePill (juce::Graphics&, juce::Rectangle<int>, const mixprep::StemFile&);
    /** Looks like something that opens a menu. */
    void choice (juce::Graphics&, juce::Rectangle<int>, const juce::String&);
    juce::Colour clayOf (const mixprep::StemFile&);
    void soloKey (juce::Graphics&, juce::Rectangle<int>, bool on);

    /** What the stem is, and which others of its group it belongs together with. */
    void showInstrumentMenu (juce::Component& owner, juce::Rectangle<int> onScreen, const mixprep::Session&, int file, const juce::String& current,
                             const juce::String& linkTitle, std::function<void (const juce::String& id)> choose, std::function<void (int other, bool linked)> link);

    /** Where these stems can go, and a new place for them. */
    void addGroups (juce::PopupMenu&, const mixprep::Session&, const std::vector<int>& files, bool asBuses,
                    std::function<void (const juce::String& group)> choose, std::function<void()> makeNew);

    /** Everything that can be done with a group and its bus. */
    struct GroupActions
    {
        std::function<void()> rename, colour, usualName, add, remove;
        std::function<void (const juce::String& before)> move;
        // Only how the mixer shows it:
        std::function<void()> fold, foldAll, usualWidth;
        bool isFolded = false, isAllFolded = false, hasUsualWidth = true;
    };
    void showGroupMenu (juce::Component& owner, const mixprep::Session&, const juce::String& group, bool inMixer, GroupActions);

    /** The other stems that are linked to this one. */
    juce::String partnersOf (const mixprep::Session&, const mixprep::StemFile&);
}
