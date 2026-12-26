#include "MixFollower.h"
#include <thread>

using namespace mixprep;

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

MixFollower::MixFollower() : pool (juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("MixPrep mix").withDesiredThreadPriority (juce::Thread::Priority::low)) {}

MixFollower::~MixFollower()
{
    if (stop != nullptr)
        *stop = true;
    pool.removeAllJobs (true, -1);
}

void MixFollower::tell()
{
    dirty = false;
    if (onChange)
        onChange();
}

void MixFollower::setActive (bool a)
{
    if (std::exchange (active, a) == a)
        return;
    if (active)
        startTimerHz (10);
    else
        stopTimer();
}

void MixFollower::forget()
{
    if (stop != nullptr)
        *stop = true;
    measuring = false;
    measurement = nullptr;
    gains.clear();
    tell();
}

void MixFollower::follow (const Session* session, bool isOriginal)
{
    juce::StringArray now;
    if (session != nullptr)
        for (auto& s : session->files)
            now.add (s.relativePath);
    now.sort (false);
    if (now != paths)
    {
        paths = now;
        forget();
    }
    original = isOriginal;
    if (measurement == nullptr || session == nullptr)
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
    // A stem that moved is another sum, which no gain can tell.
    if (auto moves = shiftsInMix (*session, original); moves != shifts)
    {
        shifts = std::move (moves);
        changedAt = juce::Time::getMillisecondCounter();
        dirty = true;
    }
    if (! same (wanted, gains))
    {
        gains = std::move (wanted);
        changedAt = juce::Time::getMillisecondCounter();
        dirty = true;
    }
}

void MixFollower::timerCallback()
{
    if (dirty)
        tell();
    else if (measuring && onProgress)
        onProgress();
    if (measuring || paths.isEmpty())
        return;
    if (measurement == nullptr || (! playing && (! same (gains, measurement->gains) || shifts != measurement->shifts) && juce::Time::getMillisecondCounter() - changedAt > 1500))
        measure();
}

void MixFollower::measure()
{
    if (! copySession)
        return;
    measuring = true;
    progress = 0;
    stop = std::make_shared<std::atomic<bool>> (false);
    pool.addJob ([safe = juce::WeakReference<MixFollower> (this), this, session = std::make_shared<Session> (copySession()), isOriginal = original, stopThis = stop]
    {
        // This object waits for its jobs before it goes away. The playback always goes first, because a slow drive can't do both.
        const auto waitsOrStops = [this, stopThis]
        {
            while (! *stopThis && mayRead && ! mayRead())
                juce::Thread::sleep (20);
            return stopThis->load();
        };
        auto result = std::make_shared<MixMeasurement> (measureMix (*session, isOriginal, [this] (double p) { progress = p; }, waitsOrStops,
                                                                    [this] { return playing ? 1 : juce::jmax (1, (int) std::thread::hardware_concurrency() - 1); }));
        juce::MessageManager::callAsync ([safe, result, stopThis]
        {
            if (safe == nullptr || stopThis->load())
                return;
            safe->measuring = false;
            safe->measurement = result;
            safe->gains.clear();
            // The mix may have changed meanwhile.
            const auto now = safe->copySession();
            safe->follow (&now, safe->original);
            safe->tell();
        });
    });
}
