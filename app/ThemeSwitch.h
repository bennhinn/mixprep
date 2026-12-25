#pragma once
#include "Look.h"

/** Slides between a sun and a moon. On means dark. */
class ThemeSwitch final : public juce::Button
{
public:
    ThemeSwitch() : Button ("Dark look")
    {
        setClickingTogglesState (true);
        setMouseClickGrabsKeyboardFocus (false);
        setPaintingIsUnclipped (true);
        setTooltip ("Light or dark look");
    }

    void paintButton (juce::Graphics&, bool over, bool down) override;
};

/** Three lines. It is on while its menu is open. */
class MenuButton final : public juce::Button
{
public:
    MenuButton() : Button ("Menu")
    {
        setMouseClickGrabsKeyboardFocus (false);
        setPaintingIsUnclipped (true);
        setTooltip ("Menu");
    }

    void paintButton (juce::Graphics&, bool over, bool down) override;
};

/** Makes the window's own title bar light or dark too, where the system can. */
void setTitleBarDark (juce::Component& window, bool dark);

/** Uses the program's icon in the sizes that fit this screen, so it stays sharp in the taskbar. */
void setWindowIcon (juce::Component& window);

/** False when animation effects are turned off in the system's settings. */
bool systemWantsAnimations();
