#include "src/world/planetary/MoonToEarthJourney.hpp"

#include <cmath>

#include <glm/gtc/quaternion.hpp>

#include "src/world/weather/MoonRuntime.hpp"
#include "src/world/weather/MoonSettings.hpp"

static_assert(kMoonPhysicalRadiusMeters == 1737400.0,
              "Moon physical radius must remain 1737.4 km");
static_assert(kEarthPhysicalRadiusMeters == 6371000.0,
              "Earth initial spherical radius must remain 6371 km");
static_assert(std::fabs(kMoonRadiusKm * 1000.0 - kMoonPhysicalRadiusMeters) < 0.1,
              "MoonSettings kMoonRadiusKm and core Moon radius disagree");

namespace {
bool finiteVec3(const glm::dvec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
bool finiteQuat(const glm::dquat& q) {
    if (!std::isfinite(q.w) || !std::isfinite(q.x) ||
        !std::isfinite(q.y) || !std::isfinite(q.z))
        return false;
    const double norm = std::sqrt(q.w * q.w + q.x * q.x +
                                  q.y * q.y + q.z * q.z);
    return std::isfinite(norm) && norm > 1e-9;
}
} // namespace

CelestialBodyState MoonToEarthJourney::moonBodyState(
    const weather::MoonRuntime& runtime, const Configuration& config) {
    const glm::dvec3 centre = config.earthCentreAstronomical +
                              runtime.relativeEarthCentredMeters;
    return CelestialBodyState::moon(centre, config.moonOrientation);
}

CelestialBodyState MoonToEarthJourney::earthBodyState(
    const Configuration& config) {
    return CelestialBodyState::earth(config.earthCentreAstronomical,
                                     config.earthOrientation);
}

void MoonToEarthJourney::configureFrameSystem(
    PlanetaryFrameSystem& frames, const weather::MoonRuntime& runtime,
    const Configuration& config) {
    frames.setEarth(earthBodyState(config));
    frames.setMoon(moonBodyState(runtime, config));
    frames.setLocalTangentAnchor(
        PlanetaryTangentAnchor(PlanetaryBodyId::Earth, config.earthDestination));
}

PlanetaryCameraTrajectory MoonToEarthJourney::buildTrajectory(
    const weather::MoonRuntime& runtime, const Configuration& config,
    std::string* error) {
    PlanetaryCameraTrajectory trajectory;
    trajectory.enabled = true;
    PlanetaryFrameSystem frames;
    configureFrameSystem(frames, runtime, config);
    const CelestialBodyState earth = frames.earth();
    const CelestialBodyState moon = frames.moon();
    for (double t : config.stageTimesSeconds) {
        if (!std::isfinite(t) || t < 0.0) {
            if (error) *error = "journey stage times must be finite and non-negative";
            return trajectory;
        }
    }
    for (std::size_t i = 1; i < config.stageTimesSeconds.size(); ++i) {
        if (!(config.stageTimesSeconds[i] > config.stageTimesSeconds[i - 1]))
            { if (error) *error = "journey stage times must be strictly increasing";
              return trajectory; }
    }
    if (!(config.lunarLiftoffAltitudeMeters > 0.0) ||
        !(config.cruiseDistanceFromMoonMeters > 0.0) ||
        !(config.earthApproachAltitudeMeters > 0.0) ||
        !(config.localApproachAltitudeMeters > 0.0)) {
        if (error) *error = "journey altitudes/distances must be positive";
        return trajectory;
    }
    if (!std::isfinite(config.lunarLiftoffAltitudeMeters) ||
        !std::isfinite(config.cruiseDistanceFromMoonMeters) ||
        !std::isfinite(config.earthApproachAltitudeMeters) ||
        !std::isfinite(config.localApproachAltitudeMeters)) {
        if (error) *error = "journey altitudes/distances must be finite";
        return trajectory;
    }
    if (!finiteVec3(config.earthCentreAstronomical) ||
        !finiteQuat(config.earthOrientation) ||
        !finiteQuat(config.moonOrientation)) {
        if (error) *error = "journey body state is invalid";
        return trajectory;
    }
    if (!config.lunarStart.isValid() ||
        !(std::fabs(config.lunarStart.planetRadiusMeters -
                    kMoonPhysicalRadiusMeters) <= 1e-6)) {
        if (error) *error = "journey lunarStart must use the Moon physical radius";
        return trajectory;
    }
    if (!config.earthDestination.isValid() ||
        !(std::fabs(config.earthDestination.planetRadiusMeters -
                    kEarthPhysicalRadiusMeters) <= 1e-6)) {
        if (error) *error = "journey earthDestination must use the Earth physical radius";
        return trajectory;
    }
    if (!finiteVec3(config.localSurfacePosition)) {
        if (error) *error = "journey localSurfacePosition must be finite";
        return trajectory;
    }

    const PlanetaryTangentAnchor lunarAnchor(PlanetaryBodyId::Moon,
                                             config.lunarStart);
    const PlanetaryGeodeticCoordinate lunarCoord = config.lunarStart;
    const glm::dvec3 lunarSurface = lunarCoord.toPlanetFixed();
    const glm::dmat3 lunarBasis = lunarCoord.tangentBasis();
    const glm::dvec3 lunarUp = lunarBasis * glm::dvec3(0.0, 1.0, 0.0);
    const glm::dvec3 lunarLiftoff = lunarSurface +
        lunarUp * config.lunarLiftoffAltitudeMeters;
    const glm::dvec3 earthCentreMoonFixed =
        moon.bodyFixedPointFromAstronomical(earth.centreAstronomical);
    const PlanetaryGeodeticCoordinate earthDestination = config.earthDestination;
    const PlanetaryTangentAnchor earthAnchor(PlanetaryBodyId::Earth,
                                             config.earthDestination);
    const glm::dmat3 earthBasis = earthDestination.tangentBasis();
    const glm::dvec3 earthNorth = earthBasis * glm::dvec3(0.0, 0.0, 1.0);
    const glm::dvec3 earthDestinationFixed = earthDestination.toPlanetFixed();
    const glm::dvec3 earthApproachFixed =
        PlanetaryGeodeticCoordinate(
            earthDestination.latitudeDeg, earthDestination.longitudeDeg,
            earthDestination.elevationMeters + config.earthApproachAltitudeMeters,
            earthDestination.planetRadiusMeters).toPlanetFixed();

    const glm::dvec3 moonToEarth = earth.centreAstronomical - moon.centreAstronomical;
    const double moonToEarthLength = glm::length(moonToEarth);
    if (!std::isfinite(moonToEarthLength) || moonToEarthLength <= 1e-6) {
        if (error) *error = "degenerate Earth-Moon body centres";
        return trajectory;
    }
    const glm::dvec3 cruiseDirection = moonToEarth / moonToEarthLength;
    const glm::dvec3 cruiseAstronomical = moon.centreAstronomical +
        cruiseDirection * (moon.radiusMeters + config.cruiseDistanceFromMoonMeters);
    if (!finiteVec3(cruiseAstronomical)) {
        if (error) *error = "degenerate journey cruise position";
        return trajectory;
    }

    const double baseFov = config.fovDegrees;
    const double times[6] = {
        config.stageTimesSeconds[0], config.stageTimesSeconds[1],
        config.stageTimesSeconds[2], config.stageTimesSeconds[3],
        config.stageTimesSeconds[4], config.stageTimesSeconds[5]};

    PlanetaryTrajectoryKey stageA = PlanetaryTrajectoryKey::fromLookAt(
        times[0], PlanetaryReferenceFrame::MoonFixed, lunarSurface,
        earthCentreMoonFixed, lunarUp, baseFov - 5.0, 0.0, &lunarAnchor);
    stageA.interpolation = InterpolationMode::EaseInOut;

    PlanetaryTrajectoryKey stageB = PlanetaryTrajectoryKey::fromLookAt(
        times[1], PlanetaryReferenceFrame::MoonFixed, lunarLiftoff,
        earthCentreMoonFixed, lunarUp, baseFov - 5.0, 100.0, &lunarAnchor);
    stageB.interpolation = InterpolationMode::EaseInOut;

    PlanetaryTrajectoryKey stageC = PlanetaryTrajectoryKey::fromLookAt(
        times[2], PlanetaryReferenceFrame::AstronomicalInertial, cruiseAstronomical,
        earth.centreAstronomical, glm::dvec3(0.0, 1.0, 0.0),
        baseFov - 10.0, 1200.0);
    stageC.interpolation = InterpolationMode::EaseInOut;

    PlanetaryTrajectoryKey stageD = PlanetaryTrajectoryKey::fromLookAt(
        times[3], PlanetaryReferenceFrame::EarthFixed, earthApproachFixed,
        earthDestinationFixed, earthNorth, baseFov, 600.0, &earthAnchor);
    stageD.interpolation = InterpolationMode::EaseInOut;

    PlanetaryTrajectoryKey stageE = PlanetaryTrajectoryKey::fromLookAt(
        times[4], PlanetaryReferenceFrame::LocalTangent,
        glm::dvec3(0.0, config.localApproachAltitudeMeters, 0.0),
        glm::dvec3(0.0, 0.0, 0.0), glm::dvec3(0.0, 0.0, 1.0),
        baseFov + 5.0, 20.0, &earthAnchor);
    stageE.interpolation = InterpolationMode::EaseInOut;

    const glm::dvec3 surfacePosition = config.localSurfacePosition;
    const glm::dvec3 surfaceLookTarget =
        surfacePosition + glm::dvec3(0.0, 0.5, 100.0);
    PlanetaryTrajectoryKey stageF = PlanetaryTrajectoryKey::fromLookAt(
        times[5], PlanetaryReferenceFrame::LocalTangent, surfacePosition,
        surfaceLookTarget, glm::dvec3(0.0, 1.0, 0.0),
        baseFov, 0.0, &earthAnchor);
    stageF.interpolation = InterpolationMode::EaseInOut;

    trajectory.addKey(stageA);
    trajectory.addKey(stageB);
    trajectory.addKey(stageC);
    trajectory.addKey(stageD);
    trajectory.addKey(stageE);
    trajectory.addKey(stageF);
    std::string validationError;
    if (!trajectory.validate(&validationError)) {
        if (error) *error = validationError;
        trajectory.keys.clear();
    }
    return trajectory;
}
