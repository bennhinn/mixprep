#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <vector>

namespace mixprep
{

/** An audio file for listening, converted to the sound card's sample rate. Positions count
    samples at that rate. The first two channels play; a mono file plays on both sides.

    Damaged samples play as silence and nothing goes over full scale, to protect ears. */
class PlaybackSource final : public juce::PositionableAudioSource
{
public:
    explicit PlaybackSource (std::unique_ptr<juce::AudioFormatReader>);

    void prepareToPlay (int, double sampleRate) override;
    void releaseResources() override {}
    void getNextAudioBlock (const juce::AudioSourceChannelInfo&) override;

    void setNextReadPosition (juce::int64 p) override       { position = p; }
    juce::int64 getNextReadPosition() const override        { return position; }
    juce::int64 getTotalLength() const override             { return (juce::int64) std::ceil ((double) reader->lengthInSamples / ratio); }
    bool isLooping() const override                         { return false; }

private:
    void convert (float* out, const float* in, int numSamples, double firstPosition) const;

    std::unique_ptr<juce::AudioFormatReader> reader;
    double ratio = 1.0;                 // samples in the file for each one played
    double cutoff = 1.0;
    int reach = 0;                      // samples needed on either side
    std::vector<float> kernel;
    juce::AudioBuffer<float> input;
    juce::int64 position = 0;
};

} // namespace mixprep
