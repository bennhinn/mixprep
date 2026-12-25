#include "Look.h"
#include "ThemeSwitch.h"
#include "WaveView.h"
#include "MixPrepFonts.h"
#include "MixPrepImages.h"
#include <cmath>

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
    const Theme lightTheme
    {
        false,
        Colour (0xffc9d6f5), Colour (0xff2a2547), Colour (0xff4a4570),
        Colour (0xfffbfaff),
        Colour (0xfffaf9ff),
        Colour (0xd9fbfaff), Colour (0x59ffffff),
        Colour (0x91fafaff), Colour (0xe6ffffff),
        Colour (0x4a403a96), Colour (0x66ffffff), Colour (0x40464296),
        Colour (0x70322e82), Colour (0x99ffffff),
        Colour (0xff7a4100), Colour (0xff9c2116), Colour (0xff1c5a2b),
        0.75f
    };

    const Theme darkTheme
    {
        true,
        Colour (0xff1b1c3b), Colour (0xfff3f1ff), Colour (0xffcfcbec),
        Colour (0xff4a4680),
        Colour (0xff322f60),
        Colour (0x30dee2ff), Colour (0x24dee2ff),
        Colour (0x9e1e1b3e), Colour (0x42dee2ff),
        Colour (0x80060414), Colour (0x80080620), Colour (0x99060418),
        Colour (0xb3040210), Colour (0x1fdee2ff),
        Colour (0xffffd08a), Colour (0xffffb3a6), Colour (0xffb5e8b0),
        0.42f
    };

    /** On clay of any colour. */
    constexpr juce::uint32 shade = 0x2a1f5a;

    Theme chosen = lightTheme;
    SoftLook shapes;
    const Theme* current = &chosen;
    std::map<juce::String, Colour> groupColours;

    float luminance (Colour c)
    {
        const auto part = [] (float v) { return v <= 0.04045f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * part (c.getFloatRed()) + 0.7152f * part (c.getFloatGreen()) + 0.0722f * part (c.getFloatBlue());
    }

    /** The same colour, mixed with white or black until it is this light. */
    Colour withLuminance (Colour c, float wanted)
    {
        const auto towards = luminance (c) < wanted ? juce::Colours::white : juce::Colours::black;
        float low = 0, high = 1;
        for (int i = 0; i < 12; ++i)
        {
            const auto middle = (low + high) / 2;
            ((luminance (c.interpolatedWith (towards, middle)) < wanted) == (towards == juce::Colours::white) ? low : high) = middle;
        }
        return c.interpolatedWith (towards, high);
    }

    Theme inColour (Theme t, Colour colour)
    {
        const auto strength = juce::jmin (1.0f, colour.getSaturation() * 2.0f);
        for (auto* c : { &t.base, &t.text, &t.soft, &t.key, &t.menu, &t.selection, &t.hover, &t.glass, &t.edge, &t.shadow, &t.groove, &t.off, &t.dent, &t.shine })
        {
            const auto s = juce::jmin (0.65f, c->getSaturation()) * strength;        // some hues shout when they are any stronger
            *c = withLuminance (Colour (colour.getHue(), s, c->getBrightness(), 1.0f), luminance (*c)).withAlpha (c->getAlpha());
        }
        const auto accent = clayWithInk (colour);
        t.accent = accent.clay;
        t.accentInk = accent.ink;
        return t;
    }

    /** Soft shapes that have been drawn before, for the current theme. */
    struct Drawn
    {
        std::map<juce::String, Image> images;
        size_t bytes = 0;
        void clear()  { images.clear(); bytes = 0; }
    } drawn;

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
        const auto scale = scaleOf (g);
        const auto full = key + "/" + juce::String (area.getWidth()) + "/" + juce::String (area.getHeight()) + "/" + juce::String (scale, 2);
        auto found = drawn.images.find (full);
        if (found == drawn.images.end())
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
            if (drawn.bytes + size > 160 * 1024 * 1024)     // resizing the window makes many sizes that are never needed again
                drawn.clear();
            drawn.bytes += size;
            found = drawn.images.emplace (full, juce::NativeImageType().convert (image)).first;
        }
        g.setOpacity (1.0f);
        g.drawImageTransformed (found->second, juce::AffineTransform::scale (1.0f / scale).translated ((float) (area.getX() - margin), (float) (area.getY() - margin)));
    }

    /** Colours that are seen through frosted glass stay lively this way. */
    void saturate (Image& image, float amount)
    {
        const Image::BitmapData data (image, Image::BitmapData::readWrite);
        for (int y = 0; y < data.height; ++y)
            for (int x = 0; x < data.width; ++x)
            {
                auto& p = *reinterpret_cast<juce::PixelARGB*> (data.getPixelPointer (x, y));
                const auto grey = 0.213f * (float) p.getRed() + 0.715f * (float) p.getGreen() + 0.072f * (float) p.getBlue();
                const auto part = [&] (juce::uint8 v) { return (juce::uint8) juce::jlimit (0, 255, juce::roundToInt (grey + ((float) v - grey) * amount)); };
                p.setARGB (255, part (p.getRed()), part (p.getGreen()), part (p.getBlue()));
            }
    }
}

const Theme& theme()  { return *current; }

void setTheme (bool dark, std::optional<Colour> colour)
{
    chosen = dark ? darkTheme : lightTheme;
    if (colour.has_value())
        chosen = inColour (chosen, *colour);
    shapes = { dark, colour };
    drawn.clear();
}

Colour colourFor (Tone tone)
{
    switch (tone)
    {
        case Tone::soft:     return current->soft;
        case Tone::warning:  return current->warning;
        case Tone::error:    return current->error;
        case Tone::good:     return current->good;
        case Tone::text:     break;
    }
    return current->text;
}

std::vector<SoftShape> sceneParts (int width, int height, float scale)     { return softParts (shapes, width, height, scale); }

void glassEdge (Graphics& g, Rectangle<float> r)
{
    g.setGradientFill (juce::ColourGradient (current->edge, r.getTopLeft(), current->edge.withMultipliedAlpha (0.45f), r.getBottomRight(), false));
    g.strokePath (rounded (r.reduced (0.75f), glassRadius), juce::PathStrokeType (1.5f));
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
    if (const auto own = groupColours.find (group); own != groupColours.end())
        return clayWithInk (own->second);
    const auto found = colours.find (group);
    return found != colours.end() ? found->second : GroupColour { Colour (0xffeedfd6), Colour (0xff574440) };
}

float contrast (Colour a, Colour b)
{
    const auto x = luminance (a) + 0.05f, y = luminance (b) + 0.05f;
    return juce::jmax (x, y) / juce::jmin (x, y);
}

GroupColour clayWithInk (Colour clay)
{
    // Dark ink of the same hue, or light ink when even black wouldn't stand out.
    const auto light = luminance (clay);
    const bool darkInk = light >= 0.179f;      // where black and white stand out equally
    const Colour ink (clay.getHue(), juce::jmin (1.0f, clay.getSaturation() * 1.4f), darkInk ? 0.4f : 1.0f, 1.0f);
    const auto wanted = darkInk ? juce::jmin (0.09f, (light + 0.05f) / 5.0f - 0.05f) : juce::jmin (1.0f, juce::jmax (0.7f, (light + 0.05f) * 5.0f - 0.05f));
    return { clay, withLuminance (ink, juce::jmax (0.0f, wanted)) };
}

Colour colourFrom (const juce::String& code)
{
    return Colour ((juce::uint32) code.removeCharacters ("#").getHexValue32() | 0xff000000u);
}

void setGroupColours (const std::map<juce::String, juce::String>& codes)
{
    groupColours.clear();
    for (auto& [group, code] : codes)
        groupColours[group] = colourFrom (code);
}

/** With a shadow under it, and light and shade at its edges. */
static void drawClay (Graphics& g, const Path& shape, float height, Colour colour, bool pressed, float lift)
{
    const auto up = pressed ? 0.3f : lift;
    if (! quick)
        juce::DropShadow (current->shadow, juce::jmax (2, juce::roundToInt (13 * up)), { 0, juce::roundToInt (6 * up) }).drawForPath (g, shape);
    g.setColour (colour);
    g.fillPath (shape);
    if (quick)
        return;
    const auto depth = juce::jlimit (0.6f, 1.0f, height / 44.0f);
    if (pressed)
    {
        innerShadow (g, shape, Colour (0x66000000 | shade), 8, { 0, 4 });
        return;
    }
    innerShadow (g, shape, Colour (0x4d000000 | shade), juce::roundToInt (8 * depth), { 0, juce::roundToInt (-5 * depth) });
    innerShadow (g, shape, juce::Colours::white.withAlpha (current->gloss), juce::roundToInt (6 * depth), { 0, juce::roundToInt (4 * depth) });
}

void clay (Graphics& g, Rectangle<int> area, float radius, Colour colour, bool pressed, float lift)
{
    if (area.isEmpty())
        return;
    cached (g, "clay" + colour.toString() + juce::String (radius) + (pressed ? "p" : "") + juce::String (lift), area, 20, [&] (Graphics& ig, Rectangle<float> r)
    {
        drawClay (ig, rounded (r, radius), r.getHeight(), colour, pressed, lift);
    });
}

void well (Graphics& g, Rectangle<int> area, float radius, Colour colour)
{
    if (area.isEmpty())
        return;
    cached (g, "well" + colour.toString() + juce::String (radius), area, 2, [&] (Graphics& ig, Rectangle<float> r)
    {
        const auto shape = rounded (r, radius);
        ig.setColour (current->shine);
        ig.fillPath (shape, juce::AffineTransform::translation (0, 1.2f));
        ig.setColour (colour);
        ig.fillPath (shape);
        if (! quick)
            innerShadow (ig, shape, current->dent, 7, { 0, 3 });
    });
}

void embossedText (Graphics& g, const juce::String& string, Rectangle<int> area, juce::Justification where, Colour colour, float highlight, int maxLines, float minimumScale)
{
    // Light letters get a dark line under them instead of a light one.
    const auto under = colour.getPerceivedBrightness() > 0.6f ? Colour (0xff050312) : juce::Colours::white;
    g.setColour (under.withAlpha (highlight * colour.getFloatAlpha()));
    g.drawFittedText (string, area.translated (0, 1), where, maxLines, minimumScale);
    g.setColour (colour);
    g.drawFittedText (string, area, where, maxLines, minimumScale);
}

static void waveform (Graphics& g, const std::vector<juce::Range<float>>& overview, Rectangle<float> area, Colour colour, bool faint = false)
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

    if (faint)
    {
        g.setColour (colour.withAlpha (0.3f));
        g.fillPath (p);
        return;
    }
    g.setColour (colour.getPerceivedBrightness() > 0.6f ? Colour (0xb3050312) : juce::Colours::white.withAlpha (0.7f));
    g.fillPath (p, juce::AffineTransform::translation (0.6f, 1.4f));
    g.setColour (colour.withAlpha (0.85f));
    g.fillPath (p);
}

void clip (Graphics& g, Rectangle<int> area, float radius, GroupColour colours, const std::vector<juce::Range<float>>& overview, const juce::String& id,
           const std::vector<juce::Range<double>>& parts)
{
    if (area.isEmpty())
        return;
    auto key = "clip" + id + colours.clay.toString() + juce::String (radius);
    if (! parts.empty())
    {
        juce::uint64 hash = 14695981039346656037ull;
        for (auto& p : parts)
            for (auto x : { p.getStart(), p.getEnd() })
                hash = (hash ^ (juce::uint64) juce::roundToInt (x * 1.0e9)) * 1099511628211ull;
        key << "/" << juce::String::toHexString ((juce::int64) hash);
    }
    cached (g, key, area, 20, [&] (Graphics& ig, Rectangle<float> r)
    {
        const auto lift = juce::jmin (1.0f, r.getHeight() / 85.0f);
        const auto wave = r.reduced (0, r.getHeight() * 0.09f);
        Path shape;
        if (parts.empty())
            shape = rounded (r, radius);
        else
        {
            ig.reduceClipRegion (rounded (r, radius));
            waveform (ig, overview, wave, current->soft, true);
            for (auto& p : parts)
            {
                const auto left = r.getX() + (float) p.getStart() * r.getWidth(), right = r.getX() + (float) p.getEnd() * r.getWidth();
                shape.addPath (rounded (Rectangle<float>::leftTopRightBottom (left, r.getY(), juce::jmax (left + 2.5f, right), r.getBottom()), juce::jmin (radius, r.getHeight() * 0.24f, 14.0f)));
            }
        }
        drawClay (ig, shape, r.getHeight(), colours.clay, false, lift);
        ig.reduceClipRegion (shape);
        waveform (ig, overview, wave, colours.ink);
    });
}

void playhead (Graphics& g, Rectangle<float> area, float radius, double where)
{
    Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (rounded (area, radius));
    const auto half = juce::jmin (2.0f, area.getHeight() / 20.0f);
    const auto x = area.getX() + 2.5f + (float) juce::jlimit (0.0, 1.0, where) * (area.getWidth() - 5.0f);
    const auto line = Rectangle<float> (x - half, area.getY(), 2.0f * half, area.getHeight());
    g.setColour (ink.withAlpha (0.55f));
    g.fillRoundedRectangle (line.expanded (1.0f, 0.0f), half + 1.0f);
    g.setColour (juce::Colours::white);
    g.fillRoundedRectangle (line.reduced (0.0f, 1.0f), half);
}

static Image load (const void* data, int size)
{
    return juce::NativeImageType().convert (juce::ImageFileFormat::loadFrom (data, (size_t) size));
}

/** These pictures have a margin for their shadow. */
static Rectangle<float> withMargin (Rectangle<float> r)  { return r.expanded (r.getWidth() * 20.0f / 472.0f); }

void logo (Graphics& g, Rectangle<int> area)
{
    cached (g, "logo", area, area.getWidth() / 8, [] (Graphics& ig, Rectangle<float> r)
    {
        r = withMargin (r);
        auto image = juce::ImageFileFormat::loadFrom (MixPrepImages::logo_png, (size_t) MixPrepImages::logo_pngSize);
        const auto pixels = juce::roundToInt (r.getWidth() * scaleOf (ig));
        while (image.getWidth() >= 2 * pixels)
            image = image.rescaled (image.getWidth() / 2, image.getHeight() / 2);
        ig.setImageResamplingQuality (Graphics::highResamplingQuality);
        ig.drawImage (image, r);
    });
}

void movingLogo (Graphics& g, Rectangle<float> area, float alpha)
{
    // Half the size looks smoother when it is shown small.
    static const auto full = load (MixPrepImages::logo_png, MixPrepImages::logo_pngSize);
    static const auto half = juce::NativeImageType().convert (juce::SoftwareImageType().convert (full).rescaled (full.getWidth() / 2, full.getHeight() / 2));
    const auto& image = area.getWidth() * scaleOf (g) < (float) half.getWidth() ? half : full;
    g.setOpacity (alpha);
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (image, withMargin (area));
    g.setOpacity (1.0f);
}

void tile (Graphics& g, Rectangle<float> area, float alpha)
{
    static const auto image = load (MixPrepImages::tile_png, MixPrepImages::tile_pngSize);
    g.setOpacity (alpha);
    g.drawImage (image, withMargin (area));
    g.setOpacity (1.0f);
}

void songLine (Graphics& g, float x, Rectangle<float> row)
{
    g.setColour (ink.withAlpha (0.55f));
    g.fillRect (row.withX (x - 2.0f).withWidth (4.0f));
    g.setColour (juce::Colours::white);
    g.fillRect (row.withX (x - 1.0f).withWidth (2.0f));
}

namespace
{
    constexpr float reduction = 8.0f;
    constexpr int margin = 10;

    Image blurred (const Image& reduced, float amount)
    {
        juce::ImageConvolutionKernel blur (15);
        blur.createGaussianBlur (amount);
        auto result = reduced.createCopy();
        blur.applyToImage (result, reduced, reduced.getBounds());
        return result;
    }

    /** The space behind everything, sharp and as it shows through the glass. The last one is kept, because only the glass
        changes when another part of the app opens. */
    struct Space
    {
        int width = 0, height = 0;
        float scale = 0;
        SoftLook look;
        Image sharp, frosted;

        void make (int w, int h, float s)
        {
            if (width == w && height == h && juce::exactlyEqual (scale, s) && look.dark == shapes.dark && look.tint == shapes.tint)
                return;
            width = w;
            height = h;
            scale = s;
            look = shapes;
            sharp = softShapes (look, w, h, s);
            // The same shapes, small and blurred. The margin keeps the edges from fading.
            frosted = blurred (softShapes (look, w, h, 1.0f / reduction, margin), 3.0f);
            saturate (frosted, look.dark ? 1.2f : 1.25f);
        }
    };
    Space space;
}

void forgetScene()  { space = {}; }

Image scene (int width, int height, float scale, const std::vector<Rectangle<int>>& glass)
{
    const auto w = (float) width, h = (float) height;
    space.make (width, height, scale);
    auto image = space.sharp.createCopy();
    {
        Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (scale));

        const auto place = [&] (const Image& picture)
        {
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.setOpacity (1.0f);
            g.drawImageTransformed (picture, juce::AffineTransform::translation ((float) -margin, (float) -margin).scaled (reduction));
        };
        // The panels' shadows are made small and blurred too, which is far quicker than at full size.
        auto under = canvas (w / reduction + 2 * margin, h / reduction + 2 * margin, 1.0f);
        {
            Graphics sg (under);
            sg.addTransform (juce::AffineTransform::scale (1.0f / reduction).translated ((float) margin, (float) margin));
            sg.setColour (current->shadow);
            for (auto& panel : glass)
                sg.fillPath (rounded (panel.toFloat().translated (0, 14.0f), glassRadius));
        }
        place (blurred (under, 1.8f));

        for (auto& panel : glass)
        {
            const auto r = panel.toFloat();
            const auto shape = rounded (r, glassRadius);
            {
                Graphics::ScopedSaveState state (g);
                g.reduceClipRegion (shape);
                place (space.frosted);
                g.setColour (current->glass);
                g.fillPath (shape);
            }
            glassEdge (g, r);
        }
    }
    return juce::NativeImageType().convert (image);
}

void tick (Graphics& g, juce::Point<float> middle, float size, Colour colour)
{
    Path p;
    p.startNewSubPath (-4.5f, 0.5f);
    p.lineTo (-1.2f, 3.8f);
    p.lineTo (4.8f, -3.6f);
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::scale (size).translated (middle));
}

void exclamation (Graphics& g, juce::Point<float> middle, float size, Colour colour)
{
    g.setColour (colour);
    g.fillRoundedRectangle (Rectangle<float> (2.6f * size, 6.4f * size).withCentre (middle.translated (0, -1.9f * size)), 1.3f * size);
    g.fillEllipse (Rectangle<float> (3.0f * size, 3.0f * size).withCentre (middle.translated (0, 4.3f * size)));
}

void dash (Graphics& g, juce::Point<float> middle, float size, Colour colour)
{
    g.setColour (colour);
    g.fillRoundedRectangle (Rectangle<float> (8.0f * size, 2.2f * size).withCentre (middle), 1.1f * size);
}

juce::PopupMenu::Options menuOptions (juce::Component& owner)
{
    return juce::PopupMenu::Options().withParentComponent (owner.getTopLevelComponent()).withDeletionCheck (owner);
}

void Backdrop::draw (Graphics& g, const std::vector<Rectangle<int>>& glass)
{
    // A new size means drawing every soft shape again, so while the size changes they are drawn plainly.
    const auto now = owner.getLocalBounds();
    if (! picture.isNull() && size != now && ! quick)
        quick = true;
    if (quick && size != now)
        settle.startTimer (120);

    const auto wanted = juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor()) * (quick ? 0.5f : 1.0f);
    if (picture.isNull() || ! juce::approximatelyEqual (wanted, scale) || panels != glass || size != now)
    {
        picture = scene (now.getWidth(), now.getHeight(), wanted, glass);
        scale = wanted;
        panels = glass;
        size = now;
    }
    g.drawImageTransformed (picture, juce::AffineTransform::scale (1.0f / scale));
}

} // namespace look

//==============================================================================
void MixPrepLook::applyTheme()
{
    const auto clear = juce::Colours::transparentBlack;
    setColour (juce::ResizableWindow::backgroundColourId, look::theme().base);
    setColour (juce::ListBox::backgroundColourId, clear);
    setColour (juce::ListBox::outlineColourId, clear);
    setColour (juce::Label::textColourId, look::theme().text);
    setColour (juce::TextButton::buttonColourId, look::theme().key);
    setColour (juce::TextButton::buttonOnColourId, look::mint);
    setColour (juce::TextButton::textColourOnId, look::ink);
    setColour (juce::TextButton::textColourOffId, look::theme().text);
    setColour (juce::ToggleButton::textColourId, look::theme().text);
    setColour (juce::TextEditor::backgroundColourId, clear);
    setColour (juce::TextEditor::textColourId, look::theme().text);
    setColour (juce::TextEditor::highlightColourId, look::mint);
    setColour (juce::TextEditor::highlightedTextColourId, look::ink);
    setColour (juce::CaretComponent::caretColourId, look::theme().text);
    setColour (juce::PopupMenu::backgroundColourId, look::theme().menu.withAlpha (0.99f));       // not opaque, for the round corners
    setColour (juce::PopupMenu::textColourId, look::theme().text);
    setColour (juce::PopupMenu::headerTextColourId, look::theme().soft);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, look::mint);
    setColour (juce::PopupMenu::highlightedTextColourId, look::ink);
    setColour (juce::ScrollBar::thumbColourId, look::theme().soft.withAlpha (0.45f));
}

juce::Typeface::Ptr MixPrepLook::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return look::nunito (f.isBold());
    return LookAndFeel_V4::getTypefaceForFont (f);
}

static void drawFocus (Graphics& g, Rectangle<int> area)
{
    g.setColour (look::theme().text);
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
            look::clay (g, area, radius, look::theme().key, down, 0.5f);
        else if (over)
        {
            g.setColour (look::theme().hover);
            g.fillRoundedRectangle (area.toFloat(), radius);
        }
    }
    else
    {
        juce::Graphics::ScopedSaveState state (g);
        if (! b.isEnabled())
            g.beginTransparencyLayer (0.45f);
        look::clay (g, area, radius, over && ! down ? colour.interpolatedWith (juce::Colours::white, look::theme().dark ? 0.12f : 0.25f) : colour, down);
        if (! b.isEnabled())
            g.endTransparencyLayer();
    }
    if (b.hasKeyboardFocus (false))
        drawFocus (g, area);
}

void MixPrepLook::drawButtonText (Graphics& g, juce::TextButton& b, bool, bool down)
{
    const auto area = clayArea (b).reduced (b.getProperties().contains ("tab") ? 0 : 6, 0).translated (0, down ? 1 : 0);
    g.setFont (look::font (area.getHeight() >= 50 ? 21.0f : 15.0f, true));
    look::embossedText (g, b.getButtonText(), area, juce::Justification::centred,
                        b.findColour (b.getToggleState() && ! b.getProperties().contains ("tab") ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f), 0.5f);
}

void MixPrepLook::drawToggleButton (Graphics& g, juce::ToggleButton& b, bool, bool)
{
    auto area = b.getLocalBounds();
    const auto track = area.removeFromRight (62).withSizeKeepingCentre (52, 28);
    const bool on = b.getToggleState();
    juce::Graphics::ScopedSaveState state (g);
    if (! b.isEnabled())
        g.setOpacity (0.5f);
    look::well (g, track, 14.0f, on ? look::mint : look::theme().off);
    look::clay (g, Rectangle<int> (22, 22).withPosition (on ? track.getRight() - 25 : track.getX() + 3, track.getY() + 3), 11.0f, look::cream, false, 0.4f);
    g.setColour (look::theme().text.withAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.setFont (look::font (15.0f));
    g.drawFittedText (b.getButtonText(), area.withTrimmedLeft (4), juce::Justification::centredLeft, 1, 0.85f);
    if (b.hasKeyboardFocus (false))
        drawFocus (g, track);
}

void MixPrepLook::drawProgressBar (Graphics& g, juce::ProgressBar& bar, int, int, double progress, const juce::String&)
{
    const auto area = bar.getLocalBounds().reduced (6, 4);
    look::well (g, area, (float) area.getHeight() / 2, look::theme().groove);
    const auto inside = area.reduced (4);
    const auto full = juce::jmax (inside.getHeight(), juce::roundToInt (inside.getWidth() * juce::jlimit (0.0, 1.0, progress)));
    look::clay (g, inside.withWidth (full), (float) inside.getHeight() / 2, look::theme().accent, false, 0.3f);
}

void MixPrepLook::drawPopupMenuBackground (Graphics& g, int width, int height)
{
    g.fillAll (look::theme().menu);
    g.setColour (look::theme().soft.withAlpha (0.35f));
    g.drawRect (0, 0, width, height);
}

void MixPrepLook::drawPopupMenuBackgroundWithOptions (Graphics& g, int width, int height, const juce::PopupMenu::Options& options)
{
    if (options.getParentComponent() == nullptr && ! juce::Desktop::canUseSemiTransparentWindows())
        return drawPopupMenuBackground (g, width, height);
    Path shape;
    shape.addRoundedRectangle (Rectangle<int> (width, height).toFloat().reduced (9.0f).translated (0, -2.0f), 18.0f);
    juce::DropShadow (look::theme().shadow, 9, { 0, 3 }).drawForPath (g, shape);
    g.setColour (look::theme().menu);
    g.fillPath (shape);
    g.setColour (look::theme().edge);
    g.strokePath (shape, juce::PathStrokeType (1.5f));
}

/** Items stay this far from the sides of a menu, for its shadow and its round corners. */
constexpr int menuSide = 15;

void MixPrepLook::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardHeight, int& width, int& height)
{
    LookAndFeel_V4::getIdealPopupMenuItemSize (text, isSeparator, standardHeight > 0 ? standardHeight : 28, width, height);
    width += 2 * menuSide;
}

void MixPrepLook::drawPopupMenuItem (Graphics& g, const Rectangle<int>& row, bool isSeparator, bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                                     const juce::String& text, const juce::String& shortcut, const juce::Drawable* icon, const Colour* colour)
{
    const auto area = row.reduced (menuSide, 0);
    const bool lit = isHighlighted && isActive && ! isSeparator;
    if (lit)
    {
        g.setColour (look::mint);
        g.fillRoundedRectangle (area.toFloat().reduced (0.0f, 1.0f), 11.0f);
        colour = &look::ink;
    }
    LookAndFeel_V4::drawPopupMenuItem (g, area, isSeparator, isActive, isHighlighted && ! lit, isTicked, hasSubMenu, text, shortcut, icon, colour);
}

void MixPrepLook::drawCallOutBoxBackground (juce::CallOutBox&, Graphics& g, const Path& shape, juce::Image&)
{
    juce::DropShadow (look::theme().shadow, 14, { 0, 4 }).drawForPath (g, shape);
    g.setColour (look::theme().menu);
    g.fillPath (shape);
    g.setColour (look::theme().edge);
    g.strokePath (shape, juce::PathStrokeType (1.5f));
}

static juce::TextLayout tooltipLayout (const juce::String& text)
{
    juce::AttributedString s;
    s.append (text, look::font (14.0f), look::theme().text);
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
    if (! e.isReadOnly() && ! e.isMultiLine())      // a large one lies in a dent of its own
        look::well (g, { width, height }, (float) height / 2, look::theme().key);
}

void MixPrepLook::drawTextEditorOutline (Graphics& g, int width, int height, juce::TextEditor& e)
{
    if (e.isReadOnly() || e.isMultiLine())
        return;
    g.setColour (look::theme().text);
    g.drawRoundedRectangle (Rectangle<int> (width, height).toFloat().reduced (1.0f), (float) height / 2, 2.0f);
}

void PlayButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds();
    const auto size = (float) area.getWidth();
    look::clay (g, area, size / 2, over && ! down ? look::theme().key.interpolatedWith (juce::Colours::white, 0.3f) : look::theme().key, down);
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
    g.setColour (look::theme().dark ? Colour (0xb0050312) : juce::Colours::white);
    g.fillPath (sign, place.translated (0, 1.4f));
    g.setColour (look::theme().text);
    g.fillPath (sign, place);
}

void LoopButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds();
    const auto size = (float) area.getWidth();
    const bool on = getToggleState();
    const auto& t = look::theme();
    const auto clay = on ? t.accent : t.key;
    look::clay (g, area, size / 2, over && ! down ? clay.interpolatedWith (juce::Colours::white, 0.3f) : clay, down);
    if (hasKeyboardFocus (false))
        drawFocus (g, area);

    // A flat ring that is open at two places, with an arrowhead at each.
    Path line, heads;
    for (int side = 0; side < 2; ++side)
    {
        const auto turn = juce::AffineTransform::rotation (juce::MathConstants<float>::pi * (float) side);
        Path half;
        half.startNewSubPath (-10.0f, 2.0f);
        half.lineTo (-10.0f, 0.0f);
        half.quadraticTo (-10.0f, -7.0f, -3.0f, -7.0f);
        half.lineTo (5.0f, -7.0f);
        line.addPath (half, turn);
        Path head;
        head.addTriangle (4.0f, -12.0f, 4.0f, -2.0f, 11.0f, -7.0f);
        heads.addPath (head, turn);
    }
    Path sign;
    juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (sign, line);
    sign.addPath (heads);
    const auto place = juce::AffineTransform::scale (size / 44.0f).translated (area.toFloat().getCentre().translated (0, down ? 1.0f : 0.0f));
    if (! on)
    {
        g.setColour (t.dark ? Colour (0xb0050312) : juce::Colours::white);
        g.fillPath (sign, place.translated (0, 1.2f));
    }
    g.setColour (on ? t.accentInk : t.text);
    g.fillPath (sign, place);
}

void MenuButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto area = clayArea (*this);
    const bool on = getToggleState();
    const auto clay = on ? look::mint : look::theme().key;
    look::clay (g, area, 16.0f, over && ! down ? clay.interpolatedWith (juce::Colours::white, look::theme().dark ? 0.12f : 0.25f) : clay, down);
    if (hasKeyboardFocus (false))
        drawFocus (g, area);
    g.setColour (on ? look::ink : look::theme().text);
    for (int i = -1; i <= 1; ++i)
        g.fillRoundedRectangle (Rectangle<float> (18.0f, 2.6f).withCentre (area.toFloat().getCentre().translated (0, 5.6f * (float) i + (down ? 1.0f : 0.0f))), 1.3f);
}

void ThemeSwitch::paintButton (Graphics& g, bool over, bool)
{
    const auto area = getLocalBounds();
    const auto h = area.getHeight();
    const auto& t = look::theme();
    const bool on = getToggleState();
    look::well (g, area, (float) h / 2, t.dark ? t.off : t.groove);
    if (hasKeyboardFocus (false))
        drawFocus (g, area);

    const auto sun = area.withWidth (h), moon = area.withLeft (area.getRight() - h);
    const auto knob = (on ? moon : sun).reduced (3);
    look::clay (g, knob, (float) knob.getHeight() / 2, over ? juce::Colours::white : look::cream, false, 0.4f);

    for (const bool isMoon : { false, true })
    {
        const auto centre = (isMoon ? moon : sun).toFloat().getCentre();
        const auto unit = (float) h / 32.0f;
        Path p;
        if (isMoon)
        {
            // A circle with a bite out of it, at the top right. The arcs meet where the two circles cross.
            const auto r = 7.4f * unit, bite = 6.2f * unit, d = 4.2f * unit;
            const auto pi = juce::MathConstants<float>::pi, towards = pi * 0.27f;
            const auto a = std::acos ((r * r + d * d - bite * bite) / (2 * r * d));
            const auto b = std::acos ((bite * bite + d * d - r * r) / (2 * bite * d));
            p.addCentredArc (0, 0, r, r, 0, towards + a, towards + 2 * pi - a, true);
            p.addCentredArc (d * std::sin (towards), -d * std::cos (towards), bite, bite, 0, towards + pi + b, towards + pi - b, false);
            p.closeSubPath();
        }
        else
        {
            p.addEllipse (Rectangle<float> (7.6f * unit, 7.6f * unit).withCentre ({}));
            for (int i = 0; i < 8; ++i)
            {
                Path ray;
                ray.addRoundedRectangle (-0.9f * unit, -8.2f * unit, 1.8f * unit, 2.8f * unit, 0.9f * unit);
                p.addPath (ray, juce::AffineTransform::rotation (juce::MathConstants<float>::pi * (float) i / 4.0f));
            }
        }
        g.setColour (isMoon == on ? look::ink : t.soft.withAlpha (0.7f));
        g.fillPath (p, juce::AffineTransform::translation (centre));
    }
}
