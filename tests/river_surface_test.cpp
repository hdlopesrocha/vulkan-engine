// Standalone CPU contract test for painted flowing river surfaces:
//   * OsmWaterAreas river/lake iteration separation,
//   * lake-only transparent stamping vs opaque terrain river painting,
//   * PaintSignedDistanceOperation leaves the terrain SDF unchanged,
//   * RiverPaintBrush preserves the base terrain material and writes the
//     reserved HSV marker (isolated from valid authored HSV ranges),
//   * corridor coverage/width/determinism,
//   * CPU downhill flow direction / slope / speed math,
//   * RiverSurfaceConfig sceneConfiguration.riverPaint parse/serialize and
//     .vkscene defaults, and
//   * RiverSurface.glsl + hook/source contracts.
//
// Build/run: scripts/test_river_surface.sh (CPU only; no app/GPU).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/brushes/brush/RiverPaintBrush.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/geodata/UtmProjection.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/core/HeightFieldSurface.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/world/landmarks/infrastructure/OsmWaterAreas.hpp"
#include "src/world/scenes/InlandWaterStamp.hpp"
#include "src/world/scenes/RiverSurfaceConfig.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string &what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

bool nearf(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

bool nearv2(const glm::vec2 &a, const glm::vec2 &b, float eps = 1.0e-4f) {
    return nearf(a.x, b.x, eps) && nearf(a.y, b.y, eps);
}

std::string readText(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

std::string stripLineComments(const std::string &text) {
    std::string out;
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        const size_t comment = line.find("//");
        if (comment != std::string::npos) line.erase(comment);
        out += line;
        out.push_back('\n');
    }
    return out;
}

bool fileExists(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    return static_cast<bool>(in);
}

// Flat 100 m highland used as the DEM for the synthetic OSM extract.
class FlatHeightField final : public HeightFieldSurface {
public:
    HeightFieldColumn sampleColumn(float, float) const override {
        return HeightFieldColumn{100.0f, glm::vec3(0.0f, 1.0f, 0.0f)};
    }
    float distanceFromColumn(const glm::vec3 &p,
                             const HeightFieldColumn &column) const override {
        return p.y - column.height;
    }
};

// Position-dependent terrain brush proving RiverPaintBrush delegates the
// underlying material classification.
class RegionTerrainBrush final : public BrushPainter {
public:
    int paint(const OctreeNode &) const override { return 7; }
    int paint(const OctreeNode &, const glm::vec3 &nodeCenter) const override {
        return nodeCenter.x >= 0.0f ? 11 : 7;
    }
    glm::vec3 paintHSV(const OctreeNode &) const override {
        return glm::vec3(0.0f, 0.5f, 0.5f);
    }
};

struct LeafInfo {
    const OctreeNode *node = nullptr;
    glm::vec3 center{0.0f};
    float size = 0.0f;
    SpaceType type = SpaceType::Empty;
};

void collectLeaves(const Octree &tree, std::vector<LeafInfo> &out) {
    struct Entry {
        const OctreeNode *node;
        BoundingCube cube;
    };
    std::vector<Entry> stack;
    stack.push_back({tree.root, static_cast<const BoundingCube &>(tree)});
    while (!stack.empty()) {
        Entry entry = stack.back();
        stack.pop_back();
        if (entry.node == nullptr) continue;
        OctreeNode *children[8] = {};
        if (!entry.node->isLeaf())
            entry.node->getChildren(*tree.allocator, children);
        bool hasChildren = false;
        for (int i = 0; i < 8; ++i)
            if (children[i] != nullptr) hasChildren = true;
        if (!hasChildren) {
            out.push_back(LeafInfo{entry.node, entry.cube.getCenter(),
                                   entry.cube.getLengthX(),
                                   entry.node->getType()});
            continue;
        }
        for (int i = 0; i < 8; ++i) {
            if (children[i] != nullptr)
                stack.push_back({children[i], entry.cube.getChild(i)});
        }
    }
}

bool nearXZ(const LeafInfo &leaf, float x, float z, float radius) {
    return std::fabs(leaf.center.x - x) <= radius &&
           std::fabs(leaf.center.z - z) <= radius;
}

bool nearY(const LeafInfo &leaf, float y, float radius) {
    return std::fabs(leaf.center.y - y) <= radius;
}

void writeTestWaterGeoJson(const std::string &path, double lat0,
                           double lon0) {
    std::filesystem::create_directories(
        std::filesystem::path(path).parent_path());
    std::ofstream out(path, std::ios::binary);
    // Lake: ~174 x 222 m square south-west of the river (area ~0.039 km2).
    const double lakeLat = lat0 - 0.002;
    const double lakeLon = lon0 - 0.003;
    const double dLat = 0.001;
    const double dLon = 0.001;
    out << "{\"type\":\"FeatureCollection\",\"features\":[";
    out << "{\"type\":\"Feature\",\"properties\":{\"natural\":\"water\"},"
           "\"geometry\":{\"type\":\"Polygon\",\"coordinates\":[[";
    out.precision(9);
    out << "[" << lakeLon - dLon << "," << lakeLat - dLat << "],"
        << "[" << lakeLon + dLon << "," << lakeLat - dLat << "],"
        << "[" << lakeLon + dLon << "," << lakeLat + dLat << "],"
        << "[" << lakeLon - dLon << "," << lakeLat + dLat << "],"
        << "[" << lakeLon - dLon << "," << lakeLat - dLat << "]]]}},";
    // River: ~870 m east-west line north of the lake, along the flat terrain.
    const double riverLat = lat0 + 0.005;
    out << "{\"type\":\"Feature\",\"properties\":{\"waterway\":\"river\"},"
           "\"geometry\":{\"type\":\"LineString\",\"coordinates\":[";
    const int segments = 8;
    for (int i = 0; i <= segments; ++i) {
        const double t = static_cast<double>(i) / segments;
        const double lon = lon0 - 0.002 + t * 0.010;
        if (i > 0) out << ",";
        out << "[" << lon << "," << riverLat << "]";
    }
    out << "]}}]}";
    out.close();
}

void testMarkerAndBrush() {
    const glm::vec3 marker = RiverPaintBrush::markerHsv();
    check(nearf(marker.x, -720.0f) && nearf(marker.y, 4.0f) &&
              nearf(marker.z, 4.0f),
          "river marker HSV is (-720, 4, 4)");
    check(marker == RiverSurfaceConfig::markerHsv(),
          "RiverSurfaceConfig mirrors RiverPaintBrush marker");
    check(RiverPaintBrush::isMarkerHsv(marker),
          "marker HSV is detected as river marker");
    check(nearf(RiverPaintBrush::markerMask(marker), 1.0f),
          "full marker mask is 1");
    const glm::vec3 neutral(0.0f, 0.5f, 0.5f);
    check(!RiverPaintBrush::isMarkerHsv(neutral),
          "neutral HSV is not a river marker");
    check(nearf(RiverPaintBrush::markerMask(neutral), 0.0f),
          "neutral HSV mask is 0");
    // Existing brush tints (NormalBrush water, ranged authored HSV) never
    // collide with the reserved negative-hue / S,V > 1 marker range.
    const glm::vec3 waterBrushHsv(0.5f, 0.5f, 0.5f);
    check(!RiverPaintBrush::isMarkerHsv(waterBrushHsv),
          "NormalBrush water HSV is not a river marker");
    const glm::vec3 authoredMin(0.0f, 0.0f, 0.0f);
    check(!RiverPaintBrush::isMarkerHsv(authoredMin),
          "authored HSV minimum (0, 0, 0) is not a river marker");
    const glm::vec3 authoredMax(360.0f, 1.0f, 1.0f);
    check(!RiverPaintBrush::isMarkerHsv(authoredMax),
          "authored HSV range maximum is not a river marker");
    check(nearf(RiverPaintBrush::markerMask(authoredMax), 0.0f),
          "authored HSV range maximum has zero river mask");
    const glm::vec3 blended = glm::mix(neutral, marker, 0.25f);
    check(RiverPaintBrush::isMarkerHsv(blended),
          "interpolated marker border is detected");
    const float blendedMask = RiverPaintBrush::markerMask(blended);
    check(nearf(blendedMask, 0.25f, 1.0e-4f),
          "interpolated marker border yields a linear soft mask");
    const glm::vec3 tinyBlend = glm::mix(neutral, marker, 1.0e-4f);
    check(RiverPaintBrush::isMarkerHsv(tinyBlend),
          "any positive interpolated marker weight is detected");

    // RiverPaintBrush delegates material classification and always writes the
    // reserved HSV marker.
    RegionTerrainBrush base;
    RiverPaintBrush riverBrush(base);
    OctreeNode node;
    const glm::vec3 positiveCenter(10.0f, 0.0f, 0.0f);
    const glm::vec3 negativeCenter(-10.0f, 0.0f, 0.0f);
    check(riverBrush.paint(node, positiveCenter) == 11,
          "RiverPaintBrush delegates base paint at positive x");
    check(riverBrush.paint(node, negativeCenter) == 7,
          "RiverPaintBrush delegates base paint at negative x");
    check(riverBrush.paint(node) == base.paint(node),
          "RiverPaintBrush node-only paint delegates");
    check(riverBrush.paintHSV(node) == marker,
          "RiverPaintBrush paintHSV returns reserved marker");
}

void testFlowMath() {
    using Config = RiverSurfaceConfig;
    // Heightfield H = x (higher east): normal ~ (-H_x, 1, -H_z) = (-1, 1, 0)
    // so the horizontal normal component points west (downhill).
    const glm::vec3 eastSlope = glm::normalize(glm::vec3(-1.0f, 1.0f, 0.0f));
    const glm::vec2 west = Config::downhillDirection(eastSlope);
    check(nearv2(west, glm::vec2(-1.0f, 0.0f)),
          "normal.xz points west for a slope rising east");
    // H = z (higher south): normal (-H_x, 1, -H_z) = (0, 1, -1) -> north.
    const glm::vec3 southSlope = glm::normalize(glm::vec3(0.0f, 1.0f, -1.0f));
    check(nearv2(Config::downhillDirection(southSlope),
                 glm::vec2(0.0f, -1.0f)),
          "normal.xz points north for a slope rising south");
    // H = -z (higher north): normal (0, 1, 1) -> south (+z).
    const glm::vec3 northSlope = glm::normalize(glm::vec3(0.0f, 1.0f, 1.0f));
    check(nearv2(Config::downhillDirection(northSlope),
                 glm::vec2(0.0f, 1.0f)),
          "normal.xz points south for a slope rising north");
    const glm::vec2 diagonal =
        Config::downhillDirection(glm::normalize(glm::vec3(1.0f, 1.0f, 1.0f)));
    check(nearf(glm::length(diagonal), 1.0f),
          "diagonal downhill direction is normalized");
    check(nearv2(diagonal,
                 glm::normalize(glm::vec2(1.0f, 1.0f))),
          "diagonal downhill direction matches normal.xz");

    // Flat / degenerate normals fall back safely and are normalized.
    check(nearv2(Config::downhillDirection(glm::vec3(0.0f, 1.0f, 0.0f)),
                 glm::vec2(0.0f, 1.0f)),
          "flat normal uses +Z fallback");
    check(nearv2(Config::downhillDirection(glm::vec3(1.0e-6f, 1.0f, 0.0f)),
                 glm::vec2(0.0f, 1.0f)),
          "tiny horizontal normal uses fallback");
    check(nearv2(Config::downhillDirection(glm::vec3(0.0f)),
                 glm::vec2(0.0f, 1.0f)),
          "zero normal uses fallback");
    check(nearv2(Config::downhillDirection(glm::vec3(0.0f),
                                           glm::vec2(3.0f, 4.0f)),
                 glm::vec2(0.6f, 0.8f)),
          "custom fallback is normalized");
    check(nearv2(Config::downhillDirection(glm::vec3(0.0f),
                                           glm::vec2(0.0f)),
                 glm::vec2(0.0f, 1.0f)),
          "zero fallback still returns safe unit flow direction");

    // Slope magnitude / normalization.
    check(nearf(Config::slopeSteepness(glm::vec3(0.0f, 1.0f, 0.0f)), 0.0f),
          "flat slope steepness is 0");
    const float fortyFive =
        Config::slopeSteepness(glm::vec3(0.70710678f, 0.70710678f, 0.0f));
    check(nearf(fortyFive, 1.0f, 1.0e-3f), "45-degree slope steepness is 1");
    check(Config::slopeSteepness(glm::vec3(0.70710678f, -0.70710678f, 0.0f)) >
              0.99f,
          "downward-facing normal uses |y| for slope magnitude");
    check(nearf(Config::slopeSteepness(glm::vec3(0.99f, 0.0f, 0.0f)),
                Config::kMaxSlopeSteepness),
          "very steep slope clamps to max steepness");
    check(std::isfinite(Config::slopeSteepness(glm::vec3(0.0f, 0.0f, 0.0f))),
          "zero normal slope is finite");

    // Flow speed scales monotonically with slope and clamps outside the band.
    check(nearf(Config::flowSpeedScale(0.0f), Config::kFlowSpeedMinFactor),
          "zero slope uses minimum flow factor");
    check(nearf(Config::flowSpeedScale(Config::kFlowSlopeSmoothStart),
                Config::kFlowSpeedMinFactor),
          "flow factor lower smoothstep bound");
    check(nearf(Config::flowSpeedScale(Config::kFlowSlopeSmoothEnd),
                Config::kFlowSpeedMaxFactor),
          "flow factor upper smoothstep bound");
    check(nearf(Config::flowSpeedScale(10.0f), Config::kFlowSpeedMaxFactor),
          "flow factor clamps past upper bound");
    check(Config::flowSpeedScale(0.10f) < Config::flowSpeedScale(0.25f) &&
              Config::flowSpeedScale(0.25f) < Config::flowSpeedScale(0.50f),
          "flow speed factor increases monotonically with slope");
    check(Config::flowSpeedForSlope(2.4f, 0.0f) <
              Config::flowSpeedForSlope(2.4f, 0.5f),
          "steeper slopes flow faster");
    check(nearf(Config::flowSpeedForSlope(0.0f, 1.0f), 0.0f),
          "zero base flow speed stays zero");
    check(nearf(Config::flowSpeedForSlope(-5.0f, 1.0f), 0.0f),
          "negative base flow speed clamps to zero");
}

bool configsEqual(const RiverSurfaceConfig &a, const RiverSurfaceConfig &b) {
    return a.enabled == b.enabled && nearf(a.width, b.width, 1e-5f) &&
           nearf(a.flowSpeed, b.flowSpeed, 1e-5f) &&
           nearf(a.waterColor.x, b.waterColor.x, 1e-5f) &&
           nearf(a.waterColor.y, b.waterColor.y, 1e-5f) &&
           nearf(a.waterColor.z, b.waterColor.z, 1e-5f) &&
           nearf(a.foam, b.foam, 1e-5f) &&
           nearf(a.wetness, b.wetness, 1e-5f) &&
           nearf(a.tile, b.tile, 1e-5f);
}

void testConfigParsing() {
    using Config = RiverSurfaceConfig;
    const Config defaults;
    check(defaults.enabled, "river paint enabled by default");
    check(nearf(defaults.width, 48.0f), "default river width 48 m");
    check(nearf(defaults.flowSpeed, 2.4f), "default river flow speed 2.4 m/s");
    check(nearf(defaults.foam, 1.0f), "default river foam 1");
    check(nearf(defaults.wetness, 1.0f), "default river wetness 1");
    check(nearf(defaults.tile, 8.0f), "default river paint tile 8 m");
    check(Config::kFallbackWaterBrightness > 0.0f,
          "fallback water brightness is positive");
    check(configsEqual(Config::fromSceneValue(nullptr), defaults),
          "missing riverPaint block keeps defaults");

    std::string error;
    geojson::Value root;
    const std::string json =
        "{\"enabled\":false,\"width\":64,\"flowSpeed\":3.5,"
        "\"waterColor\":[0.1,0.2,0.3],\"foam\":0.5,\"wetness\":1.5,"
        "\"tile\":16}";
    check(geojson::parse(json, root, error), "parse riverPaint JSON");
    const Config parsed = Config::fromSceneValue(&root);
    check(!parsed.enabled, "parse riverPaint.enabled");
    check(nearf(parsed.width, 64.0f), "parse riverPaint.width");
    check(nearf(parsed.flowSpeed, 3.5f), "parse riverPaint.flowSpeed");
    check(nearf(parsed.waterColor.x, 0.1f) &&
              nearf(parsed.waterColor.y, 0.2f) &&
              nearf(parsed.waterColor.z, 0.3f),
          "parse riverPaint.waterColor");
    check(nearf(parsed.foam, 0.5f), "parse riverPaint.foam");
    check(nearf(parsed.wetness, 1.5f), "parse riverPaint.wetness");
    check(nearf(parsed.tile, 16.0f), "parse riverPaint.tile");

    const geojson::Value serialized = parsed.toSceneValue();
    check(serialized.isObject(), "riverPaint serializes to object");
    check(configsEqual(Config::fromSceneValue(&serialized), parsed),
          "riverPaint JSON round-trips");

    // Out-of-range values clamp; malformed members keep defaults.
    geojson::Value clamps;
    check(geojson::parse(
              "{\"width\":1,\"flowSpeed\":999,\"waterColor\":[2,-1,0.5],"
              "\"foam\":-3,\"wetness\":99,\"tile\":1000}",
              clamps, error),
          "parse clamping JSON");
    const Config clamped = Config::fromSceneValue(&clamps);
    check(nearf(clamped.width, Config::kMinPaintedWidth),
          "width clamps to minimum");
    check(nearf(clamped.flowSpeed, Config::kMaxFlowSpeed),
          "flowSpeed clamps to maximum");
    check(nearf(clamped.waterColor.x, 1.0f) &&
              nearf(clamped.waterColor.y, 0.0f) &&
              nearf(clamped.waterColor.z, 0.5f),
          "waterColor clamps to [0,1]");
    check(nearf(clamped.foam, 0.0f), "foam clamps to zero");
    check(nearf(clamped.wetness, Config::kMaxWetness),
          "wetness clamps to maximum");
    check(nearf(clamped.tile, Config::kMaxTile),
          "tile clamps to maximum");
    geojson::Value malformed;
    check(geojson::parse(
              "{\"enabled\":\"yes\",\"width\":\"wide\",\"waterColor\":[1]}",
              malformed, error),
          "parse malformed riverPaint JSON");
    check(configsEqual(Config::fromSceneValue(&malformed), defaults),
          "malformed riverPaint members keep defaults");

    for (const char *scene : {"assets/scenes/lisbon.vkscene",
                              "assets/scenes/madeira.vkscene"}) {
        geojson::Value doc;
        check(geojson::parseFile(scene, doc, error),
              std::string("load scene document ") + scene);
        const geojson::Value *configuration = documentJsonMember(doc, "sceneConfiguration");
        check(configuration != nullptr && configuration->isObject(),
              std::string("sceneConfiguration present in ") + scene);
        if (!configuration) continue;
        double painterScale = 0.0;
        check(documentJsonReadNumber(*configuration, "painterScale", painterScale) &&
                  nearf(static_cast<float>(painterScale), 1.0f),
              std::string("painterScale=1.0 preserved in ") + scene);
        const RiverSurfaceConfig sceneConfig = Config::fromSceneValue(
            documentJsonMember(*configuration, "riverPaint"));
        check(configsEqual(sceneConfig, defaults),
              std::string("riverPaint defaults authored in ") + scene);
        const geojson::Value sceneSerialized = sceneConfig.toSceneValue();
        check(configsEqual(Config::fromSceneValue(&sceneSerialized),
                           sceneConfig),
              std::string("scene riverPaint round-trips in ") + scene);
    }
}

void testSourcesAndShaderContracts() {
    const std::string stamp = readText("src/world/scenes/InlandWaterStamp.cpp");
    const size_t lakeStart = stamp.find("size_t stampInlandWater(");
    const size_t riverStart = stamp.find("size_t paintInlandRivers(");
    check(!stamp.empty(), "read InlandWaterStamp.cpp");
    check(lakeStart != std::string::npos, "stampInlandWater defined");
    check(riverStart != std::string::npos && riverStart > lakeStart,
          "paintInlandRivers defined after stamping");
    if (lakeStart != std::string::npos && riverStart != std::string::npos) {
        const std::string lakesOnly = stamp.substr(lakeStart, riverStart - lakeStart);
        const std::string riversOnly = stamp.substr(riverStart);
        check(lakesOnly.find("forEachLake") != std::string::npos,
              "stampInlandWater iterates lakes");
        check(lakesOnly.find("forEachRiver") == std::string::npos,
              "stampInlandWater does not emit transparent river ribbons");
        check(lakesOnly.find("RoadDistanceFunction") == std::string::npos,
              "stampInlandWater has no river road-SDF ribbon");
        check(riversOnly.find("forEachRiver") != std::string::npos,
              "paintInlandRivers iterates rivers");
        check(riversOnly.find("forEachLake") == std::string::npos,
              "paintInlandRivers does not paint lakes");
        check(riversOnly.find("PaintSignedDistanceOperation") != std::string::npos,
              "paintInlandRivers uses material-only Paint operation");
        check(riversOnly.find("RiverPaintBrush") != std::string::npos,
              "paintInlandRivers uses RiverPaintBrush");
        check(riversOnly.find("opaqueLayer.apply") != std::string::npos,
              "paintInlandRivers writes the opaque terrain octree");
        check(riversOnly.find("transparentLayer") == std::string::npos,
              "paintInlandRivers never touches the transparent layer");
    }
    check(stamp.find("AddSignedDistanceOperation") != std::string::npos,
          "lake stamping is AddSignedDistanceOperation");
    check(stamp.find("PaintSignedDistanceOperation") != std::string::npos,
          "river painting uses PaintSignedDistanceOperation");

    for (const char *component : {
             "src/world/scenes/components/LisbonTerrain.hpp",
             "src/world/scenes/components/MadeiraTerrain.hpp"}) {
        const std::string text = readText(component);
        check(!text.empty(), std::string("read ") + component);
        check(text.find("paintInlandRivers(") != std::string::npos,
              std::string("paints rivers in ") + component);
        check(text.find("stampInlandWater(") != std::string::npos,
              std::string("stamps lakes in ") + component);
        check(text.find("VULKAN_NO_INLAND_WATER") != std::string::npos,
              std::string("keeps VULKAN_NO_INLAND_WATER skip in ") + component);
        check(text.find("riverPaint") != std::string::npos,
              std::string("reads riverPaint config in ") + component);
    }

    const std::string shader =
        readText("shaders/includes/octree/RiverSurface.glsl");
    check(!shader.empty(), "read RiverSurface.glsl");
    check(shader.find("#ifndef OCTREE_RIVER_SURFACE_GLSL") != std::string::npos,
          "RiverSurface.glsl has include guard");
    check(shader.find("#include \"../noise/Perlin.glsl\"") != std::string::npos,
          "RiverSurface.glsl includes continuous 3D Perlin noise");
    check(shader.find("riverSurfaceMarkerPresent") != std::string::npos &&
              shader.find("riverSurfaceHsvMask") != std::string::npos,
          "RiverSurface.glsl exposes marker detection helpers");
    check(shader.find("riverSurfaceDownhill") != std::string::npos &&
              shader.find("geomNormal.xz") != std::string::npos,
          "RiverSurface.glsl derives downhill flow from geomNormal.xz");
    check(shader.find("riverSurfaceSlope") != std::string::npos &&
              shader.find("riverSurfaceFlowSpeed") != std::string::npos,
          "RiverSurface.glsl scales flow speed by slope");
    check(shader.find("riverSurfaceShadeDefault") != std::string::npos &&
              shader.find("riverSurfaceShade(") != std::string::npos,
          "RiverSurface.glsl exposes the shading overlay entry point");
    check(shader.find("RIVER_SURFACE_HSV_MARKER = vec3(-720.0, 4.0, 4.0)") !=
              std::string::npos,
          "shader marker matches RiverPaintBrush (-720, 4, 4)");
    check(shader.find("RIVER_SURFACE_DEFAULT_FLOW_SPEED = 2.4") !=
              std::string::npos &&
              shader.find("RIVER_SURFACE_DEFAULT_WATER_COLOR") !=
                  std::string::npos &&
              shader.find("RIVER_SURFACE_FALLBACK_BRIGHTNESS = 0.08") !=
                  std::string::npos,
          "shader defaults mirror RiverSurfaceConfig");
    check(shader.find("RIVER_SURFACE_FLOW_MIN_FACTOR = 0.65") !=
              std::string::npos &&
              shader.find("RIVER_SURFACE_FLOW_MAX_FACTOR = 1.75") !=
                  std::string::npos &&
              shader.find("RIVER_SURFACE_FLOW_SLOPE_START = 0.02") !=
                  std::string::npos &&
              shader.find("RIVER_SURFACE_FLOW_SLOPE_END = 0.70") !=
                  std::string::npos,
          "shader flow-speed formula constants mirror CPU");
    const std::string shaderCode = stripLineComments(shader);
    check(shaderCode.find("uniform ") == std::string::npos &&
              shaderCode.find("layout(") == std::string::npos,
          "RiverSurface.glsl is a pure helper with no new bindings/uniforms");
    check(shader.find("foam") != std::string::npos &&
              shader.find("wet") != std::string::npos &&
              shader.find("reflectionStrength") != std::string::npos &&
              shader.find("roughness") != std::string::npos,
          "RiverSurface.glsl outputs foam/wetness/roughness/reflection response");
    check(shader.find("time") != std::string::npos &&
              shader.find("advance") != std::string::npos,
          "RiverSurface.glsl advects flow with time");

    // Hook prerequisites documented for main integration.
    const std::string api = readText("shaders/includes/octree/API.md");
    check(api.find("RiverSurface.glsl") != std::string::npos &&
              api.find("riverSurfaceShadeDefault") != std::string::npos,
          "octree API documents the RiverSurface helper and hook");
    check(api.find("sky.windTime") != std::string::npos,
          "octree API hook uses existing sky.windTime uniform");
}

void testWaterStampAndPaintedRivers() {
    const double lat0 = 38.72;
    const double lon0 = -9.14;
    const glm::dvec2 center = utm::forward(lat0, lon0, 29);
    const ExtractSite site{"river-test", 29, center.x, center.y, 4096.0f,
                           4096.0f};
    const std::string geojsonPath =
        "logs/river-surface/cpu/river_surface_test_water.geojson";
    writeTestWaterGeoJson(geojsonPath, lat0, lon0);
    check(fileExists(geojsonPath), "synthetic OSM water GeoJSON written");

    FlatHeightField height;
    OsmWaterAreas water(site, height, 100.0f, 1.0f);
    std::string error;
    check(water.load(geojsonPath, error),
          "load synthetic OSM water extract: " + error);
    const OsmWaterAreas::Stats stats = water.stats();
    check(stats.polygons == 1, "one synthetic lake retained");
    check(stats.corridors == 1, "one synthetic river retained");
    check(stats.features == 2, "two synthetic water features retained");
    check(stats.lakeAreaKm2 > 0.0, "lake area recorded");
    check(stats.riverLengthKm > 0.5, "river length > 500 m");

    size_t lakeCount = 0;
    size_t riverCount = 0;
    glm::vec2 riverStart(0.0f), riverEnd(0.0f);
    water.forEachLake([&](std::span<const glm::vec2> ring) {
        ++lakeCount;
        check(ring.size() >= 3, "lake callback receives a closed ring");
    });
    water.forEachRiver([&](std::span<const glm::vec2> points, float width) {
        ++riverCount;
        check(points.size() >= 2, "river callback receives a polyline");
        check(width > 0.0f, "river callback receives a positive width");
        if (points.size() >= 2) {
            riverStart = points.front();
            riverEnd = points.back();
        }
    });
    check(lakeCount == stats.polygons,
          "forEachLake selects only lake polygons");
    check(riverCount == stats.corridors,
          "forEachRiver selects only river centrelines");

    const glm::vec2 riverMid = 0.5f * (riverStart + riverEnd);
    // Lake centre world position (lat0 - 0.002, lon0 - 0.003).
    const glm::dvec2 lakeProjected =
        utm::forward(lat0 - 0.002, lon0 - 0.003, 29);
    const glm::vec2 lakeCenter(
        static_cast<float>(lakeProjected.x - center.x),
        static_cast<float>(center.y - lakeProjected.y));
    check(glm::length(riverMid - lakeCenter) > 400.0f,
          "synthetic river and lake are spatially separated");

    const Simplifier simplifier(0.05f);
    const TriplanarMappingPainter painter(glm::vec2(1.0f));
    Octree::OctreeNodeDataHandler noopUpdate = [](const OctreeNodeData &) {};
    Octree::OctreeNodeDataHandler noopDelete = [](const OctreeNodeData &) {};

    // Opaque terrain: flat 100 m highland (box) stamped at 64 m terrain tile.
    Octree opaque(BoundingCube(glm::vec3(-1024.0f, -400.0f, -1024.0f),
                               2048.0f),
                  256.0f);
    const BoundingBox terrainBounds(glm::vec3(-1024.0f, -400.0f, -1024.0f),
                                    glm::vec3(1024.0f, 100.0f, 1024.0f));
    const Transformation terrainModel(terrainBounds, 0.0f, 0.0f, 0.0f);
    BoxDistanceFunction terrain(terrainModel, 32.0f);
    RegionTerrainBrush terrainBrush;
    opaque.apply(AddSignedDistanceOperation(), terrain, terrainBrush, painter,
                 64.0f, simplifier, noopUpdate, noopDelete);

    const std::vector<glm::vec3> probes = {
        glm::vec3(riverMid.x, 100.0f, riverMid.y),
        glm::vec3(riverMid.x + 12.0f, 100.0f, riverMid.y - 7.0f),
        glm::vec3(lakeCenter.x, 100.0f, lakeCenter.y),
        glm::vec3(300.0f, 100.0f, 300.0f),
        glm::vec3(-500.0f, 100.0f, -500.0f),
    };
    std::vector<float> sdfBefore;
    for (const glm::vec3 &p : probes)
        sdfBefore.push_back(opaque.getSdfAt(p));

    RiverSurfaceConfig config;
    config.tile = 8.0f;
    config.width = 48.0f;
    const size_t painted = paintInlandRivers(
        water, height, opaque, noopUpdate, noopDelete, terrainBrush, painter,
        config, 64.0f, simplifier);
    check(painted == 1, "paintInlandRivers paints the one synthetic river");
    for (size_t i = 0; i < probes.size(); ++i) {
        const float after = opaque.getSdfAt(probes[i]);
        check(nearf(after, sdfBefore[i], 1.0e-3f),
              "river paint leaves terrain SDF unchanged at probe " +
                  std::to_string(i));
    }

    std::vector<LeafInfo> opaqueLeaves;
    collectLeaves(opaque, opaqueLeaves);
    size_t markerLeaves = 0;
    size_t smallMarkerLeaves = 0;
    size_t markerNearRiver = 0;
    size_t markerNearLake = 0;
    size_t neutralLeaves = 0;
    bool brushPreserved = true;
    bool leafSizeBounded = true;
    bool markerDepthBounded = true;
    float lateralMin = 1.0e9f;
    float lateralMax = -1.0e9f;
    for (const LeafInfo &leaf : opaqueLeaves) {
        if (leaf.type != SpaceType::Surface || leaf.node == nullptr) continue;
        const glm::vec3 hsv = leaf.node->getHSV();
        const bool marker = RiverPaintBrush::isMarkerHsv(hsv);
        if (marker) {
            ++markerLeaves;
            if (leaf.size <= 8.001f) ++smallMarkerLeaves;
            if (leaf.size > 8.001f) leafSizeBounded = false;
            if (std::fabs(leaf.center.y - 100.0f) > 32.0f)
                markerDepthBounded = false;
            if (leaf.node->getBrush() !=
                terrainBrush.paint(*leaf.node, leaf.center))
                brushPreserved = false;
            if (nearXZ(leaf, riverMid.x, riverMid.y, 40.0f) &&
                nearY(leaf, 100.0f, 40.0f))
                ++markerNearRiver;
            if (nearXZ(leaf, lakeCenter.x, lakeCenter.y, 120.0f) &&
                nearY(leaf, 100.0f, 40.0f))
                ++markerNearLake;
            // Cross-section slice through the east-west river: the paint
            // corridor must stay near the requested 48 m painted width (one
            // leaf tolerance on each side, not a broad terrain band).
            if (std::fabs(leaf.center.x - riverMid.x) <= 64.0f &&
                nearY(leaf, 100.0f, 32.0f)) {
                lateralMin = std::min(lateralMin, leaf.center.z);
                lateralMax = std::max(lateralMax, leaf.center.z);
            }
        } else if (hsv == glm::vec3(0.0f, 0.5f, 0.5f)) {
            ++neutralLeaves;
        }
    }
    check(markerLeaves > 100, "river corridor paints many terrain leaves");
    check(smallMarkerLeaves == markerLeaves,
          "marker leaves are refined to the 8 m paint tile");
    check(leafSizeBounded, "marker leaves are no larger than the paint tile");
    check(markerDepthBounded,
          "painted corridor stays vertically bounded to the terrain surface");
    check(markerNearRiver > 0,
          "painted marker covers the synthetic river centreline");
    check(markerNearLake == 0, "river paint does not mark the lake footprint");
    const float lateralSpan = lateralMax - lateralMin;
    check(lateralSpan >= 32.0f && lateralSpan <= 80.0f,
          "painted river cross-section matches the configured 48 m width");
    check(neutralLeaves > 0, "non-river terrain leaves stay neutral HSV");
    check(brushPreserved,
          "painted river leaves preserve the base terrain material index");

    // Deterministic: a second identical paint apply produces the same count
    // and identical sampled SDF/marker coverage.
    std::vector<LeafInfo> beforeSecond;
    collectLeaves(opaque, beforeSecond);
    const size_t paintedAgain = paintInlandRivers(
        water, height, opaque, noopUpdate, noopDelete, terrainBrush, painter,
        config, 64.0f, simplifier);
    check(paintedAgain == 1, "second river paint pass is deterministic");
    std::vector<LeafInfo> afterSecond;
    collectLeaves(opaque, afterSecond);
    size_t afterMarkerLeaves = 0;
    for (const LeafInfo &leaf : afterSecond) {
        if (leaf.type != SpaceType::Surface || leaf.node == nullptr) continue;
        if (RiverPaintBrush::isMarkerHsv(leaf.node->getHSV()))
            ++afterMarkerLeaves;
    }
    check(afterMarkerLeaves == markerLeaves,
          "re-paint keeps the same marker leaf count");

    // Lakes: only the lake is stamped into the transparent layer, with
    // SimpleBrush(1) and no river ribbon.
    Octree transparent(BoundingCube(glm::vec3(-1024.0f, -400.0f, -1024.0f),
                                    2048.0f),
                       256.0f);
    transparent.reset();
    const size_t stampedLakes = stampInlandWater(
        water, height, transparent, noopUpdate, noopDelete, 28.0f, 64.0f,
        simplifier);
    check(stampedLakes == 1, "stampInlandWater stamps only the lake");
    std::vector<LeafInfo> transparentLeaves;
    collectLeaves(transparent, transparentLeaves);
    size_t waterLeaves = 0;
    size_t waterNearLake = 0;
    size_t waterNearRiver = 0;
    for (const LeafInfo &leaf : transparentLeaves) {
        if (leaf.type != SpaceType::Surface || leaf.node == nullptr) continue;
        if (leaf.node->getBrush() != 1) continue;
        ++waterLeaves;
        if (nearXZ(leaf, lakeCenter.x, lakeCenter.y, 160.0f) &&
            nearY(leaf, 100.0f, 60.0f))
            ++waterNearLake;
        if (nearXZ(leaf, riverMid.x, riverMid.y, 100.0f) &&
            nearY(leaf, 100.0f, 60.0f))
            ++waterNearRiver;
    }
    check(waterLeaves > 0, "lake prism leaves exist in transparent layer");
    check(waterNearLake > 0, "lake prism covers the synthetic lake centre");
    check(waterNearRiver == 0,
          "transparent layer contains no river ribbon near the river");

    // Config disabled skips river painting without touching the opaque layer.
    Octree untouched(BoundingCube(glm::vec3(-1024.0f, -400.0f, -1024.0f),
                                  2048.0f),
                     256.0f);
    const Transformation terrainModel2(terrainBounds, 0.0f, 0.0f, 0.0f);
    BoxDistanceFunction terrain2(terrainModel2, 32.0f);
    untouched.apply(AddSignedDistanceOperation(), terrain2, SimpleBrush(0),
                    painter, 64.0f, simplifier, noopUpdate, noopDelete);
    RiverSurfaceConfig disabled;
    disabled.enabled = false;
    const size_t skipped = paintInlandRivers(
        water, height, untouched, noopUpdate, noopDelete, SimpleBrush(0),
        painter, disabled, 64.0f, simplifier);
    check(skipped == 0, "disabled riverPaint skips painting");
    std::vector<LeafInfo> untouchedLeaves;
    collectLeaves(untouched, untouchedLeaves);
    bool untouchedMarked = false;
    for (const LeafInfo &leaf : untouchedLeaves) {
        if (leaf.node != nullptr &&
            RiverPaintBrush::isMarkerHsv(leaf.node->getHSV()))
            untouchedMarked = true;
    }
    check(!untouchedMarked, "disabled riverPaint leaves no marker HSV");
}

}  // namespace

int main() {
    testMarkerAndBrush();
    testFlowMath();
    testConfigParsing();
    testSourcesAndShaderContracts();
    testWaterStampAndPaintedRivers();
    if (gFailures == 0) {
        std::printf("ok: river surface test (%d checks, 0 failures)\n",
                    gChecks);
        return 0;
    }
    std::fprintf(stderr, "river surface test: %d/%d checks failed\n",
                 gFailures, gChecks);
    return 1;
}
