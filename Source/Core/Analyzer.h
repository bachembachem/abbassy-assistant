#pragma once
// Analyse-Kern: Lautheit (ITU-R BS.1770 / EBU R128), Terzband-Spektrum, Stereo, Spitzenpegel.
// Bewusst ohne JUCE geschrieben, damit er auch ohne Plugin getestet werden kann.
#include <array>
#include <complex>
#include <vector>

#include "Fft.h"

namespace afg
{
constexpr int kNumBands = 29;   // Terzbänder 25 Hz ... 16 kHz
constexpr int kNormLo   = 7;    // 125 Hz  (Normierungsbereich für die Spektralform)
constexpr int kNormHi   = 24;   // 6,3 kHz
constexpr int kLowBandsEnd = 6; // Bänder 0..6 = 25..100 Hz (Tiefbass)
constexpr float kDbFloor = -110.0f;
constexpr double kWindowSeconds = 60.0;   // gleitendes Messfenster für die Hinweise

extern const float kBandCenters[kNumBands];

using BandArray = std::array<float, kNumBands>;

inline BandArray makeBandArray (float v) { BandArray a; a.fill (v); return a; }

struct Snapshot
{
    bool   valid = false;
    double durationSec = 0.0;         // tatsächlich ausgewertete (nicht stille) Zeit

    BandArray bandDb    = makeBandArray (kDbFloor); // Langzeit-Durchschnitt je Band (dB, energiegemittelt)
    BandArray bandWidth = makeBandArray (0.0f);     // Seitenanteil S/(M+S) je Band, 0..1
    BandArray liveBandDb = makeBandArray (kDbFloor);// kurzer gleitender Durchschnitt für die Anzeige

    float lufs = -70.0f;              // integrierte Lautheit
    float lra = 0.0f;                 // Loudness Range
    float momentaryLufs = -70.0f;     // 400 ms
    float shortTermLufs = -70.0f;     // 3 s
    float samplePeakDb = -100.0f;
    float truePeakDb = -100.0f;
    float widthPct = 0.0f;            // 0 = Mono, 100 = unkorreliert, >100 = gegenphasig
    float correlation = 1.0f;
    float lowWidthPct = 0.0f;         // Breite unter ~110 Hz
    int clipCount = 0;                // Anzahl Stellen mit Vollaussteuerung (Übersteuern) seit dem Zurücksetzen

    float plr() const { return truePeakDb - lufs; }
};

// Spektralform ohne Pegel: Mittelwert der Bänder 125 Hz .. 6,3 kHz wird abgezogen.
BandArray normalisedBands (const BandArray& bandDb);

class Analyzer
{
public:
    static constexpr int kFftLog2 = 14;
    static constexpr int kFftSize = 1 << kFftLog2;
    static constexpr int kHop = kFftSize / 2;

    Analyzer();

    void prepare (double sampleRate);
    void reset();

    // r darf auf denselben Puffer wie l zeigen (Mono).
    void process (const float* l, const float* r, int numSamples);

    // Ohne Argument: ganzer Song seit dem Reset. Mit windowSec: gleitender Durchschnitt der letzten windowSec
    // Sekunden (Stille zählt nicht mit). Spitzenwert (Sample Peak) und Korrelation bleiben Langzeitwerte.
    Snapshot snapshot() const { return snapshot (0.0); }
    Snapshot snapshot (double windowSec) const;

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double process (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void clear() { z1 = z2 = 0; }
    };

    void setupFilters();
    void runFrame();
    void closeSubBlock();
    void updateTruePeak (int ch, float x);

    double fs = 48000.0;
    Fft fft;
    std::vector<double> window;
    double sumW2 = 1.0;
    std::vector<int> bandOfBin;
    std::vector<std::complex<double>> work;

    // Ringpuffer für die FFT-Frames
    std::vector<float> ringL, ringR;
    int ringPos = 0, ringFilled = 0, sinceFrame = 0;

    // Spektrum-Akkumulatoren
    std::array<double, kNumBands> sumPow{}, sumMid{}, sumSide{}, recentPow{};
    double frames = 0.0;
    bool recentInit = false;

    // Verlauf der Frames für das gleitende Fenster (Ringpuffer, nur nicht stille Frames)
    struct FrameRec { std::array<float, kNumBands> mid, side; };
    static constexpr int kHistCap = 2048;
    std::vector<FrameRec> hist;
    int histPos = 0, histCount = 0;

    // Lautheit
    Biquad shelf[2], highpass[2];
    int hopLen = 4800, subCount = 0;
    double subSumL = 0.0, subSumR = 0.0;
    std::vector<double> subE, momPower, stPower;
    std::vector<float> subPeak;     // True Peak je 100-ms-Block (linear)
    float blkTp = 0.0f;

    // Pegel / Stereo
    float samplePeak = 0.0f, truePeak = 0.0f;
    float tpHist[2][16] {};
    int tpPos[2] { 0, 0 };
    float tpCoef[3][16] {};
    double sumLR = 0.0, sumLL = 0.0, sumRR = 0.0;
    long clipCount = 0;
    bool inClip[2] { false, false };
};
} // namespace afg
