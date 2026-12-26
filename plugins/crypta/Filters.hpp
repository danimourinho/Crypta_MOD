// The linear filters Crypta is built from: biquads, one-poles, the LR4 band split and
// the allpass that keeps three cascaded bands summing flat.
#pragma once

#include "Common.hpp"

namespace crypta {

// Transposed direct form II. Double precision: several of these run at 192 kHz with
// corners as low as 20 Hz, where single-precision coefficients lose the pole.
class Biquad
{
public:
    void reset() { z1 = z2 = 0.0; }

    double process(double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void process(float* x, int n)
    {
        for (int i = 0; i < n; ++i)
            x[i] = (float)process((double)x[i]);
    }

    // The setters replace coefficients and keep the state, so retuning never clicks.

    void setLowPass(double sampleRate, double hz, double q)
    {
        const Design d(sampleRate, hz, q);
        assign((1.0 - d.cosw) * 0.5, 1.0 - d.cosw, (1.0 - d.cosw) * 0.5,
               1.0 + d.alpha, -2.0 * d.cosw, 1.0 - d.alpha);
    }

    void setHighPass(double sampleRate, double hz, double q)
    {
        const Design d(sampleRate, hz, q);
        assign((1.0 + d.cosw) * 0.5, -(1.0 + d.cosw), (1.0 + d.cosw) * 0.5,
               1.0 + d.alpha, -2.0 * d.cosw, 1.0 - d.alpha);
    }

    void setFirstOrderLowPass(double sampleRate, double hz)
    {
        const double w = std::tan(kPi * clamp(hz, 1.0, sampleRate * 0.49) / sampleRate);
        assign(w, w, 0.0, w + 1.0, w - 1.0, 0.0);
    }

    void setPeak(double sampleRate, double hz, double q, double gainDb)
    {
        const Design d(sampleRate, hz, q);
        const double a = std::pow(10.0, gainDb / 40.0);
        assign(1.0 + d.alpha * a, -2.0 * d.cosw, 1.0 - d.alpha * a,
               1.0 + d.alpha / a, -2.0 * d.cosw, 1.0 - d.alpha / a);
    }

    void setLowShelf(double sampleRate, double hz, double q, double gainDb)  { setShelf(sampleRate, hz, q, gainDb, -1.0); }
    void setHighShelf(double sampleRate, double hz, double q, double gainDb) { setShelf(sampleRate, hz, q, gainDb, 1.0); }

    // Exact inverse of a minimum-phase filter: poles and zeros trade places.
    void setInverseOf(const Biquad& f) { assign(1.0, f.a1, f.a2, f.b0, f.b1, f.b2); }

private:
    struct Design
    {
        double cosw, alpha;
        Design(double sampleRate, double hz, double q)
        {
            const double w = 2.0 * kPi * clamp(hz, 1.0, sampleRate * 0.45) / sampleRate;
            cosw = std::cos(w);
            alpha = std::sin(w) / (2.0 * q);
        }
    };

    // direction: +1 lifts the highs, -1 lifts the lows (the two differ only in cos(w)'s sign
    // and that of the odd coefficients).
    void setShelf(double sampleRate, double hz, double q, double gainDb, double direction)
    {
        const Design d(sampleRate, hz, q);
        const double a = std::pow(10.0, gainDb / 40.0);
        const double c = direction * d.cosw;
        const double beta = 2.0 * std::sqrt(a) * d.alpha;
        assign(a * ((a + 1.0) + (a - 1.0) * c + beta),
               direction * -2.0 * a * ((a - 1.0) + (a + 1.0) * c),
               a * ((a + 1.0) + (a - 1.0) * c - beta),
               (a + 1.0) - (a - 1.0) * c + beta,
               direction * 2.0 * ((a - 1.0) - (a + 1.0) * c),
               (a + 1.0) - (a - 1.0) * c - beta);
    }

    void assign(double nb0, double nb1, double nb2, double na0, double na1, double na2)
    {
        const double scale = 1.0 / na0;
        b0 = nb0 * scale; b1 = nb1 * scale; b2 = nb2 * scale;
        a1 = na1 * scale; a2 = na2 * scale;
    }

    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;
};

// Exponential one-pole. `g` may be ramped per sample.
struct OnePole
{
    double g = 1.0, state = 0.0;

    static double coefficient(double sampleRate, double hz)
    {
        return 1.0 - std::exp(-2.0 * kPi * clamp(hz, 1.0, sampleRate * 0.45) / sampleRate);
    }

    void   reset()            { state = 0.0; }
    double lowPass(double x)  { return state += g * (x - state); }
    double highPass(double x) { return x - lowPass(x); }
};

// Shared core of the crossover: a TPT state-variable filter with Butterworth damping.
class ButterworthSvf
{
public:
    struct Outputs { float low, band, high; };

    void setCutoff(double sampleRate, double hz)
    {
        g = (float)std::tan(kPi * hz / sampleRate);
        h = 1.0f / (1.0f + kR2 * g + g * g);
    }

    void reset() { s1 = s2 = 0.0f; }

    Outputs process(float x)
    {
        Outputs o;
        o.high = (x - (kR2 + g) * s1 - s2) * h;
        o.band = g * o.high + s1;
        s1 = g * o.high + o.band;
        o.low = g * o.band + s2;
        s2 = g * o.band + o.low;
        return o;
    }

    static float allpass(const Outputs& o) { return o.low - kR2 * o.band + o.high; }

private:
    static constexpr float kR2 = 1.41421356f;
    float g = 0.0f, h = 1.0f, s1 = 0.0f, s2 = 0.0f;
};

// Linkwitz-Riley 4th-order split. low + high is an allpass of the input, so it sums flat.
class BandSplit
{
public:
    void setCutoff(double sampleRate, double hz) { fFirst.setCutoff(sampleRate, hz); fSecond.setCutoff(sampleRate, hz); }
    void reset() { fFirst.reset(); fSecond.reset(); }

    void process(const float* in, float* low, float* high, int n)
    {
        for (int i = 0; i < n; ++i) {
            const ButterworthSvf::Outputs first = fFirst.process(in[i]);
            const float lr4 = fSecond.process(first.low).low;
            low[i] = lr4;
            high[i] = ButterworthSvf::allpass(first) - lr4;
        }
    }

private:
    ButterworthSvf fFirst, fSecond;
};

// The phase shift of a BandSplit without the split. The second split turns the phase of
// mid + high; giving the low band the same turn is what keeps all three bands summing flat.
class PhaseAlign
{
public:
    void setCutoff(double sampleRate, double hz) { fFilter.setCutoff(sampleRate, hz); }
    void reset() { fFilter.reset(); }

    void process(float* x, int n)
    {
        for (int i = 0; i < n; ++i)
            x[i] = ButterworthSvf::allpass(fFilter.process(x[i]));
    }

private:
    ButterworthSvf fFilter;
};

// Whole-sample delay, up to Size - 1 samples (Size is a power of two).
template <int Size>
class Delay
{
public:
    void setLength(int samples) { fLength = samples; }
    void reset() { std::fill(fBuffer, fBuffer + Size, 0.0f); fWrite = 0; }

    void process(float* x, int n)
    {
        for (int i = 0; i < n; ++i) {
            fBuffer[fWrite] = x[i];
            x[i] = fBuffer[(fWrite - fLength) & (Size - 1)];
            fWrite = (fWrite + 1) & (Size - 1);
        }
    }

private:
    float fBuffer[Size] = {};
    int fLength = 0, fWrite = 0;
};

} // namespace crypta
