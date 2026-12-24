#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include "SongMixer.h"

/** Plays stems through the computer's usual sound output. It only reads the files.

    The place in the song is kept when other stems are played, so they can be compared. */
class Player final : private juce::Timer
{
public:
    using Stems = std::vector<mixprep::SongMixer::Stem>;

    Player();
    ~Player() override;

    /** Goes on with these stems when it is playing already. Returns what went wrong, or an empty string. */
    juce::String play (const Stems&, bool wholeSong);
    /** Changes gains, mutes and buses. The same stems go on without a break. */
    void update (const Stems&);
    void setBuses (const std::vector<float>& gains, float main)     { mixer.setBuses (gains, main); }
    void setMono (bool m)               { mixer.setMono (m); }
    /** While mixing, what is too loud distorts as it would in a DAW, and the level never changes by
        itself. Otherwise the playback is turned down. */
    void setMixing (bool);
    /** Only for listening. */
    void setVolume (float gain)         { mixer.setVolume (gain); }
    /** Plays at full level again, until it turns out to be too loud. */
    void forgetTrim();
    mixprep::SongMixer::Levels takeLevels()     { return mixer.takeLevels(); }
    void pause();
    /** Pauses, lets go of the files and goes back to the start. */
    void reset();
    void seek (double seconds);
    /** Goes around in this section. The same start and end turn it off. */
    void setLoop (double startSeconds, double endSeconds);

    bool isPlaying() const              { return playing; }
    double getPosition() const          { return mixer.getPosition(); }

    std::function<void()> onMove;                           // the position or state changed
    std::function<void (const juce::String&)> onProblem;
    /** What plays is too loud for the output, so it is quieter by this much. 0 = not any more. */
    std::function<void (double decibels)> onTurnedDown;

private:
    juce::String openOutput();
    void closeAll();
    void timerCallback() override;

    juce::AudioDeviceManager devices;
    mixprep::SongMixer mixer;
    juce::AudioSourcePlayer output;
    void reportTrim();

    std::vector<juce::File> files;
    double loopStart = 0, loopEnd = 0;
    float songTrim = 1.0f, reportedTrim = 1.0f;
    bool playing = false, outputOpen = false, song = false, toldUnreadable = false;
    juce::uint32 pausedAt = 0;
    int activity = 0, stuckFor = 0;     // timer calls without the output asking for sound
};
