// The mid + high section. Crypta has two complete engines for it:
//
//   ClassicDrive   splits at base rate, then gives each band its own 4x oversampled tanh or
//                  clip stage
//   CircuitDrive   goes up once, splits and shapes both bands up there with ADAA curves
//                  modelled on pedal circuits, and comes down once
//
// Both take the signal above the low split and return mid + high, summed.
#pragma once

#include "Filters.hpp"
#include "Oversampler.hpp"
#include "Shapers.hpp"
#include "Smoothing.hpp"

namespace crypta {

enum Voicing { kGnaw, kWool, kRazor };

struct DriveSettings
{
    double splitHz = 600.0;
    double midDrive = 0.3;       // 0..1
    float  midGain = 1.0f;
    double tightHz = 100.0;
    Voicing voicing = kGnaw;
    double highDrive = 0.5;      // 0..1
    double bias = 0.0;           // 0..1, CircuitDrive only
    double toneHz = 3240.0;
    float  blend = 1.0f;         // 0 clean .. 1 distorted
    float  highGain = 1.0f;
};

class ClassicDrive
{
public:
    ClassicDrive();
    void prepare(double sampleRate);
    void configure(const DriveSettings& settings);
    void reset();                                   // clears audio, jumps to the settings
    void process(float* x, int n);

private:
    void shapeMid(float* x, int n) const;
    void shapeHigh(float* x, int n) const;

    double fSampleRate = 48000.0;
    DriveSettings fSettings;

    BandSplit fSplit;
    Oversampler fMidOversampler, fHighOversampler;
    Biquad fTight, fCharacter, fTone;
    LinearSmoother fMidGain, fHighGain, fDry, fWet;
    Delay<64> fDryDelay;                            // keeps the clean blend in time

    float fMid[kMaxBlock], fHigh[kMaxBlock], fClean[kMaxBlock];
    float fUpsampled[kMaxBlock * kMaxOversample];
};

class CircuitDrive
{
public:
    explicit CircuitDrive(const ShaperCurves& curves);
    void prepare(double sampleRate);
    void configure(const DriveSettings& settings);
    void reset();
    void process(float* x, int n);

private:
    template <Voicing V, typename Curve>
    void processHigh(float* x, int n, const Curve& curve);
    void processMid(float* x, int n);

    const ShaperCurves& fCurves;
    double fRate = 192000.0;                        // oversampled
    DriveSettings fSettings;

    Oversampler fOversampler;
    BandSplit fSplit;

    // mid
    Adaa fMidShaper;
    BlockRamp fMidPreGain, fMidDrive, fMidGain;

    // high
    Biquad fTight, fEmphasis, fDeEmphasis, fCharacter;
    OnePole fClipHighPass, fDriveLowPass, fDcBlocker, fTone;
    Adaa fHighShaper;
    double fSag = 0.0, fSagAttack = 1.0, fSagRelease = 1.0;
    BlockRamp fHighPreGain, fBias, fDriveLowPassG, fToneG, fBlend, fHighGain;

    float fUpsampled[kMaxBlock * kMaxOversample];
    float fMid[kMaxBlock * kMaxOversample], fHigh[kMaxBlock * kMaxOversample];
};

} // namespace crypta
