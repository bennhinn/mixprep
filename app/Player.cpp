#include "Player.h"

Player::Player()
{
    formats.registerBasicFormats();
    output.setSource (&transport);
}

Player::~Player()
{
    closeAll();
    output.setSource (nullptr);
}

juce::String Player::openOutput()
{
    if (outputOpen && devices.getCurrentAudioDevice() != nullptr)
        return {};
    if (outputOpen)
        devices.removeAudioCallback (&output);
    outputOpen = false;

    const auto error = devices.initialiseWithDefaultDevices (0, 2);
    if (devices.getCurrentAudioDevice() == nullptr)
        return error.isEmpty() ? juce::String ("No sound output was found") : "The sound output couldn't be opened: " + error;
    devices.addAudioCallback (&output);
    outputOpen = true;
    return {};
}

juce::String Player::play (const juce::File& next)
{
    if (playing && next == file)
        return {};
    if (playing)
        position = transport.getCurrentPosition();
    playing = false;

    const auto fail = [this] (const juce::String& error)
    {
        if (onMove)
            onMove();
        return error;
    };
    if (const auto error = openOutput(); error.isNotEmpty())
        return fail (error);

    // The file is converted to the output's rate, so a new rate means loading it again.
    const auto rate = devices.getCurrentAudioDevice()->getCurrentSampleRate();
    if (source == nullptr || next != file || ! juce::approximatelyEqual (rate, outputRate))
    {
        unload();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (next));
        if (reader == nullptr || reader->sampleRate <= 0)
            return fail (next.existsAsFile() ? "The file couldn't be opened" : "The file isn't there any more");
        file = next;
        length = (double) reader->lengthInSamples / reader->sampleRate;
        outputRate = rate;
        source = std::make_unique<mixprep::PlaybackSource> (std::move (reader));
        source->prepareToPlay (0, rate);
        readAhead.startThread();
        transport.setSource (source.get(), 65536, &readAhead);
    }

    if (position >= length - 0.05)
        position = 0;
    transport.setPosition (position);
    transport.start();
    playing = true;
    stuckFor = 0;
    startTimerHz (30);
    if (onMove)
        onMove();
    return {};
}

void Player::pause()
{
    if (! playing)
        return;
    position = juce::jmin (transport.getCurrentPosition(), length);
    playing = false;
    if (devices.getCurrentAudioDevice() != nullptr)
        transport.stop();       // waits for a short fade
    pausedAt = juce::Time::getMillisecondCounter();
    startTimer (1000);
    if (onMove)
        onMove();
}

void Player::reset()
{
    pause();
    closeAll();
    file = juce::File();
    position = length = 0;
    if (onMove)
        onMove();
}

void Player::seek (double seconds)
{
    position = juce::jmax (0.0, seconds);
    if (playing)
        transport.setPosition (juce::jmin (position, length));
    if (onMove)
        onMove();
}

void Player::unload()
{
    transport.setSource (nullptr);
    source = nullptr;
}

void Player::closeAll()
{
    stopTimer();
    playing = false;
    if (outputOpen)
        devices.removeAudioCallback (&output);
    outputOpen = false;
    devices.closeAudioDevice();
    unload();
    readAhead.stopThread (2000);
}

void Player::timerCallback()
{
    if (! playing)
    {
        // After a while the output and the file are free for other programs again. The place is kept.
        if (juce::Time::getMillisecondCounter() - pausedAt > 5000)
            closeAll();
        return;
    }

    // An output that was unplugged can also stay open without asking for sound any more.
    const auto now = transport.getCurrentPosition();
    stuckFor = juce::approximatelyEqual (now, position) && transport.isPlaying() ? stuckFor + 1 : 0;
    if (devices.getCurrentAudioDevice() == nullptr || stuckFor > 90)
    {
        closeAll();
        if (onMove)
            onMove();
        if (onError)
            onError ("Playback stopped, because the sound output went away");
        return;
    }
    if (! juce::approximatelyEqual (devices.getCurrentAudioDevice()->getCurrentSampleRate(), outputRate))
    {
        // Another output took over, with another sample rate.
        playing = false;
        if (const auto error = play (file); error.isNotEmpty() && onError)
            onError (error);
        return;
    }
    if (! transport.isPlaying())        // the end of the file
    {
        pause();
        position = 0;
    }
    else
        position = now;
    if (onMove)
        onMove();
}
