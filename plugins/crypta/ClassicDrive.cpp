#include "Drive.hpp"

namespace crypta {

ClassicDrive::ClassicDrive()
{
    fDryDelay.setLength(fHighOversampler.latency());
}

void ClassicDrive::prepare(double sampleRate)
{
    fSampleRate = sampleRate;
    fMidGain.prepare(sampleRate, 0.02);
    fHighGain.prepare(sampleRate, 0.02);
    fDry.prepare(sampleRate, 0.05);
    fWet.prepare(sampleRate, 0.05);
}

void ClassicDrive::configure(const DriveSettings& s)
{
    struct Character { double hz, q, gainDb; };
    static const Character characters[] = {
        { 1000.0, 0.7,  0.0 },   // Gnaw: neutral
        {  500.0, 0.9, -6.0 },   // Wool: mid scoop
        {  900.0, 1.0,  5.0 },   // Razor: mid hump
    };

    if (s.voicing != fSettings.voicing)
        fCharacter.reset();      // the old voicing's state would ring through the new filter
    fSettings = s;

    const Character& c = characters[s.voicing];
    fSplit.setCutoff(fSampleRate, s.splitHz);
    fTight.setHighPass(fSampleRate, s.tightHz, kButterworthQ);
    fCharacter.setPeak(fSampleRate, c.hz, c.q, c.gainDb);
    fTone.setFirstOrderLowPass(fSampleRate, s.toneHz);
    fMidGain.setTarget(s.midGain);
    fHighGain.setTarget(s.highGain);
    fWet.setTarget(s.blend);
    fDry.setTarget(1.0f - s.blend);
}

void ClassicDrive::reset()
{
    fSplit.reset();
    fMidOversampler.reset(); fHighOversampler.reset();
    fTight.reset(); fCharacter.reset(); fTone.reset();
    fDryDelay.reset();
    fMidGain.snap(); fHighGain.snap(); fDry.snap(); fWet.snap();
}

void ClassicDrive::shapeMid(float* x, int n) const
{
    // Two tube-like stages, faded in by the drive so that 0 is exactly clean.
    const float drive = (float)fSettings.midDrive;
    const float gain1 = 1.0f + drive * 7.0f, gain2 = 1.0f + drive * 3.0f;
    for (int i = 0; i < n; ++i)
        x[i] += drive * (fastTanh(gain2 * fastTanh(gain1 * x[i])) - x[i]);
}

void ClassicDrive::shapeHigh(float* x, int n) const
{
    const float drive = (float)fSettings.highDrive;

    if (fSettings.voicing == kGnaw) {               // op-amp hard clip
        const float gain = 1.0f + drive * 39.0f;
        for (int i = 0; i < n; ++i)
            x[i] = clamp(gain * x[i], -1.0f, 1.0f);
    } else if (fSettings.voicing == kWool) {        // two soft stages, the second off-centre
        const float gain1 = 1.0f + drive * 11.0f, gain2 = 1.0f + drive * 5.0f;
        const float bias = 0.15f, rest = fastTanh(gain2 * bias);
        for (int i = 0; i < n; ++i)
            x[i] = fastTanh(gain2 * (fastTanh(gain1 * x[i]) + bias)) - rest;
    } else {                                        // mild overdrive
        const float gain = 1.0f + drive * 7.0f;
        for (int i = 0; i < n; ++i)
            x[i] = fastTanh(gain * x[i]);
    }
}

void ClassicDrive::process(float* x, int n)
{
    fSplit.process(x, fMid, fHigh, n);

    fMidOversampler.up(fMid, fUpsampled, n);
    shapeMid(fUpsampled, n * fMidOversampler.factor());
    fMidOversampler.down(fUpsampled, fMid, n);
    fMidGain.applyGain(fMid, n);

    std::memcpy(fClean, fHigh, n * sizeof(float));
    fDryDelay.process(fClean, n);

    fTight.process(fHigh, n);
    fHighOversampler.up(fHigh, fUpsampled, n);
    shapeHigh(fUpsampled, n * fHighOversampler.factor());
    fHighOversampler.down(fUpsampled, fHigh, n);
    if (fSettings.voicing != kGnaw)                 // Gnaw's character filter is flat
        fCharacter.process(fHigh, n);
    fTone.process(fHigh, n);

    for (int i = 0; i < n; ++i)
        fHigh[i] = fWet.next() * fHigh[i] + fDry.next() * fClean[i];
    fHighGain.applyGain(fHigh, n);

    for (int i = 0; i < n; ++i)
        x[i] = fMid[i] + fHigh[i];
}

} // namespace crypta
