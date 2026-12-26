#include "WaveTiles.h"
#include "AudioFile.h"
#include <algorithm>

WaveTiles::WaveTiles() : Thread ("MixPrep waveforms")   { startThread (Priority::low); }

WaveTiles::~WaveTiles()
{
    cancelPendingUpdate();
    stopThread (-1);
}

void WaveTiles::setFiles (std::vector<juce::File> f)
{
    const juce::ScopedLock sl (lock);
    if (files == f && ! files.empty())
        return;
    files = std::move (f);
    tiles.clear();
    wants.clear();
    ++generation;
}

void WaveTiles::ask (std::vector<Want> w)
{
    {
        const juce::ScopedLock sl (lock);
        wants = std::move (w);
    }
    notify();
}

std::shared_ptr<const WaveTiles::Tile> WaveTiles::find (const Want& w)
{
    const juce::ScopedLock sl (lock);
    const auto it = tiles.find ({ w.file, w.tile });
    if (it == tiles.end() || (w.samples && it->second.tile->samples.empty() && ! it->second.tile->peaks.empty()))
        return nullptr;
    if (w.samples)
        it->second.used = ++uses;
    return it->second.tile;
}

void WaveTiles::handleAsyncUpdate()
{
    if (onReady)
        onReady();
}

std::shared_ptr<WaveTiles::Tile> WaveTiles::read (juce::AudioFormatReader& reader, juce::int64 index)
{
    auto tile = std::make_shared<Tile>();
    const auto start = index * size;
    const auto num = (int) juce::jlimit ((juce::int64) 0, (juce::int64) size, reader.lengthInSamples - start);
    const auto channels = (int) reader.numChannels;
    if (num == 0 || channels == 0)
        return tile;
    juce::AudioBuffer<float> block (channels, num);
    if (! reader.read (block.getArrayOfWritePointers(), channels, start, num))
        return tile;
    for (int c = 1; c < channels; ++c)
        block.addFrom (0, 0, block, c, 0, num);
    if (channels > 1)
        block.applyGain (0, 0, num, 1.0f / (float) channels);
    auto* data = block.getWritePointer (0);
    for (int i = 0; i < num; ++i)
        if (! std::isfinite (data[i]))
            data[i] = 0;
    tile->samples.assign (data, data + num);
    for (int i = 0; i < num; i += perPeak)
        tile->peaks.push_back (juce::FloatVectorOperations::findMinAndMax (data + i, juce::jmin (perPeak, num - i)));
    return tile;
}

void WaveTiles::run()
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader;
    juce::File open;
    while (! threadShouldExit())
    {
        Want next;
        juce::File file;
        int now = 0;
        {
            const juce::ScopedLock sl (lock);
            while (! wants.empty() && file == juce::File())
            {
                next = wants.front();
                wants.erase (wants.begin());
                const auto it = tiles.find ({ next.file, next.tile });
                const bool isThere = it != tiles.end() && (! next.samples || it->second.tile->peaks.empty() || ! it->second.tile->samples.empty());
                if (! isThere && juce::isPositiveAndBelow (next.file, (int) files.size()))
                    file = files[(size_t) next.file];
            }
            now = generation;
        }
        if (file == juce::File())
        {
            reader = nullptr;           // so that other programs can do with the file what they like
            open = juce::File();
            wait (-1);
            continue;
        }
        for (int i = 0; i < 100 && ! threadShouldExit() && mayRead && ! mayRead(); ++i)
            wait (20);
        if (threadShouldExit())
            break;
        if (open != file)
        {
            reader = mixprep::openAudioFile (file, formats);
            open = file;
        }
        auto tile = reader != nullptr ? read (*reader, next.tile) : std::make_shared<Tile>();
        {
            const juce::ScopedLock sl (lock);
            if (now != generation)
                continue;
            tiles[{ next.file, next.tile }] = { std::move (tile), ++uses };
            // The samples that weren't used for the longest time go; their peaks stay.
            std::vector<std::pair<juce::uint32, std::pair<int, juce::int64>>> full;
            for (auto& [place, held] : tiles)
                if (! held.tile->samples.empty())
                    full.push_back ({ held.used, place });
            if (full.size() > mostWithSamples)
            {
                const auto oldest = std::min_element (full.begin(), full.end())->second;
                auto lighter = std::make_shared<Tile>();
                lighter->peaks = tiles[oldest].tile->peaks;
                tiles[oldest].tile = std::move (lighter);
            }
        }
        triggerAsyncUpdate();
    }
}
