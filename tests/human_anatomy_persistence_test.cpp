// CPU contract test for character anatomy persistence and schema migration:
// explicit schema versions/migration, stable identifier-keyed skin-region
// serialization (all 36 regions x 16 modifiers), canonical deterministic JSON
// and versioned content hashing, unsupported/malformed input handling, and
// compatibility with repository character scenes including human-character.
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterAnatomySchema.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/geometry/character/CharacterSkinGpuSidecar.hpp"
#include "src/core/character/SkinParameters.hpp"
#include "src/core/character/SkinRegionModifiers.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"

static int gChecks = 0;
static int gFailures = 0;

static void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << message << "\n";
    }
}

static bool closef(float a, float b, float eps = 1.0e-6f) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= eps;
}

static geojson::Value numberValue(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

static geojson::Value parseJson(const std::string& text) {
    geojson::Value value;
    std::string error;
    const bool ok = geojson::parse(text, value, error);
    check(ok, "fixture JSON parses: " + error);
    return value;
}

static constexpr size_t kModifierFieldCount = 21;
using RegionSnapshot =
    std::array<std::array<float, kModifierFieldCount>, kCharacterRegionCount>;

static void readSnapshotRegion(const SkinRegionModifiers& m,
                               std::array<float, kModifierFieldCount>& out) {
    out = {m.elasticity, m.tension,     m.roughness,    m.pore,
           m.wrinkle,    m.sss,         m.oiliness,     m.melanin,
           m.thickness,  m.poreFrequency, m.poreIntensity, m.microNormal,
           m.fineDetail, m.macroColour, m.follicle,     m.freckle,
           m.eumelanin,  m.pheomelanin,  m.oxyHaemoglobin,
           m.deoxyHaemoglobin, m.carotenoid};
}

static void writeSnapshotRegion(const std::array<float, kModifierFieldCount>& in,
                                SkinRegionModifiers& m) {
    m.elasticity = in[0];
    m.tension = in[1];
    m.roughness = in[2];
    m.pore = in[3];
    m.wrinkle = in[4];
    m.sss = in[5];
    m.oiliness = in[6];
    m.melanin = in[7];
    m.thickness = in[8];
    m.poreFrequency = in[9];
    m.poreIntensity = in[10];
    m.microNormal = in[11];
    m.fineDetail = in[12];
    m.macroColour = in[13];
    m.follicle = in[14];
    m.freckle = in[15];
    m.eumelanin = in[16];
    m.pheomelanin = in[17];
    m.oxyHaemoglobin = in[18];
    m.deoxyHaemoglobin = in[19];
    m.carotenoid = in[20];
}

static RegionSnapshot snapshotRegions(const SkinParameters& skin) {
    RegionSnapshot snap{};
    for (size_t i = 0; i < kCharacterRegionCount; ++i)
        readSnapshotRegion(skin.region[i], snap[i]);
    return snap;
}

static bool closeSnapshots(const RegionSnapshot& a, const RegionSnapshot& b,
                           float eps = 1.0e-6f) {
    for (size_t r = 0; r < kCharacterRegionCount; ++r)
        for (size_t f = 0; f < kModifierFieldCount; ++f)
            if (!closef(a[r][f], b[r][f], eps)) return false;
    return true;
}

static float patternValue(size_t region, size_t field) {
    // Unique per (region, field) and safely inside the [0.2, 2.5] modifier
    // range so validation checks exact semantic preservation.
    const size_t index = region * kModifierFieldCount + field;
    return 0.40f + 0.0025f * static_cast<float>(index);
}

static CharacterAnatomyProfile patternedProfile() {
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    for (size_t r = 0; r < kCharacterRegionCount; ++r) {
        std::array<float, kModifierFieldCount> values{};
        for (size_t f = 0; f < kModifierFieldCount; ++f)
            values[f] = patternValue(r, f);
        writeSnapshotRegion(values, profile.skin.region[r]);
    }
    profile.skin.melanin = 0.61f;
    profile.skin.freckleIntensity = 0.44f;
    profile.skin.pigmentation.useChromophoreModel = false;
    profile.proportions.height = 1.81f;
    profile.fat.overallBodyFat = 0.24f;
    profile.face.noseTipProjection = 0.73f;
    profile.muscleVolumeOverrides["muscle.zeta"] = 1.21f;
    profile.muscleVolumeOverrides["muscle.alpha"] = 0.87f;
    profile.muscleRadiusOverrides["muscle.beta"] = 1.13f;
    profile.isolatedConnectiveStructure = "ligament.test";
    return profile;
}

static geojson::Value toLegacyV1Json(const CharacterAnatomyProfile& profile,
                                     bool includeSchemaVersion = true) {
    geojson::Value doc = profile.toJson();
    documentJsonSetMember(doc, "schemaVersion", numberValue(1.0));
    if (!includeSchemaVersion) {
        auto& members = doc.object;
        members.erase(std::remove_if(members.begin(), members.end(),
                                     [](const auto& entry) {
                                         return entry.first == "schemaVersion";
                                     }),
                      members.end());
    }
    geojson::Value* skin = documentJsonMutableMember(doc, "skin");
    check(skin && skin->isObject(), "legacy fixture has skin object");
    if (!skin) return doc;
    // Schema-1 documents had no dermatological pigmentation block; the
    // current writer adds it, so strip it to test explicit migration.
    skin->object.erase(
        std::remove_if(skin->object.begin(), skin->object.end(),
                       [](const auto& entry) {
                           return entry.first == "pigmentation";
                       }),
        skin->object.end());
    const geojson::Value* canonicalRegions =
        documentJsonMember(*skin, "regions");
    check(canonicalRegions && canonicalRegions->isObject(),
          "current fixture has keyed regions");
    geojson::Value array;
    array.type = geojson::Value::Type::Array;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        const CharacterRegion region = static_cast<CharacterRegion>(i);
        const geojson::Value* entry = canonicalRegions
            ? documentJsonMember(*canonicalRegions, characterRegionId(region))
            : nullptr;
        check(entry && entry->isObject(),
              "fixture canonical region exists: " +
                  std::string(characterRegionId(region)));
        array.array.push_back(entry ? *entry : geojson::Value{});
    }
    documentJsonSetMember(*skin, "regions", std::move(array));
    return doc;
}

static void testSchemaVersionsAndValidationSeparation() {
    check(CharacterAnatomySchema::kCurrentVersion == 5u &&
              CharacterAnatomySchema::kMinSupportedVersion == 1u,
          "current anatomy schema is 5 and minimum supported is 1");
    check(CharacterAnatomySchema::isSupportedVersion(1u) &&
              CharacterAnatomySchema::isSupportedVersion(2u) &&
              CharacterAnatomySchema::isSupportedVersion(3u) &&
              CharacterAnatomySchema::isSupportedVersion(4u) &&
              CharacterAnatomySchema::isSupportedVersion(5u) &&
              !CharacterAnatomySchema::isSupportedVersion(0u) &&
              !CharacterAnatomySchema::isSupportedVersion(6u) &&
              !CharacterAnatomySchema::isSupportedVersion(16u),
          "supported schema version range is exactly [1, 5]");

    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    std::string error;
    check(profile.schemaVersion == CharacterAnatomySchema::kCurrentVersion,
          "defaultHuman uses current schema version");
    check(profile.validate(&error), "default profile validates: " + error);

    CharacterAnatomyProfile oldVersion = profile;
    oldVersion.schemaVersion = 1u;
    oldVersion.sanitize();
    check(oldVersion.schemaVersion == 1u,
          "sanitize does not silently rewrite schemaVersion");
    check(!oldVersion.validate(&error),
          "validate rejects non-current schema version after sanitize");
    CharacterAnatomyProfile futureVersion = profile;
    futureVersion.schemaVersion = 6u;
    futureVersion.sanitize();
    check(futureVersion.schemaVersion == 6u,
          "sanitize preserves unsupported future schemaVersion without loss");
    check(!futureVersion.validate(&error),
          "validate rejects unsupported future schemaVersion");
    CharacterAnatomyProfile zeroVersion = profile;
    zeroVersion.schemaVersion = 0u;
    zeroVersion.sanitize();
    check(zeroVersion.schemaVersion == 0u && !zeroVersion.validate(&error),
          "zero schemaVersion is not silently migrated by sanitize/validate");

    uint32_t parsed = 0u;
    geojson::Value missing = parseJson("{}");
    check(CharacterAnatomySchema::parseVersion(missing, parsed, &error) &&
              parsed == 1u,
          "missing schemaVersion is interpreted as legacy v1");
    for (const char* valid :
         {"{\"schemaVersion\":1}", "{\"schemaVersion\":2}",
          "{\"schemaVersion\":3}", "{\"schemaVersion\":4}",
          "{\"schemaVersion\":5}"}) {
        geojson::Value node = parseJson(valid);
        check(CharacterAnatomySchema::parseVersion(node, parsed, &error) &&
                  parsed == static_cast<uint32_t>(valid[17] - '0'),
              std::string("valid schema version parses: ") + valid);
    }
    const char* invalidVersions[] = {
        "{\"schemaVersion\":0}",       "{\"schemaVersion\":-1}",
        "{\"schemaVersion\":1.5}",     "{\"schemaVersion\":\"2\"}",
        "{\"schemaVersion\":null}",    "{\"schemaVersion\":true}",
        "{\"schemaVersion\":6}",       "{\"schemaVersion\":16}",
        "{\"schemaVersion\":999999}",  "{\"schemaVersion\":[2]}"};
    for (const char* json : invalidVersions) {
        geojson::Value node = parseJson(json);
        parsed = 123u;
        error.clear();
        check(!CharacterAnatomySchema::parseVersion(node, parsed, &error) &&
                  !error.empty(),
              std::string("invalid schema version rejected: ") + json);
    }

    // Supported migration chains: missing/1 -> 2 -> 3, 2 -> 3.
    geojson::Value migratedV2;
    check(CharacterAnatomySchema::migrateV1ToV2(parseJson("{}"), migratedV2,
                                                &error),
          "explicit v1 -> v2 migration still succeeds");
    double v2Version = 0.0;
    check(documentJsonReadNumber(migratedV2, "schemaVersion", v2Version) &&
              v2Version == 2.0 &&
              !documentJsonMember(migratedV2, "generation"),
          "v1 -> v2 migration semantics unchanged (no generation block yet)");
    geojson::Value migratedV3;
    check(CharacterAnatomySchema::migrateV2ToV3(migratedV2, migratedV3, &error),
          "explicit v2 -> v3 migration succeeds");
    double v3Version = 0.0;
    check(documentJsonReadNumber(migratedV3, "schemaVersion", v3Version) &&
              v3Version == 3.0 &&
              documentJsonMember(migratedV3, "generation") != nullptr,
          "v2 -> v3 stamps schema 3 and default generation metadata");
    geojson::Value migratedV4;
    check(CharacterAnatomySchema::migrateV3ToV4(migratedV3, migratedV4,
                                                &error),
          "explicit v3 -> v4 migration succeeds");
    double v4Version = 0.0;
    const geojson::Value* migratedV4Skin =
        documentJsonMember(migratedV4, "skin");
    const geojson::Value* migratedV4Pig =
        migratedV4Skin ? documentJsonMember(*migratedV4Skin, "pigmentation")
                       : nullptr;
    bool migratedLegacyFlag = true;
    check(documentJsonReadNumber(migratedV4, "schemaVersion", v4Version) &&
              v4Version == 4.0 && migratedV4Pig &&
              documentJsonReadBool(*migratedV4Pig, "useChromophoreModel",
                                   migratedLegacyFlag) &&
              !migratedLegacyFlag,
          "v2 -> v3 -> v4 stamps schema 4 and pins legacy chromophore path");
    geojson::Value migratedV5;
    check(CharacterAnatomySchema::migrateV4ToV5(migratedV4, migratedV5,
                                                &error),
          "explicit v4 -> v5 migration succeeds");
    double v5Version = 0.0;
    check(documentJsonReadNumber(migratedV5, "schemaVersion", v5Version) &&
              v5Version == 5.0 &&
              documentJsonMember(migratedV5, "hair") != nullptr,
          "v4 -> v5 stamps schema 5 and installs neutral hair block");
    geojson::Value migratedDirect;
    check(CharacterAnatomySchema::migrateToCurrent(parseJson("{}"),
                                                   migratedDirect, &error),
          "missing schemaVersion migrates to v5");
    check(documentJsonString(migratedDirect) ==
              documentJsonString(migratedV5),
          "missing/1 -> 2 -> 3 -> 4 -> 5 chain matches explicit chain result");

    // Unsupported future version rejects without mutating output/target.
    geojson::Value futureDoc = parseJson(
        "{\"schemaVersion\":6,\"futureField\":{\"x\":1},\"skin\":"
        "{\"regions\":\"future\"}}");
    geojson::Value sentinel = parseJson("{\"kept\":true}");
    error.clear();
    check(!CharacterAnatomySchema::migrateToCurrent(futureDoc, sentinel,
                                                    &error) &&
              !error.empty(),
          "future schema migration fails with an error");
    check(documentJsonString(sentinel) == "{\n  \"kept\": true\n}",
          "failed migration leaves output value untouched");

    CharacterAnatomyProfile target = profile;
    target.skin.melanin = 0.12f;
    target.schemaVersion = 5u;
    error.clear();
    check(!target.fromJson(futureDoc, &error) && !error.empty(),
          "fromJson rejects unsupported future schema version");
    check(closef(target.skin.melanin, 0.12f) &&
              target.schemaVersion == 5u,
          "failed fromJson leaves destination profile unchanged");
}

static void testAllRegionsAndModifiersRoundTrip() {
    std::string error;
    CharacterAnatomyProfile profile = patternedProfile();
    check(profile.validate(&error), "patterned 36x16 profile validates: " +
                                        error);
    const RegionSnapshot expected = snapshotRegions(profile.skin);
    const std::string canonical = profile.canonicalJson();
    check(canonical == documentJsonString(profile.toJson()),
          "canonicalJson equals deterministic toJson text");

    const geojson::Value json = profile.toJson();
    const geojson::Value* skin = documentJsonMember(json, "skin");
    const geojson::Value* regions =
        skin ? documentJsonMember(*skin, "regions") : nullptr;
    check(regions && regions->isObject() &&
              regions->array.empty(),
          "current schema serializes skin.regions as a JSON object");
    check(regions && regions->object.size() == kCharacterRegionCount,
          "current schema serializes all 36 regions");

    if (regions && regions->isObject()) {
        bool sorted = true;
        bool allFields = true;
        for (size_t i = 0; i < regions->object.size(); ++i) {
            const auto& [id, entry] = regions->object[i];
            if (i > 0 && !(regions->object[i - 1].first < id)) sorted = false;
            CharacterRegion parsedRegion;
            check(characterRegionFromId(id.c_str(), parsedRegion),
                  "serialized region key is stable id: " + id);
            check(entry.isObject() &&
                      entry.object.size() == kModifierFieldCount,
                  "region entry has all 21 modifiers: " + id);
            const char* keys[] = {
                "elasticity", "tension",    "roughness",    "pore",
                "wrinkle",    "sss",        "oiliness",     "melanin",
                "thickness",  "poreFrequency", "poreIntensity", "microNormal",
                "fineDetail", "macroColour", "follicle",    "freckle",
                "eumelanin",  "pheomelanin", "oxyHaemoglobin",
                "deoxyHaemoglobin", "carotenoid"};
            for (const char* key : keys)
                if (!documentJsonMember(entry, key)) allFields = false;
        }
        check(sorted, "region object keys are sorted by stable identifier");
        check(allFields, "every region entry preserves all 21 field names");
    }

    CharacterAnatomyProfile loaded;
    error.clear();
    check(loaded.fromJson(json, &error),
          "current profile JSON round-trip loads: " + error);
    check(loaded.schemaVersion == CharacterAnatomySchema::kCurrentVersion,
          "loaded current profile has current schema version");
    check(closeSnapshots(snapshotRegions(loaded.skin), expected),
          "all 36 regions x 21 modifiers preserve semantic values on round-trip");
    check(loaded.canonicalJson() == canonical &&
              loaded.contentHash() == profile.contentHash(),
          "current profile canonical JSON and content hash are stable");
    check(loaded.validate(&error), "round-tripped profile validates");

    // Parsing minimal JSON defaults every region/field.
    geojson::Value minimal = parseJson("{}");
    CharacterAnatomyProfile defaults;
    defaults.skin.melanin = 0.0f;  // prove parse replaces with defaults
    check(defaults.fromJson(minimal, &error),
          "empty profile JSON loads defaults: " + error);
    check(defaults.schemaVersion == CharacterAnatomySchema::kCurrentVersion &&
              closeSnapshots(snapshotRegions(defaults.skin),
                             snapshotRegions(
                                 CharacterAnatomyProfile::defaultHuman().skin)),
          "missing skin regions use current region defaults");

    // Every region modifier edit changes the content hash.
    const uint64_t baseHash = profile.contentHash();
    for (size_t r = 0; r < kCharacterRegionCount; ++r) {
        CharacterAnatomyProfile edited = profile;
        edited.skin.region[r].elasticity += 0.01f;
        check(edited.contentHash() != baseHash,
              "content hash changes for region modifier edit: " +
                  std::string(characterRegionId(
                      static_cast<CharacterRegion>(r))));
    }
    for (size_t r = 0; r < kCharacterRegionCount; ++r) {
        const auto region = static_cast<CharacterRegion>(r);
        CharacterRegion parsedRegion = CharacterRegion::Head;
        check(characterRegionFromId(characterRegionId(region), parsedRegion) &&
                  parsedRegion == region,
              "region stable id round-trip unchanged");
    }
    check(static_cast<uint32_t>(CharacterRegion::Head) == 0u &&
              static_cast<uint32_t>(CharacterRegion::RightFoot) == 16u &&
              static_cast<uint32_t>(CharacterRegion::Face) == 17u &&
              static_cast<uint32_t>(CharacterRegion::RightFootToes) == 35u &&
              kCharacterRegionCount == 36u,
          "CharacterRegion enum ordering/values unchanged");
}

static void testLegacyPositionalArrayMigration() {
    std::string error;
    CharacterAnatomyProfile profile = patternedProfile();
    const RegionSnapshot expected = snapshotRegions(profile.skin);
    const std::string canonical = profile.canonicalJson();
    const uint64_t hash = profile.contentHash();

    geojson::Value legacy = toLegacyV1Json(profile);
    const geojson::Value* legacySkin = documentJsonMember(legacy, "skin");
    const geojson::Value* legacyRegions =
        legacySkin ? documentJsonMember(*legacySkin, "regions") : nullptr;
    check(legacyRegions && legacyRegions->isArray() &&
              legacyRegions->array.size() == kCharacterRegionCount,
          "legacy fixture uses positional 36-entry regions array");

    geojson::Value migrated;
    error.clear();
    check(CharacterAnatomySchema::migrateV1ToV2(legacy, migrated, &error),
          "explicit v1->v2 migration succeeds: " + error);
    const geojson::Value* migratedSkin =
        documentJsonMember(migrated, "skin");
    const geojson::Value* migratedRegions =
        migratedSkin ? documentJsonMember(*migratedSkin, "regions") : nullptr;
    check(migratedRegions && migratedRegions->isObject() &&
              migratedRegions->object.size() == kCharacterRegionCount,
          "migration converts positional array to stable-id object");
    if (migratedRegions && migratedRegions->isObject()) {
        const geojson::Value* head = documentJsonMember(*migratedRegions, "head");
        const geojson::Value* face = documentJsonMember(*migratedRegions, "face");
        const geojson::Value* toes =
            documentJsonMember(*migratedRegions, "right-foot-toes");
        double value = 0.0;
        check(head && documentJsonReadNumber(*head, "elasticity", value) &&
                  closef(static_cast<float>(value), patternValue(0, 0)),
              "legacy index 0 maps to stable id head");
        check(face && documentJsonReadNumber(*face, "elasticity", value) &&
                  closef(static_cast<float>(value), patternValue(17, 0)),
              "legacy index 17 maps to stable id face");
        check(toes && documentJsonReadNumber(*toes, "freckle", value) &&
                  closef(static_cast<float>(value), patternValue(35, 15)),
              "legacy index 35 maps to stable id right-foot-toes");
    }

    CharacterAnatomyProfile loaded;
    error.clear();
    check(loaded.fromJson(legacy, &error),
          "legacy v1 profile loads through migration: " + error);
    check(loaded.schemaVersion == CharacterAnatomySchema::kCurrentVersion,
          "legacy profile upgrades schemaVersion to current");
    check(closeSnapshots(snapshotRegions(loaded.skin), expected),
          "legacy positional regions preserve all 36x16 semantic values");
    check(loaded.canonicalJson() == canonical &&
              loaded.contentHash() == hash,
          "legacy migrated profile equals equivalent current profile "
          "(canonical JSON/hash)");

    geojson::Value withoutVersion = toLegacyV1Json(profile, false);
    CharacterAnatomyProfile legacyNoVersion;
    check(legacyNoVersion.fromJson(withoutVersion, &error) &&
              closeSnapshots(snapshotRegions(legacyNoVersion.skin), expected) &&
              legacyNoVersion.canonicalJson() == canonical,
          "missing schemaVersion is treated as migrated legacy v1");

    // Idempotence: migrating the current (schema-4) document is a no-op.
    geojson::Value migratedCurrent;
    check(CharacterAnatomySchema::migrateToCurrent(legacy, migratedCurrent,
                                                   &error),
          "legacy document migrates through current schema 4");
    geojson::Value migratedAgain;
    check(CharacterAnatomySchema::migrateToCurrent(migratedCurrent,
                                                   migratedAgain, &error) &&
              documentJsonString(migratedCurrent) ==
                  documentJsonString(migratedAgain),
          "migration is idempotent on already current schema-4 JSON");
    CharacterAnatomyProfile fromMigrated;
    check(fromMigrated.fromJson(migratedCurrent, &error) &&
              fromMigrated.contentHash() == hash,
          "migrated JSON loads directly with identical hash");

    // Missing/short/malformed legacy arrays default only affected regions and
    // never corrupt adjacent valid entries.
    geojson::Value partial = parseJson(
        "{\"schemaVersion\":1,\"skin\":{\"regions\":["
        "{\"elasticity\":1.44,\"freckle\":1.22},"
        "42,"
        "{\"roughness\":1.77},"
        "null,"
        "{\"pore\":0.66}"
        "]}}");
    CharacterAnatomyProfile partialLoaded;
    error.clear();
    check(partialLoaded.fromJson(partial, &error),
          "partial/malformed legacy array loads safely: " + error);
    const CharacterAnatomyProfile defaults =
        CharacterAnatomyProfile::defaultHuman();
    check(closef(partialLoaded.skin.region[0].elasticity, 1.44f) &&
              closef(partialLoaded.skin.region[0].freckle, 1.22f) &&
              closef(partialLoaded.skin.region[0].roughness,
                     defaults.skin.region[0].roughness),
          "partial legacy region overrides present fields and defaults others");
    check(closef(partialLoaded.skin.region[1].elasticity,
                 defaults.skin.region[1].elasticity),
          "malformed legacy entry does not corrupt its region");
    check(closef(partialLoaded.skin.region[2].roughness, 1.77f) &&
              closef(partialLoaded.skin.region[2].elasticity,
                     defaults.skin.region[2].elasticity),
          "legacy entry after malformed entry loads with defaults for missing");
    check(closef(partialLoaded.skin.region[4].pore, 0.66f) &&
              closef(partialLoaded.skin.region[3].pore,
                     defaults.skin.region[3].pore),
          "null legacy entry is skipped without shifting later indices");
    check(closeSnapshots(snapshotRegions(partialLoaded.skin),
                         [&]() {
                             RegionSnapshot s = snapshotRegions(defaults.skin);
                             readSnapshotRegion(partialLoaded.skin.region[0], s[0]);
                             readSnapshotRegion(partialLoaded.skin.region[2], s[2]);
                             readSnapshotRegion(partialLoaded.skin.region[4], s[4]);
                             return s;
                         }()),
          "full partial migration semantic snapshot matches explicit edits");

    // Legacy trailing entries beyond 36 are ignored; first 36 preserved.
    geojson::Value longLegacy = toLegacyV1Json(profile);
    geojson::Value* longSkin = documentJsonMutableMember(longLegacy, "skin");
    geojson::Value* longRegions = documentJsonMutableMember(*longSkin, "regions");
    longRegions->array.push_back(parseJson("{\"elasticity\":2.4}"));
    longRegions->array.push_back(parseJson("{\"elasticity\":2.3}"));
    CharacterAnatomyProfile longLoaded;
    check(longLoaded.fromJson(longLegacy, &error) &&
              closeSnapshots(snapshotRegions(longLoaded.skin), expected),
          "legacy arrays longer than 36 ignore trailing entries safely");

    // Migration is separate from validation: out-of-range values are preserved
    // by migration and rejected by fromJson/validate.
    geojson::Value badValues = parseJson(
        "{\"schemaVersion\":1,\"fat\":{\"overallBodyFat\":2.0},"
        "\"skin\":{\"regions\":[{\"elasticity\":9.0}]}}");
    geojson::Value badMigrated;
    check(CharacterAnatomySchema::migrateToCurrent(badValues, badMigrated,
                                                   &error),
          "migration is structural and does not sanitize/validate ranges");
    double badFat = 0.0;
    const geojson::Value* badFatNode =
        documentJsonMember(badMigrated, "fat");
    check(badFatNode &&
              documentJsonReadNumber(*badFatNode, "overallBodyFat", badFat) &&
              closef(static_cast<float>(badFat), 2.0f),
          "migration preserves raw out-of-range numeric values");
    CharacterAnatomyProfile rejected;
    rejected.skin.melanin = 0.25f;
    error.clear();
    check(!rejected.fromJson(badValues, &error) && !error.empty(),
          "fromJson rejects out-of-range values after migration");
    check(closef(rejected.skin.melanin, 0.25f),
          "rejected migrated profile leaves destination unchanged");

    // Wrong container type in v1 is rejected rather than reinterpreted.
    geojson::Value badShape = parseJson(
        "{\"schemaVersion\":1,\"skin\":{\"regions\":\"oops\"}}");
    check(!CharacterAnatomySchema::migrateV1ToV2(badShape, badMigrated,
                                                 &error),
          "invalid legacy regions container is rejected");
}

static void testIdentifierBasedSerializationHandling() {
    std::string error;
    // New object format with scrambled order, unknown ids and malformed
    // entries/fields: valid regions must be preserved, others defaulted, unknown
    // ids safely ignored.
    geojson::Value doc = parseJson(
        "{\"schemaVersion\":2,\"skin\":{\"regions\":{"
        "\"right-little-finger\":{\"elasticity\":1.42,\"sneaky\":\"ignored\"},"
        "\"unknown-region\":{\"elasticity\":2.4},"
        "\"left-eye\":\"not-an-object\","
        "\"head\":5,"
        "\"nose\":{\"poreIntensity\":\"bad\",\"freckle\":1.33,"
        "\"roughness\":0.77},"
        "\"thorax\":{\"thickness\":1.19}"
        "}}}");
    CharacterAnatomyProfile loaded;
    check(loaded.fromJson(doc, &error),
          "identifier-based scrambled document loads: " + error);
    const CharacterAnatomyProfile defaults =
        CharacterAnatomyProfile::defaultHuman();
    check(closef(loaded.skin.region[static_cast<size_t>(
                     CharacterRegion::RightLittleFinger)].elasticity,
                 1.42f) &&
              closef(loaded.skin.region[static_cast<size_t>(
                         CharacterRegion::RightLittleFinger)].freckle,
                     defaults.skin.region[static_cast<size_t>(
                         CharacterRegion::RightLittleFinger)].freckle),
          "unknown fields/defaults handled inside valid id entry");
    check(closef(loaded.skin.region[static_cast<size_t>(
                     CharacterRegion::Nose)].roughness,
                 0.77f) &&
              closef(loaded.skin.region[static_cast<size_t>(
                         CharacterRegion::Nose)].freckle,
                     1.33f) &&
              closef(loaded.skin.region[static_cast<size_t>(
                         CharacterRegion::Nose)].poreIntensity,
                     defaults.skin.region[static_cast<size_t>(
                         CharacterRegion::Nose)].poreIntensity),
          "malformed field value is ignored without corrupting siblings");
    check(closef(loaded.skin.region[static_cast<size_t>(
                     CharacterRegion::Thorax)].thickness,
                 1.19f) &&
              closef(loaded.skin.region[static_cast<size_t>(
                         CharacterRegion::Head)].elasticity,
                     defaults.skin.region[static_cast<size_t>(
                         CharacterRegion::Head)].elasticity) &&
              closef(loaded.skin.region[static_cast<size_t>(
                         CharacterRegion::LeftEye)].elasticity,
                     defaults.skin.region[static_cast<size_t>(
                         CharacterRegion::LeftEye)].elasticity),
          "malformed entries skipped and unspecified regions default");

    const geojson::Value saved = loaded.toJson();
    const geojson::Value* savedSkin = documentJsonMember(saved, "skin");
    const geojson::Value* savedRegions =
        savedSkin ? documentJsonMember(*savedSkin, "regions") : nullptr;
    check(savedRegions && savedRegions->isObject() &&
              savedRegions->object.size() == kCharacterRegionCount &&
              !documentJsonMember(*savedRegions, "unknown-region") &&
              documentJsonMember(*savedRegions, "right-little-finger") != nullptr,
          "canonical write emits all known ids and safely omits unknown id");
    CharacterAnatomyProfile resaved;
    check(resaved.fromJson(saved, &error) &&
              resaved.contentHash() == loaded.contentHash(),
          "canonical rewrite of scrambled input is stable");

    // v2 with legacy array or wrong type must not be reinterpreted.
    geojson::Value v2Array = parseJson(
        "{\"schemaVersion\":2,\"skin\":{\"regions\":[{\"elasticity\":1.1}]}}");
    check(!CharacterAnatomySchema::migrateToCurrent(v2Array, doc, &error),
          "schemaVersion 2 rejects legacy positional array");
    CharacterAnatomyProfile rejected;
    check(!rejected.fromJson(v2Array, &error),
          "fromJson rejects schemaVersion 2 positional array");
    geojson::Value v2String = parseJson(
        "{\"schemaVersion\":2,\"skin\":{\"regions\":\"head\"}}");
    check(!rejected.fromJson(v2String, &error),
          "fromJson rejects malformed regions container");

    // Equivalent profile loaded from legacy v1 array vs new v2 object with a
    // different member order produces identical canonical output and hash.
    CharacterAnatomyProfile pattern = patternedProfile();
    geojson::Value legacy = toLegacyV1Json(pattern);
    geojson::Value current = pattern.toJson();
    // Reverse region member order in the current document to prove input order
    // does not affect canonical output.
    geojson::Value* currentSkin = documentJsonMutableMember(current, "skin");
    geojson::Value* currentRegions =
        documentJsonMutableMember(*currentSkin, "regions");
    std::reverse(currentRegions->object.begin(), currentRegions->object.end());
    CharacterAnatomyProfile fromLegacy;
    CharacterAnatomyProfile fromCurrent;
    check(fromLegacy.fromJson(legacy, &error) &&
              fromCurrent.fromJson(current, &error),
          "equivalent legacy/current profiles both load");
    check(fromLegacy.canonicalJson() == fromCurrent.canonicalJson() &&
              fromLegacy.contentHash() == fromCurrent.contentHash(),
          "equivalent legacy/current profiles have identical canonical output "
          "and content hash");
}

static void testCanonicalDeterminismAndHashStability() {
    std::string error;
    CharacterAnatomyProfile profile = patternedProfile();
    const std::string first = profile.canonicalJson();
    for (int i = 0; i < 5; ++i)
        check(profile.canonicalJson() == first,
              "canonicalJson repeat is byte-identical");

    // Exact fixed canonical hash for the v3 default profile (stability pin).
    CharacterAnatomyProfile defaults = CharacterAnatomyProfile::defaultHuman();
    const uint64_t defaultHash = defaults.contentHash();
    constexpr uint64_t kExpectedDefaultAnatomyHashV5 = 9474397929893647082ull;
    std::cout << "DEFAULT_ANATOMY_HASH=" << defaultHash << "\n";
    check(defaultHash == kExpectedDefaultAnatomyHashV5,
          "schema-5 default profile content hash matches pinned value");
    check(defaults.canonicalJson() == documentJsonString(defaults.toJson()),
          "default canonical serialization matches toJson");
    check(defaults.canonicalJson().find("\"schemaVersion\": 5") !=
              std::string::npos &&
              defaults.canonicalJson().find("\"generation\"") !=
                  std::string::npos &&
              defaults.canonicalJson().find("\"hair\"") !=
                  std::string::npos,
          "canonical JSON has explicit schemaVersion 5, hair, pigmentation and generation");

    // Negative zero normalizes identically to +0.
    CharacterAnatomyProfile negZero = defaults;
    CharacterAnatomyProfile posZero = defaults;
    negZero.restingMuscleActivation = -0.0f;
    posZero.restingMuscleActivation = 0.0f;
    check(negZero.canonicalJson() == posZero.canonicalJson() &&
              negZero.contentHash() == posZero.contentHash() &&
              negZero.canonicalJson().find("-0") == std::string::npos,
          "canonical numeric formatting normalizes negative zero");

    // Map overrides serialize by std::map order, independent of insertion order.
    CharacterAnatomyProfile mapA = defaults;
    CharacterAnatomyProfile mapB = defaults;
    mapA.muscleVolumeOverrides["z"] = 1.2f;
    mapA.muscleVolumeOverrides["a"] = 0.8f;
    mapB.muscleVolumeOverrides["a"] = 0.8f;
    mapB.muscleVolumeOverrides["z"] = 1.2f;
    check(mapA.canonicalJson() == mapB.canonicalJson() &&
              mapA.contentHash() == mapB.contentHash(),
          "map override canonical order is insertion-independent");

    // Exemplar edit changes hash and roundtrip remains stable.
    CharacterAnatomyProfile edited = profile;
    edited.skin.region[static_cast<size_t>(CharacterRegion::Face)].follicle =
        1.91f;
    check(edited.contentHash() != profile.contentHash(),
          "edited region modifier changes content hash");
    CharacterAnatomyProfile roundtrip;
    check(roundtrip.fromJson(edited.toJson(), &error) &&
              roundtrip.contentHash() == edited.contentHash(),
          "edited profile hash stable across canonical round-trip");

    // Schema version is explicitly part of serialization/hash while validation
    // still enforces only the current version.
    CharacterAnatomyProfile oldVersion = defaults;
    oldVersion.schemaVersion = 1u;
    check(oldVersion.canonicalJson() != defaults.canonicalJson() &&
              oldVersion.contentHash() != defaults.contentHash() &&
              !oldVersion.validate(&error),
          "schema version participates in serialization/hash and validation");

    // CharacterDefinition integration and legacy definition defaults.
    CharacterDefinition definition = CharacterDefinition::defaultHuman();
    check(definition.validate(&error),
          "default character definition validates: " + error);
    const std::string defJson = documentJsonString(definition.toJson());
    CharacterDefinition defRoundtrip;
    check(defRoundtrip.fromJson(definition.toJson(), &error) &&
              documentJsonString(defRoundtrip.toJson()) == defJson &&
              defRoundtrip.contentHash() == definition.contentHash(),
          "character definition canonical JSON/hash round-trip deterministic");
    CharacterDefinition editedDef = definition;
    editedDef.anatomy.skin.region[static_cast<size_t>(
        CharacterRegion::Pelvis)].roughness = 1.62f;
    check(editedDef.contentHash() != definition.contentHash(),
          "character definition hash includes anatomy region edit");
    geojson::Value legacyDefJson = definition.toJson();
    auto& members = legacyDefJson.object;
    members.erase(std::remove_if(members.begin(), members.end(),
                                 [](const auto& entry) {
                                     return entry.first == "anatomy";
                                 }),
                  members.end());
    CharacterDefinition legacyDef;
    check(legacyDef.fromJson(legacyDefJson, &error) &&
              legacyDef.anatomy.schemaVersion ==
                  CharacterAnatomySchema::kCurrentVersion &&
              legacyDef.anatomy.contentHash() == defaults.contentHash(),
          "legacy definition without anatomy loads current default profile");
    definition.anatomy = edited;
    CharacterDefinition withPattern;
    check(withPattern.fromJson(definition.toJson(), &error) &&
              withPattern.anatomy.contentHash() == edited.contentHash() &&
              withPattern.anatomy.schemaVersion ==
                  CharacterAnatomySchema::kCurrentVersion &&
              withPattern.validate(&error),
          "definition with patterned anatomy round-trips semantically");
}

static bool sameWords(const std::vector<glm::vec4>& a,
                      const std::vector<glm::vec4>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].x != b[i].x || a[i].y != b[i].y || a[i].z != b[i].z ||
            a[i].w != b[i].w)
            return false;
    return true;
}

static void testRepositoryCharacterDocumentsAndSidecar() {
    std::string error;
    const std::filesystem::path sceneDir = "assets/scenes";
    const std::filesystem::path humanPath =
        sceneDir / "human-character.vkscene";
    geojson::Value humanDoc;
    check(geojson::parseFile(humanPath.string(), humanDoc, error),
          "human-character.vkscene parses: " + error);
    const geojson::Value* config =
        documentJsonMember(humanDoc, "sceneConfiguration");
    const geojson::Value* character =
        config ? documentJsonMember(*config, "character") : nullptr;
    check(character && character->isObject(),
          "human-character scene has character block");
    CharacterDefinition human;
    if (character) {
        check(human.fromJson(*character, &error),
              "human-character definition loads with migration: " + error);
        check(human.validate(&error),
              "human-character definition validates: " + error);
        check(human.anatomy.schemaVersion ==
                  CharacterAnatomySchema::kCurrentVersion,
              "human-character anatomy upgrades to current schema");
        const auto& anatomy = human.anatomy;
        check(anatomy.bodyType == BodyTypePreset::Average &&
                  closef(anatomy.proportions.height, 1.75f) &&
                  closef(anatomy.proportions.shoulderWidth, 0.41f) &&
                  closef(anatomy.proportions.chestWidth, 0.30f) &&
                  closef(anatomy.proportions.waistWidth, 0.27f) &&
                  closef(anatomy.proportions.hipWidth, 0.32f) &&
                  closef(anatomy.proportions.muscleVolumeScale, 1.0f),
              "human-character authored proportions preserved semantically");
        check(closef(anatomy.fat.overallBodyFat, 0.16f) &&
                  closef(anatomy.fat.subcutaneous, 1.0f) &&
                  closef(anatomy.fat.visceral, 0.25f) &&
                  closef(anatomy.fat.facialBuccal, 0.30f) &&
                  closef(anatomy.fat.facialMalar, 0.27f),
              "human-character authored fat values preserved semantically");
        check(closef(anatomy.skin.epidermisThicknessMm, 0.08f) &&
                  closef(anatomy.skin.dermisThicknessMm, 1.40f) &&
                  closef(anatomy.skin.elasticity, 0.55f) &&
                  closef(anatomy.skin.tension, 0.50f) &&
                  closef(anatomy.skin.roughness, 0.45f),
              "human-character authored skin values preserved semantically");
        check(closef(anatomy.muscleTone, 0.50f) &&
                  closef(anatomy.restingMuscleActivation, 0.06f) &&
                  closef(anatomy.breathingRateHz, 0.25f) &&
                  closef(anatomy.breathingAmplitude, 0.60f) &&
                  closef(anatomy.heartbeatRateHz, 1.20f) &&
                  closef(anatomy.heartbeatAmplitude, 0.15f) &&
                  closef(anatomy.posturalSwayAmplitude, 0.25f) &&
                  anatomy.microMotionEnabled &&
                  anatomy.visualizationMode ==
                      CharacterVisualizationMode::Complete &&
                  anatomy.visibleLayerMask == 2097151ull,
              "human-character authored animation/visualization fields "
              "preserved semantically");
        const CharacterAnatomyProfile defaults =
            CharacterAnatomyProfile::defaultHuman();
        check(closef(anatomy.skin.melanin, defaults.skin.melanin) &&
                  closef(anatomy.skin.freckleIntensity,
                         defaults.skin.freckleIntensity) &&
                  closef(anatomy.skin.stratumCorneumFraction,
                         defaults.skin.stratumCorneumFraction) &&
                  anatomy.skeletal.preset == SkeletalProfilePreset::Custom &&
                  anatomy.dental.permanentDentition,
              "human-character missing blocks/fields receive current defaults");
        check(closeSnapshots(snapshotRegions(anatomy.skin),
                             snapshotRegions(defaults.skin)),
              "human-character missing regions receive all 36 defaults");

        // Saving the legacy document produces current canonical keyed ids and
        // stable re-load/hash.
        const geojson::Value saved = human.toJson();
        const geojson::Value* savedAnatomy =
            documentJsonMember(saved, "anatomy");
        const geojson::Value* savedSkin =
            savedAnatomy ? documentJsonMember(*savedAnatomy, "skin") : nullptr;
        const geojson::Value* savedRegions =
            savedSkin ? documentJsonMember(*savedSkin, "regions") : nullptr;
        check(savedAnatomy && savedSkin && savedRegions &&
                  savedRegions->isObject() &&
                  savedRegions->object.size() == kCharacterRegionCount,
              "saving human-character writes canonical identifier-keyed regions");
        CharacterDefinition humanReload;
        check(humanReload.fromJson(saved, &error) &&
                  humanReload.contentHash() == human.contentHash() &&
                  humanReload.anatomy.contentHash() ==
                      anatomy.contentHash(),
              "saved human-character definition round-trips with stable hash");
    }

    // All repository scene character definitions still load/validate and
    // round-trip under the current schema.
    size_t sceneCharacterCount = 0;
    if (std::filesystem::exists(sceneDir)) {
        for (const auto& entry :
             std::filesystem::directory_iterator(sceneDir)) {
            if (entry.path().extension() != ".vkscene") continue;
            geojson::Value root;
            std::string parseError;
            if (!geojson::parseFile(entry.path().string(), root, parseError)) {
                check(false, "scene parses for persistence scan: " +
                                 entry.path().filename().string() + ": " +
                                 parseError);
                continue;
            }
            const geojson::Value* sceneConfig =
                documentJsonMember(root, "sceneConfiguration");
            const geojson::Value* characterNode =
                sceneConfig ? documentJsonMember(*sceneConfig, "character")
                            : nullptr;
            if (!characterNode || !characterNode->isObject()) continue;
            ++sceneCharacterCount;
            CharacterDefinition def;
            std::string sceneError;
            check(def.fromJson(*characterNode, &sceneError) &&
                      def.validate(&sceneError),
                  "scene character loads/validates: " +
                      entry.path().filename().string() + ": " + sceneError);
            check(def.anatomy.schemaVersion ==
                      CharacterAnatomySchema::kCurrentVersion,
                  "scene character migrates to current schema: " +
                      entry.path().filename().string());
            CharacterDefinition rt;
            check(rt.fromJson(def.toJson(), &sceneError) &&
                      rt.contentHash() == def.contentHash() &&
                      rt.anatomy.contentHash() ==
                          def.anatomy.contentHash(),
                  "scene character canonical round-trip/hash stable: " +
                      entry.path().filename().string());
        }
    }
    check(sceneCharacterCount >= 8,
          "repository scene scan covered existing character documents (count=" +
              std::to_string(sceneCharacterCount) + ")");

    // Skin GPU sidecar layout/ordering unchanged and legacy-load sidecar equals
    // default profile sidecar bit-for-bit.
    check(CharacterSkinGpuSidecar::kVersion == 3u &&
              CharacterSkinGpuSidecar::kHeaderWords == 8u &&
              CharacterSkinGpuSidecar::kRegionWords == 4u &&
              CharacterSkinGpuSidecar::kNailFrameWords == 3u &&
              CharacterSkinGpuSidecar::kNailFrameCount == 20u &&
              CharacterSkinGpuSidecar::kRegionOffset == 8u &&
              CharacterSkinGpuSidecar::kNailFrameOffset == 152u &&
              CharacterSkinGpuSidecar::kLegacyTotalWords == 212u &&
              CharacterSkinGpuSidecar::kPigmentationHeaderOffset == 212u &&
              CharacterSkinGpuSidecar::kPigmentationRegionOffset == 214u &&
              CharacterSkinGpuSidecar::kTotalWords == 286u,
          "GPU skin sidecar version-3 286-word layout constants");
    std::array<float, kCharacterRegionCount> drivers{};
    std::array<CharacterNailFrame, 20> frames{};
    std::vector<glm::vec4> defaultWords;
    std::vector<glm::vec4> loadedWords;
    CharacterAnatomyProfile defaults =
        CharacterAnatomyProfile::defaultHuman();
    // Schema <=3 documents migrate with the legacy scalar path pinned;
    // compare against the equivalent legacy-mode current profile.
    defaults.skin.pigmentation.useChromophoreModel = false;
    const uint32_t offA = CharacterSkinGpuSidecar::append(
        defaultWords, defaults.skin, drivers, frames);
    const uint32_t offB = CharacterSkinGpuSidecar::append(
        loadedWords, human.anatomy.skin, drivers, frames);
    check(offA == 0u && offB == 0u &&
              defaultWords.size() ==
                  CharacterSkinGpuSidecar::kTotalWords &&
              loadedWords.size() ==
                  CharacterSkinGpuSidecar::kTotalWords &&
              sameWords(defaultWords, loadedWords),
          "legacy-loaded human-character skin sidecar matches legacy-mode defaults");
    float roughness = 0.0f, pore = 0.0f, wrinkle = 0.0f, sss = 0.0f,
          oiliness = 0.0f, melanin = 0.0f, thicknessMm = 0.0f,
          wrinkleDriver = 0.0f;
    check(CharacterSkinGpuSidecar::decodeRegion(
              loadedWords, 0u, CharacterRegion::Face, roughness, pore,
              wrinkle, sss, oiliness, melanin, thicknessMm, wrinkleDriver) &&
              closef(melanin, defaults.skin.regionMelanin(
                                  CharacterRegion::Face)) &&
              closef(roughness, defaults.skin.regionRoughness(
                                    CharacterRegion::Face)) &&
              closef(thicknessMm, defaults.skin.totalThicknessMm(
                                      CharacterRegion::Face)),
          "sidecar regional semantic decode matches current profile behavior");
}

static void testSchema3GenerationMetadata() {
    std::string error;
    CharacterAnatomyProfile profile = patternedProfile();
    check(!profile.variation.generated &&
              profile.variation.referenceDatasetId.empty(),
          "default schema-3 profile carries non-generated metadata");
    profile.variation.generated = true;
    profile.variation.algorithmId = "gaussian-copula-bounded-profile-mapping";
    profile.variation.algorithmVersion = 1u;
    profile.variation.referenceDatasetId = "ansur2-male";
    profile.variation.referenceDatasetVersion = "1.0.0";
    profile.variation.referenceDatasetHash = "0123456789abcdef";
    profile.variation.seed = 18446744073709551615ull;
    profile.variation.variationIntensity = 0.75f;
    profile.variation.hasAgeOverride = true;
    profile.variation.ageYears = 44.0f;
    profile.variation.hasStatureOverride = true;
    profile.variation.statureMeters = 1.82f;
    profile.variation.hasBodyCompositionOverride = true;
    profile.variation.bodyMassIndex = 24.5f;
    profile.variation.fieldOverrides["skeletal.cranialWidthScale"] = 1.03f;
    profile.variation.fieldOverrides["skin.melanin"] = 0.40f;
    check(profile.validate(&error),
          "profile with full generation metadata validates: " + error);
    const std::string canonical = profile.canonicalJson();
    const uint64_t hash = profile.contentHash();
    geojson::Value json = profile.toJson();
    const geojson::Value* generation = documentJsonMember(json, "generation");
    check(generation && generation->isObject(),
          "schema-3 writes generation metadata object");
    CharacterAnatomyProfile loaded;
    check(loaded.fromJson(json, &error),
          "schema-3 generation metadata round-trips: " + error);
    check(loaded.variation == profile.variation &&
              loaded.canonicalJson() == canonical &&
              loaded.contentHash() == hash,
          "generation metadata/schema-seed/options preserve canonical JSON/hash");
    std::string seedString;
    check(generation &&
              documentJsonReadString(*generation, "seed", seedString) &&
              seedString == "18446744073709551615",
          "64-bit seed persists as exact decimal string");
    CharacterAnatomyProfile changed = profile;
    changed.variation.seed ^= 1ull;
    check(changed.contentHash() != hash &&
              changed.canonicalJson() != canonical,
          "seed metadata participates in canonical JSON/content hash");
    changed = profile;
    changed.variation.fieldOverrides["skin.melanin"] = 0.41f;
    check(changed.contentHash() != hash,
          "override metadata participates in content hash");
    // Schema-2 document without generation migrates to schema-3 defaults with
    // identical profile hash to a default-metadata schema-3 profile.
    CharacterAnatomyProfile v2 = patternedProfile();
    v2.variation = CharacterVariationMetadata{};
    geojson::Value v2Json = v2.toJson();
    documentJsonSetMember(v2Json, "schemaVersion", numberValue(2.0));
    auto& members = v2Json.object;
    members.erase(std::remove_if(members.begin(), members.end(),
                                 [](const auto& entry) {
                                     return entry.first == "generation";
                                 }),
                  members.end());
    CharacterAnatomyProfile migrated;
    check(migrated.fromJson(v2Json, &error) &&
              migrated.schemaVersion == 5u &&
              !migrated.variation.generated &&
              migrated.canonicalJson() == v2.canonicalJson() &&
              migrated.contentHash() == v2.contentHash(),
          "schema-2 document migrates to schema 5 with legacy pigmentation, "
          "neutral hair and stable values/hash");
    // Malformed schema-3 generation block rejects without mutating target.
    geojson::Value malformed = profile.toJson();
    documentJsonSetMember(malformed, "generation", parseJson("\"bad\""));
    CharacterAnatomyProfile target = profile;
    target.skin.melanin = 0.23f;
    check(!target.fromJson(malformed, &error) && !error.empty() &&
              closef(target.skin.melanin, 0.23f),
          "malformed generation block rejected without mutating destination");
    check(!CharacterAnatomyProfile{}.fromJson(
              parseJson("{\"schemaVersion\":7}"), &error) &&
              !error.empty(),
          "schema version 7 rejected before interpretation");
}

int main() {
    testSchemaVersionsAndValidationSeparation();
    testAllRegionsAndModifiersRoundTrip();
    testLegacyPositionalArrayMigration();
    testIdentifierBasedSerializationHandling();
    testCanonicalDeterminismAndHashStability();
    testSchema3GenerationMetadata();
    testRepositoryCharacterDocumentsAndSidecar();
    std::cout << "human_anatomy_persistence_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
