// Gnsu20 engine files: the game's group decoder (0x466590), an encoder for it, and the install-time converter.

#include "gin.h"
#include "../car_sound_tuner.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ug2 { namespace carsound { namespace gin {

namespace
{

// The game's coefficients (0x7ED92C, 0x7ED93C), as floats of n / 256.
const float Coef1[4] = { 0.0f, 0.9375f, 1.796875f, 1.53125f };
const float Coef2[4] = { 0.0f, 0.0f, -0.8125f, -0.859375f };
const int MaxShift = 12;        // 0x7ED950 holds zero steps for shifts 13..15

uint32_t u32(const uint8_t* p)
{
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

void put32(std::vector<uint8_t>& out, uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        out.push_back(uint8_t(v >> (8 * i)));
}

float step(int nibble, int shift)
{
    const int n = nibble >= 8 ? nibble - 16 : nibble;
    return shift > MaxShift ? 0.0f : float(n * (1 << (MaxShift - shift)));
}

// One decoded sample: 0x466590's order at the game's 24-bit precision.
float next(int coef, float s1, float s2, float stepValue)
{
    const float older = Coef2[coef] * s2 + stepValue, recent = Coef1[coef] * s1;
    return older + recent;
}

// 0x466C60's 16-bit output: rounded to nearest, saturated.
int16_t output(float s)
{
    const double r = std::nearbyint(double(s));
    return int16_t(r > 32767.0 ? 32767 : r < -32768.0 ? -32768 : r);
}

int16_t header(int value)
{
    const int q = int(std::lround(double(value) / 16.0)) * 16;
    return int16_t(std::min(std::max(q, -32768), 32752));
}

uint32_t scaled(uint64_t position, uint32_t from, uint32_t to)
{
    return uint32_t((position * to * 2 + from) / (uint64_t(from) * 2));
}

double besselI0(double x)
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 50; ++k)
    {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < sum * 1e-17)
            break;
    }
    return sum;
}

uint32_t gcd(uint32_t a, uint32_t b)
{
    while (b)
    {
        const uint32_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

// numpy's round(linspace(0, last, count)), half to even, deduplicated.
std::vector<int> evenly(int last, int count)
{
    std::vector<int> keep;
    for (int j = 0; j < count; ++j)
    {
        const int64_t num = int64_t(j) * last, den = count - 1;
        int64_t q = num / den;
        const int64_t r = num % den;
        if (2 * r > den || (2 * r == den && (q & 1)))
            ++q;
        if (keep.empty() || keep.back() != int(q))
            keep.push_back(int(q));
    }
    return keep;
}

}

bool parseHeader(const uint8_t* data, size_t size, Gin* out, std::string* error)
{
    if (size < HeaderBytes || memcmp(data, "Gnsu2", 5) != 0)
    {
        *error = "not a Gnsu20 file";
        return false;
    }
    Gin g;
    memcpy(&g.minRpm, data + 8, 4);
    memcpy(&g.maxRpm, data + 12, 4);
    const uint32_t na = u32(data + 0x10), n = u32(data + 0x14), ns = u32(data + 0x18);
    g.rate = u32(data + 0x1c);
    g.fileBytes = size;
    if (na < 1 || n < 1 || na > 4096 || n > 65536 || ns < 2 || ns > 0x1000000 || g.rate < 1000 || g.rate > 192000)
    {
        *error = "header values out of range";
        return false;
    }
    const size_t tables = HeaderBytes + 4 * (size_t(na) + 1) + 4 * (size_t(n) + 1);
    if (tables > size)
    {
        *error = "tables past the file's end";
        return false;
    }
    for (uint32_t k = 0; k <= na; ++k)
        g.rpm.push_back(u32(data + HeaderBytes + 4 * k));
    for (uint32_t k = 0; k <= n; ++k)
        g.grains.push_back(u32(data + HeaderBytes + 4 * (na + 1) + 4 * k));
    for (uint32_t k = 0; k <= na; ++k)
        if (g.rpm[k] >= ns)
        {
            *error = "an RPM table position is past the samples";
            return false;
        }
    for (uint32_t k = 0; k < n; ++k)
        if (g.grains[k] >= g.grains[k + 1])
        {
            *error = "the grain table is not ascending";
            return false;
        }
    if (g.grains[n] >= ns)
    {
        *error = "the grain table ends past the samples";
        return false;
    }
    g.sampleCount = ns;
    *out = g;
    return true;
}

bool parse(const uint8_t* data, size_t size, Gin* out, std::string* error)
{
    if (!parseHeader(data, size, out, error))
        return false;
    const size_t start = HeaderBytes + 4 * out->rpm.size() + 4 * out->grains.size();
    out->samples = decode(data + start, size - start, out->sampleCount);
    return true;
}

std::vector<int16_t> decode(const uint8_t* groups, size_t bytes, size_t samples)
{
    std::vector<int16_t> out;
    out.reserve(samples + GroupSamples);
    for (size_t g = 0; out.size() < samples; ++g)
    {
        uint8_t b[GroupBytes] = {};
        if (g * GroupBytes < bytes)
            memcpy(b, groups + g * GroupBytes, std::min<size_t>(GroupBytes, bytes - g * GroupBytes));
        const int coef = b[0] & 0xf, shift = b[2] & 0xf;
        float s2 = float(int16_t(uint16_t((b[0] & 0xf0) | b[1] << 8)));
        float s1 = float(int16_t(uint16_t((b[2] & 0xf0) | b[3] << 8)));
        out.push_back(output(s2));
        out.push_back(output(s1));
        for (int i = 4; i < GroupBytes; ++i)
            for (int nibble : { b[i] >> 4, b[i] & 0xf })
            {
                const float s = coef < 4 ? next(coef, s1, s2, step(nibble, shift)) : step(nibble, shift);
                out.push_back(output(s));
                s2 = s1;
                s1 = s;
            }
    }
    out.resize(samples);
    return out;
}

std::vector<uint8_t> encode(const std::vector<int16_t>& samples)
{
    const size_t groups = (samples.size() + GroupSamples - 1) / GroupSamples;
    std::vector<uint8_t> out;
    out.reserve(groups * GroupBytes);
    for (size_t g = 0; g < groups; ++g)
    {
        int target[GroupSamples] = {};
        for (int i = 0; i < GroupSamples && g * GroupSamples + i < samples.size(); ++i)
            target[i] = samples[g * GroupSamples + i];
        const int16_t h2 = header(target[0]), h1 = header(target[1]);
        double best = -1;
        int bestCoef = 0, bestShift = 0;
        uint8_t bestNibbles[GroupSamples - 2] = {};
        for (int coef = 0; coef < 4; ++coef)
            for (int shift = 0; shift <= MaxShift; ++shift)
            {
                float s1 = h1, s2 = h2;
                double error = 0;
                uint8_t nibbles[GroupSamples - 2];
                const double scale = double(1 << shift) / 4096.0;
                for (int i = 2; i < GroupSamples && (best < 0 || error < best); ++i)
                {
                    const double predicted = double(Coef2[coef]) * s2 + double(Coef1[coef]) * s1;
                    const int n = int(std::max(-8.0, std::min(7.0, std::nearbyint((target[i] - predicted) * scale))));
                    nibbles[i - 2] = uint8_t(n & 0xf);
                    const float s = next(coef, s1, s2, step(n & 0xf, shift));
                    const double d = double(output(s)) - target[i];
                    error += d * d;
                    s2 = s1;
                    s1 = s;
                }
                if (best < 0 || error < best)
                {
                    best = error;
                    bestCoef = coef;
                    bestShift = shift;
                    memcpy(bestNibbles, nibbles, sizeof(nibbles));
                }
            }
        out.push_back(uint8_t((uint16_t(h2) & 0xf0) | bestCoef));
        out.push_back(uint8_t(uint16_t(h2) >> 8));
        out.push_back(uint8_t((uint16_t(h1) & 0xf0) | bestShift));
        out.push_back(uint8_t(uint16_t(h1) >> 8));
        for (int i = 0; i < GroupSamples - 2; i += 2)
            out.push_back(uint8_t(bestNibbles[i] << 4 | bestNibbles[i + 1]));
    }
    return out;
}

std::vector<uint8_t> build(const Gin& gin)
{
    std::vector<uint8_t> out(HeaderBytes, 0);
    memcpy(out.data(), "Gnsu20\0\0", 8);
    memcpy(out.data() + 8, &gin.minRpm, 4);
    memcpy(out.data() + 12, &gin.maxRpm, 4);
    out.resize(0x10);
    put32(out, uint32_t(gin.rpm.size() - 1));
    put32(out, uint32_t(gin.grains.size() - 1));
    put32(out, uint32_t(gin.samples.size()));
    put32(out, gin.rate);
    for (uint32_t v : gin.rpm)
        put32(out, v);
    for (uint32_t v : gin.grains)
        put32(out, v);
    const std::vector<uint8_t> audio = encode(gin.samples);
    out.insert(out.end(), audio.begin(), audio.end());
    return out;
}

std::vector<int16_t> resample(const std::vector<int16_t>& in, uint32_t from, uint32_t to, size_t outCount)
{
    if (from == to)
    {
        std::vector<int16_t> out(in.begin(), in.begin() + std::min(in.size(), outCount));
        out.resize(outCount);
        return out;
    }
    const uint32_t g = gcd(from, to), up = to / g, down = from / g;
    const double cutoff = 0.5 * std::min(1.0, double(to) / from) * 0.95;    // cycles per input sample
    const int half = int(std::ceil(16.0 / (2.0 * cutoff)));                  // 16 zero crossings each side
    const double beta = 8.0, norm = besselI0(beta);
    auto kernel = [&](double t) {
        const double x = t / (half + 1);
        if (x <= -1.0 || x >= 1.0)
            return 0.0;
        const double a = 2.0 * M_PI * cutoff * t;
        const double sinc = std::fabs(a) < 1e-12 ? 1.0 : std::sin(a) / a;
        return 2.0 * cutoff * sinc * besselI0(beta * std::sqrt(1.0 - x * x)) / norm;
    };
    const bool table = up <= 4096;
    std::vector<double> taps(table ? size_t(up) * (2 * half + 1) : 0);
    if (table)
        for (uint32_t p = 0; p < up; ++p)
        {
            double sum = 0;
            const double frac = double(p) / up;
            for (int j = -half; j <= half; ++j)
                sum += taps[p * (2 * half + 1) + (j + half)] = kernel(j - frac);
            for (int j = 0; j < 2 * half + 1; ++j)
                taps[p * (2 * half + 1) + j] /= sum;
        }
    std::vector<int16_t> out(outCount);
    for (size_t n = 0; n < outCount; ++n)
    {
        const uint64_t pos = uint64_t(n) * down;
        const int64_t base = int64_t(pos / up);
        const uint32_t phase = uint32_t(pos % up);
        double acc = 0, sum = 0;
        for (int j = -half; j <= half; ++j)
        {
            const int64_t k = base + j;
            const double w = table ? taps[phase * (2 * half + 1) + (j + half)] : kernel(j - double(phase) / up);
            sum += w;
            if (k >= 0 && k < int64_t(in.size()))
                acc += w * in[size_t(k)];
        }
        if (!table)
            acc /= sum;
        const double r = std::nearbyint(acc);
        out[n] = int16_t(r > 32767.0 ? 32767 : r < -32768.0 ? -32768 : r);
    }
    return out;
}

bool needsConversion(const Gin& g)
{
    return g.rate > uint32_t(GinMaxRate) || g.grainCount() > GinMaxGrains || g.sampleCount > uint32_t(GinMaxSamples) ||
           g.fileBytes > size_t(GinMaxBytes);
}

Gin convert(const Gin& in, uint32_t rate, int grainLimit)
{
    Gin g = in;
    if (g.rate > rate)
    {
        const size_t last = in.samples.size() - 1, count = scaled(last, in.rate, rate) + 1;
        g.samples = resample(in.samples, in.rate, rate, count);
        for (uint32_t& p : g.rpm)
            p = std::min<uint32_t>(scaled(p, in.rate, rate), uint32_t(count - 1));
        for (size_t k = 0; k < g.grains.size(); ++k)
        {
            uint32_t& b = g.grains[k];
            b = k + 1 == g.grains.size() ? uint32_t(count - 1) : scaled(b, in.rate, rate);
            if (k && b <= g.grains[k - 1])
                b = g.grains[k - 1] + 1;
        }
        g.rate = rate;
    }
    const int n = g.grainCount();
    if (grainLimit >= 2 && n > grainLimit)
    {
        const std::vector<int> keep = evenly(n - 1, grainLimit);
        const std::vector<uint32_t>& b = g.grains;
        std::vector<int16_t> samples(g.samples.begin(), g.samples.begin() + b[0]);
        std::vector<uint32_t> nb(1, b[0]);
        for (int k : keep)
        {
            samples.insert(samples.end(), g.samples.begin() + b[k], g.samples.begin() + b[k + 1]);
            nb.push_back(uint32_t(samples.size()));
        }
        samples.push_back(g.samples[b[n]]);
        std::vector<uint32_t> rpm;
        for (uint32_t p : g.rpm)
        {
            const int grain = std::min(std::max(int(std::upper_bound(b.begin(), b.end(), p) - b.begin()) - 1, 0), n - 1);
            const double t = double(int64_t(p) - b[grain]) / std::max<uint32_t>(1, b[grain + 1] - b[grain]);
            size_t nearest = 0;
            for (size_t i = 1; i < keep.size(); ++i)
                if (std::abs(keep[i] - grain) < std::abs(keep[nearest] - grain))
                    nearest = i;
            rpm.push_back(uint32_t(std::nearbyint(nb[nearest] + t * (nb[nearest + 1] - nb[nearest]))));
        }
        g.samples.swap(samples);
        g.grains.swap(nb);
        g.rpm.swap(rpm);
    }
    g.sampleCount = uint32_t(g.samples.size());
    g.fileBytes = HeaderBytes + 4 * (g.rpm.size() + g.grains.size()) +
                  (g.samples.size() + GroupSamples - 1) / GroupSamples * GroupBytes;
    return g;
}

bool convertFile(const std::vector<uint8_t>& in, std::vector<uint8_t>* out, Report* report, std::string* why)
{
    Gin g;
    why->clear();
    if (!parse(in.data(), in.size(), &g, why) || !needsConversion(g))
        return false;
    const Gin c = convert(g, GinRate, GinGrainLimit);
    *out = build(c);
    if (report)
    {
        report->rateBefore = g.rate;
        report->rateAfter = c.rate;
        report->grainsBefore = g.grainCount();
        report->grainsAfter = c.grainCount();
        report->samplesBefore = g.samples.size();
        report->samplesAfter = c.samples.size();
        report->bytesBefore = in.size();
        report->bytesAfter = out->size();
        report->withinLimits = !needsConversion(c) && c.fileBytes == out->size();
    }
    return true;
}

}}}
