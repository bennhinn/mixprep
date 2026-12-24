#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>

namespace mixprep
{

/** Opens an audio file for reading. nullptr when it can't be read. Everything that reads stems uses this.

    JUCE asks for a few kilobytes at a time. Every request to the system has a price of its own, which
    can be a millisecond or more where a virus scanner looks at each of them. With dozens of stems
    that is too slow to play. So this asks for large parts, and hands out the small ones from memory. */
std::unique_ptr<juce::AudioFormatReader> openAudioFile (const juce::File&, juce::AudioFormatManager&);

/** Says how many samples will be read next, one after the other, so that they are a single request. */
void expectToRead (juce::AudioFormatReader&, juce::int64 numSamples);

/** Hands out a file from memory, a large part at a time. */
class LargeReads final : public juce::InputStream
{
public:
    explicit LargeReads (const juce::File&);

    bool isOpen() const                         { return file.openedOk(); }
    void expect (juce::int64 numBytes)          { expected = numBytes; }
    int getNumRequests() const                  { return requests; }

    juce::int64 getTotalLength() override       { return length; }
    juce::int64 getPosition() override          { return position; }
    bool setPosition (juce::int64 p) override   { position = juce::jlimit ((juce::int64) 0, length, p); return true; }
    bool isExhausted() override                 { return position >= length; }
    int read (void*, int) override;

    static constexpr int smallest = 1 << 16, usual = 1 << 19, largest = 1 << 20;

private:
    bool fetch (juce::int64 atLeast);

    juce::FileInputStream file;
    juce::int64 length = 0, position = 0;
    juce::HeapBlock<char> held;
    int capacity = 0;
    juce::int64 from = 0, to = 0;               // what is held
    juce::int64 expected = 0, expectedEnd = 0;
    int next = smallest, requests = 0;
};

} // namespace mixprep
