#pragma once

#include <vector>
#include <algorithm>

/** Ringpuffer für modulierte Verzögerungen, kubisch (Hermite) interpoliert - weich genug für schnelle Modulation. */
class ModDelay
{
public:
    void prepare (int maxDelaySamples)
    {
        size = 8;
        while (size < maxDelaySamples + 8)
            size <<= 1;
        buffer.assign ((size_t) size, 0.0f);
        mask = size - 1;
        write = 0;
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        write = 0;
    }

    void push (float x) noexcept
    {
        buffer[(size_t) write] = x;
        write = (write + 1) & mask;
    }

    /** Wert von vor 'delay' Samples (0 = zuletzt geschriebenes). delay >= 1, damit die Interpolation nur Vergangenes liest. */
    float read (float delay) const noexcept
    {
        delay = std::clamp (delay, 1.0f, (float) (size - 4));
        const int d = (int) delay;
        const float f = delay - (float) d;

        const float xm1 = at (d - 1), x0 = at (d), x1 = at (d + 1), x2 = at (d + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

private:
    float at (int delay) const noexcept { return buffer[(size_t) ((write - 1 - delay) & mask)]; }

    std::vector<float> buffer;
    int size = 0, mask = 0, write = 0;
};
