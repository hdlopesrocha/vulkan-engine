#pragma once

#include <glm/glm.hpp>

#include "src/world/weather/AtmosphereSettings.hpp"

// CPU double-precision spherical Earth atmosphere model. Mirrors the GPU
// analytic model in shaders/includes/weather/EarthAtmosphere.glsl:
// exponential Rayleigh/Mie layers + Gaussian ozone absorption + visibility
// haze, wavelength-dependent extinction, curved spherical shells, view/sun
// optical depth, transmittance and single scattering with a bounded practical
// multiple-scattering approximation. Pure and deterministic (no state/caches).
class EarthAtmosphereModel {
public:
    struct Medium {
        double planetRadiusMeters = 6371000.0;
        double topAltitudeMeters = 100000.0;
        double scaleHeightRayleigh = 8000.0;
        double scaleHeightMie = 1200.0;
        double ozoneCenterMeters = 25000.0;
        double ozoneHalfWidthMeters = 15000.0;
        glm::dvec3 betaRayleigh{0.0};
        glm::dvec3 betaMie{0.0};
        glm::dvec3 betaOzone{0.0};
        glm::dvec3 betaHaze{0.0};
        double mieAnisotropy = 0.76;
        double multipleScattering = 0.35;
        double skyExposure = 1.0;
        double atmosphereDensityScale = 1.0;
        double visibilityKm = 25.0;
        double cloudAtmosphereAttenuation = 1.0;
    };

    struct RaySegment {
        bool hitsGround = false;
        double groundT = -1.0;
        bool hitsAtmosphere = false;
        double enterT = 0.0;
        double exitT = 0.0;
        double pathLength = 0.0;
    };

    static Medium buildMedium(const AtmosphereSettings& settings,
                              float densityScale = 1.0f,
                              float visibilityKmOverride = -1.0f,
                              float hazeScale = 1.0f,
                              double planetRadiusMeters = 6371000.0);

    static bool intersectSphere(const glm::dvec3& origin,
                                const glm::dvec3& direction,
                                double radius, double& tNear, double& tFar);
    static RaySegment raySegment(const glm::dvec3& origin,
                                 const glm::dvec3& direction,
                                 const Medium& medium);

    static double rayleighDensity(double altitudeMeters, const Medium& medium);
    static double mieDensity(double altitudeMeters, const Medium& medium);
    static double ozoneDensity(double altitudeMeters, const Medium& medium);
    static glm::dvec3 extinctionAtAltitude(double altitudeMeters,
                                           const Medium& medium);

    static double rayleighPhase(double cosTheta);
    static double miePhase(double cosTheta, double g);

    static glm::dvec3 opticalDepthSegment(const glm::dvec3& origin,
                                          const glm::dvec3& direction,
                                          double tStart, double tEnd,
                                          const Medium& medium, int steps);
    static glm::dvec3 opticalDepth(const glm::dvec3& origin,
                                   const glm::dvec3& direction,
                                   const Medium& medium, int steps = 32,
                                   double maxDistance = -1.0);
    static glm::dvec3 transmittance(const glm::dvec3& origin,
                                    const glm::dvec3& direction,
                                    const Medium& medium, int steps = 32,
                                    double maxDistance = -1.0);
    static glm::dvec3 sunTransmittance(const glm::dvec3& point,
                                       const glm::dvec3& sunDirection,
                                       const Medium& medium, int steps = 16);
    static glm::dvec3 scatter(const glm::dvec3& origin,
                              const glm::dvec3& direction,
                              const glm::dvec3& sunDirection,
                              const glm::vec3& sunColor, double sunIntensity,
                              const Medium& medium, int steps = 20,
                              int sunSteps = 8, double maxDistance = -1.0);
};
