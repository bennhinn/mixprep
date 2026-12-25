#pragma once
#include "Look.h"

/** The opening animation. The shapes of the background fall in, glass slides over them, and stems tumble
    onto it, sort themselves and become the logo. It ends as the start screen it covers, so nothing jumps.
    A click or a key skips it. */
class Splash final : public juce::Component
{
public:
    Splash();

    /** Where the start screen has its glass and its logo. */
    void setPlaces (const std::vector<juce::Rectangle<int>>& panels, juce::Rectangle<int> logo);
    void skip();

    /** In milliseconds from the start. */
    void setTime (double);
    static constexpr double length = 3750;

    /** Called once. It may delete this. */
    std::function<void()> onFinish;

    void paint (juce::Graphics&) override;
    void resized() override                             { pictures = {}; }
    void mouseDown (const juce::MouseEvent&) override   { skip(); }
    bool keyPressed (const juce::KeyPress&) override    { skip(); return true; }

private:
    struct Pictures
    {
        float scale = 0;
        std::vector<look::SoftShape> shapes;        // the first one is the space behind the others
        juce::Image frost, shadow, resting, finished;       // resting: its own glass, finished: the start screen's
        std::vector<juce::Image> clips;
    };

    void prepare (float scale);
    void paintFalling (juce::Graphics&);
    void paintClips (juce::Graphics&);
    void paintLogo (juce::Graphics&);
    void frame();
    /** From 0 to 1 while this part of the animation runs. */
    float part (double from, double lasts) const        { return (float) juce::jlimit (0.0, 1.0, (time - from) / lasts); }

    std::vector<juce::Rectangle<int>> panels;
    juce::Rectangle<int> glass, logo;
    Pictures pictures;
    double time = 0, lastFrame = 0;
    bool painted = false;
    juce::VBlankAttachment frames { this, [this] { frame(); } };
};
