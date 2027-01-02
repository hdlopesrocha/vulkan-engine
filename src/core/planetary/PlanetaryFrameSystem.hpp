#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/planetary/CelestialBodyState.hpp"
#include "src/core/planetary/PlanetaryReferenceFrame.hpp"
#include "src/core/planetary/PlanetaryRigidTransform.hpp"
#include "src/core/planetary/PlanetaryTangentAnchor.hpp"

class PlanetaryRenderOrigin;

// Complete double-precision reference-frame graph for Earth and Moon. Every
// physical frame resolves through explicit frame-to-astronomical rigid
// transforms; changing frame never moves an object because transforms are
// composed/inverted rather than accumulated incrementally.
class PlanetaryFrameSystem {
public:
    static constexpr double kOrientationTolerance = 1e-9;

    PlanetaryFrameSystem();

    void setEarth(const CelestialBodyState& state);
    void setMoon(const CelestialBodyState& state);
    const CelestialBodyState& earth() const { return earth_; }
    const CelestialBodyState& moon() const { return moon_; }
    const CelestialBodyState& body(PlanetaryBodyId id) const;
    void setLocalTangentAnchor(const PlanetaryTangentAnchor& anchor);
    const PlanetaryTangentAnchor& localTangentAnchor() const { return localTangentAnchor_; }

    bool validate(std::string* error = nullptr) const;

    // Resolves frame <-> astronomical inertial. LocalTangent uses anchorOverride
    // when non-null, otherwise the configured local tangent anchor.
    // CameraRelative requires a non-null renderOrigin (translation-only frame).
    bool frameToAstronomical(PlanetaryReferenceFrame frame,
                             const PlanetaryTangentAnchor* anchorOverride = nullptr,
                             const PlanetaryRenderOrigin* renderOrigin = nullptr,
                             PlanetaryRigidTransform* out = nullptr) const;
    bool astronomicalToFrame(PlanetaryReferenceFrame frame,
                             const PlanetaryTangentAnchor* anchorOverride = nullptr,
                             const PlanetaryRenderOrigin* renderOrigin = nullptr,
                             PlanetaryRigidTransform* out = nullptr) const;

    bool framePositionToAstronomical(
        PlanetaryReferenceFrame frame, const glm::dvec3& position,
        glm::dvec3& out, const PlanetaryTangentAnchor* anchorOverride = nullptr,
        const PlanetaryRenderOrigin* renderOrigin = nullptr) const;
    bool astronomicalPositionToFrame(
        PlanetaryReferenceFrame frame, const glm::dvec3& astronomicalPosition,
        glm::dvec3& out, const PlanetaryTangentAnchor* anchorOverride = nullptr,
        const PlanetaryRenderOrigin* renderOrigin = nullptr) const;

    bool frameOrientationToAstronomical(
        PlanetaryReferenceFrame frame, const glm::dquat& orientation,
        glm::dquat& out, const PlanetaryTangentAnchor* anchorOverride = nullptr) const;
    bool astronomicalOrientationToFrame(
        PlanetaryReferenceFrame frame, const glm::dquat& orientation,
        glm::dquat& out, const PlanetaryTangentAnchor* anchorOverride = nullptr) const;

    bool transformPosition(PlanetaryReferenceFrame from, const glm::dvec3& fromPosition,
                           PlanetaryReferenceFrame to, glm::dvec3& out,
                           const PlanetaryTangentAnchor* fromAnchor = nullptr,
                           const PlanetaryTangentAnchor* toAnchor = nullptr,
                           const PlanetaryRenderOrigin* renderOrigin = nullptr) const;
    bool transformOrientation(PlanetaryReferenceFrame from, const glm::dquat& fromOrientation,
                              PlanetaryReferenceFrame to, glm::dquat& out,
                              const PlanetaryTangentAnchor* fromAnchor = nullptr,
                              const PlanetaryTangentAnchor* toAnchor = nullptr) const;
    bool transformRigid(PlanetaryReferenceFrame from,
                        const PlanetaryRigidTransform& fromTransform,
                        PlanetaryReferenceFrame to,
                        PlanetaryRigidTransform& out,
                        const PlanetaryTangentAnchor* fromAnchor = nullptr,
                        const PlanetaryTangentAnchor* toAnchor = nullptr,
                        const PlanetaryRenderOrigin* renderOrigin = nullptr) const;

    bool tangentFrameToAstronomical(const PlanetaryTangentAnchor& anchor,
                                    PlanetaryRigidTransform* out) const;
    bool bodyFixedOriginAstronomical(PlanetaryBodyId body, glm::dvec3& out) const;

private:
    CelestialBodyState earth_;
    CelestialBodyState moon_;
    PlanetaryTangentAnchor localTangentAnchor_;
};
