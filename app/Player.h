#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include "PlaybackSource.h"

/** Plays one file at a time through the computer's usual sound output. It only reads the file.

    The place in the song is kept when another file is played, so stems can be compared. */
class Player final : private juce::Timer
{
public:
    Player();
    ~Player() override;

    /** Returns what went wrong, or an empty string. */
    juce::String play (const juce::File&);
    void pause();
    /** Pauses, lets go of the file and goes back to the start. */
    void reset();
    void seek (double seconds);

    bool isPlaying() const              { return playing; }
    const juce::File& getFile() const   { return file; }
    double getPosition() const          { return position; }

    std::function<void()> onMove;                           // the position or state changed
    std::function<void (const juce::String&)> onError;      // it stopped by itself

private:
    juce::String openOutput();
    void unload();
    void closeAll();
    void timerCallback() override;

    juce::AudioFormatManager formats;
    juce::AudioDeviceManager devices;
    juce::TimeSliceThread readAhead { "MixPrep playback" };
    juce::AudioTransportSource transport;
    std::unique_ptr<mixprep::PlaybackSource> source;
    juce::AudioSourcePlayer output;
    juce::File file;
    double position = 0, length = 0, outputRate = 0;
    bool playing = false, outputOpen = false;
    juce::uint32 pausedAt = 0;
    int stuckFor = 0;       // timer calls without any progress
};
