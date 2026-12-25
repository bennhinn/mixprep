#pragma once
#include "FinalCheck.h"
#include "Look.h"

/** The panel next to the mixer with the last look at the whole mix. Each line can be clicked to see
    what it is about, and to listen to that part. */
class FinalCheckView final : public juce::Component,
                             public juce::SettableTooltipClient
{
public:
    FinalCheckView();

    /** What was found, and what the user is fine with. The chosen line stays. */
    void show (std::vector<mixprep::Check>, const juce::StringArray& fine);
    /** Before there is anything to show. From 0 to 1. */
    void showProgress (double);
    /** While something is exported, what is fine can't change. */
    void setEditable (bool e)           { fineButton.setEnabled (e); levelsButton.setEnabled (e); }
    /** Goes back to the first line that needs a look. */
    void forgetChoice();

    /** The point that is being shown now. nullptr when there is nothing to listen to. */
    const mixprep::CheckPoint* getPoint() const;

    std::function<void()> onChoose;                             // another point was clicked
    std::function<void (const mixprep::CheckPoint&)> onListen;
    std::function<void (const mixprep::CheckPoint&, bool fine)> onFine;
    std::function<void (const juce::StringArray& stems)> onLevels;     // to set the levels of these

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    struct Arrow final : juce::Button
    {
        explicit Arrow (bool n) : Button (n ? "Next" : "Previous"), next (n) {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
        const bool next;
    };
    bool isFine (const mixprep::CheckPoint& p) const    { return fine.contains (p.id); }
    /** How many of its points still need a look. Those for later don't. */
    int openIn (const mixprep::Check&) const;
    static bool hasLater (const mixprep::Check&);
    int shownRow() const;
    int shownPoint() const;
    int firstOpen (const mixprep::Check&) const;
    void chooseOpen();
    void step (int by);
    void update();
    juce::Rectangle<int> rowArea (int) const;

    std::vector<mixprep::Check> checks;
    juce::StringArray fine;
    double progress = 0;
    int row = -1, point = 0;
    juce::TextButton listenButton { "Listen" }, fineButton { "It's fine" }, levelsButton { "Set levels" };
    Arrow back { false }, forward { true };
    juce::Rectangle<int> verdict, rows, words, counter;
};
