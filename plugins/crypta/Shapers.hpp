// Nonlinearities with first-order antiderivative antialiasing (ADAA, Parker et al., DAFx-16).
//
// Instead of f(x) at each sample, ADAA outputs the average of f over the segment between two
// samples: (F(x1) - F(x0)) / (x1 - x0), with F the antiderivative of f. That removes most of
// the aliasing a plain waveshaper folds back, on top of what oversampling already buys.
#pragma once

#include "Common.hpp"

namespace crypta {

// A curve and its antiderivative, tabulated together. Cubic Hermite pieces through (F, f)
// make f() the exact derivative of integral(), so the pair can never disagree (which would
// come out as DC). Beyond the table the curve is flat.
class ShaperCurve
{
public:
    ~ShaperCurve() { delete[] fNodes; }
    ShaperCurve() {}
    ShaperCurve(const ShaperCurve&) = delete;
    ShaperCurve& operator=(const ShaperCurve&) = delete;

    // Allocates. Called at construction only.
    template <typename Function>
    void build(Function function, double range, int points)
    {
        delete[] fNodes;
        fNodes = new Node[points];
        fRange = range;
        fLast = points - 1;
        fStep = 2.0 * range / fLast;
        fInverseStep = 1.0 / fStep;

        fNodes[0].value = function(-range);
        fNodes[0].integral = 0.0;
        for (int i = 1; i <= fLast; ++i) {
            const double x = -range + fStep * i;
            fNodes[i].value = function(x);
            // Simpson's rule over the cell
            fNodes[i].integral = fNodes[i - 1].integral
                + fStep / 6.0 * (fNodes[i - 1].value + 4.0 * function(x - 0.5 * fStep) + fNodes[i].value);
        }
    }

    double value(double x) const
    {
        if (x <= -fRange) return fNodes[0].value;
        if (x >=  fRange) return fNodes[fLast].value;
        const Cell c = locate(x);
        return c.a->value + c.t * (2.0 * c.c2 + 3.0 * c.t * c.c3) * fInverseStep;
    }

    double integral(double x) const
    {
        if (x <= -fRange) return fNodes[0].value * (x + fRange);
        if (x >=  fRange) return fNodes[fLast].integral + fNodes[fLast].value * (x - fRange);
        const Cell c = locate(x);
        return c.a->integral + c.t * (fStep * c.a->value + c.t * (c.c2 + c.t * c.c3));
    }

private:
    struct Node { double integral, value; };
    struct Cell { const Node* a; double t, c2, c3; };

    Cell locate(double x) const
    {
        const double position = (x + fRange) * fInverseStep;
        const int index = std::min((int)position, fLast - 1);
        const Node* const a = fNodes + index;
        const double rise = a[1].integral - a[0].integral;
        const double slope0 = fStep * a[0].value, slope1 = fStep * a[1].value;
        const Cell cell = { a, position - index, 3.0 * rise - 2.0 * slope0 - slope1, slope0 + slope1 - 2.0 * rise };
        return cell;
    }

    Node* fNodes = nullptr;
    double fRange = 1.0, fStep = 1.0, fInverseStep = 1.0;
    int fLast = 1;
};

// clamp(x, -1, 1): simple enough not to need a table.
struct HardClip
{
    static double value(double x) { return clamp(x, -1.0, 1.0); }
    static double integral(double x)
    {
        const double a = std::fabs(x);
        return a <= 1.0 ? 0.5 * x * x : a - 0.5;
    }
};

// One ADAA stage's memory: the previous input and the antiderivative there. Keeping the
// latter halves the table lookups.
class Adaa
{
public:
    // Start as if the input had been resting at x.
    void reset(double x = 0.0) { fInput = x; }

    // Call once per block, before process(): the curve may have changed since the last one.
    template <typename Curve>
    void begin(const Curve& curve) { fIntegral = curve.integral(fInput); }

    template <typename Curve>
    double process(double x, const Curve& curve)
    {
        const double previous = fInput, previousIntegral = fIntegral;
        const double delta = x - previous;
        fInput = x;
        fIntegral = curve.integral(x);

        // The quotient is 0/0 when the input stands still; use the curve itself there.
        if (std::fabs(delta) > 1.0e-6 * std::max(1.0, std::fabs(x)))
            return (fIntegral - previousIntegral) / delta;
        return curve.value(0.5 * (x + previous));
    }

private:
    double fInput = 0.0, fIntegral = 0.0;
};

// The curves shared by the drive stages, built once per plugin instance.
struct ShaperCurves
{
    ShaperCurve tanh;    // mid band, growl, safety clip
    ShaperCurve diode;   // Wool: asymmetric diode clipper
    ShaperCurve pedal;   // Razor: soft op-amp feedback clipper

    ShaperCurves();
};

} // namespace crypta
