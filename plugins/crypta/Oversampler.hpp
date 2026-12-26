// 1x / 2x / 4x oversampling with linear-phase half-band filters.
#pragma once

#include "Common.hpp"
#include "Filters.hpp"
#include "HalfbandTaps.hpp"

namespace crypta {

namespace detail {

// The taps are symmetric, so convolution and correlation are the same thing and the
// history can be read forwards. The compiler vectorises this loop.
template <int Taps>
inline float dot(const float* x, const float* taps)
{
    float sum = 0.0f;
    for (int i = 0; i < Taps; ++i)
        sum += x[i] * taps[i];
    return sum;
}

} // namespace detail

// Doubles the rate. MaxIn is the largest input block.
template <int Taps, int MaxIn>
class HalfbandUp
{
public:
    explicit HalfbandUp(const float* taps) : fTaps(taps) { reset(); }
    void reset() { std::memset(fHistory, 0, sizeof(fHistory)); }

    void process(const float* in, float* out, int n)
    {
        for (int i = 0; i < n; ++i)
            fHistory[Taps - 1 + i] = 2.0f * in[i];
        for (int i = 0; i < n; ++i) {
            out[2 * i]     = detail::dot<Taps>(fHistory + i, fTaps);
            out[2 * i + 1] = 0.5f * fHistory[i + Taps / 2];
        }
        std::memmove(fHistory, fHistory + n, (Taps - 1) * sizeof(float));
    }

private:
    const float* fTaps;
    float fHistory[Taps - 1 + MaxIn];
};

// Halves the rate. MaxOut is the largest output block.
template <int Taps, int MaxOut>
class HalfbandDown
{
public:
    explicit HalfbandDown(const float* taps) : fTaps(taps) { reset(); }
    void reset() { std::memset(fEven, 0, sizeof(fEven)); std::memset(fOdd, 0, sizeof(fOdd)); }

    void process(const float* in, float* out, int n)
    {
        for (int i = 0; i < n; ++i) {
            fEven[Taps - 1 + i] = in[2 * i];
            fOdd[Taps / 2 + i]  = in[2 * i + 1];
        }
        for (int i = 0; i < n; ++i)
            out[i] = detail::dot<Taps>(fEven + i, fTaps) + 0.5f * fOdd[i];
        std::memmove(fEven, fEven + n, (Taps - 1) * sizeof(float));
        std::memmove(fOdd, fOdd + n, (Taps / 2) * sizeof(float));
    }

private:
    const float* fTaps;
    float fEven[Taps - 1 + MaxOut];
    float fOdd[Taps / 2 + MaxOut];
};

class Oversampler
{
public:
    Oversampler() : fUp0(kUpTaps0), fUp1(kUpTaps1), fDown0(kDownTaps0), fDown1(kDownTaps1)
    {
        // 4x alone is 59.5 base samples late; six samples at 4x make that a whole number,
        // so the other bands can be lined up with a plain delay.
        fPad.setLength(kPad4x);
    }

    void setFactor(int factor) { fFactor = factor; }
    int  factor() const        { return fFactor; }
    int  latency() const       { return latencyFor(fFactor); }
    static int latencyFor(int factor) { return factor == 4 ? 61 : (factor == 2 ? 49 : 0); }

    void reset()
    {
        fUp0.reset(); fUp1.reset(); fDown0.reset(); fDown1.reset(); fPad.reset();
    }

    // out holds n * factor() samples.
    void up(const float* in, float* out, int n)
    {
        if (fFactor == 1) {
            std::memcpy(out, in, n * sizeof(float));
        } else if (fFactor == 2) {
            fUp0.process(in, out, n);
        } else {
            fUp0.process(in, fHalf, n);
            fUp1.process(fHalf, out, 2 * n);
        }
    }

    // Overwrites in.
    void down(float* in, float* out, int n)
    {
        if (fFactor == 1) {
            std::memcpy(out, in, n * sizeof(float));
        } else if (fFactor == 2) {
            fDown0.process(in, out, n);
        } else {
            fPad.process(in, 4 * n);
            fDown1.process(in, fHalf, 2 * n);
            fDown0.process(fHalf, out, n);
        }
    }

private:
    static constexpr int kPad4x = 6;

    int fFactor = 4;
    HalfbandUp<60, kMaxBlock> fUp0;
    HalfbandUp<26, 2 * kMaxBlock> fUp1;
    HalfbandDown<40, kMaxBlock> fDown0;
    HalfbandDown<18, 2 * kMaxBlock> fDown1;
    Delay<8> fPad;
    float fHalf[2 * kMaxBlock];
};

} // namespace crypta
