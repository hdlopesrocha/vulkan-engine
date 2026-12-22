#pragma once

#include <cstdint>
#include <string>

// Persistent semantic identifier for an anatomical structure. The canonical
// string is authoritative; the cached hash is for lookup/diagnostics only and
// never replaces equality or serialization of the string id.
class AnatomicalId {
public:
    AnatomicalId() = default;
    explicit AnatomicalId(std::string canonicalPath);

    const std::string& path() const { return path_; }
    uint64_t cachedHash() const { return cachedHash_; }
    bool empty() const { return path_.empty(); }
    bool operator==(const AnatomicalId& other) const {
        return path_ == other.path_;
    }
    bool operator!=(const AnatomicalId& other) const {
        return !(*this == other);
    }
    bool operator<(const AnatomicalId& other) const {
        return path_ < other.path_;
    }

    static uint64_t hashPath(const std::string& text);

private:
    std::string path_;
    uint64_t cachedHash_ = 0;
};
