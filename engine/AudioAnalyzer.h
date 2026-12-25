#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>
#include <vector>

namespace mixprep
{

enum class StereoKind
{
    notStereo,
    wide,
    identical,      // both sides carry the same audio
    leftOnly,       // the right side is silent
    rightOnly
};

struct AudioFacts
{
    bool readable = false;
    juce::String error;

    double sampleRate = 0;
    int bitDepth = 0, channels = 0;
    bool isFloat = false;
    juce::int64 lengthInSamples = 0;
    double seconds() const { return sampleRate > 0 ? (double) lengthInSamples / sampleRate : 0; }

    float peak = 0;                     // 1.0 = 0 dBFS
    float average = -100;               // dBFS, of the louder side, without the pauses; a full sine reads -3
    float hitLevel = -100;              // dBFS, how high most hits of a drum go
    int hits = 0;
    float range = 0;                    // dB between its quiet and loud parts
    double leftPower = 0, rightPower = 0, sharedPower = 0;      // of a stereo file, without the DC offset; shared is the mean of left x right
    std::vector<double> dcOffset;       // per channel, 1.0 = full scale
    int clippedPlaces = 0;
    double firstClipSeconds = 0;
    juce::int64 invalidSamples = 0;     // NaN or infinity
    StereoKind stereo = StereoKind::notStereo;
    juce::uint64 audioHash = 0;         // same hash, length and format = same audio

    /** The waveform for drawing: the lowest and highest sample of all channels in up to
        overviewSize equal stretches of the file. */
    std::vector<juce::Range<float>> overview;
    static constexpr int overviewSize = 800;

    /** How loud every hundredth of a second is, on the louder side and without the DC offset. Copies share it. */
    std::shared_ptr<const std::vector<juce::uint8>> activity;
    static constexpr double activityStep = 0.01;
    /** In dB; 0 stands for digital silence. */
    static constexpr float levelOf (juce::uint8 a)   { return a == 0 ? -200.0f : -120.5f + 0.5f * (float) a; }

    bool isSilent() const;
    /** Float files can hold peaks above 0 dBFS without damage. */
    bool isOverZero() const  { return isFloat && peak > 1.0f; }
};

/** Reads a whole file once and measures it. Never writes to it. */
AudioFacts analyzeFile (const juce::File&, juce::AudioFormatManager&);

} // namespace mixprep
