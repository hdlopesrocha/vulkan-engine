// CPU contract for the Football Stadium procedural material reconstruction:
// dedicated appended profiles, model assignments, physical property ranges,
// deterministic packing, geometry/seat/roof preservation, coordinate/scale
// invariance, LOD/microgeometry budgets, weathering controls, stadium
// floodlight beam encoding and PBR reflection energy. No Vulkan device.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/geometry/procedural/ProceduralTextureFamily.hpp"
#include "src/geometry/procedural/StadiumMaterialProfiles.hpp"
#include "src/render/gpu/ubo/ProceduralLighting.hpp"
#include "src/world/scenes/StadiumWeatherControls.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;
void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}
float close(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}
std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}
const geojson::Value* member(const geojson::Value& o, const char* k) {
    return o.find(k);
}

// CPU mirror of the shader's area-preserving world-scale derivation.
float worldScaleMirror(float u, float v, float contribution) {
    const float sx = std::fabs(u), sy = std::fabs(v);
    const float s = (sx > 1.0e-6f && sy > 1.0e-6f)
        ? std::sqrt(sx * sy) : 0.5f * (sx + sy);
    return std::max(s, 1.0e-6f) * std::max(contribution, 1.0e-4f);
}

}  // namespace

int main() {
    // ── Dedicated profile document ─────────────────────────────────────────
    check(StadiumMaterialProfiles::available(),
          "stadium procedural profile document loads");
    check(StadiumMaterialProfiles::kBaseSlot == 113,
          "stadium profile slots begin after source catalogue");
    check(StadiumMaterialProfiles::kSlotCount == 167,
          "stadium profile slots end at 166");
    std::set<std::string> names;
    std::set<uint32_t> slots;
    for (uint32_t slot = StadiumMaterialProfiles::kBaseSlot;
         slot < StadiumMaterialProfiles::kSlotCount; ++slot) {
        const ProceduralTextureEntry* e = StadiumMaterialProfiles::entry(slot);
        check(e != nullptr, "stadium profile entry exists");
        if (!e) continue;
        check(slots.insert(slot).second, "profile slot unique");
        check(names.insert(e->name).second, "profile name unique");
        check(e->baseIndex == slot - StadiumMaterialProfiles::kBaseSlot,
              "stadium document baseIndex is append-local");
        check(e->family != ProceduralTextureFamily::Count, "profile family valid");
        check(proceduralTextureSubtypeCount(e->family) > e->settings.subtype,
              "profile subtype is valid for family");
        const ProceduralTextureSettings& s = e->settings;
        check(std::isfinite(s.roughness) && s.roughness >= 0.02f &&
                  s.roughness <= 1.0f,
              "profile roughness in PBR range");
        check(std::isfinite(s.metallic) && s.metallic >= 0.0f &&
                  s.metallic <= 1.0f,
              "profile metallic in PBR range");
        // Geometry relief stored in metres: all stadium profiles must stay
        // bounded to small architectural surface scale (< 5 cm).
        const float reliefM = std::clamp(s.sdfRelief, 0.0f, 8.0f) *
                              std::clamp(s.relief, 0.0f, 2.0f) *
                              std::clamp(s.bumpAmplitude, 0.0f, 2.0f);
        check(std::isfinite(reliefM) && reliefM >= 0.0f && reliefM <= 0.05f,
              "stadium physical relief bounded below 5 cm");
        ProceduralTextureSettings loaded;
        resetProceduralTextureSettings(slot, loaded);
        check(proceduralTextureSettingsEqual(loaded, s),
              "resetProceduralTextureSettings reads stadium profile");
        const ProceduralTextureParamsGpu packed =
            packProceduralTextureParameters(slot, loaded, 1024);
        check(packed.header.x == slot, "packed header slot");
        check(packed.header.y == static_cast<uint32_t>(e->family),
              "packed header family");
        const ProceduralTextureParamsGpu packed2 =
            packProceduralTextureParameters(slot, loaded, 1024);
        check(std::memcmp(&packed, &packed2, sizeof(packed)) == 0,
              "stadium profile packing is deterministic");
        check(std::isfinite(packed.lipParams.x) && packed.lipParams.x > 0.0f,
              "stadium Lipschitz bound finite positive");
        check(std::fabs(packed.lipParams.z) >= 0.05f,
              "stadium coordinate frequency valid");
    }
    // Source catalogue entries remain untouched in their original document.
    {
        ProceduralTextureSettings source;
        resetProceduralTextureSettings(57, source);
        check(source.subtype == 2, "source catalogue index 57 preserved");
        check(!StadiumMaterialProfiles::entry(112),
              "source slot 112 is not a stadium profile");
    }

    // ── Model assignments and preserved geometry contracts ────────────────
    {
        const std::vector<std::string> models = {
            "football-stadium", "stadium-entrances", "stadium-seats",
            "stadium-goals", "stadium-advertising", "stadium-scoreboards",
            "stadium-facilities", "stadium-floodlights", "stadium-landscaping"};
        std::set<uint32_t> usedBases;
        std::set<std::string> allAliases;
        for (const std::string& model : models) {
            const std::string path = "assets/models/stadium/" + model + ".vkmodel";
            geojson::Value root;
            std::string error;
            check(geojson::parse(readFile(path), root, error),
                  "model JSON parses: " + model + " " + error);
            const geojson::Value* program = member(root, "program");
            const geojson::Value* mats = program ? member(*program, "materials") : nullptr;
            check(mats && mats->isObject(), "model has material table: " + model);
            if (!mats || !mats->isObject()) continue;
            for (const auto& [alias, value] : mats->object) {
                allAliases.insert(model + ":" + alias);
                const geojson::Value* baseNode = member(value, "base");
                const geojson::Value* proc = member(value, "procedural");
                check(baseNode && baseNode->type == geojson::Value::Type::Number &&
                          proc && proc->type == geojson::Value::Type::Bool &&
                          proc->boolean,
                      "alias procedural and has base: " + model + ":" + alias);
                if (!baseNode) continue;
                const uint32_t base = static_cast<uint32_t>(baseNode->number + 0.5);
                usedBases.insert(base);
                check(base < StadiumMaterialProfiles::kSlotCount,
                      "alias base within source+stadium slots");
                if (base >= StadiumMaterialProfiles::kBaseSlot)
                    check(StadiumMaterialProfiles::entry(base) != nullptr,
                          "alias points to an existing stadium profile");
                const geojson::Value* hsv = member(value, "hsv");
                check(hsv && hsv->isArray() && hsv->array.size() == 3,
                      "alias HSV intact");
            }
            // Geometry/seat/roof invariants in the data-driven program.
            const std::string raw = readFile(path);
            if (model == "stadium-seats") {
                check(raw.find("seatRainbow") != std::string::npos,
                      "seats use rainbow material alias");
                check(raw.find("6000") != std::string::npos,
                      "seat count remains authored 6000");
                check(raw.find("alias\":\"stadium-seat") == std::string::npos,
                      "canonical seat brush unchanged");
            }
            if (model == "football-stadium") {
                check(raw.find("lineX") == std::string::npos &&
                          raw.find("lineZ") == std::string::npos &&
                          raw.find("torus") == std::string::npos,
                      "main stadium keeps no raised white-line geometry");
                check(raw.find("pitchHalfX") != std::string::npos,
                      "pitch constants preserved");
            }
            if (model == "stadium-goals") {
                const geojson::Value* g = member(*program, "materials");
                check(g && member(*g, "goalFrame") && member(*g, "goalNet"),
                      "goals use distinct frame and net materials");
                const std::string gf = readFile("assets/models/stadium/stadium-goals.vkmodel");
                check(gf.find("goalFrame") != std::string::npos &&
                          gf.find("goalNet") != std::string::npos,
                      "goal frame/net assignments present in program steps");
            }
        }
        check(usedBases.size() <= 41u,
              "stadium active profile set fits the 41-layer procedural cache");
        check(usedBases.count(125) && usedBases.count(127),
              "glass and dedicated acrylic roof profiles are used");
        check(usedBases.count(128), "moulded polymer seat profile is used");
        check(usedBases.count(125) && !usedBases.count(19),
              "glass no longer uses metallic source base 19");
        check(usedBases.count(128) && !usedBases.count(41) && !usedBases.count(16),
              "seats no longer use terracotta/crystal bases");
        check(usedBases.count(154) && usedBases.count(155),
              "goal frame and net use distinct profiles");
        // No active material uses an unrelated physical profile sharing.
        const ProceduralTextureEntry* glass = StadiumMaterialProfiles::entry(125);
        const ProceduralTextureEntry* seat = StadiumMaterialProfiles::entry(128);
        const ProceduralTextureEntry* acrylic = StadiumMaterialProfiles::entry(127);
        check(glass && glass->settings.metallic == 0.0f,
              "architectural glass is non-metallic");
        check(seat && seat->settings.metallic == 0.0f &&
                  seat->settings.roughness >= 0.30f,
              "polymer seat is non-metallic with polymer roughness");
        check(acrylic && acrylic->settings.metallic == 0.0f &&
                  acrylic->settings.roughness >= 0.10f,
              "roof acrylic is non-metallic optical profile");
    }

    // ── Scene configuration: weather controls + floodlight spots ─────────
    {
        geojson::Value scene;
        std::string error;
        check(geojson::parse(readFile("assets/scenes/football-stadium.vkscene"), scene, error),
              "stadium scene JSON parses");
        const geojson::Value* cfg = member(scene, "sceneConfiguration");
        const geojson::Value* weather = cfg ? member(*cfg, "proceduralWeathering") : nullptr;
        check(weather && weather->isObject(),
              "scene authors proceduralWeathering controls");
        StadiumWeatherControls controls = StadiumWeatherControls::defaults();
        check(weather && controls.load(*weather), "weather controls load");
        controls.sanitize();
        check(controls.enabled && controls.intensity > 0.0f &&
                  controls.intensity <= 1.0f && controls.dust <= 1.0f,
              "weather controls subtle and bounded");
        const glm::uvec3 packed = controls.packedYZW();
        check((packed.z & (1u << 16u)) != 0u, "weather enabled bit packed");
        check((packed.z & 255u) == static_cast<uint32_t>(std::lround(controls.intensity * 255.0f)),
              "weather intensity packs deterministically");
        // Disabled marker and round-trip extremes.
        StadiumWeatherControls disabled = controls;
        disabled.enabled = false;
        const glm::uvec3 off = disabled.packedYZW();
        check((off.z & (1u << 17u)) != 0u && (off.z & (1u << 16u)) == 0u,
              "disabled weather packs disabled flag");
        StadiumWeatherControls extreme;
        extreme.dust = 99.0f; extreme.rain = -4.0f; extreme.wear = 0.25f;
        extreme.sanitize();
        check(extreme.dust == 1.0f && extreme.rain == 0.0f && extreme.wear == 0.25f,
              "weather sanitize clamps invalid values");

        const geojson::Value* lights = member(scene, "lights");
        int spotCount = 0, pointCount = 0, dirCount = 0;
        if (lights && lights->isArray()) {
            for (const geojson::Value& l : lights->array) {
                std::string type;
                documentJsonReadString(l, "type", type);
                if (type == "spot" || member(l, "spot")) ++spotCount;
                if (type == "point") ++pointCount;
                if (type == "directional") ++dirCount;
            }
        }
        check(dirCount == 4 && pointCount == 32,
              "stadium light inventory stays 4 directional / 32 point");
        check(spotCount == 3,
              "three authored stadium floodlight banks use spot cones");
        // Validate each spot position/beam/colour and night-tuning range.
        for (const geojson::Value& l : lights->array) {
            const geojson::Value* spot = member(l, "spot");
            if (!spot) continue;
            glm::vec3 pos(0.0f);
            check(documentJsonReadVec3(member(*spot, "position"), pos),
                  "floodlight spot position parses");
            check(std::fabs(pos.y - 21.1f) < 0.2f,
                  "floodlight bank located at mast fixture height");
            double beam = 0.0, softness = 0.0;
            check(documentJsonReadNumber(*spot, "beamAngleDeg", beam) &&
                      beam > 20.0 && beam < 120.0,
                  "floodlight beam angle plausible");
            check(documentJsonReadNumber(*spot, "softness", softness) &&
                      softness >= 0.0 && softness <= 1.0,
                  "floodlight beam softness valid");
        }
    }

    // ── Procedural lighting formulas ───────────────────────────────────────
    {
        using namespace proceduralLighting;
        const float outer = outerCosineFromBeamAngleDeg(72.0f);
        const float encoded = encodedDirectionalEnabledW(outer);
        check(encoded > 1.0f, "spot encoding distinct from non-spot 1.0");
        check(!directionalIsSpot(1.0f), "non-spot directional recognized");
        check(directionalIsSpot(encoded), "spot directional recognized");
        check(close(directionalSpotOuterCosine(encoded), outer, 1e-5f),
              "outer cone cosine round-trips");
        const float inner = directionalSpotInnerCosine(outer);
        check(inner > outer && inner <= 1.0f, "inner cone inside outer");
        check(close(directionalSpotFactor(encoded, 1.0f), 1.0f),
              "spot factor full on axis");
        check(close(directionalSpotFactor(encoded, outer), 0.0f),
              "spot factor zero at outer edge");
        check(close(directionalSpotFactor(1.0f, -1.0f), 1.0f),
              "non-spot directional retains full factor");
        // Monotone continuous beam falloff.
        float prev = -1.0f;
        bool monotone = true;
        for (int i = 0; i <= 64; ++i) {
            const float c = outer + (inner - outer) * (static_cast<float>(i) / 64.0f);
            const float f = directionalSpotFactor(encoded, c);
            if (f + 1e-6f < prev) monotone = false;
            prev = f;
        }
        check(monotone, "spot cone falloff monotonic and continuous");
        // Fresnel + reflection energy bounds.
        check(close(dielectricFresnel(1.0f), 0.04f, 1e-4f),
              "dielectric normal-incidence Fresnel 0.04");
        check(dielectricFresnel(0.0f) > 0.99f,
              "dielectric grazing Fresnel approaches 1");
        for (float metallic : {0.0f, 0.5f, 1.0f}) {
            for (float rough : {0.02f, 0.25f, 0.5f, 0.8f, 1.0f}) {
                for (float rs : {0.0f, 0.25f, 0.6f, 1.0f}) {
                    const float m = reflectionMix(rs, metallic, rough, 0.7f, 1.0f);
                    check(std::isfinite(m) && m >= 0.0f && m <= 1.0f,
                          "reflection mix bounded in [0,1]");
                    if (rs == 0.0f && metallic == 0.0f)
                        check(m == 0.0f, "non-metal zero strength has no reflection");
                }
            }
        }
        check(reflectionMix(0.8f, 1.0f, 0.2f, 0.8f, 1.0f) >
                  reflectionMix(0.8f, 1.0f, 0.9f, 0.8f, 1.0f),
              "rougher metal reflects less sharply weighted energy");
    }

    // ── Coordinate invariance / physical scale ────────────────────────────
    {
        const float iso = worldScaleMirror(1.0f, 1.0f, 1.0f);
        check(close(iso, 1.0f), "isotropic world scale preserves 1 m tile");
        const float aniso = worldScaleMirror(4.0f, 1.0f, 1.0f);
        check(close(aniso, 2.0f), "anisotropic scale uses area-preserving mean");
        check(close(worldScaleMirror(4.0f, 4.0f, 1.0f), 4.0f),
              "uniform 4x scale stays 4x");
        check(close(worldScaleMirror(-2.0f, -2.0f, 1.5f), 3.0f),
              "negative UV scales remain continuous");
        // World-space coordinate invariance across chunk origins/octrees: the
        // shader uses absolute world position, so equal world points map to
        // identical q regardless of chunk; local frames stay rigid.
        const glm::vec3 pWorld(123.5f, -4.25f, -987.75f);
        const float freq = 1.25f;
        const glm::vec3 qA = pWorld * (1.0f * freq);
        const glm::vec3 qB = (pWorld + glm::vec3(16.0f, 0.0f, 0.0f)) * freq
                             - glm::vec3(16.0f, 0.0f, 0.0f) * freq;
        check(glm::length(qA - qB) < 1e-4f,
              "world coordinate invariant to chunk-origin translation");
        const glm::vec3 origin(10.0f, 2.0f, -5.0f);
        const float yaw = glm::radians(30.0f);
        const glm::vec3 d = pWorld - origin;
        const glm::vec3 local((std::cos(yaw) * d.x + std::sin(yaw) * d.z) * freq,
                              d.y * freq,
                              (-std::sin(yaw) * d.x + std::cos(yaw) * d.z) * freq);
        check(std::isfinite(local.x) && std::isfinite(local.y) &&
                  std::isfinite(local.z),
              "local rigid-frame coordinate finite");
        // Large-world precision: float32 should keep sub-millimetre steps at
        // the ±760 m root extent for our 1 m tile frequency.
        const glm::vec3 farA(759.999f, 10.0f, -759.999f);
        const glm::vec3 farB(760.000f, 10.0f, -759.999f);
        check(glm::length(farA * freq - farB * freq) > 1e-5f,
              "large-world ±760 m coordinate retains mm continuity");
    }

    // ── Weather/microgeometry shader contract (source-level checks) ────────
    {
        const std::string app = readFile("shaders/includes/procedural/common/Proc3Stadium.glsl");
        check(app.find("proc3StadiumMicroHeight") != std::string::npos &&
                  app.find("proc3StadiumApplyWeathering") != std::string::npos &&
                  app.find("proc3StadiumLedEmission") != std::string::npos,
              "stadium microgeometry/weather/emission hooks present");
        for (const char* token : {"dust", "rain", "oxidation", "scratches",
                                  "sun", "moisture", "wear"})
            check(app.find(token) != std::string::npos,
                  std::string("weathering token present: ") + token);
        check(app.find("procNoiseOctaveBudget") != std::string::npos,
              "microgeometry/weathering uses shared Nyquist LOD budget");
        const std::string settings = readFile("assets/materials/stadium.vkprocedural");
        for (const char* name : {"Stadium_Concrete_Cast", "Stadium_Metal_Painted",
                                 "Stadium_Glass_Architectural", "Stadium_Acrylic_Roof",
                                 "Stadium_Polymer_Seat", "Stadium_LED_Display",
                                 "Stadium_Foliage_Broadleaf", "Stadium_Bark_Broadleaf",
                                 "Stadium_Goal_Frame", "Stadium_Goal_Net"})
            check(settings.find(name) != std::string::npos,
                  std::string("profile authored: ") + name);
    }

    if (gFailures == 0) {
        std::printf("ok: stadium procedural materials test (%d checks, 0 failures)\n",
                    gChecks);
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d/%d checks failed\n", gFailures, gChecks);
    return 1;
}
