#include "Dynamics.hpp"

namespace crypta {

constexpr float kSilence = 1.0e-30f;        // keeps log2 away from zero

// --------------------------------------------------------------------------------------------
// Gate

void Gate::configure(const GateSettings& s)
{
    fSettings = s;

    fRms.setTimes(0.0f, 50.0f, fSampleRate);
    fEnvelope.setTimes(s.attackMs, s.releaseMs, fSampleRate);

    fSidechain.setHighPass(fSampleRate, s.sidechainHz, kButterworthQ);
    fMeanSquareStep = (float)onePoleStep(5.0, fSampleRate);
    fFastStep = (float)onePoleStep(2.0, fSampleRate);
    fSlowStep = (float)onePoleStep(30.0, fSampleRate);
    fAttackStep = (float)onePoleStep(s.attackMs, fSampleRate);
    fReleaseDb = (float)(s.rangeDb / (s.releaseMs * 0.001 * fSampleRate));
    fHoldLength = (int)(s.holdMs * 0.001 * fSampleRate);
}

void Gate::reset()
{
    fRms.reset();
    fEnvelope.reset();
    fSidechain.reset();
    fState = kClosed;
    fMeanSquare = 0.0f;
    fLevelDb = -120.0f;
    fGainDb = -fSettings.rangeDb;
    fHoldLeft = 0;
}

void Gate::process(float* x, int n)
{
    fReductionDb = 0.0f;
    if (fSettings.enabled)
        fReductionDb = -(fSettings.modern ? processModern(x, n) : processClassic(x, n));
}

float Gate::processClassic(float* x, int n)
{
    const float thresholdLog2 = fSettings.thresholdDb * 0.166096405f;
    const float threshold = fastExp2(thresholdLog2);
    const float slope = fSettings.ratio - 1.0f;
    float lowest = 0.0f;                    // in log2, like the rest here

    for (int i = 0; i < n; ++i) {
        const float level = fEnvelope.process(std::sqrt(fRms.process(x[i] * x[i])));
        if (level <= threshold) {
            const float gain = slope * (fastLog2(level + kSilence) - thresholdLog2);
            x[i] *= fastExp2(gain);
            lowest = std::min(lowest, gain);
        }
    }
    return 6.02059991f * lowest;
}

float Gate::processModern(float* x, int n)
{
    const float openDb = fSettings.thresholdDb;
    const float closeDb = openDb - fSettings.hysteresisDb;
    const float floorDb = -fSettings.rangeDb;
    float lowest = 0.0f;

    for (int i = 0; i < n; ++i) {
        const float detected = (float)fSidechain.process(x[i]);
        fMeanSquare += fMeanSquareStep * (detected * detected - fMeanSquare);

        // Heavy smoothing while the level drifts, light when it jumps: noise can't rattle the
        // gate and pick attacks still get through.
        const float difference = fastPowerToDb(fMeanSquare + kSilence) - fLevelDb;
        fLevelDb += (std::fabs(difference) < 1.5f ? fSlowStep : fFastStep) * difference;

        if (fLevelDb > openDb) {
            fState = kOpen;
        } else if (fState == kOpen && fLevelDb < closeDb) {
            fState = kHolding;
            fHoldLeft = fHoldLength;
        } else if (fState == kHolding && --fHoldLeft <= 0) {
            fState = kReleasing;
        }

        switch (fState) {
        case kOpen:
        case kHolding:   fGainDb -= fAttackStep * fGainDb; break;
        case kReleasing: fGainDb = std::max(floorDb, fGainDb - fReleaseDb); break;
        case kClosed:    fGainDb = floorDb; break;
        }

        x[i] *= fastDbToGain(fGainDb);
        lowest = std::min(lowest, fGainDb);
    }
    return lowest;
}

// --------------------------------------------------------------------------------------------
// Compressor

void Compressor::prepare(double sampleRate)
{
    fSampleRate = sampleRate;
    fMakeup.prepare(sampleRate, 0.02);
    fDry.prepare(sampleRate, 0.05);
    fWet.prepare(sampleRate, 0.05);
}

void Compressor::configure(const CompressorSettings& s)
{
    fSettings = s;
    fSlope = 1.0f / s.ratio - 1.0f;

    fEnvelope.setTimes(s.attackMs, s.releaseMs, fSampleRate);

    fMeanSquareStep = (float)onePoleStep(15.0, fSampleRate);
    fAttackStep = (float)onePoleStep(s.attackMs, fSampleRate);
    fReleaseStep = (float)onePoleStep(s.releaseMs, fSampleRate);
    fLongReleaseStep = (float)onePoleStep(4.0 * s.releaseMs, fSampleRate);
    fFastStep = (float)onePoleStep(20.0, fSampleRate);
    fSlowFallDb = (float)(40.0 / fSampleRate);

    // Auto makeup gives back half of what the compressor takes from a full-scale signal.
    const float autoMakeupDb = s.autoMakeup ? 0.5f * s.thresholdDb * fSlope : 0.0f;
    fMakeup.setTarget(dbToGain(s.makeupDb + autoMakeupDb));
    fWet.setTarget(s.mix);
    fDry.setTarget(1.0f - s.mix);
}

void Compressor::reset()
{
    fEnvelope.reset();
    fMeanSquare = 0.0f;
    fGainDb = 0.0f;
    fFastDb = fSlowDb = -120.0f;
    fMakeup.snap(); fDry.snap(); fWet.snap();
}

float Compressor::peakGainDb(float x)
{
    const float overDb = fastGainToDb(fEnvelope.process(std::fabs(x)) + kSilence) - fSettings.thresholdDb;
    return overDb <= 0.0f ? 0.0f : overDb * fSlope;
}

float Compressor::targetGainDb(float levelDb) const
{
    const float overDb = levelDb - fSettings.thresholdDb;
    const float knee = fSettings.kneeDb;
    if (2.0f * std::fabs(overDb) < knee) {
        const float into = overDb + 0.5f * knee;
        return fSlope * into * into / (2.0f * knee);
    }
    return overDb <= 0.0f ? 0.0f : fSlope * overDb;
}

float Compressor::smoothGainDb(float x)
{
    fMeanSquare += fMeanSquareStep * (x * x - fMeanSquare);
    const float levelDb = fastPowerToDb(fMeanSquare + kSilence);
    const float target = targetGainDb(levelDb);

    // Auto release: a level that has fallen well below its recent peak was a transient and
    // gets the set release; a held note gets one four times longer.
    fFastDb += fFastStep * (levelDb - fFastDb);
    fSlowDb = levelDb > fSlowDb ? levelDb : fSlowDb - fSlowFallDb;
    const bool held = fSettings.autoRelease && fSlowDb - fFastDb <= 4.0f;

    const float step = target < fGainDb ? fAttackStep : (held ? fLongReleaseStep : fReleaseStep);
    fGainDb += step * (target - fGainDb);
    return fGainDb;
}

void Compressor::process(float* x, int n)
{
    float lowest = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float gainDb = fSettings.smooth ? smoothGainDb(x[i]) : peakGainDb(x[i]);
        x[i] *= fWet.next() * fMakeup.next() * fastDbToGain(gainDb) + fDry.next();
        lowest = std::min(lowest, gainDb);
    }
    fReductionDb = -lowest;
}

} // namespace crypta
