#include "src/world/botanical/BotanicalWindCatalog.hpp"

#include <vector>

namespace {
using tree::TreeSpeciesId;
const std::vector<BotanicalWindProfile>& builtProfiles() {
    static const std::vector<BotanicalWindProfile> profiles = [] {
        std::vector<BotanicalWindProfile> v;
        auto add = [&](const char* id, const char* sci, TreeSpeciesId legacy,
                       float trunk, float primary, float secondary,
                       float twig, float damping, float flex, float leafFlex,
                       float needleStiff, float flutterFreq, float flutterAmp,
                       float clusterFlex, float drag, float shelter,
                       float mass, float leafMass) {
            BotanicalWindProfile p;
            p.speciesId = id; p.scientificName = sci; p.legacySpecies = legacy;
            p.trunkStiffness = trunk; p.primaryStiffness = primary;
            p.secondaryStiffness = secondary; p.twigStiffness = twig;
            p.branchDamping = damping; p.branchFlexibility = flex;
            p.leafFlexibility = leafFlex; p.needleStiffness = needleStiff;
            p.flutterFrequency = flutterFreq; p.flutterAmplitude = flutterAmp;
            p.clusterFlexibility = clusterFlex; p.dragCoefficient = drag;
            p.crownShelter = shelter; p.massProxy = mass; p.leafMass = leafMass;
            v.push_back(std::move(p));
        };
        // Cork oak: strong structural trunk, restrained limbs, dense crown.
        add("quercus-suber", "Quercus suber", TreeSpeciesId::CorkOak,
            0.90f, 0.72f, 0.50f, 0.30f, 0.58f, 0.34f, 0.50f, 0.0f,
            2.8f, 0.20f, 0.42f, 0.42f, 0.30f, 0.72f, 0.62f);
        // Holm oak: compact dense crown, stiff branches, local leaf motion.
        add("quercus-ilex", "Quercus ilex", TreeSpeciesId::HolmOak,
            0.88f, 0.76f, 0.58f, 0.38f, 0.62f, 0.28f, 0.44f, 0.0f,
            3.2f, 0.17f, 0.36f, 0.38f, 0.36f, 0.68f, 0.58f);
        // Olive: old limbs stiff, irregular young growth flexible.
        add("olea-europaea", "Olea europaea", TreeSpeciesId::Olive,
            0.78f, 0.58f, 0.38f, 0.22f, 0.44f, 0.52f, 0.62f, 0.0f,
            3.6f, 0.28f, 0.55f, 0.50f, 0.22f, 0.50f, 0.42f);
        // Maritime pine: flexible upper branches, needle flutter, apical.
        add("pinus-pinaster", "Pinus pinaster", TreeSpeciesId::MaritimePine,
            0.70f, 0.44f, 0.28f, 0.16f, 0.30f, 0.68f, 0.48f, 0.55f,
            2.5f, 0.24f, 0.42f, 0.36f, 0.18f, 0.44f, 0.34f);
        // Stone pine: rigid umbrella trunk, flexible outer branches.
        add("pinus-pinea", "Pinus pinea", TreeSpeciesId::StonePine,
            0.84f, 0.56f, 0.32f, 0.18f, 0.34f, 0.58f, 0.40f, 0.60f,
            2.2f, 0.21f, 0.48f, 0.40f, 0.26f, 0.52f, 0.38f);
        // White willow: very flexible long weeping branches/leaves.
        add("salix-alba", "Salix alba", TreeSpeciesId::Willow,
            0.52f, 0.28f, 0.16f, 0.09f, 0.16f, 0.92f, 0.88f, 0.0f,
            4.2f, 0.42f, 0.80f, 0.62f, 0.12f, 0.28f, 0.56f);
        // Silver birch: slender fine branch oscillation, delicate leaves.
        add("betula-pendula", "Betula pendula", TreeSpeciesId::Birch,
            0.46f, 0.24f, 0.14f, 0.07f, 0.14f, 0.95f, 0.92f, 0.0f,
            4.8f, 0.45f, 0.86f, 0.58f, 0.10f, 0.24f, 0.62f);
        return v;
    }();
    return profiles;
}
const BotanicalWindProfile& fallback() {
    static const BotanicalWindProfile p = [] {
        BotanicalWindProfile out;
        out.speciesId = "generic";
        out.scientificName = "Generic broadleaf";
        return out;
    }();
    return p;
}
} // namespace

std::span<const BotanicalWindProfile> BotanicalWindCatalog::profiles() {
    const auto& v = builtProfiles();
    return std::span<const BotanicalWindProfile>(v.data(), v.size());
}
const BotanicalWindProfile* BotanicalWindCatalog::find(std::string_view id) {
    for (const BotanicalWindProfile& p : builtProfiles())
        if (p.speciesId == id) return &p;
    return nullptr;
}
const BotanicalWindProfile& BotanicalWindCatalog::profileFor(
    std::string_view id) {
    if (const BotanicalWindProfile* p = find(id)) return *p;
    return fallback();
}
bool BotanicalWindCatalog::validateAll(std::string* error) {
    for (const BotanicalWindProfile& p : builtProfiles())
        if (!p.validate(error)) return false;
    return true;
}
