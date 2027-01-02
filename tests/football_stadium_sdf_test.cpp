// CPU acceptance tests for the reusable football-stadium SDF fields, the
// built-in composite brush catalog and the generic SDF impostor baker.
//
// Build/run: scripts/test_football_stadium_sdf.sh

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/sdf/composition/BrushEntryJson.hpp"
#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"
#include "src/geometry/sdf/composition/CompositeBrushEvaluator.hpp"
#include "src/geometry/sdf/composition/CompositeBrushSdf.hpp"
#include "src/geometry/sdf/composition/CompositeBrushSerializer.hpp"
#include "src/geometry/sdf/operations/FiniteRepetitionDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/GoalNetDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/StadiumBowlDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/StadiumRoofDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TerracedStandDistanceFunction.hpp"
#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/layers/SdfModelImpostor.hpp"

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

void nearf(float a, float b, float tol, const char* what) {
    ++gChecks;
    if (std::fabs(a - b) > tol) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s (%.6f vs %.6f, tol %.6f)\n", what, a,
                     b, tol);
    }
}

float sphereGap(const SignedDistanceFunction& f, const BoundingSphere& s,
                const glm::vec3& dir) {
    const glm::vec3 p = s.center + dir * s.radius;
    return f.distance(p);
}

// Checks finite-difference central-gradient magnitude <= maxRatio over a
// deterministic probe set.
bool lipschitzOk(const SignedDistanceFunction& f,
                 const std::vector<glm::vec3>& probes, float step,
                 float maxRatio) {
    for (const glm::vec3& p : probes) {
        const glm::vec3 dx(step, 0.0f, 0.0f);
        const glm::vec3 dy(0.0f, step, 0.0f);
        const glm::vec3 dz(0.0f, 0.0f, step);
        for (int axis = 0; axis < 3; ++axis) {
            const glm::vec3 d = axis == 0 ? dx : (axis == 1 ? dy : dz);
            const float g = (f.distance(p + d) - f.distance(p - d)) / (2.0f * step);
            if (!std::isfinite(g) || std::fabs(g) > maxRatio) return false;
        }
    }
    return true;
}

void testBowl() {
    const Transformation model(glm::vec3(1.0f), glm::vec3(3.0f, 4.0f, -2.0f),
                               18.0f, 0.0f, 0.0f);
    StadiumBowlDistanceFunction bowl(glm::vec2(10.0f, 8.0f), 3.0f,
                                     glm::vec2(8.0f, 6.0f), 2.0f, 2.5f,
                                     model, 0.0f);
    check(bowl.distance(glm::vec3(3.0f, 4.0f, -2.0f)) > 5.0f,
          "bowl: open centre is positive");
    // A point inside the wall on the -Z local side (local z = -7).
    const glm::vec3 localInside(0.0f, 0.0f, -7.0f);
    const glm::vec3 worldInside =
        model.translate + model.quaternion * localInside;
    check(bowl.distance(worldInside) < 0.0f,
          "bowl: wall interior is negative");
    const glm::vec3 worldOutside =
        model.translate + model.quaternion * glm::vec3(0.0f, 0.0f, -11.0f);
    check(bowl.distance(worldOutside) > 0.0f,
          "bowl: exterior is positive");
    const BoundingSphere bound = bowl.getSphere(model, 0.5f);
    check(bound.radius > 4.0f && std::isfinite(bound.radius),
          "bowl: finite conservative bound");
    check(sphereGap(bowl, bound, glm::vec3(1.0f, 0.0f, 0.0f)) > 0.0f,
          "bowl: bound encloses shape");
    std::vector<glm::vec3> probes;
    for (int i = 0; i < 64; ++i) {
        const float a = static_cast<float>(i) * 0.73f;
        probes.emplace_back(std::cos(a) * (4.0f + 0.18f * i),
                            2.5f + 0.71f * std::sin(a * 1.3f),
                            std::sin(a) * (4.0f + 0.18f * i));
    }
    check(lipschitzOk(bowl, probes, 0.01f, 1.08f),
          "bowl: finite-difference Lipschitz bound");
    const float e = 0.01f;
    const glm::vec3 probe(0.0f, 0.0f, -10.0f);
    const glm::vec3 grad(
        bowl.distance(probe + glm::vec3(e, 0, 0)) -
            bowl.distance(probe - glm::vec3(e, 0, 0)),
        bowl.distance(probe + glm::vec3(0, e, 0)) -
            bowl.distance(probe - glm::vec3(0, e, 0)),
        bowl.distance(probe + glm::vec3(0, 0, e)) -
            bowl.distance(probe - glm::vec3(0, 0, e)));
    const glm::vec3 worldProbe = model.translate +
                                 model.quaternion * probe;
    const glm::vec3 wgrad(
        bowl.distance(worldProbe + model.quaternion * glm::vec3(e, 0, 0)) -
            bowl.distance(worldProbe - model.quaternion * glm::vec3(e, 0, 0)),
        bowl.distance(worldProbe + model.quaternion * glm::vec3(0, e, 0)) -
            bowl.distance(worldProbe - model.quaternion * glm::vec3(0, e, 0)),
        bowl.distance(worldProbe + model.quaternion * glm::vec3(0, 0, e)) -
            bowl.distance(worldProbe - model.quaternion * glm::vec3(0, 0, e)));
    (void)grad;
    check(glm::dot(wgrad, wgrad) > 0.0f, "bowl: gradient nonzero outside");
    check(glm::dot(wgrad, model.quaternion * glm::vec3(0, 0, -1)) > 0.0f,
          "bowl: exterior gradient points outward");
}

void testTerracedStand() {
    const glm::vec2 inner(4.0f, 3.0f);
    TerracedStandDistanceFunction stand(inner, 1.0f, 6, 0.8f, 0.4f, 0.2f);
    check(stand.totalDepth() > 4.7f && stand.topHeight() > 2.5f,
          "stand: finite depth/top dimensions");
    // Inside the empty inner footprint (pitch void) must be positive.
    check(stand.distance(glm::vec3(0.0f, 0.5f, 0.0f)) > 0.0f,
          "stand: inner void is outside");
    // Inside row 0 concrete block: offset 0.4, y 0.3 (q from x side).
    const float rowY = 0.2f + 0.5f * 0.4f;
    check(stand.distance(glm::vec3(4.4f, rowY, 0.0f)) < 0.0f,
          "stand: first step interior negative");
    // Above the first step is outside.
    check(stand.distance(glm::vec3(4.4f, 0.2f + 0.4f + 0.5f, 0.0f)) > 0.0f,
          "stand: above first step positive");
    // Final row interior near offset (6 - 0.5) * 0.8 = 4.4, top 0.2 + 2.4.
    check(stand.distance(glm::vec3(4.0f + 4.4f, 0.2f + 2.2f, 0.0f)) < 0.0f,
          "stand: final step interior negative");
    // Beyond the finite rows (offset 6 * 0.8 + 2 m) must be outside.
    check(stand.distance(glm::vec3(4.0f + 4.8f + 2.0f, 0.2f, 0.0f)) > 0.0f,
          "stand: finite outer boundary positive");
    // Determinism.
    const float a = stand.distance(glm::vec3(5.3f, 1.1f, 2.7f));
    const float b = stand.distance(glm::vec3(5.3f, 1.1f, 2.7f));
    check(a == b, "stand: deterministic distance");
    std::vector<glm::vec3> probes;
    for (int i = 0; i < 64; ++i) {
        const float a1 = static_cast<float>(i) * 0.57f;
        probes.emplace_back(std::cos(a1) * (3.0f + 0.12f * i),
                            0.2f + 0.06f * i,
                            std::sin(a1) * (2.5f + 0.12f * i));
    }
    check(lipschitzOk(stand, probes, 0.01f, 1.08f),
          "stand: finite-difference Lipschitz bound");
    const BoundingSphere s = stand.getSphere(Transformation(), 0.1f);
    check(std::isfinite(s.radius) && s.radius > 5.0f,
          "stand: finite conservative bound");
    const BoundingCube cube(s.center - glm::vec3(s.radius),
                            s.radius * 2.0f);
    check(stand.isContained(cube), "stand: bound contained by enclosing cube");
}

void testFiniteRepetition() {
    SphereDistanceFunction ball(Transformation(glm::vec3(0.25f),
                                               glm::vec3(0.0f), 0.0f, 0.0f, 0.0f),
                                0.0f);
    const Transformation model(glm::vec3(1.0f), glm::vec3(10.0f, 0.0f, 0.0f),
                               0.0f, 0.0f, 0.0f);
    FiniteRepetitionDistanceFunction rep(ball, glm::ivec3(3, 1, 1),
                                         glm::vec3(2.0f, 1.0f, 1.0f),
                                         glm::vec3(0.0f), model, 0.0f);
    check(rep.distance(glm::vec3(10.0f, 0.0f, 0.0f)) < 0.0f,
          "repeat: first copy interior");
    check(rep.distance(glm::vec3(14.0f, 0.0f, 0.0f)) < 0.0f,
          "repeat: last copy interior");
    check(rep.distance(glm::vec3(16.0f, 0.0f, 0.0f)) > 0.0f,
          "repeat: no fourth copy beyond finite count");
    check(rep.distance(glm::vec3(8.0f, 0.0f, 0.0f)) > 0.0f,
          "repeat: no copy before first index");
    // Negative direction must not wrap to the last copy.
    check(rep.distance(glm::vec3(6.0f, 0.0f, 0.0f)) > 1.0f,
          "repeat: boundary clamps without modulo wrap");
    // Each cell center is inside, gaps between are positive.
    check(rep.distance(glm::vec3(12.0f, 0.0f, 0.0f)) < 0.0f,
          "repeat: middle copy interior");
    check(rep.distance(glm::vec3(11.0f, 0.0f, 0.0f)) > 0.0f,
          "repeat: gap between copies outside");
    // count 1 matches a single translated child.
    FiniteRepetitionDistanceFunction single(
        ball, glm::ivec3(1, 1, 1), glm::vec3(2.0f), glm::vec3(0.0f),
        Transformation(glm::vec3(1.0f), glm::vec3(20.0f, 0.0f, 0.0f), 0.0f,
                       0.0f, 0.0f),
        0.0f);
    nearf(single.distance(glm::vec3(20.3f, 0.0f, 0.0f)),
          ball.distance(glm::vec3(0.3f, 0.0f, 0.0f)), 1.0e-5f,
          "repeat: count one equals translated child");
    // Zero count is empty (positive far field).
    FiniteRepetitionDistanceFunction empty(
        ball, glm::ivec3(0, 1, 1), glm::vec3(2.0f), glm::vec3(0.0f),
        model, 0.0f);
    check(empty.distance(glm::vec3(10.0f, 0.0f, 0.0f)) > 100.0f,
          "repeat: zero count axis is empty");
    const BoundingSphere s = rep.getSphere(model, 0.25f);
    check(std::isfinite(s.radius) && s.radius > 4.0f,
          "repeat: finite conservative bound");
    check(rep.distance(s.center + glm::vec3(s.radius, 0, 0)) > 0.0f,
          "repeat: bound encloses finite array");
    std::vector<glm::vec3> probes;
    for (int i = 0; i < 48; ++i) {
        probes.emplace_back(8.0f + 0.11f * i, -1.0f + 0.05f * i,
                            -1.0f + 0.04f * i);
    }
    check(lipschitzOk(rep, probes, 0.01f, 1.12f),
          "repeat: finite-difference Lipschitz bound");
}

void testGoalNet() {
    GoalNetDistanceFunction net(glm::vec3(3.66f, 1.22f, 0.9f), 0.035f, 0.45f);
    // Back face centre is a cord crossing? At x=0, y=0 is not necessarily a
    // lattice line unless spacing divides symmetric half extents; test a
    // point directly on the back top-left lattice endpoint cord.
    check(net.distance(glm::vec3(3.66f, 1.22f, 0.9f)) < 0.0f,
          "net: corner cord endpoint lies on solid cord");
    check(net.distance(glm::vec3(3.66f, 0.0f, 0.9f)) < 0.0f,
          "net: side/back edge cord solid");
    // Open cell: centre well away from back/side/top cords and face planes.
    const float open = net.distance(glm::vec3(0.0f, -0.6f, 0.0f));
    check(open > 0.05f, "net: interior open cell is outside solid cords");
    check(net.distance(glm::vec3(0.0f, 0.0f, -1.4f)) > 0.3f,
          "net: front opening is open");
    // Finite boundary: no cords beyond +/- half width or depth.
    check(net.distance(glm::vec3(5.0f, 0.0f, 0.9f)) > 1.0f,
          "net: finite X boundary positive");
    check(net.distance(glm::vec3(0.0f, 0.0f, 3.0f)) > 1.0f,
          "net: finite Z boundary positive");
    const BoundingSphere s = net.getSphere(Transformation(), 0.05f);
    check(std::isfinite(s.radius) && s.radius > 3.6f,
          "net: finite conservative bound");
    std::vector<glm::vec3> probes;
    for (int i = 0; i < 48; ++i) {
        const float t = static_cast<float>(i) * 0.37f;
        probes.emplace_back(-3.8f + 0.16f * i,
                            -1.3f + 0.25f * std::sin(t),
                            -1.0f + 0.04f * i);
    }
    check(lipschitzOk(net, probes, 0.005f, 1.15f),
          "net: finite-difference Lipschitz bound");
}

void testRoof() {
    StadiumRoofDistanceFunction roof(glm::vec2(20.0f, 16.0f), 5.0f,
                                     glm::vec2(14.0f, 10.0f), 3.0f, 0.6f);
    check(roof.distance(glm::vec3(0.0f, 0.0f, 0.0f)) > 5.0f,
          "roof: central opening is positive");
    check(roof.distance(glm::vec3(17.0f, 0.0f, 0.0f)) < 0.0f,
          "roof: slab interior is negative");
    check(roof.distance(glm::vec3(17.0f, 2.0f, 0.0f)) > 1.0f,
          "roof: above slab positive");
    check(roof.distance(glm::vec3(25.0f, 0.0f, 0.0f)) > 4.0f,
          "roof: outer boundary positive");
    const BoundingSphere s = roof.getSphere(Transformation(), 0.25f);
    check(std::isfinite(s.radius) && s.radius > 25.0f,
          "roof: finite conservative bound");
    std::vector<glm::vec3> probes;
    for (int i = 0; i < 48; ++i) {
        const float a = static_cast<float>(i) * 0.31f;
        probes.emplace_back(std::cos(a) * (8.0f + 0.25f * i),
                            0.07f * i,
                            std::sin(a) * (8.0f + 0.25f * i));
    }
    check(lipschitzOk(roof, probes, 0.01f, 1.08f),
          "roof: finite-difference Lipschitz bound");
}

const geojson::Value* jsonMember(const geojson::Value& object,
                                 const char* key) {
    if (!object.isObject()) return nullptr;
    for (const auto& [name, value] : object.object)
        if (name == key) return &value;
    return nullptr;
}

bool loadDocumentBrushes(geojson::Value& brushesOut, std::string& error) {
    namespace fs = std::filesystem;
    brushesOut.type = geojson::Value::Type::Object;
    std::error_code ec;
    const fs::path dir("assets/models/stadium");
    if (!fs::is_directory(dir, ec) || ec) {
        error = "missing assets/models/stadium model directory";
        return false;
    }
    for (const fs::directory_entry& entry : fs::directory_iterator(dir, ec)) {
        if (ec) break;
        if (entry.path().extension() != ".vkmodel") continue;
        geojson::Value document;
        if (!geojson::parseFile(entry.path().string(), document, error))
            return false;
        const geojson::Value* program = jsonMember(document, "program");
        const geojson::Value* brushes = program ? jsonMember(*program, "brushes")
                                                : nullptr;
        if (!brushes || !brushes->isObject()) continue;
        for (const auto& [name, value] : brushes->object)
            documentJsonSetMember(brushesOut, name, value);
    }
    if (brushesOut.object.empty()) {
        error = "stadium .vkmodel programs declare no composite brushes";
        return false;
    }
    return true;
}

bool loadDocumentBrush(const char* key, BrushEntry& out, std::string& error) {
    geojson::Value brushes;
    if (!loadDocumentBrushes(brushes, error)) return false;
    const geojson::Value* node = jsonMember(brushes, key);
    if (!node) {
        error = std::string("missing document brush ") + key;
        return false;
    }
    return brushEntryFromJson(*node, out, &error);
}

void testCompositeCatalog() {
    geojson::Value brushes;
    std::string loadError;
    const bool loaded = loadDocumentBrushes(brushes, loadError);
    if (!loaded) std::fprintf(stderr, "brush load error: %s\n", loadError.c_str());
    check(loaded, "document brushes load");
    if (!brushes.isObject()) return;
    check(brushes.object.size() == 13u,
          "document defines thirteen split/reusable composite brushes");
    const char* required[] = {"stadium-seat", "goal-frame",
                              "scoreboard-face", "scoreboard-frame",
                              "roof-support-concrete", "roof-support-steel",
                              "advertising-board", "advertising-board-frame",
                              "handrail", "floodlight-body",
                              "floodlight-lamps", "bench", "bench-seat"};
    int found = 0;
    for (const char* key : required) {
        const geojson::Value* node = jsonMember(brushes, key);
        check(node != nullptr, key);
        if (!node) continue;
        ++found;
        BrushEntry entry;
        std::string decodeError;
        const bool decodedOk = brushEntryFromJson(*node, entry, &decodeError);
        if (!decodedOk)
            std::fprintf(stderr, "brush %s decode error: %s\n", key,
                         decodeError.c_str());
        check(decodedOk, "document brush parses");
        check(entry.useComposite && entry.composite.hasRoot(),
              "document brush uses composite with root");
        const CompositeBrushValidation validation =
            validateCompositeBrush(entry.composite);
        check(validation.valid, "document brush composition validates");
        const CompiledCompositeBrush compiled =
            compileCompositeBrush(entry.composite);
        check(compiled.valid, "document brush composition compiles");
        check(compiled.instructions.size() <= 256 &&
                  compiled.primitives.size() <= 256,
              "document brush within 256-slot budget");
        check(entry.composite.primitiveCount() >= 1 &&
                  entry.composite.primitiveCount() <= 24,
              "document brush compact reusable primitive count");
        CompositeBrushEvaluator evaluator(entry.composite);
        check(evaluator.valid(), "document brush evaluator valid");
        const float center = evaluator.evaluate(glm::vec3(0.0f));
        check(std::isfinite(center),
              "document brush evaluator finite at origin");
        const float far = evaluator.evaluate(glm::vec3(1000.0f));
        check(far > 100.0f, "document brush far probe positive");
        const std::vector<uint8_t> bytes =
            serializeCompositeBrush(entry.composite);
        CompositeBrush restored;
        check(deserializeCompositeBrush(bytes, restored),
              "document brush binary serialization round-trips");
        const CompositeBrushValidation rv = validateCompositeBrush(restored);
        check(rv.valid && restored.primitiveCount() ==
                              entry.composite.primitiveCount() &&
                  restored.operationCount() ==
                              entry.composite.operationCount(),
              "document brush deserialized composition validates");
        const geojson::Value json = brushEntryToJson(entry);
        BrushEntry decoded;
        std::string roundTripError;
        check(brushEntryFromJson(json, decoded, &roundTripError),
              "document brush BrushEntryJson round-trips");
        check(decoded.useComposite && decoded.composite.hasRoot() &&
                  validateCompositeBrush(decoded.composite).valid,
              "document brush JSON decoded composite validates");
    }
    check(found == 13,
          "all thirteen required split/reusable document brush keys are present");
}

void testImpostorBaker() {
    BrushEntry seat;
    std::string seatError;
    check(loadDocumentBrush("stadium-seat", seat, seatError),
          "impostor: seat entry available from the document");
    CompositeBrushSdf sdf(seat.composite);
    const glm::vec3 bmin(-0.36f, -0.02f, -0.30f);
    const glm::vec3 bmax(0.36f, 1.04f, 0.30f);
    auto atlas = bakeSdfModelImpostorAtlas(
        sdf, bmin, bmax, glm::vec3(0.55f, 0.07f, 0.09f), 42u, 24u, 0.008f,
        16u);
    check(atlas != nullptr, "impostor: bake returns an atlas");
    if (!atlas) return;
    check(atlas->atlas.size() ==
              static_cast<size_t>(LayerImpostor::kAtlasWidth) *
                  LayerImpostor::kAtlasHeight * 4u,
          "impostor: fixed 3072x1024 color atlas size");
    check(atlas->normalAtlas.size() ==
              static_cast<size_t>(LayerImpostor::kNormalAtlasBytes),
          "impostor: fixed normal atlas size");
    check(atlas->mips.size() == LayerImpostor::kMipLevels - 1u,
          "impostor: full mip chain generated");
    check(atlas->canonicalHeight > 0.9f && atlas->canonicalWidth > 0.5f,
          "impostor: canonical framing dimensions populated");
    size_t covered = 0;
    size_t maskSet = 0;
    for (size_t i = 0; i < atlas->atlas.size(); i += 4u) {
        if (atlas->atlas[i + 3u] > 0u) ++covered;
    }
    for (size_t i = 2; i < atlas->normalAtlas.size(); i += 4u) {
        if (atlas->normalAtlas[i] != 0u) ++maskSet;
    }
    check(covered > 1000, "impostor: view atlas contains covered model texels");
    check(maskSet == 0, "impostor: solid model foliage mask is zero");
    LayerImpostor asset;
    asset.atlasData = atlas;
    asset.instances.push_back({glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                               0.0f, 1.0f, 0.0f, glm::vec3(1.0f)});
    asset.impostorDistance = 120.0f;
    check(asset.valid() && asset.validNormalAtlas() && asset.hasMipChain(),
          "impostor: LayerImpostor asset reports valid atlas/mips/normals");
}

} // namespace

int main() {
    testBowl();
    testTerracedStand();
    testFiniteRepetition();
    testGoalNet();
    testRoof();
    testCompositeCatalog();
    {
        const Transformation model(glm::vec3(1.0f), glm::vec3(0.0f, 0.11f, 0.0f),
                                   0.0f, 0.0f, 0.0f);
        TorusDistanceFunction torus(glm::vec2(9.15f, 0.085f), model, 0.1f);
        const BoundingSphere bound = torus.getBoundingSphere();
        check(bound.radius >= 9.15f,
              "torus: bounding sphere encloses the full ring radius");
        const glm::vec3 ringPoint(9.15f, 0.11f, 0.0f);
        check(torus.distance(ringPoint) < 0.05f,
              "torus: centre-circle ring point lies on the field surface");
        check(bound.center.y == 0.11f,
              "torus: bounding sphere stays at the torus centre");
    }
    testImpostorBaker();
    std::printf("football stadium SDF test: %d checks, %d failure(s)\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
