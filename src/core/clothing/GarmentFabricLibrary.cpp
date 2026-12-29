#include "src/core/clothing/GarmentFabricLibrary.hpp"

namespace {

GarmentFabricProfile profile(const std::string& id, const std::string& name,
                             GarmentFabricFamily family,
                             GarmentFabricPattern pattern,
                             const glm::vec3& color, float roughness,
                             float metallic, float specular, float normal,
                             float bump, float ao, float variation,
                             float weaveScale, float orientationDeg,
                             float contrast, float roughnessVariation,
                             float detailScale, float wear, float fade,
                             float fuzz) {
    GarmentFabricProfile p;
    p.id = id;
    p.name = name;
    p.family = family;
    p.pattern = pattern;
    p.baseColor = color;
    p.roughness = roughness;
    p.metallic = metallic;
    p.specular = specular;
    p.normalStrength = normal;
    p.bumpStrength = bump;
    p.aoStrength = ao;
    p.surfaceVariation = variation;
    p.weaveScale = weaveScale;
    p.orientationDeg = orientationDeg;
    p.patternContrast = contrast;
    p.roughnessVariation = roughnessVariation;
    p.detailScale = detailScale;
    p.wearAmount = wear;
    p.fadeAmount = fade;
    p.fuzz = fuzz;
    p.sanitize();
    return p;
}

}  // namespace

GarmentFabricLibrary GarmentFabricLibrary::createBuiltin() {
    GarmentFabricLibrary library;
    // Cotton: everyday mid-weight plus explicit light T-shirt / heavy sweatshirt
    // presets; dielectric diffuse with soft sheen and fine plain weave.
    library.registerProfile(profile(
        "cotton", "Everyday Cotton", GarmentFabricFamily::Cotton,
        GarmentFabricPattern::PlainWeave, glm::vec3(0.76f, 0.76f, 0.72f),
        0.84f, 0.0f, 0.28f, 0.32f, 0.25f, 0.25f, 0.32f, 145.0f, 0.0f,
        0.36f, 0.25f, 1.0f, 0.08f, 0.08f, 0.20f));
    library.registerProfile(profile(
        "cotton.light", "Lightweight T-Shirt Cotton",
        GarmentFabricFamily::Cotton, GarmentFabricPattern::PlainWeave,
        glm::vec3(0.86f, 0.84f, 0.78f), 0.80f, 0.0f, 0.30f, 0.28f, 0.22f,
        0.22f, 0.28f, 185.0f, 0.0f, 0.32f, 0.22f, 1.0f, 0.04f, 0.04f, 0.12f));
    library.registerProfile(profile(
        "cotton.heavy", "Heavy Sweatshirt Cotton",
        GarmentFabricFamily::Cotton, GarmentFabricPattern::PlainWeave,
        glm::vec3(0.42f, 0.44f, 0.46f), 0.90f, 0.0f, 0.22f, 0.44f, 0.38f,
        0.32f, 0.38f, 90.0f, 0.0f, 0.42f, 0.32f, 1.1f, 0.10f, 0.06f, 0.45f));
    // Denim: diagonal twill, blue-indigo default, fading/abrasion support.
    library.registerProfile(profile(
        "denim", "Indigo Denim", GarmentFabricFamily::Denim,
        GarmentFabricPattern::TwillWeave, glm::vec3(0.10f, 0.18f, 0.32f),
        0.78f, 0.0f, 0.32f, 0.56f, 0.46f, 0.34f, 0.48f, 75.0f, 0.0f,
        0.56f, 0.38f, 1.0f, 0.28f, 0.38f, 0.18f));
    // Wool: diffuse, high roughness, fibre irregularity/fuzz.
    library.registerProfile(profile(
        "wool", "Wool Knit", GarmentFabricFamily::Wool,
        GarmentFabricPattern::FibreIrregularity, glm::vec3(0.42f, 0.16f, 0.14f),
        0.94f, 0.0f, 0.20f, 0.34f, 0.30f, 0.34f, 0.42f, 115.0f, 12.0f,
        0.38f, 0.34f, 1.0f, 0.08f, 0.05f, 0.68f));
    // Leather: grain, variable roughness, subtle wear/creases; finish by params.
    library.registerProfile(profile(
        "leather", "Leather", GarmentFabricFamily::Leather,
        GarmentFabricPattern::LeatherGrain, glm::vec3(0.14f, 0.09f, 0.06f),
        0.46f, 0.0f, 0.52f, 0.52f, 0.36f, 0.38f, 0.34f, 52.0f, 0.0f,
        0.46f, 0.32f, 1.0f, 0.34f, 0.14f, 0.02f));
    // Linen: matte, visible woven structure, irregular threads.
    library.registerProfile(profile(
        "linen", "Linen", GarmentFabricFamily::Linen,
        GarmentFabricPattern::PlainWeave, glm::vec3(0.72f, 0.67f, 0.56f),
        0.91f, 0.0f, 0.24f, 0.44f, 0.34f, 0.28f, 0.40f, 92.0f, 0.0f,
        0.46f, 0.36f, 1.0f, 0.06f, 0.08f, 0.32f));
    // Polyester / synthetic sportswear: controlled sheen, fine synthetic weave.
    library.registerProfile(profile(
        "polyester", "Polyester Sportswear", GarmentFabricFamily::Polyester,
        GarmentFabricPattern::SyntheticWeave, glm::vec3(0.12f, 0.32f, 0.52f),
        0.42f, 0.0f, 0.56f, 0.24f, 0.16f, 0.18f, 0.20f, 165.0f, 0.0f,
        0.24f, 0.14f, 1.0f, 0.04f, 0.04f, 0.06f));
    library.registerProfile(profile(
        "synthetic", "Synthetic Footwear Upper",
        GarmentFabricFamily::Polyester, GarmentFabricPattern::SyntheticWeave,
        glm::vec3(0.22f, 0.24f, 0.26f), 0.58f, 0.0f, 0.44f, 0.24f, 0.18f,
        0.20f, 0.22f, 190.0f, 0.0f, 0.22f, 0.16f, 1.0f, 0.06f, 0.04f, 0.10f));
    // Knitted fabric: stitch structure for sweaters, beanies, cuffs.
    library.registerProfile(profile(
        "knitted", "Knitted Fabric", GarmentFabricFamily::Knitted,
        GarmentFabricPattern::KnitStitch, glm::vec3(0.50f, 0.42f, 0.32f),
        0.92f, 0.0f, 0.22f, 0.52f, 0.44f, 0.32f, 0.38f, 38.0f, 0.0f,
        0.50f, 0.32f, 1.0f, 0.08f, 0.05f, 0.50f));
    library.registerProfile(profile(
        "ribknit", "Ribbed Knit", GarmentFabricFamily::Knitted,
        GarmentFabricPattern::RibKnit, glm::vec3(0.44f, 0.38f, 0.30f),
        0.90f, 0.0f, 0.24f, 0.48f, 0.40f, 0.30f, 0.34f, 44.0f, 0.0f,
        0.48f, 0.30f, 1.0f, 0.06f, 0.04f, 0.42f));
    // Rubber/footwear: dense grain, moderate specular, matte micro-roughness.
    library.registerProfile(profile(
        "rubber", "Rubber Sole", GarmentFabricFamily::Rubber,
        GarmentFabricPattern::LeatherGrain, glm::vec3(0.11f, 0.11f, 0.11f),
        0.74f, 0.0f, 0.34f, 0.36f, 0.30f, 0.26f, 0.24f, 36.0f, 0.0f,
        0.34f, 0.20f, 1.0f, 0.16f, 0.04f, 0.04f));
    return library;
}

bool GarmentFabricLibrary::registerProfile(const GarmentFabricProfile& profile,
                                           std::string* error) {
    GarmentFabricProfile sanitized = profile;
    sanitized.sanitize();
    if (!sanitized.validate(error)) return false;
    if (profiles_.find(sanitized.id) != profiles_.end()) {
        if (error) *error = "duplicate fabric profile id: " + sanitized.id;
        return false;
    }
    profiles_.emplace(sanitized.id, std::move(sanitized));
    return true;
}

const GarmentFabricProfile* GarmentFabricLibrary::find(
    const std::string& id) const {
    auto it = profiles_.find(id);
    if (it != profiles_.end()) return &it->second;
    if (id == "synthetic_sportswear" || id == "knit" || id == "cotton_light" ||
        id == "cotton_heavy") {
        const std::string alias = id == "knit" ? "knitted"
            : id == "cotton_light" ? "cotton.light"
            : id == "cotton_heavy" ? "cotton.heavy" : "synthetic";
        it = profiles_.find(alias);
        if (it != profiles_.end()) return &it->second;
    }
    return nullptr;
}

std::vector<const GarmentFabricProfile*> GarmentFabricLibrary::profiles() const {
    std::vector<const GarmentFabricProfile*> out;
    out.reserve(profiles_.size());
    for (const auto& [id, profile] : profiles_) {
        (void)id;
        out.push_back(&profile);
    }
    return out;
}

std::vector<std::string> GarmentFabricLibrary::ids() const {
    std::vector<std::string> out;
    out.reserve(profiles_.size());
    for (const auto& [id, profile] : profiles_) {
        (void)profile;
        out.push_back(id);
    }
    return out;
}
