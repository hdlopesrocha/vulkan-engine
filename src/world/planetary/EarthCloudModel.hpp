#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/world/planetary/EarthAtmosphereFrame.hpp"

// CPU deterministic spherical Earth cloud model. Evaluates layered procedural
// clouds directly in planet-fixed spherical coordinates (continuous 3D noise on
// the sphere, no flat plane, no baked global volume), with Earth rotation
// applied by rotating the inertial sample direction into planet-fixed axes.
// Mirrors the GPU shader model conceptually for tests and diagnostics.
class EarthCloudModel {
public:
    static glm::dvec3 directionFromLatLon(double latitudeDeg, double longitudeDeg);
    static glm::dvec2 latLonFromDirection(const glm::dvec3& direction);
    static glm::dvec3 rotateAroundY(const glm::dvec3& direction, double angleRad);
    static glm::dvec3 planetFixedFromInertialDirection(
        const glm::dvec3& inertialDirection,
        const glm::dquat& planetFixedToAstronomical);

    static double valueNoise(const glm::dvec3& p);
    static double fbm(const glm::dvec3& p, int octaves);
    static double weatherMod(const glm::dvec3& planetFixedDirection,
                             const EarthAtmosphereFrame& frame);
    static double verticalProfile(const EarthCloudLayerParameters& layer,
                                  double height01);

    static double layerDensityAt(const glm::dvec3& pointPlanetFixed,
                                 int layerIndex,
                                 const EarthAtmosphereFrame& frame);
    static double densityAt(const glm::dvec3& pointPlanetFixed,
                            const EarthAtmosphereFrame& frame,
                            int* dominantLayer = nullptr);
    static double densityAtInertialPoint(
        const glm::dvec3& pointPlanetFixedOrigin,
        const glm::dquat& planetFixedToAstronomical,
        const EarthAtmosphereFrame& frame,
        int* dominantLayer = nullptr);
    static double opticalDepthAlongRay(const glm::dvec3& originPlanetFixed,
                                       const glm::dvec3& direction,
                                       const EarthAtmosphereFrame& frame,
                                       int steps = 48);
    static double transmittanceAlongRay(const glm::dvec3& originPlanetFixed,
                                        const glm::dvec3& direction,
                                        const EarthAtmosphereFrame& frame,
                                        int steps = 48);
    static double sunTransmittanceAt(const glm::dvec3& pointPlanetFixed,
                                     const glm::dvec3& sunDirectionPlanetFixed,
                                     const EarthAtmosphereFrame& frame,
                                     int steps = 4);
};
