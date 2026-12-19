#pragma once

#include <string>
#include <vector>

// Decodes imported audio files through the optional FFmpeg dependency (the
// same libav* probe used by VideoTextureService) and extracts display waveform
// peaks. Without FFmpeg the functions report unavailable with an error.
class AudioClipDecoder {
public:
    static bool ffmpegAvailable();

    // Decodes `path` to interleaved stereo float PCM at targetSampleRate.
    static bool decodeStereo(const std::string& path, int targetSampleRate,
                             std::vector<float>& interleavedStereo,
                             double& durationSeconds, std::string* error);

    // Computes `buckets` normalized [0,1] peak values for timeline drawing and
    // reports the source duration.
    static bool extractWaveform(const std::string& path, int buckets,
                                std::vector<float>& peaks,
                                double& durationSeconds, std::string* error);
};
