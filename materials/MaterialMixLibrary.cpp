#include "MaterialMixLibrary.hpp"

#include <cmath>
#include <sstream>
#include <stdexcept>

uint32_t MaterialMixLibrary::addGroup(MaterialGroup group) {
    const uint32_t id = static_cast<uint32_t>(groups_.size());
    group.id = id;
    groups_.push_back(std::move(group));
    touch();
    return id;
}

int MaterialMixLibrary::findGroup(std::string_view name) const {
    for (size_t i = 0; i < groups_.size(); ++i)
        if (groups_[i].name == name) return static_cast<int>(i);
    return -1;
}

int MaterialMixLibrary::findTerrainMixer(std::string_view name) const {
    for (size_t i = 0; i < terrainMixers_.size(); ++i)
        if (terrainMixers_[i].name == name) return static_cast<int>(i);
    return -1;
}

int MaterialMixLibrary::findMixDefinition(std::string_view name) const {
    for (size_t i = 0; i < mixDefinitions_.size(); ++i)
        if (mixDefinitions_[i].name == name) return static_cast<int>(i);
    return -1;
}

uint32_t MaterialMixLibrary::addTerrainMixer(TerrainGroupMixer mixer) {
    const uint32_t id = static_cast<uint32_t>(terrainMixers_.size());
    mixer.id = id;
    terrainMixers_.push_back(std::move(mixer));
    touch();
    return id;
}

uint32_t MaterialMixLibrary::addMixDefinition(MaterialMixDefinition definition) {
    const uint32_t id = static_cast<uint32_t>(mixDefinitions_.size());
    definition.id = id;
    mixDefinitions_.push_back(std::move(definition));
    touch();
    return id;
}

MaterialGroup& MaterialMixLibrary::group(uint32_t id) {
    if (id >= groups_.size()) throw std::out_of_range("MaterialMixLibrary::group");
    return groups_[id];
}

const MaterialGroup& MaterialMixLibrary::group(uint32_t id) const {
    if (id >= groups_.size()) throw std::out_of_range("MaterialMixLibrary::group");
    return groups_[id];
}

TerrainGroupMixer& MaterialMixLibrary::terrainMixer(uint32_t id) {
    if (id >= terrainMixers_.size())
        throw std::out_of_range("MaterialMixLibrary::terrainMixer");
    return terrainMixers_[id];
}

const TerrainGroupMixer& MaterialMixLibrary::terrainMixer(uint32_t id) const {
    if (id >= terrainMixers_.size())
        throw std::out_of_range("MaterialMixLibrary::terrainMixer");
    return terrainMixers_[id];
}

MaterialMixDefinition& MaterialMixLibrary::mixDefinition(uint32_t id) {
    if (id >= mixDefinitions_.size())
        throw std::out_of_range("MaterialMixLibrary::mixDefinition");
    return mixDefinitions_[id];
}

const MaterialMixDefinition& MaterialMixLibrary::mixDefinition(uint32_t id) const {
    if (id >= mixDefinitions_.size())
        throw std::out_of_range("MaterialMixLibrary::mixDefinition");
    return mixDefinitions_[id];
}

void MaterialMixLibrary::resizeBrushes(size_t count) {
    if (count <= brushRefs_.size()) return;
    const size_t old = brushRefs_.size();
    brushRefs_.resize(count);
    // New entries default to a direct material equal to their own index. The
    // brush map already resolves that to the layer of the same index, so a
    // larger table changes nothing until an entry is explicitly authored.
    for (size_t i = old; i < count; ++i) {
        brushRefs_[i] = MaterialMixReference::direct(static_cast<uint32_t>(i));
    }
    touch();
}

void MaterialMixLibrary::setBrushGroup(uint32_t brush, uint32_t groupId,
                                       uint32_t primaryMaterial) {
    if (groupId >= groups_.size())
        throw std::out_of_range("MaterialMixLibrary::setBrushGroup: group");
    const size_t need = static_cast<size_t>(brush) + 1u;
    if (need > brushRefs_.size()) resizeBrushes(need);
    brushRefs_[brush] = MaterialMixReference{MaterialMixMode::Group, groupId,
                                             primaryMaterial, 0u};
    touch();
}

void MaterialMixLibrary::setBrushMix(uint32_t brush, uint32_t definitionId) {
    if (definitionId >= mixDefinitions_.size())
        throw std::out_of_range("MaterialMixLibrary::setBrushMix: definition");
    const size_t need = static_cast<size_t>(brush) + 1u;
    if (need > brushRefs_.size()) resizeBrushes(need);
    const MaterialMixDefinition& def = mixDefinitions_[definitionId];
    brushRefs_[brush] = MaterialMixReference{MaterialMixMode::TerrainMix,
                                             def.terrainMixer,
                                             def.fallbackMaterial, 0u};
    touch();
}

void MaterialMixLibrary::setBrushDirect(uint32_t brush, uint32_t material) {
    const size_t need = static_cast<size_t>(brush) + 1u;
    if (need > brushRefs_.size()) resizeBrushes(need);
    brushRefs_[brush] = MaterialMixReference::direct(material);
    touch();
}

MaterialMixReference MaterialMixLibrary::resolve(uint32_t brush) const {
    if (brush < brushRefs_.size()) return brushRefs_[brush];
    return MaterialMixReference::direct(brush);
}

std::vector<std::string> MaterialMixLibrary::validate(uint32_t noiseLayerCount) const {
    std::vector<std::string> problems;

    auto checkMixer = [&](const GroupMixerSettings& m, const std::string& where) {
        if (m.noiseScale <= 0.0f || !std::isfinite(m.noiseScale))
            problems.push_back(where + ": noiseScale must be finite and > 0");
        if (m.blendIntensity < 0.0f || m.blendIntensity > 1.0f)
            problems.push_back(where + ": blendIntensity must be in [0,1]");
        if (m.blendWidth <= 0.0f || m.blendWidth > 1.0f)
            problems.push_back(where + ": blendWidth must be in (0,1]");
        if (m.blendContrast < 0.0f)
            problems.push_back(where + ": blendContrast must be >= 0");
        if (m.octaves == 0u || m.octaves > 4u)
            problems.push_back(where + ": octaves must be in [1,4]");
        if (m.persistence < 0.0f || m.persistence > 1.0f)
            problems.push_back(where + ": persistence must be in [0,1]");
        if (m.heightInfluence < 0.0f || m.heightInfluence > 1.0f)
            problems.push_back(where + ": heightInfluence must be in [0,1]");
        if (m.heightMax < m.heightMin)
            problems.push_back(where + ": heightMax < heightMin");
        if (noiseLayerCount > 0u && m.noiseLayer >= noiseLayerCount)
            problems.push_back(where + ": noiseLayer out of range");
    };

    for (const MaterialGroup& g : groups_) {
        const std::string where = "group '" + g.name + "'";
        if (g.variations.empty())
            problems.push_back(where + ": no variations");
        if (g.variations.size() > MaterialGroup::kMaxVariations) {
            std::ostringstream os;
            os << where << ": " << g.variations.size() << " variations, only "
               << MaterialGroup::kMaxVariations << " are uploaded";
            problems.push_back(os.str());
        }
        bool anyWeight = false;
        for (const MaterialVariation& v : g.variations) {
            if (materialCount_ > 0u && v.materialIndex >= materialCount_)
                problems.push_back(where + ": variation material index out of range");
            if (!(v.weight >= 0.0f) || !std::isfinite(v.weight))
                problems.push_back(where + ": variation weight must be finite and >= 0");
            if (v.bias < -1.0f || v.bias > 1.0f)
                problems.push_back(where + ": variation bias must be in [-1,1]");
            anyWeight = anyWeight || v.weight > 0.0f;
        }
        if (!g.variations.empty() && !anyWeight)
            problems.push_back(where + ": every variation has zero weight");
        if (g.variationInfluence < 0.0f || g.variationInfluence > 1.0f)
            problems.push_back(where + ": variationInfluence must be in [0,1]");
        if (g.textureScale <= 0.0f || !std::isfinite(g.textureScale))
            problems.push_back(where + ": textureScale must be finite and > 0");
        checkMixer(g.mixer, where + " mixer");
    }

    for (const TerrainGroupMixer& t : terrainMixers_) {
        const std::string where = "terrain mixer '" + t.name + "'";
        if (t.groups.empty())
            problems.push_back(where + ": no groups");
        if (t.groups.size() > TerrainGroupMixer::kMaxGroups) {
            std::ostringstream os;
            os << where << ": " << t.groups.size() << " groups, only "
               << TerrainGroupMixer::kMaxGroups << " are uploaded";
            problems.push_back(os.str());
        }
        bool anyWeight = false;
        for (const TerrainGroupEntry& e : t.groups) {
            if (e.group >= groups_.size()) {
                problems.push_back(where + ": group index out of range");
                continue;
            }
            if (!(e.weight >= 0.0f) || !std::isfinite(e.weight))
                problems.push_back(where + ": group weight must be finite and >= 0");
            anyWeight = anyWeight || e.weight > 0.0f;
            if (e.primaryMaterial != 0u) {
                const MaterialGroup& g = groups_[e.group];
                bool found = false;
                for (const MaterialVariation& v : g.variations)
                    found = found || v.materialIndex == e.primaryMaterial;
                if (!found)
                    problems.push_back(where + ": pinned material is not a variation of its group");
            }
        }
        if (!t.groups.empty() && !anyWeight)
            problems.push_back(where + ": every group has zero weight");
        checkMixer(t.mixer, where);
    }

    for (const MaterialMixDefinition& d : mixDefinitions_) {
        if (d.terrainMixer >= terrainMixers_.size())
            problems.push_back("mix definition '" + d.name + "': terrain mixer out of range");
        if (materialCount_ > 0u && d.fallbackMaterial >= materialCount_)
            problems.push_back("mix definition '" + d.name + "': fallback material out of range");
    }

    for (size_t brush = 0; brush < brushRefs_.size(); ++brush) {
        const MaterialMixReference& r = brushRefs_[brush];
        std::ostringstream where;
        where << "brush " << brush;
        switch (r.mode) {
            case MaterialMixMode::Direct:
                break;
            case MaterialMixMode::Group:
                if (r.index >= groups_.size()) {
                    problems.push_back(where.str() + ": group index out of range");
                    break;
                }
                if (r.primary != 0u) {
                    bool found = false;
                    for (const MaterialVariation& v : groups_[r.index].variations)
                        found = found || v.materialIndex == r.primary;
                    if (!found)
                        problems.push_back(where.str() + ": pinned material is not a variation of its group");
                }
                break;
            case MaterialMixMode::TerrainMix:
                if (r.index >= terrainMixers_.size())
                    problems.push_back(where.str() + ": terrain mixer index out of range");
                break;
            default:
                problems.push_back(where.str() + ": unknown mix mode");
                break;
        }
    }
    return problems;
}
