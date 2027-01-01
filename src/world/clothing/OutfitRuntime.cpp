#include "src/world/clothing/OutfitRuntime.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <set>

#include "src/geometry/clothing/GarmentBodyFitter.hpp"
#include "src/geometry/clothing/GarmentGeometryBuilder.hpp"

namespace {

uint64_t fnvMix(uint64_t hash, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

uint64_t fnvString(uint64_t hash, const std::string& value) {
    const uint32_t len = static_cast<uint32_t>(value.size());
    hash = fnvMix(hash, &len, sizeof(len));
    return fnvMix(hash, value.data(), value.size());
}

uint64_t materialOverrideHash(const std::vector<GarmentMaterialOverride>& list) {
    uint64_t hash = 1469598103934665603ull;
    for (const GarmentMaterialOverride& o : list) {
        hash = fnvString(hash, o.slot);
        hash = fnvString(hash, o.profile);
        hash = fnvMix(hash, &o.hasBaseColor, sizeof(o.hasBaseColor));
        hash = fnvMix(hash, &o.baseColor, sizeof(o.baseColor));
        hash = fnvMix(hash, &o.roughness, sizeof(o.roughness));
        hash = fnvMix(hash, &o.surfaceDetail, sizeof(o.surfaceDetail));
        hash = fnvMix(hash, &o.textileScale, sizeof(o.textileScale));
        hash = fnvString(hash, o.pattern);
        hash = fnvMix(hash, &o.bumpStrength, sizeof(o.bumpStrength));
        hash = fnvMix(hash, &o.normalStrength, sizeof(o.normalStrength));
        hash = fnvMix(hash, &o.wearEnabled, sizeof(o.wearEnabled));
    }
    return hash;
}

void addMaskRegion(uint32_t& mask, GarmentBodyRegion region) {
    mask |= uint32_t{1} << static_cast<uint32_t>(region);
}

uint32_t attachmentMask(const GarmentComponent& component) {
    uint32_t mask = 0;
    const std::string& a = component.attachmentRegion;
    if (a == "torso" || a == "chest" || a == "upper_torso" ||
        a == "shoulders") {
        addMaskRegion(mask, GarmentBodyRegion::Chest);
        addMaskRegion(mask, GarmentBodyRegion::Abdomen);
        addMaskRegion(mask, GarmentBodyRegion::Waist);
        addMaskRegion(mask, GarmentBodyRegion::Shoulders);
    } else if (a == "pelvis" || a == "hips" || a == "legs") {
        addMaskRegion(mask, GarmentBodyRegion::Hips);
        addMaskRegion(mask, GarmentBodyRegion::Waist);
        addMaskRegion(mask, GarmentBodyRegion::Thighs);
    } else if (a == "waist") {
        addMaskRegion(mask, GarmentBodyRegion::Waist);
        addMaskRegion(mask, GarmentBodyRegion::Hips);
    } else if (a == "neck" || a == "collar") {
        addMaskRegion(mask, GarmentBodyRegion::Neck);
    } else if (a == "head" || a == "hat") {
        addMaskRegion(mask, GarmentBodyRegion::Head);
    } else if (a == "upper_arm" || a == "sleeve") {
        addMaskRegion(mask, GarmentBodyRegion::UpperArms);
    } else if (a == "elbow" || a == "forearm" || a == "wrist" ||
               a == "cuff" || a == "hand" || a == "hands" || a == "glove") {
        addMaskRegion(mask, GarmentBodyRegion::Forearms);
    } else if (a == "thigh") {
        addMaskRegion(mask, GarmentBodyRegion::Thighs);
    } else if (a == "knee") {
        addMaskRegion(mask, GarmentBodyRegion::Knees);
    } else if (a == "calf" || a == "ankle") {
        addMaskRegion(mask, GarmentBodyRegion::Calves);
    } else if (a == "foot" || a == "feet" || a == "footwear") {
        addMaskRegion(mask, GarmentBodyRegion::Feet);
    } else if (a == "hem") {
        addMaskRegion(mask, GarmentBodyRegion::Hips);
        addMaskRegion(mask, GarmentBodyRegion::Waist);
    }
    return mask;
}

uint32_t maskFromCoverage(const GarmentDefinition& def) {
    uint32_t mask = 0;
    if (def.coverageMask & kGarmentCoverSlotUpperTorso) {
        addMaskRegion(mask, GarmentBodyRegion::Chest);
        addMaskRegion(mask, GarmentBodyRegion::Abdomen);
        addMaskRegion(mask, GarmentBodyRegion::Waist);
        addMaskRegion(mask, GarmentBodyRegion::Shoulders);
    }
    if (def.coverageMask & kGarmentCoverSlotArms) {
        addMaskRegion(mask, GarmentBodyRegion::UpperArms);
        addMaskRegion(mask, GarmentBodyRegion::Forearms);
    }
    if (def.coverageMask & kGarmentCoverSlotLowerBody) {
        addMaskRegion(mask, GarmentBodyRegion::Hips);
        addMaskRegion(mask, GarmentBodyRegion::Thighs);
        addMaskRegion(mask, GarmentBodyRegion::Knees);
        addMaskRegion(mask, GarmentBodyRegion::Calves);
    }
    if (def.coverageMask & kGarmentCoverSlotFeet)
        addMaskRegion(mask, GarmentBodyRegion::Feet);
    if (def.coverageMask & kGarmentCoverSlotHead)
        addMaskRegion(mask, GarmentBodyRegion::Head);
    if (def.coverageMask & kGarmentCoverSlotNeck)
        addMaskRegion(mask, GarmentBodyRegion::Neck);
    if (def.coverageMask & kGarmentCoverSlotWaist) {
        addMaskRegion(mask, GarmentBodyRegion::Waist);
        addMaskRegion(mask, GarmentBodyRegion::Hips);
    }
    if (def.coverageMask & kGarmentCoverSlotHands)
        addMaskRegion(mask, GarmentBodyRegion::Forearms);
    return mask;
}

std::string firstRegionName(uint32_t mask) {
    for (uint32_t i = 0; i < static_cast<uint32_t>(GarmentBodyRegion::Count);
         ++i) {
        if (mask & (uint32_t{1} << i))
            return garmentBodyRegionKey(static_cast<GarmentBodyRegion>(i));
    }
    return {};
}

struct ProbeRay {
    GarmentBodyRegion region;
    glm::vec3 origin;
    glm::vec3 direction;
};

std::vector<ProbeRay> buildRegionProbes(const GarmentBodyMeasurements& m) {
    std::vector<ProbeRay> probes;
    auto add = [&](GarmentBodyRegion region, const glm::vec3& origin,
                   const glm::vec3& dir) {
        const float len = glm::length(dir);
        if (len > 1.0e-6f) probes.push_back({region, origin, dir / len});
    };
    const glm::vec3 x(1.0f, 0.0f, 0.0f), y(0.0f, 1.0f, 0.0f), z(0.0f, 0.0f, 1.0f);
    const glm::vec3 chest(0.0f, m.chest.y - 0.02f, 0.0f);
    add(GarmentBodyRegion::Chest, chest, x);
    add(GarmentBodyRegion::Chest, chest, -x);
    add(GarmentBodyRegion::Chest, chest, z);
    add(GarmentBodyRegion::Chest, chest, -z);
    const glm::vec3 waist(0.0f, m.waistY(), 0.0f);
    add(GarmentBodyRegion::Waist, waist, x);
    add(GarmentBodyRegion::Waist, waist, -x);
    add(GarmentBodyRegion::Waist, waist, z);
    add(GarmentBodyRegion::Waist, waist, -z);
    const glm::vec3 hips(0.0f, m.pelvis.y, 0.0f);
    add(GarmentBodyRegion::Hips, hips, x);
    add(GarmentBodyRegion::Hips, hips, -x);
    add(GarmentBodyRegion::Hips, hips, z);
    add(GarmentBodyRegion::Hips, hips, -z);
    const glm::vec3 shoulders(
        0.0f, 0.5f * (m.shoulder[0].y + m.shoulder[1].y) - 0.015f, 0.0f);
    add(GarmentBodyRegion::Shoulders, shoulders, x);
    add(GarmentBodyRegion::Shoulders, shoulders, -x);
    const glm::vec3 neck(0.0f, m.neck.y - 0.04f, 0.0f);
    add(GarmentBodyRegion::Neck, neck, x);
    add(GarmentBodyRegion::Neck, neck, -x);
    const glm::vec3 head(0.0f, m.head.y + 0.04f, 0.0f);
    add(GarmentBodyRegion::Head, head, x);
    add(GarmentBodyRegion::Head, head, -x);
    for (int s = 0; s < 2; ++s) {
        const glm::vec3 upperMid = 0.5f * (m.shoulder[s] + m.elbow[s]);
        const glm::vec3 foreMid = 0.5f * (m.elbow[s] + m.wrist[s]);
        const glm::vec3 sideX = x * (s == 0 ? 1.0f : -1.0f);
        add(GarmentBodyRegion::UpperArms, upperMid, sideX);
        add(GarmentBodyRegion::UpperArms, upperMid, z);
        add(GarmentBodyRegion::UpperArms, upperMid, -z);
        add(GarmentBodyRegion::Forearms, foreMid, sideX);
        add(GarmentBodyRegion::Forearms, foreMid, z);
        add(GarmentBodyRegion::Forearms, foreMid, -z);
        const glm::vec3 thighMid = 0.5f * (m.hip[s] + m.knee[s]);
        const glm::vec3 calfMid = 0.5f * (m.knee[s] + m.ankle[s]);
        add(GarmentBodyRegion::Thighs, thighMid, sideX);
        add(GarmentBodyRegion::Thighs, thighMid, z);
        add(GarmentBodyRegion::Thighs, thighMid, -z);
        add(GarmentBodyRegion::Knees, m.knee[s], z);
        add(GarmentBodyRegion::Knees, m.knee[s], sideX);
        add(GarmentBodyRegion::Calves, calfMid, sideX);
        add(GarmentBodyRegion::Calves, calfMid, z);
        add(GarmentBodyRegion::Calves, calfMid, -z);
        const glm::vec3 footOrigin(m.ankle[s].x,
                                   std::max(0.015f, m.ankle[s].y - 0.04f),
                                   m.ankle[s].z + m.footLength[s] * 0.22f);
        add(GarmentBodyRegion::Feet, footOrigin, y);
        add(GarmentBodyRegion::Feet, footOrigin, sideX);
        add(GarmentBodyRegion::Feet, footOrigin, z);
    }
    return probes;
}

bool findClothEntryExit(const GarmentGeometryTemplate& garment,
                        const glm::vec3& origin, const glm::vec3& dir,
                        float maxT, float& entryT, float& exitT) {
    if (!garment.valid()) return false;
    const float startValue = garment.evaluate(origin);
    if (startValue <= 1.0e-5f) return false;
    float prev = 0.0f;
    float t = 0.0f;
    bool found = false;
    for (int i = 0; i < 4000 && t <= maxT; ++i) {
        const float v = garment.evaluate(origin + dir * t);
        if (v <= 0.0f) {
            float lo = prev;
            float hi = t;
            for (int b = 0; b < 22; ++b) {
                const float mid = 0.5f * (lo + hi);
                const float vm = garment.evaluate(origin + dir * mid);
                if (vm > 0.0f) lo = mid;
                else hi = mid;
            }
            entryT = 0.5f * (lo + hi);
            found = true;
            break;
        }
        prev = t;
        t += std::clamp(v * 0.7f, 0.0004f, 0.010f);
    }
    if (!found) return false;
    exitT = entryT;
    for (int i = 0; i < 250; ++i) {
        const float sample = entryT + 0.00035f * static_cast<float>(i + 1);
        if (sample - entryT > 0.05f) break;
        const float v = garment.evaluate(origin + dir * sample);
        if (v > 0.0f) {
            float lo = sample - 0.00035f;
            float hi = sample;
            for (int b = 0; b < 20; ++b) {
                const float mid = 0.5f * (lo + hi);
                const float vm = garment.evaluate(origin + dir * mid);
                if (vm <= 0.0f) lo = mid;
                else hi = mid;
            }
            exitT = 0.5f * (lo + hi);
            return true;
        }
    }
    return true;
}



bool splitGeometryOverrideKey(const std::string& key, std::string& componentId,
                              std::string& parameter) {
    const size_t slash = key.rfind('/');
    if (slash == std::string::npos || slash == 0 ||
        slash + 1 >= key.size())
        return false;
    componentId = key.substr(0, slash);
    parameter = key.substr(slash + 1);
    return true;
}

bool applyGeometryOverrides(const GarmentDefinition& base,
                            const GarmentInstanceConfig& config,
                            GarmentDefinition& out, std::string* error) {
    out = base;
    for (const auto& [key, value] : config.geometryOverrides) {
        std::string componentId, parameter;
        if (!splitGeometryOverrideKey(key, componentId, parameter)) {
            if (error) *error = "invalid geometry override key: " + key;
            return false;
        }
        if (!GarmentGeometryBuilder::supportsParameter(parameter)) {
            if (error)
                *error = "unknown garment geometry parameter: " + parameter;
            return false;
        }
        GarmentComponent* component = out.findComponent(componentId);
        if (!component) {
            if (error)
                *error = "unknown garment component '" + componentId +
                         "' for geometry override";
            return false;
        }
        if (!std::isfinite(value)) {
            if (error) *error = "non-finite geometry override value";
            return false;
        }
        component->setParameter(parameter, value);
        component->sanitize();
    }
    out.sanitize();
    return true;
}

struct OutfitProfileScope {
    ClothesLabProfiler* profiler = nullptr;
    ClothesLabProfileStage stage = ClothesLabProfileStage::Fitting;
    std::chrono::steady_clock::time_point start;
    OutfitProfileScope(ClothesLabProfiler* p, ClothesLabProfileStage s)
        : profiler(p), stage(s), start(std::chrono::steady_clock::now()) {}
    ~OutfitProfileScope() {
        if (!profiler || !profiler->enabled()) return;
        const double ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
        profiler->record(stage, ms);
    }
};

}  // namespace

OutfitRuntime::OutfitRuntime(const GarmentCatalogue& catalogue,
                             const GarmentFabricLibrary& fabricLibrary)
    : catalogue_(&catalogue), fabricLibrary_(&fabricLibrary) {
    CharacterSkeleton skeleton;
    BodyProportions proportions;
    proportions.sanitize();
    body_ = GarmentBodyMeasurements::fromRestPose(skeleton, proportions);
}

const GarmentDefinition* OutfitRuntime::definitionFor(
    const std::string& garmentId) const {
    if (!catalogue_) return nullptr;
    const GarmentCatalogueEntry* entry = catalogue_->find(garmentId);
    return entry ? &entry->definition : nullptr;
}

GarmentInstanceConfig* OutfitRuntime::mutableConfig(
    const std::string& instanceId) {
    auto it = entries_.find(instanceId);
    return it != entries_.end() ? &it->second.config : nullptr;
}

const GarmentInstanceConfig* OutfitRuntime::configFor(
    const std::string& instanceId) const {
    const auto it = entries_.find(instanceId);
    return it != entries_.end() ? &it->second.config : nullptr;
}

int OutfitRuntime::effectivePriority(const GarmentInstanceConfig& config,
                                     const GarmentDefinition& definition) const {
    return garmentLayerDefaultPriority(definition.layerClass) +
           config.layerPriorityOffset;
}

bool OutfitRuntime::setDetailLod(GarmentDetailLod lod, std::string* error) {
    (void)error;
    if (static_cast<uint32_t>(lod) >=
        static_cast<uint32_t>(GarmentDetailLod::Count))
        return false;
    if (detailLod_ == lod) return true;
    detailLod_ = lod;
    fitDirty_ = true;
    for (auto& [id, entry] : entries_) {
        (void)id;
        entry.fittedValid = false;
        entry.posedValid = false;
        entry.deformerReady = false;
    }
    return true;
}

void OutfitRuntime::setBody(const GarmentBodyMeasurements& measurements) {
    GarmentBodyMeasurements sanitized = measurements;
    sanitized.sanitize();
    if (sanitized.contentHash() == body_.contentHash()) return;
    body_ = sanitized;
    fitDirty_ = true;
    layerAdjustments_.clear();
    for (auto& [id, entry] : entries_) {
        (void)id;
        entry.fittedValid = false;
        entry.posedValid = false;
        entry.deformerReady = false;
    }
}

uint32_t OutfitRuntime::bodyRegionMask(const GarmentDefinition& definition) {
    uint32_t mask = 0;
    for (const GarmentComponent& component : definition.components) {
        if (!component.enabled) continue;
        switch (component.type) {
            case GarmentComponentType::TorsoShell:
                if (component.parameter("lowerBody", 0.0f) > 0.5f) {
                    addMaskRegion(mask, GarmentBodyRegion::Hips);
                    addMaskRegion(mask, GarmentBodyRegion::Waist);
                    addMaskRegion(mask, GarmentBodyRegion::Thighs);
                } else {
                    addMaskRegion(mask, GarmentBodyRegion::Chest);
                    addMaskRegion(mask, GarmentBodyRegion::Abdomen);
                    addMaskRegion(mask, GarmentBodyRegion::Waist);
                    addMaskRegion(mask, GarmentBodyRegion::Shoulders);
                }
                break;
            case GarmentComponentType::Sleeve:
                addMaskRegion(mask, GarmentBodyRegion::UpperArms);
                if (component.parameter("length", 0.2f) > 0.35f)
                    addMaskRegion(mask, GarmentBodyRegion::Forearms);
                break;
            case GarmentComponentType::Leg: {
                const float length = component.parameter("length", 0.84f);
                addMaskRegion(mask, GarmentBodyRegion::Hips);
                addMaskRegion(mask, GarmentBodyRegion::Thighs);
                if (length > 0.45f) addMaskRegion(mask, GarmentBodyRegion::Knees);
                if (length > 0.65f) addMaskRegion(mask, GarmentBodyRegion::Calves);
                break;
            }
            case GarmentComponentType::Cuff:
            case GarmentComponentType::Hem:
                if (component.attachmentRegion == "wrist" ||
                    component.attachmentRegion == "cuff")
                    addMaskRegion(mask, GarmentBodyRegion::Forearms);
                else if (component.attachmentRegion == "ankle")
                    addMaskRegion(mask, GarmentBodyRegion::Calves);
                else if (component.parentComponent == "sleeve")
                    addMaskRegion(mask, GarmentBodyRegion::Forearms);
                else if (component.parentComponent == "leg")
                    addMaskRegion(mask, GarmentBodyRegion::Calves);
                else {
                    addMaskRegion(mask, GarmentBodyRegion::Hips);
                    addMaskRegion(mask, GarmentBodyRegion::Waist);
                }
                break;
            case GarmentComponentType::Waistband:
                addMaskRegion(mask, GarmentBodyRegion::Waist);
                addMaskRegion(mask, GarmentBodyRegion::Hips);
                break;
            case GarmentComponentType::Collar:
            case GarmentComponentType::NeckOpening:
                addMaskRegion(mask, GarmentBodyRegion::Neck);
                break;
            case GarmentComponentType::FrontOpening:
                addMaskRegion(mask, GarmentBodyRegion::Chest);
                addMaskRegion(mask, GarmentBodyRegion::Abdomen);
                addMaskRegion(mask, GarmentBodyRegion::Waist);
                break;
            case GarmentComponentType::Hood:
                addMaskRegion(mask, GarmentBodyRegion::Head);
                addMaskRegion(mask, GarmentBodyRegion::Neck);
                break;
            case GarmentComponentType::ShoeSole:
            case GarmentComponentType::ShoeUpper:
                addMaskRegion(mask, GarmentBodyRegion::Feet);
                break;
            case GarmentComponentType::ShoeShaft:
                addMaskRegion(mask, GarmentBodyRegion::Feet);
                addMaskRegion(mask, GarmentBodyRegion::Calves);
                break;
            case GarmentComponentType::BeltBand:
            case GarmentComponentType::BeltBuckle:
                addMaskRegion(mask, GarmentBodyRegion::Waist);
                addMaskRegion(mask, GarmentBodyRegion::Hips);
                break;
            case GarmentComponentType::HatCrown:
            case GarmentComponentType::HatBrim:
                addMaskRegion(mask, GarmentBodyRegion::Head);
                break;
            case GarmentComponentType::GloveHand:
                addMaskRegion(mask, GarmentBodyRegion::Forearms);
                break;
            case GarmentComponentType::ScarfLoop:
                addMaskRegion(mask, GarmentBodyRegion::Neck);
                addMaskRegion(mask, GarmentBodyRegion::Shoulders);
                break;
            case GarmentComponentType::ButtonRow:
            case GarmentComponentType::PocketPatch:
            case GarmentComponentType::Zipper:
            case GarmentComponentType::Seam:
            case GarmentComponentType::Panel:
            case GarmentComponentType::Fold:
            case GarmentComponentType::Pleat:
            case GarmentComponentType::Drawstring:
            case GarmentComponentType::BeltLoop:
            case GarmentComponentType::Lapel:
            case GarmentComponentType::ShoeTongue:
            case GarmentComponentType::ShoeLace:
            case GarmentComponentType::ShoeToeCap:
            case GarmentComponentType::ShoeHeel:
            case GarmentComponentType::ShoePanel:
                mask |= attachmentMask(component);
                break;
            case GarmentComponentType::Count:
                break;
        }
    }
    if (mask == 0u) mask = maskFromCoverage(definition);
    return mask;
}

bool OutfitRuntime::validateMaterialOverride(
    const GarmentDefinition& definition, const GarmentMaterialOverride& override,
    std::string* error) const {
    if (!override.validate(error)) return false;
    if (!definition.findMaterialSlot(override.slot)) {
        if (error)
            *error = "unknown material slot '" + override.slot + "' for " +
                     definition.id;
        return false;
    }
    if (!override.profile.empty() &&
        (!fabricLibrary_ || !fabricLibrary_->find(override.profile))) {
        if (error) *error = "unknown fabric profile '" + override.profile + "'";
        return false;
    }
    if (!override.pattern.empty()) {
        GarmentFabricPattern pattern;
        if (!garmentFabricPatternFromKey(override.pattern.c_str(), pattern)) {
            if (error) *error = "unknown fabric pattern '" + override.pattern + "'";
            return false;
        }
    }
    return true;
}

bool OutfitRuntime::validateInstanceConfig(const GarmentInstanceConfig& config,
                                           std::string* error) const {
    if (!config.validate(error)) return false;
    const GarmentDefinition* definition = definitionFor(config.garmentId);
    if (!definition) {
        if (error) *error = "missing catalogue garment: " + config.garmentId;
        return false;
    }
    const GarmentFitProfile profile = config.fitProfileExplicit
                                          ? config.fitProfile
                                          : definition->defaultFitProfile;
    if (!definition->supportsFit(profile)) {
        if (error)
            *error = "garment " + config.garmentId +
                     " does not support fit profile " +
                     garmentFitProfileKey(profile);
        return false;
    }
    for (const auto& [key, value] : config.fitOverrides) {
        (void)value;
        if (garmentFitParameterIndex(key.c_str()) < 0) {
            if (error) *error = "unknown fit parameter override: " + key;
            return false;
        }
    }
    if (!config.geometryOverrides.empty()) {
        GarmentDefinition resolved;
        if (!applyGeometryOverrides(*definition, config, resolved, error))
            return false;
    }
    for (const GarmentMaterialOverride& override : config.materialOverrides) {
        if (!validateMaterialOverride(*definition, override, error))
            return false;
    }
    return true;
}

bool OutfitRuntime::ensureMaterials(Entry& entry,
                                    const GarmentDefinition& definition,
                                    std::string* error) {
    OutfitProfileScope profile(&profiler_,
                               ClothesLabProfileStage::MaterialResolution);
    const uint64_t key = definition.contentHash() ^
                         (materialOverrideHash(entry.config.materialOverrides) *
                          0x9e3779b97f4a7c15ull);
    if (entry.materialsValid && entry.materialsKey == key) return true;
    GarmentMaterialSet materials;
    if (!materials.resolve(definition, *fabricLibrary_, error)) return false;
    for (const GarmentMaterialOverride& override :
         entry.config.materialOverrides) {
        if (!override.profile.empty() &&
            !materials.setSlotProfile(override.slot, override.profile,
                                      *fabricLibrary_, error))
            return false;
        if (override.hasBaseColor &&
            !materials.setSlotColor(override.slot, override.baseColor)) {
            if (error) *error = "failed setting material colour for slot " +
                                override.slot;
            return false;
        }
        if (override.roughness >= 0.0f &&
            !materials.setSlotRoughness(override.slot, override.roughness)) {
            if (error) *error = "failed setting material roughness";
            return false;
        }
        if (override.surfaceDetail >= 0.0f &&
            !materials.setSlotSurfaceDetail(override.slot,
                                            override.surfaceDetail)) {
            if (error) *error = "failed setting surface detail";
            return false;
        }
        if (override.textileScale >= 0.0f &&
            !materials.setSlotTextileScale(override.slot,
                                           override.textileScale)) {
            if (error) *error = "failed setting textile scale";
            return false;
        }
        if (!override.pattern.empty()) {
            GarmentFabricPattern pattern;
            if (!garmentFabricPatternFromKey(override.pattern.c_str(), pattern) ||
                !materials.setSlotPattern(override.slot, pattern)) {
                if (error) *error = "failed setting fabric pattern";
                return false;
            }
        }
        if (override.bumpStrength >= 0.0f &&
            !materials.setSlotBumpStrength(override.slot,
                                           override.bumpStrength)) {
            if (error) *error = "failed setting bump strength";
            return false;
        }
        if (override.normalStrength >= 0.0f &&
            !materials.setSlotNormalStrength(override.slot,
                                             override.normalStrength)) {
            if (error) *error = "failed setting normal strength";
            return false;
        }
        if (override.wearEnabled >= 0 &&
            !materials.setSlotWearEnabled(override.slot,
                                          override.wearEnabled != 0)) {
            if (error) *error = "failed setting wear";
            return false;
        }
    }
    for (const std::string& slot : materials.slotNames()) {
        const GarmentFabricMaterial* material = materials.find(slot);
        if (material && !material->validate(error)) return false;
    }
    entry.materials = std::move(materials);
    entry.materialsKey = key;
    entry.materialsValid = true;
    ++materialBuildCount_;
    return true;
}

std::string OutfitRuntime::uniqueInstanceId(const std::string& base) const {
    if (entries_.find(base) == entries_.end()) return base;
    for (int i = 2; i < 1000; ++i) {
        const std::string candidate = base + "." + std::to_string(i);
        if (entries_.find(candidate) == entries_.end()) return candidate;
    }
    return base + ".dup";
}

OutfitCompatibilityStatus OutfitRuntime::pairCompatibility(
    const std::string& instanceIdA, const std::string& instanceIdB,
    std::string* reason, std::string* region) const {
    const auto itA = entries_.find(instanceIdA);
    const auto itB = entries_.find(instanceIdB);
    if (itA == entries_.end() || itB == entries_.end() || !catalogue_) {
        if (reason) *reason = "missing garment instance or catalogue";
        return OutfitCompatibilityStatus::Incompatible;
    }
    const Entry& a = itA->second;
    const Entry& b = itB->second;
    const GarmentDefinition* defA = definitionFor(a.config.garmentId);
    const GarmentDefinition* defB = definitionFor(b.config.garmentId);
    if (!defA || !defB) {
        if (reason) *reason = "missing garment definition";
        return OutfitCompatibilityStatus::Incompatible;
    }
    const uint32_t maskA = bodyRegionMask(*defA);
    const uint32_t maskB = bodyRegionMask(*defB);
    const uint32_t overlap = maskA & maskB;
    if (region) *region = firstRegionName(overlap);
    if (a.config.garmentId == b.config.garmentId) {
        if (reason) *reason = "duplicate garment instance";
        return OutfitCompatibilityStatus::Incompatible;
    }
    if (overlap == 0u) return OutfitCompatibilityStatus::Allowed;
    if (defA->category == GarmentCategory::LowerBody &&
        defB->category == GarmentCategory::LowerBody) {
        if (reason) *reason = "two lower-body garments conflict";
        return OutfitCompatibilityStatus::Incompatible;
    }
    if (defA->category == GarmentCategory::Footwear &&
        defB->category == GarmentCategory::Footwear) {
        if (reason) *reason = "two footwear garments conflict";
        return OutfitCompatibilityStatus::Incompatible;
    }
    if (defA->category == GarmentCategory::Accessories &&
        defB->category == GarmentCategory::Accessories) {
        if (reason) *reason = "two accessories cover the same body region";
        return OutfitCompatibilityStatus::Incompatible;
    }
    auto accessoryRule = [&](const GarmentDefinition& accessory,
                             const GarmentDefinition& other) {
        switch (accessory.subcategory) {
            case GarmentSubcategory::Belt:
                return OutfitCompatibilityStatus::Allowed;
            case GarmentSubcategory::Scarf:
                if (other.category == GarmentCategory::UpperBody) {
                    if (reason)
                        *reason =
                            "scarf inside/outside collar requires collar adjustment";
                    return OutfitCompatibilityStatus::AllowedWithAdjustment;
                }
                return OutfitCompatibilityStatus::Allowed;
            case GarmentSubcategory::Hat:
            case GarmentSubcategory::Cap:
                if ((other.coverageMask & kGarmentCoverSlotHead) != 0u) {
                    if (reason)
                        *reason = "headwear over hood requires adjustment";
                    return OutfitCompatibilityStatus::AllowedWithAdjustment;
                }
                return OutfitCompatibilityStatus::Allowed;
            case GarmentSubcategory::Gloves:
                if ((other.coverageMask & kGarmentCoverSlotArms) != 0u) {
                    if (reason) *reason = "gloves worn over sleeves/cuffs";
                    return OutfitCompatibilityStatus::Allowed;
                }
                return OutfitCompatibilityStatus::Allowed;
            default:
                return OutfitCompatibilityStatus::Allowed;
        }
    };
    if (defA->category == GarmentCategory::Accessories)
        return accessoryRule(*defA, *defB);
    if (defB->category == GarmentCategory::Accessories)
        return accessoryRule(*defB, *defA);
    if (defA->category == GarmentCategory::UpperBody &&
        defB->category == GarmentCategory::UpperBody) {
        const int prioA = effectivePriority(a.config, *defA);
        const int prioB = effectivePriority(b.config, *defB);
        if (defA->layerClass == GarmentLayerClass::Outer &&
            defB->layerClass == GarmentLayerClass::Outer) {
            if (reason)
                *reason = "layering two outer garments requires confirmation";
            return OutfitCompatibilityStatus::RequiresConfirmation;
        }
        if (prioA == prioB) {
            if (defA->subcategory == defB->subcategory) {
                if (reason)
                    *reason = "two garments occupy the same upper-body layer slot";
                return OutfitCompatibilityStatus::Incompatible;
            }
            if (reason)
                *reason = "same layer class needs explicit ordering adjustment";
            return OutfitCompatibilityStatus::AllowedWithAdjustment;
        }
        return OutfitCompatibilityStatus::Allowed;
    }
    if ((defA->category == GarmentCategory::LowerBody &&
         defB->category == GarmentCategory::Footwear) ||
        (defB->category == GarmentCategory::LowerBody &&
         defA->category == GarmentCategory::Footwear)) {
        const GarmentDefinition& lower =
            defA->category == GarmentCategory::LowerBody ? *defA : *defB;
        const GarmentDefinition& foot =
            defA->category == GarmentCategory::Footwear ? *defA : *defB;
        if (foot.subcategory == GarmentSubcategory::Boots &&
            lower.subcategory == GarmentSubcategory::Trousers) {
            if (reason)
                *reason = "trouser hems interact with boot shafts/opening";
            return OutfitCompatibilityStatus::AllowedWithAdjustment;
        }
        return OutfitCompatibilityStatus::Allowed;
    }
    return OutfitCompatibilityStatus::Allowed;
}

OutfitValidationReport OutfitRuntime::checkCompatibility() const {
    ++compatibilityCheckCount_;
    OutfitValidationReport report;
    if (!catalogue_) {
        report.addError("missing_catalogue", "outfit runtime has no catalogue");
        return report;
    }
    std::vector<std::string> ids;
    for (const auto& [id, entry] : entries_) {
        (void)entry;
        ids.push_back(id);
    }
    for (const std::string& id : ids) {
        std::string error;
        const Entry& entry = entries_.at(id);
        if (!validateInstanceConfig(entry.config, &error))
            report.addError("invalid_instance", error, id);
    }
    for (size_t i = 0; i < ids.size(); ++i) {
        for (size_t j = i + 1; j < ids.size(); ++j) {
            const Entry& a = entries_.at(ids[i]);
            const Entry& b = entries_.at(ids[j]);
            if (!a.config.enabled || !b.config.enabled) continue;
            std::string reason, region;
            const OutfitCompatibilityStatus status =
                pairCompatibility(ids[i], ids[j], &reason, &region);
            if (status == OutfitCompatibilityStatus::Incompatible)
                report.addError("incompatible_layering", reason, ids[i], ids[j],
                                region);
            else if (status == OutfitCompatibilityStatus::AllowedWithAdjustment)
                report.addWarning("layering_adjustment", reason, status, ids[i],
                                  ids[j], region);
            else if (status == OutfitCompatibilityStatus::RequiresConfirmation)
                report.addWarning("layering_confirmation", reason, status,
                                  ids[i], ids[j], region);
        }
    }
    return report;
}

bool OutfitRuntime::equipConfig(const GarmentInstanceConfig& config,
                                bool confirmRisk, std::string* error,
                                OutfitValidationReport* report) {
    GarmentInstanceConfig candidate = config;
    candidate.sanitize();
    if (!validateInstanceConfig(candidate, error)) return false;
    if (entries_.find(candidate.instanceId) != entries_.end()) {
        if (error)
            *error = "garment instance id already equipped: " +
                     candidate.instanceId;
        return false;
    }
    OutfitValidationReport local;
    std::map<std::string, Entry> staged = entries_;
    Entry stagedEntry;
    stagedEntry.config = candidate;
    staged[candidate.instanceId] = std::move(stagedEntry);
    OutfitRuntime evaluator(*catalogue_, *fabricLibrary_);
    evaluator.entries_ = std::move(staged);
    evaluator.body_ = body_;
    bool blocked = false;
    if (candidate.enabled) {
        for (const auto& [otherId, other] : entries_) {
            if (!other.config.enabled) continue;
            std::string reason, region;
            const OutfitCompatibilityStatus status =
                evaluator.pairCompatibility(candidate.instanceId, otherId,
                                            &reason, &region);
            if (status == OutfitCompatibilityStatus::Incompatible) {
                blocked = true;
                if (error)
                    *error = "cannot equip " + candidate.garmentId + ": " +
                             reason;
                local.addError("incompatible_layering", reason,
                               candidate.instanceId, otherId, region);
            } else if (status ==
                       OutfitCompatibilityStatus::AllowedWithAdjustment) {
                local.addWarning("layering_adjustment", reason, status,
                                 candidate.instanceId, otherId, region);
            } else if (status ==
                       OutfitCompatibilityStatus::RequiresConfirmation) {
                if (!confirmRisk) {
                    blocked = true;
                    if (error)
                        *error = "equipping " + candidate.garmentId +
                                 " requires confirmation: " + reason;
                }
                local.addWarning("layering_confirmation", reason, status,
                                 candidate.instanceId, otherId, region);
            }
        }
    }
    if (blocked) {
        if (report) *report = local;
        return false;
    }
    Entry entry;
    entry.config = candidate;
    entries_.emplace(candidate.instanceId, std::move(entry));
    fitDirty_ = true;
    if (report) *report = local;
    return true;
}

bool OutfitRuntime::equip(const std::string& garmentId,
                          const std::string& instanceId,
                          const GarmentInstanceConfig* initialConfig,
                          bool confirmRisk, std::string* error,
                          OutfitValidationReport* report) {
    if (!definitionFor(garmentId)) {
        if (error) *error = "missing catalogue garment: " + garmentId;
        return false;
    }
    GarmentInstanceConfig config;
    if (initialConfig) config = *initialConfig;
    config.garmentId = garmentId;
    if (!instanceId.empty()) config.instanceId = instanceId;
    else if (config.instanceId.empty()) config.instanceId = garmentId;
    if (instanceId.empty())
        config.instanceId = uniqueInstanceId(config.instanceId);
    return equipConfig(config, confirmRisk, error, report);
}

bool OutfitRuntime::replace(const std::string& instanceId,
                            const std::string& newGarmentId, bool confirmRisk,
                            std::string* error, OutfitValidationReport* report) {
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    if (!definitionFor(newGarmentId)) {
        if (error) *error = "missing catalogue garment: " + newGarmentId;
        return false;
    }
    GarmentInstanceConfig config;
    config.instanceId = instanceId;
    config.garmentId = newGarmentId;
    config.layerPriorityOffset = it->second.config.layerPriorityOffset;
    config.interGarmentClearance = it->second.config.interGarmentClearance;
    config.enabled = it->second.config.enabled;
    config.visible = it->second.config.visible;
    if (!validateInstanceConfig(config, error)) return false;
    std::map<std::string, Entry> staged;
    for (const auto& [id, entry] : entries_) {
        if (id == instanceId) continue;
        staged[id] = entry;
    }
    Entry candidate;
    candidate.config = config;
    staged[instanceId] = std::move(candidate);
    OutfitRuntime evaluator(*catalogue_, *fabricLibrary_);
    evaluator.entries_ = std::move(staged);
    evaluator.body_ = body_;
    OutfitValidationReport local;
    for (const auto& [otherId, other] : entries_) {
        if (otherId == instanceId || !other.config.enabled ||
            !config.enabled)
            continue;
        std::string reason, region;
        const OutfitCompatibilityStatus status =
            evaluator.pairCompatibility(instanceId, otherId, &reason, &region);
        if (status == OutfitCompatibilityStatus::Incompatible) {
            if (error)
                *error = "cannot replace with " + newGarmentId + ": " + reason;
            if (report) *report = local;
            return false;
        }
        if (status == OutfitCompatibilityStatus::AllowedWithAdjustment) {
            local.addWarning("layering_adjustment", reason, status, instanceId,
                             otherId, region);
        } else if (status == OutfitCompatibilityStatus::RequiresConfirmation) {
            if (!confirmRisk) {
                if (error)
                    *error = "replacement requires confirmation: " + reason;
                if (report) *report = local;
                return false;
            }
            local.addWarning("layering_confirmation", reason, status,
                             instanceId, otherId, region);
        }
    }
    Entry replacement;
    replacement.config = config;
    it->second = std::move(replacement);
    layerAdjustments_.erase(instanceId);
    fitDirty_ = true;
    invalidatePoseCaches();
    if (report) *report = local;
    return true;
}

bool OutfitRuntime::remove(const std::string& instanceId) {
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) return false;
    entries_.erase(it);
    layerAdjustments_.erase(instanceId);
    fitDirty_ = true;
    invalidatePoseCaches();
    return true;
}

void OutfitRuntime::clear() {
    entries_.clear();
    layerAdjustments_.clear();
    fitDirty_ = true;
    invalidatePoseCaches();
}

bool OutfitRuntime::setFitProfile(const std::string& instanceId,
                                  GarmentFitProfile profile,
                                  std::string* error) {
    GarmentInstanceConfig* config = mutableConfig(instanceId);
    if (!config) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(config->garmentId);
    if (!def) {
        if (error) *error = "missing garment definition";
        return false;
    }
    if (!def->supportsFit(profile)) {
        if (error) *error = "fit profile not supported by garment";
        return false;
    }
    GarmentInstanceConfig candidate = *config;
    candidate.fitProfile = profile;
    candidate.fitProfileExplicit = true;
    if (!validateInstanceConfig(candidate, error)) return false;
    *config = std::move(candidate);
    layerAdjustments_.erase(instanceId);
    fitDirty_ = true;
    return true;
}

bool OutfitRuntime::setFitOverride(const std::string& instanceId,
                                   const std::string& key, float value,
                                   std::string* error) {
    GarmentInstanceConfig* config = mutableConfig(instanceId);
    if (!config) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    if (garmentFitParameterIndex(key.c_str()) < 0) {
        if (error) *error = "unknown fit parameter: " + key;
        return false;
    }
    if (!std::isfinite(value)) {
        if (error) *error = "fit override value is not finite";
        return false;
    }
    GarmentInstanceConfig candidate = *config;
    candidate.fitOverrides[key] = value;
    if (!validateInstanceConfig(candidate, error)) return false;
    *config = std::move(candidate);
    layerAdjustments_.erase(instanceId);
    fitDirty_ = true;
    return true;
}

bool OutfitRuntime::setGeometryOverride(const std::string& instanceId,
                                        const std::string& componentId,
                                        const std::string& parameter,
                                        float value, std::string* error) {
    GarmentInstanceConfig* config = mutableConfig(instanceId);
    if (!config) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    if (!std::isfinite(value)) {
        if (error) *error = "geometry override value is not finite";
        return false;
    }
    if (!GarmentGeometryBuilder::supportsParameter(parameter)) {
        if (error) *error = "unknown garment geometry parameter: " + parameter;
        return false;
    }
    const GarmentDefinition* def = definitionFor(config->garmentId);
    if (!def) {
        if (error) *error = "missing garment definition";
        return false;
    }
    if (!def->findComponent(componentId)) {
        if (error)
            *error = "unknown garment component '" + componentId + "'";
        return false;
    }
    GarmentInstanceConfig candidate = *config;
    candidate.geometryOverrides[componentId + "/" + parameter] = value;
    if (!validateInstanceConfig(candidate, error)) return false;
    *config = std::move(candidate);
    layerAdjustments_.erase(instanceId);
    fitDirty_ = true;
    return true;
}

bool OutfitRuntime::clearGeometryOverride(const std::string& instanceId,
                                          const std::string& componentId,
                                          const std::string& parameter,
                                          std::string* error) {
    GarmentInstanceConfig* config = mutableConfig(instanceId);
    if (!config) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const std::string key = componentId + "/" + parameter;
    if (config->geometryOverrides.erase(key) == 0u) return false;
    layerAdjustments_.erase(instanceId);
    fitDirty_ = true;
    return true;
}

bool OutfitRuntime::clearGeometryOverrides(const std::string& instanceId,
                                           std::string* error) {
    GarmentInstanceConfig* config = mutableConfig(instanceId);
    if (!config) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    config->geometryOverrides.clear();
    layerAdjustments_.erase(instanceId);
    fitDirty_ = true;
    return true;
}

GarmentDefinition OutfitRuntime::effectiveDefinition(
    const std::string& instanceId, std::string* error) const {
    const GarmentInstanceConfig* config = configFor(instanceId);
    if (!config) {
        if (error) *error = "garment instance not found: " + instanceId;
        return {};
    }
    const GarmentDefinition* base = definitionFor(config->garmentId);
    if (!base) {
        if (error) *error = "missing garment definition";
        return {};
    }
    GarmentDefinition resolved;
    if (!applyGeometryOverrides(*base, *config, resolved, error)) return {};
    return resolved;
}

bool OutfitRuntime::setLayerPriorityOffset(const std::string& instanceId,
                                           int offset, std::string* error) {
    GarmentInstanceConfig* config = mutableConfig(instanceId);
    if (!config) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    GarmentInstanceConfig candidate = *config;
    candidate.layerPriorityOffset = offset;
    candidate.sanitize();
    if (!validateInstanceConfig(candidate, error)) return false;
    std::map<std::string, Entry> staged = entries_;
    staged[instanceId].config = candidate;
    OutfitRuntime evaluator(*catalogue_, *fabricLibrary_);
    evaluator.entries_ = std::move(staged);
    evaluator.body_ = body_;
    for (const auto& [otherId, other] : entries_) {
        if (otherId == instanceId || !other.config.enabled) continue;
        std::string reason, region;
        if (evaluator.pairCompatibility(instanceId, otherId, &reason, &region) ==
            OutfitCompatibilityStatus::Incompatible) {
            if (error) *error = "layer offset incompatible: " + reason;
            return false;
        }
    }
    *config = std::move(candidate);
    layerAdjustments_.clear();
    fitDirty_ = true;
    return true;
}

bool OutfitRuntime::setInterGarmentClearance(const std::string& instanceId,
                                             float value, std::string* error) {
    if (!std::isfinite(value) || value < 0.0f || value > 0.05f) {
        if (error) *error = "interGarmentClearance out of range";
        return false;
    }
    GarmentInstanceConfig* config = mutableConfig(instanceId);
    if (!config) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    config->interGarmentClearance = value;
    layerAdjustments_.clear();
    fitDirty_ = true;
    return true;
}

bool OutfitRuntime::setInstanceEnabled(const std::string& instanceId,
                                       bool enabled) {
    GarmentInstanceConfig* config = mutableConfig(instanceId);
    if (!config) return false;
    config->enabled = enabled;
    layerAdjustments_.clear();
    fitDirty_ = true;
    invalidatePoseCaches();
    return true;
}

bool OutfitRuntime::setInstanceVisible(const std::string& instanceId,
                                       bool visible) {
    GarmentInstanceConfig* config = mutableConfig(instanceId);
    if (!config) return false;
    config->visible = visible;
    return true;
}

bool OutfitRuntime::resetGarmentDefaults(const std::string& instanceId,
                                         std::string* error) {
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(it->second.config.garmentId);
    if (!def) {
        if (error) *error = "missing garment definition";
        return false;
    }
    GarmentInstanceConfig fresh;
    fresh.instanceId = instanceId;
    fresh.garmentId = def->id;
    fresh.fitProfile = def->defaultFitProfile;
    fresh.fitProfileExplicit = false;
    fresh.enabled = it->second.config.enabled;
    fresh.visible = it->second.config.visible;
    if (!validateInstanceConfig(fresh, error)) return false;
    it->second.config = std::move(fresh);
    it->second.materialsValid = false;
    layerAdjustments_.erase(instanceId);
    fitDirty_ = true;
    invalidatePoseCaches();
    return true;
}

bool OutfitRuntime::resetFit(const std::string& instanceId,
                             std::string* error) {
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(it->second.config.garmentId);
    if (!def) {
        if (error) *error = "missing garment definition";
        return false;
    }
    GarmentInstanceConfig candidate = it->second.config;
    candidate.fitProfile = def->defaultFitProfile;
    candidate.fitProfileExplicit = false;
    candidate.fitOverrides.clear();
    if (!validateInstanceConfig(candidate, error)) return false;
    it->second.config = std::move(candidate);
    layerAdjustments_.erase(instanceId);
    fitDirty_ = true;
    return true;
}

bool OutfitRuntime::resetAppearance(const std::string& instanceId,
                                    std::string* error) {
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    it->second.config.materialOverrides.clear();
    it->second.materialsValid = false;
    ++materialUpdateCount_;
    return true;
}

bool OutfitRuntime::setMaterialProfile(const std::string& instanceId,
                                       const std::string& slot,
                                       const std::string& profileId,
                                       std::string* error) {
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(it->second.config.garmentId);
    if (!def || !def->findMaterialSlot(slot)) {
        if (error) *error = "unknown material slot: " + slot;
        return false;
    }
    if (!fabricLibrary_ || !fabricLibrary_->find(profileId)) {
        if (error) *error = "unknown fabric profile: " + profileId;
        return false;
    }
    GarmentInstanceConfig candidate = it->second.config;
    GarmentMaterialOverride& override = candidate.ensureMaterialOverride(slot);
    override.profile = profileId;
    if (!validateInstanceConfig(candidate, error)) return false;
    it->second.config = std::move(candidate);
    it->second.materialsValid = false;
    ++materialUpdateCount_;
    return true;
}

bool OutfitRuntime::setMaterialColor(const std::string& instanceId,
                                     const std::string& slot,
                                     const glm::vec3& color,
                                     std::string* error) {
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(it->second.config.garmentId);
    if (!def || !def->findMaterialSlot(slot)) {
        if (error) *error = "unknown material slot: " + slot;
        return false;
    }
    if (!std::isfinite(color.r) || !std::isfinite(color.g) ||
        !std::isfinite(color.b) || color.r < 0.0f || color.g < 0.0f ||
        color.b < 0.0f || color.r > 1.0f || color.g > 1.0f ||
        color.b > 1.0f) {
        if (error) *error = "material colour out of range";
        return false;
    }
    GarmentInstanceConfig candidate = it->second.config;
    GarmentMaterialOverride& override = candidate.ensureMaterialOverride(slot);
    override.hasBaseColor = true;
    override.baseColor = color;
    if (!validateInstanceConfig(candidate, error)) return false;
    it->second.config = std::move(candidate);
    it->second.materialsValid = false;
    ++materialUpdateCount_;
    return true;
}

bool OutfitRuntime::setMaterialRoughness(const std::string& instanceId,
                                         const std::string& slot,
                                         float roughness,
                                         std::string* error) {
    if (!std::isfinite(roughness) || roughness < 0.02f || roughness > 1.0f) {
        if (error) *error = "roughness out of range";
        return false;
    }
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(it->second.config.garmentId);
    if (!def || !def->findMaterialSlot(slot)) {
        if (error) *error = "unknown material slot: " + slot;
        return false;
    }
    GarmentInstanceConfig candidate = it->second.config;
    candidate.ensureMaterialOverride(slot).roughness = roughness;
    if (!validateInstanceConfig(candidate, error)) return false;
    it->second.config = std::move(candidate);
    it->second.materialsValid = false;
    ++materialUpdateCount_;
    return true;
}

bool OutfitRuntime::setMaterialSurfaceDetail(const std::string& instanceId,
                                             const std::string& slot,
                                             float intensity,
                                             std::string* error) {
    if (!std::isfinite(intensity) || intensity < 0.0f || intensity > 2.0f) {
        if (error) *error = "surface detail intensity out of range";
        return false;
    }
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(it->second.config.garmentId);
    if (!def || !def->findMaterialSlot(slot)) {
        if (error) *error = "unknown material slot: " + slot;
        return false;
    }
    GarmentInstanceConfig candidate = it->second.config;
    candidate.ensureMaterialOverride(slot).surfaceDetail = intensity;
    if (!validateInstanceConfig(candidate, error)) return false;
    it->second.config = std::move(candidate);
    it->second.materialsValid = false;
    ++materialUpdateCount_;
    return true;
}

bool OutfitRuntime::setMaterialTextileScale(const std::string& instanceId,
                                            const std::string& slot,
                                            float scale, std::string* error) {
    if (!std::isfinite(scale) || scale < 0.1f || scale > 2000.0f) {
        if (error) *error = "textile scale out of range";
        return false;
    }
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(it->second.config.garmentId);
    if (!def || !def->findMaterialSlot(slot)) {
        if (error) *error = "unknown material slot: " + slot;
        return false;
    }
    GarmentInstanceConfig candidate = it->second.config;
    candidate.ensureMaterialOverride(slot).textileScale = scale;
    if (!validateInstanceConfig(candidate, error)) return false;
    it->second.config = std::move(candidate);
    it->second.materialsValid = false;
    ++materialUpdateCount_;
    return true;
}

bool OutfitRuntime::setMaterialPattern(const std::string& instanceId,
                                       const std::string& slot,
                                       GarmentFabricPattern pattern,
                                       std::string* error) {
    if (static_cast<uint32_t>(pattern) >=
        static_cast<uint32_t>(GarmentFabricPattern::Count)) {
        if (error) *error = "invalid fabric pattern";
        return false;
    }
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(it->second.config.garmentId);
    if (!def || !def->findMaterialSlot(slot)) {
        if (error) *error = "unknown material slot: " + slot;
        return false;
    }
    GarmentInstanceConfig candidate = it->second.config;
    candidate.ensureMaterialOverride(slot).pattern =
        garmentFabricPatternKey(pattern);
    if (!validateInstanceConfig(candidate, error)) return false;
    it->second.config = std::move(candidate);
    it->second.materialsValid = false;
    ++materialUpdateCount_;
    return true;
}

bool OutfitRuntime::setMaterialBumpStrength(const std::string& instanceId,
                                            const std::string& slot,
                                            float strength,
                                            std::string* error) {
    if (!std::isfinite(strength) || strength < 0.0f || strength > 2.0f) {
        if (error) *error = "bump strength out of range";
        return false;
    }
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(it->second.config.garmentId);
    if (!def || !def->findMaterialSlot(slot)) {
        if (error) *error = "unknown material slot: " + slot;
        return false;
    }
    GarmentInstanceConfig candidate = it->second.config;
    candidate.ensureMaterialOverride(slot).bumpStrength = strength;
    if (!validateInstanceConfig(candidate, error)) return false;
    it->second.config = std::move(candidate);
    it->second.materialsValid = false;
    ++materialUpdateCount_;
    return true;
}

bool OutfitRuntime::setMaterialNormalStrength(const std::string& instanceId,
                                              const std::string& slot,
                                              float strength,
                                              std::string* error) {
    if (!std::isfinite(strength) || strength < 0.0f || strength > 2.0f) {
        if (error) *error = "normal strength out of range";
        return false;
    }
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(it->second.config.garmentId);
    if (!def || !def->findMaterialSlot(slot)) {
        if (error) *error = "unknown material slot: " + slot;
        return false;
    }
    GarmentInstanceConfig candidate = it->second.config;
    candidate.ensureMaterialOverride(slot).normalStrength = strength;
    if (!validateInstanceConfig(candidate, error)) return false;
    it->second.config = std::move(candidate);
    it->second.materialsValid = false;
    ++materialUpdateCount_;
    return true;
}

bool OutfitRuntime::setMaterialWearEnabled(const std::string& instanceId,
                                           const std::string& slot,
                                           bool enabled,
                                           std::string* error) {
    const auto it = entries_.find(instanceId);
    if (it == entries_.end()) {
        if (error) *error = "garment instance not found: " + instanceId;
        return false;
    }
    const GarmentDefinition* def = definitionFor(it->second.config.garmentId);
    if (!def || !def->findMaterialSlot(slot)) {
        if (error) *error = "unknown material slot: " + slot;
        return false;
    }
    GarmentInstanceConfig candidate = it->second.config;
    candidate.ensureMaterialOverride(slot).wearEnabled = enabled ? 1 : 0;
    if (!validateInstanceConfig(candidate, error)) return false;
    it->second.config = std::move(candidate);
    it->second.materialsValid = false;
    ++materialUpdateCount_;
    return true;
}

uint32_t OutfitRuntime::lastCorrectedSampleCount() const {
    uint32_t total = 0u;
    for (const auto& [id, entry] : entries_) {
        (void)id;
        if (entry.config.enabled && entry.deformerReady)
            total += entry.deformer.stats().correctedSampleCount;
    }
    return total;
}

void OutfitRuntime::invalidatePoseCaches() {
    for (auto& [id, entry] : entries_) {
        (void)id;
        entry.posedValid = false;
        entry.deformerReady = false;
    }
}

bool OutfitRuntime::fitAllWithAdjustments(std::string* error) {
    OutfitProfileScope profile(&profiler_,
                               ClothesLabProfileStage::OutfitDependencyUpdate);
    if (!catalogue_ || !fabricLibrary_) {
        if (error) *error = "outfit runtime missing catalogue/fabric library";
        return false;
    }
    std::vector<std::string> ordered;
    for (const auto& [id, entry] : entries_) {
        if (entry.config.enabled) ordered.push_back(id);
    }
    std::sort(ordered.begin(), ordered.end(), [&](const std::string& a,
                                                  const std::string& b) {
        const GarmentDefinition* defA = definitionFor(entries_[a].config.garmentId);
        const GarmentDefinition* defB = definitionFor(entries_[b].config.garmentId);
        const int prioA = defA ? effectivePriority(entries_[a].config, *defA) : 0;
        const int prioB = defB ? effectivePriority(entries_[b].config, *defB) : 0;
        if (prioA != prioB) return prioA < prioB;
        return a < b;
    });
    for (auto& [id, entry] : entries_) {
        (void)id;
        if (!entry.config.enabled) entry.fittedValid = false;
    }
    for (const std::string& id : ordered) {
        Entry& entry = entries_[id];
        std::string localError;
        if (!validateInstanceConfig(entry.config, &localError)) {
            if (error) *error = id + ": " + localError;
            return false;
        }
        const GarmentDefinition* baseDef =
            definitionFor(entry.config.garmentId);
        if (!baseDef) {
            if (error) *error = "missing garment definition for " + id;
            return false;
        }
        GarmentDefinition resolvedDef;
        if (!applyGeometryOverrides(*baseDef, entry.config, resolvedDef,
                                    &localError)) {
            if (error) *error = id + ": " + localError;
            return false;
        }
        const GarmentDefinition* def = &resolvedDef;
        const GarmentFitProfile fitProfile =
            entry.config.fitProfileExplicit
                ? entry.config.fitProfile
                : def->defaultFitProfile;
        GarmentFitParameters fit = entry.config.fitProfileExplicit
            ? GarmentBodyFitter::resolveFit(*def, fitProfile)
            : def->defaultFit;
        fit.sanitize();
        for (const auto& [key, value] : entry.config.fitOverrides) {
            const int index = garmentFitParameterIndex(key.c_str());
            if (index < 0) {
                if (error) *error = "unknown fit parameter override: " + key;
                return false;
            }
            setGarmentFitParameter(fit, index, value);
        }
        const uint32_t mask = bodyRegionMask(*def);
        for (const std::string& innerId : ordered) {
            if (innerId == id) break;
            const Entry& inner = entries_.at(innerId);
            const GarmentDefinition* innerDef =
                definitionFor(inner.config.garmentId);
            if (!innerDef) continue;
            const uint32_t overlap = mask & bodyRegionMask(*innerDef);
            if (overlap == 0u) continue;
            GarmentBodyFitter::accountInnerLayer(
                fit, inner.effectiveFit, entry.config.interGarmentClearance,
                overlap);
        }
        const auto adjustmentIt = layerAdjustments_.find(id);
        if (adjustmentIt != layerAdjustments_.end()) {
            for (const auto& [fieldIndex, delta] : adjustmentIt->second) {
                if (fieldIndex < 0 || fieldIndex >= garmentFitParameterCount())
                    continue;
                const float current =
                    garmentFitParameterValue(fit, fieldIndex);
                setGarmentFitParameter(fit, fieldIndex, current + delta);
            }
        }
        fit.sanitize();
        entry.effectiveFit = fit;
        uint64_t combined = 1469598103934665603ull;
        const uint64_t dh = def->contentHash();
        const uint64_t bh = body_.contentHash();
        const uint64_t fh = fit.contentHash();
        combined = fnvMix(combined, &dh, sizeof(dh));
        combined = fnvMix(combined, &bh, sizeof(bh));
        combined = fnvMix(combined, &fh, sizeof(fh));
        if (entry.fittedValid && entry.fittedKey == combined) {
            ++fitReuseCount_;
        } else {
            OutfitProfileScope fitScope(
                &profiler_, ClothesLabProfileStage::Fitting);
            GarmentGeometryTemplate built = GarmentBodyFitter::fitAtDetailLod(
                *def, body_, fit, detailLod_, &localError);
            if (!built.valid()) {
                if (error) *error = id + ": " + localError;
                return false;
            }
            entry.fitted = std::move(built);
            entry.fittedKey = combined;
            entry.fittedValid = true;
            entry.posedValid = false;
            entry.deformerReady = false;
            ++fitBuildCount_;
        }
        if (!ensureMaterials(entry, *baseDef, &localError)) {
            if (error) *error = id + ": " + localError;
            return false;
        }
    }
    fitDirty_ = false;
    return true;
}

OutfitValidationReport OutfitRuntime::analyzeInterGarmentClearance() const {
    OutfitProfileScope profile(&profiler_,
                               ClothesLabProfileStage::InterGarmentClearance);
    OutfitValidationReport report;
    std::vector<std::string> ordered;
    for (const auto& [id, entry] : entries_) {
        if (entry.config.enabled && entry.fittedValid) ordered.push_back(id);
    }
    std::sort(ordered.begin(), ordered.end(), [&](const std::string& a,
                                                  const std::string& b) {
        const Entry& ea = entries_.at(a);
        const Entry& eb = entries_.at(b);
        const GarmentDefinition* da = definitionFor(ea.config.garmentId);
        const GarmentDefinition* db = definitionFor(eb.config.garmentId);
        const int pa = da ? effectivePriority(ea.config, *da) : 0;
        const int pb = db ? effectivePriority(eb.config, *db) : 0;
        if (pa != pb) return pa < pb;
        return a < b;
    });
    const auto probes = buildRegionProbes(body_);
    for (size_t i = 0; i < ordered.size(); ++i) {
        for (size_t j = i + 1; j < ordered.size(); ++j) {
            const Entry& inner = entries_.at(ordered[i]);
            const Entry& outer = entries_.at(ordered[j]);
            const GarmentDefinition* innerDef =
                definitionFor(inner.config.garmentId);
            const GarmentDefinition* outerDef =
                definitionFor(outer.config.garmentId);
            if (!innerDef || !outerDef) continue;
            const uint32_t overlap = bodyRegionMask(*innerDef) &
                                     bodyRegionMask(*outerDef);
            if (overlap == 0u) continue;
            float worstGap = 0.0f;
            GarmentBodyRegion worstRegion = GarmentBodyRegion::Chest;
            bool found = false;
            for (const ProbeRay& probe : probes) {
                if ((overlap & (uint32_t{1} <<
                                static_cast<uint32_t>(probe.region))) == 0u)
                    continue;
                float inEntry = 0.0f, inExit = 0.0f;
                float outEntry = 0.0f, outExit = 0.0f;
                if (!findClothEntryExit(inner.fitted, probe.origin,
                                        probe.direction, 1.4f, inEntry,
                                        inExit))
                    continue;
                if (!findClothEntryExit(outer.fitted, probe.origin,
                                        probe.direction, 1.4f, outEntry,
                                        outExit))
                    continue;
                const float gap = outEntry - inExit;
                if (!found || gap < worstGap) {
                    worstGap = gap;
                    worstRegion = probe.region;
                    found = true;
                }
            }
            if (!found) continue;
            const float tolerance = -0.0008f;
            if (worstGap < tolerance) {
                OutfitValidationIssue issue;
                issue.error = worstGap < -0.20f;
                issue.status = issue.error
                    ? OutfitCompatibilityStatus::Incompatible
                    : OutfitCompatibilityStatus::AllowedWithAdjustment;
                issue.code = "inter_garment_clearance";
                issue.garmentA = ordered[i];
                issue.garmentB = ordered[j];
                issue.region = garmentBodyRegionKey(worstRegion);
                issue.clearance = worstGap;
                issue.message = "inter-garment clearance " +
                    std::to_string(worstGap) + " m between " + ordered[i] +
                    " and " + ordered[j] + " at " + issue.region;
                report.issues.push_back(std::move(issue));
            }
        }
    }
    return report;
}

bool OutfitRuntime::fitAll(std::string* error) {
    return fitAllWithAdjustments(error);
}

OutfitValidationReport OutfitRuntime::validate() {
    OutfitValidationReport report;
    std::string error;
    if (!fitAll(&error)) {
        report.addError("fit_failed", error);
        return report;
    }
    OutfitValidationReport compatibility = checkCompatibility();
    report.issues.insert(report.issues.end(), compatibility.issues.begin(),
                         compatibility.issues.end());
    OutfitValidationReport clearance = analyzeInterGarmentClearance();
    report.issues.insert(report.issues.end(), clearance.issues.begin(),
                         clearance.issues.end());
    for (const auto& [instanceId, adjustments] : layerAdjustments_) {
        if (adjustments.empty()) continue;
        bool anyNonZero = false;
        std::string regions;
        for (const auto& [field, delta] : adjustments) {
            if (std::abs(delta) > 1.0e-6f) {
                anyNonZero = true;
                if (!regions.empty()) regions += ",";
                regions += garmentFitParameterKey(field);
            }
        }
        if (anyNonZero) {
            report.addWarning(
                "clearance_adjusted",
                "local layer clearance adjusted (" + regions +
                    ") to preserve outer garment clearance",
                OutfitCompatibilityStatus::AllowedWithAdjustment, instanceId,
                {}, regions);
        }
    }
    return report;
}

bool OutfitRuntime::loadOutfit(const OutfitDefinition& outfit,
                               bool confirmRisk, std::string* error,
                               OutfitValidationReport* report) {
    OutfitValidationReport local;
    std::string validationError;
    if (!outfit.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    OutfitRuntime temp(*catalogue_, *fabricLibrary_);
    temp.body_ = body_;
    for (const GarmentInstanceConfig& config : outfit.instances) {
        OutfitValidationReport equipReport;
        std::string equipError;
        if (!temp.equipConfig(config, confirmRisk, &equipError, &equipReport)) {
            if (error) *error = "outfit load: " + equipError;
            if (report) *report = equipReport;
            return false;
        }
        local.issues.insert(local.issues.end(), equipReport.issues.begin(),
                            equipReport.issues.end());
    }
    std::string fitError;
    if (!temp.fitAll(&fitError)) {
        if (error) *error = "outfit fit failed: " + fitError;
        return false;
    }
    OutfitValidationReport compat = temp.checkCompatibility();
    if (compat.hasErrors()) {
        if (error) *error = "outfit incompatible: " + compat.summary();
        if (report) *report = compat;
        return false;
    }
    entries_ = std::move(temp.entries_);
    layerAdjustments_ = std::move(temp.layerAdjustments_);
    invalidatePoseCaches();
    if (report) {
        local.issues.insert(local.issues.end(), compat.issues.begin(),
                            compat.issues.end());
        *report = local;
    }
    fitDirty_ = true;
    return true;
}

OutfitDefinition OutfitRuntime::toOutfitDefinition(
    const std::string& id, const std::string& name,
    const std::string& description) const {
    OutfitDefinition outfit;
    outfit.id = id;
    outfit.name = name.empty() ? id : name;
    outfit.description = description;
    outfit.createdUtc = "2026-12-29T00:00:00Z";
    for (const auto& [instanceId, entry] : entries_) {
        (void)instanceId;
        outfit.instances.push_back(entry.config);
    }
    outfit.sanitize();
    return outfit;
}

std::vector<std::string> OutfitRuntime::layerOrder() const {
    std::vector<std::string> ids;
    for (const auto& [id, entry] : entries_) {
        if (entry.config.enabled) ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end(), [&](const std::string& a,
                                          const std::string& b) {
        const Entry& ea = entries_.at(a);
        const Entry& eb = entries_.at(b);
        const GarmentDefinition* da = definitionFor(ea.config.garmentId);
        const GarmentDefinition* db = definitionFor(eb.config.garmentId);
        const int pa = da ? effectivePriority(ea.config, *da) : 0;
        const int pb = db ? effectivePriority(eb.config, *db) : 0;
        if (pa != pb) return pa < pb;
        return a < b;
    });
    return ids;
}

std::vector<std::string> OutfitRuntime::layerOrderForRegion(
    GarmentBodyRegion region) const {
    const uint32_t bit = uint32_t{1} << static_cast<uint32_t>(region);
    std::vector<std::string> ids;
    for (const std::string& id : layerOrder()) {
        const Entry& entry = entries_.at(id);
        const GarmentDefinition* def = definitionFor(entry.config.garmentId);
        if (def && (bodyRegionMask(*def) & bit) != 0u) ids.push_back(id);
    }
    return ids;
}

std::vector<GarmentInstanceConfig> OutfitRuntime::instances() const {
    std::vector<GarmentInstanceConfig> out;
    out.reserve(entries_.size());
    for (const auto& [id, entry] : entries_) {
        (void)id;
        out.push_back(entry.config);
    }
    return out;
}

const GarmentInstanceConfig* OutfitRuntime::instanceConfig(
    const std::string& instanceId) const {
    return configFor(instanceId);
}

const GarmentGeometryTemplate* OutfitRuntime::fittedTemplate(
    const std::string& instanceId) const {
    const auto it = entries_.find(instanceId);
    return it != entries_.end() && it->second.fittedValid
               ? &it->second.fitted
               : nullptr;
}

const GarmentGeometryTemplate* OutfitRuntime::posedTemplate(
    const std::string& instanceId) const {
    const auto it = entries_.find(instanceId);
    return it != entries_.end() && it->second.posedValid
               ? &it->second.posed
               : nullptr;
}

const GarmentFitParameters* OutfitRuntime::effectiveFit(
    const std::string& instanceId) const {
    const auto it = entries_.find(instanceId);
    return it != entries_.end() && it->second.fittedValid
               ? &it->second.effectiveFit
               : nullptr;
}

const GarmentMaterialSet* OutfitRuntime::materials(
    const std::string& instanceId) const {
    const auto it = entries_.find(instanceId);
    return it != entries_.end() && it->second.materialsValid
               ? &it->second.materials
               : nullptr;
}

bool OutfitRuntime::deformOutfit(const CharacterSkeleton& skeleton,
                                 const SkeletonPose& pose,
                                 std::string* error,
                                 const CharacterSdfModel* collisionBody) {
    OutfitProfileScope profile(&profiler_,
                               ClothesLabProfileStage::Deformation);
    std::string fitError;
    bool needFit = fitDirty_;
    if (!needFit) {
        for (const auto& [id, entry] : entries_) {
            (void)id;
            if (entry.config.enabled && !entry.fittedValid) {
                needFit = true;
                break;
            }
        }
    }
    if (needFit) {
        if (!fitAll(&fitError)) {
            if (error) *error = fitError;
            return false;
        }
    } else {
        for (auto& [id, entry] : entries_) {
            (void)id;
            if (!entry.config.enabled) continue;
            if (entry.materialsValid) continue;
            const GarmentDefinition* def =
                definitionFor(entry.config.garmentId);
            if (def && !ensureMaterials(entry, *def, &fitError)) {
                if (error) *error = fitError;
                return false;
            }
        }
    }
    for (auto& [id, entry] : entries_) {
        if (!entry.config.enabled || !entry.fittedValid) continue;
        if (!entry.deformerReady ||
            entry.deformerFittedKey != entry.fittedKey) {
            if (!entry.deformer.configure(entry.fitted, skeleton, error))
                return false;
            entry.deformerReady = true;
            entry.deformerFittedKey = entry.fittedKey;
        }
        GarmentGeometryTemplate posed;
        if (!entry.deformer.update(pose, posed, collisionBody, 0.0025f, error))
            return false;
        entry.posed = std::move(posed);
        entry.posedValid = true;
        ++deformationUpdateCount_;
    }
    return true;
}
