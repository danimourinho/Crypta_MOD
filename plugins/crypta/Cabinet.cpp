#include "Cabinet.hpp"
#include "CabinetData.hpp"

#include <memory>

namespace crypta {
namespace {

// Band-limited resampling with a windowed sinc, for responses recorded at another rate.
std::vector<float> resample(const std::vector<float>& x, double step, size_t maxLength)
{
    const double cutoff = std::min(1.0, 1.0 / step);        // below the lower of the two Nyquists
    const double reach = 24.0 / cutoff;
    const int count = (int)x.size();
    std::vector<float> y(std::min(maxLength, (size_t)std::ceil(count / step)));

    for (size_t i = 0; i < y.size(); ++i) {
        const double position = i * step;
        const int first = std::max(0, (int)std::ceil(position - reach));
        const int last = std::min(count - 1, (int)std::floor(position + reach));
        double sum = 0.0;
        for (int k = first; k <= last; ++k) {
            const double t = position - k;
            const double angle = kPi * cutoff * t;
            const double sinc = std::fabs(angle) < 1.0e-9 ? 1.0 : std::sin(angle) / angle;
            sum += x[k] * sinc * (0.5 + 0.5 * std::cos(kPi * t / reach));
        }
        y[i] = (float)(sum * cutoff);
    }
    return y;
}

} // namespace

void Cabinet::Spectrum::addProduct(const Spectrum& a, const Spectrum& b)
{
    for (int k = 0; k < Fft::kBins; ++k) {
        re[k] += a.re[k] * b.re[k] - a.im[k] * b.im[k];
        im[k] += a.re[k] * b.im[k] + a.im[k] * b.re[k];
    }
}

void Cabinet::Response::build(const Impulse& impulse, double sampleRate, Fft& fft)
{
    const size_t limit = kMaxPartitions * kPartition;
    std::vector<float> x = impulse.samples;
    if (impulse.sampleRate != sampleRate)
        x = resample(x, impulse.sampleRate / sampleRate, limit);

    // Fade out what doesn't fit, rather than cutting it off.
    if (impulse.samples.size() * sampleRate / impulse.sampleRate > limit) {
        x.resize(limit);
        const size_t fade = limit / 8;
        for (size_t i = 0; i < fade; ++i)
            x[limit - 1 - i] *= (float)i / fade;
    }

    double energy = 0.0;
    for (float s : x)
        energy += (double)s * s;

    // Many files end in silence, which costs as much to convolve as sound does.
    double tail = 0.0;
    while (!x.empty() && (tail += (double)x.back() * x.back()) < 1.0e-9 * energy)
        x.pop_back();

    // Every cabinet at the same energy, 18 dB down: the original's level, which its presets
    // expect. The rate comes in because a response sampled twice as densely has twice the energy.
    const double gain = energy > 0.0 ? 0.125 / std::sqrt(energy * sampleRate / 48000.0) : 0.0;

    partitions = std::max(1, (int)((x.size() + kPartition - 1) / kPartition));
    for (int p = 0; p < partitions; ++p) {
        float block[2 * kPartition] = {};
        for (int i = 0; i < kPartition; ++i) {
            const size_t at = p * kPartition + i;
            block[i] = at < x.size() ? (float)(gain * x[at]) : 0.0f;
        }
        fft.forward(block, spectra[p].re, spectra[p].im);
    }
}

Cabinet::Cabinet() : fNext(nullptr), fRetired(nullptr), fCurrent(&fBuiltIn[0]) { clear(); }

Cabinet::~Cabinet()
{
    delete fNext.load();
    delete fRetired.load();
    delete fCustom;
}

void Cabinet::prepare(double sampleRate)
{
    fEnable.prepare(sampleRate, 0.02);
    fDry.prepare(sampleRate, 0.05);
    fWet.prepare(sampleRate, 0.05);
    fDuck.prepare(sampleRate, 0.005);
    fDuck.snapTo(1.0f);

    Impulse impulse;
    impulse.sampleRate = kCabinetRate;
    for (int m = 0; m < kBuiltIn; ++m) {
        impulse.samples.assign(kCabinetSamples[m], kCabinetSamples[m] + kCabinetLength);
        fBuiltIn[m].build(impulse, sampleRate, fFft);
    }
    clear();
}

void Cabinet::setCustom(const Impulse& impulse, double sampleRate)
{
    delete fRetired.exchange(nullptr);
    std::unique_ptr<Fft> fft(new Fft);                      // fFft is the audio thread's
    std::unique_ptr<Response> response(new Response);
    response->build(impulse, sampleRate, *fft);
    delete fNext.exchange(response.release());              // one that was never picked up
    delete fRetired.exchange(nullptr);                      // in case that one was, just now
}

// Audio thread. A new file can wait here for a moment, until the last one has been freed.
bool Cabinet::isFileWaiting() const { return fNext.load() != nullptr && fRetired.load() == nullptr; }

void Cabinet::takeFile()
{
    if (!isFileWaiting())
        return;
    fRetired.store(fCustom);
    fCustom = fNext.exchange(nullptr);
}

const Cabinet::Response* Cabinet::wanted() const
{
    return fWantedModel == kCustom ? fCustom : &fBuiltIn[fWantedModel];
}

void Cabinet::configure(bool enabled, int model, float mix)
{
    fWantOn = enabled;
    fWet.setTarget(mix);
    fDry.setTarget(1.0f - mix);
    fWantedModel = clamp(model, 0, (int)kCustom);
}

void Cabinet::reset()
{
    clear();
    takeFile();
    fCurrent = wanted();
    fEnable.snapTo(fWantOn && fCurrent != nullptr ? 1.0f : 0.0f);
    fDry.snap(); fWet.snap();
    fDuck.snapTo(1.0f);
}

void Cabinet::clear()
{
    for (Spectrum& s : fHistory)
        s.clear();
    std::memset(fInput, 0, sizeof(fInput));
    std::memset(fOverlap, 0, sizeof(fOverlap));
    fPastValid = false;
    fPosition = 0;
    fSettling = 0;
    fRunning = false;
}

void Cabinet::convolve(const float* in, float* out, int n)
{
    for (int done = 0; done < n;) {
        const int count = std::min(n - done, kPartition - fPosition);
        std::memcpy(fInput + fPosition, in + done, count * sizeof(float));

        Spectrum& newest = fHistory[fNewest];
        fFft.forward(fInput, newest.re, newest.im);

        if (!fPastValid) {
            fPast.clear();
            for (int p = 1; p < fCurrent->partitions; ++p)
                fPast.addProduct(fHistory[(fNewest + p) % kMaxPartitions], fCurrent->spectra[p]);
            fPastValid = true;
        }

        Spectrum sum = fPast;
        sum.addProduct(newest, fCurrent->spectra[0]);
        fFft.inverse(sum.re, sum.im, fOutput);

        for (int i = 0; i < count; ++i)
            out[done + i] = fOutput[fPosition + i] + fOverlap[fPosition + i];

        done += count;
        fPosition += count;
        if (fPosition == kPartition) {
            std::memcpy(fOverlap, fOutput + kPartition, sizeof(fOverlap));
            std::memset(fInput, 0, sizeof(fInput));
            fNewest = (fNewest + kMaxPartitions - 1) % kMaxPartitions;
            fPosition = 0;
            fPastValid = false;
        }
    }
}

void Cabinet::process(float* x, int n)
{
    const bool silent = !fEnable.isMoving() && fEnable.target() == 0.0f;

    // Change cabinets, or the file behind the current one, in a short dip rather than with a jump.
    const bool custom = fWantedModel == kCustom;
    const bool change = wanted() != fCurrent || (custom && isFileWaiting());
    if (!change && !custom)
        takeFile();                             // not in use, so nobody will hear it
    fSettling = std::max(0, fSettling - n);
    fDuck.setTarget((change || fSettling > 0) && !silent ? 0.0f : 1.0f);
    if (change && (silent || !fDuck.isMoving())) {
        takeFile();
        fCurrent = wanted();
        fPastValid = false;
        if (!silent)
            fSettling = 2 * kPartition;         // fOverlap still holds the old cabinet's sound
    }

    // Custom with nothing loaded passes the sound through, as the original's empty slot does.
    fEnable.setTarget(fWantOn && fCurrent != nullptr ? 1.0f : 0.0f);
    if (silent && fEnable.target() == 0.0f) {
        if (fRunning)
            clear();                            // so that switching on doesn't play an old tail
        return;
    }
    fRunning = true;

    if (fCurrent != nullptr)
        convolve(x, fConvolved, n);
    else
        std::memset(fConvolved, 0, n * sizeof(float));

    for (int i = 0; i < n; ++i) {
        const float cabinet = fDuck.next() * fWet.next() * fConvolved[i] + fDry.next() * x[i];
        x[i] += fEnable.next() * (cabinet - x[i]);
    }
}

} // namespace crypta
