#include "SongMixer.h"
#include "AudioFile.h"
#include <array>
#include <cmath>
#include <limits>

namespace mixprep
{
namespace
{
    constexpr int bufferSize = 262144;          // more than 5 seconds
    constexpr int bigChunk = 98304, firstChunk = 8192;
    constexpr int fadeLength = 256;

    void measure (SongMixer::Level& level, const juce::AudioBuffer<float>& audio, int num)
    {
        double most = 0;
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* data = audio.getReadPointer (ch);
            double sum = 0;
            for (int i = 0; i < num; ++i)
                sum += (double) data[i] * data[i];
            most = juce::jmax (most, sum);
            level.peak = juce::jmax (level.peak, audio.getMagnitude (ch, 0, num));
        }
        level.energy += most;
        level.samples += num;
    }
}

struct SongMixer::Track
{
    juce::File file;
    int shift = 0;                              // these two never change
    std::shared_ptr<Track> next;                // the same file with another shift, which takes over as soon as it can
    // Only the reading thread uses these.
    std::unique_ptr<PlaybackSource> source;     // nullptr while the file is closed
    double preparedRate = 0;
    juce::Time changedAt;
    juce::int64 fileSize = -1;

    // The rest is protected by the lock.
    bool audible = true, leaving = false, joined = false, unreadable = false, standby = false;
    using Gains = std::array<float, 4>;         // left, right, left from right, right from left
    Gains wanted { 1, 1, 0, 0 }, now {};        // now: where the last block ended
    int bus = 0, index = 0;
    Parts parts;
    bool onlyGaps = false;
    CutGate gate;
    Level level;
    bool isSounding() const     { return std::any_of (now.begin(), now.end(), [] (float g) { return ! juce::exactlyEqual (g, 0.0f); }); }
    juce::int64 length = -1;                    // unknown until the file is open
    juce::AudioBuffer<float> buffer;
    juce::int64 from = 0, to = 0;               // what the buffer holds

    bool has (juce::int64 start, int num, const Timeline& timeline) const
    {
        const auto end = timeline.endOf (length);
        return unreadable || (length >= 0 && (start >= end || (from <= start && to >= juce::jmin (start + num, end))));
    }
};

//==============================================================================
juce::int64 SongMixer::Timeline::placeAt (juce::int64 m) const
{
    const auto p = place + m - moment;
    return ! loops() || p < loopEnd ? p : loopStart + (p - loopStart) % (loopEnd - loopStart);
}

juce::int64 SongMixer::Timeline::blend() const  { return juce::jmin ((juce::int64) fadeLength, (loopEnd - loopStart) / 4); }

juce::int64 SongMixer::Timeline::straightFor (juce::int64 m) const
{
    return loops() ? juce::jmax ((juce::int64) 0, loopEnd - blend() - placeAt (m)) : std::numeric_limits<juce::int64>::max() / 4;
}

juce::int64 SongMixer::Timeline::endOf (juce::int64 fileLength) const
{
    return loops() ? std::numeric_limits<juce::int64>::max() / 4 : fileLength - place + moment;
}

SongMixer::Timeline SongMixer::timelineFrom (juce::int64 moment, juce::int64 place) const
{
    const auto r = rate > 0 ? rate : 48000.0;
    return { moment, place, (juce::int64) std::llround (loopFrom * r), (juce::int64) std::llround (loopTo * r) };
}

/** Call this with the lock, while there is no sound. */
void SongMixer::goTo (juce::int64 place)
{
    position = place;
    timeline = timelineFrom (place, place);
    const bool looping = loopTo > loopFrom;
    if (! plain || looping)
    {
        ++timelineVersion;
        for (auto& t : tracks)
            t->from = t->to = place;
    }
    plain = ! looping;
}

void SongMixer::setLoop (double start, double end, bool on)
{
    start = juce::jmax (0.0, start);
    if (! on || end - start < shortestLoop)
        start = end = 0;
    {
        const juce::ScopedLock sl (lock);
        if (juce::exactlyEqual (start, loopFrom) && juce::exactlyEqual (end, loopTo))
            return;
        loopFrom = start;
        loopTo = end;
        if (seekTo >= 0)
            return;             // the new loop starts to count when it gets there
        const auto place = timeline.placeAt (position);
        if (! running || fade <= 0)
            goTo (place);
        else
        {
            // What was read ahead stays good until the first of the two would turn back.
            const auto next = timelineFrom (position, place);
            const auto same = juce::jmin (timeline.straightFor (position), next.straightFor (position));
            if (same < 4096)
            {
                seekTo = place;
                together = true;
            }
            else
            {
                timeline = next;
                plain = false;
                ++timelineVersion;
                for (auto& t : tracks)
                    t->to = juce::jmax (t->from, juce::jmin (t->to, position + same));
            }
        }
    }
    notify();
}

SongMixer::SongMixer (Opener o) : Thread ("MixPrep playback"), open (std::move (o))
{
    formats.registerBasicFormats();
    if (! open)
        open = [this] (const juce::File& file) { return openAudioFile (file, formats); };
}

SongMixer::~SongMixer()
{
    signalThreadShouldExit();
    notify();
    stopThread (-1);
}

void SongMixer::setStems (const std::vector<Stem>& stems)
{
    {
        const juce::ScopedLock sl (lock);
        length = 0;
        for (auto& t : tracks)
        {
            t->leaving = true;
            t->next = nullptr;
        }
        numStems = numHeard = 0;
        resting = false;
        for (auto& s : stems)
        {
            if (! s.standby)
                length = juce::jmax (length, s.seconds);
            const auto found = std::find_if (tracks.begin(), tracks.end(), [&] (auto& t) { return t->file == s.file && t->shift == s.shift; });
            auto track = found != tracks.end() ? *found : std::make_shared<Track>();
            if (found == tracks.end())
            {
                track->file = s.file;
                track->shift = s.shift;
                tracks.push_back (track);
            }
            if (running && fade > 0 && ! together && ! track->joined && s.audible && ! s.standby)
                for (auto& t : tracks)
                    if (t != track && t->file == s.file && t->joined && t->audible && t->leaving)
                    {
                        t->leaving = false;
                        t->next = track;
                        t->index = -1;
                    }
            track->audible = s.audible && ! s.standby;
            track->standby = s.standby;
            numHeard += track->audible;
            track->wanted = { s.left, s.right, s.leftFromRight, s.rightFromLeft };
            track->bus = juce::jmax (0, s.bus);
            track->onlyGaps = s.onlyGaps;
            if (track->parts != s.parts)
                track->parts = s.parts;
            track->index = s.standby ? -1 : numStems++;
            track->leaving = false;
        }
    }
    if (! stems.empty())
        startThread (Priority::high);       // it mostly waits for the drive, and must not wait for anything else
    notify();
}

void SongMixer::setBuses (const std::vector<BusGain>& gains, float main)
{
    const juce::ScopedLock sl (lock);
    const auto known = buses.size();
    if (gains.size() > known)
        buses.resize (gains.size());
    for (size_t i = 0; i < gains.size(); ++i)
    {
        buses[i].target = gains[i];
        if (i >= known || fade <= 0)
            buses[i].gain = gains[i];
    }
    mainTarget = main;
    if (fade <= 0)
        mainGain = main;
}

SongMixer::Levels SongMixer::takeLevels()
{
    Levels levels;
    const juce::ScopedLock sl (lock);
    levels.stems.resize ((size_t) numStems);
    for (auto& t : tracks)
        if (! t->leaving && ! t->standby && t->index >= 0)
            levels.stems[(size_t) t->index] = std::exchange (t->level, {});
    for (auto& b : buses)
        levels.buses.push_back (std::exchange (b.level, {}));
    levels.main = std::exchange (mainLevel, {});
    levels.left = std::exchange (mainLeft, 0.0);
    levels.right = std::exchange (mainRight, 0.0);
    levels.shared = std::exchange (mainShared, 0.0);
    return levels;
}

void SongMixer::start()
{
    const juce::ScopedLock sl (lock);
    finished = false;
    together = true;
    running = true;
    resting = false;
    breaks = 0;
    secondsRead = secondsReading = 0;
    notify();
}

void SongMixer::stop()  { running = waiting = false; }

void SongMixer::rest()
{
    {
        const juce::ScopedLock sl (lock);
        if (running)
            return;
        resting = true;
        fade = 0;
    }
    notify();
}

SongMixer::DriveSpeed SongMixer::getDriveSpeed() const
{
    const juce::ScopedLock sl (lock);
    return { breaks, numHeard, secondsReading > 0 ? secondsRead / secondsReading : 1000.0, readTime };
}

void SongMixer::setPosition (double seconds)
{
    {
        const juce::ScopedLock sl (lock);
        const auto target = (juce::int64) std::llround (juce::jmax (0.0, seconds) * (rate > 0 ? rate : 48000.0));
        finished = resting = false;
        if (running && fade > 0)
            seekTo = target;        // after a short fade
        else
        {
            goTo (target);
            seekTo = -1;
        }
        together = true;
    }
    notify();
}

double SongMixer::getPosition() const
{
    const juce::ScopedLock sl (lock);
    return (double) (seekTo >= 0 ? seekTo : timeline.placeAt (position)) / (rate > 0 ? rate : 48000.0);
}

int SongMixer::getNumUnreadable() const
{
    const juce::ScopedLock sl (lock);
    return (int) std::count_if (tracks.begin(), tracks.end(), [] (auto& t) { return t->unreadable && ! t->leaving && ! t->standby; });
}

bool SongMixer::isReady (int num) const
{
    const juce::ScopedLock sl (lock);
    return seekTo >= 0 || std::all_of (tracks.begin(), tracks.end(), [&] (auto& t)
    {
        return t->leaving || t->standby || t->has (position, together || ! t->joined ? (int) neededToStart (num) : num + fadeLength, timeline);
    });
}

bool SongMixer::hasPlenty() const
{
    if (! running)
        return true;
    const juce::ScopedLock sl (lock);
    const auto plenty = (int) juce::jlimit ((juce::int64) firstChunk * 4, (juce::int64) bufferSize - bigChunk, 2 * roundTime());
    return seekTo < 0 && ! together && std::all_of (tracks.begin(), tracks.end(), [&] (auto& t) { return t->leaving || ! t->audible || t->has (position, plenty, timeline); });
}

juce::int64 SongMixer::neededToStart (int num) const
{
    return juce::jmax ((juce::int64) num + fadeLength, juce::jmin ((juce::int64) bigChunk, roundTime() * 5 / 4));
}

/** A drive that has to look for its place takes much the same time for a short part as for a long one.
    With many files, parts that are too short would then take longer to read than to play. */
void SongMixer::learnReadTime (double seconds, int num)
{
    const juce::ScopedLock sl (lock);
    readTime += (seconds - readTime) * juce::jmax (0.1, 1.0 / ++timesRead);
    secondsReading += seconds;
    secondsRead += num / rate;
}

void SongMixer::prepareToPlay (int, double newRate)
{
    {
        const juce::ScopedLock sl (lock);
        if (newRate > 0 && ! juce::approximatelyEqual (newRate, rate))
        {
            const auto change = newRate / (rate > 0 ? rate : 48000.0);
            const auto place = (juce::int64) std::llround ((double) timeline.placeAt (position) * change);
            if (seekTo >= 0)
                seekTo = (juce::int64) std::llround ((double) seekTo * change);
            rate = newRate;
            goTo (place);
            ++timelineVersion;
            together = true;
            for (auto& t : tracks)
            {
                t->length = -1;
                t->from = t->to = 0;
            }
        }
        fade = 0;
    }
    notify();
}

//==============================================================================
void SongMixer::run()
{
    while (! threadShouldExit())
    {
        Tracks current;
        {
            const juce::ScopedLock sl (lock);
            // The files that are no longer wanted are closed here, after their fade.
            Tracks gone;
            for (auto it = tracks.begin(); it != tracks.end();)
                if ((*it)->leaving && (! running || ! (*it)->isSounding()))
                {
                    gone.push_back (*it);
                    it = tracks.erase (it);
                }
                else
                    ++it;
            current = tracks;
            const juce::ScopedUnlock unlocked (lock);
            gone.clear();
        }
        const bool closed = [&]
        {
            const juce::ScopedLock sl (lock);
            if (resting)
                for (auto& t : current)
                    if (std::exchange (t->unreadable, false))   // it may be there the next time
                        t->length = -1;
            return resting;
        }();
        if (closed)
            for (auto& t : current)
                t->source = nullptr;
        if (closed || ! fillOne (current))
            wait (closed || current.empty() ? -1 : 20);
    }
}

/** Gets a file ready for reading at this rate. */
bool SongMixer::openTrack (Track& t, double currentRate)
{
    const auto changedAt = t.file.getLastModificationTime();
    const auto fileSize = t.file.getSize();
    if (t.source == nullptr)
        if (auto reader = open (t.file); reader != nullptr && reader->sampleRate > 0)
            t.source = std::make_unique<PlaybackSource> (std::move (reader));
    if (t.source != nullptr)
    {
        t.source->setShift (t.shift);
        t.source->prepareToPlay (0, currentRate);
    }
    const bool same = juce::approximatelyEqual (t.preparedRate, currentRate) && t.changedAt == changedAt && t.fileSize == fileSize;
    t.preparedRate = currentRate;
    t.changedAt = changedAt;
    t.fileSize = fileSize;
    if (t.buffer.getNumSamples() == 0 && t.source != nullptr)
    {
        juce::AudioBuffer<float> fresh (2, bufferSize);
        const juce::ScopedLock sl (lock);
        t.buffer = std::move (fresh);
    }
    const juce::ScopedLock sl (lock);
    t.unreadable = t.source == nullptr;
    if (! juce::approximatelyEqual (rate, currentRate))
        return true;        // this changed meanwhile, so it comes back here
    const auto before = std::exchange (t.length, t.source != nullptr ? t.source->getTotalLength() : 0);
    if (! same || before != t.length)
        t.from = t.to = 0;
    return true;
}

/** Opens a file or reads one chunk, whatever is most urgent. */
bool SongMixer::fillOne (const Tracks& current)
{
    // What plays goes first, then what has to start, then everything that is only kept ready.
    enum { playing, toOpen, toStart, laterToOpen, rest, numKinds };
    std::array<std::shared_ptr<Track>, numKinds> found;
    std::array<juce::int64, numKinds> leastHeld;
    leastHeld.fill (bufferSize);
    juce::int64 target = 0, longEnough = 0;
    double currentRate = 0;
    int versionBefore = 0;
    {
        const juce::ScopedLock sl (lock);
        if (rate <= 0)
            return false;
        currentRate = rate;
        versionBefore = timelineVersion;
        if (seekTo >= 0 && (! plain || loopTo > loopFrom))
            return false;       // what is there still fades out; the rest is read once it has moved
        target = seekTo >= 0 ? seekTo : position;
        longEnough = juce::jmin ((juce::int64) bigChunk, 2 * roundTime());
        for (auto& t : current)
        {
            if (t->leaving || t->unreadable)
                continue;
            const auto held = t->length >= 0 && target >= t->from && target <= t->to ? t->to - target : (juce::int64) 0;
            if (t->length >= 0 && (target + held >= timeline.endOf (t->length) || held > bufferSize - bigChunk))
                continue;       // it has enough
            const bool soon = t->audible && held <= juce::jmax ((juce::int64) currentRate, longEnough);
            const auto kind = t->length < 0 ? (t->audible ? toOpen : laterToOpen) : ! soon ? rest : t->joined && ! together ? playing : toStart;
            if (found[(size_t) kind] == nullptr || held < leastHeld[(size_t) kind])
            {
                found[(size_t) kind] = t;
                leastHeld[(size_t) kind] = held;
            }
        }
    }
    const auto first = (size_t) std::distance (found.begin(), std::find_if (found.begin(), found.end(), [] (auto& t) { return t != nullptr; }));
    if (first == numKinds)
        return false;
    const auto neediest = found[first];
    const auto least = leastHeld[first];
    if (first == toOpen || first == laterToOpen || neediest->source == nullptr)
        return openTrack (*neediest, currentRate);

    auto& t = *neediest;
    juce::int64 start = 0;
    int num = 0, version = 0;
    Timeline readAlong;
    {
        const juce::ScopedLock sl (lock);
        if (seekTo >= 0 ? seekTo != target : target > position || timelineVersion != versionBefore)
            return true;        // it moved meanwhile
        version = timelineVersion;
        readAlong = timeline;
        if (target < t.from || target > t.to)
            t.from = t.to = target;
        start = t.to;
        num = (int) juce::jmin ((juce::int64) t.audible ? juce::jlimit ((juce::int64) firstChunk, (juce::int64) bigChunk, juce::jmax (least, longEnough)) : (juce::int64) bigChunk, target + bufferSize - start, timeline.endOf (t.length) - start);
    }
    if (num <= 0)
        return false;
    if (chunk.getNumSamples() < bigChunk)
        chunk.setSize (2, bigChunk);
    const auto before = juce::Time::getMillisecondCounterHiRes();
    read (*t.source, readAlong, start, num);
    learnReadTime ((juce::Time::getMillisecondCounterHiRes() - before) / 1000.0, num);

    const juce::ScopedLock sl (lock);
    if (t.to != start || version != timelineVersion || ! juce::approximatelyEqual (rate, t.preparedRate) || t.length < 0)
        return true;            // things changed meanwhile
    const auto at = (int) (start % bufferSize), part = juce::jmin (num, bufferSize - at);
    for (int ch = 0; ch < 2; ++ch)
    {
        t.buffer.copyFrom (ch, at, chunk, ch, 0, part);
        if (part < num)
            t.buffer.copyFrom (ch, 0, chunk, ch, part, num - part);
    }
    t.to = start + num;
    t.from = juce::jmax (t.from, t.to - bufferSize);
    return true;
}

/** Reads into the chunk what is heard from this moment on. */
void SongMixer::read (PlaybackSource& source, const Timeline& along, juce::int64 moment, int num)
{
    for (int done = 0; done < num;)
    {
        const auto place = along.placeAt (moment + done);
        const auto n = along.loops() ? (int) juce::jmin ((juce::int64) (num - done), along.loopEnd - place) : num - done;
        source.setNextReadPosition (place);
        source.getNextAudioBlock ({ &chunk, done, n });

        // Just before the loop turns back, it blends into what comes before its start. That way there
        // is no click, and the first beat of the loop is always complete.
        const auto blendLength = along.blend(), blendStart = along.loopEnd - blendLength;
        if (along.loops() && place + n > blendStart)
        {
            const auto first = juce::jmax (place, blendStart);
            const auto count = (int) (place + n - first);
            blended.setSize (2, fadeLength, false, false, true);
            source.setNextReadPosition (first - (along.loopEnd - along.loopStart));
            source.getNextAudioBlock ({ &blended, 0, count });
            const auto share = [&] (juce::int64 p) { return (float) (p - blendStart) / (float) blendLength; };
            for (int ch = 0; ch < 2; ++ch)
            {
                chunk.applyGainRamp (ch, done + (int) (first - place), count, 1.0f - share (first), 1.0f - share (first + count));
                chunk.addFromWithRamp (ch, done + (int) (first - place), blended.getReadPointer (ch), count, share (first), share (first + count));
            }
        }
        done += n;
    }
}

//==============================================================================
bool SongMixer::canPlay (juce::int64 from, int num)
{
    // Where the sound of a file was isn't needed any more once it can be heard where it goes, or when everything starts again.
    const auto takeOver = [this]
    {
        for (auto& t : tracks)
            if (t->next != nullptr && (together || t->next->joined || t->next->leaving))
            {
                t->next = nullptr;
                t->leaving = true;
            }
    };
    takeOver();
    bool anyJoined = false, anyNew = false, newOnesReady = true;
    for (auto& t : tracks)
    {
        if (t->leaving)
            continue;
        if (! t->audible)       // it holds up nobody, and joins again when it is there
        {
            t->joined = t->has (from, num + (int) neededToStart (num), timeline);
            continue;
        }
        const bool playing = t->joined && ! together;
        const bool enough = t->has (from, playing ? num + fadeLength : (int) neededToStart (num), timeline);     // when it has to wait, there is enough left to fade out
        if (playing && ! enough)
        {
            together = true;    // everything waits, so the files stay in step
            ++breaks;
            return false;
        }
        anyJoined = anyJoined || playing;
        anyNew = anyNew || ! playing;
        newOnesReady = newOnesReady && enough;
    }
    if (anyNew && newOnesReady)         // new ones start together too
    {
        for (auto& t : tracks)
            t->joined = t->joined || (t->audible && ! t->leaving);
        anyJoined = true;
        takeOver();
    }
    if (anyNew && ! anyJoined)
        return false;
    together = false;
    return true;
}

void SongMixer::mix (juce::AudioBuffer<float>& out, int start, int num, bool soundOn)
{
    bool changing = false;
    const auto moves = [&] (float before, float target)
    {
        changing = changing || ! juce::approximatelyEqual (before, target);
        return before;
    };
    for (auto& b : buses)
    {
        b.sum.setSize (2, num, false, false, true);
        b.sum.clear();
    }
    single.setSize (2, num, false, false, true);

    for (auto& t : tracks)
    {
        const bool on = t->audible && ! t->leaving && t->joined, wasSounding = t->isSounding();
        const auto target = on ? t->wanted : Track::Gains {};
        const auto before = std::exchange (t->now, target);
        for (size_t i = 0; i < target.size(); ++i)
            moves (before[i], target[i]);
        if ((! wasSounding && ! t->isSounding()) || t->length < 0 || t->unreadable)
            continue;
        single.clear();
        const auto first = juce::jmax (position, t->from), last = juce::jmin (position + num, t->to);
        for (auto pos = first; pos < last;)
        {
            const auto at = (int) (pos % bufferSize);
            const auto n = (int) juce::jmin (last - pos, (juce::int64) (bufferSize - at));
            const auto add = [&] (size_t gain, int to, int source)
            {
                const auto at0 = [&] (juce::int64 p) { return before[gain] + (target[gain] - before[gain]) * (float) (p - position) / (float) num; };
                if (gain < 2 || ! juce::exactlyEqual (before[gain], 0.0f) || ! juce::exactlyEqual (target[gain], 0.0f))
                    single.addFromWithRamp (to, (int) (pos - position), t->buffer.getReadPointer (source, at), n, at0 (pos), at0 (pos + n));
            };
            add (0, 0, 0);
            add (1, 1, 1);
            add (2, 0, 1);
            add (3, 1, 0);
            pos += n;
        }
        if (fade <= 0 || ! wasSounding)
            t->gate.jumpTo ((double) timeline.placeAt (position) / rate, rate, t->parts, t->onlyGaps);
        if (! t->parts.empty() || t->onlyGaps || t->gate.gain < 1.0f)
            for (int done = 0; done < num;)
            {
                const auto place = timeline.placeAt (position + done);
                const auto n = timeline.loops() ? (int) juce::jmin ((juce::int64) (num - done), timeline.loopEnd - place) : num - done;
                t->gate.apply (single, done, n, (double) place / rate, rate, t->parts, t->onlyGaps);
                done += n;
            }
        measure (t->level, single, num);
        auto& bus = buses[juce::jmin ((size_t) t->bus, buses.size() - 1)];
        for (int ch = 0; ch < 2; ++ch)
            bus.sum.addFrom (ch, 0, single, ch, 0, num);
    }
    for (auto& b : buses)
    {
        const auto before = std::exchange (b.gain, b.target);
        b.sum.applyGainRamp (0, 0, num, moves (before.left, b.target.left), b.target.left);
        b.sum.applyGainRamp (1, 0, num, moves (before.right, b.target.right), b.target.right);
        measure (b.level, b.sum, num);
        for (int ch = 0; ch < 2; ++ch)
            scratch.addFrom (ch, 0, b.sum, ch, 0, num);
    }
    scratch.applyGainRamp (0, num, moves (std::exchange (mainGain, mainTarget), mainTarget), mainTarget);
    measure (mainLevel, scratch, num);
    const auto *l = scratch.getReadPointer (0), *r = scratch.getReadPointer (1);
    for (int i = 0; i < num; ++i)
    {
        mainLeft += (double) l[i] * l[i];
        mainRight += (double) r[i] * r[i];
        mainShared += (double) l[i] * r[i];
    }
    if (clips)
        for (int ch = 0; ch < 2; ++ch)
            juce::FloatVectorOperations::clip (scratch.getWritePointer (ch), scratch.getReadPointer (ch), -1.0f, 1.0f, num);
    if (mono)
    {
        scratch.addFrom (0, 0, scratch, 1, 0, num);
        scratch.applyGain (0, 0, num, 0.5f);
        scratch.copyFrom (1, 0, scratch, 0, 0, num);
    }

    // Too loud together: turn everything down before the first sample that would distort, and leave it there.
    // Turning it up again later would make the music pump.
    const auto level = volume;
    const auto peak = juce::jmax (scratch.getMagnitude (0, 0, num), scratch.getMagnitude (1, 0, num));
    volume = trim;
    if (peak * volume > 1.0f)
    {
        volume = 0.98f / peak;
        if (! changing)         // what is fading out now shouldn't turn down what comes next
            trim = volume;
    }
    auto rampLength = juce::approximatelyEqual (volume, level) ? 0 : num;
    if (peak * level > 1.0f)
    {
        rampLength = 0;
        while (rampLength < num && std::abs (scratch.getSample (0, rampLength)) * level <= 1.0f && std::abs (scratch.getSample (1, rampLength)) * level <= 1.0f)
            ++rampLength;
    }
    if (out.getNumChannels() == 1)      // an output with one speaker plays both sides
    {
        scratch.applyGain (0.5f);
        scratch.addFrom (0, 0, scratch, 1, 0, num);
    }

    const auto fadeTo = soundOn ? 1.0f : 0.0f;
    const float heardTo = listening, heardFrom = fade > 0 ? heard : heardTo;
    heard = heardTo;
    for (int ch = 0; ch < out.getNumChannels(); ++ch)
    {
        auto* data = out.getWritePointer (ch, start);
        const auto* in = scratch.getReadPointer (juce::jmin (ch, 1));
        for (int i = 0; i < num; ++i)
        {
            const auto fading = i < fadeLength ? fade + (fadeTo - fade) * (float) i / fadeLength : fadeTo;
            const auto gain = i < rampLength ? level + (volume - level) * (float) i / (float) rampLength : volume;
            data[i] = juce::jlimit (-1.0f, 1.0f, in[i] * gain * fading) * (heardFrom + (heardTo - heardFrom) * (float) i / (float) num);
        }
    }
    fade = fadeTo;
}

void SongMixer::getNextAudioBlock (const juce::AudioSourceChannelInfo& info)
{
    ++activity;
    info.clearActiveBufferRegion();
    {
        const juce::ScopedLock sl (lock);
        const auto num = info.numSamples;
        const bool soundOn = running && seekTo < 0 && canPlay (position, num);
        waiting = running && ! soundOn;
        if (num <= 0 || (! soundOn && fade <= 0))
        {
            if (seekTo >= 0)
                goTo (std::exchange (seekTo, -1));
            return;
        }

        scratch.setSize (2, num, false, false, true);
        scratch.clear();
        mix (*info.buffer, info.startSample, num, soundOn);
        if (soundOn || seekTo < 0)
            position += soundOn ? num : juce::jmin (num, fadeLength);
        if (! soundOn && seekTo >= 0)
            goTo (std::exchange (seekTo, -1));

        if (soundOn && ! timeline.loops() && (double) timeline.placeAt (position) >= length * rate)
        {
            running = waiting = false;
            finished = true;
            fade = 0;
        }
    }
    notify();
}

} // namespace mixprep
