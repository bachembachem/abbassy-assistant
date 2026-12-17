#include "Simulation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace afg
{
namespace
{
enum class Type { HP, LP, LowShelf, HighShelf, Bell };
struct Sec { Type type; float f; float q; float gainDb; };

const DeviceInfo kInfo[kNumDevices] = {
    { "Auto",             "Typisch: kräftiger Bass, Loch in den unteren Mitten, Höhen etwas gedämpft", false },
    { "Handy",            "Mono-Lautsprecher, kaum Bass unter 300 Hz, Betonung bei 2 bis 3 kHz",       true  },
    { "JBL / Strandbox",  "Kleine Box (praktisch Mono), Bass-Bumpf, wenig Tiefbass",                    true  },
    { "Overears",         "Kopfhörer: Bassanhebung, Betonung bei 3 kHz, Senke bei 7 kHz",               false },
    { "Club / PA",        "Große Anlage: Tiefbass stark, Höhen etwas weicher",                          false },
};

std::vector<Sec> chainFor (int d)
{
    switch (d)
    {
        case 0: return { { Type::HP, 35, 0.7f, 0 }, { Type::LowShelf, 90, 0.7f, 4.0f }, { Type::Bell, 400, 0.8f, -3.0f },
                         { Type::HighShelf, 7000, 0.7f, -3.0f }, { Type::LP, 16000, 0.7f, 0 } };
        case 1: return { { Type::HP, 350, 0.9f, 0 }, { Type::HP, 300, 0.9f, 0 }, { Type::Bell, 2500, 1.0f, 3.0f }, { Type::LP, 11000, 0.7f, 0 } };
        case 2: return { { Type::HP, 70, 0.9f, 0 }, { Type::Bell, 110, 1.2f, 4.0f }, { Type::Bell, 3000, 0.9f, 2.0f }, { Type::LP, 15000, 0.7f, 0 } };
        case 3: return { { Type::HP, 20, 0.7f, 0 }, { Type::LowShelf, 100, 0.7f, 4.0f }, { Type::Bell, 3000, 1.0f, 3.0f }, { Type::Bell, 7000, 2.0f, -4.0f } };
        default: return { { Type::HP, 35, 0.7f, 0 }, { Type::LowShelf, 60, 0.7f, 3.0f }, { Type::HighShelf, 10000, 0.7f, -2.0f }, { Type::LP, 18000, 0.7f, 0 } };
    }
}

struct Coef { double b0, b1, b2, a1, a2; };
Coef design (const Sec& s, double sr)
{
    const double w0 = 2.0 * M_PI * std::min<double> (s.f, sr * 0.45) / sr;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double q = std::max (0.1f, s.q);
    const double alpha = sw / (2.0 * q);
    const double A = std::pow (10.0, s.gainDb / 40.0);
    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
    switch (s.type)
    {
        case Type::HP: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case Type::LP: b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case Type::Bell:
            b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;
        case Type::LowShelf:
        {
            const double t = 2 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) - (A - 1) * cw + t); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - t);
            a0 = (A + 1) + (A - 1) * cw + t; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - t; break;
        }
        case Type::HighShelf:
        {
            const double t = 2 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) + (A - 1) * cw + t); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - t);
            a0 = (A + 1) - (A - 1) * cw + t; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - t; break;
        }
    }
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

double magDb (const Coef& c, double f, double sr)
{
    const double w = 2.0 * M_PI * f / sr;
    const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2 * w);
    const auto num = c.b0 + c.b1 * z1 + c.b2 * z2;
    const auto den = 1.0 + c.a1 * z1 + c.a2 * z2;
    return 20.0 * std::log10 (std::max (1e-9, std::abs (num / den)));
}

std::string num1 (float v)
{
    char b[32];
    std::snprintf (b, sizeof b, "%.1f", (double) std::fabs (v));
    for (char* p = b; *p; ++p) if (*p == '.') *p = ',';
    return b;
}
} // namespace

const DeviceInfo& deviceInfo (int d) { return kInfo[std::clamp (d, 0, kNumDevices - 1)]; }

float deviceGainDb (int device, float f)
{
    double g = 0.0;
    for (const auto& s : chainFor (std::clamp (device, 0, kNumDevices - 1)))
        g += magDb (design (s, 48000.0), f, 48000.0);
    return (float) g;
}

SimResult simulateDevice (const Snapshot& mix, int device)
{
    SimResult r;
    r.device = std::clamp (device, 0, kNumDevices - 1);
    if (! mix.valid)
        return r;
    const bool mono = kInfo[r.device].mono;
    for (int b = 0; b < kNumBands; ++b)
    {
        const float f = kBandCenters[b];
        const float dev = deviceGainDb (r.device, f);
        const float bw = std::clamp (mix.bandWidth[(size_t) b], 0.0f, 0.999f);
        const float ml = mono ? 10.0f * std::log10 (std::max (1e-3f, 1.0f - bw)) : 0.0f;
        r.monoLossDb[(size_t) b] = ml;
        r.changeDb[(size_t) b] = dev + ml;
        r.predicted[(size_t) b] = mix.bandDb[(size_t) b] + dev + ml;
    }
    auto meanOf = [&] (const BandArray& a, int lo, int hi)
    {
        double s = 0; int n = 0;
        for (int b = lo; b <= hi; ++b) { s += a[(size_t) b]; ++n; }
        return (float) (s / std::max (1, n));
    };
    const float midChange = meanOf (r.changeDb, kNormLo, kNormHi);
    r.lowLossDb  = meanOf (r.changeDb, 0, 8) - midChange;      // bis ca. 125 Hz
    r.highLossDb = meanOf (r.changeDb, 25, kNumBands - 1) - midChange;
    r.sideLossDb = meanOf (r.monoLossDb, kNormLo, kNormHi);
    r.valid = true;

    const std::string name = kInfo[r.device].name;
    if (r.lowLossDb < -6.0f)
        r.notes.push_back ("Auf " + name + " fehlt der Bass: unter 120 Hz " + (r.lowLossDb < -30.0f ? std::string ("über 30") : "etwa " + num1 (r.lowLossDb)) + " dB leiser im Verhältnis zu den Mitten. Wenn der Bass auch auf diesem Gerät tragen soll, sorge für Anteile bei 200 bis 500 Hz (Obertöne von Bass und 808).");
    else if (r.lowLossDb > 3.0f)
        r.notes.push_back ("Auf " + name + " wird der Bass etwa " + num1 (r.lowLossDb) + " dB lauter im Verhältnis zu den Mitten. Wenn er dort schon dröhnt, kann er auf anderen Geräten zu dünn wirken, prüfe beides.");
    if (r.highLossDb < -4.0f)
        r.notes.push_back ("Auf " + name + " sind die Höhen (ab 8 kHz) etwa " + num1 (r.highLossDb) + " dB leiser. Luft und Glanz gehen dort verloren.");
    if (mono && r.sideLossDb < -1.5f)
        r.notes.push_back ("Auf " + name + " (Mono) gehen im Mittel etwa " + num1 (r.sideLossDb) + " dB verloren, weil breite Anteile sich verrechnen. Breite Instrumente und Hall wirken dort leiser.");
    if (mono)
    {
        int worst = 0;
        for (int b = 0; b < kNumBands; ++b)
            if (r.monoLossDb[(size_t) b] < r.monoLossDb[(size_t) worst]) worst = b;
        if (r.monoLossDb[(size_t) worst] < -4.0f)
        {
            char buf[48];
            std::snprintf (buf, sizeof buf, "%d", (int) std::lround (kBandCenters[worst]));
            r.notes.push_back ("Größter Mono-Verlust bei etwa " + std::string (buf) + " Hz: " + num1 (r.monoLossDb[(size_t) worst]) + " dB. Dort Breite verringern oder das Instrument näher zur Mitte setzen.");
        }
    }
    if (r.notes.empty())
        r.notes.push_back ("Auf " + name + " bleibt die Balance deines Mixes im Wesentlichen erhalten.");
    return r;
}

void DeviceFilter::prepare (double s) { sr = s; rebuild(); reset(); }
void DeviceFilter::setDevice (int d) { if (d != dev) { dev = d; rebuild(); reset(); } }
void DeviceFilter::reset() { for (auto& b : chain) { b.z1[0] = b.z1[1] = b.z2[0] = b.z2[1] = 0; } }

void DeviceFilter::rebuild()
{
    chain.clear();
    if (dev < 0 || dev >= kNumDevices)
        return;
    for (const auto& s : chainFor (dev))
    {
        const auto c = design (s, sr);
        Bq q; q.b0 = c.b0; q.b1 = c.b1; q.b2 = c.b2; q.a1 = c.a1; q.a2 = c.a2;
        chain.push_back (q);
    }
}

void DeviceFilter::process (float* l, float* r, int n)
{
    if (dev < 0 || chain.empty())
        return;
    const bool mono = kInfo[dev].mono;
    if (mono)
        for (int i = 0; i < n; ++i) { const float m = 0.5f * (l[i] + r[i]); l[i] = r[i] = m; }
    for (int ch = 0; ch < 2; ++ch)
    {
        float* x = ch == 0 ? l : r;
        for (auto& q : chain)
            for (int i = 0; i < n; ++i)
            {
                const double in = x[i];
                const double out = q.b0 * in + q.z1[ch];
                q.z1[ch] = q.b1 * in - q.a1 * out + q.z2[ch];
                q.z2[ch] = q.b2 * in - q.a2 * out;
                x[i] = (float) out;
            }
    }
}
} // namespace afg
