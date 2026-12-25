#include "SoftShapes.h"
#include <array>
#include <atomic>
#include <cmath>
#include <thread>

using juce::Colour;
using juce::Image;
using juce::Point;
using juce::Rectangle;

namespace look
{
namespace
{
    //==============================================================================
    // Oklab: colours halfway between two others look like it, and nothing turns grey on the way.
    struct Lab { float l = 0, a = 0, b = 0; };
    struct Rgb { float r = 0, g = 0, b = 0; };

    Lab toLab (juce::uint32 code)
    {
        const auto part = [code] (int shift)
        {
            const auto v = (float) ((code >> shift) & 255) / 255.0f;
            return v <= 0.04045f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f);
        };
        const auto r = part (16), g = part (8), b = part (0);
        const auto l = std::cbrt (0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b);
        const auto m = std::cbrt (0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b);
        const auto s = std::cbrt (0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
        return { 0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s,
                 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s,
                 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s };
    }

    Rgb toRgb (Lab c)
    {
        const auto l = std::pow (c.l + 0.3963377774f * c.a + 0.2158037573f * c.b, 3.0f);
        const auto m = std::pow (c.l - 0.1055613458f * c.a - 0.0638541728f * c.b, 3.0f);
        const auto s = std::pow (c.l - 0.0894841775f * c.a - 1.2914855480f * c.b, 3.0f);
        const auto part = [] (float v)
        {
            v = juce::jlimit (0.0f, 1.0f, v);
            return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow (v, 1.0f / 2.4f) - 0.055f;
        };
        return { part (4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s),
                 part (-1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s),
                 part (-0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s) };
    }

    //==============================================================================
    /** Colours by the side they shine on. The last number points towards us, and y points down. */
    struct Light { float x, y, z; juce::uint32 colour; };
    using Lights = std::vector<Light>;

    const Lights lavender { { -0.7f, -0.6f, 0.5f, 0xcdc3fb }, { 0, 0.1f, 1, 0xb3a2f8 }, { 0.9f, -0.1f, 0.4f, 0xd6c8f2 }, { 0, 1, 0.3f, 0xa07ae2 } };
    const Lights peach    { { 0.8f, -0.6f, 0.4f, 0xffd3a0 }, { 0, 0, 1, 0xff9fce }, { -0.9f, 0.1f, 0.4f, 0xffb4dc }, { 0.3f, 0.9f, 0.3f, 0xffc4e6 }, { -0.3f, 0.9f, 0.4f, 0xf76fae } };
    const Lights mintGreen { { -0.4f, -0.7f, 0.5f, 0x5fc9b4 }, { 0.2f, -0.2f, 1, 0x74ead8 }, { 0.9f, 0.2f, 0.4f, 0xc9f8ee }, { 0.4f, 0.9f, 0.4f, 0x23d3b4 }, { -0.7f, 0.7f, 0.4f, 0x4aa9dc } };
    const Lights pink     { { 0, -1, 0.3f, 0xc79cf0 }, { 0.2f, 0.3f, 1, 0xff72bd }, { -0.9f, 0.1f, 0.4f, 0xc5539f }, { 0.9f, 0, 0.3f, 0xff9be4 }, { 0.2f, 0.9f, 0.4f, 0xffa0c9 } };
    const Lights ice      { { -0.7f, -0.6f, 0.4f, 0xd1a6ea }, { 0.3f, -0.3f, 1, 0xc5dbfb }, { 0.9f, -0.1f, 0.4f, 0xdcf0ff }, { 0, 1, 0.3f, 0x8f9fe6 }, { -0.8f, 0.4f, 0.4f, 0xa79fe6 } };
    const Lights grape    { { -0.3f, -0.8f, 0.5f, 0xe79bf6 }, { 0.4f, -0.1f, 1, 0xd79bfb }, { -0.8f, 0.3f, 0.5f, 0x7f5cd3 }, { 0.8f, -0.6f, 0.3f, 0xf4bdf8 }, { 0.1f, 1, 0.3f, 0x8f74ea } };
    const Lights sunset   { { -0.8f, -0.2f, 0.4f, 0xff5f9e }, { 0, 0.1f, 1, 0xff6f86 }, { 0.8f, -0.6f, 0.4f, 0xffc48f }, { 0.4f, 0.9f, 0.3f, 0xffab9c } };
    const Lights blue     { { -0.7f, -0.6f, 0.4f, 0xb9cdfa }, { 0, 0.1f, 1, 0x7f98e6 }, { 0.9f, -0.2f, 0.4f, 0xaee3f2 }, { 0, 1, 0.3f, 0x6f79d6 } };

    struct Ball { float x, y, rx, ry, turn; };

    /** Balls that flow into each other, in a window of 1200 by 840. */
    struct Shape
    {
        std::vector<Ball> balls;
        const Lights* lights;
        float flow = 5, sharp = 2.6f;       // a small flow joins the balls more, and sharp keeps their colours apart
        Point<float> rim { -0.6f, 0.8f };
        float shade = 0.4f;
        juce::uint32 shadow = 0x6a7cc9;
        Point<float> drop { 10, 26 };
        float soft = 30;
        float blur = 0, fade = 1;           // out of focus
    };

    const std::vector<Shape>& shapes()
    {
        static const std::vector<Shape> all
        {
            { { { 1130, 60, 170, 170, 0 } }, &blue, 5, 2.6f, { -0.6f, 0.8f }, 0, 0, {}, 0, 26, 0.7f },
            { { { 690, 430, 190, 190, 0 } }, &blue, 5, 2.6f, { -0.6f, 0.8f }, 0, 0, {}, 0, 44, 0.4f },
            { { { 610, 60, 165, 185, 30 }, { 500, 265, 105, 150, 28 }, { 400, 450, 150, 165, 10 } }, &peach, 1.8f, 2.4f, { -0.6f, 0.8f }, 0.28f },
            { { { 150, 14, 230, 105, -22 }, { 20, 95, 130, 95, -20 } }, &lavender, 2.4f, 2.6f, { 0.6f, 0.8f }, 0.42f, 0x7a56c8 },
            { { { 915, 290, 125, 165, 0 }, { 950, 470, 150, 170, 0 }, { 1120, 640, 250, 140, 12 } }, &mintGreen, 2, 2.4f, { 0.7f, -0.5f }, 0.4f },
            { { { 44, 470, 128, 128, 0 } }, &pink, 5, 2.6f, { -0.6f, 0.8f }, 0.4f, 0x9a4aa5 },
            { { { 330, 672, 142, 130, 0 }, { 318, 752, 96, 112, 0 } }, &ice, 1.8f, 2.6f, { -0.6f, 0.8f }, 0.45f, 0x4b6fc0 },
            { { { 1130, 800, 215, 190, -30 } }, &grape, 5, 2.6f, { -0.8f, 0.5f }, 0.45f, 0x3b69b8 },
            { { { 735, 42, 34, 34, 0 } }, &sunset, 5, 2.6f, { -0.6f, 0.8f }, 0.35f, 0x6a7cc9, { 4, 10 }, 14 },
            { { { 776, 770, 32, 32, 0 } }, &pink, 5, 2.6f, { -0.6f, 0.8f }, 0.35f, 0x6a7cc9, { 4, 10 }, 14 },
            { { { 842, 20, 15, 15, 0 } }, &blue, 5, 2.6f, { -0.6f, 0.8f }, 0.3f, 0x6a7cc9, { 3, 6 }, 8 },
            { { { 1010, 122, 20, 20, 0 } }, &ice, 5, 2.6f, { -0.6f, 0.8f }, 0.3f, 0x6a7cc9, { 3, 7 }, 9 },
            { { { 90, 820, 150, 150, 0 } }, &sunset, 5, 2.6f, { -0.6f, 0.8f }, 0, 0, {}, 0, 20 },
        };
        return all;
    }

    struct Glow { float x, y, r; juce::uint32 light, dark; };
    constexpr Glow space[] = { { 0, 0, 420, 0xa5a8e6, 0x241f47 }, { 620, -60, 420, 0xc3d2f3, 0x1b1f3f }, { 1200, 0, 420, 0xcfe3f7, 0x18233f },
                               { 1200, 420, 380, 0xdcdcfa, 0x211d42 }, { 600, 420, 420, 0xd3def7, 0x191a35 }, { 0, 840, 420, 0x8fade6, 0x152140 },
                               { 640, 860, 420, 0x9cc3ec, 0x14233f }, { 1200, 860, 380, 0xb4dcf0, 0x122a40 } };

    //==============================================================================
    /** The colours of this look. */
    struct Paints
    {
        explicit Paints (const SoftLook& l) : dark (l.dark)
        {
            if (l.tint.has_value())
            {
                const auto t = toLab (l.tint->getARGB());
                hue = std::atan2 (t.b, t.a);
                strength = juce::jmin (1.0f, std::hypot (t.a, t.b) * 9.0f);
                tinted = true;
            }
        }

        Lab tint (Lab c) const
        {
            if (! tinted)
                return c;
            constexpr auto pi = juce::MathConstants<float>::pi;
            constexpr float middle = -1.4f;     // the blue of the space, which becomes the colour itself
            const auto away = std::remainder (std::atan2 (c.b, c.a) - middle, 2.0f * pi);
            const auto angle = hue + 0.3f * away, chroma = std::hypot (c.a, c.b) * strength;
            return { c.l, chroma * std::cos (angle), chroma * std::sin (angle) };
        }

        Lab spaceColour (const Glow& g) const   { return tint (toLab (dark ? g.dark : g.light)); }

        /** Of the shapes and their shadows. In the dark they are deeper, and the pale ones get some colour. */
        Lab colour (juce::uint32 code) const
        {
            auto c = toLab (code);
            if (dark)
            {
                const auto chroma = std::hypot (c.a, c.b) + 1.0e-6f, more = (chroma + 0.02f) / chroma;
                c = { 0.78f * c.l - 0.35f * juce::jmax (0.0f, c.l - 0.78f), c.a * more, c.b * more };
            }
            return tint (c);
        }

        bool dark, tinted = false;
        float hue = 0, strength = 1;
    };

    //==============================================================================
    /** A shape in this window, with everything that can be worked out before looking at pixels. */
    struct Placed
    {
        Placed (const Shape& s, const Paints& p, float w, float h) : shape (s), dark (p.dark)
        {
            // Every shape keeps its form and its place in the window, whatever the window's form is.
            const auto sx = w / 1200.0f, sy = h / 840.0f, size = std::sqrt (sx * sy);
            Point<float> middle;
            for (auto& b : s.balls)
                middle += Point<float> (b.x, b.y) / (float) s.balls.size();
            for (auto& b : s.balls)
            {
                const auto turn = juce::degreesToRadians (b.turn), c = std::cos (turn), n = std::sin (turn);
                const auto x = middle.x * sx + (b.x - middle.x) * size, y = middle.y * sy + (b.y - middle.y) * size;
                balls.push_back ({ x, y, c / (b.rx * size), n / (b.rx * size), -n / (b.ry * size), c / (b.ry * size) });
                radius += (b.rx + b.ry) * size / (2.0f * (float) s.balls.size());
                const auto reach = juce::jmax (b.rx, b.ry) * size * (s.balls.size() > 1 ? 1.28f : 1.02f);
                const auto around = Rectangle<float> (x - reach, y - reach, 2.0f * reach, 2.0f * reach);
                solid = solid.isEmpty() ? around : solid.getUnion (around);
            }
            for (auto& l : *s.lights)
            {
                const auto length = std::sqrt (l.x * l.x + l.y * l.y + l.z * l.z);
                lights.push_back ({ l.x / length, l.y / length, l.z / length, p.colour (l.colour) });
            }
            drop = s.drop * size;
            soft = s.soft * size;
            blur = s.blur * size;
            solid = solid.expanded (3.0f * blur + 2.0f);
            area = s.shade > 0 ? solid.getUnion (solid.translated (drop.x, drop.y).expanded (3.0f * soft)) : solid;
            shadow = toRgb (p.dark && s.shadow == 0x6a7cc9 ? toLab (0x050310) : p.colour (s.shadow));
        }

        /** How far inside the outline this is. Outside it is negative. Also where the surface faces there, and how near the outline is. */
        float distance (float x, float y, float* facing = nullptr, float* nearness = nullptr) const
        {
            float q[3], gx[3], gy[3];
            const auto n = balls.size();
            auto least = 1.0e9f;
            for (size_t i = 0; i < n; ++i)
            {
                const auto& b = balls[i];
                const auto dx = x - b.x, dy = y - b.y, u = b.ux * dx + b.uy * dy, v = b.vx * dx + b.vy * dy;
                q[i] = u * u + v * v;
                gx[i] = 2.0f * (u * b.ux + v * b.vx);
                gy[i] = 2.0f * (u * b.uy + v * b.vy);
                least = juce::jmin (least, q[i]);
            }
            auto together = q[0], ax = gx[0], ay = gy[0];
            if (n > 1)
            {
                float sum = 0;
                ax = ay = 0;
                for (size_t i = 0; i < n; ++i)
                {
                    const auto weight = std::exp (shape.flow * (least - q[i]));
                    sum += weight;
                    ax += weight * gx[i];
                    ay += weight * gy[i];
                }
                together = least - std::log (sum) / shape.flow;
                ax /= sum;
                ay /= sum;
            }
            if (facing != nullptr)
            {
                facing[0] = ax * radius * 0.5f;
                facing[1] = ay * radius * 0.5f;
                *nearness = juce::jlimit (0.0f, 1.0f, together);
            }
            const auto s = std::sqrt (juce::jmax (1.0e-4f, together));
            return (1.0f - s) / juce::jmax (0.25f / radius, std::hypot (ax, ay) / (2.0f * s));
        }

        Rgb colourAt (const float* facing, float nearness) const
        {
            auto nx = facing[0], ny = facing[1];
            const auto length = std::hypot (nx, ny) + 1.0e-6f, limited = length / std::pow (1.0f + std::pow (length, 7.0f), 1.0f / 7.0f);
            nx *= limited / length;
            ny *= limited / length;
            const auto nz = std::sqrt (juce::jmax (0.0f, 1.0f - nx * nx - ny * ny));
            Lab c;
            float sum = 0;
            for (auto& l : lights)
            {
                const auto weight = std::exp (shape.sharp * (nx * l.x + ny * l.y + nz * l.z));
                c = { c.l + weight * l.colour.l, c.a + weight * l.colour.a, c.b + weight * l.colour.b };
                sum += weight;
            }
            c = { c.l / sum, c.a / sum, c.b / sum };
            if (dark)       // one light, from the top right
            {
                const auto lit = std::pow (juce::jlimit (0.0f, 1.0f, (nx * 0.45f - ny * 0.62f + nz * 0.64f) * 0.5f + 0.5f), 1.4f);
                const auto f = 0.42f + 0.58f * lit, g = std::pow (f, 0.45f);
                c = { c.l * f, c.a * g, c.b * g };
            }
            const auto rim = blur > 0 ? 0.0f : std::pow (nearness, 5.0f) * juce::jlimit (0.0f, 1.0f, 0.25f + 0.75f * (nx * shape.rim.x + ny * shape.rim.y))
                                                * (dark ? 0.22f : 0.42f);
            return toRgb ({ c.l + rim * (1.0f - c.l), c.a * (1.0f - rim), c.b * (1.0f - rim) });
        }

        struct PlacedBall { float x, y, ux, uy, vx, vy; };
        struct PlacedLight { float x, y, z; Lab colour; };
        const Shape& shape;
        const bool dark;
        std::vector<PlacedBall> balls;
        std::vector<PlacedLight> lights;
        float radius = 0, soft = 0, blur = 0;
        Point<float> drop;
        Rgb shadow;
        Rectangle<float> solid, area;       // without and with its shadow
    };

    float smooth (float d)      // what is left of an edge after blurring it, at this many widths from it
    {
        const auto t = 1.0f / (1.0f + 0.33267f * std::abs (d)), tail = 0.39894228f * std::exp (-0.5f * d * d) * t * (0.4361836f + t * (-0.1201676f + t * 0.9372980f));
        return d >= 0 ? 1.0f - tail : tail;
    }

    //==============================================================================
    /** Rows of a picture that is being painted: premultiplied red, green, blue and alpha. */
    struct Rows
    {
        int left, top, width, height;
        float scale;
        std::vector<float> pixels;
    };

    /** Everything about a shape changes slowly, so it is worked out for a few places and is in between for the others.
        Only the outline is drawn pixel by pixel. */
    template <int numValues, typename At, typename Put>
    void inBetween (Rows& rows, Rectangle<float> area, int step, At&& at, Put&& put)
    {
        const auto pixels = (area * rows.scale).getSmallestIntegerContainer().getIntersection ({ rows.left, rows.top, rows.width, rows.height });
        if (pixels.isEmpty())
            return;
        const auto x0 = juce::roundToInt (std::floor ((float) pixels.getX() / (float) step)), y0 = juce::roundToInt (std::floor ((float) pixels.getY() / (float) step));
        const auto columns = (pixels.getRight() - 1) / step - x0 + 3;
        std::vector<float> upper ((size_t) (columns * numValues)), lower (upper.size()), now (upper.size());
        const auto fill = [&] (std::vector<float>& line, int row)
        {
            for (int c = 0; c < columns; ++c)
                at (((float) ((x0 + c) * step) + 0.5f) / rows.scale, ((float) (row * step) + 0.5f) / rows.scale, line.data() + (size_t) (c * numValues));
        };
        int row = y0;
        fill (upper, row);
        fill (lower, row + 1);
        for (int y = pixels.getY(); y < pixels.getBottom(); ++y)
        {
            while (y >= (row + 1) * step)
            {
                std::swap (upper, lower);
                fill (lower, ++row + 1);
            }
            const auto down = (float) (y - row * step) / (float) step;
            for (size_t i = 0; i < now.size(); ++i)
                now[i] = upper[i] + (lower[i] - upper[i]) * down;
            auto* out = rows.pixels.data() + 4 * ((size_t) (y - rows.top) * (size_t) rows.width + (size_t) (pixels.getX() - rows.left));
            for (int x = pixels.getX(); x < pixels.getRight(); ++x, out += 4)
            {
                const auto c = x / step - x0 - (x < 0 && x % step != 0 ? 1 : 0);
                const auto along = (float) (x - (x0 + c) * step) / (float) step;
                const auto* a = now.data() + (size_t) (c * numValues);
                std::array<float, (size_t) numValues> v;
                for (int i = 0; i < numValues; ++i)
                    v[(size_t) i] = a[i] + (a[i + numValues] - a[i]) * along;
                put (v.data(), out);
            }
        }
    }

    void over (float* out, const float* colour, float alpha)
    {
        const auto rest = 1.0f - alpha;
        for (int i = 0; i < 3; ++i)
            out[i] = out[i] * rest + colour[i] * alpha;
        out[3] = out[3] * rest + alpha;
    }

    void paintSpace (Rows& rows, const Paints& paints, float w, float h)
    {
        std::array<Lab, std::size (space)> colours;
        for (size_t i = 0; i < colours.size(); ++i)
            colours[i] = paints.spaceColour (space[i]);
        const auto sx = 1200.0f / w, sy = 840.0f / h;
        inBetween<3> (rows, Rectangle<float> (w, h).expanded (w), 8, [&] (float x, float y, float* v)
        {
            Lab c;
            float sum = 0;
            for (size_t i = 0; i < colours.size(); ++i)
            {
                const auto dx = x * sx - space[i].x, dy = y * sy - space[i].y;
                const auto weight = std::exp (-(dx * dx + dy * dy) / (space[i].r * space[i].r)) + 1.0e-6f;
                c = { c.l + weight * colours[i].l, c.a + weight * colours[i].a, c.b + weight * colours[i].b };
                sum += weight;
            }
            const auto rgb = toRgb ({ c.l / sum, c.a / sum, c.b / sum });
            v[0] = rgb.r; v[1] = rgb.g; v[2] = rgb.b;
        }, [] (const float* v, float* out) { over (out, v, 1.0f); });
    }

    void paintShape (Rows& rows, const Placed& p)
    {
        const auto step = juce::jlimit (1, 4, (int) (p.radius * rows.scale / 12.0f));
        if (p.shape.shade > 0)
        {
            const float colour[] { p.shadow.r, p.shadow.g, p.shadow.b };
            inBetween<1> (rows, p.area, step, [&] (float x, float y, float* v) { v[0] = p.shape.shade * smooth (p.distance (x - p.drop.x, y - p.drop.y) / p.soft); },
                          [&] (const float* v, float* out) { over (out, colour, v[0]); });
        }
        inBetween<4> (rows, p.solid, step, [&] (float x, float y, float* v)
        {
            float facing[2], nearness;
            const auto inside = p.distance (x, y, facing, &nearness);
            const auto rgb = p.colourAt (facing, nearness);
            v[0] = rgb.r; v[1] = rgb.g; v[2] = rgb.b;
            v[3] = p.blur > 0 ? p.shape.fade * smooth (inside / p.blur) : inside * rows.scale + 0.5f;
        }, [&] (const float* v, float* out)
        {
            if (v[3] > 0)
                over (out, v, juce::jmin (1.0f, v[3]));
        });
    }

    /** Paints this part of the window in strips, on several processor cores. */
    template <typename Paint>
    Image inStrips (Rectangle<float> part, float scale, bool opaque, Paint&& paint)
    {
        const auto area = (part * scale).getSmallestIntegerContainer();
        Image image (Image::ARGB, juce::jmax (1, area.getWidth()), juce::jmax (1, area.getHeight()), ! opaque, juce::SoftwareImageType());
        juce::Image::BitmapData data (image, Image::BitmapData::writeOnly);
        constexpr int strip = 48;
        std::atomic<int> next { 0 };
        const auto work = [&]
        {
            Rows rows { area.getX(), 0, image.getWidth(), 0, scale, {} };
            for (int y = next.fetch_add (strip); y < image.getHeight(); y = next.fetch_add (strip))
            {
                rows.top = area.getY() + y;
                rows.height = juce::jmin (strip, image.getHeight() - y);
                rows.pixels.assign ((size_t) rows.width * (size_t) rows.height * 4, 0.0f);
                paint (rows);
                const auto* v = rows.pixels.data();
                for (int line = 0; line < rows.height; ++line)
                {
                    auto noise = (juce::uint32) (y + line + 1) * 2654435761u;
                    for (int x = 0; x < rows.width; ++x, v += 4)
                    {
                        // A little noise, less than one step of colour, keeps slow changes from showing as stripes.
                        noise = noise * 1664525u + 1013904223u;
                        const auto round = (float) (noise >> 16) / 65536.0f;
                        const auto alpha = opaque ? 255 : (int) (v[3] * 255.0f + 0.5f);
                        const auto part8 = [&] (int i) { return (juce::uint8) juce::jlimit (0, alpha, (int) (v[i] * 255.0f + round)); };
                        reinterpret_cast<juce::PixelARGB*> (data.getPixelPointer (x, y + line))->setARGB ((juce::uint8) alpha, part8 (0), part8 (1), part8 (2));
                    }
                }
            }
        };
        const auto helpers = juce::jlimit (0, 3, (int) std::thread::hardware_concurrency() - 1);
        std::vector<std::thread> threads;
        if (image.getHeight() > 2 * strip)
            for (int i = 0; i < helpers; ++i)
                threads.emplace_back (work);
        work();
        for (auto& t : threads)
            t.join();
        return image;
    }
}

Image softShapes (const SoftLook& l, int width, int height, float scale, int margin)
{
    const auto w = (float) width, h = (float) height;
    const Paints paints (l);
    std::vector<Placed> placed;
    for (auto& s : shapes())
        placed.emplace_back (s, paints, w, h);
    return inStrips (Rectangle<float> (w, h).expanded ((float) margin / scale), scale, true, [&] (Rows& rows)
    {
        paintSpace (rows, paints, w, h);
        for (auto& p : placed)
            paintShape (rows, p);
    });
}

std::vector<SoftShape> softParts (const SoftLook& l, int width, int height, float scale)
{
    const auto w = (float) width, h = (float) height;
    const Paints paints (l);
    std::vector<SoftShape> parts;
    parts.push_back ({ inStrips ({ w, h }, scale, true, [&] (Rows& rows) { paintSpace (rows, paints, w, h); }), {} });
    for (auto& s : shapes())
    {
        const Placed p (s, paints, w, h);
        // What is above or below the window is there too, because they move up and down.
        const auto area = (p.area.getIntersection ({ 0, p.area.getY(), w, p.area.getHeight() }) * scale).getSmallestIntegerContainer().toFloat() / scale;
        parts.push_back ({ inStrips (area, scale, false, [&] (Rows& rows) { paintShape (rows, p); }), area.getPosition() });
    }
    return parts;
}

} // namespace look
