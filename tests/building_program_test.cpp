// CPU contract test for TASK A1: shared building-program API, historical
// typology capability registry, material-role recipe normalization, RoundedBox
// `.vkmodel` shape contract, deterministic seed substreams and baseline
// generator/lab fixtures.
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/world/civilizations/AgriculturalLandscapeProgram.hpp"
#include "src/world/civilizations/AgricultureGenerator.hpp"
#include "src/world/civilizations/AgricultureLabRecipe.hpp"
#include "src/world/civilizations/ArchitectureLabRecipe.hpp"
#include "src/world/civilizations/ArchitecturalMaterialMapping.hpp"
#include "src/world/civilizations/ArchitecturalMaterialRecipe.hpp"
#include "src/world/civilizations/ArchitecturalPrimitive.hpp"
#include "src/world/civilizations/BuildingProgram.hpp"
#include "src/world/civilizations/BuildingRequest.hpp"
#include "src/world/civilizations/BuildingSeedSubstream.hpp"
#include "src/world/civilizations/BuildingTypologyRegistry.hpp"
#include "src/world/civilizations/BuildingTypologyResolver.hpp"
#include "src/world/civilizations/GardenGenerator.hpp"
#include "src/world/civilizations/GardenLabRecipe.hpp"
#include "src/world/civilizations/ReligiousBuildingGenerator.hpp"
#include "src/world/civilizations/ReligiousBuildingProgram.hpp"
#include "src/world/civilizations/ReligiousLabRecipe.hpp"
#include "src/world/civilizations/ResidentialBuildingGenerator.hpp"
#include "src/world/civilizations/ResidentialBuildingProgram.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"

static int gChecks = 0, gFailures = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailures; \
    std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static std::string hexHash(uint64_t v) {
    std::ostringstream s;
    s << std::hex << std::setfill('0') << std::setw(16) << v;
    return s.str();
}

static bool testMaterialSerializationAndRecipes() {
    CHECK(architecturalMaterialValidateAll());
    const int roleCount = static_cast<int>(ArchitecturalMaterialRole::Count);
    CHECK(roleCount == 24);
    const auto& recipes = architecturalMaterialRecipes();
    CHECK(static_cast<int>(recipes.size()) == roleCount);
    std::set<int> bases;
    std::set<int> roles;
    bool allBaseValid = true;
    bool allNamesRoundTrip = true;
    for (const auto& r : recipes) {
        CHECK(r.valid());
        CHECK(architecturalMaterialValidateRecipe(r));
        if (r.base < 0 || r.base >= 113) allBaseValid = false;
        if (r.base >= 199) allBaseValid = false; // stadium/reserved ranges untouched
        bases.insert(r.base);
        roles.insert(static_cast<int>(r.role));
        if (architecturalMaterialRoleFromName(r.name) != r.role) allNamesRoundTrip = false;
        if (architecturalMaterialRoleName(r.role) != r.name) allNamesRoundTrip = false;
        CHECK(architecturalMaterialBase(r.role) == r.base);
        float h = 0, s = 0, v = 0;
        architecturalMaterialHsv(r.role, h, s, v);
        CHECK(std::fabs(h - r.hsv.x) < 1e-6f && std::fabs(s - r.hsv.y) < 1e-6f &&
              std::fabs(v - r.hsv.z) < 1e-6f);
    }
    CHECK(allBaseValid);
    CHECK(allNamesRoundTrip);
    CHECK(static_cast<int>(bases.size()) == roleCount); // no accidental base collisions
    CHECK(static_cast<int>(roles.size()) == roleCount);
    using Role = ArchitecturalMaterialRole;
    CHECK(architecturalMaterialBase(Role::StoneWall) == 0);
    CHECK(architecturalMaterialBase(Role::Glass) != architecturalMaterialBase(Role::StoneWall));
    CHECK(architecturalMaterialBase(Role::Water) != architecturalMaterialBase(Role::StoneWall));
    CHECK(architecturalMaterialBase(Role::Water) != architecturalMaterialBase(Role::Glass));
    CHECK(architecturalMaterialBase(Role::Thatch) != architecturalMaterialBase(Role::Hedge));
    CHECK(architecturalMaterialBase(Role::Thatch) != architecturalMaterialBase(Role::Lawn));
    CHECK(architecturalMaterialBase(Role::Thatch) != architecturalMaterialBase(Role::FlowerBed));
    CHECK(architecturalMaterialBase(Role::FlowerBed) != architecturalMaterialBase(Role::Hedge));
    CHECK(architecturalMaterialBase(Role::Glass) == 16);
    CHECK(architecturalMaterialBase(Role::Water) == 71);
    CHECK(architecturalMaterialBase(Role::Thatch) == 64);
    CHECK(architecturalMaterialBase(Role::Hedge) == 3);
    CHECK(architecturalMaterialBase(Role::FlowerBed) == 82);
    CHECK(architecturalMaterialRecipe(Role::Glass).rendererLimitation.find("opaque") !=
          std::string::npos);
    CHECK(!architecturalMaterialRecipe(Role::Water).rendererLimitation.empty());
    CHECK(!architecturalMaterialRecipe(Role::Thatch).rendererLimitation.empty());
    CHECK(!architecturalMaterialRecipe(Role::FlowerBed).rendererLimitation.empty());
    CHECK(!architecturalMaterialRecipe(Role::Hedge).rendererLimitation.empty());
    // Invalid recipes are rejected (invalid base / reserved slot / non-procedural).
    ArchitecturalMaterialRecipe bad = architecturalMaterialRecipe(Role::StoneWall);
    bad.base = 113;
    std::string err;
    CHECK(!architecturalMaterialValidateRecipe(bad, &err));
    bad = architecturalMaterialRecipe(Role::StoneWall);
    bad.base = 199;
    CHECK(!architecturalMaterialValidateRecipe(bad, &err));
    bad = architecturalMaterialRecipe(Role::StoneWall);
    bad.base = 253;
    CHECK(!architecturalMaterialValidateRecipe(bad, &err));
    bad = architecturalMaterialRecipe(Role::StoneWall);
    bad.procedural = false;
    CHECK(!architecturalMaterialValidateRecipe(bad, &err));
    bad = architecturalMaterialRecipe(Role::StoneWall);
    bad.base = -1;
    CHECK(!architecturalMaterialValidateRecipe(bad, &err));

    // Every role serializes to a valid .vkmodel material entry via a plan.
    ArchitecturalPlan plan;
    plan.title = "Material Role Matrix";
    plan.typologyId = "house";
    plan.styleId = "portuguese-vernacular";
    plan.regionId = "portugal-minho";
    int idx = 0;
    for (const auto& r : recipes) {
        ArchitecturalPrimitive p;
        p.shape = ArchitecturalPrimitive::ShapeKind::Box;
        p.material = r.role;
        p.center = {static_cast<float>(idx) * 2.0f, 0.5f, 0.0f};
        p.size = {1.0f, 1.0f, 1.0f};
        p.group = "material-matrix";
        p.label = r.name;
        plan.primitives.push_back(p);
        ++idx;
    }
    const std::string modelJson = plan.serializeModelDocument();
    ModelDocument model;
    CHECK(model.deserialize(modelJson, &err));
    CHECK(model.validate(&err));
    CHECK(model.materials.isObject());
    CHECK(static_cast<int>(model.materials.object.size()) == roleCount);
    for (const auto& r : recipes) {
        const geojson::Value* m = model.materials.find(r.name);
        CHECK(m != nullptr);
        if (!m) continue;
        double base = -1;
        CHECK(documentJsonReadNumber(*m, "base", base));
        CHECK(static_cast<int>(std::llround(base)) == r.base);
        bool procedural = false;
        CHECK(documentJsonReadBool(*m, "procedural", procedural) && procedural);
    }
    // Canonical serialization round-trip remains deterministic.
    {
        const std::string serialized = model.serialize();
        ModelDocument round;
        CHECK(round.deserialize(serialized, &err));
        CHECK(round.serialize() == serialized);
    }

    // Historical material mapping: every DB material has an explicit result.
    HistoricalDatabase db;
    std::string dbErr;
    CHECK(HistoricalDatabase::loadBuiltin(db, &dbErr));
    CHECK(db.materials.size() == 23);
    for (const auto& material : db.materials) {
        const auto mapping = architecturalMaterialMappingForHistorical(
            material.id, false, false);
        CHECK(mapping.known);
        CHECK(!mapping.fallback);
        CHECK(!mapping.reason.empty());
        CHECK(architecturalMaterialIsKnownHistorical(material.id));
        const auto white = architecturalMaterialMappingForHistorical(
            material.id, true, false);
        CHECK(white.known);
    }
    Role stone = Role::StoneWall;
    CHECK(architecturalMaterialMappingForHistorical("marble", false, false).role == Role::Marble);
    CHECK(architecturalMaterialMappingForHistorical("cork", false, false).role == Role::Cork);
    CHECK(architecturalMaterialMappingForHistorical("corrugated-iron", false, false).role ==
          Role::CorrugatedIron);
    CHECK(architecturalMaterialMappingForHistorical("glass-curtain-wall", false, false).role ==
          Role::Glass);
    CHECK(architecturalMaterialMappingForHistorical("glass-curtain-wall", false, false).role !=
          stone);
    CHECK(architecturalMaterialMappingForHistorical("marble", false, false).role != stone);
    CHECK(architecturalMaterialMappingForHistorical("cork", false, false).role != stone);
    CHECK(architecturalMaterialMappingForHistorical("corrugated-iron", false, false).role != stone);
    CHECK(architecturalMaterialMappingForHistorical("brick", false, false).role == Role::Brick);
    CHECK(architecturalMaterialMappingForHistorical("brick", true, false).role == Role::Plaster);
    CHECK(architecturalMaterialMappingForHistorical("thatch", false, false).role == Role::Thatch);
    CHECK(architecturalMaterialMappingForHistorical("glass", false, false).role == Role::Glass);
    CHECK(architecturalMaterialMappingForHistorical("granite", true, false).role == Role::Whitewash);
    CHECK(architecturalMaterialMappingForHistorical("basalt-volcanic", false, false).role ==
          Role::DarkStone);
    CHECK(architecturalMaterialMappingForHistorical("concrete", false, false).role ==
          Role::ModernConcrete);
    CHECK(architecturalMaterialMappingForHistorical("reinforced-concrete", false, false).role ==
          Role::ModernConcrete);
    const auto unknown = architecturalMaterialMappingForHistorical(
        "no-such-historical-material", false, false);
    CHECK(!unknown.known);
    CHECK(unknown.fallback);
    CHECK(unknown.role == Role::StoneWall);
    CHECK(unknown.reason.find("Unknown historical material") != std::string::npos);
    const auto unknownVolcanic = architecturalMaterialMappingForHistorical(
        "no-such-historical-material", false, true);
    CHECK(unknownVolcanic.role == Role::DarkStone);
    CHECK(!architecturalMaterialIsKnownHistorical("no-such-historical-material"));
    return true;
}

static bool testShapeContract() {
    using Shape = ArchitecturalPrimitive::ShapeKind;
    ArchitecturalPrimitive rounded;
    rounded.shape = Shape::RoundedBox;
    rounded.material = ArchitecturalMaterialRole::StoneWall;
    rounded.center = {1.0f, 2.0f, 3.0f};
    rounded.size = {2.0f, 1.0f, 1.5f};
    rounded.cornerRadius = 0.12f;
    rounded.group = "shape-test";
    rounded.label = "rounded-block";
    CHECK(rounded.valid());
    const glm::vec3 lo = rounded.boundsMin();
    const glm::vec3 hi = rounded.boundsMax();
    CHECK(std::fabs(lo.x - 0.0f) < 1e-5f && std::fabs(hi.x - 2.0f) < 1e-5f);
    CHECK(std::fabs(lo.y - 1.5f) < 1e-5f && std::fabs(hi.y - 2.5f) < 1e-5f);
    CHECK(std::fabs(lo.z - 2.25f) < 1e-5f && std::fabs(hi.z - 3.75f) < 1e-5f);

    const geojson::Value json = rounded.toJson();
    ArchitecturalPrimitive back;
    CHECK(back.fromJson(json));
    CHECK(back.shape == Shape::RoundedBox);
    CHECK(back.material == rounded.material);
    CHECK(std::fabs(back.cornerRadius - 0.12f) < 1e-6f);
    CHECK(std::fabs(back.size.x - 2.0f) < 1e-6f);
    CHECK(documentJsonString(back.toJson()) == documentJsonString(json));

    const geojson::Value op = rounded.toModelOperation(rounded.materialName());
    std::string type;
    CHECK(documentJsonReadString(op, "op", type) && type == "add");
    const geojson::Value* shape = documentJsonMember(op, "shape");
    CHECK(shape && documentJsonReadString(*shape, "type", type) &&
          type == "roundedBox");
    double radius = 0.0;
    CHECK(shape && documentJsonReadNumber(*shape, "radius", radius));
    CHECK(std::fabs(radius - 0.12f) < 1e-6);
    const geojson::Value* half = shape ? documentJsonMember(*shape, "half") : nullptr;
    glm::vec3 halfVec;
    CHECK(half && documentJsonReadVec3(half, halfVec));
    CHECK(std::fabs(halfVec.x - 1.0f) < 1e-6f &&
          std::fabs(halfVec.y - 0.5f) < 1e-6f &&
          std::fabs(halfVec.z - 0.75f) < 1e-6f);

    // Invalid primitive parameters rejected.
    ArchitecturalPrimitive bad = rounded;
    bad.cornerRadius = -0.1f;
    CHECK(!bad.valid());
    bad = rounded;
    bad.cornerRadius = 100.0f;
    CHECK(!bad.valid());
    bad = rounded;
    bad.size = {2.0f, 0.0f, 1.0f};
    CHECK(!bad.valid());
    bad = rounded;
    bad.center.x = std::nanf("");
    CHECK(!bad.valid());
    bad = rounded;
    bad.cornerRadius = 0.475f; // half.y = 0.5; 0.95*0.5 = 0.475 exact limit
    bad.size = {2.0f, 1.0f, 1.0f};
    CHECK(bad.valid());
    bad.cornerRadius = 0.476f;
    CHECK(!bad.valid());

    // .vkmodel validation and execution agreement.
    auto makeModel = [](const std::string& shapeJson, const std::string& name) {
        return std::string("{\"format\":\"vulkan-model\",\"version\":1,") +
               "\"metadata\":{\"name\":\"" + name + "\"}," +
               "\"comments\":[\"shape test\"],\"modelType\":\"" + name + "\"," +
               "\"dimensions\":{\"width\":2,\"height\":1,\"depth\":1}," +
               "\"bounds\":{\"rootOffset\":[-2,-2,-2],\"rootLength\":8," +
               "\"simplifier\":0.08,\"defaultPainterScale\":1.0,\"defaultTile\":0.25}," +
               "\"materials\":{\"m\":{\"base\":1,\"hsv\":[0,0.5,0.5],\"procedural\":true}}," +
               "\"operations\":[{\"op\":\"add\",\"material\":\"m\",\"tile\":0.25," +
               "\"simplifier\":0.08,\"shape\":" + shapeJson + "}]," +
               "\"impostor\":{\"seed\":1,\"height\":1,\"solids\":[{\"type\":\"box\"," +
               "\"center\":[0,0,0],\"half\":[1,0.5,0.5],\"color\":[0.7,0.6,0.5]}]}}";
    };
    const std::string validShape =
        "{\"type\":\"roundedBox\",\"center\":[0,0,0],\"half\":[1,0.5,0.5],\"radius\":0.15}";
    ModelDocument doc;
    std::string err;
    CHECK(doc.deserialize(makeModel(validShape, "rounded-test"), &err));
    CHECK(doc.validate(&err));
    CHECK(doc.operations.size() == 1);
    const std::string reserialized = doc.serialize();
    CHECK(reserialized.find("roundedBox") != std::string::npos);
    {
        Octree first(BoundingCube(glm::vec3(0.0f), 1.0f), 8.0f);
        Octree second(BoundingCube(glm::vec3(0.0f), 1.0f), 8.0f);
        Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
        CHECK(doc.stamp(first, noop, noop, glm::vec3(0.0f), 0.0f, &err));
        CHECK(doc.stamp(second, noop, noop, glm::vec3(0.0f), 0.0f, &err));
        auto countNodes = [](const Octree& tree, OctreeNode* node, auto& self) -> size_t {
            if (!node) return 0;
            size_t total = 1;
            OctreeNode* children[8] = {};
            node->getChildren(*tree.allocator, children);
            for (OctreeNode* child : children) total += self(tree, child, self);
            return total;
        };
        const size_t n1 = countNodes(first, first.root, countNodes);
        const size_t n2 = countNodes(second, second.root, countNodes);
        CHECK(n1 > 50);
        CHECK(n1 == n2);
        CHECK(first.root != nullptr);
    }
    // Invalid roundedBox parameters rejected by ModelDocument validation.
    CHECK(!doc.deserialize(makeModel(
              "{\"type\":\"roundedBox\",\"center\":[0,0,0],\"half\":[1,0.5,0.5]}", "missing-radius"),
              &err));
    CHECK(!doc.deserialize(makeModel(
              "{\"type\":\"roundedBox\",\"center\":[0,0,0],\"half\":[1,0.5,0.5],\"radius\":0}", "zero-radius"),
              &err));
    CHECK(!doc.deserialize(makeModel(
              "{\"type\":\"roundedBox\",\"center\":[0,0,0],\"half\":[1,0.5,0.5],\"radius\":-0.1}", "negative-radius"),
              &err));
    CHECK(!doc.deserialize(makeModel(
              "{\"type\":\"roundedBox\",\"center\":[0,0,0],\"half\":[1,0.5,0.5],\"radius\":0.6}", "oversize-radius"),
              &err));
    CHECK(!doc.deserialize(makeModel(
              "{\"type\":\"roundedBox\",\"center\":[0,0,0],\"half\":[1.0,0.0,0.5],\"radius\":0.1}", "zero-half"),
              &err));
    CHECK(!doc.deserialize(makeModel(
              "{\"type\":\"roundedBox\",\"half\":[1,0.5,0.5],\"radius\":0.1}", "missing-center"),
              &err));

    // ArchitecturalPlan -> .vkmodel with RoundedBox validates and stamps.
    ArchitecturalPlan plan;
    plan.title = "RoundedBox Plan";
    plan.typologyId = "house";
    plan.styleId = "portuguese-vernacular";
    plan.regionId = "portugal-minho";
    ArchitecturalPrimitive box;
    box.shape = Shape::Box;
    box.material = ArchitecturalMaterialRole::StoneWall;
    box.center = {-0.8f, 0.5f, 0.0f};
    box.size = {1.0f, 1.0f, 1.0f};
    box.group = "test";
    box.label = "box";
    plan.primitives.push_back(box);
    ArchitecturalPrimitive rbox = rounded;
    rbox.center = {0.8f, 0.5f, 0.0f};
    rbox.size = {1.0f, 1.0f, 1.0f};
    rbox.cornerRadius = 0.15f;
    plan.primitives.push_back(rbox);
    const std::string planModelJson = plan.serializeModelDocument();
    ModelDocument planModel;
    CHECK(planModel.deserialize(planModelJson, &err));
    CHECK(planModel.validate(&err));
    CHECK(planModelJson.find("\"roundedBox\"") != std::string::npos);
    {
        Octree tree(BoundingCube(glm::vec3(0.0f), 1.0f), 8.0f);
        Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
        CHECK(planModel.stamp(tree, noop, noop, glm::vec3(0.0f), 0.0f, &err));
    }

    // Existing supported shape still validates/stamps unchanged.
    ModelDocument boxDoc;
    CHECK(boxDoc.deserialize(makeModel(
              "{\"type\":\"box\",\"center\":[0,0,0],\"half\":[1,0.5,0.5]}", "box-test"),
              &err));
    CHECK(boxDoc.validate(&err));
    {
        Octree tree(BoundingCube(glm::vec3(0.0f), 1.0f), 8.0f);
        Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
        CHECK(boxDoc.stamp(tree, noop, noop, glm::vec3(0.0f), 0.0f, &err));
    }
    return true;
}

static bool testSeedContract(const HistoricalDatabase& db) {
    const uint64_t root = 123456789ull;
    const uint64_t a1 = BuildingSeedSubstream::derive(root, "residential.layout");
    const uint64_t a2 = BuildingSeedSubstream::derive(root, "residential.layout");
    const uint64_t b1 = BuildingSeedSubstream::derive(root, "religious.layout");
    const uint64_t c1 = BuildingSeedSubstream::derive(root + 1, "residential.layout");
    CHECK(a1 == a2);
    CHECK(a1 != b1);
    CHECK(a1 != c1);
    CHECK(BuildingSeedSubstream::nameHash("residential.layout") !=
          BuildingSeedSubstream::nameHash("residential.material"));
    // Requesting unrelated streams never changes another stream sequence.
    auto v1 = BuildingSeedSubstream::variation(root, "layout");
    auto v2 = BuildingSeedSubstream::variation(root, "material");
    (void)v2.nextU64();
    (void)BuildingSeedSubstream::derive(root, "something.else");
    auto v3 = BuildingSeedSubstream::variation(root, "layout");
    const uint64_t expected = v1.nextU64();
    CHECK(v3.nextU64() == expected);
    CHECK(BuildingSeedSubstream::combine(root, 42ull) ==
          ArchitecturalVariation::mix(root, 42ull));
    const char data[] = "abc";
    CHECK(BuildingSeedSubstream::contentHash(data, sizeof(data) - 1) ==
          BuildingSeedSubstream::contentHash(data, sizeof(data) - 1));
    CHECK(BuildingSeedSubstream::contentHash(data, sizeof(data) - 1) !=
          BuildingSeedSubstream::contentHash(data, sizeof(data) - 2));

    // Resolver seed stability across residential, religious, agricultural.
    BuildingTypologyRegistry registry = BuildingTypologyRegistry::fromDatabase(db);
    BuildingTypologyResolver resolver(db, registry);
    auto makeReq = [](std::string typ, std::string style, std::string region,
                      std::string period, int year, uint64_t seed) {
        BuildingRequest r;
        r.typologyId = std::move(typ);
        r.styleId = std::move(style);
        r.regionId = std::move(region);
        r.periodId = std::move(period);
        r.year = year;
        r.seed = seed;
        return r;
    };
    struct SeedCase { BuildingRequest request; const char* label; };
    std::vector<SeedCase> cases = {
        {makeReq("house", "portuguese-vernacular", "portugal-minho",
                 "portuguese-19c", 1850, 777), "residential"},
        {makeReq("parish-church", "portuguese-romanesque", "portugal-minho",
                 "portuguese-romanesque", 1150, 201), "religious"},
        {makeReq("quinta", "portuguese-vernacular", "portugal-douro",
                 "portuguese-19c", 1800, 601), "agricultural"},
    };
    for (auto& c : cases) {
        const auto first = resolver.resolve(c.request);
        const auto second = resolver.resolve(c.request);
        CHECK(first.succeeded());
        CHECK(second.succeeded());
        if (!first.succeeded() || !second.succeeded()) {
            for (const auto& d : first.diagnostics)
                std::cerr << "  " << c.label << ": " << d.code << " " << d.message << "\n";
            continue;
        }
        CHECK(first.plan.primitiveCount() > 0);
        CHECK(first.validation.valid());
        CHECK(first.plan.contentHash() == second.plan.contentHash());
        CHECK(first.plan.seed == c.request.seed);
        BuildingRequest varied = c.request;
        varied.seed += 1;
        const auto changed = resolver.resolve(varied);
        CHECK(changed.succeeded());
        if (changed.succeeded())
            CHECK(changed.plan.contentHash() != first.plan.contentHash());
    }
    return true;
}

static bool testRegistryAndResolver(const HistoricalDatabase& db) {
    const BuildingTypologyRegistry registry =
        BuildingTypologyRegistry::fromDatabase(db);
    std::string err;
    CHECK(registry.validate(db, &err));
    if (!err.empty()) std::cerr << "registry validate: " << err << "\n";
    CHECK(registry.size() == 72);
    CHECK(registry.capabilities().size() == 72);
    CHECK(registry.programs().size() == 3);
    CHECK(registry.unclassifiedTypologyIds().empty());
    CHECK(registry.findProgram("residential") != nullptr);
    CHECK(registry.findProgram("religious") != nullptr);
    CHECK(registry.findProgram("agricultural-landscape") != nullptr);
    CHECK(registry.findProgram("no-such-program") == nullptr);
    CHECK(registry.findTypology("house") != nullptr);
    CHECK(registry.findTypology("no-such-typology") == nullptr);
    CHECK(registry.capabilities().size() == db.typologies.size());
    std::set<std::string> ids;
    int supported = 0, partial = 0, unsupported = 0;
    for (const auto& cap : registry.capabilities()) {
        CHECK(ids.insert(cap.typologyId).second);
        CHECK(cap.valid());
        const BuildingTypology* source = db.findTypology(cap.typologyId);
        CHECK(source != nullptr);
        if (source) {
            CHECK(cap.typologyName == source->name);
            CHECK(cap.category == source->category);
            CHECK(cap.compatibleStyleIds == source->compatibleStyleIds);
            CHECK(cap.databaseId == db.databaseId);
        }
        if (cap.state == BuildingCapabilityState::Supported) ++supported;
        else if (cap.state == BuildingCapabilityState::Partial) ++partial;
        else ++unsupported;
        if (!cap.programId.empty()) {
            const BuildingProgram* program = registry.findProgram(cap.programId);
            CHECK(program != nullptr);
            if (program) CHECK(cap.generatorId == program->generatorId());
        }
        if (cap.state == BuildingCapabilityState::Unsupported) {
            CHECK(!cap.dispatchable);
            CHECK(cap.programId.empty());
            CHECK(!cap.diagnostic.empty());
        }
        if (cap.state == BuildingCapabilityState::Partial) {
            CHECK(!cap.programId.empty());
            CHECK(!cap.limitations.empty());
        }
        if (!cap.dispatchable) CHECK(!cap.diagnostic.empty());
    }
    CHECK(ids.size() == 72);
    CHECK(supported == 20);
    CHECK(partial == 19);
    CHECK(unsupported == 33);
    for (const auto& t : db.typologies) {
        const auto* cap = registry.findTypology(t.id);
        CHECK(cap != nullptr);
        if (cap) CHECK(cap->typologyId == t.id);
    }
    // Explicit classification spot checks (actual code state, no overclaiming).
    using State = BuildingCapabilityState;
    auto stateOf = [&](const std::string& id) {
        const auto* c = registry.findTypology(id);
        return c ? c->state : State::Unsupported;
    };
    CHECK(stateOf("house") == State::Supported);
    CHECK(stateOf("farmhouse") == State::Supported);
    CHECK(stateOf("casa-de-sobrado") == State::Supported);
    CHECK(stateOf("courtyard-house") == State::Supported);
    CHECK(stateOf("domus") == State::Supported);
    CHECK(stateOf("townhouse") == State::Partial);
    CHECK(stateOf("apartment-building") == State::Partial);
    CHECK(stateOf("insula") == State::Unsupported);
    CHECK(stateOf("parish-church") == State::Supported);
    CHECK(stateOf("cathedral") == State::Supported);
    CHECK(stateOf("monastery") == State::Supported);
    CHECK(stateOf("mosque") == State::Supported);
    CHECK(stateOf("synagogue") == State::Supported);
    CHECK(stateOf("sanctuary") == State::Partial);
    CHECK(stateOf("temple") == State::Unsupported);
    CHECK(stateOf("garden") == State::Unsupported);
    CHECK(stateOf("pavilion") == State::Unsupported);
    CHECK(stateOf("loggia") == State::Unsupported);
    CHECK(stateOf("fountain") == State::Unsupported);
    CHECK(stateOf("barn") == State::Partial);
    CHECK(stateOf("stable") == State::Partial);
    CHECK(stateOf("granary") == State::Partial);
    CHECK(stateOf("espigueiro") == State::Partial);
    CHECK(stateOf("pombal") == State::Partial);
    CHECK(stateOf("dovecote") == State::Partial);
    CHECK(stateOf("lagar") == State::Partial);
    CHECK(stateOf("adega") == State::Partial);
    CHECK(stateOf("eira") == State::Partial);
    CHECK(stateOf("mill") == State::Partial);
    CHECK(stateOf("quinta") == State::Partial);
    CHECK(stateOf("factory") == State::Unsupported);
    CHECK(stateOf("warehouse") == State::Unsupported);
    CHECK(stateOf("castle") == State::Unsupported);
    CHECK(stateOf("shop") == State::Unsupported);
    CHECK(stateOf("bridge") == State::Unsupported);
    CHECK(stateOf("road") == State::Unsupported);
    if (const auto* cap = registry.findTypology("barn")) {
        CHECK(!cap->dispatchable);
        CHECK(cap->programId == "agricultural-landscape");
        CHECK(cap->diagnostic.find("standalone") != std::string::npos);
    }
    if (const auto* cap = registry.findTypology("quinta")) {
        CHECK(cap->dispatchable);
        CHECK(cap->programId == "agricultural-landscape");
        CHECK(!cap->standaloneBuilding);
    }
    if (const auto* cap = registry.findTypology("garden")) {
        CHECK(!cap->dispatchable);
        CHECK(cap->limitations[0].find("landscape generator") != std::string::npos);
    }
    if (const auto* cap = registry.findTypology("castle")) {
        CHECK(cap->limitations[0].find("landmark") != std::string::npos);
    }

    // Deterministic registry construction/queries.
    const BuildingTypologyRegistry again =
        BuildingTypologyRegistry::fromDatabase(db);
    CHECK(again.size() == registry.size());
    for (size_t i = 0; i < registry.capabilities().size(); ++i) {
        CHECK(documentJsonString(registry.capabilities()[i].toJson()) ==
              documentJsonString(again.capabilities()[i].toJson()));
    }

    // Database addition is detected, explicitly unsupported and fails validate.
    {
        HistoricalDatabase extended = db;
        BuildingTypology extra;
        extra = db.typologies.front();
        extra.id = "test-new-typology";
        extra.name = "Novel test typology";
        extended.typologies.push_back(extra);
        const auto extendedRegistry =
            BuildingTypologyRegistry::fromDatabase(extended);
        CHECK(extendedRegistry.size() == 73);
        CHECK(extendedRegistry.unclassifiedTypologyIds().size() == 1);
        const auto* novel = extendedRegistry.findTypology("test-new-typology");
        CHECK(novel != nullptr);
        if (novel) {
            CHECK(novel->state == BuildingCapabilityState::Unsupported);
            CHECK(!novel->dispatchable);
            CHECK(!novel->diagnostic.empty());
        }
        std::string validateError;
        CHECK(!extendedRegistry.validate(extended, &validateError));
        CHECK(validateError.find("unclassified") != std::string::npos);
        BuildingTypologyResolver resolver(extended, extendedRegistry);
        BuildingRequest req;
        req.typologyId = "test-new-typology";
        req.styleId = "portuguese-vernacular";
        req.regionId = "portugal-minho";
        req.periodId = "portuguese-19c";
        const auto res = resolver.resolve(req);
        CHECK(res.status == BuildingGenerationStatus::UnsupportedTypology);
        CHECK(res.plan.primitives.empty());
        CHECK(!res.diagnostics.empty());
    }

    // Registration path for future generators.
    {
        BuildingTypologyRegistry custom = registry;
        BuildingProgramDescriptor desc;
        desc.programId = "commerce";
        desc.generatorId = "TestCommerceGenerator";
        desc.displayName = "Future commerce";
        auto callback = [](const HistoricalDatabase&, const BuildingRequest& request) {
            BuildingGenerationResult r;
            r.requestedTypologyId = request.typologyId;
            r.programId = "commerce";
            r.status = BuildingGenerationStatus::InternalError;
            r.addDiagnostic("not-implemented", "future stub", request.typologyId, true);
            return r;
        };
        BuildingProgram commerce(desc, callback);
        CHECK(commerce.valid());
        CHECK(custom.registerProgram(commerce));
        CHECK(!custom.registerProgram(commerce)); // duplicate rejected
        CHECK(custom.findProgram("commerce") != nullptr);
        CHECK(custom.registerProgram(commerce, true)); // replacement allowed
        BuildingProgramDescriptor badDesc;
        CHECK(!BuildingProgram(badDesc, callback).valid());
        CHECK(!custom.registerProgram(BuildingProgram(badDesc, callback)));
    }

    // Resolver dispatch and explicit failure statuses.
    BuildingTypologyResolver resolver(db, registry);
    auto base = [](std::string typ, std::string style, std::string region,
                   std::string period, int year, uint64_t seed) {
        BuildingRequest r;
        r.typologyId = std::move(typ);
        r.styleId = std::move(style);
        r.regionId = std::move(region);
        r.periodId = std::move(period);
        r.year = year;
        r.seed = seed;
        return r;
    };
    {
        auto req = base("house", "portuguese-vernacular", "portugal-minho",
                        "portuguese-19c", 1850, 777);
        const auto res = resolver.resolve(req);
        CHECK(res.succeeded());
        CHECK(res.status == BuildingGenerationStatus::Success ||
              res.status == BuildingGenerationStatus::SuccessWithWarnings);
        CHECK(res.programId == "residential");
        CHECK(res.generatorId == "ResidentialBuildingGenerator");
        CHECK(res.capabilityState == BuildingCapabilityState::Supported);
        CHECK(res.plan.typologyId == "house");
        CHECK(res.plan.seed == 777);
        CHECK(res.validation.valid());
        CHECK(res.resolvedTypologyId == "house");
        CHECK(res.resolvedRegionId == "portugal-minho");
        CHECK(res.resolvedPeriodId == "portuguese-19c");
        // Direct generator compatibility.
        ResidentialBuilding direct =
            ResidentialBuildingGenerator::generate(db, req.toResidentialConfig(), nullptr);
        CHECK(res.plan.contentHash() == direct.plan.contentHash());
        // Request/config conversion and JSON round-trip.
        ResidentialBuildingConfig rc;
        rc.width = 9.5f;
        req.residential = rc;
        req.includeInterior = false;
        const auto converted = req.toResidentialConfig();
        CHECK(converted.width == 9.5f);
        CHECK(converted.typologyId == "house");
        CHECK(converted.styleId == "portuguese-vernacular");
        CHECK(converted.seed == 777);
        CHECK(!converted.includeInterior);
        const std::string requestJson = documentJsonString(req.toJson());
        BuildingRequest parsed;
        CHECK(parsed.fromJson(documentJsonParseOrNull(requestJson)));
        CHECK(parsed.typologyId == req.typologyId);
        CHECK(parsed.styleId == req.styleId);
        CHECK(parsed.seed == req.seed);
        CHECK(parsed.residential.has_value());
        CHECK(parsed.residential && std::fabs(parsed.residential->width - 9.5f) < 1e-5f);
        CHECK(parsed.includeInterior.has_value() && !*parsed.includeInterior);
    }
    {
        // Partial residential typology dispatches with explicit warnings.
        const auto res = resolver.resolve(base(
            "townhouse", "portuguese-vernacular", "portugal-minho",
            "portuguese-19c", 1850, 42));
        CHECK(res.status == BuildingGenerationStatus::SuccessWithWarnings);
        CHECK(res.capabilityState == BuildingCapabilityState::Partial);
        CHECK(res.validation.valid());
        CHECK(!res.warnings.empty());
        bool partialDiag = false;
        for (const auto& d : res.diagnostics)
            if (d.code == "partial-capability") partialDiag = true;
        CHECK(partialDiag);
    }
    {
        // Partial sanctuary dispatches to pilgrimage-church core with warning.
        const auto res = resolver.resolve(base(
            "sanctuary", "portuguese-baroque", "portugal-estremadura",
            "portuguese-baroque", 1720, 77));
        CHECK(res.succeeded());
        CHECK(res.status == BuildingGenerationStatus::SuccessWithWarnings);
        CHECK(res.resolvedTypologyId == "pilgrimage-church");
        CHECK(res.plan.primitiveCount() > 0);
        CHECK(res.validation.valid());
        bool partialWarning = false;
        for (const auto& w : res.warnings)
            if (w.find("sanctuary") != std::string::npos) partialWarning = true;
        CHECK(partialWarning);
    }
    {
        // Partial agricultural landscape quinta returns landscape plan with warning.
        const auto res = resolver.resolve(base(
            "quinta", "portuguese-vernacular", "portugal-douro",
            "portuguese-19c", 1800, 601));
        CHECK(res.succeeded());
        CHECK(res.status == BuildingGenerationStatus::SuccessWithWarnings);
        CHECK(res.capabilityState == BuildingCapabilityState::Partial);
        CHECK(res.programId == "agricultural-landscape");
        CHECK(res.plan.typologyId == "agricultural-landscape");
        CHECK(res.plan.primitiveCount() > 100);
        CHECK(res.validation.valid());
        CHECK(!res.warnings.empty());
        // Direct agricultural adapter matches the same request seed/config.
        const auto direct = AgriculturalLandscapeProgram::generate(db,
            base("quinta", "portuguese-vernacular", "portugal-douro",
                 "portuguese-19c", 1800, 601));
        CHECK(direct.succeeded());
        CHECK(direct.plan.contentHash() == res.plan.contentHash());
    }
    {
        // Unsupported typologies never produce a generic house/plan.
        for (const char* id : {"insula", "temple", "garden", "pavilion",
                               "castle", "factory", "shop", "barn", "mill",
                               "dovecote"}) {
            const auto res = resolver.resolve(base(
                id, "portuguese-vernacular", "portugal-minho",
                "portuguese-19c", 1850, 9));
            CHECK(res.status == BuildingGenerationStatus::UnsupportedTypology);
            CHECK(res.plan.primitives.empty());
            CHECK(res.plan.typologyId.empty());
            CHECK(!res.diagnostics.empty());
            CHECK(!res.diagnostics.front().message.empty());
        }
    }
    {
        // Invalid request fields.
        BuildingRequest req = base("house", "portuguese-vernacular",
                                   "portugal-minho", "portuguese-19c", 1850, 1);
        BuildingRequest bad = req; bad.typologyId.clear();
        CHECK(resolver.resolve(bad).status == BuildingGenerationStatus::InvalidRequest);
        bad = req; bad.styleId.clear();
        CHECK(resolver.resolve(bad).status == BuildingGenerationStatus::InvalidRequest);
        bad = req; bad.regionId.clear();
        CHECK(resolver.resolve(bad).status == BuildingGenerationStatus::InvalidRequest);
        bad = req; bad.detailLevel = 5;
        CHECK(resolver.resolve(bad).status == BuildingGenerationStatus::InvalidRequest);
        bad = req; bad.styleId = "no-such-style";
        CHECK(resolver.resolve(bad).status == BuildingGenerationStatus::InvalidRequest);
        bad = req; bad.regionId = "no-such-region";
        CHECK(resolver.resolve(bad).status == BuildingGenerationStatus::InvalidRequest);
        bad = req; bad.periodId = "no-such-period";
        CHECK(resolver.resolve(bad).status == BuildingGenerationStatus::InvalidRequest);
        bad = req; bad.cultureIds = {"no-such-culture"};
        CHECK(resolver.resolve(bad).status == BuildingGenerationStatus::InvalidRequest);
        bad = req; bad.typologyId = "no-such-typology";
        CHECK(resolver.resolve(bad).status == BuildingGenerationStatus::UnsupportedTypology);
    }
    {
        // Unsupported style/period combination (historical DB hard rejection).
        auto bad = base("house", "byzantine", "portugal-minho",
                        "portuguese-19c", 1850, 1);
        const auto res = resolver.resolve(bad);
        CHECK(res.status == BuildingGenerationStatus::UnsupportedStylePeriod);
        CHECK(res.plan.primitives.empty());
        CHECK(!res.diagnostics.empty());
        auto yearBad = base("house", "portuguese-vernacular", "portugal-minho",
                            "portuguese-romanesque", 2020, 1);
        CHECK(resolver.resolve(yearBad).status ==
              BuildingGenerationStatus::UnsupportedStylePeriod);
    }
    {
        // Injected generator failure is propagated, never masked.
        BuildingTypologyRegistry failing = registry;
        BuildingProgramDescriptor desc;
        desc.programId = "residential";
        desc.generatorId = "ResidentialBuildingGenerator";
        desc.displayName = "Failing test residential";
        BuildingProgram failingProgram(desc,
            [](const HistoricalDatabase&, const BuildingRequest& request) {
                BuildingGenerationResult r;
                r.requestedTypologyId = request.typologyId;
                r.programId = "residential";
                r.generatorId = "ResidentialBuildingGenerator";
                r.status = BuildingGenerationStatus::GeneratorValidationFailure;
                r.addDiagnostic("injected-failure", "injected generator failure",
                                request.typologyId, true);
                return r;
            });
        CHECK(failing.registerProgram(failingProgram, true));
        BuildingTypologyResolver failingResolver(db, failing);
        const auto res = failingResolver.resolve(base(
            "house", "portuguese-vernacular", "portugal-minho",
            "portuguese-19c", 1850, 1));
        CHECK(res.status == BuildingGenerationStatus::GeneratorValidationFailure);
        CHECK(!res.diagnostics.empty());
        CHECK(res.plan.primitives.empty());
    }
    return true;
}

static bool testBaselineFixtures(const HistoricalDatabase& db) {
    geojson::Value root;
    std::string err;
    // TASK A3 regenerated generator outputs through the shared architectural
    // component system; v1 remains archived for A1 history and v2 is the
    // current generator/lab baseline for this contract test.
    CHECK(geojson::parseFile("tests/fixtures/historical_city_baseline_v2.json",
                             root, err));
    if (!root.isObject()) return false;
    const geojson::Value* cases = root.find("cases");
    CHECK(cases && cases->isArray());
    if (!cases || !cases->isArray()) return false;
    CHECK(cases->array.size() == 68);
    for (const geojson::Value& item : cases->array) {
        std::string key, kind;
        documentJsonReadString(item, "key", key);
        documentJsonReadString(item, "kind", kind);
        const geojson::Value* cfgVal = item.find("config");
        CHECK(cfgVal && cfgVal->isObject());
        if (!cfgVal) continue;
        ArchitecturalPlan plan;
        ArchitecturalValidationReport validation;
        std::string style, region, period;
        int year = -1000000;
        if (kind == "residential" || kind == "lab-architecture") {
            ResidentialBuildingConfig cfg;
            CHECK(cfg.fromJson(*cfgVal));
            auto b = ResidentialBuildingGenerator::generate(db, cfg, nullptr);
            plan = std::move(b.plan); validation = b.validation;
            style = b.resolvedStyleId; region = b.resolvedRegionId;
            period = b.resolvedPeriodId; year = b.resolvedYear;
        } else if (kind == "religious" || kind == "lab-religious") {
            ReligiousBuildingConfig cfg;
            CHECK(cfg.fromJson(*cfgVal));
            auto b = ReligiousBuildingGenerator::generate(db, cfg, nullptr);
            plan = std::move(b.plan); validation = b.validation;
            style = b.resolvedStyleId; region = b.resolvedRegionId;
            period = b.resolvedPeriodId; year = b.resolvedYear;
        } else if (kind == "garden" || kind == "lab-garden") {
            GardenConfig cfg;
            CHECK(cfg.fromJson(*cfgVal));
            auto d = GardenGenerator::generate(db, cfg, nullptr);
            plan = std::move(d.plan); validation = d.validation;
            style = d.resolvedTraditionId; region = d.resolvedRegionId;
            period = d.resolvedPeriodId; year = d.resolvedYear;
        } else if (kind == "agriculture" || kind == "lab-agriculture") {
            AgriculturalLandscapeConfig cfg;
            CHECK(cfg.fromJson(*cfgVal));
            auto d = AgricultureGenerator::generate(db, cfg, nullptr);
            plan = std::move(d.plan); validation = d.validation;
            style = d.resolvedSystemId; region = d.resolvedRegionId;
            period = d.resolvedPeriodId; year = d.resolvedYear;
        } else {
            CHECK(false);
            continue;
        }
        std::string expStr;
        documentJsonReadString(item, "typologyId", expStr);
        CHECK(plan.typologyId == expStr);
        documentJsonReadString(item, "title", expStr);
        CHECK(plan.title == expStr);
        documentJsonReadString(item, "styleId", expStr);
        CHECK(style == expStr);
        documentJsonReadString(item, "regionId", expStr);
        CHECK(region == expStr);
        documentJsonReadString(item, "periodId", expStr);
        CHECK(period == expStr);
        double num = 0.0;
        documentJsonReadNumber(item, "year", num);
        CHECK(year == static_cast<int>(num));
        bool expectedValid = false;
        documentJsonReadBool(item, "valid", expectedValid);
        CHECK((validation.valid() && !plan.primitives.empty()) == expectedValid);
        documentJsonReadNumber(item, "errors", num);
        CHECK(validation.errorCount() == static_cast<int>(num));
        documentJsonReadNumber(item, "warnings", num);
        CHECK(validation.warningCount() + static_cast<int>(plan.warnings.size()) ==
              static_cast<int>(num));
        documentJsonReadNumber(item, "primitives", num);
        CHECK(plan.primitiveCount() == static_cast<int>(num));
        documentJsonReadNumber(item, "rooms", num);
        CHECK(static_cast<int>(plan.rooms.size()) == static_cast<int>(num));
        documentJsonReadNumber(item, "openings", num);
        CHECK(static_cast<int>(plan.openings.size()) == static_cast<int>(num));
        const geojson::Value* lo = item.find("boundsMin");
        const geojson::Value* hi = item.find("boundsMax");
        glm::vec3 expLo, expHi;
        CHECK(lo && documentJsonReadVec3(lo, expLo));
        CHECK(hi && documentJsonReadVec3(hi, expHi));
        const glm::vec3 actLo = plan.boundsMin(), actHi = plan.boundsMax();
        CHECK(std::fabs(actLo.x - expLo.x) < 1e-4f &&
              std::fabs(actLo.y - expLo.y) < 1e-4f &&
              std::fabs(actLo.z - expLo.z) < 1e-4f);
        CHECK(std::fabs(actHi.x - expHi.x) < 1e-4f &&
              std::fabs(actHi.y - expHi.y) < 1e-4f &&
              std::fabs(actHi.z - expHi.z) < 1e-4f);
        std::set<std::string> materials, groups;
        for (const auto& p : plan.primitives) {
            materials.insert(p.materialName());
            if (!p.group.empty()) groups.insert(p.group);
        }
        std::set<std::string> expMaterials, expGroups;
        if (const geojson::Value* arr = item.find("materials"))
            if (arr->isArray())
                for (const auto& x : arr->array)
                    if (x.type == geojson::Value::Type::String)
                        expMaterials.insert(x.string);
        if (const geojson::Value* arr = item.find("groups"))
            if (arr->isArray())
                for (const auto& x : arr->array)
                    if (x.type == geojson::Value::Type::String)
                        expGroups.insert(x.string);
        CHECK(materials == expMaterials);
        CHECK(groups == expGroups);
        documentJsonReadString(item, "contentHash", expStr);
        CHECK(hexHash(plan.contentHash()) == expStr);
    }
    // Built-in lab recipes still parse and match fixture entry counts.
    auto readLab = [&](const char* path, const char* key, geojson::Value& out) {
        geojson::Value scene;
        std::string parseError;
        if (!geojson::parseFile(path, scene, parseError)) return false;
        const auto* sc = scene.find("sceneConfiguration");
        if (!sc) return false;
        const auto* lab = sc->find(key);
        if (!lab) return false;
        out = *lab;
        return true;
    };
    geojson::Value cfg;
    CHECK(readLab("assets/scenes/architecture-lab.vkscene", "architectureLab", cfg));
    { ArchitectureLabRecipe r; CHECK(r.fromJson(cfg)); CHECK(r.valid());
      CHECK(r.entries.size() == 5); CHECK(r.spacingMeters >= 1.0f); }
    CHECK(readLab("assets/scenes/religious-architecture-lab.vkscene", "religiousLab", cfg));
    { ReligiousLabRecipe r; CHECK(r.fromJson(cfg)); CHECK(r.valid());
      CHECK(r.entries.size() == 4); CHECK(r.spacingMeters >= 1.0f); }
    CHECK(readLab("assets/scenes/garden-lab.vkscene", "gardenLab", cfg));
    { GardenLabRecipe r; CHECK(r.fromJson(cfg)); CHECK(r.valid());
      CHECK(r.entries.size() == 9); }
    CHECK(readLab("assets/scenes/agriculture-lab.vkscene", "agricultureLab", cfg));
    { AgricultureLabRecipe r; CHECK(r.fromJson(cfg)); CHECK(r.valid());
      CHECK(r.entries.size() == 9); }
    return true;
}

int main() {
    HistoricalDatabase db;
    std::string err;
    CHECK(HistoricalDatabase::loadBuiltin(db, &err));
    if (!err.empty()) std::cerr << "db error: " << err << "\n";
    testMaterialSerializationAndRecipes();
    testShapeContract();
    testSeedContract(db);
    testRegistryAndResolver(db);
    testBaselineFixtures(db);
    if (gFailures == 0) {
        std::cout << "building_program_test: " << gChecks << " checks, 0 failures\n";
        return 0;
    }
    std::cerr << "building_program_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return 1;
}
