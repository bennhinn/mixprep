#include "DawIcons.h"
#include "Look.h"
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <shobjidl.h>
 #include <shlobj.h>
#endif

using juce::Colour;
using juce::Graphics;
using juce::Path;
using juce::String;

namespace
{
    // One-colour shapes: Bitwig is from Simple Icons (CC0), the others are from fontaudio by @fefanto (CC BY 4.0).
    const char* const studioShape =
        "m31.75 129.068l7.588 18.351c.633 1.531 2.491 2.791 4.144 2.815l43.245.607c6.077.086 14.583-3.22 19.008-7.393l32.867-30.996c4.017-3.788 5.72-11.056 3.7"
        "99-16.245l-11.922-32.21l-6.356.202l3.774 8.691c1.757 4.05.57 9.77-2.666 12.793l-40.618 37.924c-3.23 3.016-9.422 5.461-13.851 5.461zm77.538 30.036c-1.1"
        "12-3.12-.01-7.442 2.465-9.652l38.921-34.763c1.233-1.101 3.578-2.004 5.227-2.016l61.154-.463c2.214-.017 4.792 1.58 5.76 3.573l3.456 7.12c.481.991-.026 "
        "1.808-1.13 1.824l-51.144.765c-2.206.033-5.342 1.252-6.993 2.711l-38.281 33.856c-2.067 1.827-3.076 5.451-2.26 8.076l6.324 20.337c.328 1.055-.31 1.896-1"
        ".41 1.877l-9.29-.156c-.556-.01-1.157-.439-1.341-.955z";
    const char* const cubaseShape =
        "M58.446 127.855L140.401 46.3l32.106 26.083s-11.13.225-20.794 3.706s-14.486 8.596-19.58 14.04c-11.146 11.915-14.325 23.365-14.243 37.955c.08 14.59 4.46"
        "2 22.448 12.94 33.133c2.87 3.619 5.696 7.099 10.508 9.728c1.64.897 8.563 5.947 13.122 7.36s16.789 1.949 16.789 1.949l-29.911 31.06z";
    const char* const reaperShape =
        "M50.455 102.855c0 25.177 39.647 105.629 77.265 105.629h.001c37.619 0 77.397-76.894 77.397-108.531c0-20.003-18.606-52.373-77.62-52.373c-59.013 0-77.043"
        " 35.758-77.043 55.275m50.039 5.634C86.402 93.277 77.656 77.857 77.656 77.857s14.41-7.175 23.824-9.091c.802-.163 1.62-.338 2.458-.516c8.997-1.916 20.18"
        "9-4.298 36.328 1.496c33.579 12.056 47.896 34.606 47.896 34.606s-21.609-17.401-45.404-20.895c-13.707-2.013-39.203 6.152-39.203 6.152s8.862 9.38 16.075 "
        "23.114c1.137 2.165 2.245 4.147 3.306 6.045c5.668 10.137 9.974 17.838 9.974 37.93c0 14.659-11.08 36.443-11.08 36.443s6.223-28.383 1.204-50.825c-3.627-1"
        "6.223-6.425-18.719-13.02-24.603c-2.528-2.255-5.615-5.008-9.52-9.224";
    const char* const proToolsShape =
        "M128 220c-50.81 0-92-41.19-92-92s41.19-92 92-92s92 41.19 92 92s-41.19 92-92 92m-.5-139.23c27.094 0 36.41 18.143 43.998 31.187c10.798 18.56 11.931 31.1"
        "54 35.889 40.868C210 140.22 210 141.57 210 127.5c0-45.563-36.937-82.5-82.5-82.5S45 81.937 45 127.5c0 11.61-1.603 13.593 2.549 25.325c20.955-6.887 30.7"
        "58-29.192 34.67-39.144c5.526-14.056 18.187-32.91 45.281-32.91zm.5 24.615c-17.128 0-31.173 32.022-34.929 39.68s-16.584 25.445-34.306 29.902c14.782 22.2"
        "17 40.049 36.858 68.735 36.858c28.448 0 53.532-14.398 68.364-36.305c-14.832-10.778-22.641-15.315-33.531-30.455c-8.994-12.504-17.205-39.68-34.333-39.68";
    const char* const liveShape =
        "M136.107 91c-1.793 0-3.247 1.46-3.247 3.224v7.538a2.415 2.415 0 0 0 2.426 2.417h71.288a2.42 2.42 0 0 0 2.426-2.417v-8.345A2.415 2.415 0 0 0 206.574 91"
        "zm-.821 19.404a2.42 2.42 0 0 0-2.426 2.417v8.345a2.415 2.415 0 0 0 2.426 2.417h71.288a2.42 2.42 0 0 0 2.426-2.417v-8.345a2.415 2.415 0 0 0-2.426-2.417"
        "zm0 21.022a2.42 2.42 0 0 0-2.426 2.417v8.344a2.415 2.415 0 0 0 2.426 2.417h71.288a2.42 2.42 0 0 0 2.426-2.417v-8.344a2.415 2.415 0 0 0-2.426-2.417zm0 "
        "21.021a2.42 2.42 0 0 0-2.426 2.417v8.344a2.415 2.415 0 0 0 2.426 2.418h71.288a2.42 2.42 0 0 0 2.426-2.418v-8.344a2.415 2.415 0 0 0-2.426-2.417zm-21.86"
        "6 12.132a2.42 2.42 0 0 0 2.422 2.421h8.36a2.415 2.415 0 0 0 2.421-2.421V93.42a2.42 2.42 0 0 0-2.422-2.42h-8.36a2.415 2.415 0 0 0-2.421 2.421zm-43.74 0"
        "A2.42 2.42 0 0 0 72.102 167h8.36a2.415 2.415 0 0 0 2.421-2.421V93.42A2.42 2.42 0 0 0 80.461 91h-8.36a2.415 2.415 0 0 0-2.421 2.421zm-9.477 0A2.42 2.42"
        " 0 0 1 57.781 167h-8.36A2.415 2.415 0 0 1 47 164.579V93.42A2.42 2.42 0 0 1 49.422 91h8.36a2.415 2.415 0 0 1 2.421 2.421zm30.537 0A2.42 2.42 0 0 0 93.1"
        "62 167h8.36a2.415 2.415 0 0 0 2.421-2.421V93.42a2.42 2.42 0 0 0-2.422-2.42h-8.36a2.415 2.415 0 0 0-2.421 2.421z";
    const char* const flShape =
        "M90.643 97.44s-4.586 0-5.309-1.005s-1.558-2.991-1.5-5.913c.058-2.921.557-3.22 1.733-5.823s1.592-3.593 3.717-6.239s2.953-3.544 6.23-6.153c3.28-2.608 3."
        "441-3.037 7.174-4.512s5.6-2.2 11.255-2.768c5.655-.566 4.472-.401 8.768.761s5.042 1.18 9.55 4.196s8.397 7.81 8.397 7.81l4.82-9.237l7.266-9.53l11.205-11"
        ".582l4.332-.101l1.392 4.69l-5.677 5.34l-8.826 11.27l-6.59 12.584s5.965-.458 11.805.587s5.267.322 9.828 3.284s6.525 3.368 10.667 10.028s4.082 7.188 4.9"
        "27 15.051s.594 8.612-1.781 14.235s-7.35 7.375-7.35 7.375l-6.042-3.86s-.155 3.837-1.171 7.152s-2.294 7.256-5.262 13.832s-3.867 8.752-8.447 16.545s-4.53"
        "3 7.476-9.561 14.097c-5.028 6.622-5.52 7.248-11.461 13.59s-5.408 7.14-11.71 11.142s-15 5.816-15 5.816s-7.236-.109-13.338-3.998c-6.102-3.888-8.627-10.0"
        "01-8.627-10.001s-2.973-7.293-4.894-15.16c-1.92-7.865-1.733-7.071-2.316-14.37c-.584-7.298-.45-8.579-.2-17.11c.251-8.532.012-8.558 1.192-16.743s1.214-9."
        "874 3.917-18.698s6.887-16.582 6.887-16.582z";
    const char* const flFruit =
        "M97.4 96.31s-4.981 6.523-8.491 16.386s-4.865 21.143-4.865 21.143s-1.057 7.613-1.178 16.826c-.122 9.214-.433 9.227.714 18.455s2.148 12.589 3.83 18.112c"
        "1.683 5.523 4.79 10.185 4.79 10.185s3.491 5.343 8.21 7.325c4.72 1.981 6.69 1.61 10.285.44s10.828-5.365 16.947-10.386c6.12-5.02 11.044-12.58 11.044-12."
        "58s7.887-10.361 12.657-18.117s5.593-9.93 8.637-16.503c3.043-6.573 4.245-8.834 5.366-13.738s1.12-10.98 1.12-10.98l-8.993-10.091l-8.248 9.205s-6.31 4.72"
        "5-11.26 5.854s-5.917.617-10.26-.946s-5.084-1.915-8.154-5.68s-4.529-9.87-4.529-9.87s-.717-10.799-.777-13.16c-.06-2.36.322-4.717.322-4.717z";
    const char* const bitwigShape =
        "M4.15 7.782a1.59 1.59 0 1 1 3.181 0 1.59 1.59 0 0 1-3.181 0zm5.741 1.591a1.59 1.59 0 1 0 0-3.181 1.59 1.59 0 0 0 0 3.181zm4.218 0a1.59 1.59 0 1 0 0-3."
        "181 1.59 1.59 0 0 0 0 3.181zm4.15 0a1.59 1.59 0 1 0 0-3.181 1.59 1.59 0 0 0 0 3.181zM5.741 10.409a1.59 1.59 0 1 0 0 3.181 1.59 1.59 0 0 0 0-3.181zm8.3"
        "68 0a1.59 1.59 0 1 0 0 3.181 1.59 1.59 0 0 0 0-3.181zm4.15 0a1.59 1.59 0 1 0 0 3.181 1.59 1.59 0 0 0 0-3.181zm4.15 3.182a1.59 1.59 0 1 0 0-3.181 1.59 "
        "1.59 0 0 0 0 3.181zM1.591 10.409a1.591 1.591 0 1 0 0 3.182 1.591 1.591 0 0 0 0-3.182zm4.15 4.218a1.59 1.59 0 1 0 0 3.181 1.59 1.59 0 0 0 0-3.181zm12.5"
        "18 0a1.59 1.59 0 1 0 0 3.181 1.59 1.59 0 0 0 0-3.181zm4.15 0a1.59 1.59 0 1 0 0 3.181 1.59 1.59 0 0 0 0-3.181zm-20.818 0a1.59 1.59 0 1 0 0 3.181 1.59 1"
        ".59 0 0 0 0-3.181m8.3-4.218a1.591 1.591 0 1 0 0 3.182 1.591 1.591 0 0 0 0-3.182Z";

    Path shape (const char* svg)        { return juce::Drawable::parseSVGPath (svg); }

    /** Several coloured shapes, drawn as large as they fit. */
    struct Drawing
    {
        struct Part { Path path; juce::FillType fill; };
        std::vector<Part> parts;

        Drawing& add (Path p, juce::FillType f)
        {
            p.setUsingNonZeroWinding (false);
            parts.push_back ({ std::move (p), std::move (f) });
            return *this;
        }

        void draw (Graphics& g, juce::Rectangle<float> area) const
        {
            juce::Rectangle<float> all;
            for (auto& p : parts)
                all = all.isEmpty() ? p.path.getBounds() : all.getUnion (p.path.getBounds());
            const auto place = juce::RectanglePlacement (juce::RectanglePlacement::centred).getTransformToFit (all, area);
            for (auto& p : parts)
            {
                g.setFillType (p.fill.transformed (place));
                g.fillPath (p.path, place);
            }
        }
    };

    Path rounded (float x, float y, float w, float h, float radius)
    {
        Path p;
        p.addRoundedRectangle (x, y, w, h, radius);
        return p;
    }

    Path disc (float x, float y, float radius)
    {
        Path p;
        p.addEllipse (x - radius, y - radius, 2 * radius, 2 * radius);
        return p;
    }

    /** Every quarter has a colour of its own. */
    void drawReaper (Graphics& g, juce::Rectangle<float> area)
    {
        const auto whole = shape (reaperShape);
        const auto place = juce::RectanglePlacement (juce::RectanglePlacement::centred).getTransformToFit (whole.getBounds(), area);
        const auto r = whole.getBounds().transformedBy (place);
        const Colour colours[] { Colour (0xffd8402f), Colour (0xfff0b429), Colour (0xff3f9c4b), Colour (0xff2f7fc1) };     // clockwise from the top left
        const auto middle = r.getRelativePoint (0.5f, 0.42f);
        g.setColour (juce::Colours::white);
        g.fillPath (whole, place);
        for (int i = 0; i < 4; ++i)
        {
            const bool right = i == 1 || i == 2, low = i >= 2;
            Graphics::ScopedSaveState state (g);
            Path quarter;
            quarter.addRectangle (juce::Rectangle<float> (middle, juce::Point<float> (right ? r.getRight() : r.getX(), low ? r.getBottom() : r.getY())));
            g.reduceClipRegion (quarter);
            g.setColour (colours[i]);
            g.fillPath (whole, place);
        }
    }

    const std::map<String, Drawing>& drawings()
    {
        static const auto all = []
        {
            std::map<String, Drawing> d;
            const auto square = rounded (28, 28, 200, 200, 34);
            auto lines = shape (studioShape);
            lines.applyTransform (juce::AffineTransform::translation (-128.0f, -128.0f).scaled (0.88f).translated (127.0f, 128.0f));
            d["studio"].add (square, juce::ColourGradient (Colour (0xff0a63c4), 28, 228, Colour (0xff3aa0ff), 228, 28, false))
                       .add (lines, juce::Colours::white);
            d["cubase"].add (shape (cubaseShape), Colour (0xffe6002b));
            d["bitwig"].add (shape (bitwigShape), Colour (0xffff5a00));
            d["protools"].add (shape (proToolsShape), Colour (0xff7826e7));
            d["ableton"].add (shape (liveShape), juce::Colours::black);
            d["fl"].add (shape (flShape), Colour (0xff3f9a48)).add (shape (flFruit), Colour (0xffff8f1c));

            // A record in its frame.
            auto& logic = d["logic"];
            const auto tilt = juce::AffineTransform::rotation (-0.13f);
            const auto add = [&] (Path p, Colour c)
            {
                p.applyTransform (tilt);
                logic.add (std::move (p), c);
            };
            add (rounded (-17, -20, 34, 40, 3), Colour (0xffd9dee2));
            add (rounded (-14.5f, -17.5f, 29, 35, 1.5f), Colour (0xff2f3b43));
            add (disc (0, -4, 11.5f), Colour (0xffb7c3ca));
            add (disc (0, -4, 7.6f), Colour (0xffd5dde1));
            add (disc (0, -4, 3.6f), Colour (0xff7f919b));
            add (disc (0, -4, 1.1f), Colour (0xff2f3b43));
            add (rounded (-5.5f, 10, 11, 4.6f, 0.8f), Colour (0xffe8ecee));

            Path folder;
            folder.startNewSubPath (2, 6);
            for (auto p : { juce::Point<float> (2, 2), { 11, 2 }, { 14, 6 }, { 28, 6 }, { 28, 24 }, { 2, 24 } })
                folder.lineTo (p);
            folder.closeSubPath();
            d["other"].add (folder.createPathWithRoundedCorners (2.6f), look::sun);
            return d;
        }();
        return all;
    }

   #if JUCE_WINDOWS
    /** The same picture as on the desktop or in the Start menu. */
    juce::Image iconOf (const juce::File& file, int size)
    {
        juce::Image image;
        IShellItemImageFactory* factory = nullptr;
        if (FAILED (SHCreateItemFromParsingName (file.getFullPathName().toWideCharPointer(), nullptr, __uuidof (IShellItemImageFactory), (void**) &factory)) || factory == nullptr)
            return image;
        HBITMAP bitmap = nullptr;
        if (SUCCEEDED (factory->GetImage ({ size, size }, SIIGBF_ICONONLY, &bitmap)) && bitmap != nullptr)
        {
            BITMAP info {};
            GetObjectW (bitmap, sizeof (info), &info);
            const int w = info.bmWidth, h = std::abs (info.bmHeight);
            if (w > 0 && h > 0 && w <= 1024 && h <= 1024)
            {
                BITMAPINFO wanted {};
                wanted.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
                wanted.bmiHeader.biWidth = w;
                wanted.bmiHeader.biHeight = -h;         // from the top down
                wanted.bmiHeader.biPlanes = 1;
                wanted.bmiHeader.biBitCount = 32;
                wanted.bmiHeader.biCompression = BI_RGB;
                std::vector<juce::uint32> pixels ((size_t) w * (size_t) h);
                const auto screen = GetDC (nullptr);
                const auto lines = GetDIBits (screen, bitmap, 0, (UINT) h, pixels.data(), &wanted, DIB_RGB_COLORS);
                ReleaseDC (nullptr, screen);
                if (lines == h)
                {
                    // Old icons have no transparency, and then it is zero everywhere.
                    const bool opaque = std::none_of (pixels.begin(), pixels.end(), [] (auto p) { return (p >> 24) != 0; });
                    image = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
                    juce::Image::BitmapData data (image, juce::Image::BitmapData::writeOnly);
                    for (int y = 0; y < h; ++y)
                        for (int x = 0; x < w; ++x)
                        {
                            const auto p = pixels[(size_t) y * (size_t) w + (size_t) x] | (opaque ? 0xff000000u : 0u);
                            reinterpret_cast<juce::PixelARGB*> (data.getPixelPointer (x, y))->set (juce::PixelARGB ((juce::uint8) (p >> 24), (juce::uint8) (p >> 16), (juce::uint8) (p >> 8), (juce::uint8) p));
                        }
                }
            }
            DeleteObject (bitmap);
        }
        factory->Release();
        return image;
    }
   #endif
}

DawIcons::DawIcons() : pool (juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("MixPrep DAWs").withDesiredThreadPriority (juce::Thread::Priority::low)) {}
DawIcons::~DawIcons()   { pool.removeAllJobs (true, -1); }

juce::File DawIcons::getShortcut (const String& id) const
{
    const auto found = shortcuts.find (id);
    return found != shortcuts.end() ? found->second : juce::File();
}

String DawIcons::getFirstInstalled() const
{
    for (auto& d : mixprep::daws())
        if (isInstalled (d.id))
            return d.id;
    return {};
}

void DawIcons::find()
{
    if (std::exchange (looked, true))
        return;
    pool.addJob ([safe = juce::WeakReference<DawIcons> (this)]
    {
        std::map<String, juce::File> found;
        std::map<String, juce::Image> images;
       #if JUCE_WINDOWS
        const auto ready = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED);
       #endif
        for (auto& daw : mixprep::findInstalledDaws (mixprep::shortcutFolders()))
        {
            found[daw.id] = daw.shortcut;
           #if JUCE_WINDOWS
            if (auto image = iconOf (daw.shortcut, 96); image.isValid())
                images[daw.id] = image;
           #endif
        }
       #if JUCE_WINDOWS
        if (SUCCEEDED (ready))
            CoUninitialize();
       #endif
        juce::MessageManager::callAsync ([safe, found, images]
        {
            if (safe == nullptr || found.empty())
                return;
            safe->shortcuts = found;
            safe->icons = images;
            if (safe->onChange)
                safe->onChange();
        });
    });
}

void DawIcons::drawChip (Graphics& g, juce::Rectangle<int> area, const String& id) const
{
    look::clay (g, area, (float) area.getHeight() * 0.32f, juce::Colours::white, false, 0.45f);
    const auto inside = area.toFloat().withSizeKeepingCentre ((float) area.getWidth() * 0.77f, (float) area.getHeight() * 0.76f);
    if (const auto icon = icons.find (id); icon != icons.end())
    {
        Graphics::ScopedSaveState state (g);
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.setOpacity (1.0f);
        g.drawImage (icon->second, inside, juce::RectanglePlacement::centred);
    }
    else if (id == "reaper")
        drawReaper (g, inside);
    else if (const auto drawing = drawings().find (id); drawing != drawings().end())
        drawing->second.draw (g, inside);
}
