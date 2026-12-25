#include "Splash.h"
#include <cmath>
#include <utility>

using juce::Graphics;
using juce::Image;
using juce::Rectangle;
using juce::AffineTransform;

namespace
{
    constexpr float pi = juce::MathConstants<float>::pi;

    float slowDown (float t)    { return 1.0f - std::pow (1.0f - t, 3.0f); }
    float glide (float t)       { return t * t * t * (t * (6.0f * t - 15.0f) + 10.0f); }
    float mix (float a, float b, float t)  { return a + (b - a) * t; }

    /** Goes a little too far and comes back. */
    float spring (float t)
    {
        const auto u = t - 1.0f;
        return 1.0f + 2.4f * u * u * u + 1.4f * u * u;
    }

    /** How high something is that falls from this height and bounces. */
    float falling (float t, float height, float bounce)
    {
        if (t < 0.5f)   return height * (1.0f - 4.0f * t * t);
        if (t < 0.82f)  return bounce * std::sin (pi * (t - 0.5f) / 0.32f);
        return bounce * 0.18f * std::sin (pi * (t - 0.82f) / 0.18f);
    }

    // The clips' places on the glass, which is 420 by 288 here.
    struct Clip { float x, y, turn, width; };       // the centre
    constexpr Clip clips[] = { { 70, 48, -24, 92 },  { 345, 74, 31, 70 },   { 215, 206, -12, 60 },
                               { 130, 232, 18, 58 }, { 362, 226, -38, 96 }, { 168, 84, 42, 80 },
                               { 270, 40, -8, 84 },  { 58, 150, 65, 62 },   { 354, 148, 12, 98 },
                               { 244, 122, -52, 66 }, { 130, 160, -30, 74 }, { 304, 172, 70, 64 } };
    constexpr float clipHeight = 26;
    constexpr double shapesAt = -110, glassAt = 620, stemsAt = 880, sortAt = 1520, logoAt = 2130, nameAt = 2480, leaveAt = 3180;

    Image canvas (float width, float height, float scale)
    {
        return { Image::ARGB, juce::jmax (1, (int) std::ceil (width * scale)), juce::jmax (1, (int) std::ceil (height * scale)), true, juce::SoftwareImageType() };
    }

    template <typename Draw>
    Image picture (float width, float height, float scale, Draw&& draw)
    {
        auto image = canvas (width, height, scale);
        {
            Graphics g (image);
            g.addTransform (AffineTransform::scale (scale));
            draw (g);
        }
        return juce::NativeImageType().convert (image);
    }
}

Splash::Splash()
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    setTitle ("Opening animation. Press any key to skip it.");
}

void Splash::setPlaces (const std::vector<Rectangle<int>>& newPanels, Rectangle<int> newLogo)
{
    panels = newPanels;
    logo = newLogo;
    const auto room = getLocalBounds().reduced (24, 20);
    const auto width = juce::jmin (620, room.getWidth(), room.getHeight() * 420 / 288);
    glass = room.withSizeKeepingCentre (width, width * 288 / 420);
    pictures = {};
    repaint();
}

void Splash::skip()
{
    if (time < length)
        setTime (juce::jmax (time, length - 1.0));
}

void Splash::setTime (double t)
{
    time = juce::jmin (t, length);
    setAlpha (1.0f - glide (part (length - 200, 200)));     // the start screen's words appear
    repaint();
}

void Splash::frame()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (painted)            // the first picture takes longer, and shouldn't cost any of the animation
        setTime (time + juce::jmin (50.0, now - lastFrame));
    lastFrame = now;
    if (time >= length && onFinish)
        std::exchange (onFinish, nullptr)();
}

//==============================================================================
void Splash::prepare (float scale)
{
    pictures = {};
    pictures.scale = scale;
    const auto w = getWidth(), h = getHeight();
    pictures.shapes = look::sceneParts (w, h, scale);
    for (auto& s : pictures.shapes)
        s.image = juce::NativeImageType().convert (s.image);
    pictures.frost = look::scene (w, h, scale, { Rectangle<int> (w, h).expanded (60) });
    pictures.resting = look::scene (w, h, scale, { glass });
    pictures.finished = look::scene (w, h, scale, panels);

    // Shadows are soft, so a small picture is enough.
    pictures.shadow = picture ((float) glass.getWidth() + 120.0f, (float) glass.getHeight() + 120.0f, 0.25f, [&] (Graphics& g)
    {
        juce::Path p;
        p.addRoundedRectangle (glass.withPosition (60, 60).toFloat(), look::glassRadius);
        juce::DropShadow (look::theme().shadow, 9, { 0, 3 }).drawForPath (g, p);
    });

    const auto unit = (float) glass.getWidth() / 420.0f;
    for (int i = 0; i < juce::numElementsInArray (clips); ++i)
        pictures.clips.push_back (picture (clips[i].width * unit + 40, clipHeight * unit + 40, scale, [&] (Graphics& g)
        {
            const auto area = Rectangle<float> (20, 20, clips[i].width * unit, clipHeight * unit).toNearestInt();
            look::clay (g, area, (float) area.getHeight() / 2, i % 3 == 0 ? look::coral : i % 3 == 1 ? look::sun : look::mint, false, 0.6f);
        }));
}

void Splash::paint (Graphics& g)
{
    if (panels.empty())
        return g.fillAll (look::theme().base);
    const auto scale = juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! juce::approximatelyEqual (scale, pictures.scale))
        prepare (scale);
    painted = true;

    // The glass at rest has a softer shadow, which comes in gradually.
    const auto atRest = part (glassAt + 480, 200), leaving = part (leaveAt, 300);
    if (atRest < 1)
        paintFalling (g);
    const auto cover = [&] (const Image& image, float alpha)
    {
        g.setOpacity (alpha);
        if (alpha > 0)
            g.drawImageTransformed (image, AffineTransform::scale (1.0f / scale));
    };
    cover (pictures.resting, atRest);
    cover (pictures.finished, leaving);
    g.setOpacity (1.0f);
    if (time >= stemsAt && time < logoAt)
        paintClips (g);
    if (time >= logoAt)
        paintLogo (g);
}

void Splash::paintFalling (Graphics& g)
{
    const auto scale = pictures.scale;
    const auto toPixels = AffineTransform::scale (1.0f / scale);
    for (int i = 0; i < (int) pictures.shapes.size(); ++i)
    {
        const auto& s = pictures.shapes[(size_t) i];
        const auto above = s.position.y + (float) s.image.getHeight() / scale;
        const auto up = i == 0 ? 0.0f : falling (part (shapesAt + 26.0 * (i - 1), 760), above, 36.0f);
        g.drawImageTransformed (s.image, toPixels.translated (s.position.x, s.position.y - up));
    }

    const auto t = part (glassAt, 520);
    if (t <= 0)
        return;
    const auto r = glass.toFloat().translated (0, (1.0f - slowDown (t)) * (float) (getHeight() - glass.getY() + 40));
    g.drawImageTransformed (pictures.shadow, AffineTransform::scale (4.0f).translated (r.getX() - 60, r.getY() - 60));
    juce::Path shape;
    shape.addRoundedRectangle (r, look::glassRadius);
    {
        Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (shape);
        g.setOpacity (1.0f);
        g.drawImageTransformed (pictures.frost, toPixels);
    }
    look::glassEdge (g, r);
}

void Splash::paintClips (Graphics& g)
{
    const auto unit = (float) glass.getWidth() / 420.0f;
    const auto origin = glass.toFloat().getPosition();
    const auto gone = part (logoAt + 440, 100);
    for (int i = 0; i < (int) pictures.clips.size(); ++i)
    {
        const auto& c = clips[i];
        const auto row = i % 3, column = i / 3;
        const auto fall = part (stemsAt + i * 20, 520);
        if (fall <= 0)
            continue;

        // Its place in the sorted rows...
        float left = 0, total = 24;
        for (int k = row; k < juce::numElementsInArray (clips); k += 3)
        {
            total += clips[k].width;
            if (k < i)
                left += clips[k].width + 8;
        }
        const juce::Point<float> sorted (210.0f - total / 2 + left + c.width / 2, 98.0f + 46.0f * (float) row);

        // ...and in the logo, where a row becomes one clip.
        constexpr float widths[] = { 344, 250, 300 };
        const auto big = 124.0f / 472.0f;
        const auto shrink = 0.62f;
        const auto room = widths[row] * big - c.width * shrink;
        const juce::Point<float> inLogo (148.0f + 64.0f * big + c.width * shrink / 2 + room * (float) column / 3.0f, 28.0f + (134.0f + 104.0f * (float) row) * big);

        const auto sorting = glide (part (sortAt + i * 16, 420)), gathering = glide (part (logoAt + 80 + i * 6, 340));
        auto centre = juce::Point<float> (c.x, c.y - falling (fall, c.y + 160.0f, 12.0f));
        centre += (sorted - juce::Point<float> (c.x, c.y)) * sorting;
        centre += (inLogo - sorted) * gathering;
        const auto turn = (c.turn + 50.0f * (1.0f - slowDown (juce::jmin (1.0f, fall * 1.6f)))) * (1.0f - sorting);
        const auto size = mix (1.0f, shrink, gathering);

        const auto& image = pictures.clips[(size_t) i];
        g.setOpacity (1.0f - gone);
        g.drawImageTransformed (image, AffineTransform::scale (1.0f / pictures.scale)
                                           .translated (-(c.width * unit + 40) / 2, -(clipHeight * unit + 40) / 2)
                                           .scaled (size).rotated (juce::degreesToRadians (turn))
                                           .translated (origin.x + centre.x * unit, origin.y + centre.y * unit));
    }
    g.setOpacity (1.0f);
}

void Splash::paintLogo (Graphics& g)
{
    const auto unit = (float) glass.getWidth() / 420.0f;
    const auto large = Rectangle<float> (148.0f * unit, 28.0f * unit, 124.0f * unit, 124.0f * unit).translated ((float) glass.getX(), (float) glass.getY());
    const auto leaving = glide (part (leaveAt, 370));

    // The empty tile goes under the clips that are still on their way.
    if (const auto t = part (logoAt, 340); time < logoAt + 540)
        look::tile (g, large.withSizeKeepingCentre (large.getWidth() * mix (0.4f, 1.0f, spring (t)), large.getHeight() * mix (0.4f, 1.0f, spring (t))), juce::jmin (1.0f, t * 4.0f));
    if (time < logoAt + 540)
        paintClips (g);

    const auto alpha = part (logoAt + 400, 140);
    if (alpha > 0)
    {
        const auto to = logo.toFloat();
        const auto place = Rectangle<float> (mix (large.getX(), to.getX(), leaving), mix (large.getY(), to.getY(), leaving),
                                             mix (large.getWidth(), to.getWidth(), leaving), mix (large.getHeight(), to.getHeight(), leaving));
        look::movingLogo (g, place, alpha);
    }

    const juce::String name ("MixPrep");
    const auto f = look::font (54.0f * unit, true);
    g.setFont (f);
    const auto width = juce::GlyphArrangement::getStringWidth (f, name);
    const auto fade = 1.0f - part (leaveAt, 200);
    for (int i = 0; i < name.length() && fade > 0; ++i)
    {
        const auto t = part (nameAt + i * 38, 360);
        if (t <= 0)
            break;
        const auto x = (float) glass.getCentreX() - width / 2 + juce::GlyphArrangement::getStringWidth (f, name.substring (0, i));
        const auto w = juce::GlyphArrangement::getStringWidth (f, name.substring (i, i + 1));
        const auto area = Rectangle<float> (x, (float) glass.getY() + 180.0f * unit, w, 72.0f * unit);
        const auto s = mix (0.6f, 1.0f, spring (t));
        Graphics::ScopedSaveState state (g);
        g.addTransform (AffineTransform::scale (s, s, area.getCentreX(), area.getCentreY()).translated (0, (1.0f - spring (t)) * 26.0f * unit));
        look::embossedText (g, name.substring (i, i + 1), area.expanded (20, 0).toNearestInt(), juce::Justification::centred,
                            look::theme().text.withAlpha (juce::jmin (1.0f, t * 2.5f) * fade));
    }
}
