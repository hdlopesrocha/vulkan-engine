#pragma once

#include <cstddef>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/linear/LinearFeatureControlPoint.hpp"
#include "src/world/linear/LinearFeatureFrame.hpp"

// Deterministic variable-width Catmull-Rom/Hermite curve over XZ control
// points with arc-length parameterisation, stable tangents and a vertical-up
// stabilised local frame. The curve carries no height profile; profile
// construction adds Y/grade separately.
class LinearFeatureCurve {
public:
    LinearFeatureCurve() = default;
    LinearFeatureCurve(std::vector<LinearFeatureControlPoint> controlPoints,
                       float defaultWidth,
                       int subdivisionsPerSegment = 16);

    bool valid() const { return valid_; }
    const std::vector<LinearFeatureControlPoint>& controlPoints() const {
        return controlPoints_;
    }
    float lengthMeters() const { return length_; }
    std::size_t supportPointCount() const { return support_.size(); }

    const std::vector<glm::vec2>& supportPositions() const {
        return supportPositions_;
    }
    const std::vector<float>& supportDistances() const {
        return supportDistances_;
    }
    const std::vector<float>& supportWidths() const { return supportWidths_; }
    const std::vector<glm::vec3>& supportUps() const { return supportUps_; }

    // Arc-length control-point distance (cleaned control points).
    const std::vector<float>& controlPointDistances() const {
        return controlDistances_;
    }

    bool sampleAtDistance(float distance, LinearFeatureFrame& out) const;
    bool sampleNormalized(float t, LinearFeatureFrame& out) const;

    // Closest point on the sampled centreline. Returns false for invalid
    // curves/non-finite input. Output is deterministic and independent of
    // spatial query order.
    bool closestPoint(const glm::vec2& point, float& outDistance,
                      float& outLateral, float& outCenterDistance,
                      LinearFeatureFrame* outFrame = nullptr) const;

    // Signed horizontal curvature (1/m) at arc length; positive turns left.
    float curvatureAtDistance(float distance) const;

private:
    struct SupportPoint {
        glm::vec2 position{0.0f};
        float distance = 0.0f;
        float width = 6.0f;
        glm::vec3 up{0.0f, 1.0f, 0.0f};
        int segment = 0;
        float u = 0.0f;
    };

    glm::vec2 hermitePosition(int segment, float u) const;
    glm::vec2 hermiteDerivative(int segment, float u) const;
    float interpolatedWidth(int segment, float u) const;
    glm::vec3 interpolatedUp(int segment, float u) const;
    glm::vec2 segmentChord(int segment) const;
    void build();

    std::vector<LinearFeatureControlPoint> controlPoints_;
    std::vector<glm::vec2> positions_;
    std::vector<float> widths_;
    std::vector<glm::vec2> tangents_;
    std::vector<SupportPoint> support_;
    std::vector<glm::vec2> supportPositions_;
    std::vector<float> supportDistances_;
    std::vector<float> supportWidths_;
    std::vector<glm::vec3> supportUps_;
    std::vector<float> controlDistances_;
    float defaultWidth_ = 6.0f;
    float length_ = 0.0f;
    int subdivisions_ = 16;
    bool valid_ = false;
};
