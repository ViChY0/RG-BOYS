#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <vector>

namespace rg
{
enum Fx { Throw, Reverse, Stutter, Tape, Demon, Angel, Double, Phone, Rise, Chop, Freeze, Warp, numFx };

inline const char* fxName (int i)
{
    static const char* n[] = { "THROW", "REVERSE", "STUTTER", "TAPE", "DEMON", "ANGEL",
                               "DOUBLE", "PHONE", "RISE", "CHOP", "FREEZE", "WARP" };
    return n[juce::jlimit (0, (int) numFx - 1, i)];
}

struct Stroke { int fx = 0, start = 0, end = 0; float amount = 1.0f, fadeMs = 20.0f; };

inline float readAt (const float* x, int len, double pos)
{
    if (pos < 0.0 || pos >= len - 1) return 0.0f;
    const int i = (int) pos;
    const float f = (float) (pos - i);
    return x[i] + f * (x[i + 1] - x[i]);
}

// Two-head granular pitch shifter. ratio(t) may change along the clip.
template <typename RatioFn>
inline void pitchShift (const float* in, float* out, int len, double sr, RatioFn ratio)
{
    const double window = 0.04 * sr;
    double phase = 0.0;
    for (int i = 0; i < len; ++i)
    {
        const double p2 = std::fmod (phase + 0.5, 1.0);
        const double s = std::sin (juce::MathConstants<double>::pi * phase);
        const float w = (float) (s * s);
        out[i] = w * readAt (in, len, i - phase * window)
               + (1.0f - w) * readAt (in, len, i - p2 * window);
        phase += (1.0 - ratio (i)) / window;
        phase -= std::floor (phase);
    }
}

inline void reverbWet (juce::AudioBuffer<float>& b, double sr, float room)
{
    juce::Reverb rv;
    rv.setSampleRate (sr);
    juce::Reverb::Parameters p;
    p.roomSize = room;  p.damping = 0.35f;
    p.wetLevel = 0.5f;  p.dryLevel = 0.0f;  p.width = 1.0f;
    rv.setParameters (p);
    rv.processStereo (b.getWritePointer (0), b.getWritePointer (1), b.getNumSamples());
}

// Renders one brush stroke on top of `audio`; `mask` marks where live input gets replaced.
inline void applyStroke (juce::AudioBuffer<float>& audio, std::vector<float>& mask,
                         const Stroke& s, double sr, double bpm)
{
    const int total = audio.getNumSamples();
    const int a = juce::jlimit (0, total, s.start);
    const int b = juce::jlimit (0, total, s.end);
    const int L = b - a;
    if (L < 32) return;

    const double beat = sr * 60.0 / juce::jlimit (40.0, 300.0, bpm);
    juce::AudioBuffer<float> in (2, L);
    for (int c = 0; c < 2; ++c) in.copyFrom (c, 0, audio, c, a, L);

    juce::AudioBuffer<float> wet;
    int offset = 0;          // position of `wet` relative to the stroke start
    bool additive = false;   // tails are added on top instead of replacing

    if (s.fx == Throw)
    {
        const int delay = juce::jmax (1, (int) (beat * 0.5));
        const int src = juce::jmin (L, (int) beat);
        offset = L - src;
        additive = true;
        wet.setSize (2, src + 6 * delay);
        wet.clear();
        float g = 0.7f;
        for (int k = 1; k <= 6; ++k, g *= 0.62f)
            for (int c = 0; c < 2; ++c)
                wet.addFrom (c, k * delay, in, c, L - src, src, g * (c == k % 2 ? 1.0f : 0.3f));
    }
    else if (s.fx == Reverse)
    {
        const int tail = (int) juce::jmin (beat * 2.0, sr * 2.0);
        wet.setSize (2, L + tail);
        wet.clear();
        for (int c = 0; c < 2; ++c)
            wet.copyFrom (c, 0, in, c, 0, L);
        wet.reverse (0, L);
        reverbWet (wet, sr, 0.85f);
        wet.reverse (0, L + tail);
        wet.applyGain (tail, L, 0.3f); // keep the word itself clear
        wet.applyGain (1.6f);
        offset = -tail;
        additive = true;
    }
    else if (s.fx == Angel)
    {
        const int tail = (int) beat;
        wet.setSize (2, L + tail);
        wet.clear();
        for (int c = 0; c < 2; ++c)
            pitchShift (in.getReadPointer (c), wet.getWritePointer (c), L, sr, [] (int) { return 2.0; });
        juce::AudioBuffer<float> air;
        air.makeCopyOf (wet);
        reverbWet (air, sr, 0.75f);
        wet.applyGain (0.35f);
        for (int c = 0; c < 2; ++c) wet.addFrom (c, 0, air, c, 0, L + tail);
        additive = true;
    }
    else
    {
        wet.setSize (2, L);
        for (int c = 0; c < 2; ++c)
        {
            const float* x = in.getReadPointer (c);
            float* y = wet.getWritePointer (c);

            if (s.fx == Demon)
            {
                pitchShift (x, y, L, sr, [] (int) { return 0.5; });
                for (int i = 0; i < L; ++i) y[i] = 0.7f * std::tanh (2.0f * y[i]);
            }
            else if (s.fx == Rise)
            {
                pitchShift (x, y, L, sr, [L] (int i) { return std::pow (2.0, (double) i / L); });
            }
            else if (s.fx == Stutter)
            {
                const int slice = juce::jlimit (16, L, (int) (beat / 4.0));
                const int edge = juce::jmax (1, juce::jmin (slice / 4, (int) (0.002 * sr)));
                for (int i = 0; i < L; ++i)
                {
                    const int p = i % slice;
                    y[i] = x[p] * juce::jmin (1.0f, (float) juce::jmin (p, slice - p) / edge);
                }
            }
            else if (s.fx == Tape)
            {
                for (int i = 0; i < L; ++i)
                {
                    const double t = (double) i / L;
                    y[i] = readAt (x, L, i - 0.5 * i * t) * (float) (1.0 - t * t * t * t);
                }
            }
            else if (s.fx == Double)
            {
                const double base = (c == 0 ? 0.018 : 0.027) * sr;
                for (int i = 0; i < L; ++i)
                {
                    const double mod = 0.0015 * sr * std::sin (juce::MathConstants<double>::twoPi * (c == 0 ? 0.7 : 0.9) * i / sr);
                    y[i] = 0.75f * x[i] + 0.65f * readAt (x, L, i - base - mod);
                }
            }
            else if (s.fx == Phone)
            {
                juce::IIRFilter hp, lp;
                hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 450.0));
                lp.setCoefficients (juce::IIRCoefficients::makeLowPass (sr, 3000.0));
                for (int i = 0; i < L; ++i)
                    y[i] = 0.6f * std::tanh (3.0f * lp.processSingleSampleRaw (hp.processSingleSampleRaw (x[i])));
            }
            else if (s.fx == Chop)
            {
                const int period = juce::jmax (32, (int) (beat / 4.0));
                const int edge = juce::jmax (1, juce::jmin (period / 8, (int) (0.002 * sr)));
                for (int i = 0; i < L; ++i)
                {
                    const int p = i % period, on = period / 2;
                    y[i] = p < on ? x[i] * juce::jmin (1.0f, (float) juce::jmin (p, on - p) / edge) : 0.0f;
                }
            }
            else if (s.fx == Freeze)
            {
                const int grain = juce::jmin (L, (int) (0.08 * sr)) & ~1;
                for (int i = 0; i < L; ++i)
                {
                    const int p1 = i % grain, p2 = (i + grain / 2) % grain;
                    const double s1 = std::sin (juce::MathConstants<double>::pi * p1 / grain);
                    const float w = (float) (s1 * s1);
                    y[i] = w * x[p1] + (1.0f - w) * x[p2];
                }
            }
            else // Warp
            {
                for (int i = 0; i < L; ++i)
                {
                    const double d = (0.006 + 0.005 * std::sin (juce::MathConstants<double>::twoPi * 5.0 * i / sr)) * sr;
                    y[i] = readAt (x, L, i - d);
                }
            }
        }
    }

    const int wetLen = wet.getNumSamples();
    const int fade = juce::jlimit (1, wetLen / 2, (int) (juce::jmax (2.0f, s.fadeMs) * 0.001 * sr));
    for (int i = 0; i < wetLen; ++i)
    {
        const int pos = a + offset + i;
        if (pos < 0 || pos >= total) continue;
        const float env = juce::jmin (1.0f, (float) juce::jmin (i, wetLen - 1 - i) / fade);
        const float g = env * s.amount;
        for (int c = 0; c < 2; ++c)
        {
            float& d = audio.getWritePointer (c)[pos];
            const float w = wet.getSample (c, i);
            d = additive ? d + w * g : d + (w - d) * g;
        }
        mask[(size_t) pos] = juce::jmax (mask[(size_t) pos], env);
    }
}
} // namespace rg
