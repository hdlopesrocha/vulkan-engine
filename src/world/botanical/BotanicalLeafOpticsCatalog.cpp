#include "src/world/botanical/BotanicalLeafOpticsCatalog.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "src/world/botanical/BotanicalLeafCatalog.hpp"

namespace {

BotanicalLeafOptics fromLeaf(const BotanicalLeafProfile& leaf) {
    BotanicalLeafOptics o;
    o.speciesId = leaf.id;
    o.scientificName = leaf.scientificName;
    o.legacySpecies = leaf.legacySpecies;
    o.thickness = std::clamp(leaf.thickness, 0.05f, 1.0f);
    o.translucency = std::clamp(
        leaf.translucency * (1.0f - 0.35f * leaf.thickness), 0.02f, 0.85f);
    o.backlightStrength = std::clamp(o.translucency * 0.75f, 0.02f, 0.6f);
    o.diffuseTransmission = std::clamp(o.translucency * 0.6f, 0.02f, 0.55f);
    o.roughness = std::clamp(leaf.surfaceRoughness, 0.1f, 0.95f);
    o.specular = std::clamp(0.08f + leaf.waxiness * 0.35f, 0.02f, 0.7f);
    o.waxiness = std::clamp(leaf.waxiness, 0.0f, 1.0f);
    o.wetDarkening = 0.24f;
    o.wetTransmissionLoss = 0.22f;
    o.seasonalDrop = leaf.evergreen ? 0.0f : 1.0f;
    o.needleOrScale = leaf.shape == BotanicalLeafShape::Needle ||
                      leaf.shape == BotanicalLeafShape::Scale;
    o.frontColor = leaf.upperColor;
    o.backColor = leaf.lowerColor;
    o.transmissionColor = glm::clamp(
        glm::mix(leaf.upperColor, leaf.youngColor, 0.45f) *
                glm::vec3(1.20f, 1.22f, 0.86f) +
            glm::vec3(0.02f, 0.03f, 0.0f),
        glm::vec3(0.0f), glm::vec3(1.0f));
    o.autumnColor = leaf.autumnColor;
    return o;
}

const std::vector<BotanicalLeafOptics>& builtProfiles() {
    static const std::vector<BotanicalLeafOptics> profiles = [] {
        std::vector<BotanicalLeafOptics> out;
        for (const BotanicalLeafProfile& leaf : BotanicalLeafCatalog::profiles())
            out.push_back(fromLeaf(leaf));
        return out;
    }();
    return profiles;
}

const BotanicalLeafOptics& fallbackOptics() {
    static const BotanicalLeafOptics fallback = [] {
        BotanicalLeafOptics o;
        o.speciesId = "generic";
        o.scientificName = "Generic leaf";
        return o;
    }();
    return fallback;
}

} // namespace

std::span<const BotanicalLeafOptics> BotanicalLeafOpticsCatalog::profiles() {
    const auto& v = builtProfiles();
    return std::span<const BotanicalLeafOptics>(v.data(), v.size());
}

const BotanicalLeafOptics* BotanicalLeafOpticsCatalog::find(
    std::string_view id) {
    for (const BotanicalLeafOptics& p : builtProfiles())
        if (p.speciesId == id) return &p;
    return nullptr;
}

const BotanicalLeafOptics& BotanicalLeafOpticsCatalog::profileFor(
    std::string_view id) {
    if (const BotanicalLeafOptics* p = find(id)) return *p;
    return fallbackOptics();
}

bool BotanicalLeafOpticsCatalog::validateAll(std::string* error) {
    for (const BotanicalLeafOptics& p : builtProfiles())
        if (!p.validate(error)) return false;
    return true;
}

BotanicalLeafOpticsSample BotanicalLeafOpticsCatalog::evaluate(
    const BotanicalLeafOptics& optics, const glm::vec3& lightDirection,
    const glm::vec3& viewDirection, const glm::vec3& lightColor,
    float sunElevation01, float wetness, float seasonalProgress) {
    BotanicalLeafOpticsSample s;
    const glm::vec3 L = glm::length(lightDirection) > 1e-6f
                            ? glm::normalize(lightDirection)
                            : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 V = glm::length(viewDirection) > 1e-6f
                            ? glm::normalize(viewDirection)
                            : glm::vec3(0.0f, 0.0f, 1.0f);
    const float wet = std::clamp(wetness, 0.0f, 1.0f);
    const float sun = std::clamp(sunElevation01, 0.0f, 1.0f);
    const float year = seasonalProgress - std::floor(seasonalProgress);
    // Deciduous leaves thin/dry and transmit less as senescence proceeds.
    float seasonalFactor = 1.0f;
    if (optics.seasonalDrop > 0.0f && year > 0.72f) {
        const float senescent = std::clamp((year - 0.72f) / 0.24f, 0.0f, 1.0f);
        seasonalFactor = 1.0f - optics.seasonalDrop * senescent * 0.72f;
    }
    s.thicknessAttenuation = std::exp(-optics.thickness * 2.2f);
    s.transmittance = std::clamp(
        optics.translucency * s.thicknessAttenuation *
            (1.0f - optics.wetTransmissionLoss * wet) * seasonalFactor,
        0.0f, 1.0f);
    const float back = std::max(0.0f, glm::dot(-V, L));
    s.backlight = back * optics.backlightStrength *
                  (0.45f + 0.55f * sun) * seasonalFactor;
    const float diffuseBack = (0.5f + 0.5f * back) *
                              optics.diffuseTransmission * seasonalFactor;
    const glm::vec3 transColor = glm::mix(
        optics.transmissionColor, optics.autumnColor,
        optics.seasonalDrop * std::clamp((year - 0.68f) / 0.22f, 0.0f, 0.85f));
    s.transmittedRadiance =
        transColor * lightColor *
        (s.transmittance * (0.55f + 0.9f * s.backlight) + diffuseBack * 0.45f);
    const float frontLight = std::clamp(0.35f + 0.65f * sun, 0.0f, 1.0f);
    glm::vec3 frontColor = optics.frontColor;
    frontColor = glm::mix(frontColor, optics.autumnColor,
                          optics.seasonalDrop *
                              std::clamp((year - 0.68f) / 0.22f, 0.0f, 0.85f));
    frontColor *= (1.0f - optics.wetDarkening * wet);
    s.frontRadiance = frontColor * lightColor * frontLight;
    const float halfDot = std::clamp(1.0f - std::fabs(glm::dot(L, V)), 0.0f, 1.0f);
    s.specular = optics.specular * std::pow(halfDot, 12.0f) *
                 (0.35f + 0.65f * sun) * (1.0f + wet * 1.4f) *
                 (1.0f - optics.roughness * 0.65f);
    s.seasonalDrop = optics.seasonalDrop *
                     std::clamp((year - 0.72f) / 0.25f, 0.0f, 1.0f);
    s.wetFactor = wet * (1.0f - optics.roughness * 0.35f);
    return s;
}
