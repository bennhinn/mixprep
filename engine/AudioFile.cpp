#include "AudioFile.h"

namespace mixprep
{

LargeReads::LargeReads (const juce::File& f) : file (f), length (file.openedOk() ? file.getTotalLength() : 0) {}

/** Gets what comes at the position. */
bool LargeReads::fetch (juce::int64 atLeast)
{
    // Someone who reads on and on gets more and more, up to the usual size.
    next = position == to && requests > 0 ? juce::jmin (usual, next * 2) : smallest;
    const auto wanted = juce::jmax (atLeast, expectedEnd > position ? expectedEnd - position : (juce::int64) next);
    const auto num = (int) juce::jmin (wanted, (juce::int64) largest, length - position);
    if (num <= 0)
        return false;
    if (num > capacity)
    {
        capacity = num;
        held.malloc ((size_t) capacity);
    }
    from = to = position;
    ++requests;
    if (! file.setPosition (position))
        return false;
    // One request normally brings everything. Network drives may give less.
    while (to < from + num)
    {
        const auto n = file.read (held + (to - from), (int) (from + num - to));
        if (n <= 0)
            break;
        to += n;
    }
    return to > from;
}

int LargeReads::read (void* destination, int numBytes)
{
    if (const auto e = std::exchange (expected, 0); e > 0)
        expectedEnd = position + e;
    int done = 0;
    while (done < numBytes)
    {
        if (position < from || position >= to)
            if (! fetch (numBytes - done))
                break;
        const auto n = (int) juce::jmin ((juce::int64) (numBytes - done), to - position);
        std::memcpy (static_cast<char*> (destination) + done, held + (position - from), (size_t) n);
        position += n;
        done += n;
    }
    return done;
}

std::unique_ptr<juce::AudioFormatReader> openAudioFile (const juce::File& file, juce::AudioFormatManager& formats)
{
    for (int i = 0; i < formats.getNumKnownFormats(); ++i)
        if (auto* format = formats.getKnownFormat (i); format->canHandleFile (file))
        {
            auto stream = std::make_unique<LargeReads> (file);
            if (! stream->isOpen())
                return nullptr;
            if (std::unique_ptr<juce::AudioFormatReader> reader (format->createReaderFor (stream.release(), true)); reader != nullptr)
                return reader;
        }
    return nullptr;
}

void expectToRead (juce::AudioFormatReader& reader, juce::int64 numSamples)
{
    auto* stream = dynamic_cast<LargeReads*> (reader.input);
    if (stream == nullptr || reader.lengthInSamples <= 0)
        return;
    const auto plain = (double) reader.numChannels * reader.bitsPerSample / 8.0;
    const auto average = (double) stream->getTotalLength() / (double) reader.lengthInSamples;      // less in a compressed file
    stream->expect ((juce::int64) std::ceil ((double) numSamples * juce::jmin (plain, average * 1.3)));
}

} // namespace mixprep
