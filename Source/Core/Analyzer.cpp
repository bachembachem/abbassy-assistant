#include "Analyzer.h"

#include <algorithm>
#include <cmath>

namespace afg
{
const float kBandCenters[kNumBands] = {
    25.0f, 31.5f, 40.0f, 50.0f, 63.0f, 80.0f, 100.0f, 125.0f, 160.0f, 200.0f,
    250.0f, 315.0f, 400.0f, 500.0f, 630.0f, 800.0f, 1000.0f, 1250.0f, 1600.0f, 2000.0f,
    2500.0f, 3150.0f, 4000.0f, 5000.0f, 6300.0f, 8000.0f, 10000.0f, 12500.0f, 16000.0f
};

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kFrameGateDb = -55.0;   // Frames unterhalb davon gelten als Stille

inline double toDb (double power) { return 10.0 * std::log10 (std::max (power, 1.0e-12)); }
inline double lufsOf (double power) { return -0.691 + 10.0 * std::log10 (std::max (power, 1.0e-12)); }
inline double powerOfLufs (double l) { return std::pow (10.0, (l + 0.691) / 10.0); }
} // namespace

BandArray normalisedBands (const BandArray& bandDb)
{
    double mean = 0.0;
    for (int b = kNormLo; b <= kNormHi; ++b)
        mean += bandDb[(size_t) b];
    mean /= (double) (kNormHi - kNormLo + 1);

    BandArray out {};
    for (int b = 0; b < kNumBands; ++b)
        out[(size_t) b] = (float) (bandDb[(size_t) b] - mean);
    return out;
}

Analyzer::Analyzer() : fft (kFftLog2)
{
    // Hann-Fenster
    window.resize ((size_t) kFftSize);
    sumW2 = 0.0;
    for (int i = 0; i < kFftSize; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * i / kFftSize);
        window[(size_t) i] = w;
        sumW2 += w * w;
    }

    work.resize ((size_t) kFftSize);
    hist.resize ((size_t) kHistCap);
    ringL.assign ((size_t) kFftSize, 0.0f);
    ringR.assign ((size_t) kFftSize, 0.0f);

    // 4x-Interpolation für den True Peak: gefenstertes sinc, 16 Stützstellen je Phase
    for (int p = 1; p <= 3; ++p)
    {
        const double frac = p / 4.0;
        double sum = 0.0;
        double c[16];
        for (int j = 0; j < 16; ++j)
        {
            const double t = (j - 7) - frac;
            const double sinc = std::fabs (t) < 1.0e-9 ? 1.0 : std::sin (kPi * t) / (kPi * t);
            const double win = std::fabs (t) < 8.0 ? 0.5 * (1.0 + std::cos (kPi * t / 8.0)) : 0.0;
            c[j] = sinc * win;
            sum += c[j];
        }
        for (int j = 0; j < 16; ++j)
            tpCoef[p - 1][j] = (float) (c[j] / sum);
    }

    prepare (48000.0);
}

void Analyzer::prepare (double sampleRate)
{
    fs = std::max (8000.0, sampleRate);

    bandOfBin.assign ((size_t) kFftSize / 2, -1);
    for (int k = 1; k < kFftSize / 2; ++k)
    {
        const double f = k * fs / kFftSize;
        const double n = 10.0 * std::log10 (f / 1000.0);
        const int idx = (int) std::lround (n) + 16;
        if (idx >= 0 && idx < kNumBands)
            bandOfBin[(size_t) k] = idx;
    }

    hopLen = std::max (1, (int) std::lround (fs * 0.1));
    setupFilters();
    reset();
}

void Analyzer::setupFilters()
{
    // Stufe 1: Hochton-Anhebung ("Kopfeffekt"), Stufe 2: Hochpass (RLB) nach BS.1770
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (kPi * f0 / fs);
        const double Vh = std::pow (10.0, G / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        for (auto& f : shelf)
        {
            f.b0 = (Vh + Vb * K / Q + K * K) / a0;
            f.b1 = 2.0 * (K * K - Vh) / a0;
            f.b2 = (Vh - Vb * K / Q + K * K) / a0;
            f.a1 = 2.0 * (K * K - 1.0) / a0;
            f.a2 = (1.0 - K / Q + K * K) / a0;
        }
    }
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan (kPi * f0 / fs);
        const double a0 = 1.0 + K / Q + K * K;
        for (auto& f : highpass)
        {
            f.b0 = 1.0; f.b1 = -2.0; f.b2 = 1.0;
            f.a1 = 2.0 * (K * K - 1.0) / a0;
            f.a2 = (1.0 - K / Q + K * K) / a0;
        }
    }
}

void Analyzer::reset()
{
    std::fill (ringL.begin(), ringL.end(), 0.0f);
    std::fill (ringR.begin(), ringR.end(), 0.0f);
    ringPos = 0; ringFilled = 0; sinceFrame = 0;

    sumPow.fill (0.0); sumMid.fill (0.0); sumSide.fill (0.0); recentPow.fill (0.0);
    frames = 0.0;
    recentInit = false;
    histPos = 0; histCount = 0;
    blkTp = 0.0f;
    subPeak.clear();

    for (auto& f : shelf) f.clear();
    for (auto& f : highpass) f.clear();
    subCount = 0; subSumL = subSumR = 0.0;
    subE.clear(); momPower.clear(); stPower.clear();

    samplePeak = truePeak = 0.0f;
    clipCount = 0; inClip[0] = inClip[1] = false;
    for (auto& h : tpHist) for (auto& v : h) v = 0.0f;
    tpPos[0] = tpPos[1] = 0;
    sumLR = sumLL = sumRR = 0.0;
}

void Analyzer::updateTruePeak (int ch, float x)
{
    float* h = tpHist[ch];
    int& pos = tpPos[ch];
    h[pos] = x;
    pos = (pos + 1) & 15;

    const float a = std::fabs (h[(pos + 7) & 15]);
    const float b = std::fabs (h[(pos + 8) & 15]);
    blkTp = std::max (blkTp, std::max (a, b));
    if (std::max (a, b) < 0.4f * blkTp)
        return; // Zwischenwerte können hier den bisherigen Spitzenwert nicht übertreffen

    for (int p = 0; p < 3; ++p)
    {
        float acc = 0.0f;
        for (int j = 0; j < 16; ++j)
            acc += h[(pos + j) & 15] * tpCoef[p][j];
        blkTp = std::max (blkTp, std::fabs (acc));
    }
}

void Analyzer::process (const float* l, const float* r, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
    {
        const float xl = l[i];
        const float xr = r[i];

        // Pegel & Korrelation
        samplePeak = std::max (samplePeak, std::max (std::fabs (xl), std::fabs (xr)));
        updateTruePeak (0, xl);
        updateTruePeak (1, xr);
        {
            const bool c0 = std::fabs (xl) >= 0.999f, c1 = std::fabs (xr) >= 0.999f;
            if (c0 && ! inClip[0]) ++clipCount;
            if (c1 && ! inClip[1]) ++clipCount;
            inClip[0] = c0; inClip[1] = c1;
        }
        sumLR += (double) xl * xr;
        sumLL += (double) xl * xl;
        sumRR += (double) xr * xr;

        // K-Gewichtung für die Lautheit
        const double yl = highpass[0].process (shelf[0].process (xl));
        const double yr = highpass[1].process (shelf[1].process (xr));
        subSumL += yl * yl;
        subSumR += yr * yr;
        if (++subCount >= hopLen)
            closeSubBlock();

        // FFT-Ringpuffer
        ringL[(size_t) ringPos] = xl;
        ringR[(size_t) ringPos] = xr;
        ringPos = (ringPos + 1) % kFftSize;
        if (ringFilled < kFftSize)
            ++ringFilled;
        if (++sinceFrame >= kHop && ringFilled >= kFftSize)
        {
            sinceFrame = 0;
            runFrame();
        }
    }
}

void Analyzer::closeSubBlock()
{
    const double e = subSumL / subCount + subSumR / subCount;
    subE.push_back (e);
    subCount = 0;
    subSumL = subSumR = 0.0;
    truePeak = std::max (truePeak, blkTp);
    subPeak.push_back (blkTp);
    blkTp = 0.0f;

    const size_t n = subE.size();
    if (n >= 4)
    {
        double s = 0.0;
        for (size_t i = n - 4; i < n; ++i) s += subE[i];
        momPower.push_back (s / 4.0);
    }
    if (n >= 30 && (n - 30) % 10 == 0)
    {
        double s = 0.0;
        for (size_t i = n - 30; i < n; ++i) s += subE[i];
        stPower.push_back (s / 30.0);
    }
}

void Analyzer::runFrame()
{
    for (int i = 0; i < kFftSize; ++i)
    {
        const size_t idx = (size_t) ((ringPos + i) % kFftSize);
        work[(size_t) i] = { ringL[idx] * window[(size_t) i], ringR[idx] * window[(size_t) i] };
    }
    fft.transform (work);

    const double scale = 2.0 / ((double) kFftSize * sumW2);
    std::array<double, kNumBands> pM {}, pS {};

    for (int k = 1; k < kFftSize / 2; ++k)
    {
        const int b = bandOfBin[(size_t) k];
        if (b < 0)
            continue;

        const auto zk = work[(size_t) k];
        const auto zn = std::conj (work[(size_t) (kFftSize - k)]);
        const std::complex<double> L = 0.5 * (zk + zn);
        const auto d = zk - zn;
        const std::complex<double> R { 0.5 * d.imag(), -0.5 * d.real() };
        const auto M = 0.5 * (L + R);
        const auto S = 0.5 * (L - R);
        pM[(size_t) b] += std::norm (M) * scale;
        pS[(size_t) b] += std::norm (S) * scale;
    }

    double total = 0.0;
    for (int b = 0; b < kNumBands; ++b)
        total += pM[(size_t) b] + pS[(size_t) b];

    if (toDb (total) < kFrameGateDb)
        return; // Stille/Fade: nicht in den Durchschnitt aufnehmen

    {
        auto& rec = hist[(size_t) histPos];
        for (int b = 0; b < kNumBands; ++b)
        {
            rec.mid[(size_t) b] = (float) pM[(size_t) b];
            rec.side[(size_t) b] = (float) pS[(size_t) b];
        }
        histPos = (histPos + 1) % kHistCap;
        histCount = std::min (histCount + 1, kHistCap);
    }

    for (int b = 0; b < kNumBands; ++b)
    {
        const double p = pM[(size_t) b] + pS[(size_t) b];
        sumPow[(size_t) b]  += p;
        sumMid[(size_t) b]  += pM[(size_t) b];
        sumSide[(size_t) b] += pS[(size_t) b];

        if (!recentInit)
            recentPow[(size_t) b] = p;
        else
            recentPow[(size_t) b] += 0.3 * (p - recentPow[(size_t) b]);
    }
    recentInit = true;
    frames += 1.0;
}

Snapshot Analyzer::snapshot (double windowSec) const
{
    Snapshot s;

    // --- Spektrum: Langzeit oder gleitendes Fenster -----------------------------------------
    std::array<double, kNumBands> aMid {}, aSide {};
    double nFrames = 0.0;
    if (windowSec <= 0.0)
    {
        for (int b = 0; b < kNumBands; ++b) { aMid[(size_t) b] = sumMid[(size_t) b]; aSide[(size_t) b] = sumSide[(size_t) b]; }
        nFrames = frames;
    }
    else
    {
        const int want = std::max (1, (int) std::lround (windowSec * fs / kHop));
        const int cnt = std::min (want, histCount);
        for (int k = 0; k < cnt; ++k)
        {
            const auto& rec = hist[(size_t) ((histPos - 1 - k + 2 * kHistCap) % kHistCap)];
            for (int b = 0; b < kNumBands; ++b) { aMid[(size_t) b] += rec.mid[(size_t) b]; aSide[(size_t) b] += rec.side[(size_t) b]; }
        }
        nFrames = cnt;
    }

    s.durationSec = nFrames * kHop / fs;
    s.valid = nFrames >= 4.0;

    if (nFrames > 0.0)
    {
        double mid = 0.0, side = 0.0, lowMid = 0.0, lowSide = 0.0;
        for (int b = 0; b < kNumBands; ++b)
        {
            const auto i = (size_t) b;
            s.bandDb[i] = (float) std::max ((double) kDbFloor, toDb ((aMid[i] + aSide[i]) / nFrames));
            s.liveBandDb[i] = (float) std::max ((double) kDbFloor, toDb (recentPow[i]));
            const double ms = aMid[i] + aSide[i];
            s.bandWidth[i] = ms > 0.0 ? (float) (aSide[i] / ms) : 0.0f;
            mid += aMid[i];
            side += aSide[i];
            if (b <= kLowBandsEnd) { lowMid += aMid[i]; lowSide += aSide[i]; }
        }
        s.widthPct = (mid + side) > 0.0 ? (float) (200.0 * side / (mid + side)) : 0.0f;
        s.lowWidthPct = (lowMid + lowSide) > 0.0 ? (float) (200.0 * lowSide / (lowMid + lowSide)) : 0.0f;
    }

    const double den = std::sqrt (sumLL * sumRR);
    s.clipCount = (int) std::min<long> (clipCount, 1000000);
    s.correlation = den > 0.0 ? (float) (sumLR / den) : 1.0f;
    s.samplePeakDb = samplePeak > 0.0f ? 20.0f * std::log10 (samplePeak) : -100.0f;

    // Momentary / Short-term für die Live-Anzeige
    if (! subE.empty())
    {
        const auto avgLast = [this] (size_t cnt)
        {
            cnt = std::min (cnt, subE.size());
            double sum = 0.0;
            for (size_t i = subE.size() - cnt; i < subE.size(); ++i) sum += subE[i];
            return sum / (double) cnt;
        };
        s.momentaryLufs = (float) lufsOf (avgLast (4));
        s.shortTermLufs = (float) lufsOf (avgLast (30));
    }

    // Bereich der Blöcke: Langzeit = alle, Fenster = die letzten windowSec Sekunden
    size_t momFrom = 0, stFrom = 0, peakFrom = 0;
    if (windowSec > 0.0)
    {
        const size_t wm = (size_t) std::lround (windowSec * 10.0);
        const size_t ws = (size_t) std::lround (windowSec);
        momFrom = momPower.size() > wm ? momPower.size() - wm : 0;
        stFrom = stPower.size() > ws ? stPower.size() - ws : 0;
        peakFrom = subPeak.size() > wm ? subPeak.size() - wm : 0;
    }

    // True Peak
    {
        float tp = windowSec > 0.0 ? 0.0f : std::max (truePeak, blkTp);
        if (windowSec > 0.0)
        {
            for (size_t i = peakFrom; i < subPeak.size(); ++i) tp = std::max (tp, subPeak[i]);
            tp = std::max (tp, blkTp);
        }
        s.truePeakDb = tp > 0.0f ? 20.0f * std::log10 (tp) : -100.0f;
    }

    // Integrierte Lautheit mit absolutem (-70 LUFS) und relativem (-10 LU) Gate
    {
        const double absThr = powerOfLufs (-70.0);
        double sum = 0.0; size_t cnt = 0;
        for (size_t i = momFrom; i < momPower.size(); ++i) if (momPower[i] > absThr) { sum += momPower[i]; ++cnt; }
        if (cnt > 0)
        {
            const double relThr = powerOfLufs (lufsOf (sum / (double) cnt) - 10.0);
            double sum2 = 0.0; size_t cnt2 = 0;
            for (size_t i = momFrom; i < momPower.size(); ++i)
                if (momPower[i] > absThr && momPower[i] > relThr) { sum2 += momPower[i]; ++cnt2; }
            if (cnt2 > 0)
                s.lufs = (float) lufsOf (sum2 / (double) cnt2);
        }
    }

    // Loudness Range (EBU Tech 3342): 10. bis 95. Perzentil der Short-term-Werte
    {
        const double absThr = powerOfLufs (-70.0);
        double sum = 0.0; size_t cnt = 0;
        for (size_t i = stFrom; i < stPower.size(); ++i) if (stPower[i] > absThr) { sum += stPower[i]; ++cnt; }
        if (cnt > 1)
        {
            const double relThr = powerOfLufs (lufsOf (sum / (double) cnt) - 20.0);
            std::vector<double> v;
            for (size_t i = stFrom; i < stPower.size(); ++i)
                if (stPower[i] > absThr && stPower[i] > relThr) v.push_back (lufsOf (stPower[i]));
            if (v.size() > 1)
            {
                std::sort (v.begin(), v.end());
                const auto at = [&v] (double q) { return v[(size_t) std::lround ((double) (v.size() - 1) * q)]; };
                s.lra = (float) (at (0.95) - at (0.10));
            }
        }
    }
    return s;
}
} // namespace afg
