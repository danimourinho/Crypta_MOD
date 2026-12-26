// Shared constants and small maths helpers.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace crypta {

constexpr int    kMaxBlock    = 128;   // every stage works on chunks of at most this many samples
constexpr int    kMaxOversample = 4;
constexpr double kPi          = 3.14159265358979323846;
constexpr double kButterworthQ = 0.70710678118654752;

template <typename T>
inline T clamp(T x, T lo, T hi) { return x < lo ? lo : (x > hi ? hi : x); }

inline float  dbToGain(float db)  { return std::pow(10.0f, db * 0.05f); }

// 0..1 -> lo..hi with equal travel per octave.
inline double logMap(double position, double lo, double hi) { return lo * std::pow(hi / lo, position); }

// Fraction of the remaining distance a one-pole covers per sample.
inline double onePoleStep(double milliseconds, double sampleRate)
{
    return 1.0 - std::exp(-1.0 / (std::max(1.0e-4, milliseconds) * 0.001 * sampleRate));
}

// Bit tests, because -ffast-math lets the compiler assume isfinite() is always true.
inline bool isFinite(float x)
{
    uint32_t bits;
    std::memcpy(&bits, &x, sizeof(bits));
    return (bits & 0x7f800000u) != 0x7f800000u;
}

// The two approximations below run per sample in the detectors, where libm's log and
// pow would dominate the cost on the Duo. Both stay within 0.001 dB of the real thing.

inline float fastLog2(float x)
{
    union { float f; uint32_t i; } v = { x };
    const float exponent = (float)((int)(v.i >> 23) - 127);
    v.i = (v.i & 0x007fffffu) | 0x3f800000u;
    // atanh series around sqrt(2): log2(m) = 0.5 + 2/ln2 * atanh((m - sqrt2) / (m + sqrt2))
    const float t  = (v.f - 1.41421356f) / (v.f + 1.41421356f);
    const float t2 = t * t;
    return exponent + 0.5f + t * (2.88539008f + t2 * (0.96179669f + t2 * (0.57707802f + t2 * 0.41219859f)));
}

inline float fastExp2(float x)
{
    x = clamp(x, -126.0f, 126.0f);
    const float whole = std::floor(x);
    const float f = x - whole;
    union { uint32_t i; float f; } scale = { (uint32_t)((int)whole + 127) << 23 };
    return scale.f * (1.0f + f * (0.693147182f + f * (0.240226462f + f * (0.0555032721f
                    + f * (0.00966873671f + f * (0.00124072354f + f * 0.000213624418f))))));
}

inline float fastGainToDb(float gain)      { return 6.02059991f * fastLog2(gain); }
inline float fastPowerToDb(float power)    { return 3.01029996f * fastLog2(power); }
inline float fastDbToGain(float db)        { return fastExp2(db * 0.166096405f); }

// Within 1e-4 of tanh everywhere (Lambert's continued fraction, clamped where it reaches 1).
inline float fastTanh(float x)
{
    x = clamp(x, -4.97f, 4.97f);
    const float x2 = x * x;
    return x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)))
             / (135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f)));
}

inline float peakOf(const float* x, int n)
{
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
        peak = std::max(peak, std::fabs(x[i]));
    return peak;
}

} // namespace crypta
