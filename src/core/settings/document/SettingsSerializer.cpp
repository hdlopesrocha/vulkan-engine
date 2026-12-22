#include "src/core/settings/document/SettingsSerializer.hpp"

#include <cmath>
#include <set>
#include <string>
#include <utility>

#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value jbool(bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    return v;
}

geojson::Value jnum(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value jstr(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}

void set(geojson::Value& object, const char* key, bool value) {
    documentJsonSetMember(object, key, jbool(value));
}
void set(geojson::Value& object, const char* key, int value) {
    documentJsonSetMember(object, key, jnum(static_cast<double>(value)));
}
void set(geojson::Value& object, const char* key, uint32_t value) {
    documentJsonSetMember(object, key, jnum(static_cast<double>(value)));
}
void set(geojson::Value& object, const char* key, float value) {
    documentJsonSetMember(object, key, jnum(static_cast<double>(value)));
}
void set(geojson::Value& object, const char* key, const std::string& value) {
    documentJsonSetMember(object, key, jstr(value));
}
void set(geojson::Value& object, const char* key, const char* value) {
    documentJsonSetMember(object, key, jstr(value ? value : ""));
}
void set(geojson::Value& object, const char* key, const glm::vec3& value) {
    documentJsonSetMember(object, key, documentJsonVec3(value));
}
void set(geojson::Value& object, const char* key, geojson::Value value) {
    documentJsonSetMember(object, key, std::move(value));
}

const char* grassModeName(Settings::GrassMode mode) {
    switch (mode) {
        case Settings::GrassMode::Bladed: return "bladed";
        case Settings::GrassMode::Sdf: return "sdf";
        case Settings::GrassMode::None:
        default: return "none";
    }
}
const char* uiThemeName(Settings::UiTheme theme) {
    return theme == Settings::UiTheme::Classic ? "classic" : "futuristic";
}
const char* proceduralQualityName(ProceduralSdfQuality quality) {
    switch (quality) {
        case ProceduralSdfQuality::Performance: return "performance";
        case ProceduralSdfQuality::Balanced: return "balanced";
        case ProceduralSdfQuality::HighQuality: return "high";
        case ProceduralSdfQuality::UltraQuality: return "ultra";
        case ProceduralSdfQuality::Count:
        default: return "balanced";
    }
}

geojson::Value serializeFoliageCardLod(const foliage::FoliageCardLod& lod) {
    geojson::Value out = jobject();
    set(out, "nearRanks", lod.nearRanks);
    set(out, "farRanks", lod.farRanks);
    set(out, "distance", lod.distance);
    return out;
}

geojson::Value serializeFoliage(const foliage::FoliageSettings& foliage) {
    geojson::Value out = jobject();
    set(out, "enabled", foliage.enabled);
    set(out, "density", foliage.density);
    set(out, "size", foliage.size);
    set(out, "sizeJitter", foliage.sizeJitter);
    set(out, "cardsPerCluster", foliage.cardsPerCluster);
    set(out, "leafTypeOverride", foliage.leafTypeOverride);
    set(out, "seed", foliage.seed);
    set(out, "cardLod", serializeFoliageCardLod(foliage.cardLod));
    set(out, "windStrength", foliage.windStrength);
    set(out, "flutterAmplitude", foliage.flutterAmplitude);
    set(out, "flutterFrequency", foliage.flutterFrequency);
    set(out, "branchSway", foliage.branchSway);
    set(out, "cullDistance", foliage.cullDistance);
    set(out, "alphaCutoff", foliage.alphaCutoff);
    set(out, "tint", foliage.tint);
    return out;
}

geojson::Value serializeSdfVegetation(const SdfVegetationSettings& v) {
    geojson::Value out = jobject();
    set(out, "enabled", v.enabled);
    set(out, "patchSize", v.patchSize);
    set(out, "heightScale", v.heightScale);
    set(out, "density", v.density);
    set(out, "windResponse", v.windResponse);
    set(out, "flowerProbability", v.flowerProbability);
    set(out, "smallPlantProbability", v.smallPlantProbability);
    set(out, "maxPatches", v.maxPatches);
    set(out, "sdfLeaves", v.sdfLeaves);
    set(out, "leafDensity", v.leafDensity);
    set(out, "leafWindResponse", v.leafWindResponse);
    return out;
}

geojson::Value serializeWindParticles(const WindParticlesSettings& p) {
    geojson::Value out = jobject();
    set(out, "particleCount", p.particleCount);
    set(out, "trailDuration", p.trailDuration);
    set(out, "colorSpeedMax", p.colorSpeedMax);
    set(out, "opacity", p.opacity);
    set(out, "lineWidth", p.lineWidth);
    set(out, "spawnNearDistance", p.spawnNearDistance);
    set(out, "spawnFarDistance", p.spawnFarDistance);
    return out;
}

geojson::Value serializeWindRaymarch(const WindRaymarchSettings& p) {
    geojson::Value out = jobject();
    set(out, "targetSpeed", p.targetSpeed);
    set(out, "maxDistance", p.maxDistance);
    set(out, "steps", p.steps);
    set(out, "opacity", p.opacity);
    return out;
}

geojson::Value serializeVolumetricSunlight(const VolumetricSunlightSettings& s) {
    geojson::Value out = jobject();
    set(out, "enabled", s.enabled);
    set(out, "crepuscular", s.crepuscular);
    set(out, "intensity", s.intensity);
    set(out, "scattering", s.scattering);
    set(out, "maxDistance", s.maxDistance);
    set(out, "density", s.density);
    set(out, "resolutionScale", s.resolutionScale);
    set(out, "samples", s.samples);
    set(out, "earlyOutTransmittance", s.earlyOutTransmittance);
    set(out, "sunScattering", s.sunScattering);
    set(out, "sunShadows", s.sunShadows);
    set(out, "shadowMaxDistance", s.shadowMaxDistance);
    set(out, "shadowSoftness", s.shadowSoftness);
    set(out, "shadowSteps", s.shadowSteps);
    set(out, "shadowCellSize", s.shadowCellSize);
    set(out, "shaftIntensity", s.shaftIntensity);
    set(out, "shaftContrast", s.shaftContrast);
    set(out, "shaftAnisotropy", s.shaftAnisotropy);
    set(out, "rayleigh", s.rayleigh);
    set(out, "mie", s.mie);
    set(out, "mieAnisotropy", s.mieAnisotropy);
    set(out, "forwardScattering", s.forwardScattering);
    set(out, "backwardScattering", s.backwardScattering);
    set(out, "color", s.color);
    set(out, "homogeneousFog", s.homogeneousFog);
    set(out, "scaleHeight", s.scaleHeight);
    set(out, "referenceAltitude", s.referenceAltitude);
    set(out, "localDensity", s.localDensity);
    set(out, "localRange", s.localRange);
    set(out, "cloudShadows", s.cloudShadows);
    set(out, "cloudShadowStrength", s.cloudShadowStrength);
    set(out, "temporalEnabled", s.temporalEnabled);
    set(out, "temporalHistory", s.temporalHistory);
    set(out, "depthRejection", s.depthRejection);
    set(out, "debugView", std::string(volumetricDebugViewName(s.debugView)));
    return out;
}

geojson::Value serializeProceduralSdf(const ProceduralSdfSettings& p) {
    geojson::Value out = jobject();
    set(out, "quality", proceduralQualityName(p.quality));
    set(out, "geometryDetail", p.geometryDetail);
    set(out, "shadingDetail", p.shadingDetail);
    set(out, "noiseOctaves", p.noiseOctaves);
    set(out, "pebbleCandidateRadius", p.pebbleCandidateRadius);
    set(out, "lodFilter", p.lodFilter);
    set(out, "evaluationBudget", p.evaluationBudget);
    return out;
}

bool readBool(const geojson::Value& obj, const char* key, bool& out,
              const char* context, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (node->type != geojson::Value::Type::Bool) {
        if (error) *error = std::string(context) + "." + key + " must be a bool";
        return false;
    }
    out = node->boolean;
    return true;
}

bool readNumber(const geojson::Value& obj, const char* key, double lo,
                double hi, double& out, const char* context,
                std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (!documentJsonIsFiniteNumber(*node)) {
        if (error) *error = std::string(context) + "." + key +
                            " must be a finite number";
        return false;
    }
    if (node->number < lo || node->number > hi) {
        if (error) *error = std::string(context) + "." + key +
                            " is out of range";
        return false;
    }
    out = node->number;
    return true;
}

bool readInt(const geojson::Value& obj, const char* key, int lo, int hi,
             int& out, const char* context, std::string* error) {
    double value = 0.0;
    if (!readNumber(obj, key, -9.0e15, 9.0e15, value, context, error))
        return false;
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (std::floor(value) != value || value < lo || value > hi) {
        if (error) *error = std::string(context) + "." + key +
                            " must be an integer in range";
        return false;
    }
    out = static_cast<int>(value);
    return true;
}

bool readUInt32(const geojson::Value& obj, const char* key, uint32_t& out,
                const char* context, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (!documentJsonIsFiniteNumber(*node) || node->number < 0.0 ||
        node->number > 4294967295.0 ||
        std::floor(node->number) != node->number) {
        if (error) *error = std::string(context) + "." + key +
                            " must be an unsigned 32-bit integer";
        return false;
    }
    out = static_cast<uint32_t>(node->number);
    return true;
}

bool readFloatRange(const geojson::Value& obj, const char* key, float lo,
                    float hi, float& out, const char* context,
                    std::string* error) {
    double value = 0.0;
    if (!readNumber(obj, key, lo, hi, value, context, error)) return false;
    if (documentJsonMember(obj, key)) out = static_cast<float>(value);
    return true;
}

bool readVec3(const geojson::Value& obj, const char* key, glm::vec3& out,
              const char* context, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (!documentJsonReadVec3(node, out)) {
        if (error) *error = std::string(context) + "." + key +
                            " must be a [x,y,z] number array";
        return false;
    }
    return true;
}

bool readString(const geojson::Value& obj, const char* key, std::string& out,
                const char* context, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (node->type != geojson::Value::Type::String) {
        if (error) *error = std::string(context) + "." + key +
                            " must be a string";
        return false;
    }
    out = node->string;
    return true;
}

bool applyFoliageCardLodJson(const geojson::Value& node,
                             foliage::FoliageCardLod& out,
                             const char* context, std::string* error) {
    if (!node.isObject()) {
        if (error) *error = std::string(context) + " must be an object";
        return false;
    }
    return readInt(node, "nearRanks", 1, 16, out.nearRanks, context, error) &&
           readInt(node, "farRanks", 1, 16, out.farRanks, context, error) &&
           readFloatRange(node, "distance", -1.0e6f, 1.0e6f, out.distance,
                          context, error);
}

bool applyFoliageJson(const geojson::Value& node, foliage::FoliageSettings& out,
                      const char* context, std::string* error) {
    if (!node.isObject()) {
        if (error) *error = std::string(context) + " must be an object";
        return false;
    }
    if (!readBool(node, "enabled", out.enabled, context, error) ||
        !readFloatRange(node, "density", 0.0f, 1.0f, out.density, context, error) ||
        !readFloatRange(node, "size", 0.0f, 4.0f, out.size, context, error) ||
        !readFloatRange(node, "sizeJitter", 0.0f, 1.0f, out.sizeJitter, context, error) ||
        !readInt(node, "cardsPerCluster", 1, 32, out.cardsPerCluster, context, error) ||
        !readInt(node, "leafTypeOverride", -1, 32, out.leafTypeOverride, context, error) ||
        !readUInt32(node, "seed", out.seed, context, error) ||
        !readFloatRange(node, "windStrength", 0.0f, 100.0f, out.windStrength, context, error) ||
        !readFloatRange(node, "flutterAmplitude", 0.0f, 10.0f, out.flutterAmplitude, context, error) ||
        !readFloatRange(node, "flutterFrequency", 0.0f, 100.0f, out.flutterFrequency, context, error) ||
        !readFloatRange(node, "branchSway", 0.0f, 10.0f, out.branchSway, context, error) ||
        !readFloatRange(node, "cullDistance", 0.0f, 1.0e7f, out.cullDistance, context, error) ||
        !readFloatRange(node, "alphaCutoff", 0.0f, 1.0f, out.alphaCutoff, context, error) ||
        !readVec3(node, "tint", out.tint, context, error)) {
        return false;
    }
    if (const geojson::Value* cardLod = documentJsonMember(node, "cardLod")) {
        if (!applyFoliageCardLodJson(*cardLod, out.cardLod, context, error))
            return false;
    }
    return true;
}

bool applySdfVegetationJson(const geojson::Value& node,
                            SdfVegetationSettings& out, const char* context,
                            std::string* error) {
    if (!node.isObject()) {
        if (error) *error = std::string(context) + " must be an object";
        return false;
    }
    return readBool(node, "enabled", out.enabled, context, error) &&
           readFloatRange(node, "patchSize", 0.5f, 12.0f, out.patchSize, context, error) &&
           readFloatRange(node, "heightScale", 0.35f, 1.0f, out.heightScale, context, error) &&
           readFloatRange(node, "density", 0.0f, 1.0f, out.density, context, error) &&
           readFloatRange(node, "windResponse", 0.0f, 1.5f, out.windResponse, context, error) &&
           readFloatRange(node, "flowerProbability", 0.0f, 0.5f,
                          out.flowerProbability, context, error) &&
           readFloatRange(node, "smallPlantProbability", 0.0f, 0.5f,
                          out.smallPlantProbability, context, error) &&
           readInt(node, "maxPatches", 0, 1000000, out.maxPatches, context, error) &&
           readBool(node, "sdfLeaves", out.sdfLeaves, context, error) &&
           readFloatRange(node, "leafDensity", 0.0f, 1.0f, out.leafDensity, context, error) &&
           readFloatRange(node, "leafWindResponse", 0.0f, 1.5f,
                          out.leafWindResponse, context, error);
}

bool applyWindParticlesJson(const geojson::Value& node,
                            WindParticlesSettings& out, const char* context,
                            std::string* error) {
    if (!node.isObject()) {
        if (error) *error = std::string(context) + " must be an object";
        return false;
    }
    return readInt(node, "particleCount", 0, 2000, out.particleCount, context, error) &&
           readFloatRange(node, "trailDuration", 0.05f, 8.0f, out.trailDuration, context, error) &&
           readFloatRange(node, "colorSpeedMax", 0.1f, 256.0f, out.colorSpeedMax, context, error) &&
           readFloatRange(node, "opacity", 0.0f, 1.0f, out.opacity, context, error) &&
           readFloatRange(node, "lineWidth", 0.5f, 16.0f, out.lineWidth, context, error) &&
           readFloatRange(node, "spawnNearDistance", 0.0f, 1.0e6f, out.spawnNearDistance, context, error) &&
           readFloatRange(node, "spawnFarDistance", 0.0f, 1.0e6f, out.spawnFarDistance, context, error);
}

bool applyWindRaymarchJson(const geojson::Value& node,
                           WindRaymarchSettings& out, const char* context,
                           std::string* error) {
    if (!node.isObject()) {
        if (error) *error = std::string(context) + " must be an object";
        return false;
    }
    return readFloatRange(node, "targetSpeed", 0.0f, 1000.0f, out.targetSpeed, context, error) &&
           readFloatRange(node, "maxDistance", 1.0f, 1.0e6f, out.maxDistance, context, error) &&
           readInt(node, "steps", 8, 128, out.steps, context, error) &&
           readFloatRange(node, "opacity", 0.0f, 1.0f, out.opacity, context, error);
}

bool applyVolumetricSunlightJson(const geojson::Value& node,
                                 VolumetricSunlightSettings& out,
                                 const char* context, std::string* error) {
    if (!node.isObject()) {
        if (error) *error = std::string(context) + " must be an object";
        return false;
    }
    if (!readBool(node, "enabled", out.enabled, context, error) ||
        !readBool(node, "crepuscular", out.crepuscular, context, error) ||
        !readFloatRange(node, "intensity", 0.0f, 5.0f, out.intensity, context, error) ||
        !readFloatRange(node, "scattering", 0.0f, 4.0f, out.scattering, context, error) ||
        !readFloatRange(node, "maxDistance", 10.0f, 30000.0f, out.maxDistance, context, error) ||
        !readFloatRange(node, "density", 0.0f, 0.2f, out.density, context, error) ||
        !readFloatRange(node, "resolutionScale", 0.25f, 1.0f, out.resolutionScale, context, error) ||
        !readInt(node, "samples", 8, 128, out.samples, context, error) ||
        !readFloatRange(node, "earlyOutTransmittance", 0.0f, 0.2f,
                        out.earlyOutTransmittance, context, error) ||
        !readFloatRange(node, "sunScattering", 0.0f, 8.0f, out.sunScattering, context, error) ||
        !readBool(node, "sunShadows", out.sunShadows, context, error) ||
        !readFloatRange(node, "shadowMaxDistance", 0.0f, 10000.0f,
                        out.shadowMaxDistance, context, error) ||
        !readFloatRange(node, "shadowSoftness", 0.0f, 100.0f,
                        out.shadowSoftness, context, error) ||
        !readInt(node, "shadowSteps", 1, 256, out.shadowSteps, context, error) ||
        !readFloatRange(node, "shadowCellSize", 0.0f, 100.0f,
                        out.shadowCellSize, context, error) ||
        !readFloatRange(node, "shaftIntensity", 0.0f, 8.0f,
                        out.shaftIntensity, context, error) ||
        !readFloatRange(node, "shaftContrast", 0.1f, 8.0f,
                        out.shaftContrast, context, error) ||
        !readFloatRange(node, "shaftAnisotropy", -0.95f, 0.95f,
                        out.shaftAnisotropy, context, error) ||
        !readFloatRange(node, "rayleigh", 0.0f, 4.0f, out.rayleigh, context, error) ||
        !readFloatRange(node, "mie", 0.0f, 4.0f, out.mie, context, error) ||
        !readFloatRange(node, "mieAnisotropy", -0.95f, 0.95f,
                        out.mieAnisotropy, context, error) ||
        !readFloatRange(node, "forwardScattering", 0.0f, 4.0f,
                        out.forwardScattering, context, error) ||
        !readFloatRange(node, "backwardScattering", 0.0f, 4.0f,
                        out.backwardScattering, context, error) ||
        !readVec3(node, "color", out.color, context, error) ||
        !readFloatRange(node, "homogeneousFog", 0.0f, 0.05f,
                        out.homogeneousFog, context, error) ||
        !readFloatRange(node, "scaleHeight", 1.0f, 20000.0f,
                        out.scaleHeight, context, error) ||
        !readFloatRange(node, "referenceAltitude", -1000.0f, 6000.0f,
                        out.referenceAltitude, context, error) ||
        !readFloatRange(node, "localDensity", 0.0f, 0.05f,
                        out.localDensity, context, error) ||
        !readFloatRange(node, "localRange", 1.0f, 5000.0f,
                        out.localRange, context, error) ||
        !readBool(node, "cloudShadows", out.cloudShadows, context, error) ||
        !readFloatRange(node, "cloudShadowStrength", 0.0f, 2.0f,
                        out.cloudShadowStrength, context, error) ||
        !readBool(node, "temporalEnabled", out.temporalEnabled, context, error) ||
        !readFloatRange(node, "temporalHistory", 0.0f, 0.97f,
                        out.temporalHistory, context, error) ||
        !readFloatRange(node, "depthRejection", 0.0f, 0.5f,
                        out.depthRejection, context, error)) {
        return false;
    }
    if (const geojson::Value* debugNode = documentJsonMember(node, "debugView")) {
        if (debugNode->type != geojson::Value::Type::String) {
            if (error) *error = std::string(context) + ".debugView must be a string";
            return false;
        }
        bool found = false;
        for (int i = 0; i < kVolumetricDebugViewCount; ++i) {
            const auto view = static_cast<VolumetricDebugView>(i);
            if (debugNode->string == volumetricDebugViewName(view)) {
                out.debugView = view;
                found = true;
                break;
            }
        }
        if (!found) {
            if (error) *error = std::string(context) + ".debugView is invalid";
            return false;
        }
    }
    // Validate color channels too (readVec3 only checks finiteness/shape).
    if (out.color.r < 0.0f || out.color.r > 4.0f ||
        out.color.g < 0.0f || out.color.g > 4.0f ||
        out.color.b < 0.0f || out.color.b > 4.0f) {
        if (error) *error = std::string(context) + ".color channels must be in [0,4]";
        return false;
    }
    return true;
}

bool applyProceduralSdfJson(const geojson::Value& node,
                            ProceduralSdfSettings& out, const char* context,
                            std::string* error) {
    if (!node.isObject()) {
        if (error) *error = std::string(context) + " must be an object";
        return false;
    }
    if (const geojson::Value* q = documentJsonMember(node, "quality")) {
        if (q->type != geojson::Value::Type::String) {
            if (error) *error = std::string(context) +
                                ".quality must be a string";
            return false;
        }
        if (q->string == "performance") out.quality = ProceduralSdfQuality::Performance;
        else if (q->string == "balanced") out.quality = ProceduralSdfQuality::Balanced;
        else if (q->string == "high") out.quality = ProceduralSdfQuality::HighQuality;
        else if (q->string == "ultra") out.quality = ProceduralSdfQuality::UltraQuality;
        else {
            if (error) *error = std::string(context) +
                                ".quality must be performance|balanced|high|ultra";
            return false;
        }
    }
    return readFloatRange(node, "geometryDetail", 0.0f, 4.0f, out.geometryDetail, context, error) &&
           readFloatRange(node, "shadingDetail", 0.0f, 4.0f, out.shadingDetail, context, error) &&
           readInt(node, "noiseOctaves", 1, 5, out.noiseOctaves, context, error) &&
           readInt(node, "pebbleCandidateRadius", 0, 1, out.pebbleCandidateRadius, context, error) &&
           readFloatRange(node, "lodFilter", 0.0f, 1.0f, out.lodFilter, context, error) &&
           readInt(node, "evaluationBudget", 1, 2, out.evaluationBudget, context, error);
}

} // namespace

geojson::Value serializeSettings(const Settings& s) {
    geojson::Value out = jobject();
    set(out, "uiTheme", std::string(uiThemeName(s.uiTheme)));
    set(out, "enableShadows", s.enableShadows);
    set(out, "enableReflections", s.enableReflections);
    set(out, "enableRefractions", s.enableRefractions);
    set(out, "diffuseGIEnabled", s.diffuseGIEnabled);
    set(out, "diffuseGISamples", s.diffuseGISamples);
    set(out, "diffuseGISteps", s.diffuseGISteps);
    set(out, "diffuseGIDistance", s.diffuseGIDistance);
    set(out, "diffuseGIIntensity", s.diffuseGIIntensity);
    set(out, "shadowSoftness", s.shadowSoftness);
    set(out, "shadowMaxDistance", s.shadowMaxDistance);
    set(out, "shadowMaxSteps", s.shadowMaxSteps);
    set(out, "cloudsEnabled", s.cloudsEnabled);
    set(out, "vegetationEnabled", s.vegetationEnabled);
    set(out, "corkTreesEnabled", s.corkTreesEnabled);
    set(out, "eucalyptusTreesEnabled", s.eucalyptusTreesEnabled);
    set(out, "pineTreesEnabled", s.pineTreesEnabled);
    set(out, "windParticlesEnabled", s.windParticlesEnabled);
    set(out, "windParticles", serializeWindParticles(s.windParticles));
    set(out, "windRaymarchEnabled", s.windRaymarchEnabled);
    set(out, "windRaymarch", serializeWindRaymarch(s.windRaymarch));
    set(out, "volumetricSunlight", serializeVolumetricSunlight(s.volumetricSunlight));
    set(out, "foliage", serializeFoliage(s.foliage));
    set(out, "sdfVegetation", serializeSdfVegetation(s.sdfVegetation));
    set(out, "grassMode", std::string(grassModeName(s.grassMode)));
    set(out, "raycastPixelSize", s.raycastPixelSize);
    set(out, "sdfMaxSteps", s.sdfMaxSteps);
    set(out, "sdfSmokeSamples", s.sdfSmokeSamples);
    set(out, "rayMarchingEnabled", s.rayMarchingEnabled);
    set(out, "normalMappingEnabled", s.normalMappingEnabled);
    set(out, "roughnessEnabled", s.roughnessEnabled);
    set(out, "aoEnabled", s.aoEnabled);
    set(out, "dropletsEnabled", s.dropletsEnabled);
    set(out, "dropletCount", s.dropletCount);
    set(out, "dropletSpawnRadius", s.dropletSpawnRadius);
    set(out, "dropletSpawnHeight", s.dropletSpawnHeight);
    set(out, "dropletRadius", s.dropletRadius);
    set(out, "dropletResetSeconds", s.dropletResetSeconds);
    set(out, "dropletGravity", s.dropletGravity);
    set(out, "dropletRestitution", s.dropletRestitution);
    set(out, "dropletFriction", s.dropletFriction);
    set(out, "dropletDamping", s.dropletDamping);
    set(out, "dropletIor", s.dropletIor);
    set(out, "dropletSolverIterations", s.dropletSolverIterations);
    set(out, "dropletSubsteps", s.dropletSubsteps);
    set(out, "dropletStats", s.dropletStats);
    set(out, "serveScene", s.serveScene);
    set(out, "serveScenePort", s.serveScenePort);
    set(out, "showBoundingBoxes", s.showBoundingBoxes);
    set(out, "showSDFDebug", s.showSDFDebug);
    set(out, "debugMode", s.debugMode);
    set(out, "triplanarThreshold", s.triplanarThreshold);
    set(out, "triplanarExponent", s.triplanarExponent);
    set(out, "reservedLegacySurfaceMappingMode", s.reservedLegacySurfaceMappingMode);
    set(out, "sdfMappingSeedSpacing", s.sdfMappingSeedSpacing);
    set(out, "sdfMappingMaxPatchRadius", s.sdfMappingMaxPatchRadius);
    set(out, "sdfMappingIntegrationSteps", s.sdfMappingIntegrationSteps);
    set(out, "sdfMappingCurvatureAware", s.sdfMappingCurvatureAware);
    set(out, "sdfMappingBlendWidth", s.sdfMappingBlendWidth);
    set(out, "sdfMappingMaxConnections", s.sdfMappingMaxConnections);
    set(out, "splineMappingRadialCurves", s.splineMappingRadialCurves);
    set(out, "splineMappingRadialStep", s.splineMappingRadialStep);
    set(out, "splineMappingMaxRadius", s.splineMappingMaxRadius);
    set(out, "splineMappingMaxRadialSteps", s.splineMappingMaxRadialSteps);
    set(out, "splineMappingNormalAlignment", s.splineMappingNormalAlignment);
    set(out, "splineMappingHolonomyStrength", s.splineMappingHolonomyStrength);
    set(out, "splineMappingSampleDensity", s.splineMappingSampleDensity);
    set(out, "splineMappingOverlapBlend", s.splineMappingOverlapBlend);
    set(out, "lodBias", s.lodBias);
    set(out, "maxTargetLod", s.maxTargetLod);
    set(out, "tessellationEnabled", s.tessellationEnabled);
    set(out, "octreeRaymarchScreenEps", s.octreeRaymarchScreenEps);
    set(out, "octreeRaymarchLodPixels", s.octreeRaymarchLodPixels);
    set(out, "octreeRaymarchLodFullDist", s.octreeRaymarchLodFullDist);
    set(out, "octreeRaymarchLodFarDist", s.octreeRaymarchLodFarDist);
    set(out, "displacementEnabled", s.displacementEnabled);
    set(out, "displacementAOEnabled", s.displacementAOEnabled);
    set(out, "tessellationFactor", s.tessellationFactor);
    set(out, "tessMaxDistance", s.tessMaxDistance);
    set(out, "tessMinDistance", s.tessMinDistance);
    set(out, "nearPlane", s.nearPlane);
    set(out, "farPlane", s.farPlane);
    set(out, "infiniteTerrainEnabled", s.infiniteTerrainEnabled);
    set(out, "infiniteTerrainRadius", s.infiniteTerrainRadius);
    set(out, "impostorDistance", s.impostorDistance);
    set(out, "vegetationRenderScale", s.vegetationRenderScale);
    set(out, "textureArraySize", s.textureArraySize);
    set(out, "proceduralSdf", serializeProceduralSdf(s.proceduralSdf));
    set(out, "rayTransportMode", s.rayTransportMode);
    set(out, "rayTransportMediumSteps", s.rayTransportMediumSteps);
    set(out, "rayTransportContributionEpsilon", s.rayTransportContributionEpsilon);
    set(out, "proceduralVirtualOctreeEnabled", s.proceduralVirtualOctreeEnabled);
    set(out, "proceduralVirtualSharedCache", s.proceduralVirtualSharedCache);
    set(out, "proceduralVirtualMaxDepth", s.proceduralVirtualMaxDepth);
    set(out, "proceduralVirtualMaxNodes", s.proceduralVirtualMaxNodes);
    set(out, "proceduralVirtualMinCellSize", s.proceduralVirtualMinCellSize);
    set(out, "proceduralVirtualStrategy", s.proceduralVirtualStrategy);
    set(out, "proceduralVirtualStats", s.proceduralVirtualStats);
    return out;
}

bool applySettingsJson(const geojson::Value& node, Settings& s,
                       std::string* error, geojson::Value* extraFields) {
    if (!node.isObject()) {
        if (error) *error = "settings must be a JSON object";
        return false;
    }
    const char* ctx = "settings";
    std::string theme = uiThemeName(s.uiTheme);
    if (!readString(node, "uiTheme", theme, ctx, error)) return false;
    if (theme == "classic") s.uiTheme = Settings::UiTheme::Classic;
    else if (theme == "futuristic") s.uiTheme = Settings::UiTheme::Futuristic;
    else {
        if (error) *error = "settings.uiTheme must be classic|futuristic";
        return false;
    }
    std::string grass = grassModeName(s.grassMode);
    if (!readString(node, "grassMode", grass, ctx, error)) return false;
    if (grass == "sdf") s.grassMode = Settings::GrassMode::Sdf;
    else if (grass == "bladed") s.grassMode = Settings::GrassMode::Bladed;
    else if (grass == "none") s.grassMode = Settings::GrassMode::None;
    else {
        if (error) *error = "settings.grassMode must be sdf|bladed|none";
        return false;
    }
    if (!readBool(node, "enableShadows", s.enableShadows, ctx, error) ||
        !readBool(node, "enableReflections", s.enableReflections, ctx, error) ||
        !readBool(node, "enableRefractions", s.enableRefractions, ctx, error) ||
        !readBool(node, "diffuseGIEnabled", s.diffuseGIEnabled, ctx, error) ||
        !readInt(node, "diffuseGISamples", 1, 16, s.diffuseGISamples, ctx, error) ||
        !readInt(node, "diffuseGISteps", 8, 128, s.diffuseGISteps, ctx, error) ||
        !readFloatRange(node, "diffuseGIDistance", 0.0f, 1.0e5f, s.diffuseGIDistance, ctx, error) ||
        !readFloatRange(node, "diffuseGIIntensity", 0.0f, 100.0f, s.diffuseGIIntensity, ctx, error) ||
        !readFloatRange(node, "shadowSoftness", 0.0f, 1000.0f, s.shadowSoftness, ctx, error) ||
        !readFloatRange(node, "shadowMaxDistance", 0.0f, 1.0e6f, s.shadowMaxDistance, ctx, error) ||
        !readInt(node, "shadowMaxSteps", 1, 256, s.shadowMaxSteps, ctx, error) ||
        !readBool(node, "cloudsEnabled", s.cloudsEnabled, ctx, error) ||
        !readBool(node, "vegetationEnabled", s.vegetationEnabled, ctx, error) ||
        !readBool(node, "corkTreesEnabled", s.corkTreesEnabled, ctx, error) ||
        !readBool(node, "eucalyptusTreesEnabled", s.eucalyptusTreesEnabled, ctx, error) ||
        !readBool(node, "pineTreesEnabled", s.pineTreesEnabled, ctx, error) ||
        !readBool(node, "windParticlesEnabled", s.windParticlesEnabled, ctx, error) ||
        !readBool(node, "windRaymarchEnabled", s.windRaymarchEnabled, ctx, error) ||
        !readInt(node, "raycastPixelSize", 1, 8, s.raycastPixelSize, ctx, error) ||
        !readInt(node, "sdfMaxSteps", 16, 256, s.sdfMaxSteps, ctx, error) ||
        !readInt(node, "sdfSmokeSamples", 4, 12, s.sdfSmokeSamples, ctx, error) ||
        !readBool(node, "rayMarchingEnabled", s.rayMarchingEnabled, ctx, error) ||
        !readBool(node, "normalMappingEnabled", s.normalMappingEnabled, ctx, error) ||
        !readBool(node, "roughnessEnabled", s.roughnessEnabled, ctx, error) ||
        !readBool(node, "aoEnabled", s.aoEnabled, ctx, error) ||
        !readBool(node, "dropletsEnabled", s.dropletsEnabled, ctx, error) ||
        !readInt(node, "dropletCount", 1, 8192, s.dropletCount, ctx, error) ||
        !readFloatRange(node, "dropletSpawnRadius", 1.0f, 1.0e5f, s.dropletSpawnRadius, ctx, error) ||
        !readFloatRange(node, "dropletSpawnHeight", 0.0f, 1.0e6f, s.dropletSpawnHeight, ctx, error) ||
        !readFloatRange(node, "dropletRadius", 0.01f, 10000.0f, s.dropletRadius, ctx, error) ||
        !readFloatRange(node, "dropletResetSeconds", 0.1f, 3600.0f, s.dropletResetSeconds, ctx, error) ||
        !readFloatRange(node, "dropletGravity", 0.0f, 1000.0f, s.dropletGravity, ctx, error) ||
        !readFloatRange(node, "dropletRestitution", 0.0f, 1.0f, s.dropletRestitution, ctx, error) ||
        !readFloatRange(node, "dropletFriction", 0.0f, 2.0f, s.dropletFriction, ctx, error) ||
        !readFloatRange(node, "dropletDamping", 0.0f, 10.0f, s.dropletDamping, ctx, error) ||
        !readFloatRange(node, "dropletIor", 1.0f, 4.0f, s.dropletIor, ctx, error) ||
        !readInt(node, "dropletSolverIterations", 1, 32, s.dropletSolverIterations, ctx, error) ||
        !readInt(node, "dropletSubsteps", 1, 16, s.dropletSubsteps, ctx, error) ||
        !readBool(node, "dropletStats", s.dropletStats, ctx, error) ||
        !readBool(node, "serveScene", s.serveScene, ctx, error) ||
        !readInt(node, "serveScenePort", 1024, 65535, s.serveScenePort, ctx, error) ||
        !readBool(node, "showBoundingBoxes", s.showBoundingBoxes, ctx, error) ||
        !readBool(node, "showSDFDebug", s.showSDFDebug, ctx, error) ||
        !readInt(node, "debugMode", 0, 10000, s.debugMode, ctx, error) ||
        !readFloatRange(node, "triplanarThreshold", 0.0f, 1.0f, s.triplanarThreshold, ctx, error) ||
        !readFloatRange(node, "triplanarExponent", 0.0f, 100.0f, s.triplanarExponent, ctx, error) ||
        !readUInt32(node, "reservedLegacySurfaceMappingMode",
                    s.reservedLegacySurfaceMappingMode, ctx, error) ||
        !readFloatRange(node, "sdfMappingSeedSpacing", 0.1f, 10000.0f,
                        s.sdfMappingSeedSpacing, ctx, error) ||
        !readFloatRange(node, "sdfMappingMaxPatchRadius", 0.1f, 10000.0f,
                        s.sdfMappingMaxPatchRadius, ctx, error) ||
        !readInt(node, "sdfMappingIntegrationSteps", 4, 64,
                 s.sdfMappingIntegrationSteps, ctx, error) ||
        !readBool(node, "sdfMappingCurvatureAware", s.sdfMappingCurvatureAware, ctx, error) ||
        !readFloatRange(node, "sdfMappingBlendWidth", 0.01f, 1000.0f,
                        s.sdfMappingBlendWidth, ctx, error) ||
        !readInt(node, "sdfMappingMaxConnections", 1, 8,
                 s.sdfMappingMaxConnections, ctx, error) ||
        !readInt(node, "splineMappingRadialCurves", 4, 32,
                 s.splineMappingRadialCurves, ctx, error) ||
        !readFloatRange(node, "splineMappingRadialStep", 0.01f, 1000.0f,
                        s.splineMappingRadialStep, ctx, error) ||
        !readFloatRange(node, "splineMappingMaxRadius", 0.1f, 10000.0f,
                        s.splineMappingMaxRadius, ctx, error) ||
        !readInt(node, "splineMappingMaxRadialSteps", 1, 16,
                 s.splineMappingMaxRadialSteps, ctx, error) ||
        !readFloatRange(node, "splineMappingNormalAlignment", 0.0f, 1.0f,
                        s.splineMappingNormalAlignment, ctx, error) ||
        !readFloatRange(node, "splineMappingHolonomyStrength", 0.0f, 1.0f,
                        s.splineMappingHolonomyStrength, ctx, error) ||
        !readFloatRange(node, "splineMappingSampleDensity", 0.25f, 4.0f,
                        s.splineMappingSampleDensity, ctx, error) ||
        !readFloatRange(node, "splineMappingOverlapBlend", 0.01f, 1000.0f,
                        s.splineMappingOverlapBlend, ctx, error) ||
        !readFloatRange(node, "lodBias", 0.0f, 64.0f, s.lodBias, ctx, error) ||
        !readInt(node, "maxTargetLod", 0, 24, s.maxTargetLod, ctx, error) ||
        !readBool(node, "tessellationEnabled", s.tessellationEnabled, ctx, error) ||
        !readFloatRange(node, "octreeRaymarchScreenEps", 0.0f, 16.0f,
                        s.octreeRaymarchScreenEps, ctx, error) ||
        !readFloatRange(node, "octreeRaymarchLodPixels", 0.1f, 256.0f,
                        s.octreeRaymarchLodPixels, ctx, error) ||
        !readFloatRange(node, "octreeRaymarchLodFullDist", 0.0f, 1.0e6f,
                        s.octreeRaymarchLodFullDist, ctx, error) ||
        !readFloatRange(node, "octreeRaymarchLodFarDist", 0.0f, 1.0e6f,
                        s.octreeRaymarchLodFarDist, ctx, error) ||
        !readBool(node, "displacementEnabled", s.displacementEnabled, ctx, error) ||
        !readBool(node, "displacementAOEnabled", s.displacementAOEnabled, ctx, error) ||
        !readFloatRange(node, "tessellationFactor", 0.0f, 64.0f,
                        s.tessellationFactor, ctx, error) ||
        !readFloatRange(node, "tessMaxDistance", 0.0f, 1.0e5f,
                        s.tessMaxDistance, ctx, error) ||
        !readFloatRange(node, "tessMinDistance", 0.0f, 1.0e5f,
                        s.tessMinDistance, ctx, error) ||
        !readFloatRange(node, "nearPlane", 1.0e-5f, 1000.0f, s.nearPlane, ctx, error) ||
        !readFloatRange(node, "farPlane", 1.0f, 1.0e7f, s.farPlane, ctx, error) ||
        !readBool(node, "infiniteTerrainEnabled", s.infiniteTerrainEnabled, ctx, error) ||
        !readFloatRange(node, "infiniteTerrainRadius", 128.0f, 32768.0f,
                        s.infiniteTerrainRadius, ctx, error) ||
        !readFloatRange(node, "impostorDistance", 0.0f, 5000.0f,
                        s.impostorDistance, ctx, error) ||
        !readFloatRange(node, "vegetationRenderScale", 0.25f, 1.0f,
                        s.vegetationRenderScale, ctx, error) ||
        !readInt(node, "textureArraySize", 256, 4096, s.textureArraySize, ctx, error) ||
        !readInt(node, "rayTransportMode", 0, 15, s.rayTransportMode, ctx, error) ||
        !readInt(node, "rayTransportMediumSteps", 2, 16,
                 s.rayTransportMediumSteps, ctx, error) ||
        !readFloatRange(node, "rayTransportContributionEpsilon", 0.0f, 0.05f,
                        s.rayTransportContributionEpsilon, ctx, error) ||
        !readBool(node, "proceduralVirtualOctreeEnabled",
                  s.proceduralVirtualOctreeEnabled, ctx, error) ||
        !readBool(node, "proceduralVirtualSharedCache",
                  s.proceduralVirtualSharedCache, ctx, error) ||
        !readInt(node, "proceduralVirtualMaxDepth", 1, 6,
                 s.proceduralVirtualMaxDepth, ctx, error) ||
        !readInt(node, "proceduralVirtualMaxNodes", 1, 1024,
                 s.proceduralVirtualMaxNodes, ctx, error) ||
        !readFloatRange(node, "proceduralVirtualMinCellSize", 0.0f, 100000.0f,
                        s.proceduralVirtualMinCellSize, ctx, error) ||
        !readInt(node, "proceduralVirtualStrategy", 0, 7,
                 s.proceduralVirtualStrategy, ctx, error) ||
        !readBool(node, "proceduralVirtualStats", s.proceduralVirtualStats, ctx, error)) {
        return false;
    }
    if (const geojson::Value* foliage = documentJsonMember(node, "foliage")) {
        if (!applyFoliageJson(*foliage, s.foliage, "settings.foliage", error))
            return false;
    }
    if (const geojson::Value* sdfVegetation =
            documentJsonMember(node, "sdfVegetation")) {
        if (!applySdfVegetationJson(*sdfVegetation, s.sdfVegetation,
                                    "settings.sdfVegetation", error))
            return false;
    }
    if (const geojson::Value* windParticles =
            documentJsonMember(node, "windParticles")) {
        if (!applyWindParticlesJson(*windParticles, s.windParticles,
                                    "settings.windParticles", error))
            return false;
    }
    if (const geojson::Value* windRaymarch =
            documentJsonMember(node, "windRaymarch")) {
        if (!applyWindRaymarchJson(*windRaymarch, s.windRaymarch,
                                   "settings.windRaymarch", error))
            return false;
    }
    if (const geojson::Value* volumetric =
            documentJsonMember(node, "volumetricSunlight")) {
        if (!applyVolumetricSunlightJson(*volumetric, s.volumetricSunlight,
                                         "settings.volumetricSunlight", error))
            return false;
    }
    if (const geojson::Value* procedural = documentJsonMember(node, "proceduralSdf")) {
        if (!applyProceduralSdfJson(*procedural, s.proceduralSdf,
                                    "settings.proceduralSdf", error))
            return false;
    }
    if (s.nearPlane >= s.farPlane) {
        if (error) *error = "settings nearPlane must be smaller than farPlane";
        return false;
    }
    if (s.tessMinDistance > s.tessMaxDistance) {
        if (error) *error = "settings tessMinDistance must be <= tessMaxDistance";
        return false;
    }
    if (extraFields) {
        geojson::Value extras = jobject();
        static const std::set<std::string> known = {
            "uiTheme", "enableShadows", "enableReflections",
            "enableRefractions", "diffuseGIEnabled", "diffuseGISamples",
            "diffuseGISteps", "diffuseGIDistance", "diffuseGIIntensity",
            "shadowSoftness", "shadowMaxDistance", "shadowMaxSteps",
            "cloudsEnabled", "vegetationEnabled", "corkTreesEnabled",
            "eucalyptusTreesEnabled", "pineTreesEnabled",
            "windParticlesEnabled", "windParticles", "windRaymarchEnabled",
            "windRaymarch", "volumetricSunlight", "foliage", "sdfVegetation", "grassMode", "raycastPixelSize",
            "sdfMaxSteps", "sdfSmokeSamples", "rayMarchingEnabled",
            "normalMappingEnabled", "roughnessEnabled", "aoEnabled",
            "dropletsEnabled", "dropletCount", "dropletSpawnRadius",
            "dropletSpawnHeight", "dropletRadius", "dropletResetSeconds",
            "dropletGravity", "dropletRestitution", "dropletFriction",
            "dropletDamping", "dropletIor", "dropletSolverIterations",
            "dropletSubsteps", "dropletStats", "serveScene", "serveScenePort",
            "showBoundingBoxes", "showSDFDebug", "debugMode",
            "triplanarThreshold", "triplanarExponent",
            "reservedLegacySurfaceMappingMode", "sdfMappingSeedSpacing",
            "sdfMappingMaxPatchRadius", "sdfMappingIntegrationSteps",
            "sdfMappingCurvatureAware", "sdfMappingBlendWidth",
            "sdfMappingMaxConnections", "splineMappingRadialCurves",
            "splineMappingRadialStep", "splineMappingMaxRadius",
            "splineMappingMaxRadialSteps", "splineMappingNormalAlignment",
            "splineMappingHolonomyStrength", "splineMappingSampleDensity",
            "splineMappingOverlapBlend", "lodBias", "maxTargetLod",
            "tessellationEnabled", "octreeRaymarchScreenEps",
            "octreeRaymarchLodPixels", "octreeRaymarchLodFullDist",
            "octreeRaymarchLodFarDist", "displacementEnabled",
            "displacementAOEnabled", "tessellationFactor", "tessMaxDistance",
            "tessMinDistance", "nearPlane", "farPlane",
            "infiniteTerrainEnabled", "infiniteTerrainRadius",
            "impostorDistance", "vegetationRenderScale", "textureArraySize",
            "proceduralSdf", "rayTransportMode", "rayTransportMediumSteps",
            "rayTransportContributionEpsilon", "proceduralVirtualOctreeEnabled",
            "proceduralVirtualSharedCache", "proceduralVirtualMaxDepth",
            "proceduralVirtualMaxNodes", "proceduralVirtualMinCellSize",
            "proceduralVirtualStrategy", "proceduralVirtualStats"};
        for (const auto& [key, value] : node.object) {
            if (!known.count(key)) documentJsonSetMember(extras, key, value);
        }
        *extraFields = std::move(extras);
    }
    return true;
}

bool validateSettings(const Settings& s, std::string* error) {
    geojson::Value node = serializeSettings(s);
    Settings copy = s;
    // Reuse the full range/type checks. Unknown extra fields are not present.
    return applySettingsJson(node, copy, error);
}

void applyBuiltinGraphicsPreset(Settings& s, GraphicsQuality quality) {
    if (quality == GraphicsQuality::Maximum) {
        s.tessellationEnabled = true;
        s.displacementEnabled = true;
        s.enableShadows = true;
        s.enableReflections = true;
        s.enableRefractions = true;
        s.diffuseGIEnabled = true;
        s.cloudsEnabled = true;
        s.rayMarchingEnabled = true;
        s.windRaymarchEnabled = true;
        s.dropletsEnabled = false;
        s.sdfMaxSteps = 64;
        s.sdfSmokeSamples = 12;
        s.raycastPixelSize = 2;
        s.vegetationRenderScale = 1.0f;
        s.grassMode = Settings::GrassMode::Sdf;
        s.vegetationEnabled = false;
        s.sdfVegetation.enabled = true;
        s.sdfVegetation.sdfLeaves = true;
        return;
    }
    s.tessellationEnabled = false;
    s.displacementEnabled = false;
    s.enableShadows = false;
    s.enableReflections = false;
    s.enableRefractions = false;
    s.diffuseGIEnabled = false;
    s.cloudsEnabled = false;
    s.rayMarchingEnabled = false;
    s.windRaymarchEnabled = false;
    s.windParticlesEnabled = false;
    s.dropletsEnabled = false;
    s.sdfMaxSteps = 32;
    s.sdfSmokeSamples = 6;
    s.raycastPixelSize = 4;
    s.grassMode = Settings::GrassMode::None;
    s.vegetationEnabled = false;
    s.sdfVegetation.enabled = false;
    s.sdfVegetation.sdfLeaves = false;
    s.vegetationRenderScale = 1.0f;
}
