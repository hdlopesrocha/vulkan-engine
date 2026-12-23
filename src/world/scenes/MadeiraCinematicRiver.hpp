#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

class GeoReferenceDocument;

// CPU-only helper for the Madeira river cinematic corridor. It projects one
// named OpenStreetMap waterway centreline from the Madeira OSM water extract
// (WGS 84 lon/lat -> UTM 28N -> scene metres, +X east, +Z south) and exposes
// deterministic arc-length sampling for camera/vegetation placement and CPU
// validation tests. It contains no Vulkan, GDAL or tree dependencies.
class MadeiraCinematicRiver {
public:
    // Featured river of the Madeira river cinematic: Ribeira da Janela, the
    // long northwest Madeira valley (about 14.8 km) whose middle/lower reaches
    // run through dense OSM-mapped laurisilva woodland.
    static constexpr const char* kRiverName = "Ribeira da Janela";

    // Resolves a configured OSM data path from the run directory (bin/ or the
    // repository root), mirroring the other OSM readers.
    static std::string resolveDataPath(const std::string& configured);

    // Loads the longest line feature whose `properties.name` equals
    // `featureName` (and whose `waterway` is river/stream/canal) from the
    // water GeoJSON and returns its world-space XZ polyline (+X east, +Z
    // south), matching OsmWaterAreas' scene mapping.
    static bool loadWorldPolyline(const GeoReferenceDocument& geo,
                                  const std::string& featureName,
                                  const std::string& waterDataPath,
                                  std::vector<glm::vec2>& outWorldXZ,
                                  std::string* error = nullptr);

    // Total arc length in world metres.
    static float polylineLength(const std::vector<glm::vec2>& points);

    // Samples a point and unit tangent at `distanceAlong` metres from the
    // first vertex. Distances are clamped to the polyline extent. Returns
    // false when the polyline is empty.
    static bool samplePolyline(const std::vector<glm::vec2>& points,
                               float distanceAlong,
                               glm::vec2& outPoint,
                               glm::vec2& outTangent);
};
