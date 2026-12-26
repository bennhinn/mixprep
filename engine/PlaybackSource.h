#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>
#include <vector>

namespace mixprep
{

/** Turns one sample rate into another. Every file with the same two rates shares one. */
struct RateConverter
{
    static std::shared_ptr<const RateConverter> get (double from, double to);

    /** The file sample at or just before this output sample, and which set of factors to use. */
    juce::int64 place (juce::int64 outputSample, int& phase) const;

    double ratio = 1.0;             // file samples for each output sample
    juce::int64 step = 1;           // the same as a fraction: step / phases
    int phases = 1, reach = 0;      // reach: file samples needed on either side
    bool exact = true;
    std::vector<float> factors;     // 2 * reach for each phase
};

/** An audio file for listening, converted to the sound card's sample rate. Positions count
    samples at that rate. The first two channels play; a mono file plays on both sides.

    Damaged samples play as silence, and absurdly loud ones are held back. */
class PlaybackSource final : public juce::PositionableAudioSource
{
public:
    explicit PlaybackSource (std::unique_ptr<juce::AudioFormatReader>);

    void prepareToPlay (int, double sampleRate) override;
    void releaseResources() override {}
    void getNextAudioBlock (const juce::AudioSourceChannelInfo&) override;

    /** Moves the sound by this many samples of the file; negative = earlier. The length stays, so what goes past an end is gone. */
    void setShift (int samples)                             { shift = samples; }

    void setNextReadPosition (juce::int64 p) override       { position = p; }
    juce::int64 getNextReadPosition() const override        { return position; }
    juce::int64 getTotalLength() const override;
    bool isLooping() const override                         { return false; }

    static constexpr float loudest = 4.0f;      // 12 dB over full scale

private:
    std::unique_ptr<juce::AudioFormatReader> reader;
    std::shared_ptr<const RateConverter> converter;     // null when the rates are the same
    juce::AudioBuffer<float> input;
    juce::int64 position = 0;
    int shift = 0;
};

} // namespace mixprep
