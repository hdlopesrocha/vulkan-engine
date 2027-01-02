#include "src/core/animation/PlanetaryCameraTrajectory.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/io/GeoJsonValue.hpp"

namespace {

constexpr double kTimeEpsilon = 1e-12;
constexpr double kPi = 3.14159265358979323846;

bool finiteVec3(const glm::dvec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
bool finiteQuat(const glm::dquat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) &&
           std::isfinite(q.y) && std::isfinite(q.z);
}

double easeCurve(InterpolationMode mode, double u) {
    switch (mode) {
        case InterpolationMode::Constant:
        case InterpolationMode::Linear:
            return u;
        case InterpolationMode::Smoothstep:
            return u * u * (3.0 - 2.0 * u);
        case InterpolationMode::EaseIn:
            return u * u;
        case InterpolationMode::EaseOut:
            return 1.0 - (1.0 - u) * (1.0 - u);
        case InterpolationMode::EaseInOut:
            return u < 0.5 ? 4.0 * u * u * u
                           : 1.0 - std::pow(-2.0 * u + 2.0, 3.0) / 2.0;
        default:
            return u;
    }
}

glm::dquat slerpDouble(glm::dquat a, glm::dquat b, double t) {
    a = glm::normalize(a);
    b = glm::normalize(b);
    double dot = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
    if (dot < 0.0) {
        b = -b;
        dot = -dot;
    }
    dot = std::clamp(dot, -1.0, 1.0);
    t = std::clamp(t, 0.0, 1.0);
    if (dot > 0.9995) {
        glm::dquat result(a.w + (b.w - a.w) * t,
                          a.x + (b.x - a.x) * t,
                          a.y + (b.y - a.y) * t,
                          a.z + (b.z - a.z) * t);
        return glm::normalize(result);
    }
    const double theta = std::acos(dot);
    const double sinTheta = std::sin(theta);
    if (std::fabs(sinTheta) <= 1e-15) return a;
    const double w0 = std::sin((1.0 - t) * theta) / sinTheta;
    const double w1 = std::sin(t * theta) / sinTheta;
    glm::dquat result(a.w * w0 + b.w * w1,
                      a.x * w0 + b.x * w1,
                      a.y * w0 + b.y * w1,
                      a.z * w0 + b.z * w1);
    return glm::normalize(result);
}

glm::dvec3 hermiteVec(const glm::dvec3& p0, const glm::dvec3& p1,
                      const glm::dvec3& m0, const glm::dvec3& m1,
                      double u, double span) {
    const double u2 = u * u;
    const double u3 = u2 * u;
    const double h10 = u3 - 2.0 * u2 + u;
    const double h01 = -2.0 * u3 + 3.0 * u2;
    const double h11 = u3 - u2;
    return p0 + (p1 - p0) * h01 + m0 * (span * h10) + m1 * (span * h11);
}

double hermiteScalar(double p0, double p1, double m0, double m1,
                     double u, double span) {
    const double u2 = u * u;
    const double u3 = u2 * u;
    const double h10 = u3 - 2.0 * u2 + u;
    const double h01 = -2.0 * u3 + 3.0 * u2;
    const double h11 = u3 - u2;
    return p0 + (p1 - p0) * h01 + m0 * (span * h10) + m1 * (span * h11);
}

bool sameTangentAnchor(const PlanetaryTrajectoryKey& a,
                       const PlanetaryTrajectoryKey& b) {
    if (a.hasAnchor != b.hasAnchor) return false;
    if (!a.hasAnchor) return true;
    return a.anchor == b.anchor;
}

struct ResolvedKey {
    glm::dvec3 position{0.0};
    glm::dquat orientation{1.0, 0.0, 0.0, 0.0};
    double fovDegrees = 60.0;
    double speed = 0.0;
};

} // namespace

void PlanetaryCameraTrajectory::sortKeys() {
    std::stable_sort(keys.begin(), keys.end(),
                     [](const PlanetaryTrajectoryKey& a,
                        const PlanetaryTrajectoryKey& b) {
                         return a.timeSeconds < b.timeSeconds;
                     });
}

int PlanetaryCameraTrajectory::addKey(const PlanetaryTrajectoryKey& key) {
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (std::fabs(keys[i].timeSeconds - key.timeSeconds) <= 1e-9) {
            keys[i] = key;
            sortKeys();
            for (std::size_t j = 0; j < keys.size(); ++j) {
                if (std::fabs(keys[j].timeSeconds - key.timeSeconds) <= 1e-9)
                    return static_cast<int>(j);
            }
        }
    }
    keys.push_back(key);
    sortKeys();
    for (std::size_t i = 0; i < keys.size(); ++i) {
        if (keys[i].timeSeconds == key.timeSeconds) return static_cast<int>(i);
    }
    return static_cast<int>(keys.size()) - 1;
}

bool PlanetaryCameraTrajectory::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (keys.empty()) return true;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        std::string keyError;
        if (!keys[i].isValid(&keyError))
            return fail("key " + std::to_string(i) + ": " + keyError);
        if (i > 0 && !(keys[i].timeSeconds > keys[i - 1].timeSeconds + kTimeEpsilon))
            return fail("trajectory keys must be strictly increasing in time");
        if (keys[i].frame == PlanetaryReferenceFrame::LocalTangent &&
            !keys[i].hasAnchor)
            return fail("key " + std::to_string(i) +
                        ": local-tangent frame requires anchor");
    }
    return true;
}

bool PlanetaryCameraTrajectory::evaluate(
    double timeSeconds, const PlanetaryFrameSystem& frames,
    PlanetaryCameraPose& out, const PlanetaryRenderOrigin* renderOrigin) const {
    if (!enabled || keys.empty() || !std::isfinite(timeSeconds)) return false;

    auto resolveKey = [&](std::size_t index, ResolvedKey& resolved) -> bool {
        const PlanetaryTrajectoryKey& key = keys[index];
        const PlanetaryTangentAnchor* anchor =
            key.hasAnchor ? &key.anchor : nullptr;
        if (key.frame == PlanetaryReferenceFrame::LocalTangent && !anchor)
            return false;
        if (!frames.framePositionToAstronomical(key.frame, key.position,
                                                resolved.position, anchor,
                                                renderOrigin))
            return false;
        if (!frames.frameOrientationToAstronomical(key.frame, key.orientation,
                                                   resolved.orientation, anchor))
            return false;
        resolved.fovDegrees = key.fovDegrees;
        resolved.speed = key.speedMetersPerSecond;
        return true;
    };

    auto assignExactKey = [&](std::size_t index) -> bool {
        ResolvedKey resolved;
        if (!resolveKey(index, resolved)) return false;
        out.timeSeconds = timeSeconds;
        out.astronomicalPosition = resolved.position;
        out.astronomicalOrientation = resolved.orientation;
        out.fovDegrees = resolved.fovDegrees;
        out.speedMetersPerSecond = resolved.speed;
        out.frame = keys[index].frame;
        out.framePosition = keys[index].position;
        out.frameOrientation = glm::normalize(keys[index].orientation);
        return true;
    };

    const std::size_t n = keys.size();
    if (timeSeconds <= keys.front().timeSeconds) {
        if (!assignExactKey(0)) return false;
    } else if (timeSeconds >= keys.back().timeSeconds) {
        if (!assignExactKey(n - 1)) return false;
    } else {
        std::size_t lo = 0;
        std::size_t hi = n - 1;
        while (lo + 1 < hi) {
            const std::size_t mid = (lo + hi) / 2;
            if (keys[mid].timeSeconds <= timeSeconds) lo = mid;
            else hi = mid;
        }
        // A pose evaluated exactly at a key timestamp adopts that key's
        // explicit reference frame, even when the following segment switches
        // to a different frame.
        if (std::fabs(timeSeconds - keys[lo].timeSeconds) <= kTimeEpsilon) {
            if (!assignExactKey(lo)) return false;
            out.astronomicalOrientation =
                glm::normalize(out.astronomicalOrientation);
            out.lookDirection = glm::normalize(
                glm::rotate(out.astronomicalOrientation,
                            glm::dvec3(0.0, 0.0, -1.0)));
            out.valid = finiteVec3(out.astronomicalPosition) &&
                        finiteQuat(out.astronomicalOrientation) &&
                        finiteVec3(out.lookDirection);
            if (!out.valid) return false;
            if (renderOrigin && renderOrigin->hasValidOrigin()) {
                out.hasRenderRelativePosition = true;
                out.renderRelativePosition =
                    renderOrigin->toCameraRelativeFloat(
                        out.astronomicalPosition);
            } else {
                out.hasRenderRelativePosition = false;
                out.renderRelativePosition = glm::vec3(0.0f);
            }
            return true;
        }
        ResolvedKey left;
        ResolvedKey right;
        if (!resolveKey(lo, left) || !resolveKey(lo + 1, right)) return false;
        const double t0 = keys[lo].timeSeconds;
        const double t1 = keys[lo + 1].timeSeconds;
        const double span = t1 - t0;
        if (!(span > kTimeEpsilon)) return false;
        const double u = std::clamp((timeSeconds - t0) / span, 0.0, 1.0);
        InterpolationMode mode = keys[lo].interpolation;
        if (mode == InterpolationMode::Inherit)
            mode = InterpolationMode::CatmullRom;

        const bool spline = (mode == InterpolationMode::Hermite ||
                             mode == InterpolationMode::CatmullRom);
        glm::dvec3 position = left.position;
        double fov = left.fovDegrees;
        double speed = left.speed;
        double orientationT = 0.0;
        if (mode == InterpolationMode::Constant) {
            orientationT = 0.0;
        } else if (spline) {
            orientationT = u;
        } else {
            orientationT = easeCurve(mode, u);
        }

        if (mode == InterpolationMode::Constant) {
            position = left.position;
            fov = left.fovDegrees;
            speed = left.speed;
        } else if (spline) {
            auto slopePosition = [&](std::size_t index,
                                     const glm::dvec3& current,
                                     glm::dvec3& slopeOut) -> bool {
                if (n <= 1) { slopeOut = glm::dvec3(0.0); return true; }
                if (index == 0) {
                    ResolvedKey next;
                    if (!resolveKey(1, next)) return false;
                    const double dt = keys[1].timeSeconds - keys[0].timeSeconds;
                    slopeOut = dt > kTimeEpsilon
                        ? (next.position - current) / dt : glm::dvec3(0.0);
                    return true;
                }
                if (index == n - 1) {
                    ResolvedKey prev;
                    if (!resolveKey(n - 2, prev)) return false;
                    const double dt = keys[n - 1].timeSeconds -
                                      keys[n - 2].timeSeconds;
                    slopeOut = dt > kTimeEpsilon
                        ? (current - prev.position) / dt : glm::dvec3(0.0);
                    return true;
                }
                ResolvedKey prev;
                ResolvedKey next;
                if (!resolveKey(index - 1, prev) ||
                    !resolveKey(index + 1, next)) return false;
                const double dt = keys[index + 1].timeSeconds -
                                  keys[index - 1].timeSeconds;
                slopeOut = dt > kTimeEpsilon
                    ? (next.position - prev.position) / dt : glm::dvec3(0.0);
                return true;
            };
            glm::dvec3 m0(0.0), m1(0.0);
            if (!slopePosition(lo, left.position, m0) ||
                !slopePosition(lo + 1, right.position, m1)) return false;
            position = hermiteVec(left.position, right.position, m0, m1, u, span);

            auto slopeScalar = [&](std::size_t index, double current,
                                   double& slopeOut) {
                if (n <= 1) { slopeOut = 0.0; return; }
                if (index == 0) {
                    const double dt = keys[1].timeSeconds - keys[0].timeSeconds;
                    slopeOut = dt > kTimeEpsilon
                        ? (keys[1].fovDegrees - current) / dt : 0.0;
                } else if (index == n - 1) {
                    const double dt = keys[n - 1].timeSeconds -
                                      keys[n - 2].timeSeconds;
                    slopeOut = dt > kTimeEpsilon
                        ? (current - keys[n - 2].fovDegrees) / dt : 0.0;
                } else {
                    const double dt = keys[index + 1].timeSeconds -
                                      keys[index - 1].timeSeconds;
                    slopeOut = dt > kTimeEpsilon
                        ? (keys[index + 1].fovDegrees -
                           keys[index - 1].fovDegrees) / dt : 0.0;
                }
            };
            double fm0 = 0.0, fm1 = 0.0, sm0 = 0.0, sm1 = 0.0;
            slopeScalar(lo, left.fovDegrees, fm0);
            slopeScalar(lo + 1, right.fovDegrees, fm1);
            auto slopeSpeed = [&](std::size_t index, double current,
                                  double& slopeOut) {
                if (n <= 1) { slopeOut = 0.0; return; }
                if (index == 0) {
                    const double dt = keys[1].timeSeconds - keys[0].timeSeconds;
                    slopeOut = dt > kTimeEpsilon
                        ? (keys[1].speedMetersPerSecond - current) / dt : 0.0;
                } else if (index == n - 1) {
                    const double dt = keys[n - 1].timeSeconds -
                                      keys[n - 2].timeSeconds;
                    slopeOut = dt > kTimeEpsilon
                        ? (current - keys[n - 2].speedMetersPerSecond) / dt : 0.0;
                } else {
                    const double dt = keys[index + 1].timeSeconds -
                                      keys[index - 1].timeSeconds;
                    slopeOut = dt > kTimeEpsilon
                        ? (keys[index + 1].speedMetersPerSecond -
                           keys[index - 1].speedMetersPerSecond) / dt : 0.0;
                }
            };
            slopeSpeed(lo, left.speed, sm0);
            slopeSpeed(lo + 1, right.speed, sm1);
            fov = hermiteScalar(left.fovDegrees, right.fovDegrees, fm0, fm1, u, span);
            speed = hermiteScalar(left.speed, right.speed, sm0, sm1, u, span);
        } else {
            const double t = easeCurve(mode, u);
            position = left.position + (right.position - left.position) * t;
            fov = left.fovDegrees + (right.fovDegrees - left.fovDegrees) * t;
            speed = left.speed + (right.speed - left.speed) * t;
        }

        out.timeSeconds = timeSeconds;
        out.astronomicalPosition = position;
        out.astronomicalOrientation = slerpDouble(left.orientation,
                                                   right.orientation,
                                                   orientationT);
        out.fovDegrees = std::clamp(fov, 1.0, 179.0);
        out.speedMetersPerSecond = std::max(0.0, speed);

        const bool sameFrame = keys[lo].frame == keys[lo + 1].frame &&
            (keys[lo].frame != PlanetaryReferenceFrame::LocalTangent ||
             sameTangentAnchor(keys[lo], keys[lo + 1]));
        if (sameFrame) {
            out.frame = keys[lo].frame;
            const PlanetaryTangentAnchor* outputAnchor =
                keys[lo].hasAnchor ? &keys[lo].anchor : nullptr;
            if (!frames.astronomicalPositionToFrame(
                    out.frame, position, out.framePosition, outputAnchor,
                    renderOrigin))
                return false;
            if (!frames.astronomicalOrientationToFrame(
                    out.frame, out.astronomicalOrientation,
                    out.frameOrientation, outputAnchor))
                return false;
        } else {
            out.frame = PlanetaryReferenceFrame::AstronomicalInertial;
            out.framePosition = position;
            out.frameOrientation = out.astronomicalOrientation;
        }
    }

    out.astronomicalOrientation = glm::normalize(out.astronomicalOrientation);
    out.lookDirection = glm::normalize(
        glm::rotate(out.astronomicalOrientation, glm::dvec3(0.0, 0.0, -1.0)));
    out.valid = finiteVec3(out.astronomicalPosition) &&
                finiteQuat(out.astronomicalOrientation) &&
                finiteVec3(out.lookDirection);
    if (!out.valid) return false;
    if (renderOrigin && renderOrigin->hasValidOrigin()) {
        out.hasRenderRelativePosition = true;
        out.renderRelativePosition =
            renderOrigin->toCameraRelativeFloat(out.astronomicalPosition);
    } else {
        out.hasRenderRelativePosition = false;
        out.renderRelativePosition = glm::vec3(0.0f);
    }
    return true;
}

bool PlanetaryCameraTrajectory::evaluateAtFrame(
    int64_t frameIndex, int64_t fpsNumerator, int64_t fpsDenominator,
    const PlanetaryFrameSystem& frames, PlanetaryCameraPose& out,
    const PlanetaryRenderOrigin* renderOrigin) const {
    if (fpsNumerator <= 0 || fpsDenominator <= 0) return false;
    const double time = static_cast<double>(frameIndex) *
                        static_cast<double>(fpsDenominator) /
                        static_cast<double>(fpsNumerator);
    return evaluate(time, frames, out, renderOrigin);
}

void PlanetaryCameraTrajectory::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("version"); w.integer(1);
    w.key("enabled"); w.boolean(enabled);
    w.key("keys");
    w.beginArray();
    for (const PlanetaryTrajectoryKey& key : keys) {
        w.beginObject();
        w.key("time"); w.number(key.timeSeconds);
        w.key("frame"); w.string(planetaryReferenceFrameName(key.frame));
        w.key("position");
        w.beginArray();
        w.number(key.position.x); w.number(key.position.y); w.number(key.position.z);
        w.endArray();
        w.key("orientation");
        w.beginArray();
        w.number(key.orientation.w); w.number(key.orientation.x);
        w.number(key.orientation.y); w.number(key.orientation.z);
        w.endArray();
        w.key("fovDegrees"); w.number(key.fovDegrees);
        w.key("speedMetersPerSecond"); w.number(key.speedMetersPerSecond);
        w.key("interpolation");
        w.string(interpolationModeName(key.interpolation));
        if (key.hasAnchor) {
            w.key("anchor");
            w.beginObject();
            w.key("body"); w.string(planetaryBodyIdName(key.anchor.body));
            w.key("latitudeDeg"); w.number(key.anchor.coordinate.latitudeDeg);
            w.key("longitudeDeg"); w.number(key.anchor.coordinate.longitudeDeg);
            w.key("elevationMeters"); w.number(key.anchor.coordinate.elevationMeters);
            w.key("planetRadiusMeters"); w.number(key.anchor.coordinate.planetRadiusMeters);
            w.endObject();
        }
        w.endObject();
    }
    w.endArray();
    w.endObject();
}

bool PlanetaryCameraTrajectory::readJson(const geojson::Value& node,
                                         std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("planetaryTrajectory must be an object");
    if (const auto* v = node.find("version"); v && v->type == geojson::Value::Type::Number) {
        if (static_cast<int>(std::llround(v->number)) != 1)
            return fail("unsupported planetaryTrajectory version");
    }
    if (const auto* v = node.find("enabled"); v && v->type == geojson::Value::Type::Bool)
        enabled = v->boolean;
    const auto* keysNode = node.find("keys");
    if (!keysNode || !keysNode->isArray())
        return fail("planetaryTrajectory.keys must be an array");
    std::vector<PlanetaryTrajectoryKey> parsed;
    parsed.reserve(keysNode->array.size());
    for (std::size_t i = 0; i < keysNode->array.size(); ++i) {
        const geojson::Value& kn = keysNode->array[i];
        if (!kn.isObject())
            return fail("planetaryTrajectory key " + std::to_string(i) +
                        " must be an object");
        auto readNumber = [&](const geojson::Value& obj, const char* name,
                              double& out) -> bool {
            const auto* v = obj.find(name);
            if (!v || v->type != geojson::Value::Type::Number ||
                !std::isfinite(v->number))
                return false;
            out = v->number;
            return true;
        };
        PlanetaryTrajectoryKey key;
        if (!readNumber(kn, "time", key.timeSeconds))
            return fail("planetaryTrajectory key " + std::to_string(i) +
                        " missing finite time");
        const auto* frameNode = kn.find("frame");
        if (!frameNode || frameNode->type != geojson::Value::Type::String ||
            !planetaryReferenceFrameFromName(frameNode->string.c_str(), key.frame))
            return fail("planetaryTrajectory key " + std::to_string(i) +
                        " has invalid frame");
        const auto* posNode = kn.find("position");
        if (!posNode || !posNode->isArray() || posNode->array.size() < 3)
            return fail("planetaryTrajectory key " + std::to_string(i) +
                        " position must be a 3-number array");
        for (int c = 0; c < 3; ++c) {
            const auto& v = posNode->array[static_cast<std::size_t>(c)];
            if (v.type != geojson::Value::Type::Number || !std::isfinite(v.number))
                return fail("planetaryTrajectory key " + std::to_string(i) +
                            " position must be finite");
            key.position[c] = v.number;
        }
        const auto* oriNode = kn.find("orientation");
        if (!oriNode || !oriNode->isArray() || oriNode->array.size() < 4)
            return fail("planetaryTrajectory key " + std::to_string(i) +
                        " orientation must be a 4-number [w,x,y,z] array");
        double orientationValues[4] = {1.0, 0.0, 0.0, 0.0};
        for (int c = 0; c < 4; ++c) {
            const auto& v = oriNode->array[static_cast<std::size_t>(c)];
            if (v.type != geojson::Value::Type::Number || !std::isfinite(v.number))
                return fail("planetaryTrajectory key " + std::to_string(i) +
                            " orientation must be finite");
            orientationValues[c] = v.number;
        }
        key.orientation = glm::dquat(orientationValues[0], orientationValues[1],
                                     orientationValues[2], orientationValues[3]);
        if (const auto* v = kn.find("fovDegrees")) {
            if (v->type != geojson::Value::Type::Number || !std::isfinite(v->number))
                return fail("planetaryTrajectory key " + std::to_string(i) +
                            " fovDegrees must be finite");
            key.fovDegrees = v->number;
        }
        if (const auto* v = kn.find("speedMetersPerSecond")) {
            if (v->type != geojson::Value::Type::Number || !std::isfinite(v->number))
                return fail("planetaryTrajectory key " + std::to_string(i) +
                            " speedMetersPerSecond must be finite");
            key.speedMetersPerSecond = v->number;
        }
        if (const auto* v = kn.find("interpolation")) {
            if (v->type != geojson::Value::Type::String ||
                !interpolationModeFromName(v->string.c_str(), key.interpolation))
                return fail("planetaryTrajectory key " + std::to_string(i) +
                            " has invalid interpolation");
        }
        if (const auto* anchorNode = kn.find("anchor")) {
            if (!anchorNode->isObject())
                return fail("planetaryTrajectory key " + std::to_string(i) +
                            " anchor must be an object");
            const auto* bodyNode = anchorNode->find("body");
            PlanetaryBodyId body = PlanetaryBodyId::Earth;
            if (!bodyNode || bodyNode->type != geojson::Value::Type::String ||
                !planetaryBodyIdFromName(bodyNode->string.c_str(), body))
                return fail("planetaryTrajectory key " + std::to_string(i) +
                            " anchor has invalid body");
            double lat = 0.0, lon = 0.0, elev = 0.0, radius = kEarthPhysicalRadiusMeters;
            if (!readNumber(*anchorNode, "latitudeDeg", lat) ||
                !readNumber(*anchorNode, "longitudeDeg", lon) ||
                !readNumber(*anchorNode, "elevationMeters", elev) ||
                !readNumber(*anchorNode, "planetRadiusMeters", radius))
                return fail("planetaryTrajectory key " + std::to_string(i) +
                            " anchor has invalid coordinates");
            if (lat < -90.0 || lat > 90.0 || radius < 1.0)
                return fail("planetaryTrajectory key " + std::to_string(i) +
                            " anchor coordinates out of range");
            key.anchor.body = body;
            key.anchor.coordinate = PlanetaryGeodeticCoordinate(lat, lon, elev, radius);
            key.hasAnchor = true;
        }
        std::string keyError;
        if (!key.isValid(&keyError))
            return fail("planetaryTrajectory key " + std::to_string(i) + ": " +
                        keyError);
        parsed.push_back(key);
    }
    keys = std::move(parsed);
    sortKeys();
    return validate(error);
}
