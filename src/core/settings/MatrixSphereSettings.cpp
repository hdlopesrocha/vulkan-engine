#include "src/core/settings/MatrixSphereSettings.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/JsonWriter.hpp"

namespace {

float readFloat(const geojson::Value& node, const char* key, float fallback) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Number || !std::isfinite(v->number))
        return fallback;
    return static_cast<float>(v->number);
}

int readInt(const geojson::Value& node, const char* key, int fallback) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Number || !std::isfinite(v->number))
        return fallback;
    return static_cast<int>(std::lround(v->number));
}

uint32_t readUInt(const geojson::Value& node, const char* key, uint32_t fallback) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Number || !std::isfinite(v->number))
        return fallback;
    const double d = std::clamp(v->number, 0.0, 4294967295.0);
    return static_cast<uint32_t>(std::llround(d));
}

bool readBool(const geojson::Value& node, const char* key, bool fallback) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Bool) return fallback;
    return v->boolean;
}

glm::vec3 readVec3(const geojson::Value& node, const char* key, const glm::vec3& fallback) {
    const geojson::Value* v = node.find(key);
    if (!v || !v->isArray() || v->array.size() < 3) return fallback;
    for (int i = 0; i < 3; ++i) {
        if (v->array[static_cast<size_t>(i)].type != geojson::Value::Type::Number ||
            !std::isfinite(v->array[static_cast<size_t>(i)].number))
            return fallback;
    }
    return glm::vec3(static_cast<float>(v->array[0].number),
                     static_cast<float>(v->array[1].number),
                     static_cast<float>(v->array[2].number));
}

void writeVec3(JsonWriter& w, const glm::vec3& v) {
    w.beginArray();
    w.number(v.x); w.number(v.y); w.number(v.z);
    w.endArray();
}

void mixHash(uint64_t& h, float value) {
    const uint64_t bits = static_cast<uint64_t>(
        static_cast<int64_t>(std::llround(static_cast<double>(value) * 100000.0)));
    h ^= bits + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    h *= 1099511628211ull;
}

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

}  // namespace

void MatrixSphereSettings::clamp() {
    if (!std::isfinite(sphereRadius)) sphereRadius = 1.5f;
    if (!std::isfinite(sphereTransparency)) sphereTransparency = 0.72f;
    if (!std::isfinite(sphereEmissionIntensity)) sphereEmissionIntensity = 1.0f;
    if (!finiteVec3(sphereEmissionColor)) sphereEmissionColor = glm::vec3(0.08f, 0.90f, 0.24f);
    if (!std::isfinite(sphereRimIntensity)) sphereRimIntensity = 0.85f;
    if (!std::isfinite(sphereInternalIllumination)) sphereInternalIllumination = 1.0f;
    if (!finiteVec3(sphereColor)) sphereColor = glm::vec3(0.008f, 0.055f, 0.020f);

    sphereRadius = std::clamp(sphereRadius, 0.25f, 8.0f);
    sphereTransparency = std::clamp(sphereTransparency, 0.0f, 1.0f);
    sphereEmissionIntensity = std::clamp(sphereEmissionIntensity, 0.0f, 8.0f);
    sphereEmissionColor = glm::clamp(sphereEmissionColor, glm::vec3(0.0f), glm::vec3(4.0f));
    sphereRimIntensity = std::clamp(sphereRimIntensity, 0.0f, 4.0f);
    sphereInternalIllumination = std::clamp(sphereInternalIllumination, 0.0f, 8.0f);
    sphereColor = glm::clamp(sphereColor, glm::vec3(0.0f), glm::vec3(2.0f));

    if (!std::isfinite(rainDepthDistribution)) rainDepthDistribution = 0.5f;
    if (!std::isfinite(rainDensity)) rainDensity = 1.0f;
    if (!std::isfinite(rainSpeed)) rainSpeed = 1.05f;
    if (!std::isfinite(rainSpeedVariation)) rainSpeedVariation = 0.45f;
    if (!std::isfinite(rainStreamLength)) rainStreamLength = 3.2f;
    if (!std::isfinite(rainChangeInterval)) rainChangeInterval = 0.14f;
    if (!std::isfinite(rainGlyphSize)) rainGlyphSize = 0.115f;
    if (!std::isfinite(rainBrightness)) rainBrightness = 1.35f;
    if (!std::isfinite(rainTrailIntensity)) rainTrailIntensity = 1.0f;

    rainDepthDistribution = std::clamp(rainDepthDistribution, 0.0f, 1.0f);
    rainDensity = std::clamp(rainDensity, 0.05f, 2.0f);
    rainStreamCount = std::clamp(rainStreamCount, 1, 512);
    rainCharsPerStream = std::clamp(rainCharsPerStream, 1, 64);
    rainSpeed = std::clamp(rainSpeed, 0.05f, 8.0f);
    rainSpeedVariation = std::clamp(rainSpeedVariation, 0.0f, 1.0f);
    rainStreamLength = std::clamp(rainStreamLength, 0.25f, 12.0f);
    rainChangeInterval = std::clamp(rainChangeInterval, 0.10f, 0.18f);
    rainGlyphSize = std::clamp(rainGlyphSize, 0.025f, 0.5f);
    rainBrightness = std::clamp(rainBrightness, 0.0f, 8.0f);
    rainTrailIntensity = std::clamp(rainTrailIntensity, 0.0f, 2.0f);

    if (!std::isfinite(glyphShadowIntensity)) glyphShadowIntensity = 1.0f;
    if (!std::isfinite(glyphShadowSoftness)) glyphShadowSoftness = 0.55f;
    if (!std::isfinite(glyphShadowBias)) glyphShadowBias = 0.006f;
    if (!std::isfinite(glyphShadowOpacity)) glyphShadowOpacity = 0.82f;
    if (!std::isfinite(glyphShadowDistance)) glyphShadowDistance = 3.5f;
    if (!std::isfinite(glyphShadowReceiverStrength)) glyphShadowReceiverStrength = 1.0f;
    glyphShadowIntensity = std::clamp(glyphShadowIntensity, 0.0f, 4.0f);
    glyphShadowSoftness = std::clamp(glyphShadowSoftness, 0.0f, 4.0f);
    glyphShadowBias = std::clamp(glyphShadowBias, 0.0f, 0.1f);
    glyphShadowResolution = std::clamp(glyphShadowResolution, 64, 2048);
    glyphShadowOpacity = std::clamp(glyphShadowOpacity, 0.0f, 1.0f);
    glyphShadowDistance = std::clamp(glyphShadowDistance, 0.05f, 32.0f);
    glyphShadowReceiverStrength = std::clamp(glyphShadowReceiverStrength, 0.0f, 4.0f);

    if (!std::isfinite(lensFlareIntensity)) lensFlareIntensity = 1.0f;
    if (!std::isfinite(lensFlareThreshold)) lensFlareThreshold = 0.35f;
    if (!std::isfinite(lensFlareHaloRadius)) lensFlareHaloRadius = 0.16f;
    if (!std::isfinite(lensFlareStreakIntensity)) lensFlareStreakIntensity = 0.55f;
    if (!std::isfinite(lensFlareStreakLength)) lensFlareStreakLength = 0.30f;
    if (!std::isfinite(lensFlareGhostIntensity)) lensFlareGhostIntensity = 0.25f;
    if (!std::isfinite(lensFlareChromaticStrength)) lensFlareChromaticStrength = 0.20f;
    if (!std::isfinite(lensFlareStarburstIntensity)) lensFlareStarburstIntensity = 0.12f;
    if (!std::isfinite(lensFlareOcclusionStrength)) lensFlareOcclusionStrength = 0.8f;
    lensFlareIntensity = std::clamp(lensFlareIntensity, 0.0f, 6.0f);
    lensFlareThreshold = std::clamp(lensFlareThreshold, 0.0f, 1.0f);
    lensFlareHaloRadius = std::clamp(lensFlareHaloRadius, 0.01f, 1.0f);
    lensFlareStreakIntensity = std::clamp(lensFlareStreakIntensity, 0.0f, 4.0f);
    lensFlareStreakLength = std::clamp(lensFlareStreakLength, 0.02f, 2.0f);
    lensFlareGhostIntensity = std::clamp(lensFlareGhostIntensity, 0.0f, 4.0f);
    lensFlareGhostCount = std::clamp(lensFlareGhostCount, 0, 8);
    lensFlareChromaticStrength = std::clamp(lensFlareChromaticStrength, 0.0f, 2.0f);
    lensFlareStarburstIntensity = std::clamp(lensFlareStarburstIntensity, 0.0f, 4.0f);
    lensFlareOcclusionStrength = std::clamp(lensFlareOcclusionStrength, 0.0f, 1.0f);

    if (!std::isfinite(cameraDistance)) cameraDistance = 6.5f;
    if (!std::isfinite(cameraOrbitDegrees)) cameraOrbitDegrees = 5.0f;
    if (!std::isfinite(cameraPushIn)) cameraPushIn = 0.7f;
    if (!std::isfinite(cameraFovDegrees)) cameraFovDegrees = 42.0f;
    cameraDistance = std::clamp(cameraDistance, 2.0f, 64.0f);
    cameraOrbitDegrees = std::clamp(cameraOrbitDegrees, 0.0f, 90.0f);
    cameraPushIn = std::clamp(cameraPushIn, 0.0f, 8.0f);
    cameraFovDegrees = std::clamp(cameraFovDegrees, 10.0f, 120.0f);
}

bool MatrixSphereSettings::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!std::isfinite(sphereRadius) || sphereRadius <= 0.0f)
        return fail("sphereRadius invalid");
    if (!std::isfinite(sphereTransparency) || sphereTransparency < 0.0f ||
        sphereTransparency > 1.0f)
        return fail("sphereTransparency out of range");
    if (!std::isfinite(sphereEmissionIntensity) || sphereEmissionIntensity < 0.0f)
        return fail("sphereEmissionIntensity invalid");
    if (!finiteVec3(sphereEmissionColor) || !finiteVec3(sphereColor))
        return fail("sphere colour invalid");
    if (!std::isfinite(rainDensity) || rainDensity <= 0.0f)
        return fail("rainDensity invalid");
    if (rainStreamCount < 1 || rainStreamCount > 512)
        return fail("rainStreamCount out of range");
    if (rainCharsPerStream < 1 || rainCharsPerStream > 64)
        return fail("rainCharsPerStream out of range");
    if (!std::isfinite(rainChangeInterval) || rainChangeInterval < 0.10f ||
        rainChangeInterval > 0.18f)
        return fail("rainChangeInterval must be within 0.10..0.18 seconds");
    if (!std::isfinite(rainGlyphSize) || rainGlyphSize <= 0.0f)
        return fail("rainGlyphSize invalid");
    if (glyphShadowResolution < 64 || glyphShadowResolution > 2048)
        return fail("glyphShadowResolution out of range");
    if (!std::isfinite(glyphShadowBias) || glyphShadowBias < 0.0f)
        return fail("glyphShadowBias invalid");
    if (!std::isfinite(glyphShadowDistance) || glyphShadowDistance <= 0.0f)
        return fail("glyphShadowDistance invalid");
    if (!std::isfinite(lensFlareIntensity) || lensFlareIntensity < 0.0f)
        return fail("lensFlareIntensity invalid");
    if (!std::isfinite(lensFlareThreshold) || lensFlareThreshold < 0.0f ||
        lensFlareThreshold > 1.0f)
        return fail("lensFlareThreshold out of range");
    if (!std::isfinite(lensFlareHaloRadius) || lensFlareHaloRadius <= 0.0f)
        return fail("lensFlareHaloRadius invalid");
    if (lensFlareGhostCount < 0 || lensFlareGhostCount > 8)
        return fail("lensFlareGhostCount out of range");
    return true;
}

uint64_t MatrixSphereSettings::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    auto mixBool = [&](bool v) { mixHash(h, v ? 1.0f : 0.0f); };
    mixHash(h, sphereRadius);
    mixHash(h, sphereTransparency);
    mixHash(h, sphereEmissionIntensity);
    mixHash(h, sphereEmissionColor.x); mixHash(h, sphereEmissionColor.y);
    mixHash(h, sphereEmissionColor.z);
    mixHash(h, sphereRimIntensity);
    mixHash(h, sphereInternalIllumination);
    mixHash(h, sphereColor.x); mixHash(h, sphereColor.y); mixHash(h, sphereColor.z);

    mixHash(h, rainDepthDistribution);
    mixHash(h, rainDensity);
    mixHash(h, static_cast<float>(rainStreamCount));
    mixHash(h, static_cast<float>(rainCharsPerStream));
    mixHash(h, rainSpeed);
    mixHash(h, rainSpeedVariation);
    mixHash(h, rainStreamLength);
    mixHash(h, rainChangeInterval);
    mixHash(h, rainGlyphSize);
    mixHash(h, rainBrightness);
    h ^= rainSeed + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    mixHash(h, rainTrailIntensity);

    mixBool(glyphShadowsEnabled);
    mixHash(h, glyphShadowIntensity);
    mixHash(h, glyphShadowSoftness);
    mixHash(h, glyphShadowBias);
    mixHash(h, static_cast<float>(glyphShadowResolution));
    mixHash(h, glyphShadowOpacity);
    mixHash(h, glyphShadowDistance);
    mixHash(h, glyphShadowReceiverStrength);
    mixBool(glyphShadowOnShell);
    mixBool(glyphShadowBetweenSymbols);

    mixBool(lensFlareEnabled);
    mixHash(h, lensFlareIntensity);
    mixHash(h, lensFlareThreshold);
    mixHash(h, lensFlareHaloRadius);
    mixHash(h, lensFlareStreakIntensity);
    mixHash(h, lensFlareStreakLength);
    mixHash(h, lensFlareGhostIntensity);
    mixHash(h, static_cast<float>(lensFlareGhostCount));
    mixHash(h, lensFlareChromaticStrength);
    mixHash(h, lensFlareStarburstIntensity);
    mixHash(h, lensFlareOcclusionStrength);

    mixHash(h, cameraDistance);
    mixHash(h, cameraOrbitDegrees);
    mixHash(h, cameraPushIn);
    mixHash(h, cameraFovDegrees);
    return h;
}

void MatrixSphereSettings::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("sphereRadius"); w.number(sphereRadius);
    w.key("sphereTransparency"); w.number(sphereTransparency);
    w.key("sphereEmissionIntensity"); w.number(sphereEmissionIntensity);
    w.key("sphereEmissionColor"); writeVec3(w, sphereEmissionColor);
    w.key("sphereRimIntensity"); w.number(sphereRimIntensity);
    w.key("sphereInternalIllumination"); w.number(sphereInternalIllumination);
    w.key("sphereColor"); writeVec3(w, sphereColor);

    w.key("rainDepthDistribution"); w.number(rainDepthDistribution);
    w.key("rainDensity"); w.number(rainDensity);
    w.key("rainStreamCount"); w.integer(rainStreamCount);
    w.key("rainCharsPerStream"); w.integer(rainCharsPerStream);
    w.key("rainSpeed"); w.number(rainSpeed);
    w.key("rainSpeedVariation"); w.number(rainSpeedVariation);
    w.key("rainStreamLength"); w.number(rainStreamLength);
    w.key("rainChangeInterval"); w.number(rainChangeInterval);
    w.key("rainGlyphSize"); w.number(rainGlyphSize);
    w.key("rainBrightness"); w.number(rainBrightness);
    w.key("rainSeed"); w.integer(static_cast<long long>(rainSeed));
    w.key("rainTrailIntensity"); w.number(rainTrailIntensity);

    w.key("glyphShadowsEnabled"); w.boolean(glyphShadowsEnabled);
    w.key("glyphShadowIntensity"); w.number(glyphShadowIntensity);
    w.key("glyphShadowSoftness"); w.number(glyphShadowSoftness);
    w.key("glyphShadowBias"); w.number(glyphShadowBias);
    w.key("glyphShadowResolution"); w.integer(glyphShadowResolution);
    w.key("glyphShadowOpacity"); w.number(glyphShadowOpacity);
    w.key("glyphShadowDistance"); w.number(glyphShadowDistance);
    w.key("glyphShadowReceiverStrength"); w.number(glyphShadowReceiverStrength);
    w.key("glyphShadowOnShell"); w.boolean(glyphShadowOnShell);
    w.key("glyphShadowBetweenSymbols"); w.boolean(glyphShadowBetweenSymbols);

    w.key("lensFlareEnabled"); w.boolean(lensFlareEnabled);
    w.key("lensFlareIntensity"); w.number(lensFlareIntensity);
    w.key("lensFlareThreshold"); w.number(lensFlareThreshold);
    w.key("lensFlareHaloRadius"); w.number(lensFlareHaloRadius);
    w.key("lensFlareStreakIntensity"); w.number(lensFlareStreakIntensity);
    w.key("lensFlareStreakLength"); w.number(lensFlareStreakLength);
    w.key("lensFlareGhostIntensity"); w.number(lensFlareGhostIntensity);
    w.key("lensFlareGhostCount"); w.integer(lensFlareGhostCount);
    w.key("lensFlareChromaticStrength"); w.number(lensFlareChromaticStrength);
    w.key("lensFlareStarburstIntensity"); w.number(lensFlareStarburstIntensity);
    w.key("lensFlareOcclusionStrength"); w.number(lensFlareOcclusionStrength);

    w.key("cameraDistance"); w.number(cameraDistance);
    w.key("cameraOrbitDegrees"); w.number(cameraOrbitDegrees);
    w.key("cameraPushIn"); w.number(cameraPushIn);
    w.key("cameraFovDegrees"); w.number(cameraFovDegrees);
    w.endObject();
}

bool MatrixSphereSettings::readJson(const geojson::Value& node,
                                    MatrixSphereSettings& out,
                                    std::string* error) {
    out = MatrixSphereSettings{};
    if (!node.isObject()) {
        if (error) *error = "matrixSphere must be an object";
        return false;
    }
    out.sphereRadius = readFloat(node, "sphereRadius", out.sphereRadius);
    out.sphereTransparency = readFloat(node, "sphereTransparency", out.sphereTransparency);
    out.sphereEmissionIntensity =
        readFloat(node, "sphereEmissionIntensity", out.sphereEmissionIntensity);
    out.sphereEmissionColor =
        readVec3(node, "sphereEmissionColor", out.sphereEmissionColor);
    out.sphereRimIntensity =
        readFloat(node, "sphereRimIntensity", out.sphereRimIntensity);
    out.sphereInternalIllumination =
        readFloat(node, "sphereInternalIllumination", out.sphereInternalIllumination);
    out.sphereColor = readVec3(node, "sphereColor", out.sphereColor);

    out.rainDepthDistribution =
        readFloat(node, "rainDepthDistribution", out.rainDepthDistribution);
    out.rainDensity = readFloat(node, "rainDensity", out.rainDensity);
    out.rainStreamCount = readInt(node, "rainStreamCount", out.rainStreamCount);
    out.rainCharsPerStream =
        readInt(node, "rainCharsPerStream", out.rainCharsPerStream);
    out.rainSpeed = readFloat(node, "rainSpeed", out.rainSpeed);
    out.rainSpeedVariation =
        readFloat(node, "rainSpeedVariation", out.rainSpeedVariation);
    out.rainStreamLength =
        readFloat(node, "rainStreamLength", out.rainStreamLength);
    out.rainChangeInterval =
        readFloat(node, "rainChangeInterval", out.rainChangeInterval);
    out.rainGlyphSize = readFloat(node, "rainGlyphSize", out.rainGlyphSize);
    out.rainBrightness = readFloat(node, "rainBrightness", out.rainBrightness);
    out.rainSeed = readUInt(node, "rainSeed", out.rainSeed);
    out.rainTrailIntensity =
        readFloat(node, "rainTrailIntensity", out.rainTrailIntensity);

    out.glyphShadowsEnabled =
        readBool(node, "glyphShadowsEnabled", out.glyphShadowsEnabled);
    out.glyphShadowIntensity =
        readFloat(node, "glyphShadowIntensity", out.glyphShadowIntensity);
    out.glyphShadowSoftness =
        readFloat(node, "glyphShadowSoftness", out.glyphShadowSoftness);
    out.glyphShadowBias = readFloat(node, "glyphShadowBias", out.glyphShadowBias);
    out.glyphShadowResolution =
        readInt(node, "glyphShadowResolution", out.glyphShadowResolution);
    out.glyphShadowOpacity =
        readFloat(node, "glyphShadowOpacity", out.glyphShadowOpacity);
    out.glyphShadowDistance =
        readFloat(node, "glyphShadowDistance", out.glyphShadowDistance);
    out.glyphShadowReceiverStrength =
        readFloat(node, "glyphShadowReceiverStrength",
                  out.glyphShadowReceiverStrength);
    out.glyphShadowOnShell =
        readBool(node, "glyphShadowOnShell", out.glyphShadowOnShell);
    out.glyphShadowBetweenSymbols =
        readBool(node, "glyphShadowBetweenSymbols", out.glyphShadowBetweenSymbols);

    out.lensFlareEnabled =
        readBool(node, "lensFlareEnabled", out.lensFlareEnabled);
    out.lensFlareIntensity =
        readFloat(node, "lensFlareIntensity", out.lensFlareIntensity);
    out.lensFlareThreshold =
        readFloat(node, "lensFlareThreshold", out.lensFlareThreshold);
    out.lensFlareHaloRadius =
        readFloat(node, "lensFlareHaloRadius", out.lensFlareHaloRadius);
    out.lensFlareStreakIntensity =
        readFloat(node, "lensFlareStreakIntensity", out.lensFlareStreakIntensity);
    out.lensFlareStreakLength =
        readFloat(node, "lensFlareStreakLength", out.lensFlareStreakLength);
    out.lensFlareGhostIntensity =
        readFloat(node, "lensFlareGhostIntensity", out.lensFlareGhostIntensity);
    out.lensFlareGhostCount =
        readInt(node, "lensFlareGhostCount", out.lensFlareGhostCount);
    out.lensFlareChromaticStrength =
        readFloat(node, "lensFlareChromaticStrength",
                  out.lensFlareChromaticStrength);
    out.lensFlareStarburstIntensity =
        readFloat(node, "lensFlareStarburstIntensity",
                  out.lensFlareStarburstIntensity);
    out.lensFlareOcclusionStrength =
        readFloat(node, "lensFlareOcclusionStrength",
                  out.lensFlareOcclusionStrength);

    out.cameraDistance = readFloat(node, "cameraDistance", out.cameraDistance);
    out.cameraOrbitDegrees =
        readFloat(node, "cameraOrbitDegrees", out.cameraOrbitDegrees);
    out.cameraPushIn = readFloat(node, "cameraPushIn", out.cameraPushIn);
    out.cameraFovDegrees =
        readFloat(node, "cameraFovDegrees", out.cameraFovDegrees);
    out.clamp();
    return true;
}
