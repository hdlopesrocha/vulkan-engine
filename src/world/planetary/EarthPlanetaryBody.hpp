#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/planetary/CelestialBodyState.hpp"
#include "src/core/planetary/PlanetaryBodyId.hpp"
#include "src/core/planetary/PlanetaryGeodeticCoordinate.hpp"
#include "src/core/planetary/PlanetaryRigidTransform.hpp"
#include "src/world/planetary/EarthGlobalRepresentation.hpp"
#include "src/world/planetary/EarthTerrainParameters.hpp"

// Persistent Earth planetary body: stable identity (`earth`), ~6,371 km
// reference radius, planet-fixed physical coordinates, independent body-fixed
// orientation and spin rotation state, and the always-available Level-A global
// spherical representation. Astronomical position, orientation and rotation
// are separate from terrain/global data: updating any body transform never
// rebuilds, clears or re-evaluates the global map or an octree.
class EarthPlanetaryBody {
public:
    static constexpr const char* kPersistentBodyId = "earth";
    static constexpr double kDefaultSpinRateRadPerSec = 7.2921159e-5;

    EarthPlanetaryBody();
    explicit EarthPlanetaryBody(const EarthTerrainParameters& parameters);

    // ── Stable identity / global representation ───────────────────────────
    const char* persistentBodyId() const { return kPersistentBodyId; }
    PlanetaryBodyId bodyId() const { return PlanetaryBodyId::Earth; }
    double radiusMeters() const { return state_.radiusMeters; }
    const EarthTerrainParameters& parameters() const { return parameters_; }
    const EarthGlobalRepresentation& global() const { return global_; }
    EarthGlobalRepresentation& global() { return global_; }
    std::string worldId() const { return global_.worldId(); }
    std::uint64_t worldIdHash() const { return global_.worldIdHash(); }

    // ── Physical body state (separate from terrain) ───────────────────────
    void setBodyState(const CelestialBodyState& state);
    const CelestialBodyState& bodyState() const { return state_; }
    void setCentreAstronomical(const glm::dvec3& centre);
    const glm::dvec3& centreAstronomical() const {
        return state_.centreAstronomical;
    }
    void setOrientation(const glm::dquat& baseBodyFixedToAstronomical);
    const glm::dquat& orientation() const {
        return state_.bodyFixedToAstronomical;
    }
    const glm::dquat& baseOrientation() const { return baseOrientation_; }

    // Rotation state about the planet-fixed +Y spin axis, composed after the
    // base orientation: R(astronomical <- bodyFixed) = base * R_y(angle).
    void setRotationState(double angleRad, double rateRadPerSec);
    void setRotationAngle(double angleRad);
    void setRotationRate(double rateRadPerSec);
    void advanceRotation(double deltaSeconds);
    double rotationAngleRad() const { return spinAngleRad_; }
    double rotationRateRadPerSec() const { return rotationRateRadPerSec_; }
    glm::dquat orientationAtTime(double seconds) const;
    CelestialBodyState bodyStateAtTime(double seconds) const;

    // ── Frame transforms (double precision) ───────────────────────────────
    PlanetaryRigidTransform planetFixedToAstronomical() const;
    PlanetaryRigidTransform astronomicalToPlanetFixed() const;
    glm::dvec3 astronomicalPointFromPlanetFixed(const glm::dvec3& fixed) const;
    glm::dvec3 planetFixedPointFromAstronomical(const glm::dvec3& astro) const;
    glm::dquat astronomicalOrientationFromPlanetFixed(
        const glm::dquat& fixedOrientation) const;
    glm::dquat planetFixedOrientationFromAstronomical(
        const glm::dquat& astroOrientation) const;
    glm::dvec3 astronomicalPointFromGeodetic(
        const PlanetaryGeodeticCoordinate& coordinate) const;
    PlanetaryGeodeticCoordinate geodeticFromAstronomical(
        const glm::dvec3& astronomicalPoint) const;
    PlanetaryGeodeticCoordinate geodeticFromPlanetFixed(
        const glm::dvec3& planetFixedPoint) const;

private:
    void syncStateOrientation();

    EarthTerrainParameters parameters_{};
    EarthGlobalRepresentation global_;
    CelestialBodyState state_;
    glm::dquat baseOrientation_{1.0, 0.0, 0.0, 0.0};
    double spinAngleRad_ = 0.0;
    double rotationRateRadPerSec_ = kDefaultSpinRateRadPerSec;
};
