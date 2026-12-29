#pragma once

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/geotime/GeologicalInfluenceShape.hpp"

// Spatial support and smooth falloff for a geological event. Bank/boundary
// systems use the optional map bounds; circle/ellipse use radiusX/radiusZ and
// band uses an oriented capsule of half-width radiusX and half-length radiusZ.
struct GeologicalSpatialInfluence {
    GeologicalInfluenceShape shape = GeologicalInfluenceShape::WholeMap;
    float centerX = 0.0f;
    float centerZ = 0.0f;
    float radiusX = 2048.0f;
    float radiusZ = 2048.0f;
    float orientationDegrees = 0.0f;
    float edgeSoftness = 0.35f;

    void sanitize();
    float weightAt(float x, float z, const BoundingBox& bounds) const;
    geojson::Value toJson() const;
    void fromJson(const geojson::Value& node);
};
