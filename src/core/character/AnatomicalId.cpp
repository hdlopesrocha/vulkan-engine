#include "src/core/character/AnatomicalId.hpp"

#include <utility>

AnatomicalId::AnatomicalId(std::string canonicalPath)
    : path_(std::move(canonicalPath)) {
    cachedHash_ = hashPath(path_);
}

uint64_t AnatomicalId::hashPath(const std::string& text) {
    uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}
