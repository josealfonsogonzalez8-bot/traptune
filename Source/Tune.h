#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

// Corrector de tono: detecta la nota (YIN) y la mueve a la escala elegida
struct Tune
{
    static constexpr int W = 1024, HOP = 256;
    std::vector<float> buf, frame, d;
    int size = 0, wp = 0, count = 0, maxTau = 0, minTau = 0;
    float sr = 44100, period = 200, grain = 400, phase = 0, shift = 0, target = 0;
    float detected = 0;   // Hz, 0 = sin nota

    void prepare (float rate)
    {
        sr = rate; minTau = (int) (sr / 900); maxTau = (int) (sr / 70);
        size = 1 << 15; buf.assign (size, 0.f); frame.assign (W + maxTau, 0.f); d.assign (maxTau + 1, 0.f);
        wp = count = 0; period = 200; grain = 400; phase = shift = target = detected = 0;
    }

    void detect()
    {
        const int n = W + maxTau;
        float power = 0;
        for (int i = 0; i < n; ++i) { frame[i] = buf[(wp - n + i + size) % size]; power += frame[i] * frame[i]; }
        detected = 0;
        if (power / n < 1e-5f) return;
        float sum = 0; int best = -1;
        for (int t = 1; t <= maxTau; ++t)
        {
            float acc = 0;
            for (int i = 0; i < W; ++i) { const float x = frame[i] - frame[i + t]; acc += x * x; }
            sum += acc;
            d[t] = sum > 0 ? acc * t / sum : 1.f;
        }
        for (int t = minTau; t < maxTau; ++t)
            if (d[t] < 0.15f)
            {
                while (t + 1 < maxTau && d[t + 1] < d[t]) ++t;
                best = t; break;
            }
        if (best < 0) return;
        const float a = d[best - 1], b = d[best], c = d[best + 1], den = a - 2 * b + c;
        period = best + (std::fabs (den) > 1e-9f ? 0.5f * (a - c) / den : 0.f);
        detected = sr / period;
    }

    // nota MIDI mas cercana dentro de la escala (0 mayor, 1 menor, 2 cromatica)
    static float snap (float note, int key, int scale)
    {
        static const int masks[3] = { 0xAB5, 0x5AD, 0xFFF };
        float best = note, dist = 99;
        for (int m = (int) note - 3; m <= (int) note + 3; ++m)
            if ((masks[scale] >> (((m - key) % 12 + 12) % 12)) & 1)
                if (std::fabs (m - note) < dist) { dist = std::fabs (m - note); best = (float) m; }
        return best;
    }

    float read (float delay) const
    {
        float p = wp - 1 - delay;
        while (p < 0) p += size;
        const int i = (int) p; const float f = p - i;
        return buf[i % size] * (1 - f) + buf[(i + 1) % size] * f;
    }

    // speed en ms, amount 0..1, transpose en semitonos
    float process (float x, int key, int scale, float speed, float amount, float transpose)
    {
        buf[wp] = x; wp = (wp + 1) % size;
        if (++count >= HOP)
        {
            count = 0; detect();
            target = 0;
            if (detected > 0)
            {
                const float note = 69 + 12 * std::log2 (detected / 440.f);
                target = (snap (note, key, scale) - note) * amount;
            }
        }
        const float k = speed < 1 ? 1.f : 1 - std::exp (-1000.f / (speed * sr));
        shift += k * (target - shift);
        const float ratio = std::pow (2.f, (shift + transpose) / 12.f);

        // dos lectores separados un periodo, con fundido cruzado
        grain += 0.002f * (2 * period - grain);
        phase += (1 - ratio) / grain;
        phase -= std::floor (phase);
        const float p2 = phase < 0.5f ? phase + 0.5f : phase - 0.5f;
        const float s = std::sin (3.14159265f * phase), g1 = s * s;
        return read (phase * grain + 2) * g1 + read (p2 * grain + 2) * (1 - g1);
    }
};
