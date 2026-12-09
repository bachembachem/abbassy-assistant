#include "ReferenceLoader.h"

#include <algorithm>
#include <cmath>

namespace ReferenceLoader
{
namespace
{
constexpr double kMaxSeconds = 25.0 * 60.0;   // längere Dateien werden abgelehnt (Speicher)

std::shared_ptr<RefData> run (const juce::File& file, juce::AudioFormatManager& formats, bool keepAudio,
                              afg::Snapshot& result, const std::atomic<bool>& cancel,
                              const Progress& progress, juce::String* error)
{
    auto fail = [error] (const juce::String& msg) -> std::shared_ptr<RefData>
    {
        if (error != nullptr) *error = msg;
        return nullptr;
    };

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
        return fail ("Datei kann nicht gelesen werden: " + file.getFileName()
                     + juce::String::fromUTF8 (" (unterstützt: WAV, AIFF, FLAC, MP3, M4A/AAC)"));
    if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0)
        return fail ("Die Datei ist leer: " + file.getFileName());
    if ((double) reader->lengthInSamples / reader->sampleRate > kMaxSeconds)
        return fail (juce::String::fromUTF8 ("Die Datei ist länger als 25 Minuten: ") + file.getFileName());

    const auto total = (juce::int64) reader->lengthInSamples;
    std::shared_ptr<RefData> data;
    if (keepAudio)
    {
        data = std::make_shared<RefData>();
        data->sampleRate = reader->sampleRate;
        data->audio.setSize (2, (int) total);
        data->name = file.getFileNameWithoutExtension();
        data->path = file.getFullPathName();
    }

    afg::Analyzer analyzer;
    analyzer.prepare (reader->sampleRate);

    constexpr int block = 32768;
    juce::AudioBuffer<float> tmp (2, block);
    const int channels = (int) std::min<unsigned int> (2u, reader->numChannels);

    for (juce::int64 pos = 0; pos < total; pos += block)
    {
        if (cancel.load())
            return fail ("Abgebrochen");

        const int n = (int) std::min<juce::int64> (block, total - pos);
        float* dest[2] = { tmp.getWritePointer (0), tmp.getWritePointer (1) };
        if (! reader->read (dest, channels, pos, n))
            return fail ("Lesefehler in " + file.getFileName());
        if (channels == 1)
            std::copy (dest[0], dest[0] + n, dest[1]);

        analyzer.process (dest[0], dest[1], n);
        if (keepAudio)
        {
            data->audio.copyFrom (0, (int) pos, dest[0], n);
            data->audio.copyFrom (1, (int) pos, dest[1], n);
        }
        if (progress)
            progress ((float) pos / (float) total);
    }

    result = analyzer.snapshot();
    if (! result.valid)
        return fail (juce::String::fromUTF8 ("Keine hörbare Musik gefunden in ") + file.getFileName());

    if (keepAudio)
    {
        data->snap = result;
        constexpr int columns = 900;
        data->overview.assign ((size_t) columns * 2, 0.0f);
        const int len = data->audio.getNumSamples();
        const float* l = data->audio.getReadPointer (0);
        const float* r = data->audio.getReadPointer (1);
        for (int c = 0; c < columns; ++c)
        {
            const int a = (int) ((juce::int64) len * c / columns);
            const int b = std::max (a + 1, (int) ((juce::int64) len * (c + 1) / columns));
            float lo = 0.0f, hi = 0.0f;
            const int step = std::max (1, (b - a) / 256);
            for (int i = a; i < b && i < len; i += step)
            {
                const float m = 0.5f * (l[i] + r[i]);
                lo = std::min (lo, m);
                hi = std::max (hi, m);
            }
            data->overview[(size_t) c * 2] = lo;
            data->overview[(size_t) c * 2 + 1] = hi;
        }
    }
    if (progress)
        progress (1.0f);
    return data ? data : std::make_shared<RefData>();
}
} // namespace

std::shared_ptr<RefData> load (const juce::File& file, juce::AudioFormatManager& formats,
                               const std::atomic<bool>& cancel, const Progress& progress, juce::String* error)
{
    afg::Snapshot snap;
    return run (file, formats, true, snap, cancel, progress, error);
}

bool measure (const juce::File& file, juce::AudioFormatManager& formats, afg::Snapshot& result,
              const std::atomic<bool>& cancel, const Progress& progress, juce::String* error)
{
    return run (file, formats, false, result, cancel, progress, error) != nullptr;
}
} // namespace ReferenceLoader
