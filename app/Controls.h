#pragma once
#include "DawIcons.h"
#include "Look.h"

/** Tab goes from one thing to the next in a page that covers the others, and never to what is behind it. */
void stepWithin (juce::Component& page, const juce::KeyPress&);

/** Buttons are larger than they look, because they hold their own shadow. This is for where the clay goes. */
void placeClay (juce::Button&, juce::Rectangle<int>);

/** Around what has the keyboard. */
void ringAround (juce::Graphics&, juce::Rectangle<float>, float radius);

/** A DAW to choose, with its logo. */
class DawTile final : public juce::Button
{
public:
    DawTile (const DawIcons& i, const mixprep::Daw& d) : Button (d.name), daw (d), icons (i) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    const mixprep::Daw& daw;

private:
    const DawIcons& icons;
};

/** A button with a small drawing in front of its name. */
class SignButton final : public juce::Button
{
public:
    SignButton (const juce::String& name, const char* drawing);     // 24 x 24, as in an SVG path
    void paintButton (juce::Graphics&, bool over, bool down) override;
    static const char* const gear;
    static const char* const question;

private:
    juce::Path icon;
};

/** An arrow that puts something away, or brings it back. */
class FoldButton final : public juce::Button
{
public:
    explicit FoldButton (const juce::String& name) : Button (name)     { setClickingTogglesState (true); setMouseClickGrabsKeyboardFocus (false); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

/** A switch with a line about what it does. */
class Switch final : public juce::Button
{
public:
    explicit Switch (const juce::String& name) : Button (name)   { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
    juce::String detail;
};

/** One of a few rows to choose from, with a line about it. */
class Choice final : public juce::Button
{
public:
    explicit Choice (const juce::String& name) : Button (name)   { setToggleable (true); }
    void setDetail (const juce::String&);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    int room = 0;               // on the right, for a button that lies on it

private:
    juce::String detail;
};
