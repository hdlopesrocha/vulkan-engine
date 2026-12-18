#include "src/geometry/materials/TextureMaterialMixer.hpp"
#include "src/core/types/BrushIndex.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr float kEpsilon = 1.0e-6f;

int findEntry(const TextureMaterialMixer& mixer, uint32_t material) {
    for (size_t i = 0; i < mixer.entries.size(); ++i)
        if (mixer.entries[i].material == material) return static_cast<int>(i);
    return -1;
}

float weightSum(const TextureMaterialMixer& mixer) {
    float sum = 0.0f;
    for (const TextureMaterialMixer::Entry& entry : mixer.entries)
        sum += std::max(entry.weight, 0.0f);
    return sum;
}

} // namespace

int TextureMaterialMixer::addMaterial(uint32_t material, float weight) {
    if (!std::isfinite(weight) || weight < 0.0f) return -1;
    const int existing = findEntry(*this, material);
    if (existing >= 0) {
        entries[static_cast<size_t>(existing)].weight += weight;
        return existing;
    }
    if (entries.size() >= kMaxContributions) return -1;
    Entry entry;
    entry.material = material;
    entry.weight = weight;
    entries.push_back(entry);
    return static_cast<int>(entries.size() - 1);
}

bool TextureMaterialMixer::removeMaterial(uint32_t material) {
    const auto before = entries.size();
    entries.erase(std::remove_if(entries.begin(), entries.end(),
                                 [material](const Entry& e) { return e.material == material; }),
                  entries.end());
    return entries.size() != before;
}

bool TextureMaterialMixer::setWeight(uint32_t material, float weight) {
    if (!std::isfinite(weight) || weight < 0.0f) return false;
    const int index = findEntry(*this, material);
    if (index < 0) return false;
    entries[static_cast<size_t>(index)].weight = weight;
    return true;
}

float TextureMaterialMixer::weightOf(uint32_t material) const {
    const int index = findEntry(*this, material);
    return index < 0 ? 0.0f : entries[static_cast<size_t>(index)].weight;
}

const TextureMaterialMixer::Entry* TextureMaterialMixer::entryFor(uint32_t material) const {
    const int index = findEntry(*this, material);
    return index < 0 ? nullptr : &entries[static_cast<size_t>(index)];
}

bool TextureMaterialMixer::normalize() {
    const float sum = weightSum(*this);
    if (!(sum > kEpsilon)) return false;
    for (Entry& entry : entries) entry.weight = std::max(entry.weight, 0.0f) / sum;
    return true;
}

bool TextureMaterialMixer::valid(uint32_t materialCount) const {
    if (entries.empty() || entries.size() > kMaxContributions) return false;
    for (const Entry& entry : entries) {
        if (materialCount != 0 && static_cast<uint32_t>(brushBaseIndex(static_cast<int>(entry.material))) >= materialCount) return false;
        if (!std::isfinite(entry.weight) || entry.weight < 0.0f) return false;
    }
    return weightSum(*this) > kEpsilon;
}

void TextureMaterialMixer::replace(const TextureMaterialMixer& other) {
    name = other.name;
    entries = other.entries;
}

void TextureMaterialMixer::merge(const TextureMaterialMixer& other, float factor) {
    const float f = std::clamp(factor, 0.0f, 1.0f);
    for (Entry& entry : entries) entry.weight *= (1.0f - f);
    for (const Entry& incoming : other.entries) {
        if (!std::isfinite(incoming.weight) || incoming.weight <= 0.0f) continue;
        const int index = findEntry(*this, incoming.material);
        if (index >= 0) {
            entries[static_cast<size_t>(index)].weight += incoming.weight * f;
        } else if (entries.size() < kMaxContributions) {
            entries.push_back(incoming);
            entries.back().weight = incoming.weight * f;
        }
    }
    normalize();
}

TextureMaterialMixer TextureMaterialMixer::blended(const TextureMaterialMixer& base, const TextureMaterialMixer& other,
                                   float factor) {
    TextureMaterialMixer result = base;
    result.name.clear();
    result.id = 0;
    result.merge(other, factor);
    return result;
}

std::string TextureMaterialMixer::contentKey() const {
    std::string key;
    char buffer[64];
    for (const Entry& entry : entries) {
        const float weight = std::round(std::max(entry.weight, 0.0f) * 10000.0f) / 10000.0f;
        if (weight <= 0.0f) continue;
        std::snprintf(buffer, sizeof(buffer), "%u:%04.0f;", entry.material, weight * 10000.0f);
        key += buffer;
    }
    return key;
}
