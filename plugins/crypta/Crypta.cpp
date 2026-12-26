#include "Crypta.hpp"

namespace crypta {

// A change of drive engine: the new one first runs unheard while its filters settle, then fades in.
constexpr int kEngineWarmUp = 2048;
constexpr int kEngineFade   = 1024;

// Both drive engines are padded to the later one, so changing engine never shifts the timing.
constexpr int kLatency = 61;

Crypta::Crypta() : fGrowl(fCurves), fCircuit(fCurves), fClipper(fCurves) {}

void Crypta::prepare(double sampleRate)
{
    fSampleRate = sampleRate;

    fInputGain.prepare(sampleRate, 0.02);
    fLowGain.prepare(sampleRate, 0.02);
    fOutputGain.prepare(sampleRate, 0.02);
    fActive.prepare(sampleRate, 0.02);
    fEqAmount.prepare(sampleRate, 0.01);

    fGate.prepare(sampleRate);
    fCompressor.prepare(sampleRate);
    fGrowl.prepare(sampleRate);
    fClassic.prepare(sampleRate);
    fCircuit.prepare(sampleRate);
    fCabinet.prepare(sampleRate);

    fLowDelay.setLength(kLatency);
    fDryDelay.setLength(kLatency);
    const int factor = sampleRate <= 50000.0 ? 4 : (sampleRate <= 100000.0 ? 2 : 1);
    fCircuitDelay.setLength(kLatency - Oversampler::latencyFor(factor));
}

void Crypta::configure(const float* p)
{
    const auto on = [p](ParameterId id) { return p[id] > 0.5f; };
    const auto percent = [p](ParameterId id) { return p[id] * 0.01f; };

    fInputGain.setTarget(dbToGain(p[kInputGain]));
    fOutputGain.setTarget(dbToGain(p[kOutputGain]));
    fActive.setTarget(on(kBypass) ? 0.0f : 1.0f);

    GateSettings gate;
    gate.enabled      = on(kGateEnabled);
    gate.modern       = on(kGateMode);
    gate.thresholdDb  = p[kGateThreshold];
    gate.ratio        = p[kGateRatio];
    gate.attackMs     = p[kGateAttack];
    gate.releaseMs    = p[kGateRelease];
    gate.hysteresisDb = p[kGateHysteresis];
    gate.holdMs       = p[kGateHold];
    gate.sidechainHz  = p[kGateScHpf];
    gate.rangeDb      = p[kGateRange];
    fGate.configure(gate);

    // Never let the two splits meet: the mid band keeps at least a third of an octave.
    const double splitLowHz = p[kSplitLowHz];
    const double splitHighHz = std::max((double)p[kSplitHighHz], splitLowHz * std::pow(2.0, 1.0 / 3.0));
    fLowSplit.setCutoff(fSampleRate, splitLowHz);
    fLowAlign.setCutoff(fSampleRate, splitHighHz);

    CompressorSettings compressor;
    compressor.smooth      = on(kLowCompDetector);
    compressor.thresholdDb = p[kLowCompThreshold];
    compressor.ratio       = p[kLowCompRatio];
    compressor.kneeDb      = p[kLowCompKnee];
    compressor.attackMs    = p[kLowCompAttack];
    compressor.releaseMs   = p[kLowCompRelease];
    compressor.autoRelease = on(kLowCompAutoRelease);
    compressor.autoMakeup  = on(kLowCompAutoMakeup);
    compressor.makeupDb    = p[kLowCompMakeup];
    compressor.mix         = percent(kLowCompMix);
    fCompressor.configure(compressor);

    fGrowl.configure(on(kLowGrowl), percent(kLowGrowlAmount), percent(kLowGrowlTone));
    fLowGain.setTarget(dbToGain(p[kLowLevel]));

    DriveSettings drive;
    drive.splitHz   = splitHighHz;
    drive.midDrive  = percent(kMidDrive);
    drive.midGain   = dbToGain(p[kMidLevel]);
    drive.tightHz   = p[kHighTightHz];
    drive.voicing   = (Voicing)clamp((int)(p[kHighVoicing] + 0.5f), 0, 2);
    drive.highDrive = percent(kHighDrive);
    drive.bias      = percent(kHighBias);
    drive.toneHz    = logMap(percent(kHighTone), 700.0, 15000.0);
    drive.blend     = percent(kHighBlend);
    drive.highGain  = dbToGain(p[kHighLevel]);
    fClassic.configure(drive);
    fCircuit.configure(drive);

    fWantCircuit = on(kDriveEngine);

    fCabinet.configure(on(kIrEnabled), (int)(p[kCabinet] + 0.5f), percent(kIrMix));

    fEqAmount.setTarget(on(kEqEnabled) ? 1.0f : 0.0f);
    fEq[0].setLowShelf(fSampleRate, p[kEqLowShelfFreq], kButterworthQ, p[kEqLowShelfGain]);
    fEq[1].setPeak(fSampleRate, p[kEqPeak1Freq], p[kEqPeak1Q], p[kEqPeak1Gain]);
    fEq[2].setPeak(fSampleRate, p[kEqPeak2Freq], p[kEqPeak2Q], p[kEqPeak2Gain]);
    fEq[3].setHighShelf(fSampleRate, p[kEqHighShelfFreq], kButterworthQ, p[kEqHighShelfGain]);

    fClipper.configure(on(kOutputClip), p[kClipCeiling]);
}

void Crypta::reset()
{
    fInputGain.snap(); fLowGain.snap(); fOutputGain.snap(); fActive.snap(); fEqAmount.snap();
    fGate.reset();
    fLowSplit.reset();
    fCompressor.reset();
    fGrowl.reset();
    fLowAlign.reset();
    fLowDelay.reset();
    fCircuit.reset();
    fClassic.reset();
    fCircuitDelay.reset();
    fUseCircuit = fWantCircuit;
    fEngineChange = 0;
    fCabinet.reset();
    for (Biquad& band : fEq)
        band.reset();
    fClipper.reset();
    fDryDelay.reset();
}

void Crypta::process(const float* in, float* out, int n)
{
    // One NaN would stay in the filters for good.
    for (int i = 0; i < n; ++i)
        fDry[i] = isFinite(in[i]) ? in[i] : 0.0f;
    std::memcpy(out, fDry, n * sizeof(float));

    fInputPeak = peakOf(out, n);
    processChain(out, n);

    // An enormous input can still overflow on the way through.
    for (int i = 0; i < n; ++i) {
        if (!isFinite(out[i])) {
            reset();
            std::memset(out, 0, n * sizeof(float));
            return;
        }
    }
    fOutputPeak = peakOf(out, n);

    // The chain keeps running while bypassed, and the dry signal is as late as the chain, so
    // switching is a clean crossfade both ways.
    fDryDelay.process(fDry, n);
    for (int i = 0; i < n; ++i)
        out[i] = fDry[i] + fActive.next() * (out[i] - fDry[i]);
}

void Crypta::processChain(float* x, int n)
{
    fInputGain.applyGain(x, n);
    fGate.process(x, n);
    fLowSplit.process(x, fLow, fRest, n);

    fCompressor.process(fLow, n);
    fGrowl.process(fLow, n);
    fLowGain.applyGain(fLow, n);
    fLowAlign.process(fLow, n);
    fLowDelay.process(fLow, n);

    processDrive(fRest, n);
    fCabinet.process(fRest, n);

    for (int i = 0; i < n; ++i)
        x[i] = fLow[i] + fRest[i];

    if (fEqAmount.isMoving() || fEqAmount.target() > 0.0f) {
        for (int i = 0; i < n; ++i) {
            double y = x[i];
            for (Biquad& band : fEq)
                y = band.process(y);
            x[i] += fEqAmount.next() * ((float)y - x[i]);
        }
    }

    fClipper.process(x, n);
    fOutputGain.applyGain(x, n);
}

void Crypta::processDrive(float* x, int n)
{
    if (fUseCircuit != fWantCircuit && fEngineChange == 0) {
        fUseCircuit = fWantCircuit;
        fEngineChange = kEngineWarmUp + kEngineFade;
        // The engine coming back still holds audio from when it was last used.
        if (fUseCircuit) {
            fCircuit.reset();
            fCircuitDelay.reset();
        } else {
            fClassic.reset();
        }
    }

    const auto run = [this, n](bool circuit, float* block) {
        if (circuit) {
            fCircuit.process(block, n);
            fCircuitDelay.process(block, n);
        } else {
            fClassic.process(block, n);
        }
    };

    if (fEngineChange == 0) {
        run(fUseCircuit, x);
        return;
    }

    std::memcpy(fOther, x, n * sizeof(float));
    run(fUseCircuit, x);
    run(!fUseCircuit, fOther);
    for (int i = 0; i < n; ++i) {
        const float old = std::min(1.0f, (float)fEngineChange / kEngineFade);
        x[i] += old * (fOther[i] - x[i]);
        fEngineChange = std::max(0, fEngineChange - 1);
    }
}

} // namespace crypta
