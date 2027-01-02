#include "src/core/character/HairPigmentation.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {

float clampFinite(float value, float lo, float hi, float fallback) {
    return std::isfinite(value) ? std::clamp(value, lo, hi) : fallback;
}

geojson::Value numberValue(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

float srgbEncode(float linear) {
    const float c = std::clamp(linear, 0.0f, 1.0f);
    return c <= 0.0031308f ? 12.92f * c
                           : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

}  // namespace

void HairPigmentation::sanitize() {
    eumelanin = clampFinite(eumelanin, 0.0f, kMaxMelanin, 0.72f);
    pheomelanin = clampFinite(pheomelanin, 0.0f, kMaxMelanin, 0.12f);
    greyWhiteFraction =
        clampFinite(greyWhiteFraction, 0.0f, 1.0f, 0.03f);
    fibreVariation = clampFinite(fibreVariation, 0.0f, 1.0f, 0.22f);
    regionalVariation =
        clampFinite(regionalVariation, 0.0f, 1.0f, 0.10f);
}

bool HairPigmentation::valid() const {
    auto inRange = [](float value, float lo, float hi) {
        return std::isfinite(value) && value >= lo && value <= hi;
    };
    return inRange(eumelanin, 0.0f, kMaxMelanin) &&
           inRange(pheomelanin, 0.0f, kMaxMelanin) &&
           inRange(greyWhiteFraction, 0.0f, 1.0f) &&
           inRange(fibreVariation, 0.0f, 1.0f) &&
           inRange(regionalVariation, 0.0f, 1.0f);
}

bool HairPigmentation::operator==(const HairPigmentation& other) const {
    return eumelanin == other.eumelanin &&
           pheomelanin == other.pheomelanin &&
           greyWhiteFraction == other.greyWhiteFraction &&
           fibreVariation == other.fibreVariation &&
           regionalVariation == other.regionalVariation;
}

glm::vec3 HairPigmentation::linearColor(float eumelanin, float pheomelanin,
                                        float greyWhite, float tone) {
    // Linear-light optical depth (no gamma-space absorption). Absorption
    // shapes are normalized relative artistic gains: eumelanin absorbs more
    // strongly at blue than red; pheomelanin's red-yellow bias leaves red
    // least attenuated. Keratin scattering/base is also linear RGB.
    const float e = std::clamp(std::isfinite(eumelanin) ? eumelanin : 0.0f,
                               0.0f, kMaxMelanin);
    const float p = std::clamp(std::isfinite(pheomelanin) ? pheomelanin : 0.0f,
                               0.0f, kMaxMelanin);
    const float g = std::clamp(std::isfinite(greyWhite) ? greyWhite : 0.0f,
                               0.0f, 1.0f);
    const float t = std::clamp(std::isfinite(tone) ? tone : 0.5f,
                               0.0f, 1.0f);
    const glm::vec3 absorption =
        e * glm::vec3(1.55f, 2.10f, 2.60f) +
        p * glm::vec3(0.52f, 0.92f, 1.95f);
    const glm::vec3 keratin(0.64f, 0.58f, 0.50f);
    glm::vec3 coloured = keratin * glm::exp(-absorption);
    // Grey/white hair lacks melanin and scatters strongly (neutral light
    // keratin/grey); blend smoothly so partial grey orientation is continuous.
    const glm::vec3 greyColour(0.34f, 0.33f, 0.31f);
    glm::vec3 color = glm::mix(coloured, greyColour, g);
    color *= 0.84f + 0.32f * t;
    return glm::clamp(color, glm::vec3(0.0f), glm::vec3(1.0f));
}

glm::vec3 HairPigmentation::linearColor() const {
    return linearColor(eumelanin, pheomelanin, greyWhiteFraction, 0.5f);
}

glm::vec3 HairPigmentation::srgbColor() const {
    const glm::vec3 linear = linearColor();
    return glm::vec3(srgbEncode(linear.x), srgbEncode(linear.y),
                     srgbEncode(linear.z));
}

geojson::Value HairPigmentation::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    auto setN = [&](const char* key, float value) {
        documentJsonSetMember(out, key, numberValue(
            value == 0.0f ? 0.0 : static_cast<double>(value)));
    };
    setN("eumelanin", eumelanin);
    setN("pheomelanin", pheomelanin);
    setN("greyWhiteFraction", greyWhiteFraction);
    setN("fibreVariation", fibreVariation);
    setN("regionalVariation", regionalVariation);
    return out;
}

bool HairPigmentation::fromJson(const geojson::Value& node,
                                std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "hair.pigmentation must be a JSON object";
        return false;
    }
    HairPigmentation loaded;
    auto read = [&](const char* key, float& target) {
        double value = 0.0;
        if (documentJsonReadNumber(node, key, value)) {
            if (!std::isfinite(value)) {
                if (error) *error = std::string("hair.pigmentation.") + key +
                                    " must be finite";
                return false;
            }
            target = static_cast<float>(value);
        }
        return true;
    };
    if (!read("eumelanin", loaded.eumelanin) ||
        !read("pheomelanin", loaded.pheomelanin) ||
        !read("greyWhiteFraction", loaded.greyWhiteFraction) ||
        !read("fibreVariation", loaded.fibreVariation) ||
        !read("regionalVariation", loaded.regionalVariation))
        return false;
    if (!loaded.valid()) {
        if (error) *error = "hair.pigmentation out of range";
        return false;
    }
    *this = loaded;
    return true;
}
