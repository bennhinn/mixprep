#pragma once
#include "SongMixer.h"
#include "SoundOutput.h"

/** Plays stems through the sound output that the system uses, or another one. It only reads the files.

    The place in the song is kept when other stems are played, so they can be compared. */
class Player final : private juce::Timer
{
public:
    using Stems = std::vector<mixprep::SongMixer::Stem>;

    Player();
    ~Player() override;

    /** The mix and a reference song each have a deck, with a place and a loop of their own. This
        pauses the one and gets the other ready; everything about playing then belongs to that. */
    void useReference (bool);
    /** Whether others can read from the drive now without a break in what plays. Any thread may ask. */
    bool hasPlenty() const             { return mix.mixer.hasPlenty() && reference.mixer.hasPlenty(); }
    bool isReference() const            { return deck == &reference; }

    /** Goes on with these stems when it is playing already. Returns what went wrong, or an empty string. */
    juce::String play (const Stems&, bool wholeSong);
    /** Changes gains, mutes and buses of the mix. The same stems go on without a break. */
    void update (const Stems&);
    void setBuses (const std::vector<mixprep::SongMixer::BusGain>& gains, float main)     { mix.mixer.setBuses (gains, main); }
    void setMono (bool m)               { mix.mixer.setMono (m); reference.mixer.setMono (m); }
    /** How much the reference is turned up or down to be as loud as the mix. */
    void setReferenceGain (float gain)  { reference.mixer.setBuses ({ 1.0f }, gain); }
    /** While mixing, what is too loud distorts as it would in a DAW, and the level never changes by
        itself. Otherwise the playback is turned down. */
    void setMixing (bool);
    /** Only for listening. */
    void setVolume (float gain)         { mix.mixer.setVolume (gain); reference.mixer.setVolume (gain); test.volume = gain; }
    /** Which output it is, and which ones there are. It can be changed while playing. */
    SoundOutput& getOutput()            { return output; }
    /** A few notes from the left, the right and both sides. Returns what went wrong, or an empty string. */
    juce::String playTest();
    enum class TestPart { none, left, right, both };
    TestPart getTestPart() const        { return test.getPart(); }
    /** Plays at full level again, until it turns out to be too loud. */
    void forgetTrim();
    mixprep::SongMixer::Levels takeLevels()     { return deck->mixer.takeLevels(); }
    void pause();
    /** Pauses, lets go of the files and goes back to the start. */
    void reset();
    void seek (double seconds);
    /** Goes around in this section. The same start and end turn it off. */
    void setLoop (double startSeconds, double endSeconds);

    bool isPlaying() const              { return playing; }
    /** It has been silent for a moment, because the drive hasn't given enough yet. */
    bool isWaiting() const              { return playing && waitedSince != 0 && juce::Time::getMillisecondCounter() - waitedSince > 250; }
    double getPosition() const          { return deck->mixer.getPosition(); }

    std::function<void()> onMove;                           // the position or state changed
    std::function<void (const juce::String&)> onProblem;
    /** What plays is too loud for the output, so it is quieter by this much. 0 = not any more. */
    std::function<void (double decibels)> onTurnedDown;

private:
    void closeAll();
    void letGoLater();
    void timerCallback() override;

    struct Deck
    {
        mixprep::SongMixer mixer;
        std::vector<juce::File> files;
        double loopStart = 0, loopEnd = 0;
    };
    /** Both decks. At most one of them plays, and the other one fades out for a moment. */
    struct Both final : juce::AudioSource
    {
        explicit Both (Player& p) : player (p) {}
        void prepareToPlay (int, double) override;
        void releaseResources() override {}
        void getNextAudioBlock (const juce::AudioSourceChannelInfo&) override;
        Player& player;
        juce::AudioBuffer<float> second;
    };

    /** Three times the same little chord, one note after the other. */
    struct TestSound
    {
        void add (const juce::AudioSourceChannelInfo&);
        TestPart getPart() const;
        std::atomic<double> rate { 0 };
        std::atomic<int> position { -1 };       // -1 = not playing
        std::atomic<float> volume { 1.0f };
    };

    Deck mix, reference;
    Deck* deck = &mix;
    TestSound test;
    Both both { *this };
    juce::AudioSourcePlayer source;
    SoundOutput output { source };
    void reportTrim();

    float songTrim = 1.0f, reportedTrim = 1.0f;
    bool playing = false, song = false, toldUnreadable = false, toldSlow = false;
    juce::uint32 pausedAt = 0, waitedSince = 0;
    int activity = 0, stuckFor = 0;     // timer calls without the output asking for sound
};
