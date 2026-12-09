// Testprogramm: Profil aus mehreren WAV-Referenzen bauen, einen Mix dagegen prüfen, Empfehlungen ausgeben.
// usage: advice_cli ref1.wav [ref2.wav ...] -- mine.wav
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../Source/Core/Advisor.h"
#include "../Source/Core/Profile.h"

// WAV-Leser aus analyze_cli (kopiert, damit die Testprogramme einzeln bleiben)
#include <cstdint>
static bool readWav (const char* path, std::vector<float>& L, std::vector<float>& R, double& fs)
{
    FILE* f = std::fopen (path, "rb");
    if (! f) return false;
    char id[4]; uint32_t size;
    if (std::fread (id, 1, 4, f) != 4 || std::fread (&size, 4, 1, f) != 1 || std::fread (id, 1, 4, f) != 4) return false;
    uint16_t fmt = 0, ch = 0, bits = 0; uint32_t rate = 0;
    std::vector<uint8_t> data;
    while (std::fread (id, 1, 4, f) == 4 && std::fread (&size, 4, 1, f) == 1)
    {
        if (! std::memcmp (id, "fmt ", 4)) { std::vector<uint8_t> b (size); if (std::fread (b.data(), 1, size, f) != size) return false;
            std::memcpy (&fmt, &b[0], 2); std::memcpy (&ch, &b[2], 2); std::memcpy (&rate, &b[4], 4); std::memcpy (&bits, &b[14], 2); }
        else if (! std::memcmp (id, "data", 4)) { data.resize (size); if (std::fread (data.data(), 1, size, f) != size) return false; }
        else std::fseek (f, (long) size + (size & 1), SEEK_CUR);
    }
    std::fclose (f);
    if (ch < 1 || data.empty()) return false;
    fs = rate; const int bytes = bits / 8; const size_t frames = data.size() / (size_t) (bytes * ch);
    L.resize (frames); R.resize (frames);
    for (size_t i = 0; i < frames; ++i)
    {
        float v[2] = { 0, 0 };
        for (int c = 0; c < (ch > 1 ? 2 : 1); ++c)
        {
            const uint8_t* p = &data[(i * ch + (size_t) c) * (size_t) bytes];
            if (fmt == 3 && bits == 32) { float x; std::memcpy (&x, p, 4); v[c] = x; }
            else if (bits == 16) { int16_t x; std::memcpy (&x, p, 2); v[c] = x / 32768.0f; }
        }
        L[i] = v[0]; R[i] = ch > 1 ? v[1] : v[0];
    }
    return true;
}

static afg::Snapshot measure (const char* path)
{
    std::vector<float> L, R; double fs = 0;
    if (! readWav (path, L, R, fs)) { std::fprintf (stderr, "cannot read %s\n", path); std::exit (1); }
    afg::Analyzer a; a.prepare (fs);
    for (size_t pos = 0; pos < L.size(); pos += 512)
        a.process (L.data() + pos, R.data() + pos, (int) std::min<size_t> (512, L.size() - pos));
    return a.snapshot();
}

int main (int argc, char** argv)
{
    afg::Profile prof; prof.name = "Test";
    int i = 1;
    for (; i < argc && std::strcmp (argv[i], "--") != 0; ++i)
        prof.songs.push_back ({ argv[i], argv[i], measure (argv[i]) });
    prof.recompute();

    // Serialisieren und wieder einlesen (Rundlauf-Test)
    afg::Profile back;
    if (! afg::Profile::parse (prof.serialise(), back) || back.songs.size() != prof.songs.size()) { std::puts ("ROUNDTRIP FAILED"); return 2; }

    if (i + 1 >= argc) return 0;
    const auto mine = measure (argv[i + 1]);
    const auto rep = afg::analyse (mine, afg::Target::fromProfile (back));
    std::printf ("Score %.0f %%  (genug Daten: %d)\n", rep.score, rep.enoughData ? 1 : 0);
    for (auto& a : rep.advice)
        std::printf ("[%s] %s | %s\n     %s\n", a.area == afg::Advice::Area::Mix ? "Mix" : "Master", a.tool.c_str(), a.action.c_str(), a.why.c_str());
    return 0;
}
