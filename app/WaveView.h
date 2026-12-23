#pragma once
#include "Look.h"

/** The large waveform of the selected stem. Click or drag in it to choose where to listen. */
class WaveView final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    WaveView()
    {
        setPaintingIsUnclipped (true);      // its shadow
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Click to listen from there");
        setTitle ("Waveform");
    }

    void show (const std::vector<juce::Range<float>>& newOverview, look::GroupColour newColours, const juce::String& newId)
    {
        if (id == newId && colours.clay == newColours.clay)
            return;
        overview = newOverview;
        colours = newColours;
        id = newId;
        repaint();
    }

    /** From 0 to 1. */
    void setPlayhead (double where)
    {
        if (! juce::approximatelyEqual (std::exchange (playhead, where), where))
            repaint();
    }

    std::function<void (double)> onSeek;

    void paint (juce::Graphics& g) override
    {
        const auto radius = juce::jmin (22.0f, (float) getHeight() / 2);
        look::clip (g, getLocalBounds(), radius, colours, overview, "big" + id);
        look::playhead (g, getLocalBounds().toFloat(), radius, playhead);
    }

    void mouseDown (const juce::MouseEvent& e) override     { seek (e); }
    void mouseDrag (const juce::MouseEvent& e) override     { seek (e); }

private:
    void seek (const juce::MouseEvent& e)
    {
        if (isEnabled() && onSeek && e.mods.isLeftButtonDown())
            onSeek (juce::jlimit (0.0, 1.0, (double) e.x / juce::jmax (1, getWidth())));
    }

    std::vector<juce::Range<float>> overview;
    look::GroupColour colours;
    juce::String id;
    double playhead = 0;
};

/** A round piece of clay with a play or pause sign pressed into it. */
class PlayButton final : public juce::Button
{
public:
    PlayButton() : Button ("Play")
    {
        setPaintingIsUnclipped (true);
        setMouseClickGrabsKeyboardFocus (false);
        setPlaying (false);
    }

    void setPlaying (bool now)
    {
        playing = now;
        setTitle (now ? "Pause" : "Play");
        setTooltip (now ? "Pause (Space)" : "Play (Space)");
        repaint();
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override;

private:
    bool playing = false;
};
