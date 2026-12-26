#include "ImpulseFile.hpp"
#include "Common.hpp"

#include <cstdio>

namespace crypta {
namespace {

constexpr long   kMaxFileBytes = 64L * 1024 * 1024;
constexpr double kMaxSeconds = 2.0;         // far more than the cabinet uses

bool readWholeFile(const char* path, std::vector<uint8_t>& bytes)
{
    std::FILE* const file = std::fopen(path, "rb");
    if (file == nullptr)
        return false;
    bool ok = false;
    if (std::fseek(file, 0, SEEK_END) == 0) {
        const long size = std::ftell(file);
        if (size > 12 && size <= kMaxFileBytes && std::fseek(file, 0, SEEK_SET) == 0) {
            bytes.resize((size_t)size);
            ok = std::fread(bytes.data(), 1, bytes.size(), file) == bytes.size();
        }
    }
    std::fclose(file);
    return ok;
}

uint64_t number(const uint8_t* p, int bytes, bool bigEndian)
{
    uint64_t value = 0;
    for (int i = 0; i < bytes; ++i)
        value |= (uint64_t)p[bigEndian ? bytes - 1 - i : i] << (8 * i);
    return value;
}

struct Format
{
    int channels = 0, bits = 0;
    double sampleRate = 0.0;
    bool isFloat = false, bigEndian = false, supported = false;
};

float sampleAt(const uint8_t* p, const Format& format)
{
    const uint64_t raw = number(p, format.bits / 8, format.bigEndian);
    if (format.isFloat && format.bits == 64) {
        double value;
        std::memcpy(&value, &raw, sizeof(value));
        return (float)value;
    }
    const uint32_t word = (uint32_t)raw;
    if (format.isFloat) {
        float value;
        std::memcpy(&value, &word, sizeof(value));
        return value;
    }
    if (format.bits == 8)                   // the one unsigned WAV format
        return ((int)word - 128) / 128.0f;
    return (float)((int32_t)(word << (32 - format.bits)) / 2147483648.0);
}

Format wavFormat(const uint8_t* p, size_t size)
{
    Format format;
    if (size < 16)
        return format;
    int tag = (int)number(p, 2, false);
    if (tag == 0xfffe && size >= 26)        // "extensible": the real tag comes later
        tag = (int)number(p + 24, 2, false);
    format.channels = (int)number(p + 2, 2, false);
    format.sampleRate = (double)number(p + 4, 4, false);
    format.bits = (int)number(p + 14, 2, false);
    format.isFloat = tag == 3;
    format.supported = tag == 1 || tag == 3;
    return format;
}

Format aiffFormat(const uint8_t* p, size_t size, bool compressed)
{
    Format format;
    if (size < 18)
        return format;
    format.bigEndian = true;
    format.channels = (int)number(p, 2, true);
    format.bits = (int)number(p + 6, 2, true);
    // The rate is an 80-bit float: 15 bits of exponent, 64 of mantissa.
    const int exponent = (int)(number(p + 8, 2, true) & 0x7fff) - 16383 - 63;
    format.sampleRate = std::ldexp((double)number(p + 10, 8, true), exponent);
    format.supported = format.bits > 8;
    if (compressed) {
        const uint8_t* const type = p + 18;
        const auto is = [type](const char* name) { return std::memcmp(type, name, 4) == 0; };
        if (size < 22)
            format.supported = false;
        else if (is("sowt"))
            format.bigEndian = false;
        else if (is("fl32") || is("FL32") || is("fl64") || is("FL64"))
            format.isFloat = true;
        else if (!is("NONE"))
            format.supported = false;
    }
    return format;
}

bool isUsable(const Format& f)
{
    const bool bits = f.isFloat ? (f.bits == 32 || f.bits == 64)
                                : (f.bits == 8 || f.bits == 16 || f.bits == 24 || f.bits == 32);
    return f.supported && bits && f.channels > 0 && f.sampleRate >= 8000.0 && f.sampleRate <= 384000.0;
}

} // namespace

bool readImpulseFile(const char* path, Impulse& impulse)
{
    std::vector<uint8_t> file;
    if (path == nullptr || path[0] == '\0' || !readWholeFile(path, file))
        return false;

    const auto tagAt = [&file](size_t at, const char* tag) { return std::memcmp(&file[at], tag, 4) == 0; };
    const bool wav = tagAt(0, "RIFF") && tagAt(8, "WAVE");
    const bool aifc = tagAt(0, "FORM") && tagAt(8, "AIFC");
    const bool aiff = aifc || (tagAt(0, "FORM") && tagAt(8, "AIFF"));
    if (!wav && !aiff)
        return false;

    Format format;
    const uint8_t* audio = nullptr;
    size_t audioSize = 0;
    for (size_t at = 12; at + 8 <= file.size();) {
        const uint8_t* const body = file.data() + at + 8;
        const size_t claimed = (size_t)number(&file[at + 4], 4, aiff);
        const size_t size = std::min(claimed, file.size() - at - 8);   // some writers get it wrong

        if (wav && tagAt(at, "fmt ")) {
            format = wavFormat(body, size);
        } else if (wav && tagAt(at, "data")) {
            audio = body;
            audioSize = size;
        } else if (aiff && tagAt(at, "COMM")) {
            format = aiffFormat(body, size, aifc);
        } else if (aiff && tagAt(at, "SSND") && size >= 8) {
            const size_t offset = 8 + std::min((size_t)number(body, 4, true), size - 8);
            audio = body + offset;
            audioSize = size - offset;
        }
        at += 8 + size + (size & 1);
    }
    if (audio == nullptr || !isUsable(format))
        return false;

    const size_t frameBytes = (size_t)format.channels * (format.bits / 8);
    const size_t frames = std::min(audioSize / frameBytes, (size_t)(kMaxSeconds * format.sampleRate));
    impulse.sampleRate = format.sampleRate;
    impulse.samples.resize(frames);
    float peak = 0.0f;
    for (size_t i = 0; i < frames; ++i) {
        const float x = sampleAt(audio + i * frameBytes, format);
        if (!isFinite(x))
            return false;
        impulse.samples[i] = x;
        peak = std::max(peak, std::fabs(x));
    }
    return peak > 1.0e-6f;
}

} // namespace crypta
