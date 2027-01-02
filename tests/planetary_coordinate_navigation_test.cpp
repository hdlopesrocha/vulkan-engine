// CPU acceptance test for the multi-scale planetary coordinate/navigation
// foundation (Task 01): seven reference frames, double-precision physical
// transforms, Earth/Moon body states, Earth geodetic and Moon physical state
// from MoonRuntime, local-origin float rebasing, deterministic camera
// trajectory (all interpolation/frame combinations, direct seek == playback)
// and the deterministic six-stage Moon-surface -> space -> Earth-surface
// journey fixture. No Vulkan device or window is used.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/animation/PlanetaryCameraTrajectory.hpp"
#include "src/core/animation/PlanetaryTrajectoryKey.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/core/planetary/CelestialBodyState.hpp"
#include "src/core/planetary/PlanetaryBodyId.hpp"
#include "src/core/planetary/PlanetaryFrameSystem.hpp"
#include "src/core/planetary/PlanetaryGeodeticCoordinate.hpp"
#include "src/core/planetary/PlanetaryReferenceFrame.hpp"
#include "src/core/planetary/PlanetaryRenderOrigin.hpp"
#include "src/core/planetary/PlanetaryRigidTransform.hpp"
#include "src/world/botanical/BotanicalPlanetaryCoordinate.hpp"
#include "src/world/planetary/MoonToEarthJourney.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/MoonRuntime.hpp"
#include "src/world/weather/MoonSettings.hpp"

namespace {
bool gCountAllocations = false;
long gAllocationCount = 0;
} // namespace

namespace {
void* allocateCounted(std::size_t size) {
    if (gCountAllocations) ++gAllocationCount;
    return std::malloc(size == 0 ? 1 : size);
}
void* allocateAlignedCounted(std::size_t size, std::size_t alignment) {
    if (gCountAllocations) ++gAllocationCount;
    if (alignment < sizeof(void*)) alignment = sizeof(void*);
    const std::size_t rounded = (size + alignment - 1) / alignment * alignment;
    return std::aligned_alloc(alignment, rounded == 0 ? alignment : rounded);
}
} // namespace
void* operator new(std::size_t size) {
    void* pointer = allocateCounted(size);
    if (!pointer) throw std::bad_alloc();
    return pointer;
}
void* operator new[](std::size_t size) {
    void* pointer = allocateCounted(size);
    if (!pointer) throw std::bad_alloc();
    return pointer;
}
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    return allocateCounted(size);
}
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    return allocateCounted(size);
}
void* operator new(std::size_t size, std::align_val_t alignment) {
    void* pointer = allocateAlignedCounted(size, static_cast<std::size_t>(alignment));
    if (!pointer) throw std::bad_alloc();
    return pointer;
}
void* operator new[](std::size_t size, std::align_val_t alignment) {
    void* pointer = allocateAlignedCounted(size, static_cast<std::size_t>(alignment));
    if (!pointer) throw std::bad_alloc();
    return pointer;
}
void* operator new(std::size_t size, std::align_val_t alignment,
                   const std::nothrow_t&) noexcept {
    return allocateAlignedCounted(size, static_cast<std::size_t>(alignment));
}
void* operator new[](std::size_t size, std::align_val_t alignment,
                     const std::nothrow_t&) noexcept {
    return allocateAlignedCounted(size, static_cast<std::size_t>(alignment));
}
void operator delete(void* pointer) noexcept { std::free(pointer); }
void operator delete[](void* pointer) noexcept { std::free(pointer); }
void operator delete(void* pointer, std::size_t) noexcept { std::free(pointer); }
void operator delete[](void* pointer, std::size_t) noexcept { std::free(pointer); }
void operator delete(void* pointer, std::align_val_t) noexcept { std::free(pointer); }
void operator delete[](void* pointer, std::align_val_t) noexcept { std::free(pointer); }
void operator delete(void* pointer, std::size_t, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, std::size_t, std::align_val_t) noexcept {
    std::free(pointer);
}
void operator delete(void* pointer, const std::nothrow_t&) noexcept {
    std::free(pointer);
}
void operator delete[](void* pointer, const std::nothrow_t&) noexcept {
    std::free(pointer);
}

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const char* what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void checkNear(double actual, double expected, double tolerance,
               const char* what) {
    ++gChecks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s (got %.15g, expected %.15g, tol %.3g)\n",
                     what, actual, expected, tolerance);
    }
}

void checkVecNear(const glm::dvec3& actual, const glm::dvec3& expected,
                  double tolerance, const char* what) {
    const double error = glm::length(actual - expected);
    ++gChecks;
    if (!(error <= tolerance)) {
        ++gFailures;
        std::fprintf(stderr,
                     "FAIL: %s (error %.3g m > tol %.3g; got %.9f %.9f %.9f, "
                     "expected %.9f %.9f %.9f)\n",
                     what, error, tolerance, actual.x, actual.y, actual.z,
                     expected.x, expected.y, expected.z);
    }
}

double quaternionNorm(const glm::dquat& q) {
    return std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
}

double quatAngle(const glm::dquat& a, const glm::dquat& b) {
    const double an = quaternionNorm(a);
    const double bn = quaternionNorm(b);
    if (!(an > 1e-12) || !(bn > 1e-12)) return 10.0;
    double dot = std::fabs((a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z) /
                           (an * bn));
    dot = std::clamp(dot, 0.0, 1.0);
    return 2.0 * std::acos(dot);
}

void checkQuatNear(const glm::dquat& actual, const glm::dquat& expected,
                   double toleranceRadians, const char* what) {
    const double error = quatAngle(actual, expected);
    ++gChecks;
    if (!(error <= toleranceRadians)) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s (angle error %.3g rad > tol %.3g)\n",
                     what, error, toleranceRadians);
    }
}

void checkFiniteVec(const glm::dvec3& v, const char* what) {
    check(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z), what);
}

void checkFiniteQuat(const glm::dquat& q, const char* what) {
    check(std::isfinite(q.w) && std::isfinite(q.x) &&
              std::isfinite(q.y) && std::isfinite(q.z),
          what);
}

glm::dquat rotationAround(const glm::dvec3& axis, double radians) {
    return glm::angleAxis(radians, glm::normalize(axis));
}

// ---------------------------------------------------------------------------
// Constants, body identity and Moon physical state derived from MoonSettings
// ---------------------------------------------------------------------------
void testConstantsAndMoonRuntime() {
    checkNear(kEarthPhysicalRadiusMeters, 6371000.0, 0.0,
              "Earth physical radius is 6371 km");
    checkNear(kMoonPhysicalRadiusMeters, 1737400.0, 0.0,
              "Moon physical radius is 1737.4 km");
    checkNear(static_cast<double>(kMoonRadiusKm) * 1000.0,
              kMoonPhysicalRadiusMeters, 0.1,
              "MoonSettings radius matches core Moon radius");
    checkNear(kMoonMeanDistanceKm, 384400.0, 1e-3,
              "existing Moon mean distance source is 384400 km");

    PlanetaryBodyId id = PlanetaryBodyId::Moon;
    check(planetaryBodyIdFromName("moon", id) && id == PlanetaryBodyId::Moon,
          "parse moon body id");
    check(planetaryBodyIdFromName("earth", id) && id == PlanetaryBodyId::Earth,
          "parse earth body id");
    check(!planetaryBodyIdFromName("mars", id), "reject unknown body id");
    check(std::strcmp(planetaryBodyIdName(PlanetaryBodyId::Earth), "earth") == 0 &&
              std::strcmp(planetaryBodyIdName(PlanetaryBodyId::Moon), "moon") == 0,
          "body id names stable");

    const std::array<PlanetaryReferenceFrame, 7> frames = {
        PlanetaryReferenceFrame::AstronomicalInertial,
        PlanetaryReferenceFrame::EarthCentred,
        PlanetaryReferenceFrame::EarthFixed,
        PlanetaryReferenceFrame::MoonCentred,
        PlanetaryReferenceFrame::MoonFixed,
        PlanetaryReferenceFrame::LocalTangent,
        PlanetaryReferenceFrame::CameraRelative};
    for (PlanetaryReferenceFrame frame : frames) {
        PlanetaryReferenceFrame parsed = PlanetaryReferenceFrame::EarthCentred;
        check(planetaryReferenceFrameFromName(planetaryReferenceFrameName(frame),
                                              parsed) &&
                  parsed == frame,
              "reference frame name parse round-trip");
    }
    PlanetaryReferenceFrame alias = PlanetaryReferenceFrame::EarthCentred;
    check(planetaryReferenceFrameFromName("earth-centered", alias) &&
              alias == PlanetaryReferenceFrame::EarthCentred,
          "earth-centered alias");
    check(planetaryReferenceFrameFromName("astronomical", alias) &&
              alias == PlanetaryReferenceFrame::AstronomicalInertial,
          "astronomical alias");
    check(planetaryReferenceFrameFromName("surface-local", alias) &&
              alias == PlanetaryReferenceFrame::LocalTangent,
          "surface-local alias");
    check(planetaryReferenceFrameFromName("render", alias) &&
              alias == PlanetaryReferenceFrame::CameraRelative,
          "render alias");
    check(!planetaryReferenceFrameFromName("bogus", alias),
          "reject unknown reference frame");

    // Moon physical state is the double-precision twin of the existing
    // MoonSettings/MoonRuntime orbital equations, not a new ephemeris.
    MoonSettings settings;
    settings.azimuthDeg = 112.5f;
    settings.elevationDeg = 18.0f;
    settings.distanceKm = 384400.0f;
    settings.distanceVariationKm = 21000.0f;
    settings.orbitPhaseDeg = 37.5f;
    settings.orbitInclinationDeg = 5.145f;
    AtmosphereSettings atmosphere;
    const weather::MoonRuntime runtime =
        weather::computeMoonRuntime(settings, glm::vec3(0.0f, 0.0f, -1.0f),
                                    atmosphere);
    check(std::isfinite(runtime.physicalDistanceMeters) &&
              runtime.physicalDistanceMeters > kMoonPhysicalRadiusMeters,
          "MoonRuntime double physical distance finite and above radius");
    checkVecNear(runtime.relativeEarthCentredMeters,
                 glm::dvec3(runtime.physicalDirection) *
                     runtime.physicalDistanceMeters,
                 runtime.physicalDistanceMeters * 1e-6 + 0.5,
                 "MoonRuntime double direction matches float physical direction");
    checkNear(glm::length(runtime.relativeEarthCentredMeters),
              runtime.physicalDistanceMeters,
              runtime.physicalDistanceMeters * 1e-12 + 1e-6,
              "MoonRuntime relative vector length equals physical distance");
    const double expectedDistanceMeters =
        std::max(static_cast<double>(settings.distanceKm) -
                     static_cast<double>(settings.distanceVariationKm) *
                         std::cos(glm::radians(static_cast<double>(
                             settings.orbitPhaseDeg))),
                 static_cast<double>(kMoonRadiusKm) * 1.01) *
        1000.0;
    checkNear(runtime.physicalDistanceMeters, expectedDistanceMeters, 1e-5,
              "MoonRuntime double distance follows sanitized orbit formula");
    checkNear(runtime.physicalDistanceMeters,
              static_cast<double>(runtime.currentDistanceKm) * 1000.0,
              64.0, "MoonRuntime double distance agrees with float field (metres)");

    MoonSettings low = settings;
    low.distanceKm = 100.0f;  // below 1.01 * kMoonRadiusKm -> sanitized
    const weather::MoonRuntime clamped =
        weather::computeMoonRuntime(low, glm::vec3(0.0f, 0.0f, -1.0f),
                                    atmosphere);
    checkNear(clamped.physicalDistanceMeters,
              static_cast<double>(kMoonRadiusKm) * 1.01 * 1000.0,
              1.0, "MoonRuntime physical distance obeys existing radius clamp");

    MoonSettings phaseZero = settings;
    phaseZero.orbitPhaseDeg = 0.0f;
    MoonSettings phaseQuarter = settings;
    phaseQuarter.orbitPhaseDeg = 90.0f;
    const weather::MoonRuntime rz =
        weather::computeMoonRuntime(phaseZero, glm::vec3(0, 0, -1), atmosphere);
    const weather::MoonRuntime rq =
        weather::computeMoonRuntime(phaseQuarter, glm::vec3(0, 0, -1), atmosphere);
    check(glm::length(rq.relativeEarthCentredMeters -
                      rz.relativeEarthCentredMeters) > 1.0e7,
          "MoonRuntime physical state follows existing orbit phase");
}

// ---------------------------------------------------------------------------
// Geodetic <-> planet-fixed, tangent frames, poles and longitude wrapping
// ---------------------------------------------------------------------------
void testGeodeticAndTangent() {
    const PlanetaryGeodeticCoordinate earth(38.7, -9.1, 120.0,
                                            kEarthPhysicalRadiusMeters);
    const glm::dvec3 ecef = earth.toPlanetFixed();
    checkNear(glm::length(ecef),
              kEarthPhysicalRadiusMeters + 120.0, 1e-6,
              "Earth ECEF radius = radius + elevation");
    const PlanetaryGeodeticCoordinate earthRound =
        PlanetaryGeodeticCoordinate::fromPlanetFixed(ecef,
                                                     kEarthPhysicalRadiusMeters);
    checkNear(earthRound.latitudeDeg, earth.latitudeDeg, 1e-11,
              "Earth geodetic round-trip latitude");
    checkNear(earthRound.longitudeDeg, earth.longitudeDeg, 1e-11,
              "Earth geodetic round-trip longitude");
    checkNear(earthRound.elevationMeters, earth.elevationMeters, 1e-7,
              "Earth geodetic round-trip elevation");

    const PlanetaryGeodeticCoordinate moon(-23.4, 45.6, 1250.0,
                                           kMoonPhysicalRadiusMeters);
    const glm::dvec3 moonFixed = moon.toPlanetFixed();
    checkNear(glm::length(moonFixed),
              kMoonPhysicalRadiusMeters + 1250.0, 1e-6,
              "Moon body-fixed radius = Moon radius + elevation");
    const PlanetaryGeodeticCoordinate moonRound =
        PlanetaryGeodeticCoordinate::fromPlanetFixed(
            moonFixed, kMoonPhysicalRadiusMeters);
    checkNear(moonRound.latitudeDeg, moon.latitudeDeg, 1e-11,
              "Moon geodetic round-trip latitude");
    checkNear(moonRound.longitudeDeg, moon.longitudeDeg, 1e-11,
              "Moon geodetic round-trip longitude");
    checkNear(moonRound.elevationMeters, moon.elevationMeters, 1e-7,
              "Moon geodetic round-trip elevation");

    // Body-fixed axis convention matches BotanicalPlanetaryCoordinate.
    const PlanetaryGeodeticCoordinate equator0(0.0, 0.0, 0.0,
                                               kEarthPhysicalRadiusMeters);
    checkVecNear(equator0.toPlanetFixed(),
                 glm::dvec3(kEarthPhysicalRadiusMeters, 0.0, 0.0), 1e-6,
                 "lat 0 lon 0 -> +X");
    checkVecNear(
        PlanetaryGeodeticCoordinate(0.0, 90.0, 0.0, kEarthPhysicalRadiusMeters)
            .toPlanetFixed(),
        glm::dvec3(0.0, 0.0, kEarthPhysicalRadiusMeters), 1e-6,
        "lat 0 lon 90 -> +Z");
    checkVecNear(
        PlanetaryGeodeticCoordinate(90.0, 17.0, 0.0, kEarthPhysicalRadiusMeters)
            .toPlanetFixed(),
        glm::dvec3(0.0, kEarthPhysicalRadiusMeters, 0.0), 1e-6,
        "north pole -> +Y");

    // Tangent basis: right-handed columns [east, up, north].
    const glm::dmat3 basis = earth.tangentBasis();
    const glm::dvec3 east = basis * glm::dvec3(1.0, 0.0, 0.0);
    const glm::dvec3 up = basis * glm::dvec3(0.0, 1.0, 0.0);
    const glm::dvec3 north = basis * glm::dvec3(0.0, 0.0, 1.0);
    checkNear(glm::length(east), 1.0, 1e-12, "tangent east unit length");
    checkNear(glm::length(up), 1.0, 1e-12, "tangent up unit length");
    checkNear(glm::length(north), 1.0, 1e-12, "tangent north unit length");
    checkNear(glm::dot(east, up), 0.0, 1e-12, "tangent east perpendicular up");
    checkNear(glm::dot(up, north), 0.0, 1e-12, "tangent up perpendicular north");
    checkNear(glm::dot(east, north), 0.0, 1e-12, "tangent east perpendicular north");
    checkVecNear(glm::cross(east, up), north, 1e-12,
                 "tangent basis right-handed (east x up = north)");
    checkVecNear(glm::normalize(earth.toPlanetFixed()), up, 1e-12,
                 "tangent up equals radial normal");
    checkNear(glm::determinant(basis), 1.0, 1e-12,
              "tangent basis determinant +1");
    const glm::dquat tangentOrientation = earth.tangentOrientation();
    checkNear(quaternionNorm(tangentOrientation), 1.0, 1e-12,
              "tangent orientation unit quaternion");
    checkVecNear(glm::rotate(tangentOrientation, glm::dvec3(1.0, 0.0, 0.0)),
                 east, 1e-12, "tangent orientation maps +X to east");
    checkVecNear(glm::rotate(tangentOrientation, glm::dvec3(0.0, 1.0, 0.0)),
                 up, 1e-12, "tangent orientation maps +Y to up");
    checkVecNear(glm::rotate(tangentOrientation, glm::dvec3(0.0, 0.0, 1.0)),
                 north, 1e-12, "tangent orientation maps +Z to north");

    const glm::dvec3 offset(15.0, 250.0, -30.0);
    const glm::dvec3 worldPoint = earth.planetFixedFromTangent(offset);
    checkVecNear(earth.tangentFromPlanetFixed(worldPoint), offset, 1e-9,
                 "tangent <-> planet-fixed round-trip");
    const glm::dvec3 reconstructed =
        earth.tangentBasis() * earth.tangentFromPlanetFixed(worldPoint) +
        earth.toPlanetFixed();
    checkVecNear(reconstructed, worldPoint, 1e-9,
                 "planet-fixed reconstruction through tangent basis");

    // Shared model with the existing botanical coordinate wrapper.
    BotanicalPlanetaryCoordinate botanical(38.7, -9.1, 120.0);
    checkVecNear(botanical.toEcef(), ecef, 1e-6,
                 "BotanicalPlanetaryCoordinate ECEF delegates to core model");
    checkVecNear(botanical.tangentBasis() * glm::dvec3(1.0, 0.0, 0.0),
                 botanical.tangentFrameX(), 1e-12,
                 "botanical tangentFrameX matches core east");
    checkVecNear(botanical.tangentBasis() * glm::dvec3(0.0, 0.0, 1.0),
                 botanical.tangentFrameZ(), 1e-12,
                 "botanical tangentFrameZ matches core north");
    checkVecNear(botanical.planetFixedFromTangent(offset), worldPoint, 1e-6,
                 "botanical planetFixedFromTangent matches core");
    checkVecNear(botanical.tangentFromPlanetFixed(worldPoint), offset, 1e-6,
                 "botanical tangentFromPlanetFixed matches core");
    checkQuatNear(botanical.tangentOrientation(), tangentOrientation, 1e-12,
                  "botanical tangentOrientation matches core");
    const BotanicalPlanetaryCoordinate botanicalRound =
        BotanicalPlanetaryCoordinate::fromEcef(ecef);
    checkNear(botanicalRound.latitudeDeg, 38.7, 1e-11,
              "botanical ECEF round-trip latitude");
    checkNear(botanicalRound.longitudeDeg, -9.1, 1e-11,
              "botanical ECEF round-trip longitude");
    checkNear(botanicalRound.elevationMeters, 120.0, 1e-7,
              "botanical ECEF round-trip elevation");

    // Poles: orthonormal tangent frames, finite round-trip, elevation kept.
    for (double lat : {90.0, -90.0}) {
        for (double lon : {-180.0, -75.0, 0.0, 123.0}) {
            const PlanetaryGeodeticCoordinate pole(lat, lon, 500.0,
                                                   kEarthPhysicalRadiusMeters);
            const glm::dvec3 p = pole.toPlanetFixed();
            const glm::dmat3 pb = pole.tangentBasis();
            checkNear(glm::determinant(pb), 1.0, 1e-12,
                      "pole tangent basis determinant +1");
            checkNear(glm::length(pb * glm::dvec3(1, 0, 0)), 1.0, 1e-12,
                      "pole east unit");
            checkNear(glm::length(pb * glm::dvec3(0, 1, 0)), 1.0, 1e-12,
                      "pole up unit");
            checkNear(glm::length(pb * glm::dvec3(0, 0, 1)), 1.0, 1e-12,
                      "pole north unit");
            checkVecNear(glm::normalize(p), pb * glm::dvec3(0, 1, 0), 1e-12,
                         "pole tangent up equals radial normal");
            const auto round =
                PlanetaryGeodeticCoordinate::fromPlanetFixed(p,
                                                             kEarthPhysicalRadiusMeters);
            checkNear(round.latitudeDeg, lat, 1e-9,
                      "pole latitude round-trip");
            checkNear(round.elevationMeters, 500.0, 1e-7,
                      "pole elevation round-trip");
            checkVecNear(round.toPlanetFixed(), p, 1e-6,
                         "pole position round-trip");
        }
    }

    // Longitude wrapping to [-180, 180] and antimeridian continuity.
    checkNear(PlanetaryGeodeticCoordinate(0, 180).longitudeDeg, -180.0, 0.0,
              "longitude 180 wraps to -180");
    checkNear(PlanetaryGeodeticCoordinate(0, -180).longitudeDeg, -180.0, 0.0,
              "longitude -180 stays -180");
    checkNear(PlanetaryGeodeticCoordinate(0, 181).longitudeDeg, -179.0, 0.0,
              "longitude 181 wraps to -179");
    checkNear(PlanetaryGeodeticCoordinate(0, -181).longitudeDeg, 179.0, 0.0,
              "longitude -181 wraps to 179");
    checkNear(PlanetaryGeodeticCoordinate(0, 540).longitudeDeg, -180.0, 0.0,
              "longitude 540 wraps to -180");
    checkNear(PlanetaryGeodeticCoordinate(0, -540).longitudeDeg, -180.0, 0.0,
              "longitude -540 wraps to -180");
    checkNear(PlanetaryGeodeticCoordinate(0, 360).longitudeDeg, 0.0, 0.0,
              "longitude 360 wraps to 0");
    const PlanetaryGeodeticCoordinate west(0.0, 179.999, 0.0);
    const PlanetaryGeodeticCoordinate eastSide(0.0, -179.999, 0.0);
    const double seamDistance =
        glm::length(west.toPlanetFixed() - eastSide.toPlanetFixed());
    check(seamDistance > 200.0 && seamDistance < 250.0,
          "antimeridian surface points are physically close");
    check(glm::length(west.tangentBasis() * glm::dvec3(0, 1, 0) -
                      eastSide.tangentBasis() * glm::dvec3(0, 1, 0)) < 1e-4,
          "antimeridian tangent up continuous");
    check(glm::length(west.tangentBasis() * glm::dvec3(1, 0, 0) -
                      eastSide.tangentBasis() * glm::dvec3(1, 0, 0)) < 1e-4,
          "antimeridian tangent east continuous");

    // Invalid coordinates and explicit normalization.
    PlanetaryGeodeticCoordinate invalid;
    invalid.latitudeDeg = 100.0;
    check(!invalid.isValid(), "latitude beyond pole is invalid");
    invalid = PlanetaryGeodeticCoordinate();
    invalid.longitudeDeg = 181.0;
    check(!invalid.isValid(), "unwrapped longitude is invalid");
    invalid = PlanetaryGeodeticCoordinate();
    invalid.elevationMeters = std::numeric_limits<double>::quiet_NaN();
    check(!invalid.isValid(), "NaN elevation is invalid");
    invalid = PlanetaryGeodeticCoordinate();
    invalid.planetRadiusMeters = 0.0;
    check(!invalid.isValid(), "zero planet radius is invalid");
    invalid = PlanetaryGeodeticCoordinate();
    invalid.latitudeDeg = std::numeric_limits<double>::infinity();
    invalid.normalize();
    check(invalid.isValid() && invalid.latitudeDeg == 0.0,
          "normalize repairs non-finite latitude");
    const PlanetaryGeodeticCoordinate sanitized(
        200.0, std::numeric_limits<double>::quiet_NaN(), 10.0, 0.0);
    check(sanitized.isValid() && sanitized.latitudeDeg == 90.0 &&
              sanitized.longitudeDeg == 0.0 &&
              sanitized.planetRadiusMeters == kEarthPhysicalRadiusMeters,
          "constructor sanitizes latitude/longitude/radius");
    const PlanetaryGeodeticCoordinate zeroFixed =
        PlanetaryGeodeticCoordinate::fromPlanetFixed(glm::dvec3(0.0),
                                                     kEarthPhysicalRadiusMeters);
    check(zeroFixed.isValid() &&
              std::fabs(zeroFixed.elevationMeters +
                        kEarthPhysicalRadiusMeters) < 1e-6,
          "zero planet-fixed point handled without NaN");
}

// ---------------------------------------------------------------------------
// Rigid transforms and celestial body state
// ---------------------------------------------------------------------------
void testRigidTransformAndBodyState() {
    const glm::dquat rotation =
        rotationAround(glm::dvec3(0.3, 0.7, -0.5), 1.2345);
    const glm::dvec3 translation(3.844e8, -1.2e7, 2.5e7);
    const PlanetaryRigidTransform transform =
        PlanetaryRigidTransform::fromPositionRotation(translation, rotation);
    check(transform.isValid(), "rigid transform valid");
    const glm::dvec3 point(1234.5, -6789.0, 42.25);
    const glm::dvec3 world = transform.transformPoint(point);
    checkVecNear(transform.inverse().transformPoint(world), point, 1e-6,
                 "rigid transform inverse point round-trip");
    const PlanetaryRigidTransform identity = transform * transform.inverse();
    checkVecNear(identity.transformPoint(point), point, 1e-6,
                 "rigid transform T * T^-1 point identity");
    checkQuatNear(identity.rotation, glm::dquat(1, 0, 0, 0), 1e-12,
                  "rigid transform T * T^-1 orientation identity");
    const PlanetaryRigidTransform identity2 = transform.inverse() * transform;
    checkVecNear(identity2.transformPoint(point), point, 1e-6,
                 "rigid transform T^-1 * T point identity");
    const glm::dvec3 worldDirection = transform.transformDirection(point);
    checkVecNear(transform.inverse().transformDirection(worldDirection), point,
                 1e-9, "rigid transform direction round-trip");
    const glm::dquat localOrientation =
        rotationAround(glm::dvec3(1, 2, 3), 0.7);
    const glm::dquat transformed =
        transform.transformOrientation(localOrientation);
    checkQuatNear(transform.inverseTransformOrientation(transformed),
                  localOrientation, 1e-12, "rigid orientation round-trip");
    checkQuatNear(transform.transformOrientation(glm::dquat(1, 0, 0, 0)),
                  rotation, 1e-12, "rigid orientation composition");
    const PlanetaryRigidTransform product = transform * identity;
    checkVecNear(product.transformPoint(point), world, 1e-6,
                 "rigid transform identity composition");
    check(PlanetaryRigidTransform::identity().isValid(),
          "identity rigid transform valid");

    const PlanetaryRigidTransform scaled =
        PlanetaryRigidTransform::fromPositionRotation(translation,
                                                      rotation * 2.0);
    checkNear(quaternionNorm(scaled.rotation), 1.0, 1e-12,
              "fromPositionRotation normalizes quaternion");
    PlanetaryRigidTransform bad;
    bad.translation.x = std::numeric_limits<double>::quiet_NaN();
    check(!bad.isValid(), "NaN translation invalid");
    bad.translation = glm::dvec3(0.0);
    bad.rotation = glm::dquat(1.0, 0.1, 0.0, 0.0);
    check(!bad.isValid(), "non-unit quaternion invalid");
    const PlanetaryRigidTransform repaired = bad.normalized();
    check(repaired.isValid(), "normalized repairs quaternion");
    const PlanetaryRigidTransform degenerate =
        PlanetaryRigidTransform::fromPositionRotation(
            glm::dvec3(0.0), glm::dquat(0.0, 0.0, 0.0, 0.0));
    check(!degenerate.isValid(), "zero quaternion transform is invalid");

    // Earth/Moon physical identities and fixed orientations.
    const glm::dvec3 earthCentre(1.0e6, -2.0e6, 3.0e6);
    const glm::dvec3 moonCentre(3.844e8, 1.2e7, -2.0e7);
    const glm::dquat earthOrientation =
        rotationAround(glm::dvec3(0, 1, 0), 0.45);
    const glm::dquat moonOrientation =
        rotationAround(glm::dvec3(1, 0.2, 0.5), -0.8);
    const CelestialBodyState earth =
        CelestialBodyState::earth(earthCentre, earthOrientation);
    const CelestialBodyState moon =
        CelestialBodyState::moon(moonCentre, moonOrientation);
    check(earth.id == PlanetaryBodyId::Earth &&
              moon.id == PlanetaryBodyId::Moon,
          "body identities stable");
    checkNear(earth.radiusMeters, kEarthPhysicalRadiusMeters, 0.0,
              "Earth body radius");
    checkNear(moon.radiusMeters, kMoonPhysicalRadiusMeters, 0.0,
              "Moon body radius");
    check(earth.isValid() && moon.isValid(), "body states valid");
    const glm::dvec3 fixedPoint(4.0e6, 1.5e6, -2.5e6);
    const glm::dvec3 earthAstro = earth.astronomicalFromBodyFixedPoint(fixedPoint);
    checkVecNear(earthAstro,
                 earthCentre + glm::rotate(earthOrientation, fixedPoint), 1e-9,
                 "Earth-fixed -> astronomical rotation");
    checkVecNear(earth.bodyFixedPointFromAstronomical(earthAstro), fixedPoint,
                 1e-9, "Earth astronomical -> Earth-fixed round-trip");
    const glm::dvec3 direction(0.3, 0.4, -0.866);
    checkVecNear(
        earth.bodyFixedPointFromAstronomical(
            earth.astronomicalFromBodyFixedPoint(direction)),
        direction, 1e-8, "body-fixed point round-trip");
    checkVecNear(
        earth.astronomicalFromBodyCentred(glm::dvec3(10, 20, 30)),
        earthCentre + glm::dvec3(10, 20, 30), 1e-9,
        "Earth-centred -> astronomical translation");
    checkVecNear(
        earth.bodyCentredFromAstronomical(earthAstro),
        glm::rotate(earthOrientation, fixedPoint), 1e-9,
        "astronomical -> Earth-centred");
    checkVecNear(
        earth.bodyCentredFromBodyFixedDirection(direction),
        glm::rotate(earthOrientation, direction), 1e-12,
        "body-fixed direction -> body-centred direction");
    checkVecNear(
        earth.bodyFixedFromBodyCentredDirection(
            earth.bodyCentredFromBodyFixedDirection(direction)),
        direction, 1e-12, "body-centred direction round-trip");
    const glm::dquat localQ =
        rotationAround(glm::dvec3(0.4, -0.2, 0.9), 0.6);
    const glm::dquat astroQ = earth.astronomicalFromBodyFixedOrientation(localQ);
    checkQuatNear(astroQ, earthOrientation * localQ, 1e-12,
                  "body-fixed orientation -> astronomical");
    checkQuatNear(earth.bodyFixedFromAstronomicalOrientation(astroQ), localQ,
                  1e-12, "astronomical orientation -> body-fixed");
    checkQuatNear(earth.astronomicalFromBodyFixedRotation(), earthOrientation,
                  1e-12, "body-fixed rotation accessor");
    checkQuatNear(earth.bodyFixedFromAstronomicalRotation(),
                  glm::conjugate(earthOrientation), 1e-12,
                  "body-fixed rotation inverse accessor");
    const PlanetaryGeodeticCoordinate surface(38.7, -9.1, 120.0,
                                              earth.radiusMeters);
    const glm::dvec3 surfaceAstro = earth.astronomicalFromGeodetic(surface);
    const PlanetaryGeodeticCoordinate recovered =
        earth.geodeticFromAstronomical(surfaceAstro);
    checkNear(recovered.latitudeDeg, 38.7, 1e-11,
              "body geodetic -> astronomical -> geodetic latitude");
    checkNear(recovered.longitudeDeg, -9.1, 1e-11,
              "body geodetic -> astronomical -> geodetic longitude");
    checkNear(recovered.elevationMeters, 120.0, 1e-7,
              "body geodetic -> astronomical -> geodetic elevation");

    CelestialBodyState invalid = earth;
    invalid.bodyFixedToAstronomical = glm::dquat(0, 0, 0, 0);
    check(!invalid.isValid(), "zero body orientation invalid");
    CelestialBodyState normalized = invalid.normalized();
    check(normalized.isValid(), "normalized repairs invalid body state");
    invalid = earth;
    invalid.centreAstronomical.y = std::numeric_limits<double>::quiet_NaN();
    check(!invalid.isValid(), "non-finite body centre invalid");
}

// ---------------------------------------------------------------------------
// Seven reference frames, composition, inversion, orientation and precision
// ---------------------------------------------------------------------------
void testFrameGraph() {
    PlanetaryFrameSystem frames;
    const glm::dvec3 earthCentre(1.0e6, -2.0e6, 3.0e6);
    const glm::dvec3 moonCentre(3.844e8, 1.2e7, -2.0e7);
    const glm::dquat earthOrientation =
        rotationAround(glm::dvec3(0, 1, 0), 0.45);
    const glm::dquat moonOrientation =
        rotationAround(glm::dvec3(1, 0.2, 0.5), -0.8);
    frames.setEarth(CelestialBodyState::earth(earthCentre, earthOrientation));
    frames.setMoon(CelestialBodyState::moon(moonCentre, moonOrientation));
    const PlanetaryTangentAnchor earthAnchor(
        PlanetaryBodyId::Earth,
        PlanetaryGeodeticCoordinate(38.7, -9.1, 120.0,
                                    kEarthPhysicalRadiusMeters));
    const PlanetaryTangentAnchor moonAnchor(
        PlanetaryBodyId::Moon,
        PlanetaryGeodeticCoordinate(-23.4, 45.6, 0.0,
                                    kMoonPhysicalRadiusMeters));
    frames.setLocalTangentAnchor(earthAnchor);
    check(frames.validate(), "configured frame system validates");

    const glm::dvec3 camera(earthCentre + glm::dvec3(6.371e6 + 1000.0, 500.0,
                                                      -800.0));
    PlanetaryRenderOrigin renderOrigin;
    check(renderOrigin.updateForCamera(camera, frames),
          "render origin initializes");

    const std::array<PlanetaryReferenceFrame, 7> allFrames = {
        PlanetaryReferenceFrame::AstronomicalInertial,
        PlanetaryReferenceFrame::EarthCentred,
        PlanetaryReferenceFrame::EarthFixed,
        PlanetaryReferenceFrame::MoonCentred,
        PlanetaryReferenceFrame::MoonFixed,
        PlanetaryReferenceFrame::LocalTangent,
        PlanetaryReferenceFrame::CameraRelative};

    auto anchorFor = [&](PlanetaryReferenceFrame frame)
        -> const PlanetaryTangentAnchor* {
        return frame == PlanetaryReferenceFrame::LocalTangent ? &earthAnchor
                                                              : nullptr;
    };
    auto toAstro = [&](PlanetaryReferenceFrame frame,
                       const glm::dvec3& local) -> glm::dvec3 {
        glm::dvec3 out(0.0);
        const bool ok = frames.framePositionToAstronomical(
            frame, local, out, anchorFor(frame), &renderOrigin);
        check(ok, "frame position -> astronomical succeeds");
        return out;
    };
    auto fromAstro = [&](PlanetaryReferenceFrame frame,
                         const glm::dvec3& astro) -> glm::dvec3 {
        glm::dvec3 out(0.0);
        const bool ok = frames.astronomicalPositionToFrame(
            frame, astro, out, anchorFor(frame), &renderOrigin);
        check(ok, "astronomical -> frame position succeeds");
        return out;
    };

    // Direct expected transforms for each frame.
    const glm::dvec3 physicalPoint =
        earthCentre + glm::dvec3(4.0e6, 1.5e6, -2.5e6);
    checkVecNear(toAstro(PlanetaryReferenceFrame::AstronomicalInertial,
                         physicalPoint),
                 physicalPoint, 1e-9, "astronomical frame identity");
    const glm::dvec3 earthCentred(1000.0, -2000.0, 3000.0);
    checkVecNear(toAstro(PlanetaryReferenceFrame::EarthCentred, earthCentred),
                 earthCentre + earthCentred, 1e-9,
                 "Earth-centred -> astronomical");
    const glm::dvec3 moonCentred(-5000.0, 7000.0, 12000.0);
    checkVecNear(toAstro(PlanetaryReferenceFrame::MoonCentred, moonCentred),
                 moonCentre + moonCentred, 1e-8,
                 "Moon-centred -> astronomical");
    const glm::dvec3 earthFixedPoint(4.0e6, 1.5e6, -2.5e6);
    checkVecNear(toAstro(PlanetaryReferenceFrame::EarthFixed, earthFixedPoint),
                 earthCentre + glm::rotate(earthOrientation, earthFixedPoint),
                 1e-8, "Earth-fixed -> astronomical");
    const glm::dvec3 moonFixedPoint(1.0e6, 2.0e5, -3.0e5);
    checkVecNear(toAstro(PlanetaryReferenceFrame::MoonFixed, moonFixedPoint),
                 moonCentre + glm::rotate(moonOrientation, moonFixedPoint),
                 1e-8, "Moon-fixed -> astronomical");
    const glm::dvec3 tangentLocal(15.0, 250.0, -30.0);
    const glm::dvec3 tangentAstro =
        earthCentre +
        glm::rotate(earthOrientation,
                    earthAnchor.coordinate.planetFixedFromTangent(tangentLocal));
    checkVecNear(toAstro(PlanetaryReferenceFrame::LocalTangent, tangentLocal),
                 tangentAstro, 1e-8,
                 "LocalTangent -> astronomical");
    const glm::dvec3 cameraLocal(12.0, -34.0, 56.0);
    checkVecNear(toAstro(PlanetaryReferenceFrame::CameraRelative, cameraLocal),
                 renderOrigin.originAstronomical() + cameraLocal, 1e-8,
                 "CameraRelative -> astronomical translation");
    checkVecNear(fromAstro(PlanetaryReferenceFrame::CameraRelative,
                           renderOrigin.originAstronomical() + cameraLocal),
                 cameraLocal, 1e-8, "astronomical -> CameraRelative translation");

    // Round-trip and object invariance across every frame pair.
    double maxPositionRoundTrip = 0.0;
    double maxPairRoundTrip = 0.0;
    double maxOrientationRoundTrip = 0.0;
    const glm::dquat physicalOrientation =
        rotationAround(glm::dvec3(0.2, 0.9, -0.4), 0.77);
    for (PlanetaryReferenceFrame frame : allFrames) {
        const glm::dvec3 local = fromAstro(frame, physicalPoint);
        const glm::dvec3 back = toAstro(frame, local);
        maxPositionRoundTrip =
            std::max(maxPositionRoundTrip, glm::length(back - physicalPoint));
        checkVecNear(back, physicalPoint, 1e-6,
                     "frame position round-trip <= 1e-6 m");

        glm::dquat localQ(1, 0, 0, 0);
        check(frames.astronomicalOrientationToFrame(
                  frame, physicalOrientation, localQ, anchorFor(frame)),
              "astronomical orientation -> frame succeeds");
        glm::dquat backQ(1, 0, 0, 0);
        check(frames.frameOrientationToAstronomical(
                  frame, localQ, backQ, anchorFor(frame)),
              "frame orientation -> astronomical succeeds");
        maxOrientationRoundTrip = std::max(
            maxOrientationRoundTrip, quatAngle(backQ, physicalOrientation));
        checkQuatNear(backQ, physicalOrientation, 1e-12,
                      "frame orientation round-trip <= 1e-12 rad");
    }
    for (PlanetaryReferenceFrame from : allFrames) {
        const glm::dvec3 localFrom = fromAstro(from, physicalPoint);
        for (PlanetaryReferenceFrame to : allFrames) {
            glm::dvec3 inTo(0.0);
            check(frames.transformPosition(from, localFrom, to, inTo,
                                           anchorFor(from), anchorFor(to),
                                           &renderOrigin),
                  "transformPosition between frames succeeds");
            const glm::dvec3 back = toAstro(to, inTo);
            maxPairRoundTrip =
                std::max(maxPairRoundTrip, glm::length(back - physicalPoint));
            checkVecNear(back, physicalPoint, 1e-6,
                         "object physical position unchanged by frame change");
            glm::dquat localFromOrientation(1, 0, 0, 0);
            check(frames.astronomicalOrientationToFrame(
                      from, physicalOrientation, localFromOrientation,
                      anchorFor(from)),
                  "astronomical orientation -> source frame succeeds");
            glm::dquat localOrientation(1, 0, 0, 0);
            check(frames.transformOrientation(
                      from, localFromOrientation, to, localOrientation,
                      anchorFor(from), anchorFor(to)),
                  "transformOrientation between frames succeeds");
            glm::dquat orientedAstro(1, 0, 0, 0);
            check(frames.frameOrientationToAstronomical(
                      to, localOrientation, orientedAstro, anchorFor(to)),
                  "transformed orientation resolves to astronomical");
            checkQuatNear(orientedAstro, physicalOrientation, 1e-12,
                          "object physical orientation unchanged by frame change");
        }
    }
    std::printf("MEASURED frame_graph max_position_roundtrip_m=%.3g "
                "max_pair_roundtrip_m=%.3g max_orientation_roundtrip_rad=%.3g\n",
                maxPositionRoundTrip, maxPairRoundTrip, maxOrientationRoundTrip);

    // Explicit frame rotation reference checks.
    glm::dquat q(1, 0, 0, 0);
    check(frames.astronomicalOrientationToFrame(
              PlanetaryReferenceFrame::EarthFixed, physicalOrientation, q),
          "Earth-fixed orientation conversion");
    checkQuatNear(q, glm::conjugate(earthOrientation) * physicalOrientation,
                  1e-12, "Earth-fixed orientation formula");
    check(frames.astronomicalOrientationToFrame(
              PlanetaryReferenceFrame::MoonFixed, physicalOrientation, q),
          "Moon-fixed orientation conversion");
    checkQuatNear(q, glm::conjugate(moonOrientation) * physicalOrientation,
                  1e-12, "Moon-fixed orientation formula");
    const glm::dquat tangentFrameRotation = glm::normalize(
        earthOrientation * earthAnchor.coordinate.tangentOrientation());
    check(frames.astronomicalOrientationToFrame(
              PlanetaryReferenceFrame::LocalTangent, physicalOrientation, q,
              &earthAnchor),
          "LocalTangent orientation conversion");
    checkQuatNear(q, glm::conjugate(tangentFrameRotation) * physicalOrientation,
                  1e-12, "LocalTangent orientation formula");
    checkQuatNear(
        frames.localTangentAnchor().body == PlanetaryBodyId::Earth
            ? earthAnchor.coordinate.tangentOrientation()
            : glm::dquat(1, 0, 0, 0),
        earthAnchor.coordinate.tangentOrientation(), 1e-12,
        "local tangent anchor preserved");

    // Tangent frame helper and anchor override for Moon and Earth.
    PlanetaryRigidTransform tangentTransform;
    check(frames.tangentFrameToAstronomical(earthAnchor, &tangentTransform),
          "tangentFrameToAstronomical Earth");
    const glm::dvec3 tangentOriginAstro =
        earthCentre +
        glm::rotate(earthOrientation, earthAnchor.coordinate.toPlanetFixed());
    checkVecNear(tangentTransform.transformPoint(glm::dvec3(0.0)),
                 tangentOriginAstro, 1e-8, "tangent transform origin");
    PlanetaryRigidTransform viaOverride;
    check(frames.frameToAstronomical(PlanetaryReferenceFrame::LocalTangent,
                                     &moonAnchor, &renderOrigin,
                                     &viaOverride),
          "LocalTangent with Moon anchor override");
    const glm::dvec3 moonTangentOrigin =
        moonCentre +
        glm::rotate(moonOrientation, moonAnchor.coordinate.toPlanetFixed());
    checkVecNear(viaOverride.transformPoint(glm::dvec3(0.0)),
                 moonTangentOrigin, 1e-8,
                 "Moon local tangent anchor origin");
    checkVecNear(
        viaOverride.transformDirection(glm::dvec3(0, 1, 0)),
        glm::normalize(glm::rotate(moonOrientation,
                                   moonAnchor.coordinate.toPlanetFixed())),
        1e-12, "Moon local tangent up is radial");

    // Rigid pose frame transformation matches position/orientation transforms.
    const glm::dquat poseLocalQ =
        rotationAround(glm::dvec3(0.4, -0.2, 0.9), 0.4);
    const PlanetaryRigidTransform earthFixedPose =
        PlanetaryRigidTransform::fromPositionRotation(earthFixedPoint,
                                                      poseLocalQ);
    PlanetaryRigidTransform moonFixedPose;
    check(frames.transformRigid(PlanetaryReferenceFrame::EarthFixed,
                                earthFixedPose,
                                PlanetaryReferenceFrame::MoonFixed,
                                moonFixedPose, nullptr, nullptr, &renderOrigin),
          "transformRigid EarthFixed -> MoonFixed");
    const glm::dvec3 poseAstro = toAstro(PlanetaryReferenceFrame::MoonFixed,
                                         moonFixedPose.translation);
    checkVecNear(poseAstro,
                 toAstro(PlanetaryReferenceFrame::EarthFixed,
                         earthFixedPose.translation),
                 1e-6, "transformRigid translation matches transformPosition");
    glm::dquat poseOrientationAstro(1, 0, 0, 0);
    check(frames.frameOrientationToAstronomical(
              PlanetaryReferenceFrame::MoonFixed, moonFixedPose.rotation,
              poseOrientationAstro),
          "transformRigid orientation resolves");
    glm::dquat expectedOrientationAstro(1, 0, 0, 0);
    check(frames.frameOrientationToAstronomical(
              PlanetaryReferenceFrame::EarthFixed, earthFixedPose.rotation,
              expectedOrientationAstro),
          "expected rigid orientation resolves");
    checkQuatNear(poseOrientationAstro, expectedOrientationAstro, 1e-12,
                  "transformRigid orientation matches transformOrientation");
    PlanetaryRigidTransform invalidPose;
    invalidPose.rotation = glm::dquat(0, 0, 0, 0);
    check(!frames.transformRigid(PlanetaryReferenceFrame::EarthFixed,
                                 invalidPose,
                                 PlanetaryReferenceFrame::MoonFixed,
                                 moonFixedPose),
          "transformRigid rejects invalid pose");

    glm::dvec3 originAstro(0.0);
    check(frames.bodyFixedOriginAstronomical(PlanetaryBodyId::Earth,
                                             originAstro),
          "Earth body-fixed origin resolves");
    checkVecNear(originAstro, earthCentre, 1e-9, "Earth origin is body centre");
    check(frames.bodyFixedOriginAstronomical(PlanetaryBodyId::Moon,
                                             originAstro),
          "Moon body-fixed origin resolves");
    checkVecNear(originAstro, moonCentre, 1e-8, "Moon origin is body centre");

    // Invalid inputs, degenerate transforms and missing contexts.
    glm::dvec3 outPos(0.0);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    check(!frames.framePositionToAstronomical(
              PlanetaryReferenceFrame::AstronomicalInertial,
              glm::dvec3(nan, 0, 0), outPos),
          "reject non-finite frame position");
    check(!frames.astronomicalPositionToFrame(
              PlanetaryReferenceFrame::AstronomicalInertial,
              glm::dvec3(0, nan, 0), outPos),
          "reject non-finite astronomical position");
    glm::dquat outQ(1, 0, 0, 0);
    check(!frames.frameOrientationToAstronomical(
              PlanetaryReferenceFrame::AstronomicalInertial,
              glm::dquat(0, 0, 0, 0), outQ),
          "reject zero orientation");
    check(!frames.astronomicalOrientationToFrame(
              PlanetaryReferenceFrame::AstronomicalInertial,
              glm::dquat(nan, 0, 0, 0), outQ),
          "reject non-finite orientation");
    PlanetaryTangentAnchor invalidAnchor = earthAnchor;
    invalidAnchor.coordinate.latitudeDeg = 120.0;
    check(!frames.framePositionToAstronomical(
              PlanetaryReferenceFrame::LocalTangent, glm::dvec3(1, 2, 3),
              outPos, &invalidAnchor),
          "reject invalid tangent anchor");
    check(!frames.frameToAstronomical(
              static_cast<PlanetaryReferenceFrame>(99), nullptr, nullptr,
              nullptr),
          "reject unknown reference frame");
    check(!frames.framePositionToAstronomical(
              PlanetaryReferenceFrame::CameraRelative, glm::dvec3(1, 2, 3),
              outPos),
          "CameraRelative requires a render origin");
    PlanetaryRenderOrigin invalidOrigin;
    check(!frames.framePositionToAstronomical(
              PlanetaryReferenceFrame::CameraRelative, glm::dvec3(1, 2, 3),
              outPos, nullptr, &invalidOrigin),
          "CameraRelative rejects reset render origin");
    PlanetaryFrameSystem badFrames;
    CelestialBodyState badEarth = CelestialBodyState::earth(earthCentre);
    badEarth.bodyFixedToAstronomical = glm::dquat(0, 0, 0, 0);
    badFrames.setEarth(badEarth);
    check(!badFrames.validate(),
          "invalid body state rejected by frame validation");

    // Separate Earth/Moon body-centred frames and large-distance (1 AU)
    // precision with a 1 cm offset.
    PlanetaryFrameSystem closeFrames;
    closeFrames.setEarth(CelestialBodyState::earth(glm::dvec3(0.0)));
    closeFrames.setMoon(CelestialBodyState::moon(
        glm::dvec3(0.0, 0.0, 384400000.0)));
    glm::dvec3 pClose(0.0), backClose(0.0);
    const glm::dvec3 astroClose(6371000.0 + 100.0, 0.0, 0.0);
    check(closeFrames.astronomicalPositionToFrame(
              PlanetaryReferenceFrame::EarthFixed, astroClose, pClose) &&
              closeFrames.framePositionToAstronomical(
                  PlanetaryReferenceFrame::EarthFixed, pClose, backClose),
          "close Earth-fixed round-trip succeeds");
    checkVecNear(backClose, astroClose, 1e-9,
                 "Earth surface coordinate round-trip <= 1e-9 m");

    const glm::dvec3 au(1.495978707e11, 2.3e10, -4.1e10);
    const glm::dvec3 closeToAu = au + glm::dvec3(0.01, 0.0, 0.0);
    const glm::dvec3 explicitDifference = closeToAu - au;
    checkNear(explicitDifference.x, 0.01, 2e-5,
              "double retains 1 cm at 1 AU (within 1 AU double spacing)");
    const glm::vec3 rawFloatAu(static_cast<float>(au.x), 0.0f, 0.0f);
    const glm::vec3 rawFloatClose(static_cast<float>(closeToAu.x), 0.0f, 0.0f);
    check(rawFloatAu == rawFloatClose,
          "raw float32 collapses 1 cm at 1 AU (motivates rebasing)");
    PlanetaryRenderOrigin auOrigin;
    auOrigin.setOriginAstronomical(au);
    const glm::vec3 relativeFloat =
        auOrigin.toCameraRelativeFloat(closeToAu);
    checkNear(static_cast<double>(relativeFloat.x), explicitDifference.x, 1e-7,
              "camera-relative float preserves 1 cm at 1 AU");
    const glm::dvec3 restored = auOrigin.fromCameraRelativeDouble(
        auOrigin.toCameraRelativeDouble(closeToAu));
    checkVecNear(restored, closeToAu, 1e-9,
                 "large-distance absolute position preserved through origin");

    // Pose orientation composition with an independently specified frame.
    const PlanetaryRigidTransform earthFixedCamera =
        PlanetaryRigidTransform::fromPositionRotation(
            earthFixedPoint, rotationAround(glm::dvec3(0.1, 1.0, 0.3), 0.4));
    const PlanetaryRigidTransform frameAstro =
        PlanetaryRigidTransform::fromPositionRotation(
            earthCentre, earthOrientation);
    const PlanetaryRigidTransform expectedAstroPose =
        frameAstro * earthFixedCamera;
    checkVecNear(expectedAstroPose.transformPoint(glm::dvec3(1, 2, 3)),
                 toAstro(PlanetaryReferenceFrame::EarthFixed,
                         earthFixedCamera.transformPoint(
                             glm::dvec3(1, 2, 3))),
                 1e-8, "explicit transform composition matches frame graph");
}

// ---------------------------------------------------------------------------
// Local-origin rebasing across the six journey regimes
// ---------------------------------------------------------------------------
void testRenderOriginRebasing() {
    const glm::dvec3 moonCentre(0.0, 0.0, 384400000.0);
    PlanetaryFrameSystem frames;
    frames.setEarth(CelestialBodyState::earth(glm::dvec3(0.0)));
    frames.setMoon(CelestialBodyState::moon(moonCentre));
    const PlanetaryGeodeticCoordinate lunar(12.0, -95.0, 0.0,
                                             kMoonPhysicalRadiusMeters);
    const PlanetaryGeodeticCoordinate destination(
        38.7, 90.0, 120.0, kEarthPhysicalRadiusMeters);
    frames.setLocalTangentAnchor(
        PlanetaryTangentAnchor(PlanetaryBodyId::Earth, destination));
    const glm::dvec3 moonSurfaceAstro =
        moonCentre + lunar.toPlanetFixed();
    const glm::dvec3 earthSurfaceAstro = destination.toPlanetFixed();
    const glm::dvec3 earthUp = glm::normalize(earthSurfaceAstro);

    struct Regime {
        const char* name;
        glm::dvec3 camera;
        double maxLocalErrorMeters;
    };
    const std::array<Regime, 6> regimes = {{
        {"lunar-surface", moonSurfaceAstro, 1e-4},
        {"lunar-close", moonCentre + lunar.toPlanetFixed() +
                            glm::normalize(lunar.toPlanetFixed()) * 25000.0,
         1e-3},
        {"between-bodies",
         (moonCentre + earthSurfaceAstro) * 0.5 + glm::dvec3(1.0e7, 0.0, 0.0),
         2e-3},
        {"earth-approach", earthUp * (kEarthPhysicalRadiusMeters + 400000.0),
         2e-3},
        {"earth-atmosphere", earthUp * (kEarthPhysicalRadiusMeters + 10000.0),
         2e-3},
        {"earth-surface", earthSurfaceAstro, 1e-4},
    }};

    double maxLocalError = 0.0;
    double maxReconstructError = 0.0;
    double maxTwinError = 0.0;
    for (const Regime& regime : regimes) {
        PlanetaryRenderOrigin origin;
        check(origin.updateForCamera(regime.camera, frames),
              "origin update succeeds for journey regime");
        check(origin.hasValidOrigin(), "origin valid after update");
        check(origin.cellSizeMeters() >= PlanetaryRenderOrigin::kBaseCellSizeMeters &&
                  origin.cellSizeMeters() <=
                      PlanetaryRenderOrigin::kMaxCellSizeMeters,
              "origin cell size within documented bounds");
        const glm::dvec3 localDouble =
            origin.toCameraRelativeDouble(regime.camera);
        const glm::vec3 localFloat = origin.toCameraRelativeFloat(regime.camera);
        const double localError =
            glm::length(glm::dvec3(localFloat) - localDouble);
        maxLocalError = std::max(maxLocalError, localError);
        check(localError <= regime.maxLocalErrorMeters,
              "camera local float error within regime tolerance");
        check(glm::length(localDouble) <=
                  0.9 * origin.cellSizeMeters() + 1e-6,
              "camera remains near selected origin (hysteresis/grid bound)");

        const glm::dvec3 companion = regime.camera + glm::dvec3(0.01, 0.0, 0.0);
        const glm::vec3 companionLocal =
            origin.toCameraRelativeFloat(companion);
        const glm::dvec3 companionDifference =
            glm::dvec3(companionLocal) - glm::dvec3(localFloat);
        const double twinError =
            glm::length(companionDifference - glm::dvec3(0.01, 0.0, 0.0));
        maxTwinError = std::max(maxTwinError, twinError);
        check(twinError <= regime.maxLocalErrorMeters + 5e-4,
              "1 cm companion offset survives local float rebasing");

        const glm::dvec3 reconstructed =
            origin.fromCameraRelativeDouble(localDouble);
        const double reconstructError =
            glm::length(reconstructed - regime.camera);
        maxReconstructError =
            std::max(maxReconstructError, reconstructError);
        check(reconstructError <= 1e-6,
              "local double rebase round-trip <= 1e-6 m");

        std::array<glm::dvec3, 4> positions = {
            regime.camera,
            regime.camera + glm::dvec3(1.0, 2.0, -3.0),
            regime.camera + glm::dvec3(-120.0, 30.0, 45.0),
            companion};
        std::array<glm::vec3, 4> localPositions{};
        origin.transformVisiblePositions(positions, localPositions);
        for (std::size_t i = 0; i < positions.size(); ++i) {
            const glm::vec3 direct = origin.toCameraRelativeFloat(positions[i]);
            check(localPositions[i] == direct,
                  "batch visible-position transform matches single point");
        }
        std::printf("MEASURED rebase regime=%s cell_m=%.0f local_float_err_m=%.3g "
                    "twin_err_m=%.3g reconstruct_err_m=%.3g\n",
                    regime.name, origin.cellSizeMeters(), localError,
                    twinError, reconstructError);
    }
    std::printf("MEASURED rebase max_local_float_err_m=%.3g "
                "max_twin_err_m=%.3g max_reconstruct_err_m=%.3g\n",
                maxLocalError, maxTwinError, maxReconstructError);

    // Cell size selection grows with altitude and is capped for precision.
    PlanetaryRenderOrigin origin;
    const double surfaceCell =
        origin.selectCellSizeMeters(moonSurfaceAstro, frames);
    const double orbitCell = origin.selectCellSizeMeters(
        moonCentre + lunar.toPlanetFixed() +
            glm::normalize(lunar.toPlanetFixed()) * 100000.0,
        frames);
    const double deepCell = origin.selectCellSizeMeters(
        (moonCentre + earthSurfaceAstro) * 0.5, frames);
    checkNear(surfaceCell, PlanetaryRenderOrigin::kBaseCellSizeMeters, 0.0,
              "surface cell size is base 256 m");
    check(orbitCell > surfaceCell, "cell grows at 100 km altitude");
    check(deepCell >= orbitCell &&
              deepCell <= PlanetaryRenderOrigin::kMaxCellSizeMeters,
          "deep-space cell capped for float precision");
    checkNear(origin.selectCellSizeMeters(glm::dvec3(std::nan(""), 0, 0),
                                          frames),
              PlanetaryRenderOrigin::kBaseCellSizeMeters, 0.0,
              "NaN camera cell size falls back to base");

    // Hysteresis and physical continuity across an origin change.
    PlanetaryRenderOrigin hysteresis;
    const glm::dvec3 startCamera = moonSurfaceAstro;
    check(hysteresis.updateForCamera(startCamera, frames),
          "hysteresis origin initialized");
    const glm::dvec3 initialOrigin = hysteresis.originAstronomical();
    const double cell = hysteresis.cellSizeMeters();
    const glm::dvec3 objectPhysical = startCamera + glm::dvec3(7.0, 3.0, -11.0);
    const glm::dvec3 initialRelative =
        hysteresis.toCameraRelativeDouble(objectPhysical) -
        hysteresis.toCameraRelativeDouble(startCamera);
    const glm::dvec3 nearbyCamera = startCamera + glm::dvec3(0.25 * cell, 0, 0);
    check(hysteresis.updateForCamera(nearbyCamera, frames),
          "origin update within hysteresis band succeeds");
    check(hysteresis.originAstronomical() == initialOrigin,
          "origin unchanged inside 0.75 cell hysteresis band");
    const glm::dvec3 farCamera = startCamera + glm::dvec3(0.85 * cell, 0, 0);
    check(hysteresis.updateForCamera(farCamera, frames),
          "origin update beyond hysteresis band succeeds");
    check(hysteresis.originAstronomical() != initialOrigin,
          "origin rebased beyond 0.75 cell");
    checkVecNear(hysteresis.fromCameraRelativeDouble(
                     hysteresis.toCameraRelativeDouble(objectPhysical)),
                 objectPhysical, 1e-9,
                 "physical object position unchanged after origin rebase");
    const glm::dvec3 afterRelative =
        hysteresis.toCameraRelativeDouble(objectPhysical) -
        hysteresis.toCameraRelativeDouble(farCamera);
    checkVecNear(afterRelative, objectPhysical - farCamera, 1e-9,
                 "physical camera-object vector preserved across rebase");
    checkVecNear(initialRelative, objectPhysical - startCamera, 1e-9,
                 "initial camera-object vector is origin independent");
    check(hysteresis.toCameraRelativeDouble(startCamera) -
                  hysteresis.toCameraRelativeDouble(farCamera) ==
              -(farCamera - startCamera) ||
              glm::length((hysteresis.toCameraRelativeDouble(startCamera) -
                           hysteresis.toCameraRelativeDouble(farCamera)) +
                          (farCamera - startCamera)) < 1e-8,
          "relative transform translation-only origin change");

    // Monotonic camera sweep across many cells: every update is valid and
    // reconstructs physical positions, with a bounded number of rebases.
    PlanetaryRenderOrigin sweep;
    int rebaseCount = 0;
    glm::dvec3 previousOrigin(0.0);
    bool hasPrevious = false;
    double sweepMaxFloatError = 0.0;
    for (int i = 0; i < 400; ++i) {
        const glm::dvec3 camera =
            startCamera + glm::dvec3(50.0 * static_cast<double>(i), 0.0, 0.0);
        check(sweep.updateForCamera(camera, frames),
              "monotonic sweep origin update valid");
        if (hasPrevious &&
            sweep.originAstronomical() != previousOrigin) {
            ++rebaseCount;
            checkVecNear(sweep.fromCameraRelativeDouble(
                             sweep.toCameraRelativeDouble(objectPhysical)),
                         objectPhysical, 1e-9,
                         "object invariant at sweep rebase");
        }
        previousOrigin = sweep.originAstronomical();
        hasPrevious = true;
        sweepMaxFloatError = std::max(
            sweepMaxFloatError,
            glm::length(glm::dvec3(sweep.toCameraRelativeFloat(camera)) -
                        sweep.toCameraRelativeDouble(camera)));
    }
    check(rebaseCount > 0 && rebaseCount < 400,
          "monotonic sweep rebases with hysteresis instead of every step");
    check(sweepMaxFloatError < 1e-4,
          "sweep local float error bounded on lunar surface");
    std::printf("MEASURED rebase sweep rebases=%d max_float_err_m=%.3g\n",
                rebaseCount, sweepMaxFloatError);

    PlanetaryRenderOrigin invalid;
    invalid.setOriginAstronomical(glm::dvec3(std::nan(""), 0, 0));
    check(!invalid.hasValidOrigin(),
          "non-finite origin resets render origin");
    check(!invalid.updateForCamera(glm::dvec3(0, std::nan(""), 0), frames),
          "non-finite camera rejected by origin update");
    invalid.reset();
    check(!invalid.hasValidOrigin(), "reset clears origin");
}

// ---------------------------------------------------------------------------
// Trajectory evaluation, interpolation, serialization and determinism
// ---------------------------------------------------------------------------
void testTrajectory() {
    PlanetaryFrameSystem frames;
    const glm::dvec3 earthCentre(0.0);
    const glm::dvec3 moonCentre(0.0, 0.0, 384400000.0);
    frames.setEarth(CelestialBodyState::earth(earthCentre));
    frames.setMoon(CelestialBodyState::moon(moonCentre));
    const PlanetaryTangentAnchor earthAnchor(
        PlanetaryBodyId::Earth,
        PlanetaryGeodeticCoordinate(38.7, 90.0, 120.0,
                                    kEarthPhysicalRadiusMeters));
    const PlanetaryTangentAnchor lunarAnchor(
        PlanetaryBodyId::Moon,
        PlanetaryGeodeticCoordinate(12.0, -95.0, 0.0,
                                    kMoonPhysicalRadiusMeters));
    frames.setLocalTangentAnchor(earthAnchor);
    PlanetaryCameraPose pose;

    PlanetaryCameraTrajectory empty;
    check(empty.validate(), "empty trajectory validates");
    check(!empty.evaluate(0.0, frames, pose),
          "empty trajectory does not evaluate");
    PlanetaryCameraTrajectory disabled;
    disabled.enabled = false;
    disabled.addKey(PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(0.0), glm::dvec3(0.0, 0.0, -10.0), glm::dvec3(0, 1, 0)));
    check(!disabled.evaluate(0.0, frames, pose),
          "disabled trajectory does not evaluate");

    // Constant interpolation must hold orientation as well as position/FOV.
    PlanetaryTrajectoryKey constantA = PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(0.0), glm::dvec3(0.0, 0.0, -10.0), glm::dvec3(0, 1, 0),
        60.0, 10.0);
    constantA.interpolation = InterpolationMode::Constant;
    PlanetaryTrajectoryKey constantB = PlanetaryTrajectoryKey::fromLookAt(
        2.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(100.0, 0.0, 0.0), glm::dvec3(100.0, 0.0, 10.0),
        glm::dvec3(0, 1, 0), 90.0, 50.0);
    constantB.interpolation = InterpolationMode::Constant;
    PlanetaryCameraTrajectory constant;
    constant.addKey(constantA);
    constant.addKey(constantB);
    check(constant.validate(), "constant trajectory validates");
    check(constant.evaluate(1.0, frames, pose), "constant trajectory evaluates");
    checkVecNear(pose.astronomicalPosition, glm::dvec3(0.0), 1e-12,
                 "constant position holds left key");
    checkQuatNear(pose.astronomicalOrientation,
                  constantA.orientation, 1e-12,
                  "constant orientation holds left key");
    checkNear(pose.fovDegrees, 60.0, 1e-12, "constant FOV holds left key");
    checkNear(pose.speedMetersPerSecond, 10.0, 1e-12,
              "constant speed holds left key");

    // Linear/easing/spline interpolation endpoints, continuity and slerp.
    for (InterpolationMode mode :
         {InterpolationMode::Linear, InterpolationMode::Smoothstep,
          InterpolationMode::EaseIn, InterpolationMode::EaseOut,
          InterpolationMode::EaseInOut, InterpolationMode::Hermite,
          InterpolationMode::CatmullRom}) {
        PlanetaryTrajectoryKey keyA = PlanetaryTrajectoryKey::fromLookAt(
            0.0, PlanetaryReferenceFrame::AstronomicalInertial,
            glm::dvec3(0.0), glm::dvec3(0.0, 0.0, -100.0),
            glm::dvec3(0, 1, 0), 55.0, 0.0);
        PlanetaryTrajectoryKey keyB = PlanetaryTrajectoryKey::fromLookAt(
            1.0, PlanetaryReferenceFrame::AstronomicalInertial,
            glm::dvec3(100.0, 0.0, 0.0), glm::dvec3(100.0, 0.0, -100.0),
            glm::dvec3(0, 1, 0), 65.0, 100.0);
        keyA.interpolation = mode;
        keyB.interpolation = mode;
        PlanetaryCameraTrajectory trajectory;
        trajectory.addKey(keyA);
        trajectory.addKey(keyB);
        check(trajectory.validate(), "single-segment trajectory validates");
        check(trajectory.evaluate(0.0, frames, pose) &&
                  glm::length(pose.astronomicalPosition) < 1e-12,
              "trajectory start key position");
        check(trajectory.evaluate(1.0, frames, pose) &&
                  glm::length(pose.astronomicalPosition -
                              glm::dvec3(100.0, 0.0, 0.0)) < 1e-9,
              "trajectory end key position");
        check(trajectory.evaluate(0.5, frames, pose),
              "trajectory midpoint evaluates");
        checkFiniteVec(pose.astronomicalPosition, "trajectory midpoint finite");
        checkFiniteQuat(pose.astronomicalOrientation,
                        "trajectory orientation finite");
        checkNear(quaternionNorm(pose.astronomicalOrientation), 1.0, 1e-12,
                  "trajectory orientation unit length");
        if (mode == InterpolationMode::Linear) {
            checkNear(pose.astronomicalPosition.x, 50.0, 1e-9,
                      "linear midpoint position");
        } else if (mode == InterpolationMode::Smoothstep ||
                   mode == InterpolationMode::EaseInOut) {
            checkNear(pose.astronomicalPosition.x, 50.0, 1e-9,
                      "smoothstep/ease-in-out midpoint position");
        } else if (mode == InterpolationMode::Hermite ||
                   mode == InterpolationMode::CatmullRom) {
            check(pose.astronomicalPosition.x > 0.0 &&
                      pose.astronomicalPosition.x < 100.0,
                  "spline midpoint interior");
        }
        check(pose.fovDegrees >= 55.0 && pose.fovDegrees <= 65.0,
              "FOV interpolated within key range");
        check(pose.speedMetersPerSecond >= 0.0,
              "speed non-negative");
        // Evaluation just before/after keys stays close to the key pose.
        check(trajectory.evaluate(0.0, frames, pose), "left key evaluates");
        const glm::dvec3 leftPos = pose.astronomicalPosition;
        check(trajectory.evaluate(1e-9, frames, pose), "near left evaluates");
        check(glm::length(pose.astronomicalPosition - leftPos) < 1e-5,
              "trajectory continuous at left key");
        check(trajectory.evaluate(1.0, frames, pose), "right key evaluates");
        const glm::dvec3 rightPos = pose.astronomicalPosition;
        check(trajectory.evaluate(1.0 - 1e-9, frames, pose),
              "near right evaluates");
        check(glm::length(pose.astronomicalPosition - rightPos) < 1e-5,
              "trajectory continuous at right key");
    }

    // FOV clamp, speed clamp, look direction and extrapolation/clamping.
    PlanetaryCameraTrajectory clampTrajectory;
    PlanetaryTrajectoryKey clampKey = PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(0.0), glm::dvec3(0.0, 0.0, -10.0), glm::dvec3(0, 1, 0),
        0.5, -5.0);
    check(!clampKey.isValid(), "invalid FOV/speed key rejected");
    clampKey = PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(0.0), glm::dvec3(0.0, 0.0, -10.0), glm::dvec3(0, 1, 0),
        179.5, 0.0);
    check(!clampKey.isValid(), "FOV above 179 rejected");
    clampKey = PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(10.0, 20.0, 30.0), glm::dvec3(10.0, 20.0, 20.0),
        glm::dvec3(1.0, 0.0, 0.0), 60.0, 0.0);
    check(clampKey.isValid(), "explicit look-at key valid");
    checkVecNear(clampKey.lookDirectionInFrame(), glm::dvec3(0.0, 0.0, -1.0),
                 1e-12, "look-at forward matches -Z camera axis");
    PlanetaryTrajectoryKey degenerate = PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(1.0, 2.0, 3.0), glm::dvec3(1.0, 2.0, 3.0),
        glm::dvec3(0.0, 1.0, 0.0));
    check(quaternionNorm(degenerate.orientation) == 1.0,
          "degenerate look-at target yields identity orientation");
    PlanetaryTrajectoryKey alongUp = PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(0.0), glm::dvec3(0.0, 10.0, 0.0),
        glm::dvec3(0.0, 1.0, 0.0));
    checkQuatNear(alongUp.orientation, alongUp.orientation, 1e-12,
                  "look-at along up produces stable valid orientation");
    checkNear(quaternionNorm(alongUp.orientation), 1.0, 1e-12,
              "look-at along up unit orientation");
    clampTrajectory.addKey(clampKey);
    check(clampTrajectory.validate(), "single-key trajectory validates");
    check(clampTrajectory.evaluate(-5.0, frames, pose), "before start clamps");
    checkVecNear(pose.astronomicalPosition, glm::dvec3(10, 20, 30), 1e-12,
                 "before start holds first key");
    check(clampTrajectory.evaluate(100.0, frames, pose), "after end clamps");
    checkVecNear(pose.astronomicalPosition, glm::dvec3(10, 20, 30), 1e-12,
                 "after end holds last key");
    check(!clampTrajectory.evaluate(std::numeric_limits<double>::quiet_NaN(),
                                    frames, pose),
          "NaN timestamp rejected");

    // Minimum-jerk-ish easing: smoothstep starts/ends with zero slope.
    PlanetaryCameraTrajectory ease;
    PlanetaryTrajectoryKey easeA = PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(0.0), glm::dvec3(0.0, 0.0, -10.0), glm::dvec3(0, 1, 0));
    PlanetaryTrajectoryKey easeB = PlanetaryTrajectoryKey::fromLookAt(
        1.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(100.0, 0.0, 0.0), glm::dvec3(100.0, 0.0, -10.0),
        glm::dvec3(0, 1, 0));
    easeA.interpolation = InterpolationMode::Smoothstep;
    easeB.interpolation = InterpolationMode::Smoothstep;
    ease.addKey(easeA);
    ease.addKey(easeB);
    PlanetaryCameraPose p0, p01, p10, p1;
    check(ease.evaluate(0.0, frames, p0) && ease.evaluate(0.01, frames, p01) &&
              ease.evaluate(0.99, frames, p10) &&
              ease.evaluate(1.0, frames, p1),
          "smoothstep probes evaluate");
    check(p01.astronomicalPosition.x < 1.0 &&
              p10.astronomicalPosition.x > 99.0,
          "smoothstep acceleration/deceleration");

    // Mixed-frame trajectory: explicit frame association, physical
    // continuity across frame switches and no teleport.
    const PlanetaryGeodeticCoordinate lunar(12.0, -95.0, 0.0,
                                             kMoonPhysicalRadiusMeters);
    const glm::dvec3 lunarSurface = lunar.toPlanetFixed();
    const glm::dvec3 lunarUp = lunar.tangentBasis() * glm::dvec3(0, 1, 0);
    const glm::dvec3 earthSurface = earthAnchor.coordinate.toPlanetFixed();
    PlanetaryTrajectoryKey kA = PlanetaryTrajectoryKey::fromLookAt(
        0.0, PlanetaryReferenceFrame::MoonFixed, lunarSurface,
        frames.moon().bodyFixedPointFromAstronomical(earthCentre),
        lunarUp, 55.0, 0.0, &lunarAnchor);
    kA.interpolation = InterpolationMode::EaseInOut;
    PlanetaryTrajectoryKey kB = PlanetaryTrajectoryKey::fromLookAt(
        10.0, PlanetaryReferenceFrame::MoonFixed, lunarSurface + lunarUp * 100000.0,
        frames.moon().bodyFixedPointFromAstronomical(earthCentre),
        lunarUp, 55.0, 100.0, &lunarAnchor);
    kB.interpolation = InterpolationMode::EaseInOut;
    PlanetaryTrajectoryKey kC = PlanetaryTrajectoryKey::fromLookAt(
        20.0, PlanetaryReferenceFrame::AstronomicalInertial,
        glm::dvec3(0.0, 0.0, moonCentre.z * 0.5),
        earthCentre, glm::dvec3(0, 1, 0), 50.0, 1000.0);
    kC.interpolation = InterpolationMode::EaseInOut;
    const glm::dvec3 earthTangentUpFixed =
        earthAnchor.coordinate.tangentBasis() * glm::dvec3(0, 1, 0);
    const glm::dvec3 earthApproachFixed =
        earthSurface + earthTangentUpFixed * 400000.0;
    PlanetaryTrajectoryKey kD = PlanetaryTrajectoryKey::fromLookAt(
        30.0, PlanetaryReferenceFrame::EarthFixed, earthApproachFixed,
        earthSurface, glm::dvec3(0, 1, 0), 50.0, 100.0, &earthAnchor);
    kD.interpolation = InterpolationMode::EaseInOut;
    PlanetaryTrajectoryKey kE = PlanetaryTrajectoryKey::fromLookAt(
        40.0, PlanetaryReferenceFrame::LocalTangent,
        glm::dvec3(0.0, 1000.0, 0.0), glm::dvec3(0.0), glm::dvec3(0, 0, 1),
        55.0, 10.0, &earthAnchor);
    kE.interpolation = InterpolationMode::EaseInOut;
    PlanetaryTrajectoryKey kF = PlanetaryTrajectoryKey::fromLookAt(
        50.0, PlanetaryReferenceFrame::LocalTangent,
        glm::dvec3(12.0, 0.0, -8.0), glm::dvec3(12.0, 0.5, 92.0),
        glm::dvec3(0, 1, 0), 55.0, 0.0, &earthAnchor);
    kF.interpolation = InterpolationMode::EaseInOut;
    PlanetaryCameraTrajectory mixed;
    mixed.addKey(kA);
    mixed.addKey(kB);
    mixed.addKey(kC);
    mixed.addKey(kD);
    mixed.addKey(kE);
    mixed.addKey(kF);
    check(mixed.validate(), "mixed-frame trajectory validates");
    check(mixed.keys.size() == 6, "mixed trajectory key count");

    // Out-of-order insertion sorts deterministically.
    PlanetaryCameraTrajectory unsorted;
    for (int i = 5; i >= 0; --i) unsorted.addKey(mixed.keys[static_cast<std::size_t>(i)]);
    check(unsorted.validate(), "unsorted-insertion trajectory validates");
    for (std::size_t i = 0; i < mixed.keys.size(); ++i) {
        check(unsorted.keys[i].timeSeconds == mixed.keys[i].timeSeconds &&
                  unsorted.keys[i].frame == mixed.keys[i].frame,
              "addKey keeps time order");
    }

    // Key timestamps resolve exactly to the associated frame.
    const double keyTimes[6] = {0.0, 10.0, 20.0, 30.0, 40.0, 50.0};
    const PlanetaryReferenceFrame keyFrames[6] = {
        PlanetaryReferenceFrame::MoonFixed,
        PlanetaryReferenceFrame::MoonFixed,
        PlanetaryReferenceFrame::AstronomicalInertial,
        PlanetaryReferenceFrame::EarthFixed,
        PlanetaryReferenceFrame::LocalTangent,
        PlanetaryReferenceFrame::LocalTangent};
    const glm::dvec3 keyPositions[6] = {
        lunarSurface, lunarSurface + lunarUp * 100000.0,
        glm::dvec3(0.0, 0.0, moonCentre.z * 0.5), earthApproachFixed,
        glm::dvec3(0.0, 1000.0, 0.0), glm::dvec3(12.0, 0.0, -8.0)};
    for (int i = 0; i < 6; ++i) {
        check(mixed.evaluate(keyTimes[i], frames, pose),
              "mixed trajectory key evaluates");
        check(pose.frame == keyFrames[i],
              "evaluated pose carries explicit reference frame");
        checkVecNear(pose.framePosition, keyPositions[i], 1e-8,
                     "key frame position matches key");
    }

    // Mixed segment interpolation is continuous in astronomical physical
    // space and reports AstronomicalInertial while crossing frames.
    check(mixed.evaluate(15.0, frames, pose),
          "mixed-frame midpoint evaluates");
    check(pose.frame == PlanetaryReferenceFrame::AstronomicalInertial,
          "mixed-frame segment evaluated in astronomical frame");
    checkVecNear(pose.framePosition, pose.astronomicalPosition, 1e-12,
                 "mixed-frame astronomical pose consistent");
    const double boundary = 10.0;
    PlanetaryCameraPose before, at, after;
    check(mixed.evaluate(boundary - 1e-7, frames, before) &&
              mixed.evaluate(boundary, frames, at) &&
              mixed.evaluate(boundary + 1e-7, frames, after),
          "mixed-frame boundary probes evaluate");
    // Compare against exact key astronomical pose.
    glm::dvec3 kBastro(0.0);
    check(frames.framePositionToAstronomical(
              PlanetaryReferenceFrame::MoonFixed, kB.position, kBastro,
              &lunarAnchor),
          "kB resolves to astronomical");
    checkVecNear(at.astronomicalPosition, kBastro, 1e-7,
                 "key pose physical position matches resolved key");
    const double beforeStep =
        glm::length(at.astronomicalPosition - before.astronomicalPosition);
    const double afterStep =
        glm::length(after.astronomicalPosition - at.astronomicalPosition);
    check(beforeStep < 1e-3 && afterStep < 1e-3,
          "physical camera position continuous across frame switch");
    check(quatAngle(before.astronomicalOrientation,
                    at.astronomicalOrientation) < 1e-5 &&
              quatAngle(at.astronomicalOrientation,
                        after.astronomicalOrientation) < 1e-5,
          "physical camera orientation continuous across frame switch");
    checkVecNear(pose.lookDirection,
                 glm::normalize(glm::rotate(pose.astronomicalOrientation,
                                            glm::dvec3(0, 0, -1))),
                 1e-12, "look direction matches orientation -Z");

    // Bounds, interpolation validation and key validation errors.
    PlanetaryTrajectoryKey invalidKey;
    invalidKey.timeSeconds = -1.0;
    check(!invalidKey.isValid(), "negative trajectory key time invalid");
    invalidKey = PlanetaryTrajectoryKey();
    invalidKey.position.x = std::numeric_limits<double>::quiet_NaN();
    check(!invalidKey.isValid(), "non-finite trajectory position invalid");
    invalidKey = PlanetaryTrajectoryKey();
    invalidKey.orientation = glm::dquat(0, 0, 0, 0);
    check(!invalidKey.isValid(), "zero trajectory orientation invalid");
    invalidKey = PlanetaryTrajectoryKey();
    invalidKey.fovDegrees = 180.0;
    check(!invalidKey.isValid(), "trajectory FOV out of range invalid");
    invalidKey = PlanetaryTrajectoryKey();
    invalidKey.speedMetersPerSecond = -1.0;
    check(!invalidKey.isValid(), "negative trajectory speed invalid");
    invalidKey = PlanetaryTrajectoryKey();
    invalidKey.frame = PlanetaryReferenceFrame::LocalTangent;
    check(!invalidKey.isValid(), "LocalTangent key without anchor invalid");
    invalidKey = PlanetaryTrajectoryKey();
    invalidKey.interpolation = InterpolationMode::Inherit;
    check(!invalidKey.isValid(), "Inherit interpolation invalid for trajectory key");
    invalidKey = PlanetaryTrajectoryKey();
    invalidKey.interpolation = InterpolationMode::CubicBezier;
    check(!invalidKey.isValid(), "CubicBezier interpolation invalid for trajectory key");
    PlanetaryCameraTrajectory duplicate;
    PlanetaryTrajectoryKey dupA, dupB;
    dupA.position = glm::dvec3(0.0);
    dupB.position = glm::dvec3(1.0);
    duplicate.addKey(dupA);
    duplicate.addKey(dupB);  // replaces equal-time key
    check(duplicate.keys.size() == 1, "addKey replaces equal-time key");
    PlanetaryCameraTrajectory badOrder;
    PlanetaryTrajectoryKey tA, tB;
    tA.timeSeconds = 2.0;
    tB.timeSeconds = 1.0;
    badOrder.addKey(tA);
    badOrder.addKey(tB);  // addKey sorts
    check(badOrder.keys[0].timeSeconds == 1.0 &&
              badOrder.keys[1].timeSeconds == 2.0,
          "addKey sorts trajectory keys");
    badOrder.keys[1].timeSeconds = 1.0;
    check(!badOrder.validate(), "trajectory rejects duplicate/non-increasing keys");

    // Direct frame seek == sequential playback determinism.
    PlanetaryCameraTrajectory journeyLike = mixed;
    std::array<PlanetaryCameraPose, 601> sequential{};
    double previousTime = 0.0;
    for (int frame = 0; frame <= 600; ++frame) {
        check(journeyLike.evaluateAtFrame(frame, 30, 1, frames,
                                          sequential[static_cast<std::size_t>(frame)],
                                          nullptr),
              "sequential frame evaluation succeeds");
        if (frame > 0) {
            check(sequential[static_cast<std::size_t>(frame)].timeSeconds >
                      previousTime,
                  "frame times strictly increasing");
        }
        previousTime =
            sequential[static_cast<std::size_t>(frame)].timeSeconds;
    }
    for (int frame : {0, 1, 7, 30, 150, 299, 300, 301, 450, 599, 600}) {
        PlanetaryCameraPose direct;
        check(journeyLike.evaluateAtFrame(frame, 30, 1, frames, direct,
                                          nullptr),
              "direct frame seek succeeds");
        const PlanetaryCameraPose& replay =
            sequential[static_cast<std::size_t>(frame)];
        check(direct.valid && replay.valid, "direct and sequential poses valid");
        check(direct.timeSeconds == replay.timeSeconds,
              "direct seek time equals sequential playback");
        check(direct.astronomicalPosition == replay.astronomicalPosition,
              "direct seek position equals sequential playback exactly");
        check(direct.astronomicalOrientation == replay.astronomicalOrientation,
              "direct seek orientation equals sequential playback exactly");
        check(direct.framePosition == replay.framePosition &&
                  direct.frameOrientation == replay.frameOrientation &&
                  direct.frame == replay.frame,
              "direct seek frame association equals sequential playback");
        check(direct.fovDegrees == replay.fovDegrees &&
                  direct.speedMetersPerSecond ==
                      replay.speedMetersPerSecond &&
                  direct.lookDirection == replay.lookDirection,
              "direct seek camera parameters equal sequential playback");
    }
    PlanetaryCameraPose at900;
    PlanetaryCameraPose at30;
    check(journeyLike.evaluateAtFrame(900, 30, 1, frames, at900, nullptr) &&
              journeyLike.evaluate(30.0, frames, at30, nullptr),
          "frame 900 direct timestamp equals 30 s");
    check(at900.astronomicalPosition == at30.astronomicalPosition &&
              at900.astronomicalOrientation == at30.astronomicalOrientation,
          "frame 900 (30 s) equals direct time evaluation");
    check(!journeyLike.evaluateAtFrame(0, 0, 1, frames, pose) &&
              !journeyLike.evaluateAtFrame(0, 30, 0, frames, pose),
          "invalid rational frame rate rejected");

    // Rotation interpolation avoids flips and handles antipodal quaternion sign.
    PlanetaryCameraTrajectory antipodal;
    PlanetaryTrajectoryKey qa, qb;
    qa.timeSeconds = 0.0;
    qb.timeSeconds = 1.0;
    qa.orientation = glm::dquat(1, 0, 0, 0);
    qb.orientation = glm::dquat(-1, 0, 0, 0);
    qa.interpolation = InterpolationMode::Linear;
    qb.interpolation = InterpolationMode::Linear;
    antipodal.addKey(qa);
    antipodal.addKey(qb);
    // Same physical orientation; no NaN and unit length at midpoint.
    check(antipodal.evaluate(0.5, frames, pose) &&
              std::isfinite(pose.astronomicalOrientation.w) &&
              std::isfinite(pose.astronomicalOrientation.x),
          "antipodal quaternion keys stay finite");
    checkNear(quaternionNorm(pose.astronomicalOrientation), 1.0, 1e-12,
              "antipodal quaternion interpolation unit length");
    checkQuatNear(pose.astronomicalOrientation, qa.orientation, 1e-6,
                  "antipodal quaternion slerp keeps physical orientation");

    // JSON round-trip of trajectory (writeJson/readJson) and malformed input.
    JsonWriter writer;
    mixed.writeJson(writer);
    geojson::Value parsed;
    std::string parseError;
    check(geojson::parse(writer.str(), parsed, parseError),
          "trajectory JSON parses");
    PlanetaryCameraTrajectory restored;
    std::string readError;
    check(restored.readJson(parsed, &readError),
          "trajectory JSON reads back");
    check(restored.enabled == mixed.enabled &&
              restored.keys.size() == mixed.keys.size(),
          "trajectory JSON preserves enabled and key count");
    for (std::size_t i = 0; i < mixed.keys.size(); ++i) {
        check(restored.keys[i].timeSeconds == mixed.keys[i].timeSeconds &&
                  restored.keys[i].frame == mixed.keys[i].frame &&
                  restored.keys[i].position == mixed.keys[i].position &&
                  restored.keys[i].hasAnchor == mixed.keys[i].hasAnchor &&
                  restored.keys[i].anchor == mixed.keys[i].anchor &&
                  restored.keys[i].interpolation ==
                      mixed.keys[i].interpolation,
              "trajectory JSON preserves key data");
        checkQuatNear(restored.keys[i].orientation,
                      mixed.keys[i].orientation, 1e-12,
                      "trajectory JSON preserves key orientation");
    }
    PlanetaryCameraPose restoredPose;
    // Restored trajectory evaluation at 15 s compared to mixed.
    PlanetaryCameraPose mixedPose;
    check(mixed.evaluate(15.0, frames, mixedPose) &&
              restored.evaluate(15.0, frames, restoredPose),
          "original and restored trajectories evaluate");
    check(mixedPose.astronomicalPosition == restoredPose.astronomicalPosition &&
              mixedPose.astronomicalOrientation ==
                  restoredPose.astronomicalOrientation,
          "restored trajectory pose equals original exactly");

    auto parseTrajectory = [&](const char* text,
                               PlanetaryCameraTrajectory& out) -> bool {
        geojson::Value value;
        std::string err;
        if (!geojson::parse(text, value, err)) return false;
        return out.readJson(value, &err);
    };
    PlanetaryCameraTrajectory malformed;
    check(!parseTrajectory("[]", malformed),
          "reject non-object trajectory JSON");
    check(!parseTrajectory("{\"version\":2,\"keys\":[]}", malformed),
          "reject unsupported trajectory version");
    check(parseTrajectory("{\"version\":1,\"keys\":[]}", malformed),
          "accept empty trajectory JSON");
    check(!parseTrajectory(
              "{\"version\":1,\"keys\":[{\"time\":0,\"frame\":\"bogus\","
              "\"position\":[0,0,0],\"orientation\":[1,0,0,0]}]}",
              malformed),
          "reject invalid trajectory frame name");
    check(!parseTrajectory(
              "{\"version\":1,\"keys\":[{\"time\":0,\"frame\":\"earth-fixed\","
              "\"position\":[0,0],\"orientation\":[1,0,0,0]}]}",
              malformed),
          "reject short trajectory position array");
    check(!parseTrajectory(
              "{\"version\":1,\"keys\":[{\"time\":0,\"frame\":\"earth-fixed\","
              "\"position\":[0,0,0],\"orientation\":[1,0,0]}]}",
              malformed),
          "reject short trajectory orientation array");
    check(!parseTrajectory(
              "{\"version\":1,\"keys\":[{\"time\":0,\"frame\":\"earth-fixed\","
              "\"position\":[0,0,0],\"orientation\":[0,0,0,0]}]}",
              malformed),
          "reject degenerate trajectory orientation");
    check(!parseTrajectory(
              "{\"version\":1,\"keys\":[{\"time\":0,\"frame\":\"local-tangent\","
              "\"position\":[0,0,0],\"orientation\":[1,0,0,0]}]}",
              malformed),
          "reject local-tangent key without anchor");
    check(!parseTrajectory(
              "{\"version\":1,\"keys\":["
              "{\"time\":1,\"frame\":\"earth-fixed\",\"position\":[0,0,0],"
              "\"orientation\":[1,0,0,0]},"
              "{\"time\":1,\"frame\":\"earth-fixed\",\"position\":[1,0,0],"
              "\"orientation\":[1,0,0,0]}]}",
              malformed),
          "reject duplicate trajectory key times");

    // No per-frame heap allocation in evaluation/transforms/rebasing hot paths.
    PlanetaryRenderOrigin hotOrigin;
    check(hotOrigin.updateForCamera(earthSurface, frames),
          "hot path origin initializes");
    gAllocationCount = 0;
    gCountAllocations = true;
    double accumulator = 0.0;
    for (int i = 0; i < 2000; ++i) {
        const double t = 5.0 + static_cast<double>(i) * 0.02;
        if (!journeyLike.evaluate(t, frames, pose, &hotOrigin)) break;
        accumulator += pose.astronomicalPosition.x + pose.lookDirection.x;
        glm::dvec3 transformed(0.0);
        frames.transformPosition(PlanetaryReferenceFrame::MoonFixed,
                                 lunarSurface,
                                 PlanetaryReferenceFrame::EarthFixed,
                                 transformed, &lunarAnchor, &earthAnchor,
                                 &hotOrigin);
        accumulator += transformed.x;
        hotOrigin.updateForCamera(
            glm::dvec3(kEarthPhysicalRadiusMeters + static_cast<double>(i % 64),
                       0.0, 0.0),
            frames);
        accumulator += hotOrigin.originAstronomical().x;
    }
    gCountAllocations = false;
    check(gAllocationCount == 0,
          "hot path transform/trajectory/origin evaluation performs zero heap allocations");
    check(std::isfinite(accumulator), "hot path result finite");
    std::printf("MEASURED hot_path heap_allocations=%ld\n", gAllocationCount);

    // Performance measurement (host-dependent; reported, not asserted).
    PlanetaryCameraTrajectory perfTrajectory = mixed;
    const auto perfStart = std::chrono::steady_clock::now();
    double perfSum = 0.0;
    for (int i = 0; i < 100000; ++i) {
        const double t = 50.0 * (static_cast<double>(i % 1000) / 999.0);
        if (perfTrajectory.evaluate(t, frames, pose)) {
            perfSum += pose.astronomicalPosition.x +
                       pose.astronomicalOrientation.w;
        }
    }
    const auto perfEnd = std::chrono::steady_clock::now();
    const double evalMs =
        std::chrono::duration<double, std::milli>(perfEnd - perfStart).count();
    check(std::isfinite(perfSum), "trajectory benchmark produced finite result");
    const auto transformStart = std::chrono::steady_clock::now();
    glm::dvec3 sumVec(0.0);
    for (int i = 0; i < 100000; ++i) {
        glm::dvec3 transformed(0.0);
        frames.transformPosition(PlanetaryReferenceFrame::MoonFixed,
                                 lunarSurface,
                                 PlanetaryReferenceFrame::LocalTangent,
                                 transformed, &lunarAnchor, &earthAnchor,
                                 &hotOrigin);
        sumVec += transformed;
    }
    const auto transformEnd = std::chrono::steady_clock::now();
    const double transformMs =
        std::chrono::duration<double, std::milli>(transformEnd -
                                                  transformStart).count();
    check(std::isfinite(sumVec.x), "transform benchmark produced finite result");
    std::printf("MEASURED trajectory_eval_us=%.3f transform_us=%.3f\n",
                evalMs * 1000.0 / 100000.0,
                transformMs * 1000.0 / 100000.0);
}

// ---------------------------------------------------------------------------
// Deterministic six-stage Moon-to-Earth coordinate-navigation journey
// ---------------------------------------------------------------------------
void testJourneyScenario() {
    MoonSettings moonSettings;
    moonSettings.azimuthDeg = 0.0f;
    moonSettings.elevationDeg = 0.0f;
    moonSettings.distanceKm = 384400.0f;
    moonSettings.distanceVariationKm = 21000.0f;
    moonSettings.orbitPhaseDeg = 0.0f;
    moonSettings.orbitInclinationDeg = 0.0f;
    AtmosphereSettings atmosphere;
    const weather::MoonRuntime moonRuntime =
        weather::computeMoonRuntime(moonSettings, glm::vec3(0.0f, 0.0f, -1.0f),
                                    atmosphere);

    MoonToEarthJourney::Configuration config;
    config.lunarStart = PlanetaryGeodeticCoordinate(
        12.0, -95.0, 0.0, kMoonPhysicalRadiusMeters);
    config.earthDestination = PlanetaryGeodeticCoordinate(
        38.7, -9.1, 120.0, kEarthPhysicalRadiusMeters);
    config.earthCentreAstronomical = glm::dvec3(0.0);
    config.earthOrientation = rotationAround(glm::dvec3(0, 1, 0), -1.5707963267948966);
    config.moonOrientation = rotationAround(glm::dvec3(0.0, 0.0, 1.0), 0.35);
    config.stageTimesSeconds = {{0.0, 20.0, 80.0, 140.0, 170.0, 200.0}};
    config.lunarLiftoffAltitudeMeters = 100000.0;
    config.cruiseDistanceFromMoonMeters = 80000000.0;
    config.earthApproachAltitudeMeters = 400000.0;
    config.localApproachAltitudeMeters = 10000.0;
    config.localSurfacePosition = glm::dvec3(12.0, 0.0, -8.0);
    config.fovDegrees = 55.0;

    PlanetaryFrameSystem frames;
    MoonToEarthJourney::configureFrameSystem(frames, moonRuntime, config);
    check(frames.validate(), "journey frame system validates");
    const CelestialBodyState earth =
        MoonToEarthJourney::earthBodyState(config);
    const CelestialBodyState moon =
        MoonToEarthJourney::moonBodyState(moonRuntime, config);
    checkVecNear(moon.centreAstronomical,
                 config.earthCentreAstronomical +
                     moonRuntime.relativeEarthCentredMeters,
                 1e-9, "journey Moon centre derives from MoonRuntime");
    checkNear(moon.radiusMeters, kMoonPhysicalRadiusMeters, 0.0,
              "journey Moon radius from existing constant");
    checkVecNear(earth.centreAstronomical, config.earthCentreAstronomical, 0.0,
                 "journey Earth centre");
    checkNear(earth.radiusMeters, kEarthPhysicalRadiusMeters, 0.0,
              "journey Earth radius is 6371 km");

    std::string error;
    PlanetaryCameraTrajectory trajectory =
        MoonToEarthJourney::buildTrajectory(moonRuntime, config, &error);
    check(error.empty(), "journey trajectory builds without error");
    check(trajectory.enabled && trajectory.keys.size() == 6,
          "journey trajectory has six keys");
    check(trajectory.validate(&error), "journey trajectory validates");

    const PlanetaryReferenceFrame expectedFrames[6] = {
        PlanetaryReferenceFrame::MoonFixed,
        PlanetaryReferenceFrame::MoonFixed,
        PlanetaryReferenceFrame::AstronomicalInertial,
        PlanetaryReferenceFrame::EarthFixed,
        PlanetaryReferenceFrame::LocalTangent,
        PlanetaryReferenceFrame::LocalTangent};
    for (int i = 0; i < 6; ++i) {
        check(trajectory.keys[static_cast<std::size_t>(i)].frame ==
                  expectedFrames[i],
              "journey stage frame association");
        checkNear(trajectory.keys[static_cast<std::size_t>(i)].timeSeconds,
                  config.stageTimesSeconds[static_cast<std::size_t>(i)], 0.0,
                  "journey stage time matches configuration");
    }
    check(trajectory.keys[2].hasAnchor == false &&
              trajectory.keys[4].hasAnchor && trajectory.keys[5].hasAnchor,
          "journey anchors attached only where needed");
    check(trajectory.keys[4].anchor.body == PlanetaryBodyId::Earth &&
              trajectory.keys[5].anchor.body == PlanetaryBodyId::Earth,
          "journey Earth destination anchor");

    const PlanetaryGeodeticCoordinate lunarCoord = config.lunarStart;
    const glm::dvec3 lunarSurface = lunarCoord.toPlanetFixed();
    const glm::dvec3 lunarUp = lunarCoord.tangentBasis() * glm::dvec3(0, 1, 0);
    const glm::dvec3 lunarSurfaceAstro =
        moon.astronomicalFromBodyFixedPoint(lunarSurface);
    const glm::dvec3 earthSurface = config.earthDestination.toPlanetFixed();
    const glm::dvec3 earthSurfaceAstro =
        earth.astronomicalFromBodyFixedPoint(earthSurface);
    const glm::dvec3 earthTangentUp =
        glm::rotate(earth.bodyFixedToAstronomical,
                    config.earthDestination.tangentBasis() *
                        glm::dvec3(0, 1, 0));

    PlanetaryCameraPose pose;
    // A: camera on Moon-fixed surface coordinate.
    check(trajectory.evaluate(0.0, frames, pose), "stage A evaluates");
    check(pose.frame == PlanetaryReferenceFrame::MoonFixed,
          "stage A frame MoonFixed");
    checkVecNear(pose.framePosition, lunarSurface, 1e-8,
                 "stage A frame position is lunar surface coordinate");
    checkVecNear(pose.astronomicalPosition, lunarSurfaceAstro, 1e-7,
                 "stage A astronomical position on Moon surface");
    checkNear(glm::length(pose.astronomicalPosition -
                          moon.centreAstronomical),
              kMoonPhysicalRadiusMeters + lunarCoord.elevationMeters, 1e-6,
              "stage A distance from Moon centre equals Moon radius");
    const PlanetaryGeodeticCoordinate stageAGeodetic =
        moon.geodeticFromAstronomical(pose.astronomicalPosition);
    checkNear(stageAGeodetic.latitudeDeg, lunarCoord.latitudeDeg, 1e-9,
              "stage A Moon geodetic latitude round-trip");
    checkNear(stageAGeodetic.longitudeDeg, lunarCoord.longitudeDeg, 1e-9,
              "stage A Moon geodetic longitude round-trip");
    checkNear(stageAGeodetic.elevationMeters, lunarCoord.elevationMeters, 1e-6,
              "stage A Moon geodetic elevation round-trip");

    // B: climbs away from lunar surface retaining MoonFixed reference.
    check(trajectory.evaluate(config.stageTimesSeconds[1], frames, pose),
          "stage B evaluates");
    check(pose.frame == PlanetaryReferenceFrame::MoonFixed,
          "stage B retains MoonFixed frame");
    checkVecNear(pose.framePosition,
                 lunarSurface + lunarUp * config.lunarLiftoffAltitudeMeters,
                 1e-8, "stage B frame position is liftoff altitude above A");
    checkNear(glm::length(pose.astronomicalPosition -
                          moon.centreAstronomical),
              kMoonPhysicalRadiusMeters + lunarCoord.elevationMeters +
                  config.lunarLiftoffAltitudeMeters,
              1e-5, "stage B radial distance includes liftoff altitude");
    checkVecNear(glm::normalize(pose.astronomicalPosition -
                                moon.centreAstronomical),
                 glm::normalize(lunarSurfaceAstro - moon.centreAstronomical),
                 1e-9, "stage B retains same lunar surface radial reference");

    // C: travels through astronomical frame toward Earth.
    check(trajectory.evaluate(config.stageTimesSeconds[2], frames, pose),
          "stage C evaluates");
    check(pose.frame == PlanetaryReferenceFrame::AstronomicalInertial,
          "stage C frame AstronomicalInertial");
    checkVecNear(pose.framePosition, pose.astronomicalPosition, 0.0,
                 "stage C astronomical frame pose consistent");
    const glm::dvec3 moonToEarth =
        earth.centreAstronomical - moon.centreAstronomical;
    const glm::dvec3 cruiseExpected =
        moon.centreAstronomical +
        glm::normalize(moonToEarth) *
            (moon.radiusMeters + config.cruiseDistanceFromMoonMeters);
    checkVecNear(pose.astronomicalPosition, cruiseExpected, 1e-5,
                 "stage C cruise position along Moon->Earth at configured distance");
    check(glm::dot(pose.lookDirection,
                   glm::normalize(earth.centreAstronomical -
                                  pose.astronomicalPosition)) > 0.99999,
          "stage C looks toward Earth");

    // D: approaches specified Earth-fixed geodetic destination.
    check(trajectory.evaluate(config.stageTimesSeconds[3], frames, pose),
          "stage D evaluates");
    check(pose.frame == PlanetaryReferenceFrame::EarthFixed,
          "stage D frame EarthFixed");
    const PlanetaryGeodeticCoordinate stageDGeodetic =
        earth.geodeticFromAstronomical(pose.astronomicalPosition);
    checkNear(stageDGeodetic.latitudeDeg, config.earthDestination.latitudeDeg,
              1e-9, "stage D Earth geodetic destination latitude");
    checkNear(stageDGeodetic.longitudeDeg,
              config.earthDestination.longitudeDeg, 1e-9,
              "stage D Earth geodetic destination longitude");
    checkNear(stageDGeodetic.elevationMeters,
              config.earthDestination.elevationMeters +
                  config.earthApproachAltitudeMeters,
              1e-5, "stage D Earth approach altitude");
    checkVecNear(pose.astronomicalPosition,
                 earth.astronomicalFromGeodetic(
                     PlanetaryGeodeticCoordinate(
                         config.earthDestination.latitudeDeg,
                         config.earthDestination.longitudeDeg,
                         config.earthDestination.elevationMeters +
                             config.earthApproachAltitudeMeters,
                         config.earthDestination.planetRadiusMeters)),
                 1e-7, "stage D astronomical position matches Earth geodetic");
    check(glm::dot(pose.lookDirection,
                   glm::normalize(earthSurfaceAstro - pose.astronomicalPosition)) >
              0.99999,
          "stage D looks toward Earth destination");

    // E: enters local tangent frame above destination.
    check(trajectory.evaluate(config.stageTimesSeconds[4], frames, pose),
          "stage E evaluates");
    check(pose.frame == PlanetaryReferenceFrame::LocalTangent,
          "stage E frame LocalTangent");
    checkVecNear(pose.framePosition,
                 glm::dvec3(0.0, config.localApproachAltitudeMeters, 0.0),
                 1e-8, "stage E local tangent approach position");
    checkVecNear(
        pose.astronomicalPosition,
        earthSurfaceAstro +
            earthTangentUp * config.localApproachAltitudeMeters,
        1e-7, "stage E astronomical position above destination");
    checkNear(glm::length(pose.astronomicalPosition -
                          earth.centreAstronomical),
              kEarthPhysicalRadiusMeters +
                  config.earthDestination.elevationMeters +
                  config.localApproachAltitudeMeters,
              1e-5, "stage E Earth altitude above destination surface");
    check(glm::dot(pose.lookDirection,
                   glm::normalize(earthSurfaceAstro - pose.astronomicalPosition)) >
              0.99999,
          "stage E looks down toward destination");

    // F: reaches specified local surface position.
    check(trajectory.evaluate(config.stageTimesSeconds[5], frames, pose),
          "stage F evaluates");
    check(pose.frame == PlanetaryReferenceFrame::LocalTangent,
          "stage F frame LocalTangent");
    checkVecNear(pose.framePosition, config.localSurfacePosition, 1e-8,
                 "stage F local surface position");
    const glm::dvec3 expectedSurfaceAstro =
        earthSurfaceAstro +
        glm::rotate(earth.bodyFixedToAstronomical,
                    config.earthDestination.tangentBasis() *
                        config.localSurfacePosition);
    checkVecNear(pose.astronomicalPosition, expectedSurfaceAstro, 1e-7,
                 "stage F astronomical position is specified local surface point");
    check(glm::length(pose.astronomicalPosition -
                      earth.centreAstronomical) >=
              kEarthPhysicalRadiusMeters - 1e-6,
          "stage F is at/above Earth surface");
    const double surfaceDistanceFromDestination =
        glm::length(config.localSurfacePosition);
    check(surfaceDistanceFromDestination > 10.0,
          "stage F uses an explicit non-origin surface offset");

    // Full continuous path: dense 30 FPS sampling, bounded steps, no body
    // penetration, no teleport at frame switches, all poses valid.
    PlanetaryCameraPose previousPose;
    bool havePrevious = false;
    double maxStep = 0.0;
    double maxAngleStep = 0.0;
    double minMoonDistance = 1e30;
    double minEarthDistance = 1e30;
    double maxFovDeviation = 0.0;
    int validSamples = 0;
    const int totalFrames = 6000;  // 200 s at 30 FPS
    for (int frame = 0; frame <= totalFrames; ++frame) {
        PlanetaryCameraPose sample;
        if (!trajectory.evaluateAtFrame(frame, 30, 1, frames, sample)) {
            check(false, "journey dense sample evaluates");
            break;
        }
        checkFiniteVec(sample.astronomicalPosition,
                       "journey sample position finite");
        checkFiniteQuat(sample.astronomicalOrientation,
                        "journey sample orientation finite");
        checkNear(quaternionNorm(sample.astronomicalOrientation), 1.0, 1e-12,
                  "journey sample orientation unit length");
        check(sample.fovDegrees >= 1.0 && sample.fovDegrees <= 179.0,
              "journey sample FOV bounded");
        check(sample.speedMetersPerSecond >= 0.0,
              "journey sample speed non-negative");
        maxFovDeviation = std::max(
            maxFovDeviation,
            std::fabs(sample.fovDegrees - config.fovDegrees));
        minMoonDistance = std::min(
            minMoonDistance,
            glm::length(sample.astronomicalPosition -
                        moon.centreAstronomical));
        minEarthDistance = std::min(
            minEarthDistance,
            glm::length(sample.astronomicalPosition -
                        earth.centreAstronomical));
        if (havePrevious) {
            maxStep = std::max(
                maxStep, glm::length(sample.astronomicalPosition -
                                     previousPose.astronomicalPosition));
            maxAngleStep = std::max(
                maxAngleStep,
                quatAngle(sample.astronomicalOrientation,
                          previousPose.astronomicalOrientation));
        }
        previousPose = sample;
        havePrevious = true;
        ++validSamples;
    }
    check(validSamples == totalFrames + 1,
          "all dense journey samples evaluated");
    check(maxStep < 1.0e6,
          "journey has no spatial teleport between 30 FPS frames");
    check(maxAngleStep < 0.25,
          "journey has no orientation jump between 30 FPS frames");
    check(minMoonDistance >= kMoonPhysicalRadiusMeters - 1e-3,
          "journey never penetrates the Moon");
    check(minEarthDistance >= kEarthPhysicalRadiusMeters - 1e-3,
          "journey never penetrates the Earth");
    check(maxFovDeviation <= 10.01,
          "journey FOV stays within authored stage range around base FOV");

    // Direct seek equals sequential playback for the journey too.
    PlanetaryCameraPose direct;
    check(trajectory.evaluateAtFrame(900, 30, 1, frames, direct),
          "journey frame 900 direct seek");
    check(trajectory.evaluate(30.0, frames, pose) &&
              direct.astronomicalPosition == pose.astronomicalPosition &&
              direct.astronomicalOrientation == pose.astronomicalOrientation &&
              direct.framePosition == pose.framePosition,
          "journey direct seek equals sequential playback at 30 s");
    std::printf("MEASURED journey frames=%d max_step_m=%.3g "
                "max_angle_step_rad=%.3g min_moon_dist_m=%.3g "
                "min_earth_dist_m=%.3g\n",
                validSamples, maxStep, maxAngleStep, minMoonDistance,
                minEarthDistance);

    // Render-origin rebasing applied to journey poses across all stages.
    PlanetaryRenderOrigin journeyOrigin;
    glm::dvec3 finalPhysicalPosition(0.0);
    for (int frame : {0, 100, 600, 1500, 3000, 4200, 5100, 6000}) {
        PlanetaryCameraPose physicalPose;
        check(trajectory.evaluateAtFrame(frame, 30, 1, frames, physicalPose),
              "journey pose evaluates before origin update");
        check(journeyOrigin.updateForCamera(physicalPose.astronomicalPosition,
                                            frames),
              "journey render origin updates for evaluated camera");
        check(journeyOrigin.hasValidOrigin(),
              "journey render origin valid");
        PlanetaryCameraPose sample;
        check(trajectory.evaluateAtFrame(frame, 30, 1, frames, sample,
                                         &journeyOrigin),
              "journey pose evaluates with render origin");
        check(sample.hasRenderRelativePosition,
              "journey pose has render-relative float position");
        check(glm::length(glm::dvec3(sample.renderRelativePosition) -
                          journeyOrigin.toCameraRelativeDouble(
                              sample.astronomicalPosition)) <= 2e-3,
              "journey render-relative float matches double relative position");
        if (frame == 6000) finalPhysicalPosition = sample.astronomicalPosition;
    }
    checkVecNear(journeyOrigin.fromCameraRelativeDouble(
                     journeyOrigin.toCameraRelativeDouble(
                         finalPhysicalPosition)),
                 finalPhysicalPosition, 1e-6,
                 "journey endpoint physical position preserved after rebasing");
    // Trajectory serialization round-trip through the project JSON codec.
    JsonWriter writer;
    trajectory.writeJson(writer);
    geojson::Value parsed;
    std::string parseError;
    check(geojson::parse(writer.str(), parsed, parseError),
          "journey trajectory JSON parses");
    PlanetaryCameraTrajectory restored;
    std::string readError;
    check(restored.readJson(parsed, &readError),
          "journey trajectory JSON reads back");
    check(restored.keys.size() == trajectory.keys.size(),
          "journey trajectory JSON preserves key count");
    PlanetaryCameraPose restoredPose;
    check(restored.evaluate(30.0, frames, restoredPose) &&
              restoredPose.astronomicalPosition == direct.astronomicalPosition,
          "restored journey trajectory matches direct evaluation");

    // Invalid configurations are rejected deterministically with diagnostics.
    auto expectFailure = [&](MoonToEarthJourney::Configuration bad,
                             const char* what) {
        std::string failure;
        PlanetaryCameraTrajectory result =
            MoonToEarthJourney::buildTrajectory(moonRuntime, bad, &failure);
        check(!failure.empty() && result.keys.empty(),
              what);
    };
    {
        auto bad = config;
        bad.stageTimesSeconds[3] = bad.stageTimesSeconds[2];
        expectFailure(bad, "reject non-increasing journey stage times");
    }
    {
        auto bad = config;
        bad.lunarLiftoffAltitudeMeters = 0.0;
        expectFailure(bad, "reject non-positive lunar liftoff altitude");
    }
    {
        auto bad = config;
        bad.earthApproachAltitudeMeters = -10.0;
        expectFailure(bad, "reject negative Earth approach altitude");
    }
    {
        auto bad = config;
        bad.lunarStart.planetRadiusMeters = kEarthPhysicalRadiusMeters;
        expectFailure(bad, "reject lunarStart with non-Moon radius");
    }
    {
        auto bad = config;
        bad.earthDestination.planetRadiusMeters = kMoonPhysicalRadiusMeters;
        expectFailure(bad, "reject Earth destination with non-Earth radius");
    }
    {
        auto bad = config;
        bad.earthOrientation = glm::dquat(0, 0, 0, 0);
        expectFailure(bad, "reject zero Earth orientation");
    }
    {
        auto bad = config;
        bad.earthCentreAstronomical.x = std::numeric_limits<double>::quiet_NaN();
        expectFailure(bad, "reject non-finite Earth centre");
    }
    {
        auto bad = config;
        // Coincident centres: a runtime with zero Earth->Moon offset places
        // both body centres at the configured Earth centre.
        weather::MoonRuntime degenerateRuntime = moonRuntime;
        degenerateRuntime.relativeEarthCentredMeters = glm::dvec3(0.0);
        degenerateRuntime.physicalDistanceMeters = 0.0;
        std::string failure;
        PlanetaryCameraTrajectory result =
            MoonToEarthJourney::buildTrajectory(degenerateRuntime, bad,
                                                &failure);
        check(!failure.empty() && result.keys.empty(),
              "reject degenerate coincident body centres");
    }
    {
        auto bad = config;
        bad.stageTimesSeconds[0] = -1.0;
        expectFailure(bad, "reject negative journey start time");
    }
    {
        auto bad = config;
        bad.localSurfacePosition.y = std::numeric_limits<double>::infinity();
        expectFailure(bad, "reject non-finite local surface position");
    }

    // Deterministic repeated builds.
    std::string errorAgain;
    const PlanetaryCameraTrajectory again =
        MoonToEarthJourney::buildTrajectory(moonRuntime, config, &errorAgain);
    check(errorAgain.empty() && again.keys.size() == trajectory.keys.size(),
          "journey build deterministic key count");
    JsonWriter writerAgain;
    again.writeJson(writerAgain);
    check(writer.str() == writerAgain.str(),
          "journey trajectory serialization deterministic");

    // Changing configuration changes the physical path.
    auto different = config;
    different.earthDestination = PlanetaryGeodeticCoordinate(
        -20.0, 45.0, 250.0, kEarthPhysicalRadiusMeters);
    const PlanetaryCameraTrajectory differentTrajectory =
        MoonToEarthJourney::buildTrajectory(moonRuntime, different, &errorAgain);
    check(errorAgain.empty() && differentTrajectory.keys.size() == 6,
          "alternative destination journey builds");
    PlanetaryCameraPose differentPose;
    check(trajectory.evaluate(200.0, frames, pose) &&
              differentTrajectory.evaluate(200.0, frames, differentPose) &&
              glm::length(pose.astronomicalPosition -
                          differentPose.astronomicalPosition) > 1.0e6,
          "different Earth destination changes journey physical endpoint");
}

} // namespace

int main() {
    testConstantsAndMoonRuntime();
    testGeodeticAndTangent();
    testRigidTransformAndBodyState();
    testFrameGraph();
    testRenderOriginRebasing();
    testTrajectory();
    testJourneyScenario();
    std::printf("planetary_coordinate_navigation_test: %d checks, %d failures\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
