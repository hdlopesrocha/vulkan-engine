#include "src/world/civilizations/BuildingPlacementScene.hpp"

#include <cmath>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/world/civilizations/BuildingMultiRootStamper.hpp"
#include "src/world/civilizations/BuildingPlacement.hpp"
#include "src/world/civilizations/BuildingRequest.hpp"
#include "src/world/civilizations/BuildingRootGroup.hpp"
#include "src/world/civilizations/BuildingRootTarget.hpp"
#include "src/world/civilizations/BuildingSeedSubstream.hpp"
#include "src/world/civilizations/BuildingTypologyRegistry.hpp"
#include "src/world/civilizations/BuildingTypologyResolver.hpp"
#include "src/world/history/HistoricalDatabase.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

namespace {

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

geojson::Value jbool(bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    return v;
}

geojson::Value jarray() {
    geojson::Value v;
    v.type = geojson::Value::Type::Array;
    return v;
}

geojson::Value jvec(const glm::vec3& v) {
    geojson::Value out = jarray();
    out.array.push_back(jnum(v.x));
    out.array.push_back(jnum(v.y));
    out.array.push_back(jnum(v.z));
    return out;
}

geojson::Value jdvec(const glm::dvec3& v) {
    return jvec(glm::vec3(static_cast<float>(v.x), static_cast<float>(v.y),
                          static_cast<float>(v.z)));
}

}  // namespace

void BuildingPlacementScene::setSceneLayers(
    const std::vector<SceneContentBuilder::SceneLayerInfo>& layers) {
    layers_ = layers;
}

void BuildingPlacementScene::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    error_.clear();
    result_ = {};
    const SceneDocument* doc = sceneDocument();
    if (!doc) {
        error_ = "BuildingPlacementScene has no SceneDocument";
        std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
        return;
    }
    const geojson::Value* cfg = doc->configObject("buildingPlacement");
    if (!cfg || !cfg->isObject()) {
        error_ = "sceneConfiguration.buildingPlacement missing";
        std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
        return;
    }
    const geojson::Value* groupsNode = documentJsonMember(*cfg, "rootGroups");
    if (!groupsNode || !groupsNode->isArray() || groupsNode->array.empty()) {
        error_ = "sceneConfiguration.buildingPlacement.rootGroups missing or empty";
        std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
        return;
    }
    HistoricalDatabase db;
    std::string dbError;
    if (!HistoricalDatabase::loadBuiltin(db, &dbError)) {
        error_ = "failed to load historical database: " + dbError;
        std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
        return;
    }
    BuildingTypologyRegistry registry = BuildingTypologyRegistry::fromDatabase(db);
    std::string registryError;
    if (!registry.validate(db, &registryError)) {
        error_ = "building typology registry invalid: " + registryError;
        std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
        return;
    }
    BuildingTypologyResolver resolver(db, registry);

    std::vector<BuildingRootGroup> groups;
    for (std::size_t gi = 0; gi < groupsNode->array.size(); ++gi) {
        const geojson::Value& groupNode = groupsNode->array[gi];
        if (!groupNode.isObject()) {
            error_ = "rootGroups[" + std::to_string(gi) + "] must be an object";
            std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
            return;
        }
        BuildingRootGroup group;
        documentJsonReadString(groupNode, "rootId", group.rootId);
        documentJsonReadString(groupNode, "layer", group.layerId);
        if (group.rootId.empty() || group.layerId.empty()) {
            error_ = "rootGroups[" + std::to_string(gi) +
                     "] requires non-empty rootId and layer";
            std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
            return;
        }
        if (const geojson::Value* budgetNode =
                documentJsonMember(groupNode, "budget")) {
            double value = 0.0;
            if (documentJsonReadNumber(*budgetNode, "maxRootLengthMeters",
                                       value) &&
                value >= 0.0)
                group.budget.maxRootLengthMeters = static_cast<float>(value);
            if (documentJsonReadNumber(*budgetNode, "maxEstimatedNodes",
                                       value) &&
                value >= 0.0)
                group.budget.maxEstimatedNodes = static_cast<std::uint64_t>(value);
            if (documentJsonReadNumber(*budgetNode, "maxEstimatedBytes",
                                       value) &&
                value >= 0.0)
                group.budget.maxEstimatedBytes = static_cast<std::uint64_t>(value);
        }
        const geojson::Value* buildingsNode =
            documentJsonMember(groupNode, "buildings");
        if (!buildingsNode || !buildingsNode->isArray()) {
            error_ = "rootGroups[" + std::to_string(gi) +
                     "].buildings must be an array";
            std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
            return;
        }
        for (std::size_t bi = 0; bi < buildingsNode->array.size(); ++bi) {
            const geojson::Value& buildingNode = buildingsNode->array[bi];
            std::string siteId;
            documentJsonReadString(buildingNode, "siteId", siteId);
            BuildingRequest request;
            const geojson::Value* requestNode =
                documentJsonMember(buildingNode, "request");
            if (!requestNode || !requestNode->isObject() ||
                !request.fromJson(*requestNode)) {
                error_ = "rootGroups[" + std::to_string(gi) + "].buildings[" +
                         std::to_string(bi) + "].request invalid";
                std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
                return;
            }
            glm::vec3 position(0.0f);
            if (const geojson::Value* posNode =
                    documentJsonMember(buildingNode, "position")) {
                if (!documentJsonReadVec3(posNode, position)) {
                    error_ = "rootGroups[" + std::to_string(gi) +
                             "].buildings[" + std::to_string(bi) +
                             "].position must be vec3";
                    std::cerr << "[BuildingPlacementScene] " << error_
                              << std::endl;
                    return;
                }
            }
            double yawDeg = 0.0;
            documentJsonReadNumber(buildingNode, "yawDeg", yawDeg);
            double pitchDeg = 0.0;
            double rollDeg = 0.0;
            documentJsonReadNumber(buildingNode, "pitchDeg", pitchDeg);
            documentJsonReadNumber(buildingNode, "rollDeg", rollDeg);
            BuildingPlacementTransform transform =
                BuildingPlacementTransform::fromTranslationYaw(
                    glm::dvec3(position), glm::radians(yawDeg));
            transform.pitchRadians = glm::radians(pitchDeg);
            transform.rollRadians = glm::radians(rollDeg);
            BuildingGenerationResult generated = resolver.resolve(request);
            BuildingPlacement placement;
            std::string placementError;
            if (!BuildingPlacement::fromGenerationResult(
                    generated, siteId, transform, placement, &placementError)) {
                error_ = "rootGroups[" + std::to_string(gi) + "].buildings[" +
                         std::to_string(bi) + "] site='" + siteId +
                         "': " + placementError;
                std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
                return;
            }
            double placementSeed = 0.0;
            if (documentJsonReadNumber(buildingNode, "placementSeed",
                                       placementSeed) &&
                placementSeed >= 0.0) {
                placement.seed = static_cast<std::uint64_t>(placementSeed);
            } else {
                placement.seed = BuildingSeedSubstream::derive(
                    request.seed, "placement/" + siteId);
            }
            placement.targetRootId = group.rootId;
            placement.targetLayerId = group.layerId;
            group.placements.push_back(std::move(placement));
        }
        groups.push_back(std::move(group));
    }

    std::map<std::string, std::size_t> layerIndices;
    for (std::size_t i = 0; i < layers_.size(); ++i)
        layerIndices[layers_[i].name] = i;

    std::vector<BuildingRootTarget> targets;
    for (const BuildingRootGroup& group : groups) {
        auto found = layerIndices.find(group.layerId);
        if (found == layerIndices.end()) {
            error_ = "root group '" + group.rootId + "' references unknown layer '" +
                     group.layerId + "'";
            std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
            return;
        }
        const std::size_t index = found->second;
        if (index >= octrees.size() || !octrees[index]) {
            error_ = "layer '" + group.layerId + "' has no octree";
            std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
            return;
        }
        BuildingRootTarget target;
        target.rootId = group.rootId;
        target.layerId = group.layerId;
        target.octree = octrees[index];
        if (index < updateHandlers.size()) target.updateHandler = updateHandlers[index];
        if (index < deleteHandlers.size()) target.deleteHandler = deleteHandlers[index];
        targets.push_back(std::move(target));
    }

    result_ = BuildingMultiRootStamper::stamp(groups, targets);
    if (!result_.success) {
        error_ = "multi-root building stamping failed";
        for (const BuildingDiagnostic& diagnostic : result_.diagnostics) {
            if (!diagnostic.error) continue;
            error_ += "; " + diagnostic.code + " [" + diagnostic.subject +
                      "]: " + diagnostic.message;
        }
        std::cerr << "[BuildingPlacementScene] " << error_ << std::endl;
        return;
    }

    geojson::Value manifest;
    manifest.type = geojson::Value::Type::Object;
    documentJsonSetMember(manifest, "scene", jstr(doc->sceneName));
    documentJsonSetMember(manifest, "success", jbool(result_.success));
    documentJsonSetMember(manifest, "anyTargetMutated",
                          jbool(result_.anyTargetMutated));
    geojson::Value rootsJson = jarray();
    std::size_t totalBuildings = 0;
    for (std::size_t ri = 0; ri < result_.roots.size(); ++ri) {
        const BuildingRootStampResult& root = result_.roots[ri];
        std::cout << "[BuildingPlacementScene] root '" << root.rootId
                  << "' layer='" << root.layerId << "' buildings="
                  << root.items.size() << " stamped=" << root.stampedItemCount
                  << " rootMin=(" << root.rootMin.x << "," << root.rootMin.y
                  << "," << root.rootMin.z << ") rootLength=" << root.rootLength
                  << " boundsMin=(" << root.aggregateBounds.min.x << ","
                  << root.aggregateBounds.min.y << ","
                  << root.aggregateBounds.min.z << ") boundsMax=("
                  << root.aggregateBounds.max.x << ","
                  << root.aggregateBounds.max.y << ","
                  << root.aggregateBounds.max.z << ")";
        const std::size_t targetIndex = [&]() {
            for (std::size_t t = 0; t < targets.size(); ++t)
                if (targets[t].rootId == root.rootId) return t;
            return targets.size();
        }();
        if (targetIndex < targets.size() && targets[targetIndex].octree) {
            const Octree& tree = *targets[targetIndex].octree;
            const OctreeMemoryStats stats = tree.memoryStats();
            std::cout << " octreeMin=(" << tree.getMin().x << ","
                      << tree.getMin().y << "," << tree.getMin().z
                      << ") octreeLength=" << tree.getLengthX()
                      << " nodes=" << stats.nodeLive
                      << " reservedBytes=" << stats.reservedBytes
                      << " usedBytes=" << stats.usedBytes;
        }
        std::cout << std::endl;

        geojson::Value rootJson;
        rootJson.type = geojson::Value::Type::Object;
        documentJsonSetMember(rootJson, "rootId", jstr(root.rootId));
        documentJsonSetMember(rootJson, "layerId", jstr(root.layerId));
        documentJsonSetMember(rootJson, "success", jbool(root.success));
        documentJsonSetMember(rootJson, "targetMutated",
                              jbool(root.targetMutated));
        documentJsonSetMember(rootJson, "stampedItemCount",
                              jnum(static_cast<double>(root.stampedItemCount)));
        documentJsonSetMember(rootJson, "rootMin", jvec(root.rootMin));
        documentJsonSetMember(rootJson, "rootLength", jnum(root.rootLength));
        documentJsonSetMember(rootJson, "boundsMin",
                              jdvec(root.aggregateBounds.min));
        documentJsonSetMember(rootJson, "boundsMax",
                              jdvec(root.aggregateBounds.max));
        geojson::Value estimate;
        estimate.type = geojson::Value::Type::Object;
        documentJsonSetMember(estimate, "minTile",
                              jnum(root.costEstimate.minTile));
        documentJsonSetMember(estimate, "maxDepth",
                              jnum(root.costEstimate.maxDepth));
        documentJsonSetMember(estimate, "modelCount",
                              jnum(root.costEstimate.modelCount));
        documentJsonSetMember(estimate, "totalOperations",
                              jnum(root.costEstimate.totalOperations));
        documentJsonSetMember(estimate, "worstCaseNodesUpperBound",
                              jnum(static_cast<double>(
                                  root.costEstimate.worstCaseNodesUpperBound)));
        documentJsonSetMember(estimate, "estimatedBytesUpperBound",
                              jnum(static_cast<double>(
                                  root.costEstimate.estimatedBytesUpperBound)));
        documentJsonSetMember(rootJson, "costEstimate", std::move(estimate));
        if (targetIndex < targets.size() && targets[targetIndex].octree) {
            const Octree& tree = *targets[targetIndex].octree;
            const OctreeMemoryStats stats = tree.memoryStats();
            documentJsonSetMember(rootJson, "octreeMin", jvec(tree.getMin()));
            documentJsonSetMember(rootJson, "octreeLength",
                                  jnum(tree.getLengthX()));
            geojson::Value memory;
            memory.type = geojson::Value::Type::Object;
            documentJsonSetMember(memory, "nodeLive",
                                  jnum(static_cast<double>(stats.nodeLive)));
            documentJsonSetMember(memory, "reservedBytes",
                                  jnum(static_cast<double>(stats.reservedBytes)));
            documentJsonSetMember(memory, "usedBytes",
                                  jnum(static_cast<double>(stats.usedBytes)));
            documentJsonSetMember(rootJson, "memory", std::move(memory));
        }
        geojson::Value itemsJson = jarray();
        for (const BuildingStampItemResult& item : root.items) {
            const BuildingPlacement& placement = groups[ri].placements[item.itemIndex];
            geojson::Value itemJson;
            itemJson.type = geojson::Value::Type::Object;
            documentJsonSetMember(itemJson, "siteId", jstr(item.siteId));
            documentJsonSetMember(itemJson, "typologyId",
                                  jstr(placement.typologyId));
            documentJsonSetMember(itemJson, "styleId",
                                  jstr(placement.styleId));
            documentJsonSetMember(itemJson, "regionId",
                                  jstr(placement.regionId));
            documentJsonSetMember(itemJson, "periodId",
                                  jstr(placement.periodId));
            documentJsonSetMember(itemJson, "seed",
                                  jnum(static_cast<double>(placement.seed)));
            documentJsonSetMember(itemJson, "position",
                                  jdvec(placement.transform.translation));
            documentJsonSetMember(
                itemJson, "yawDeg",
                jnum(glm::degrees(placement.transform.yawRadians)));
            documentJsonSetMember(itemJson, "stamped",
                                  jbool(item.stamped));
            documentJsonSetMember(itemJson, "boundsMin",
                                  jdvec(item.worldBounds.min));
            documentJsonSetMember(itemJson, "boundsMax",
                                  jdvec(item.worldBounds.max));
            if (placement.modelDocument) {
                documentJsonSetMember(itemJson, "modelType",
                                      jstr(placement.modelDocument->modelType));
                documentJsonSetMember(
                    itemJson, "modelContentHash",
                    jnum(static_cast<double>(
                        placement.modelDocument->contentHash())));
                documentJsonSetMember(
                    itemJson, "operationCount",
                    jnum(static_cast<double>(
                        placement.modelDocument->operations.size())));
            }
            itemsJson.array.push_back(std::move(itemJson));
            totalBuildings++;
        }
        documentJsonSetMember(rootJson, "placements", std::move(itemsJson));
        rootsJson.array.push_back(std::move(rootJson));
    }
    documentJsonSetMember(manifest, "roots", std::move(rootsJson));
    documentJsonSetMember(manifest, "buildingCount",
                          jnum(static_cast<double>(totalBuildings)));
    std::cout << "[BuildingPlacementScene] manifest="
              << documentJsonString(manifest) << std::endl;
    std::cout << "[BuildingPlacementScene] stamped " << result_.roots.size()
              << " root(s), " << totalBuildings << " building(s)" << std::endl;
}
