#include "Player.h"

Player::Player()   { output.setSource (&mixer); }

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

juce::String Player::play (const Stems& stems, bool wholeSong)
{
    auto error = openOutput();
    if (error.isEmpty() && std::none_of (stems.begin(), stems.end(), [] (auto& s) { return s.file.existsAsFile(); }))
        error = stems.size() == 1 ? "The file isn't there any more" : "The files aren't there any more";
    if (error.isNotEmpty())
    {
        pause();
        if (onMove)
            onMove();
        return error;
    }

    // The song, and stems that are played again, stay as quiet as they had to be before.
    std::vector<juce::File> wanted;
    for (auto& s : stems)
        wanted.push_back (s.file);
    if (wholeSong || song || wanted != files)
        mixer.setTrim (wholeSong ? songTrim : 1.0f);
    files = std::move (wanted);
    song = wholeSong;
    toldUnreadable = false;

    double length = 0;
    for (auto& s : stems)
        length = juce::jmax (length, s.seconds);
    if (const auto now = mixer.getPosition(); now >= length - 0.05 && ! (loopEnd > loopStart && now < loopEnd))
        mixer.setPosition (loopStart);
    mixer.setStems (stems);
    if (! playing)
        mixer.start();
    playing = true;
    stuckFor = 0;
    startTimerHz (30);
    reportTrim();
    if (onMove)
        onMove();
    return {};
}

void Player::update (const Stems& stems)
{
    if (playing)
        mixer.setStems (stems);
}

void Player::setMixing (bool mixing)
{
    mixer.setClips (mixing);
    if (mixing)
        forgetTrim();
}

void Player::forgetTrim()
{
    mixer.setTrim (1.0f);
    songTrim = 1.0f;
    reportTrim();
}

void Player::pause()
{
    if (! playing)
        return;
    playing = false;
    mixer.stop();
    pausedAt = juce::Time::getMillisecondCounter();
    startTimer (1000);
    if (onMove)
        onMove();
}

void Player::reset()
{
    if (playing)
    {
        pause();
        juce::Thread::sleep (30);       // for the short fade
    }
    closeAll();
    mixer.setPosition (0);
    songTrim = reportedTrim = 1.0f;
    files.clear();
    if (onMove)
        onMove();
}

void Player::seek (double seconds)
{
    mixer.setPosition (seconds);
    if (onMove)
        onMove();
}

void Player::setLoop (double start, double end)
{
    loopStart = end > start ? start : 0.0;
    loopEnd = end > start ? end : 0.0;
    mixer.setLoop (loopStart, loopEnd, loopEnd > loopStart);
}

void Player::reportTrim()
{
    const auto trim = mixer.getTrim();
    if (song)
        songTrim = trim;
    if (! juce::approximatelyEqual (std::exchange (reportedTrim, trim), trim) && onTurnedDown)
        onTurnedDown (trim < 1.0f ? -juce::Decibels::gainToDecibels ((double) trim) : 0.0);
}

void Player::closeAll()
{
    stopTimer();
    playing = false;
    mixer.stop();
    if (outputOpen)
        devices.removeAudioCallback (&output);
    outputOpen = false;
    devices.closeAudioDevice();
    mixer.setStems ({});
}

void Player::timerCallback()
{
    if (! playing)
    {
        // After a while the output and the files are free for other programs again. The place is kept.
        if (juce::Time::getMillisecondCounter() - pausedAt > 5000)
            closeAll();
        return;
    }

    // An output that was unplugged can also stay open without asking for sound any more.
    const auto stopWith = [this] (const juce::String& problem)
    {
        closeAll();
        if (onMove)
            onMove();
        if (onProblem)
            onProblem (problem);
    };
    const auto now = mixer.getActivity();
    stuckFor = std::exchange (activity, now) == now ? stuckFor + 1 : 0;
    if (devices.getCurrentAudioDevice() == nullptr || stuckFor > 90)
        return stopWith ("Playback stopped, because the sound output went away");

    if (const auto unreadable = mixer.getNumUnreadable(); unreadable > 0 && ! toldUnreadable)
    {
        toldUnreadable = true;
        if (unreadable >= (int) files.size())
            return stopWith (files.size() == 1 ? "This file can't be opened any more" : "These files can't be opened any more");
        if (onProblem)
            onProblem (unreadable == 1 ? juce::String ("One stem can't be opened any more, so you don't hear it")
                                       : juce::String (unreadable) + " stems can't be opened any more, so you don't hear them");
    }
    reportTrim();

    if (mixer.hasFinished())
    {
        pause();
        mixer.setPosition (loopStart);
    }
    if (onMove)
        onMove();
}
