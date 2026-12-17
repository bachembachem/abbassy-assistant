#pragma once
// Geräte-Simulation: Näherungskurven typischer Abhörgeräte (Auto, Handy, Strandbox, Overears, Club/PA).
// Keine Messung echter Geräte, nur typische Richtung. Ohne JUCE, damit testbar.
#include <string>
#include <vector>

#include "Analyzer.h"

namespace afg
{
constexpr int kNumDevices = 5;

struct DeviceInfo
{
    const char* name;     // Anzeigename (UTF-8)
    const char* note;     // kurze Beschreibung der Näherung
    bool mono;            // spielt effektiv Mono (Seitenanteil geht verloren)
};
const DeviceInfo& deviceInfo (int device);

// Betragsgang des Geräts in dB bei f Hz (Filterkette, ohne Mono-Effekt)
float deviceGainDb (int device, float freqHz);

struct SimResult
{
    bool valid = false;
    int device = 0;
    BandArray predicted = makeBandArray (kDbFloor);   // Spektrum nach dem Gerät (dB)
    BandArray changeDb  = makeBandArray (0.0f);       // predicted - original (nur Gerät + Mono)
    BandArray monoLossDb = makeBandArray (0.0f);      // reiner Mono-Verlust je Band (<= 0)
    float lowLossDb = 0.0f;    // Bass (25-120 Hz) im Verhältnis zur Mitte (Bänder 125 Hz - 6,3 kHz)
    float highLossDb = 0.0f;   // Höhen (ab 8 kHz) im Verhältnis zur Mitte
    float sideLossDb = 0.0f;   // mittlerer Mono-Verlust 125 Hz - 6,3 kHz
    std::vector<std::string> notes;   // Aussagen auf Deutsch
};

SimResult simulateDevice (const Snapshot& mix, int device);

// Echtzeit-Filter fürs Probehören (nur zum Hören, nie für den Export)
class DeviceFilter
{
public:
    void prepare (double sampleRate);
    void setDevice (int device);           // -1 = aus
    int  device() const { return dev; }
    void process (float* l, float* r, int numSamples);
    void reset();

private:
    struct Bq { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] = { 0, 0 }, z2[2] = { 0, 0 }; };
    double sr = 48000.0;
    int dev = -1;
    std::vector<Bq> chain;
    void rebuild();
};
} // namespace afg
