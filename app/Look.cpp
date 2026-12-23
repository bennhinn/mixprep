#include "Look.h"
#include "WaveView.h"
#include "MixPrepFonts.h"

using juce::Colour;
using juce::Graphics;
using juce::Image;
using juce::Path;
using juce::Rectangle;

namespace look
{
bool quick = false;

namespace
{
    juce::Typeface::Ptr nunito (bool heavy)
    {
        static const auto bold  = juce::Typeface::createSystemTypefaceFor (MixPrepFonts::NunitoBold_ttf, MixPrepFonts::NunitoBold_ttfSize);
        static const auto black = juce::Typeface::createSystemTypefaceFor (MixPrepFonts::NunitoBlack_ttf, MixPrepFonts::NunitoBlack_ttfSize);
        return heavy ? black : bold;
    }

    Image canvas (float width, float height, float scale)
    {
        return Image (Image::ARGB, juce::jmax (1, juce::roundToInt (std::ceil (width * scale))),
                      juce::jmax (1, juce::roundToInt (std::ceil (height * scale))), true, juce::SoftwareImageType());
    }

    float scaleOf (Graphics& g)  { return juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor()); }

    Path rounded (Rectangle<float> r, float radius)
    {
        Path p;
        p.addRoundedRectangle (r, juce::jmin (radius, r.getWidth() / 2, r.getHeight() / 2));
        return p;
    }

    /** A blurred shadow just inside the edge, from whatever side the offset says. */
    void innerShadow (Graphics& g, const Path& shape, Colour colour, int radius, juce::Point<int> offset)
    {
        Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (shape);
        auto outside = shape;
        outside.addRectangle (shape.getBounds().expanded ((float) radius * 4));
        outside.setUsingNonZeroWinding (false);
        juce::DropShadow (colour, radius, offset).drawForPath (g, outside);
    }

    /** Soft shapes take a while to draw, and most are drawn again and again. */
    template <typename Draw>
    void cached (Graphics& g, const juce::String& key, Rectangle<int> area, int margin, Draw&& draw)
    {
        static std::map<juce::String, Image> images;
        static size_t bytes = 0;
        const auto scale = scaleOf (g);
        const auto full = key + "/" + juce::String (area.getWidth()) + "/" + juce::String (area.getHeight()) + "/" + juce::String (scale, 2);
        auto found = images.find (full);
        if (found == images.end())
        {
            if (quick)
            {
                Graphics::ScopedSaveState state (g);
                draw (g, area.toFloat());
                return;
            }
            auto image = canvas ((float) area.getWidth() + 2.0f * (float) margin, (float) area.getHeight() + 2.0f * (float) margin, scale);
            {
                Graphics ig (image);
                ig.addTransform (juce::AffineTransform::scale (scale));
                draw (ig, area.withPosition (margin, margin).toFloat());
            }
            const auto size = (size_t) image.getWidth() * (size_t) image.getHeight() * 4;
            if (bytes + size > 96 * 1024 * 1024)        // resizing the window makes many sizes that are never needed again
            {
                images.clear();
                bytes = 0;
            }
            bytes += size;
            found = images.emplace (full, juce::NativeImageType().convert (image)).first;
        }
        g.setOpacity (1.0f);
        g.drawImageTransformed (found->second, juce::AffineTransform::scale (1.0f / scale).translated ((float) (area.getX() - margin), (float) (area.getY() - margin)));
    }

    void orb (Graphics& g, Rectangle<float> r, Colour colour)
    {
        Path p;
        p.addEllipse (r);
        g.setColour (colour);
        g.fillPath (p);
        const auto d = r.getWidth();
        const auto light = r.getPosition() + juce::Point<float> (d * 0.3f, d * 0.28f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.38f), light, juce::Colours::white.withAlpha (0.0f), light.translated (d * 0.42f, 0), true));
        g.fillPath (p);
        juce::ColourGradient shade (Colour (0x00500a1e), light, Colour (0x55500a1e), light.translated (d * 0.86f, 0), true);
        shade.addColour (0.62, Colour (0x00500a1e));
        g.setGradientFill (shade);
        g.fillPath (p);
    }

    void backdrop (Graphics& g, float w, float h)
    {
        g.fillAll (base);
        orb (g, { -150, -190, 560, 560 }, Colour (0xffff9f86));
        orb (g, { w - 480, 200, 620, 620 }, Colour (0xff7fd8cf));
        orb (g, { 250, h - 280, 430, 430 }, Colour (0xffffd06b));
        orb (g, { w - 540, -80, 210, 210 }, Colour (0xfff0abe4));
    }
}

juce::Font font (float height, bool heavy)
{
    return juce::Font (juce::FontOptions (nunito (heavy)).withPointHeight (height));
}

GroupColour groupColour (const juce::String& group, bool usable)
{
    if (! usable)
        return { Colour (0xffdb8f85), Colour (0xff6e1c14) };
    static const std::map<juce::String, GroupColour> colours {
        { "Drums",         { Colour (0xffff8f73), Colour (0xff7a2411) } },
        { "Percussion",    { Colour (0xfff9ae6e), Colour (0xff713500) } },
        { "Bass",          { Colour (0xffffc857), Colour (0xff694400) } },
        { "Guitars",       { Colour (0xffa9d374), Colour (0xff355710) } },
        { "Keys",          { Colour (0xff6fd0c7), Colour (0xff0b554f) } },
        { "Synths",        { Colour (0xff82c4ee), Colour (0xff134a6e) } },
        { "Strings",       { Colour (0xffaeb4f2), Colour (0xff343a86) } },
        { "Brass & Winds", { Colour (0xfff29db0), Colour (0xff7b1f38) } },
        { "Vocals",        { Colour (0xffe7a2e2), Colour (0xff642669) } },
        { "FX",            { Colour (0xffd3c6c9), Colour (0xff4b3f44) } },
        { "Reference",     { Colour (0xffc4b5a8), Colour (0xff4c3d30) } } };
    const auto found = colours.find (group);
    return found != colours.end() ? found->second : GroupColour { Colour (0xffeedfd6), Colour (0xff574440) };
}

void clay (Graphics& g, Rectangle<int> area, float radius, Colour colour, bool pressed, float lift)
{
    if (area.isEmpty())
        return;
    cached (g, "clay" + colour.toString() + juce::String (radius) + (pressed ? "p" : "") + juce::String (lift), area, 20, [&] (Graphics& ig, Rectangle<float> r)
    {
        const auto shape = rounded (r, radius);
        const auto up = pressed ? 0.3f : lift;
        if (! quick)
            juce::DropShadow (Colour (0x4a963c28), juce::jmax (2, juce::roundToInt (13 * up)), { 0, juce::roundToInt (6 * up) }).drawForPath (ig, shape);
        ig.setColour (colour);
        ig.fillPath (shape);
        if (quick)
            return;
        const auto depth = juce::jlimit (0.6f, 1.0f, r.getHeight() / 44.0f);
        if (pressed)
        {
            innerShadow (ig, shape, Colour (0x663c0a14), 8, { 0, 4 });
            return;
        }
        innerShadow (ig, shape, Colour (0x4d3c0a14), juce::roundToInt (8 * depth), { 0, juce::roundToInt (-5 * depth) });
        innerShadow (ig, shape, juce::Colours::white.withAlpha (0.75f), juce::roundToInt (6 * depth), { 0, juce::roundToInt (4 * depth) });
    });
}

void well (Graphics& g, Rectangle<int> area, float radius, Colour colour)
{
    if (area.isEmpty())
        return;
    cached (g, "well" + colour.toString() + juce::String (radius), area, 2, [&] (Graphics& ig, Rectangle<float> r)
    {
        const auto shape = rounded (r, radius);
        ig.setColour (juce::Colours::white.withAlpha (0.6f));
        ig.fillPath (shape, juce::AffineTransform::translation (0, 1.2f));
        ig.setColour (colour);
        ig.fillPath (shape);
        if (! quick)
            innerShadow (ig, shape, Colour (0x70782d1e), 7, { 0, 3 });
    });
}

void embossedText (Graphics& g, const juce::String& string, Rectangle<int> area, juce::Justification where, Colour colour, float highlight, int maxLines, float minimumScale)
{
    g.setColour (juce::Colours::white.withAlpha (highlight * colour.getFloatAlpha()));
    g.drawFittedText (string, area.translated (0, 1), where, maxLines, minimumScale);
    g.setColour (colour);
    g.drawFittedText (string, area, where, maxLines, minimumScale);
}

static void waveform (Graphics& g, const std::vector<juce::Range<float>>& overview, Rectangle<float> area, Colour ink)
{
    if (overview.empty() || area.getWidth() < 1.0f)
        return;

    // Scaled to fill the clip, so quiet stems can be read too, but only so far: a nearly silent one should look it.
    float peak = 0.1f;
    for (auto& c : overview)
        peak = juce::jmax (peak, c.getEnd(), -c.getStart());

    const auto columns = juce::jmin ((int) overview.size(), juce::jmax (1, juce::roundToInt (area.getWidth())));
    std::vector<juce::Range<float>> shown ((size_t) columns);
    for (int i = 0; i < columns; ++i)
    {
        const auto from = (size_t) i * overview.size() / (size_t) columns, to = juce::jmax (from + 1, ((size_t) i + 1) * overview.size() / (size_t) columns);
        shown[(size_t) i] = overview[from];
        for (auto j = from + 1; j < to; ++j)
            shown[(size_t) i] = shown[(size_t) i].getUnionWith (overview[j]);
    }

    const auto x = [&] (int i) { return area.getX() + area.getWidth() * ((float) i + 0.5f) / (float) columns; };
    const auto y = [&] (float v) { return area.getCentreY() - v / peak * area.getHeight() * 0.5f; };
    Path p;
    p.startNewSubPath (area.getX(), y (0));
    for (int i = 0; i < columns; ++i)
        p.lineTo (x (i), juce::jmin (y (shown[(size_t) i].getEnd()), y (0) - 0.4f));
    p.lineTo (area.getRight(), y (0));
    for (int i = columns; --i >= 0;)
        p.lineTo (x (i), juce::jmax (y (shown[(size_t) i].getStart()), y (0) + 0.4f));
    p.closeSubPath();

    g.setColour (juce::Colours::white.withAlpha (0.7f));
    g.fillPath (p, juce::AffineTransform::translation (0.6f, 1.4f));
    g.setColour (ink.withAlpha (0.85f));
    g.fillPath (p);
}

void clip (Graphics& g, Rectangle<int> area, float radius, GroupColour colours, const std::vector<juce::Range<float>>& overview, const juce::String& id)
{
    if (area.isEmpty())
        return;
    cached (g, "clip" + id + colours.clay.toString() + juce::String (radius), area, 20, [&] (Graphics& ig, Rectangle<float> r)
    {
        clay (ig, r.toNearestInt(), radius, colours.clay, false, juce::jmin (1.0f, r.getHeight() / 85.0f));
        ig.reduceClipRegion (rounded (r, radius));
        waveform (ig, overview, r.reduced (0, r.getHeight() * 0.09f), colours.ink);
    });
}

void playhead (Graphics& g, Rectangle<float> area, float radius, double where)
{
    Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (rounded (area, radius));
    const auto half = juce::jmin (2.0f, area.getHeight() / 20.0f);
    const auto x = area.getX() + 2.5f + (float) juce::jlimit (0.0, 1.0, where) * (area.getWidth() - 5.0f);
    const auto line = Rectangle<float> (x - half, area.getY(), 2.0f * half, area.getHeight());
    g.setColour (text.withAlpha (0.55f));
    g.fillRoundedRectangle (line.expanded (1.0f, 0.0f), half + 1.0f);
    g.setColour (juce::Colours::white);
    g.fillRoundedRectangle (line.reduced (0.0f, 1.0f), half);
}

Image scene (int width, int height, float scale, const std::vector<Rectangle<int>>& glass)
{
    const auto w = (float) width, h = (float) height;
    auto image = canvas (w, h, scale);
    {
        Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (scale));
        backdrop (g, w, h);

        // The same shapes, small and blurred: that is what shows through the glass. The margin keeps the edges
        // from fading. The panels' shadows are made the same way, which is far quicker than at full size.
        constexpr float reduction = 8.0f;
        constexpr int margin = 10;
        const auto blurred = [&] (float amount, auto&& draw)
        {
            auto reduced = canvas (w / reduction + 2 * margin, h / reduction + 2 * margin, 1.0f);
            {
                Graphics sg (reduced);
                sg.addTransform (juce::AffineTransform::scale (1.0f / reduction).translated ((float) margin, (float) margin));
                draw (sg);
            }
            juce::ImageConvolutionKernel blur (15);
            blur.createGaussianBlur (amount);
            auto result = reduced.createCopy();
            blur.applyToImage (result, reduced, reduced.getBounds());
            return result;
        };
        const auto place = [&] (const Image& picture)
        {
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.setOpacity (1.0f);
            g.drawImageTransformed (picture, juce::AffineTransform::translation ((float) -margin, (float) -margin).scaled (reduction));
        };
        const auto frosted = blurred (3.4f, [&] (Graphics& sg) { backdrop (sg, w, h); });
        place (blurred (1.8f, [&] (Graphics& sg)
        {
            sg.setColour (Colour (0x4a963c28));
            for (auto& panel : glass)
                sg.fillPath (rounded (panel.toFloat().translated (0, 14.0f), glassRadius));
        }));

        for (auto& panel : glass)
        {
            const auto r = panel.toFloat();
            const auto shape = rounded (r, glassRadius);
            {
                Graphics::ScopedSaveState state (g);
                g.reduceClipRegion (shape);
                place (frosted);
                g.setColour (Colour (0x80fffaf7));
                g.fillPath (shape);
            }
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.95f), r.getTopLeft(), juce::Colours::white.withAlpha (0.45f), r.getBottomRight(), false));
            g.strokePath (rounded (r.reduced (0.75f), glassRadius), juce::PathStrokeType (1.5f));
        }
    }
    return juce::NativeImageType().convert (image);
}
} // namespace look

//==============================================================================
MixPrepLook::MixPrepLook()
{
    const auto clear = juce::Colours::transparentBlack;
    setColour (juce::ResizableWindow::backgroundColourId, look::base);
    setColour (juce::ListBox::backgroundColourId, clear);
    setColour (juce::ListBox::outlineColourId, clear);
    setColour (juce::Label::textColourId, look::text);
    setColour (juce::TextButton::buttonColourId, look::key);
    setColour (juce::TextButton::textColourOffId, look::text);
    setColour (juce::TextButton::textColourOnId, look::text);
    setColour (juce::ToggleButton::textColourId, look::text);
    setColour (juce::TextEditor::backgroundColourId, clear);
    setColour (juce::TextEditor::textColourId, look::text);
    setColour (juce::TextEditor::highlightColourId, look::mint.withAlpha (0.6f));
    setColour (juce::TextEditor::highlightedTextColourId, look::text);
    setColour (juce::CaretComponent::caretColourId, look::text);
    setColour (juce::PopupMenu::backgroundColourId, look::key);
    setColour (juce::PopupMenu::textColourId, look::text);
    setColour (juce::PopupMenu::headerTextColourId, look::soft);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, look::mint);
    setColour (juce::PopupMenu::highlightedTextColourId, look::text);
    setColour (juce::ScrollBar::thumbColourId, look::soft.withAlpha (0.45f));
}

juce::Typeface::Ptr MixPrepLook::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return look::nunito (f.isBold());
    return LookAndFeel_V4::getTypefaceForFont (f);
}

static void drawFocus (Graphics& g, Rectangle<int> area)
{
    g.setColour (look::text);
    g.drawRoundedRectangle (area.toFloat().expanded (2.0f), (float) area.getHeight() / 2 + 2.0f, 2.0f);
}

/** Buttons leave room around themselves for their shadow. */
static Rectangle<int> clayArea (const juce::Component& c)  { return c.getLocalBounds().reduced (6, 5).withTrimmedBottom (3); }

void MixPrepLook::drawButtonBackground (Graphics& g, juce::Button& b, const Colour& colour, bool over, bool down)
{
    const auto area = clayArea (b);
    const auto radius = (float) area.getHeight() / 2;
    if (b.getProperties().contains ("tab"))
    {
        if (b.getToggleState())
            look::clay (g, area, radius, look::key, down, 0.5f);
        else if (over)
        {
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.fillRoundedRectangle (area.toFloat(), radius);
        }
    }
    else
    {
        juce::Graphics::ScopedSaveState state (g);
        if (! b.isEnabled())
            g.beginTransparencyLayer (0.45f);
        look::clay (g, area, radius, over && ! down ? colour.interpolatedWith (juce::Colours::white, 0.25f) : colour, down);
        if (! b.isEnabled())
            g.endTransparencyLayer();
    }
    if (b.hasKeyboardFocus (false))
        drawFocus (g, area);
}

void MixPrepLook::drawButtonText (Graphics& g, juce::TextButton& b, bool, bool down)
{
    const auto area = clayArea (b).reduced (6, 0).translated (0, down ? 1 : 0);
    g.setFont (look::font (area.getHeight() >= 50 ? 21.0f : 15.0f, true));
    look::embossedText (g, b.getButtonText(), area, juce::Justification::centred,
                        b.findColour (juce::TextButton::textColourOffId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f), 0.5f);
}

void MixPrepLook::drawToggleButton (Graphics& g, juce::ToggleButton& b, bool, bool)
{
    auto area = b.getLocalBounds();
    const auto track = area.removeFromRight (62).withSizeKeepingCentre (52, 28);
    const bool on = b.getToggleState();
    juce::Graphics::ScopedSaveState state (g);
    if (! b.isEnabled())
        g.setOpacity (0.5f);
    look::well (g, track, 14.0f, on ? look::mint : Colour (0x40783c32));
    look::clay (g, Rectangle<int> (22, 22).withPosition (on ? track.getRight() - 25 : track.getX() + 3, track.getY() + 3), 11.0f, look::key, false, 0.4f);
    g.setColour (look::text.withAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.setFont (look::font (15.0f));
    g.drawFittedText (b.getButtonText(), area.withTrimmedLeft (4), juce::Justification::centredLeft, 1, 0.85f);
    if (b.hasKeyboardFocus (false))
        drawFocus (g, track);
}

void MixPrepLook::drawProgressBar (Graphics& g, juce::ProgressBar& bar, int, int, double progress, const juce::String&)
{
    const auto area = bar.getLocalBounds().reduced (6, 4);
    look::well (g, area, (float) area.getHeight() / 2, Colour (0x59ffffff));
    const auto inside = area.reduced (4);
    const auto full = juce::jmax (inside.getHeight(), juce::roundToInt (inside.getWidth() * juce::jlimit (0.0, 1.0, progress)));
    look::clay (g, inside.withWidth (full), (float) inside.getHeight() / 2, look::coral, false, 0.3f);
}

void MixPrepLook::drawPopupMenuBackground (Graphics& g, int width, int height)
{
    g.fillAll (look::key);
    g.setColour (look::soft.withAlpha (0.35f));
    g.drawRect (0, 0, width, height);
}

static juce::TextLayout tooltipLayout (const juce::String& text)
{
    juce::AttributedString s;
    s.append (text, look::font (14.0f), look::text);
    juce::TextLayout layout;
    layout.createLayout (s, 360.0f);
    return layout;
}

Rectangle<int> MixPrepLook::getTooltipBounds (const juce::String& text, juce::Point<int> mouse, Rectangle<int> parent)
{
    const auto layout = tooltipLayout (text);
    const auto w = (int) std::ceil (layout.getWidth()) + 24, h = (int) std::ceil (layout.getHeight()) + 16;
    return Rectangle<int> (mouse.x > parent.getCentreX() ? mouse.x - w - 10 : mouse.x + 16,
                           mouse.y > parent.getCentreY() ? mouse.y - h - 8 : mouse.y + 18, w, h).constrainedWithin (parent);
}

void MixPrepLook::drawTooltip (Graphics& g, const juce::String& text, int width, int height)
{
    drawPopupMenuBackground (g, width, height);
    tooltipLayout (text).draw (g, Rectangle<int> (width, height).reduced (12, 8).toFloat());
}

void MixPrepLook::fillTextEditorBackground (Graphics& g, int width, int height, juce::TextEditor& e)
{
    if (! e.isReadOnly())
        look::well (g, { width, height }, (float) height / 2, look::key);
}

void MixPrepLook::drawTextEditorOutline (Graphics& g, int width, int height, juce::TextEditor& e)
{
    if (e.isReadOnly())
        return;
    g.setColour (look::text);
    g.drawRoundedRectangle (Rectangle<int> (width, height).toFloat().reduced (1.0f), (float) height / 2, 2.0f);
}

void PlayButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds();
    const auto size = (float) area.getWidth();
    look::clay (g, area, size / 2, over && ! down ? juce::Colours::white : look::key, down);
    if (hasKeyboardFocus (false))
        drawFocus (g, area);

    Path sign;
    const auto unit = size / 64.0f;
    if (playing)
    {
        sign.addRoundedRectangle (-10.0f, -11.0f, 7.0f, 22.0f, 2.5f);
        sign.addRoundedRectangle (3.0f, -11.0f, 7.0f, 22.0f, 2.5f);
    }
    else
    {
        sign.addTriangle (-8.0f, -13.0f, -8.0f, 13.0f, 14.0f, 0.0f);
        sign = sign.createPathWithRoundedCorners (3.0f);
    }
    const auto place = juce::AffineTransform::scale (unit).translated (area.toFloat().getCentre().translated (0, down ? 1.0f : 0.0f));
    g.setColour (juce::Colours::white);
    g.fillPath (sign, place.translated (0, 1.4f));
    g.setColour (look::text);
    g.fillPath (sign, place);
}
