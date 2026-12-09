#ifndef LIB_OUTPUTGATE_H_
#define LIB_OUTPUTGATE_H_

// Silences the output blocks on request, with ramps. Full volume leaves a block untouched; a request not renewed for
// TimeoutMs of output ends.

#include <cstdint>
#include <cstring>

namespace win32
{

class OutputGate
{
public:
    static constexpr uint32_t OutMs = 80, InMs = 250, TimeoutMs = 30000;
    static constexpr int32_t Unity = 1 << 24;

    // request: 0 audible, else silent; renewed by changing.
    void process(int16_t* samples, uint32_t frames, uint32_t rate, uint32_t request)
    {
        if (!request)
            m_waited = 0;
        else if (request != m_request)
            m_waited = 0;
        else if (m_waited < Never)
            m_waited += frames;
        m_request = request;
        const bool silent = request && m_waited < uint64_t(rate) * TimeoutMs / 1000;
        const int32_t target = silent ? 0 : Unity;
        if (m_gain == target)
        {
            if (silent)
                memset(samples, 0, size_t(frames) * 2 * sizeof(samples[0]));
            return;
        }
        const uint32_t length = rate * (silent ? OutMs : InMs) / 1000;
        const int32_t step = length > 1 ? Unity / int32_t(length) + 1 : Unity;
        for (uint32_t i = 0; i < frames; ++i, samples += 2)
        {
            m_gain = silent ? (m_gain > step ? m_gain - step : 0) : (m_gain < Unity - step ? m_gain + step : Unity);
            samples[0] = scale(samples[0]);
            samples[1] = scale(samples[1]);
        }
    }

    int32_t gain() const { return m_gain; }

private:
    static constexpr uint64_t Never = uint64_t(1) << 40;

    int16_t scale(int16_t s) const { return int16_t(int64_t(s) * m_gain / Unity); }

    int32_t     m_gain = Unity;
    uint32_t    m_request = 0;
    uint64_t    m_waited = 0;       // output frames since the request was renewed
};

}

#endif
