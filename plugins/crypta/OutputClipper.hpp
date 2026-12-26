// Optional safety clip at the end of the chain.
#pragma once

#include "Shapers.hpp"

namespace crypta {

// ADAA on the part that clipping removes, rather than on the clipped signal: below the
// ceiling that part is nearly nothing, so the signal passes without ADAA's treble loss.
class OutputClipper
{
public:
    explicit OutputClipper(const ShaperCurves& curves) : fRemoved(curves.tanh) {}

    void configure(bool enabled, float ceilingDb) { fEnabled = enabled; fRemoved.ceiling = dbToGain(ceilingDb); }
    void reset()                                  { fShaper.reset(); }

    void process(float* x, int n)
    {
        if (!fEnabled) {
            fShaper.reset(x[n - 1]);            // ready to be switched on
            return;
        }
        const double ceiling = fRemoved.ceiling;
        fShaper.begin(fRemoved);
        for (int i = 0; i < n; ++i) {
            const double in = clamp((double)x[i], -16.0, 16.0);
            const double out = in - fShaper.process(in, fRemoved);
            x[i] = (float)clamp(out, -ceiling, ceiling);    // fast edges can overshoot a little
        }
    }

private:
    // r(x) = x - c tanh(x / c)
    struct RemovedPart
    {
        const ShaperCurve& tanh;
        double ceiling;

        explicit RemovedPart(const ShaperCurve& curve) : tanh(curve), ceiling(1.0) {}
        double value(double x) const    { return x - ceiling * tanh.value(x / ceiling); }
        double integral(double x) const { return 0.5 * x * x - ceiling * ceiling * tanh.integral(x / ceiling); }
    };

    bool fEnabled = false;
    RemovedPart fRemoved;
    Adaa fShaper;
};

} // namespace crypta
