// "Graaawl": a growl for the low band, added in parallel so the lows themselves stay clean.
// The band is driven into an off-centre tanh, and only the harmonics around ~1 kHz are kept.
#pragma once

#include "Filters.hpp"
#include "Shapers.hpp"
#include "Smoothing.hpp"

namespace crypta {

class LowGrowl
{
public:
    explicit LowGrowl(const ShaperCurves& curves) : fCurve(curves.tanh) {}

    void prepare(double sampleRate) { fSampleRate = sampleRate; fGain.prepare(sampleRate, 0.02); }

    void configure(bool enabled, float amount, float tone)
    {
        fGain.setTarget(enabled ? 4.0f * amount : 0.0f);

        const double centre = logMap(tone, 800.0, 1600.0);
        const double q1 = 0.5411961, q2 = 1.3065630;         // 4th-order Butterworth, as two sections
        fRumble.setHighPass(fSampleRate, 30.0, kButterworthQ);
        fFormant[0].setHighPass(fSampleRate, centre / 1.6, q1);
        fFormant[1].setHighPass(fSampleRate, centre / 1.6, q2);
        fFormant[2].setPeak(fSampleRate, centre, 1.4, 6.0);
        fFormant[3].setLowPass(fSampleRate, centre * 1.95, q1);
        fFormant[4].setLowPass(fSampleRate, centre * 1.95, q2);
    }

    void reset() { clear(); fGain.snap(); }

    void process(float* x, int n)
    {
        if (!fGain.isMoving() && fGain.target() == 0.0f) {
            if (fRunning)
                clear();                                     // so the next note starts fresh
            return;
        }
        fRunning = true;

        const double drive = 6.0, bias = 0.35;
        const double rest = fCurve.value(bias);
        fShaper.begin(fCurve);
        for (int i = 0; i < n; ++i)
            fBranch[i] = (float)(fShaper.process(drive * fRumble.process(x[i]) + bias, fCurve) - rest);

        for (Biquad& section : fFormant)
            section.process(fBranch, n);

        for (int i = 0; i < n; ++i)
            x[i] += fGain.next() * fBranch[i];
    }

private:
    void clear()
    {
        fRumble.reset();
        for (Biquad& section : fFormant)
            section.reset();
        fShaper.reset();
        fRunning = false;
    }

    const ShaperCurve& fCurve;
    double fSampleRate = 48000.0;
    Biquad fRumble, fFormant[5];
    Adaa fShaper;
    LinearSmoother fGain;
    bool fRunning = false;
    float fBranch[kMaxBlock];
};

} // namespace crypta
