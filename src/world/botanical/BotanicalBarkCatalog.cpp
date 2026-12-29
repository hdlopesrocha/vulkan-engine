#include "src/world/botanical/BotanicalBarkCatalog.hpp"

#include <vector>

namespace {

BotanicalBarkProfile corkProfile() {
    BotanicalBarkProfile p;
    p.speciesId = "quercus-suber";
    p.model = BotanicalBarkModel::CorkOak;
    p.materialBase = 30;
    p.youngColor = {0.36f, 0.34f, 0.30f};
    p.matureColor = {0.40f, 0.35f, 0.29f};
    p.fissureColor = {0.12f, 0.09f, 0.07f};
    p.exposedColor = {0.50f, 0.27f, 0.15f};
    p.mossColor = {0.16f, 0.26f, 0.09f};
    p.lichenColor = {0.55f, 0.58f, 0.48f};
    p.roughness = 0.96f;
    p.fissureDepth = 0.86f;
    p.fissureDensity = 3.2f;
    p.plateScale = 1.15f;
    p.plateIrregularity = 0.85f;
    p.corkThickness = 0.92f;
    p.corkRemovalRate = 0.65f;
    p.knotTendency = 0.22f;
    p.lenticelAmount = 0.35f;
    p.moistureDarkening = 0.32f;
    p.mossAffinity = 0.30f;
    p.lichenAffinity = 0.38f;
    p.youngToMatureAge = 0.36f;
    return p;
}

BotanicalBarkProfile holmProfile() {
    BotanicalBarkProfile p;
    p.speciesId = "quercus-ilex";
    p.model = BotanicalBarkModel::HolmOak;
    p.materialBase = 29;
    p.youngColor = {0.30f, 0.29f, 0.26f};
    p.matureColor = {0.25f, 0.24f, 0.22f};
    p.fissureColor = {0.08f, 0.07f, 0.06f};
    p.exposedColor = {0.38f, 0.24f, 0.15f};
    p.roughness = 0.91f;
    p.fissureDepth = 0.62f;
    p.fissureDensity = 6.0f;
    p.plateScale = 1.55f;
    p.plateIrregularity = 0.65f;
    p.corkThickness = 0.08f;
    p.moistureDarkening = 0.28f;
    p.mossAffinity = 0.22f;
    p.lichenAffinity = 0.36f;
    return p;
}

BotanicalBarkProfile oliveProfile() {
    BotanicalBarkProfile p;
    p.speciesId = "olea-europaea";
    p.model = BotanicalBarkModel::Olive;
    p.materialBase = 27;
    p.youngColor = {0.38f, 0.36f, 0.30f};
    p.matureColor = {0.34f, 0.31f, 0.25f};
    p.fissureColor = {0.09f, 0.07f, 0.055f};
    p.exposedColor = {0.48f, 0.32f, 0.18f};
    p.roughness = 0.89f;
    p.fissureDepth = 0.7f;
    p.fissureDensity = 3.8f;
    p.plateScale = 1.2f;
    p.plateIrregularity = 0.75f;
    p.ridgeVerticality = 0.35f;
    p.twist = 0.8f;
    p.knotTendency = 0.72f;
    p.lenticelAmount = 0.1f;
    p.mossAffinity = 0.15f;
    p.lichenAffinity = 0.40f;
    return p;
}

BotanicalBarkProfile maritimePineProfile() {
    BotanicalBarkProfile p;
    p.speciesId = "pinus-pinaster";
    p.model = BotanicalBarkModel::MaritimePine;
    p.materialBase = 31;
    p.youngColor = {0.38f, 0.31f, 0.24f};
    p.matureColor = {0.40f, 0.29f, 0.21f};
    p.fissureColor = {0.075f, 0.055f, 0.04f};
    p.exposedColor = {0.54f, 0.33f, 0.19f};
    p.roughness = 0.93f;
    p.fissureDepth = 0.78f;
    p.fissureDensity = 4.6f;
    p.plateScale = 1.25f;
    p.plateIrregularity = 0.55f;
    p.ridgeVerticality = 0.55f;
    p.knotTendency = 0.18f;
    p.mossAffinity = 0.20f;
    p.lichenAffinity = 0.28f;
    return p;
}

BotanicalBarkProfile stonePineProfile() {
    BotanicalBarkProfile p;
    p.speciesId = "pinus-pinea";
    p.model = BotanicalBarkModel::StonePine;
    p.materialBase = 33;
    p.youngColor = {0.36f, 0.30f, 0.23f};
    p.matureColor = {0.36f, 0.29f, 0.22f};
    p.fissureColor = {0.065f, 0.048f, 0.036f};
    p.exposedColor = {0.55f, 0.30f, 0.17f};
    p.roughness = 0.94f;
    p.fissureDepth = 0.8f;
    p.fissureDensity = 3.4f;
    p.plateScale = 1.05f;
    p.plateIrregularity = 0.65f;
    p.knotTendency = 0.2f;
    p.mossAffinity = 0.18f;
    p.lichenAffinity = 0.32f;
    p.youngToMatureAge = 0.42f;
    return p;
}

BotanicalBarkProfile strawberryProfile() {
    BotanicalBarkProfile p;
    p.speciesId = "arbutus-unedo";
    p.model = BotanicalBarkModel::StrawberryTree;
    p.materialBase = 28;
    p.youngColor = {0.38f, 0.33f, 0.28f};
    p.matureColor = {0.40f, 0.30f, 0.24f};
    p.fissureColor = {0.10f, 0.075f, 0.06f};
    p.exposedColor = {0.62f, 0.27f, 0.14f};
    p.roughness = 0.82f;
    p.fissureDepth = 0.35f;
    p.fissureDensity = 2.4f;
    p.plateScale = 1.4f;
    p.plateIrregularity = 0.8f;
    p.peelAmount = 0.82f;
    p.corkThickness = 0.0f;
    p.knotTendency = 0.25f;
    p.mossAffinity = 0.12f;
    p.lichenAffinity = 0.22f;
    return p;
}

BotanicalBarkProfile heatherProfile() {
    BotanicalBarkProfile p;
    p.speciesId = "erica-arborea";
    p.model = BotanicalBarkModel::Generic;
    p.materialBase = 26;
    p.youngColor = {0.33f, 0.28f, 0.22f};
    p.matureColor = {0.30f, 0.26f, 0.21f};
    p.fissureColor = {0.09f, 0.07f, 0.055f};
    p.roughness = 0.86f;
    p.fissureDepth = 0.45f;
    p.fissureDensity = 5.0f;
    p.plateScale = 1.1f;
    p.twist = 0.5f;
    p.knotTendency = 0.35f;
    return p;
}

BotanicalWoodProfile woodFor(std::string_view id) {
    BotanicalWoodProfile w;
    w.speciesId = std::string(id);
    if (id == "quercus-suber") {
        w.earlyColor = {0.50f, 0.34f, 0.19f};
        w.lateColor = {0.29f, 0.18f, 0.10f};
        w.exposedColor = {0.52f, 0.27f, 0.14f};
        w.ringSpacing = 12.0f;
        w.grainStrength = 0.64f;
        w.knotDensity = 0.22f;
        w.decayRate = 0.18f;
    } else if (id == "quercus-ilex") {
        w.earlyColor = {0.48f, 0.35f, 0.21f};
        w.lateColor = {0.25f, 0.17f, 0.10f};
        w.exposedColor = {0.40f, 0.25f, 0.15f};
        w.ringSpacing = 15.0f;
        w.ringContrast = 0.62f;
        w.grainStrength = 0.58f;
        w.knotDensity = 0.26f;
    } else if (id == "olea-europaea") {
        w.earlyColor = {0.56f, 0.42f, 0.24f};
        w.lateColor = {0.30f, 0.21f, 0.12f};
        w.exposedColor = {0.45f, 0.34f, 0.20f};
        w.ringSpacing = 20.0f;
        w.ringContrast = 0.45f;
        w.grainStrength = 0.8f;
        w.knotDensity = 0.55f;
        w.scarDensity = 0.32f;
    } else if (id == "pinus-pinaster") {
        w.earlyColor = {0.62f, 0.45f, 0.25f};
        w.lateColor = {0.36f, 0.22f, 0.11f};
        w.exposedColor = {0.58f, 0.35f, 0.18f};
        w.ringSpacing = 9.0f;
        w.ringContrast = 0.68f;
        w.grainStrength = 0.48f;
        w.poreDensity = 0.4f;
        w.knotDensity = 0.30f;
    } else if (id == "pinus-pinea") {
        w.earlyColor = {0.60f, 0.44f, 0.27f};
        w.lateColor = {0.34f, 0.21f, 0.12f};
        w.exposedColor = {0.56f, 0.33f, 0.18f};
        w.ringSpacing = 8.0f;
        w.ringContrast = 0.64f;
        w.grainStrength = 0.46f;
        w.knotDensity = 0.28f;
    } else if (id == "arbutus-unedo") {
        w.earlyColor = {0.57f, 0.34f, 0.18f};
        w.lateColor = {0.30f, 0.17f, 0.09f};
        w.exposedColor = {0.57f, 0.26f, 0.13f};
        w.ringSpacing = 17.0f;
        w.grainStrength = 0.72f;
        w.knotDensity = 0.35f;
        w.scarDensity = 0.25f;
    } else if (id == "erica-arborea") {
        w.earlyColor = {0.48f, 0.33f, 0.20f};
        w.lateColor = {0.27f, 0.18f, 0.10f};
        w.ringSpacing = 22.0f;
        w.ringContrast = 0.5f;
        w.grainStrength = 0.7f;
        w.knotDensity = 0.18f;
    }
    return w;
}

const std::vector<BotanicalBarkProfile>& barkProfiles() {
    static const std::vector<BotanicalBarkProfile> profiles = {
        corkProfile(), holmProfile(), oliveProfile(), maritimePineProfile(),
        stonePineProfile(), strawberryProfile(), heatherProfile()};
    return profiles;
}

const std::vector<BotanicalWoodProfile>& woodProfiles() {
    static const std::vector<BotanicalWoodProfile> profiles = {
        woodFor("quercus-suber"), woodFor("quercus-ilex"),
        woodFor("olea-europaea"), woodFor("pinus-pinaster"),
        woodFor("pinus-pinea"), woodFor("arbutus-unedo"),
        woodFor("erica-arborea")};
    return profiles;
}

const BotanicalBarkProfile& fallbackBark() {
    static const BotanicalBarkProfile fallback = [] {
        BotanicalBarkProfile p;
        p.speciesId = "generic";
        p.model = BotanicalBarkModel::Generic;
        p.materialBase = 30;
        return p;
    }();
    return fallback;
}

const BotanicalWoodProfile& fallbackWood() {
    static const BotanicalWoodProfile fallback = [] {
        BotanicalWoodProfile w;
        w.speciesId = "generic";
        return w;
    }();
    return fallback;
}

} // namespace

std::span<const BotanicalBarkProfile> BotanicalBarkCatalog::profiles() {
    const auto& p = barkProfiles();
    return std::span<const BotanicalBarkProfile>(p.data(), p.size());
}

const BotanicalBarkProfile* BotanicalBarkCatalog::find(
    std::string_view speciesId) {
    for (const BotanicalBarkProfile& profile : barkProfiles()) {
        if (profile.speciesId == speciesId) return &profile;
    }
    return nullptr;
}

const BotanicalBarkProfile& BotanicalBarkCatalog::profileFor(
    std::string_view speciesId) {
    if (const BotanicalBarkProfile* profile = find(speciesId)) return *profile;
    return fallbackBark();
}

const BotanicalWoodProfile* BotanicalBarkCatalog::wood(std::string_view speciesId) {
    for (const BotanicalWoodProfile& profile : woodProfiles()) {
        if (profile.speciesId == speciesId) return &profile;
    }
    return nullptr;
}

const BotanicalWoodProfile& BotanicalBarkCatalog::woodFor(
    std::string_view speciesId) {
    if (const BotanicalWoodProfile* profile = wood(speciesId)) return *profile;
    return fallbackWood();
}

bool BotanicalBarkCatalog::validateAll(std::string* error) {
    for (const BotanicalBarkProfile& profile : barkProfiles()) {
        if (!profile.validate(error)) return false;
    }
    for (const BotanicalWoodProfile& profile : woodProfiles()) {
        if (!profile.validate(error)) return false;
    }
    return true;
}
