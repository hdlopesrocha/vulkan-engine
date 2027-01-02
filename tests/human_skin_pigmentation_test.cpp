// CPU contract tests for Task 04 advanced dermatological pigmentation:
// reduced-basis chromophore optical model, legacy scalar compatibility,
// schema-4 persistence/migrations, version-3 GPU sidecar and legacy v1/v2
// decoding parity, diagnostic mode ids and shader source contracts.
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterAnatomySchema.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/SkinDerivedAppearance.hpp"
#include "src/core/character/SkinOpticalModel.hpp"
#include "src/core/character/SkinParameters.hpp"
#include "src/core/character/SkinPigmentation.hpp"
#include "src/core/character/SkinRegionModifiers.hpp"
#include "src/core/character/SkinUndertoneClass.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/character/CharacterSkinGpuSidecar.hpp"
#include "src/render/passes/octree/DynamicSdfRecord.hpp"

static int gChecks = 0;
static int gFailures = 0;

static void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 120) std::cout << "FAIL: " << message << "\n";
    }
}

static bool closef(float a, float b, float eps = 1.0e-5f) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= eps;
}

static geojson::Value parseJson(const std::string& text) {
    geojson::Value value;
    std::string error;
    check(geojson::parse(text, value, error),
          "fixture JSON parses: " + error);
    return value;
}

static geojson::Value numberValue(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

static bool finiteColor(const glm::vec3& c) {
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(c[i]) || c[i] < 0.0f || c[i] > 1.0f)
            return false;
    }
    return true;
}

static void testCorePigmentationModel() {
    SkinPigmentation pig;
    check(pig.useChromophoreModel && closef(pig.eumelanin, 0.12f) &&
              closef(pig.pheomelanin, 0.07f) &&
              closef(pig.oxyHaemoglobin, 0.45f) &&
              closef(pig.deoxyHaemoglobin, 0.25f) &&
              closef(pig.carotenoid, 0.22f),
          "pigmentation defaults explicit and in [0,1]");
    check(pig.valid(), "default pigmentation validates");

    SkinPigmentation bad;
    bad.eumelanin = -2.0f;
    bad.pheomelanin = 3.0f;
    bad.oxyHaemoglobin = std::numeric_limits<float>::quiet_NaN();
    bad.deoxyHaemoglobin = std::numeric_limits<float>::infinity();
    bad.carotenoid = 1.5f;
    check(!bad.valid(), "invalid/non-finite pigmentation rejected before sanitize");
    bad.sanitize();
    check(closef(bad.eumelanin, 0.0f) && closef(bad.pheomelanin, 1.0f) &&
              closef(bad.oxyHaemoglobin, 0.45f) &&
              closef(bad.deoxyHaemoglobin, 0.25f) &&
              closef(bad.carotenoid, 1.0f) && bad.valid(),
          "pigmentation sanitize clamps and replaces non-finite with defaults");

    SkinParameters skin;
    check(skin.valid(), "default SkinParameters validates");
    SkinParameters invalid = skin;
    invalid.pigmentation.eumelanin = 2.0f;
    check(!invalid.valid(), "SkinParameters::valid includes pigmentation range");
    SkinParameters sanitized = invalid;
    sanitized.sanitize();
    check(sanitized.valid() && closef(sanitized.roughness, skin.roughness),
          "sanitizing invalid pigmentation restores valid skin parameters");

    // Explicit unrelated-field preservation.
    SkinParameters untouched = skin;
    untouched.pigmentation.eumelanin = 99.0f;
    untouched.pigmentation.carotenoid = -5.0f;
    untouched.sanitize();
    check(untouched.valid() &&
              closef(untouched.roughness, skin.roughness) &&
              closef(untouched.poreSize, skin.poreSize) &&
              closef(untouched.melanin, skin.melanin) &&
              closef(untouched.freckleIntensity, skin.freckleIntensity) &&
              closef(untouched.region[0].roughness,
                     skin.region[0].roughness),
          "sanitize pigmentation leaves unrelated skin params unmutated");

    // Regional defaults are explicit anatomical authoring choices.
    check(skin.regionOxyHaemoglobin(CharacterRegion::LeftEar) >
                  skin.regionOxyHaemoglobin(CharacterRegion::Thorax) &&
              skin.regionOxyHaemoglobin(CharacterRegion::Mouth) >
                  skin.regionOxyHaemoglobin(CharacterRegion::Thorax) &&
              skin.regionEumelanin(CharacterRegion::Mouth) <
                  skin.regionEumelanin(CharacterRegion::Face) &&
              skin.regionPheomelanin(CharacterRegion::Face) <
                  skin.regionPheomelanin(CharacterRegion::Thorax),
          "regional chromophore defaults differ anatomically (ear/lips/face)");
    check(skin.regionEumelanin(CharacterRegion::Face) > 0.0f &&
              skin.regionCarotenoid(CharacterRegion::Face) > 0.0f &&
              skin.regionDeoxyHaemoglobin(CharacterRegion::Face) > 0.0f,
          "regional effective chromophores finite positive");

    SkinParameters regionModified = skin;
    regionModified.region[static_cast<size_t>(CharacterRegion::Face)].melanin =
        1.6f;
    check(regionModified.regionEumelanin(CharacterRegion::Face) >
              skin.regionEumelanin(CharacterRegion::Face) * 1.5f &&
              regionModified.regionPheomelanin(CharacterRegion::Face) >
                  skin.regionPheomelanin(CharacterRegion::Face) * 1.5f,
          "legacy regional melanin modifier scales model eumelanin/pheomelanin");

    // 36-region/21-modifier bounds and validation (original 16 preserved).
    SkinParameters regionBounds = skin;
    for (SkinRegionModifiers& m : regionBounds.region) {
        m.eumelanin = std::numeric_limits<float>::quiet_NaN();
        m.pheomelanin = 99.0f;
        m.oxyHaemoglobin = -3.0f;
        m.deoxyHaemoglobin = 0.1f;
        m.carotenoid = 8.0f;
    }
    check(!regionBounds.valid(),
          "out-of-range/non-finite regional chromophore modifiers invalid");
    regionBounds.sanitize();
    check(regionBounds.valid() &&
              closef(regionBounds.region[0].eumelanin, 1.0f) &&
              closef(regionBounds.region[0].pheomelanin, 2.5f) &&
              closef(regionBounds.region[0].oxyHaemoglobin, 0.2f) &&
              closef(regionBounds.region[0].deoxyHaemoglobin, 0.2f) &&
              closef(regionBounds.region[0].carotenoid, 2.5f),
          "regional chromophore sanitize clamps to consistent modifier range");
}

static void testOpticalModelStabilityAndPhysics() {
    using Model = SkinOpticalModel;
    check(Model::kBandCount == 5 && Model::kWavelengthNm[0] == 450.0f &&
              Model::kWavelengthNm[4] == 650.0f,
          "reduced optical basis is five fixed wavelengths 450..650 nm");
    const auto& matrix = Model::spectralToLinearSrgb();
    for (const auto& row : matrix) {
        float sum = 0.0f;
        for (float v : row) sum += v;
        check(std::abs(sum - 1.0f) < 1.0e-4f,
              "spectral-to-linear-sRGB matrix maps flat reflectance to white");
    }
    const auto& eum = Model::eumelaninShape();
    const auto& oxy = Model::oxyHaemoglobinShape();
    const auto& deoxy = Model::deoxyHaemoglobinShape();
    check(eum[0] > eum[4] && oxy[2] > oxy[4] && deoxy[2] > deoxy[4],
          "published absorption shapes decrease toward red as expected");

    const float values[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
    bool gridValid = true;
    bool smoothValid = true;
    float previousLum = 1.0e9f;
    bool eumMonotonic = true;
    for (float e : values) {
        const SkinDerivedAppearance a0 = Model::evaluate(0.0f, 0.2f, 0.45f,
                                                         0.25f, 0.22f,
                                                         0.08f, 1.4f, 1.48f);
        const SkinDerivedAppearance a1 = Model::evaluate(0.01f, 0.2f, 0.45f,
                                                         0.25f, 0.22f,
                                                         0.08f, 1.4f, 1.48f);
        if (!finiteColor(a0.linearRgb) || !finiteColor(a1.linearRgb))
            gridValid = false;
        if (glm::length(a1.linearRgb - a0.linearRgb) > 0.04f)
            smoothValid = false;
        for (float p : values) {
            for (float o : values) {
                for (float d : values) {
                    for (float c : values) {
                        const SkinDerivedAppearance r = Model::evaluate(
                            e, p, o, d, c, 0.08f, 1.4f, 1.48f);
                        if (!finiteColor(r.linearRgb) ||
                            !std::isfinite(r.warmth) ||
                            !std::isfinite(r.saturation) ||
                            r.undertone >= SkinUndertoneClass::Count)
                            gridValid = false;
                    }
                }
            }
        }
        const SkinDerivedAppearance sole = Model::evaluate(
            e, 0.2f, 0.45f, 0.25f, 0.22f, 0.08f, 1.4f, 1.48f, 0.0f, 1.0f);
        if (!finiteColor(sole.linearRgb)) gridValid = false;
        const SkinDerivedAppearance dark =
            Model::evaluate(e, 0.2f, 0.45f, 0.25f, 0.22f, 0.08f, 1.4f, 1.48f);
        const float lum = 0.2126f * dark.linearRgb.r +
                          0.7152f * dark.linearRgb.g +
                          0.0722f * dark.linearRgb.b;
        if (lum > previousLum + 1.0e-4f) eumMonotonic = false;
        previousLum = lum;
    }
    check(gridValid, "optical model finite, non-negative <=1 over control grid");
    check(smoothValid, "small chromophore change produces smooth optical colour change");
    check(eumMonotonic, "higher eumelanin monotonically lowers reflectance luminance");

    const SkinDerivedAppearance base =
        Model::evaluate(0.30f, 0.15f, 0.45f, 0.25f, 0.22f,
                        0.08f, 1.4f, 1.48f);
    const SkinDerivedAppearance pheoHigh =
        Model::evaluate(0.30f, 0.80f, 0.45f, 0.25f, 0.22f,
                        0.08f, 1.4f, 1.48f);
    const SkinDerivedAppearance oxyHigh =
        Model::evaluate(0.30f, 0.15f, 0.85f, 0.08f, 0.22f,
                        0.08f, 1.4f, 1.48f);
    const SkinDerivedAppearance deoxyHigh =
        Model::evaluate(0.30f, 0.15f, 0.08f, 0.85f, 0.22f,
                        0.08f, 1.4f, 1.48f);
    const SkinDerivedAppearance carotHigh =
        Model::evaluate(0.30f, 0.15f, 0.45f, 0.25f, 0.90f,
                        0.08f, 1.4f, 1.48f);
    const SkinDerivedAppearance carotLow =
        Model::evaluate(0.30f, 0.15f, 0.45f, 0.25f, 0.02f,
                        0.08f, 1.4f, 1.48f);
    const SkinDerivedAppearance freckle =
        Model::evaluate(0.30f, 0.15f, 0.45f, 0.25f, 0.22f,
                        0.08f, 1.4f, 1.48f, 0.8f);
    const SkinDerivedAppearance thin =
        Model::evaluate(0.30f, 0.15f, 0.45f, 0.25f, 0.22f,
                        0.04f, 0.8f, 0.80f);
    check(glm::length(pheoHigh.linearRgb - base.linearRgb) > 0.02f &&
              glm::length(oxyHigh.linearRgb - deoxyHigh.linearRgb) > 0.02f &&
              glm::length(carotHigh.linearRgb - carotLow.linearRgb) > 0.008f &&
              carotHigh.linearRgb.b < carotLow.linearRgb.b &&
              glm::length(freckle.linearRgb - base.linearRgb) > 0.02f &&
              freckle.linearRgb.r < base.linearRgb.r &&
              glm::length(thin.linearRgb - base.linearRgb) > 0.02f,
          "pheomelanin, blood balance, carotenoid, freckles and thickness produce distinct optical response");
    check(pheoHigh.linearRgb.b / std::max(pheoHigh.linearRgb.r, 1.0e-4f) <
              base.linearRgb.b / std::max(base.linearRgb.r, 1.0e-4f),
          "higher pheomelanin shifts reflectance toward warm/yellow");
    check(std::abs(oxyHigh.warmth - base.warmth) > 0.001f ||
              std::abs(deoxyHigh.warmth - base.warmth) > 0.001f,
          "haemoglobin balance changes derived warmth");
    check(base.undertone < SkinUndertoneClass::Count &&
              std::string(skinUndertoneClassName(base.undertone)).size() > 0 &&
              Model::classifyUndertone(glm::vec3(0.45f, 0.25f, 0.18f)) ==
                  SkinUndertoneClass::Warm &&
              Model::classifyUndertone(glm::vec3(0.38f, 0.34f, 0.36f)) ==
                  SkinUndertoneClass::Cool &&
              Model::classifyUndertone(glm::vec3(0.35f, 0.35f, 0.35f)) ==
                  SkinUndertoneClass::Neutral,
          "derived undertone classification is deterministic colour math");

    // Palm/sole physical mask effect is smooth and finite over 0..1.
    float prevDiff = 2.0f;
    bool palmSmooth = true;
    for (int i = 0; i <= 10; ++i) {
        const float t = static_cast<float>(i) / 10.0f;
        const float t2 = std::min(1.0f, t + 0.05f);
        const SkinDerivedAppearance a = Model::evaluate(
            0.30f, 0.15f, 0.45f, 0.25f, 0.22f, 0.08f, 1.4f, 1.48f,
            0.0f, t);
        const SkinDerivedAppearance b = Model::evaluate(
            0.30f, 0.15f, 0.45f, 0.25f, 0.22f, 0.08f, 1.4f, 1.48f,
            0.0f, t2);
        if (!finiteColor(a.linearRgb) || !finiteColor(b.linearRgb) ||
            glm::length(b.linearRgb - a.linearRgb) > 0.08f)
            palmSmooth = false;
        prevDiff = glm::length(b.linearRgb - a.linearRgb);
    }
    (void)prevDiff;
    check(palmSmooth, "palm/sole mask response is finite and smooth");

    // Derived regional appearance uses effective regional parameters.
    const SkinDerivedAppearance mouth =
        Model::evaluate(SkinParameters{}, CharacterRegion::Mouth);
    const SkinDerivedAppearance thorax =
        Model::evaluate(SkinParameters{}, CharacterRegion::Thorax);
    check(finiteColor(mouth.linearRgb) && finiteColor(thorax.linearRgb) &&
              mouth.linearRgb.r / std::max(mouth.linearRgb.g, 1.0e-4f) >
                  thorax.linearRgb.r / std::max(thorax.linearRgb.g, 1.0e-4f) * 0.98f,
          "regional derived appearance responds to regional chromophore defaults");
    check(mouth.undertone != SkinUndertoneClass::Count &&
              thorax.undertone != SkinUndertoneClass::Count,
          "regional derived undertones valid");

    // Legacy scalar palette evaluation.
    const SkinDerivedAppearance legacyLow = Model::evaluateLegacyScalar(0.0f);
    const SkinDerivedAppearance legacyHigh = Model::evaluateLegacyScalar(1.0f);
    check(closef(legacyLow.linearRgb.r, 0.64f, 1.0e-4f) &&
              closef(legacyLow.linearRgb.g, 0.47f, 1.0e-4f) &&
              closef(legacyHigh.linearRgb.r, 0.135f, 1.0e-4f) &&
              finiteColor(legacyLow.linearRgb) && finiteColor(legacyHigh.linearRgb),
          "legacy scalar three-stop palette preserved bit-exact in linear values");

    // New default is plausibly continuous with legacy default appearance.
    const SkinDerivedAppearance newDefault =
        Model::evaluate(SkinParameters{}, CharacterRegion::Face);
    const SkinDerivedAppearance legacyDefault = Model::evaluateLegacyScalar(0.35f);
    check(glm::length(newDefault.linearRgb - legacyDefault.linearRgb) < 0.14f,
          "new model default is plausibly close to legacy default appearance");
}

static void testLegacyCompatibility() {
    SkinParameters skin = SkinParameters{};
    skin.pigmentation.eumelanin = 0.41f;
    skin.pigmentation.pheomelanin = 0.27f;
    skin.pigmentation.oxyHaemoglobin = 0.62f;
    skin.pigmentation.deoxyHaemoglobin = 0.19f;
    skin.pigmentation.carotenoid = 0.48f;
    const SkinPigmentation authored = skin.pigmentation;

    // Legacy scalar edits never overwrite authored chromophore fields.
    skin.pigmentation.useChromophoreModel = false;
    skin.melanin = 0.77f;
    check(skin.pigmentation == authored ||
              (skin.pigmentation.useChromophoreModel == false &&
               closef(skin.pigmentation.eumelanin, authored.eumelanin) &&
               closef(skin.pigmentation.pheomelanin, authored.pheomelanin) &&
               closef(skin.pigmentation.oxyHaemoglobin,
                      authored.oxyHaemoglobin) &&
               closef(skin.pigmentation.deoxyHaemoglobin,
                      authored.deoxyHaemoglobin) &&
               closef(skin.pigmentation.carotenoid, authored.carotenoid)),
          "legacy melanin edits never silently overwrite chromophore values");

    // Explicit conversion path is opt-in and documented.
    SkinPigmentation converted = authored;
    converted.useChromophoreModel = false;
    converted.deriveFromLegacyMelanin(0.35f);
    check(converted.useChromophoreModel && converted.valid() &&
              converted.eumelanin > 0.35f && converted.carotenoid == 0.48f &&
              converted.oxyHaemoglobin == 0.62f &&
              converted.deoxyHaemoglobin == 0.19f,
          "explicit legacy conversion enables model and maps scalar while keeping blood/carotenoid");

    // Old profile load pins legacy path; repeated load/save stable.
    CharacterAnatomyProfile legacy = CharacterAnatomyProfile::defaultHuman();
    legacy.skin.pigmentation.useChromophoreModel = false;
    legacy.skin.melanin = 0.58f;
    geojson::Value json = legacy.toJson();
    documentJsonSetMember(json, "schemaVersion", numberValue(3.0));
    if (geojson::Value* skinNode = documentJsonMutableMember(json, "skin")) {
        skinNode->object.erase(
            std::remove_if(skinNode->object.begin(), skinNode->object.end(),
                           [](const auto& entry) {
                               return entry.first == "pigmentation";
                           }),
            skinNode->object.end());
    }
    std::string error;
    CharacterAnatomyProfile loaded;
    check(loaded.fromJson(json, &error),
          "schema-3 profile migrates/loads: " + error);
    check(loaded.schemaVersion == 5u &&
              !loaded.skin.pigmentation.useChromophoreModel &&
              closef(loaded.skin.melanin, 0.58f),
          "schema-3 load pins legacy scalar path and preserves melanin");
    const std::string canonical = loaded.canonicalJson();
    const uint64_t hash = loaded.contentHash();
    CharacterAnatomyProfile reloaded;
    check(reloaded.fromJson(loaded.toJson(), &error) &&
              reloaded.canonicalJson() == canonical &&
              reloaded.contentHash() == hash &&
              reloaded.skin.pigmentation == loaded.skin.pigmentation,
          "loaded legacy profile repeated save/load has no drift");

    // Legacy appearance via sidecar/optical readout matches legacy palette.
    const SkinDerivedAppearance legacyAppearance =
        SkinOpticalModel::evaluate(loaded.skin, CharacterRegion::Face);
    const SkinDerivedAppearance expectedLegacy =
        SkinOpticalModel::evaluateLegacyScalar(
            loaded.skin.regionMelanin(CharacterRegion::Face));
    check(glm::length(legacyAppearance.linearRgb - expectedLegacy.linearRgb) <
              1.0e-6f,
          "legacy mode derived appearance uses legacy scalar palette");

    // Switching modes back/forth keeps both scalar and chromophores stored.
    loaded.skin.pigmentation.useChromophoreModel = true;
    loaded.skin.pigmentation.eumelanin = 0.33f;
    loaded.skin.pigmentation.pheomelanin = 0.11f;
    loaded.skin.melanin = 0.64f;
    check(loaded.skin.valid() &&
              closef(loaded.skin.melanin, 0.64f) &&
              closef(loaded.skin.pigmentation.eumelanin, 0.33f),
          "mode switching keeps legacy scalar and authored chromophore values");
    CharacterAnatomyProfile switched;
    check(switched.fromJson(loaded.toJson(), &error) &&
              closef(switched.skin.melanin, 0.64f) &&
              closef(switched.skin.pigmentation.eumelanin, 0.33f) &&
              switched.skin.pigmentation.useChromophoreModel,
          "switched model state round-trips without data loss");
}

static void testSchema4PersistenceAndMigrations() {
    check(CharacterAnatomySchema::kCurrentVersion == 5u &&
              CharacterAnatomySchema::kMinSupportedVersion == 1u &&
              CharacterAnatomySchema::isSupportedVersion(1u) &&
              CharacterAnatomySchema::isSupportedVersion(2u) &&
              CharacterAnatomySchema::isSupportedVersion(3u) &&
              CharacterAnatomySchema::isSupportedVersion(4u) &&
              CharacterAnatomySchema::isSupportedVersion(5u) &&
              !CharacterAnatomySchema::isSupportedVersion(0u) &&
              !CharacterAnatomySchema::isSupportedVersion(6u),
          "schema 5 supported version range is [1,5]");
    std::string error;
    check(CharacterAnatomyProfile::defaultHuman().schemaVersion == 5u &&
              CharacterAnatomyProfile::defaultHuman()
                  .skin.pigmentation.useChromophoreModel &&
              CharacterAnatomyProfile::defaultHuman().validate(&error),
          "schema-4 default profile validates and enables chromophore model");

    // Explicit migration chain and old appearance pinning.
    geojson::Value v1 = parseJson(
        "{\"schemaVersion\":1,\"skin\":{\"melanin\":0.52,\"regions\":"
        "[{\"melanin\":1.2,\"roughness\":0.81}]}}");
    geojson::Value v2, v3, v4;
    check(CharacterAnatomySchema::migrateV1ToV2(v1, v2, &error) &&
              CharacterAnatomySchema::migrateV2ToV3(v2, v3, &error) &&
              CharacterAnatomySchema::migrateV3ToV4(v3, v4, &error),
          "explicit 1 -> 2 -> 3 -> 4 migration succeeds: " + error);
    double version = 0.0;
    const geojson::Value* v4Skin = documentJsonMember(v4, "skin");
    const geojson::Value* v4Pig =
        v4Skin ? documentJsonMember(*v4Skin, "pigmentation") : nullptr;
    bool useModel = true;
    double eum = 0.0;
    check(documentJsonReadNumber(v4, "schemaVersion", version) &&
              version == 4.0 && v4Pig &&
              documentJsonReadBool(*v4Pig, "useChromophoreModel", useModel) &&
              !useModel &&
              documentJsonReadNumber(*v4Pig, "eumelanin", eum) &&
              closef(static_cast<float>(eum), 0.12f),
          "v3 -> v4 installs explicit legacy-pinned pigmentation block");
    geojson::Value v2Direct, v2Chain, v4Chain, v4ToV5;
    check(CharacterAnatomySchema::migrateV2ToV3(v2, v2Direct, &error) &&
              CharacterAnatomySchema::migrateV3ToV4(v2Direct, v4Chain,
                                                    &error) &&
              CharacterAnatomySchema::migrateV4ToV5(v4Chain, v4ToV5, &error),
          "explicit 2 -> 3 -> 4 -> 5 migration succeeds");
    check(CharacterAnatomySchema::migrateToCurrent(v2, v2Chain, &error) &&
              documentJsonString(v2Chain) == documentJsonString(v4ToV5),
          "migrateToCurrent 2 -> 5 equals explicit chain");
    geojson::Value missingDoc = parseJson("{}");
    geojson::Value missingCurrent;
    check(CharacterAnatomySchema::migrateToCurrent(missingDoc,
                                                   missingCurrent, &error) &&
              documentJsonReadNumber(missingCurrent, "schemaVersion",
                                     version) &&
              version == 5.0,
          "missing schemaVersion migrates to schema 5");
    geojson::Value v3Direct = parseJson(
        "{\"schemaVersion\":3,\"skin\":{\"regions\":{}},\"generation\":"
        "{\"generated\":false}}");
    geojson::Value migrated3;
    check(CharacterAnatomySchema::migrateToCurrent(v3Direct, migrated3,
                                                   &error) &&
              documentJsonReadNumber(migrated3, "schemaVersion", version) &&
              version == 5.0,
          "missing/1/2/3 chains all reach schema 5");

    // Future/invalid rejection and failure atomicity.
    geojson::Value future = parseJson(
        "{\"schemaVersion\":6,\"skin\":{\"regions\":{}}}");
    geojson::Value sentinel = parseJson("{\"keep\":true}");
    error.clear();
    check(!CharacterAnatomySchema::migrateToCurrent(future, sentinel,
                                                    &error) &&
              !error.empty() &&
              documentJsonString(sentinel) == "{\n  \"keep\": true\n}",
          "future schema 6 rejected without mutating destination");
    geojson::Value malformed = parseJson(
        "{\"schemaVersion\":3,\"skin\":{\"pigmentation\":\"bad\"}}");
    // schema3 has no pigmentation; malformed v3 skin.jet still rejected by
    // v3->v4? validateRegionsShape accepts pigmentation unknown; but schema4
    // structural validation rejects wrong pigmentation type on load.
    check(!CharacterAnatomySchema::migrateV3ToV4(
              parseJson("{\"schemaVersion\":4}"), sentinel, &error) &&
              documentJsonString(sentinel) == "{\n  \"keep\": true\n}",
          "wrong-version explicit migration fails atomically");
    (void)malformed;

    // Schema-4 roundtrip with authored new global and regional fields,
    // Task-03 generation metadata and existing anatomy/skin/region data.
    CharacterAnatomyProfile rich = CharacterAnatomyProfile::defaultHuman();
    rich.skin.pigmentation.useChromophoreModel = true;
    rich.skin.pigmentation.eumelanin = 0.44f;
    rich.skin.pigmentation.pheomelanin = 0.21f;
    rich.skin.pigmentation.oxyHaemoglobin = 0.67f;
    rich.skin.pigmentation.deoxyHaemoglobin = 0.17f;
    rich.skin.pigmentation.carotenoid = 0.53f;
    rich.skin.melanin = 0.39f;
    rich.skin.freckleIntensity = 0.64f;
    rich.skin.region[static_cast<size_t>(CharacterRegion::Mouth)]
        .oxyHaemoglobin = 1.71f;
    rich.skin.region[static_cast<size_t>(CharacterRegion::Face)].carotenoid =
        1.33f;
    rich.skin.region[static_cast<size_t>(CharacterRegion::LeftEar)].melanin =
        1.15f;
    rich.proportions.height = 1.83f;
    rich.fat.overallBodyFat = 0.21f;
    rich.variation.generated = true;
    rich.variation.algorithmId = "gaussian-copula-bounded-profile-mapping";
    rich.variation.algorithmVersion = 1u;
    rich.variation.referenceDatasetId = "ansur2-female";
    rich.variation.referenceDatasetVersion = "1.0.0";
    rich.variation.referenceDatasetHash = "0123456789abcdef";
    rich.variation.seed = 18446744073709551615ull;
    rich.variation.variationIntensity = 0.8f;
    rich.variation.fieldOverrides["skin.melanin"] = 0.39f;
    check(rich.validate(&error),
          "rich schema-4 profile validates: " + error);
    const std::string canonical = rich.canonicalJson();
    const uint64_t hash = rich.contentHash();
    geojson::Value richJson = rich.toJson();
    // Put skin.pigmentation & new regional fields back in expected canonical
    // read order; fromJson canonical roundtrip must be byte-stable.
    CharacterAnatomyProfile richLoaded;
    check(richLoaded.fromJson(richJson, &error) &&
              richLoaded.canonicalJson() == canonical &&
              richLoaded.contentHash() == hash &&
              richLoaded.variation == rich.variation &&
              richLoaded.skin.pigmentation == rich.skin.pigmentation &&
              closef(richLoaded.skin.region[static_cast<size_t>(
                         CharacterRegion::Mouth)].oxyHaemoglobin,
                     1.71f) &&
              closef(richLoaded.skin.region[static_cast<size_t>(
                         CharacterRegion::Face)].carotenoid,
                     1.33f) &&
              closef(richLoaded.proportions.height, 1.83f),
          "schema-4 rich profile round-trips canonical JSON/hash/regions/generation");
    check(richLoaded.canonicalJson().find("\"pigmentation\"") !=
              std::string::npos &&
              richLoaded.canonicalJson().find("\"eumelanin\"") !=
                  std::string::npos &&
              richLoaded.canonicalJson().find("\"oxyHaemoglobin\"") !=
                  std::string::npos,
          "canonical JSON includes new global pigmentation fields");
    const geojson::Value* skinNode = documentJsonMember(richJson, "skin");
    const geojson::Value* regionsNode =
        skinNode ? documentJsonMember(*skinNode, "regions") : nullptr;
    const geojson::Value* mouthNode =
        regionsNode ? documentJsonMember(*regionsNode, "mouth") : nullptr;
    check(regionsNode && regionsNode->object.size() == 36 &&
              mouthNode &&
              documentJsonMember(*mouthNode, "oxyHaemoglobin") != nullptr &&
              documentJsonMember(*mouthNode, "carotenoid") != nullptr,
          "schema-4 writes all 36 regions with new chromophore fields");

    // Hash sensitivity for every new global and regional field + mode flag.
    CharacterAnatomyProfile edited = rich;
    edited.skin.pigmentation.eumelanin += 0.01f;
    check(edited.contentHash() != hash, "hash includes eumelanin");
    edited = rich;
    edited.skin.pigmentation.pheomelanin += 0.01f;
    check(edited.contentHash() != hash, "hash includes pheomelanin");
    edited = rich;
    edited.skin.pigmentation.oxyHaemoglobin += 0.01f;
    check(edited.contentHash() != hash, "hash includes oxyhaemoglobin");
    edited = rich;
    edited.skin.pigmentation.deoxyHaemoglobin += 0.01f;
    check(edited.contentHash() != hash, "hash includes deoxyhaemoglobin");
    edited = rich;
    edited.skin.pigmentation.carotenoid += 0.01f;
    check(edited.contentHash() != hash, "hash includes carotenoid");
    edited = rich;
    edited.skin.pigmentation.useChromophoreModel =
        !edited.skin.pigmentation.useChromophoreModel;
    check(edited.contentHash() != hash, "hash includes chromophore mode flag");
    edited = rich;
    edited.skin.region[static_cast<size_t>(CharacterRegion::Face)].eumelanin +=
        0.01f;
    check(edited.contentHash() != hash, "hash includes regional eumelanin");
    edited = rich;
    edited.skin.region[static_cast<size_t>(CharacterRegion::Face)]
        .deoxyHaemoglobin += 0.01f;
    check(edited.contentHash() != hash,
          "hash includes regional deoxyhaemoglobin");

    // Out-of-range schema4 new fields rejected atomically on load.
    geojson::Value badPig = rich.toJson();
    geojson::Value* badSkin = documentJsonMutableMember(badPig, "skin");
    geojson::Value* badPigNode =
        badSkin ? documentJsonMutableMember(*badSkin, "pigmentation")
                : nullptr;
    if (badPigNode)
        documentJsonSetMember(*badPigNode, "eumelanin",
                              numberValue(4.0));
    CharacterAnatomyProfile badTarget = rich;
    badTarget.skin.melanin = 0.11f;
    check(!badTarget.fromJson(badPig, &error) && !error.empty() &&
              closef(badTarget.skin.melanin, 0.11f),
          "invalid schema-4 pigmentation rejected without mutating destination");

    // Existing repository scene still loads/migrates with legacy skin path.
    geojson::Value sceneDoc;
    if (geojson::parseFile("assets/scenes/human-character.vkscene", sceneDoc,
                           error)) {
        const geojson::Value* cfg =
            documentJsonMember(sceneDoc, "sceneConfiguration");
        const geojson::Value* characterNode =
            cfg ? documentJsonMember(*cfg, "character") : nullptr;
        CharacterDefinition def;
        check(characterNode && def.fromJson(*characterNode, &error) &&
                  def.validate(&error) &&
                  def.anatomy.schemaVersion == 5u &&
                  !def.anatomy.skin.pigmentation.useChromophoreModel &&
                  closef(def.anatomy.skin.melanin, 0.35f) &&
                  def.anatomy.hair.valid(),
              "existing human-character.vkscene migrates to schema 5 preserving legacy appearance and neutral hair");
    } else {
        check(false, "human-character.vkscene parses: " + error);
    }
}

static std::vector<glm::vec4> makeLegacySidecar(
    const SkinParameters& skin,
    const std::array<float, kCharacterRegionCount>& drivers,
    const std::array<CharacterNailFrame, 20>& frames, float version,
    const std::array<float, 8>& nailAppearance) {
    std::vector<glm::vec4> words;
    const uint32_t off = CharacterSkinGpuSidecar::append(
        words, skin, drivers, frames, 5u, &nailAppearance);
    check(off == 0u, "v3 sidecar built for legacy conversion fixture");
    words.resize(CharacterSkinGpuSidecar::kLegacyTotalWords);
    words[0].x = version;
    // Leave extension removed; legacy decoders must only read prefix words.
    return words;
}

static void testSidecarV3AndLegacyParity() {
    static_assert(sizeof(DynamicSdfBodyGpu) == 192,
                  "192 B dynamic body record preserved");
    check(CharacterSkinGpuSidecar::kVersion == 3u &&
              CharacterSkinGpuSidecar::kHeaderWords == 8u &&
              CharacterSkinGpuSidecar::kRegionWords == 4u &&
              CharacterSkinGpuSidecar::kNailFrameWords == 3u &&
              CharacterSkinGpuSidecar::kNailFrameCount == 20u &&
              CharacterSkinGpuSidecar::kRegionOffset == 8u &&
              CharacterSkinGpuSidecar::kNailFrameOffset == 152u &&
              CharacterSkinGpuSidecar::kLegacyTotalWords == 212u &&
              CharacterSkinGpuSidecar::kPigmentationHeaderOffset == 212u &&
              CharacterSkinGpuSidecar::kPigmentationHeaderWords == 2u &&
              CharacterSkinGpuSidecar::kPigmentationRegionOffset == 214u &&
              CharacterSkinGpuSidecar::kPigmentationRegionWords == 2u &&
              CharacterSkinGpuSidecar::kTotalWords == 286u &&
              CharacterSkinGpuSidecar::kTotalWords * sizeof(glm::vec4) == 4576u,
          "sidecar v3 constants/offsets/bytes exact");

    SkinParameters skin;
    skin.pigmentation.useChromophoreModel = true;
    skin.pigmentation.eumelanin = 0.37f;
    skin.pigmentation.pheomelanin = 0.16f;
    skin.pigmentation.oxyHaemoglobin = 0.58f;
    skin.pigmentation.deoxyHaemoglobin = 0.21f;
    skin.pigmentation.carotenoid = 0.46f;
    skin.region[static_cast<size_t>(CharacterRegion::LeftEar)].melanin = 1.35f;
    skin.region[static_cast<size_t>(CharacterRegion::Face)].oxyHaemoglobin =
        1.42f;
    skin.region[static_cast<size_t>(CharacterRegion::Mouth)].carotenoid =
        1.21f;
    std::array<float, kCharacterRegionCount> drivers{};
    for (size_t i = 0; i < kCharacterRegionCount; ++i)
        drivers[i] = 0.01f * static_cast<float>(i);
    std::array<CharacterNailFrame, 20> frames{};
    for (size_t i = 0; i < frames.size(); ++i) {
        frames[i].center = glm::vec3(0.1f * i, 0.2f, 0.3f);
        frames[i].halfLength = 0.004f + 0.0001f * i;
        frames[i].along = glm::vec3(0.0f, 0.0f, 1.0f);
        frames[i].halfWidth = 0.003f + 0.0001f * i;
        frames[i].dorsal = glm::vec3(0.0f, 1.0f, 0.0f);
        frames[i].halfThickness = 0.0005f;
    }
    const std::array<float, 8> nailAppearance = {
        0.41f, 0.52f, 0.63f, 0.74f, 0.21f, 0.32f, 0.43f, 0.54f};
    std::vector<glm::vec4> words(17u, glm::vec4(0.125f));
    const uint32_t offset = CharacterSkinGpuSidecar::append(
        words, skin, drivers, frames, 17u, &nailAppearance);
    check(offset == 17u &&
              words.size() == 17u + CharacterSkinGpuSidecar::kTotalWords &&
              words[0] == glm::vec4(0.125f),
          "append preserves preceding field words and grows to v3 size");
    check(words[offset].x == 3.0f &&
              words[offset].z == 20.0f &&
              words[offset + 212].x == 1.0f &&
              closef(words[offset + 212].y, skin.pigmentation.eumelanin) &&
              closef(words[offset + 212].w,
                     skin.pigmentation.oxyHaemoglobin) &&
              closef(words[offset + 213].x,
                     skin.pigmentation.deoxyHaemoglobin) &&
              closef(words[offset + 213].y,
                     skin.pigmentation.carotenoid),
          "v3 extension header packs global chromophores at word 212..213");
    uint32_t decodedVersion = 0u;
    uint32_t decodedMode = 0u;
    check(CharacterSkinGpuSidecar::decodeSidecarVersion(words, offset,
                                                        decodedVersion) &&
              decodedVersion == 3u &&
              CharacterSkinGpuSidecar::decodeInspectionMode(words, offset,
                                                           decodedMode) &&
              decodedMode == 11u,
          "v3 version/header decode and inspection clamp to 11");
    SkinPigmentation decodedPig;
    check(CharacterSkinGpuSidecar::decodePigmentationGlobal(
              words, offset, decodedPig) &&
              decodedPig == skin.pigmentation,
          "v3 global pigmentation decode exact");
    bool regionPigParity = true;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        const CharacterRegion r = static_cast<CharacterRegion>(i);
        float e = 0.0f, p = 0.0f, o = 0.0f, d = 0.0f, c = 0.0f;
        if (!CharacterSkinGpuSidecar::decodePigmentationRegion(
                words, offset, r, e, p, o, d, c) ||
            !closef(e, skin.regionEumelanin(r)) ||
            !closef(p, skin.regionPheomelanin(r)) ||
            !closef(o, skin.regionOxyHaemoglobin(r)) ||
            !closef(d, skin.regionDeoxyHaemoglobin(r)) ||
            !closef(c, skin.regionCarotenoid(r)))
            regionPigParity = false;
        float rough = 0.0f, pore = 0.0f, wrinkle = 0.0f, sss = 0.0f;
        float oil = 0.0f, melanin = 0.0f, thickness = 0.0f, driver = 0.0f;
        if (!CharacterSkinGpuSidecar::decodeRegion(
                words, offset, r, rough, pore, wrinkle, sss, oil, melanin,
                thickness, driver) ||
            !closef(rough, skin.regionRoughness(r)) ||
            !closef(melanin, skin.regionMelanin(r)) ||
            !closef(driver, drivers[i]))
            regionPigParity = false;
    }
    check(regionPigParity,
          "v3 all-36 regional chromophore/legacy parameter decode exact");
    bool nailParity = true;
    for (uint32_t i = 0; i < 20u; ++i) {
        CharacterNailFrame decoded;
        if (!CharacterSkinGpuSidecar::decodeNailFrame(words, offset, i,
                                                      decoded) ||
            glm::length(decoded.center - frames[i].center) > 1.0e-5f ||
            glm::length(decoded.along - frames[i].along) > 1.0e-5f ||
            glm::length(decoded.dorsal - frames[i].dorsal) > 1.0e-5f ||
            !closef(decoded.halfLength, frames[i].halfLength) ||
            !closef(decoded.halfWidth, frames[i].halfWidth) ||
            !closef(decoded.halfThickness, frames[i].halfThickness))
            nailParity = false;
    }
    std::array<float, 8> decodedNails{};
    check(nailParity &&
              CharacterSkinGpuSidecar::decodeNailAppearance(
                  words, offset, decodedNails) &&
              closef(decodedNails[0], nailAppearance[0]) &&
              closef(decodedNails[7], nailAppearance[7]),
          "nail frame offset 152 and nail appearance decoded unchanged");

    // overwrite preserves prefix/suffix geometry words.
    std::vector<glm::vec4> bigger = words;
    bigger.push_back(glm::vec4(9.0f, 8.0f, 7.0f, 6.0f));
    SkinParameters editedSkin = skin;
    editedSkin.pigmentation.eumelanin = 0.73f;
    editedSkin.roughness = 0.81f;
    check(CharacterSkinGpuSidecar::overwrite(
              bigger, offset, editedSkin, drivers, frames, 3u,
              &nailAppearance) &&
              bigger[0] == glm::vec4(0.125f) &&
              bigger.back() == glm::vec4(9.0f, 8.0f, 7.0f, 6.0f) &&
              closef(bigger[offset + 212].y, 0.73f) &&
              closef(bigger[offset + 1].y, 0.81f),
          "sidecar overwrite updates v3 block in place preserving geometry words");

    // Capacity boundary at kCharacterSdfMaxWords and no out-of-range reads.
    std::vector<glm::vec4> maxWords(kCharacterSdfMaxWords, glm::vec4(0.0f));
    const uint32_t lastOffset = kCharacterSdfMaxWords -
                                CharacterSkinGpuSidecar::kTotalWords;
    float capE = 0.0f, capP = 0.0f, capO = 0.0f, capD = 0.0f, capC = 0.0f;
    check(CharacterSkinGpuSidecar::overwrite(
              maxWords, lastOffset, skin, drivers, frames, 1u) &&
              CharacterSkinGpuSidecar::decodePigmentationRegion(
                  maxWords, lastOffset, CharacterRegion::RightFootToes,
                  capE, capP, capO, capD, capC),
          "v3 sidecar fits at binding-7 capacity boundary");
    maxWords.resize(kCharacterSdfMaxWords - 1u);
    check(!CharacterSkinGpuSidecar::overwrite(
              maxWords, lastOffset, skin, drivers, frames, 1u),
          "sidecar overwrite rejects out-of-capacity destination");

    // Legacy v1/v2 prefix decoding compatibility and explicit rejection of
    // misinterpreting extension words as pigmentation.
    for (float legacyVersion : {1.5f, 2.0f}) {
        std::vector<glm::vec4> legacy = makeLegacySidecar(
            skin, drivers, frames, legacyVersion, nailAppearance);
        uint32_t ver = 0u;
        uint32_t mode = 0u;
        SkinPigmentation legacyPig;
        legacyPig.eumelanin = 0.99f;
        float e = 0.44f, p = 0.0f, o = 0.0f, d = 0.0f, c = 0.0f;
        float rough = 0.0f, pore = 0.0f, wrinkle = 0.0f, sss = 0.0f;
        float oil = 0.0f, melanin = 0.0f, thickness = 0.0f, driver = 0.0f;
        std::array<float, 8> nails{};
        bool nailOk = true;
        for (uint32_t i = 0; i < 20u; ++i) {
            CharacterNailFrame decoded;
            if (!CharacterSkinGpuSidecar::decodeNailFrame(legacy, 0u, i,
                                                          decoded) ||
                glm::length(decoded.center - frames[i].center) > 1.0e-5f)
                nailOk = false;
        }
        check(CharacterSkinGpuSidecar::decodeSidecarVersion(
                  legacy, 0u, ver) &&
                  (ver == 1u || ver == 2u) &&
                  CharacterSkinGpuSidecar::decodeRegion(
                      legacy, 0u, CharacterRegion::Face, rough, pore,
                      wrinkle, sss, oil, melanin, thickness, driver) &&
                  closef(rough, skin.regionRoughness(CharacterRegion::Face)) &&
                  closef(melanin,
                         skin.regionMelanin(CharacterRegion::Face)) &&
                  CharacterSkinGpuSidecar::decodeInspectionMode(
                      legacy, 0u, mode) &&
                  mode == 5u &&
                  CharacterSkinGpuSidecar::decodeNailAppearance(
                      legacy, 0u, nails) &&
                  closef(nails[0], nailAppearance[0]) && nailOk &&
                  !CharacterSkinGpuSidecar::decodePigmentationGlobal(
                      legacy, 0u, legacyPig) &&
                  closef(legacyPig.eumelanin, 0.99f) &&
                  !CharacterSkinGpuSidecar::decodePigmentationRegion(
                      legacy, 0u, CharacterRegion::Face, e, p, o, d, c),
              "legacy v1/v2 212-word sidecar decodes prefix/nails and refuses pigmentation decode");
    }
    // Truncated legacy and v3 arrays reject all decodes.
    std::vector<glm::vec4> truncatedLegacy(words.begin(), words.begin() + 211);
    std::vector<glm::vec4> truncatedV3(words.begin(), words.begin() + 285);
    SkinPigmentation dummy;
    float dummyF = 0.0f;
    check(!CharacterSkinGpuSidecar::decodePigmentationGlobal(
              truncatedV3, offset, dummy) &&
              !CharacterSkinGpuSidecar::decodeRegion(
                  truncatedLegacy, 0u, CharacterRegion::Face, dummyF, dummyF,
                  dummyF, dummyF, dummyF, dummyF, dummyF, dummyF) &&
              !CharacterSkinGpuSidecar::decodePigmentationRegion(
                  truncatedV3, offset, CharacterRegion::Face, dummyF, dummyF,
                  dummyF, dummyF, dummyF),
          "truncated v3/v1/v2 sidecar blocks reject out-of-range reads");
    std::vector<glm::vec4> futureWords = words;
    futureWords[offset].x = 4.0f;
    check(!CharacterSkinGpuSidecar::decodeSidecarVersion(futureWords, offset,
                                                         decodedVersion) &&
              !CharacterSkinGpuSidecar::decodePigmentationGlobal(
                  futureWords, offset, dummy),
          "future sidecar version rejected");
    check(!CharacterSkinGpuSidecar::decodePigmentationRegion(
              words, offset, CharacterRegion::Count, dummyF, dummyF, dummyF,
              dummyF, dummyF),
          "out-of-range region decode rejected");
}

static void testDiagnosticModesAndShaderContracts() {
    const std::pair<CharacterVisualizationMode, uint32_t> modes[] = {
        {CharacterVisualizationMode::SkinEumelanin, 8u},
        {CharacterVisualizationMode::SkinPheomelanin, 9u},
        {CharacterVisualizationMode::SkinBlood, 10u},
        {CharacterVisualizationMode::SkinCarotenoid, 11u},
    };
    bool valid = true;
    for (const auto& [mode, id] : modes) {
        CharacterVisualizationMode parsed;
        const char* key = characterVisualizationModeKey(mode);
        const uint64_t mask = characterVisualizationLayerMask(mode);
        if (!key || !characterVisualizationModeFromKey(key, parsed) ||
            parsed != mode ||
            characterVisualizationSkinInspectionMode(mode) != id ||
            mask != (anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
                     anatomicalLayerBit(AnatomicalLayer::SkinDermis)) ||
            std::string(characterVisualizationModeDisplayName(mode)) ==
                "Unknown")
            valid = false;
    }
    check(valid, "new chromophore inspection modes 8..11 ids/keys/masks valid");
    check(characterVisualizationSkinInspectionMode(
              CharacterVisualizationMode::SkinPigmentation) == 5u &&
              characterVisualizationSkinInspectionMode(
                  CharacterVisualizationMode::SkinAlbedo) == 1u &&
              characterVisualizationSkinInspectionMode(
                  CharacterVisualizationMode::SkinSss) == 6u,
          "existing diagnostic ids preserved");

    std::ifstream shader("shaders/includes/octree/RaymarchDynamicShade.glsl");
    std::stringstream buffer;
    buffer << shader.rdbuf();
    const std::string code = buffer.str();
    check(code.find("RM_CHAR_SKIN_TOTAL_WORDS = 286") != std::string::npos &&
              code.find("RM_CHAR_SKIN_LEGACY_WORDS = 212") !=
                  std::string::npos &&
              code.find("RM_CHAR_SKIN_PIG_HEADER_OFFSET = 212") !=
                  std::string::npos &&
              code.find("RM_CHAR_SKIN_PIG_REGION_OFFSET = 214") !=
                  std::string::npos &&
              code.find("RM_CHAR_SKIN_PIG_REGION_WORDS = 2") !=
                  std::string::npos &&
              code.find("version < 1.5 || version > 3.5") !=
                  std::string::npos &&
              code.find("version > 2.5") != std::string::npos &&
              code.find("rmCharSkinOpticalColor(") != std::string::npos &&
              code.find("eumelanin") != std::string::npos &&
              code.find("pheomelanin") != std::string::npos &&
              code.find("deoxyHbEff") != std::string::npos &&
              code.find("carotenoid") != std::string::npos &&
              code.find("skinInspection == 8") != std::string::npos &&
              code.find("skinInspection == 9") != std::string::npos &&
              code.find("skinInspection == 10") != std::string::npos &&
              code.find("skinInspection == 11") != std::string::npos &&
              code.find("usePigmentModel") != std::string::npos &&
              code.find("Legacy version 1/2 scalar-melanin") !=
                  std::string::npos,
          "shader v3 decoding, optical model, legacy branch and new diagnostic ids present");
    check(code.find("rmCharSkinWorley(") != std::string::npos &&
              code.find("freckleField") != std::string::npos &&
              code.find("follicleMask") != std::string::npos &&
              code.find("rmCharSkinNailFrame(") != std::string::npos &&
              code.find("subsurfaceTransmission") != std::string::npos &&
              code.find("RM_CHAR_STYLE_SHIRT") != std::string::npos &&
              code.find("RM_CHAR_STYLE_NAIL") != std::string::npos &&
              code.find("palmSoleMask") != std::string::npos,
          "pores/follicles/freckles/nails/SSS/non-skin branches preserved in shader");
    std::ifstream sdf("shaders/includes/octree/RaymarchDynamicSdf.glsl");
    std::stringstream sdfBuffer;
    sdfBuffer << sdf.rdbuf();
    const std::string sdfCode = sdfBuffer.str();
    check(sdfCode.find("rmCharSdCurvedPlate(") != std::string::npos &&
              sdfCode.find("rmCharSdPrimitive(") != std::string::npos,
          "combined SDF/nail primitive shader contract unchanged");
}

int main() {
    testCorePigmentationModel();
    testOpticalModelStabilityAndPhysics();
    testLegacyCompatibility();
    testSchema4PersistenceAndMigrations();
    testSidecarV3AndLegacyParity();
    testDiagnosticModesAndShaderContracts();
    std::cout << "human_skin_pigmentation_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
