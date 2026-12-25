#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <map>

/** Where the sound goes: to the output that the system uses, or to one that the user chose. When that one
    isn't there, it is the system's again until it comes back. Playing goes on through all of this. */
class SoundOutput final : private juce::ChangeListener
{
public:
    struct Choice
    {
        juce::String name;          // none means the one that the system uses
        int pair = 0;               // which two of its channels, from 0
        bool operator== (const Choice& o) const     { return name == o.name && pair == o.pair; }
    };
    struct Info
    {
        int channels = 0;
        double rate = 0;            // 0 when it isn't known
    };

    /** Another kind of outputs is for tests. */
    explicit SoundOutput (juce::AudioIODeviceCallback&, std::unique_ptr<juce::AudioIODeviceType> = nullptr);
    ~SoundOutput() override;

    /** Changes to it at once when it is open. Returns what went wrong then, or an empty string. */
    juce::String choose (const Choice&);
    const Choice& getChoice() const     { return choice; }
    /** The chosen one isn't connected. */
    bool isMissing();

    /** Those that are there now. The first is the one that the system uses. */
    juce::StringArray getNames();
    /** The one that is heard, or would be. */
    Choice getTarget();
    Info describe (const juce::String& name);

    /** Does nothing when the right one is open already. Returns what went wrong, or an empty string. */
    juce::String open();
    void close();
    bool isOpen() const                 { return opened; }

    /** Outputs came, went or changed places. */
    std::function<void()> onChange;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    juce::AudioIODeviceCallback& callback;
    juce::AudioDeviceManager devices;
    juce::AudioIODeviceType* type = nullptr;        // the only one it has
    Choice choice, now;                             // now: the one that is open
    bool opened = false;
    juce::StringArray known;
    std::map<juce::String, Info> infos;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SoundOutput)
};
