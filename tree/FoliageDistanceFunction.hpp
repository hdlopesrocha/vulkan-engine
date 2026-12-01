#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

#include <stb/stb_perlin.h>

#include "../math/geometry/BoundingSphere.hpp"
#include "../sdf/core/SignedDistanceFunction.hpp"
#include "TreeParameters.hpp"

namespace tree {

// One foliage volume as an SDF: an oriented, tapered leaf-ish blob whose
// surface is displaced by a selectable function. The volume is defined around
// a branch in the generator's normalized space and transformed to world space
// by the same model as the branch capsules.
class FoliageDistanceFunction : public SignedDistanceFunction {
public:
    FoliageDistanceFunction(const glm::vec3& centerLocal,
                            const glm::vec3& axisX,
                            const glm::vec3& axisY,
                            const glm::vec3& axisZ,
                            float halfX, float halfY, float halfZ,
                            const FoliageParameters& params,
                            const Transformation& model,
                            float bias = 0.0f)
        : SignedDistanceFunction(centerLocal + model.translate, model),
          center_(centerLocal),
          axisX_(glm::normalize(axisX)),
          axisY_(glm::normalize(axisY)),
          axisZ_(glm::normalize(axisZ)),
          halfX_(std::max(halfX, 1e-4f)),
          halfY_(std::max(halfY, 1e-4f)),
          halfZ_(std::max(halfZ, 1e-4f)),
          shape_(params.shape),
          bump_(params.bump),
          bumpFrequency_(params.bumpFrequency),
          bumpRotation_(glm::radians(params.bumpRotationDeg)),
          seed_(static_cast<float>(params.seed) * 0.137f),
          amplitude_(std::max(params.bumpAmplitude, 0.0f)) {
        m_sphere = getSphere(model, bias);
    }

    float distance(const glm::vec3& p) const override {
        // World -> model space (uniform scale + translation), then into the
        // volume's local branch frame.
        glm::vec3 pos = p - m_model.translate;
        pos = glm::inverse(m_model.quaternion) * pos;
        const glm::vec3 q = pos / m_model.scale;

        const glm::vec3 local = q - center_;
        const float ux = glm::dot(local, axisX_) / halfX_;
        const float uy = glm::dot(local, axisY_) / halfY_;
        const float uz = glm::dot(local, axisZ_) / halfZ_;

        // Base volume: an ellipsoid. The standard ellipsoid approximation is
        // a conservative (under-estimated) distance for elongated axes, which
        // is exactly what the octree's centre-based culling needs.
        const float minHalf = std::min({halfX_, halfY_, halfZ_});
        const float ends = std::sqrt(std::max(0.0f, 1.0f - ux * ux));
        float d = (glm::length(glm::vec3(ux, uy, uz)) - 1.0f) * minHalf;

        // Leaf silhouette: add to the distance near the ends (which shrinks
        // the volume there) to make pointed tips, and carve radial notches
        // for lobed leaves. The base ellipsoid approximation is conservative
        // enough that the small added carve cannot over-estimate the bound.
        float carve = 0.0f;
        switch (shape_) {
            case FoliageShape::Elliptic:
                carve = 0.50f * (1.0f - ends);
                break;
            case FoliageShape::Lanceolate:
                carve = 0.90f * (1.0f - ends);
                break;
            case FoliageShape::Lobed: {
                const float angle = std::atan2(uz, uy);
                const float lobes = 0.5f * (1.0f + std::cos(5.0f * angle));
                carve = 0.45f * (1.0f - ends) + 0.35f * lobes;
                break;
            }
            case FoliageShape::Needle:
                carve = 1.20f * (1.0f - ends);
                break;
            case FoliageShape::Round:
            default:
                break;
        }
        d += carve * halfY_;

        if (bump_ != FoliageBump::None && amplitude_ > 0.0f) {
            // Bump direction relative to the branch: local X is the branch,
            // so the default (0) bumps out of the leaf face and 90 degrees
            // bumps out of the leaf edge.
            const glm::vec3 bumpDir(0.0f, std::sin(bumpRotation_),
                                    std::cos(bumpRotation_));
            glm::vec3 n(ux, uy, uz);
            const float nLen = glm::length(n);
            const float w = nLen > 1e-6f
                                ? glm::clamp(glm::dot(n / nLen, bumpDir), -1.0f, 1.0f)
                                : 0.0f;
            d -= evalBump(w, glm::vec3(ux, uy, uz)) * amplitude_ * minHalf;
        }

        const float minScale = std::min({m_model.scale.x, m_model.scale.y,
                                         m_model.scale.z});
        return d * minScale;
    }

    BoundingSphere getSphere(const Transformation& model, float bias) const override {
        const glm::vec3 center = model.translate +
            model.quaternion * (model.scale * center_);
        const float maxHalf = std::max({halfX_, halfY_, halfZ_});
        return BoundingSphere(center,
                              glm::length(model.scale) * maxHalf *
                                  (1.0f + amplitude_) + bias);
    }

private:
    float evalBump(float w, const glm::vec3& local) const {
        switch (bump_) {
            case FoliageBump::Perlin: {
                const float f = bumpFrequency_;
                return stb_perlin_noise3(
                    local.x * f + seed_, local.y * f + seed_ * 0.7f,
                    local.z * f + seed_ * 1.3f, 0, 0, 0);
            }
            case FoliageBump::Sine:
                return std::sin(w * bumpFrequency_ * 6.28318530718f + seed_);
            case FoliageBump::Saw: {
                const float t = (w * 0.5f + 0.5f) * bumpFrequency_;
                return 2.0f * (t - std::floor(t)) - 1.0f;
            }
            case FoliageBump::Decay:
                return 2.0f * std::exp(-bumpFrequency_ * (1.0f - w)) - 1.0f;
            case FoliageBump::Bell:
                return 2.0f * std::exp(-bumpFrequency_ * bumpFrequency_ * w * w) - 1.0f;
            case FoliageBump::Spikes: {
                const float s = std::sin(w * bumpFrequency_ * 3.14159265359f +
                                         seed_);
                return 2.0f * std::pow(std::abs(s), 8.0f) - 1.0f;
            }
            case FoliageBump::None:
            default:
                return 0.0f;
        }
    }

    glm::vec3 center_;
    glm::vec3 axisX_;
    glm::vec3 axisY_;
    glm::vec3 axisZ_;
    float halfX_;
    float halfY_;
    float halfZ_;
    FoliageShape shape_;
    FoliageBump bump_;
    float bumpFrequency_;
    float bumpRotation_;
    float seed_;
    float amplitude_;
};

} // namespace tree
