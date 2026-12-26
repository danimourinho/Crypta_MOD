// A needle's worth of ballistics: values in dB go in, a slow reading comes out.
#pragma once

#include "Common.hpp"

namespace crypta {

class LevelMeter
{
public:
    LevelMeter(float minimum, float maximum) : fMinimum(minimum), fMaximum(maximum) { reset(); }

    void prepare(double sampleRate)
    {
        fInterval = std::max(1, (int)(sampleRate / 30.0));
        fStep = 1.0f - std::exp(-1.0f / (30.0f * 0.25f));       // 250 ms
    }

    void reset() { fReading = fShown = fHighest = fMinimum; fCount = 0; }

    // The highest value of each 1/30 s counts.
    void feed(float db, int n)
    {
        fHighest = std::max(fHighest, db);
        fCount += n;
        if (fCount < fInterval)
            return;
        fCount = 0;
        fReading += fStep * (std::min(fHighest, fMaximum) - fReading);
        fHighest = fMinimum;
        // Every change travels to the browser, so steps the eye can't see aren't worth sending.
        fShown = std::floor(4.0f * fReading + 0.5f) * 0.25f;
    }

    float reading() const { return fShown; }

private:
    float fMinimum, fMaximum;
    int   fInterval = 1600, fCount = 0;
    float fStep = 0.1f, fHighest, fReading, fShown;
};

} // namespace crypta
