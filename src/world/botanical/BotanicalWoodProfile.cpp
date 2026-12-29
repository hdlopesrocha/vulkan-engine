#include "src/world/botanical/BotanicalWoodProfile.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "src/core/io/DocumentJson.hpp"

namespace {

float hash11(float n) {
    std::uint32_t u = static_cast<std::uint32_t>(n * 747796405.0f) + 2891336453u;
    u = (u ^ (u >> 16u)) * 0x7feb352du;
    u = (u ^ (u >> 15u)) * 0x846ca68bu;
    u ^= u >> 16u;
    return static_cast<float>(u & 0x00ffffffu) / 16777216.0f;
}

float valueNoise(glm::vec3 p, float seed) {
    const glm::vec3 i = glm::floor(p);
    const glm::vec3 f = p - i;
    const glm::vec3 u = f * f * (3.0f - 2.0f * f);
    auto h = [&](float x, float y, float z) {
        return hash11(x * 157.0f + y * 311.0f + z * 613.0f + seed * 71.0f);
    };
    float v = 0.0f;
    for (int z = 0; z < 2; ++z)
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 2; ++x) {
                const float w = (x ? u.x : 1.0f - u.x) *
                                (y ? u.y : 1.0f - u.y) *
                                (z ? u.z : 1.0f - u.z);
                v += w * h(i.x + static_cast<float>(x),
                           i.y + static_cast<float>(y),
                           i.z + static_cast<float>(z));
            }
    return v;
}

glm::vec3 mixColor(glm::vec3 a, glm::vec3 b, float t) {
    return glm::clamp(glm::mix(a, b, botanicalClamp01(t)), glm::vec3(0.0f),
                      glm::vec3(1.0f));
}

geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}
geojson::Value jstr(const std::string& s) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = s;
    return v;
}
geojson::Value jnum(double n) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = n;
    return v;
}

bool readFinite(const geojson::Value& node, const char* key, float& out,
                const std::string& ctx, std::string* error) {
    const geojson::Value* value = documentJsonMember(node, key);
    if (!value) return true;
    if (!documentJsonIsFiniteNumber(*value)) {
        if (error) *error = ctx + "." + key + " must be finite";
        return false;
    }
    out = static_cast<float>(value->number);
    return true;
}

} // namespace

bool BotanicalWoodProfile::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (speciesId.empty()) return fail("wood profile speciesId is empty");
    const std::initializer_list<float> values = {
        ringSpacing, ringContrast, grainStrength, grainScale, knotDensity,
        scarDensity, poreDensity, roughness, decayRate, moistureDarkening};
    for (float value : values) {
        if (!std::isfinite(value))
            return fail("wood profile contains non-finite parameter");
    }
    if (ringSpacing <= 0.0f || grainScale <= 0.0f ||
        ringContrast < 0.0f || ringContrast > 1.0f ||
        grainStrength < 0.0f || grainStrength > 1.0f ||
        knotDensity < 0.0f || knotDensity > 1.0f ||
        scarDensity < 0.0f || scarDensity > 1.0f ||
        poreDensity < 0.0f || poreDensity > 1.0f ||
        roughness < 0.02f || roughness > 1.0f || decayRate < 0.0f ||
        decayRate > 1.0f || moistureDarkening < 0.0f ||
        moistureDarkening > 1.0f)
        return fail("wood profile parameter out of range");
    const glm::vec3 colors[] = {earlyColor, lateColor, exposedColor, cutColor,
                                decayColor};
    for (const glm::vec3& c : colors) {
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(c[i]) || c[i] < 0.0f || c[i] > 1.0f)
                return fail("wood profile colour out of [0,1]");
        }
    }
    return true;
}

BotanicalWoodSample BotanicalWoodProfile::sample(
    const BotanicalBarkQuery& query, const glm::vec3& local,
    bool cutSurface) const {
    BotanicalWoodSample out;
    const float seed = static_cast<float>(query.seed % 100000u) + 5.0f;
    const float age = botanicalClamp01(query.age01);
    const float moisture = botanicalClamp01(query.moisture);
    const float damage = botanicalClamp01(query.damage);

    // Grain follows local Y (trunk/branch axis), stretched strongly along it.
    const float grainNoise = valueNoise(
        glm::vec3(local.x * grainScale, local.y * grainScale * 0.12f,
                  local.z * grainScale),
        seed);
    const float grain = botanicalClamp01(
        0.5f + (grainNoise - 0.5f) * (1.0f + 2.0f * grainStrength));
    out.grain = grain;

    // Growth rings: radial distance across the cross-section, perturbed by
    // grain and age. Exposed/cut faces show the ring pattern clearly.
    const float radius = std::sqrt(local.x * local.x + local.z * local.z) *
                         ringSpacing;
    const float ringPhase = std::sin(radius * 2.2f +
                                     (grainNoise - 0.5f) * 1.4f + age * 2.0f);
    const float ring = botanicalClamp01(0.5f + 0.5f * ringPhase);
    out.ring = ring;

    // Knots and branch scars as localized deterministic cells.
    const glm::vec3 kp = glm::vec3(std::floor(local.x * 2.0f + 3.0f),
                                    std::floor(local.y * 0.75f + 2.0f),
                                    std::floor(local.z * 2.0f + 7.0f));
    const float cellHash = hash11(kp.x * 31.0f + kp.y * 17.0f +
                                  kp.z * 53.0f + seed);
    const float knotMask = botanicalClamp01(
        (cellHash - (1.0f - knotDensity * (0.55f + 0.45f * age))) * 3.0f);
    const float scarHash = hash11(cellHash * 157.0f + 13.0f);
    const float scarMask = botanicalClamp01(
        (scarHash - (1.0f - scarDensity * (0.5f + 0.5f * damage))) * 3.5f);
    out.knot = knotMask;
    out.scar = scarMask;

    const float decayNoise = valueNoise(local * 2.6f, seed + 41.0f);
    const float decay = botanicalClamp01(
        (decayNoise - (1.0f - (decayRate * 0.45f * damage +
                               decayRate * 0.25f * moisture))) * 4.0f);
    out.decay = decay;

    glm::vec3 base = mixColor(earlyColor, lateColor, ring * ringContrast +
                                                    grain * 0.18f);
    base = mixColor(base, exposedColor, scarMask * 0.6f);
    base = mixColor(base, decayColor, decay * 0.75f);
    if (cutSurface) base = mixColor(base, cutColor, 0.55f);
    base *= (1.0f - moistureDarkening * moisture * 0.35f);
    if (damage > 0.0f) base *= (1.0f - 0.2f * damage);

    out.albedo = glm::clamp(base, glm::vec3(0.0f), glm::vec3(1.0f));
    out.height = ring * ringContrast * 0.35f + grain * grainStrength * 0.45f -
                 knotMask * 0.35f + scarMask * 0.12f - decay * 0.2f;
    out.roughness = std::clamp(
        roughness + 0.1f * decay - 0.15f * moisture, 0.08f, 1.0f);
    out.ao = botanicalClamp01(1.0f - knotMask * 0.5f - scarMask * 0.25f -
                              decay * 0.35f);
    return out;
}

geojson::Value BotanicalWoodProfile::toJson() const {
    geojson::Value obj = jobject();
    documentJsonSetMember(obj, "speciesId", jstr(speciesId));
    documentJsonSetMember(obj, "earlyColor", documentJsonVec3(earlyColor));
    documentJsonSetMember(obj, "lateColor", documentJsonVec3(lateColor));
    documentJsonSetMember(obj, "exposedColor", documentJsonVec3(exposedColor));
    documentJsonSetMember(obj, "cutColor", documentJsonVec3(cutColor));
    documentJsonSetMember(obj, "decayColor", documentJsonVec3(decayColor));
    documentJsonSetMember(obj, "ringSpacing", jnum(ringSpacing));
    documentJsonSetMember(obj, "ringContrast", jnum(ringContrast));
    documentJsonSetMember(obj, "grainStrength", jnum(grainStrength));
    documentJsonSetMember(obj, "grainScale", jnum(grainScale));
    documentJsonSetMember(obj, "knotDensity", jnum(knotDensity));
    documentJsonSetMember(obj, "scarDensity", jnum(scarDensity));
    documentJsonSetMember(obj, "poreDensity", jnum(poreDensity));
    documentJsonSetMember(obj, "roughness", jnum(roughness));
    documentJsonSetMember(obj, "decayRate", jnum(decayRate));
    documentJsonSetMember(obj, "moistureDarkening", jnum(moistureDarkening));
    return obj;
}

bool BotanicalWoodProfile::fromJson(const geojson::Value& node,
                                    std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "wood profile must be an object";
        return false;
    }
    if (!documentJsonReadString(node, "speciesId", speciesId) ||
        speciesId.empty()) {
        if (error) *error = "wood profile speciesId missing";
        return false;
    }
    auto readColor = [&](const char* key, glm::vec3& color) {
        if (const geojson::Value* v = documentJsonMember(node, key)) {
            if (!documentJsonReadVec3(v, color)) {
                if (error) *error = std::string("wood profile ") + key +
                                    " must be vec3";
                return false;
            }
        }
        return true;
    };
    const std::string ctx = "wood." + speciesId;
    if (!readColor("earlyColor", earlyColor) ||
        !readColor("lateColor", lateColor) ||
        !readColor("exposedColor", exposedColor) ||
        !readColor("cutColor", cutColor) || !readColor("decayColor", decayColor) ||
        !readFinite(node, "ringSpacing", ringSpacing, ctx, error) ||
        !readFinite(node, "ringContrast", ringContrast, ctx, error) ||
        !readFinite(node, "grainStrength", grainStrength, ctx, error) ||
        !readFinite(node, "grainScale", grainScale, ctx, error) ||
        !readFinite(node, "knotDensity", knotDensity, ctx, error) ||
        !readFinite(node, "scarDensity", scarDensity, ctx, error) ||
        !readFinite(node, "poreDensity", poreDensity, ctx, error) ||
        !readFinite(node, "roughness", roughness, ctx, error) ||
        !readFinite(node, "decayRate", decayRate, ctx, error) ||
        !readFinite(node, "moistureDarkening", moistureDarkening, ctx, error))
        return false;
    return validate(error);
}
