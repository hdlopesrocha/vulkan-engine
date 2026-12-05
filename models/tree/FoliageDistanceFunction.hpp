#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

#include <stb/stb_perlin.h>

#include "../../math/geometry/BoundingSphere.hpp"
#include "../../sdf/core/SignedDistanceFunction.hpp"
#include "FoliageBump.hpp"
#include "FoliageParameters.hpp"
#include "FoliageShape.hpp"

namespace tree {

// One foliage volume as an SDF: an oriented leaf-shaped volume whose surface is
// displaced by a selectable function. The volume is defined around a branch in
// the generator's normalized space and transformed to world space by the same
// model as the branch capsules.
//
// The base shape is a leaf body swept around its long axis; the cross-section
// profile is shape-specific and the radial limit is additionally modulated by
// angular lobes / longitudinal scallops for the lobed leaf. Distances are
// deliberately conservative lower bounds: the octree classifies cells from
// corner samples, so under-estimating a distance only costs extra subdivision,
// while over-estimating it would punch holes in the surface.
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
          bumpFrequency_(std::clamp(params.bumpFrequency, 0.1f, 32.0f)),
          bumpRotation_(glm::radians(params.bumpRotationDeg)),
          // Include the cluster centre so neighbouring volumes do not share
          // the exact same deformation phase. Deterministic for a given tree.
          seed_(static_cast<float>(params.seed) * 0.137f +
                centerLocal.x * 17.0f + centerLocal.y * 31.0f +
                centerLocal.z * 47.0f),
          // Keep displacements bounded by the thinnest half extent. The
          // editor's 0.8 maximum then cannot fold the surface through itself
          // or inflate a cluster beyond its declared bounding sphere.
          amplitude_(std::clamp(params.bumpAmplitude, 0.0f, 1.0f)) {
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

        // The volume is the set { |ux| <= 1, radial <= profile(ux) }, where
        // radial is the normalized distance from the leaf's long axis.
        const float radial = std::sqrt(uy * uy + uz * uz);
        const float profile = leafProfile(ux, uy, uz);
        const float minHalf = std::min({halfX_, halfY_, halfZ_});

        // Both terms are conservative lower bounds on the true distance:
        //  - the axial term measures the gap to the two end planes,
        //  - the radial term measures the (under-scaled) gap to the profile.
        // Taking the maximum keeps the sign correct outside the tips while
        // under-estimating the magnitude, which is safe for the octree.
        const float axialGap = (std::abs(ux) - 1.0f) * halfX_;
        const float radialGap = (radial - profile) * minHalf;
        float d = std::max(axialGap, radialGap);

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
            // Scale by the local shape profile: a needle (profile 0.34) must
            // not receive the same absolute displacement as a round cluster
            // (profile 1), otherwise the bump would hide the needle silhouette.
            // The displacement also fades to zero at the pointed tips.
            d -= evalBump(w, glm::vec3(ux, uy, uz)) *
                 amplitude_ * minHalf * profile;
        }

        const float minScale = std::min({m_model.scale.x, m_model.scale.y,
                                         m_model.scale.z});
        return d * minScale;
    }

    BoundingSphere getSphere(const Transformation& model, float bias) const override {
        const glm::vec3 center = model.translate +
            model.quaternion * (model.scale * center_);
        // The base shape fits in the half-extent box, so the corner distance is
        // the conservative local radius. The bump can add at most
        // amplitude * minHalf <= amplitude * that radius.
        const float localRadius =
            glm::length(glm::vec3(halfX_, halfY_, halfZ_));
        // max(scale) is the operator norm of the anisotropic scale, so this
        // covers the rotated world-space box (length(scale) would be larger by
        // up to sqrt(3) and needlessly inflate the octree's work).
        const float maxScale = std::max({std::abs(model.scale.x),
                                         std::abs(model.scale.y),
                                         std::abs(model.scale.z), 1e-4f});
        return BoundingSphere(center,
                              maxScale * localRadius * (1.0f + amplitude_) +
                                  bias);
    }

private:
    // Normalized cross-section radius of the leaf at axial coordinate ux.
    // `uy`/`uz` are only used by the lobed silhouette. Every profile is zero
    // at |ux| = 1 and one at ux = 0, so the volume stays inside the declared
    // half extents.
    float leafProfile(float ux, float uy, float uz) const {
        const float ax = std::min(std::abs(ux), 1.0f);
        const float cap = std::sqrt(std::max(0.0f, 1.0f - ax * ax));

        switch (shape_) {
            case FoliageShape::Elliptic: {
                // Broad body with a linear taper to the ends: (1-u^2) is
                // quadratic near the centre but becomes pointed at the tips,
                // unlike the round sqrt(1-u^2) cap.
                const float ax2 = ax * ax;
                return (1.0f - ax2) * (1.0f + 0.35f * ax2);
            }
            case FoliageShape::Lanceolate:
                // Narrow and linearly tapered to pointed ends.
                return 0.72f * (1.0f - ax);
            case FoliageShape::Lobed: {
                // Repeated marginal indentations: three angular notches per
                // side through the flat leaf, plus longitudinal scallops.
                const float theta = std::atan2(uz, uy);
                const float edge = std::abs(std::cos(theta));
                const float wave = 0.5f + 0.5f * std::cos(6.0f * theta);
                const float notch =
                    1.0f - 0.30f * edge * edge * wave * wave * wave;
                const float scallopWave =
                    0.5f + 0.5f * std::cos(6.0f * 3.14159265359f * ux);
                const float scallop =
                    1.0f - 0.14f * scallopWave * scallopWave;
                return cap * notch * scallop;
            }
            case FoliageShape::Needle:
                // Very narrow, elongated and pointed.
                return 0.34f * (1.0f - ax);
            case FoliageShape::Round:
            default:
                // Rounded volume: the profile of an ellipsoid.
                return cap;
        }
    }

    float evalBump(float w, const glm::vec3& local) const {
        switch (bump_) {
            case FoliageBump::Perlin: {
                const float f = bumpFrequency_;
                return stb_perlin_noise3(
                    local.x * f + seed_, local.y * f + seed_ * 0.7f,
                    local.z * f + seed_ * 1.3f, 0, 0, 0);
            }
            case FoliageBump::Sine:
                // One full cycle per unit of bumpFrequency across w in
                // [-1, 1]; the old 2*pi scaling made even low frequencies
                // alias into noise at octree resolution.
                return std::sin((w * 0.5f + 0.5f) *
                                    bumpFrequency_ * 6.28318530718f +
                                seed_);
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
