// The whole signal path, free of any plugin framework.
//
//   in -> trim -> gate -> low split -+-> low:  compressor -> growl -> level -> align -> delay -+
//                                    +-> rest: drive engine (mid + high) -> cabinet ----------+
//      -> 4-band EQ -> safety clip -> trim -> bypass crossfade -> out
#pragma once

#include "Cabinet.hpp"
#include "Drive.hpp"
#include "Dynamics.hpp"
#include "LowGrowl.hpp"
#include "OutputClipper.hpp"
#include "Parameters.hpp"

namespace crypta {

class Crypta
{
public:
    Crypta();

    void prepare(double sampleRate);                    // allocation-free, but slow
    void configure(const float* parameters);            // indexed by ParameterId
    void reset();                                       // clears all audio, jumps to the settings
    void process(const float* in, float* out, int n);   // n <= kMaxBlock

    // What the meters show, for the last block.
    float inputPeak() const        { return fInputPeak; }
    float outputPeak() const       { return fOutputPeak; }
    float gateReductionDb() const  { return fGate.reductionDb(); }
    float compReductionDb() const  { return fCompressor.reductionDb(); }

    // The impulse response behind the Custom IR cabinet. For any one thread but the audio thread.
    void setCustomCabinet(const Impulse& impulse) { fCabinet.setCustom(impulse, fSampleRate); }

private:
    void processChain(float* x, int n);
    void processDrive(float* x, int n);

    double fSampleRate = 48000.0;
    ShaperCurves fCurves;

    LinearSmoother fInputGain, fLowGain, fOutputGain;
    Gate fGate;
    BandSplit fLowSplit;

    Compressor fCompressor;
    LowGrowl fGrowl;
    PhaseAlign fLowAlign;
    Delay<64> fLowDelay;

    bool fUseCircuit = true, fWantCircuit = true;
    int fEngineChange = 0;                              // samples left of an engine change
    CircuitDrive fCircuit;
    ClassicDrive fClassic;
    Delay<64> fCircuitDelay;                            // evens out the engines' latency
    Cabinet fCabinet;

    Biquad fEq[4];
    LinearSmoother fEqAmount;
    OutputClipper fClipper;

    LinearSmoother fActive;                             // 0 bypassed .. 1 on
    Delay<64> fDryDelay;

    float fInputPeak = 0.0f, fOutputPeak = 0.0f;
    float fLow[kMaxBlock], fRest[kMaxBlock], fOther[kMaxBlock], fDry[kMaxBlock];
};

} // namespace crypta
