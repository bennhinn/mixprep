#pragma once
#include "Look.h"
#include <juce_audio_basics/juce_audio_basics.h>

/** The large waveform of the selected stem. Click in it to choose where to listen, or drag
    across it to choose a section to loop. A loop has a bar along the top that moves it, and
    its two ends can be dragged. */
class WaveView final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    WaveView();

    /** The parts are what a cut leaves, from 0 to 1; none = all of it. */
    void show (const std::vector<juce::Range<float>>& newOverview, look::GroupColour newColours, const juce::String& newId,
               const std::vector<juce::Range<double>>& newParts = {});

    /** All of these go from 0 to 1. */
    void setPlayhead (double where);
    /** Nothing is drawn for an empty section. One that is off stays visible, but quietly. */
    void setLoop (juce::Range<double> section, bool on);
    /** For writing down how long a section is. */
    void setLength (double seconds)     { length = seconds; }

    std::function<void (double)> onSeek;
    std::function<void (juce::Range<double>)> onLoop;       // when the mouse is let go

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    enum class Part { wave, start, end, bar };
    Part partAt (juce::Point<int>) const;
    double whereAt (int x) const        { return juce::jlimit (0.0, 1.0, (x - 2.5) / juce::jmax (1.0, getWidth() - 5.0)); }
    float xOf (double where) const      { return 2.5f + (float) (where * (getWidth() - 5.0)); }

    std::vector<juce::Range<float>> overview;
    std::vector<juce::Range<double>> parts;
    look::GroupColour colours;
    juce::String id;
    double playhead = 0, length = 0;
    juce::Range<double> loop, before;
    bool looping = false, dragging = false;
    Part part = Part::wave;
};

/** How loud MixPrep plays. It is only for listening. */
class VolumeControl final : public juce::Component
{
public:
    VolumeControl();
    void setDecibels (double);
    /** 0 at the far left. */
    float getGain() const   { return slider.getValue() <= slider.getMinimum() ? 0.0f : juce::Decibels::decibelsToGain ((float) slider.getValue()); }
    std::function<void (double decibels)> onChange;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Slider final : juce::Slider
    {
        void paint (juce::Graphics&) override;
    };
    Slider slider;
};

/** Two arrows that go around. It lights up while a section loops. */
class LoopButton final : public juce::Button
{
public:
    LoopButton() : Button ("Loop")
    {
        setPaintingIsUnclipped (true);
        setMouseClickGrabsKeyboardFocus (false);
        setClickingTogglesState (true);
        setTooltip ("Loop a part of the song (L)\nDrag across the waveform to choose which");
    }

    void paintButton (juce::Graphics&, bool over, bool down) override;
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
