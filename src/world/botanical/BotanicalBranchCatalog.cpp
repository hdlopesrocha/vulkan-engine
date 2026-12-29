#include "src/world/botanical/BotanicalBranchCatalog.hpp"

#include <array>
#include <vector>

namespace {

using L = BotanicalBranchLevel;

BotanicalBranchProfile base(const char* id, const char* scientific,
                            tree::TreeSpeciesId legacy,
                            BotanicalBranchModel model) {
    BotanicalBranchProfile p;
    p.speciesId = id;
    p.scientificName = scientific;
    p.legacySpecies = legacy;
    p.model = model;
    // Defaults; every species overrides its biological signature below.
    p.levels[static_cast<std::size_t>(L::Trunk)] = {
        0.0f, 0.0f, 1.0f, 0.06f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.2f, 1,
        0.0f};
    p.levels[static_cast<std::size_t>(L::Primary)] = {
        0.60f, 0.50f, 0.80f, 0.16f, 48.0f, 14.0f, 40.0f, 0.08f, 0.42f, 0.94f,
        0.28f, 5, 0.12f};
    p.levels[static_cast<std::size_t>(L::Secondary)] = {
        0.34f, 0.48f, 0.82f, 0.18f, 46.0f, 15.0f, 70.0f, 0.06f, 0.25f, 0.88f,
        0.30f, 3, 0.34f};
    p.levels[static_cast<std::size_t>(L::Tertiary)] = {
        0.19f, 0.46f, 0.84f, 0.18f, 44.0f, 16.0f, 75.0f, 0.05f, 0.22f, 0.90f,
        0.22f, 2, 0.54f};
    p.levels[static_cast<std::size_t>(L::Fine)] = {
        0.10f, 0.44f, 0.86f, 0.16f, 40.0f, 18.0f, 80.0f, 0.05f, 0.20f, 0.92f,
        0.16f, 2, 0.72f};
    return p;
}

const std::vector<BotanicalBranchProfile>& builtProfiles() {
    static const std::vector<BotanicalBranchProfile> profiles = [] {
        std::vector<BotanicalBranchProfile> v;
        auto add = [&](BotanicalBranchProfile p) { v.push_back(std::move(p)); };

        { // Quercus suber: broad irregular crown, strong primary limbs.
            auto p = base("quercus-suber", "Quercus suber",
                          tree::TreeSpeciesId::CorkOak,
                          BotanicalBranchModel::CorkOakBroadIrregular);
            p.trunkHeight = 1.15f; p.trunkRadius = 0.075f; p.trunkLean = 0.05f;
            p.crownRadius = 1.05f; p.crownHeight = 0.72f; p.crownAsymmetry = 0.14f;
            p.apicalDominance = 0.20f; p.suppression = 0.32f;
            p.lightResponse = 0.62f; p.twist = 0.18f; p.knots = 0.22f;
            p.levels[static_cast<std::size_t>(L::Primary)] = {
                0.78f, 0.55f, 0.78f, 0.22f, 58.0f, 19.0f, 44.0f, 0.08f, 0.48f,
                0.95f, 0.22f, 6, 0.10f};
            p.levels[static_cast<std::size_t>(L::Secondary)] = {
                0.40f, 0.50f, 0.80f, 0.24f, 52.0f, 20.0f, 80.0f, 0.10f, 0.22f,
                0.90f, 0.24f, 4, 0.28f};
            p.levels[static_cast<std::size_t>(L::Tertiary)] = {
                0.22f, 0.47f, 0.82f, 0.21f, 46.0f, 18.0f, 82.0f, 0.08f, 0.18f,
                0.92f, 0.18f, 3, 0.50f};
            add(p);
        }
        { // Quercus ilex: dense compact crown, irregular dense shoots.
            auto p = base("quercus-ilex", "Quercus ilex",
                          tree::TreeSpeciesId::HolmOak,
                          BotanicalBranchModel::HolmOakDenseCompact);
            p.trunkHeight = 0.90f; p.trunkRadius = 0.062f; p.trunkLean = 0.03f;
            p.crownRadius = 0.86f; p.crownHeight = 0.74f; p.crownAsymmetry = 0.08f;
            p.apicalDominance = 0.28f; p.suppression = 0.40f;
            p.lightResponse = 0.58f; p.twist = 0.12f; p.knots = 0.16f;
            p.levels[static_cast<std::size_t>(L::Primary)] = {
                0.58f, 0.52f, 0.80f, 0.18f, 50.0f, 16.0f, 42.0f, 0.05f, 0.38f,
                0.92f, 0.28f, 7, 0.08f};
            p.levels[static_cast<std::size_t>(L::Secondary)] = {
                0.33f, 0.50f, 0.82f, 0.20f, 48.0f, 17.0f, 78.0f, 0.06f, 0.18f,
                0.90f, 0.28f, 5, 0.22f};
            p.levels[static_cast<std::size_t>(L::Tertiary)] = {
                0.19f, 0.48f, 0.84f, 0.18f, 46.0f, 18.0f, 80.0f, 0.05f, 0.16f,
                0.92f, 0.22f, 3, 0.42f};
            add(p);
        }
        { // Olea europaea: twisted individually irregular limbs.
            auto p = base("olea-europaea", "Olea europaea",
                          tree::TreeSpeciesId::Olive,
                          BotanicalBranchModel::OliveTwistedIndividual);
            p.trunkHeight = 0.78f; p.trunkRadius = 0.065f; p.trunkLean = 0.16f;
            p.crownRadius = 0.92f; p.crownHeight = 0.62f; p.crownAsymmetry = 0.22f;
            p.apicalDominance = 0.10f; p.suppression = 0.26f;
            p.twist = 0.85f; p.knots = 0.65f;
            p.levels[static_cast<std::size_t>(L::Primary)] = {
                0.62f, 0.58f, 0.72f, 0.42f, 62.0f, 28.0f, 75.0f, 0.12f, 0.25f,
                0.88f, 0.18f, 4, 0.16f};
            p.levels[static_cast<std::size_t>(L::Secondary)] = {
                0.30f, 0.48f, 0.78f, 0.36f, 55.0f, 24.0f, 100.0f, 0.14f, 0.20f,
                0.90f, 0.16f, 3, 0.42f};
            add(p);
        }
        { // Pinus pinea: umbrella crown, tall clear trunk, flat wide limbs.
            auto p = base("pinus-pinea", "Pinus pinea",
                          tree::TreeSpeciesId::StonePine,
                          BotanicalBranchModel::StonePineUmbrella);
            p.trunkHeight = 1.48f; p.trunkRadius = 0.065f; p.trunkLean = 0.04f;
            p.crownRadius = 1.15f; p.crownHeight = 0.42f; p.crownAsymmetry = 0.10f;
            p.apicalDominance = 0.55f; p.suppression = 0.24f;
            p.lightResponse = 0.70f; p.plagiotropic = true;
            p.levels[static_cast<std::size_t>(L::Primary)] = {
                0.90f, 0.48f, 0.76f, 0.14f, 70.0f, 14.0f, 35.0f, 0.02f, 0.72f,
                0.98f, 0.08f, 5, 0.22f};
            p.levels[static_cast<std::size_t>(L::Secondary)] = {
                0.42f, 0.44f, 0.80f, 0.16f, 58.0f, 15.0f, 75.0f, 0.02f, 0.26f,
                0.92f, 0.10f, 4, 0.46f};
            p.levels[static_cast<std::size_t>(L::Tertiary)] = {
                0.20f, 0.44f, 0.84f, 0.14f, 46.0f, 16.0f, 80.0f, 0.02f, 0.20f,
                0.90f, 0.08f, 2, 0.62f};
            add(p);
        }
        { // Pinus pinaster: whorled apical growth, age-expanding crown.
            auto p = base("pinus-pinaster", "Pinus pinaster",
                          tree::TreeSpeciesId::MaritimePine,
                          BotanicalBranchModel::MaritimePineWhorledApical);
            p.trunkHeight = 1.32f; p.trunkRadius = 0.055f; p.trunkLean = 0.03f;
            p.crownRadius = 0.74f; p.crownHeight = 0.95f; p.crownAsymmetry = 0.06f;
            p.apicalDominance = 0.75f; p.whorled = true; p.whorlSize = 5;
            p.whorlSpacing = 0.14f; p.suppression = 0.48f;
            p.levels[static_cast<std::size_t>(L::Primary)] = {
                0.62f, 0.44f, 0.78f, 0.12f, 52.0f, 10.0f, 18.0f, 0.0f, 0.24f,
                0.94f, 0.38f, 5, 0.18f};
            p.levels[static_cast<std::size_t>(L::Secondary)] = {
                0.32f, 0.44f, 0.82f, 0.14f, 44.0f, 12.0f, 65.0f, 0.0f, 0.20f,
                0.90f, 0.26f, 3, 0.42f};
            p.levels[static_cast<std::size_t>(L::Fine)] = {
                0.12f, 0.42f, 0.86f, 0.12f, 34.0f, 12.0f, 70.0f, 0.0f, 0.20f,
                0.92f, 0.18f, 2, 0.76f};
            add(p);
        }
        { // Betula pendula: slender branches, fine drooping branchlets.
            auto p = base("betula-pendula", "Betula pendula",
                          tree::TreeSpeciesId::Birch,
                          BotanicalBranchModel::SilverBirchDroopingFine);
            p.trunkHeight = 1.42f; p.trunkRadius = 0.035f; p.trunkLean = 0.05f;
            p.crownRadius = 0.62f; p.crownHeight = 0.90f; p.crownAsymmetry = 0.06f;
            p.apicalDominance = 0.50f; p.suppression = 0.20f;
            p.droopResponse = 0.85f; p.lightResponse = 0.80f;
            p.levels[static_cast<std::size_t>(L::Primary)] = {
                0.48f, 0.40f, 0.76f, 0.22f, 44.0f, 16.0f, 55.0f, 0.28f, 0.32f,
                0.95f, 0.42f, 5, 0.12f};
            p.levels[static_cast<std::size_t>(L::Secondary)] = {
                0.26f, 0.40f, 0.78f, 0.26f, 40.0f, 18.0f, 85.0f, 0.72f, 0.18f,
                0.92f, 0.10f, 4, 0.30f};
            p.levels[static_cast<std::size_t>(L::Tertiary)] = {
                0.15f, 0.38f, 0.82f, 0.24f, 36.0f, 18.0f, 95.0f, 0.85f, 0.16f,
                0.94f, 0.04f, 3, 0.48f};
            p.levels[static_cast<std::size_t>(L::Fine)] = {
                0.08f, 0.36f, 0.84f, 0.22f, 32.0f, 18.0f, 100.0f, 0.90f, 0.15f,
                0.95f, 0.02f, 3, 0.64f};
            add(p);
        }
        { // Salix alba: flexible elongated weeping branches.
            auto p = base("salix-alba", "Salix alba",
                          tree::TreeSpeciesId::Willow,
                          BotanicalBranchModel::WhiteWillowWeeping);
            p.trunkHeight = 1.05f; p.trunkRadius = 0.060f; p.trunkLean = 0.10f;
            p.crownRadius = 0.95f; p.crownHeight = 0.86f; p.crownAsymmetry = 0.12f;
            p.apicalDominance = 0.22f; p.suppression = 0.24f;
            p.droopResponse = 1.0f; p.lightResponse = 0.70f; p.waterResponse = 0.65f;
            p.levels[static_cast<std::size_t>(L::Primary)] = {
                0.66f, 0.44f, 0.74f, 0.30f, 52.0f, 18.0f, 55.0f, 0.42f, 0.44f,
                0.96f, 0.30f, 5, 0.10f};
            p.levels[static_cast<std::size_t>(L::Secondary)] = {
                0.44f, 0.40f, 0.78f, 0.30f, 38.0f, 18.0f, 85.0f, 0.88f, 0.18f,
                0.95f, 0.06f, 4, 0.22f};
            p.levels[static_cast<std::size_t>(L::Tertiary)] = {
                0.26f, 0.38f, 0.82f, 0.26f, 32.0f, 18.0f, 95.0f, 0.96f, 0.16f,
                0.96f, 0.03f, 3, 0.42f};
            p.levels[static_cast<std::size_t>(L::Fine)] = {
                0.14f, 0.36f, 0.84f, 0.22f, 28.0f, 18.0f, 100.0f, 1.0f, 0.15f,
                0.97f, 0.02f, 3, 0.60f};
            add(p);
        }
        { // Castanea sativa: strong structural limbs, broad crown, age complexity.
            auto p = base("castanea-sativa", "Castanea sativa",
                          tree::TreeSpeciesId::Chestnut,
                          BotanicalBranchModel::SweetChestnutStrongBroad);
            p.trunkHeight = 1.25f; p.trunkRadius = 0.080f; p.trunkLean = 0.04f;
            p.crownRadius = 1.12f; p.crownHeight = 0.82f; p.crownAsymmetry = 0.10f;
            p.apicalDominance = 0.38f; p.suppression = 0.34f;
            p.lightResponse = 0.55f; p.twist = 0.22f; p.knots = 0.28f;
            p.levels[static_cast<std::size_t>(L::Primary)] = {
                0.86f, 0.58f, 0.76f, 0.18f, 56.0f, 17.0f, 42.0f, 0.06f, 0.46f,
                0.95f, 0.24f, 6, 0.10f};
            p.levels[static_cast<std::size_t>(L::Secondary)] = {
                0.46f, 0.50f, 0.80f, 0.20f, 50.0f, 18.0f, 80.0f, 0.08f, 0.22f,
                0.90f, 0.24f, 4, 0.26f};
            p.levels[static_cast<std::size_t>(L::Tertiary)] = {
                0.25f, 0.46f, 0.82f, 0.18f, 44.0f, 18.0f, 82.0f, 0.06f, 0.18f,
                0.92f, 0.18f, 3, 0.48f};
            p.levels[static_cast<std::size_t>(L::Fine)] = {
                0.13f, 0.44f, 0.84f, 0.16f, 38.0f, 16.0f, 82.0f, 0.04f, 0.18f,
                0.92f, 0.14f, 2, 0.68f};
            add(p);
        }
        return v;
    }();
    return profiles;
}

const BotanicalBranchProfile& fallbackProfile() {
    static const BotanicalBranchProfile fallback = [] {
        BotanicalBranchProfile p;
        p.speciesId = "generic";
        p.scientificName = "Generic broadleaf";
        return p;
    }();
    return fallback;
}

} // namespace

std::span<const BotanicalBranchProfile> BotanicalBranchCatalog::profiles() {
    const auto& v = builtProfiles();
    return std::span<const BotanicalBranchProfile>(v.data(), v.size());
}

const BotanicalBranchProfile* BotanicalBranchCatalog::find(
    std::string_view speciesId) {
    for (const BotanicalBranchProfile& p : builtProfiles())
        if (p.speciesId == speciesId) return &p;
    return nullptr;
}

const BotanicalBranchProfile& BotanicalBranchCatalog::profileFor(
    std::string_view speciesId) {
    if (const BotanicalBranchProfile* p = find(speciesId)) return *p;
    return fallbackProfile();
}

bool BotanicalBranchCatalog::validateAll(std::string* error) {
    for (const BotanicalBranchProfile& p : builtProfiles())
        if (!p.validate(error)) return false;
    return true;
}
