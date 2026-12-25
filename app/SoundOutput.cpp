#include "SoundOutput.h"

using juce::String;

namespace
{
    std::unique_ptr<juce::AudioIODeviceType> systemOutputs()
    {
       #if JUCE_WINDOWS
        // Other programs can go on using it too, so a DAW can stay open.
        return std::unique_ptr<juce::AudioIODeviceType> (juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (juce::WASAPIDeviceMode::shared));
       #elif JUCE_MAC
        return std::unique_ptr<juce::AudioIODeviceType> (juce::AudioIODeviceType::createAudioIODeviceType_CoreAudio());
       #else
        return std::unique_ptr<juce::AudioIODeviceType> (juce::AudioIODeviceType::createAudioIODeviceType_ALSA());
       #endif
    }

    /** Windows takes 10 ms at a time, at the rate the output really runs at. JUCE doesn't tell that rate and would
        ask for 44.1 kHz, and then everything is converted once more on its way out. 0 when it can't be told. */
    double ownRate (juce::AudioIODevice& device)
    {
        const auto size = device.getDefaultBufferSize();
        for (auto rate : device.getAvailableSampleRates())
            if (size > 0 && juce::approximatelyEqual (rate, size * 100.0))
                return rate;
        return 0;
    }
}

SoundOutput::SoundOutput (juce::AudioIODeviceCallback& c, std::unique_ptr<juce::AudioIODeviceType> kind) : callback (c)
{
    if (kind == nullptr)
        kind = systemOutputs();
    type = kind.get();
    if (type != nullptr)
        devices.addAudioDeviceType (std::move (kind));
    devices.addChangeListener (this);
}

SoundOutput::~SoundOutput()
{
    devices.removeChangeListener (this);
    close();
}

juce::StringArray SoundOutput::getNames()
{
    if (type == nullptr)
        return {};
    devices.getAvailableDeviceTypes();          // looks for them the first time
    auto names = type->getDeviceNames (false);
    if (const auto usual = type->getDefaultDeviceIndex (false); usual > 0)
        names.move (usual, 0);
    if (names != known)
    {
        known = names;
        infos.clear();
    }
    return names;
}

bool SoundOutput::isMissing()       { return choice.name.isNotEmpty() && ! getNames().contains (choice.name); }

SoundOutput::Choice SoundOutput::getTarget()
{
    const auto names = getNames();
    Choice target { choice.name.isNotEmpty() && ! names.contains (choice.name) ? String() : choice.name, 0 };
    if (target.name == choice.name)
        target.pair = choice.pair;
    if (target.name.isEmpty())
        target.name = names[0];
    if (target.pair > 0 && 2 * target.pair + 2 > describe (target.name).channels)
        target.pair = 0;
    return target;
}

SoundOutput::Info SoundOutput::describe (const String& name)
{
    if (! getNames().contains (name))
        return {};
    if (const auto found = infos.find (name); found != infos.end())
        return found->second;
    const auto look = [] (juce::AudioIODevice& d) { return Info { d.getOutputChannelNames().size(), ownRate (d) }; };
    Info info;
    if (auto* open = devices.getCurrentAudioDevice(); open != nullptr && opened && now.name == name)
        info = look (*open);
    else if (const auto device = std::unique_ptr<juce::AudioIODevice> (type->createDevice (name, {})))
        info = look (*device);
    if (info.channels > 0)          // or it may be busy now
        infos[name] = info;
    return info;
}

String SoundOutput::choose (const Choice& c)
{
    choice = c;
    return opened ? open() : String();
}

String SoundOutput::open()
{
    const auto target = getTarget();
    if (target.name.isEmpty())
    {
        close();
        return "No sound output was found";
    }
    if (opened && now == target && devices.getCurrentAudioDevice() != nullptr)
        return {};

    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.outputDeviceName = target.name;
    setup.useDefaultInputChannels = setup.useDefaultOutputChannels = false;
    setup.outputChannels.setRange (2 * target.pair, 2, true);
    if (const auto info = infos.find (target.name); info != infos.end())
        setup.sampleRate = info->second.rate;
    auto error = devices.setAudioDeviceSetup (setup, false);
    if (auto* device = devices.getCurrentAudioDevice(); error.isEmpty() && device != nullptr)
        if (const auto rate = ownRate (*device); rate > 0 && ! juce::approximatelyEqual (rate, device->getCurrentSampleRate()))
        {
            setup.sampleRate = rate;
            error = devices.setAudioDeviceSetup (setup, false);
        }
    if (error.isNotEmpty() || devices.getCurrentAudioDevice() == nullptr)
    {
        close();
        return target.name + " can't be opened. Another program may have it for itself";
    }
    now = target;
    if (! std::exchange (opened, true))
        devices.addAudioCallback (&callback);
    return {};
}

void SoundOutput::close()
{
    if (std::exchange (opened, false))
        devices.removeAudioCallback (&callback);
    devices.closeAudioDevice();
}

/** Also after every opening, when nothing needs to be done. */
void SoundOutput::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (opened)
        open();         // through another one, if that is the right one now
    if (onChange)
        onChange();
}
