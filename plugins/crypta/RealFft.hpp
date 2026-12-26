// Real FFT of a fixed power-of-two size, with real and imaginary parts in separate arrays so
// that spectra multiply in plain loops the compiler can vectorise.
#pragma once

#include "Common.hpp"

namespace crypta {

template <int Size>
class RealFft
{
public:
    static constexpr int kBins = Size / 2 + 1;

    RealFft()
    {
        for (int i = 0; i <= kHalf; ++i) {
            fCos[i] = (float)std::cos(2.0 * kPi * i / Size);
            fSin[i] = (float)std::sin(2.0 * kPi * i / Size);
        }
        for (int i = 0, reversed = 0; i < kHalf; ++i) {
            fReversed[i] = reversed;
            int bit = kHalf >> 1;
            for (; bit != 0 && (reversed & bit); bit >>= 1)
                reversed ^= bit;
            reversed |= bit;
        }
    }

    // Even samples become real parts and odd ones imaginary, so half the size will do; the
    // two interleaved spectra are then pulled apart by symmetry.
    void forward(const float* x, float* re, float* im)
    {
        for (int i = 0; i < kHalf; ++i) {
            fRe[fReversed[i]] = x[2 * i];
            fIm[fReversed[i]] = x[2 * i + 1];
        }
        transform();
        for (int k = 0; k <= kHalf; ++k) {
            const int a = k & (kHalf - 1), b = (kHalf - k) & (kHalf - 1);
            const float evenRe = 0.5f * (fRe[a] + fRe[b]), evenIm = 0.5f * (fIm[a] - fIm[b]);
            const float oddRe  = 0.5f * (fIm[a] + fIm[b]), oddIm  = 0.5f * (fRe[b] - fRe[a]);
            re[k] = evenRe + fCos[k] * oddRe + fSin[k] * oddIm;
            im[k] = evenIm + fCos[k] * oddIm - fSin[k] * oddRe;
        }
    }

    // Scaled, so that inverse(forward(x)) == x.
    void inverse(const float* re, const float* im, float* x)
    {
        // The conjugate goes in and comes out, which turns the forward transform around.
        const float scale = 0.5f / kHalf;
        for (int k = 0; k < kHalf; ++k) {
            const int m = kHalf - k;
            const float evenRe = re[k] + re[m], evenIm = im[k] - im[m];
            const float diffRe = re[k] - re[m], diffIm = im[k] + im[m];
            const float oddRe = fCos[k] * diffRe - fSin[k] * diffIm;
            const float oddIm = fCos[k] * diffIm + fSin[k] * diffRe;
            fRe[fReversed[k]] = scale * (evenRe - oddIm);
            fIm[fReversed[k]] = -scale * (evenIm + oddRe);
        }
        transform();
        for (int i = 0; i < kHalf; ++i) {
            x[2 * i]     = fRe[i];
            x[2 * i + 1] = -fIm[i];
        }
    }

private:
    static constexpr int kHalf = Size / 2;

    // In-place radix-2 on bit-reversed input.
    void transform()
    {
        for (int span = 1; span < kHalf; span *= 2) {
            const int stride = kHalf / span;            // step through the Size-point twiddles
            for (int j = 0; j < span; ++j) {
                const float c = fCos[j * stride], s = fSin[j * stride];
                for (int a = j; a < kHalf; a += 2 * span) {
                    const int b = a + span;
                    const float re = fRe[b] * c + fIm[b] * s;
                    const float im = fIm[b] * c - fRe[b] * s;
                    fRe[b] = fRe[a] - re; fIm[b] = fIm[a] - im;
                    fRe[a] += re;         fIm[a] += im;
                }
            }
        }
    }

    float fCos[kHalf + 1], fSin[kHalf + 1];
    int   fReversed[kHalf];
    float fRe[kHalf], fIm[kHalf];
};

} // namespace crypta
