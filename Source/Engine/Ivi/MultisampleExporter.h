// Kalibre's own copy of Instant Virtual Instrument's engine (stage 6, 0199
// layer 4): the original's Core/MultisampleExporter.h (KallumS/Instant-Virtual-Instrument),
// on Kalibre's own parts (IviKf.h). Change it as the original changes.
#pragma once

#include "Instrument.h"
#include "Articulations.h"
#include "EngineSettings.h"
#include <functional>
#include <vector>

namespace kal::ivi
{

struct ExportOptions
{
    kf::File parentFolder;                  // a sub-folder named after the instrument is created here
    kf::String instrumentName = "Instrument";
    std::vector<Articulation> articulations { Articulation::Sustain };
    double sampleRate = 48000.0;
    int bitDepth = 24;
    float holdSeconds = 2.5f;                 // note length for long articulations before release
};

struct ExportResult
{
    bool ok = false;
    kf::String message;
    int filesWritten = 0;
    int clippedFiles = 0;
    kf::File sfzFile;
};

/** Bakes every zone (key x layer x round robin x articulation) to WAV files plus
    an SFZ mapping, so the generated library also works in any SFZ sampler. */
struct MultisampleExporter
{
    using Progress = std::function<bool (float)>;   // return false to cancel

    static ExportResult exportSfz (const Instrument& instrument, const EngineSettings& settings,
                                   const ExportOptions& options, const Progress& progress = {});

    /** Renders one zone offline (also used by the tests). */
    static kf::audio::Buffer<float> renderZone (const Instrument& instrument, const EngineSettings& settings,
                                                int key, int layer, int rr, Articulation art,
                                                double sampleRate, float holdSeconds);
};

} // namespace kal::ivi
