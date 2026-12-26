// Gate and low-band compressor. Each has the two modes of the original plugin.
#pragma once

#include "Common.hpp"
#include "Filters.hpp"
#include "Smoothing.hpp"

namespace crypta {

// Peak follower with separate rise and fall times.
class Envelope
{
public:
    static float coefficient(float milliseconds, double sampleRate)
    {
        return milliseconds < 1.0e-3f ? 0.0f : (float)std::exp(-2000.0 * kPi / (sampleRate * milliseconds));
    }

    void  setTimes(float attackMs, float releaseMs, double sampleRate)
    {
        fAttack = coefficient(attackMs, sampleRate);
        fRelease = coefficient(releaseMs, sampleRate);
    }
    void  reset() { fLevel = 0.0f; }
    float process(float x) { return fLevel = x + (x > fLevel ? fAttack : fRelease) * (fLevel - x); }

private:
    float fAttack = 0.0f, fRelease = 0.0f, fLevel = 0.0f;
};

struct GateSettings
{
    bool  enabled = false;
    bool  modern = true;
    float thresholdDb = -60.0f;
    float attackMs = 1.0f, releaseMs = 100.0f;
    float ratio = 10.0f;                                    // classic only
    float hysteresisDb = 4.0f, holdMs = 20.0f, rangeDb = 60.0f;   // modern only
    float sidechainHz = 80.0f;                              // modern only
};

// Classic is a downward expander. Modern is a real gate: it opens at the threshold, closes a
// few dB below it, holds between fast notes, and falls in a straight line in dB.
class Gate
{
public:
    void prepare(double sampleRate) { fSampleRate = sampleRate; }
    void configure(const GateSettings& settings);
    void reset();
    void process(float* x, int n);
    float reductionDb() const { return fReductionDb; }      // the most in the last block

private:
    float processClassic(float* x, int n);                  // both return their lowest gain in dB
    float processModern(float* x, int n);

    double fSampleRate = 48000.0;
    GateSettings fSettings;

    // classic
    Envelope fRms, fEnvelope;

    // modern
    enum State { kClosed, kOpen, kHolding, kReleasing };
    State  fState = kClosed;
    Biquad fSidechain;
    float  fMeanSquare = 0.0f, fLevelDb = -120.0f, fGainDb = 0.0f;
    float  fMeanSquareStep = 0.0f, fFastStep = 0.0f, fSlowStep = 0.0f, fAttackStep = 0.0f, fReleaseDb = 0.0f;
    int    fHoldLength = 0, fHoldLeft = 0;

    float  fReductionDb = 0.0f;
};

struct CompressorSettings
{
    bool  smooth = true;                                    // RMS detector, or the classic peak one
    float thresholdDb = -18.0f, ratio = 2.0f;
    float attackMs = 3.0f, releaseMs = 6.0f;
    float kneeDb = 6.0f;                                    // smooth only
    bool  autoRelease = true;                               // smooth only
    bool  autoMakeup = false;
    float makeupDb = 0.0f;
    float mix = 1.0f;                                       // 0 dry .. 1 compressed
};

// Low-band parallel compressor. The smooth detector averages over a full bass cycle, so the
// gain doesn't ripple at twice the note's pitch as a fast peak detector's does.
class Compressor
{
public:
    void prepare(double sampleRate);
    void configure(const CompressorSettings& settings);
    void reset();
    void process(float* x, int n);
    float reductionDb() const { return fReductionDb; }      // the most in the last block

private:
    float peakGainDb(float x);
    float smoothGainDb(float x);
    float targetGainDb(float levelDb) const;

    double fSampleRate = 48000.0;
    CompressorSettings fSettings;
    float fSlope = 0.0f;                                    // dB of gain per dB over the threshold

    // peak detector
    Envelope fEnvelope;

    // smooth detector
    float fMeanSquare = 0.0f, fGainDb = 0.0f, fFastDb = -120.0f, fSlowDb = -120.0f;
    float fMeanSquareStep = 0.0f, fAttackStep = 0.0f, fReleaseStep = 0.0f, fLongReleaseStep = 0.0f;
    float fFastStep = 0.0f, fSlowFallDb = 0.0f;

    LinearSmoother fMakeup, fDry, fWet;
    float fReductionDb = 0.0f;
};

} // namespace crypta
