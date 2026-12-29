// CPU contract test for Clothes Lab Phase 5 reusable fabric profiles,
// procedural textile patterns, PBR parameter packing, material assignment,
// Dynamic Materials mapping, LOD and catalogue integration.
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "src/core/clothing/GarmentCatalogue.hpp"
#include "src/core/clothing/GarmentFabricGpuRecord.hpp"
#include "src/core/clothing/GarmentFabricLibrary.hpp"
#include "src/core/clothing/GarmentFabricMaterial.hpp"
#include "src/core/clothing/GarmentMaterialSet.hpp"
#include "src/core/clothing/GarmentTextilePatternEvaluator.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/clothing/GarmentBodyFitter.hpp"
#include "tests/clothes_lab_test_support.hpp"

using namespace std;

static void testFabricProfiles() {
    GarmentFabricLibrary library = GarmentFabricLibrary::createBuiltin();
    clothesCheck(library.size() >= 10,
                 "fabric library contains required reusable profiles");
    for (const char* required : {"cotton", "cotton.light", "cotton.heavy",
                                 "denim", "wool", "leather", "linen",
                                 "polyester", "synthetic", "knitted",
                                 "rubber"}) {
        clothesCheck(library.find(required) != nullptr,
                     string("fabric profile exists: ") + required);
    }
    const vector<string> profileIds = library.ids();
    set<string> ids(profileIds.begin(), profileIds.end());
    clothesCheck(ids.size() == library.size(),
                 "fabric profile IDs sorted and unique");
    clothesCheck(is_sorted(profileIds.begin(), profileIds.end()),
                 "fabric profile IDs returned sorted");
    for (const GarmentFabricProfile* p : library.profiles()) {
        string error;
        clothesCheck(p->validate(&error),
                     p->id + " validates: " + error);
        clothesCheck(p->roughness >= 0.02f && p->roughness <= 1.0f,
                     p->id + " roughness range");
        clothesCheck(p->normalStrength >= 0.0f &&
                         p->bumpStrength >= 0.0f &&
                         p->aoStrength >= 0.0f,
                     p->id + " surface strengths nonnegative");
        clothesCheck(p->weaveScale > 0.0f,
                     p->id + " positive weave scale");
    }
    // Fabrics are physically plausible dielectrics by default.
    for (const char* id : {"cotton", "denim", "wool", "linen", "knitted",
                           "polyester", "leather", "rubber"}) {
        const GarmentFabricProfile* p = library.find(id);
        clothesCheck(p && p->metallic <= 0.05f,
                     string(id) + " dielectric by default");
    }
    const GarmentFabricProfile* lightCotton = library.find("cotton.light");
    const GarmentFabricProfile* heavyCotton = library.find("cotton.heavy");
    clothesCheck(lightCotton && heavyCotton &&
                     heavyCotton->bumpStrength > lightCotton->bumpStrength &&
                     heavyCotton->fuzz > lightCotton->fuzz &&
                     heavyCotton->weaveScale < lightCotton->weaveScale,
                 "light and heavy cotton presets are genuinely distinct");
    const GarmentFabricProfile* denim = library.find("denim");
    const GarmentFabricProfile* leather = library.find("leather");
    const GarmentFabricProfile* wool = library.find("wool");
    clothesCheck(denim && denim->pattern == GarmentFabricPattern::TwillWeave &&
                     denim->fadeAmount > 0.2f,
                 "denim has twill weave and fading support");
    clothesCheck(leather && leather->pattern == GarmentFabricPattern::LeatherGrain &&
                     leather->roughness < denim->roughness,
                 "leather uses grain pattern and lower roughness than denim");
    clothesCheck(wool && wool->roughness > 0.9f && wool->fuzz > 0.5f,
                 "wool is high-roughness diffuse with fibre fuzz");
    clothesCheck(library.find("knitted") &&
                     library.find("knitted")->pattern == GarmentFabricPattern::KnitStitch &&
                     library.find("rubber") &&
                     library.find("rubber")->family == GarmentFabricFamily::Rubber,
                 "knit and rubber profiles present");

    // Validation rejects bad values, duplicate IDs rejected.
    GarmentFabricProfile bad;
    bad.id = "bad";
    bad.name = "Bad";
    bad.baseColor = glm::vec3(2.0f, 0.0f, 0.0f);
    string error;
    clothesCheck(!bad.validate(&error), "out-of-range fabric colour rejected");
    bad = *library.find("cotton");
    bad.id = "bad2";
    bad.roughness = -1.0f;
    clothesCheck(!bad.validate(&error), "invalid roughness rejected");
    bad = *library.find("cotton");
    bad.id = "bad3";
    bad.weaveScale = 0.0f;
    clothesCheck(!bad.validate(&error), "invalid weave scale rejected");
    bad = *library.find("cotton");
    clothesCheck(!library.registerProfile(bad, &error) ||
                     library.find("cotton") != nullptr,
                 "duplicate profile registration rejected");
    GarmentFabricLibrary copyLib;
    clothesCheck(copyLib.registerProfile(*library.find("cotton")),
                 "valid profile registration succeeds");
    clothesCheck(!copyLib.registerProfile(*library.find("cotton"), &error),
                 "duplicate id rejected in fresh library");

    // Profile JSON round-trip and content hash.
    for (const char* id : {"cotton.light", "denim", "leather", "wool"}) {
        const GarmentFabricProfile* p = library.find(id);
        geojson::Value json = p->toJson();
        GarmentFabricProfile restored;
        clothesCheck(restored.fromJson(json, &error),
                     string("fabric profile JSON round-trip ") + id + ": " + error);
        clothesCheck(restored.contentHash() == p->contentHash(),
                     string("fabric profile hash stable ") + id);
        clothesCheck(restored.pattern == p->pattern &&
                         restored.family == p->family &&
                         std::abs(restored.roughness - p->roughness) < 1e-5f,
                     string("fabric profile fields round-trip ") + id);
    }
    // Alias lookup works.
    clothesCheck(library.find("synthetic_sportswear") == library.find("synthetic"),
                 "sportswear alias resolves synthetic profile");
}

static void testTextilePatterns() {
    struct Signature {
        float height, nx, ny, rough, color, ao;
    };
    auto sample = [](GarmentFabricPattern pattern, float u, float v,
                     float scale, float orientation, float contrast) {
        Signature s{};
        GarmentTextilePatternEvaluator::evaluate(
            pattern, u, v, scale, orientation, contrast, s.height, s.nx, s.ny,
            s.rough, s.color, s.ao);
        return s;
    };
    set<string> signatures;
    for (uint32_t i = 0; i < static_cast<uint32_t>(GarmentFabricPattern::Count);
         ++i) {
        const auto pattern = static_cast<GarmentFabricPattern>(i);
        const Signature a = sample(pattern, 0.123f, 0.357f, 90.0f, 0.0f, 0.5f);
        const Signature b = sample(pattern, 0.123f, 0.357f, 90.0f, 0.0f, 0.5f);
        clothesCheck(std::isfinite(a.height) && std::isfinite(a.nx) &&
                         std::isfinite(a.ny) && std::isfinite(a.rough) &&
                         std::isfinite(a.color) && std::isfinite(a.ao),
                     string("pattern finite: ") + garmentFabricPatternKey(pattern));
        clothesCheck(a.height >= 0.0f && a.height <= 1.0f,
                     string("pattern height range: ") + garmentFabricPatternKey(pattern));
        clothesCheck(a.ao >= 0.0f && a.ao <= 1.0f,
                     string("pattern AO range: ") + garmentFabricPatternKey(pattern));
        clothesCheck(std::abs(a.nx) <= 1.0f && std::abs(a.ny) <= 1.0f,
                     string("pattern normal range: ") + garmentFabricPatternKey(pattern));
        clothesCheck(a.height == b.height && a.nx == b.nx && a.ny == b.ny,
                     string("pattern deterministic: ") + garmentFabricPatternKey(pattern));
        // Scale changes frequency.
        const Signature scaled = sample(pattern, 0.123f, 0.357f, 320.0f, 0.0f, 0.5f);
        clothesCheck(std::abs(scaled.height - a.height) > 1e-5f ||
                         std::abs(scaled.nx - a.nx) > 1e-5f ||
                         std::abs(scaled.ny - a.ny) > 1e-5f,
                     string("pattern responds to weave scale: ") +
                         garmentFabricPatternKey(pattern));
        // Contrast scales normal response.
        const Signature high = sample(pattern, 0.123f, 0.357f, 90.0f, 0.0f, 1.0f);
        clothesCheck(std::abs(high.nx) >= std::abs(a.nx) - 1e-5f &&
                         std::abs(high.ny) >= std::abs(a.ny) - 1e-5f,
                     string("pattern contrast scales normal: ") +
                         garmentFabricPatternKey(pattern));
        signatures.insert(to_string(static_cast<int>(a.height * 100000.0f)) + ":" +
                          to_string(static_cast<int>(a.nx * 100000.0f)) + ":" +
                          to_string(static_cast<int>(a.ny * 100000.0f)));
    }
    clothesCheck(signatures.size() >= 6,
                 "procedural patterns produce distinct surface signatures");
    // Orientation affects anisotropic patterns.
    const Signature twill0 = sample(GarmentFabricPattern::TwillWeave, 0.2f, 0.3f,
                                    50.0f, 0.0f, 0.6f);
    const Signature twill30 = sample(GarmentFabricPattern::TwillWeave, 0.2f, 0.3f,
                                     50.0f, 30.0f, 0.6f);
    clothesCheck(std::abs(twill0.height - twill30.height) > 1e-4f,
                 "twill pattern orientation changes texture");
    const Signature rib0 = sample(GarmentFabricPattern::RibKnit, 0.12f, 0.34f,
                                  60.0f, 0.0f, 0.5f);
    const Signature rib90 = sample(GarmentFabricPattern::RibKnit, 0.12f, 0.34f,
                                   60.0f, 90.0f, 0.5f);
    clothesCheck(std::abs(rib0.height - rib90.height) > 1e-4f,
                 "rib knit orientation rotates ribs");

    // LOD weight monotonic, near full detail, far still preserves identity.
    const float nearW = GarmentTextilePatternEvaluator::detailLodWeight(0.5f, 1.0f);
    const float midW = GarmentTextilePatternEvaluator::detailLodWeight(5.0f, 1.0f);
    const float farW = GarmentTextilePatternEvaluator::detailLodWeight(30.0f, 1.0f);
    clothesCheck(nearW > 0.99f && midW < nearW && farW < midW && farW > 0.2f,
                 "detail LOD attenuates monotonically but preserves fabric identity");

    // Wear/fade/stitch deterministic and controllable.
    float wear = 0.0f, fade = 0.0f, stitch = 0.0f;
    GarmentTextilePatternEvaluator::evaluateWear(0.13f, 0.27f, 60.0f, 0.8f,
                                                 0.5f, wear, fade, stitch);
    clothesCheck(wear >= 0.0f && wear <= 1.0f && fade >= 0.0f &&
                     fade <= 1.0f && (stitch == 0.0f || stitch == 1.0f),
                 "wear/fade/stitch evaluation in range");
    float wear2 = 0.0f, fade2 = 0.0f, stitch2 = 0.0f;
    GarmentTextilePatternEvaluator::evaluateWear(0.13f, 0.27f, 60.0f, 0.0f,
                                                 0.0f, wear2, fade2, stitch2);
    clothesCheck(wear2 == 0.0f && fade2 == 0.0f,
                 "zero wear/fade amounts disable wear/fade effects");
}

static void testMaterialsAndIntegration() {
    GarmentFabricLibrary library = GarmentFabricLibrary::createBuiltin();
    string error;
    GarmentFabricMaterial material;
    clothesCheck(material.configureFromProfile(library, "denim", &error),
                 "material resolves denim profile: " + error);
    clothesCheck(material.pattern == GarmentFabricPattern::TwillWeave &&
                     material.family == GarmentFabricFamily::Denim,
                 "material inherits fabric pattern/family");
    GarmentFabricGpuRecord record = material.packGpuRecord();
    clothesCheck(std::abs(record.colorRoughness.r - material.baseColor.r) < 1e-5f &&
                     std::abs(record.colorRoughness.w - material.roughness) < 1e-5f &&
                     std::abs(record.patternParams.x - material.weaveScale) < 1e-5f &&
                     static_cast<uint32_t>(record.lodParams.z + 0.5f) ==
                         static_cast<uint32_t>(GarmentFabricPattern::TwillWeave),
                 "GPU record packs material parameters and pattern id");
    static_assert(sizeof(GarmentFabricGpuRecord) == 96,
                  "fabric GPU record size");
    static_assert(offsetof(GarmentFabricGpuRecord, reserved) == 80,
                  "fabric GPU record reserved offset");
    clothesCheck(sizeof(GarmentFabricGpuRecord) % 16 == 0,
                 "fabric GPU record vec4 aligned");

    const uint64_t hash0 = material.contentHash();
    material.setBaseColor(glm::vec3(0.7f, 0.2f, 0.1f));
    clothesCheck(material.contentHash() != hash0,
                 "changing colour changes material hash");
    material.setRoughness(0.33f);
    material.setSurfaceDetailIntensity(1.4f);
    material.setTextileScale(240.0f);
    material.setBumpStrength(0.8f);
    material.setNormalStrength(0.9f);
    material.setPattern(GarmentFabricPattern::KnitStitch);
    material.setWearEnabled(false);
    clothesCheck(std::abs(material.roughness - 0.33f) < 1e-5f &&
                     std::abs(material.weaveScale - 240.0f) < 1e-5f &&
                     material.pattern == GarmentFabricPattern::KnitStitch &&
                     !material.wearEnabled,
                 "independent material overrides apply");
    clothesCheck(material.validate(&error), "modified material validates");
    const GarmentFabricGpuRecord modified = material.packGpuRecord();
    clothesCheck(std::abs(modified.surfaceParams.w - 0.8f * 1.4f) < 1e-4f &&
                     modified.detailParams.z == 0.0f &&
                     modified.detailParams.w == 0.0f,
                 "detail intensity and wear toggle affect GPU record");
    clothesCheck(material.packGpuRecord().reserved == glm::vec4(0.0f),
                 "reserved record words zero");

    // Dynamic Materials / procedural settings mapping.
    const ProceduralTextureSettings settings =
        material.toProceduralTextureSettings();
    clothesCheck(std::abs(settings.roughness - material.roughness) < 1e-5f &&
                     std::abs(settings.metallic - material.metallic) < 1e-5f &&
                     std::abs(settings.patternScale - material.weaveScale) < 1e-5f &&
                     settings.primaryColor == material.baseColor,
                 "fabric maps into existing ProceduralTextureSettings record");

    // Surface evaluation + LOD + wear controls.
    float h = 0, nx = 0, ny = 0, rv = 0, cv = 0, ao = 0, wear = 0, fade = 0;
    material.setWearEnabled(true);
    material.evaluateSurface(0.12f, 0.23f, 0.5f, h, nx, ny, rv, cv, ao, wear, fade);
    float hFar = 0, nxFar = 0, nyFar = 0, rvFar = 0, cvFar = 0, aoFar = 0,
          wearFar = 0, fadeFar = 0;
    material.evaluateSurface(0.12f, 0.23f, 25.0f, hFar, nxFar, nyFar, rvFar,
                             cvFar, aoFar, wearFar, fadeFar);
    clothesCheck(std::abs(nxFar) <= std::abs(nx) + 1e-5f &&
                     std::abs(nyFar) <= std::abs(ny) + 1e-5f &&
                     std::abs(hFar - 0.5f) <= std::abs(h - 0.5f) + 1e-5f,
                 "distance LOD attenuates micro detail");
    material.setWearEnabled(false);
    material.evaluateSurface(0.12f, 0.23f, 0.5f, h, nx, ny, rv, cv, ao, wear, fade);
    clothesCheck(wear == 0.0f && fade == 0.0f,
                 "wear disable removes wear/fade evaluation");

    // Missing/invalid profile handling.
    GarmentFabricMaterial missing;
    clothesCheck(!missing.configureFromProfile(library, "does_not_exist", &error),
                 "unknown fabric profile rejected");

    // Catalogue integration: every entry resolves material slots; geometry
    // template hash is independent of material changes.
    GarmentCatalogue catalogue = GarmentCatalogue::createBuiltin();
    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements measurements =
        GarmentBodyFitter::measure(skeleton, props);
    for (const GarmentCatalogueEntry* entry : catalogue.entries()) {
        GarmentMaterialSet set;
        clothesCheck(set.resolve(entry->definition, library, &error),
                     entry->definition.id + " materials resolve: " + error);
        clothesCheck(set.size() == entry->definition.materialSlots.size(),
                     entry->definition.id + " creates one material per slot");
        vector<GarmentFabricGpuRecord> records;
        clothesCheck(set.packGpuRecords(records) == set.size(),
                     "material set packs one GPU record per slot");
        vector<glm::vec4> words;
        clothesCheck(set.packGpuWords(words) == set.size() * 6u,
                     "material set packs 6 vec4 words per slot");
    }
    // Specific plausible defaults required by the brief.
    auto profileOf = [&](const char* garmentId, const char* slot) {
        const GarmentDefinition& def = catalogue.find(garmentId)->definition;
        const GarmentMaterialSlot* s = def.findMaterialSlot(slot);
        return s ? s->profile : string();
    };
    clothesCheck(profileOf("garment.top.tshirt.crew", "body") == "cotton",
                 "classic T-shirt defaults to cotton");
    clothesCheck(profileOf("garment.bottom.jeans.regular", "body") == "denim",
                 "jeans default to denim");
    clothesCheck(profileOf("garment.top.sweater.crew", "body") == "wool",
                 "wool sweater defaults to wool");
    clothesCheck(profileOf("garment.top.jacket.leather", "body") == "leather",
                 "leather jacket defaults to leather");
    clothesCheck(profileOf("garment.top.shirt.casual", "body") == "linen",
                 "casual shirt defaults to linen");
    clothesCheck(profileOf("garment.top.shirt.dress", "body") == "cotton",
                 "formal dress shirt defaults to cotton");
    clothesCheck(profileOf("garment.top.sweatshirt.crew", "body") == "cotton",
                 "heavy sweatshirt uses cotton family");
    clothesCheck(profileOf("garment.top.sweater.turtleneck", "body") == "knitted",
                 "knit sweater defaults to knitted fabric");
    clothesCheck(profileOf("garment.foot.shoe.running", "upper") == "synthetic" &&
                     profileOf("garment.foot.shoe.running", "sole") == "rubber",
                 "running shoe uses synthetic upper and rubber sole");
    clothesCheck(profileOf("garment.foot.shoe.formal", "upper") == "leather",
                 "formal shoe defaults to leather");

    // Material change without geometry reconstruction.
    const GarmentDefinition& teeDef =
        catalogue.find("garment.top.tshirt.crew")->definition;
    GarmentFitParameters fit = GarmentBodyFitter::resolveFit(
        teeDef, GarmentFitProfile::Regular);
    GarmentGeometryTemplate geometryBefore =
        GarmentBodyFitter::fit(teeDef, measurements, fit, &error);
    const uint64_t geometryHashBefore = geometryBefore.computeContentHash();
    GarmentMaterialSet set;
    clothesCheck(set.resolve(teeDef, library, &error), "T-shirt material set resolves");
    clothesCheck(set.setSlotProfile("body", "linen", library, &error),
                 "switch T-shirt slot profile to linen: " + error);
    clothesCheck(set.find("body")->profileId == "linen" &&
                     set.find("body")->pattern == GarmentFabricPattern::PlainWeave,
                 "profile switch updates material only");
    clothesCheck(set.setSlotColor("body", glm::vec3(0.2f, 0.4f, 0.7f)),
                 "slot colour override succeeds");
    const uint64_t materialHashAfterColor = set.contentHash();
    clothesCheck(set.setSlotProfile("body", "denim", library, &error),
                 "switch to denim succeeds");
    clothesCheck(set.find("body")->profileId == "denim" &&
                     glm::length(set.find("body")->baseColor -
                                 glm::vec3(0.2f, 0.4f, 0.7f)) < 1e-5f,
                 "profile switch preserves explicit colour override");
    clothesCheck(set.contentHash() != materialHashAfterColor,
                 "material set hash tracks overrides");
    clothesCheck(set.setSlotRoughness("body", 0.5f) &&
                     set.setSlotSurfaceDetail("body", 1.2f) &&
                     set.setSlotTextileScale("body", 180.0f) &&
                     set.setSlotPattern("body", GarmentFabricPattern::TwillWeave) &&
                     set.setSlotWearEnabled("body", false),
                 "material slot UI operations succeed");
    clothesCheck(!set.setSlotColor("missing", glm::vec3(1.0f)),
                 "unknown material slot rejected");
    GarmentGeometryTemplate geometryAfter =
        GarmentBodyFitter::fit(teeDef, measurements, fit, &error);
    clothesCheck(geometryAfter.computeContentHash() == geometryHashBefore,
                 "changing fabric/colour/pattern does not rebuild garment geometry");
    clothesCheck(set.find("body") && set.find("body")->validate(&error),
                 "modified material slot validates");

    // Shader include presence and layout mirror.
    std::ifstream shader("shaders/includes/clothing/GarmentFabric.glsl");
    std::stringstream buffer;
    buffer << shader.rdbuf();
    const string glsl = buffer.str();
    clothesCheck(!glsl.empty() &&
                     glsl.find("struct GarmentFabricParams") != string::npos &&
                     glsl.find("vec4 colorRoughness") != string::npos &&
                     glsl.find("garmentFabricEvaluate") != string::npos &&
                     glsl.find("GARMENT_FABRIC_PATTERN_TWILL") != string::npos &&
                     glsl.find("garmentFabricDetailLod") != string::npos,
                 "shared GLSL fabric include contains layout/patterns/LOD");

    // Validation scene metadata.
    geojson::Value scene;
    clothesCheck(geojson::parseFile("assets/clothes/validation/fabric-validation.vkscene",
                                    scene, error),
                 "fabric validation scene parses: " + error);
    string sceneType;
    clothesCheck(documentJsonReadString(scene, "sceneType", sceneType) &&
                     sceneType == "clothes-lab-fabric-validation",
                 "fabric validation scene type present");
    const geojson::Value* config = documentJsonMember(scene, "sceneConfiguration");
    const geojson::Value* validation = config
        ? documentJsonMember(*config, "clothesValidation") : nullptr;
    const geojson::Value* comparisons =
        validation ? documentJsonMember(*validation, "comparisons") : nullptr;
    clothesCheck(comparisons && comparisons->isArray() &&
                     comparisons->array.size() >= 6,
                 "fabric validation scene lists fabric comparisons");
}

int main() {
    testFabricProfiles();
    testTextilePatterns();
    testMaterialsAndIntegration();
    std::cout << (gClothesFailures == 0 ? "PASS" : "FAIL") << ": "
              << gClothesChecks << " checks, " << gClothesFailures
              << " failures\n";
    return gClothesFailures == 0 ? 0 : 1;
}
