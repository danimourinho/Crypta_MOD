// The cabinet stage: four modelled bass cabinets or one loaded from a file, convolved with no
// added latency.
#pragma once

#include "Common.hpp"
#include "ImpulseFile.hpp"
#include "RealFft.hpp"
#include "Smoothing.hpp"

#include <atomic>

namespace crypta {

class Cabinet
{
public:
    static constexpr int kCustom = 4;           // the model number that stands for the loaded file

    Cabinet();
    ~Cabinet();
    Cabinet(const Cabinet&) = delete;
    Cabinet& operator=(const Cabinet&) = delete;

    void prepare(double sampleRate);            // computes the built-in cabinets' spectra
    void configure(bool enabled, int model, float mix);
    void reset();
    void process(float* x, int n);

    // Hands a new file to the audio thread, which fades over to it. Allocates: call it from any
    // one other thread. It may run while process() does.
    void setCustom(const Impulse& impulse, double sampleRate);

private:
    // The impulse response is cut into partitions as long as our blocks. Each input block is
    // transformed once and its spectrum meets every partition in turn, so one FFT each way
    // covers the whole response.
    static constexpr int kPartition = 128;
    static constexpr int kMaxPartitions = 64;   // 8192 samples: 171 ms at 48 kHz
    static constexpr int kBuiltIn = 4;

    typedef RealFft<2 * kPartition> Fft;
    struct Spectrum
    {
        float re[Fft::kBins], im[Fft::kBins];
        void clear() { std::memset(this, 0, sizeof(*this)); }
        void addProduct(const Spectrum& a, const Spectrum& b);
    };
    struct Response
    {
        int partitions = 0;
        Spectrum spectra[kMaxPartitions];
        void build(const Impulse& impulse, double sampleRate, Fft& fft);
    };

    void clear();
    bool isFileWaiting() const;
    void takeFile();
    const Response* wanted() const;             // null: custom, but no file loaded
    void convolve(const float* in, float* out, int n);

    Fft fFft;
    Response fBuiltIn[kBuiltIn];

    // A loaded response belongs to exactly one of these three. The loading thread fills fNext and
    // empties fRetired; the audio thread moves fNext to fCustom and the old one to fRetired, so it
    // never has to free memory.
    std::atomic<Response*> fNext, fRetired;
    Response* fCustom = nullptr;

    const Response* fCurrent;
    int fWantedModel = 0;
    bool fWantOn = false;

    Spectrum fHistory[kMaxPartitions];          // input spectra; fNewest is the current block's
    int fNewest = 0;
    Spectrum fPast;                             // what earlier blocks add to this one
    bool fPastValid = false;
    float fInput[2 * kPartition];               // the current block so far, zero-padded
    float fOutput[2 * kPartition];
    float fOverlap[kPartition];
    int fPosition = 0;
    int fSettling = 0;                          // samples to stay silent after a change

    LinearSmoother fEnable, fDry, fWet, fDuck;
    bool fRunning = false;
    float fConvolved[kMaxBlock];
};

} // namespace crypta
