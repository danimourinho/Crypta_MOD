#include "Drive.hpp"

namespace crypta {
namespace {

struct VoicingSpec
{
    double maxGain;                       // clipper gain at full drive
    double lowPassHz;                     // where the drive-tracked low-pass lands at full drive
    double characterHz, characterQ, characterDb;
};

const VoicingSpec kVoicings[] = {
    { 40.0, 6000.0, 1000.0, 0.7,  0.0 },  // Gnaw: op-amp hard clip
    { 12.0, 6000.0,  500.0, 0.9, -6.0 },  // Wool: diode fuzz, mid scoop
    {  8.0, 5700.0,  900.0, 1.0,  5.0 },  // Razor: tight overdrive, mid hump
};

constexpr double kMidMaxGain = 32.0;

// Gnaw boosts the highs into its clipper and takes exactly the same out again after it.
constexpr double kEmphasisHz = 1200.0, kEmphasisDb = 6.0;

// Razor keeps the bass out of its clipper: a Tube Screamer's 720 Hz corner, moved down.
constexpr double kRazorHighPassHz = 330.0;

// Wool sags. Loud notes push the diode off centre and it takes ~20 ms to come back, so a
// quiet note right after a loud one is quieter.
constexpr double kSagThreshold = 0.2, kSagDepth = 0.3, kSagAttackMs = 0.5, kSagReleaseMs = 20.0;

constexpr double kMaxBias = 0.15;
constexpr double kDcBlockerHz = 10.0;

// The capacitor across a pedal's drive pot: far above hearing when closed, down to the
// voicing's own corner when open, with an audio-taper pot in between.
double driveLowPassHz(double drive, double openHz)
{
    const double closedHz = 61000.0;
    return closedHz / (1.0 + (closedHz / openHz - 1.0) * drive * drive);
}

} // namespace

CircuitDrive::CircuitDrive(const ShaperCurves& curves) : fCurves(curves) {}

void CircuitDrive::prepare(double sampleRate)
{
    // ADAA does much of the antialiasing, so high session rates need less oversampling.
    fOversampler.setFactor(sampleRate <= 50000.0 ? 4 : (sampleRate <= 100000.0 ? 2 : 1));
    fRate = sampleRate * fOversampler.factor();

    fEmphasis.setHighShelf(fRate, kEmphasisHz, 0.7071, kEmphasisDb);
    fDeEmphasis.setInverseOf(fEmphasis);
    fClipHighPass.g = OnePole::coefficient(fRate, kRazorHighPassHz);
    fDcBlocker.g = OnePole::coefficient(fRate, kDcBlockerHz);
    fSagAttack = onePoleStep(kSagAttackMs, fRate);
    fSagRelease = onePoleStep(kSagReleaseMs, fRate);
}

void CircuitDrive::configure(const DriveSettings& s)
{
    fSettings = s;
    const VoicingSpec& v = kVoicings[s.voicing];

    fSplit.setCutoff(fRate, s.splitHz);
    fMidPreGain.setTarget(1.0 + s.midDrive * (kMidMaxGain - 1.0));
    fMidDrive.setTarget(s.midDrive);
    fMidGain.setTarget(s.midGain);

    fTight.setHighPass(fRate, s.tightHz, 0.7071);
    fCharacter.setPeak(fRate, v.characterHz, v.characterQ, v.characterDb);
    fHighPreGain.setTarget(1.0 + s.highDrive * (v.maxGain - 1.0));
    fBias.setTarget(kMaxBias * s.bias);
    fDriveLowPassG.setTarget(OnePole::coefficient(fRate, driveLowPassHz(s.highDrive, v.lowPassHz)));
    fToneG.setTarget(OnePole::coefficient(fRate, s.toneHz));
    fBlend.setTarget(s.blend);
    fHighGain.setTarget(s.highGain);
}

void CircuitDrive::reset()
{
    fOversampler.reset();
    fSplit.reset();
    fTight.reset(); fEmphasis.reset(); fDeEmphasis.reset(); fCharacter.reset();
    fClipHighPass.reset(); fDriveLowPass.reset(); fDcBlocker.reset(); fTone.reset();
    fSag = 0.0;
    fMidShaper.reset();
    fHighShaper.reset(kMaxBias * fSettings.bias);   // the clipper's resting point

    BlockRamp* const ramps[] = { &fMidPreGain, &fMidDrive, &fMidGain, &fHighPreGain, &fBias,
                                 &fDriveLowPassG, &fToneG, &fBlend, &fHighGain };
    for (BlockRamp* ramp : ramps)
        ramp->snap();
}

void CircuitDrive::processMid(float* x, int n)
{
    fMidShaper.begin(fCurves.tanh);
    fMidPreGain.begin(n); fMidDrive.begin(n); fMidGain.begin(n);

    for (int i = 0; i < n; ++i) {
        const double clean = x[i];
        const double driven = fMidShaper.process(fMidPreGain.next() * clean, fCurves.tanh);
        // Faded in by the drive, so that 0 is exactly clean.
        x[i] = (float)((clean + fMidDrive.next() * (driven - clean)) * fMidGain.next());
    }

    fMidPreGain.end(); fMidDrive.end(); fMidGain.end();
}

// In every voicing the clipper's response to its own offset is subtracted straight away, so
// that Bias and sag change the curve's shape without sending a thump of DC down the chain.
template <Voicing V, typename Curve>
void CircuitDrive::processHigh(float* x, int n, const Curve& curve)
{
    fHighShaper.begin(curve);
    fHighPreGain.begin(n); fBias.begin(n); fDriveLowPassG.begin(n);
    fToneG.begin(n); fBlend.begin(n); fHighGain.begin(n);

    for (int i = 0; i < n; ++i) {
        const double clean = x[i];
        const double gain = fHighPreGain.next();
        const double tight = fTight.process(clean);
        double offset = fBias.next();
        double y;

        if (V == kGnaw) {
            const double clipped = fHighShaper.process(gain * fEmphasis.process(tight) + offset, curve);
            y = fDeEmphasis.process(clipped - curve.value(offset));
        } else if (V == kWool) {
            const double excess = std::max(0.0, std::fabs(tight) - kSagThreshold);
            fSag += (excess > fSag ? fSagAttack : fSagRelease) * (excess - fSag);
            offset -= kSagDepth * fSag;
            y = fHighShaper.process(gain * tight + offset, curve) - curve.value(offset);
        } else {
            // A feedback clipper passes the dry signal at unity and adds the clipped part.
            const double clipped = fHighShaper.process(gain * fClipHighPass.highPass(tight) + offset, curve);
            y = tight + clipped - curve.value(offset);
        }

        fDriveLowPass.g = fDriveLowPassG.next();
        fTone.g = fToneG.next();
        y = fDriveLowPass.lowPass(y);
        y = fDcBlocker.highPass(y);
        if (V != kGnaw)                             // Gnaw's character filter is flat
            y = fCharacter.process(y);
        y = fTone.lowPass(y);

        x[i] = (float)((clean + fBlend.next() * (y - clean)) * fHighGain.next());
    }

    fHighPreGain.end(); fBias.end(); fDriveLowPassG.end();
    fToneG.end(); fBlend.end(); fHighGain.end();
}

void CircuitDrive::process(float* x, int n)
{
    const int m = n * fOversampler.factor();

    fOversampler.up(x, fUpsampled, n);
    fSplit.process(fUpsampled, fMid, fHigh, m);

    processMid(fMid, m);
    switch (fSettings.voicing) {
    case kGnaw:  processHigh<kGnaw>(fHigh, m, HardClip()); break;
    case kWool:  processHigh<kWool>(fHigh, m, fCurves.diode); break;
    case kRazor: processHigh<kRazor>(fHigh, m, fCurves.pedal); break;
    }

    for (int i = 0; i < m; ++i)
        fUpsampled[i] = fMid[i] + fHigh[i];
    fOversampler.down(fUpsampled, x, n);
}

} // namespace crypta
