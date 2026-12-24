#include "References.h"
#include <cmath>
#include <thread>

using namespace mixprep;
using juce::String;

namespace
{
    bool same (const std::vector<SideGains>& a, const std::vector<SideGains>& b)
    {
        return a.size() == b.size() && std::equal (a.begin(), a.end(), b.begin(), [] (auto& x, auto& y)
        {
            return juce::exactlyEqual (x.left, y.left) && juce::exactlyEqual (x.right, y.right)
                   && juce::exactlyEqual (x.leftFromRight, y.leftFromRight) && juce::exactlyEqual (x.rightFromLeft, y.rightFromLeft);
        });
    }
}

References::References() : pool (juce::ThreadPoolOptions().withNumberOfThreads (2).withThreadName ("MixPrep listening").withDesiredThreadPriority (juce::Thread::Priority::low)) {}

References::~References()
{
    *stopAll = true;
    if (stopMix != nullptr)
        *stopMix = true;
    pool.removeAllJobs (true, -1);
}

//==============================================================================
String References::toText() const
{
    juce::Array<juce::var> all;
    for (auto& s : songs)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("file", s->file.getFullPathName());
        o->setProperty ("loopStart", s->loopStart);
        o->setProperty ("loopEnd", s->loopEnd);
        o->setProperty ("loops", s->loops);
        all.add (juce::var (o));
    }
    auto* root = new juce::DynamicObject();
    root->setProperty ("songs", all);
    root->setProperty ("current", current);
    return juce::JSON::toString (juce::var (root), true);
}

void References::fromText (const String& text)
{
    const auto root = juce::JSON::parse (text);
    songs.clear();
    if (auto* all = root["songs"].getArray())
        for (auto& v : *all)
            if (const auto path = v["file"].toString(); juce::File::isAbsolutePath (path))
            {
                auto s = std::make_shared<Song>();
                s->file = juce::File (path);
                s->name = s->file.getFileNameWithoutExtension();
                const double from = v["loopStart"], to = v["loopEnd"];
                if (std::isfinite (from) && std::isfinite (to) && from >= 0 && to > from)
                {
                    s->loopStart = from;
                    s->loopEnd = to;
                    s->loops = v["loops"];
                }
                songs.push_back (s);
            }
    current = juce::jlimit (-1, (int) songs.size() - 1, (int) root["current"]);
    if (current < 0 && ! songs.empty())
        current = 0;
}

void References::add (const juce::File& file)
{
    for (int i = 0; i < (int) songs.size(); ++i)
        if (songs[(size_t) i]->file == file)
        {
            if (songs[(size_t) i]->error.isNotEmpty())      // it may be there again
                songs[(size_t) i]->asked = false;
            return choose (i);
        }
    auto s = std::make_shared<Song>();
    s->file = file;
    s->name = file.getFileNameWithoutExtension();
    songs.push_back (s);
    choose ((int) songs.size() - 1);
}

void References::remove (int index)
{
    songs.erase (songs.begin() + index);
    if (current >= index)
        --current;
    choose (juce::jmax (current, songs.empty() ? -1 : 0));
}

void References::choose (int index)
{
    current = index;
    comparison = {};
    songPart = {};
    if (auto* s = getCurrent())
    {
        if (s->loops)
            songPart = { s->loopStart, s->loopEnd };
        if (active && ! s->asked)
            load (songs[(size_t) current]);
    }
    dirty = true;
    tell();
}

/** The playback always goes first, because a slow drive can't do both. */
bool References::waitsOrStops (const std::atomic<bool>& stop) const
{
    while (! stop && ! *stopAll && mayRead && ! mayRead())
        juce::Thread::sleep (20);
    return stop || *stopAll;
}

void References::load (const std::shared_ptr<Song>& song)
{
    song->asked = true;
    song->error = {};
    pool.addJob ([safe = juce::WeakReference<References> (this), this, song, file = song->file, stop = stopAll]
    {
        // The result goes into the song on the message thread, because the window looks at it.
        auto result = std::make_shared<Song>();
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        waitsOrStops (*stop);
        if (! file.existsAsFile())
            result->error = "The file isn't there any more";
        else
        {
            result->facts = analyzeFile (file, formats);
            if (! result->facts.readable)
                result->error = result->facts.error;
            else if (result->facts.isSilent())
                result->error = "The file is silent";
            else
                result->map = mapOfFile (file, formats, [this, stop] { return waitsOrStops (*stop); });
        }
        juce::MessageManager::callAsync ([safe, song, result]
        {
            song->facts = std::move (result->facts);
            song->map = std::move (result->map);
            song->error = result->error;
            song->ready = song->error.isEmpty();
            if (safe != nullptr)
            {
                safe->dirty = true;
                safe->compare();
            }
        });
    });
}

//==============================================================================
void References::setActive (bool a)
{
    if (std::exchange (active, a) == a)
        return;
    if (active)
    {
        if (auto* s = getCurrent(); s != nullptr && ! s->asked)
            load (songs[(size_t) current]);
        dirty = true;
        startTimerHz (10);
    }
    else
        stopTimer();
}

void References::follow (const Session* session, bool isOriginal)
{
    if (session == nullptr)
    {
        if (stopMix != nullptr)
            *stopMix = true;
        measurement = nullptr;
        paths.clear();
        comparison = {};
        return;
    }
    juce::StringArray now;
    for (auto& s : session->files)
        now.add (s.relativePath);
    now.sort (false);
    if (now != paths)
    {
        paths = now;
        if (stopMix != nullptr)
            *stopMix = true;
        measuring = false;
        measurement = nullptr;
        comparison = {};
    }
    original = isOriginal;
    if (measurement == nullptr)
        return;

    // Stems can be in another order than when they were measured.
    const auto all = gainsInMix (*session, original);
    std::vector<SideGains> wanted (measurement->stems.size(), SideGains { 0, 0 });
    names.assign (measurement->stems.size(), {});
    for (size_t i = 0; i < measurement->stems.size(); ++i)
        for (size_t k = 0; k < session->files.size(); ++k)
            if (session->files[k].relativePath == measurement->stems[i].path)
            {
                wanted[i] = all[k];
                names[i] = session->files[k].name.cleanName;
            }
    if (! same (wanted, gains))
    {
        gains = std::move (wanted);
        changedAt = juce::Time::getMillisecondCounter();
        dirty = true;
    }
}

void References::setSections (juce::Range<double> mix, juce::Range<double> song)
{
    if (mix == mixPart && song == songPart)
        return;
    mixPart = mix;
    songPart = song;
    dirty = true;
}

void References::timerCallback()
{
    if (dirty)
        compare();
    else if (measuring)
        tell();         // how far it is
    if (measuring || getCurrent() == nullptr || paths.isEmpty())
        return;
    if (measurement == nullptr || (! playing && ! same (gains, measurement->gains) && juce::Time::getMillisecondCounter() - changedAt > 1500))
        measure();
}

void References::measure()
{
    if (! copySession)
        return;
    measuring = true;
    progress = 0;
    stopMix = std::make_shared<std::atomic<bool>> (false);
    pool.addJob ([safe = juce::WeakReference<References> (this), this, session = std::make_shared<Session> (copySession()), isOriginal = original, stop = stopMix]
    {
        // This object waits for its jobs before it goes away.
        auto result = std::make_shared<MixMeasurement> (measureMix (*session, isOriginal, [this] (double p) { progress = p; }, [this, stop] { return waitsOrStops (*stop); },
                                                                    [this] { return playing ? 1 : juce::jmax (1, (int) std::thread::hardware_concurrency() - 1); }));
        juce::MessageManager::callAsync ([safe, result, session, isOriginal, stop]
        {
            if (safe == nullptr || stop->load())
                return;
            safe->measuring = false;
            safe->measurement = result;
            safe->gains.clear();
            // The mix may have changed meanwhile.
            const auto now = safe->copySession();
            safe->follow (&now, safe->original);
            safe->compare();
        });
    });
}

void References::compare()
{
    dirty = false;
    comparison = {};
    if (auto* s = getCurrent(); s != nullptr && s->ready && measurement != nullptr && gains.size() == measurement->stems.size())
    {
        comparison.mixLoops = ! mixPart.isEmpty();
        comparison.songLoops = ! songPart.isEmpty();
        comparison.mix = soundOf (mapOfMix (*measurement, gains), mixPart.getStart(), mixPart.getEnd());
        comparison.song = soundOf (s->map, songPart.getStart(), songPart.getEnd());
        comparison.ready = comparison.mix.any && comparison.song.any;
    }
    tell();
}

//==============================================================================
float References::getGain() const
{
    const auto* s = getCurrent();
    if (s == nullptr || ! s->ready)
        return 0.25f;
    const auto most = 1.0f / juce::jmax (0.001f, s->facts.peak);
    return ! comparison.ready ? juce::jmin (0.25f, most)        // about right for most, until it is known
                              : juce::jmin (most, juce::Decibels::decibelsToGain ((float) (comparison.mix.loudness - comparison.song.loudness), -100.0f));
}

bool References::isGainLimited() const
{
    const auto* s = getCurrent();
    return s != nullptr && comparison.ready && comparison.mix.loudness - comparison.song.loudness + juce::Decibels::gainToDecibels (s->facts.peak) > 0.1;
}

std::vector<References::Carrier> References::carriersOf (int range) const
{
    std::vector<Carrier> all;
    if (comparison.ready && measurement != nullptr)
        for (auto& share : strongestIn (*measurement, gains, range, comparison.mix.counts))
            all.push_back ({ measurement->stems[(size_t) share.stem].path, names[(size_t) share.stem] });
    return all;
}
