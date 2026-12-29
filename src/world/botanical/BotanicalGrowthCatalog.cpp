#include "src/world/botanical/BotanicalGrowthCatalog.hpp"

#include <vector>

namespace {

BotanicalGrowthCurve curve(BotanicalGrowthCurveType type, float minV, float maxV,
                           float rate, float midpoint, float early = 1.0f,
                           float late = 1.0f) {
    BotanicalGrowthCurve c;
    c.type = type;
    c.minValue = minV;
    c.maxValue = maxV;
    c.rate = rate;
    c.midpoint = midpoint;
    c.earlySlope = early;
    c.lateSlope = late;
    return c;
}

BotanicalGrowthProfile base(const char* id, const char* scientific,
                            tree::TreeSpeciesId legacy) {
    BotanicalGrowthProfile p;
    p.speciesId = id;
    p.scientificName = scientific;
    p.legacySpecies = legacy;
    p.heightCurve = curve(BotanicalGrowthCurveType::Logistic, 0.0f, 1.0f, 5.5f, 0.48f);
    p.diameterCurve = curve(BotanicalGrowthCurveType::Logistic, 0.0f, 1.0f,
                            4.60f, 0.55f);
    p.structureCurve = curve(BotanicalGrowthCurveType::Piecewise, 0.0f, 1.0f,
                             1.0f, 0.32f, 1.35f, 0.65f);
    p.rootCurve = curve(BotanicalGrowthCurveType::Logistic, 0.0f, 1.0f, 5.0f, 0.40f);
    p.foliageCurve = curve(BotanicalGrowthCurveType::Piecewise, 0.0f, 1.0f,
                           1.0f, 0.30f, 1.60f, 0.55f);
    p.reproductiveCurve = curve(BotanicalGrowthCurveType::Logistic, 0.0f, 1.0f,
                                7.0f, 0.58f);
    p.seasonalCurve = curve(BotanicalGrowthCurveType::Piecewise, 0.0f, 1.0f,
                            1.0f, 0.50f, 1.1f, 1.0f);
    return p;
}

const std::vector<BotanicalGrowthProfile>& builtProfiles() {
    static const std::vector<BotanicalGrowthProfile> profiles = [] {
        std::vector<BotanicalGrowthProfile> v;
        auto add = [&](BotanicalGrowthProfile p) { v.push_back(std::move(p)); };

        { // Cork oak: slow long-lived, thickens early-to-mid life.
            auto p = base("quercus-suber", "Quercus suber",
                          tree::TreeSpeciesId::CorkOak);
            p.heightCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 4.6f, 0.52f);
            p.diameterCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 4.2f, 0.58f);
            p.rootCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 4.4f, 0.44f);
            p.reproductiveCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 6.5f, 0.60f);
            p.seasonalAmplitude = 0.14f; p.previewDurationSeconds = 75.0f;
            p.foliagePeakAt = 0.68f; p.reproductiveMatureAt = 0.58f;
            p.rootExpansionAt = 0.48f; p.branchEmergenceAt = 0.26f;
            add(p);
        }
        { // Holm oak: compact slow crown, dense late structure.
            auto p = base("quercus-ilex", "Quercus ilex",
                          tree::TreeSpeciesId::HolmOak);
            p.heightCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 4.4f, 0.54f);
            p.diameterCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 4.0f, 0.60f);
            p.structureCurve = curve(BotanicalGrowthCurveType::Piecewise, 0, 1,
                                     1.0f, 0.36f, 1.25f, 0.72f);
            p.foliageCurve = curve(BotanicalGrowthCurveType::Piecewise, 0, 1,
                                   1.0f, 0.28f, 1.7f, 0.50f);
            p.seasonalAmplitude = 0.10f; p.previewDurationSeconds = 80.0f;
            p.reproductiveMatureAt = 0.60f;
            add(p);
        }
        { // Olive: slow gnarled, irregular old growth.
            auto p = base("olea-europaea", "Olea europaea",
                          tree::TreeSpeciesId::Olive);
            p.heightCurve = curve(BotanicalGrowthCurveType::Piecewise, 0, 1,
                                  1.0f, 0.35f, 1.5f, 0.45f);
            p.diameterCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 3.8f, 0.54f);
            p.structureCurve = curve(BotanicalGrowthCurveType::Piecewise, 0, 1,
                                     1.0f, 0.44f, 1.45f, 0.55f);
            p.rootCurve = curve(BotanicalGrowthCurveType::Piecewise, 0, 1,
                                1.0f, 0.38f, 1.5f, 0.55f);
            p.seasonalAmplitude = 0.12f; p.previewDurationSeconds = 70.0f;
            p.reproductiveMatureAt = 0.52f; p.rootExpansionAt = 0.40f;
            add(p);
        }
        { // Stone pine: slow height, umbrella crown emphasis later.
            auto p = base("pinus-pinea", "Pinus pinea",
                          tree::TreeSpeciesId::StonePine);
            p.heightCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 4.8f, 0.50f);
            p.structureCurve = curve(BotanicalGrowthCurveType::Piecewise, 0, 1,
                                     1.0f, 0.46f, 1.1f, 1.45f);
            p.foliageCurve = curve(BotanicalGrowthCurveType::Piecewise, 0, 1,
                                   1.0f, 0.40f, 1.1f, 1.2f);
            p.seasonalAmplitude = 0.06f; p.previewDurationSeconds = 65.0f;
            p.reproductiveMatureAt = 0.64f; p.branchEmergenceAt = 0.32f;
            add(p);
        }
        { // Maritime pine: rapid early height and apical growth.
            auto p = base("pinus-pinaster", "Pinus pinaster",
                          tree::TreeSpeciesId::MaritimePine);
            p.heightCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 6.5f, 0.40f);
            p.diameterCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 5.2f, 0.46f);
            p.structureCurve = curve(BotanicalGrowthCurveType::Piecewise, 0, 1,
                                     1.0f, 0.26f, 1.8f, 0.65f);
            p.seasonalAmplitude = 0.06f; p.previewDurationSeconds = 55.0f;
            p.reproductiveMatureAt = 0.50f; p.branchEmergenceAt = 0.18f;
            add(p);
        }
        { // Almond: fast early establishment, early reproductive maturity.
            auto p = base("prunus-dulcis", "Prunus dulcis",
                          tree::TreeSpeciesId::Almond);
            p.heightCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 6.8f, 0.38f);
            p.diameterCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 5.8f, 0.42f);
            p.reproductiveCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1,
                                        8.0f, 0.38f);
            p.seasonalAmplitude = 0.35f; p.previewDurationSeconds = 45.0f;
            p.reproductiveMatureAt = 0.34f; p.branchEmergenceAt = 0.15f;
            p.foliagePeakAt = 0.48f;
            add(p);
        }
        { // Strawberry tree: moderate small tree, persistent fruit.
            auto p = base("arbutus-unedo", "Arbutus unedo",
                          tree::TreeSpeciesId::StrawberryTree);
            p.heightCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 5.4f, 0.46f);
            p.structureCurve = curve(BotanicalGrowthCurveType::Piecewise, 0, 1,
                                     1.0f, 0.34f, 1.35f, 0.75f);
            p.seasonalAmplitude = 0.16f; p.previewDurationSeconds = 55.0f;
            p.reproductiveMatureAt = 0.44f; p.foliagePeakAt = 0.62f;
            add(p);
        }
        { // Sweet chestnut: fast vigorous growth, broad structural limbs.
            auto p = base("castanea-sativa", "Castanea sativa",
                          tree::TreeSpeciesId::Chestnut);
            p.heightCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 6.2f, 0.42f);
            p.diameterCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 5.4f, 0.48f);
            p.structureCurve = curve(BotanicalGrowthCurveType::Piecewise, 0, 1,
                                     1.0f, 0.28f, 1.55f, 0.85f);
            p.rootCurve = curve(BotanicalGrowthCurveType::Logistic, 0, 1, 5.6f, 0.38f);
            p.seasonalAmplitude = 0.28f; p.previewDurationSeconds = 55.0f;
            p.reproductiveMatureAt = 0.46f; p.branchEmergenceAt = 0.18f;
            add(p);
        }
        return v;
    }();
    return profiles;
}

const BotanicalGrowthProfile& fallbackProfile() {
    static const BotanicalGrowthProfile fallback = [] {
        BotanicalGrowthProfile p;
        p.speciesId = "generic";
        p.scientificName = "Generic tree";
        p.legacySpecies = tree::TreeSpeciesId::GenericBroadleaf;
        return p;
    }();
    return fallback;
}

} // namespace

std::span<const BotanicalGrowthProfile> BotanicalGrowthCatalog::profiles() {
    const auto& v = builtProfiles();
    return std::span<const BotanicalGrowthProfile>(v.data(), v.size());
}

const BotanicalGrowthProfile* BotanicalGrowthCatalog::find(
    std::string_view speciesId) {
    for (const BotanicalGrowthProfile& p : builtProfiles())
        if (p.speciesId == speciesId) return &p;
    return nullptr;
}

const BotanicalGrowthProfile& BotanicalGrowthCatalog::profileFor(
    std::string_view speciesId) {
    if (const BotanicalGrowthProfile* p = find(speciesId)) return *p;
    return fallbackProfile();
}

bool BotanicalGrowthCatalog::validateAll(std::string* error) {
    for (const BotanicalGrowthProfile& p : builtProfiles())
        if (!p.validate(error)) return false;
    return true;
}
