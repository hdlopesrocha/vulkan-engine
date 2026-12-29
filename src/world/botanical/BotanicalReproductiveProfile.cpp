#include "src/world/botanical/BotanicalReproductiveProfile.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/trees/BotanicalFeatureType.hpp"
#include "src/world/trees/TreeSeason.hpp"

namespace {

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
geojson::Value jbool(bool b) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = b;
    return v;
}

bool readF(const geojson::Value& node, const char* key, float& out,
           const std::string& ctx, std::string* error) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) return true;
    if (!documentJsonIsFiniteNumber(*v)) {
        if (error) *error = ctx + "." + key + " must be finite";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}

bool readB(const geojson::Value& node, const char* key, bool& out,
           const std::string& ctx, std::string* error) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) return true;
    if (v->type != geojson::Value::Type::Bool) {
        if (error) *error = ctx + "." + key + " must be bool";
        return false;
    }
    out = v->boolean;
    return true;
}

float phase01(float year, float a, float b) {
    if (b <= a) return year >= a ? 1.0f : 0.0f;
    return std::clamp((year - a) / (b - a), 0.0f, 1.0f);
}

} // namespace

bool BotanicalReproductiveProfile::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (speciesId.empty()) return fail("reproductive profile speciesId is empty");
    if (scientificName.empty())
        return fail("reproductive profile scientificName is empty");
    if (flowerModel == BotanicalFlowerModel::Count)
        return fail("flower model out of range");
    if (fruitModel == BotanicalFruitModel::Count)
        return fail("fruit model out of range");
    if (seedModel == BotanicalSeedModel::Count)
        return fail("seed model out of range");
    if (materialProfile.empty() || petalMaterialProfile.empty() ||
        seedMaterialProfile.empty())
        return fail("reproductive material profiles must be set");
    const std::initializer_list<float> values = {
        petalSpreadDeg, petalCurvature, flowerDiameter, flowerTranslucency,
        fruitDiameter, fruitAspect, spineLength, seedSize, fruitRoughness,
        fruitWaxiness, seedPodLength, density, heightFraction, clusterRadius,
        budStart, flowerStart, flowerEnd, fruitSetStart, fruitDevelopStart,
        matureStart, seedMatureStart, dropStart, dropEnd};
    for (float v : values)
        if (!std::isfinite(v)) return fail("reproductive profile non-finite value");
    if (petalCount < 0 || petalCount > 32 || flowerClusterCount < 1 ||
        flowerClusterCount > 64 || seedsPerFruit < 1 || seedsPerFruit > 64 ||
        maxStructures < 1 || maxStructures > 512)
        return fail("reproductive profile counts out of range");
    if (flowerDiameter <= 0.0005f || flowerDiameter > 0.5f ||
        fruitDiameter <= 0.0005f || fruitDiameter > 0.8f ||
        fruitAspect < 0.2f || fruitAspect > 4.0f || seedSize <= 0.0f ||
        seedSize > 0.5f || density < 0.0f || density > 1.0f ||
        heightFraction <= 0.0f || heightFraction > 1.0f ||
        clusterRadius <= 0.0f || clusterRadius > 2.0f)
        return fail("reproductive profile dimensions out of range");
    for (float v : {budStart, flowerStart, flowerEnd, fruitSetStart,
                    fruitDevelopStart, matureStart, seedMatureStart, dropStart,
                    dropEnd}) {
        if (v < 0.0f || v >= 1.0f)
            return fail("reproductive seasonal window must be in [0,1)");
    }
    if (!(budStart <= flowerStart && flowerStart <= flowerEnd &&
          flowerEnd <= fruitSetStart && fruitSetStart <= fruitDevelopStart &&
          fruitDevelopStart <= matureStart && matureStart <= seedMatureStart &&
          seedMatureStart <= dropStart && dropStart <= dropEnd))
        return fail("reproductive seasonal windows must be ordered");
    const glm::vec3 colors[] = {flowerColor, flowerCenterColor,
                                fruitGreenColor, fruitRipeningColor,
                                fruitMatureColor, fruitDecayColor, seedColor};
    for (const glm::vec3& c : colors)
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(c[i]) || c[i] < 0.0f || c[i] > 1.0f)
                return fail("reproductive colour out of [0,1]");
    return true;
}

BotanicalReproductiveStage BotanicalReproductiveProfile::stageAt(
    float yearProgress, float plantMaturity01) const {
    if (plantMaturity01 < 0.35f)
        return BotanicalReproductiveStage::BudFormation;
    const float y = yearProgress - std::floor(yearProgress);
    if (y >= budStart && y < flowerStart)
        return BotanicalReproductiveStage::BudFormation;
    if (y >= flowerStart && y < flowerEnd) {
        return y < flowerStart + (flowerEnd - flowerStart) * 0.25f
                   ? BotanicalReproductiveStage::FlowerEmergence
                   : BotanicalReproductiveStage::Flowering;
    }
    if (y >= flowerEnd && y < fruitSetStart)
        return BotanicalReproductiveStage::Pollinated;
    if (y >= fruitSetStart && y < fruitDevelopStart)
        return BotanicalReproductiveStage::FruitFormation;
    if (y >= fruitDevelopStart && y < matureStart)
        return BotanicalReproductiveStage::FruitDevelopment;
    if (y >= matureStart && y < seedMatureStart)
        return BotanicalReproductiveStage::Maturation;
    if (y >= seedMatureStart && y < dropStart)
        return BotanicalReproductiveStage::SeedMaturity;
    if (y >= dropStart && y < dropEnd)
        return BotanicalReproductiveStage::DropOrPersistence;
    return BotanicalReproductiveStage::DropOrPersistence;
}

float BotanicalReproductiveProfile::flowerScaleAt(float yearProgress) const {
    const float y = yearProgress - std::floor(yearProgress);
    if (y < flowerStart || y >= flowerEnd) return 0.0f;
    const float p = phase01(y, flowerStart, flowerEnd);
    if (flowerModel == BotanicalFlowerModel::None) return 0.0f;
    if (p < 0.20f) return std::clamp(p / 0.20f, 0.0f, 1.0f) * 0.65f;
    if (p < 0.72f) return 1.0f;
    return std::clamp(1.0f - (p - 0.72f) / 0.28f, 0.0f, 1.0f) * 0.85f;
}

float BotanicalReproductiveProfile::fruitScaleAt(float yearProgress) const {
    const float y = yearProgress - std::floor(yearProgress);
    if (y >= fruitSetStart && y < fruitDevelopStart)
        return phase01(y, fruitSetStart, fruitDevelopStart) * 0.30f;
    if (y >= fruitDevelopStart && y < matureStart) {
        const float p = phase01(y, fruitDevelopStart, matureStart);
        return 0.30f + 0.55f * p;
    }
    if (y >= matureStart) {
        if (persists) return 1.0f;
        if (fruitModel == BotanicalFruitModel::None) return 0.0f;
        if (y < seedMatureStart) return 0.90f + 0.10f * phase01(y, matureStart, seedMatureStart);
        if (y < dropStart) return 1.0f;
        if (y < dropEnd) return std::clamp(1.0f - phase01(y, dropStart, dropEnd), 0.0f, 1.0f);
        return 0.0f;
    }
    // Overwintering fruit displayed early in next year.
    if (persists && y < flowerStart) return 0.85f;
    if (fruitModel == BotanicalFruitModel::None) return 0.0f;
    return 0.0f;
}

float BotanicalReproductiveProfile::seedScaleAt(float yearProgress) const {
    if (seedModel == BotanicalSeedModel::None) return 0.0f;
    const float y = yearProgress - std::floor(yearProgress);
    if (y >= seedMatureStart && y < dropStart)
        return phase01(y, seedMatureStart, dropStart);
    if (y >= dropStart && y < dropEnd)
        return persists ? 1.0f : (1.0f - phase01(y, dropStart, dropEnd));
    if (persists && y < flowerStart) return 1.0f;
    return 0.0f;
}

glm::vec3 BotanicalReproductiveProfile::fruitColorAt(float yearProgress,
                                                     float drying) const {
    const float y = yearProgress - std::floor(yearProgress);
    glm::vec3 col = fruitGreenColor;
    if (y >= fruitSetStart && y < fruitDevelopStart) {
        col = glm::mix(fruitGreenColor, fruitRipeningColor,
                       phase01(y, fruitSetStart, fruitDevelopStart) * 0.35f);
    } else if (y >= fruitDevelopStart && y < matureStart) {
        col = glm::mix(fruitGreenColor, fruitRipeningColor,
                       phase01(y, fruitDevelopStart, matureStart) * 0.85f);
    } else if (y >= matureStart && y < dropEnd) {
        const float p = phase01(y, matureStart, std::max(seedMatureStart, matureStart + 0.01f));
        col = glm::mix(fruitRipeningColor, fruitMatureColor, p);
        if (y >= dropStart)
            col = glm::mix(col, fruitDecayColor, phase01(y, dropStart, dropEnd));
    } else if (persists && y < flowerStart) {
        col = fruitMatureColor;
    } else {
        col = fruitGreenColor;
    }
    col = glm::mix(col, fruitDecayColor, std::clamp(drying, 0.0f, 1.0f) * 0.6f);
    return glm::clamp(col, glm::vec3(0.0f), glm::vec3(1.0f));
}

void BotanicalReproductiveProfile::applyToTreeParameters(
    tree::TreeParameters& parameters) const {
    // Only the reproductive feature block is modified.
    parameters.flowersEnabled =
        flowerModel != BotanicalFlowerModel::None && density > 0.0f;
    parameters.fruitsEnabled =
        fruitModel != BotanicalFruitModel::None &&
        fruitModel != BotanicalFruitModel::None && density > 0.0f;

    auto flowerType = [&]() {
        switch (flowerModel) {
            case BotanicalFlowerModel::Catkin:      return tree::BotanicalFeatureType::Catkin;
            case BotanicalFlowerModel::FivePetal:   return tree::BotanicalFeatureType::Blossom;
            case BotanicalFlowerModel::BellHanging: return tree::BotanicalFeatureType::Blossom;
            case BotanicalFlowerModel::SpinyCluster:
                return tree::BotanicalFeatureType::Catkin;
            case BotanicalFlowerModel::Syconium:    return tree::BotanicalFeatureType::Blossom;
            default:                                return tree::BotanicalFeatureType::Blossom;
        }
    }();
    auto fruitType = [&]() {
        switch (fruitModel) {
            case BotanicalFruitModel::Acorn:    return tree::BotanicalFeatureType::Acorn;
            case BotanicalFruitModel::SpinyBur: return tree::BotanicalFeatureType::ChestnutHusk;
            case BotanicalFruitModel::Nut:      return tree::BotanicalFeatureType::Almond;
            case BotanicalFruitModel::Syconium: return tree::BotanicalFeatureType::Fig;
            case BotanicalFruitModel::Berry:    return tree::BotanicalFeatureType::StrawberryFruit;
            case BotanicalFruitModel::Drupe:
                if (speciesId == "olea-europaea")
                    return tree::BotanicalFeatureType::OliveFruit;
                if (speciesId == "prunus-dulcis")
                    return tree::BotanicalFeatureType::Almond;
                return tree::BotanicalFeatureType::Berry;
            case BotanicalFruitModel::Capsule:
                return tree::BotanicalFeatureType::EucalyptusCapsule;
            default: return tree::BotanicalFeatureType::Berry;
        }
    }();
    parameters.flowerType = flowerType;
    parameters.fruitType = fruitType;
    parameters.flowerColor = flowerColor;
    parameters.fruitColor = fruitMatureColor;
    parameters.flowerSize = std::clamp(flowerDiameter / 0.018f, 0.2f, 2.0f);
    parameters.fruitSize = std::clamp(fruitDiameter / 0.025f, 0.2f, 3.0f);
    parameters.flowerDensity = std::clamp(density, 0.0f, 1.0f);
    parameters.fruitDensity = std::clamp(density, 0.0f, 1.0f);
    parameters.featureClusterRadius = clusterRadius;
    parameters.featureHeightFraction = heightFraction;
    parameters.maxFeatures = std::clamp(maxStructures, 1, 512);
    parameters.fruitPersists = persists;
    parameters.flowerSeason =
        flowerStart < 0.24f ? tree::TreeSeason::Spring
        : flowerStart < 0.50f ? tree::TreeSeason::Summer
        : flowerStart < 0.75f ? tree::TreeSeason::Autumn
                              : tree::TreeSeason::Winter;
    parameters.fruitSeason =
        matureStart < 0.24f ? tree::TreeSeason::Spring
        : matureStart < 0.50f ? tree::TreeSeason::Summer
        : matureStart < 0.75f ? tree::TreeSeason::Autumn
                              : tree::TreeSeason::Winter;
}

geojson::Value BotanicalReproductiveProfile::toJson() const {
    geojson::Value obj = jobject();
    documentJsonSetMember(obj, "speciesId", jstr(speciesId));
    documentJsonSetMember(obj, "scientificName", jstr(scientificName));
    documentJsonSetMember(obj, "legacySpeciesId",
                          jnum(static_cast<int>(legacySpecies)));
    documentJsonSetMember(obj, "flowerModel", jstr(botanicalFlowerModelKey(flowerModel)));
    documentJsonSetMember(obj, "fruitModel", jstr(botanicalFruitModelKey(fruitModel)));
    documentJsonSetMember(obj, "seedModel", jstr(botanicalSeedModelKey(seedModel)));
    auto f = [&](const char* key, float v) { documentJsonSetMember(obj, key, jnum(v)); };
    documentJsonSetMember(obj, "petalCount", jnum(petalCount));
    f("petalSpreadDeg", petalSpreadDeg);
    f("petalCurvature", petalCurvature);
    documentJsonSetMember(obj, "flowerHanging", jbool(flowerHanging));
    documentJsonSetMember(obj, "flowerClusterCount", jnum(flowerClusterCount));
    f("flowerDiameter", flowerDiameter);
    f("flowerTranslucency", flowerTranslucency);
    documentJsonSetMember(obj, "flowerColor", documentJsonVec3(flowerColor));
    documentJsonSetMember(obj, "flowerCenterColor", documentJsonVec3(flowerCenterColor));
    f("fruitDiameter", fruitDiameter); f("fruitAspect", fruitAspect);
    documentJsonSetMember(obj, "fruitHanging", jbool(fruitHanging));
    documentJsonSetMember(obj, "spiny", jbool(spiny));
    f("spineLength", spineLength);
    documentJsonSetMember(obj, "seedsPerFruit", jnum(seedsPerFruit));
    f("seedSize", seedSize);
    f("fruitRoughness", fruitRoughness);
    f("fruitWaxiness", fruitWaxiness);
    f("seedPodLength", seedPodLength);
    documentJsonSetMember(obj, "fruitGreenColor", documentJsonVec3(fruitGreenColor));
    documentJsonSetMember(obj, "fruitRipeningColor", documentJsonVec3(fruitRipeningColor));
    documentJsonSetMember(obj, "fruitMatureColor", documentJsonVec3(fruitMatureColor));
    documentJsonSetMember(obj, "fruitDecayColor", documentJsonVec3(fruitDecayColor));
    documentJsonSetMember(obj, "seedColor", documentJsonVec3(seedColor));
    f("density", density); f("heightFraction", heightFraction);
    documentJsonSetMember(obj, "maxStructures", jnum(maxStructures));
    f("clusterRadius", clusterRadius);
    documentJsonSetMember(obj, "persists", jbool(persists));
    documentJsonSetMember(obj, "overwintering", jbool(overwintering));
    f("budStart", budStart); f("flowerStart", flowerStart);
    f("flowerEnd", flowerEnd); f("fruitSetStart", fruitSetStart);
    f("fruitDevelopStart", fruitDevelopStart); f("matureStart", matureStart);
    f("seedMatureStart", seedMatureStart); f("dropStart", dropStart);
    f("dropEnd", dropEnd);
    documentJsonSetMember(obj, "materialProfile", jstr(materialProfile));
    documentJsonSetMember(obj, "petalMaterialProfile", jstr(petalMaterialProfile));
    documentJsonSetMember(obj, "seedMaterialProfile", jstr(seedMaterialProfile));
    return obj;
}

bool BotanicalReproductiveProfile::fromJson(const geojson::Value& node,
                                            std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "reproductive profile must be an object";
        return false;
    }
    if (!documentJsonReadString(node, "speciesId", speciesId) ||
        speciesId.empty()) {
        if (error) *error = "reproductive profile speciesId missing";
        return false;
    }
    if (!documentJsonReadString(node, "scientificName", scientificName) ||
        scientificName.empty()) {
        if (error) *error = "reproductive profile scientificName missing";
        return false;
    }
    double legacy = static_cast<int>(legacySpecies);
    if (documentJsonReadNumber(node, "legacySpeciesId", legacy) &&
        std::isfinite(legacy)) {
        legacySpecies = static_cast<tree::TreeSpeciesId>(static_cast<int>(legacy));
    }
    auto readModel = [&](const char* key, auto& out, auto fn) -> bool {
        std::string text;
        if (!documentJsonReadString(node, key, text) ||
            !fn(text.c_str(), out)) {
            if (error) *error = std::string("reproductive ") + key + " invalid";
            return false;
        }
        return true;
    };
    if (!readModel("flowerModel", flowerModel, botanicalFlowerModelFromKey) ||
        !readModel("fruitModel", fruitModel, botanicalFruitModelFromKey) ||
        !readModel("seedModel", seedModel, botanicalSeedModelFromKey))
        return false;
    const std::string ctx = "reproductive." + speciesId;
    auto readInt = [&](const char* key, int& out) -> bool {
        const geojson::Value* v = documentJsonMember(node, key);
        if (!v) return true;
        if (!documentJsonIsFiniteNumber(*v) || std::floor(v->number) != v->number) {
            if (error) *error = ctx + "." + key + " must be integer";
            return false;
        }
        out = static_cast<int>(v->number);
        return true;
    };
    if (!readInt("petalCount", petalCount) ||
        !readF(node, "petalSpreadDeg", petalSpreadDeg, ctx, error) ||
        !readF(node, "petalCurvature", petalCurvature, ctx, error) ||
        !readB(node, "flowerHanging", flowerHanging, ctx, error) ||
        !readInt("flowerClusterCount", flowerClusterCount) ||
        !readF(node, "flowerDiameter", flowerDiameter, ctx, error) ||
        !readF(node, "flowerTranslucency", flowerTranslucency, ctx, error) ||
        !readF(node, "fruitDiameter", fruitDiameter, ctx, error) ||
        !readF(node, "fruitAspect", fruitAspect, ctx, error) ||
        !readB(node, "fruitHanging", fruitHanging, ctx, error) ||
        !readB(node, "spiny", spiny, ctx, error) ||
        !readF(node, "spineLength", spineLength, ctx, error) ||
        !readInt("seedsPerFruit", seedsPerFruit) ||
        !readF(node, "seedSize", seedSize, ctx, error) ||
        !readF(node, "fruitRoughness", fruitRoughness, ctx, error) ||
        !readF(node, "fruitWaxiness", fruitWaxiness, ctx, error) ||
        !readF(node, "seedPodLength", seedPodLength, ctx, error) ||
        !readF(node, "density", density, ctx, error) ||
        !readF(node, "heightFraction", heightFraction, ctx, error) ||
        !readInt("maxStructures", maxStructures) ||
        !readF(node, "clusterRadius", clusterRadius, ctx, error) ||
        !readB(node, "persists", persists, ctx, error) ||
        !readB(node, "overwintering", overwintering, ctx, error) ||
        !readF(node, "budStart", budStart, ctx, error) ||
        !readF(node, "flowerStart", flowerStart, ctx, error) ||
        !readF(node, "flowerEnd", flowerEnd, ctx, error) ||
        !readF(node, "fruitSetStart", fruitSetStart, ctx, error) ||
        !readF(node, "fruitDevelopStart", fruitDevelopStart, ctx, error) ||
        !readF(node, "matureStart", matureStart, ctx, error) ||
        !readF(node, "seedMatureStart", seedMatureStart, ctx, error) ||
        !readF(node, "dropStart", dropStart, ctx, error) ||
        !readF(node, "dropEnd", dropEnd, ctx, error))
        return false;
    auto color = [&](const char* key, glm::vec3& c) -> bool {
        const geojson::Value* v = documentJsonMember(node, key);
        if (!v) return true;
        if (!documentJsonReadVec3(v, c)) {
            if (error) *error = ctx + "." + key + " must be vec3";
            return false;
        }
        return true;
    };
    if (!color("flowerColor", flowerColor) ||
        !color("flowerCenterColor", flowerCenterColor) ||
        !color("fruitGreenColor", fruitGreenColor) ||
        !color("fruitRipeningColor", fruitRipeningColor) ||
        !color("fruitMatureColor", fruitMatureColor) ||
        !color("fruitDecayColor", fruitDecayColor) ||
        !color("seedColor", seedColor))
        return false;
    if (!documentJsonReadString(node, "materialProfile", materialProfile) ||
        !documentJsonReadString(node, "petalMaterialProfile",
                                petalMaterialProfile) ||
        !documentJsonReadString(node, "seedMaterialProfile",
                                seedMaterialProfile)) {
        if (error) *error = "reproductive material profiles missing";
        return false;
    }
    return validate(error);
}
