#include "DemoSong.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <cmath>
#include <vector>

namespace mixprep
{
using juce::File;

namespace
{
    constexpr double rate = 44100, beat = 60.0 / 96.0;
    constexpr int bars = 12, beats = bars * 4;
    constexpr double twoPi = juce::MathConstants<double>::twoPi;
    using Sound = std::vector<float>;

    int at (double seconds)             { return juce::roundToInt (seconds * rate); }
    double frequency (double note)      { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }
    Sound silence()                     { return Sound ((size_t) at (beats * beat + 2.0), 0.0f); }

    /** Adds something that starts at this beat: a function of the seconds since then. */
    template <typename Wave>
    void add (Sound& out, double startBeat, double seconds, Wave&& wave)
    {
        const auto start = at (startBeat * beat);
        for (int i = 0; i < at (seconds) && start + i < (int) out.size(); ++i)
            out[(size_t) (start + i)] += (float) wave ((double) i / rate);
    }

    struct Noise
    {
        explicit Noise (int seed) : random (seed) {}
        double operator()()     { return random.nextDouble() * 2.0 - 1.0; }
        juce::Random random;
    };

    /** One pole each: takes away what is above, or below, this frequency. */
    struct Low
    {
        double state = 0;
        double operator() (double in, double hz)    { return state += (in - state) * (1.0 - std::exp (-twoPi * hz / rate)); }
    };
    struct High
    {
        Low low;
        double operator() (double in, double hz)    { return in - low (in, hz); }
    };

    /** Lets through what is near a frequency, as a mouth or a room does. */
    struct Band
    {
        double a = 0, b = 0;
        double operator() (double in, double hz, double width)
        {
            const auto r = std::exp (-juce::MathConstants<double>::pi * width / rate);
            const auto out = in * (1.0 - r) + 2.0 * r * std::cos (twoPi * hz / rate) * a - r * r * b;
            b = std::exchange (a, out);
            return out;
        }
    };

    double fade (double t, double in, double length, double out)    { return juce::jmin (1.0, t / in) * juce::jlimit (0.0, 1.0, (length - t) / out); }

    // The chords: A minor, F, C and G, a bar each.
    constexpr int roots[] = { 45, 41, 48, 43 };
    constexpr int chords[4][4] = { { 57, 60, 64, 67 }, { 57, 60, 65, 69 }, { 55, 60, 64, 67 }, { 55, 59, 62, 67 } };
    bool full (int bar)     { return bar >= 4; }        // the first four bars are quieter

    struct Hit { double beat, power; };
    std::vector<Hit> kicks()
    {
        std::vector<Hit> hits;
        for (int bar = 0; bar < bars; ++bar)
        {
            hits.push_back ({ bar * 4.0, 1.0 });
            if (full (bar))
                hits.push_back ({ bar * 4.0 + 1.5, 0.72 });
            hits.push_back ({ bar * 4.0 + 2.5, 0.9 });
        }
        hits.push_back ({ beats, 1.0 });
        return hits;
    }
    std::vector<Hit> snares()
    {
        std::vector<Hit> hits;
        for (int bar = 2; bar < bars; ++bar)
        {
            hits.push_back ({ bar * 4.0 + 1.0, 0.95 });
            hits.push_back ({ bar * 4.0 + 3.0, 1.0 });
            if (bar % 4 == 3)
                for (int i = 1; i < 4; ++i)
                    hits.push_back ({ bar * 4.0 + 3.0 + i * 0.25, 0.45 + 0.12 * i });
        }
        return hits;
    }

    double kickWave (double t)
    {
        return std::sin (twoPi * (52.0 * t + 1.9 * (1.0 - std::exp (-t * 38.0)))) * std::exp (-t * 9.0);
    }

    Sound kick()
    {
        auto out = silence();
        Noise noise (1);
        Low low;
        for (auto& h : kicks())
            add (out, h.beat, 0.45, [&] (double t) { return h.power * (kickWave (t) + 0.5 * low (noise(), 3500.0) * std::exp (-t * 300.0)) * fade (t, 0.0008, 0.45, 0.1); });
        return out;
    }

    /** The microphone below hears the wires more, and hears everything the other way round. */
    Sound snare (bool below)
    {
        auto out = silence();
        Noise noise (2);
        Band body;
        High high;
        for (auto& h : snares())
            add (out, h.beat, 0.35, [&] (double t)
            {
                const auto n = noise();
                const auto tone = std::sin (twoPi * (186.0 * t + 0.5 * (1.0 - std::exp (-t * 60.0)))) * std::exp (-t * 17.0);
                const auto wires = high (n, 1800.0) * std::exp (-t * 15.0), skin = body (n, 900.0, 900.0) * std::exp (-t * 26.0);
                return h.power * (below ? -(0.55 * tone + 0.85 * wires) : 0.95 * tone + 0.3 * wires + 0.9 * skin) * fade (t, 0.0006, 0.35, 0.1);
            });
        return out;
    }

    double cymbal (double n, High& high, double t, double length)   { return high (n, 6500.0) * std::exp (-t / length); }

    Sound hihat()
    {
        auto out = silence();
        Noise noise (3);
        High high;
        for (int i = 0; i < beats * 2; ++i)
        {
            const bool open = full (i / 8) && i % 8 == 7;
            const auto power = (i % 2 == 0 ? 0.9 : 0.55) * (0.88 + 0.12 * noise());
            add (out, i * 0.5, open ? 0.3 : 0.12, [&] (double t) { return power * cymbal (noise(), high, t, open ? 0.11 : 0.026); });
        }
        return out;
    }

    /** Both hear the whole kit: the left one more of the hi-hat, the right one more of the snare and a ride. */
    Sound overhead (bool right)
    {
        auto out = silence();
        Noise noise (right ? 5 : 4);
        High high, bright;
        Band body;
        for (int i = 0; i < beats * 2; ++i)
            add (out, i * 0.5, 0.14, [&] (double t) { return (right ? 0.1 : 0.32) * cymbal (noise(), high, t, 0.03); });
        for (auto& h : snares())
            add (out, h.beat, 0.35, [&] (double t) { const auto n = noise(); return (right ? 0.5 : 0.36) * h.power * (body (n, 1000.0, 900.0) * std::exp (-t * 20.0) + 0.3 * bright (n, 2500.0) * std::exp (-t * 14.0)); });
        for (int bar = 4; bar < bars; bar += 4)
            add (out, bar * 4.0, 3.0, [&] (double t) { return (right ? 0.42 : 0.6) * cymbal (noise(), high, t, 0.85) * juce::jmin (1.0, t * 900.0); });
        for (auto& h : kicks())
            add (out, h.beat, 0.3, [&] (double t) { return 0.12 * h.power * kickWave (t); });
        return out;
    }

    Sound shaker()
    {
        auto out = silence();
        Noise noise (6);
        High high;
        for (int i = 16 * 4; i < beats * 4; ++i)
            add (out, i * 0.25, 0.13, [&] (double t) { return (i % 4 == 2 ? 0.8 : 0.42) * high (noise(), 4200.0) * juce::jmin (1.0, t * 40.0) * std::exp (-juce::jmax (0.0, t - 0.025) * 38.0); });
        return out;
    }

    Sound bass()
    {
        auto out = silence();
        for (int bar = 0; bar < bars; ++bar)
        {
            const auto root = roots[bar % 4] - 12;
            const std::vector<std::array<double, 3>> notes = full (bar) ? std::vector<std::array<double, 3>> { { 0, 1.4, 0 }, { 1.5, 0.9, 0 }, { 2.5, 0.45, 12 }, { 3, 0.45, 7 }, { 3.5, 0.45, 5 } }
                                                                        : std::vector<std::array<double, 3>> { { 0, 2.4, 0 }, { 2.5, 1.4, 0 } };
            for (auto& [start, length, up] : notes)
            {
                const auto hz = frequency (root + up), seconds = length * beat;
                Low low, smooth;
                add (out, bar * 4.0 + start, seconds, [&] (double t)
                {
                    const auto phase = std::fmod (hz * t, 1.0);
                    const auto saw = 2.0 * phase - 1.0;
                    return (0.55 * smooth (low (saw, 260.0 + 900.0 * std::exp (-t * 9.0)), 1400.0) + 0.6 * std::sin (twoPi * hz * t)) * std::exp (-t * 0.9) * fade (t, 0.006, seconds, 0.04);
                });
            }
        }
        return out;
    }

    /** A plucked string: noise that goes round and loses its brightness. */
    void pluck (Sound& out, double startBeat, double note, double seconds, double power, Noise& noise)
    {
        const auto length = rate / frequency (note);
        std::vector<double> string ((size_t) length);
        Low low;
        for (auto& s : string)
            s = low (noise(), 3800.0);
        size_t place = 0;
        add (out, startBeat, seconds, [&] (double t)
        {
            const auto next = place + 1 == string.size() ? 0 : place + 1;
            const auto v = string[place];
            string[place] = 0.996 * 0.5 * (v + string[next]);
            place = next;
            return power * v * fade (t, 0.001, seconds, 0.06);
        });
    }

    Sound guitar (bool right)
    {
        auto out = silence();
        Noise noise (right ? 8 : 7);
        for (int bar = 4; bar < bars; ++bar)
            for (const auto start : { 0.0, 0.75, 1.5, 2.0, 2.75, 3.5 })
            {
                const auto late = 0.012 * (noise() + 1.0);
                for (int i = 0; i < 3; ++i)
                    pluck (out, bar * 4.0 + start + late + 0.018 * (right ? 2 - i : i), chords[bar % 4][right ? i + 1 : i] + (right ? 0.05 : -0.04), 0.62 * beat, 0.42, noise);
            }
        High pickup, again;     // it doesn't hear the slow drift of a plucked string
        for (auto& s : out)
            s = (float) again (pickup (s, 90.0), 90.0);
        return out;
    }

    Sound rhodes()
    {
        auto out = silence();
        for (int bar = 0; bar < bars; ++bar)
            for (const auto start : { 0.0, 2.5 })
                for (int i = 0; i < 4; ++i)
                {
                    const auto hz = frequency (chords[bar % 4][i]), seconds = (start > 0 ? 1.45 : 2.45) * beat;
                    add (out, bar * 4.0 + start + 0.01 * i, seconds, [&] (double t)
                    {
                        const auto bell = 1.1 * std::exp (-t * 7.0) * std::sin (twoPi * hz * 3.0 * t);
                        return 0.2 * std::sin (twoPi * hz * t + bell) * std::exp (-t * 1.4) * fade (t, 0.003, seconds, 0.12);
                    });
                }
        return out;
    }

    Sound strings (bool right)
    {
        auto out = silence();
        for (int bar = 4; bar < bars; ++bar)
            for (int i = 0; i < 4; ++i)
                for (int k = 0; k < 3; ++k)
                {
                    const auto hz = frequency (chords[bar % 4][i] + 12 + 0.07 * (k - 1) + (right ? 0.03 : -0.03));
                    const auto begin = std::fmod (0.37 * i + 0.21 * k + (right ? 0.5 : 0.0), 1.0);
                    Low low;
                    add (out, bar * 4.0, 4.3 * beat, [&] (double t) { return 0.09 * low (2.0 * std::fmod (hz * t + begin, 1.0) - 1.0, 2100.0) * fade (t, 0.35, 4.3 * beat, 0.4); });
                }
        return out;
    }

    /** Someone who sings "ah" and "oh": a buzz, and the places where a mouth makes it louder. */
    void sing (Sound& out, double startBeat, double lengthBeats, double from, double note, bool ah, double power, Noise& noise)
    {
        const auto seconds = lengthBeats * beat;
        double phase = 0;
        Band one, two, three;
        Low soft;
        High upright;
        Sound sung ((size_t) at (seconds), 0.0f);
        add (sung, 0, seconds, [&] (double t)
        {
            const auto slide = note + (from - note) * std::exp (-t * 30.0);
            const auto vibrato = 0.32 * std::sin (twoPi * 5.4 * t) * juce::jlimit (0.0, 1.0, (t - 0.18) * 4.0);
            phase = std::fmod (phase + frequency (slide + vibrato) / rate, 1.0);
            const auto buzz = soft (phase < 0.06 ? 1.0 - phase / 0.03 : -0.064, 5000.0) + 0.02 * noise();
            const auto voice = 9.0 * one (buzz, ah ? 760.0 : 480.0, 90.0) + 6.0 * two (buzz, ah ? 1220.0 : 860.0, 110.0) + 3.4 * three (buzz, 2700.0, 170.0);
            return upright (voice, 90.0) * fade (t, 0.03, seconds, 0.09);
        });

        // Some notes fit the mouth better than others. A singer evens that out.
        double squares = 1.0e-9;
        for (auto s : sung)
            squares += (double) s * s;
        const auto level = power * 0.2 / std::sqrt (squares / (double) sung.size());
        add (out, startBeat, seconds, [&, i = (size_t) 0] (double) mutable { return level * sung[juce::jmin (i++, sung.size() - 1)]; });
    }

    struct Note { double beat, length; int note; bool ah; };
    const std::vector<Note>& melody()
    {
        static const std::vector<Note> notes { { 8, 1, 64, true }, { 9, 0.5, 67, false }, { 9.5, 1.5, 69, true }, { 12, 0.5, 67, false }, { 12.5, 0.5, 64, true }, { 13, 2, 62, false },
                                               { 16, 1.5, 69, true }, { 17.5, 0.5, 72, false }, { 18, 1.8, 71, true }, { 20, 1.5, 69, false }, { 21.5, 0.5, 67, true }, { 22, 1.8, 65, true },
                                               { 24, 1, 67, true }, { 25, 1, 72, false }, { 26, 1.8, 76, true }, { 28, 1, 74, false }, { 29, 0.5, 72, true }, { 29.5, 2, 71, true },
                                               { 32, 1.5, 69, true }, { 33.5, 0.5, 72, false }, { 34, 1.8, 76, true }, { 36, 1.5, 77, false }, { 37.5, 0.5, 76, true }, { 38, 1.8, 72, true },
                                               { 40, 1, 72, true }, { 41, 1, 74, false }, { 42, 1.8, 76, true }, { 44, 1, 74, false }, { 45, 3, 69, true } };
        return notes;
    }

    Sound leadVocal()
    {
        auto out = silence();
        Noise noise (9);
        int before = 62;
        for (auto& n : melody())
        {
            sing (out, n.beat + 0.02, n.length * 0.96, before, n.note, n.ah, 0.95 + 0.1 * noise(), noise);
            before = n.note;
        }
        return out;
    }

    Sound backing (int voice)
    {
        auto out = silence();
        Noise noise (10 + voice);
        for (int bar = 4; bar < bars; ++bar)
            for (const auto start : { 0.0, 2.0 })
            {
                const auto note = chords[bar % 4][voice + 1] + 0.06 * noise();
                sing (out, bar * 4.0 + start + 0.03 * (noise() + 1.0), 1.85, note - 0.6, note, start > 0, 0.6, noise);
            }
        return out;
    }

    Sound riser()
    {
        auto out = silence();
        Noise noise (12);
        Band band;
        const auto seconds = 4.0 * beat;
        add (out, 12.0, seconds, [&] (double t) { const auto x = t / seconds; return 5.0 * x * x * band (noise(), 400.0 * std::pow (16.0, x), 500.0) * fade (t, 0.01, seconds, 0.03); });
        return out;
    }

    Sound bell()
    {
        auto out = silence();
        for (int bar = 4; bar < bars; ++bar)
            for (int i = 0; i < 4; ++i)
            {
                const auto hz = frequency (chords[bar % 4][(i * 3) % 4] + 24);
                add (out, bar * 4.0 + i + 0.5, 0.9, [&] (double t) { return 0.3 * (std::sin (twoPi * hz * t) + 0.4 * std::sin (twoPi * 2.76 * hz * t) * std::exp (-t * 9.0)) * std::exp (-t * 6.0) * fade (t, 0.002, 0.9, 0.1); });
            }
        return out;
    }

    /** The highest peak of all sides gets this level. */
    juce::AudioBuffer<float> together (const std::vector<Sound>& sides, float peakDecibels)
    {
        juce::AudioBuffer<float> buffer ((int) sides.size(), (int) sides.front().size());
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            buffer.copyFrom (ch, 0, sides[(size_t) ch].data(), buffer.getNumSamples());
        buffer.applyGain (std::pow (10.0f, peakDecibels / 20.0f) / juce::jmax (1.0e-6f, buffer.getMagnitude (0, buffer.getNumSamples())));
        return buffer;
    }

    bool write (const File& file, const juce::AudioBuffer<float>& audio)
    {
        juce::TemporaryFile temporary (file);
        {
            auto stream = std::make_unique<juce::FileOutputStream> (temporary.getFile());
            if (! stream->openedOk())
                return false;
            std::unique_ptr<juce::OutputStream> out (std::move (stream));
            const auto writer = juce::WavAudioFormat().createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (audio.getNumChannels()).withBitsPerSample (24));
            if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()))
                return false;
        }
        return temporary.overwriteTargetFileWithTemporary();
    }
}

bool writeDemoSong (const File& folder, const std::function<void (int, int)>& onProgress, const std::function<bool()>& shouldStop)
{
    struct Stem { const char* name; float peak; std::function<std::vector<Sound>()> make; };
    const std::vector<Stem> stems
    {
        { "01_KICK_IN",        -5,  [] { return std::vector<Sound> { kick() }; } },
        { "02_snare top",      -4,  [] { return std::vector<Sound> { snare (false) }; } },
        { "03_snr btm",        -11, [] { return std::vector<Sound> { snare (true) }; } },
        { "04_HiHat",          -14, [] { return std::vector<Sound> { hihat() }; } },
        { "05_OH L",           -10, [] { return std::vector<Sound> { overhead (false) }; } },
        { "06_OH R",           -10, [] { return std::vector<Sound> { overhead (true) }; } },
        { "07_shaker_02",      -20, [] { return std::vector<Sound> { shaker() }; } },
        { "08_Bass DI",        -15, [] { return std::vector<Sound> { bass() }; } },
        { "09_EGTR L",         -8,  [] { return std::vector<Sound> { guitar (false) }; } },
        { "10_EGTR R",         -8,  [] { return std::vector<Sound> { guitar (true) }; } },
        { "11_rhodes_stereo",  -9,  [] { const auto side = rhodes(); return std::vector<Sound> { side, side }; } },
        { "12_LEAD VOX_comp",  -6,  [] { return std::vector<Sound> { leadVocal() }; } },
        { "13_strings",        -12, [] { return std::vector<Sound> { strings (false), strings (true) }; } },
        { "14_BGV hi",         -12, [] { return std::vector<Sound> { backing (1) }; } },
        { "15_BGV lo",         -12, [] { return std::vector<Sound> { backing (0) }; } },
        { "16_riser",          -12, [] { return std::vector<Sound> { riser() }; } },
        { "17_xq final2",      -16, [] { return std::vector<Sound> { bell() }; } },
    };

    if (! folder.createDirectory())
        return false;
    for (int i = 0; i < (int) stems.size(); ++i)
    {
        if (shouldStop && shouldStop())
            return false;
        if (onProgress)
            onProgress (i, (int) stems.size());
        const auto& s = stems[(size_t) i];
        if (const auto file = folder.getChildFile (juce::String (s.name) + ".wav"); ! file.exists() && ! write (file, together (s.make(), s.peak)))
            return false;
    }
    return true;
}

} // namespace mixprep
