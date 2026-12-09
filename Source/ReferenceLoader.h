#pragma once
#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include "Analyzer.h"

// Ein geladener Referenzsong (komplett im Speicher, damit er direkt neben dem eigenen Mix abspielbar ist).
struct RefData
{
    juce::AudioBuffer<float> audio;     // immer 2 Kanäle
    double sampleRate = 44100.0;
    juce::String name;
    juce::String path;
    afg::Snapshot snap;                 // Messung des Referenzsongs
    std::vector<float> overview;        // min/max-Paare für die Wellenform-Anzeige

    double lengthSeconds() const { return sampleRate > 0 ? audio.getNumSamples() / sampleRate : 0.0; }
};

namespace ReferenceLoader
{
using Progress = std::function<void (float)>;

// Beide Funktionen sind für einen Hintergrund-Thread gedacht (sie dauern ein paar Sekunden).
std::shared_ptr<RefData> load (const juce::File& file, juce::AudioFormatManager& formats,
                               const std::atomic<bool>& cancel, const Progress& progress = {},
                               juce::String* error = nullptr);

bool measure (const juce::File& file, juce::AudioFormatManager& formats, afg::Snapshot& result,
              const std::atomic<bool>& cancel, const Progress& progress = {}, juce::String* error = nullptr);
} // namespace ReferenceLoader
