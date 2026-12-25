#pragma once
#include "SoftShapes.h"
#include <map>

/** The app's three materials: clay for what you press, frosted glass for panels, and
    embossing for waveforms and lettering. */
namespace look
{
    /** The same in both themes, because clay in a group's colour is. */
    const juce::Colour ink { 0xff2a2547 }, cream { 0xfffbfaff }, coral { 0xffff8f73 }, coralInk { 0xff5c1a0b }, mint { 0xff6fd0c7 },
                       sun { 0xffffc857 };

    /** What changes between light and dark. Read it while drawing; don't keep copies. */
    struct Theme
    {
        bool dark;
        juce::Colour base, text, soft,
                     key,                       // clay that isn't coloured
                     menu,
                     selection, hover,
                     glass, edge,               // edge: the light on the rim of the glass
                     shadow, groove, off,       // groove: the bottom of a dent, off: a switch that is off
                     dent, shine,               // the dark and light lines that make a dent
                     warning, error, good;
        float gloss;                            // how much light falls on clay
        juce::Colour accent = coral, accentInk = coralInk;      // what matters most, such as the export button
    };
    const Theme& theme();
    /** With a colour, the whole app takes on its hue. What is light stays just as light, so that
        everything can be read as well as before. */
    void setTheme (bool dark, std::optional<juce::Colour> colour = {});

    enum class Tone { text, soft, warning, error, good };
    juce::Colour colourFor (Tone);

    /** Height is the size of the letters, as in a design program. */
    juce::Font font (float height, bool heavy = false);

    struct GroupColour { juce::Colour clay, ink; };
    GroupColour groupColour (const juce::String& group, bool usable);
    /** Any clay, with an ink that can be read on it. */
    GroupColour clayWithInk (juce::Colour);
    /** The colours the user chose, as "#rrggbb" by group. */
    void setGroupColours (const std::map<juce::String, juce::String>&);
    juce::Colour colourFrom (const juce::String& code);

    /** As in the accessibility guidelines: from 1 for the same to 21 for black on white. */
    float contrast (juce::Colour, juce::Colour);

    /** A soft, rounded, solid shape with a shadow under it. */
    void clay (juce::Graphics&, juce::Rectangle<int>, float radius, juce::Colour, bool pressed = false, float lift = 1.0f);
    /** A dent for things to sit in. */
    void well (juce::Graphics&, juce::Rectangle<int>, float radius, juce::Colour);
    void embossedText (juce::Graphics&, const juce::String&, juce::Rectangle<int>, juce::Justification,
                       juce::Colour = theme().text, float highlight = 0.85f, int maxLines = 1, float minimumScale = 1.0f);
    /** A clay strip with the waveform pressed into it. The id says which waveform it is.
        With parts, from 0 to 1, only those are clay, and the rest is a shade in the dent it lies in, which is up to the caller. */
    void clip (juce::Graphics&, juce::Rectangle<int>, float radius, GroupColour, const std::vector<juce::Range<float>>&, const juce::String& id,
               const std::vector<juce::Range<double>>& parts = {});

    /** Where in a clip the song is, from 0 to 1. */
    void playhead (juce::Graphics&, juce::Rectangle<float> clip, float radius, double where);

    /** The same as a line through all the clips of a song, on this row. */
    void songLine (juce::Graphics&, float x, juce::Rectangle<float> row);

    /** The same picture as the program's icon. */
    void logo (juce::Graphics&, juce::Rectangle<int>);
    /** For any size and place, without keeping the picture for next time. */
    void movingLogo (juce::Graphics&, juce::Rectangle<float>, float alpha);
    /** The logo's glass without its clips. */
    void tile (juce::Graphics&, juce::Rectangle<float>, float alpha);

    /** The soft shapes behind everything, with panels of frosted glass over them. */
    juce::Image scene (int width, int height, float scale, const std::vector<juce::Rectangle<int>>& glass);
    void forgetScene();     // frees what it keeps for the next one

    /** The shapes in the theme's colours, for moving them. */
    std::vector<SoftShape> sceneParts (int width, int height, float scale);
    void glassEdge (juce::Graphics&, juce::Rectangle<float>);

    constexpr float glassRadius = 28.0f;

    /** Signs for in a small circle of 20 pixels, or another size of it. */
    void tick (juce::Graphics&, juce::Point<float> middle, float size, juce::Colour);
    void exclamation (juce::Graphics&, juce::Point<float> middle, float size, juce::Colour);
    void dash (juce::Graphics&, juce::Point<float> middle, float size, juce::Colour);

    /** For menus. They are part of the window, so that they can have round corners and a shadow everywhere. */
    juce::PopupMenu::Options menuOptions (juce::Component& owner);

    /** Set while the window changes size: soft shapes that aren't ready yet are drawn plainly. */
    extern bool quick;

    /** Keeps the scene of a component that fills the window, and draws it plainly while its size changes. */
    class Backdrop final
    {
    public:
        explicit Backdrop (juce::Component& c) : owner (c) {}
        ~Backdrop()         { forgetScene(); }
        void draw (juce::Graphics&, const std::vector<juce::Rectangle<int>>& glass);
        void forget()       { picture = {}; }

    private:
        juce::Component& owner;
        juce::Image picture;
        std::vector<juce::Rectangle<int>> panels;
        juce::Rectangle<int> size;
        float scale = 0;
        juce::TimedCallback settle { [this] { settle.stopTimer(); quick = false; owner.repaint(); } };
    };
}

class MixPrepLook final : public juce::LookAndFeel_V4
{
public:
    MixPrepLook()  { applyTheme(); }
    void applyTheme();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawProgressBar (juce::Graphics&, juce::ProgressBar&, int, int, double, const juce::String&) override;
    void drawPopupMenuBackground (juce::Graphics&, int, int) override;
    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int, int, const juce::PopupMenu::Options&) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool isSeparator, bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                            const juce::String& text, const juce::String& shortcut, const juce::Drawable*, const juce::Colour*) override;
    void getIdealPopupMenuItemSize (const juce::String&, bool isSeparator, int standardHeight, int& width, int& height) override;
    int getPopupMenuBorderSize() override   { return 16; }
    void drawResizableFrame (juce::Graphics&, int, int, const juce::BorderSize<int>&) override  {}      // around menus
    juce::Font getPopupMenuFont() override  { return look::font (15.0f); }
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
    void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
    float getCallOutBoxCornerSize (const juce::CallOutBox&) override  { return 20.0f; }
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void fillTextEditorBackground (juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override;
};
