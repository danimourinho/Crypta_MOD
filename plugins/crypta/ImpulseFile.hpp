// Reads an impulse response from a WAV or AIFF file.
#pragma once

#include <vector>

namespace crypta {

struct Impulse
{
    std::vector<float> samples;     // the first channel
    double sampleRate = 48000.0;
};

// False if the file is missing, damaged, silent or in a format we don't read. Allocates and
// touches the disk, so never call it from the audio thread.
bool readImpulseFile(const char* path, Impulse& impulse);

} // namespace crypta
