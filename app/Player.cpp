#include "Player.h"
#include <cmath>

Player::Player()
{
    reference.mixer.setClips (true);        // it is never turned up so far that this happens
    source.setSource (&both);
}

Player::~Player()
{
    closeAll();
    source.setSource (nullptr);
}

void Player::Both::prepareToPlay (int size, double rate)
{
    second.setSize (2, size);
    player.test.rate = rate;
    player.mix.mixer.prepareToPlay (size, rate);
    player.reference.mixer.prepareToPlay (size, rate);
}

void Player::Both::getNextAudioBlock (const juce::AudioSourceChannelInfo& info)
{
    player.mix.mixer.getNextAudioBlock (info);
    const auto channels = info.buffer->getNumChannels();
    second.setSize (channels, info.numSamples, false, false, true);
    player.reference.mixer.getNextAudioBlock ({ &second, 0, info.numSamples });
    for (int ch = 0; ch < channels; ++ch)
        info.buffer->addFrom (ch, info.startSample, second, ch, 0, info.numSamples);
    player.test.add (info);
}

void Player::useReference (bool on)
{
    auto* wanted = on ? &reference : &mix;
    if (wanted == deck)
        return;
    pause();
    deck = wanted;
}

juce::String Player::playTest()
{
    pause();
    if (const auto error = output.open(); error.isNotEmpty())
        return error;
    test.position = 0;
    letGoLater();
    return {};
}

static constexpr double testStep = 1.0;     // seconds for each part

Player::TestPart Player::TestSound::getPart() const
{
    const auto now = position.load();
    const auto step = rate > 0 ? (int) (now / rate / testStep) : 0;
    return now < 0 || step > 2 ? TestPart::none : step == 0 ? TestPart::left : step == 1 ? TestPart::right : TestPart::both;
}

void Player::TestSound::add (const juce::AudioSourceChannelInfo& info)
{
    auto before = position.load(), now = before;
    const auto perSecond = rate.load();
    if (now < 0 || perSecond <= 0)
        return;
    constexpr double notes[] { 392.0, 493.88, 587.33 };         // G, B and D
    const auto gain = 0.11f * volume;
    for (int i = 0; i < info.numSamples; ++i, ++now)
    {
        const auto time = now / perSecond;
        const auto part = (int) (time / testStep);
        if (part > 2)
        {
            now = -1;
            break;
        }
        const auto inPart = time - part * testStep;
        double sound = 0;
        for (int n = 0; n < 3; ++n)
            if (const auto t = inPart - 0.07 * n; t > 0)
            {
                const auto angle = juce::MathConstants<double>::twoPi * notes[n] * t;
                sound += (std::sin (angle) + 0.35 * std::sin (2 * angle) * std::exp (-6 * t)) * std::exp (-4.5 * t) * juce::jmin (1.0, t / 0.004);
            }
        sound *= juce::jmin (1.0, (testStep - inPart) / 0.03);
        for (int ch = 0; ch < info.buffer->getNumChannels(); ++ch)
            if (part == 2 || ch == part || info.buffer->getNumChannels() == 1)
                info.buffer->addSample (ch, info.startSample + i, gain * (float) sound);
    }
    position.compare_exchange_strong (before, now);     // unless it was started again meanwhile
}

juce::String Player::play (const Stems& stems, bool wholeSong)
{
    auto error = output.open();
    if (error.isEmpty() && std::none_of (stems.begin(), stems.end(), [] (auto& s) { return ! s.standby && s.file.existsAsFile(); }))
        error = std::count_if (stems.begin(), stems.end(), [] (auto& s) { return ! s.standby; }) == 1 ? "The file isn't there any more" : "The files aren't there any more";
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
        if (! s.standby)
            wanted.push_back (s.file);
    if (isReference())
        deck->mixer.setTrim (1.0f);
    else if (wholeSong || song || wanted != deck->files)
        deck->mixer.setTrim (wholeSong ? songTrim : 1.0f);
    deck->files = std::move (wanted);
    song = wholeSong && ! isReference();
    toldUnreadable = toldSlow = false;
    test.position = -1;

    double length = 0;
    for (auto& s : stems)
        if (! s.standby)
            length = juce::jmax (length, s.seconds);
    if (const auto now = deck->mixer.getPosition(); now >= length - 0.05 && ! (deck->loopEnd > deck->loopStart && now < deck->loopEnd))
        deck->mixer.setPosition (deck->loopStart);
    deck->mixer.setStems (stems);
    if (! playing)
        deck->mixer.start();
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
    if (playing && ! isReference())
        mix.mixer.setStems (stems);
}

void Player::setMixing (bool mixing)
{
    mix.mixer.setClips (mixing);
    if (mixing)
        forgetTrim();
}

void Player::forgetTrim()
{
    mix.mixer.setTrim (1.0f);
    songTrim = 1.0f;
    reportTrim();
}

void Player::pause()
{
    if (! playing)
        return;
    playing = false;
    deck->mixer.stop();
    waitedSince = 0;
    letGoLater();
    if (onMove)
        onMove();
}

void Player::letGoLater()
{
    pausedAt = juce::Time::getMillisecondCounter();
    startTimer (1000);
}

void Player::reset()
{
    if (playing)
    {
        pause();
        juce::Thread::sleep (30);       // for the short fade
    }
    closeAll();
    mix.mixer.setStems ({});
    mix.mixer.setPosition (0);
    songTrim = reportedTrim = 1.0f;
    mix.files.clear();
    if (onMove)
        onMove();
}

void Player::seek (double seconds)
{
    deck->mixer.setPosition (seconds);
    if (! playing)
        letGoLater();       // it reads what is there now, so it can start at once
    if (onMove)
        onMove();
}

void Player::setLoop (double start, double end)
{
    deck->loopStart = end > start ? start : 0.0;
    deck->loopEnd = end > start ? end : 0.0;
    deck->mixer.setLoop (deck->loopStart, deck->loopEnd, deck->loopEnd > deck->loopStart);
}

void Player::reportTrim()
{
    const auto trim = deck->mixer.getTrim();
    if (song)
        songTrim = trim;
    if (! juce::approximatelyEqual (std::exchange (reportedTrim, trim), trim) && onTurnedDown)
        onTurnedDown (trim < 1.0f ? -juce::Decibels::gainToDecibels ((double) trim) : 0.0);
}

void Player::closeAll()
{
    stopTimer();
    playing = false;
    mix.mixer.stop();
    reference.mixer.stop();
    output.close();
    test.position = -1;
    mix.mixer.rest();
    reference.mixer.rest();
}

void Player::timerCallback()
{
    if (! playing)
    {
        // After a while the output and the files are free for other programs again. The place is kept, and
        // so is what was read ahead.
        if (juce::Time::getMillisecondCounter() - pausedAt > 5000)
            closeAll();
        return;
    }

    // When an output is unplugged, playing goes on through another one. This is for when there is none, or when it
    // stays open without asking for sound any more.
    const auto stopWith = [this] (const juce::String& problem)
    {
        closeAll();
        if (onMove)
            onMove();
        if (onProblem)
            onProblem (problem);
    };
    const auto now = deck->mixer.getActivity();
    stuckFor = std::exchange (activity, now) == now ? stuckFor + 1 : 0;
    if (stuckFor > 90)
        return stopWith ("Playback stopped, because the sound output went away");

    if (const auto unreadable = deck->mixer.getNumUnreadable(); unreadable > 0 && ! toldUnreadable)
    {
        toldUnreadable = true;
        if (unreadable >= (int) deck->files.size())
            return stopWith (deck->files.size() == 1 ? "This file can't be opened any more" : "These files can't be opened any more");
        if (onProblem)
            onProblem (unreadable == 1 ? juce::String ("One stem can't be opened any more, so you don't hear it")
                                       : juce::String (unreadable) + " stems can't be opened any more, so you don't hear them");
    }
    reportTrim();

    waitedSince = ! deck->mixer.isWaiting() ? 0 : waitedSince != 0 ? waitedSince : juce::jmax (1u, juce::Time::getMillisecondCounter());
    if (const auto speed = deck->mixer.getDriveSpeed(); speed.breaks >= 2 && ! toldSlow && speed.inTime < speed.numHeard * 1.5)
    {
        toldSlow = true;
        if (onProblem)
            onProblem ("Playback has to wait, because the drive with your stems is slow right now. It can read about " + juce::String (juce::jmax (1, (int) speed.inTime)) + " stems in time ("
                       + juce::String (speed.partSeconds * 1000.0, 1) + " ms each), and " + juce::String (speed.numHeard) + " play");
    }

    if (deck->mixer.hasFinished())
    {
        pause();
        deck->mixer.setPosition (deck->loopStart);
    }
    if (onMove)
        onMove();
}
