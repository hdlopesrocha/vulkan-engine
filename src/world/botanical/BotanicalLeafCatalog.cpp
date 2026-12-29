#include "src/world/botanical/BotanicalLeafCatalog.hpp"

#include <vector>

#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

namespace {

BotanicalLeafProfile base(const char* id, const char* scientific,
                          const char* common, tree::TreeSpeciesId legacy) {
    BotanicalLeafProfile p;
    p.id = id;
    p.scientificName = scientific;
    p.commonName = common;
    p.legacySpecies = legacy;
    const tree::TreeSpeciesProfile& tree =
        tree::TreeSpeciesRegistry::profile(legacy);
    p.upperColor = tree.foliage.primaryColor;
    p.lowerColor = glm::clamp(tree.foliage.secondaryColor * 0.95f,
                             glm::vec3(0.0f), glm::vec3(1.0f));
    p.youngColor = tree.foliage.youngColor;
    p.autumnColor = tree.foliage.autumnColor;
    p.senescenceColor = tree.foliage.oldColor;
    p.veinColor = glm::clamp(glm::mix(p.upperColor, p.lowerColor, 0.4f) *
                                 glm::vec3(1.18f, 1.16f, 0.92f),
                             glm::vec3(0.0f), glm::vec3(1.0f));
    p.evergreen = tree.botanical.evergreen;
    p.winterRetention = p.evergreen
                            ? glm::clamp(tree.foliage.winterDensityScale,
                                         0.35f, 0.95f)
                            : 0.0f;
    p.curvature = tree.foliage.leafCurvature;
    p.midribDepth = tree.foliage.midribDepth;
    p.veinVisibility = glm::clamp(tree.foliage.veinDensity, 0.0f, 1.0f);
    p.tipPointedness = tree.foliage.tipPointedness;
    p.droop = tree.foliage.droop;
    p.leafAngleDeg = glm::clamp(tree.foliage.leafAttachAngleDeg, 10.0f, 85.0f);
    p.marginDepth = glm::clamp(tree.foliage.marginSerration, 0.0f, 1.0f);
    p.clusterDensity = glm::clamp(tree.foliage.density, 0.15f, 1.0f);
    p.clusterRadius = glm::clamp(tree.foliage.clusterRadius, 0.02f, 0.5f);
    p.leavesPerCluster = glm::clamp(tree.foliage.maxClusters / 6, 6, 48);
    p.secondaryVeinCount = std::max(3, static_cast<int>(
        std::lround(4.0f + p.veinVisibility * 8.0f)));
    p.surfaceRoughness = glm::clamp(0.28f + tree.foliage.bumpAmplitude * 0.35f,
                                    0.05f, 0.95f);
    p.waxiness = p.evergreen ? 0.42f : 0.22f;
    p.translucency = p.evergreen ? 0.16f : 0.36f;
    p.thickness = p.evergreen ? 0.46f : 0.24f;
    p.budStart = p.evergreen ? 0.04f : 0.10f;
    p.emergenceStart = p.evergreen ? 0.10f : 0.17f;
    p.fullStart = p.evergreen ? 0.22f : 0.28f;
    p.senescenceStart = p.evergreen ? 0.74f : 0.70f;
    p.dropStart = p.evergreen ? 0.88f : 0.82f;
    p.dropEnd = p.evergreen ? 0.98f : 0.96f;
    return p;
}

const std::vector<BotanicalLeafProfile>& builtProfiles() {
    static const std::vector<BotanicalLeafProfile> profiles = [] {
        std::vector<BotanicalLeafProfile> v;
        auto add = [&](BotanicalLeafProfile p) { v.push_back(std::move(p)); };

        { // Quercus suber: evergreen leathery oval-to-oblong, pale underside.
            auto p = base("quercus-suber", "Quercus suber", "Cork Oak",
                          tree::TreeSpeciesId::CorkOak);
            p.shape = BotanicalLeafShape::Elliptic;
            p.margin = BotanicalLeafMargin::Dentate;
            p.shapePower = 0.82f;
            p.shapeVariation = 0.26f;
            p.length = 0.070f; p.width = 0.034f;
            p.marginDepth = 0.38f; p.marginFrequency = 9.0f;
            p.tipPointedness = 0.30f;
            p.petioleLength = 0.014f;
            p.upperColor = {0.12f, 0.26f, 0.07f};
            p.lowerColor = {0.46f, 0.50f, 0.36f};
            p.thickness = 0.58f; p.waxiness = 0.55f;
            p.hairiness = 0.32f; p.translucency = 0.12f;
            p.secondaryVeinCount = 7; p.veinVisibility = 0.24f;
            p.curvature = 0.14f;
            add(p);
        }
        { // Quercus ilex: evergreen leathery elliptic, small spiny/flat margin.
            auto p = base("quercus-ilex", "Quercus ilex", "Holm Oak",
                          tree::TreeSpeciesId::HolmOak);
            p.shape = BotanicalLeafShape::Elliptic;
            p.margin = BotanicalLeafMargin::Serrate;
            p.shapePower = 1.05f;
            p.shapeVariation = 0.22f;
            p.length = 0.056f; p.width = 0.030f;
            p.marginDepth = 0.24f; p.marginFrequency = 8.0f;
            p.tipPointedness = 0.34f;
            p.petioleLength = 0.010f;
            p.upperColor = {0.09f, 0.24f, 0.07f};
            p.lowerColor = {0.40f, 0.48f, 0.34f};
            p.thickness = 0.56f; p.waxiness = 0.48f;
            p.hairiness = 0.20f; p.translucency = 0.11f;
            p.secondaryVeinCount = 6; p.veinVisibility = 0.22f;
            add(p);
        }
        { // Olea europaea: narrow lanceolate, rolled margin, silvery underside.
            auto p = base("olea-europaea", "Olea europaea", "Olive",
                          tree::TreeSpeciesId::Olive);
            p.shape = BotanicalLeafShape::Lanceolate;
            p.margin = BotanicalLeafMargin::Rolled;
            p.shapePower = 1.05f;
            p.length = 0.064f; p.width = 0.015f;
            p.marginDepth = 0.36f; p.tipPointedness = 0.72f;
            p.petioleLength = 0.010f;
            p.upperColor = {0.20f, 0.30f, 0.14f};
            p.lowerColor = {0.54f, 0.58f, 0.46f};
            p.thickness = 0.52f; p.waxiness = 0.60f;
            p.hairiness = 0.58f; p.translucency = 0.14f;
            p.secondaryVeinCount = 5; p.veinVisibility = 0.16f;
            p.curvature = 0.20f;
            add(p);
        }
        { // Arbutus unedo: evergreen elliptic with serrated margin.
            auto p = base("arbutus-unedo", "Arbutus unedo", "Strawberry Tree",
                          tree::TreeSpeciesId::StrawberryTree);
            p.shape = BotanicalLeafShape::Elliptic;
            p.margin = BotanicalLeafMargin::Serrate;
            p.shapePower = 0.95f;
            p.length = 0.062f; p.width = 0.025f;
            p.marginDepth = 0.42f; p.marginFrequency = 10.0f;
            p.tipPointedness = 0.40f;
            p.petioleLength = 0.012f;
            p.upperColor = {0.10f, 0.28f, 0.07f};
            p.lowerColor = {0.31f, 0.46f, 0.22f};
            p.thickness = 0.48f; p.waxiness = 0.52f;
            p.translucency = 0.15f;
            p.secondaryVeinCount = 6; p.veinVisibility = 0.30f;
            p.curvature = 0.12f;
            add(p);
        }
        { // Castanea sativa: elongated leaves, prominent parallel lateral veins.
            auto p = base("castanea-sativa", "Castanea sativa", "Sweet Chestnut",
                          tree::TreeSpeciesId::Chestnut);
            p.shape = BotanicalLeafShape::Lanceolate;
            p.margin = BotanicalLeafMargin::Serrate;
            p.shapePower = 0.90f;
            p.length = 0.11f; p.width = 0.036f;
            p.marginDepth = 0.52f; p.marginFrequency = 15.0f;
            p.tipPointedness = 0.68f;
            p.petioleLength = 0.014f;
            p.secondaryVeinCount = 14; p.veinVisibility = 0.62f;
            p.veinAngleDeg = 44.0f; p.midribWidth = 0.16f;
            p.curvature = 0.16f;
            add(p);
        }
        { // Betula pendula: triangular-to-rhombic, serrated/acute tip.
            auto p = base("betula-pendula", "Betula pendula", "Silver Birch",
                          tree::TreeSpeciesId::Birch);
            p.shape = BotanicalLeafShape::Triangular;
            p.margin = BotanicalLeafMargin::Serrate;
            p.shapePower = 0.95f;
            p.length = 0.050f; p.width = 0.036f;
            p.marginDepth = 0.46f; p.marginFrequency = 13.0f;
            p.tipPointedness = 0.80f;
            p.petioleLength = 0.018f;
            p.curvature = 0.18f; p.droop = 0.32f;
            p.secondaryVeinCount = 7; p.veinVisibility = 0.42f;
            add(p);
        }
        { // Salix alba: narrow lanceolate, fine serrations, silky underside.
            auto p = base("salix-alba", "Salix alba", "White Willow",
                          tree::TreeSpeciesId::Willow);
            p.shape = BotanicalLeafShape::Lanceolate;
            p.margin = BotanicalLeafMargin::Serrate;
            p.shapePower = 1.15f;
            p.length = 0.090f; p.width = 0.018f;
            p.marginDepth = 0.26f; p.marginFrequency = 18.0f;
            p.tipPointedness = 0.84f;
            p.petioleLength = 0.011f;
            p.lowerColor = {0.56f, 0.58f, 0.48f};
            p.hairiness = 0.65f; p.translucency = 0.32f;
            p.secondaryVeinCount = 11; p.veinVisibility = 0.36f;
            p.curvature = 0.22f; p.droop = 0.45f;
            add(p);
        }
        { // Fagus sylvatica: elliptic, gently undulating entire margin.
            auto p = base("fagus-sylvatica", "Fagus sylvatica", "European Beech",
                          tree::TreeSpeciesId::Beech);
            p.shape = BotanicalLeafShape::Elliptic;
            p.margin = BotanicalLeafMargin::Undulate;
            p.shapePower = 1.0f;
            p.length = 0.070f; p.width = 0.040f;
            p.marginDepth = 0.24f; p.marginFrequency = 9.0f;
            p.tipPointedness = 0.52f;
            p.petioleLength = 0.012f;
            p.secondaryVeinCount = 9; p.veinVisibility = 0.48f;
            p.curvature = 0.13f;
            add(p);
        }
        { // Acer pseudoplatanus: palmate lobes with dentate margins.
            auto p = base("acer-pseudoplatanus", "Acer pseudoplatanus",
                          "European Sycamore", tree::TreeSpeciesId::Sycamore);
            p.shape = BotanicalLeafShape::Palmate;
            p.margin = BotanicalLeafMargin::Dentate;
            p.lobeCount = 5.0f; p.lobeDepth = 0.72f;
            p.shapePower = 0.85f;
            p.length = 0.085f; p.width = 0.075f;
            p.marginDepth = 0.34f; p.marginFrequency = 14.0f;
            p.petioleLength = 0.048f; p.petioleAngleDeg = 52.0f;
            p.secondaryVeinCount = 5; p.veinVisibility = 0.46f;
            p.curvature = 0.10f;
            add(p);
        }
        { // Tilia europaea: heart-shaped cordate, serrated.
            auto p = base("tilia-europaea", "Tilia europaea", "European Linden",
                          tree::TreeSpeciesId::Linden);
            p.shape = BotanicalLeafShape::Cordate;
            p.margin = BotanicalLeafMargin::Serrate;
            p.shapePower = 0.86f;
            p.length = 0.075f; p.width = 0.062f;
            p.marginDepth = 0.38f; p.marginFrequency = 12.0f;
            p.tipPointedness = 0.58f;
            p.petioleLength = 0.030f;
            p.secondaryVeinCount = 8; p.veinVisibility = 0.38f;
            add(p);
        }
        { // Populus nigra: triangular/deltoid, serrated.
            auto p = base("populus-nigra", "Populus nigra", "Black Poplar",
                          tree::TreeSpeciesId::Poplar);
            p.shape = BotanicalLeafShape::Triangular;
            p.margin = BotanicalLeafMargin::Serrate;
            p.shapePower = 0.88f;
            p.length = 0.078f; p.width = 0.064f;
            p.marginDepth = 0.44f; p.marginFrequency = 12.0f;
            p.tipPointedness = 0.70f;
            p.petioleLength = 0.032f; p.petioleAngleDeg = 48.0f;
            p.curvature = 0.18f; p.droop = 0.22f;
            p.secondaryVeinCount = 7; p.veinVisibility = 0.34f;
            add(p);
        }
        { // Pinus pinaster: long paired needles.
            auto p = base("pinus-pinaster", "Pinus pinaster", "Maritime Pine",
                          tree::TreeSpeciesId::MaritimePine);
            p.shape = BotanicalLeafShape::Needle;
            p.margin = BotanicalLeafMargin::Entire;
            p.phyllotaxis = BotanicalPhyllotaxis::Fascicle;
            p.needleBundleCount = 2;
            p.length = 0.15f; p.width = 0.0055f;
            p.shapePower = 0.55f;
            p.thickness = 0.34f; p.waxiness = 0.44f;
            p.translucency = 0.10f; p.hairiness = 0.0f;
            p.petioleLength = 0.006f; p.curvature = 0.30f;
            p.droop = 0.28f;
            p.clusterRadius = 0.085f; p.clusterDensity = 0.88f;
            p.leavesPerCluster = 24;
            p.secondaryVeinCount = 0; p.veinVisibility = 0.0f;
            p.midribWidth = 0.08f; p.midribDepth = 0.04f;
            add(p);
        }
        { // Pinus pinea: stiffer, slightly shorter paired needles, crown tufts.
            auto p = base("pinus-pinea", "Pinus pinea", "Stone Pine",
                          tree::TreeSpeciesId::StonePine);
            p.shape = BotanicalLeafShape::Needle;
            p.margin = BotanicalLeafMargin::Entire;
            p.phyllotaxis = BotanicalPhyllotaxis::Fascicle;
            p.needleBundleCount = 2;
            p.length = 0.17f; p.width = 0.0052f;
            p.shapePower = 0.62f;
            p.thickness = 0.40f; p.waxiness = 0.50f;
            p.translucency = 0.08f;
            p.petioleLength = 0.006f; p.curvature = 0.24f;
            p.droop = 0.16f;
            p.clusterRadius = 0.080f; p.clusterDensity = 0.82f;
            p.leavesPerCluster = 22;
            p.secondaryVeinCount = 0; p.veinVisibility = 0.0f;
            p.midribWidth = 0.08f; p.midribDepth = 0.04f;
            add(p);
        }
        { // Cupressus sempervirens: scale-like foliage, not broad leaves.
            auto p = base("cupressus-sempervirens", "Cupressus sempervirens",
                          "Cypress", tree::TreeSpeciesId::Cypress);
            p.shape = BotanicalLeafShape::Scale;
            p.margin = BotanicalLeafMargin::Entire;
            p.phyllotaxis = BotanicalPhyllotaxis::ScaleImbricate;
            p.needleBundleCount = 4;
            p.length = 0.030f; p.width = 0.022f;
            p.shapePower = 0.80f;
            p.thickness = 0.50f; p.waxiness = 0.48f;
            p.translucency = 0.09f;
            p.clusterRadius = 0.055f; p.clusterDensity = 0.90f;
            p.leavesPerCluster = 32;
            p.secondaryVeinCount = 0; p.veinVisibility = 0.0f;
            p.midribDepth = 0.02f;
            add(p);
        }
        { // Juniperus cedrus: short needle-whorled foliage (3 per whorl).
            auto p = base("juniperus-cedrus", "Juniperus cedrus",
                          "Madeira Juniper", tree::TreeSpeciesId::MadeiraJuniper);
            p.shape = BotanicalLeafShape::Needle;
            p.margin = BotanicalLeafMargin::Entire;
            p.phyllotaxis = BotanicalPhyllotaxis::Whorled;
            p.needleBundleCount = 3;
            p.length = 0.042f; p.width = 0.0075f;
            p.shapePower = 0.66f;
            p.thickness = 0.44f; p.waxiness = 0.46f;
            p.translucency = 0.12f;
            p.petioleLength = 0.004f; p.curvature = 0.24f;
            p.droop = 0.20f;
            p.clusterRadius = 0.060f; p.clusterDensity = 0.88f;
            p.leavesPerCluster = 26;
            p.secondaryVeinCount = 0; p.veinVisibility = 0.0f;
            p.midribWidth = 0.10f; p.midribDepth = 0.05f;
            add(p);
        }
        return v;
    }();
    return profiles;
}

const BotanicalLeafProfile& fallbackLeaf() {
    static const BotanicalLeafProfile fallback = [] {
        BotanicalLeafProfile p;
        p.id = "generic";
        p.scientificName = "Generic leaf";
        p.commonName = "Generic leaf";
        return p;
    }();
    return fallback;
}

} // namespace

std::span<const BotanicalLeafProfile> BotanicalLeafCatalog::profiles() {
    const auto& v = builtProfiles();
    return std::span<const BotanicalLeafProfile>(v.data(), v.size());
}

const BotanicalLeafProfile* BotanicalLeafCatalog::find(std::string_view id) {
    for (const BotanicalLeafProfile& p : builtProfiles())
        if (p.id == id) return &p;
    return nullptr;
}

const BotanicalLeafProfile* BotanicalLeafCatalog::findByLegacySpecies(
    tree::TreeSpeciesId species) {
    for (const BotanicalLeafProfile& p : builtProfiles())
        if (p.legacySpecies == species) return &p;
    return nullptr;
}

const BotanicalLeafProfile& BotanicalLeafCatalog::profileFor(
    std::string_view id) {
    if (const BotanicalLeafProfile* p = find(id)) return *p;
    return fallbackLeaf();
}

const BotanicalLeafProfile& BotanicalLeafCatalog::profileForLegacy(
    tree::TreeSpeciesId species) {
    if (const BotanicalLeafProfile* p = findByLegacySpecies(species)) return *p;
    return fallbackLeaf();
}

bool BotanicalLeafCatalog::validateAll(std::string* error) {
    for (const BotanicalLeafProfile& p : builtProfiles()) {
        if (!p.validate(error)) return false;
    }
    return true;
}
