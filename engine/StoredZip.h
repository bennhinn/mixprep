#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include <vector>

namespace mixprep
{

/** Writes a zip without compression, straight from the source files in large blocks.

    juce::ZipFile::Builder reads 4 KB at a time and looks the file up again before every read,
    which is slow on Windows with gigabytes of audio, and holds each whole file in memory. */
class StoredZip
{
public:
    explicit StoredZip (const juce::File& destination);

    bool add (const juce::String& name, juce::InputStream& source);
    /** Stops early, and returns false, once shouldStop returns true. */
    bool add (const juce::String& name, const juce::File& source, const std::function<bool()>& shouldStop = {});
    /** Writes the directory. The file isn't a usable zip before this. */
    bool finish();

    /** The most that fits: positions in the format used here are 32-bit. */
    static constexpr juce::int64 maxSize = 4000000000ll;

private:
    struct Entry { juce::String name; juce::uint32 crc, size, position; };
    void writeHeader (const Entry&, bool inDirectory);

    std::unique_ptr<juce::FileOutputStream> out;
    std::vector<Entry> entries;
    juce::HeapBlock<char> buffer;
    int date = 0, time = 0;
};

} // namespace mixprep
