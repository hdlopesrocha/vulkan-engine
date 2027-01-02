#include "src/world/civilizations/BuildingPlacement.hpp"

#include <cmath>
#include <utility>

#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/civilizations/BuildingGenerationResult.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"

namespace {

bool finiteVec3(const glm::dvec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool validDocumentForPlacement(const ModelDocument& doc, std::string* error) {
    std::string validationError;
    if (!doc.validate(&validationError)) {
        if (error) {
            *error = "model document validation failed: " + validationError;
        }
        return false;
    }
    if (doc.hasProgram()) {
        if (error) {
            *error =
                "program-bearing .vkmodel documents require SceneProgram runtime "
                "and cannot be placed by the ModelDocument SDF stamper";
        }
        return false;
    }
    if (doc.operations.empty()) {
        if (error) *error = "model document has no ordered SDF operations";
        return false;
    }
    if (!finiteVec3(glm::dvec3(doc.rootOffset))) {
        if (error) *error = "model rootOffset is not finite";
        return false;
    }
    if (!std::isfinite(doc.rootLength) || doc.rootLength <= 0.0f) {
        if (error) *error = "model rootLength must be finite and positive";
        return false;
    }
    return true;
}

}  // namespace

bool BuildingPlacement::validate(std::string* error) const {
    if (siteId.empty()) {
        if (error) *error = "BuildingPlacement.siteId is empty";
        return false;
    }
    if (typologyId.empty()) {
        if (error) *error = "BuildingPlacement.typologyId is empty";
        return false;
    }
    if (!modelDocument) {
        if (error) *error = "BuildingPlacement.modelDocument is null";
        return false;
    }
    if (!validDocumentForPlacement(*modelDocument, error)) return false;
    if (!transform.validate(error)) return false;
    return true;
}

bool BuildingPlacement::localRootBounds(glm::dvec3& outMin, glm::dvec3& outMax,
                                        std::string* error) const {
    if (!modelDocument) {
        if (error) *error = "BuildingPlacement.modelDocument is null";
        return false;
    }
    if (!finiteVec3(glm::dvec3(modelDocument->rootOffset))) {
        if (error) *error = "model rootOffset is not finite";
        return false;
    }
    if (!std::isfinite(modelDocument->rootLength) ||
        modelDocument->rootLength <= 0.0f) {
        if (error) *error = "model rootLength must be finite and positive";
        return false;
    }
    outMin = glm::dvec3(modelDocument->rootOffset);
    outMax = outMin + glm::dvec3(static_cast<double>(modelDocument->rootLength));
    if (!finiteVec3(outMin) || !finiteVec3(outMax)) {
        if (error) *error = "local model root bounds are not finite";
        return false;
    }
    return true;
}

bool BuildingPlacement::computeWorldBounds(BuildingWorldBounds& out,
                                           std::string* error) const {
    out = {};
    std::string validationError;
    if (!validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    glm::dvec3 localMin, localMax;
    if (!localRootBounds(localMin, localMax, &validationError)) {
        if (error) *error = validationError;
        return false;
    }
    BuildingWorldBounds bounds;
    for (int i = 0; i < 8; ++i) {
        const glm::dvec3 corner(
            (i & 1) ? localMax.x : localMin.x,
            (i & 2) ? localMax.y : localMin.y,
            (i & 4) ? localMax.z : localMin.z);
        const glm::dvec3 world = transform.apply(corner);
        if (!finiteVec3(world) ||
            !std::isfinite(static_cast<float>(world.x)) ||
            !std::isfinite(static_cast<float>(world.y)) ||
            !std::isfinite(static_cast<float>(world.z))) {
            if (error) *error =
                "transformed model root bounds are not finite in float range";
            return false;
        }
        bounds.expand(world);
    }
    if (!bounds.valid) {
        if (error) *error = "transformed model root bounds are empty";
        return false;
    }
    out = bounds;
    return true;
}

bool BuildingPlacement::modelDocumentFromPlan(
    const ArchitecturalPlan& plan, std::shared_ptr<const ModelDocument>& out,
    std::string* error) {
    out.reset();
    if (plan.primitives.empty()) {
        if (error) *error = "ArchitecturalPlan has no primitives";
        return false;
    }
    auto document = std::make_shared<ModelDocument>();
    std::string parseError;
    const std::string json = plan.serializeModelDocument();
    if (!document->deserialize(json, &parseError)) {
        if (error) *error = "generated plan rejected by ModelDocument: " + parseError;
        return false;
    }
    if (!validDocumentForPlacement(*document, error)) return false;
    out = std::move(document);
    return true;
}

bool BuildingPlacement::fromGenerationResult(
    const BuildingGenerationResult& result, const std::string& siteId,
    const BuildingPlacementTransform& transform, BuildingPlacement& out,
    std::string* error) {
    out = {};
    if (siteId.empty()) {
        if (error) *error = "BuildingPlacement.siteId is empty";
        return false;
    }
    if (!result.succeeded()) {
        std::string detail;
        for (const auto& diagnostic : result.diagnostics) {
            if (diagnostic.error) {
                detail = diagnostic.message.empty()
                             ? diagnostic.code
                             : diagnostic.code + ": " + diagnostic.message;
                break;
            }
        }
        if (error) {
            *error = "building generation result is not placeable (status=" +
                     std::string(buildingGenerationStatusName(result.status)) +
                     ")" + (detail.empty() ? std::string() : ": " + detail);
        }
        return false;
    }
    if (result.programId == "agricultural-landscape") {
        if (error) {
            *error =
                "agricultural landscape programme is not a standalone building "
                "placement; place individual standalone building programmes only";
        }
        return false;
    }
    std::shared_ptr<const ModelDocument> document;
    if (!modelDocumentFromPlan(result.plan, document, error)) return false;
    BuildingPlacement placement;
    placement.siteId = siteId;
    placement.typologyId = result.requestedTypologyId.empty()
                               ? result.resolvedTypologyId
                               : result.requestedTypologyId;
    placement.modelDocument = std::move(document);
    placement.transform = transform;
    placement.seed = result.seed;
    placement.sourceSeed = result.seed;
    placement.sourceProgramId = result.programId;
    placement.sourceGeneratorId = result.generatorId;
    placement.styleId = result.resolvedStyleId.empty() ? result.requestedStyleId
                                                       : result.resolvedStyleId;
    placement.regionId = result.resolvedRegionId.empty()
                             ? result.requestedRegionId
                             : result.resolvedRegionId;
    placement.periodId = result.resolvedPeriodId.empty()
                             ? result.requestedPeriodId
                             : result.resolvedPeriodId;
    placement.provenance = result.plan.provenance;
    if (!placement.validate(error)) return false;
    out = std::move(placement);
    return true;
}
