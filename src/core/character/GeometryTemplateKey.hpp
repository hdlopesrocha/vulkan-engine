#pragma once

#include <cstdint>
#include <string>

// Stable key for one immutable CharacterGeometryTemplate. Runtime dense
// indices never appear here; contentHash identifies the geometry payload.
struct GeometryTemplateKey {
    std::string nameSpace = "human.base";
    std::string name;
    uint32_t schemaVersion = 1;
    uint64_t contentHash = 0;

    bool valid() const { return !name.empty() && schemaVersion > 0; }
    std::string canonicalString() const;
    bool operator==(const GeometryTemplateKey& other) const;
    bool operator!=(const GeometryTemplateKey& other) const {
        return !(*this == other);
    }
    bool operator<(const GeometryTemplateKey& other) const;
};
