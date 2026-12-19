#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

// Local normalized SDF lattice on [0,1]^3. The volume is the common input to
// the Fourier, wavelet, low-rank, symbol and progressive compressors. Missing
// or non-finite samples are treated as unknown by sample().
class SdfVolume {
public:
    SdfVolume() = default;
    explicit SdfVolume(int resolution, float fill = 0.0f);

    int resolution() const { return resolution_; }
    bool empty() const { return samples_.empty(); }
    bool valid() const { return resolution_ >= 2 && samples_.size() ==
        static_cast<size_t>(resolution_) * resolution_ * resolution_; }

    size_t sampleCount() const { return samples_.size(); }
    size_t memoryBytes() const { return samples_.size() * sizeof(float); }

    float& at(int x, int y, int z);
    float at(int x, int y, int z) const;
    void set(int x, int y, int z, float value) { at(x, y, z) = value; }
    float sample(const glm::vec3& local) const;
    void fill(float value);
    void resampleFrom(const SdfVolume& source);

    float maxAbsFinite() const;
    bool hasSurface() const;
    uint64_t deterministicHash() const;

    const std::vector<float>& samples() const { return samples_; }
    std::vector<float>& samples() { return samples_; }

private:
    int resolution_ = 0;
    std::vector<float> samples_;
};
