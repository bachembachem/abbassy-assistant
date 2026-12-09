#pragma once
// Kleine, JUCE-freie Bausteine: schnelle Spektrumanzeige und Verlauf der Frequenzgruppen (für Sidechain-Erkennung).
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

#include "Fft.h"

namespace afg
{
// ---------------------------------------------------------------------------------------------
// Letzte Audio-Samples (Mono) für die flüssige Spektrumanzeige. Audio-Thread schreibt, Anzeige liest.
class LiveTap
{
public:
    static constexpr int kSize = 16384;     // Zweierpotenz
    LiveTap() { buf.fill (0.0f); }

    void push (const float* l, const float* r, int n)
    {
        uint32_t w = writePos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
            buf[(w++) & (kSize - 1)] = 0.5f * (l[i] + r[i]);
        writePos.store (w, std::memory_order_release);
    }
    // Die letzten n Samples in zeitlicher Reihenfolge (n <= kSize)
    void latest (float* out, int n) const
    {
        const uint32_t w = writePos.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i)
            out[i] = buf[(w - (uint32_t) n + (uint32_t) i) & (kSize - 1)];
    }

private:
    std::array<float, kSize> buf;
    std::atomic<uint32_t> writePos { 0 };
};

// ---------------------------------------------------------------------------------------------
// Spektrum mit logarithmisch verteilten Punkten von 20 Hz bis 30 kHz. Jeder Punkt ist die Leistung eines
// Terzbandes (wie in der Messung), damit die Kurve zu den Terzband-Werten passt.
class LiveSpectrum
{
public:
    static constexpr int kLog2 = 13;
    static constexpr int kN = 1 << kLog2;
    static constexpr int kPoints = 256;
    static constexpr float kMinHz = 20.0f, kMaxHz = 30000.0f;

    LiveSpectrum();
    static float pointFreq (int i);                     // Frequenz des Punktes i
    // samples: kN Mono-Samples. out: kPoints Werte in dB (kDbFloor oberhalb der halben Abtastrate).
    void compute (const float* samples, double fs, float* out);

private:
    Fft fft;
    std::vector<double> window;
    std::vector<std::complex<double>> work;
    std::vector<double> power;
    double sumW2 = 1.0;
};

// ---------------------------------------------------------------------------------------------
// Pegel von vier Frequenzgruppen in 50-ms-Abschnitten, an die Song-Position gebunden, damit die Verläufe
// verschiedener Spuren zeitgleich verglichen werden können.
constexpr int kTlGroups = 4;          // < 112 Hz | 112-450 Hz | 450-2240 Hz | > 2240 Hz
constexpr double kTlBinSec = 0.05;
extern const char* const kTlGroupNames[kTlGroups];

class BandEnvelope
{
public:
    void prepare (double sampleRate);
    void reset();
    bool isPrepared() const { return prepared; }

    // t0Sec: Zeit des ersten Samples im Block. onBin (int32 binId, const float dB[kTlGroups]) pro fertigem Abschnitt.
    template <class F>
    void process (const float* l, const float* r, int n, double t0Sec, F&& onBin)
    {
        for (int i = 0; i < n; ++i)
        {
            const double t = t0Sec + (double) i / fs;
            const int64_t bin = (int64_t) (t / kTlBinSec);
            if (bin != curBin)
            {
                finishBin (onBin);
                curBin = bin;
            }
            feed (0.5f * (l[i] + r[i]));
        }
    }

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    static Biquad design (bool highpass, double f, double fs);
    void feed (float x);

    template <class F>
    void finishBin (F&& onBin)
    {
        if (curBin >= 0 && count >= (int) (0.6 * kTlBinSec * fs))
        {
            float db[kTlGroups];
            for (int g = 0; g < kTlGroups; ++g)
                db[g] = (float) std::max (-100.0, 10.0 * std::log10 (sum[(size_t) g] / count + 1.0e-12));
            onBin ((int32_t) curBin, db);
        }
        sum.fill (0.0);
        count = 0;
    }

    bool prepared = false;
    double fs = 48000.0;
    Biquad lp0, hp1, lp1, hp2, lp2, hp3;
    std::array<double, kTlGroups> sum {};
    int count = 0;
    int64_t curBin = -1;
};
} // namespace afg
