// Parameter smoothing. Two kinds, for two jobs:
//   LinearSmoother  a fixed-time glide, for gains and mixes at base rate
//   BlockRamp       a straight line across one block, for the many controls inside the
//                   oversampled drive engine
#pragma once

#include "Common.hpp"

namespace crypta {

class LinearSmoother
{
public:
    void prepare(double sampleRate, double seconds) { fRampLength = std::max(1, (int)(sampleRate * seconds)); }

    void setTarget(float target)
    {
        if (target == fTarget)
            return;
        fTarget = target;
        fRemaining = fRampLength;
        fStep = (fTarget - fCurrent) / (float)fRemaining;
    }

    void  snap()            { fCurrent = fTarget; fRemaining = 0; }
    void  snapTo(float v)   { fTarget = v; snap(); }
    bool  isMoving() const  { return fRemaining > 0; }
    float target() const    { return fTarget; }
    float current() const   { return fCurrent; }

    float next()
    {
        if (fRemaining == 0)
            return fTarget;
        // Land exactly on the target instead of accumulating rounding error.
        fCurrent = --fRemaining == 0 ? fTarget : fCurrent + fStep;
        return fCurrent;
    }

    void applyGain(float* x, int n)
    {
        if (!isMoving() && fTarget == 1.0f)
            return;
        for (int i = 0; i < n; ++i)
            x[i] *= next();
    }

private:
    float fCurrent = 0.0f, fTarget = 0.0f, fStep = 0.0f;
    int fRampLength = 1, fRemaining = 0;
};

class BlockRamp
{
public:
    void setTarget(double target) { fTarget = target; }
    void snap()                   { fValue = fTarget; fStep = 0.0; }
    void begin(int samples)       { fStep = (fTarget - fValue) / samples; }
    void end()                    { snap(); }
    double next()                 { return fValue += fStep; }

private:
    double fValue = 0.0, fTarget = 0.0, fStep = 0.0;
};

} // namespace crypta
