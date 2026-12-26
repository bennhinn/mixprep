#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <functional>
#include <map>
#include <memory>

/** The samples of long files, as far as they are looked at. It reads them in the background, a piece at a time.

    Both sides of a stereo file are together, as in mono. */
class WaveTiles final : private juce::Thread,
                        private juce::AsyncUpdater
{
public:
    static constexpr int size = 1 << 15, perPeak = 1 << 8;      // samples

    struct Tile
    {
        std::vector<juce::Range<float>> peaks;      // one for every perPeak samples; empty when it couldn't be read
        std::vector<float> samples;                 // may be gone again when it wasn't used for a while
    };
    struct Want
    {
        int file = 0;
        juce::int64 tile = 0;       // starts at tile * size
        bool samples = false;       // or only the peaks
    };

    WaveTiles();
    ~WaveTiles() override;

    /** This is called from another thread: false while something else needs the drive more. */
    std::function<bool()> mayRead;
    std::function<void()> onReady;

    void setFiles (std::vector<juce::File>);
    /** What is needed now, the most important first. What was asked for before and isn't in here is forgotten. */
    void ask (std::vector<Want>);
    /** Nothing when it wasn't read yet. */
    std::shared_ptr<const Tile> find (const Want&);

private:
    void run() override;
    void handleAsyncUpdate() override;
    static std::shared_ptr<Tile> read (juce::AudioFormatReader&, juce::int64 tile);

    juce::CriticalSection lock;     // for everything here
    std::vector<juce::File> files;
    std::vector<Want> wants;
    struct Held
    {
        std::shared_ptr<const Tile> tile;
        juce::uint32 used = 0;
    };
    std::map<std::pair<int, juce::int64>, Held> tiles;
    juce::uint32 uses = 0;
    int generation = 0;

    static constexpr size_t mostWithSamples = 160;      // 20 MB
};
