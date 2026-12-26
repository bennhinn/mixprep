#include "Loading.h"
#include <algorithm>
#include <cmath>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <restartmanager.h>
 #pragma comment (lib, "Rstrtmgr.lib")
#elif JUCE_LINUX
 #include <unistd.h>
#endif

namespace mixprep
{

void LoadProgress::add (double now, const LoadSample& s)
{
    constexpr double memory = 6.0, recent = 2.5;

    lastTime = now;
    if (phase == Phase::waiting)
    {
        if (! s.open)
            return;
        phase = Phase::reading;
        started = lastBusy = lastOpen = now;
    }
    if (phase == Phase::gone)
        return;
    if (! s.running && ! s.open)
    {
        phase = Phase::gone;
        working = false;
        return;
    }

    // A program that puts the audio in a folder of its own is as far as what it wrote. The others only read.
    const auto taken = s.written > s.read / 4 ? s.written : s.read;
    bytes = juce::jlimit (bytes, size, taken);
    if (s.open)
        lastOpen = now;
    else if (s.frozen && now - lastOpen > 0.8 && getShare() > 0.8)
        bytes = size;       // it closed the file, so it has everything. What it read before the first look wasn't counted

    points.push_back ({ now, s.read + s.written, bytes });
    while (points.size() > 2 && points[1].time < now - memory)
        points.erase (points.begin());
    const auto before = std::find_if (points.rbegin(), points.rend(), [&] (auto& p) { return p.time <= now - recent; });
    const auto& earlier = before != points.rend() ? *before : points.front();
    const bool moves = s.read + s.written - earlier.total > juce::jmin ((juce::int64) 1000000, size / 200);

    // Once the file is closed and the window answers, what it reads is something else, such as the song that plays.
    const bool takesIn = s.open && moves && bytes < size;
    working = s.frozen || takesIn;
    if (phase == Phase::done)
    {
        if (! takesIn || getShare() > 0.95)     // it was only waiting for an answer from the user
            return;
        phase = Phase::reading;
    }
    if (working)
        lastBusy = now;
    if (now - lastBusy >= (s.open && bytes < size ? 4.0 : 1.5))
        phase = Phase::done;
    else
        phase = bytes >= size - size / 200 ? Phase::finishing : Phase::reading;
}

juce::String LoadProgress::getText() const
{
    const auto time = [] (double seconds)
    {
        const auto rounded = juce::jmax (1, juce::roundToInt (seconds));
        return juce::String (rounded / 60) + ":" + juce::String (rounded % 60).paddedLeft ('0', 2);
    };
    if (phase == Phase::done)
        return "It took " + time (lastBusy - started) + ".";
    if (phase == Phase::finishing)
        return "It has all the audio, and builds the song now.";
    if (phase == Phase::reading && isUnclear())
        return "Busy for " + time (getSecondsBusy()) + ".";
    if (phase != Phase::reading)
        return {};

    static constexpr auto mega = 1024.0 * 1024.0;
    const auto number = [this] (juce::int64 n) { return size >= 1000 * mega ? juce::String ((double) n / mega / 1024.0, 1) : juce::String (juce::roundToInt ((double) n / mega)); };
    auto text = number (bytes) + " of " + number (size) + (size >= 1000 * mega ? " GB" : " MB");
    if (const auto left = getSecondsLeft())
        text << (*left < 5  ? juce::String (", a few seconds left")
               : *left < 55 ? ", about " + juce::String (*left < 20 ? juce::roundToInt (*left / 5) * 5 : juce::roundToInt (*left / 10) * 10) + " seconds left"
               : *left < 90 ? juce::String (", about a minute left")
                            : ", about " + juce::String (juce::roundToInt (*left / 60)) + " minutes left");
    return text;
}

std::optional<double> LoadProgress::getSecondsLeft() const
{
    if (phase != Phase::reading || points.empty() || bytes < size / 50)
        return {};
    const auto time = points.back().time - points.front().time;
    const auto more = points.back().bytes - points.front().bytes;
    if (time < 2.0 || more <= 0)
        return {};
    return (double) (size - bytes) * time / (double) more;
}

//==============================================================================
#if JUCE_WINDOWS

/** The process can't be mixed up with a later one, because it is held on to. */
struct LoadSampler::Program
{
    explicit Program (DWORD i, const juce::String& n) : id (i), name (n), process (OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, i))
    {
        const auto now = count();
        firstRead = now.first;
        firstWritten = now.second;
    }
    ~Program()                  { if (process != nullptr) CloseHandle (process); }

    std::pair<juce::int64, juce::int64> count() const
    {
        IO_COUNTERS io {};
        if (process == nullptr || ! GetProcessIoCounters (process, &io))
            return {};
        return { (juce::int64) io.ReadTransferCount, (juce::int64) io.WriteTransferCount };
    }
    bool isRunning() const      { return process != nullptr && WaitForSingleObject (process, 0) == WAIT_TIMEOUT; }

    const DWORD id;
    const juce::String name;
    const HANDLE process;
    juce::int64 firstRead = 0, firstWritten = 0;
    JUCE_DECLARE_NON_COPYABLE (Program)
};

namespace
{
    struct User { DWORD id; juce::String name; };

    /** The programs that have this file open. */
    std::vector<User> usersOf (const juce::File& file)
    {
        std::vector<User> users;
        DWORD session = 0;
        WCHAR key[CCH_RM_SESSION_KEY + 1] {};
        if (RmStartSession (&session, 0, key) != ERROR_SUCCESS)
            return users;
        LPCWSTR path = file.getFullPathName().toWideCharPointer();
        if (RmRegisterResources (session, 1, &path, 0, nullptr, 0, nullptr) == ERROR_SUCCESS)
        {
            UINT needed = 0, number = 16;
            RM_PROCESS_INFO found[16];
            DWORD reasons = 0;
            if (RmGetList (session, &needed, &number, found, &reasons) == ERROR_SUCCESS)
                for (UINT i = 0; i < number; ++i)
                    if (found[i].Process.dwProcessId != GetCurrentProcessId() && found[i].ApplicationType != RmExplorer && found[i].ApplicationType != RmService)
                        users.push_back ({ found[i].Process.dwProcessId, juce::String (found[i].strAppName) });
        }
        RmEndSession (session);
        return users;
    }

    /** The windows that this program shows. */
    std::vector<HWND> windowsOf (DWORD process)
    {
        struct Search { DWORD process; std::vector<HWND> found; } search { process, {} };
        EnumWindows ([] (HWND window, LPARAM data) -> BOOL
        {
            auto& s = *reinterpret_cast<Search*> (data);
            DWORD owner = 0;
            GetWindowThreadProcessId (window, &owner);
            if (owner == s.process && IsWindowVisible (window))
                s.found.push_back (window);
            return TRUE;
        }, reinterpret_cast<LPARAM> (&search));
        return search.found;
    }

    bool answers (HWND window)
    {
        DWORD_PTR result = 0;
        SetLastError (ERROR_SUCCESS);
        if (SendMessageTimeoutW (window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 200, &result) != 0)
            return true;
        const auto error = GetLastError();
        return error == ERROR_ACCESS_DENIED || error == ERROR_INVALID_WINDOW_HANDLE;     // these don't say that it is busy
    }
}

bool LoadSampler::isPossible()      { return true; }

LoadSample LoadSampler::look()
{
    LoadSample s;
    for (auto& user : usersOf (file))
    {
        if (windowsOf (user.id).empty())
            continue;                   // a virus scanner, or the search
        if (std::none_of (programs.begin(), programs.end(), [&] (auto& p) { return p->id == user.id; }))
        {
            auto program = std::make_unique<Program> (user.id, user.name);
            if (program->process == nullptr)
                continue;               // it can't be watched
            programs.push_back (std::move (program));
        }
        s.open = true;
    }
    for (auto& p : programs)
    {
        if (! p->isRunning())
            continue;
        s.running = true;
        s.program = p->name;
        const auto now = p->count();
        s.read += now.first - p->firstRead;
        s.written += now.second - p->firstWritten;
        const auto windows = windowsOf (p->id);
        s.frozen = s.frozen || std::any_of (windows.begin(), windows.end(), [] (HWND w) { return ! answers (w); });
    }
    return s;
}

#elif JUCE_LINUX

struct LoadSampler::Program
{
    explicit Program (const juce::File& f) : folder (f), name (f.getChildFile ("comm").loadFileAsString().trim())
    {
        const auto now = count();
        firstRead = now.first;
        firstWritten = now.second;
    }
    std::pair<juce::int64, juce::int64> count() const
    {
        std::pair<juce::int64, juce::int64> all;
        for (auto& line : juce::StringArray::fromLines (folder.getChildFile ("io").loadFileAsString()))
            if (line.startsWith ("rchar:"))         all.first = line.fromFirstOccurrenceOf (":", false, false).getLargeIntValue();
            else if (line.startsWith ("wchar:"))    all.second = line.fromFirstOccurrenceOf (":", false, false).getLargeIntValue();
        return all;
    }
    bool isRunning() const      { return folder.getChildFile ("comm").loadFileAsString().trim() == name; }

    const juce::File folder;
    const juce::String name;
    juce::int64 firstRead = 0, firstWritten = 0;
};

bool LoadSampler::isPossible()      { return true; }

LoadSample LoadSampler::look()
{
    LoadSample s;
    for (auto& process : juce::File ("/proc").findChildFiles (juce::File::findDirectories, false))
    {
        if (! process.getFileName().containsOnly ("0123456789") || process.getFileName().getIntValue() == (int) getpid())
            continue;
        const auto files = process.getChildFile ("fd").findChildFiles (juce::File::findFiles, false);
        if (std::none_of (files.begin(), files.end(), [this] (auto& f) { return f.getLinkedTarget() == file; }))
            continue;
        s.open = true;
        if (std::none_of (programs.begin(), programs.end(), [&] (auto& p) { return p->folder == process; }))
            programs.push_back (std::make_unique<Program> (process));
    }
    for (auto& p : programs)
        if (p->isRunning())
        {
            s.running = true;
            s.program = p->name;
            const auto now = p->count();
            s.read += now.first - p->firstRead;
            s.written += now.second - p->firstWritten;
        }
    return s;
}

#else

struct LoadSampler::Program {};
bool LoadSampler::isPossible()      { return false; }
LoadSample LoadSampler::look()      { return {}; }

#endif

LoadSampler::LoadSampler (const juce::File& f) : file (f) {}
LoadSampler::~LoadSampler() = default;

} // namespace mixprep
