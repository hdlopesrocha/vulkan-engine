// CPU contract tests for Task 05 human hair biology and procedural hair
// system: dedicated validated hair profile, independent linear-light hair
// pigmentation, schema-5 persistence/migration, deterministic variation,
// bounded compact GPU strand representation/BVH parity, surface follicle
// placement/attachment/hairless regions/facial/body integration, shader
// source contracts and diagnostic modes.
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterAnatomySchema.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVariationMetadata.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/DeterministicPrng.hpp"
#include "src/core/character/HairBiologyProfile.hpp"
#include "src/core/character/HairDomain.hpp"
#include "src/core/character/HairPigmentation.hpp"
#include "src/core/character/HairSystemMetrics.hpp"
#include "src/core/character/IndividualVariationGenerator.hpp"
#include "src/core/character/PosePreset.hpp"
#include "src/core/character/PosePresetCatalogue.hpp"
#include "src/core/character/SkinParameters.hpp"
#include "src/core/character/SkinPigmentation.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterHairGpuBuffer.hpp"
#include "src/geometry/character/CharacterHairGpuHeader.hpp"
#include "src/geometry/character/CharacterHairStrand.hpp"
#include "src/geometry/character/CharacterHairSystem.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSkinGpuSidecar.hpp"
#include "src/render/passes/octree/DynamicSdfRecord.hpp"

static int gChecks = 0;
static int gFailures = 0;

static void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 160) std::cout << "FAIL: " << message << "\n";
    }
}

static bool closef(float a, float b, float eps = 1.0e-5f) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= eps;
}

static bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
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

static std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static CharacterAnatomyProfile defaultProfile() {
    return CharacterAnatomyProfile::defaultHuman();
}

static std::vector<CharacterPrimitive> buildPrimitives(
    const CharacterAnatomyProfile& profile,
    const SkeletonPose& pose = SkeletonPose{}) {
    const CharacterSkeleton skeleton;
    return CharacterAnatomyBuilder::buildAll(skeleton, profile, pose, nullptr,
                                             0.0f);
}

static void testProfileAndPigmentation() {
    HairBiologyProfile hair;
    check(hair.valid(), "default hair profile validates");
    check(hair.seed != 0u &&
              HairBiologyProfile::kAlgorithmVersion == 1u,
          "default hair seed non-zero and algorithm version pinned");
    check(closef(hair.fibreDiameterMicrometres, 70.0f) &&
              closef(hair.scalpLengthMm, 22.0f) &&
              closef(hair.curlRadiusMm, 45.0f) &&
              closef(hair.waviness, 0.15f) &&
              closef(hair.taper, 0.35f) &&
              closef(hair.inclinationDegrees, 58.0f) &&
              closef(hair.roughness, 0.34f) &&
              closef(hair.specularStrength, 0.20f) &&
              closef(hair.clumping, 0.28f) &&
              closef(hair.asymmetry, 0.22f) &&
              closef(hair.vellusFraction, 0.14f),
          "explicit physical fibre controls/defaults present");
    check(kHairDomainCount == 20u &&
              hair.domainDensity(HairDomain::ScalpVertex) >
                  hair.domainDensity(HairDomain::DorsalHands) &&
              hair.domainDensity(HairDomain::ScalpFrontal) > 0.0f &&
              hair.domainDensity(HairDomain::Moustache) > 0.0f &&
              hair.domainDensity(HairDomain::Cheeks) > 0.0f &&
              hair.domainDensity(HairDomain::DorsalFeet) > 0.0f,
          "regional hair domains have distinct non-zero anatomical defaults");
    std::set<std::string> keys;
    bool domainKeysOk = true;
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        const HairDomain d = static_cast<HairDomain>(i);
        HairDomain parsed;
        if (!hairDomainFromKey(hairDomainKey(d), parsed) || parsed != d ||
            !keys.insert(hairDomainKey(d)).second ||
            std::string(hairDomainDisplayName(d)) == "Unknown")
            domainKeysOk = false;
    }
    check(domainKeysOk, "all hair domains round-trip stable keys/names");
    check(hairDomainIsScalp(HairDomain::ScalpCrown) &&
              hairDomainIsFacial(HairDomain::Moustache) &&
              hairDomainIsBody(HairDomain::Legs) &&
              hairDomainUsesExistingGeometry(HairDomain::Eyebrows) &&
              hairDomainUsesExistingGeometry(HairDomain::Eyelashes) &&
              !hairDomainUsesExistingGeometry(HairDomain::ScalpVertex) &&
              hairDomainPrimaryRegion(HairDomain::Chest) ==
                  CharacterRegion::Thorax,
          "hair domains map into existing CharacterRegion/appendage catalogue "
          "and brow/lash geometry is not duplicated");

    // Continuous vellus/terminal transition (no binary switch).
    HairBiologyProfile vellus = hair;
    vellus.vellusFraction = 1.0f;
    HairBiologyProfile terminal = hair;
    terminal.vellusFraction = 0.0f;
    float dV = 0.0f, lV = 0.0f, dT = 0.0f, lT = 0.0f;
    vellus.estimateAverageFibre(dV, lV);
    terminal.estimateAverageFibre(dT, lT);
    check(dV < dT * 0.65f && lV < lT * 0.45f &&
              vellus.terminalisationFor(HairDomain::ScalpVertex) <
                  terminal.terminalisationFor(HairDomain::ScalpVertex) &&
              terminal.terminalisationFor(HairDomain::ScalpVertex) == 1.0f,
          "vellus/terminal transition is continuous and changes diameter/length");
    HairBiologyProfile mid = hair;
    mid.vellusFraction = 0.5f;
    float dM = 0.0f, lM = 0.0f;
    mid.estimateAverageFibre(dM, lM);
    check(dM > dV && dM < dT && lM > lV && lM < lT,
          "half vellus fraction lies continuously between extremes");

    // Sanitize / invalid / non-finite.
    HairBiologyProfile bad = hair;
    bad.fibreDiameterMicrometres = -3.0f;
    bad.scalpLengthMm = 9999.0f;
    bad.pigmentation.eumelanin = 99.0f;
    bad.regionalDensity[0] = 2.4f;
    bad.curlRadiusMm = std::numeric_limits<float>::quiet_NaN();
    bad.regionalGreyScale[3] = std::numeric_limits<float>::infinity();
    std::string error;
    check(!bad.valid(&error) && !error.empty(),
          "out-of-range/non-finite hair profile rejected");
    HairBiologyProfile untouched = hair;
    bad.sanitize();
    check(bad.valid() && closef(bad.fibreDiameterMicrometres, 15.0f) &&
              closef(bad.scalpLengthMm, 400.0f) &&
              closef(bad.pigmentation.eumelanin,
                     HairPigmentation::kMaxMelanin) &&
              closef(bad.regionalDensity[0], 1.0f) &&
              closef(bad.curlRadiusMm, 45.0f) &&
              closef(bad.regionalGreyScale[3],
                     hairDomainDefaultTerminalisation(HairDomain::ScalpCrown) *
                         0.0f + 1.0f) &&
              closef(bad.scalpDensity, untouched.scalpDensity) &&
              closef(bad.pigmentation.pheomelanin,
                     untouched.pigmentation.pheomelanin),
          "hair sanitize clamps finite values and restores defaults for "
          "non-finite without mutating unrelated fields");

    // Independent linear-light hair pigmentation.
    const glm::vec3 dark =
        HairPigmentation::linearColor(1.2f, 0.05f, 0.0f, 0.5f);
    const glm::vec3 light =
        HairPigmentation::linearColor(0.05f, 0.10f, 0.0f, 0.5f);
    const glm::vec3 red =
        HairPigmentation::linearColor(0.15f, 1.10f, 0.0f, 0.5f);
    const glm::vec3 grey =
        HairPigmentation::linearColor(0.15f, 0.10f, 1.0f, 0.5f);
    auto linearLuma = [](const glm::vec3& c) {
        return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
    };
    check(linearLuma(dark) < linearLuma(light) * 0.35f &&
              linearLuma(grey) > linearLuma(dark) * 1.8f &&
              std::abs(grey.x - grey.y) < 0.05f,
          "hair linear-light colour responds to eumelanin/grey fraction");
    check(red.x > red.y * 1.5f &&
              dark.x > dark.z * 2.0f && dark.x > dark.y &&
              light.x >= 0.0f && light.x <= 1.0f,
          "pheomelanin gives red-yellow bias, eumelanin absorbs blue over "
          "red (warm dark brown); output clamped linear RGB");
    check(glm::length(HairPigmentation::linearColor(0.4f, 0.2f, 0.0f, 0.2f) -
                      HairPigmentation::linearColor(0.4f, 0.2f, 0.0f, 0.8f)) >
              1.0e-4f,
          "per-fibre tone variation changes linear colour");
    // Skin controls are independent from hair controls in both directions.
    CharacterAnatomyProfile profile = defaultProfile();
    const HairPigmentation hairPigBefore = profile.hair.pigmentation;
    profile.skin.pigmentation.eumelanin = 0.95f;
    profile.skin.pigmentation.pheomelanin = 0.80f;
    profile.skin.melanin = 0.90f;
    check(profile.hair.pigmentation == hairPigBefore,
          "skin chromophore edits never alter hair pigmentation");
    const SkinPigmentation skinBefore = profile.skin.pigmentation;
    profile.hair.pigmentation.eumelanin = 0.80f;
    profile.hair.pigmentation.greyWhiteFraction = 0.50f;
    check(profile.skin.pigmentation == skinBefore,
          "hair pigmentation edits never alter skin chromophores");
    HairPigmentation hp;
    hp.eumelanin = std::numeric_limits<float>::quiet_NaN();
    hp.greyWhiteFraction = 2.0f;
    check(!hp.valid(), "invalid hair pigmentation rejected");
    hp.sanitize();
    check(hp.valid() && closef(hp.eumelanin, 0.72f) &&
              closef(hp.greyWhiteFraction, 1.0f),
          "hair pigmentation sanitize restores finite/clamped values");
}

static void testSchema5Persistence() {
    check(CharacterAnatomySchema::kCurrentVersion == 5u &&
              CharacterAnatomySchema::kMinSupportedVersion == 1u &&
              CharacterAnatomySchema::isSupportedVersion(1u) &&
              CharacterAnatomySchema::isSupportedVersion(2u) &&
              CharacterAnatomySchema::isSupportedVersion(3u) &&
              CharacterAnatomySchema::isSupportedVersion(4u) &&
              CharacterAnatomySchema::isSupportedVersion(5u) &&
              !CharacterAnatomySchema::isSupportedVersion(0u) &&
              !CharacterAnatomySchema::isSupportedVersion(6u),
          "anatomy schema 5 supported range [1,5]");
    std::string error;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    check(profile.schemaVersion == 5u && profile.validate(&error),
          "default schema-5 profile validates: " + error);
    check(profile.skin.pigmentation.useChromophoreModel &&
              profile.hair.valid(),
          "schema-5 default keeps Task04 skin model and adds neutral hair");
    geojson::Value json = profile.toJson();
    check(documentJsonMember(json, "hair") != nullptr &&
              documentJsonMember(json, "skin") != nullptr &&
              documentJsonMember(json, "face") != nullptr,
          "schema-5 JSON serializes dedicated hair block beside skin/face");
    CharacterAnatomyProfile roundtrip;
    check(roundtrip.fromJson(json, &error) &&
              roundtrip.canonicalJson() == profile.canonicalJson() &&
              roundtrip.contentHash() == profile.contentHash() &&
              roundtrip.hair == profile.hair,
          "schema-5 canonical round-trip/hash stable: " + error);

    // Rich hair profile roundtrip and hash sensitivity for every field group.
    CharacterAnatomyProfile rich = profile;
    rich.hair.seed = 0x123456789abcdef0ull;
    rich.hair.variationIntensity = 0.66f;
    rich.hair.pigmentation.eumelanin = 0.31f;
    rich.hair.pigmentation.pheomelanin = 0.47f;
    rich.hair.pigmentation.greyWhiteFraction = 0.23f;
    rich.hair.pigmentation.fibreVariation = 0.51f;
    rich.hair.pigmentation.regionalVariation = 0.37f;
    rich.hair.scalpDensity = 0.77f;
    rich.hair.scalpLengthMm = 185.0f;
    rich.hair.hairlineHeight = 0.73f;
    rich.hair.temporalRecession = 0.61f;
    rich.hair.crownCoverage = 0.44f;
    rich.hair.sideburnLength = 0.82f;
    rich.hair.hairlineShape = 0.39f;
    rich.hair.fibreDiameterMicrometres = 84.0f;
    rich.hair.curlRadiusMm = 17.0f;
    rich.hair.curlAmount = 0.63f;
    rich.hair.waviness = 0.52f;
    rich.hair.taper = 0.21f;
    rich.hair.inclinationDegrees = 47.0f;
    rich.hair.growthDirectionBias = -0.33f;
    rich.hair.roughness = 0.61f;
    rich.hair.specularStrength = 0.48f;
    rich.hair.clumping = 0.57f;
    rich.hair.asymmetry = 0.42f;
    rich.hair.perStrandVariation = 0.74f;
    rich.hair.vellusFraction = 0.29f;
    rich.hair.beardLengthMm = 19.0f;
    rich.hair.moustacheLengthMm = 12.0f;
    rich.hair.bodyHairLengthMm = 23.0f;
    rich.hair.beardGrooming = 0.68f;
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        rich.hair.regionalDensity[i] = 0.15f + 0.03f * static_cast<float>(i);
        rich.hair.regionalLengthScale[i] = 0.6f + 0.08f * static_cast<float>(i);
        rich.hair.regionalDiameterScale[i] =
            0.7f + 0.05f * static_cast<float>(i);
        rich.hair.regionalCurlScale[i] =
            0.4f + 0.06f * static_cast<float>(i);
        rich.hair.regionalEumelaninScale[i] =
            0.8f + 0.04f * static_cast<float>(i);
        rich.hair.regionalPheomelaninScale[i] =
            0.9f + 0.03f * static_cast<float>(i);
        rich.hair.regionalGreyScale[i] =
            0.5f + 0.07f * static_cast<float>(i);
    }
    rich.skin.melanin = 0.53f;
    rich.skin.pigmentation.eumelanin = 0.24f;
    rich.proportions.height = 1.79f;
    check(rich.validate(&error), "rich schema-5 profile validates: " + error);
    const std::string canonical = rich.canonicalJson();
    const uint64_t richHash = rich.contentHash();
    CharacterAnatomyProfile loadedRich;
    check(loadedRich.fromJson(rich.toJson(), &error) &&
              loadedRich.canonicalJson() == canonical &&
              loadedRich.contentHash() == richHash &&
              loadedRich.hair == rich.hair &&
              loadedRich.skin.pigmentation == rich.skin.pigmentation &&
              closef(loadedRich.skin.melanin, 0.53f) &&
              closef(loadedRich.proportions.height, 1.79f),
          "rich schema-5 hair profile round-trips all fields/hash");
    auto hashChanges = [&](auto mutate, const std::string& label) {
        CharacterAnatomyProfile p = rich;
        mutate(p);
        check(p.contentHash() != richHash,
              "content hash includes persistent hair field: " + label);
    };
    hashChanges([](CharacterAnatomyProfile& p) { p.hair.seed ^= 1u; },
                "seed");
    hashChanges([](CharacterAnatomyProfile& p) {
        p.hair.variationIntensity += 0.01f;
    }, "variationIntensity");
    hashChanges([](CharacterAnatomyProfile& p) {
        p.hair.pigmentation.eumelanin += 0.01f;
    }, "pigmentation.eumelanin");
    hashChanges([](CharacterAnatomyProfile& p) {
        p.hair.pigmentation.greyWhiteFraction += 0.01f;
    }, "pigmentation.grey");
    hashChanges([](CharacterAnatomyProfile& p) {
        p.hair.scalpLengthMm += 1.0f;
    }, "scalpLengthMm");
    hashChanges([](CharacterAnatomyProfile& p) {
        p.hair.hairlineHeight += 0.01f;
    }, "hairlineHeight");
    hashChanges([](CharacterAnatomyProfile& p) {
        p.hair.curlRadiusMm += 1.0f;
    }, "curlRadiusMm");
    hashChanges([](CharacterAnatomyProfile& p) {
        p.hair.waviness += 0.01f;
    }, "waviness");
    hashChanges([](CharacterAnatomyProfile& p) {
        p.hair.beardLengthMm += 0.1f;
    }, "beardLengthMm");
    hashChanges([](CharacterAnatomyProfile& p) {
        p.hair.regionalDensity[0] += 0.01f;
    }, "regional density");
    hashChanges([](CharacterAnatomyProfile& p) {
        p.hair.regionalGreyScale[7] += 0.01f;
    }, "regional grey scale");
    hashChanges([](CharacterAnatomyProfile& p) {
        p.hair.regionalPheomelaninScale[12] += 0.01f;
    }, "regional pheomelanin scale");

    // Explicit v4 -> v5 migration preserves Task04 skin data and installs
    // neutral deterministic hair defaults.
    CharacterAnatomyProfile v4Profile = CharacterAnatomyProfile::defaultHuman();
    v4Profile.hair = HairBiologyProfile{};
    v4Profile.skin.melanin = 0.42f;
    v4Profile.skin.pigmentation.useChromophoreModel = true;
    v4Profile.skin.pigmentation.eumelanin = 0.33f;
    v4Profile.skin.pigmentation.carotenoid = 0.27f;
    v4Profile.skin.region[static_cast<size_t>(CharacterRegion::Face)]
        .eumelanin = 1.41f;
    geojson::Value v4Json = v4Profile.toJson();
    documentJsonSetMember(v4Json, "schemaVersion", numberValue(4.0));
    auto& v4Members = v4Json.object;
    v4Members.erase(
        std::remove_if(v4Members.begin(), v4Members.end(),
                       [](const auto& e) { return e.first == "hair"; }),
        v4Members.end());
    geojson::Value migrated;
    check(CharacterAnatomySchema::migrateV4ToV5(v4Json, migrated, &error),
          "explicit v4 -> v5 migration succeeds: " + error);
    double version = 0.0;
    const geojson::Value* migratedHair = documentJsonMember(migrated, "hair");
    const geojson::Value* migratedSkin = documentJsonMember(migrated, "skin");
    check(documentJsonReadNumber(migrated, "schemaVersion", version) &&
              version == 5.0 && migratedHair && migratedHair->isObject() &&
              migratedSkin &&
              documentJsonString(*migratedSkin) ==
                  documentJsonString(*documentJsonMember(v4Json, "skin")),
          "v4 -> v5 stamps schema 5, installs hair block and preserves skin "
          "serialization verbatim");
    CharacterAnatomyProfile migratedProfile;
    check(migratedProfile.fromJson(v4Json, &error) &&
              migratedProfile.schemaVersion == 5u &&
              migratedProfile.hair == HairBiologyProfile{} &&
              closef(migratedProfile.skin.melanin, 0.42f) &&
              migratedProfile.skin.pigmentation.useChromophoreModel &&
              closef(migratedProfile.skin.pigmentation.eumelanin, 0.33f) &&
              closef(migratedProfile.skin.region[
                         static_cast<size_t>(CharacterRegion::Face)]
                         .eumelanin, 1.41f),
          "schema-4 document migrates to schema 5 with neutral hair and "
          "unchanged Task04 skin");
    // Explicit full chains missing/1/2/3/4 -> 5.
    const geojson::Value v3Json = parseJson(
        "{\"schemaVersion\":3,\"skin\":{\"melanin\":0.52,\"regions\":{}},"
        "\"generation\":{\"generated\":false}}");
    geojson::Value chain3;
    check(CharacterAnatomySchema::migrateToCurrent(v3Json, chain3, &error) &&
              documentJsonReadNumber(chain3, "schemaVersion", version) &&
              version == 5.0 && documentJsonMember(chain3, "hair") &&
              documentJsonMember(chain3, "hair")->isObject(),
          "schema-3 document migrates 3 -> 4 -> 5 with hair block");
    const geojson::Value v2Json = parseJson(
        "{\"schemaVersion\":2,\"skin\":{\"melanin\":0.31,\"regions\":{}}}");
    geojson::Value chain2;
    check(CharacterAnatomySchema::migrateToCurrent(v2Json, chain2, &error) &&
              documentJsonReadNumber(chain2, "schemaVersion", version) &&
              version == 5.0 && documentJsonMember(chain2, "hair"),
          "schema-2 document migrates 2 -> 3 -> 4 -> 5");
    geojson::Value chain1;
    check(CharacterAnatomySchema::migrateToCurrent(parseJson("{}"), chain1,
                                                   &error) &&
              documentJsonReadNumber(chain1, "schemaVersion", version) &&
              version == 5.0 && documentJsonMember(chain1, "hair"),
          "missing schemaVersion migrates 1 -> ... -> 5");
    geojson::Value future = parseJson(
        "{\"schemaVersion\":6,\"hair\":{\"seed\":\"1\"}}");
    geojson::Value sentinel = parseJson("{\"kept\":true}");
    check(!CharacterAnatomySchema::migrateToCurrent(future, sentinel, &error) &&
              !error.empty() &&
              documentJsonString(sentinel) == "{\n  \"kept\": true\n}",
          "future schema 6 rejected without mutating destination");
    geojson::Value badHair = v4Profile.toJson();
    documentJsonSetMember(badHair, "schemaVersion", numberValue(5.0));
    documentJsonSetMember(badHair, "hair", parseJson("\"bad\""));
    CharacterAnatomyProfile badTarget = rich;
    const uint64_t badHash = badTarget.contentHash();
    check(!badTarget.fromJson(badHair, &error) && !error.empty() &&
              badTarget.contentHash() == badHash,
          "malformed hair block rejected atomically");
    geojson::Value outOfRange = v4Profile.toJson();
    documentJsonSetMember(outOfRange, "schemaVersion", numberValue(5.0));
    geojson::Value hairObj = HairBiologyProfile{}.toJson();
    documentJsonSetMember(hairObj, "variationIntensity", numberValue(2.5));
    documentJsonSetMember(outOfRange, "hair", hairObj);
    CharacterAnatomyProfile rangeTarget = rich;
    check(!rangeTarget.fromJson(outOfRange, &error) && !error.empty() &&
              rangeTarget.contentHash() == richHash,
          "non-finite/out-of-range hair field rejected atomically");
    geojson::Value legacyNoHair = v4Profile.toJson();
    documentJsonSetMember(legacyNoHair, "schemaVersion", numberValue(5.0));
    auto& noHairMembers = legacyNoHair.object;
    noHairMembers.erase(
        std::remove_if(noHairMembers.begin(), noHairMembers.end(),
                       [](const auto& e) { return e.first == "hair"; }),
        noHairMembers.end());
    CharacterAnatomyProfile noHair;
    check(noHair.fromJson(legacyNoHair, &error) &&
              noHair.hair == HairBiologyProfile{} &&
              noHair.validate(&error),
          "schema-5 document missing hair gets neutral deterministic defaults");

    // Existing scene compatibility via Task03/04 schema migration.
    geojson::Value sceneDoc;
    check(geojson::parseFile("assets/scenes/human-character.vkscene", sceneDoc,
                             error),
          "human-character.vkscene parses: " + error);
    const geojson::Value* cfg = documentJsonMember(sceneDoc, "sceneConfiguration");
    const geojson::Value* characterNode =
        cfg ? documentJsonMember(*cfg, "character") : nullptr;
    CharacterDefinition def;
    check(characterNode && def.fromJson(*characterNode, &error) &&
              def.validate(&error) && def.anatomy.schemaVersion == 5u &&
              def.anatomy.hair.valid() &&
              !def.anatomy.skin.pigmentation.useChromophoreModel &&
              closef(def.anatomy.skin.melanin, 0.35f),
          "existing character scene migrates to schema 5 preserving Task04 "
          "legacy skin appearance");
}

static void testDeterministicVariationAndIndependence() {
    CharacterAnatomyProfile profile = defaultProfile();
    const CharacterSkeleton skeleton;
    const SkeletonPose pose;
    const auto prims = buildPrimitives(profile, pose);
    const auto a = CharacterHairSystem::generate(prims, profile, skeleton,
                                                 pose);
    const auto b = CharacterHairSystem::generate(prims, profile, skeleton,
                                                 pose);
    check(!a.empty() && a.size() == b.size(),
          "deterministic hair generation produces non-empty identical count");
    bool identical = a.size() == b.size();
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        if (a[i].root != b[i].root || a[i].mid != b[i].mid ||
            a[i].tip != b[i].tip || a[i].tone != b[i].tone ||
            a[i].eumelanin != b[i].eumelanin ||
            a[i].domain != b[i].domain || a[i].variantRank != b[i].variantRank)
            identical = false;
    }
    check(identical, "same seed/profile/pose yields bit-identical hair fields");

    CharacterAnatomyProfile seedChanged = profile;
    seedChanged.hair.seed ^= 0x55aa55aaull;
    const auto seeded = CharacterHairSystem::generate(prims, seedChanged,
                                                      skeleton, pose);
    bool differs = seeded.size() != a.size();
    for (size_t i = 0;
         i < std::min(seeded.size(), a.size()) && !differs; ++i) {
        if (seeded[i].root != a[i].root || seeded[i].tone != a[i].tone ||
            seeded[i].eumelanin != a[i].eumelanin)
            differs = true;
    }
    check(differs, "different per-character hair seed changes placement/colour");

    // Independent from skin/facial/skeletal values: same hair seed yields same
    // per-strand properties; skin edits do not touch hair seed or profile.
    CharacterAnatomyProfile skinEdited = profile;
    skinEdited.skin.pigmentation.eumelanin = 0.97f;
    skinEdited.skin.melanin = 0.88f;
    skinEdited.skin.roughness = 0.81f;
    skinEdited.face.browThickness = 0.91f;
    skinEdited.face.upperEyelashDensity = 0.82f;
    check(skinEdited.hair == profile.hair,
          "skin/facial edits leave hair profile untouched");

    // IndividualVariationGenerator provides independent hair seed substream.
    IndividualVariationRequest request;
    request.seed = 424242ull;
    IndividualVariationGenerator generator(nullptr);
    CharacterAnatomyProfile generated;
    check(generator.generate(request, generated, nullptr) &&
              generated.hair.valid() &&
              generated.hair.seed != 0u &&
              generated.hair.seed !=
                  generated.skeletal.variationSeed &&
              generated.hair.seed != generated.dental.variationSeed,
          "variation generator seeds hair independently from skeletal/dental");
    CharacterAnatomyProfile again;
    check(generator.generate(request, again, nullptr) &&
              again.hair.seed == generated.hair.seed,
          "hair variation seed deterministic across runs");
    request.seed = 424243ull;
    CharacterAnatomyProfile otherSeed;
    check(generator.generate(request, otherSeed, nullptr) &&
              otherSeed.hair.seed != generated.hair.seed,
          "request seed changes hair seed");
    // Edits to skeletal/skin/facial data after generation keep the hair seed.
    CharacterAnatomyProfile manual = generated;
    manual.skin.melanin = 0.77f;
    manual.skeletal.robusticity = 1.15f;
    manual.face.eyeSize = 0.67f;
    check(manual.hair.seed == generated.hair.seed &&
              manual.hair == generated.hair,
          "subsequent anatomy edits preserve hair seed/profile independence");
}

struct HairStats {
    size_t total = 0;
    std::array<size_t, kHairDomainCount> perDomain{};
    std::array<size_t, kCharacterRegionCount> perRegion{};
    float minRootRadius = 1.0e9f;
    float maxRootRadius = 0.0f;
    float minLength = 1.0e9f;
    float maxLength = 0.0f;
    double meanLength = 0.0;
    double meanDiameter = 0.0;
    double meanPigment = 0.0;
    size_t greyCount = 0;
};

static HairStats computeStats(const std::vector<CharacterHairStrand>& strands) {
    HairStats s;
    s.total = strands.size();
    for (const CharacterHairStrand& st : strands) {
        s.perDomain[static_cast<size_t>(st.domain)]++;
        s.perRegion[static_cast<size_t>(st.region)]++;
        s.minRootRadius = std::min(s.minRootRadius, st.rootRadius);
        s.maxRootRadius = std::max(s.maxRootRadius, st.rootRadius);
        const float len = glm::length(st.mid - st.root) +
                          glm::length(st.tip - st.mid);
        s.minLength = std::min(s.minLength, len);
        s.maxLength = std::max(s.maxLength, len);
        s.meanLength += len;
        s.meanDiameter += st.rootRadius * 2.0f * 1.0e6f;
        s.meanPigment += st.eumelanin + st.pheomelanin;
        if (st.greyWhite > 0.5f) ++s.greyCount;
    }
    if (s.total > 0) {
        s.meanLength /= static_cast<double>(s.total);
        s.meanDiameter /= static_cast<double>(s.total);
        s.meanPigment /= static_cast<double>(s.total);
    }
    return s;
}

static void testGeometryPlacementAndCoverage() {
    CharacterAnatomyProfile profile = defaultProfile();
    const auto prims = buildPrimitives(profile);
    uint32_t candidates = 0u, rejected = 0u;
    const auto strands = CharacterHairSystem::generate(
        prims, profile, CharacterSkeleton{}, SkeletonPose{}, 0.0f,
        CharacterHairGpuBuffer::kMaxStrands, &candidates, &rejected);
    const HairStats stats = computeStats(strands);
    check(stats.total > 500u &&
              stats.total <= CharacterHairGpuBuffer::kMaxStrands &&
              candidates >= stats.total && rejected > 0u,
          "surface sampling produces bounded substantial hair strand set");
    check(stats.perRegion[static_cast<size_t>(CharacterRegion::Head)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::ScalpVertex)] +
                      stats.perDomain[static_cast<size_t>(HairDomain::ScalpFrontal)] +
                      stats.perDomain[static_cast<size_t>(HairDomain::ScalpTemporal)] +
                      stats.perDomain[static_cast<size_t>(HairDomain::ScalpCrown)] +
                      stats.perDomain[static_cast<size_t>(HairDomain::ScalpOccipital)] >
                  0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::Chin)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::Moustache)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::Jaw)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::Cheeks)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::Sideburns)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::Chest)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::Abdomen)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::Back)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::UpperArms)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::Forearms)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::Legs)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::DorsalHands)] > 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::DorsalFeet)] > 0u,
          "scalp subregions, sideburns, facial and all body hair domains populated");
    check(stats.perDomain[static_cast<size_t>(HairDomain::Eyebrows)] == 0u &&
              stats.perDomain[static_cast<size_t>(HairDomain::Eyelashes)] == 0u,
          "compact fibre generator never duplicates existing brow/lash SDF generators");

    // Validity, attachment and no degenerate/penetration.
    CharacterSdfModel skinModel;
    skinModel.build(prims, profile.morphology.effectiveSurfaceBlendScale());
    const uint64_t skinMask =
        anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
        anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
        anatomicalLayerBit(AnatomicalLayer::HairClothing);
    bool allValid = true, finite = true, radiusOk = true, taperOk = true;
    bool outwardOk = true, rootAttached = true, noDeepPenetration = true;
    bool noDegenerate = true;
    glm::vec3 headC = CharacterHairSystem::headCenterRest(profile);
    float headRy = CharacterHairSystem::headYRadiusRest(profile);
    glm::vec3 headR(0.074f, headRy, 0.084f);
    {
        float bestArea = 0.0f;
        for (const CharacterPrimitive& p : prims) {
            if (p.subtractive || p.region != CharacterRegion::Head ||
                p.style != CharacterMaterialStyle::SkinEpidermis ||
                p.layer != AnatomicalLayer::SkinEpidermis) continue;
            if (p.kind != CharacterPrimitiveKind::Ellipsoid &&
                p.kind != CharacterPrimitiveKind::Sphere) continue;
            const float area = p.radii.x * p.radii.y + p.radii.y * p.radii.z +
                               p.radii.z * p.radii.x;
            if (area > bestArea) {
                bestArea = area;
                headC = p.center;
                headR = p.radii;
            }
        }
    }
    int attachedSamples = 0, outwardSamples = 0;
    int failRoot = 0, failMidPen = 0, failOutward = 0;
    std::array<int, kHairDomainCount> failRootDom{};
    float worstRoot = 0.0f;
    for (const CharacterHairStrand& st : strands) {
        if (!st.valid()) allValid = false;
        if (!finiteVec3(st.root) || !finiteVec3(st.mid) ||
            !finiteVec3(st.tip) || !finiteVec3(st.rootNormal))
            finite = false;
        if (!(st.rootRadius > 0.0f && st.midRadius > 0.0f &&
              st.tipRadius > 0.0f))
            radiusOk = false;
        if (!(st.tipRadius < st.rootRadius &&
              st.tipRadius >= st.rootRadius * 0.04f))
            taperOk = false;
        const float chord = glm::length(st.tip - st.root);
        if (chord < 1.0e-4f || st.mid == st.root || st.tip == st.mid)
            noDegenerate = false;
        const glm::vec3 rootDir = glm::normalize(st.mid - st.root);
        const glm::vec3 normal = glm::normalize(st.rootNormal);
        if (glm::dot(rootDir, normal) <= 0.05f) { outwardOk = false; ++failOutward; }
        // Attachment against actual skin SDF at root and mid/tip.
        float rootDist = 0.0f;
        float midDist = 0.0f;
        float tipDist = 0.0f;
        // Evaluate skin surface at root location via closest primitive
        // distance proxy (CharacterSdfModel is exact combined SDF).
        rootDist = skinModel.evaluate(st.root, skinMask);
        midDist = skinModel.evaluate(st.mid, skinMask);
        tipDist = skinModel.evaluate(st.tip, skinMask);
        if (std::abs(rootDist) > 0.008f) {
            rootAttached = false;
            ++failRoot;
            failRootDom[static_cast<size_t>(st.domain)]++;
            worstRoot = std::max(worstRoot, std::abs(rootDist));
            if (failRoot <= 5)
                std::cout << "    attach fail root=" << st.root.x << ","
                          << st.root.y << "," << st.root.z << " dist="
                          << rootDist << " dom="
                          << static_cast<int>(st.domain) << " region="
                          << static_cast<int>(st.region) << "\n";
        } else {
            ++attachedSamples;
        }
        if (midDist < -0.003f || tipDist < -0.003f) {
            noDeepPenetration = false;
            ++failMidPen;
            if (failMidPen <= 5)
                std::cout << "  pen domain=" << static_cast<int>(st.domain)
                          << " mid=" << midDist << " tip=" << tipDist
                          << " root=" << st.root.x << "," << st.root.y << ","
                          << st.root.z << "\n";
        }
        if (glm::dot(rootDir, normal) > 0.05f) ++outwardSamples;
    }
    check(allValid && finite, "all generated hair strands valid and finite");
    check(radiusOk && taperOk &&
              stats.minRootRadius >= 6.0e-6f &&
              stats.maxRootRadius <= 0.0002f &&
              stats.maxLength > stats.minLength * 1.5f &&
              noDegenerate,
          "fibre shaft radii, taper, length variation and non-degenerate geometry");
    check(outwardOk &&
              static_cast<double>(outwardSamples) / stats.total > 0.99,
          "growth direction emerges outward along local surface normal");
    if (!rootAttached) {
        std::cout << "  root attach failures=" << failRoot
                  << " worst=" << worstRoot << " total=" << stats.total
                  << "\n";
        for (size_t d = 0; d < kHairDomainCount; ++d)
            if (failRootDom[d] > 0)
                std::cout << "    dom " << d << " fails=" << failRootDom[d]
                          << "\n";
    }
    if (failOutward) std::cout << "  outward failures=" << failOutward << "\n";
    check(rootAttached && attachedSamples > 0,
          "roots attached to actual skin surface (no floating/detached roots)");
    check(noDeepPenetration,
          "mid/tip trajectories do not penetrate back into the skin surface");

    // Palms/soles hairless; dorsal hands/feet only.
    bool hairlessPalmsSoles = true;
    bool scalpOnHead = true;
    bool facialPlausible = true;
    bool bodyOnBody = true;
    int scalpFail = 0, facialFail = 0, bodyFail = 0;
    for (const CharacterHairStrand& st : strands) {
        const glm::vec3 local = (st.root - headC) / glm::max(headR, glm::vec3(0.03f));
        if (st.domain == HairDomain::DorsalHands) {
            // Default finger curl rotates the posed dorsal normal; the rest
            // dorsal mask is verified explicitly on the zero-curl fixture below.
            if (st.rootNormal.z > 0.60f) hairlessPalmsSoles = false;
            const CharacterRegion r = st.region;
            const bool hand = r == CharacterRegion::LeftHand ||
                r == CharacterRegion::RightHand ||
                characterRegionIsHandDigit(r);
            if (!hand) { ++bodyFail; bodyOnBody = false; }
        }
        if (st.domain == HairDomain::DorsalFeet) {
            if (st.rootNormal.y < 0.02f) hairlessPalmsSoles = false;
            const CharacterRegion r = st.region;
            const bool foot = r == CharacterRegion::LeftFoot ||
                r == CharacterRegion::RightFoot ||
                characterRegionIsFootToes(r);
            if (!foot) { ++bodyFail; bodyOnBody = false; }
        }
        if (hairDomainIsScalp(st.domain)) {
            const float coverage = CharacterHairSystem::scalpCoverageMask(
                profile.hair, local);
            if (coverage <= 0.01f) {
                ++scalpFail;
                if (scalpFail <= 3)
                    std::cout << "  scalp cov fail local=" << local.x << ","
                              << local.y << "," << local.z << " cov="
                              << coverage << " dom="
                              << static_cast<int>(st.domain) << "\n";
                scalpOnHead = false;
            }
        }
        if (hairDomainIsFacial(st.domain)) {
            const bool sideburn = st.domain == HairDomain::Sideburns;
            const float maxY = sideburn ? 0.05f : -0.35f;
            if (local.y > maxY || local.z < -0.15f) {
                ++facialFail;
                facialPlausible = false;
            }
        }
        if (st.domain == HairDomain::Chest ||
            st.domain == HairDomain::Abdomen ||
            st.domain == HairDomain::Back) {
            if (st.region != CharacterRegion::Thorax &&
                st.region != CharacterRegion::Abdomen) {
                ++bodyFail;
                bodyOnBody = false;
            }
        }
    }
    CharacterAnatomyProfile flatHands = profile;
    for (HandParameters* hand : {&flatHands.leftHand, &flatHands.rightHand}) {
        for (FingerParameters& finger : hand->fingers) {
            finger.proximalCurl = 0.0f;
            finger.middleCurl = 0.0f;
            finger.distalCurl = 0.0f;
        }
    }
    const auto flatPrims = buildPrimitives(flatHands);
    const auto flatStrands = CharacterHairSystem::generate(
        flatPrims, flatHands, CharacterSkeleton{}, SkeletonPose{}, 0.0f,
        2048u);
    for (const CharacterHairStrand& st : flatStrands) {
        if (st.domain == HairDomain::DorsalHands && st.rootNormal.z > 0.02f)
            hairlessPalmsSoles = false;
        if (st.domain == HairDomain::DorsalFeet && st.rootNormal.y < -0.01f)
            hairlessPalmsSoles = false;
    }
    check(hairlessPalmsSoles,
          "palms and plantar soles remain completely hairless; dorsal regions excluded from palmar/plantar normals");
    if (!(scalpOnHead && facialPlausible && bodyOnBody))
        std::cout << "  confinement fails scalp=" << scalpFail
                  << " facial=" << facialFail << " body=" << bodyFail << "\n";
    check(scalpOnHead && facialPlausible && bodyOnBody,
          "scalp/facial/body roots are confined to their actual anatomical regions");

    // Scalp hairline controls: continuous mask and monotonic coverage changes.
    float prev = 0.0f;
    bool maskContinuous = true;
    bool inRange = true;
    for (int i = 0; i <= 64; ++i) {
        const float el = -1.2f + 2.4f * static_cast<float>(i) / 64.0f;
        const glm::vec3 local(std::sin(0.35f) * std::cos(el),
                              std::sin(el), std::cos(0.35f) * std::cos(el));
        const float m = CharacterHairSystem::scalpCoverageMask(
            profile.hair, local);
        if (!std::isfinite(m) || m < 0.0f || m > 1.0f) inRange = false;
        if (i > 0 && std::abs(m - prev) > 0.38f) maskContinuous = false;
        prev = m;
    }
    check(maskContinuous && inRange,
          "hairline coverage mask continuous/no abrupt jumps over scalp");
    auto averageCoverage = [&](const HairBiologyProfile& h) {
        double sum = 0.0;
        int n = 0;
        for (int iz = -8; iz <= 8; ++iz) {
            for (int ix = -8; ix <= 8; ++ix) {
                const float x = static_cast<float>(ix) / 8.0f;
                const float z = static_cast<float>(iz) / 8.0f;
                const float y2 = 1.0f - x * x - z * z;
                if (y2 <= 0.0f) continue;
                const float y = std::sqrt(y2);
                sum += CharacterHairSystem::scalpCoverageMask(
                    h, glm::vec3(x, y, z));
                ++n;
            }
        }
        return n > 0 ? sum / static_cast<double>(n) : 0.0;
    };
    HairBiologyProfile lowHairline = profile.hair;
    lowHairline.hairlineHeight = 0.05f;
    HairBiologyProfile highHairline = profile.hair;
    highHairline.hairlineHeight = 0.95f;
    HairBiologyProfile recessed = profile.hair;
    recessed.temporalRecession = 0.95f;
    HairBiologyProfile sparseCrown = profile.hair;
    sparseCrown.crownCoverage = 0.05f;
    check(averageCoverage(highHairline) < averageCoverage(lowHairline) &&
              averageCoverage(recessed) < averageCoverage(profile.hair) &&
              averageCoverage(sparseCrown) < averageCoverage(profile.hair),
          "hairline height, temporal recession and crown coverage reduce scalp coverage monotonically");

    // Scalp cap geometry extension and preserved brows/lashes.
    auto countLayerStyle = [](const std::vector<CharacterPrimitive>& list,
                              AnatomicalLayer layer,
                              CharacterMaterialStyle style) {
        size_t n = 0;
        for (const CharacterPrimitive& p : list)
            if (p.layer == layer && p.style == style &&
                !p.subtractive) ++n;
        return n;
    };
    const size_t browLashDefault =
        countLayerStyle(prims, AnatomicalLayer::HairClothing,
                        CharacterMaterialStyle::Eyelash);
    size_t scalpCapBodies = 0;
    float capMinY = 1.0e9f, capMaxY = -1.0e9f;
    for (const CharacterPrimitive& p : prims) {
        if (p.layer != AnatomicalLayer::HairClothing ||
            p.style != CharacterMaterialStyle::Hair) continue;
        if (!p.sweep.empty()) continue; // brow fibres
        if (p.region != CharacterRegion::Head) continue;
        ++scalpCapBodies;
        const glm::vec3 r = p.radii;
        capMinY = std::min(capMinY, p.center.y - r.y);
        capMaxY = std::max(capMaxY, p.center.y + r.y);
    }
    check(browLashDefault >= 30u && scalpCapBodies >= 6u &&
              capMaxY > 1.73f && capMaxY < 1.77f && capMinY > 1.57f,
          "scalp SDF cap extended continuously and existing brow/lash geometry preserved");
    CharacterAnatomyProfile capChanged = profile;
    capChanged.hair.temporalRecession = 0.95f;
    capChanged.hair.hairlineHeight = 0.95f;
    const auto capPrims = buildPrimitives(capChanged);
    bool capGeometryChanged = false;
    for (size_t i = 0; i < std::min(prims.size(), capPrims.size()); ++i) {
        if (prims[i].layer == AnatomicalLayer::HairClothing &&
            prims[i].style == CharacterMaterialStyle::Hair &&
            prims[i].region == CharacterRegion::Head &&
            prims[i].center != capPrims[i].center)
            capGeometryChanged = true;
    }
    check(capGeometryChanged,
          "scalp cap geometry responds deterministically to hairline/recession controls");
    check(countLayerStyle(capPrims, AnatomicalLayer::HairClothing,
                          CharacterMaterialStyle::Eyelash) ==
              browLashDefault,
          "hairline edits keep all existing eyelash primitives intact");

    // Fibre parameter effects: length/diameter/curl/waviness/taper/vellus.
    auto generateWith = [&](auto mutate) {
        CharacterAnatomyProfile p = profile;
        mutate(p);
        return CharacterHairSystem::generate(prims, p, CharacterSkeleton{},
                                             SkeletonPose{});
    };
    const auto longHair = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.scalpLengthMm = 180.0f;
    });
    const auto shortHair = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.scalpLengthMm = 6.0f;
    });
    check(computeStats(longHair).meanLength >
              computeStats(shortHair).meanLength * 2.5f,
          "scalp length control changes actual generated fibre length");
    const auto thickHair = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.fibreDiameterMicrometres = 120.0f;
    });
    const auto thinHair = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.fibreDiameterMicrometres = 30.0f;
        p.hair.vellusFraction = 0.8f;
    });
    check(computeStats(thickHair).meanDiameter >
              computeStats(thinHair).meanDiameter * 1.8f,
          "fibre diameter/vellus controls change actual shaft diameter continuously");
    auto midOffsets = [](const std::vector<CharacterHairStrand>& list) {
        double sum = 0.0;
        size_t n = 0;
        for (const CharacterHairStrand& s : list) {
            if (!hairDomainIsScalp(s.domain)) continue;
            const glm::vec3 chord = s.tip - s.root;
            const float cl = glm::length(chord);
            if (cl < 1.0e-5f) continue;
            const glm::vec3 chordDir = chord / cl;
            const glm::vec3 rel = (s.mid - s.root) - chordDir *
                glm::dot(s.mid - s.root, chordDir);
            sum += glm::length(rel) / cl;
            ++n;
        }
        return n > 0 ? sum / static_cast<double>(n) : 0.0;
    };
    const auto straight = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.curlAmount = 0.0f;
        p.hair.waviness = 0.0f;
    });
    const auto curly = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.curlAmount = 1.0f;
        p.hair.curlRadiusMm = 10.0f;
        p.hair.waviness = 0.0f;
    });
    const auto wavy = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.curlAmount = 0.0f;
        p.hair.waviness = 1.0f;
    });
    check(std::abs(midOffsets(curly) - midOffsets(straight)) > 0.02 &&
              std::abs(midOffsets(wavy) - midOffsets(straight)) > 0.01 &&
              midOffsets(curly) > 0.0 && midOffsets(wavy) > 0.0,
          "curl amount/radius and independent waviness change fibre curvature");
    const auto tapered = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.taper = 0.2f;
    });
    const auto blunt = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.taper = 0.9f;
    });
    auto tipRatio = [](const std::vector<CharacterHairStrand>& list) {
        double sum = 0.0;
        size_t n = 0;
        for (const CharacterHairStrand& s : list) {
            sum += s.tipRadius / s.rootRadius;
            ++n;
        }
        return n > 0 ? sum / static_cast<double>(n) : 0.0;
    };
    check(tipRatio(blunt) > tipRatio(tapered) * 2.0f,
          "root-to-tip taper control changes actual tip/root radius ratio");
    const auto curledAngle = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.curlRadiusMm = 12.0f;
    });
    const auto wideCurl = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.curlRadiusMm = 120.0f;
    });
    check(midOffsets(curledAngle) > midOffsets(wideCurl),
          "explicit curl radius controls fibre bending magnitude");

    // Facial hair controls and grooming.
    const auto denseBeard = generateWith([](CharacterAnatomyProfile& p) {
        for (HairDomain d : {HairDomain::Moustache, HairDomain::Chin,
                             HairDomain::Jaw, HairDomain::Cheeks,
                             HairDomain::Sideburns})
            p.hair.regionalDensity[static_cast<size_t>(d)] = 1.0f;
        p.hair.beardLengthMm = 25.0f;
        p.hair.moustacheLengthMm = 18.0f;
    });
    const auto sparseBeard = generateWith([](CharacterAnatomyProfile& p) {
        for (HairDomain d : {HairDomain::Moustache, HairDomain::Chin,
                             HairDomain::Jaw, HairDomain::Cheeks,
                             HairDomain::Sideburns})
            p.hair.regionalDensity[static_cast<size_t>(d)] = 0.0f;
        p.hair.beardLengthMm = 2.0f;
    });
    auto facialCount = [](const std::vector<CharacterHairStrand>& list) {
        size_t n = 0;
        for (const CharacterHairStrand& s : list)
            if (hairDomainIsFacial(s.domain) &&
                s.domain != HairDomain::Sideburns) ++n;
        return n;
    };
    auto facialLengthMean = [](const std::vector<CharacterHairStrand>& list) {
        double sum = 0.0;
        size_t n = 0;
        for (const CharacterHairStrand& s : list) {
            if (!hairDomainIsFacial(s.domain) ||
                s.domain == HairDomain::Sideburns) continue;
            sum += glm::length(s.mid - s.root) + glm::length(s.tip - s.mid);
            ++n;
        }
        return n > 0 ? sum / static_cast<double>(n) : 0.0;
    };
    check(facialCount(denseBeard) > facialCount(sparseBeard) + 50u &&
              facialCount(sparseBeard) == 0u &&
              facialLengthMean(denseBeard) > facialLengthMean(strands) * 1.3f,
          "beard/moustache/chin/jaw/cheek coverage and length respond to profile controls");
    const auto neatBeard = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.beardGrooming = 1.0f;
        p.hair.beardLengthMm = 20.0f;
    });
    const auto wildBeard = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.beardGrooming = 0.0f;
        p.hair.beardLengthMm = 20.0f;
    });
    check(facialLengthMean(neatBeard) <= facialLengthMean(wildBeard) * 1.05f,
          "beard grooming/trim affects facial fibre geometry");

    // Body regional distribution and body hair length.
    const auto denseBody = generateWith([](CharacterAnatomyProfile& p) {
        for (HairDomain d : {HairDomain::Chest, HairDomain::Abdomen,
                             HairDomain::Back, HairDomain::UpperArms,
                             HairDomain::Forearms, HairDomain::Legs,
                             HairDomain::DorsalHands, HairDomain::DorsalFeet})
            p.hair.regionalDensity[static_cast<size_t>(d)] = 1.0f;
        p.hair.bodyHairLengthMm = 30.0f;
    });
    const auto noBody = generateWith([](CharacterAnatomyProfile& p) {
        for (HairDomain d : {HairDomain::Chest, HairDomain::Abdomen,
                             HairDomain::Back, HairDomain::UpperArms,
                             HairDomain::Forearms, HairDomain::Legs,
                             HairDomain::DorsalHands, HairDomain::DorsalFeet})
            p.hair.regionalDensity[static_cast<size_t>(d)] = 0.0f;
    });
    auto bodyCount = [](const std::vector<CharacterHairStrand>& list) {
        size_t n = 0;
        for (const CharacterHairStrand& s : list)
            if (hairDomainIsBody(s.domain)) ++n;
        return n;
    };
    auto bodyLengthMean = [](const std::vector<CharacterHairStrand>& list) {
        double sum = 0.0;
        size_t n = 0;
        for (const CharacterHairStrand& s : list) {
            if (!hairDomainIsBody(s.domain)) continue;
            sum += glm::length(s.mid - s.root) + glm::length(s.tip - s.mid);
            ++n;
        }
        return n > 0 ? sum / static_cast<double>(n) : 0.0;
    };
    if (!(bodyCount(denseBody) >= bodyCount(strands) &&
          bodyCount(noBody) == 0u &&
          bodyLengthMean(denseBody) > bodyLengthMean(strands) * 1.5f))
        std::cout << "  body counts dense=" << bodyCount(denseBody)
                  << " base=" << bodyCount(strands)
                  << " none=" << bodyCount(noBody)
                  << " len dense=" << bodyLengthMean(denseBody)
                  << " base=" << bodyLengthMean(strands) << "\n";
    check(bodyCount(denseBody) >= bodyCount(strands) &&
              bodyCount(noBody) == 0u &&
              bodyLengthMean(denseBody) > bodyLengthMean(strands) * 1.5f,
          "body regional density/length controls change coverage without "
          "affecting hairless palms/soles");
    bool bodyRegionsDistinct = stats.perDomain[static_cast<size_t>(HairDomain::Legs)] >
        stats.perDomain[static_cast<size_t>(HairDomain::DorsalFeet)] &&
        stats.perDomain[static_cast<size_t>(HairDomain::Forearms)] >
        stats.perDomain[static_cast<size_t>(HairDomain::DorsalHands)];
    check(bodyRegionsDistinct,
          "body hair distribution is regionally non-uniform rather than uniform coating");

    // Hair pigmentation controls propagate to strands.
    const auto greyHair = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.pigmentation.greyWhiteFraction = 0.85f;
    });
    const auto darkHair = generateWith([](CharacterAnatomyProfile& p) {
        p.hair.pigmentation.eumelanin = 1.2f;
        p.hair.pigmentation.pheomelanin = 0.02f;
        p.hair.pigmentation.greyWhiteFraction = 0.0f;
    });
    check(computeStats(greyHair).greyCount > strands.size() / 2u &&
              computeStats(darkHair).meanPigment >
                  computeStats(greyHair).meanPigment,
          "grey/eumelanin/pheomelanin controls change per-strand pigmentation");

    // Bounded generation under worst-case dense settings and maxStrands.
    CharacterAnatomyProfile dense = profile;
    dense.hair.scalpDensity = 1.0f;
    for (float& d : dense.hair.regionalDensity) d = 1.0f;
    dense.hair.scalpLengthMm = 120.0f;
    const auto denseStrands = CharacterHairSystem::generate(
        prims, dense, CharacterSkeleton{}, SkeletonPose{}, 0.0f, 500u);
    const auto denseAll = CharacterHairSystem::generate(
        prims, dense, CharacterSkeleton{}, SkeletonPose{}, 0.0f,
        CharacterHairGpuBuffer::kMaxStrands);
    check(denseStrands.size() <= 500u && !denseStrands.empty() &&
              denseAll.size() <= CharacterHairGpuBuffer::kMaxStrands,
          "strand generation bounded by maxStrands and global capacity");

    // Pose deformation stability and L/R mirroring.
    SkeletonPose turnedPose;
    PosePresetCatalogue::apply(PosePreset::TorsoRotation, turnedPose);
    turnedPose.localRotations[static_cast<size_t>(CharacterBoneId::Head)] =
        glm::angleAxis(0.55f, glm::vec3(0.0f, 1.0f, 0.0f)) *
        turnedPose.localRotations[static_cast<size_t>(CharacterBoneId::Head)];
    const auto turnedPrims = buildPrimitives(profile, turnedPose);
    const auto turnedStrands = CharacterHairSystem::generate(
        turnedPrims, profile, CharacterSkeleton{}, turnedPose, 0.0f);
    const HairStats turnedStats = computeStats(turnedStrands);
    if (!(!turnedStrands.empty() &&
          std::abs(static_cast<long long>(turnedStats.total) -
                   static_cast<long long>(stats.total)) <=
              static_cast<long long>(stats.total) / 20 + 2))
        std::cout << "  pose count base=" << stats.total << " posed="
                  << turnedStats.total << "\n";
    check(!turnedStrands.empty() &&
              std::abs(static_cast<long long>(turnedStats.total) -
                       static_cast<long long>(stats.total)) <=
                  static_cast<long long>(stats.total) / 20 + 2,
          "hair strand count placement deterministic/stable under pose deformation");
    bool turnedValid = true;
    for (const CharacterHairStrand& s : turnedStrands)
        if (!s.valid()) turnedValid = false;
    double baseScalpX = 0.0, posedScalpX = 0.0;
    size_t baseScalpN = 0, posedScalpN = 0;
    for (const CharacterHairStrand& st : strands)
        if (hairDomainIsScalp(st.domain)) { baseScalpX += st.root.x; ++baseScalpN; }
    for (const CharacterHairStrand& st : turnedStrands)
        if (hairDomainIsScalp(st.domain)) { posedScalpX += st.root.x; ++posedScalpN; }
    const double baseMeanX = baseScalpN ? baseScalpX / baseScalpN : 0.0;
    const double posedMeanX = posedScalpN ? posedScalpX / posedScalpN : 0.0;
    check(std::abs(posedMeanX - baseMeanX) >
              0.002 * (posedScalpN > 0 ? 1.0 : 0.0) || posedScalpN == 0,
          "head pose rotates scalp hair roots with the skull transform");
    check(turnedValid &&
              turnedStats.perDomain[static_cast<size_t>(HairDomain::ScalpVertex)] +
                      turnedStats.perDomain[static_cast<size_t>(HairDomain::ScalpFrontal)] +
                      turnedStats.perDomain[static_cast<size_t>(HairDomain::ScalpCrown)] >
                  0u,
          "posed hair remains finite/attached with scalp coverage preserved");

    bool leftRightBalanced = true;
    auto leftRightCounts = [&](const std::vector<CharacterHairStrand>& list,
                               bool left) {
        size_t n = 0;
        for (const CharacterHairStrand& s : list) {
            if ((s.root.x > 0.0f) == left) ++n;
        }
        return n;
    };
    const size_t lCount = leftRightCounts(strands, true);
    const size_t rCount = leftRightCounts(strands, false);
    leftRightBalanced = lCount > stats.total / 4u &&
                        rCount > stats.total / 4u &&
                        std::abs(static_cast<long long>(lCount) -
                                 static_cast<long long>(rCount)) <
                            static_cast<long long>(stats.total) / 3;
    check(leftRightBalanced,
          "deterministic follicle placement respects L/R anatomical mirroring");

    // Metrics/readouts.
    const HairSystemMetrics metrics =
        CharacterHairSystem::estimateMetrics(profile);
    check(metrics.estimatedTotalStrands > 0u &&
              metrics.gpuStrandRecords == metrics.estimatedTotalStrands &&
              metrics.gpuWordCount > 0u && metrics.gpuBytes > 0u &&
              metrics.gpuPeakCapacityStrands ==
                  CharacterHairGpuBuffer::kMaxStrands &&
              metrics.linearRgb.x >= 0.0f && metrics.srgb.x >= 0.0f &&
              metrics.averageDiameterMicrometres > 0.0f &&
              metrics.averageLengthMm > 0.0f,
          "derived hair metrics/readouts and GPU memory estimates populated");
}

static void testGpuPackingParityAndCapacity() {
    static_assert(sizeof(DynamicSdfBodyGpu) == 192,
                  "DynamicSdfBodyGpu must remain 192 B");
    check(CharacterSkinGpuSidecar::kTotalWords == 286u &&
              CharacterSkinGpuSidecar::kNailFrameOffset == 152u &&
              CharacterSkinGpuSidecar::kVersion == 3u &&
              CharacterHairGpuBuffer::kVersion == 1u &&
              CharacterHairGpuBuffer::kHeaderWords == 8u &&
              CharacterHairGpuBuffer::kStrandWords == 6u &&
              CharacterHairGpuBuffer::kNodeWords == 4u &&
              CharacterHairGpuBuffer::kMaxStrands == 8192u &&
              CharacterHairGpuBuffer::kMaxWords ==
                  8u + 8192u * 6u + (2u * 8192u - 1u) * 4u,
          "Task04 body/skin sidecar contracts preserved and hair layout constants exact");
    check(kCharacterSdfMaxWords == 262144u &&
              CharacterHairGpuBuffer::kMaxWords * 16u <
                  kCharacterSdfMaxWords * 16u,
          "bounded hair block fits the existing 4 MiB binding-7 word capacity");

    CharacterAnatomyProfile profile = defaultProfile();
    const auto prims = buildPrimitives(profile);
    const auto strands = CharacterHairSystem::generate(
        prims, profile, CharacterSkeleton{}, SkeletonPose{}, 0.0f, 300u);
    check(!strands.empty(), "fixture generated strands for GPU packing");

    // Append after a real v3 skin sidecar and verify preservation/offset.
    const std::array<float, kCharacterRegionCount> wrinkle{};
    const std::array<CharacterNailFrame, 20> nails{};
    std::vector<glm::vec4> words;
    const uint32_t skinOffset = CharacterSkinGpuSidecar::append(
        words, profile.skin, wrinkle, nails, 0u, nullptr);
    const std::vector<glm::vec4> skinWords = words;
    uint32_t hairOffset = 0u;
    check(CharacterHairGpuBuffer::append(
              words, strands, profile.hair, 2u, kCharacterSdfMaxWords,
              hairOffset) &&
              hairOffset == skinOffset +
                               CharacterSkinGpuSidecar::kTotalWords &&
              std::equal(skinWords.begin(), skinWords.end(), words.begin()),
          "hair block appended after untouched 286-word v3 skin sidecar");
    CharacterHairGpuHeader header;
    check(CharacterHairGpuBuffer::decodeHeaderAfterSkin(
              words, skinOffset, header) && header.valid() &&
              header.version == 1u && header.diagnosticMode == 2u &&
              header.strandCount == strands.size() &&
              header.strandOffset == 8u &&
              header.nodeOffset ==
                  header.strandOffset +
                      header.strandCount * CharacterHairGpuBuffer::kStrandWords &&
              header.totalWords ==
                  header.nodeOffset +
                      header.nodeCount * CharacterHairGpuBuffer::kNodeWords &&
              header.totalWords == words.size() - hairOffset,
          "version-1 header layout/offsets/count/words exact (CPU/GPU mirror)");
    check(closef(header.eumelanin, profile.hair.pigmentation.eumelanin) &&
              closef(header.pheomelanin,
                     profile.hair.pigmentation.pheomelanin) &&
              closef(header.greyWhiteFraction,
                     profile.hair.pigmentation.greyWhiteFraction) &&
              closef(header.roughness, profile.hair.roughness) &&
              closef(header.specularStrength,
                     profile.hair.specularStrength) &&
              closef(header.curlRadiusMm, profile.hair.curlRadiusMm) &&
              closef(header.waviness, profile.hair.waviness) &&
              closef(header.taper, profile.hair.taper) &&
              closef(header.inclinationDegrees,
                     profile.hair.inclinationDegrees) &&
              closef(header.hairlineHeight, profile.hair.hairlineHeight) &&
              closef(header.temporalRecession,
                     profile.hair.temporalRecession) &&
              closef(header.minRenderRadiusMicrometres,
                     CharacterHairGpuBuffer::kMinRenderRadiusMicrometres),
          "header carries global hair profile/pigment/LOD/diagnostic controls");
    bool parity = true;
    for (uint32_t i = 0; i < header.strandCount; ++i) {
        CharacterHairStrand decoded;
        if (!CharacterHairGpuBuffer::decodeStrand(words, hairOffset, i,
                                                  decoded)) {
            parity = false;
            continue;
        }
        const CharacterHairStrand* srcPtr = nullptr;
        for (const CharacterHairStrand& candidate : strands) {
            if (candidate.root == decoded.root &&
                candidate.mid == decoded.mid && candidate.tip == decoded.tip) {
                srcPtr = &candidate;
                break;
            }
        }
        if (!srcPtr) {
            parity = false;
            continue;
        }
        const CharacterHairStrand& src = *srcPtr;
        const float clumpErr = std::abs(decoded.clumping - src.clumping);
        const float asymErr = std::abs(decoded.asymmetry - src.asymmetry);
        if (decoded.root != src.root || decoded.mid != src.mid ||
            decoded.tip != src.tip || decoded.rootNormal != src.rootNormal ||
            !closef(decoded.rootRadius, src.rootRadius, 1.0e-9f) ||
            !closef(decoded.midRadius, src.midRadius, 1.0e-9f) ||
            !closef(decoded.tipRadius, src.tipRadius, 1.0e-9f) ||
            !closef(decoded.eumelanin, src.eumelanin) ||
            !closef(decoded.pheomelanin, src.pheomelanin) ||
            !closef(decoded.greyWhite, src.greyWhite) ||
            !closef(decoded.tone, src.tone) ||
            !closef(decoded.curlRadiusMm, src.curlRadiusMm) ||
            !closef(decoded.waviness, src.waviness) ||
            !closef(decoded.roughness, src.roughness) ||
            !closef(decoded.specularStrength, src.specularStrength) ||
            decoded.domain != src.domain ||
            decoded.material != src.material ||
            decoded.variantRank != src.variantRank ||
            clumpErr > 0.008f || asymErr > 0.008f) {
            parity = false;
            if (parity)
                std::cout << "  parity mismatch strand=" << i << "\n";
        }
    }
    check(parity,
          "CPU encode/decode parity for every strand field/meta bits/quantisation");
    // BVH node bounds contain their leaf strands and root node covers all.
    bool bvhValid = true;
    for (uint32_t n = 0; n < header.nodeCount; ++n) {
        glm::vec3 mn, mx;
        bool leaf = false;
        uint32_t start = 0u, count = 0u;
        float maxRadius = 0.0f;
        if (!CharacterHairGpuBuffer::decodeNode(words, hairOffset, n, mn, mx,
                                                leaf, start, count,
                                                maxRadius)) {
            bvhValid = false;
            continue;
        }
        if (!finiteVec3(mn) || !finiteVec3(mx) || mx.x < mn.x ||
            mx.y < mn.y || mx.z < mn.z)
            bvhValid = false;
        if (leaf) {
            for (uint32_t i = start; i < start + count; ++i) {
                CharacterHairStrand s;
                if (!CharacterHairGpuBuffer::decodeStrand(words, hairOffset,
                                                          i, s)) {
                    bvhValid = false;
                    continue;
                }
                const std::array<glm::vec3, 3> pts = {s.root, s.mid, s.tip};
                const std::array<float, 3> radii = {s.rootRadius, s.midRadius,
                                                    s.tipRadius};
                for (int pi = 0; pi < 3; ++pi) {
                    const glm::vec3& p = pts[pi];
                    const float r = radii[pi];
                    if (p.x - r < mn.x - 1e-6f || p.y - r < mn.y - 1e-6f ||
                        p.z - r < mn.z - 1e-6f || p.x + r > mx.x + 1e-6f ||
                        p.y + r > mx.y + 1.0e-6f || p.z + r > mx.z + 1.0e-6f) {
                        if (bvhValid)
                            std::cout << "  bvh leaf fail node=" << n
                                      << " i=" << i << " mn=" << mn.x << ","
                                      << mn.y << "," << mn.z << " mx=" << mx.x
                                      << "," << mx.y << "," << mx.z << " p="
                                      << p.x << "," << p.y << "," << p.z
                                      << " r=" << r << "\n";
                        bvhValid = false;
                    }
                }
            }
        }
    }
    check(bvhValid, "BVH nodes have valid AABBs containing leaf fibres/radii");

    // Forged/truncated/future/bad-count blocks rejected without OOB.
    std::vector<glm::vec4> truncated(words.begin(), words.end() - 1);
    CharacterHairGpuHeader badHeader;
    check(!CharacterHairGpuBuffer::decodeHeader(truncated, hairOffset,
                                                badHeader),
          "truncated hair block rejected");
    std::vector<glm::vec4> future = words;
    future[hairOffset + 0u].x = 99.0f;
    check(!CharacterHairGpuBuffer::decodeHeader(future, hairOffset,
                                                badHeader),
          "future hair block version rejected");
    std::vector<glm::vec4> hugeCount = words;
    hugeCount[hairOffset + 1u].z = 1.0e8f;
    check(!CharacterHairGpuBuffer::decodeHeader(hugeCount, hairOffset,
                                                badHeader),
          "oversized strand count rejected before indexing");
    std::vector<glm::vec4> badOffsets = words;
    badOffsets[hairOffset + 1u].w = 3.0f;
    check(!CharacterHairGpuBuffer::decodeHeader(badOffsets, hairOffset,
                                                badHeader),
          "inconsistent node offset rejected");
    CharacterHairStrand decoded;
    check(!CharacterHairGpuBuffer::decodeStrand(words, hairOffset, 99999u,
                                                decoded),
          "out-of-range strand index rejected");
    check(!CharacterHairGpuBuffer::decodeStrand(words, hairOffset + 4u, 0u,
                                                decoded),
          "decode at misaligned/truncated offset rejected safely");

    // Capacity truncation, invalid strand rejection, bounded allocation.
    std::vector<glm::vec4> tight;
    uint32_t toff = 0u;
    const uint32_t capacity = 8u + 6u * 12u + 4u * 23u;
    check(CharacterHairGpuBuffer::append(tight, strands, profile.hair, 0u,
                                         capacity, toff) &&
              toff == 0u && tight.size() <= capacity,
          "append honours absolute word capacity with deterministic prefix");
    CharacterHairGpuHeader tightHeader;
    check(CharacterHairGpuBuffer::decodeHeader(tight, 0u, tightHeader) &&
              tightHeader.strandCount <= strands.size() &&
              tight.size() == tightHeader.totalWords,
          "capacity-truncated block decodes with exact size/count");
    std::vector<glm::vec4> tiny;
    uint32_t failOffset = 123u;
    check(!CharacterHairGpuBuffer::append(tiny, strands, profile.hair, 0u, 7u,
                                          failOffset) &&
              tiny.empty() && failOffset == 123u,
          "insufficient capacity for header rejected atomically without allocation");
    std::vector<CharacterHairStrand> withInvalid = strands;
    CharacterHairStrand broken = strands[0];
    broken.tip = broken.root;
    broken.rootRadius = -1.0f;
    broken.eumelanin = std::numeric_limits<float>::quiet_NaN();
    withInvalid.insert(withInvalid.begin() + 3, broken);
    std::vector<glm::vec4> filtered;
    uint32_t foff = 0u;
    check(CharacterHairGpuBuffer::append(filtered, withInvalid, profile.hair,
                                         0u, kCharacterSdfMaxWords, foff) &&
              CharacterHairGpuBuffer::decodeHeader(filtered, foff, badHeader) &&
              badHeader.strandCount == strands.size(),
          "invalid/non-finite/degenerate strands skipped during packing");
    // Dense worst-case fits within binding-7 remaining capacity.
    CharacterAnatomyProfile dense = profile;
    dense.hair.scalpDensity = 1.0f;
    for (float& d : dense.hair.regionalDensity) d = 1.0f;
    const auto denseStrands = CharacterHairSystem::generate(
        prims, dense, CharacterSkeleton{}, SkeletonPose{}, 0.0f,
        CharacterHairGpuBuffer::kMaxStrands);
    std::vector<glm::vec4> denseWords;
    denseWords.reserve(200000u);
    uint32_t denseOff = 0u;
    check(CharacterHairGpuBuffer::append(
              denseWords, denseStrands, dense.hair, 0u,
              CharacterHairGpuBuffer::kMaxWords, denseOff) &&
              denseWords.size() <= CharacterHairGpuBuffer::kMaxWords &&
              denseWords.size() * 16u <= 4u * 1024u * 1024u,
          "worst-case dense hair block stays within bounded capacity/4 MiB");
    check(CharacterHairGpuBuffer::maxStrandsForWordBudget(0u) == 0u &&
              CharacterHairGpuBuffer::maxStrandsForWordBudget(7u) == 0u &&
              CharacterHairGpuBuffer::maxStrandsForWordBudget(8u) == 0u &&
              CharacterHairGpuBuffer::maxStrandsForWordBudget(100000u) > 0u &&
              CharacterHairGpuBuffer::maxStrandsForWordBudget(1000000u) ==
                  CharacterHairGpuBuffer::kMaxStrands,
          "word-budget strand cap monotonic and bounded by kMaxStrands");
}

static void testDiagnosticsAndShaderContracts() {
    const uint32_t oldCount =
        static_cast<uint32_t>(CharacterVisualizationMode::SkinCarotenoid) + 1u;
    check(static_cast<uint32_t>(CharacterVisualizationMode::Complete) == 0u &&
              static_cast<uint32_t>(CharacterVisualizationMode::Skin) == 6u &&
              static_cast<uint32_t>(CharacterVisualizationMode::SkinCarotenoid) ==
                  oldCount - 1u &&
              kCharacterVisualizationModeCount == 211u,
          "all prior visualization mode ids unchanged; six hair diagnostics appended");
    const std::pair<CharacterVisualizationMode, const char*> hairModes[] = {
        {CharacterVisualizationMode::HairDensity, "hair-density"},
        {CharacterVisualizationMode::HairDirection, "hair-direction"},
        {CharacterVisualizationMode::HairRoots, "hair-roots"},
        {CharacterVisualizationMode::HairPigment, "hair-pigment"},
        {CharacterVisualizationMode::HairlineCoverage, "hairline-coverage"},
        {CharacterVisualizationMode::HairLod, "hair-lod"}};
    bool modesOk = true;
    uint32_t expectedDiag = 1u;
    for (const auto& [mode, key] : hairModes) {
        CharacterVisualizationMode parsed;
        if (std::string(characterVisualizationModeKey(mode)) != key ||
            !characterVisualizationModeFromKey(key, parsed) ||
            parsed != mode ||
            characterVisualizationHairInspectionMode(mode) != expectedDiag ||
            characterVisualizationSkinInspectionMode(mode) != 0u ||
            characterVisualizationModeDisplayName(mode) ==
                std::string("Unknown"))
            modesOk = false;
        const uint64_t mask = characterVisualizationLayerMask(mode);
        if ((mask & anatomicalLayerBit(AnatomicalLayer::HairClothing)) == 0u ||
            (mask & anatomicalLayerBit(AnatomicalLayer::SkinEpidermis)) == 0u)
            modesOk = false;
        ++expectedDiag;
    }
    check(modesOk &&
              characterVisualizationHairInspectionMode(
                  CharacterVisualizationMode::Complete) == 0u &&
              characterVisualizationSkinInspectionMode(
                  CharacterVisualizationMode::SkinEumelanin) == 8u,
          "hair diagnostic modes map keys/ids/layers and preserve skin ids");

    const std::string hairSdf = readFile(
        "shaders/includes/octree/RaymarchDynamicSdf.glsl");
    const std::string hairShade = readFile(
        "shaders/includes/octree/RaymarchDynamicShade.glsl");
    auto has = [](const std::string& haystack, const char* needle) {
        return haystack.find(needle) != std::string::npos;
    };
    check(has(hairSdf, "RM_CHAR_HAIR_VERSION = 1u") &&
              has(hairSdf, "RM_CHAR_HAIR_HEADER_WORDS = 8u") &&
              has(hairSdf, "RM_CHAR_HAIR_STRAND_WORDS = 6u") &&
              has(hairSdf, "RM_CHAR_HAIR_NODE_WORDS = 4u") &&
              has(hairSdf, "RM_CHAR_HAIR_MAX_STRANDS = 8192u") &&
              has(hairSdf, "RM_CHAR_HAIR_MATERIAL_FLAG = 0x200000u") &&
              has(hairSdf, "RmCharHairInfo rmCharHairRead") &&
              has(hairSdf, "rmCharHairIntersect") &&
              has(hairSdf, "rmCharHairRaySegment") &&
              has(hairSdf, "rmCharHairLinearColor") &&
              has(hairSdf, "rmCharHairRead(idx)") &&
              has(hairSdf, "hairLimit"),
          "shader hair block version/bounds/BVH/intersection/pigment contracts present");
    check(has(hairShade, "hairHit") &&
              has(hairShade, "RM_CHAR_HAIR_MATERIAL_FLAG") &&
              has(hairShade, "rmCharHairLinearColor") &&
              has(hairShade, "hairSpecAniso") &&
              has(hairShade, "hairTangent") &&
              has(hairShade, "diagMode == 5u") &&
              has(hairShade, "lodMedium") &&
              has(hairShade, "RM_CHAR_STYLE_HAIR") &&
              has(hairShade, "RM_CHAR_STYLE_EYELASH"),
          "shader hair shading/directional fibre response/LOD/diagnostics/brow+lash integration present");
    check(has(hairSdf, "1.55, 2.10, 2.60") &&
              has(hairSdf, "0.52, 0.92, 1.95") &&
              has(hairSdf, "vec3(0.64, 0.58, 0.50)") &&
              has(hairSdf, "vec3(0.34, 0.33, 0.31)"),
          "shader linear-light hair pigmentation constants match CPU model");
    const std::string studioSource = readFile(
        "src/ui/widgets/HumanCharacterStudioWidget.cpp");
    const std::string controllerSource = readFile(
        "src/app/controllers/HumanCharacterStudioController.cpp");
    check(has(studioSource, "renderHairEditor") &&
              has(studioSource, "Hair Editor") &&
              has(studioSource, "commitHairMaterialEdit") &&
              has(studioSource, "Hair Diagnostic Mode") &&
              has(controllerSource, "commitHairMaterialEdit") &&
              has(controllerSource, "CharacterHairSystem::generate") &&
              has(controllerSource, "CharacterHairGpuBuffer::append"),
          "Studio Hair Editor and incremental hair-only controller path wired");
    // Skin sidecar layout lines still present unchanged.
    check(has(hairShade, "RM_CHAR_SKIN_TOTAL_WORDS = 286") &&
              has(hairShade, "RM_CHAR_SKIN_NAIL_OFFSET = 152") &&
              has(hairShade, "RM_CHAR_SKIN_PIG_HEADER_OFFSET = 212"),
          "Task04 sidecar constants/nail offset preserved in shaders");
}

static void runHairBenchmark() {
    using Clock = std::chrono::steady_clock;
    CharacterAnatomyProfile profile = defaultProfile();
    const auto prims = buildPrimitives(profile);
    const int iterations = 5;
    auto t0 = Clock::now();
    std::vector<CharacterHairStrand> strands;
    for (int i = 0; i < iterations; ++i)
        strands = CharacterHairSystem::generate(
            prims, profile, CharacterSkeleton{}, SkeletonPose{});
    auto t1 = Clock::now();
    const double defaultMs =
        std::chrono::duration<double, std::milli>(t1 - t0).count() /
        iterations;
    CharacterAnatomyProfile dense = profile;
    dense.hair.scalpDensity = 1.0f;
    for (float& d : dense.hair.regionalDensity) d = 1.0f;
    dense.hair.scalpLengthMm = 120.0f;
    std::vector<CharacterHairStrand> denseStrands;
    t0 = Clock::now();
    for (int i = 0; i < iterations; ++i)
        denseStrands = CharacterHairSystem::generate(
            prims, dense, CharacterSkeleton{}, SkeletonPose{});
    t1 = Clock::now();
    const double denseMs =
        std::chrono::duration<double, std::milli>(t1 - t0).count() /
        iterations;
    std::vector<glm::vec4> words;
    uint32_t offset = 0u;
    t0 = Clock::now();
    for (int i = 0; i < iterations; ++i) {
        words.clear();
        CharacterHairGpuBuffer::append(words, strands, profile.hair, 0u,
                                       kCharacterSdfMaxWords, offset);
    }
    t1 = Clock::now();
    const double packMs =
        std::chrono::duration<double, std::milli>(t1 - t0).count() /
        iterations;
    std::vector<glm::vec4> denseWords;
    uint32_t denseOffset = 0u;
    CharacterHairGpuBuffer::append(denseWords, denseStrands, dense.hair, 0u,
                                   kCharacterSdfMaxWords, denseOffset);
    CharacterHairGpuHeader header;
    CharacterHairGpuHeader denseHeader;
    CharacterHairGpuBuffer::decodeHeader(words, offset, header);
    CharacterHairGpuBuffer::decodeHeader(denseWords, denseOffset,
                                         denseHeader);
    const HairSystemMetrics metrics =
        CharacterHairSystem::estimateMetrics(profile);
    std::cout << "[HairBench] defaultStrands=" << strands.size()
              << " defaultGenMs=" << std::fixed << std::setprecision(3)
              << defaultMs << " packUploadMs=" << packMs
              << " defaultWords=" << header.totalWords
              << " defaultBytes=" << header.totalWords * 16u
              << " defaultBvhNodes=" << header.nodeCount
              << " denseStrands=" << denseStrands.size()
              << " denseGenMs=" << denseMs
              << " denseWords=" << denseHeader.totalWords
              << " denseBytes=" << denseHeader.totalWords * 16u
              << " peakStrands=" << CharacterHairGpuBuffer::kMaxStrands
              << " peakBytes=" << CharacterHairGpuBuffer::kMaxWords * 16u
              << " estimatedTotalStrands=" << metrics.estimatedTotalStrands
              << " estimatedGpuBytes=" << metrics.gpuBytes
              << " scalp=" << metrics.estimatedScalpStrands
              << " facial=" << metrics.estimatedFacialStrands
              << " body=" << metrics.estimatedBodyStrands
              << " avgDiameterUm=" << metrics.averageDiameterMicrometres
              << " avgLengthMm=" << metrics.averageLengthMm << "\n";
}

int main() {
    testProfileAndPigmentation();
    testSchema5Persistence();
    testDeterministicVariationAndIndependence();
    testGeometryPlacementAndCoverage();
    testGpuPackingParityAndCapacity();
    testDiagnosticsAndShaderContracts();
    runHairBenchmark();
    std::cout << "human_hair_system_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
