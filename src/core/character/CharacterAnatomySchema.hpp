#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/character/CharacterRegion.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Explicit persistence schema versions and forward migration for
// CharacterAnatomyProfile JSON documents. Migration is a pure JSON transform
// kept separate from runtime sanitization and validation: it preserves stored
// values and only upgrades structural representation/version markers.
//
// Supported range: schemaVersion 1 (legacy positional skin-region array; an
// absent schemaVersion is treated as 1), 2 (identifier-keyed skin regions),
// 3 (schema 2 plus persistent CharacterVariationMetadata generation block) and
// 4 (current: schema 3 plus the explicit SkinPigmentation chromophore block and
// per-region chromophore modifiers; migrated older documents pin the legacy
// scalar melanin path so their appearance is preserved). Versions newer than
// the current version are rejected before any data is interpreted.
class CharacterAnatomySchema {
public:
    static constexpr uint32_t kCurrentVersion = 4u;
    static constexpr uint32_t kMinSupportedVersion = 1u;

    static bool isSupportedVersion(uint32_t version);

    // Reads the declared schema version from a profile JSON object. A missing
    // member means legacy version 1. Rejects non-numeric, non-integral,
    // non-positive and future versions with a descriptive error.
    static bool parseVersion(const geojson::Value& node, uint32_t& outVersion,
                             std::string* error = nullptr);

    // Deterministically migrates a supported historical profile JSON object to
    // the current schema. Does not sanitize or validate field ranges. On
    // failure `out` is left untouched.
    static bool migrateToCurrent(const geojson::Value& source,
                                 geojson::Value& out,
                                 std::string* error = nullptr);

    // Explicit version 1 -> version 2 step: converts the positional
    // skin.regions array (indexed by stable CharacterRegion enum ordinals 0..35)
    // into an object keyed by characterRegionId() and stamps schemaVersion 2.
    // Missing and malformed entries are skipped so other regions/defaults are
    // not corrupted.
    static bool migrateV1ToV2(const geojson::Value& source, geojson::Value& out,
                              std::string* error = nullptr);

    // Explicit version 2 -> version 3 step: validates the schema-2 region
    // shape, copies all schema-2 data unchanged, stamps schemaVersion 3 and
    // installs the neutral default generation metadata block. Schema-2
    // migration semantics (v1 -> v2) are unchanged.
    static bool migrateV2ToV3(const geojson::Value& source, geojson::Value& out,
                              std::string* error = nullptr);

    // Explicit version 3 -> version 4 step: copies all schema-3 data unchanged,
    // stamps schemaVersion 4 and installs skin.pigmentation with the legacy
    // scalar melanin path authoritative (`useChromophoreModel: false`) plus
    // deterministic default chromophore values, preserving schema-3
    // appearance. Per-region chromophore modifier defaults are supplied by
    // the current-schema parser when absent.
    static bool migrateV3ToV4(const geojson::Value& source, geojson::Value& out,
                              std::string* error = nullptr);

    // Canonical serialization order for the 36 regions: lexicographic by stable
    // characterRegionId(), independent of enum order.
    static std::vector<CharacterRegion> canonicalRegionOrder();
};
