#include "src/world/botanical/BotanicalBarkProfile.hpp"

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

glm::vec2 hash22(glm::vec2 p) {
    const float n = p.x * 127.1f + p.y * 311.7f;
    return glm::vec2(hash11(n + 1.7f), hash11(n + 7.3f));
}

float valueNoise(glm::vec2 p, float seed) {
    const glm::vec2 i = glm::floor(p);
    const glm::vec2 f = p - i;
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    auto h = [&](float x, float y) {
        return hash11(x * 157.0f + y * 311.0f + seed * 71.0f);
    };
    const float a = h(i.x, i.y);
    const float b = h(i.x + 1.0f, i.y);
    const float c = h(i.x, i.y + 1.0f);
    const float d = h(i.x + 1.0f, i.y + 1.0f);
    return a + (b - a) * u.x + (c - a) * u.y + (a - b - c + d) * u.x * u.y;
}

float fbm(glm::vec2 p, float seed, int octaves = 4) {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * valueNoise(p, seed + static_cast<float>(i) * 19.3f);
        norm += amp;
        p = p * 2.03f + glm::vec2(17.1f, 9.7f);
        amp *= 0.5f;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

float ridged(glm::vec2 p, float seed, int octaves = 3) {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        const float n = valueNoise(p, seed + static_cast<float>(i) * 11.7f);
        sum += amp * (1.0f - std::fabs(n * 2.0f - 1.0f));
        norm += amp;
        p = p * 2.1f;
        amp *= 0.5f;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

struct Voronoi {
    float f1 = 0.0f;
    float f2 = 0.0f;
    float edge = 0.0f;
    float cellHash = 0.0f;
};

Voronoi voronoi(glm::vec2 p, float jitter, float seed) {
    const glm::vec2 cell = glm::floor(p);
    Voronoi out;
    out.f1 = 8.0f;
    out.f2 = 8.0f;
    float cellId = 0.0f;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const glm::vec2 neighbor =
                cell + glm::vec2(static_cast<float>(x), static_cast<float>(y));
            const glm::vec2 jittered = hash22(neighbor + seed) * jitter;
            const glm::vec2 point = neighbor + 0.5f + jittered - 0.5f * jitter;
            const float d = glm::length(p - point);
            if (d < out.f1) {
                out.f2 = out.f1;
                out.f1 = d;
                cellId = hash11(neighbor.x * 41.0f + neighbor.y * 17.0f + seed);
            } else if (d < out.f2) {
                out.f2 = d;
            }
        }
    }
    out.edge = out.f2 - out.f1;
    out.cellHash = cellId;
    return out;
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

bool BotanicalBarkProfile::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (speciesId.empty()) return fail("bark profile speciesId is empty");
    if (model == BotanicalBarkModel::Count)
        return fail("bark profile model out of range");
    if (materialBase < 0 || materialBase > 112)
        return fail("bark profile materialBase out of range");
    const std::initializer_list<float> values = {
        roughness, fissureDepth, fissureDensity, plateScale, plateIrregularity,
        ridgeVerticality, corkThickness, corkRemovalRate, peelAmount, twist,
        knotTendency, lenticelAmount, detailScale, moistureDarkening,
        mossAffinity, lichenAffinity, youngToMatureAge};
    for (float value : values) {
        if (!std::isfinite(value))
            return fail("bark profile contains non-finite parameter");
    }
    if (roughness < 0.02f || roughness > 1.0f)
        return fail("bark roughness out of [0.02,1]");
    if (fissureDepth < 0.0f || fissureDepth > 1.0f ||
        plateScale <= 0.0f || fissureDensity <= 0.0f ||
        detailScale <= 0.0f || corkThickness < 0.0f ||
        corkThickness > 1.0f || corkRemovalRate < 0.0f ||
        corkRemovalRate > 1.0f || peelAmount < 0.0f || peelAmount > 1.0f ||
        youngToMatureAge < 0.0f || youngToMatureAge > 1.0f)
        return fail("bark profile parameter outside physical range");
    const glm::vec3 colors[] = {youngColor, matureColor, fissureColor,
                                exposedColor, mossColor, lichenColor};
    for (const glm::vec3& c : colors) {
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(c[i]) || c[i] < 0.0f || c[i] > 1.0f)
                return fail("bark profile colour out of [0,1]");
        }
    }
    return true;
}

BotanicalBarkSample BotanicalBarkProfile::sample(
    const BotanicalBarkQuery& query, const glm::vec2& uv) const {
    BotanicalBarkSample out;
    const float age = botanicalClamp01(query.age01);
    const float moisture = botanicalClamp01(query.moisture);
    const float damage = botanicalClamp01(query.damage);
    const float corkRemoved = botanicalClamp01(query.corkRemoved);
    const float seed = static_cast<float>(query.seed % 100000u) + 3.0f;
    const float mature = std::clamp(
        (age - youngToMatureAge * 0.35f) /
            std::max(0.05f, 0.75f - youngToMatureAge * 0.35f),
        0.0f, 1.0f);
    const float diameterScale =
        std::clamp(query.diameterMeters / 0.35f, 0.35f, 3.0f);

    // Shared domain warp: slight coherent bend prevents mechanical repetition.
    const glm::vec2 warp =
        glm::vec2(fbm(uv * 1.7f + glm::vec2(2.1f, 5.4f), seed + 7.0f),
                  fbm(uv * 1.7f + glm::vec2(8.3f, 1.2f), seed + 13.0f)) -
        0.5f;
    const glm::vec2 p = uv * plateScale + warp * plateIrregularity * 0.35f;

    float fissure = 0.0f;
    float plateHeight = 0.0f;
    float exposed = 0.0f;
    float cork = 0.0f;
    glm::vec3 color = mixColor(youngColor, matureColor, mature);

    switch (model) {
        case BotanicalBarkModel::CorkOak: {
            // Thick cork plates: irregular broad voronoi cells separated by
            // deep fissures; age thickens cork; removal exposes inner bark.
            const Voronoi cells = voronoi(p * 1.05f, 0.85f, seed);
            const float fissureWidth = 0.085f + 0.07f * fissureDepth *
                                                      (0.65f + 0.35f * mature);
            fissure = 1.0f - std::clamp(cells.edge / fissureWidth, 0.0f, 1.0f);
            const float plate = std::clamp(cells.edge / (fissureWidth * 3.0f),
                                           0.0f, 1.0f);
            const float corkGrain = fbm(uv * glm::vec2(18.0f, 13.0f), seed + 31.0f);
            const float deepCork = corkThickness * (0.45f + 0.55f * mature);
            cork = std::clamp(deepCork + 0.15f * (1.0f - fissure), 0.0f, 1.0f);
            plateHeight = plate * (0.45f + 0.55f * mature) +
                          0.18f * (corkGrain - 0.5f) * deepCork;
            // Removal mask: patchy strips; young trees peel less.
            const float removalNoise =
                fbm(uv * glm::vec2(2.5f, 4.2f) + glm::vec2(11.0f, 3.0f),
                    seed + 41.0f, 3);
            const float removalThreshold =
                corkRemoved * corkRemovalRate * (0.55f + 0.45f * mature);
            const float removedPatch = std::clamp(
                (removalNoise - (1.0f - removalThreshold * 1.35f)) * 5.0f,
                0.0f, 1.0f);
            exposed = std::clamp(removedPatch + damage * 0.25f *
                                                   (0.4f + 0.6f * mature),
                                 0.0f, 1.0f);
            if (exposed > 0.0f) {
                const float inner = fbm(uv * glm::vec2(8.0f, 3.5f), seed + 47.0f);
                plateHeight = glm::mix(plateHeight, -0.18f + 0.16f * inner,
                                       exposed);
                cork = glm::mix(cork, 0.0f, exposed);
                fissure = glm::mix(fissure, 0.15f + 0.25f * inner, exposed);
            }
            color = mixColor(color, fissureColor, fissure * 0.88f);
            color = mixColor(color, exposedColor, exposed * (0.7f + 0.25f * damage));
            break;
        }
        case BotanicalBarkModel::HolmOak: {
            // Dense irregular bark with fine-to-medium fissures and natural
            // age variation.
            const Voronoi cells = voronoi(p * (1.6f + 0.35f * diameterScale),
                                          0.9f, seed);
            const float width = 0.055f + 0.06f * fissureDepth * (0.6f + 0.4f * mature);
            const float primary = 1.0f - std::clamp(cells.edge / width, 0.0f, 1.0f);
            const float fine = ridged(glm::vec2(uv.x * 9.0f, uv.y * 2.5f),
                                      seed + 17.0f);
            fissure = std::clamp(primary * 0.8f + fine * 0.28f, 0.0f, 1.0f);
            plateHeight = (1.0f - fissure) * (0.5f + 0.25f * fine) +
                          0.15f * fbm(uv * 7.0f, seed + 29.0f);
            color = mixColor(color, fissureColor, fissure * 0.82f);
            const float grey = fbm(uv * 3.0f, seed + 53.0f);
            color = mixColor(color, matureColor * 1.18f, grey * 0.3f * mature);
            break;
        }
        case BotanicalBarkModel::Olive: {
            // Twisted trunk/limb folds with rugged ridges, knots and scars.
            const float angle = twist * 2.6f * uv.y + warp.x * 1.4f;
            const glm::vec2 twisted =
                glm::vec2(uv.x * 2.2f + angle, uv.y * 0.85f);
            const float ridge = ridged(twisted * glm::vec2(2.2f, 1.4f),
                                       seed + 19.0f, 4);
            const float cracks = fbm(twisted * glm::vec2(10.0f, 2.6f),
                                     seed + 31.0f, 3);
            fissure = std::clamp((1.0f - ridge) * 0.78f +
                                     (cracks > 0.72f ? 0.35f : 0.0f),
                                 0.0f, 1.0f);
            plateHeight = ridge * 0.65f + 0.18f * twisted.x * 0.0f;
            // Knots/scars appear as local depressions/ovals.
            const float knotNoise = std::pow(
                std::max(0.0f, 1.0f - std::fabs(std::sin(uv.y * 3.1f +
                                                        warp.y * 5.0f))),
                6.0f);
            const float knot = knotNoise * knotTendency;
            fissure = std::clamp(fissure + knot, 0.0f, 1.0f);
            plateHeight -= knot * 0.4f;
            color = mixColor(color, fissureColor, fissure * 0.84f);
            color = mixColor(color, matureColor * 0.75f, knot * 0.5f);
            break;
        }
        case BotanicalBarkModel::MaritimePine: {
            // Layered pine plates with vertical fissures and horizontal cracks,
            // plate size increasing with age/diameter.
            const float growth = 0.55f + 0.45f * diameterScale;
            const glm::vec2 pp = glm::vec2(uv.x * (2.0f + 0.7f * growth),
                                           uv.y * (1.1f + 0.3f * mature));
            const Voronoi cells = voronoi(pp, 0.8f, seed);
            const float vertical =
                1.0f - std::clamp(cells.edge / (0.07f + 0.06f * fissureDepth),
                                  0.0f, 1.0f);
            const float horizontal = std::pow(
                std::max(0.0f,
                         std::sin((uv.y * fissureDensity * 0.55f +
                                   fbm(uv * 2.0f, seed + 5.0f)) * 6.2831853f)),
                10.0f);
            fissure = std::clamp(vertical * 0.82f + horizontal * 0.55f *
                                                    (0.55f + 0.45f * mature),
                                 0.0f, 1.0f);
            const float plate = std::clamp(cells.edge / 0.24f, 0.0f, 1.0f);
            plateHeight = plate * (0.45f + 0.35f * mature) -
                          0.15f * horizontal + 0.08f * fbm(uv * 12.0f, seed + 37.0f);
            color = mixColor(color, fissureColor, fissure * 0.9f);
            color = mixColor(color, matureColor * 1.12f,
                             cells.cellHash * 0.25f * mature);
            break;
        }
        case BotanicalBarkModel::StonePine: {
            // Age-dependent mosaic plates: long deep fissures and broad reddish
            // upper plates, with grey lower bark.
            const float growth = 0.5f + 0.5f * std::min(1.0f, diameterScale);
            const Voronoi cells = voronoi(
                glm::vec2(p.x * (1.25f + 0.55f * mature), p.y * 0.9f), 0.9f,
                seed);
            const float width =
                0.08f + 0.08f * fissureDepth * (0.45f + 0.55f * mature);
            const float primary =
                1.0f - std::clamp(cells.edge / width, 0.0f, 1.0f);
            const float cracks = ridged(uv * glm::vec2(5.0f, 1.7f), seed + 23.0f);
            fissure = std::clamp(primary * 0.9f + cracks * 0.16f, 0.0f, 1.0f);
            const float plate = std::clamp(cells.edge / 0.3f, 0.0f, 1.0f);
            plateHeight = plate * (0.4f + 0.45f * mature) +
                          0.12f * fbm(uv * 9.0f, seed + 43.0f);
            const glm::vec3 reddish{0.46f, 0.27f, 0.16f};
            const glm::vec3 greyBark{0.30f, 0.28f, 0.25f};
            color = mixColor(color, mixColor(greyBark, reddish, mature * 0.8f),
                             plate * (0.35f + 0.4f * growth));
            color = mixColor(color, fissureColor, fissure * 0.9f);
            break;
        }
        case BotanicalBarkModel::StrawberryTree: {
            // Irregular thin peeling flakes exposing contrasting fresh bark.
            const float peelNoise =
                fbm(uv * glm::vec2(3.0f, 4.5f) + warp * 0.7f, seed + 59.0f, 4);
            const float patchNoise =
                fbm(uv * glm::vec2(1.7f, 2.3f) + glm::vec2(4.0f, 9.0f),
                    seed + 61.0f, 3);
            const float peel = std::clamp(peelAmount * (0.35f + 0.65f * mature),
                                          0.0f, 1.0f);
            const float peeling = std::clamp(
                (peelNoise - (1.0f - peel * 1.15f)) * 5.5f, 0.0f, 1.0f);
            const float lowerLayer =
                std::clamp((patchNoise - (1.0f - peel * 0.65f)) * 4.0f,
                           0.0f, 1.0f);
            exposed = std::clamp(std::max(peeling, lowerLayer * 0.55f +
                                                       damage * 0.35f),
                                 0.0f, 1.0f);
            cork = 0.0f;
            fissure = 0.1f * (1.0f - exposed);
            plateHeight = (0.25f + 0.35f * peeling) * (1.0f - exposed * 0.6f) +
                          0.15f * peelNoise;
            const glm::vec3 outerGrey{0.36f, 0.33f, 0.29f};
            const glm::vec3 cinnamon{0.55f, 0.25f, 0.12f};
            color = mixColor(outerGrey, matureColor, mature * 0.65f);
            color = mixColor(color, cinnamon, exposed * 0.85f);
            color = mixColor(color, exposedColor, exposed * 0.35f);
            break;
        }
        case BotanicalBarkModel::Generic:
        default: {
            const Voronoi cells = voronoi(p, 0.8f, seed);
            fissure = 1.0f - std::clamp(
                                 cells.edge / (0.06f + 0.07f * fissureDepth),
                                 0.0f, 1.0f);
            plateHeight = (1.0f - fissure) * 0.45f;
            color = mixColor(color, fissureColor, fissure * 0.85f);
            break;
        }
    }

    // Micro detail shared by all models (cheap noise, no extra cells).
    const float micro = fbm(uv * detailScale * 2.6f, seed + 73.0f, 3);
    const float fine = valueNoise(uv * detailScale * 6.5f, seed + 79.0f);
    plateHeight += (micro - 0.5f) * 0.14f + (fine - 0.5f) * 0.05f;
    fissure = botanicalClamp01(fissure);
    exposed = botanicalClamp01(exposed);

    // Moss and lichen cover respond to moisture/shade/age; species affinity
    // modulates the amount.
    const float mossPatch = fbm(uv * glm::vec2(5.0f, 2.2f), seed + 89.0f, 3);
    const float lichenPatch = fbm(uv * glm::vec2(2.8f, 3.4f), seed + 97.0f, 3);
    const float mossDrive = botanicalClamp01(
        query.moss * mossAffinity * (0.4f + 0.6f * moisture) *
        (0.55f + 0.45f * (1.0f - query.sunExposure * 0.5f)));
    const float lichenDrive = botanicalClamp01(
        query.lichen * lichenAffinity * (0.5f + 0.5f * query.sunExposure));
    const float moss = botanicalClamp01((mossPatch - (1.0f - mossDrive * 0.95f)) * 4.5f);
    const float lichen = botanicalClamp01(
        (lichenPatch - (1.0f - lichenDrive * 0.85f)) * 4.5f);
    out.moss = moss;
    out.lichen = lichen;

    color = mixColor(color, mossColor, moss * 0.85f);
    color = mixColor(color, lichenColor, lichen * 0.6f);
    const float wet = moisture * moistureDarkening;
    color *= (1.0f - 0.32f * wet);
    color = glm::clamp(color, glm::vec3(0.0f), glm::vec3(1.0f));

    out.height = plateHeight - fissure * fissureDepth * 0.48f;
    out.fissure = fissure;
    out.exposedWood = exposed;
    out.cork = botanicalClamp01(cork);
    out.albedo = color;
    out.roughness = botanicalClamp01(roughness + 0.08f * fissure -
                                     0.18f * wet + 0.05f * moss);
    out.roughness = std::clamp(out.roughness, 0.08f, 1.0f);
    out.ao = botanicalClamp01(1.0f - fissure * 0.55f - exposed * 0.12f);
    out.moisture = wet;
    return out;
}

geojson::Value BotanicalBarkProfile::toJson() const {
    geojson::Value obj = jobject();
    documentJsonSetMember(obj, "speciesId", jstr(speciesId));
    documentJsonSetMember(obj, "model", jstr(botanicalBarkModelKey(model)));
    documentJsonSetMember(obj, "materialBase", jnum(materialBase));
    documentJsonSetMember(obj, "youngColor", documentJsonVec3(youngColor));
    documentJsonSetMember(obj, "matureColor", documentJsonVec3(matureColor));
    documentJsonSetMember(obj, "fissureColor", documentJsonVec3(fissureColor));
    documentJsonSetMember(obj, "exposedColor", documentJsonVec3(exposedColor));
    documentJsonSetMember(obj, "mossColor", documentJsonVec3(mossColor));
    documentJsonSetMember(obj, "lichenColor", documentJsonVec3(lichenColor));
    documentJsonSetMember(obj, "roughness", jnum(roughness));
    documentJsonSetMember(obj, "fissureDepth", jnum(fissureDepth));
    documentJsonSetMember(obj, "fissureDensity", jnum(fissureDensity));
    documentJsonSetMember(obj, "plateScale", jnum(plateScale));
    documentJsonSetMember(obj, "plateIrregularity", jnum(plateIrregularity));
    documentJsonSetMember(obj, "ridgeVerticality", jnum(ridgeVerticality));
    documentJsonSetMember(obj, "corkThickness", jnum(corkThickness));
    documentJsonSetMember(obj, "corkRemovalRate", jnum(corkRemovalRate));
    documentJsonSetMember(obj, "peelAmount", jnum(peelAmount));
    documentJsonSetMember(obj, "twist", jnum(twist));
    documentJsonSetMember(obj, "knotTendency", jnum(knotTendency));
    documentJsonSetMember(obj, "lenticelAmount", jnum(lenticelAmount));
    documentJsonSetMember(obj, "detailScale", jnum(detailScale));
    documentJsonSetMember(obj, "moistureDarkening", jnum(moistureDarkening));
    documentJsonSetMember(obj, "mossAffinity", jnum(mossAffinity));
    documentJsonSetMember(obj, "lichenAffinity", jnum(lichenAffinity));
    documentJsonSetMember(obj, "youngToMatureAge", jnum(youngToMatureAge));
    return obj;
}

bool BotanicalBarkProfile::fromJson(const geojson::Value& node,
                                    std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "bark profile must be an object";
        return false;
    }
    if (!documentJsonReadString(node, "speciesId", speciesId) ||
        speciesId.empty()) {
        if (error) *error = "bark profile speciesId missing";
        return false;
    }
    std::string modelKey;
    if (!documentJsonReadString(node, "model", modelKey) ||
        !botanicalBarkModelFromKey(modelKey.c_str(), model)) {
        if (error) *error = "bark profile model invalid";
        return false;
    }
    double base = materialBase;
    if (documentJsonMember(node, "materialBase")) {
        if (!documentJsonReadNumber(node, "materialBase", base) ||
            !std::isfinite(base) || std::floor(base) != base) {
            if (error) *error = "bark profile materialBase invalid";
            return false;
        }
        materialBase = static_cast<int>(base);
    }
    auto readColor = [&](const char* key, glm::vec3& color) {
        if (const geojson::Value* v = documentJsonMember(node, key)) {
            if (!documentJsonReadVec3(v, color)) {
                if (error) *error = std::string("bark profile ") + key +
                                    " must be vec3";
                return false;
            }
        }
        return true;
    };
    const std::string ctx = "bark." + speciesId;
    if (!readColor("youngColor", youngColor) ||
        !readColor("matureColor", matureColor) ||
        !readColor("fissureColor", fissureColor) ||
        !readColor("exposedColor", exposedColor) ||
        !readColor("mossColor", mossColor) ||
        !readColor("lichenColor", lichenColor) ||
        !readFinite(node, "roughness", roughness, ctx, error) ||
        !readFinite(node, "fissureDepth", fissureDepth, ctx, error) ||
        !readFinite(node, "fissureDensity", fissureDensity, ctx, error) ||
        !readFinite(node, "plateScale", plateScale, ctx, error) ||
        !readFinite(node, "plateIrregularity", plateIrregularity, ctx, error) ||
        !readFinite(node, "ridgeVerticality", ridgeVerticality, ctx, error) ||
        !readFinite(node, "corkThickness", corkThickness, ctx, error) ||
        !readFinite(node, "corkRemovalRate", corkRemovalRate, ctx, error) ||
        !readFinite(node, "peelAmount", peelAmount, ctx, error) ||
        !readFinite(node, "twist", twist, ctx, error) ||
        !readFinite(node, "knotTendency", knotTendency, ctx, error) ||
        !readFinite(node, "lenticelAmount", lenticelAmount, ctx, error) ||
        !readFinite(node, "detailScale", detailScale, ctx, error) ||
        !readFinite(node, "moistureDarkening", moistureDarkening, ctx, error) ||
        !readFinite(node, "mossAffinity", mossAffinity, ctx, error) ||
        !readFinite(node, "lichenAffinity", lichenAffinity, ctx, error) ||
        !readFinite(node, "youngToMatureAge", youngToMatureAge, ctx, error))
        return false;
    return validate(error);
}
