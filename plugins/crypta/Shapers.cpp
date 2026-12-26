#include "Shapers.hpp"

namespace crypta {
namespace {

// Two 1N914s in series one way, one the other way (the SD-1 arrangement). The asymmetry is
// where Wool's even harmonics come from.
constexpr double kSaturationCurrent = 2.52e-9;
constexpr double kIdealityVoltage   = 1.75 * 25.85e-3;
constexpr double kSeriesResistance  = 10.0e3;

// Solves (input - y) / R = diodeCurrent(y) by damped Newton iteration.
double diodeClipper(double input)
{
    double y = clamp(input, -1.0, 1.0);
    for (int i = 0; i < 200; ++i) {
        const double forward = std::exp(std::min(y / (2.0 * kIdealityVoltage), 60.0));
        const double reverse = std::exp(std::min(-y / kIdealityVoltage, 60.0));
        const double current = kSaturationCurrent * (forward - reverse);
        const double slope   = kSaturationCurrent * (0.5 * forward + reverse) / kIdealityVoltage;
        const double step = ((input - y) / kSeriesResistance - current) / (-1.0 / kSeriesResistance - slope);
        y -= clamp(step, -0.1, 0.1);
        if (std::fabs(step) < 1.0e-12)
            break;
    }
    return y;
}

// Yeh's fit to a Tube Screamer's transfer curve: a softer knee than tanh.
double pedalClipper(double x)
{
    return x / std::pow(1.0 + std::pow(std::fabs(x), 2.5), 0.4);
}

double hyperbolicTangent(double x) { return std::tanh(x); }

struct ScaledDiode
{
    double scale;
    double operator()(double x) const { return scale * diodeClipper(x); }
};

} // namespace

ShaperCurves::ShaperCurves()
{
    const double diodeRange = 24.0;
    const ScaledDiode unityRail = { 1.0 / diodeClipper(diodeRange) };

    tanh.build(hyperbolicTangent, 16.0, 1025);
    diode.build(unityRail, diodeRange, 2048);
    pedal.build(pedalClipper, 16.0, 2048);
}

} // namespace crypta
