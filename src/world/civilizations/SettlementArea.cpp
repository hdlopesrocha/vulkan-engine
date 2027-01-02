#include "src/world/civilizations/SettlementArea.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value jstr(const std::string& value) {
    geojson::Value out;
    out.type = geojson::Value::Type::String;
    out.string = value;
    return out;
}

geojson::Value jnum(double value) {
    geojson::Value out;
    out.type = geojson::Value::Type::Number;
    out.number = value;
    return out;
}

double orient(const glm::dvec2& a, const glm::dvec2& b, const glm::dvec2& c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

bool onSegment(const glm::dvec2& p, const glm::dvec2& a, const glm::dvec2& b,
               double eps) {
    return std::min(a.x, b.x) - eps <= p.x &&
           p.x <= std::max(a.x, b.x) + eps &&
           std::min(a.y, b.y) - eps <= p.y &&
           p.y <= std::max(a.y, b.y) + eps;
}

bool segmentsIntersect(const glm::dvec2& a, const glm::dvec2& b,
                       const glm::dvec2& c, const glm::dvec2& d,
                       double eps) {
    const double o1 = orient(a, b, c);
    const double o2 = orient(a, b, d);
    const double o3 = orient(c, d, a);
    const double o4 = orient(c, d, b);
    const double tol = eps * eps;
    if (((o1 > tol && o2 < -tol) || (o1 < -tol && o2 > tol)) &&
        ((o3 > tol && o4 < -tol) || (o3 < -tol && o4 > tol)))
        return true;
    if (std::fabs(o1) <= tol && onSegment(c, a, b, eps)) return true;
    if (std::fabs(o2) <= tol && onSegment(d, a, b, eps)) return true;
    if (std::fabs(o3) <= tol && onSegment(a, c, d, eps)) return true;
    if (std::fabs(o4) <= tol && onSegment(b, c, d, eps)) return true;
    return false;
}

} // namespace

double SettlementArea::polygonSignedArea(
    const std::vector<glm::dvec2>& polygon) {
    if (polygon.size() < 3) return 0.0;
    double sum = 0.0;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const glm::dvec2& a = polygon[i];
        const glm::dvec2& b = polygon[(i + 1) % polygon.size()];
        sum += a.x * b.y - b.x * a.y;
    }
    return 0.5 * sum;
}

double SettlementArea::distancePointToSegment(const glm::dvec2& point,
                                              const glm::dvec2& a,
                                              const glm::dvec2& b) {
    const glm::dvec2 ab = b - a;
    const double denom = glm::dot(ab, ab);
    if (!(denom > 1.0e-18)) return glm::length(point - a);
    const double t = std::clamp(glm::dot(point - a, ab) / denom, 0.0, 1.0);
    return glm::length(point - (a + ab * t));
}

bool SettlementArea::pointInPolygon(const std::vector<glm::dvec2>& polygon,
                                    const glm::dvec2& point,
                                    bool includeBoundary,
                                    double toleranceMeters) {
    if (polygon.size() < 3) return false;
    const double eps = std::max(0.0, toleranceMeters);
    double minEdgeDistance = std::numeric_limits<double>::max();
    bool inside = false;
    for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size();
         j = i++) {
        const glm::dvec2& a = polygon[j];
        const glm::dvec2& b = polygon[i];
        minEdgeDistance =
            std::min(minEdgeDistance, distancePointToSegment(point, a, b));
        const bool crosses =
            ((a.y > point.y) != (b.y > point.y)) &&
            (point.x <
             (b.x - a.x) * (point.y - a.y) / (b.y - a.y + 1.0e-300) + a.x);
        if (crosses) inside = !inside;
    }
    if (includeBoundary && minEdgeDistance <= eps) return true;
    return inside;
}

bool SettlementArea::polygonIsSimple(const std::vector<glm::dvec2>& polygon,
                                     std::string* error) {
    if (polygon.size() < 3) {
        if (error) *error = "polygon requires at least 3 vertices";
        return false;
    }
    for (const glm::dvec2& p : polygon) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) {
            if (error) *error = "polygon contains non-finite coordinates";
            return false;
        }
    }
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const glm::dvec2& a = polygon[i];
        const glm::dvec2& b = polygon[(i + 1) % polygon.size()];
        if (glm::length(b - a) <= 1.0e-9) {
            if (error) *error = "polygon contains a zero-length edge";
            return false;
        }
    }
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const glm::dvec2& a = polygon[i];
        const glm::dvec2& b = polygon[(i + 1) % polygon.size()];
        for (std::size_t j = i + 1; j < polygon.size(); ++j) {
            if (j == i || (j + 1) % polygon.size() == i ||
                j == (i + 1) % polygon.size())
                continue;
            const glm::dvec2& c = polygon[j];
            const glm::dvec2& d = polygon[(j + 1) % polygon.size()];
            if (segmentsIntersect(a, b, c, d, 1.0e-9)) {
                if (error) *error = "polygon is self-intersecting";
                return false;
            }
        }
        // Adjacent edges may only meet at their shared vertex. Reject
        // collinear backtracking overlaps.
        const std::size_t prev = (i + polygon.size() - 1) % polygon.size();
        const glm::dvec2& p0 = polygon[prev];
        const glm::dvec2& p1 = polygon[i];
        const glm::dvec2& p2 = polygon[(i + 1) % polygon.size()];
        if (std::fabs(orient(p0, p1, p2)) <= 1.0e-12) {
            const glm::dvec2 v0 = p1 - p0;
            const glm::dvec2 v1 = p2 - p1;
            if (glm::dot(v0, v1) < -1.0e-12) {
                if (error) *error = "polygon has collinear backtracking edge";
                return false;
            }
        }
    }
    return true;
}

bool SettlementArea::validate(std::string* error) const {
    if (id.empty()) {
        if (error) *error = "settlement area id is empty";
        return false;
    }
    if (!std::isfinite(targetDensityBuildingsPerHectare) ||
        targetDensityBuildingsPerHectare < 0.0) {
        if (error) *error = "settlement area target density is invalid";
        return false;
    }
    std::string boundaryError;
    if (!polygonIsSimple(boundary, &boundaryError)) {
        if (error) *error = boundaryError;
        return false;
    }
    if (!(std::fabs(polygonSignedArea(boundary)) > 1.0e-4)) {
        if (error) *error = "settlement area has zero/degenerate area";
        return false;
    }
    return true;
}

double SettlementArea::signedArea() const {
    return polygonSignedArea(boundary);
}

double SettlementArea::area() const { return std::fabs(signedArea()); }

bool SettlementArea::bounds(glm::dvec2& minOut, glm::dvec2& maxOut) const {
    if (boundary.empty()) return false;
    minOut = glm::dvec2(std::numeric_limits<double>::max());
    maxOut = glm::dvec2(std::numeric_limits<double>::lowest());
    for (const glm::dvec2& p : boundary) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) return false;
        minOut = glm::min(minOut, p);
        maxOut = glm::max(maxOut, p);
    }
    return true;
}

bool SettlementArea::contains(const glm::dvec2& point, bool includeBoundary,
                              double toleranceMeters) const {
    return pointInPolygon(boundary, point, includeBoundary, toleranceMeters);
}

geojson::Value SettlementArea::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "id", jstr(id));
    documentJsonSetMember(out, "name", jstr(name));
    documentJsonSetMember(out, "seed", jnum(static_cast<double>(seed)));
    documentJsonSetMember(out, "historicalContext",
                          jstr(historicalContext));
    documentJsonSetMember(out, "character", jstr(character));
    documentJsonSetMember(
        out, "targetDensityBuildingsPerHectare",
        jnum(targetDensityBuildingsPerHectare));
    geojson::Value polygon;
    polygon.type = geojson::Value::Type::Array;
    for (const glm::dvec2& p : boundary) {
        geojson::Value point;
        point.type = geojson::Value::Type::Array;
        point.array.push_back(jnum(p.x));
        point.array.push_back(jnum(p.y));
        polygon.array.push_back(std::move(point));
    }
    documentJsonSetMember(out, "boundary", std::move(polygon));
    return out;
}

bool SettlementArea::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    documentJsonReadString(value, "id", id);
    documentJsonReadString(value, "name", name);
    documentJsonReadString(value, "historicalContext", historicalContext);
    documentJsonReadString(value, "character", character);
    double number = 0.0;
    if (documentJsonReadNumber(value, "seed", number) && number >= 0.0)
        seed = static_cast<uint64_t>(number);
    if (documentJsonReadNumber(value, "targetDensityBuildingsPerHectare",
                               number))
        targetDensityBuildingsPerHectare = number;
    boundary.clear();
    if (const geojson::Value* polygon =
            documentJsonMember(value, "boundary");
        polygon && polygon->isArray()) {
        for (const geojson::Value& point : polygon->array) {
            if (!point.isArray() || point.array.size() < 2 ||
                point.array[0].type != geojson::Value::Type::Number ||
                point.array[1].type != geojson::Value::Type::Number)
                return false;
            boundary.emplace_back(point.array[0].number,
                                  point.array[1].number);
        }
    }
    return true;
}
