#include "Dsp.h"

#include <algorithm>
#include <cmath>

#include "Analyzer.h"

namespace afg
{
const char* const kTlGroupNames[kTlGroups] = { "Tiefbass/Bass", "Untere Mitten", "Mitten", "Höhen" };

LiveSpectrum::LiveSpectrum() : fft (kLog2)
{
    const double pi = 3.14159265358979323846;
    window.resize ((size_t) kN);
    sumW2 = 0.0;
    for (int i = 0; i < kN; ++i)
    {
        window[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * pi * i / kN);
        sumW2 += window[(size_t) i] * window[(size_t) i];
    }
    work.resize ((size_t) kN);
    power.resize ((size_t) kN / 2 + 1);
}

float LiveSpectrum::pointFreq (int i)
{
    return kMinHz * std::pow (kMaxHz / kMinHz, (float) i / (float) (kPoints - 1));
}

void LiveSpectrum::compute (const float* s, double fs, float* out)
{
    for (int i = 0; i < kN; ++i)
        work[(size_t) i] = { (double) s[i] * window[(size_t) i], 0.0 };
    fft.transform (work);

    const double scale = 2.0 / ((double) kN * sumW2);
    for (int k = 0; k <= kN / 2; ++k)
        power[(size_t) k] = std::norm (work[(size_t) k]) * scale;

    const double binHz = fs / kN;
    const double half = std::pow (2.0, 1.0 / 6.0);
    for (int p = 0; p < kPoints; ++p)
    {
        const double f = pointFreq (p);
        if (f >= 0.5 * fs * 0.999)
        {
            out[p] = kDbFloor;
            continue;
        }
        const double lo = f / half, hi = std::min (f * half, 0.5 * fs);
        const double widthBins = (hi - lo) / binHz;
        double meanPerBin;
        if (widthBins < 2.0)
        {
            const double pos = f / binHz;
            const int k0 = std::clamp ((int) pos, 0, kN / 2 - 1);
            const double fr = pos - k0;
            meanPerBin = power[(size_t) k0] * (1.0 - fr) + power[(size_t) k0 + 1] * fr;
        }
        else
        {
            const int k0 = std::max (1, (int) std::ceil (lo / binHz)), k1 = std::min (kN / 2, (int) std::floor (hi / binHz));
            double acc = 0.0; int cnt = 0;
            for (int k = k0; k <= k1; ++k) { acc += power[(size_t) k]; ++cnt; }
            meanPerBin = cnt > 0 ? acc / cnt : power[(size_t) std::clamp ((int) (f / binHz), 1, kN / 2)];
        }
        const double total = meanPerBin * std::max (1.0, widthBins);   // Leistung im Terzbereich
        out[p] = (float) std::max ((double) kDbFloor, 10.0 * std::log10 (std::max (total, 1.0e-12)));
    }
}

BandEnvelope::Biquad BandEnvelope::design (bool highpass, double f, double fs)
{
    const double pi = 3.14159265358979323846;
    const double K = std::tan (pi * std::min (f, 0.45 * fs) / fs);
    const double Q = 0.70710678;
    const double norm = 1.0 / (1.0 + K / Q + K * K);
    Biquad b;
    if (highpass) { b.b0 = norm; b.b1 = -2.0 * norm; b.b2 = norm; }
    else          { b.b0 = K * K * norm; b.b1 = 2.0 * b.b0; b.b2 = b.b0; }
    b.a1 = 2.0 * (K * K - 1.0) * norm;
    b.a2 = (1.0 - K / Q + K * K) * norm;
    return b;
}

void BandEnvelope::prepare (double sampleRate)
{
    fs = std::max (8000.0, sampleRate);
    lp0 = design (false, 112.0, fs);
    hp1 = design (true, 112.0, fs);  lp1 = design (false, 450.0, fs);
    hp2 = design (true, 450.0, fs);  lp2 = design (false, 2240.0, fs);
    hp3 = design (true, 2240.0, fs);
    prepared = true;
    reset();
}

void BandEnvelope::reset()
{
    for (auto* b : { &lp0, &hp1, &lp1, &hp2, &lp2, &hp3 }) { b->z1 = 0.0; b->z2 = 0.0; }
    sum.fill (0.0);
    count = 0;
    curBin = -1;
}

void BandEnvelope::feed (float x)
{
    const double v = x;
    const double g0 = lp0.run (v);
    const double g1 = lp1.run (hp1.run (v));
    const double g2 = lp2.run (hp2.run (v));
    const double g3 = hp3.run (v);
    sum[0] += g0 * g0; sum[1] += g1 * g1; sum[2] += g2 * g2; sum[3] += g3 * g3;
    ++count;
}
} // namespace afg
