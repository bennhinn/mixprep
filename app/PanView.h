#pragma once
#include "Look.h"
#include "Panning.h"
#include "SongMixer.h"
#include <functional>
#include <set>

/** Setting panning: every stem with its place between left and right, and the width of stereo ones.

    Like LevelsView, it suggests, and its owner applies that, so it can be heard right away. */
class PanView final : public juce::Component
{
public:
    PanView();
    ~PanView() override;

    /** The session has to outlive this, or be replaced with nullptr first. Without any stems named,
        all of them take part. Places the user already chose are kept. */
    void setSession (mixprep::Session*, const std::vector<int>& stems = {}, mixprep::Genre = mixprep::Genre::pop);
    void setStyle (mixprep::PanStyle);
    mixprep::PanStyle getStyle() const          { return style; }
    void setMono (bool m)                       { monoButton.setToggleState (m, juce::dontSendNotification); }
    /** The mix as it was, to compare. */
    bool isHearingBefore() const                { return beforeButton.getToggleState(); }
    void hearAfter()                            { beforeButton.setToggleState (false, juce::dontSendNotification); }

    /** Puts the stems that take part where they are shown. Returns how many. */
    int apply (mixprep::Session&) const;

    /** What is playing, to show how it sits. */
    void addLevels (const mixprep::SongMixer::Levels&);
    void forgetLevels();

    std::function<void()> onChange, onUse, onCancel;
    std::function<void (bool)> onMono;
    std::function<void (int file)> onSolo;
    std::function<bool (int file)> isSoloed;

    void resized() override;
    void lookAndFeelChanged() override;
    void paint (juce::Graphics&) override;

    static constexpr int headerHeight = 60;     // the list below it needs glass behind it

private:
    struct Rows;
    struct Row;
    void update();
    void changed();

    mixprep::Session* session = nullptr;
    mixprep::PanStyle style;
    mixprep::Genre genre = mixprep::Genre::pop;
    std::vector<mixprep::PanAdvice> advice;
    std::set<int> left;                             // out
    std::map<int, float> ownPans, ownWidths;        // by file
    juce::TextButton views[2], styles[2], monoButton { "Mono" }, beforeButton { "Hear before" }, cancelButton { "Cancel" }, useButton { "Use these places" };
    juce::Viewport viewport;
    std::unique_ptr<Rows> rows;
    juce::Rectangle<int> viewArea, styleArea, headings, footer;
    double heardLeft = 0, heardRight = 0, heardShared = 0;
    int sinceText = 0;
    juce::String balanceText, monoText;
    bool monoWarns = false;
};
