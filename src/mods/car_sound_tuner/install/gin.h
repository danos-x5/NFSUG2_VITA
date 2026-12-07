#ifndef MODS_CAR_SOUND_TUNER_GIN_H_
#define MODS_CAR_SOUND_TUNER_GIN_H_

// Engine ginsu files (Gnsu20): decoded as the game's 0x466590 does, re-encoded, and converted at install time to fit
// the stock files' limits (docs/car-sound-tuner.md).

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ug2 { namespace carsound { namespace gin {

const size_t HeaderBytes = 0x20;
const int GroupSamples = 32;
const int GroupBytes = 19;

// One file: the RPM table holds sample positions at evenly spaced RPMs, the grain table one engine cycle per grain.
struct Gin
{
    float minRpm = 0, maxRpm = 0;
    uint32_t rate = 0;
    std::vector<uint32_t> rpm;      // na + 1 entries
    std::vector<uint32_t> grains;   // n + 1 entries, grains[n] = samples - 1
    std::vector<int16_t> samples;
    uint32_t sampleCount = 0;       // the header's
    size_t fileBytes = 0;
    int grainCount() const { return int(grains.size()) - 1; }
};

// Parses header, tables and audio; false: not playable.
bool parse(const uint8_t* data, size_t size, Gin* out, std::string* error);
// Header and tables only (samples left empty).
bool parseHeader(const uint8_t* data, size_t size, Gin* out, std::string* error);
// The groups as the game decodes them (0x466590, 0x466C60).
std::vector<int16_t> decode(const uint8_t* groups, size_t bytes, size_t samples);
// Least-error groups: every coefficient pair and shift 0..12.
std::vector<uint8_t> encode(const std::vector<int16_t>& samples);
std::vector<uint8_t> build(const Gin& gin);

// Windowed-sinc rate conversion (Kaiser window, 16 zero crossings).
std::vector<int16_t> resample(const std::vector<int16_t>& in, uint32_t from, uint32_t to, size_t outCount);

// Above any stock limit (car_sound_tuner.h).
bool needsConversion(const Gin& header);

struct Report
{
    uint32_t rateBefore = 0, rateAfter = 0;
    int grainsBefore = 0, grainsAfter = 0;
    size_t samplesBefore = 0, samplesAfter = 0, bytesBefore = 0, bytesAfter = 0;
    bool withinLimits = false;      // the result is within every stock limit
};
// Resampled down to rate, then cut to evenly spaced grains.
Gin convert(const Gin& in, uint32_t rate, int grainLimit);
// Converts above-limit files; false: keep the file as it is.
bool convertFile(const std::vector<uint8_t>& in, std::vector<uint8_t>* out, Report* report, std::string* why);

}}}

#endif
