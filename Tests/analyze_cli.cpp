// Kleines Testprogramm: liest eine WAV-Datei (PCM 16/24/32 oder Float32) und gibt die Messwerte aus.
// Wird nur für die Prüfung des Analyse-Kerns benutzt (nicht Teil des Plugins).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../Source/Core/Analyzer.h"

static bool readWav (const char* path, std::vector<float>& L, std::vector<float>& R, double& fs)
{
    FILE* f = std::fopen (path, "rb");
    if (! f) return false;
    char id[4]; uint32_t size;
    std::fread (id, 1, 4, f); std::fread (&size, 4, 1, f); std::fread (id, 1, 4, f);
    uint16_t fmt = 0, ch = 0, bits = 0; uint32_t rate = 0;
    std::vector<uint8_t> data;
    while (std::fread (id, 1, 4, f) == 4 && std::fread (&size, 4, 1, f) == 1)
    {
        if (! std::memcmp (id, "fmt ", 4))
        {
            std::vector<uint8_t> b (size);
            std::fread (b.data(), 1, size, f);
            std::memcpy (&fmt, &b[0], 2); std::memcpy (&ch, &b[2], 2);
            std::memcpy (&rate, &b[4], 4); std::memcpy (&bits, &b[14], 2);
        }
        else if (! std::memcmp (id, "data", 4))
        {
            data.resize (size);
            std::fread (data.data(), 1, size, f);
        }
        else std::fseek (f, (long) size + (size & 1), SEEK_CUR);
    }
    std::fclose (f);
    if (ch < 1 || data.empty()) return false;
    fs = rate;
    const int bytes = bits / 8;
    const size_t frames = data.size() / (size_t) (bytes * ch);
    L.resize (frames); R.resize (frames);
    for (size_t i = 0; i < frames; ++i)
    {
        float v[2] = { 0, 0 };
        for (int c = 0; c < (ch > 1 ? 2 : 1); ++c)
        {
            const uint8_t* p = &data[(i * ch + (size_t) c) * (size_t) bytes];
            if (fmt == 3 && bits == 32) { float x; std::memcpy (&x, p, 4); v[c] = x; }
            else if (bits == 16) { int16_t x; std::memcpy (&x, p, 2); v[c] = x / 32768.0f; }
            else if (bits == 24) { int32_t x = (p[0] << 8) | (p[1] << 16) | ((uint32_t) p[2] << 24); v[c] = (float) (x / 2147483648.0); }
            else if (bits == 32) { int32_t x; std::memcpy (&x, p, 4); v[c] = (float) (x / 2147483648.0); }
        }
        L[i] = v[0];
        R[i] = ch > 1 ? v[1] : v[0];
    }
    return true;
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::fprintf (stderr, "usage: analyze_cli file.wav\n"); return 1; }
    std::vector<float> L, R; double fs = 0;
    if (! readWav (argv[1], L, R, fs)) { std::fprintf (stderr, "cannot read %s\n", argv[1]); return 1; }

    afg::Analyzer a;
    a.prepare (fs);
    // blockweise, wie im Plugin
    for (size_t pos = 0; pos < L.size(); pos += 512)
        a.process (L.data() + pos, R.data() + pos, (int) std::min<size_t> (512, L.size() - pos));
    const auto s = a.snapshot();

    std::printf ("{\"valid\":%d,\"duration\":%.3f,\"lufs\":%.3f,\"lra\":%.3f,\"samplePeak\":%.3f,\"truePeak\":%.3f,"
                 "\"width\":%.3f,\"lowWidth\":%.3f,\"corr\":%.4f,\"bands\":[",
                 s.valid ? 1 : 0, s.durationSec, s.lufs, s.lra, s.samplePeakDb, s.truePeakDb,
                 s.widthPct, s.lowWidthPct, s.correlation);
    for (int b = 0; b < afg::kNumBands; ++b)
        std::printf ("%s%.3f", b ? "," : "", s.bandDb[(size_t) b]);
    std::printf ("],\"bandWidth\":[");
    for (int b = 0; b < afg::kNumBands; ++b)
        std::printf ("%s%.4f", b ? "," : "", s.bandWidth[(size_t) b]);
    std::printf ("]}\n");
    return 0;
}
