#pragma once
#include "Levels.h"
#include "Look.h"
#include <functional>
#include <set>

/** Setting levels: every stem with its instrument, its own target and the trim that gets it there.

    It changes the instruments and links in the session, and says which trims it suggests. The
    owner applies those, so they can be heard right away. */
class LevelsView final : public juce::Component
{
public:
    LevelsView();
    ~LevelsView() override;

    /** The session has to outlive this, or be replaced with nullptr first. Without any stems named,
        all of them take part. */
    void setSession (mixprep::Session*, const std::vector<int>& stems = {});
    void setTargets (const mixprep::LevelTargets&);
    const mixprep::LevelTargets& getTargets() const     { return targets; }
    void setKeepsBalance (bool k)                       { keepButton.setToggleState (k, juce::dontSendNotification); showBeforeButton(); }
    bool keepsBalance() const                           { return keepButton.getToggleState(); }
    /** The mix as it was, to compare. */
    bool isHearingBefore() const                        { return beforeButton.isVisible() && beforeButton.getToggleState(); }
    void hearAfter()                                    { beforeButton.setToggleState (false, juce::dontSendNotification); }

    /** For the stems that take part. */
    std::vector<std::pair<int, float>> getTrims() const;

    std::function<void()> onChange, onUse, onCancel;
    std::function<void (int file)> onSolo;
    std::function<bool (int file)> isSoloed;

    void resized() override;
    void lookAndFeelChanged() override;
    void paint (juce::Graphics&) override;

    /** Where the list goes, which needs glass behind it. */
    static constexpr int headerHeight = 60;

private:
    struct Rows;
    struct Row;
    void update();
    void showBeforeButton();
    void changed();

    mixprep::Session* session = nullptr;
    mixprep::LevelTargets targets;
    std::vector<mixprep::LevelAdvice> advice;
    std::set<int> left;                     // out
    std::map<int, float> ownTrims;          // by file
    juce::TextButton genres[4], beforeButton { "Hear before" }, cancelButton { "Cancel" }, useButton { "Use these levels" };
    juce::ToggleButton keepButton { "Keep my balance" };
    juce::Viewport viewport;
    std::unique_ptr<Rows> rows;
    juce::Rectangle<int> genreArea, headings;
};
