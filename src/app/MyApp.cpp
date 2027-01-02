#include <filesystem>
#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/animation/OverlayLayer.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"
#include "src/server/AnimationEditorApi.hpp"
#include "src/app/MyApp.hpp"
#include "src/world/wildlife/ground/WildlifeHeightFunctionGroundProvider.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveOctreeCapture.hpp"

#include "src/world/vehicles/VehicleOctreeStamper.hpp"
#include "src/world/vehicles/VehicleStampCache.hpp"
#include "src/world/vehicles/VehicleAdaptiveDetail.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <zlib.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "src/world/scenes/components/HeightmapIslandTerrain.hpp"
#include "src/world/scenes/components/LisbonTerrain.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimateWeatherModifiers.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/core/expr/ExpressionValue.hpp"
#include "src/world/scenes/program/SceneProgram.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/landmarks/document/ModelDocumentLibrary.hpp"
#include "src/core/math/GradientPerlinSurface.hpp"

#include "src/core/math/geometry/Transformation.hpp"
#include "src/world/trees/TreeLightEmitter.hpp"
#include "src/world/scenes/TestObjectCatalog.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/SceneInitialEnvironmentApplicator.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/characters/HumanWalkAnimation.hpp"
#include "src/world/characters/CharacterGait.hpp"
#include "src/core/character/CharacterGaitParameters.hpp"
#include "src/world/characters/HumanAnatomyValidationProject.hpp"
#include "src/world/characters/HumanEnvironmentInteractionValidationProject.hpp"
#include "src/world/characters/HumanSocialInteractionValidationProject.hpp"
#include "src/world/characters/HumanVoiceSpeechValidationProject.hpp"
#include "src/world/characters/HumanLocomotionValidationProject.hpp"
#include "src/core/character/CharacterAnatomyValidation.hpp"
#include "src/core/character/HairBiologyProfile.hpp"
#include "src/core/character/IndividualVariationGenerator.hpp"
#include "src/core/character/IndividualVariationRequest.hpp"
#include "src/core/character/ReferenceDatasetLibrary.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FacialAction.hpp"
#include "src/core/character/FacialExpression.hpp"
#include "src/core/character/PosePreset.hpp"
#include "src/core/character/PosePresetCatalogue.hpp"
#include "src/app/controllers/MadeiraCinematicProject.hpp"
#include "src/app/controllers/BrushShowcaseProject.hpp"
#include "src/app/controllers/StadiumHumanWalkProject.hpp"
#include "src/app/controllers/ClothesLabShowcaseProject.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/sdf/types/SdfPitchGrass.hpp"
#include "src/geometry/octree/compression/SdfCompressionEngine.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuEncoding.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedSceneGpuPacker.hpp"
#include "src/geometry/octree/residency/ChunkStore.hpp"
#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"

namespace {
std::vector<SceneProgram> sceneDocumentPrograms(const SceneDocument* document) {
    std::vector<SceneProgram> programs;
    if (!document) return programs;
    if (const geojson::Value* programNode = document->configObject("program")) {
        SceneProgram program = SceneProgram::parse(*programNode);
        if (program.valid()) programs.push_back(std::move(program));
        return programs;
    }
    if (!document->configBool("modelPrograms", false)) return programs;
    const geojson::Value* models = document->configMember("models");
    if (!models || !models->isArray()) return programs;
    for (const geojson::Value& entry : models->array) {
        if (!entry.isObject()) continue;
        std::string file;
        std::string modelType;
        documentJsonReadString(entry, "file", file);
        documentJsonReadString(entry, "model", modelType);
        ModelDocument model;
        std::string error;
        bool loaded = false;
        if (!file.empty()) {
            const std::string resolved =
                ModelDocumentLibrary::resolveDocumentPath(file);
            loaded = model.loadFromFile(resolved, &error);
        } else if (!modelType.empty()) {
            ModelDocumentLibrary library;
            if (library.loadBuiltins()) {
                if (const ModelDocument* found = library.findByType(modelType)) {
                    model = *found;
                    loaded = true;
                }
            }
        }
        if (!loaded) {
            std::cerr << "[MyApp] model program '" << file << "' load failed: "
                      << error << "\n";
            continue;
        }
        if (!model.hasProgram()) continue;
        SceneProgram program = SceneProgram::parse(model.program);
        if (program.valid()) programs.push_back(std::move(program));
    }
    return programs;
}

uint64_t hashLabStudio(const LabStudioSettings& s) {
    uint64_t h = 1469598103934665603ull;
    auto mixBytes = [&](const void* data, size_t n) {
        const auto* bytes = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < n; ++i) {
            h ^= bytes[i];
            h *= 1099511628211ull;
        }
    };
    auto mixFloat = [&](float v) { mixBytes(&v, sizeof(v)); };
    auto mixVec3 = [&](const glm::vec3& v) {
        mixFloat(v.x); mixFloat(v.y); mixFloat(v.z);
    };
    auto mixLight = [&](const LabStudioLight& l) {
        mixBytes(&l.enabled, sizeof(l.enabled));
        mixBytes(&l.point, sizeof(l.point));
        mixFloat(l.intensity); mixVec3(l.color);
        mixFloat(l.azimuthDeg); mixFloat(l.elevationDeg);
        mixVec3(l.position); mixFloat(l.range); mixVec3(l.attenuation);
    };
    mixLight(s.key); mixLight(s.fill); mixLight(s.rim);
    mixFloat(s.rigRotationDeg); mixVec3(s.ambientColor);
    mixFloat(s.ambientIntensity); mixVec3(s.backgroundColor);
    mixVec3(s.zenithColor); mixBytes(&s.shadows, sizeof(s.shadows));
    return h;
}

std::string animationAutoTestRepositoryRoot() {
    namespace fs = std::filesystem;
    std::error_code ec;
    auto isRoot = [&](const fs::path& candidate) {
        std::error_code markerEc;
        return fs::exists(candidate / ".git", markerEc) ||
               (fs::exists(candidate / "assets", markerEc) &&
                fs::exists(candidate / "src" / "server" / "web", markerEc));
    };
    auto search = [&](fs::path p) -> std::string {
        for (fs::path cur = p; !cur.empty(); cur = cur.parent_path()) {
            if (isRoot(cur)) return cur.generic_string();
            if (!cur.has_parent_path() || cur.parent_path() == cur) break;
        }
        return {};
    };
    if (const std::string found = search(fs::current_path(ec)); !found.empty())
        return found;
    const fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && !exe.empty()) {
        if (const std::string found = search(exe.parent_path()); !found.empty())
            return found;
    }
    return fs::current_path(ec).generic_string();
}

std::string animationAutoTestProjectPath(const char* fileName) {
    std::string overrideDir;
    if (const char* env = std::getenv("VULKAN_ANIMATION_PROJECT_OUTPUT");
        env && *env)
        overrideDir = env;
    return AnimationProject::animationProjectPath(
        fileName, animationAutoTestRepositoryRoot(), overrideDir);
}

bool saveAnimationAutoTestProject(const AnimationProject& project,
                                  const char* fileName,
                                  std::string* savedPath,
                                  std::string* error) {
    AnimationProject copy = project;
    const std::string outputDir =
        SettingsDocument::loadActive().animationOutputDirectory();
    copy.renderSettings.outputDirectory = outputDir;
    for (AnimationSequence& seq : copy.sequences)
        seq.renderSettings.outputDirectory = outputDir;
    const std::string path = animationAutoTestProjectPath(fileName);
    if (savedPath) *savedPath = path;
    return copy.saveToFile(path, error);
}
}  // namespace


// Build the {onAdded, onDeleted} renderer lambdas for one main-scene space
// (solid or water). Returns the pair of renderer-side lambdas; the caller
// wires them behind a UniqueChangeCollector dedup stage and dispatches on the
// main thread.
std::pair<Octree::OctreeNodeDataHandler, Octree::OctreeNodeDataHandler> build(SceneRenderer* renderer, VulkanApp* app, Scene* scene,
              Layer::Id layer, ThreadPool* genPool, const PublishTarget& target) {

    // Solid/Water terrain is consumed directly by the SDF raymarch table: the
    // octree shape only has to materialize its SDF nodes. No chunk topology
    // pass runs, no vertex/index span is reserved and no VBO/IBO is written
    // for these layers. Video layers keep their dedicated textured renderer.
    Layer* layerObj = scene ? scene->findLayer(layer) : nullptr;
    const bool raymarchOnlyLayer =
        layerObj && layerObj->renderer() != LayerRendererType::Video;

    Octree::OctreeNodeDataHandler onAdded = [renderer, app, scene, layer, genPool, target, raymarchOnlyLayer](const OctreeNodeData& nd) {
        NodeID nid = reinterpret_cast<NodeID>(nd.node);

        if (raymarchOnlyLayer) {
            // Terrain never touches the chunk mesh pools. processNodeLayer()
            // takes its raymarch-only branch: debug overlays plus the
            // disposable CPU surface queued for vegetation placement.
            OctreeNodeData nodeCopy = nd;
            renderer->processNodeLayer(
                *scene, layer, nid, nodeCopy,
                [](Layer::Id, NodeID, const LoDMesh&) {},
                genPool);
            return;
        }

        ChunkManager::ChunkId cid = static_cast<ChunkManager::ChunkId>(nid);

        // SDF debug cubes are collected inside SceneRenderer::processNodeLayer
        // via scene.requestSDFCubes (mirrors the solid mesh walk) — no separate
        // marker pass needed here.
        // Phase 1: mark dirty and begin build IMMEDIATELY when the octree
        // change is detected (before tessellation is dispatched to the
        // worker pool). This transitions Clean → Queed → BuildingCPU.
        if (renderer->world()) {
            renderer->world()->chunkManager().markDirty(cid, nd.node->version);
            renderer->world()->chunkManager().beginBuild(cid);
        }

        OctreeNodeData nodeCopy = nd;
        // Single-mesh handler: each chunk emits exactly one LoDMesh and it is
        // queued as its own entry — the consumer publishes it into the chunk's
        // stable slot.
        renderer->processNodeLayer(*scene, layer, nid, nodeCopy,
            [renderer, cid, nodeCopy, target](Layer::Id layer_, NodeID nid_, const LoDMesh& lodMesh) {
                // Every published chunk is GPU-resident. There is no host-side
                // vertex mirror; an invalidation without a live slot is dropped.
                if (lodMesh.gpuSlot == UINT32_MAX) {
                    return;
                }
                // lodMesh.lod is the 0-based band level (chunkLod - 1); the
                // stored chunkLod is 1-based. finishBuild only when the mesh is
                // the added node's own rung.
                if (nodeCopy.node->getChunkLod() == lodMesh.lod + 1) {
                    // Phase 3: tessellation complete on a worker thread. The
                    // chunk mesh is complete; only the octree version is
                    // tracked here — GPU data goes through slots.
                    if (renderer->world()) {
                        renderer->world()->chunkManager().finishBuild(cid, lodMesh.version);
                    }
                }
                // Phase 4: Queue for main-thread GPU upload. The map is keyed
                // by the emitting octree node id (one entry per octree node;
                // pushing again for the same node overwrites in place, so the
                // last tessellation result wins).
                std::lock_guard<std::mutex> lock(target.queueMutex);
                target.meshData[nid_] = {layer_, nid_, lodMesh, nodeCopy};
            },
            genPool);
    };

    Octree::OctreeNodeDataHandler onDeleted = [renderer, app, scene, target, raymarchOnlyLayer](const OctreeNodeData& nd) {
        NodeID nid = reinterpret_cast<NodeID>(nd.node);

        if (raymarchOnlyLayer) {
            // No chunk slot/dedup record exists for an SDF-only terrain node;
            // just drop any retained debug-overlay records for its address.
            if (renderer->debugCubeRenderer) renderer->debugCubeRenderer->removeCubeForNode(nid);
            if (renderer->debugSDFRenderer) renderer->debugSDFRenderer->removeCubesForNode(nid);
            return;
        }

        // Forget the node's tessellation dedupe record: the node memory may be
        // reused, and a stale entry would suppress re-tessellation of the new
        // occupant.
        if (auto* ls = dynamic_cast<LocalScene*>(scene)) {
            ls->noteDeletedNode(static_cast<uintptr_t>(nid));
        }

        if (renderer->world()) {
            // One slot per chunk: defer the chunk's single slot until its
            // matching re-publish completes (or it ages out in
            // processPendingMeshes). Don't free immediately — the octree node
            // is reused on edit (same NodeID), so republishing the chunk
            // updates the slot in place and consumes this entry.
            const ChunkManager::ChunkId base = static_cast<ChunkManager::ChunkId>(nid);
            uint32_t sidx = renderer->world()->chunkManager().getSlotIndex(base);
            if (sidx == UINT32_MAX) {
                // Coarse ancestor cells are not tracked by the ChunkManager
                // (only frontier chunks are); resolve their slot through the
                // scene chunk map recorded at publish time.
                std::lock_guard<std::recursive_mutex> lock(target.chunksMutex);
                auto it = target.chunks.find(nid);
                if (it != target.chunks.end()) {
                    sidx = it->second.meshId;
                    target.chunks.erase(it);
                }
            }
            if (sidx != UINT32_MAX) {
                target.deferredSlots[nid] = {sidx, app->getCurrentFrame()};
            }
            renderer->world()->chunkManager().removeChunk(base);
            if (renderer->debugCubeRenderer) renderer->debugCubeRenderer->removeCubeForNode(nid);
            if (renderer->debugSDFRenderer) renderer->debugSDFRenderer->removeCubesForNode(nid);
            if (renderer->sdfRenderer) {
                renderer->sdfRenderer->removeLavaChunk(static_cast<uintptr_t>(nid));
            }
            return;
        }
    };
    return { onAdded, onDeleted };
}

// ── Setup-phase alerts ────────────────────────────────────────────────────
// Each setup step below announces itself through the shared alert front end
// in sounds/ once it has completed. sounds/alert.sh honors ALERT_MODE (tts by
// default, notify for an OS notification, both in parallel, or off): in TTS
// mode it enqueues the checked-in mp3 synchronously on sounds/play.sh (queue
// order == call order) and leaves playback to a detached drainer, so app and
// build voices serialize instead of overlapping; notifications are dispatched
// immediately and independently. This is the same front end the Makefile
// alerts use, so app and build alerts follow one configuration. No-op when
// the sounds folder is missing (e.g. a standalone copy of bin/).
void playSetupAlert(const char* name) {
    namespace fs = std::filesystem;
    static const fs::path script = [] {
        std::error_code ec;
        for (const char* candidate : {"../sounds/alert.sh", "sounds/alert.sh"})
            if (fs::exists(candidate, ec)) return fs::weakly_canonical(candidate, ec);
        return fs::path{};
    }();
    if (script.empty()) return;

    std::string cmd = "sh '" + script.string() + "' '" + name + "'";
    cmd += " </dev/null >/dev/null 2>&1";
    // Best-effort: a failed spawn must not affect startup, but keep the result
    // checked so a broken sounds/ script is at least visible in the log.
    const int spawnResult = std::system(cmd.c_str());
    if (spawnResult != 0) {
        std::cerr << "[Alert] failed to dispatch alert '" << name
                  << "' (system returned " << spawnResult << ")\n";
    }
}

// Linear-interpolation percentile (p in 0..100) over a copy of `values`;
// empty input returns 0. Only the shutdown [Bench] summary calls it (T9), so
// the copy and the O(n log n) sort never touch the per-frame record path.
double percentile(std::vector<double> values, double p) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    if (values.size() == 1) return values.front();
    const double rank = static_cast<double>(values.size() - 1) * (p / 100.0);
    const size_t low = static_cast<size_t>(std::floor(rank));
    const size_t high = static_cast<size_t>(std::ceil(rank));
    if (low == high) return values[low];
    return values[low] +
           (values[high] - values[low]) * (rank - static_cast<double>(low));
}

int main(int argc, char** argv) {
    app::raiseRealtimePriorityLimit();
    const app::CommandLineOptions options = app::parseCommandLine(argc, argv);
    app::applyCommandLineToEnvironment(options);

    // One running instance owns the GPU, window and audio at a time. A second
    // launch blocks here until the current instance exits, then continues with
    // its own window; the kernel releases the lock even after a crash.
    app::SingleInstanceLock instanceLock;
    instanceLock.acquire();

    try {
        MyApp app;
        app.remoteEndpoint = options.remoteEndpoint;
        app.remoteDisabled = options.remoteDisabled;
        app.run();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
}


uint64_t MyApp::raymarchLayerSignature() const {
    if (!world) return 0;
    const Scene& scene = world->activeScene();
    // FNV-1a over the layer list shape. IDs are stable handles; the octree
    // pointer catches a layer re-created with the same id.
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    mix(scene.layerCount());
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        const Layer* l = scene.layerAt(i);
        if (!l) {
            mix(0xffffffffu);
            continue;
        }
        mix(static_cast<uint64_t>(static_cast<uint32_t>(l->id())));
        mix(l->enabled() ? 1u : 0u);
        mix(static_cast<uint64_t>(l->renderer()));
        mix(reinterpret_cast<uintptr_t>(l->octree()));
    }
    // Late-bound scene forest: the tree octrees are stamped by a background
    // worker, so the layer list/pointers above do not change when a unit
    // attaches. This revision bumps once when the far batch lands, giving the
    // table one rebuild after the forest is settled (the near unit's cards and
    // impostors already attached without needing the SDF table).
    if (const auto* local = dynamic_cast<const LocalScene*>(&scene)) {
        mix(local->sceneForestRevision());
    }
    return h;
}

void MyApp::markRaymarchDirtyRegion(Layer::Id layer, const glm::vec3& min,
                                    const glm::vec3& max) {
    if (layer < 0 || raymarchFullRebuild_) return; // full walk already covers it
    RaymarchDirtyRegion& region = raymarchDirtyRegion_;
    if (!region.valid) {
        region.layer = layer;
        region.min = min;
        region.max = max;
        region.valid = true;
        region.wholeLayer = false;
        return;
    }
    if (region.layer != layer) {
        // One splice can only rebuild one contiguous slice; two edited layers
        // before the same revision need the full walk.
        markRaymarchWorldDirty();
        return;
    }
    region.min = glm::min(region.min, min);
    region.max = glm::max(region.max, max);
}

void MyApp::markRaymarchDirtySphere(Layer::Id layer, const glm::vec3& center,
                                    float radius) {
    const glm::vec3 extent(glm::max(radius, 0.0f));
    markRaymarchDirtyRegion(layer, center - extent, center + extent);
}

void MyApp::markRaymarchWholeLayerDirty(Layer::Id layer) {
    surfaceWater_.notifyTerrainChanged();
    if (layer < 0 || raymarchFullRebuild_) return;
    RaymarchDirtyRegion& region = raymarchDirtyRegion_;
    if (region.valid && region.layer != layer) {
        markRaymarchWorldDirty();
        return;
    }
    region.layer = layer;
    region.valid = true;
    region.wholeLayer = true;
}

void MyApp::markRaymarchWorldDirty() {
    surfaceWater_.notifyTerrainChanged();
    raymarchFullRebuild_ = true;
    raymarchDirtyRegion_ = RaymarchDirtyRegion{};
    raymarchFirstBuildWait_ = 0.0f;
}

void MyApp::waitForRaymarchBuild() {
    if (raymarchBuildFuture_.valid()) {
        try {
            (void)raymarchBuildFuture_.get();
        } catch (const std::exception& e) {
            std::cerr << "[raymarch] build worker failed: " << e.what() << std::endl;
        } catch (...) {
            std::cerr << "[raymarch] build worker failed (unknown)" << std::endl;
        }
    }
    waitForRaymarchSamples();
}

void MyApp::waitForRaymarchSamples() {
    if (raymarchSamplesFuture_.valid()) {
        try {
            (void)raymarchSamplesFuture_.get();
        } catch (const std::exception& e) {
            std::cerr << "[raymarch] sample worker failed: " << e.what() << std::endl;
        } catch (...) {
            std::cerr << "[raymarch] sample worker failed (unknown)" << std::endl;
        }
    }
    raymarchPendingSamples_.reset();
}

void MyApp::startRaymarchSamples(std::unique_ptr<PendingRaymarchSamples> job) {
    if (!job || !job->table) return;
    if (raymarchSamplesFuture_.valid()) {
        // Keep only the newest request; the old table's samples are stale.
        raymarchPendingSamples_ = std::move(job);
        return;
    }
    auto table = std::move(job->table);
    auto previous = std::move(job->previous);
    auto densityField = std::move(job->densityField);
    auto linearFeatures = std::move(job->linearFeatures);
    auto ecosystemField = std::move(job->ecosystemField);
    auto ecologicalSnapshot = std::move(job->ecologicalSnapshot);
    const RaymarchDirtyRegion dirty = job->dirty;
    const bool scoped = job->scoped;
    const uint64_t generation = job->generation;
    const bool overrideGrassMask = job->overrideGrassMask;
    const auto sceneGrassMask = job->grassMask;
    const auto extraGrassMaterials = job->extraGrassMaterials;
    raymarchSamplesFuture_ = std::async(
        std::launch::async,
        [table = std::move(table), previous = std::move(previous),
         densityField = std::move(densityField),
         linearFeatures = std::move(linearFeatures),
         ecosystemField = std::move(ecosystemField),
         ecologicalSnapshot = std::move(ecologicalSnapshot), dirty, scoped,
         generation, overrideGrassMask, sceneGrassMask, extraGrassMaterials,
         vegContext = vegetationContext_.get()]() {
            RaymarchSamplesResult result;
            result.generation = generation;
            const auto sampleStart = std::chrono::steady_clock::now();
            buildVegetationSamples(*table, previous, dirty, scoped,
                                   result.buckets, result.totalSamples,
                                   result.grassPatches, result.sampledPatches,
                                   result.dirtyBuckets, result.replacedBuckets,
                                   result.reusedPrevious, vegContext,
                                   densityField.get(),
                                   linearFeatures.get(),
                                   ecosystemField.get(),
                                   ecologicalSnapshot.get(),
                                   overrideGrassMask ? &sceneGrassMask : nullptr,
                                   extraGrassMaterials);
            result.sampleMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - sampleStart).count();
            result.bucketCount = result.buckets ? result.buckets->size() : 0;
            return result;
        });
}

void MyApp::pollRaymarchSamples() {
    if (raymarchSamplesFuture_.valid() &&
        raymarchSamplesFuture_.wait_for(std::chrono::seconds(0)) ==
            std::future_status::ready) {
        RaymarchSamplesResult result;
        try {
            result = raymarchSamplesFuture_.get();
        } catch (const std::exception& e) {
            std::cerr << "[raymarch] sample worker failed: " << e.what()
                      << std::endl;
        } catch (...) {
            std::cerr << "[raymarch] sample worker failed (unknown)" << std::endl;
        }
        if (result.generation != 0 &&
            result.generation == raymarchTable_.version) {
            raymarchSamples_ = std::move(result.buckets);
            raymarchSamplesPublished_ = true;
            raymarchSampleTotal_ = result.totalSamples;
            if (result.dirtyBuckets == 0 && !result.reusedPrevious) {
                raymarchGrassPatches_ = result.grassPatches;
                raymarchSampledPatches_ = result.sampledPatches;
            }
            generateVegetationFromRaymarchTable();
            std::string sampleScope;
            if (result.reusedPrevious) {
                sampleScope = "reused previous set";
            } else if (result.dirtyBuckets > 0) {
                sampleScope = "scoped " +
                    std::to_string(result.replacedBuckets) + "/" +
                    std::to_string(result.dirtyBuckets) + " buckets replaced";
            } else {
                sampleScope = "full";
            }
            std::cout << "[raymarch] samples revision " << result.generation
                      << ": " << raymarchSampleTotal_ << " samples, sample "
                      << result.sampleMs << " ms (" << sampleScope
                      << "), buckets " << result.bucketCount << std::endl;
        }
    }
    if (!raymarchSamplesFuture_.valid() && raymarchPendingSamples_) {
        startRaymarchSamples(std::move(raymarchPendingSamples_));
    }
}

void MyApp::refreshRaymarchTable(float deltaTime) {
    if (!sceneRenderer || !sceneRenderer->octreeRaymarchRenderer) return;
    OctreeRaymarchRenderer& renderer = *sceneRenderer->octreeRaymarchRenderer;
    consumeChunkResidencyInvalidations();

    // Consume completed stage-2 grass work before starting a new table build.
    pollRaymarchSamples();

    // Consume a completed worker build first. The table and grass samples are
    // produced off the render thread; only the swap, upload and enqueue happen
    // here. A build that finished for an older generation is discarded.
    if (raymarchBuildFuture_.valid()) {
        if (raymarchBuildFuture_.wait_for(std::chrono::seconds(0)) !=
            std::future_status::ready) {
            return;
        }
        RaymarchBuildResult result;
        try {
            result = raymarchBuildFuture_.get();
        } catch (const std::exception& e) {
            std::cerr << "[raymarch] build worker failed: " << e.what() << std::endl;
            raymarchFullRebuild_ = true;
            raymarchDirtyRegion_ = RaymarchDirtyRegion{};
            raymarchDirty_ = true;
            raymarchDirtyTime_ = 1.0f;
            return;
        } catch (...) {
            std::cerr << "[raymarch] build worker failed (unknown)" << std::endl;
            raymarchFullRebuild_ = true;
            raymarchDirtyRegion_ = RaymarchDirtyRegion{};
            raymarchDirty_ = true;
            raymarchDirtyTime_ = 1.0f;
            return;
        }
        const Scene* resultScene = raymarchBuildScene_;
        const bool resultCurrent =
            isRaymarchResultCurrent(result, resultScene) && !useRemote;
        if (resultCurrent) {
            const auto publishStart = std::chrono::steady_clock::now();
            // Ping-pong: the worker's table becomes current and the old table
            // becomes the next build target, keeping its vector capacity.
            std::swap(raymarchTable_, raymarchBuildTable_);
            raymarchTable_.version = ++raymarchTableVersion_;
            // Keep the next build target at least as large as the table just
            // published. The two-table swap then reuses capacity instead of
            // regrowing 74 MB from the 32k seed on every edit.
            if (raymarchBuildTable_.nodes.capacity() <
                raymarchTable_.nodes.size()) {
                raymarchBuildTable_.nodes.reserve(raymarchTable_.nodes.size());
            }
            raymarchTableView_.reset();
            // Publish into this frame's slot now; the other slots version-check
            // on their next use (upload() is a no-op when the revision matches).
            const auto uploadStart = std::chrono::steady_clock::now();
            const bool progressiveOwnsSlot =
                renderer.progressiveGpuStreamingEnabled() &&
                renderer.hasPublishedProgressiveGpuRepresentation();
            if (!progressiveOwnsSlot)
                renderer.upload(getCurrentFrame(), raymarchTable_);
            const double uploadMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - uploadStart).count();
            const double publishMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - publishStart).count();
            // Stage 2 starts from an immutable copy, so the render thread is
            // free to publish the table and keep drawing while grass is
            // sampled. The previous published set stays live until then.
            auto job = std::make_unique<PendingRaymarchSamples>();
            job->table = result.sampleTable;
            job->previous = result.previousSamples
                                ? result.previousSamples
                                : raymarchSamples_;
            job->dirty = result.dirty;
            job->generation = raymarchTable_.version;
            job->scoped = result.scoped;
            if (scene::SceneTab* sampleTab = activeSceneTab();
                sampleTab && sampleTab->builder()) {
                job->densityField =
                    sampleTab->builder()->vegetationDensityField();
                job->linearFeatures =
                    sampleTab->builder()->linearFeatureNetwork();
                job->ecosystemField =
                    sampleTab->builder()->ecosystemField();
                job->ecologicalSnapshot =
                    sampleTab->builder()->ecologicalRenderSnapshot();
            }
            {
                scene::SceneTab* sampleTab = activeSceneTab();
                const SceneDocument* sampleDoc =
                    sampleTab ? sampleTab->document().get() : nullptr;
                if (sampleDoc && sampleDoc->sceneType == "football-stadium") {
                    // Stadium models use dedicated material slots 199..252,
                    // outside the legacy terrain-mix mask range. Use a
                    // stadium-only mask: zero legacy bits, allow only the
                    // dedicated stadium grass ground/dry material bases so
                    // paving, concrete, roofs and interiors never sprout tufts.
                    job->overrideGrassMask = true;
                    job->grassMask = {0u, 0u};
                    uint32_t ground = 0u, dry = 0u;
                    StadiumMaterialProfiles::findMaterialBase(
                        "Stadium_Grass_Ground", ground);
                    StadiumMaterialProfiles::findMaterialBase(
                        "Stadium_Grass_Dry", dry);
                    job->extraGrassMaterials.clear();
                    if (ground != 0u) job->extraGrassMaterials.push_back(ground);
                    if (dry != 0u) job->extraGrassMaterials.push_back(dry);
                }
            }
            const bool samplesPending = static_cast<bool>(job->table);
            raymarchSamplesPublished_ = !samplesPending;
            if (samplesPending) startRaymarchSamples(std::move(job));
            if (surfaceMappingManager_ && world) {
                Scene& activeScene = world->activeScene();
                std::vector<std::shared_ptr<Octree>> solidOctrees;
                for (size_t li = 0; li < activeScene.layerCount(); ++li) {
                    Layer* layer = activeScene.layerAt(li);
                    if (!layer || !layer->enabled()) continue;
                    if (layer->renderer() != LayerRendererType::Solid) continue;
                    std::shared_ptr<Octree> tree = layer->octreeRef();
                    if (tree && tree->root) solidOctrees.push_back(std::move(tree));
                }
                const bool scopedDirty = result.dirty.valid &&
                                         !result.dirty.wholeLayer &&
                                         result.mode == RaymarchBuildMode::Incremental;
                surfaceMappingManager_->notifySceneRevision(
                    raymarchTable_.version,
                    !scopedDirty && result.mode != RaymarchBuildMode::Incremental,
                    scopedDirty, result.dirty.min, result.dirty.max, solidOctrees);
            }
            std::cout << "[raymarch] published revision " << raymarchTable_.version
                      << ": " << raymarchTable_.nodes.size() << " nodes, build "
                      << result.buildMs << " ms ("
                      << (result.mode == RaymarchBuildMode::Incremental
                              ? "incremental" : "full")
                      << "), publish " << publishMs << " ms (upload "
                      << uploadMs << " ms), "
                      << (samplesPending ? "samples pending" : "no samples");
            // The 65 MB FNV scan is a gate diagnostic, not a release cost.
            if (std::getenv("VULKAN_RAYMARCH_VERIFY") != nullptr) {
                std::cout << ", table hash "
                          << octreeRaymarchTableHash(raymarchTable_);
            }
            std::cout << std::endl;
        } else if (!useRemote) {
            // Stale epoch/scene/generation: discard without publication or
            // version increment, keep the previous immutable GPU revision and
            // schedule a full correctness-first rebuild of the current state.
            if (std::getenv("VULKAN_CHUNK_RESIDENCY_DIAG") != nullptr) {
                std::cout << "[raymarch] discarded stale build generation="
                          << result.generation << " epoch="
                          << result.contentEpoch << " currentEpoch="
                          << currentSceneContentEpoch() << std::endl;
            }
            raymarchFullRebuild_ = true;
            raymarchDirtyRegion_ = RaymarchDirtyRegion{};
            raymarchDirty_ = true;
            raymarchDirtyTime_ = 1.0f;
            raymarchFirstBuildWait_ = 0.0f;
        }
    }

    // S2: the table is walked from the octree. Never read it while the content
    // worker owns the tree; contentReady gates the empty pre-content state.
    if (sceneContentLoading() || !sceneContentReady()) return;
    // Remote scenes stream chunk records and carry no local octree SDFs, so
    // there is nothing to march. There is no raster terrain fallback.
    if (!world || useRemote) return;

    const uint64_t sig = raymarchLayerSignature();
    if (!raymarchSignaturePrimed_ || sig != raymarchLayerSignature_) {
        const bool firstBuild = !raymarchSignaturePrimed_;
        raymarchLayerSignature_ = sig;
        raymarchSignaturePrimed_ = true;
        raymarchDirty_ = true;
        // The layer list changed (load/tab switch/add/remove/re-renderer):
        // the slices are no longer a common base, so force the full walk. The
        // first build after content load starts immediately; later changes
        // keep the short debounce so a rebuild burst coalesces.
        markRaymarchWorldDirty();
        raymarchDirtyTime_ = firstBuild ? 1.0f : 0.0f;
    }
    if (!raymarchDirty_) return;
    // Phase 2: avoid a terrain-only first revision that the tree publish
    // immediately invalidates. The grace is bounded so a slow or stuck tree
    // build cannot hide the terrain indefinitely.
    if (raymarchTable_.version == 0 && globalTrees_ &&
        (globalTrees_->building() ||
         (globalTrees_->complete() && !globalTrees_->published())) &&
        raymarchFirstBuildWait_ < 3.0f) {
        raymarchFirstBuildWait_ += std::max(deltaTime, 0.0f);
        return;
    }
    raymarchDirtyTime_ += std::max(deltaTime, 0.0f);
    if (raymarchDirtyTime_ < 0.4f) return;
    if (raymarchBuildFuture_.valid()) return; // one build in flight
    // Do not start a build while a page-out request is pending. Epoch changes
    // will make any earlier result stale, and the post-detach/rebuild pass
    // starts from the new tree state once the ticket resolves.
    if (chunkResidencyGate_ != nullptr &&
        chunkResidencyGate_->hasPendingTickets())
        return;

    raymarchDirty_ = false;
    raymarchDirtyTime_ = 0.0f;
    raymarchFirstBuildWait_ = 0.0f;
    const uint64_t generation = ++raymarchBuildGeneration_;
    // The scene outlives the build: reset/tab-switch paths join the future
    // before touching the tree or destructing the scene.
    Scene& scene = world->activeScene();
    raymarchBuildScene_ = &scene;
    raymarchBuildContentEpoch_ = currentSceneContentEpoch();
    const uint64_t contentEpoch = raymarchBuildContentEpoch_;
    const Scene* sourceScene = &scene;
    const size_t maxNodes = renderer.maxNodes();
    // Consume the recorded edit scope. The worker owns the snapshot from here;
    // edits that land while it runs accumulate in raymarchDirtyRegion_ for the
    // next revision (a different layer invalidates the region -> full build).
    const bool fullBuild = raymarchFullRebuild_;
    const RaymarchDirtyRegion dirty =
        fullBuild ? RaymarchDirtyRegion{} : raymarchDirtyRegion_;
    raymarchFullRebuild_ = false;
    raymarchDirtyRegion_ = RaymarchDirtyRegion{};
    // Immutable snapshot for the scoped vegetation merge: only the pointer is
    // copied, the bucket payloads stay shared with the published set.
    std::shared_ptr<const std::vector<VegetationBucket>> previousSamples =
        raymarchSamples_;
    raymarchBuildTable_.version = 0;
    raymarchBuildFuture_ = std::async(
        std::launch::async,
        [this, sourceScene, maxNodes, generation, contentEpoch, dirty,
         previousSamples]() {
            Scene& buildScene = *const_cast<Scene*>(sourceScene);
            RaymarchBuildResult result;
            result.generation = generation;
            result.contentEpoch = contentEpoch;
            result.sceneIdentity = sourceScene;
            const auto buildStart = std::chrono::steady_clock::now();
            LocalScene* localScene = dynamic_cast<LocalScene*>(&buildScene);
            if (localScene != nullptr && dirty.valid) {
                // The ping-pong build target holds the revision before the
                // last publish, not the current one. Start every incremental
                // revision from the exact published table: the dirty slice
                // rebuild then splices onto the current state, not a stale
                // base (a copy is ~65 MB, an order of magnitude below the
                // saved full walk).
                raymarchBuildTable_ = raymarchTable_;
                raymarchBuildTable_.version = 0;
                result.mode = localScene->buildRaymarchTableIncremental(
                    raymarchBuildTable_, maxNodes, dirty);
                result.ok = !raymarchBuildTable_.nodes.empty();
            } else {
                raymarchBuildTable_.version = 0;
                result.ok = buildScene.buildRaymarchTable(raymarchBuildTable_, maxNodes);
                result.mode = RaymarchBuildMode::Full;
            }
            result.buildMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - buildStart).count();
            result.dirty = dirty;
            result.scoped =
                result.mode == RaymarchBuildMode::Incremental && dirty.valid &&
                previousSamples && !previousSamples->empty();
            result.previousSamples = previousSamples;
            // Immutable stage-2 input: the render thread swaps the built table
            // into raymarchTable_ while the grass worker reads this copy.
            if (result.ok)
                result.sampleTable =
                    std::make_shared<const OctreeRaymarchTable>(raymarchBuildTable_);
            return result;
        });
}

void MyApp::refreshCompressedTable(uint64_t frameIndex) {
    if (!sceneRenderer || !sceneRenderer->octreeRaymarchRenderer) return;
    OctreeRaymarchRenderer& renderer = *sceneRenderer->octreeRaymarchRenderer;
    Scene* active = world ? &world->activeScene() : nullptr;
    // Headless/automation hook: VULKAN_SDF_COMPRESSION=<algorithm name|1>
    // runs the selected compression over every non-global scene layer once
    // after the content is ready, publishes the documents to the scene and
    // lets the normal host pack/upload path drive the renderer. Optional
    // VULKAN_SDF_COMPRESSION_DEBUG=<view name|index> selects a diagnostic
    // view and VULKAN_SDF_COMPRESSION_LOD=<level> forces explicit LOD.
    if (!sdfCompressionEnvApplied_) {
        const char* env = std::getenv("VULKAN_SDF_COMPRESSION");
        if (env && env[0] != '\0' && std::strcmp(env, "0") != 0 &&
            active && !useRemote && sceneContentReady() &&
            !sceneContentLoading()) {
            sdfCompressionEnvApplied_ = true;
            SdfCompressionConfig& config = active->sdfCompression();
            config.enabled = true;
            std::string alg = env;
            std::transform(alg.begin(), alg.end(), alg.begin(),
                           [](unsigned char c) { return std::tolower(c); });
            for (uint32_t i = 0; i < kSdfCompressionAlgorithmCount; ++i) {
                std::string name =
                    sdfCompressionAlgorithmName(
                        static_cast<SdfCompressionAlgorithm>(i));
                std::transform(name.begin(), name.end(), name.begin(),
                               [](unsigned char c) { return std::tolower(c); });
                if (alg == name) {
                    config.algorithm =
                        static_cast<SdfCompressionAlgorithm>(i);
                    break;
                }
            }
            if (const char* dbg = std::getenv("VULKAN_SDF_COMPRESSION_DEBUG")) {
                bool matched = false;
                for (uint32_t i = 0; i < kSdfCompressionDebugViewCount; ++i) {
                    std::string name = sdfCompressionDebugViewName(
                        static_cast<SdfCompressionDebugView>(i));
                    std::string lower = dbg;
                    std::transform(lower.begin(), lower.end(), lower.begin(),
                                   [](unsigned char c) {
                                       return std::tolower(c);
                                   });
                    std::transform(name.begin(), name.end(), name.begin(),
                                   [](unsigned char c) {
                                       return std::tolower(c);
                                   });
                    if (lower == name || std::to_string(i) == lower) {
                        config.debugView =
                            static_cast<SdfCompressionDebugView>(i);
                        matched = true;
                        break;
                    }
                }
                if (!matched)
                    std::cerr << "[raymarch] VULKAN_SDF_COMPRESSION_DEBUG=\"" << dbg
                              << "\" is not a compression debug view; keeping "
                              << sdfCompressionDebugViewName(config.debugView)
                              << std::endl;
            }
            if (const char* lod = std::getenv("VULKAN_SDF_COMPRESSION_LOD")) {
                const int level = std::atoi(lod);
                if (level >= 0) {
                    config.explicitLod = true;
                    config.automaticLod = false;
                    config.explicitLodLevel = level;
                }
            }
            if (const char* runtime = std::getenv("VULKAN_SDF_COMPRESSION_RUNTIME")) {
                std::string value = runtime;
                std::transform(value.begin(), value.end(), value.begin(),
                               [](unsigned char c) { return std::tolower(c); });
                if (value == "direct" || value == "directcompressed")
                    config.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::DirectCompressed;
                else if (value == "predecoded" || value == "predecode")
                    config.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Predecoded;
                else
                    config.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Auto;
            }
            if (const char* predecode = std::getenv("VULKAN_SDF_COMPRESSION_PREDECODE")) {
                const int resolution = std::atoi(predecode);
                if (resolution >= 2) config.predecodeResolution = resolution;
            }
            if (const char* morton = std::getenv("VULKAN_SDF_COMPRESSION_MORTON")) {
                config.mortonDenseLayout = std::atoi(morton) != 0;
            }
            active->markSdfCompressionChanged();
            SdfCompressionStats summary;
            summary.compressionRatio = 1.0;
            std::vector<Layer::Id> docIds;
            std::vector<SdfCompressedOctree> docs;
            for (size_t i = 0; i < active->layerCount(); ++i) {
                Layer* layer = active->layerAt(i);
                if (!layer || layer->isGlobal() || !layer->octree() ||
                    !layer->octree()->root)
                    continue;
                SdfCompressedOctree doc = SdfCompressionEngine::compress(
                    *layer->octree(), config);
                summary.sourceNodes += doc.stats.sourceNodes;
                summary.surfaceSourceNodes += doc.stats.surfaceSourceNodes;
                summary.originalBytes += doc.stats.originalBytes;
                summary.compressedBytes += doc.stats.compressedBytes;
                summary.uniqueTemplates += doc.stats.uniqueTemplates;
                summary.compressedInstances += doc.stats.compressedInstances;
                summary.maxSdfError = std::max(summary.maxSdfError,
                                               doc.stats.maxSdfError);
                summary.rmsSdfError = std::max(summary.rmsSdfError,
                                               doc.stats.rmsSdfError);
                if (!doc.empty()) {
                    docIds.push_back(layer->id());
                    docs.push_back(std::move(doc));
                }
            }
            if (summary.compressedBytes > 0u) {
                summary.compressionRatio =
                    static_cast<double>(summary.originalBytes) /
                    static_cast<double>(summary.compressedBytes);
            }
            active->setSdfCompressionStats(summary);
            active->setCompressedLayerDocuments(std::move(docIds),
                                                std::move(docs));
            std::cout << "[raymarch] VULKAN_SDF_COMPRESSION=" << env
                      << " algorithm="
                      << sdfCompressionAlgorithmName(config.algorithm)
                      << " layers=" << active->compressedLayers().size()
                      << " ratio=" << summary.compressionRatio << "x"
                      << " debug="
                      << sdfCompressionDebugViewName(config.debugView)
                      << " runtime="
                      << sdfGpuRuntimeStrategyName(config.gpuRuntimeStrategy)
                      << " predecode=" << config.predecodeResolution
                      << std::endl;
        }
    }
    const uint64_t docRevision = active ? active->compressedDocumentRevision() : 0u;
    const uint64_t configRevision = active ? active->sdfCompressionRevision() : 0u;
    uint64_t key = 1469598103934665603ull;
    auto mix = [&key](uint64_t value) {
        key ^= value;
        key *= 1099511628211ull;
    };
    mix(raymarchTable_.version);
    mix(docRevision);
    mix(configRevision);
    mix(useRemote ? 1u : 0u);
    mix(static_cast<uint64_t>(raymarchTable_.layerRoots.size()));
    for (size_t i = 0; i < raymarchTable_.layerRoots.size() && i < 32u; ++i) {
        mix(static_cast<uint64_t>(
            static_cast<uint32_t>(raymarchTable_.layerRoots[i].layerId)));
    }
    if (!compressedPacked_ || key != compressedPackedKey_) {
        compressedPacked_ = true;
        compressedPackedKey_ = key;
        compressedGpuWords_.clear();
        if (active && !useRemote) {
            const SdfCompressionConfig& config = active->sdfCompression();
            const auto& docs = active->compressedLayers();
            const auto& ids = active->compressedLayerIds();
            if (config.enabled && !docs.empty() && docs.size() == ids.size() &&
                !raymarchTable_.layerRoots.empty()) {
                std::vector<const SdfCompressedOctree*> docPtrs;
                std::vector<uint32_t> rootIndices;
                for (size_t d = 0; d < docs.size(); ++d) {
                    if (docs[d].empty()) continue;
                    int64_t rootIndex = -1;
                    for (size_t r = 0; r < raymarchTable_.layerRoots.size() &&
                                       r < 256u; ++r) {
                        if (raymarchTable_.layerRoots[r].layerId ==
                            static_cast<int32_t>(ids[d])) {
                            rootIndex = static_cast<int64_t>(r);
                            break;
                        }
                    }
                    if (rootIndex >= 0) {
                        docPtrs.push_back(&docs[d]);
                        rootIndices.push_back(static_cast<uint32_t>(rootIndex));
                    }
                }
                if (!docPtrs.empty()) {
                    const uint32_t rootCount = static_cast<uint32_t>(
                        std::min<size_t>(raymarchTable_.layerRoots.size(), 256u));
                    const SdfCompressedGpuTable table =
                        SdfCompressedSceneGpuPacker::pack(
                            docPtrs, rootIndices, rootCount, config);
                    if (table.valid() && !table.templates.empty() &&
                        !table.roots.empty()) {
                        compressedGpuWords_ = table.serializeWords();
                        ++compressedGpuTableVersion_;
                        uint32_t encodingCounts[static_cast<uint32_t>(
                            SdfCompressedGpuEncoding::Count)] = {};
                        std::string encodingSummary;
                        for (const SdfCompressedGpuTemplate& gt : table.templates) {
                            if (gt.encoding < static_cast<uint32_t>(
                                    SdfCompressedGpuEncoding::Count))
                                ++encodingCounts[gt.encoding];
                        }
                        for (uint32_t e = 0u; e < static_cast<uint32_t>(
                                 SdfCompressedGpuEncoding::Count); ++e) {
                            if (encodingCounts[e] == 0u) continue;
                            if (!encodingSummary.empty()) encodingSummary += ",";
                            encodingSummary += sdfCompressedGpuEncodingName(
                                static_cast<SdfCompressedGpuEncoding>(e));
                            encodingSummary += ":" +
                                std::to_string(encodingCounts[e]);
                        }
                        std::cout << "[raymarch] compressed GPU table revision "
                                  << compressedGpuTableVersion_
                                  << ": roots=" << docPtrs.size() << "/"
                                  << rootCount
                                  << " templates=" << table.templates.size()
                                  << " instances=" << table.instances.size()
                                  << " words=" << compressedGpuWords_.size()
                                  << " (" << (table.memoryBytes() / 1024u)
                                  << " KiB) algorithm="
                                  << sdfCompressionAlgorithmName(config.algorithm)
                                  << " debug="
                                  << sdfCompressionDebugViewName(config.debugView)
                                  << " runtime="
                                  << sdfGpuRuntimeStrategyName(config.gpuRuntimeStrategy)
                                  << " encodings=" << encodingSummary
                                  << std::endl;
                    }
                }
            }
        }
    }
    renderer.uploadCompressed(frameIndex, compressedGpuWords_,
                              compressedGpuTableVersion_);
}

void MyApp::clearCompressedTable() {
    compressedGpuWords_.clear();
    compressedPacked_ = false;
    compressedPackedKey_ = 0;
    sdfCompressionEnvApplied_ = false;
    if (sceneRenderer && sceneRenderer->octreeRaymarchRenderer) {
        for (uint32_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f)
            sceneRenderer->octreeRaymarchRenderer->uploadCompressed(f, {}, 0u);
    }
}

bool MyApp::treeFamilyEnabled(treebiome::Family family) const {
    switch (family) {
        case treebiome::Family::Cork: return settings.corkTreesEnabled;
        case treebiome::Family::Eucalyptus: return settings.eucalyptusTreesEnabled;
        case treebiome::Family::Pine: return settings.pineTreesEnabled;
        default: return true;
    }
}

void MyApp::refreshTreeImpostorAssets() {
    if (!world || !sceneRenderer || !sceneRenderer->treeImpostorRenderer) return;
    Scene& scene = world->activeScene();
    std::vector<Layer::Id> live;
    live.reserve(scene.layerCount());
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        Layer* layer = scene.layerAt(i);
        if (!layer) continue;
        live.push_back(layer->id());
        // Render and Impostor are independent gates. A family disabled in the
        // settings draws neither representation.
        bool renderEnabled = layer->enabled();
        bool impostorEnabled = layer->impostorEnabled();
        if (isTreeLayer(layer->id())) {
            const auto family = static_cast<treebiome::Family>(
                treeFamilyOfLayer(layer->id()));
            if (!treeFamilyEnabled(family)) {
                renderEnabled = false;
                impostorEnabled = false;
            }
        }
        std::shared_ptr<const LayerImpostor> asset = layer->impostor();
        sceneRenderer->treeImpostorRenderer->setLayerImpostor(
            this, layer->id(), std::move(asset), impostorEnabled, renderEnabled);
    }
    sceneRenderer->treeImpostorRenderer->retainLayers(this, live);
}

void MyApp::updateTreeRealLayer() {
    // The real octree is populated once at content build time and never
    // changes; the impostor only replaces its far view. Switching between the
    // two therefore costs NOTHING here: the layer's SDF stays resident in the
    // raymarch table (LocalScene::buildRaymarchTable keeps impostor layers)
    // and this function only recomputes one visibility bit per frame. Do not
    // toggle Layer::enabled() or dirty the table: that rebuilt the whole scene
    // table and regenerated 550k grass samples on every hand-off (seconds).
    if (!sceneRenderer || !sceneRenderer->octreeRaymarchRenderer) return;
    OctreeRaymarchRenderer& raymarch = *sceneRenderer->octreeRaymarchRenderer;

    // Always recompute from scratch: root indices are only stable within one
    // table revision, so a stale bit could hide an unrelated layer.
    uint32_t hiddenMask = 0;
    std::unordered_set<Layer::Id> hiddenRealLayers;
    if (world && !useRemote && !sceneContentLoading() && sceneContentReady()) {
        // Cheap idempotent sync: picks up the Layers widget's impostor gate and
        // any asset replaced by a content rebuild.
        refreshTreeImpostorAssets();

        Scene& scene = world->activeScene();
        const glm::vec3 cameraPos = camera.getPosition();
        std::vector<Layer::Id> live;
        live.reserve(scene.layerCount());
        for (size_t i = 0; i < scene.layerCount(); ++i) {
            Layer* layer = scene.layerAt(i);
            if (!layer) continue;
            std::shared_ptr<const LayerImpostor> asset = layer->impostor();
            if (!asset || asset->instances.empty()) continue;
            live.push_back(layer->id());
            const float handoff = std::max(
                0.0f, asset->impostorDistance > 0.0f
                          ? asset->impostorDistance
                          : effectiveVegetationLodDistance());

            // Render and Impostor are independent gates:
            //   Render on,  Impostor off -> real geometry at every distance
            //   Render off, Impostor on  -> billboard at every distance
            //   Render on,  Impostor on  -> automatic near/far hand-off
            //   both off                 -> neither representation
            // A family disabled in the settings draws neither. Hide the real
            // raymarch root here and let refreshTreeImpostorAssets() disable
            // the billboards for the no-render cases.
            const bool familyEnabled =
                !isTreeLayer(layer->id()) ||
                treeFamilyEnabled(static_cast<treebiome::Family>(
                    treeFamilyOfLayer(layer->id())));
            const bool renderEnabled = layer->enabled() && familyEnabled;
            const bool impostorEnabled = layer->impostorEnabled() && familyEnabled;

            auto hideRealRoot = [&]() {
                hiddenRealLayers.insert(layer->id());
                for (size_t r = 0; r < raymarchTable_.layerRoots.size() &&
                                   r < 32u; ++r) {
                    if (raymarchTable_.layerRoots[r].layerId == layer->id()) {
                        hiddenMask |= 1u << r;
                        break;
                    }
                }
            };

            if (!renderEnabled) {
                // Render off: no real SDF at any distance. With Impostor on the
                // billboard is the full representation; with both off nothing
                // is drawn.
                bool& realVisible = impostorRealVisible_[layer->id()];
                realVisible = false;
                hideRealRoot();
                continue;
            }
            if (!impostorEnabled) {
                // Render on, Impostor off: the real SDF owns every distance.
                impostorRealVisible_[layer->id()] = true;
                continue;
            }

            // Grove bounds: one layer can contain several distant groves, so a
            // single layer-wide sphere is too coarse. The nearest instance is
            // the conservative grove distance; if it is farther than the
            // hand-off radius the whole root is outside the view's real
            // geometry and can be dropped from this frame's root count.
            float groveDistance = std::numeric_limits<float>::infinity();
            for (const LayerImpostorInstance& inst : asset->instances) {
                groveDistance = std::min(groveDistance,
                                         glm::distance(cameraPos, inst.position));
            }
            if (!std::isfinite(groveDistance)) continue;

            // Both gates on: hysteresis state is per layer. Real geometry owns
            // everything within the impostor distance; the billboards own the
            // rest. The reveal threshold sits just OUTSIDE the billboard cull
            // distance (1.10x > 1.0x) so an approaching camera never sees a gap
            // where the billboard is already culled but the SDF is still hidden.
            bool& realVisible = impostorRealVisible_[layer->id()];
            if (handoff <= 0.0f) {
                realVisible = true;
            } else if (!realVisible && groveDistance < handoff * 1.10f) {
                realVisible = true;
                std::cout << "[MyApp] real geometry shown (layer " << layer->id()
                          << " '" << layer->name() << "', grove distance "
                          << groveDistance << " m)\n";
            } else if (realVisible && groveDistance > handoff * 2.00f) {
                realVisible = false;
                std::cout << "[MyApp] real geometry hidden (layer " << layer->id()
                          << " '" << layer->name() << "', grove distance "
                          << groveDistance << " m)\n";
            }
            if (realVisible) continue;
            hideRealRoot();
        }
        // Drop hysteresis state for layers that no longer carry an impostor.
        for (auto it = impostorRealVisible_.begin();
             it != impostorRealVisible_.end();) {
            if (std::find(live.begin(), live.end(), it->first) == live.end())
                it = impostorRealVisible_.erase(it);
            else
                ++it;
        }
    }
    raymarch.setHiddenRootMask(hiddenMask);
    // Scene-forest roots are appended after terrain/water/landmarks. If the
    // whole tail is hidden, shrink the root count so the shader loops do not
    // visit those entries at all. Non-trailing hidden roots stay in the loop
    // and are skipped by hiddenRootMask.
    uint32_t visibleRootCount = std::min<uint32_t>(
        static_cast<uint32_t>(raymarchTable_.layerRoots.size()), 32u);
    while (visibleRootCount > 0 &&
           (hiddenMask & (1u << (visibleRootCount - 1u)))) {
        --visibleRootCount;
    }
    raymarch.setVisibleRootCount(visibleRootCount);

    // The same trailing-tier rule applies to the leaf cards: when the real
    // forest roots are hidden, their card tail is hidden with them. The
    // impostor billboards own the distance. Card ranges follow scene layer
    // order, so only a contiguous hidden tail can be trimmed.
    if (sceneRenderer->foliageRenderer) {
        uint32_t visibleCards =
            sceneRenderer->foliageRenderer->instanceCount();
        for (auto it = foliageLayerRanges_.rbegin();
             it != foliageLayerRanges_.rend(); ++it) {
            if (hiddenRealLayers.count(it->layer) == 0) break;
            visibleCards = it->count > visibleCards
                               ? 0u : visibleCards - it->count;
        }
        sceneRenderer->foliageRenderer->setVisibleInstanceCount(visibleCards);
    }
}

void MyApp::refreshTreeFoliageAssets() {
    if (!world || !sceneRenderer || !sceneRenderer->foliageRenderer) return;

    Scene& scene = world->activeScene();
    uint64_t signature = 1469598103934665603ull;
    auto mix = [&signature](uint64_t value) {
        signature ^= value;
        signature *= 1099511628211ull;
    };
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        Layer* layer = scene.layerAt(i);
        if (!layer) {
            mix(0xffffffffu);
            continue;
        }
        const std::shared_ptr<const LayerFoliage> asset = layer->foliage();
        mix(static_cast<uint64_t>(layer->id()));
        mix(asset ? asset->revision : 0u);
        mix(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(asset.get())));
    }
    // The builder snapshot hash closes the load-time race the dirty flag alone
    // cannot see: the loader stamps its own FoliageSettings copy, and an edit
    // that lands while content is loading leaves every worker vector stale.
    const uint64_t currentSettingsHash = foliage::hashSettings(settings.foliage);
    mix(currentSettingsHash);
    if (signature == foliageAssetSignature_ && !foliageSettingsDirty_) return;
    foliageAssetSignature_ = signature;
    const bool settingsDirty = foliageSettingsDirty_;
    foliageSettingsDirty_ = false;

    foliageLayerRanges_.clear();
    struct PendingLayer {
        Layer::Id id = -1;
        const std::vector<foliage::FoliageInstance>* cards = nullptr;
        const std::vector<Transformation>* trees = nullptr;
    };
    std::vector<PendingLayer> pending;
    pending.reserve(scene.layerCount());
    std::vector<std::shared_ptr<const std::vector<foliage::FoliageInstance>>>
        rebuiltCards;
    rebuiltCards.reserve(scene.layerCount());
    size_t treeLayers = 0;
    size_t reusedLayers = 0;
    size_t rebuiltLayers = 0;
    size_t treeInstances = 0;

    const auto cardBuildStart = std::chrono::steady_clock::now();
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        Layer* layer = scene.layerAt(i);
        if (!layer) continue;
        const std::shared_ptr<const LayerFoliage> asset = layer->foliage();
        if (!asset || !asset->tree || asset->transforms.empty()) continue;
        ++treeLayers;
        // A forest layer carries one shared card set for its model. TestScene
        // layers carry only transforms and get a canonical template here.
        const bool canReuse = !settingsDirty && asset->cards &&
                              !asset->cards->empty() &&
                              asset->settingsHash == currentSettingsHash;
        const std::vector<foliage::FoliageInstance>* cards = nullptr;
        if (canReuse) {
            cards = asset->cards.get();
            ++reusedLayers;
        } else {
            auto built = foliage::FoliageSystem::buildTemplate(
                *asset->tree, asset->family, settings.foliage,
                asset->seedBase, -1, asset->tint);
            cards = built.get();
            rebuiltCards.push_back(std::move(built));
            ++rebuiltLayers;
        }
        pending.push_back({layer->id(), cards, &asset->transforms});
        treeInstances += asset->transforms.size();
    }
    const double cardBuildMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - cardBuildStart).count();

    std::vector<FoliageRenderer::CardLayer> cardLayers;
    cardLayers.reserve(pending.size());
    size_t totalCards = 0;
    for (const PendingLayer& layer : pending) {
        const size_t rendered = layer.cards->size() * layer.trees->size();
        totalCards += rendered;
        foliageLayerRanges_.push_back(
            {layer.id, static_cast<uint32_t>(rendered)});
        cardLayers.push_back(
            {std::span<const foliage::FoliageInstance>(
                 layer.cards->data(), layer.cards->size()),
             std::span<const Transformation>(
                 layer.trees->data(), layer.trees->size())});
    }

    // The previous card/tree buffers may still be referenced by the frame in
    // flight; drain the frame slots before replacing them.
    const auto drainStart = std::chrono::steady_clock::now();
    waitForFrameFences();
    waitForAllPendingCommandBuffers();
    const double drainMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - drainStart).count();
    const auto uploadStart = std::chrono::steady_clock::now();
    if (!sceneRenderer->foliageRenderer->setForest(this, cardLayers)) {
        std::cerr << "[foliage] shared card upload failed" << std::endl;
        return;
    }
    const double uploadMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - uploadStart).count();
    if (totalCards > 0) {
        std::cout << "[foliage] tree cards: " << totalCards
                  << " rendered cards from " << cardLayers.size()
                  << " shared card sets and " << treeInstances
                  << " tree transforms across " << treeLayers
                  << " tree layer(s) (" << reusedLayers << " reused, "
                  << rebuiltLayers << " rebuilt), build " << cardBuildMs
                  << " ms, drain " << drainMs << " ms, upload " << uploadMs
                  << " ms" << std::endl;
    }
}

uint64_t MyApp::sdfVegetationSettingsSignature() const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    auto mixF = [&mix](float v) {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        mix(bits);
    };
    mix(static_cast<uint64_t>(settings.grassMode));
    mix(settings.sdfVegetation.enabled ? 1u : 0u);
    mix(settings.sdfVegetation.sdfLeaves ? 1u : 0u);
    mix(settings.sdfVegetation.maxPatches);
    mixF(settings.sdfVegetation.patchSize);
    mixF(settings.sdfVegetation.heightScale);
    mixF(settings.sdfVegetation.density);
    mixF(settings.sdfVegetation.windResponse);
    mixF(settings.sdfVegetation.flowerProbability);
    mixF(settings.sdfVegetation.smallPlantProbability);
    mixF(settings.sdfVegetation.leafDensity);
    mixF(settings.sdfVegetation.leafWindResponse);
    mix(settings.foliage.enabled ? 1u : 0u);
    return h;
}

uint64_t MyApp::sdfGrassSceneSignature() const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    mix(reinterpret_cast<uintptr_t>(raymarchSamples_.get()));
    mix(raymarchSampleTotal_);
    mix(raymarchTable_.version);
    if (raymarchSamples_) mix(raymarchSamples_->size());
    return h;
}

bool MyApp::sdfGrassSceneReady() const {
    if (settings.grassMode != Settings::GrassMode::Sdf ||
        !settings.sdfVegetation.enabled) {
        return true;
    }
    if (raymarchTable_.version == 0) return false;
    return raymarchSamplesPublished_ && !raymarchSamplesFuture_.valid() &&
           !raymarchPendingSamples_;
}

uint64_t MyApp::sdfPitchSceneSignature(const SceneDocument* document) const {
    if (!document) return 0;
    return document->contentHash();
}

uint64_t MyApp::sdfLeafSceneSignature() const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    if (!world) return h;
    Scene& scene = world->activeScene();
    mix(reinterpret_cast<uintptr_t>(&scene));
    const scene::SceneType* activeType =
        sceneManager_ ? sceneManager_->activeType() : nullptr;
    const SceneDocument* document =
        activeType && activeType->document ? activeType->document.get() : nullptr;
    mix(reinterpret_cast<uintptr_t>(document));
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        const Layer* layer = scene.layerAt(i);
        if (!layer) continue;
        const std::shared_ptr<const LayerFoliage> asset = layer->foliage();
        if (!asset) continue;
        mix(static_cast<uint64_t>(layer->id()));
        mix(asset->revision);
        mix(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(asset.get())));
        mix(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(asset->tree.get())));
        mix(asset->transforms.size());
        mix(static_cast<uint64_t>(asset->family));
        mix(asset->seedBase);
    }
    return h;
}

void MyApp::syncSdfVegetationScene() {
    if (!sceneRenderer || !sceneRenderer->sdfRenderer) return;
    const uint64_t setSig = sdfVegetationSettingsSignature();
    if (setSig != sdfVegSettingsSig_) {
        if (sdfVegSceneUploaded_) {
            sdfGrassSceneBuilt_ = false;
            sdfLeafSceneBuilt_ = false;
            sdfPitchSceneBuilt_ = false;
        }
        sdfVegSettingsSig_ = setSig;
    }
    const scene::SceneType* activeType =
        sceneManager_ ? sceneManager_->activeType() : nullptr;
    const SceneDocument* document =
        activeType && activeType->document ? activeType->document.get()
                                           : nullptr;
    const bool sdfGrassActive =
        settings.grassMode == Settings::GrassMode::Sdf &&
        settings.sdfVegetation.enabled;
    const bool sdfLeafActive =
        settings.sdfVegetation.enabled && settings.sdfVegetation.sdfLeaves;
    const bool sdfPitchActive =
        document != nullptr && settings.sdfVegetation.enabled &&
        SdfPitchGrass::configFromConfiguration(
            document->sceneConfiguration).enabled;

    bool changed = false;
    if (!sdfGrassActive) {
        if (sdfGrassSceneBuilt_ || !sdfGrassScene_.containers().empty() ||
            !sdfGrassScene_.instances().empty()) {
            sdfGrassScene_.clear();
            sdfGrassSceneBuilt_ = false;
            sdfGrassSceneSig_ = 0;
            changed = true;
        }
    } else if (sdfGrassSceneReady()) {
        const uint64_t sig = sdfGrassSceneSignature();
        if (!sdfGrassSceneBuilt_ || sig != sdfGrassSceneSig_) {
            const auto start = std::chrono::steady_clock::now();
            SdfVegetationSettings grassSettings = settings.sdfVegetation;
            int skipGrassMaterial = -1;
            if (sdfPitchActive) {
                // The dedicated pitch turf already supplies the mown blades
                // and painted markings; drop the generic meadow/flower scatter
                // (material 3 = stadium grassPitch) and keep the apron
                // flower-free so no flowers appear on the football field.
                grassSettings.flowerProbability = 0.0f;
                skipGrassMaterial = 3;
            }
            sdfGrassScene_ = sdfGrassSceneReady() && raymarchSamples_
                ? app::SdfVegetationSceneBuilder::buildGrassScene(
                      *raymarchSamples_, grassSettings, skipGrassMaterial)
                : sdf_gpu::SdfScene{};
            sdfGrassSceneSig_ = sig;
            sdfGrassSceneBuilt_ = true;
            sdfVegLastBuildMs_ = std::chrono::duration<float, std::milli>(
                std::chrono::steady_clock::now() - start).count();
            changed = true;
        }
    }

    if (!sdfLeafActive) {
        if (sdfLeafSceneBuilt_ || !sdfLeafScene_.containers().empty() ||
            !sdfLeafScene_.instances().empty()) {
            sdfLeafScene_.clear();
            sdfLeafSceneBuilt_ = false;
            sdfLeafSceneSig_ = 0;
            changed = true;
        }
    } else {
        const uint64_t sig = sdfLeafSceneSignature();
        if (!sdfLeafSceneBuilt_ || sig != sdfLeafSceneSig_) {
            const auto start = std::chrono::steady_clock::now();
            Scene* scene = world ? &world->activeScene() : nullptr;
            sdfLeafScene_ = app::SdfVegetationSceneBuilder::buildLeafScene(
                scene, document, settings.sdfVegetation);
            sdfLeafSceneSig_ = sig;
            sdfLeafSceneBuilt_ = true;
            sdfVegLastBuildMs_ = std::chrono::duration<float, std::milli>(
                std::chrono::steady_clock::now() - start).count();
            changed = true;
        }
    }

    // Football-pitch SDF grass/markings: enabled by the document's
    // sceneConfiguration.pitchGrass block, independent of the biome grass
    // samples table (the stadium scene has no terrain vegetation samples).
    if (!sdfPitchActive) {
        if (sdfPitchSceneBuilt_ || !sdfPitchScene_.containers().empty() ||
            !sdfPitchScene_.instances().empty()) {
            sdfPitchScene_.clear();
            sdfPitchSceneBuilt_ = false;
            sdfPitchSceneSig_ = 0;
            changed = true;
        }
    } else {
        const uint64_t sig = sdfPitchSceneSignature(document);
        if (!sdfPitchSceneBuilt_ || sig != sdfPitchSceneSig_) {
            const auto start = std::chrono::steady_clock::now();
            sdfPitchScene_ =
                app::SdfVegetationSceneBuilder::buildFootballPitchScene(
                    document);
            sdfPitchSceneSig_ = sig;
            sdfPitchSceneBuilt_ = true;
            sdfVegLastBuildMs_ = std::chrono::duration<float, std::milli>(
                std::chrono::steady_clock::now() - start).count();
            changed = true;
        }
    }

    const bool hasGrass = !sdfGrassScene_.containers().empty();
    const bool hasLeaves = !sdfLeafScene_.containers().empty();
    const bool hasPitch = !sdfPitchScene_.containers().empty();
    sdfLeavesActive_ = sdfLeafActive && hasLeaves;
    if (!changed) return;
    sdf_gpu::SdfScene merged;
    if (hasGrass && hasLeaves) {
        merged = sdf_gpu::SdfScene::merge(sdfGrassScene_, sdfLeafScene_);
    } else if (hasGrass) {
        merged = sdfGrassScene_;
    } else if (hasLeaves) {
        merged = sdfLeafScene_;
    }
    if (hasPitch) {
        if (!merged.containers().empty() || !merged.instances().empty()) {
            merged = sdf_gpu::SdfScene::merge(merged, sdfPitchScene_);
        } else {
            merged = sdfPitchScene_;
        }
    }
    const size_t grassInstances = sdfGrassScene_.instances().size();
    const size_t leafInstances = sdfLeafScene_.instances().size();
    const size_t pitchInstances = sdfPitchScene_.instances().size();
    sceneRenderer->sdfRenderer->setVegetationScene(std::move(merged));
    sdfVegSceneUploaded_ = true;
    sdfVegLastInstances_ = grassInstances + leafInstances + pitchInstances;
    std::cout << "[sdf-veg] scene: grassPatches=" << grassInstances
              << " leafClusters=" << leafInstances
              << " pitchPatches=" << pitchInstances
              << " containers=" << sceneRenderer->sdfRenderer->getContainerCount()
              << " build=" << sdfVegLastBuildMs_ << " ms" << std::endl;
}

void MyApp::generateVegetationFromRaymarchTable() {
    if (!sceneRenderer || !sceneRenderer->vegetationRenderer) return;
    VegetationRenderer* veg = sceneRenderer->vegetationRenderer.get();
    if (!veg) return;

    if (raymarchTable_.nodes.empty() || raymarchTable_.layerRoots.empty()) {
        veg->clearAllInstances();
        raymarchSamples_.reset();
        raymarchSamplesPublished_ = false;
        raymarchSampleTotal_ = raymarchGrassPatches_ = raymarchSampledPatches_ = 0;
        return;
    }

    // Replace the previous set (layer edits rebuild the table). The sampling
    // itself ran on the worker; this loop only hands the ready buckets to the
    // vegetation renderer, which queues them for the render thread. Kept for
    // both full and scoped builds: the 74 ms publish was dominated by the
    // table upload, and the per-bucket payloads are immutable shared blocks.
    veg->clearAllInstances();
    const size_t bucketCount = raymarchSamples_ ? raymarchSamples_->size() : 0;
    size_t queued = 0;
    const bool bladed = settings.grassMode == Settings::GrassMode::Bladed;
    if (bladed && raymarchSamples_) {
        for (const VegetationBucket& bucket : *raymarchSamples_) {
            if (!bucket.data || bucket.data->positions.empty()) continue;
            veg->generateForSamples(this, bucket.nid, bucket.data->positions,
                                    bucket.data->normals, bucket.data->brushes);
            ++queued;
        }
    }

    std::cout << "[veg] raymarch placement: samples=" << raymarchSampleTotal_
              << " chunks=" << queued << "/" << bucketCount
              << " grassPatches=" << raymarchGrassPatches_
              << " sampledPatches=" << raymarchSampledPatches_
              << " queued=" << veg->pendingChunkCount()
              << (bladed ? "" : " (SDF grass mode: bladed placement skipped)")
              << std::endl;
}

// Perf report 23 C1: rebuild the five material arrays at a new resolution.
// Called from preRenderPass when Settings::textureArraySize changes, so the
// frame is not yet recorded and the device can be idled for the rebuild.
void MyApp::recreateTextureArrays(uint32_t size) {
    if (textureArrayManager.layerAmount == 0) return;
    if (textureArrayManager.width == size) return;
    const uint32_t layers = textureArrayManager.layerAmount;
    const uint32_t oldSize = textureArrayManager.width;
    std::cout << "[MyApp] texture arrays: " << oldSize << "^2 -> " << size
              << "^2 x " << layers << " layers (perf report 23 C1)\n";

    // Major resource rebuild: the five arrays are sampled by the solid pass
    // (graphics queue), the brush/vegetation passes and the composite, and
    // written by the mixer. This is the AGENTS.md "major resource rebuild"
    // case where a device idle is allowed; it also makes the deferred
    // destroys below provably runnable through processPendingCommandBuffers().
    vkDeviceWaitIdle(getDevice());
    processPendingCommandBuffers();

    // Swap the images underneath the manager (deferred-frees the old ones,
    // creates the new, bumps version, notifies the allocation listeners once
    // with the new views), then re-upload the same triples.
    textureArrayManager.recreate(this, layers, size, size);
    std::vector<TextureTriple> textureTripleViews;
    textureTripleViews.reserve(textureTriples_.size());
    for (const SceneTextureTriple& t : textureTriples_) {
        textureTripleViews.push_back({t.albedo.c_str(), t.normal.c_str(), t.height.c_str(),
                                      t.rough.c_str(), t.ao.c_str()});
    }
    loadedTextureLayers = textureArrayManager.loadTriples(this, textureTripleViews);
    if (loadedTextureLayers != textureTriples_.size()) {
        std::cerr << "[MyApp] texture-array rebuild loaded " << loadedTextureLayers
                  << " of " << textureTriples_.size() << " triples (capacity "
                  << textureArrayManager.layerAmount << " layers)\n";
    }

    // Mixer slots are GPU-evaluated definitions now; the recreated arrays only
    // need the source triples. Refresh the (layer-count independent) mixing
    // tables in case the library was rebuilt.
    materialMixManager.uploadIfDirty(this, materialMixLibrary);

    // Re-flag the editable placeholder layer (allocate() reset the flags).
    // loadTriples() only returns the triple count; the mix-material slots and
    // the paint margin follow it, so account for them explicitly.
    const uint32_t editableLayer = static_cast<uint32_t>(textureTriples_.size() + kSceneMixerCount);
    loadedTextureLayers = std::min(editableLayer, layers);
    if (editableLayer < layers) {
        textureArrayManager.setLayerInitialized(editableLayer, true);
    }
    // The video array has its own size/lifetime and survives the rebuild; only
    // the conversion push constants and descriptor bindings are refreshed.
    if (videoTextureService) videoTextureService->onArraysRecreated();
    // The procedural generator's intermediates and per-layer storage views
    // reference the new array images; rebuild them and regenerate slot 0 now so
    // the Dynamic Materials terrain is valid on the next frame.
    if (proceduralMaterials_) {
        std::string proceduralError;
        bool recreationOk =
            proceduralMaterials_->onTextureArraysRecreated(this,
                                                           &proceduralError);
        bool regenerationOk = false;
        if (recreationOk) {
            regenerationOk =
                proceduralMaterials_->regenerateAssignedNow(this,
                                                            &proceduralError);
        }
        if (!recreationOk || !regenerationOk) {
            // Keep the app explicitly degraded: active procedural brush
            // publication remains gated until a checked regeneration/recreation
            // succeeds; no stale generated-layer state is treated as valid.
            proceduralTextureRecreationFailed_ = true;
            treeMaterialActivationFailed_ = true;
            treeMaterialActivationFailureLogged_ = true;
            std::cerr << "[ProceduralMaterials] texture-array recreation "
                         "regeneration failed: "
                      << (proceduralError.empty() ? "unknown error"
                                                  : proceduralError)
                      << std::endl;
        } else {
            proceduralTextureRecreationFailed_ = false;
            treeMaterialActivationFailed_ = false;
            treeMaterialActivationFailureLogged_ = false;
            // Generator activationReady_ remains false until the normal
            // activation drain verifies all bases after recreation.
        }
    }

    // The old images/samplers/views are deferred; every queue is idle, so this
    // runs the callbacks now and the transient double commitment is one call
    // long. Must come after the mixer rebind so no bound set references a
    // freed sampler.
    processPendingCommandBuffers();

    textureArrayManager.logMemoryUtilization("main");
}

// Implementation: setup vegetation textures
void MyApp::setupVegetationTextures() {
    // Bladed grass: no billboard textures. The impostor capture renders
    // procedural blade tufts directly; the capture arrays feed the far-LOD
    // impostor quads. Kept under the legacy name so setup() needs no change.
    impostorService = std::make_shared<ImpostorService>();
    // Only needed for rewire() after capture completes; the capture pipeline
    // is self-contained (set 0 CaptureUBO only).
    impostorService->setVegetationRenderer(sceneRenderer->vegetationRenderer.get());
    impostorService->init(this);
    impostorWidget = std::make_shared<ImpostorWidget>(impostorService);
    impostorWidget->setVegetationRenderer(sceneRenderer->vegetationRenderer.get());

    // Instanced tree foliage editor. The widget edits the live
    // Settings::foliage block and pushes draw-only values straight into the
    // renderer; builder edits request a card rebuild on the next frame.
    if (sceneRenderer->foliageRenderer) {
        sceneRenderer->foliageRenderer->setSettings(settings.foliage);
        foliageWidget = std::make_shared<FoliageWidget>(
            sceneRenderer->foliageRenderer.get(), &settings.foliage);
        foliageWidget->setOnChanged([this]() {
            foliageSettingsDirty_ = true;
        });
    }
    // Tree impostor preview in the same panel (read-only atlas browser).
    if (impostorWidget && sceneRenderer->treeImpostorRenderer) {
        impostorWidget->setTreeImpostorRenderer(
            sceneRenderer->treeImpostorRenderer.get());
    }

    // Capture the 3 blade variants x 20 views immediately (procedural, no
    // source textures) and wire the arrays into the vegetation renderer.
    if (impostorService) {
        impostorService->setSource(VK_NULL_HANDLE, VK_NULL_HANDLE,
                                   VK_NULL_HANDLE, VK_NULL_HANDLE);
    }
}

using namespace app::brush;

// Per-frame brush preview update: stream the selected entry's SDF
// description into the BrushSdfRenderer's UBO (consumed by the preview
// raymarcher and by the solid shader's PAINT/REMOVE intersection test). No
// octree and no tessellation: moving/scaling the brush is just a UBO rewrite.
void MyApp::applyBenchCameraPath() {
    // Hold the start pose while content is building, then advance from frame
    // zero of the ready period. This keeps two A/B runs aligned even when
    // their load times differ.
    const bool frozen = !sceneContentReady() || sceneContentLoading();
    benchCamera_.update(camera, frozen);
}

void MyApp::applyBrushEventToLayer(const BrushEntry& entry, const glm::vec3& sweepStart, Layer::Id targetLayer) {
    if (!world || !sceneRenderer || useRemote) return;

    // The secondary SDF is GPU-only, but its material block must be current
    // before this application starts a raymarch-table rebuild.
    brushMaterialSync_.sync(entry);

    AddSignedDistanceOperation addOp;
    DeleteSignedDistanceOperation deleteOp;
    PaintSignedDistanceOperation paintOp;
    const SignedDistanceOperation &brushOp = [&]() -> const SignedDistanceOperation & {
        switch (entry.brushMode) {
            case 1:  return deleteOp;
            case 2:  return paintOp;
            default: return addOp;
        }
    }();

    ensureLayerHandlers();
    if (!world->activeScene().validLayer(targetLayer)) {
        std::cerr << "[applyBrushEventToLayer] invalid targetLayer " << static_cast<int>(targetLayer) << std::endl;
        return;
    }
    Layer* targetLayerPtr = world->scene().findLayer(targetLayer);
    Octree* octreePtr = targetLayerPtr ? targetLayerPtr->octree() : nullptr;
    if (!octreePtr) return;
    Octree& octree = *octreePtr;

    Octree::OctreeNodeDataHandler updateHandler, deleteHandler;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        if (targetLayer < 0 || static_cast<size_t>(targetLayer) >= collectors.size()) return;
        updateHandler = collectors[targetLayer]->updateHandler;
        deleteHandler = collectors[targetLayer]->deleteHandler;
    }

    Transformation model(entry.scale, entry.translate, entry.rot);
    SimpleBrush simpleBrush(entry.materialIndex, entry.hsv);
    std::unique_ptr<SvgBrush> svgBrush;
    if (entry.sdfType == 10) {
        if (std::shared_ptr<const SvgShape> shape = loadSvgShapeCached(entry.svgPath, nullptr)) {
            svgBrush = std::make_unique<SvgBrush>(entry.materialIndex, entry.hsv);
        }
    }
    // Texture Mixer brush: the painter resolves the shared mixer index and
    // blends with an existing node composition for predictable consecutive
    // strokes. Fallback keeps the original material/sentinel behaviour.
    std::unique_ptr<TextureMixerBrush> mixerBrush;
    if (entry.textureMixerId >= 0 &&
        static_cast<size_t>(entry.textureMixerId) < materialMixLibrary.textureMixerCount()) {
        const int mixerBrushIndex =
            materialMixLibrary.bindTextureMixer(static_cast<uint32_t>(entry.textureMixerId));
        if (mixerBrushIndex >= 0) {
            mixerBrush = std::make_unique<TextureMixerBrush>(
                materialMixLibrary, static_cast<uint32_t>(entry.textureMixerId),
                mixerBrushIndex, entry.hsv, entry.textureMixerBlend);
        }
    }
    const BrushPainter& brush =
        mixerBrush ? static_cast<const BrushPainter&>(*mixerBrush)
        : svgBrush  ? static_cast<const BrushPainter&>(*svgBrush)
                    : static_cast<const BrushPainter&>(simpleBrush);

    Simplifier simplifier(0.05f);
    // Match the active authored scene's triplanar texel frequency so brush
    // edits keep the same texture scale as the base terrain. Documents without
    // an explicit painterScale keep the historical 0.01 (100 m) cycle.
    float painterScale = 0.01f;
    if (sceneManager_ && sceneManager_->tabCount() > 0) {
        if (const auto& document = sceneManager_->activeTab().document())
            painterScale = document->configFloat("painterScale", 0.01f);
    }
    const glm::vec2 brushUvScale(painterScale);
    // The tetrahedron's sampled field needs a finer octree lattice than the
    // widget default to represent its beveled edges; other primitives keep the
    // user's Min Size unchanged.
    BrushEntry sampled = entry;
    sampled.minSize = brushSdfSampleMinSize(entry.sdfType, entry.scale, entry.minSize);
    auto applyEntry = [&](SignedDistanceFunction& sourceFunc) {
        if (!sampled.useInterpolation) {
            applyBrushWithEffect(sampled, sourceFunc, octree, brushOp, model, brush, simplifier,
                                 updateHandler, deleteHandler, brushUvScale);
            return;
        }

        BrushEntry target = brushEntryFromTarget(sampled.interpolationTarget);
        target.minSize = brushSdfSampleMinSize(target.sdfType, target.scale, target.minSize);
        const Transformation targetModel(target.scale, target.translate, target.rot);
        const glm::vec3 targetSweepStart = target.sweepMode ? target.previousTranslate
                                                            : target.translate;
        bool mixedApplied = false;
        auto applyTarget = [&](SignedDistanceFunction& targetFunc) {
            InterpolatedDistanceFunction mixed(sourceFunc, targetFunc,
                                               sampled.interpolationFactor, model, sampled.minSize);
            applyBrushWithEffect(sampled, mixed, octree, brushOp, model, brush, simplifier,
                                 updateHandler, deleteHandler, brushUvScale);
            mixedApplied = true;
        };
        forEachBrushSDF(target, targetModel, targetSweepStart, target.minSize,
                        "[applyBrushEventToLayer:target]", applyTarget);
        if (!mixedApplied) {
            // Invalid target SDF (e.g. an unreadable SVG): keep the source.
            applyBrushWithEffect(sampled, sourceFunc, octree, brushOp, model, brush, simplifier,
                                 updateHandler, deleteHandler, brushUvScale);
        }
    };
    BoundingSphere compositeBounds;
    if (entry.useComposite && entry.composite.hasRoot()) {
        // Recursive composite: still uses the existing primitive SDF classes
        // (CompositeBrushEvaluator constructs them per primitive) and the same
        // octree apply/effect path. The GPU program is compiled from this same
        // CPU value by brushPreview_.update().
        if (validateCompositeBrush(entry.composite)) {
            CompositeBrushSdf compositeFunc(entry.composite, &loadSvgShapeCached);
            compositeBounds = compositeFunc.bounds();
            applyBrushWithEffect(sampled, compositeFunc, octree, brushOp, model, brush,
                                 simplifier, updateHandler, deleteHandler, brushUvScale);
        } else {
            std::cerr << "[applyBrushEventToLayer] invalid composite brush, skipping"
                      << std::endl;
        }
    } else {
        forEachBrushSDF(sampled, model, sweepStart, sampled.minSize, "[applyBrushEventToLayer]", applyEntry);
    }

    // Record the edit scope for the incremental table/vegetation revision.
    // The octree rewrites corner samples down to `minSize`; the analytic brush
    // bounds are padded by two lattice cells so every node whose stored SDF
    // could have changed is inside the scoped vegetation region. The table
    // slice rebuild itself is bounded by the layer, not this AABB.
    glm::vec3 boundsCenter(entry.translate);
    float boundsRadius = glm::length(entry.scale);
    computeBrushBounds(entry, sweepStart, boundsCenter, boundsRadius);
    if (compositeBounds.radius > 0.0f) {
        boundsCenter = compositeBounds.center;
        boundsRadius = compositeBounds.radius;
    }
    markRaymarchDirtySphere(targetLayer, boundsCenter,
                            boundsRadius + std::max(sampled.minSize, 0.0f) * 2.0f);

    // A brush edit changes stored SDF corners even for chunks whose
    // tessellation batch is not drained this frame (e.g. edits outside the
    // current LoD/visibility window). Mark the raymarch table dirty here, at
    // the single place every paint/undo application funnels through, so the
    // debounced rebuild never depends on mesh-upload timing. The timer is set
    // past the debounce: a paint stroke is interactive, so the very next
    // refreshRaymarchTable() must rebuild instead of waiting 0.4 s.
    raymarchDirty_ = true;
    raymarchDirtyTime_ = 1.0f;
}

void MyApp::undoBrushLayer(Layer::Id layer, bool group) {
    if (useRemote) {
        std::cout << "[BrushUndo] ignored in remote mode (server owns the scene)\n";
        return;
    }
    if (!world || !sceneRenderer || layer < 0 || static_cast<size_t>(layer) >= brushUndo_.size()) return;
    app::LayerBrushHistory& history = brushUndo_.layers()[static_cast<size_t>(layer)];
    if (!history.hasBase || history.events.empty()) {
        std::cout << "[BrushUndo] layer " << layer << " has nothing to undo\n";
        return;
    }
    if (!world->activeScene().validLayer(layer)) return;
    Layer* layerPtr = world->scene().findLayer(layer);
    Octree* tree = layerPtr ? layerPtr->octree() : nullptr;
    if (!tree) return;

    // Phase 5 whole-tree restore safety: a pre-page-out undo snapshot could
    // otherwise resurrect a chunk whose residency ledger says PagedOut. Cancel
    // and shut down residency for this coherent restore (no lazy/mixed ledger
    // survives), and mark the operation so any save/export/page-out waits.
    LocalScene* undoLocal = dynamic_cast<LocalScene*>(&world->scene());
    const bool undoLocalWholeTree =
        undoLocal != nullptr ? (undoLocal->beginWholeTreeOperation(), true)
                             : false;
    struct UndoWholeTreeGuard {
        LocalScene* scene = nullptr;
        ~UndoWholeTreeGuard() {
            if (scene != nullptr) scene->endWholeTreeOperation();
        }
    } undoWholeTreeGuard{undoLocalWholeTree ? undoLocal : nullptr};
    if (undoLocal != nullptr && undoLocal->chunkResidencyEnabled()) {
        unbindChunkResidency();
        undoLocal->shutdownChunkResidency();
    }

    size_t undoCount = 1;
    if (group) {
        // Chain consecutive events whose gap is below 1 s, so an entire rapid
        // stroke is undone (not just the last second of it). A pause of 1 s or
        // more starts a new group.
        double newer = history.events.back().timestamp;
        while (undoCount < history.events.size()) {
            const double older = history.events[history.events.size() - 1 - undoCount].timestamp;
            if (newer - older >= 1.0) break;
            ++undoCount;
            newer = older;
        }
    }

    // Quiesce the background tessellation, drop pending uploads destined for
    // this layer (they reference the pre-undo node pointers), upload the other
    // layers' outstanding work, then free this layer's GPU chunks.
    if (sceneProcessThread.joinable()) sceneProcessThread.join();
    {
        std::deque<PendingMeshData> pending;
        sceneRenderer->drainPendingMeshes(pending, std::numeric_limits<size_t>::max());
        for (auto it = pending.begin(); it != pending.end();) {
            if (it->layer == layer) it = pending.erase(it);
            else ++it;
        }
        if (!pending.empty()) {
            sceneRenderer->processPendingMeshes(this, pending);
        }
    }
    sceneRenderer->removeAllLayerMeshes(layer);

    std::vector<uint8_t> raw(history.baseRawBytes);
    uLongf rawSize = static_cast<uLongf>(raw.size());
    const int rc = uncompress(raw.data(), &rawSize, history.baseSnapshot.data(),
                              static_cast<uLong>(history.baseSnapshot.size()));
    if (rc != Z_OK || rawSize != history.baseRawBytes) {
        std::cerr << "[BrushUndo] failed to decompress the base snapshot for layer " << layer
                  << " (zlib " << rc << ")\n";
        return;
    }
    {
        std::unique_lock<std::shared_mutex> lock(tree->treeMutex);
        tree->reset();
        std::istringstream stream(std::string(reinterpret_cast<const char*>(raw.data()), raw.size()),
                                  std::ios::binary);
        OctreeFile file(tree, "brush-undo-base");
        file.readFromStream(stream);
        if (!tree->root) {
            std::cerr << "[BrushUndo] restored base has no root for layer " << layer << "\n";
            return;
        }
    }

    history.events.resize(history.events.size() - undoCount);

    // Restoring the base rewrites the whole layer, not just the replayed
    // brush bounds: mark the layer's entire slice/bucket set dirty.
    markRaymarchWholeLayerDirty(layer);

    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        if (layer < static_cast<Layer::Id>(collectors.size()) && collectors[layer]) collectors[layer]->clear();
    }

    undoReplaying = true;
    for (const app::BrushHistoryEvent& event : history.events) {
        applyBrushEventToLayer(event.entry, event.sweepStart, layer);
    }
    undoReplaying = false;

    // The restored base changes the stored SDF corners; the raymarch table must
    // be rebuilt even when no events remain to replay (applyBrushEventToLayer
    // would otherwise be the only place that marks it dirty).
    raymarchDirty_ = true;
    raymarchDirtyTime_ = 1.0f;

    dispatchAllEvents();
    // Re-emit synchronously: the restored tree has fresh node pointers, so the
    // old tessellation dedup must be dropped and every chunk re-requested.
    {
        Scene& scene = world->activeScene();
        Layer* l = scene.findLayer(layer);
        if (l) scene.invalidateTessellationCache(*l);
        Octree::OctreeNodeDataHandler updateHandler;
        {
            std::lock_guard<std::mutex> lock(layersSyncMutex_);
            if (layer >= 0 && static_cast<size_t>(layer) < collectors.size() && collectors[layer]) {
                updateHandler = collectors[layer]->updateHandler;
            }
        }
        if (updateHandler && l) {
            scene.reemitLayer(*l, updateHandler);
            dispatchLayerEvents(layer);
        }
    }
    std::cout << "[BrushUndo] layer " << layer << ": undid " << undoCount << " event(s), replayed "
              << history.events.size() << " (base " << history.baseSnapshot.size() / 1048576.0
              << " MiB compressed)\n";
}

void MyApp::pollBrushUndo() {
    // S2: undo replays brush events into the octree; defer while content builds.
    if (sceneContentLoading()) return;
    GLFWwindow* glfwWindow = getWindow();
    if (!glfwWindow) return;
    const bool ctrl = glfwGetKey(glfwWindow, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ||
                      glfwGetKey(glfwWindow, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS;
    const bool shift = glfwGetKey(glfwWindow, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                       glfwGetKey(glfwWindow, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
    const bool z = glfwGetKey(glfwWindow, GLFW_KEY_Z) == GLFW_PRESS;
    const bool combo = ctrl && z;
    if (combo && !undoKeyWasDown) {
        const bool uiCapture = ImGui::GetIO().WantCaptureKeyboard;
        const bool radial = radialMenu && radialMenu->IsVisible();
        if (!uiCapture && !radial) {
            const BrushEntry* entry = brushManager.getSelectedEntry();
            if (entry) undoBrushLayer(entry->targetLayer, shift);
        }
    }
    undoKeyWasDown = combo;
}

void MyApp::recordAnimationEventCommand(const char* type, const std::string& target,
                                        geojson::Value parameters) {
    if (!animationStudio_ || !animationStudio_->recordingEnabled() ||
        animationStudio_->commandRuntime().playing()) return;
    const AnimationClock& clock = animationStudio_->clock();
    AnimationCommand cmd;
    cmd.type = type ? type : "";
    cmd.target = target;
    cmd.parameters = std::move(parameters);
    cmd.timeSeconds = clock.time();
    cmd.frameIndex = clock.frame();
    uint64_t seed = 1469598103934665603ull;
    for (unsigned char c : cmd.type) { seed ^= c; seed *= 1099511628211ull; }
    seed ^= static_cast<uint64_t>(cmd.frameIndex + 1) * 0x9e3779b97f4a7c15ull;
    cmd.randomSeed = seed;
    std::string error;
    if (!animationStudio_->recordExternalAnimationCommand(std::move(cmd), &error) &&
        !error.empty()) {
        std::cerr << "[AnimationCommand] record failed: " << error << std::endl;
    }
}

void MyApp::applyBrushToScene() {
    if (!world || !sceneRenderer) return;
    // S2: never mutate the tree while the content worker owns it.
    if (sceneContentLoading()) return;
    // Brush edits target the LOCAL octrees; in remote mode there is nothing
    // local to edit (the server owns the SDF), so refuse instead of silently
    // building invisible local content.
    if (useRemote) {
        std::cout << "[MyApp::applyBrushToScene] ignored in remote mode (server owns the scene)\n";
        return;
    }

    const BrushEntry* selectedEntry = brushManager.getSelectedEntry();
    if (!selectedEntry) return;
    BrushEntry entry = *selectedEntry;
    if (entry.useInterpolation) {
        // Use the same start placement the preview captured this frame.
        entry.interpolationTarget.previousTranslate = cachedTargetSweepStart_;
    }
    const Layer::Id targetLayer = entry.targetLayer;
    if (!world->activeScene().validLayer(targetLayer)) {
        std::cerr << "[MyApp::applyBrushToScene] invalid targetLayer " << entry.targetLayer << std::endl;
        return;
    }

    const bool recordHistory = !undoReplaying;
    if (recordHistory) {
        Layer* targetLayerPtr = world->scene().findLayer(targetLayer);
        if (Octree* tree = targetLayerPtr ? targetLayerPtr->octree() : nullptr)
            brushUndo_.ensureBase(targetLayer, *tree);
    }

    // Authoritative command path: live brush apply submits Create/Edit (when
    // the brush record changed) plus a complete-snapshot ApplyBrush command to
    // the Animation Lab runtime, whose MyApp host calls the same octree helper.
    if (animationStudio_ && animationStudio_->recordingEnabled() &&
        !animationStudio_->commandRuntime().playing()) {
        std::string commandError;
        if (!animationStudio_->applyLiveBrushCommand(entry, cachedSweepStart,
                                                     brushManager.selectedIndex,
                                                     &commandError)) {
            std::cerr << "[MyApp::applyBrushToScene] command failed: "
                      << commandError << std::endl;
            return;
        }
        if (recordHistory) {
            app::BrushHistoryEvent event;
            event.entry = entry;
            event.sweepStart = cachedSweepStart;
            event.timestamp = glfwGetTime();
            computeBrushBounds(entry, cachedSweepStart, event.boundsCenter, event.boundsRadius);
            brushUndo_.record(targetLayer, event);
        }
    } else {
        if (recordHistory) {
            app::BrushHistoryEvent event;
            event.entry = entry;
            event.sweepStart = cachedSweepStart;
            event.timestamp = glfwGetTime();
            computeBrushBounds(entry, cachedSweepStart, event.boundsCenter, event.boundsRadius);
            brushUndo_.record(targetLayer, event);
        }
        applyBrushEventToLayer(entry, cachedSweepStart, targetLayer);
        dispatchAllEvents();
    }

    if (entry.sweepMode) {
        BrushEntry* mutableEntry = brushManager.getSelectedEntry();
        if (mutableEntry) mutableEntry->previousTranslate = mutableEntry->translate;
    }
    if (entry.useInterpolation && entry.interpolationTarget.sweepMode) {
        BrushEntry* mutableEntry = brushManager.getSelectedEntry();
        if (mutableEntry) {
            mutableEntry->interpolationTarget.previousTranslate =
                mutableEntry->interpolationTarget.translate;
        }
    }
}

// Ensure pending texture generation requests are flushed after a frame is submitted
// so array-layer transitions happen outside of active draw command buffers.

void MyApp::action() {
    // S2: the content worker owns the octree; a re-tessellation must wait.
    if (sceneContentLoading()) {
        std::cout << "[MyApp::action] ignored while content is loading\n";
        return;
    }
    // Remote mode has no local tessellation pass; restart live dispatch.
    if (useRemote) {
        stopRemoteDispatch();
        startRemoteDispatchLoop();
        return;
    }
    // Join any previous background tessellation thread
    if (sceneProcessThread.joinable()) sceneProcessThread.join();

    // The table worker reads the scene; join it before touching the tree/GPU.
    waitForRaymarchBuild();
    // Drain the frame slots instead of idling the whole device: every renderer
    // write is fenced by a frame submission.
    waitForFrameFences();

    // Tessellate chunks in a background thread. Solid and water are handled on
    // separate threads so both layers tessellate truly in parallel (water no
    // longer waits for solid to finish).
    startTessellationThreads("[MyApp::action] Scene chunk tessellation complete\n");
}

void MyApp::resetSceneState(bool clearOctreeContent) {
    unbindChunkResidency();
    brushUndo_.clear();
    // The table/vegetation worker reads the outgoing scene; the new content
    // has no reusable slices or buckets.
    markRaymarchWorldDirty();
    // The manager owns the content thread and joins/finalizes it before this
    // hook runs; only GPU-side streaming counters reset here.
    contentStreaming_.store(false);
    contentChunksExpected_.store(0);
    // The Blender export walks the octree: stop it before resetting the tree.
    blenderExport_.cancelAndJoin();
    // Quiesce live dispatch first: its handlers are the producers that feed
    // the scene server (pushUpsert/pushDelete), so no worker may register a
    // node id while the in-place stream reset below clears the mapping.
    stopRemoteDispatch();
    if (sceneProcessThread.joinable()) sceneProcessThread.join();
    sceneDispatchRunning_.store(false);
    // The scene server holds references into the live scene. An in-place
    // content rebuild (same LocalScene) keeps the transport and the agent
    // connection alive; only the chunk-id stream is reset. A tab switch/new
    // world is a different object and requires a full stop.
    if (sceneServer) {
        LocalScene* activeLocal = world
            ? dynamic_cast<LocalScene*>(&world->activeScene()) : nullptr;
        if (activeLocal && sceneServer->serves(*activeLocal)) {
            sceneServer->resetStream();
        } else {
            sceneServer->stop();
            sceneServer.reset();
        }
    }
    waitForRaymarchBuild();
    waitForFrameFences();
    waitForAllPendingCommandBuffers();
    processPendingCommandBuffers();

    // S2: the previous scene's raymarch table references copied nodes that no
    // longer exist. Clear it now (device idle) so the old isosurface does not
    // linger while the new content builds.
    if (sceneRenderer && sceneRenderer->octreeRaymarchRenderer) {
        raymarchTable_.clear();
        raymarchTableView_.reset();
        raymarchSamples_.reset();
        raymarchSamplesPublished_ = false;
        resetProgressiveGpuValidationDriver();
        sdfGrassScene_.clear();
        sdfLeafScene_.clear();
        sdfPitchScene_.clear();
        sdfGrassSceneBuilt_ = false;
        sdfLeafSceneBuilt_ = false;
        sdfPitchSceneBuilt_ = false;
        sdfPitchSceneSig_ = 0;
        sdfVegSceneUploaded_ = false;
        sdfLeavesActive_ = false;
        if (sceneRenderer->sdfRenderer)
            sceneRenderer->sdfRenderer->clearVegetationScene();
        raymarchSampleTotal_ = raymarchGrassPatches_ = raymarchSampledPatches_ = 0;
        // Hand-off state belongs to the old scene: its Layer::Ids may be
        // reused by the next one.
        impostorRealVisible_.clear();
        for (uint32_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f)
            sceneRenderer->octreeRaymarchRenderer->upload(f, raymarchTable_);
        clearCompressedTable();
        sceneRenderer->octreeRaymarchRenderer->setDynamicSdfSimulation(nullptr);
        sceneRenderer->octreeRaymarchRenderer->setDynamicSdfMasonrySimulation(nullptr);
        for (uint32_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f)
            sceneRenderer->octreeRaymarchRenderer->uploadDynamicSdf(f);
        wallDestructionRenderActive_ = false;
        realBrickSimulationActive_ = false;
    }
    if (sceneRenderer) {
        if (sceneRenderer->treeImpostorRenderer)
            sceneRenderer->treeImpostorRenderer->clearAll(this);
        if (sceneRenderer->foliageRenderer)
            sceneRenderer->foliageRenderer->clearInstances(this);
        foliageAssetSignature_ = 0;
        sceneRenderer->removeAllMeshes();
        world->chunkManager().removeAll();
        if (sceneRenderer->debugCubeRenderer) sceneRenderer->debugCubeRenderer->clearCubes();
        if (sceneRenderer->debugSDFRenderer) sceneRenderer->debugSDFRenderer->clearCubes();
        if (sceneRenderer->vegetationRenderer) {
            sceneRenderer->vegetationRenderer->clearAllInstances();
        }
        if (sceneRenderer->sdfRenderer) {
            sceneRenderer->sdfRenderer->clearLava();
        }
    }

    // The content tree is about to change: its droplet collision table can no
    // longer be valid. Rebuild it in finalizeContentLoad() after the build.
    droplets_.destroy(this);

    // Remote mode has no local octree content; the GPU/collector clearing
    // above is the whole reset (all callers that rebuild octrees are guarded
    // to local mode). Keep the live stream flowing.
    if (useRemote) {
        startRemoteDispatchLoop();
        return;
    }

    if (clearOctreeContent) world->scene().resetAllLayers();

    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        for (auto& c : collectors) c->clear();
    }
}

void MyApp::dispatchLayerEvents(Layer::Id layer) {
    ++layerDispatchInFlight_;
    struct DispatchScopeGuard {
        std::atomic<std::uint32_t>& counter;
        explicit DispatchScopeGuard(std::atomic<std::uint32_t>& c)
            : counter(c) {}
        ~DispatchScopeGuard() { --counter; }
    } dispatchGuard(layerDispatchInFlight_);
    std::shared_ptr<UniqueChangeCollector> collector;
    Octree::OctreeNodeDataHandler onAdd, onDel;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        if (layer < 0 || static_cast<size_t>(layer) >= collectors.size()) return;
        if (static_cast<size_t>(layer) >= layerAddHandlers.size()) return;
        collector = collectors[static_cast<size_t>(layer)];
        onAdd = layerAddHandlers[static_cast<size_t>(layer)];
        onDel = layerRemoveHandlers[static_cast<size_t>(layer)];
    }
    if (!collector) return;
    // Disabled layers drop queued events (no tessellation while hidden).
    // repopulateLayer() re-queues on re-enable.
    if (world) {
        const Layer* l = world->activeScene().findLayer(layer);
        if (!l || !l->enabled()) {
            collector->clear();
            return;
        }
    }
    // The scene server is a second consumer of the same deduped changes, so a
    // client sees every edit the local renderer does.
    Octree::OctreeNodeDataHandler serverAdd, serverDel;
    if (sceneServer && sceneServer->running()) {
        serverAdd = [this, layer](const OctreeNodeData& nd) {
            sceneServer->pushUpsert(nd, static_cast<int>(layer));
        };
        serverDel = [this, layer](const OctreeNodeData& nd) {
            sceneServer->pushDelete(nd, static_cast<int>(layer));
        };
    }
    collector->dispatch(
        [&](const OctreeNodeData& nd) {
            if (onAdd) onAdd(nd);
            if (serverAdd) serverAdd(nd);
        },
        [&](const OctreeNodeData& nd) {
            if (onDel) onDel(nd);
            if (serverDel) serverDel(nd);
        });
}

void MyApp::dispatchAllEvents() {
    // Snapshot the live layer ids; per-layer dispatch re-locks to copy.
    std::vector<Layer::Id> ids;
    if (world) {
        Scene& scene = world->activeScene();
        ids.reserve(scene.layerCount());
        for (size_t i = 0; i < scene.layerCount(); ++i)
            if (const Layer* l = scene.layerAt(i)) ids.push_back(l->id());
    }
    for (Layer::Id id : ids) dispatchLayerEvents(id);
}

void MyApp::ensureLayerHandlers() {
    if (!world || !sceneRenderer) return;
    std::lock_guard<std::mutex> lock(layersSyncMutex_);
    Scene& scene = world->activeScene();
    // Live ids (stable, never reused) and the vector size that covers them.
    std::vector<Layer::Id> ids;
    ids.reserve(scene.layerCount());
    Layer::Id maxId = 1;
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        if (const Layer* l = scene.layerAt(i)) {
            ids.push_back(l->id());
            maxId = std::max(maxId, l->id());
        }
    }
    const size_t n = static_cast<size_t>(maxId) + 1;
    sceneRenderer->ensureLayerStates(n);
    if (ids == knownLayerIds_ && collectors.size() == n &&
        layerAddHandlers.size() == n && layerRemoveHandlers.size() == n)
        return;
    knownLayerIds_ = ids;
    // Per-id dispatch arrays. Holes are removed layers: keep null collector
    // entries so a queued id can be dropped without touching another layer.
    collectors.resize(n);
    for (size_t i = 0; i < n; ++i)
        if (!collectors[i]) collectors[i] = std::make_shared<UniqueChangeCollector>();
    layerAddHandlers.assign(n, {});
    layerRemoveHandlers.assign(n, {});
    // Rebuild the handlers for every live layer: build() captures
    // PublishTarget references to the layer's heap-allocated GPU state, so a
    // removed layer's handlers must not stay reachable.
    Scene* sceneForChanges = &world->activeScene();
    for (Layer::Id id : ids) {
        auto handlers = build(
            sceneRenderer, this, sceneForChanges, id,
            &sceneRenderer->layerGenPool(id),
            {
                sceneRenderer->pendingMeshQueue,
                sceneRenderer->pendingMeshMutex,
                sceneRenderer->layerChunks(id),
                sceneRenderer->layerMutex(id),
                sceneRenderer->layerPendingDeletes(id)
            });
        layerAddHandlers[id] = handlers.first;
        layerRemoveHandlers[id] = handlers.second;
    }
    // Drop queued events for ids that no longer exist.
    for (size_t i = 0; i < n; ++i) {
        if (std::find(ids.begin(), ids.end(), static_cast<Layer::Id>(i)) == ids.end() && collectors[i])
            collectors[i]->clear();
    }
}

void MyApp::syncLayers() {
    // S2: the content worker owns the trees and the file path can replace the
    // layer list. Do not rebuild handlers or re-point widgets until it is done.
    if (sceneContentLoading()) return;
    if (!world) return;
    Scene* active = &world->activeScene();
    {
        static size_t knownLayerCount = 0;
        const size_t layerCount = active->layerCount();
        if (layerCount != knownLayerCount) {
            if (knownLayerCount != 0) brushUndo_.clear();
            knownLayerCount = layerCount;
        }
    }
    if (layersWidget) {
        layersWidget->setScene(active);
        layersWidget->setAllowStructureEdit(
            !useRemote && !contentStreaming_.load(std::memory_order_acquire));
    }
    if (brush3dWidget) brush3dWidget->setScene(active);
    if (octreeExplorerWidget) octreeExplorerWidget->setScene(active);
    ensureLayerHandlers();
}

void MyApp::installGlobalLayers(Scene& scene) {
    if (!globalTrees_) return;
    if (auto* local = dynamic_cast<LocalScene*>(&scene)) {
        local->addGlobalLayers(globalTrees_->layers());
    }
}

namespace {
bool isSceneForestLayerName(const std::string& name) {
    for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            if (name == treebiome::layerName(
                    static_cast<treebiome::Family>(family), generation)) {
                return true;
            }
        }
    }
    return false;
}

bool isDesertPlantLayerName(const std::string& name) {
    return plantbiome::plantLayerIndexForName(name.c_str()) >= 0;
}
} // namespace

void MyApp::removeDesertPlantLayers(LocalScene& scene) {
    for (size_t i = 0; i < scene.layerCount();) {
        Layer* layer = scene.layerAt(i);
        if (layer == nullptr || layer->isGlobal() ||
            !isDesertPlantLayerName(layer->name())) {
            ++i;
            continue;
        }
        if (!scene.removeLayer(*layer)) break;
    }
}

void MyApp::ensureDesertPlantLayers(Scene& scene) {
    auto* local = dynamic_cast<LocalScene*>(&scene);
    if (!local) return;
    if (std::getenv("VULKAN_NO_PLANTS") != nullptr) return;
    if (const char* env = std::getenv("VULKAN_PLANTS_PER_LAYER")) {
        if (std::atoi(env) <= 0) return;
    }
    static_assert(plantbiome::kPlantFamilyCount == kPlantFamilyCount,
                  "plant family count diverged from Scene constants");
    static_assert(plantbiome::kPlantGenerations == kPlantGenerations,
                  "plant generation count diverged from Scene constants");
    for (size_t family = 0; family < plantbiome::kPlantFamilyCount; ++family) {
        for (size_t generation = 0;
             generation < plantbiome::kPlantGenerations; ++generation) {
            const char* name = plantbiome::layerName(
                static_cast<plantbiome::PlantFamily>(family), generation);
            bool present = false;
            for (size_t i = 0; i < local->layerCount(); ++i) {
                const Layer* layer = local->layerAt(i);
                if (layer && layer->name() == name) {
                    present = true;
                    break;
                }
            }
            if (!present) {
                if (local->addLayerWithId(
                        plantLayerId(family, generation), name,
                        LayerRendererType::Solid) == nullptr) {
                    std::cerr << "[MyApp] desert plant layer '" << name
                              << "' could not take id "
                              << plantLayerId(family, generation)
                              << " (already in use)\n";
                }
            }
        }
    }
}

bool MyApp::sceneForestAssetsReady() const {
    if (!world) return true;
    const Scene& scene = world->activeScene();
    const auto* local = dynamic_cast<const LocalScene*>(&scene);
    if (!local) return true;
    // VULKAN_TREE_SYNC_FOREST builds the scene forest inside loadScene() before
    // contentReady; even an all-empty synchronous forest is already settled.
    if (std::getenv("VULKAN_TREE_SYNC_FOREST") != nullptr) return true;
    bool anyForestLayer = false;
    bool allAttached = true;
    for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            const char* name = treebiome::layerName(
                static_cast<treebiome::Family>(family), generation);
            const Layer* layer = nullptr;
            for (size_t i = 0; i < local->layerCount(); ++i) {
                const Layer* candidate = local->layerAt(i);
                if (candidate && candidate->name() == name) {
                    layer = candidate;
                    break;
                }
            }
            if (!layer) continue;
            anyForestLayer = true;
            if (!layer->foliage() && !layer->impostor()) {
                allAttached = false;
                break;
            }
        }
        if (!allAttached) break;
    }
    return MadeiraCinematicProject::sceneForestSettled(
        anyForestLayer, allAttached, local->sceneForestRevision());
}

bool MyApp::sceneTestShapePicker(const scene::SceneTab& tab) const {
    if (const auto& document = tab.document()) return document->testShapePicker;
    const scene::SceneType* type = sceneManager_ ? sceneManager_->typeFor(tab)
                                                 : nullptr;
    return type != nullptr && type->testShapePicker;
}

bool MyApp::sceneMusicReactive(const scene::SceneTab& tab) const {
    if (const auto& document = tab.document()) return document->musicReactive;
    const scene::SceneType* type = sceneManager_ ? sceneManager_->typeFor(tab)
                                                 : nullptr;
    return type != nullptr && type->musicReactive;
}

bool MyApp::saveActiveSceneDocument(const std::string& path) {
    if (!sceneManager_) return false;
    const std::shared_ptr<const SceneDocument>& document =
        sceneManager_->activeTab().document();
    if (!document) {
        std::cerr << "[MyApp] .vkscene save requires a document-backed tab; "
                     "use a .scene filename for an editable binary snapshot\n";
        return false;
    }
    SceneDocument copy = *document;
    if (activeWeather_) {
        copy.weatherProfile = activeWeather_->weatherProfileReference();
        copy.weatherSimulation = activeWeather_->weatherSimulation().config();
    }
    if (sceneManager_->activeTab().typeId() == scene::kOpenWorldType) {
        OpenWorldTerrainSettings terrain =
            sceneManager_->activeTab().openWorldTerrain();
        terrain.sanitize();
        copy.terrainConfiguration = terrain.writeConfiguration();
    }
    std::string error;
    if (!copy.saveToFile(path, &error)) {
        std::cerr << "[MyApp] scene document save failed: " << error << "\n";
        return false;
    }
    std::cout << "[MyApp] saved scene document '" << path << "'\n";
    return true;
}

void MyApp::ensureDocumentLayers(Scene& scene, const SceneDocument& document,
                                  const SceneDocument* previousDocument) {
    auto* local = dynamic_cast<LocalScene*>(&scene);
    if (!local) return;
    auto rendererFor = [](const std::string& name) {
        if (name == "water") return LayerRendererType::Water;
        if (name == "video") return LayerRendererType::Video;
        return LayerRendererType::Solid;
    };
    auto declaredEnabled = [&](const SceneDocumentLayer& declaration) {
        if (!declaration.enabled) return false;
        if (declaration.role == "scene-forest") {
            if (std::getenv("VULKAN_NO_TREES") != nullptr) return false;
            if (const char* env = std::getenv("VULKAN_TREES_PER_FAMILY");
                env != nullptr && std::atol(env) == 0) {
                return false;
            }
            if (document.sceneConfiguration.isObject() &&
                document.configMember("forest") != nullptr) {
                if (const geojson::Value* forest = document.configMember("forest");
                    forest && forest->isObject()) {
                    bool enabled = true;
                    if (documentJsonReadBool(*forest, "enabled", enabled) && !enabled)
                        return false;
                }
            }
        } else if (declaration.role == "plant") {
            if (std::getenv("VULKAN_NO_PLANTS") != nullptr) return false;
            if (const char* env = std::getenv("VULKAN_PLANTS_PER_LAYER");
                env != nullptr && std::atoi(env) <= 0) {
                return false;
            }
            if (const geojson::Value* plants = document.configMember("plants");
                plants && plants->isObject()) {
                bool enabled = true;
                if (documentJsonReadBool(*plants, "enabled", enabled) && !enabled)
                    return false;
                double number = 0.0;
                if (documentJsonReadNumber(*plants, "perLayer", number) &&
                    number <= 0.0) {
                    return false;
                }
            }
        }
        return true;
    };

    // Remove extra layers declared by the outgoing document that the incoming
    // document no longer declares (for example Lisbon landmarks when switching
    // to Open World). Never touch app-global layers or user-added unmanaged
    // layers.
    std::vector<std::string> declaredNames;
    declaredNames.reserve(document.dynamicLayers.size());
    for (const SceneDocumentLayer& declaration : document.dynamicLayers) {
        if (!declaration.global) declaredNames.push_back(declaration.name);
    }
    if (previousDocument) {
        for (const SceneDocumentLayer& oldLayer : previousDocument->dynamicLayers) {
            if (oldLayer.global) continue;
            if (std::find(declaredNames.begin(), declaredNames.end(),
                          oldLayer.name) != declaredNames.end()) {
                continue;
            }
            for (size_t i = 0; i < local->layerCount();) {
                Layer* layer = local->layerAt(i);
                if (!layer || layer->isGlobal() ||
                    layer->name() != oldLayer.name) {
                    ++i;
                    continue;
                }
                if (!local->removeLayer(*layer)) break;
            }
        }
    }

    // Keep the scene forest as the trailing root tail (the raymarch root
    // visibility gate trims trailing hidden roots). If a non-forest layer sits
    // after any forest layer, remove and re-add the declared forest layers so
    // they return to their canonical ids at the end of the list.
    bool forestSeen = false;
    bool forestNeedsReorder = false;
    for (size_t i = 0; i < local->layerCount(); ++i) {
        const Layer* layer = local->layerAt(i);
        if (!layer) continue;
        if (layer->isGlobal()) continue;
        if (isSceneForestLayerName(layer->name())) {
            forestSeen = true;
        } else if (forestSeen) {
            forestNeedsReorder = true;
            break;
        }
    }
    if (forestNeedsReorder) {
        for (const SceneDocumentLayer& declaration : document.dynamicLayers) {
            if (declaration.global) continue;
            if (!isSceneForestLayerName(declaration.name)) continue;
            for (size_t i = 0; i < local->layerCount();) {
                Layer* layer = local->layerAt(i);
                if (!layer || layer->isGlobal() ||
                    layer->name() != declaration.name) {
                    ++i;
                    continue;
                }
                if (!local->removeLayer(*layer)) break;
            }
        }
    }

    for (const SceneDocumentLayer& declaration : document.dynamicLayers) {
        if (declaration.global) continue;
        const bool active = declaredEnabled(declaration);
        Layer* existing = nullptr;
        for (size_t i = 0; i < local->layerCount(); ++i) {
            Layer* layer = local->layerAt(i);
            if (layer && layer->name() == declaration.name) {
                existing = layer;
                break;
            }
        }
        const LayerRendererType renderer = rendererFor(declaration.renderer);
        if (existing) {
            if (existing->renderer() != renderer) existing->setRenderer(renderer);
            const bool targetEnabled = active && declaration.enabled;
            if (existing->enabled() != targetEnabled)
                existing->setEnabled(targetEnabled);
            if (declaration.id >= 0 && existing->id() != declaration.id) {
                std::cerr << "[MyApp] scene layer '" << declaration.name
                          << "' keeps id " << existing->id() << " (document asks "
                          << declaration.id << ")\n";
            }
            continue;
        }
        if (!active) continue;
        Layer* added = nullptr;
        if (declaration.id >= 0) {
            added = local->addLayerWithId(declaration.id, declaration.name,
                                          renderer);
        } else {
            added = local->addLayer(declaration.name, renderer);
        }
        if (!added) {
            std::cerr << "[MyApp] scene layer '" << declaration.name
                      << "' could not take id " << declaration.id
                      << " (already in use)\n";
        } else if (!declaration.enabled) {
            added->setEnabled(false);
        }
    }
}

void MyApp::removeSceneForestLayers(LocalScene& scene) {
    for (size_t i = 0; i < scene.layerCount();) {
        Layer* layer = scene.layerAt(i);
        if (layer == nullptr || layer->isGlobal() ||
            !isSceneForestLayerName(layer->name())) {
            ++i;
            continue;
        }
        // removeLayer retires the object, so the pointer stays valid and the
        // next layer shifts into this index.
        if (!scene.removeLayer(*layer)) break;
    }
}

void MyApp::installGlobalLayersForTab(scene::SceneTab& tab) {
    const scene::SceneType* type = sceneTypes_.find(tab.typeId());
    auto* local = dynamic_cast<LocalScene*>(&tab.world().scene());
    const bool loadedFile = !tab.sourcePath().empty();
    // Legacy binary `.scene` bundle loads get the Empty type and no document.
    // A loaded `.vkscene` keeps its document presentation flags instead.
    const bool legacyBinaryFile = loadedFile && !tab.document() &&
                                  type != nullptr &&
                                  type->id == scene::kEmptyType;
    bool docGlobalForest = type != nullptr ? type->globalForest : true;
    bool docSceneForest = type != nullptr && type->sceneForest;
    bool docHasPlantLayers = false;
    if (const auto& document = tab.document()) {
        docGlobalForest = document->globalForest;
        docSceneForest = document->sceneForest;
        for (const SceneDocumentLayer& layer : document->dynamicLayers) {
            if (!layer.global && (layer.role == "plant" ||
                                  isDesertPlantLayerName(layer.name))) {
                docHasPlantLayers = true;
            }
        }
    }
    // Keep a scene-local forest saved in a legacy binary bundle; a file
    // without one keeps the historical behavior and adopts the shared global
    // forest. A `.vkscene` document's sceneForest flag decides for recipes.
    bool keepSceneForest = docSceneForest || legacyBinaryFile;
    if (keepSceneForest && local) {
        bool hasForest = false;
        for (size_t i = 0; i < local->layerCount(); ++i) {
            const Layer* layer = local->layerAt(i);
            if (layer && !layer->isGlobal() &&
                isSceneForestLayerName(layer->name())) {
                hasForest = true;
                break;
            }
        }
        keepSceneForest = hasForest;
    } else if (!keepSceneForest && local) {
        removeSceneForestLayers(*local);
    }
    // Plant layers are scene-local and only belong to a document that
    // declares them (Desert) or a legacy bundle that carries them.
    const bool keepPlants = docHasPlantLayers || legacyBinaryFile;
    if (!keepPlants && local) removeDesertPlantLayers(*local);
    bool adoptGlobal = type == nullptr || docGlobalForest;
    if (legacyBinaryFile && !keepSceneForest) adoptGlobal = true;
    if (!adoptGlobal) {
        if (local) local->removeGlobalLayers();
        return;
    }
    // Switching/regenerating onto a terrain scene must drop scene-local forest
    // layers first: they use ids 3..11 and would block the shared global layers.
    if (local && keepSceneForest) removeSceneForestLayers(*local);
    installGlobalLayers(tab.world().scene());
    if (globalTrees_) {
        globalTrees_->setVegetationContext(vegetationContext_.get());
        globalTrees_->start(settings);
    }
}

void MyApp::ensureSceneForestLayers(Scene& scene) {
    auto* local = dynamic_cast<LocalScene*>(&scene);
    if (!local) return;
    if (std::getenv("VULKAN_NO_TREES") != nullptr) return;
    if (const char* env = std::getenv("VULKAN_TREES_PER_FAMILY")) {
        if (std::atol(env) == 0) return;
    }
    // Keep the nine forest layers at the end of the layer list: the root
    // visibility gate trims trailing hidden roots from the shader root count.
    bool forestSeen = false;
    bool reorder = false;
    for (size_t i = 0; i < local->layerCount(); ++i) {
        const Layer* layer = local->layerAt(i);
        if (!layer) continue;
        if (isSceneForestLayerName(layer->name())) {
            forestSeen = true;
        } else if (forestSeen) {
            reorder = true;
            break;
        }
    }
    if (reorder) removeSceneForestLayers(*local);
    for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            const char* name = treebiome::layerName(
                static_cast<treebiome::Family>(family), generation);
            bool present = false;
            for (size_t i = 0; i < local->layerCount(); ++i) {
                const Layer* layer = local->layerAt(i);
                if (layer && layer->name() == name) {
                    present = true;
                    break;
                }
            }
            if (!present) {
                local->addLayerWithId(
                    treeLayerId(family, generation), name,
                    LayerRendererType::Solid);
            }
        }
    }
}


void MyApp::tabCreated(scene::SceneTab& tab) {
    // Only terrain scenes adopt the app-global synthetic forest. Madeira is a
    // real-world crop, and the isolated test/music/pattern scenes keep their
    // small raymarch tables (the nine extra roots otherwise dominate captures).
    if (!useRemote) installGlobalLayersForTab(tab);
}

void MyApp::pollGlobalTrees() {
    if (!globalTrees_) return;
    if (!globalTrees_->complete()) return;

    if (globalTreesPublishPending_) {
        globalTreesPublishPending_ = false;
        globalTreesRefreshPending_ = true;
        globalTrees_->publish();
        // Attaching impostors makes the hidden tree layers eligible for the
        // raymarch table (LocalScene keeps disabled layers only when they have
        // an impostor). Force the next table revision.
        markRaymarchWorldDirty();
        raymarchDirty_ = true;
        raymarchDirtyTime_ = 1.0f;
    }

    if (!globalTreesRefreshPending_) return;
    if (sceneContentBusy()) return;
    if (!sceneRenderer || !sceneRenderer->treeImpostorRenderer ||
        !sceneRenderer->foliageRenderer) {
        return; // renderers finish later during boot
    }

    refreshTreeImpostorAssets();
    refreshTreeFoliageAssets();
    globalTreesRefreshPending_ = false;
}

void MyApp::repopulateLayer(Layer::Id layer) {
    if (!world || !sceneRenderer) return;
    // S2: re-emitting walks the octree; wait for the content build to finish.
    if (sceneContentLoading()) return;
    Scene& scene = world->activeScene();
    Layer* layerPtr = scene.findLayer(layer);
    if (!layerPtr || !layerPtr->enabled()) return;
    // Global tree layers are rendered by the raymarch table; their octrees
    // were stamped with no chunk collectors, so there is nothing to re-emit.
    if (layerPtr->isGlobal()) return;
    // Landmark layers (Cristo Rei, Ponte 25 de Abril, Castelo de São Jorge,
    // Aqueduto das Águas Livres, Padrão dos Descobrimentos) use the same
    // near/far raymarch+impostor path and are stamped without chunk collectors.
    if (layerPtr->impostor()) return;
    ensureLayerHandlers();
    // The GPU slots were freed; the octree still holds the data but the
    // tessellation dedup cache considers it up-to-date, so invalidate first
    // (otherwise the re-emit below is skipped as a no-op).
    scene.invalidateTessellationCache(*layerPtr);
    Octree::OctreeNodeDataHandler updateHandler;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        if (layer < 0 || static_cast<size_t>(layer) >= collectors.size() || !collectors[layer])
            return;
        updateHandler = collectors[layer]->updateHandler;
    }
    scene.reemitLayer(*layerPtr, updateHandler);
    // Dispatch on a worker thread (same pattern as startTessellationThreads):
    // the collector replay enqueues tessellation onto the layer's gen pool
    // and returns quickly; the main thread uploads results progressively.
    // Detached: dispatchLayerEvents only holds shared_ptr copies, so a
    // concurrent add/remove cannot free anything under it.
    std::thread([this, layer]() { dispatchLayerEvents(layer); }).detach();
}

void MyApp::applyDebugOverlaySettings() {
    if (!world || !sceneRenderer) return;
    // The controller suppresses the octree walk while the content worker owns
    // the trees.
    debugOverlay_.update(*world, *sceneRenderer, settings, sceneContentLoading());
}

// Builds (once) the GPU droplet simulation + renderer for the active scene.
//
// The collision table is the cropped octree SDF region: the same node layout
// the GPU topology pass consumes (entry 0 = world root, corner samples with
// INFINITY sentinels, children indices), so a droplet collides with the
// identical trilinear SDF the terrain mesh is generated from. Rendering and
// physics are independent: this table is never rebuilt because the render LoD
// or the droplet's render settings change, only when the scene changes.
void MyApp::ensureDroplets() {
    if (!world) return;
    if (!settings.dropletsEnabled) return;
    if (droplets_.ready()) return;
    droplets_.ensure(this, *world, settings);
}

bool MyApp::gpuBusy() const {
    return contentStreaming_.load(std::memory_order_acquire) ||
           sceneDispatchRunning_.load(std::memory_order_acquire);
}

void MyApp::attachTerrainListener(scene::SceneTab* tab) {
    detachTerrainListener();
    if (!tab || useRemote) return;
    SceneContentBuilder* loader = tab->builder();
    IEventHandler* handler = loader ? loader->eventHandler() : nullptr;
    if (!handler) return;

    // The host may have rebuilt its change collectors since the loader was
    // built (tab switch). Rebinding keeps the listener's stamped terrain
    // feeding the live collector instead of a destroyed one.
    std::vector<Octree::OctreeNodeDataHandler> updateHandlers;
    std::vector<Octree::OctreeNodeDataHandler> deleteHandlers;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        updateHandlers.reserve(collectors.size());
        deleteHandlers.reserve(collectors.size());
        for (const auto& collector : collectors) {
            if (!collector) continue;
            updateHandlers.push_back(collector->updateHandler);
            deleteHandlers.push_back(collector->deleteHandler);
        }
    }
    loader->rebindEventHandlers(updateHandlers, deleteHandlers);

    terrainEventHandler_ = handler;
    eventManager.subscribe(handler);
    // The listener should see the current pose even if the camera has not
    // moved since the tab was activated.
    hasPublishedCameraPosition_ = false;
}

void MyApp::detachTerrainListener() {
    if (terrainEventHandler_) {
        eventManager.unsubscribe(terrainEventHandler_);
        terrainEventHandler_ = nullptr;
    }
    hasPublishedCameraPosition_ = false;
}

void MyApp::publishCameraMovedEvent() {
    if (!terrainEventHandler_) return;
    const glm::vec3 position = camera.getPosition();
    if (hasPublishedCameraPosition_) {
        const glm::vec3 delta = position - lastPublishedCameraPosition_;
        if (glm::dot(delta, delta) < 1.0e-6f) return;
    }
    lastPublishedCameraPosition_ = position;
    hasPublishedCameraPosition_ = true;
    eventManager.publish(std::make_shared<CameraMovedEvent>(position));
}

void MyApp::processTerrainListenerWork() {
    if (!world || useRemote || sceneContentLoading()) return;
    if (!terrainEventHandler_) return;
    scene::SceneTab* tab = activeSceneTab();
    SceneContentBuilder* loader = tab ? tab->builder() : nullptr;
    if (!loader || !loader->hasPendingEvents()) return;

    // The layer list is editable. If the opaque layer the loader built into was
    // removed, its octree is retired: never apply live terrain to it.
    Octree* targetOctree = loader->eventLayerOctree();
    Layer* targetLayer = world->activeScene().layerAt(0);
    if (!targetOctree || !targetLayer || targetLayer->octree() != targetOctree) {
        detachTerrainListener();
        return;
    }

    const std::vector<size_t> layers = loader->processPendingEvents();
    for (size_t index : layers) {
        if (Layer* layer = world->activeScene().layerAt(index)) {
            dispatchLayerEvents(layer->id());
        }
    }
    if (!layers.empty()) {
        // The SDF raymarch table walks the octree; rebuild it on the next
        // update so the newly generated surface appears in the same frame
        // slot that is safe to update (postSubmit runs after present). The
        // listener has no useful bounds for the expanded map, so the affected
        // layer is rebuilt as a whole slice (still cheaper than every layer).
        if (world) {
            for (size_t index : layers) {
                if (const Layer* layer = world->activeScene().layerAt(index)) {
                    markRaymarchWholeLayerDirty(layer->id());
                }
            }
        }
        raymarchDirty_ = true;
        raymarchDirtyTime_ = 1.0f;
    }
}

void MyApp::prepareContentLoad(scene::SceneTab& tab) {
    unbindChunkResidency();
    // The loader that owns the outgoing listener is about to be replaced.
    detachTerrainListener();
    if (useRemote) {
        std::cout << "[MyApp] local content load ignored in remote mode\n";
        return;
    }
    world = &tab.world();
    if (sceneRenderer) sceneRenderer->setWorld(world);
    // The loader camera pose was applied before this hook; re-anchor an
    // active deterministic benchmark path to the new scene.
    benchCamera_.rebaseIfActive(camera);

    const scene::SceneType* type = sceneManager_
        ? sceneManager_->typeFor(tab) : nullptr;
    if (labSceneActive_ && (type == nullptr ||
                            type->id != scene::kProceduralTextureLabType)) {
        setLabSceneActive(false);
    }
    materialOverrides_->configurePatterns(sceneMusicReactive(tab));
    selectedTestShape_ = tab.testShape();
    testTextConfig_ = tab.testTextConfig();
    testMaterialBrushes_ = tab.testMaterialBrushes();
    if (testSceneWidget) {
        testSceneWidget->setTextConfig(testTextConfig_);
        testSceneWidget->setMaterialBrushes(testMaterialBrushes_);
    }
    installGlobalLayersForTab(tab);
    // Extra layers are declared by the tab's `.vkscene` document: landmarks
    // first, then the nine-layer scene forest last so its roots trim as a
    // tail. Legacy binary scene bundles have no document and keep any layers
    // stored in the bundle.
    if (const auto& document = tab.document()) {
        ensureDocumentLayers(tab.world().scene(), *document,
                             tab.previousDocument().get());
    }

    // Authored initialEnvironment blocks apply to a fresh scene build (the
    // tab's environment may have been seeded from the previous/empty look at
    // tab creation). Binary bundles load their own environment separately.
    if (const auto& document = tab.document();
        document && document->initialEnvironment.isObject() &&
        !document->initialEnvironment.object.empty()) {
        tab.world().scene().environment().initialized = false;
    }
    // Main-thread reset: joins old workers, waits the GPU, clears meshes and
    // resets the CPU trees. Nothing below this point touches Vulkan.
    resetSceneState();
    ensureLayerHandlers();
    if (layersWidget) layersWidget->setAllowStructureEdit(false);
}

void MyApp::prepareLoadOptions(scene::LoadOptions& options) {
    if (proceduralMaterials_ && proceduralMaterials_->ready()) {
        ++treeMaterialGeneration_;
        proceduralMaterials_->beginActivationGeneration(
            treeMaterialGeneration_);
        treeMaterialActivationFailureLogged_ = false;
        treeMaterialActivationFailed_ = proceduralTextureRecreationFailed_;
    }
    options.videoBrushIndex = videoTestMaterialIndex;
    options.sdfGivenBrushIndex = sdfGivenMaterialIndex;
    options.textureMixerBrushIndex = grassSandMixerBrush_;
    options.patternMaterialBase = patternMaterialBase_;
    options.foliage = settings.foliage;
    options.treeCache = biomeTreeCache_;
    options.plantCache = plantCache_;
    options.memoryBudgetController = &memoryBudgetController_;
    // The tree editor snapshot is the UI source of truth for a Test build
    // (the tab's copy is restored on tab switches, which keeps this in sync).
    options.treeParams = treeParams_;
    options.testText = testTextConfig_;
    options.testMaterialBrushes = testMaterialBrushes_;

    const scene::SceneType* type = sceneManager_ ? sceneManager_->activeType() : nullptr;
    if (type && type->id == scene::kProceduralTextureLabType) {
        options.labViewer = labState_.viewer;
    }
    if (proceduralMaterials_) {
        if (type && type->id == scene::kProceduralTextureLabType)
            proceduralMaterials_->requestThumbnails();
        if (sceneManager_ && sceneManager_->tabCount() > 0 &&
            sceneTestShapePicker(sceneManager_->activeTab()))
            proceduralMaterials_->requestThumbnails();
        if (type && type->id == scene::kDynamicMaterialsType) {
            // Dynamic Materials uses the procedural MSB on the Land Brush: every
            // Material Group variation must be resident in the procedural cache
            // before the first frame samples the terrain.
            proceduralMaterials_->ensureAllGroupMaterials(true);
        }
        if (type && type->document) {
            // Data-driven scenes declare the source bases their program (or
            // referenced model programs) use; warm them before the content
            // build so live procedural shading resolves every role on frame 0.
            for (const SceneProgram& program :
                 sceneDocumentPrograms(type->document.get())) {
                for (int base : program.proceduralMaterialBases()) {
                    std::string warmError;
                    if (!proceduralMaterials_->ensureBase(
                            static_cast<uint32_t>(base), true, &warmError) &&
                        !warmError.empty()) {
                        std::cerr << "[ProceduralMaterials] program base "
                                  << base << " warm failed: " << warmError
                                  << std::endl;
                    }
                }
            }
        }
        // Any explicit procedural Test-scene material pick is warmed before the
        // build thread starts; loaded picks keep their source layer.
        const TestShape shape = options.testShape;
        const int roles = testShapeMaterialRoleCount(shape);
        for (int role = 0; role < roles && role < 2; ++role) {
            const int brush = testMaterialBrushes_[static_cast<size_t>(role)];
            if (isProceduralBrush(brush))
                proceduralMaterials_->ensureBrush(brush, true);
        }
    }
    // Multi-material Test shapes blend two material entries through the shared
    // Grass/Sand Texture Mixer. Per-entry MSB flags let one entry stay loaded
    // while the other is procedural (or both procedural).
    if ((options.testShape == TestShape::GrassSandSphere ||
         options.testShape == TestShape::CompositeBlend) &&
        grassSandMixerBrush_ >= 0) {
        const MaterialMixReference ref =
            materialMixLibrary.resolve(static_cast<uint32_t>(
                brushBaseIndex(grassSandMixerBrush_)));
        if (ref.mode == MaterialMixMode::TextureMix &&
            ref.index < materialMixLibrary.textureMixerCount()) {
            const auto roleBrush = [&](int role, int fallback) {
                const int chosen = testMaterialBrushes_[static_cast<size_t>(role)];
                return chosen != kNoTestMaterialOverride ? chosen : fallback;
            };
            TextureMaterialMixer replacement;
            replacement.name = "Test Scene Material Blend";
            replacement.addMaterial(static_cast<uint32_t>(roleBrush(0, 3)), 0.5f);
            replacement.addMaterial(static_cast<uint32_t>(roleBrush(1, 8)), 0.5f);
            replacement.normalize();
            TextureMaterialMixer& mixer = materialMixLibrary.textureMixer(ref.index);
            mixer.replace(replacement);
            materialMixLibrary.touch();
        }
    }
}

scene::LoadContext MyApp::makeLoadContext(scene::SceneTab& tab) {
    scene::LoadContext context;
    Scene& scene = tab.world().scene();
    const size_t layerCount = scene.layerCount();
    context.updateHandlers.reserve(layerCount);
    context.deleteHandlers.reserve(layerCount);
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        for (size_t i = 0; i < layerCount; ++i) {
            const Layer* layer = scene.layerAt(i);
            const Layer::Id id = layer ? layer->id() : -1;
            if (id >= 0 && static_cast<size_t>(id) < collectors.size() &&
                collectors[static_cast<size_t>(id)]) {
                context.updateHandlers.push_back(
                    collectors[static_cast<size_t>(id)]->updateHandler);
                context.deleteHandlers.push_back(
                    collectors[static_cast<size_t>(id)]->deleteHandler);
            } else {
                // Keep the handler vector positional even for a layer whose
                // collector is temporarily missing (e.g. a removed/readded
                // id); the loader must never index a shorter vector.
                context.updateHandlers.emplace_back(
                    [](const OctreeNodeData&) {});
                context.deleteHandlers.emplace_back(
                    [](const OctreeNodeData&) {});
            }
        }
    }
    context.videoBrushIndex = videoTestMaterialIndex;
    context.sdfGivenBrushIndex = sdfGivenMaterialIndex;
    context.patternMaterialBase = patternMaterialBase_;
    context.settings = &settings;
    return context;
}

void MyApp::prepareTabSwitch(scene::SceneTab& from, scene::SceneTab& to) {
    unbindChunkResidency();
    // Leaving a lab tab restores the pre-lab settings/weather while the
    // outgoing tab's WeatherSystem is still the active binding.
    if (from.typeId() == scene::kProceduralTextureLabType &&
        to.typeId() != scene::kProceduralTextureLabType && labSceneActive_) {
        setLabSceneActive(false);
    }
    // The outgoing tab's loader-owned listener must not observe events while
    // the renderer is being rebound to another scene.
    detachTerrainListener();
    if (useRemote) {
        std::cout << "[MyApp] scene tabs are local-only in remote mode\n";
        return;
    }
    // Persist the outgoing scene's live weather/environment before the GPU is
    // torn down. The WeatherSystem itself is owned by the scene document and
    // keeps its season/preset/time state.
    {
        SceneEnvironment& environment =
            from.world().activeScene().environment();
        if (environment.initialized) {
            // Capture exactly what is visible. Do NOT re-apply the weather
            // target here: that would overwrite manual Lights/Season edits made
            // after the last transition. An in-flight transition is simply
            // frozen and cancelled by rebindTargets() when the scene returns.
            captureLiveEnvironment(environment);
        }
    }
    if (sceneProcessThread.joinable()) sceneProcessThread.join();
    sceneDispatchRunning_.store(false);
    stopRemoteDispatch();
    if (sceneServer) {
        sceneServer->stop();
        sceneServer.reset();
    }
    waitForRaymarchBuild();
    waitForFrameFences();
    waitForAllPendingCommandBuffers();
    processPendingCommandBuffers();

    if (sceneRenderer) {
        {
            // Drop queued uploads from the outgoing tab: entries carry only a
            // Layer::Id and a node copy, so they would otherwise publish into
            // the activated tab's slots.
            std::lock_guard<std::mutex> lock(sceneRenderer->pendingMeshMutex);
            sceneRenderer->pendingMeshQueue.clear();
        }
        if (sceneRenderer->octreeRaymarchRenderer) {
            raymarchTable_.clear();
            raymarchTableView_.reset();
            resetProgressiveGpuValidationDriver();
            raymarchSamples_.reset();
            raymarchSamplesPublished_ = false;
            impostorRealVisible_.clear();
            for (uint32_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f)
                sceneRenderer->octreeRaymarchRenderer->upload(f, raymarchTable_);
            clearCompressedTable();
        }
        sdfGrassScene_.clear();
        sdfLeafScene_.clear();
        sdfPitchScene_.clear();
        sdfGrassSceneBuilt_ = false;
        sdfLeafSceneBuilt_ = false;
        sdfPitchSceneBuilt_ = false;
        sdfPitchSceneSig_ = 0;
        sdfVegSceneUploaded_ = false;
        sdfLeavesActive_ = false;
        if (sceneRenderer->treeImpostorRenderer)
            sceneRenderer->treeImpostorRenderer->clearAll(this);
        if (sceneRenderer->foliageRenderer)
            sceneRenderer->foliageRenderer->clearInstances(this);
        foliageAssetSignature_ = 0;
        sceneRenderer->removeAllMeshes();
        if (sceneRenderer->debugCubeRenderer) sceneRenderer->debugCubeRenderer->clearCubes();
        if (sceneRenderer->debugSDFRenderer) sceneRenderer->debugSDFRenderer->clearCubes();
        if (sceneRenderer->vegetationRenderer) sceneRenderer->vegetationRenderer->clearAllInstances();
        if (sceneRenderer->sdfRenderer) {
            sceneRenderer->sdfRenderer->clearLava();
            sceneRenderer->sdfRenderer->clearVegetationScene();
        }
    }
    from.world().chunkManager().removeAll();
    droplets_.destroy(this);
}

// ── Multi-scene tiled window workspace ────────────────────────────────────
// Each open pane has its own SceneViewRenderer so terrain and sky for every
// visible scene are marched in the same frame. The tab bar stays the switcher:
// minimizing a pane removes it from the tiled layout but keeps its SceneTab.

int MyApp::sceneTabIndex(const scene::SceneTab* tab) const {
    if (!sceneManager_ || !tab) return -1;
    for (size_t i = 0; i < sceneManager_->tabCount(); ++i) {
        if (sceneManager_->tabAt(i) == tab) return static_cast<int>(i);
    }
    return -1;
}

scene::SceneTab* MyApp::activeSceneTab() {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return nullptr;
    return sceneManager_->tabAt(sceneManager_->activeIndex());
}

lighting::LightCollection* MyApp::activeLightCollection() {
    return world ? &world->activeScene().lights() : nullptr;
}

lighting::DirectionalLight* MyApp::activeDirectionalLight() {
    lighting::LightCollection* lights = activeLightCollection();
    return lights ? lights->firstDirectional() : nullptr;
}

TreeLightEmitter MyApp::treeLightEmitterForTab(
    const scene::SceneTab& tab) const {
    if (!sceneManager_) return {};
    const scene::SceneType* type = sceneManager_->typeFor(tab);
    if (!type || !sceneTestShapePicker(tab) || !isTreeShape(tab.testShape())) {
        return {};
    }
    // Same model transform as the Test scene document/TestObjectCatalog: the tree's
    // normalized root sits on the bottom face of the 128-unit test box.
    const glm::vec3 treeRoot(
        0.0f, -TestObjectCatalog::kObjectSize.y * 0.5f, 0.0f);
    const Transformation treeModel(
        TestObjectCatalog::kObjectSize * 0.5f, treeRoot, 0.0f, 0.0f, 0.0f);
    return treeLightEmitter(tab.treeParams(), treeModel);
}

TreeLightEmitter MyApp::activeTreeLightEmitter() const {
    if (!sceneManager_) return {};
    const scene::SceneTab* tab =
        sceneManager_->tabAt(sceneManager_->activeIndex());
    if (!tab) return {};
    return treeLightEmitterForTab(*tab);
}

SceneEnvironment& MyApp::activeEnvironment() {
    return world->activeScene().environment();
}

void MyApp::captureLiveEnvironment(SceneEnvironment& environment) {
    if (!sceneRenderer) return;
    // If the wind renderer is absent, preserve the scene's authored block.
    const weather::WindSettings& wind =
        sceneRenderer->vegetationRenderer
            ? sceneRenderer->vegetationRenderer->getWindSettings()
            : environment.wind;
    copyLiveToSceneEnvironment(
        environment, sceneRenderer->getSkySettings(),
        sceneRenderer->getCloudSettings(),
        sceneRenderer->getAtmosphereSettings(), waterParams, wind);
}

void MyApp::uploadWaterParams() {
    if (!sceneRenderer || !sceneRenderer->waterRenderer) return;
    for (uint32_t i = 0; i < waterParams.size(); ++i) {
        sceneRenderer->waterRenderer->updateGPUParamsForLayer(i, waterParams[i]);
    }
}

void MyApp::restoreLiveEnvironment(const SceneEnvironment& environment) {
    if (!sceneRenderer) return;
    copySceneEnvironmentToLive(
        environment, sceneRenderer->getSkySettings(),
        sceneRenderer->getCloudSettings(),
        sceneRenderer->getAtmosphereSettings(), waterParams,
        sceneRenderer->vegetationRenderer
            ? sceneRenderer->vegetationRenderer->getWindSettings()
            : activeEnvironment().wind);
    uploadWaterParams();
}

weather::WeatherSystem::Targets MyApp::makeWeatherTargets() {
    weather::WeatherSystem::Targets targets;
    targets.lights = activeLightCollection();
    if (sceneRenderer) {
        targets.sky = &sceneRenderer->getSkySettings();
        targets.clouds = &sceneRenderer->getCloudSettings();
        targets.atmosphere = &sceneRenderer->getAtmosphereSettings();
        targets.water = &waterParams;
        if (sceneRenderer->vegetationRenderer) {
            targets.wind = &sceneRenderer->vegetationRenderer->getWindSettings();
        }
    }
    targets.onWaterChanged = [this]() { uploadWaterParams(); };
    return targets;
}

void MyApp::bindSceneLighting() {
    lighting::LightCollection* lights = activeLightCollection();
    lighting::DirectionalLight* sun = activeDirectionalLight();
    activeWeather_ = world ? &activeEnvironment().weather : nullptr;
    if (activeWeather_) {
        // Per-scene weather states always write the live renderer blocks while
        // the scene is active. The first bind initializes that scene's palettes.
        activeWeather_->rebindTargets(makeWeatherTargets());
        if (sceneRenderer && sceneRenderer->skyRenderer) {
            sceneRenderer->skyRenderer->setSnowSettings(
                &activeWeather_->snowSettings());
            sceneRenderer->skyRenderer->setDustSettings(
                &activeWeather_->dustSettings());
            sceneRenderer->skyRenderer->setWeatherEffects(
                &activeWeather_->precipitationSettings(),
                &activeWeather_->lightningRuntime());
        }
    }
    if (radialMenuHandler) radialMenuHandler->setLight(sun);
    if (weatherWidget) weatherWidget->setActiveScene(activeWeather_, lights);
}

void MyApp::refreshPrimaryLightBinding() {
    // Light create/delete can change which directional light is the weather
    // and radial-menu target. Resolution is by collection (weather) / by first
    // directional (menu), so this only refreshes the borrowed menu pointer.
    if (radialMenuHandler) radialMenuHandler->setLight(activeDirectionalLight());
}

bool MyApp::hasEnvironmentEnvOverrides() const {
    static const bool any = [] {
        const char* names[] = {
            "VULKAN_SEASON", "VULKAN_SEASON_SCROLL", "VULKAN_WEATHER",
            "VULKAN_TIME", "VULKAN_SNOW", "VULKAN_SNOW_AMOUNT",
            "VULKAN_SNOW_TEMP", "VULKAN_SNOW_HEIGHT", "VULKAN_SUN",
            "VULKAN_ATMOSPHERE", "VULKAN_ATMOSPHERE_RAYS",
            "VULKAN_ATMOSPHERE_QUALITY", "VULKAN_ATMOSPHERE_MODEL",
            "VULKAN_ABSORPTION", "VULKAN_MULTI_SCATTER",
            "VULKAN_SKY_EXPOSURE", "VULKAN_SUN_ATTENUATION",
            "VULKAN_AMBIENT_SKY", "VULKAN_LOCAL_FOG_DENSITY",
            "VULKAN_LOCAL_FOG_HEIGHT", "VULKAN_LOCAL_FOG_RANGE",
            "VULKAN_FOG_DENSITY",
            "VULKAN_FOG_DISTANCE", "VULKAN_FOG_ALTITUDE", "VULKAN_FOG_FALLOFF",
            "VULKAN_FOG_COLOR", "VULKAN_FOG_NOISE", "VULKAN_SCATTER",
            "VULKAN_SCATTER_STRENGTH", "VULKAN_MIE_G", "VULKAN_CLOUD_SOFTNESS",
            "VULKAN_SKY_WARMTH", "VULKAN_ATMOSPHERE_MODE",
            "VULKAN_ATMOSPHERE_PLANET_RADIUS", "VULKAN_ATMOSPHERE_THICKNESS",
            "VULKAN_ATMOSPHERE_AEROSOL", "VULKAN_ATMOSPHERE_VISIBILITY",
            "VULKAN_ATMOSPHERE_CLOUD_ATTEN",
            "VULKAN_CLOUD_COVERAGE", "VULKAN_CLOUD_SHADOW",
            "VULKAN_CLOUD_TIME", "VULKAN_CLOUD_DRIFT", "VULKAN_SKY_MAP",
            "VULKAN_SKY_MAP_INTENSITY", "VULKAN_SKY_MAP_TILT",
            "VULKAN_SKY_MAP_YAW", "VULKAN_MOON", "VULKAN_MOON_DIAMETER",
            "VULKAN_MOON_DISTANCE", "VULKAN_MOON_BRIGHTNESS",
            "VULKAN_MOON_EARTHSHINE", "VULKAN_MOON_OFF",
            "VULKAN_MOON_PRESET", "VULKAN_MOON_ILLUSION",
            "VULKAN_MOON_ILLUSION_MAX", "VULKAN_MOON_ILLUSION_HORIZON",
            "VULKAN_MOON_ILLUSION_CURVE", "VULKAN_MOON_REFRACTION",
            "VULKAN_MOON_COMPRESSION", "VULKAN_MOON_HALO",
            "VULKAN_MOON_HALO_INTENSITY", "VULKAN_MOON_HALO_RADIUS",
            "VULKAN_MOONLIGHT", "VULKAN_MOONLIGHT_INTENSITY",
            "VULKAN_MOONLIGHT_COLOR", "VULKAN_MOONLIGHT_PHASE",
            "VULKAN_MOONLIGHT_ATMO", "VULKAN_MOONLIGHT_SHADOWS",
            "VULKAN_MOONLIGHT_SHADOW_SOFTNESS", "VULKAN_MOON_ORBIT_PHASE",
            "VULKAN_CLOUDS",
            "VULKAN_CLOUD_MORPHOLOGY", "VULKAN_CLOUD_MORPHOLOGY_LOW",
            "VULKAN_CLOUD_MORPHOLOGY_MID", "VULKAN_CLOUD_MORPHOLOGY_HIGH",
            "VULKAN_CLOUD_MORPH_SCALE", "VULKAN_CLOUD_MORPH_VERTICAL",
            "VULKAN_CLOUD_MORPH_LOBE", "VULKAN_CLOUD_MORPH_COMPLEXITY",
            "VULKAN_CLOUD_MORPH_ANVIL", "VULKAN_CLOUD_MORPH_EROSION",
            "VULKAN_CLOUD_MORPH_VARIATION",
            "VULKAN_CLOUD_DIRECT_LIGHT", "VULKAN_CLOUD_MULTI_SCATTER",
            "VULKAN_CLOUD_INTERNAL_ATTEN", "VULKAN_CLOUD_DENSITY_LIGHT",
            "VULKAN_CLOUD_AMBIENT_SKY", "VULKAN_CLOUD_MOON_LIGHT",
            "VULKAN_CLOUD_LIGHTNING_LIGHT",
            "VULKAN_CLOUD_LOD_PIXELS", "VULKAN_CLOUD_LOD_WIDTH",
            "VULKAN_CLOUD_LOD_CLOSE", "VULKAN_CLOUD_LOD_MEDIUM",
            "VULKAN_CLOUD_LOD_DISTANT", "VULKAN_CLOUD_SHADOW_DETAIL",
            "VULKAN_CLOUD_SHADOW_DEPTH", "VULKAN_CLOUD_SHADOW_FLOOR",
            "VULKAN_WEATHER_SCENARIO", "VULKAN_WEATHER_EVOLUTION",
            "VULKAN_WEATHER_HUMIDITY", "VULKAN_WEATHER_TEMPERATURE",
            "VULKAN_WEATHER_PRESSURE", "VULKAN_WEATHER_STABILITY",
            "VULKAN_WEATHER_UPDRAFT", "VULKAN_WEATHER_CONVECTION",
            "VULKAN_WEATHER_FORMATION", "VULKAN_WEATHER_GROWTH",
            "VULKAN_WEATHER_DISSIPATION",
            "VULKAN_WEATHER_PRECIP_POTENTIAL", "VULKAN_WEATHER_STORM",
            "VULKAN_WEATHER_SHEAR", "VULKAN_WEATHER_EVOLUTION_SPEED",
            "VULKAN_WEATHER_SEED", "VULKAN_WEATHER_EVOLUTION_WARMUP",
            "VULKAN_WEATHER_LAB", "VULKAN_WEATHER_LAB_LOAD",
            "VULKAN_WEATHER_LAB_SAVE",
            "VULKAN_AURORA", "VULKAN_AURORA_INTENSITY", "VULKAN_AURORA_TYPE",
            "VULKAN_DUST",
            "VULKAN_DUST_DENSITY", "VULKAN_DAY_DURATION_MINUTES",
            "VULKAN_SIM_SPEED", "VULKAN_SIM_DATE", "VULKAN_SIM_TIME",
            "VULKAN_SIM_PAUSED", "VULKAN_WEATHER_PROFILE"};
        for (const char* name : names) {
            if (std::getenv(name) != nullptr) return true;
        }
        return false;
    }();
    return any;
}

void MyApp::applyPersistentEnvOverrides() {
    if (!hasEnvironmentEnvOverrides() || !activeWeather_) return;
    // Headless captures request one deterministic look; reassert it after a
    // scene switch/load restored that scene's authored environment.
    activeWeather_->applyEnvOverrides();
    applyAtmosphereEnvOverrides();
    applyCloudEnvOverrides();
    applySkyEnvOverrides();
    applyVolumetricEnvOverrides();
    applySunEnvOverride();
}

MyApp::SceneViewState* MyApp::findSceneView(const scene::SceneTab* tab) {
    for (auto& state : sceneViewStates_) {
        if (state && state->tab == tab) return state.get();
    }
    return nullptr;
}

MyApp::SceneViewState* MyApp::ensureSceneView(const scene::SceneTab* tab) {
    if (!tab) return nullptr;
    if (SceneViewState* existing = findSceneView(tab)) return existing;
    auto state = std::make_unique<SceneViewState>();
    state->tab = tab;
    sceneViewStates_.push_back(std::move(state));
    return sceneViewStates_.back().get();
}

void MyApp::recreateSceneViewTextures(SceneViewState& view) {
    if (!view.renderer || !ImGui::GetCurrentContext()) return;
    std::array<ImTextureID, SceneViewRenderer::FRAMES> textures{};
    for (uint32_t fi = 0; fi < SceneViewRenderer::FRAMES; ++fi) {
        VkImageView image = view.renderer->finalView(fi);
        if (image == VK_NULL_HANDLE) continue;
        textures[fi] = reinterpret_cast<ImTextureID>(ImGui_ImplVulkan_AddTexture(
            view.renderer->sampler(), image,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
    }
    view.textures = textures;
}

void MyApp::destroySceneView(SceneViewState& view) {
    // ImGui texture removal frees descriptor sets that the last scene-view
    // command buffer may still reference; this is the pane teardown exception.
    if (view.renderer) deviceWaitIdle();
    if (ImGui::GetCurrentContext()) {
        for (ImTextureID& tex : view.textures) {
            if (tex != 0) {
                ImGui_ImplVulkan_RemoveTexture(
                    reinterpret_cast<VkDescriptorSet>(tex));
                tex = 0;
            }
        }
    }
    if (view.renderer) {
        view.renderer->cleanup(this);
        view.renderer.reset();
    }
    view.targetW = view.targetH = 0;
    view.tableReady = false;
}

void MyApp::destroyAllSceneViews() {
    for (auto& state : sceneViewStates_) {
        if (state) destroySceneView(*state);
    }
    sceneViewStates_.clear();
    frameSceneViews_.clear();
    sceneWindowLeaves_.clear();
    sceneWindowHandles_.clear();
    sceneWindowLayout_ = scene::SceneWindowLayout{};
}

void MyApp::openSceneWindow(const scene::SceneTab* tab) {
    if (!tab) return;
    sceneWindowLayout_.open(tab);
    ensureSceneView(tab);
    sceneWindowLayout_.focus(tab);
    const int index = sceneTabIndex(tab);
    if (index >= 0 && static_cast<size_t>(index) != sceneManager_->activeIndex())
        sceneManager_->requestSwitch(static_cast<size_t>(index));
}

void MyApp::minimizeSceneWindow(const scene::SceneTab* tab) {
    if (!tab) return;
    sceneWindowLayout_.close(tab);
    for (auto it = sceneViewStates_.begin(); it != sceneViewStates_.end(); ++it) {
        if (*it && (*it)->tab == tab) {
            SceneViewRenderer* renderer = (*it)->renderer.get();
            destroySceneView(**it);
            sceneViewStates_.erase(it);
            if (renderer) {
                frameSceneViews_.erase(
                    std::remove(frameSceneViews_.begin(), frameSceneViews_.end(),
                                renderer),
                    frameSceneViews_.end());
            }
            break;
        }
    }
    if (sceneWindowLayout_.empty()) {
        frameSceneViews_.clear();
        return;
    }
    const scene::SceneTab* focused = sceneWindowLayout_.focused();
    const int index = sceneTabIndex(focused);
    if (index >= 0 && static_cast<size_t>(index) != sceneManager_->activeIndex())
        sceneManager_->requestSwitch(static_cast<size_t>(index));
}

void MyApp::closeAllSceneWindows() {
    const std::vector<const scene::SceneTab*> open = sceneWindowLayout_.tabs();
    for (const scene::SceneTab* tab : open) minimizeSceneWindow(tab);
}

void MyApp::tileAllSceneWindows() {
    if (!sceneManager_) return;
    std::vector<const scene::SceneTab*> tabs;
    tabs.reserve(sceneManager_->tabCount());
    for (size_t i = 0; i < sceneManager_->tabCount(); ++i) {
        if (const scene::SceneTab* tab = sceneManager_->tabAt(i)) tabs.push_back(tab);
    }
    if (tabs.empty()) return;
    sceneWindowLayout_.openAll(tabs);
    for (const scene::SceneTab* tab : tabs) ensureSceneView(tab);
    const scene::SceneTab* focused = activeSceneTab();
    if (focused && sceneWindowLayout_.contains(focused))
        sceneWindowLayout_.focus(focused);
}

void MyApp::pruneSceneWindows() {
    if (!sceneManager_) {
        destroyAllSceneViews();
        return;
    }
    const auto valid = [this](const scene::SceneTab* tab) {
        return sceneTabIndex(tab) >= 0;
    };
    sceneWindowLayout_.prune(valid);
    bool removed = false;
    for (auto it = sceneViewStates_.begin(); it != sceneViewStates_.end();) {
        if (!*it || !valid((*it)->tab)) {
            if (*it) destroySceneView(**it);
            it = sceneViewStates_.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    if (removed) frameSceneViews_.clear();
    if (sceneWindowLayout_.empty()) frameSceneViews_.clear();
}

void MyApp::layoutSceneWindows() {
    sceneWindowLeaves_.clear();
    sceneWindowHandles_.clear();
    if (sceneWindowLayout_.empty()) return;

    const ImGuiIO& io = ImGui::GetIO();
    scene::SceneWindowLayout::Rect area;
    area.x = 0.0f;
    area.y = sceneWorkspaceTop_;
    area.w = io.DisplaySize.x;
    area.h = std::max(0.0f, io.DisplaySize.y - sceneWorkspaceTop_);
    if (area.w < 32.0f || area.h < 32.0f) return;

    sceneWindowLayout_.layout(area, sceneWindowLeaves_, sceneWindowHandles_);

    const float scaleX = static_cast<float>(getWidth()) /
                         std::max(io.DisplaySize.x, 1.0f);
    const float scaleY = static_cast<float>(getHeight()) /
                         std::max(io.DisplaySize.y, 1.0f);
    constexpr float kHeader = 24.0f;
    const double now = glfwGetTime();
    for (auto& [tab, rect] : sceneWindowLeaves_) {
        SceneViewState* view = ensureSceneView(tab);
        if (!view) continue;
        const float contentH = std::max(0.0f, rect.h - kHeader);
        const uint32_t wantW = static_cast<uint32_t>(std::clamp(
            std::lround(rect.w * scaleX), 64L, 4096L));
        const uint32_t wantH = static_cast<uint32_t>(std::clamp(
            std::lround(contentH * scaleY), 64L, 4096L));
        if (wantW != view->desiredW || wantH != view->desiredH) {
            view->desiredW = wantW;
            view->desiredH = wantH;
            view->desiredSince = now;
        }
    }
}

void MyApp::updateSceneViewRenderers() {
    if (!sceneRenderer || !sceneDescriptorLayout) return;

    const uint32_t textureVersion = textureArrayManager.getVersion();
    const uint64_t sidecarGeneration = materialManager.surfaceEffectGeneration();
    if (textureVersion != sceneViewTextureVersion_ ||
        sidecarGeneration != sceneViewSurfaceEffectGeneration_) {
        sceneViewTextureVersion_ = textureVersion;
        sceneViewSurfaceEffectGeneration_ = sidecarGeneration;
        // Freeing/recreating the per-pane sets requires every command buffer
        // that referenced them to be complete. The texture-array or sidecar
        // growth rebuild is the documented major-rebuild exception, so use the
        // device-wide drain here; incremental edits do not take this branch.
        deviceWaitIdle();
        for (auto& state : sceneViewStates_) {
            if (state && state->renderer)
                state->renderer->refreshSceneBindings(this);
        }
    }

    frameSceneViews_.clear();
    const scene::SceneTab* active = activeSceneTab();
    const double now = glfwGetTime();
    for (auto& statePtr : sceneViewStates_) {
        SceneViewState& state = *statePtr;
        if (!state.tab) continue;
        if (!state.renderer) {
            state.renderer = std::make_unique<SceneViewRenderer>();
            state.renderer->init(this, sceneDescriptorLayout.get());
        }
        if (!state.renderer) continue;
        const int writableIndex = sceneTabIndex(state.tab);
        scene::SceneTab* writableTab = writableIndex >= 0
            ? sceneManager_->tabAt(static_cast<size_t>(writableIndex)) : nullptr;

        // ---- CPU node table ------------------------------------------------
        if (writableTab && writableTab->contentReady() && !sceneContentLoading()) {
            if (state.tab == active && raymarchTable_.version != 0 &&
                raymarchTable_.version != state.sourceTableVersion) {
                if (!raymarchTable_.nodes.empty() && !raymarchTable_.layerRoots.empty()) {
                    if (!raymarchTableView_ ||
                        raymarchTableView_->version != raymarchTable_.version) {
                        raymarchTableView_ =
                            std::make_shared<OctreeRaymarchTable>(raymarchTable_);
                        std::cout << "[SceneView] sharing raymarch revision "
                                  << raymarchTable_.version << " across "
                                  << sceneViewStates_.size() << " pane state(s)"
                                  << std::endl;
                    }
                    state.renderer->setTable(raymarchTableView_,
                                              raymarchTable_.version);
                    state.tableReady = true;
                    state.sourceTableVersion = raymarchTable_.version;
                }
            } else if (!state.tableReady) {
                const uint64_t epochBefore = currentSceneContentEpoch();
                OctreeRaymarchTable built;
                if (writableTab->world().activeScene().buildRaymarchTable(
                        built, state.renderer->maxNodes())) {
                    // A synchronous pane build must still publish only for the
                    // content epoch it traversed. If epoch changed (for example
                    // an explicit page-out ran on another thread), leave the
                    // pane table unset so a later update rebuilds it.
                    if (currentSceneContentEpoch() != epochBefore) {
                        state.tableReady = false;
                    } else {
                        if (!built.nodes.empty() && !built.layerRoots.empty()) {
                            built.version = ++sceneViewTableVersion_;
                            auto shared = std::make_shared<OctreeRaymarchTable>(
                                std::move(built));
                            state.renderer->setTable(shared, shared->version);
                        }
                        // Empty/remote scenes are final too: stop retrying the
                        // build every frame. The view composites sky only.
                        state.tableReady = true;
                        state.sourceTableVersion = 0;
                    }
                }
            }
        }

        // ---- Target size (debounced while a splitter is dragged) -----------
        if (state.renderer && state.desiredW >= 16 && state.desiredH >= 16) {
            const bool initial = state.targetW == 0 || state.targetH == 0;
            const bool changed = state.desiredW != state.targetW ||
                                 state.desiredH != state.targetH;
            if (changed && (initial || now - state.desiredSince >= 0.18)) {
                // Remove ImGui descriptors while the old images still exist;
                // resize() waits for the frame fences before destroying them.
                if (ImGui::GetCurrentContext()) {
                    for (ImTextureID& tex : state.textures) {
                        if (tex != 0) {
                            ImGui_ImplVulkan_RemoveTexture(
                                reinterpret_cast<VkDescriptorSet>(tex));
                            tex = 0;
                        }
                    }
                }
                state.renderer->resize(this, state.desiredW, state.desiredH);
                state.targetW = state.renderer->width();
                state.targetH = state.renderer->height();
                recreateSceneViewTextures(state);
            }
        }

        if (state.renderer && state.renderer->ready() && state.tableReady &&
            state.textures[0] != 0)
            frameSceneViews_.push_back(state.renderer.get());
    }
}

void MyApp::prepareSceneViewFrame(uint32_t frameIdx) {
    if (frameSceneViews_.empty()) return;
    const scene::SceneTab* active = activeSceneTab();
    for (auto& statePtr : sceneViewStates_) {
        SceneViewState& state = *statePtr;
        if (!state.renderer || !state.tableReady) continue;
        if (std::find(frameSceneViews_.begin(), frameSceneViews_.end(),
                      state.renderer.get()) == frameSceneViews_.end())
            continue;
        const bool isActive = state.tab == active;
        const Camera& viewCamera = isActive ? camera : state.tab->camera();
        const float aspect = static_cast<float>(state.renderer->width()) /
                             std::max(1u, state.renderer->height());
        glm::mat4 projection = glm::perspective(
            glm::radians(60.0f), aspect, settings.nearPlane, settings.farPlane);
        projection[1][1] *= -1.0f;
        const glm::mat4 viewProj = projection * viewCamera.getViewMatrix();
        // Each pane renders its own scene, so it must upload that scene's
        // lighting, not the active tab's. The base UBO already carries the
        // active scene; overwrite the light block from the pane's collection.
        UniformObject paneUbo = uboStatic;
        const TreeLightEmitter emitter =
            treeLightEmitterForTab(*state.tab);
        fillLightingUniform(
            paneUbo, state.tab->world().activeScene().lights(),
            emitter.enabled ? emitter.position : glm::vec3(0.0f),
            emitter.enabled ? emitter.color * emitter.intensity
                            : glm::vec3(0.0f),
            emitter.enabled ? emitter.range : 0.0f);
        state.renderer->writeFrameUbo(frameIdx, paneUbo, viewProj,
                                      viewCamera.getPosition());
        state.renderer->setStadiumCompactShader(
            state.tab->typeId() == scene::kFootballStadiumType);
        state.renderer->setVehicleCompactFlatShader(
            state.tab->typeId() == scene::kVehicleLabType);
        const bool humanPane =
            state.tab->typeId() == scene::kHumanCharacterType ||
            state.tab->typeId() ==
                HumanAnatomyValidationProject::kSceneTypeId ||
            state.tab->typeId() ==
                HumanLocomotionValidationProject::kSceneTypeId ||
            state.tab->typeId() ==
                HumanEnvironmentInteractionValidationProject::kSceneTypeId ||
            state.tab->typeId() ==
                HumanSocialInteractionValidationProject::kSceneTypeId ||
            state.tab->typeId() ==
                HumanVoiceSpeechValidationProject::kSceneTypeId;
        state.renderer->setCharacterCompactFlatShader(humanPane);
        state.renderer->setProceduralShaderRequired(proceduralShaderTrace_,
                                                    proceduralShaderShade_);
        state.renderer->uploadTable(frameIdx);
    }
}

void MyApp::renderSceneWindowsUi() {
    scenePaneCameraHover_ = false;
    if (sceneWindowLeaves_.empty()) return;
    const uint32_t frameIdx = getCurrentFrame() % SceneViewRenderer::FRAMES;
    constexpr float kHeader = 24.0f;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    for (const auto& [tab, rect] : sceneWindowLeaves_) {
        const int index = sceneTabIndex(tab);
        if (index < 0) continue;
        char windowId[64];
        std::snprintf(windowId, sizeof(windowId), "###sceneWindow%d", index);
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoScrollWithMouse |
            ImGuiWindowFlags_NoBringToFrontOnFocus;
        ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y));
        ImGui::SetNextWindowSize(ImVec2(rect.w, rect.h));
        ImGui::Begin(windowId, nullptr, flags);

        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
            ImGui::IsMouseClicked(0)) {
            sceneWindowLayout_.focus(tab);
            if (static_cast<size_t>(index) != sceneManager_->activeIndex())
                sceneManager_->requestSwitch(static_cast<size_t>(index));
        }

        char headerId[80];
        std::snprintf(headerId, sizeof(headerId), "###sceneWindowHeader%d", index);
        ImGui::BeginChild(headerId, ImVec2(0.0f, kHeader), false,
                          ImGuiWindowFlags_NoScrollbar |
                          ImGuiWindowFlags_NoScrollWithMouse);
        const ImVec2 headerPos = ImGui::GetWindowPos();
        const float headerWidth = ImGui::GetWindowSize().x;
        const float buttonSize = kHeader;
        const float controlsWidth = buttonSize * 3.0f;

        // Keep the title out from under the right-aligned controls.
        ImGui::PushClipRect(headerPos,
                            ImVec2(headerPos.x + headerWidth - controlsWidth,
                                   headerPos.y + kHeader),
                            true);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tab->name().c_str());
        ImGui::PopClipRect();

        // Vector icon controls flush against the header's right edge.
        float nextControlX = headerPos.x + headerWidth - controlsWidth;
        auto controlButton = [&](const char* id, int icon, const char* tooltip) {
            ImGui::SetCursorScreenPos(ImVec2(nextControlX, headerPos.y));
            nextControlX += buttonSize;
            ImGui::InvisibleButton(id, ImVec2(buttonSize, buttonSize));
            const bool clicked = ImGui::IsItemClicked();
            const bool hovered = ImGui::IsItemHovered();
            const bool active = ImGui::IsItemActive();
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            const ImVec2 p0 = ImGui::GetItemRectMin();
            const ImVec2 p1 = ImGui::GetItemRectMax();
            const ImVec4 bg = ImGui::GetStyleColorVec4(
                active ? ImGuiCol_ButtonActive
                       : (hovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button));
            drawList->AddRectFilled(p0, p1, ImGui::GetColorU32(bg), 2.0f);
            const ImU32 fg = ImGui::GetColorU32(ImGuiCol_Text);
            const float cx = (p0.x + p1.x) * 0.5f;
            const float cy = (p0.y + p1.y) * 0.5f;
            const float r = 4.0f;
            const float thickness = 1.5f;
            if (icon == 0) {
                // Minimize: short bottom dash.
                drawList->AddLine(ImVec2(cx - r, cy + 3.0f),
                                  ImVec2(cx + r, cy + 3.0f), fg, thickness);
            } else if (icon == 1) {
                // Maximize: window frame.
                drawList->AddRect(ImVec2(cx - r, cy - r),
                                  ImVec2(cx + r, cy + r), fg, 0.0f, 0,
                                  thickness);
            } else if (icon == 2) {
                // Restore: two overlapping window frames.
                drawList->AddRect(ImVec2(cx - r, cy - r + 2.0f),
                                  ImVec2(cx + r - 2.0f, cy + r), fg, 0.0f, 0,
                                  thickness);
                drawList->AddRect(ImVec2(cx - r + 2.0f, cy - r),
                                  ImVec2(cx + r, cy + r - 2.0f), fg, 0.0f, 0,
                                  thickness);
            } else {
                // Close: diagonal cross.
                drawList->AddLine(ImVec2(cx - r, cy - r),
                                  ImVec2(cx + r, cy + r), fg, thickness);
                drawList->AddLine(ImVec2(cx + r, cy - r),
                                  ImVec2(cx - r, cy + r), fg, thickness);
            }
            if (hovered) ImGui::SetTooltip("%s", tooltip);
            return clicked;
        };

        char minimizeId[48];
        char maximizeId[48];
        char closeId[48];
        std::snprintf(minimizeId, sizeof(minimizeId), "###min%d", index);
        std::snprintf(maximizeId, sizeof(maximizeId), "###max%d", index);
        std::snprintf(closeId, sizeof(closeId), "###close%d", index);
        if (controlButton(minimizeId, 0, "Minimize to the tab switcher")) {
            ImGui::EndChild();
            ImGui::End();
            minimizeSceneWindow(tab);
            ImGui::PopStyleVar(3);
            return;
        }
        const bool maximized = sceneWindowLayout_.isMaximized(tab);
        if (controlButton(maximized ? "###restore" : maximizeId,
                          maximized ? 2 : 1,
                          maximized ? "Restore the tiled layout"
                                    : "Maximize this scene")) {
            sceneWindowLayout_.maximize(maximized ? nullptr : tab);
            if (!maximized && static_cast<size_t>(index) != sceneManager_->activeIndex())
                sceneManager_->requestSwitch(static_cast<size_t>(index));
        }
        if (controlButton(closeId, 3, "Close this scene")) {
            ImGui::EndChild();
            ImGui::End();
            const int closeIndex = sceneTabIndex(tab);
            minimizeSceneWindow(tab);
            if (closeIndex >= 0 && sceneManager_ && sceneManager_->tabCount() > 1)
                sceneManager_->requestClose(static_cast<size_t>(closeIndex));
            ImGui::PopStyleVar(3);
            return;
        }
        ImGui::EndChild();

        SceneViewState* view = findSceneView(tab);
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const ImVec2 imageMin = ImGui::GetCursorScreenPos();
        const ImVec2 imageMax(imageMin.x + avail.x, imageMin.y + avail.y);
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
            mouse.x >= imageMin.x && mouse.x < imageMax.x &&
            mouse.y >= imageMin.y && mouse.y < imageMax.y &&
            !ImGui::IsAnyItemActive()) {
            scenePaneCameraHover_ = true;
        }
        if (view && view->textures[frameIdx] != 0 && avail.x > 0.0f && avail.y > 0.0f) {
            ImGui::Image(view->textures[frameIdx], avail);
        } else {
            ImGui::Dummy(avail);
            if (avail.x > 20.0f && avail.y > 20.0f) {
                ImGui::GetWindowDrawList()->AddText(
                    ImGui::GetCursorScreenPos(), IM_COL32(180, 180, 180, 255),
                    "scene view loading...");
            }
        }

        if (sceneWindowLayout_.focused() == tab) {
            ImGui::GetWindowDrawList()->AddRect(
                ImVec2(rect.x, rect.y),
                ImVec2(rect.x + rect.w, rect.y + rect.h),
                IM_COL32(90, 170, 255, 220), 0.0f, 0, 1.5f);
        }
        ImGui::End();
    }
    ImGui::PopStyleVar(3);

    // Splitter handles: tiny input-only windows, one per divider, so the rest
    // of the pane area keeps receiving scene focuses.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1.0f, 1.0f));
    for (const scene::SceneWindowLayout::SplitHandle& handle : sceneWindowHandles_) {
        char id[48];
        std::snprintf(id, sizeof(id), "###sceneSplit%d", handle.id);
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoFocusOnAppearing;
        ImGui::SetNextWindowPos(ImVec2(handle.rect.x, handle.rect.y));
        ImGui::SetNextWindowSize(ImVec2(handle.rect.w, handle.rect.h));
        ImGui::Begin(id, nullptr, flags);
        ImGui::InvisibleButton("##grab", ImVec2(handle.rect.w, handle.rect.h));
        if (ImGui::IsItemHovered())
            ImGui::SetMouseCursor(handle.vertical ? ImGuiMouseCursor_ResizeEW
                                                  : ImGuiMouseCursor_ResizeNS);
        if (ImGui::IsItemActive() && ImGui::IsMouseDown(0)) {
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            sceneWindowLayout_.dragHandle(handle.id, mouse.x, mouse.y);
        }
        ImGui::End();
    }
    ImGui::PopStyleVar(2);
}

void MyApp::selectTestShape(TestShape shape) {
    const TestShape previous = sceneManager_
        ? sceneManager_->activeTab().testShape() : selectedTestShape_;
    selectedTestShape_ = shape;
    const tree::TreePreset preset = treePresetForShape(shape);
    const bool treeShape = isTreeShape(shape);

    if (treeShape && preset != tree::TreePreset::Generic &&
        preset != tree::TreePreset::Count && shape != previous) {
        // Entering a paper archetype seeds its tuned parameters. The widget
        // then owns those values and can be edited freely.
        treeParams_ = tree::treePresetParameters(preset);
        if (treeWidget) treeWidget->setParams(treeParams_);
    } else if (treeWidget) {
        // The tree editor's local snapshot is the freshest source for a Test
        // build (the tab copy is only written when an edit is applied).
        treeParams_ = treeWidget->params();
    }
    if (testSceneWidget) {
        testSceneWidget->setSelected(shape);
        testSceneWidget->setTextConfig(testTextConfig_);
        testSceneWidget->setMaterialBrushes(testMaterialBrushes_);
    }
    if (sceneManager_)
        sceneManager_->requestTestShape(shape, treeParams_, testTextConfig_,
                                        testMaterialBrushes_);
    if (treeWidget) {
        treeWidget->setPreset(preset);
        treeWidget->setDefaults(treeShape && preset != tree::TreePreset::Count
                                    ? tree::treePresetParameters(preset)
                                    : tree::TreeParameters{});
        if (treeShape && !treeWidget->isVisible()) treeWidget->show();
    }
}

void MyApp::onTestTextConfigChanged(const TestTextConfig& config) {
    testTextConfig_ = config;
    if (testSceneWidget) testSceneWidget->setTextConfig(config);
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return;
    if (!sceneTestShapePicker(sceneManager_->activeTab())) return;
    if (sceneManager_->activeTab().testShape() == TestShape::Text) {
        // Regenerate only when the text glyph is the shape on screen; use the
        // same in-place path as the tree editor so the camera is preserved.
        sceneManager_->requestTestShape(TestShape::Text, treeParams_, config,
                                        testMaterialBrushes_);
    } else {
        // Keep the inputs for the next time Text is selected.
        sceneManager_->setActiveTestTextConfig(config);
    }
}

void MyApp::onTestMaterialBrushesChanged(
    const std::array<int, 2>& brushes) {
    testMaterialBrushes_ = brushes;
    if (testSceneWidget) testSceneWidget->setMaterialBrushes(testMaterialBrushes_);
    if (proceduralMaterials_) {
        for (int brush : testMaterialBrushes_) {
            if (isProceduralBrush(brush))
                proceduralMaterials_->ensureBrush(brush, false);
        }
    }
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return;
    if (!sceneTestShapePicker(sceneManager_->activeTab())) return;
    const TestShape shape = sceneManager_->activeTab().testShape();
    sceneManager_->requestTestShape(shape, treeParams_, testTextConfig_,
                                    testMaterialBrushes_);
}

bool MyApp::activeSceneIsLab() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    return type != nullptr && type->id == scene::kProceduralTextureLabType;
}

bool MyApp::activeSceneIsOpenWorld() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    return type != nullptr && type->id == scene::kOpenWorldType;
}

bool MyApp::activeSceneIsBrickText() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    return type != nullptr && type->id == scene::kBrickTextCinematicType;
}

bool MyApp::activeSceneIsMatrixSphere() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    return type != nullptr && type->id == scene::kMatrixSphereType;
}

bool MyApp::activeSceneIsEarthGlobal() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    return type != nullptr && type->id == scene::kEarthGlobalType;
}

const EarthGlobalScene* MyApp::activeEarthGlobalScene() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return nullptr;
    SceneContentBuilder* builder = sceneManager_->activeTab().builder();
    return builder ? builder->earthGlobalScene() : nullptr;
}

bool MyApp::activeSceneIsHumanCharacter() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    return type != nullptr &&
           (type->id == scene::kHumanCharacterType ||
            type->id == HumanAnatomyValidationProject::kSceneTypeId ||
            type->id == HumanLocomotionValidationProject::kSceneTypeId ||
            type->id == HumanEnvironmentInteractionValidationProject::kSceneTypeId ||
            type->id == HumanSocialInteractionValidationProject::kSceneTypeId ||
            type->id == HumanVoiceSpeechValidationProject::kSceneTypeId);
}

bool MyApp::activeSceneIsClothesLab() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    return type != nullptr &&
           (type->id == "clothes-lab" || type->id == "clothes-lab-showcase");
}

bool MyApp::activeSceneIsClothesLabShowcase() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    return type != nullptr && type->id == "clothes-lab-showcase";
}

bool MyApp::activeSceneHasHumanCharacter() const {
    if (activeSceneIsHumanCharacter()) return true;
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    return type != nullptr && type->document &&
           type->document->configObject("character") != nullptr;
}


namespace {

enum ValidationSweepField : uint64_t {
    kSweepMelanin = uint64_t{1} << 0,
    kSweepRoughness = uint64_t{1} << 1,
    kSweepPore = uint64_t{1} << 2,
    kSweepSss = uint64_t{1} << 3,
    kSweepOiliness = uint64_t{1} << 4,
    kSweepWrinkle = uint64_t{1} << 5,
    kSweepUpperLash = uint64_t{1} << 6,
    kSweepLowerLash = uint64_t{1} << 7,
    kSweepBlinkLeft = uint64_t{1} << 8,
    kSweepBlinkRight = uint64_t{1} << 9,
    kSweepSquint = uint64_t{1} << 10,
    kSweepToeCurl = uint64_t{1} << 11,
    kSweepPoreFrequency = uint64_t{1} << 12,
    kSweepPoreIntensity = uint64_t{1} << 13,
    kSweepMicroNormal = uint64_t{1} << 14,
    kSweepFineDetail = uint64_t{1} << 15,
    kSweepMacroColour = uint64_t{1} << 16,
    kSweepFollicle = uint64_t{1} << 17,
    kSweepFreckle = uint64_t{1} << 18,
    kSweepGaze = uint64_t{1} << 19,
    kSweepFrontalis = uint64_t{1} << 20,
    kSweepEyelidFold = uint64_t{1} << 21,
    kSweepEyelidMargin = uint64_t{1} << 22,
    kSweepTearline = uint64_t{1} << 23,
    kSweepExpression = uint64_t{1} << 24,
    kSweepFacialAction = uint64_t{1} << 25,
    kSweepFaceAsymmetry = uint64_t{1} << 26,
    kSweepPigmentModel = uint64_t{1} << 27,
    kSweepEumelanin = uint64_t{1} << 28,
    kSweepPheomelanin = uint64_t{1} << 29,
    kSweepOxyHaemoglobin = uint64_t{1} << 30,
    kSweepDeoxyHaemoglobin = uint64_t{1} << 31,
    kSweepCarotenoid = uint64_t{1} << 32
};

struct ValidationSweepFrame {
    std::string name;
    std::string viewKey;
    uint64_t flags = 0u;
    float melanin = 0.0f;
    float roughness = 0.0f;
    float pore = 0.0f;
    float sss = 0.0f;
    float oiliness = 0.0f;
    float wrinkle = 0.0f;
    float poreFrequency = 0.0f;
    float poreIntensity = 0.0f;
    float microNormal = 0.0f;
    float fineDetail = 0.0f;
    float macroColour = 0.0f;
    float follicle = 0.0f;
    float freckle = 0.0f;
    bool usePigmentModel = true;
    float eumelanin = 0.0f;
    float pheomelanin = 0.0f;
    float oxyHaemoglobin = 0.0f;
    float deoxyHaemoglobin = 0.0f;
    float carotenoid = 0.0f;
    float upperLash = 0.0f;
    float lowerLash = 0.0f;
    float blinkLeft = 0.0f;
    float blinkRight = 0.0f;
    float squint = 0.0f;
    float frontalis = 0.0f;
    float gazeYaw = 0.0f;
    float gazePitch = 0.0f;
    float eyelidFold = 0.5f;
    float eyelidMargin = 0.5f;
    float tearline = 0.5f;
    float toeCurl = 0.0f;
    std::string expression;
    std::array<float, kFacialActionCount> actionWeights{};
    float faceAsymmetry = 0.0f;
    bool hasHair = false;
    HairBiologyProfile hair;
    bool hasHairFaceOverride = false;
    float hairBrowThickness = 0.5f;
    float hairBrowProminence = 0.5f;
    float hairUpperLash = 0.44f;
    float hairLowerLash = 0.22f;
    float hairEyelashLength = 0.5f;
    float hairEyelashThickness = 0.5f;
    const char* mode = nullptr;
    const char* pose = nullptr;
    const char* gait = nullptr;
    float gaitTime = 0.0f;
    bool hasKeyDir = false;
    glm::vec3 keyDir{0.0f};
};

const std::vector<ValidationSweepFrame>& humanAnatomySweepFrames() {
    static const std::vector<ValidationSweepFrame> frames = []() {
        std::vector<ValidationSweepFrame> f;
        auto add = [&](ValidationSweepFrame frame) {
            f.push_back(std::move(frame));
        };
        auto addSkin = [&](const char* name, uint32_t flags, float melanin,
                           float roughness, float pore, float sss,
                           float oiliness, float wrinkle) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = "closeup-skin-cheek";
            frame.flags = flags;
            frame.melanin = melanin;
            frame.roughness = roughness;
            frame.pore = pore;
            frame.sss = sss;
            frame.oiliness = oiliness;
            frame.wrinkle = wrinkle;
            add(frame);
        };
        addSkin("melanin_low", kSweepMelanin, 0.05f, 0, 0, 0, 0, 0);
        addSkin("melanin_high", kSweepMelanin, 0.95f, 0, 0, 0, 0, 0);
        addSkin("roughness_low", kSweepRoughness, 0, 0.05f, 0, 0, 0, 0);
        addSkin("roughness_high", kSweepRoughness, 0, 0.95f, 0, 0, 0, 0);
        addSkin("pore_low", kSweepPore, 0, 0, 0.05f, 0, 0, 0);
        addSkin("pore_high", kSweepPore, 0, 0, 0.95f, 0, 0, 0);
        addSkin("sss_low", kSweepSss, 0, 0, 0, 0.0f, 0, 0);
        addSkin("sss_high", kSweepSss, 0, 0, 0, 1.0f, 0, 0);
        addSkin("oiliness_low", kSweepOiliness, 0, 0, 0, 0, 0.0f, 0);
        addSkin("oiliness_high", kSweepOiliness, 0, 0, 0, 0, 1.0f, 0);
        addSkin("wrinkle_low", kSweepWrinkle, 0, 0, 0, 0, 0, 0.0f);
        addSkin("wrinkle_high", kSweepWrinkle, 0, 0, 0, 0, 0, 1.0f);
        addSkin("pore_low_nose", kSweepPore, 0, 0, 0.05f, 0, 0, 0);
        f.back().viewKey = "closeup-skin-nose";
        addSkin("pore_high_nose", kSweepPore, 0, 0, 0.95f, 0, 0, 0);
        f.back().viewKey = "closeup-skin-nose";
        for (const char* name : {"blink_00", "blink_35", "blink_65", "blink_100"}) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = "closeup-blink";
            frame.flags = kSweepBlinkLeft | kSweepBlinkRight;
            frame.blinkLeft = std::string(name) == "blink_00" ? 0.0f :
                              std::string(name) == "blink_35" ? 0.35f :
                              std::string(name) == "blink_65" ? 0.65f : 1.0f;
            frame.blinkRight = frame.blinkLeft;
            add(frame);
        }
        auto addLash = [&](const char* name, float upper, float lower) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = "closeup-eyelash";
            frame.flags = kSweepUpperLash | kSweepLowerLash;
            frame.upperLash = upper;
            frame.lowerLash = lower;
            add(frame);
        };
        addLash("lash_sparse", 0.12f, 0.04f);
        addLash("lash_dense", 0.95f, 0.75f);
        auto addToe = [&](const char* name, float curl) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = "closeup-nails-toes-left";
            frame.flags = kSweepToeCurl;
            frame.toeCurl = curl;
            add(frame);
        };
        addToe("toe_curl_0", 0.0f);
        addToe("toe_curl_60", 0.6f);
        {
            ValidationSweepFrame frame;
            frame.name = "skin_normals";
            frame.viewKey = "closeup-skin-cheek";
            frame.mode = "sdf-normals";
            add(frame);
        }
        for (const char* mode : {"skeleton", "muscles", "superficial-muscles",
                                 "tendons", "fascia", "fat", "skin", "facial",
                                 "hand", "foot"}) {
            ValidationSweepFrame frame;
            frame.viewKey = "front";
            frame.mode = mode;
            add(frame);
        }
        {
            const char* names[] = {"mode_skeleton", "mode_muscles",
                "mode_superficial-muscles", "mode_tendons", "mode_fascia",
                "mode_fat", "mode_skin", "mode_facial", "mode_hand",
                "mode_foot"};
            for (size_t i = 0; i < 10; ++i)
                f[f.size() - 10 + i].name = names[i];
        }
        auto addMuscleMode = [&](const char* name, const char* view,
                                 const char* mode) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = view;
            frame.mode = mode;
            add(frame);
        };
        addMuscleMode("mode_muscles_shoulder", "closeup-muscle-shoulder",
                      "muscles");
        addMuscleMode("mode_superficial_shoulder", "closeup-muscle-shoulder",
                      "superficial-muscles");
        addMuscleMode("mode_muscles_thigh", "closeup-muscle-thigh", "muscles");
        addMuscleMode("mode_superficial_thigh", "closeup-muscle-thigh",
                      "superficial-muscles");
        auto addPose = [&](const char* name, const char* view,
                           const char* pose) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = view;
            frame.pose = pose;
            add(frame);
        };
        addPose("pose_arms-raised_front", "front", "arms-raised");
        addPose("pose_elbow-flexion_front", "front", "elbow-flexion");
        addPose("pose_closed-fist_front", "front", "closed-fist");
        addPose("pose_open-hand_front", "front", "open-hand");
        addPose("pose_closed-fist_hand", "closeup-hand-left", "closed-fist");
        addPose("pose_smile_face", "closeup-face", "smile");
        addPose("pose_surprise_face", "closeup-face", "surprise");
        addPose("pose_sadness_face", "closeup-face", "sadness");
        auto addKeyDir = [&](const char* name, const char* view,
                             glm::vec3 dir) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = view;
            frame.hasKeyDir = true;
            frame.keyDir = dir;
            add(frame);
        };
        addKeyDir("keydir_left", "closeup-face", {0.85f, -0.35f, -0.35f});
        addKeyDir("keydir_right", "closeup-face", {-0.85f, -0.35f, -0.35f});
        addKeyDir("keydir_top", "closeup-face", {0.0f, -0.95f, -0.2f});
        addKeyDir("keydir_cheek_side", "closeup-skin-cheek",
                  {0.9f, -0.25f, -0.2f});
        auto addDetail = [&](const char* name, uint32_t flag, float value) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = "closeup-skin-cheek";
            frame.flags = flag;
            if (flag == kSweepPoreFrequency) frame.poreFrequency = value;
            else if (flag == kSweepPoreIntensity) frame.poreIntensity = value;
            else if (flag == kSweepMicroNormal) frame.microNormal = value;
            else if (flag == kSweepFineDetail) frame.fineDetail = value;
            else if (flag == kSweepMacroColour) frame.macroColour = value;
            else if (flag == kSweepFollicle) frame.follicle = value;
            else if (flag == kSweepFreckle) frame.freckle = value;
            add(frame);
        };
        addDetail("pore_frequency_low", kSweepPoreFrequency, 0.05f);
        addDetail("pore_frequency_high", kSweepPoreFrequency, 0.95f);
        addDetail("pore_intensity_low", kSweepPoreIntensity, 0.05f);
        addDetail("pore_intensity_high", kSweepPoreIntensity, 0.95f);
        addDetail("micro_normal_low", kSweepMicroNormal, 0.05f);
        addDetail("micro_normal_high", kSweepMicroNormal, 0.95f);
        addDetail("fine_detail_low", kSweepFineDetail, 0.05f);
        addDetail("fine_detail_high", kSweepFineDetail, 0.95f);
        addDetail("macro_colour_low", kSweepMacroColour, 0.05f);
        addDetail("macro_colour_high", kSweepMacroColour, 0.95f);
        addDetail("follicle_low", kSweepFollicle, 0.05f);
        addDetail("follicle_high", kSweepFollicle, 0.95f);
        addDetail("freckle_low", kSweepFreckle, 0.05f);
        addDetail("freckle_high", kSweepFreckle, 0.95f);
        const struct {
            const char* name;
            const char* viewKey;
            const char* mode;
        } inspectionFrames[] = {
            {"skin_albedo", "closeup-skin-cheek", "skin-albedo"},
            {"skin_pores", "closeup-skin-cheek", "skin-pores"},
            {"skin_normals_material", "closeup-skin-cheek", "skin-normals"},
            {"skin_roughness", "closeup-skin-cheek", "skin-roughness"},
            {"skin_pigmentation", "closeup-skin-cheek", "skin-pigmentation"},
            {"skin_sss", "closeup-skin-cheek", "skin-sss"},
            {"skin_regions", "front", "skin-regions"},
        };
        for (const auto& entry : inspectionFrames) {
            ValidationSweepFrame frame;
            frame.name = entry.name;
            frame.viewKey = entry.viewKey;
            frame.mode = entry.mode;
            add(frame);
        }
        addKeyDir("keydir_grazing_cheek", "closeup-skin-cheek",
                  {0.95f, -0.12f, -0.02f});
        addKeyDir("keydir_backlight_eyelid", "closeup-skin-eyelid",
                  {0.10f, -0.25f, 0.92f});
        // Eyelid/eyelash/gaze state validation and nail grazing illumination.
        auto addFaceState = [&](const char* name, const char* view,
                                uint32_t flag, float value) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = view;
            frame.flags = flag;
            if (flag == kSweepSquint) frame.squint = value;
            else if (flag == kSweepFrontalis) frame.frontalis = value;
            else if (flag == kSweepGaze) frame.gazeYaw = value;
            else if (flag == kSweepEyelidFold) frame.eyelidFold = value;
            else if (flag == kSweepEyelidMargin) frame.eyelidMargin = value;
            else if (flag == kSweepTearline) frame.tearline = value;
            add(frame);
        };
        addFaceState("eye_squint", "closeup-eye-front", kSweepSquint, 1.0f);
        addFaceState("eye_wide_open", "closeup-eye-front", kSweepFrontalis, 1.0f);
        addFaceState("eye_fold_low", "closeup-eye-upper-lid", kSweepEyelidFold,
                     0.05f);
        addFaceState("eye_fold_high", "closeup-eye-upper-lid", kSweepEyelidFold,
                     0.95f);
        addFaceState("eye_margin_low", "closeup-eye-upper-lid",
                     kSweepEyelidMargin, 0.05f);
        addFaceState("eye_margin_high", "closeup-eye-upper-lid",
                     kSweepEyelidMargin, 0.95f);
        addFaceState("eye_tearline_low", "closeup-eye-lower-lid",
                     kSweepTearline, 0.05f);
        addFaceState("eye_tearline_high", "closeup-eye-lower-lid",
                     kSweepTearline, 0.95f);
        addFaceState("eye_gaze_left", "closeup-eye-front", kSweepGaze, -30.0f);
        f.back().gazePitch = 0.0f;
        addFaceState("eye_gaze_right", "closeup-eye-front", kSweepGaze, 30.0f);
        f.back().gazePitch = 0.0f;
        addFaceState("eye_gaze_up", "closeup-eye-front", kSweepGaze, 0.0f);
        f.back().gazePitch = 24.0f;
        addFaceState("eye_gaze_down", "closeup-eye-front", kSweepGaze, 0.0f);
        f.back().gazePitch = -24.0f;
        addPose("eye_expression_smile", "closeup-eye-front", "smile");
        addPose("eye_expression_surprise", "closeup-eye-front", "surprise");
        addPose("eye_expression_sadness", "closeup-eye-front", "sadness");
        addKeyDir("nail_grazing_left", "closeup-nail-finger-left",
                  {0.92f, -0.28f, -0.05f});
        // Dedicated musculature group sweep frames (muscles visualization
        // mode, neutral studio lighting) appended after the eye/nail states.
        const struct {
            const char* name;
            const char* viewKey;
            const char* mode;
            const char* pose;
        } muscleFrames[] = {
            {"muscle_anterior_full", "muscle-anterior-full", "muscles", nullptr},
            {"muscle_posterior_full", "muscle-posterior-full", "muscles", nullptr},
            {"muscle_side_full", "muscle-side-full", "muscles", nullptr},
            {"muscle_chest", "closeup-muscle-chest", "muscles", nullptr},
            {"muscle_abdomen", "closeup-muscle-abdomen", "muscles", nullptr},
            {"muscle_shoulder_girdle", "closeup-muscle-shoulder-girdle",
             "muscles", nullptr},
            {"muscle_upper_arm", "closeup-muscle-upper-arm", "muscles", nullptr},
            {"muscle_forearm", "closeup-muscle-forearm", "muscles", nullptr},
            {"muscle_gluteal", "closeup-muscle-gluteal", "muscles", nullptr},
            {"muscle_quadriceps", "closeup-muscle-thigh-anterior", "muscles",
             nullptr},
            {"muscle_hamstrings", "closeup-muscle-hamstrings", "muscles",
             nullptr},
            {"muscle_calf", "closeup-muscle-calf", "muscles", nullptr},
            {"muscle_achilles", "closeup-muscle-achilles", "muscles", nullptr},
            {"muscle_back_superficial", "closeup-muscle-back-superficial",
             "superficial-muscles", nullptr},
            {"muscle_pose_arms_raised", "muscle-anterior-full", "muscles",
             "arms-raised"},
            {"muscle_pose_elbow_flexion", "closeup-muscle-upper-arm",
             "muscles", "elbow-flexion"},
            {"muscle_pose_squatting", "muscle-anterior-full", "muscles",
             "squatting"},
            {"muscle_pose_forward_bend", "muscle-posterior-full", "muscles",
             "forward-bending"},
            {"muscle_pose_head_rotation", "closeup-muscle-shoulder-girdle",
             "muscles", "head-rotation"},
        };
        for (const auto& entry : muscleFrames) {
            ValidationSweepFrame frame;
            frame.name = entry.name;
            frame.viewKey = entry.viewKey;
            frame.mode = entry.mode;
            frame.pose = entry.pose;
            add(frame);
        }
        // Facial anatomy expression, asymmetric action and combined-action
        // sweep frames plus facial lighting checks.
        for (size_t i = 0; i < kFacialExpressionCount; ++i) {
            const auto expression = static_cast<FacialExpression>(i);
            ValidationSweepFrame frame;
            frame.name = std::string("facial_expr_") +
                         facialExpressionKey(expression);
            frame.viewKey = "head-front";
            frame.flags = kSweepExpression;
            frame.expression = facialExpressionKey(expression);
            add(frame);
        }
        auto addFacialActions = [&](const std::string& name,
                                    const char* view,
                                    std::initializer_list<std::pair<FacialAction, float>> actions) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = view;
            frame.flags = kSweepFacialAction;
            frame.actionWeights.fill(0.0f);
            for (const auto& [action, weight] : actions)
                frame.actionWeights[static_cast<size_t>(action)] = weight;
            add(frame);
        };
        addFacialActions("facial_asym_smile_left", "head-front",
                         {{FacialAction::SmileLeft, 0.95f},
                          {FacialAction::CheekRaiseLeft, 0.55f}});
        addFacialActions("facial_asym_smile_right", "head-front",
                         {{FacialAction::SmileRight, 0.95f},
                          {FacialAction::CheekRaiseRight, 0.55f}});
        addFacialActions("facial_asym_brow_left", "head-front",
                         {{FacialAction::BrowRaiseLeft, 0.95f},
                          {FacialAction::EyelidOpenLeft, 0.20f}});
        addFacialActions("facial_asym_blink_left", "head-front",
                         {{FacialAction::BlinkLeft, 1.0f}});
        addFacialActions("facial_combined_smile_wide", "head-front",
                         {{FacialAction::SmileLeft, 0.75f},
                          {FacialAction::SmileRight, 0.75f},
                          {FacialAction::CheekRaiseLeft, 0.45f},
                          {FacialAction::CheekRaiseRight, 0.45f},
                          {FacialAction::WideEyes, 0.75f},
                          {FacialAction::BrowRaiseLeft, 0.60f},
                          {FacialAction::BrowRaiseRight, 0.60f}});
        addFacialActions("facial_combined_anger_disgust", "head-front",
                         {{FacialAction::BrowLowerLeft, 0.80f},
                          {FacialAction::BrowLowerRight, 0.80f},
                          {FacialAction::BrowFurrow, 0.85f},
                          {FacialAction::NoseWrinkle, 0.85f},
                          {FacialAction::UpperLipRaise, 0.80f},
                          {FacialAction::SquintLeft, 0.45f},
                          {FacialAction::SquintRight, 0.45f},
                          {FacialAction::JawTension, 0.55f}});
        addFacialActions("facial_combined_surprise_smile", "head-front",
                         {{FacialAction::BrowRaiseLeft, 0.85f},
                          {FacialAction::BrowRaiseRight, 0.85f},
                          {FacialAction::WideEyes, 0.80f},
                          {FacialAction::JawOpen, 0.50f},
                          {FacialAction::SmileLeft, 0.45f},
                          {FacialAction::SmileRight, 0.45f}});
        {
            ValidationSweepFrame frame;
            frame.name = "facial_structural_asymmetry_pos";
            frame.viewKey = "head-front";
            frame.flags = kSweepFaceAsymmetry;
            frame.faceAsymmetry = 0.55f;
            add(frame);
            frame.name = "facial_structural_asymmetry_neg";
            frame.faceAsymmetry = -0.55f;
            add(frame);
        }
        addFacialActions("facial_jaw_open_wide", "closeup-lips-upper-lower",
                         {{FacialAction::JawOpen, 1.0f},
                          {FacialAction::LowerLipDepress, 0.35f}});
        addFacialActions("facial_lip_round", "head-front",
                         {{FacialAction::LipRound, 0.90f},
                          {FacialAction::LipProtrude, 0.45f}});
        addFacialActions("facial_nostril_flare", "head-front",
                         {{FacialAction::NostrilFlareLeft, 0.95f},
                          {FacialAction::NostrilFlareRight, 0.95f},
                          {FacialAction::NasalCompression, 0.10f}});
        auto addFacialKeyDir = [&](const char* name, const char* view,
                                   glm::vec3 dir) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = view;
            frame.hasKeyDir = true;
            frame.keyDir = dir;
            add(frame);
        };
        addFacialKeyDir("facial_light_left", "head-front",
                        {0.85f, -0.35f, -0.35f});
        addFacialKeyDir("facial_light_right", "head-front",
                        {-0.85f, -0.35f, -0.35f});
        addFacialKeyDir("facial_light_top", "head-front",
                        {0.0f, -0.95f, -0.20f});
        addFacialKeyDir("facial_light_back", "head-front",
                        {0.0f, -0.10f, 0.95f});
        addFacialKeyDir("facial_light_profile", "head-left-profile",
                        {0.85f, -0.30f, 0.10f});
        addFacialKeyDir("facial_light_nose", "closeup-nose-bridge-tip",
                        {0.75f, -0.40f, -0.25f});
        // Full-body biomechanics / movement validation sequence. All frames
        // use the same Maximum-mode scene, deterministic skeleton and analytic
        // deformation model; the "biomech_" prefix filters the sweep.
        auto addBiomechPose = [&](const char* name, const char* view,
                                  const char* pose) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = view;
            frame.pose = pose;
            add(frame);
        };
        addBiomechPose("biomech_upper_shoulder_abduction", "front",
                       "shoulder-abduction");
        addBiomechPose("biomech_upper_shoulder_rotation", "three-quarter",
                       "shoulder-rotation");
        addBiomechPose("biomech_upper_elbow_flexion",
                       "closeup-muscle-upper-arm", "elbow-flexion");
        addBiomechPose("biomech_upper_forearm_pronation", "closeup-hand-left",
                       "forearm-pronation");
        addBiomechPose("biomech_upper_forearm_supination", "closeup-hand-left",
                       "forearm-supination");
        addBiomechPose("biomech_upper_wrist_flexion", "closeup-hand-left",
                       "wrist-flexion");
        addBiomechPose("biomech_upper_wrist_extension", "closeup-hand-left",
                       "wrist-extension");
        addBiomechPose("biomech_upper_fist", "closeup-hand-left",
                       "closed-fist");
        addBiomechPose("biomech_upper_pinch", "closeup-hand-left", "pinch");
        addBiomechPose("biomech_lower_hip_flexion", "closeup-leg-left",
                       "lunge");
        addBiomechPose("biomech_lower_hip_extension", "three-quarter",
                       "hip-extension");
        addBiomechPose("biomech_lower_hip_abduction", "front",
                       "hip-abduction");
        addBiomechPose("biomech_lower_knee_flexion",
                       "closeup-muscle-thigh", "squatting");
        addBiomechPose("biomech_lower_ankle_dorsiflexion", "closeup-foot-left",
                       "ankle-dorsiflexion");
        addBiomechPose("biomech_lower_ankle_plantarflexion",
                       "closeup-foot-left", "ankle-plantarflexion");
        {
            ValidationSweepFrame frame;
            frame.name = "biomech_lower_toe_articulation";
            frame.viewKey = "closeup-nails-toes-left";
            frame.flags = kSweepToeCurl;
            frame.toeCurl = 0.55f;
            add(frame);
        }
        addBiomechPose("biomech_torso_forward_bend", "three-quarter",
                       "forward-bending");
        addBiomechPose("biomech_torso_backward_extension",
                       "closeup-torso", "backward-extension");
        addBiomechPose("biomech_torso_lateral_bend", "front",
                       "lateral-bending");
        addBiomechPose("biomech_torso_rotation", "three-quarter",
                       "torso-rotation");
        addBiomechPose("biomech_torso_combined_bend_rotation", "three-quarter",
                       "combined-bend-rotation");
        addBiomechPose("biomech_body_relaxed_standing", "three-quarter",
                       "relaxed-standing");
        addBiomechPose("biomech_body_arms_extended", "front",
                       "arms-extended");
        addBiomechPose("biomech_body_deep_squat", "three-quarter",
                       "deep-squat");
        addBiomechPose("biomech_body_lunge", "three-quarter", "lunge");
        addBiomechPose("biomech_body_kneeling", "three-quarter", "kneeling");
        addBiomechPose("biomech_body_sitting", "three-quarter", "sitting");
        addBiomechPose("biomech_body_one_leg_balance", "three-quarter",
                       "one-leg-balance");
        addBiomechPose("biomech_joint_shoulder_closeup", "closeup-shoulder-left",
                       "arms-raised");
        addBiomechPose("biomech_joint_elbow_closeup",
                       "closeup-muscle-upper-arm", "elbow-flexion");
        addBiomechPose("biomech_joint_wrist_hand_closeup", "closeup-hand-left",
                       "forearm-pronation");
        addBiomechPose("biomech_joint_hip_closeup", "closeup-muscle-thigh",
                       "deep-squat");
        addBiomechPose("biomech_joint_knee_closeup", "closeup-leg-left",
                       "squatting");
        addBiomechPose("biomech_joint_ankle_foot_closeup", "closeup-foot-left",
                       "squatting");
        addBiomechPose("biomech_joint_neck_head_closeup", "head-left-profile",
                       "head-combined");
        {
            ValidationSweepFrame frame;
            frame.name = "biomech_expression_head_turn";
            frame.viewKey = "head-three-quarter-left";
            frame.pose = "torso-rotation";
            frame.expression = "happy";
            frame.flags = kSweepExpression;
            add(frame);
        }
        auto addBiomechGait = [&](const char* name, const char* view,
                                  const char* gait, float time) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = view;
            frame.pose = "relaxed-standing";
            frame.gait = gait;
            frame.gaitTime = time;
            add(frame);
        };
        addBiomechGait("biomech_walk_contact_left", "three-quarter",
                       "walk", 0.0f);
        addBiomechGait("biomech_walk_passing_left", "three-quarter",
                       "walk", 0.25f);
        addBiomechGait("biomech_walk_contact_right", "three-quarter",
                       "walk", 0.50f);
        addBiomechGait("biomech_walk_passing_right", "three-quarter",
                       "walk", 0.75f);
        addBiomechGait("biomech_run_contact_left", "three-quarter",
                       "run", 0.0f);
        addBiomechGait("biomech_run_passing_left", "three-quarter",
                       "run", 0.25f);
        // Task 04 deterministic dermatological pigmentation matrix
        // (parameter-based labels only; no identity/population labels).
        auto addPigment = [&](const char* name, const char* view,
                              bool useModel, float eum, float pheo,
                              float oxy, float deoxy, float carot,
                              float melanin = -1.0f, float freckle = -1.0f,
                              float sss = -1.0f, float pore = -1.0f) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = view;
            frame.flags = kSweepPigmentModel | kSweepEumelanin |
                          kSweepPheomelanin | kSweepOxyHaemoglobin |
                          kSweepDeoxyHaemoglobin | kSweepCarotenoid;
            frame.usePigmentModel = useModel;
            frame.eumelanin = eum;
            frame.pheomelanin = pheo;
            frame.oxyHaemoglobin = oxy;
            frame.deoxyHaemoglobin = deoxy;
            frame.carotenoid = carot;
            if (melanin >= 0.0f) {
                frame.flags |= kSweepMelanin;
                frame.melanin = melanin;
            }
            if (freckle >= 0.0f) {
                frame.flags |= kSweepFreckle;
                frame.freckle = freckle;
            }
            if (sss >= 0.0f) {
                frame.flags |= kSweepSss;
                frame.sss = sss;
            }
            if (pore >= 0.0f) {
                frame.flags |= kSweepPore;
                frame.pore = pore;
            }
            add(frame);
        };
        addPigment("pig_new_schema4_default", "closeup-skin-cheek", true,
                   0.12f, 0.07f, 0.45f, 0.25f, 0.22f);
        addPigment("pig_legacy_schema3_default", "closeup-skin-cheek", false,
                   0.12f, 0.07f, 0.45f, 0.25f, 0.22f, 0.35f);
        addPigment("pig_eumelanin_low", "closeup-skin-cheek", true,
                   0.04f, 0.06f, 0.45f, 0.25f, 0.22f);
        addPigment("pig_eumelanin_high", "closeup-skin-cheek", true,
                   0.92f, 0.10f, 0.45f, 0.25f, 0.22f);
        addPigment("pig_pheomelanin_low", "closeup-skin-cheek", true,
                   0.20f, 0.04f, 0.45f, 0.25f, 0.22f);
        addPigment("pig_pheomelanin_high", "closeup-skin-cheek", true,
                   0.20f, 0.75f, 0.45f, 0.25f, 0.22f);
        addPigment("pig_oxy_high_deoxy_low", "closeup-skin-cheek", true,
                   0.16f, 0.08f, 0.85f, 0.08f, 0.22f);
        addPigment("pig_deoxy_high_oxy_low", "closeup-skin-cheek", true,
                   0.16f, 0.08f, 0.10f, 0.85f, 0.22f);
        addPigment("pig_carotenoid_low", "closeup-skin-cheek", true,
                   0.16f, 0.08f, 0.45f, 0.25f, 0.02f);
        addPigment("pig_carotenoid_high", "closeup-skin-cheek", true,
                   0.16f, 0.08f, 0.45f, 0.25f, 0.90f);
        addPigment("pig_mixed_balanced", "closeup-skin-cheek", true,
                   0.45f, 0.28f, 0.55f, 0.30f, 0.35f);
        addPigment("pig_mixed_freckles_pores", "closeup-skin-cheek", true,
                   0.35f, 0.22f, 0.50f, 0.25f, 0.30f, 0.35f, 0.85f, 0.45f,
                   0.80f);
        addPigment("pig_sss_thickness", "closeup-face", true,
                   0.40f, 0.20f, 0.55f, 0.30f, 0.30f, 0.35f, 0.25f, 0.95f,
                   0.55f);
        addPigment("pig_regional_face", "closeup-skin-cheek", true,
                   0.30f, 0.16f, 0.55f, 0.30f, 0.28f);
        addPigment("pig_regional_ear", "closeup-ear-left", true,
                   0.30f, 0.16f, 0.55f, 0.30f, 0.28f);
        addPigment("pig_regional_hand", "closeup-hand-left", true,
                   0.30f, 0.16f, 0.55f, 0.30f, 0.28f);
        addPigment("pig_regional_palm", "upper-limb-palm", true,
                   0.30f, 0.16f, 0.55f, 0.30f, 0.28f);
        addPigment("pig_regional_foot", "closeup-foot-left", true,
                   0.30f, 0.16f, 0.55f, 0.30f, 0.28f);
        addPigment("pig_regional_sole", "lower-limb-foot-plantar", true,
                   0.30f, 0.16f, 0.55f, 0.30f, 0.28f);
        // Task 05 deterministic hair biology/geometry/pigmentation/LOD/diagnostic
        // matrix (parameter-based labels only; no identity/population labels).
        auto addHair = [&](const char* name, const char* view,
                           std::function<void(HairBiologyProfile&)> mutate,
                           const char* mode = nullptr,
                           const char* pose = nullptr) {
            ValidationSweepFrame frame;
            frame.name = name;
            frame.viewKey = view;
            frame.hasHair = true;
            frame.hair = HairBiologyProfile{};
            if (mutate) mutate(frame.hair);
            frame.mode = mode;
            frame.pose = pose;
            add(frame);
        };
        addHair("hair_neutral_default", "head-front", nullptr);
        addHair("hair_neutral_profile", "head-three-quarter-left", nullptr);
        addHair("hair_dense_straight_short", "head-front",
                [](HairBiologyProfile& h) {
                    h.scalpDensity = 1.0f;
                    h.scalpLengthMm = 9.0f;
                    h.curlAmount = 0.0f;
                    h.waviness = 0.0f;
                    h.fibreDiameterMicrometres = 82.0f;
                    for (size_t i = 0; i < kHairDomainCount; ++i)
                        if (hairDomainIsScalp(static_cast<HairDomain>(i)))
                            h.regionalDensity[i] = 1.0f;
                });
        addHair("hair_dense_straight_long", "head-three-quarter-left",
                [](HairBiologyProfile& h) {
                    h.scalpDensity = 0.95f;
                    h.scalpLengthMm = 185.0f;
                    h.curlAmount = 0.02f;
                    h.waviness = 0.03f;
                    h.taper = 0.32f;
                    for (size_t i = 0; i < kHairDomainCount; ++i)
                        if (hairDomainIsScalp(static_cast<HairDomain>(i)))
                            h.regionalDensity[i] = 1.0f;
                    for (HairDomain d : {HairDomain::Chin, HairDomain::Jaw,
                                         HairDomain::Moustache, HairDomain::Cheeks})
                        h.regionalDensity[static_cast<size_t>(d)] = 1.0f;
                    h.beardLengthMm = 16.0f;
                    h.moustacheLengthMm = 10.0f;
                });
        addHair("hair_wavy", "head-three-quarter-left",
                [](HairBiologyProfile& h) {
                    h.scalpLengthMm = 70.0f;
                    h.curlAmount = 0.18f;
                    h.curlRadiusMm = 60.0f;
                    h.waviness = 0.65f;
                    h.clumping = 0.4f;
                });
        addHair("hair_curly", "head-three-quarter-left",
                [](HairBiologyProfile& h) {
                    h.scalpLengthMm = 62.0f;
                    h.curlAmount = 1.0f;
                    h.curlRadiusMm = 11.0f;
                    h.waviness = 0.25f;
                    h.clumping = 0.45f;
                    h.fibreDiameterMicrometres = 64.0f;
                });
        addHair("hair_short_cropped", "head-left-profile",
                [](HairBiologyProfile& h) {
                    h.scalpLengthMm = 5.0f;
                    h.curlAmount = 0.15f;
                    h.waviness = 0.10f;
                });
        addHair("hair_long", "head-left-profile",
                [](HairBiologyProfile& h) {
                    h.scalpLengthMm = 210.0f;
                    h.waviness = 0.20f;
                    h.curlAmount = 0.12f;
                });
        addHair("hair_hairline_high", "closeup-forehead-brow",
                [](HairBiologyProfile& h) { h.hairlineHeight = 0.95f; });
        addHair("hair_temporal_recession", "head-three-quarter-left",
                [](HairBiologyProfile& h) {
                    h.temporalRecession = 0.95f;
                    h.hairlineShape = 0.9f;
                });
        addHair("hair_crown_thin", "head-top",
                [](HairBiologyProfile& h) {
                    h.crownCoverage = 0.12f;
                    h.hairlineHeight = 0.35f;
                    h.scalpDensity = 0.28f;
                    h.regionalDensity[static_cast<size_t>(
                        HairDomain::ScalpVertex)] = 0.16f;
                    h.regionalDensity[static_cast<size_t>(
                        HairDomain::ScalpCrown)] = 0.10f;
                });
        addHair("hair_sideburns_long", "closeup-ear-left",
                [](HairBiologyProfile& h) {
                    h.sideburnLength = 1.0f;
                    h.regionalDensity[static_cast<size_t>(HairDomain::Sideburns)] = 1.0f;
                    h.regionalLengthScale[static_cast<size_t>(HairDomain::Sideburns)] = 1.6f;
                });
        addHair("hair_beard_sparse", "closeup-jaw-chin",
                [](HairBiologyProfile& h) {
                    for (HairDomain d : {HairDomain::Moustache, HairDomain::Chin,
                                         HairDomain::Jaw, HairDomain::Cheeks})
                        h.regionalDensity[static_cast<size_t>(d)] = 0.25f;
                    h.beardLengthMm = 6.0f;
                    h.moustacheLengthMm = 5.0f;
                });
        addHair("hair_beard_dense_long", "closeup-jaw-chin",
                [](HairBiologyProfile& h) {
                    for (HairDomain d : {HairDomain::Moustache, HairDomain::Chin,
                                         HairDomain::Jaw, HairDomain::Cheeks,
                                         HairDomain::Sideburns})
                        h.regionalDensity[static_cast<size_t>(d)] = 1.0f;
                    h.beardLengthMm = 28.0f;
                    h.moustacheLengthMm = 16.0f;
                    h.beardGrooming = 0.10f;
                    h.curlAmount = 0.45f;
                    h.curlRadiusMm = 19.0f;
                });
        addHair("hair_beard_groomed", "closeup-jaw-chin",
                [](HairBiologyProfile& h) {
                    for (HairDomain d : {HairDomain::Moustache, HairDomain::Chin,
                                         HairDomain::Jaw, HairDomain::Cheeks,
                                         HairDomain::Sideburns})
                        h.regionalDensity[static_cast<size_t>(d)] = 1.0f;
                    h.beardLengthMm = 18.0f;
                    h.moustacheLengthMm = 12.0f;
                    h.beardGrooming = 1.0f;
                    h.curlAmount = 0.10f;
                });
        addHair("hair_moustache_variation", "closeup-philtrum",
                [](HairBiologyProfile& h) {
                    h.moustacheLengthMm = 16.0f;
                    h.regionalDensity[static_cast<size_t>(HairDomain::Moustache)] = 0.9f;
                });
        addHair("hair_eyebrow_sparse", "closeup-eyebrows-eyelashes", nullptr);
        f.back().hasHairFaceOverride = true;
        f.back().hairBrowThickness = 0.12f;
        f.back().hairBrowProminence = 0.35f;
        addHair("hair_eyebrow_dense", "closeup-eyebrows-eyelashes", nullptr);
        f.back().hasHairFaceOverride = true;
        f.back().hairBrowThickness = 0.95f;
        f.back().hairBrowProminence = 0.80f;
        addHair("hair_eyelash_sparse", "closeup-eyelash", nullptr);
        f.back().hasHairFaceOverride = true;
        f.back().hairUpperLash = 0.10f;
        f.back().hairLowerLash = 0.04f;
        f.back().hairEyelashLength = 0.55f;
        f.back().hairEyelashThickness = 0.35f;
        addHair("hair_eyelash_dense", "closeup-eyelash", nullptr);
        f.back().hasHairFaceOverride = true;
        f.back().hairUpperLash = 0.28f;
        f.back().hairLowerLash = 0.12f;
        f.back().hairEyelashLength = 0.60f;
        f.back().hairEyelashThickness = 0.50f;
        addHair("hair_body_sparse", "closeup-muscle-chest",
                [](HairBiologyProfile& h) {
                    for (HairDomain d : {HairDomain::Chest, HairDomain::Abdomen,
                                         HairDomain::Back, HairDomain::UpperArms,
                                         HairDomain::Forearms, HairDomain::Legs,
                                         HairDomain::DorsalHands, HairDomain::DorsalFeet})
                        h.regionalDensity[static_cast<size_t>(d)] = 0.06f;
                    h.bodyHairLengthMm = 5.0f;
                    h.vellusFraction = 0.55f;
                });
        addHair("hair_body_dense_regional", "closeup-muscle-chest",
                [](HairBiologyProfile& h) {
                    for (HairDomain d : {HairDomain::Chest, HairDomain::Abdomen,
                                         HairDomain::Back, HairDomain::UpperArms,
                                         HairDomain::Forearms, HairDomain::Legs,
                                         HairDomain::DorsalHands, HairDomain::DorsalFeet})
                        h.regionalDensity[static_cast<size_t>(d)] = 1.0f;
                    h.bodyHairLengthMm = 16.0f;
                    h.curlAmount = 0.45f;
                    h.curlRadiusMm = 22.0f;
                    h.waviness = 0.35f;
                });
        addHair("hair_body_arm", "closeup-muscle-forearm",
                [](HairBiologyProfile& h) {
                    h.regionalDensity[static_cast<size_t>(HairDomain::Forearms)] = 1.0f;
                    h.regionalDensity[static_cast<size_t>(HairDomain::UpperArms)] = 0.85f;
                    h.regionalDensity[static_cast<size_t>(HairDomain::DorsalHands)] = 0.35f;
                    h.bodyHairLengthMm = 15.0f;
                    h.regionalLengthScale[static_cast<size_t>(HairDomain::Forearms)] = 1.25f;
                });
        addHair("hair_body_leg", "closeup-leg-left",
                [](HairBiologyProfile& h) {
                    h.regionalDensity[static_cast<size_t>(HairDomain::Legs)] = 1.0f;
                    h.bodyHairLengthMm = 16.0f;
                    h.regionalCurlScale[static_cast<size_t>(HairDomain::Legs)] = 1.3f;
                });
        addHair("hair_pigment_dark", "closeup-forehead-brow",
                [](HairBiologyProfile& h) {
                    h.pigmentation.eumelanin = 0.95f;
                    h.pigmentation.pheomelanin = 0.08f;
                    h.pigmentation.greyWhiteFraction = 0.0f;
                });
        addHair("hair_pigment_light", "closeup-forehead-brow",
                [](HairBiologyProfile& h) {
                    h.pigmentation.eumelanin = 0.07f;
                    h.pigmentation.pheomelanin = 0.12f;
                    h.pigmentation.greyWhiteFraction = 0.02f;
                });
        addHair("hair_pigment_red_yellow", "closeup-forehead-brow",
                [](HairBiologyProfile& h) {
                    h.pigmentation.eumelanin = 0.16f;
                    h.pigmentation.pheomelanin = 0.88f;
                    h.pigmentation.greyWhiteFraction = 0.0f;
                });
        addHair("hair_pigment_grey_white", "closeup-forehead-brow",
                [](HairBiologyProfile& h) {
                    h.pigmentation.eumelanin = 0.22f;
                    h.pigmentation.pheomelanin = 0.10f;
                    h.pigmentation.greyWhiteFraction = 0.88f;
                });
        addHair("hair_natural_variation_high", "closeup-forehead-brow",
                [](HairBiologyProfile& h) {
                    h.pigmentation.fibreVariation = 0.70f;
                    h.perStrandVariation = 0.70f;
                    h.pigmentation.regionalVariation = 0.55f;
                });
        addHair("hair_head_turn_pose", "head-three-quarter-left", nullptr,
                nullptr, "head-rotation");
        addHair("hair_lod_near_closeup", "closeup-face",
                [](HairBiologyProfile& h) {
                    h.scalpLengthMm = 45.0f;
                    h.curlAmount = 0.25f;
                });
        addHair("hair_lod_medium_full", "muscle-anterior-full",
                [](HairBiologyProfile& h) {
                    h.scalpLengthMm = 45.0f;
                    h.curlAmount = 0.25f;
                });
        addHair("hair_lod_far_full", "front",
                [](HairBiologyProfile& h) {
                    h.scalpLengthMm = 45.0f;
                    h.curlAmount = 0.25f;
                });
        addHair("hair_occipital_medium", "muscle-posterior-full", nullptr);
        addHair("hair_diag_density", "head-front",
                [](HairBiologyProfile& h) { h.scalpDensity = 0.9f; },
                "hair-density");
        addHair("hair_diag_direction", "head-three-quarter-left", nullptr,
                "hair-direction");
        addHair("hair_diag_roots", "closeup-forehead-brow", nullptr,
                "hair-roots");
        addHair("hair_diag_pigment", "closeup-forehead-brow", nullptr,
                "hair-pigment");
        addHair("hair_diag_hairline", "closeup-forehead-brow", nullptr,
                "hairline-coverage");
        addHair("hair_diag_lod", "front", nullptr, "hair-lod");
        // Configure existing facial brow/eyelash controls for the dedicated
        // sparse/dense comparison frames through faceFields below.
        return f;
    }();
    return frames;
}

bool validationSweepFrameSelected(const ValidationSweepFrame& frame,
                                  const std::string& filter) {
    if (filter.empty() || filter == "1" || filter == "all") return true;
    return frame.name.rfind(filter, 0) == 0;
}

std::vector<const ValidationSweepFrame*> activeValidationSweepFrames(
    const std::string& filter) {
    std::vector<const ValidationSweepFrame*> active;
    for (const ValidationSweepFrame& frame : humanAnatomySweepFrames())
        if (validationSweepFrameSelected(frame, filter))
            active.push_back(&frame);
    // Optional inclusive/exclusive slice (start:end) for splitting long
    // Maximum sweeps into cache/device-reset-safe batches.
    if (const char* range = std::getenv("VULKAN_HUMAN_ANATOMY_SWEEP_RANGE");
        range && *range) {
        int start = 0;
        int end = static_cast<int>(active.size());
        if (std::sscanf(range, "%d:%d", &start, &end) >= 1) {
            start = std::clamp(start, 0, static_cast<int>(active.size()));
            end = std::clamp(end, start,
                             static_cast<int>(active.size()));
            std::vector<const ValidationSweepFrame*> sliced(
                active.begin() + start, active.begin() + end);
            active.swap(sliced);
        }
    }
    return active;
}

}  // namespace

void MyApp::setAnatomyKeyDirOverride(bool enabled, const glm::vec3& dir) {
    if (enabled) {
        if (glm::length(dir) <= 1.0e-4f) return;
        if (!anatomyKeyDirBaselineValid_) {
            if (lighting::LightCollection* lights = activeLightCollection()) {
                lights->withFirstDirectional(
                    [&](const lighting::DirectionalLight& light) {
                        anatomyKeyDirBaseline_ = light.getDirection();
                        anatomyKeyDirBaselineValid_ = true;
                    });
            }
        }
        anatomyKeyDirOverride_ = glm::normalize(dir);
        anatomyKeyDirOverrideActive_ = true;
        return;
    }
    anatomyKeyDirOverrideActive_ = false;
    if (!anatomyKeyDirBaselineValid_) return;
    if (lighting::LightCollection* lights = activeLightCollection()) {
        lights->withFirstDirectional(
            [&](lighting::DirectionalLight& light) {
                light.setDirection(anatomyKeyDirBaseline_);
            });
    }
}

void MyApp::syncHumanCharacterValidationState(const SceneDocument* document) {
    if (sceneRenderer && sceneRenderer->octreeRaymarchRenderer) {
        // Human character scenes use the RADV ACO-safe compact character flat
        // module (full character field + hair retained; static background
        // simplified). Opt out with VULKAN_OCTREE_COMPACT_CHARACTER_SHADE=0.
        const char* compactEnv =
            std::getenv("VULKAN_OCTREE_COMPACT_CHARACTER_SHADE");
        const bool compact =
            !compactEnv || !*compactEnv || std::strcmp(compactEnv, "0") != 0;
        sceneRenderer->octreeRaymarchRenderer
            ->setCharacterCompactFlatShader(compact);
    }
    if (!humanCharacterController_.configured()) return;
    const char* biomechOffEnv = std::getenv("VULKAN_HUMAN_ANATOMY_BIOMECH_OFF");
    const std::string biomechKey =
        (biomechOffEnv && *biomechOffEnv &&
         std::strcmp(biomechOffEnv, "0") != 0) ? "off" : "on";
    if (biomechKey != humanCharacterAppliedBiomechKey_) {
        humanCharacterAppliedBiomechKey_ = biomechKey;
        CharacterBiomechanicsProfile off{};
        if (biomechKey == "off") {
            off.poseActivationGain = 0.0f;
            off.antagonistCoContraction = 0.0f;
            off.softTissueCompliance = 0.0f;
            off.jointFoldStrength = 0.0f;
            off.skinTensionCoupling = 0.0f;
            off.correctiveConstraintStrength = 0.0f;
            off.automaticActivationEnabled = false;
            off.correctiveConstraintsEnabled = false;
            off.articulationCouplingEnabled = false;
        }
        humanCharacterController_.editProfile().biomechanics = off;
        humanCharacterSweepBaseValid_ = false;
        humanCharacterController_.commitAnatomyEdit(kAllCharacterRegionsMask);
    }
    const char* sweepEnv = std::getenv("VULKAN_HUMAN_ANATOMY_SWEEP");
    const bool sweepActive = sweepEnv && *sweepEnv &&
                             !humanAnatomySweepFrames().empty();
    const ValidationSweepFrame* sweepFrame = nullptr;
    if (!sweepActive) {
        const char* individualEnv =
            std::getenv("VULKAN_HUMAN_ANATOMY_INDIVIDUAL");
        if (individualEnv && *individualEnv &&
            humanCharacterAppliedIndividualKey_ != individualEnv) {
            std::string spec(individualEnv);
            std::string datasetId = "neutral";
            uint64_t seed = 0u;
            const size_t colon = spec.find(':');
            try {
                if (colon == std::string::npos) {
                    seed = std::stoull(spec);
                } else {
                    datasetId = spec.substr(0, colon);
                    seed = std::stoull(spec.substr(colon + 1));
                }
            } catch (...) {
                datasetId.clear();
            }
            if (!datasetId.empty()) {
                ReferenceDatasetLibrary library;
                std::string libraryError;
                bool ok = library.loadBuiltIn(&libraryError);
                const ReferenceDataset* dataset = nullptr;
                if (ok && datasetId != "neutral") {
                    dataset = library.find(datasetId);
                    if (!dataset) {
                        std::cerr << "[HumanCharacter] unknown reference "
                                     "dataset: " << datasetId << "\n";
                        ok = false;
                    }
                }
                if (ok) {
                    IndividualVariationGenerator generator(dataset);
                    IndividualVariationRequest request;
                    request.referenceDatasetId = dataset ? datasetId : "";
                    request.seed = seed;
                    request.variationIntensity = 1.0f;
                    CharacterAnatomyProfile generated;
                    std::string generationError;
                    if (generator.generate(request, generated,
                                           &generationError)) {
                        humanCharacterController_.editProfile() = generated;
                        humanCharacterSweepBaseValid_ = false;
                        humanCharacterController_.commitAnatomyEdit(
                            kAllCharacterRegionsMask);
                        std::cout << "[HumanCharacter] generated individual "
                                  << "dataset=" << (dataset ? datasetId : "neutral")
                                  << " seed=" << seed << std::endl;
                    } else {
                        std::cerr << "[HumanCharacter] individual generation "
                                     "failed: " << generationError << "\n";
                    }
                } else if (!libraryError.empty()) {
                    std::cerr << "[HumanCharacter] reference library load "
                                 "failed: " << libraryError << "\n";
                }
            }
            humanCharacterAppliedIndividualKey_ = individualEnv;
        }
    }
    if (sweepActive) {
        const std::vector<const ValidationSweepFrame*> activeFrames =
            activeValidationSweepFrames(sweepEnv ? sweepEnv : "");
        const int frameCount = static_cast<int>(activeFrames.size());
        int frameIndex = animationOfflineRenderActive_
            ? static_cast<int>(std::lround(
                  std::max(0.0f, deterministicSceneTime_) * 30.0f))
            : 0;
        frameIndex = frameCount > 0
            ? std::clamp(frameIndex, 0, frameCount - 1) : 0;
        sweepFrame = frameCount > 0
            ? activeFrames[static_cast<size_t>(frameIndex)] : nullptr;
        if (!sweepFrame) return;
        if (frameIndex != humanCharacterAppliedSweepFrame_) {
            CharacterAnatomyProfile& edit = humanCharacterController_.editProfile();
            if (!humanCharacterSweepBaseValid_) {
                humanCharacterSweepBaseProfile_ = edit;
                humanCharacterSweepBaseValid_ = true;
            }
            const CharacterAnatomyProfile& base =
                humanCharacterSweepBaseProfile_;
            edit.skin.melanin = base.skin.melanin;
            edit.skin.pigmentation = base.skin.pigmentation;
            edit.skin.roughness = base.skin.roughness;
            edit.skin.poreSize = base.skin.poreSize;
            edit.skin.sssStrength = base.skin.sssStrength;
            edit.skin.oiliness = base.skin.oiliness;
            edit.skin.wrinkleDepth = base.skin.wrinkleDepth;
            edit.skin.poreFrequency = base.skin.poreFrequency;
            edit.skin.poreIntensity = base.skin.poreIntensity;
            edit.skin.microNormalStrength = base.skin.microNormalStrength;
            edit.skin.fineDetailScale = base.skin.fineDetailScale;
            edit.skin.macroColourVariation = base.skin.macroColourVariation;
            edit.skin.follicleIntensity = base.skin.follicleIntensity;
            edit.skin.freckleIntensity = base.skin.freckleIntensity;
            edit.face.upperEyelashDensity = base.face.upperEyelashDensity;
            edit.face.lowerEyelashDensity = base.face.lowerEyelashDensity;
            edit.face.blinkLeft = base.face.blinkLeft;
            edit.face.blinkRight = base.face.blinkRight;
            edit.face.squint = base.face.squint;
            edit.face.frontalis = base.face.frontalis;
            edit.face.gazeYawDeg = base.face.gazeYawDeg;
            edit.face.gazePitchDeg = base.face.gazePitchDeg;
            edit.face.eyelidOpenLeft = base.face.eyelidOpenLeft;
            edit.face.eyelidOpenRight = base.face.eyelidOpenRight;
            edit.face.eyelidFoldProminence = base.face.eyelidFoldProminence;
            edit.face.eyelidMarginDefinition =
                base.face.eyelidMarginDefinition;
            edit.face.tearlineAppearance = base.face.tearlineAppearance;
            edit.face.asymmetry = base.face.asymmetry;
            edit.leftFoot.toeCurl = base.leftFoot.toeCurl;
            edit.rightFoot.toeCurl = base.rightFoot.toeCurl;
            const bool hairChanged = sweepFrame->hasHair ||
                humanCharacterAppliedHairSweepFrame_;
            edit.hair = sweepFrame->hasHair ? sweepFrame->hair : base.hair;
            edit.face.browThickness = base.face.browThickness;
            edit.face.browProminence = base.face.browProminence;
            edit.face.upperEyelashDensity = base.face.upperEyelashDensity;
            edit.face.lowerEyelashDensity = base.face.lowerEyelashDensity;
            edit.face.eyelashLength = base.face.eyelashLength;
            edit.face.eyelashThickness = base.face.eyelashThickness;
            if (sweepFrame->hasHairFaceOverride) {
                edit.face.browThickness = sweepFrame->hairBrowThickness;
                edit.face.browProminence = sweepFrame->hairBrowProminence;
                edit.face.upperEyelashDensity = sweepFrame->hairUpperLash;
                edit.face.lowerEyelashDensity = sweepFrame->hairLowerLash;
                edit.face.eyelashLength = sweepFrame->hairEyelashLength;
                edit.face.eyelashThickness = sweepFrame->hairEyelashThickness;
            }
            const uint64_t flags = sweepFrame->flags;
            const bool skinChanged = (flags & (kSweepMelanin | kSweepRoughness |
                kSweepPore | kSweepSss | kSweepOiliness | kSweepWrinkle |
                kSweepPoreFrequency | kSweepPoreIntensity | kSweepMicroNormal |
                kSweepFineDetail | kSweepMacroColour | kSweepFollicle |
                kSweepFreckle | kSweepPigmentModel | kSweepEumelanin |
                kSweepPheomelanin | kSweepOxyHaemoglobin |
                kSweepDeoxyHaemoglobin | kSweepCarotenoid)) != 0u;
            const bool faceChanged = sweepFrame->hasHairFaceOverride ||
                (flags & (kSweepUpperLash |
                kSweepLowerLash | kSweepBlinkLeft | kSweepBlinkRight |
                kSweepSquint | kSweepGaze | kSweepFrontalis |
                kSweepEyelidFold | kSweepEyelidMargin |
                kSweepTearline | kSweepExpression | kSweepFacialAction |
                kSweepFaceAsymmetry)) != 0u;
            const bool feetChanged = (flags & kSweepToeCurl) != 0u;
            if ((flags & kSweepMelanin) && !(flags & kSweepPigmentModel))
                edit.skin.pigmentation.useChromophoreModel = false;
            if (flags & kSweepMelanin) edit.skin.melanin = sweepFrame->melanin;
            if (flags & kSweepRoughness) edit.skin.roughness = sweepFrame->roughness;
            if (flags & kSweepPore) edit.skin.poreSize = sweepFrame->pore;
            if (flags & kSweepSss) edit.skin.sssStrength = sweepFrame->sss;
            if (flags & kSweepOiliness) edit.skin.oiliness = sweepFrame->oiliness;
            if (flags & kSweepWrinkle) edit.skin.wrinkleDepth = sweepFrame->wrinkle;
            if (flags & kSweepPoreFrequency)
                edit.skin.poreFrequency = sweepFrame->poreFrequency;
            if (flags & kSweepPoreIntensity)
                edit.skin.poreIntensity = sweepFrame->poreIntensity;
            if (flags & kSweepMicroNormal)
                edit.skin.microNormalStrength = sweepFrame->microNormal;
            if (flags & kSweepFineDetail)
                edit.skin.fineDetailScale = sweepFrame->fineDetail;
            if (flags & kSweepMacroColour)
                edit.skin.macroColourVariation = sweepFrame->macroColour;
            if (flags & kSweepFollicle)
                edit.skin.follicleIntensity = sweepFrame->follicle;
            if (flags & kSweepFreckle)
                edit.skin.freckleIntensity = sweepFrame->freckle;
            if (flags & kSweepPigmentModel)
                edit.skin.pigmentation.useChromophoreModel =
                    sweepFrame->usePigmentModel;
            if (flags & kSweepEumelanin)
                edit.skin.pigmentation.eumelanin = sweepFrame->eumelanin;
            if (flags & kSweepPheomelanin)
                edit.skin.pigmentation.pheomelanin = sweepFrame->pheomelanin;
            if (flags & kSweepOxyHaemoglobin)
                edit.skin.pigmentation.oxyHaemoglobin =
                    sweepFrame->oxyHaemoglobin;
            if (flags & kSweepDeoxyHaemoglobin)
                edit.skin.pigmentation.deoxyHaemoglobin =
                    sweepFrame->deoxyHaemoglobin;
            if (flags & kSweepCarotenoid)
                edit.skin.pigmentation.carotenoid = sweepFrame->carotenoid;
            if (flags & kSweepUpperLash)
                edit.face.upperEyelashDensity = sweepFrame->upperLash;
            if (flags & kSweepLowerLash)
                edit.face.lowerEyelashDensity = sweepFrame->lowerLash;
            if (flags & kSweepBlinkLeft) edit.face.blinkLeft = sweepFrame->blinkLeft;
            if (flags & kSweepBlinkRight) edit.face.blinkRight = sweepFrame->blinkRight;
            if (flags & kSweepSquint) edit.face.squint = sweepFrame->squint;
            if (flags & kSweepFrontalis)
                edit.face.frontalis = sweepFrame->frontalis;
            if (flags & kSweepGaze) {
                edit.face.gazeYawDeg = sweepFrame->gazeYaw;
                edit.face.gazePitchDeg = sweepFrame->gazePitch;
            }
            if (flags & kSweepEyelidFold)
                edit.face.eyelidFoldProminence = sweepFrame->eyelidFold;
            if (flags & kSweepEyelidMargin)
                edit.face.eyelidMarginDefinition = sweepFrame->eyelidMargin;
            if (flags & kSweepTearline)
                edit.face.tearlineAppearance = sweepFrame->tearline;
            if (flags & kSweepToeCurl) {
                edit.leftFoot.toeCurl.fill(sweepFrame->toeCurl);
                edit.rightFoot.toeCurl.fill(sweepFrame->toeCurl);
            }
            CharacterVisualizationMode mode = CharacterVisualizationMode::Complete;
            if (sweepFrame->mode) {
                characterVisualizationModeFromKey(sweepFrame->mode, mode);
            }
            humanCharacterController_.setVisualizationMode(mode);
            humanCharacterAppliedModeKey_ = characterVisualizationModeKey(mode);
            PosePreset preset = PosePreset::Neutral;
            if (sweepFrame->pose) posePresetFromKey(sweepFrame->pose, preset);
            humanCharacterController_.applyPosePreset(preset);
            humanCharacterAppliedPoseKey_ = posePresetKey(preset);
            if (sweepFrame->gait) {
                const bool run = std::strcmp(sweepFrame->gait, "run") == 0;
                const CharacterGaitParameters gaitParams = run
                    ? CharacterGaitParameters::running()
                    : CharacterGaitParameters{};
                SkeletonPose gaitPose;
                GaitSample gaitSample;
                if (CharacterGait::evaluate(
                        humanCharacterController_.character().skeleton(),
                        gaitParams, sweepFrame->gaitTime, gaitPose,
                        &gaitSample)) {
                    humanCharacterController_.character().pose() = gaitPose;
                    humanCharacterController_.commitPoseEdit();
                }
            }
            // Pose presets reset facial expression weights; re-apply
            // frame-specific facial state after the pose so blink, squint,
            // wide-open, gaze, fold/margin/tearline and lash edits survive.
            if (flags & kSweepUpperLash)
                edit.face.upperEyelashDensity = sweepFrame->upperLash;
            if (flags & kSweepLowerLash)
                edit.face.lowerEyelashDensity = sweepFrame->lowerLash;
            if (flags & kSweepBlinkLeft)
                edit.face.blinkLeft = sweepFrame->blinkLeft;
            if (flags & kSweepBlinkRight)
                edit.face.blinkRight = sweepFrame->blinkRight;
            if (flags & kSweepSquint)
                edit.face.squint = sweepFrame->squint;
            if (flags & kSweepFrontalis)
                edit.face.frontalis = sweepFrame->frontalis;
            if (flags & kSweepGaze) {
                edit.face.gazeYawDeg = sweepFrame->gazeYaw;
                edit.face.gazePitchDeg = sweepFrame->gazePitch;
            }
            if (flags & kSweepEyelidFold)
                edit.face.eyelidFoldProminence = sweepFrame->eyelidFold;
            if (flags & kSweepEyelidMargin)
                edit.face.eyelidMarginDefinition = sweepFrame->eyelidMargin;
            if (flags & kSweepTearline)
                edit.face.tearlineAppearance = sweepFrame->tearline;
            if (flags & kSweepFaceAsymmetry)
                edit.face.asymmetry = sweepFrame->faceAsymmetry;
            if (flags & kSweepExpression) {
                FacialExpression expression = FacialExpression::Neutral;
                if (facialExpressionFromKey(sweepFrame->expression.c_str(),
                                            expression)) {
                    edit.face.setExpression(expression, 1.0f);
                }
            }
            if (flags & kSweepFacialAction) {
                if (!(flags & kSweepExpression)) edit.face.resetExpressions();
                for (size_t i = 0; i < kFacialActionCount; ++i) {
                    const float w = sweepFrame->actionWeights[i];
                    if (w > 0.0f)
                        edit.face.blendFacialAction(
                            static_cast<FacialAction>(i), w);
                }
            }
            if (skinChanged || faceChanged || feetChanged || hairChanged) {
                uint64_t dirty = 0;
                if (skinChanged || hairChanged) dirty |= kAllCharacterRegionsMask;
                if (faceChanged) {
                    for (CharacterRegion r : {
                             CharacterRegion::Head, CharacterRegion::Face,
                             CharacterRegion::LeftEye, CharacterRegion::RightEye,
                             CharacterRegion::LeftEar, CharacterRegion::RightEar,
                             CharacterRegion::Mouth, CharacterRegion::Nose}) {
                        dirty |= characterRegionBit(r);
                    }
                }
                if (feetChanged) {
                    for (CharacterRegion r : {
                             CharacterRegion::LeftFoot, CharacterRegion::RightFoot,
                             CharacterRegion::LeftFootToes,
                             CharacterRegion::RightFootToes}) {
                        dirty |= characterRegionBit(r);
                    }
                }
                humanCharacterController_.commitAnatomyEdit(dirty);
            }
            if (sweepFrame->hasKeyDir) {
                setAnatomyKeyDirOverride(true, sweepFrame->keyDir);
            } else {
                setAnatomyKeyDirOverride(false);
            }
            std::cout << "[HumanCharacter] validation sweep frame="
                      << frameIndex << " name=" << sweepFrame->name
                      << " view=" << sweepFrame->viewKey << std::endl;
            humanCharacterAppliedHairSweepFrame_ = sweepFrame->hasHair;
            humanCharacterAppliedSweepFrame_ = frameIndex;
        }
    }
    std::string poseKey;
    if (sweepActive) {
        poseKey = humanCharacterAppliedPoseKey_;
    } else if (const char* env = std::getenv("VULKAN_HUMAN_ANATOMY_POSE");
        env && *env) {
        PosePreset parsed;
        if (posePresetFromKey(env, parsed))
            poseKey = posePresetKey(parsed);
    } else if (document) {
        poseKey = HumanAnatomyValidationProject::poseFromDocument(document);
    }
    if (!sweepActive && !poseKey.empty() &&
        poseKey != humanCharacterAppliedPoseKey_) {
        PosePreset preset;
        if (posePresetFromKey(poseKey.c_str(), preset)) {
            humanCharacterController_.applyPosePreset(preset);
            humanCharacterAppliedPoseKey_ = poseKey;
        }
    }
    // Optional validation-capture overrides for skin/eyelash parameters and
    // key-light direction. Values are applied once per distinct env set and
    // committed through the Studio dirty-region path so the GPU sidecar is
    // rebuilt and uploaded like an editor edit. Batched sweeps drive the same
    // profile fields per animation frame instead.
    if (!sweepActive) {
        auto envValue = [](const char* name) -> const char* {
            const char* value = std::getenv(name);
            return value && *value ? value : nullptr;
        };
        const char* skins[] = {
            "VULKAN_HUMAN_ANATOMY_MELANIN",
            "VULKAN_HUMAN_ANATOMY_ROUGHNESS",
            "VULKAN_HUMAN_ANATOMY_PORE",
            "VULKAN_HUMAN_ANATOMY_SSS",
            "VULKAN_HUMAN_ANATOMY_OILINESS",
            "VULKAN_HUMAN_ANATOMY_WRINKLE",
            "VULKAN_HUMAN_ANATOMY_PORE_FREQUENCY",
            "VULKAN_HUMAN_ANATOMY_PORE_INTENSITY",
            "VULKAN_HUMAN_ANATOMY_MICRO_NORMAL",
            "VULKAN_HUMAN_ANATOMY_FINE_DETAIL",
            "VULKAN_HUMAN_ANATOMY_MACRO_COLOUR",
            "VULKAN_HUMAN_ANATOMY_FOLLICLE",
            "VULKAN_HUMAN_ANATOMY_FRECKLE",
            "VULKAN_HUMAN_ANATOMY_USE_PIGMENT_MODEL",
            "VULKAN_HUMAN_ANATOMY_EUMELANIN",
            "VULKAN_HUMAN_ANATOMY_PHEOMELANIN",
            "VULKAN_HUMAN_ANATOMY_OXY_HAEMOGLOBIN",
            "VULKAN_HUMAN_ANATOMY_DEOXY_HAEMOGLOBIN",
            "VULKAN_HUMAN_ANATOMY_CAROTENOID",
            "VULKAN_HUMAN_ANATOMY_UPPER_LASH",
            "VULKAN_HUMAN_ANATOMY_LOWER_LASH",
            "VULKAN_HUMAN_ANATOMY_BLINK_LEFT",
            "VULKAN_HUMAN_ANATOMY_BLINK_RIGHT",
            "VULKAN_HUMAN_ANATOMY_SQUINT",
            "VULKAN_HUMAN_ANATOMY_TOE_CURL",
            "VULKAN_HUMAN_ANATOMY_HAIR_OFF",
            "VULKAN_HUMAN_ANATOMY_HAIR_DENSITY",
            "VULKAN_HUMAN_ANATOMY_HAIR_LENGTH_MM",
            "VULKAN_HUMAN_ANATOMY_HAIR_CURL_AMOUNT",
            "VULKAN_HUMAN_ANATOMY_HAIR_CURL_RADIUS_MM",
            "VULKAN_HUMAN_ANATOMY_HAIR_BEARD_LENGTH_MM",
            "VULKAN_HUMAN_ANATOMY_HAIR_BODY_LENGTH_MM"};
        std::string key;
        for (const char* name : skins) {
            if (const char* value = envValue(name)) {
                key += name;
                key += '=';
                key += value;
                key += ';';
            }
        }
        if (!key.empty() && key != humanCharacterAppliedSkinEnvKey_) {
            CharacterAnatomyProfile& edit =
                humanCharacterController_.editProfile();
            auto parse = [&](const char* name, float fallback) {
                const char* value = envValue(name);
                if (!value) return fallback;
                char* end = nullptr;
                const float parsed = std::strtof(value, &end);
                return (end != value && std::isfinite(parsed)) ? parsed
                                                              : fallback;
            };
            bool skinChanged = false;
            bool faceChanged = false;
            bool hairChanged = false;
            const bool explicitPigmentModelEnv =
                envValue("VULKAN_HUMAN_ANATOMY_USE_PIGMENT_MODEL") != nullptr ||
                envValue("VULKAN_HUMAN_ANATOMY_EUMELANIN") != nullptr ||
                envValue("VULKAN_HUMAN_ANATOMY_PHEOMELANIN") != nullptr ||
                envValue("VULKAN_HUMAN_ANATOMY_OXY_HAEMOGLOBIN") != nullptr ||
                envValue("VULKAN_HUMAN_ANATOMY_DEOXY_HAEMOGLOBIN") != nullptr ||
                envValue("VULKAN_HUMAN_ANATOMY_CAROTENOID") != nullptr;
            if (envValue("VULKAN_HUMAN_ANATOMY_MELANIN")) {
                edit.skin.melanin = parse("VULKAN_HUMAN_ANATOMY_MELANIN",
                                          edit.skin.melanin);
                // Preserve legacy validation override semantics: scalar
                // melanin alone selects the legacy palette path unless an
                // explicit chromophore-model override is also present.
                if (!explicitPigmentModelEnv)
                    edit.skin.pigmentation.useChromophoreModel = false;
                skinChanged = true;
            }
            if (const char* value =
                    envValue("VULKAN_HUMAN_ANATOMY_USE_PIGMENT_MODEL")) {
                const bool enabled = std::strcmp(value, "0") != 0 &&
                                     std::strcmp(value, "false") != 0 &&
                                     std::strcmp(value, "legacy") != 0 &&
                                     std::strcmp(value, "off") != 0;
                edit.skin.pigmentation.useChromophoreModel = enabled;
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_EUMELANIN")) {
                edit.skin.pigmentation.eumelanin =
                    parse("VULKAN_HUMAN_ANATOMY_EUMELANIN",
                          edit.skin.pigmentation.eumelanin);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_PHEOMELANIN")) {
                edit.skin.pigmentation.pheomelanin =
                    parse("VULKAN_HUMAN_ANATOMY_PHEOMELANIN",
                          edit.skin.pigmentation.pheomelanin);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_OXY_HAEMOGLOBIN")) {
                edit.skin.pigmentation.oxyHaemoglobin =
                    parse("VULKAN_HUMAN_ANATOMY_OXY_HAEMOGLOBIN",
                          edit.skin.pigmentation.oxyHaemoglobin);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_DEOXY_HAEMOGLOBIN")) {
                edit.skin.pigmentation.deoxyHaemoglobin =
                    parse("VULKAN_HUMAN_ANATOMY_DEOXY_HAEMOGLOBIN",
                          edit.skin.pigmentation.deoxyHaemoglobin);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_CAROTENOID")) {
                edit.skin.pigmentation.carotenoid =
                    parse("VULKAN_HUMAN_ANATOMY_CAROTENOID",
                          edit.skin.pigmentation.carotenoid);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_ROUGHNESS")) {
                edit.skin.roughness = parse("VULKAN_HUMAN_ANATOMY_ROUGHNESS",
                                            edit.skin.roughness);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_PORE")) {
                edit.skin.poreSize = parse("VULKAN_HUMAN_ANATOMY_PORE",
                                           edit.skin.poreSize);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_SSS")) {
                edit.skin.sssStrength = parse("VULKAN_HUMAN_ANATOMY_SSS",
                                              edit.skin.sssStrength);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_OILINESS")) {
                edit.skin.oiliness = parse("VULKAN_HUMAN_ANATOMY_OILINESS",
                                           edit.skin.oiliness);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_WRINKLE")) {
                edit.skin.wrinkleDepth = parse("VULKAN_HUMAN_ANATOMY_WRINKLE",
                                               edit.skin.wrinkleDepth);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_PORE_FREQUENCY")) {
                edit.skin.poreFrequency =
                    parse("VULKAN_HUMAN_ANATOMY_PORE_FREQUENCY",
                          edit.skin.poreFrequency);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_PORE_INTENSITY")) {
                edit.skin.poreIntensity =
                    parse("VULKAN_HUMAN_ANATOMY_PORE_INTENSITY",
                          edit.skin.poreIntensity);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_MICRO_NORMAL")) {
                edit.skin.microNormalStrength =
                    parse("VULKAN_HUMAN_ANATOMY_MICRO_NORMAL",
                          edit.skin.microNormalStrength);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_FINE_DETAIL")) {
                edit.skin.fineDetailScale =
                    parse("VULKAN_HUMAN_ANATOMY_FINE_DETAIL",
                          edit.skin.fineDetailScale);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_MACRO_COLOUR")) {
                edit.skin.macroColourVariation =
                    parse("VULKAN_HUMAN_ANATOMY_MACRO_COLOUR",
                          edit.skin.macroColourVariation);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_FOLLICLE")) {
                edit.skin.follicleIntensity =
                    parse("VULKAN_HUMAN_ANATOMY_FOLLICLE",
                          edit.skin.follicleIntensity);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_FRECKLE")) {
                edit.skin.freckleIntensity =
                    parse("VULKAN_HUMAN_ANATOMY_FRECKLE",
                          edit.skin.freckleIntensity);
                skinChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_UPPER_LASH")) {
                edit.face.upperEyelashDensity =
                    parse("VULKAN_HUMAN_ANATOMY_UPPER_LASH",
                          edit.face.upperEyelashDensity);
                faceChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_LOWER_LASH")) {
                edit.face.lowerEyelashDensity =
                    parse("VULKAN_HUMAN_ANATOMY_LOWER_LASH",
                          edit.face.lowerEyelashDensity);
                faceChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_BLINK_LEFT")) {
                edit.face.blinkLeft = parse("VULKAN_HUMAN_ANATOMY_BLINK_LEFT",
                                            edit.face.blinkLeft);
                faceChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_BLINK_RIGHT")) {
                edit.face.blinkRight =
                    parse("VULKAN_HUMAN_ANATOMY_BLINK_RIGHT",
                          edit.face.blinkRight);
                faceChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_SQUINT")) {
                edit.face.squint = parse("VULKAN_HUMAN_ANATOMY_SQUINT",
                                         edit.face.squint);
                faceChanged = true;
            }
            bool feetChanged = false;
            if (envValue("VULKAN_HUMAN_ANATOMY_TOE_CURL")) {
                const float curl = std::clamp(
                    parse("VULKAN_HUMAN_ANATOMY_TOE_CURL",
                          edit.leftFoot.toeCurl[0]), -0.15f, 1.15f);
                edit.leftFoot.toeCurl.fill(curl);
                edit.rightFoot.toeCurl.fill(curl);
                feetChanged = true;
            }
            // Capture/benchmark hair overrides (applied through the existing
            // incremental hair-only commit path; no geometry rebuild).
            if (const char* value =
                    envValue("VULKAN_HUMAN_ANATOMY_HAIR_OFF")) {
                const bool off = std::strcmp(value, "0") != 0 &&
                                 std::strcmp(value, "false") != 0;
                if (off) {
                    edit.hair.scalpDensity = 0.0f;
                    edit.hair.regionalDensity.fill(0.0f);
                }
                hairChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_HAIR_DENSITY")) {
                const float density = std::clamp(
                    parse("VULKAN_HUMAN_ANATOMY_HAIR_DENSITY",
                          edit.hair.scalpDensity), 0.0f, 1.0f);
                edit.hair.scalpDensity = density;
                edit.hair.regionalDensity.fill(density);
                hairChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_HAIR_LENGTH_MM")) {
                edit.hair.scalpLengthMm = std::clamp(
                    parse("VULKAN_HUMAN_ANATOMY_HAIR_LENGTH_MM",
                          edit.hair.scalpLengthMm), 0.5f, 400.0f);
                hairChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_HAIR_CURL_AMOUNT")) {
                edit.hair.curlAmount = std::clamp(
                    parse("VULKAN_HUMAN_ANATOMY_HAIR_CURL_AMOUNT",
                          edit.hair.curlAmount), 0.0f, 1.0f);
                hairChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_HAIR_CURL_RADIUS_MM")) {
                edit.hair.curlRadiusMm = std::clamp(
                    parse("VULKAN_HUMAN_ANATOMY_HAIR_CURL_RADIUS_MM",
                          edit.hair.curlRadiusMm), 3.0f, 500.0f);
                hairChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_HAIR_BEARD_LENGTH_MM")) {
                edit.hair.beardLengthMm = std::clamp(
                    parse("VULKAN_HUMAN_ANATOMY_HAIR_BEARD_LENGTH_MM",
                          edit.hair.beardLengthMm), 0.3f, 80.0f);
                hairChanged = true;
            }
            if (envValue("VULKAN_HUMAN_ANATOMY_HAIR_BODY_LENGTH_MM")) {
                edit.hair.bodyHairLengthMm = std::clamp(
                    parse("VULKAN_HUMAN_ANATOMY_HAIR_BODY_LENGTH_MM",
                          edit.hair.bodyHairLengthMm), 0.3f, 80.0f);
                hairChanged = true;
            }
            uint64_t dirty = 0;
            if (skinChanged) dirty |= kAllCharacterRegionsMask;
            if (faceChanged) {
                for (CharacterRegion r : {
                         CharacterRegion::Head, CharacterRegion::Face,
                         CharacterRegion::LeftEye, CharacterRegion::RightEye,
                         CharacterRegion::LeftEar, CharacterRegion::RightEar,
                         CharacterRegion::Mouth, CharacterRegion::Nose}) {
                    dirty |= characterRegionBit(r);
                }
            }
            if (feetChanged) {
                for (CharacterRegion r : {
                         CharacterRegion::LeftFoot, CharacterRegion::RightFoot,
                         CharacterRegion::LeftFootToes,
                         CharacterRegion::RightFootToes}) {
                    dirty |= characterRegionBit(r);
                }
            }
            if (dirty != 0) humanCharacterController_.commitAnatomyEdit(dirty);
            if (hairChanged) humanCharacterController_.commitHairMaterialEdit();
            humanCharacterAppliedSkinEnvKey_ = key;
        }
        if (const char* value = envValue("VULKAN_HUMAN_ANATOMY_KEY_DIR")) {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            if (std::sscanf(value, "%f,%f,%f", &x, &y, &z) == 3) {
                glm::vec3 dir(x, y, z);
                if (glm::length(dir) > 1.0e-4f) {
                    setAnatomyKeyDirOverride(true, dir);
                }
            }
        }
    }
    std::string modeKey;
    if (sweepActive) {
        modeKey = humanCharacterAppliedModeKey_;
    } else if (const char* env = std::getenv("VULKAN_HUMAN_ANATOMY_MODE");
        env && *env) {
        CharacterVisualizationMode mode;
        if (characterVisualizationModeFromKey(env, mode))
            modeKey = characterVisualizationModeKey(mode);
    } else if (document) {
        modeKey =
            HumanAnatomyValidationProject::visualizationModeFromDocument(document);
    }
    if (!sweepActive && !modeKey.empty() &&
        modeKey != humanCharacterAppliedModeKey_) {
        CharacterVisualizationMode mode;
        if (characterVisualizationModeFromKey(modeKey.c_str(), mode)) {
            if (!sweepActive) {
                if (const char* isolate = std::getenv(
                        "VULKAN_HUMAN_ANATOMY_ISOLATE");
                    isolate && *isolate)
                    humanCharacterController_.editProfile()
                        .isolatedConnectiveStructure = isolate;
            }
            humanCharacterController_.setVisualizationMode(mode);
            humanCharacterAppliedModeKey_ = modeKey;
        }
    }
    if (!humanCharacterCameraInitialized_) {
        std::string viewKey;
        if (const char* env = std::getenv("VULKAN_HUMAN_ANATOMY_VIEW");
            env && *env) {
            viewKey = env;
        } else if (document) {
            viewKey =
                HumanAnatomyValidationProject::defaultViewFromDocument(document);
        }
        if (!viewKey.empty())
            humanCharacterController_.setValidationCamera(viewKey);
        humanCharacterAppliedCameraIndex_ =
            humanCharacterController_.validationCameraIndex();
        humanCharacterCameraInitialized_ = true;
    }
}

void MyApp::applyHumanCharacterValidationCamera() {
    if (!humanCharacterController_.configured()) return;
    const auto& cameras = humanCharacterController_.validationCameras();
    if (cameras.empty()) return;
    std::string viewKey;
    if (const char* env = std::getenv("VULKAN_HUMAN_ANATOMY_VIEW");
        env && *env) {
        viewKey = env;
    } else if (!humanCharacterDefaultViewCameraApplied_) {
        const scene::SceneType* activeType =
            sceneManager_ ? sceneManager_->activeType() : nullptr;
        if (activeType &&
            activeType->id == HumanAnatomyValidationProject::kSceneTypeId) {
            const int index = std::clamp(
                humanCharacterController_.validationCameraIndex(), 0,
                static_cast<int>(cameras.size()) - 1);
            viewKey = cameras[static_cast<size_t>(index)].key;
        }
    }
    if (viewKey.empty()) {
        const int index = humanCharacterController_.validationCameraIndex();
        if (index != humanCharacterAppliedCameraIndex_ && index >= 0 &&
            index < static_cast<int>(cameras.size())) {
            viewKey = cameras[static_cast<size_t>(index)].key;
        }
    }
    if (viewKey.empty() || viewKey == humanCharacterAppliedViewKey_) return;
    const CharacterValidationCamera* view = nullptr;
    for (const CharacterValidationCamera& validationCamera : cameras) {
        if (validationCamera.key == viewKey) {
            view = &validationCamera;
            break;
        }
    }
    if (!view) {
        humanCharacterAppliedViewKey_ = viewKey;
        return;
    }
    if (!humanCharacterController_.setValidationCamera(viewKey)) return;
    const glm::quat orientation =
        HumanAnatomyValidationProject::lookAtOrientation(view->position,
                                                         view->target);
    camera.setPose(view->position, orientation);
    animationFovOverride_ = view->fovDeg;
    humanCharacterAppliedViewKey_ = viewKey;
    humanCharacterAppliedCameraIndex_ =
        humanCharacterController_.validationCameraIndex();
    humanCharacterDefaultViewCameraApplied_ = true;
    std::cout << "[HumanCharacter] validation camera key=\"" << view->key
              << "\" position=(" << view->position.x << ", "
              << view->position.y << ", " << view->position.z << ") fov="
              << view->fovDeg << std::endl;
}

void MyApp::syncClothesLabRuntime(const SceneDocument* document,
                                   float sceneTimeSeconds,
                                   bool beforeCharacterUpdate) {
    if (!document) return;
    if (!beforeCharacterUpdate) {
        if (!clothesLabController_.configured()) return;
        const CharacterSkeleton& skeleton =
            humanCharacterController_.character().skeleton();
        const BodyProportions& proportions =
            humanCharacterController_.anatomyProfile().proportions;
        std::string error;
        if (!clothesLabController_.updateBodyFromRestPose(skeleton,
                                                          proportions,
                                                          &error)) {
            std::cerr << "[ClothesLab] body sync failed: " << error << "\n";
            return;
        }
        if (!clothesLabController_.updatePose(
                skeleton, humanCharacterController_.character().pose(),
                &error, nullptr)) {
            std::cerr << "[ClothesLab] pose sync failed: " << error << "\n";
            return;
        }
        if (!clothesLabController_.composeRender(
                humanCharacterController_.bodies(),
                humanCharacterController_.characterSdfWords(), &error)) {
            std::cerr << "[ClothesLab] render pack failed: " << error << "\n";
        } else if (!clothesLabStatsLogged_ &&
                   clothesLabController_.renderReady()) {
            const ClothesLabRenderStats& stats =
                clothesLabController_.renderStats();
            std::cout << "[ClothesLab] renderPack baseBodies="
                      << stats.baseBodyCount << " garmentBodies="
                      << stats.garmentBodyCount << " previewBodies="
                      << stats.previewBodyCount << " primitives="
                      << stats.primitiveCount << " fabricRecords="
                      << stats.fabricRecordCount << " words="
                      << stats.wordCount << " baseBytes="
                      << stats.baseBodyBytes << " garmentBytes="
                      << stats.garmentBodyBytes << " wordBytes="
                      << stats.wordBytes << " skipped="
                      << stats.skippedInstanceCount << " correctedSamples="
                      << clothesLabController_.runtime()
                             .lastCorrectedSampleCount()
                      << " packMs=" << stats.packMilliseconds << std::endl;
            clothesLabStatsLogged_ = true;
        }
        return;
    }
    if (!clothesLabController_.configured() ||
        clothesLabConfiguredDocument_ != document) {
        const geojson::Value* clothesConfig = document->configObject("clothesLab");
        auto configString = [&](const char* key,
                                const std::string& fallback) {
            if (!clothesConfig) return fallback;
            const geojson::Value* value = clothesConfig->find(key);
            if (!value) return fallback;
            const std::string* text = value->asString();
            return (text && !text->empty()) ? *text : fallback;
        };
        const char* outfitEnv =
            std::getenv("VULKAN_CLOTHES_CAPTURE_OUTFIT");
        const std::string defaultOutfit =
            (outfitEnv && *outfitEnv)
                ? std::string(outfitEnv)
                : configString("defaultOutfit", "outfit.casual");
        const std::string outfitDirectory = configString("outfitDirectory",
                                                         "assets/outfits");
        std::string error;
        if (!clothesLabController_.configure(defaultOutfit, outfitDirectory,
                                             &error)) {
            std::cerr << "[ClothesLab] configuration failed: " << error
                      << "\n";
            return;
        }
        // Narrow headless validation/capture overrides. They drive the same
        // controller/runtime paths as the workspace UI and never affect runs
        // without the environment variables.
        if (const char* garments =
                std::getenv("VULKAN_CLOTHES_CAPTURE_GARMENTS");
            garments && *garments) {
            clothesLabController_.clearOutfit();
            std::string list(garments);
            size_t start = 0;
            while (start <= list.size()) {
                const size_t comma = list.find(',', start);
                const std::string id = list.substr(
                    start, comma == std::string::npos
                               ? std::string::npos : comma - start);
                if (!id.empty()) {
                    clothesLabController_.selectCatalogueEntry(id);
                    std::string equipError;
                    if (!clothesLabController_.equipSelected(true,
                                                             &equipError)) {
                        std::cerr << "[ClothesLab] capture outfit garment '"
                                  << id << "' failed: " << equipError << "\n";
                    }
                }
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
        }
        if (const char* fitEnv = std::getenv("VULKAN_CLOTHES_CAPTURE_FIT");
            fitEnv && *fitEnv) {
            GarmentFitProfile profile;
            if (garmentFitProfileFromKey(fitEnv, profile)) {
                for (const GarmentInstanceConfig& config :
                     clothesLabController_.runtime().instances()) {
                    std::string fitError;
                    if (!clothesLabController_.runtime().setFitProfile(
                            config.instanceId, profile, &fitError)) {
                        std::cerr << "[ClothesLab] capture fit failed: "
                                  << fitError << "\n";
                    }
                }
                std::string fitAllError;
                (void)clothesLabController_.runtime().fitAll(&fitAllError);
            }
        }
        if (const char* layerEnv =
                std::getenv("VULKAN_CLOTHES_CAPTURE_LAYER_MODE");
            layerEnv && *layerEnv) {
            ClothesLabLayerMode mode;
            if (clothesLabLayerModeFromKey(layerEnv, mode))
                clothesLabController_.setLayerMode(mode);
        }
        if (const char* displayEnv =
                std::getenv("VULKAN_CLOTHES_CAPTURE_DISPLAY_MODE");
            displayEnv && *displayEnv) {
            ClothesLabDisplayMode mode;
            if (clothesLabDisplayModeFromKey(displayEnv, mode))
                clothesLabController_.setDisplayMode(mode);
        }
        if (const char* lodEnv = std::getenv("VULKAN_CLOTHES_CAPTURE_DETAIL_LOD");
            lodEnv && *lodEnv) {
            GarmentDetailLod lod;
            if (garmentDetailLodFromKey(lodEnv, lod)) {
                std::string lodError;
                (void)clothesLabController_.setDetailLod(lod, &lodError);
            }
        }
        if (const char* cameraEnv =
                std::getenv("VULKAN_CLOTHES_CAPTURE_CAMERA");
            cameraEnv && *cameraEnv) {
            ClothesLabCameraView view;
            if (clothesLabCameraViewFromKey(cameraEnv, view))
                clothesLabController_.requestCameraView(view);
        }
        if (const char* animationEnv =
                std::getenv("VULKAN_CLOTHES_CAPTURE_ANIMATION");
            animationEnv && *animationEnv) {
            ClothesLabAnimationPreset preset;
            if (clothesLabAnimationPresetFromKey(animationEnv, preset))
                clothesLabController_.setAnimationPreset(preset);
        }
        if (const char* rotationEnv =
                std::getenv("VULKAN_CLOTHES_CAPTURE_ROTATION");
            rotationEnv && *rotationEnv) {
            clothesLabController_.setCharacterRotationDeg(
                static_cast<float>(std::atof(rotationEnv)));
        }
        clothesLabConfiguredDocument_ = document;
        clothesLabCameraInitialized_ = false;
        clothesLabAppliedCameraSerial_ = 0u;
        clothesLabHasSceneTime_ = false;
        clothesLabStatsLogged_ = false;
        std::cout << "[ClothesLab] configured catalogue="
                  << clothesLabController_.catalogue().size()
                  << " outfits=" << clothesLabController_.outfitLibrary().size()
                  << " equipped="
                  << clothesLabController_.runtime().instances().size()
                  << " defaultOutfit=" << defaultOutfit
                  << " directory=" << outfitDirectory << std::endl;
    }
    float deltaSeconds = 0.0f;
    if (clothesLabHasSceneTime_) {
        deltaSeconds = sceneTimeSeconds - clothesLabLastSceneTime_;
        if (!(deltaSeconds > 0.0f) || deltaSeconds > 0.25f) deltaSeconds = 0.0f;
    }
    clothesLabLastSceneTime_ = sceneTimeSeconds;
    clothesLabHasSceneTime_ = true;
    if (activeSceneIsClothesLabShowcase()) {
        double showcaseDuration = 4.0;
        if (const char* autotest = std::getenv("VULKAN_ANIMATION_AUTOTEST");
            autotest && ClothesLabShowcaseProject::isExtendedMode(autotest))
            showcaseDuration = 8.0;
        if (std::abs(clothesLabController_.showcaseDuration() -
                     showcaseDuration) > 1.0e-4)
            clothesLabController_.setShowcaseDuration(showcaseDuration);
        std::string showcaseError;
        if (!clothesLabController_.applyShowcaseStateAtTime(
                static_cast<double>(sceneTimeSeconds), &showcaseError)) {
            std::cerr << "[ClothesLab] showcase state failed: "
                      << showcaseError << "\n";
        }
    } else if (clothesLabController_.showcasePlaying()) {
        clothesLabController_.advanceShowcase(deltaSeconds);
    }
    clothesLabController_.advanceAnimation(deltaSeconds);

    if (!humanCharacterController_.configured()) return;
    SkeletonPose previewPose;
    clothesLabController_.computePreviewPose(
        humanCharacterController_.character().skeleton(),
        humanCharacterController_.character().pose(),
        clothesLabController_.animationTime(), previewPose);
    if (const char* poseEnv = std::getenv("VULKAN_CLOTHES_CAPTURE_POSE");
        poseEnv && *poseEnv) {
        PosePreset preset;
        if (posePresetFromKey(poseEnv, preset)) {
            PosePresetCatalogue::apply(preset, previewPose);
        }
    }
    SkeletonPose& livePose = humanCharacterController_.character().pose();
    bool differs = glm::distance(livePose.rootPosition,
                                 previewPose.rootPosition) > 1.0e-5f ||
                   std::abs(glm::dot(livePose.rootRotation,
                                     previewPose.rootRotation)) < 0.999999f;
    for (size_t i = 0; i < kCharacterBoneCount && !differs; ++i) {
        const float parallelism = std::abs(glm::dot(
            livePose.localRotations[i], previewPose.localRotations[i]));
        if (parallelism < 0.999999f ||
            glm::distance(livePose.localOffsets[i],
                          previewPose.localOffsets[i]) > 1.0e-5f)
            differs = true;
    }
    if (differs) {
        livePose = previewPose;
        humanCharacterController_.commitPoseEdit();
    }
}

void MyApp::applyClothesLabCamera() {
    if (!activeSceneIsClothesLab() || !clothesLabController_.configured())
        return;
    const uint32_t serial = clothesLabController_.cameraRequestSerial();
    if (clothesLabCameraInitialized_ &&
        clothesLabAppliedCameraSerial_ == serial)
        return;
    glm::vec3 position(2.3f, 1.38f, 2.55f);
    glm::vec3 target(0.0f, 0.98f, 0.0f);
    float fov = 42.0f;
    switch (clothesLabController_.cameraView()) {
        case ClothesLabCameraView::ThreeQuarter:
            position = glm::vec3(2.25f, 1.36f, 2.55f);
            target = glm::vec3(0.0f, 0.96f, 0.0f);
            fov = 42.0f;
            break;
        case ClothesLabCameraView::Front:
            position = glm::vec3(0.0f, 1.10f, 3.35f);
            target = glm::vec3(0.0f, 0.95f, 0.0f);
            fov = 42.0f;
            break;
        case ClothesLabCameraView::Side:
            position = glm::vec3(3.35f, 1.10f, 0.0f);
            target = glm::vec3(0.0f, 0.95f, 0.0f);
            fov = 42.0f;
            break;
        case ClothesLabCameraView::Rear:
            position = glm::vec3(0.0f, 1.10f, -3.35f);
            target = glm::vec3(0.0f, 0.95f, 0.0f);
            fov = 42.0f;
            break;
        case ClothesLabCameraView::CloseUpTorso:
            position = glm::vec3(0.78f, 1.33f, 1.28f);
            target = glm::vec3(0.0f, 1.24f, 0.0f);
            fov = 36.0f;
            break;
        case ClothesLabCameraView::CloseUpWaist:
            position = glm::vec3(0.86f, 1.05f, 1.02f);
            target = glm::vec3(0.0f, 0.98f, 0.0f);
            fov = 36.0f;
            break;
        case ClothesLabCameraView::CloseUpFeet:
            position = glm::vec3(0.72f, 0.36f, 0.95f);
            target = glm::vec3(0.0f, 0.12f, 0.0f);
            fov = 36.0f;
            break;
        case ClothesLabCameraView::Count:
            break;
    }
    camera.setPose(position,
                   HumanAnatomyValidationProject::lookAtOrientation(position,
                                                                   target));
    animationFovOverride_ = fov;
    clothesLabAppliedCameraSerial_ = serial;
    clothesLabCameraInitialized_ = true;
    std::cout << "[ClothesLab] camera view="
              << clothesLabCameraViewKey(clothesLabController_.cameraView())
              << std::endl;
}

bool MyApp::activeSceneIsVehicleLab() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    if (!type) return false;
    if (type->id == scene::kVehicleLabType) return true;
    if (!type->document) return false;
    return type->document->configObject("vehicle") != nullptr ||
           type->document->configObject("vehicleLibrary") != nullptr;
}

void MyApp::focusVehicleLabSelected(const glm::vec3& target, float radius) {
    const glm::vec3 forward = camera.getForward();
    const float distance = std::max(radius * 3.2f, 1.0f);
    applyVehicleLabView(target - forward * distance, target);
}

void MyApp::applyVehicleLabView(const glm::vec3& position,
                                const glm::vec3& target) {
    glm::vec3 delta = target - position;
    const float length = glm::length(delta);
    if (length < 1.0e-4f) return;
    delta /= length;
    const float yawDeg = glm::degrees(std::atan2(-delta.x, -delta.z));
    const float pitchDeg =
        glm::degrees(std::asin(std::clamp(delta.y, -1.0f, 1.0f)));
    camera.setPose(position, Transformation::getRotation(yawDeg, pitchDeg, 0.0f));
}

bool MyApp::applyVehicleLabScenario(const std::string& scenario,
                                    std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    auto trimText = [](const std::string& text) {
        size_t begin = 0;
        size_t end = text.size();
        while (begin < end && (text[begin] == ' ' || text[begin] == '\t'))
            ++begin;
        while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t'))
            --end;
        return text.substr(begin, end - begin);
    };
    auto normalizedKey = [](const std::string& text) {
        std::string out;
        for (unsigned char c : text) {
            if (c >= 'A' && c <= 'Z')
                out.push_back(static_cast<char>(c - 'A' + 'a'));
            else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
                out.push_back(static_cast<char>(c));
        }
        return out;
    };
    size_t start = 0;
    while (start <= scenario.size()) {
        const size_t end = scenario.find(';', start);
        const std::string item = trimText(
            scenario.substr(start, end == std::string::npos
                                       ? std::string::npos
                                       : end - start));
        if (!item.empty()) {
            const size_t equals = item.find('=');
            const std::string key =
                normalizedKey(item.substr(0, equals));
            const std::string value = equals == std::string::npos
                                          ? std::string()
                                          : trimText(item.substr(equals + 1));
            if (key == "view") {
                VehicleLabController::ViewPreset preset =
                    VehicleLabController::ViewPreset::Front;
                if (!VehicleLabController::viewPresetFromName(value, preset))
                    return fail("unknown view preset: " + value);
                glm::vec3 position(0.0f), target(0.0f);
                if (!vehicleLabController_.viewPresetPose(preset, position,
                                                          target))
                    return fail("no active vehicle for view preset");
                applyVehicleLabView(position, target);
            } else {
                int widgetSection = -1;
                std::string itemError;
                if (!vehicleLabController_.applyScenario(item, &itemError,
                                                         &widgetSection))
                    return fail(itemError);
                if (widgetSection >= 0 && vehicleLabWidget)
                    vehicleLabWidget->setSection(widgetSection);
            }
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    if (error) error->clear();
    std::cout << "[VehicleLab] scenario applied: " << scenario << std::endl;
    return true;
}

namespace {
uint64_t vehicleHashMix(uint64_t hash, uint64_t value) {
    hash ^= value + 0x9e3779b97f4a7c15ull + (hash << 6u) + (hash >> 2u);
    return hash;
}
uint64_t vehicleHashFloat(uint64_t hash, float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return vehicleHashMix(hash, bits);
}
uint64_t vehicleHashString(uint64_t hash, const std::string& text) {
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return vehicleHashMix(hash, 0xffu);
}
} // namespace

uint64_t MyApp::vehicleLabGeometryHash() const {
    uint64_t h = 1469598103934665603ull;
    h = vehicleHashMix(h, vehicleLabController_.instanceCount());
    for (size_t i = 0; i < vehicleLabController_.instanceCount(); ++i) {
        const auto* inst = vehicleLabController_.instance(i);
        if (!inst) continue;
        h = vehicleHashString(h, inst->assembly.definitionId());
        h = vehicleHashMix(h, inst->preview ? 1u : 0u);
        h = vehicleHashFloat(h, inst->placementPosition.x);
        h = vehicleHashFloat(h, inst->placementPosition.y);
        h = vehicleHashFloat(h, inst->placementPosition.z);
        h = vehicleHashFloat(h, inst->placementYawDeg);
        h = vehicleHashFloat(h, inst->assembly.boundsMin().x);
        h = vehicleHashFloat(h, inst->assembly.boundsMin().y);
        h = vehicleHashFloat(h, inst->assembly.boundsMin().z);
        h = vehicleHashFloat(h, inst->assembly.boundsLength());
        h = vehicleHashMix(h, inst->assembly.materials().size());
        for (const VehicleMaterial& m : inst->assembly.materials())
            h = vehicleHashString(h, m.name);
        for (size_t c = 0; c < inst->assembly.componentCount(); ++c) {
            const VehicleComponent* comp = inst->assembly.component(c);
            if (!comp) continue;
            h = vehicleHashString(h, comp->id);
            h = vehicleHashString(h, comp->parent);
            h = vehicleHashString(h, comp->material);
            h = vehicleHashString(h, comp->slot);
            h = vehicleHashString(h, comp->part);
            h = vehicleHashMix(h, comp->isGroup() ? 1u : 0u);
            h = vehicleHashMix(h, comp->visible ? 1u : 0u);
            h = vehicleHashMix(h, comp->enabled ? 1u : 0u);
            for (int k = 0; k < 3; ++k) {
                h = vehicleHashFloat(h, comp->position[k]);
                h = vehicleHashFloat(h, comp->rotationDeg[k]);
                h = vehicleHashFloat(h, comp->scale[k]);
                h = vehicleHashFloat(h, comp->pivot[k]);
                h = vehicleHashFloat(h, comp->pivotAxis[k]);
            }
            h = vehicleHashMix(h, comp->hasPivot ? 1u : 0u);
            h = vehicleHashFloat(h, comp->tile);
            if (!comp->isGroup())
                h = vehicleHashMix(h, comp->geometry.contentHash());
        }
    }
    return h;
}

uint64_t MyApp::vehicleLabMaterialHash() const {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < vehicleLabController_.instanceCount(); ++i) {
        const auto* inst = vehicleLabController_.instance(i);
        if (!inst) continue;
        for (const VehicleMaterial& m : inst->assembly.materials()) {
            h = vehicleHashString(h, m.name);
            for (int k = 0; k < 3; ++k) {
                h = vehicleHashFloat(h, m.albedo[k]);
                h = vehicleHashFloat(h, m.emission[k]);
                h = vehicleHashFloat(h, m.hsv[k]);
            }
            h = vehicleHashFloat(h, m.roughness);
            h = vehicleHashFloat(h, m.metallic);
            h = vehicleHashFloat(h, m.clearcoat);
            h = vehicleHashFloat(h, m.clearcoatRoughness);
            h = vehicleHashFloat(h, m.ior);
            h = vehicleHashFloat(h, m.transmission);
            h = vehicleHashFloat(h, m.thickness);
            h = vehicleHashFloat(h, m.microVariation);
            h = vehicleHashFloat(h, m.emissionIntensity);
            h = vehicleHashMix(h, m.emissive ? 1u : 0u);
        }
    }
    return h;
}

bool MyApp::uploadVehicleLabMaterials(
    std::vector<uint32_t>* instanceBaseOut,
    std::vector<std::vector<uint32_t>>* instanceSlotsOut) {
    if (instanceBaseOut) instanceBaseOut->assign(
        vehicleLabController_.instanceCount(), UINT32_MAX);
    if (instanceSlotsOut) {
        instanceSlotsOut->assign(vehicleLabController_.instanceCount(), {});
    }
    if (materials.size() < static_cast<size_t>(kAutomotiveMaterialLimit)) {
        std::cerr << "[VehicleLab] material table smaller than automotive range ("
                  << materials.size() << " < " << kAutomotiveMaterialLimit << ")\n";
        return false;
    }
    // Deduplicate identical automotive material records across all vehicle
    // instances so a seven-vehicle lineup fits the 256-slot dynamic range:
    // 7 built-ins share 63 unique records instead of 266.
    auto sameVec3 = [](const glm::vec3& a, const glm::vec3& b) {
        return a.x == b.x && a.y == b.y && a.z == b.z;
    };
    auto sameAutomotive = [&sameVec3](const VehicleMaterial& a,
                                      const VehicleMaterial& b) {
        return a.procedural == b.procedural && a.base == b.base &&
               sameVec3(a.hsv, b.hsv) && a.painterScale == b.painterScale &&
               sameVec3(a.albedo, b.albedo) && a.roughness == b.roughness &&
               a.metallic == b.metallic && a.clearcoat == b.clearcoat &&
               a.clearcoatRoughness == b.clearcoatRoughness &&
               a.ior == b.ior && a.transmission == b.transmission &&
               a.thickness == b.thickness &&
               a.microVariation == b.microVariation &&
               sameVec3(a.emission, b.emission) &&
               a.emissionIntensity == b.emissionIntensity &&
               a.emissive == b.emissive;
    };
    std::vector<VehicleMaterial> uniqueMaterials;
    uint32_t nextSlot = 0;
    for (size_t i = 0; i < vehicleLabController_.instanceCount(); ++i) {
        const auto* inst = vehicleLabController_.instance(i);
        if (!inst) continue;
        const auto& instanceMaterials = inst->assembly.materials();
        if (instanceBaseOut) {
            (*instanceBaseOut)[i] = nextSlot;
        }
        if (instanceSlotsOut) {
            (*instanceSlotsOut)[i].reserve(instanceMaterials.size());
        }
        for (const VehicleMaterial& material : instanceMaterials) {
            size_t uniqueIndex = uniqueMaterials.size();
            for (size_t u = 0; u < uniqueMaterials.size(); ++u) {
                if (sameAutomotive(uniqueMaterials[u], material)) {
                    uniqueIndex = u;
                    break;
                }
            }
            if (uniqueIndex == uniqueMaterials.size()) {
                if (nextSlot >= kVehicleMaterialCount) {
                    std::cerr << "[VehicleLab] vehicle material slots exhausted ("
                              << nextSlot + 1 << " > "
                              << kVehicleMaterialCount << ")\n";
                    return false;
                }
                uniqueMaterials.push_back(material);
                const uint32_t slot = static_cast<uint32_t>(kVehicleMaterialBase) +
                                      nextSlot++;
                MaterialProperties props;
                props.surfaceMappingMode = SurfaceMappingMode::Triplanar;
                props.mappingMode = false;
                props.kind = MaterialKind::Texture;
                props.textureIndex = 7;
                props.ambientFactor = 0.30f;
                props.specularStrength = 1.0f;
                props.shininess = 64.0f;
                props.roughnessFactor = 1.0f;
                props.aoFactor = 1.0f;
                props.useAO = true;
                props.reflectionStrength = 1.0f;
                props.surfaceOpacity = 1.0f;
                props.automotive = material.toAutomotiveParams();
                materials[slot] = props;
                materialManager.update(slot, props, this);
            }
            // Unique material records are packed contiguously from slot 0,
            // so the unique index is the absolute offset in the table.
            if (instanceSlotsOut) {
                (*instanceSlotsOut)[i].push_back(
                    static_cast<uint32_t>(kVehicleMaterialBase) +
                    static_cast<uint32_t>(uniqueIndex));
            }
        }
    }
    return true;
}

bool MyApp::stampVehicleLabLayer() {
    if (!world || useRemote || vehicleLabController_.instanceCount() == 0)
        return false;
    auto stampStart = std::chrono::steady_clock::now();
    const uint64_t geometryHash = vehicleLabGeometryHash();
    const uint64_t materialHash = vehicleLabMaterialHash();
    const float adaptiveOverride = vehicleLabController_.adaptiveDistanceOverride();
    std::vector<uint32_t> instanceMaterialBase;
    std::vector<std::vector<uint32_t>> instanceMaterialSlots;
    if (!uploadVehicleLabMaterials(&instanceMaterialBase,
                                   &instanceMaterialSlots))
        return false;
    if (vehicleLabStampValid_ && geometryHash == vehicleLabStampedGeometryHash_ &&
        adaptiveOverride == vehicleLabStampedAdaptive_) {
        // Material-only edit (paint/roughness/clearcoat/glass): the octree
        // stores only compact material slot indices, so updating the shared
        // material table is sufficient. No restamp, no table rebuild.
        vehicleLabStampedMaterialHash_ = materialHash;
        const double ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - stampStart).count();
        std::cout << "[VehicleLab] materials updated (no restamp) in "
                  << ms << " ms" << std::endl;
        return true;
    }
    Scene& scene = world->activeScene();
    Layer* vehicleLayer = nullptr;
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        Layer* layer = scene.layerAt(i);
        if (layer && layer->name() == "Vehicle" && layer->octree()) {
            vehicleLayer = layer;
            break;
        }
    }
    if (!vehicleLayer) return false;
    glm::vec3 rootMin(-4.0f, -1.0f, -4.0f);
    float rootLength = 10.0f;
    bool haveBounds = false;
    glm::vec3 unionMin(0.0f);
    glm::vec3 unionMax(0.0f);
    for (size_t i = 0; i < vehicleLabController_.instanceCount(); ++i) {
        const auto* vehicleInstance = vehicleLabController_.instance(i);
        if (!vehicleInstance) continue;
        const glm::vec3 boundsMin = vehicleInstance->assembly.boundsMin();
        const float boundsLength = vehicleInstance->assembly.boundsLength();
        glm::mat4 placement = glm::translate(
            glm::mat4(1.0f), vehicleInstance->placementPosition);
        placement = glm::rotate(
            placement, glm::radians(vehicleInstance->placementYawDeg),
            glm::vec3(0.0f, 1.0f, 0.0f));
        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec3 local = boundsMin +
                glm::vec3((corner & 1) ? boundsLength : 0.0f,
                          (corner & 2) ? boundsLength : 0.0f,
                          (corner & 4) ? boundsLength : 0.0f);
            const glm::vec3 worldCorner =
                glm::vec3(placement * glm::vec4(local, 1.0f));
            if (!haveBounds) {
                unionMin = worldCorner;
                unionMax = worldCorner;
                haveBounds = true;
            } else {
                unionMin = glm::min(unionMin, worldCorner);
                unionMax = glm::max(unionMax, worldCorner);
            }
        }
    }
    if (haveBounds) {
        const glm::vec3 extent = unionMax - unionMin;
        rootMin = unionMin;
        rootLength = std::max(extent.x, std::max(extent.y, extent.z));
        if (!(rootLength > 0.0f)) rootLength = 1.0f;
    }
    float painterScale = 1.0f;
    const SceneDocument* document = vehicleLabConfiguredDocument_;
    if (document) painterScale = document->configFloat("painterScale", 1.0f);

    // Adaptive detail: continuous camera-distance function with bounded
    // per-component hysteresis. Headless scenarios may override the distance.
    glm::vec3 focusCenter(0.0f);
    float focusRadius = 1.0f;
    if (vehicleLabController_.vehicleBounds(focusCenter, focusRadius)) {
        const float distance = glm::length(camera.getPosition() - focusCenter);
        vehicleLabAdaptiveDetail_.setEnabled(true);
        vehicleLabAdaptiveDetail_.setCameraDistance(
            vehicleLabController_.adaptiveDistanceOverride() >= 0.0f
                ? vehicleLabController_.adaptiveDistanceOverride()
                : distance);
    }

    waitForRaymarchBuild();
    Octree& tree = *vehicleLayer->octree();
    bool resetRoot = true;
    size_t stampedTotal = 0;
    size_t adaptedTotal = 0;
    for (size_t i = 0; i < vehicleLabController_.instanceCount(); ++i) {
        const auto* vehicleInstance = vehicleLabController_.instance(i);
        if (!vehicleInstance) continue;
        glm::mat4 placement = glm::translate(
            glm::mat4(1.0f), vehicleInstance->placementPosition);
        placement = glm::rotate(placement, glm::radians(vehicleInstance->placementYawDeg),
                                glm::vec3(0.0f, 1.0f, 0.0f));
        VehicleOctreeStamper::Stats stats;
        VehicleOctreeStamper::Options options;
        options.materialSlotBase = static_cast<int>(kVehicleMaterialBase) +
            static_cast<int>(instanceMaterialBase[i]);
        if (i < instanceMaterialSlots.size() &&
            !instanceMaterialSlots[i].empty()) {
            options.materialSlots = &instanceMaterialSlots[i];
        }
        options.cache = &vehicleLabStampCache_;
        options.adaptive = &vehicleLabAdaptiveDetail_;
        std::string error;
        if (!VehicleOctreeStamper::stamp(
                vehicleInstance->assembly, tree, rootMin, rootLength, painterScale,
                0.02f, placement, resetRoot, &stats, &error, &options)) {
            std::cerr << "[VehicleLab] stamp failed: " << error << std::endl;
            return false;
        }
        resetRoot = false;
        stampedTotal += stats.stamped;
        adaptedTotal += stats.adaptiveAdjusted;
    }
    if (resetRoot) return false;
    vehicleLabStampedGeometryHash_ = geometryHash;
    vehicleLabStampedMaterialHash_ = materialHash;
    vehicleLabStampedAdaptive_ = adaptiveOverride;
    vehicleLabStampValid_ = true;
    const double stampMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - stampStart).count();
    const VehicleStampCache::Stats cacheStats = vehicleLabStampCache_.stats();
    markRaymarchWholeLayerDirty(vehicleLayer->id());
    raymarchDirty_ = true;
    raymarchDirtyTime_ = 1.0f;
    std::cout << "[VehicleLab] stamped " << stampedTotal
              << " components into layer '" << vehicleLayer->name() << "'"
              << " in " << stampMs << " ms"
              << " cache[hits=" << cacheStats.hits
              << " misses=" << cacheStats.misses
              << " entries=" << cacheStats.entries
              << " bytes=" << cacheStats.bytes << "]"
              << " adaptive=" << adaptedTotal
              << " distance=" << vehicleLabAdaptiveDetail_.cameraDistance()
              << std::endl;
    return true;
}

void MyApp::syncVehicleLabRuntime(float deltaTimeSeconds) {
    const SceneDocument* document = nullptr;
    if (sceneManager_ && sceneManager_->tabCount() > 0) {
        const scene::SceneType* type = sceneManager_->activeType();
        if (type && type->document) document = type->document.get();
    }
    const bool active = activeSceneIsVehicleLab();
    if (sceneRenderer && sceneRenderer->octreeRaymarchRenderer)
        sceneRenderer->octreeRaymarchRenderer->setVehicleCompactFlatShader(active);
    if (vehicleLabWidget) vehicleLabWidget->setAvailable(active);
    if (!active) {
        if (vehicleLabController_.configured()) {
            vehicleLabController_.clear();
            vehicleLabConfiguredDocument_ = nullptr;
            vehicleLabStampedDocument_ = nullptr;
            vehicleLabStampedRevision_ = 0;
            vehicleLabStampValid_ = false;
            vehicleLabStampedAdaptive_ = -1.0f;
            vehicleLabScenarioApplied_ = false;
        }
        return;
    }
    if (!document) return;
    if (!vehicleLabController_.configured() ||
        vehicleLabConfiguredDocument_ != document) {
        if (!vehicleLabController_.configure(document->sceneConfiguration)) {
            std::cerr << "[VehicleLab] configuration failed: "
                      << vehicleLabController_.error() << std::endl;
            return;
        }
        vehicleLabConfiguredDocument_ = document;
        vehicleLabStampedDocument_ = document;
        vehicleLabStampedRevision_ = 0;
        vehicleLabStampValid_ = false;
        vehicleLabStampedAdaptive_ = -1.0f;
        vehicleLabScenarioApplied_ = false;
        if (!vehicleLabAutoShown_ && vehicleLabWidget) {
            vehicleLabAutoShown_ = true;
            vehicleLabWidget->show();
        }
        std::cout << "[VehicleLab] configured instances="
                  << vehicleLabController_.instanceCount() << std::endl;
        return;
    }
    if (!vehicleLabAutoShown_ && vehicleLabWidget) {
        vehicleLabAutoShown_ = true;
        vehicleLabWidget->show();
    }
    if (!vehicleLabScenarioApplied_) {
        vehicleLabScenarioApplied_ = true;
        if (const char* scenario = std::getenv("VULKAN_VEHICLE_LAB_SCENARIO");
            scenario && *scenario) {
            std::string scenarioError;
            if (!applyVehicleLabScenario(scenario, &scenarioError))
                std::cerr << "[VehicleLab] scenario failed: " << scenarioError
                          << std::endl;
        }
    }
    vehicleLabController_.update(deltaTimeSeconds);
    if (!world || useRemote || sceneContentLoading() || !sceneContentReady())
        return;
    if (vehicleLabStampedDocument_ == document &&
        vehicleLabStampedRevision_ == vehicleLabController_.revision())
        return;
    if (stampVehicleLabLayer()) {
        vehicleLabStampedDocument_ = document;
        vehicleLabStampedRevision_ = vehicleLabController_.revision();
    }
}

bool MyApp::activeSceneIsCivilizationLab() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    if (!type) return false;
    if (type->id == scene::kArchitectureLabType ||
        type->id == scene::kReligiousArchitectureLabType ||
        type->id == scene::kGardenLabType ||
        type->id == scene::kAgricultureLabType)
        return true;
    if (!type->document) return false;
    return type->document->configObject("architectureLab") != nullptr ||
           type->document->configObject("religiousLab") != nullptr ||
           type->document->configObject("gardenLab") != nullptr ||
           type->document->configObject("agricultureLab") != nullptr;
}

void MyApp::applyCivilizationLabRecipe() {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return;
    if (!civilizationLabController_.configured()) return;
    scene::SceneTab& tab = sceneManager_->activeTab();
    const std::shared_ptr<const SceneDocument>& current = tab.document();
    if (!current) return;
    auto edited = std::make_shared<SceneDocument>(*current);
    civilizationLabController_.writeConfiguration(edited->sceneConfiguration);
    sceneManager_->requestReplaceDocument(edited);
    civilizationLabController_.markApplied();
    std::cout << "[CivilizationLab] recipe synchronized kind="
              << civilizationLabController_.kindName()
              << " entries=" << civilizationLabController_.entryCount()
              << " revision=" << civilizationLabController_.editRevision()
              << "; live rebuild requested" << std::endl;
}

void MyApp::applyCivilizationLabView(int mode) {
    if (!civilizationLabController_.configured()) return;
    glm::vec3 lo(0.0f), hi(1.0f);
    bool ok = false;
    if (mode == 1)
        ok = civilizationLabController_.combinedBounds(lo, hi);
    else
        ok = civilizationLabController_.selectedBounds(lo, hi);
    if (!ok) return;
    const glm::vec3 center = 0.5f * (lo + hi);
    const glm::vec3 size = glm::max(hi - lo, glm::vec3(0.5f));
    const float radius = std::max(0.5f * glm::length(size), 1.0f);
    glm::vec3 position = center;
    glm::vec3 target = center;
    if (mode == 3) {
        // Exterior/interior exploration: stand inside the selected nave near
        // its west entrance looking toward the apse/altar end.
        position = glm::vec3(center.x, lo.y + std::clamp(size.y * 0.22f, 1.4f, 3.2f),
                             lo.z + size.z * 0.16f);
        target = glm::vec3(center.x, lo.y + std::clamp(size.y * 0.20f, 1.2f, 2.4f),
                           lo.z + size.z * 0.78f);
    } else if (mode == 2) {
        position = center + glm::vec3(-0.85f, 0.45f, -1.25f) * radius * 1.45f;
        target = center + glm::vec3(0.0f, 0.1f * size.y, 0.0f);
    } else {
        position = center + glm::vec3(-0.80f, 0.65f, -1.35f) * radius * 1.55f;
        target = center;
    }
    glm::vec3 delta = target - position;
    const float length = glm::length(delta);
    if (length < 1.0e-4f) return;
    delta /= length;
    const float yawDeg = glm::degrees(std::atan2(-delta.x, -delta.z));
    const float pitchDeg =
        glm::degrees(std::asin(std::clamp(delta.y, -1.0f, 1.0f)));
    camera.setPose(position, Transformation::getRotation(yawDeg, pitchDeg, 0.0f));
    std::cout << "[CivilizationLab] camera view mode=" << mode
              << " pos=" << position.x << "," << position.y << "," << position.z
              << " target=" << target.x << "," << target.y << "," << target.z
              << std::endl;
}

void MyApp::syncCivilizationLabRuntime() {
    CivilizationLabController::Kind kind = CivilizationLabController::Kind::None;
    const SceneDocument* document = nullptr;
    if (sceneManager_ && sceneManager_->tabCount() > 0) {
        const scene::SceneType* type = sceneManager_->activeType();
        if (type) {
            if (type->id == scene::kArchitectureLabType)
                kind = CivilizationLabController::Kind::Architecture;
            else if (type->id == scene::kReligiousArchitectureLabType)
                kind = CivilizationLabController::Kind::Religious;
            else if (type->id == scene::kGardenLabType)
                kind = CivilizationLabController::Kind::Gardens;
            else if (type->id == scene::kAgricultureLabType)
                kind = CivilizationLabController::Kind::Agriculture;
            if (type->document) {
                document = type->document.get();
                if (const auto& tabDoc = sceneManager_->activeTab().document())
                    document = tabDoc.get();
            }
        }
    }
    const bool active = kind != CivilizationLabController::Kind::None;
    auto setAvailable = [](const std::shared_ptr<Widget>& widget, bool value) {
        if (widget) widget->setAvailable(value);
    };
    setAvailable(architectureLabWidget,
                 kind == CivilizationLabController::Kind::Architecture);
    setAvailable(religiousLabWidget,
                 kind == CivilizationLabController::Kind::Religious);
    setAvailable(gardenLabWidget,
                 kind == CivilizationLabController::Kind::Gardens);
    setAvailable(agricultureLabWidget,
                 kind == CivilizationLabController::Kind::Agriculture);
    if (!active || !document) {
        if (civilizationLabController_.configured())
            civilizationLabController_.clear();
        civilizationLabConfiguredDocument_ = nullptr;
        civilizationLabShownDocument_ = nullptr;
        civilizationLabAutotestApplied_ = false;
        civilizationLabAutoViewApplied_ = false;
        return;
    }
    if (!civilizationLabController_.configured() ||
        civilizationLabConfiguredDocument_ != document) {
        const size_t previousSelected = civilizationLabController_.selectedIndex();
        const auto previousKind = civilizationLabController_.kind();
        if (!civilizationLabController_.configure(document->sceneConfiguration))
            return;
        if (previousKind == civilizationLabController_.kind() &&
            previousSelected < civilizationLabController_.entryCount())
            civilizationLabController_.setSelectedIndex(previousSelected);
        if (previousKind != CivilizationLabController::Kind::None &&
            previousKind != civilizationLabController_.kind()) {
            // Direct lab-to-lab scene replacement starts a fresh one-shot
            // autotest cycle for the new lab kind.
            civilizationLabAutotestApplied_ = false;
        }
        civilizationLabConfiguredDocument_ = document;
        civilizationLabAutoViewApplied_ = false;
        std::cout << "[CivilizationLab] configured kind="
                  << civilizationLabController_.kindName()
                  << " entries=" << civilizationLabController_.entryCount()
                  << " diagnostics="
                  << civilizationLabController_.diagnosticCount() << std::endl;
    }
    if (civilizationLabShownDocument_ != document) {
        civilizationLabShownDocument_ = document;
        std::shared_ptr<Widget> activeWidget;
        switch (kind) {
            case CivilizationLabController::Kind::Architecture:
                activeWidget = architectureLabWidget; break;
            case CivilizationLabController::Kind::Religious:
                activeWidget = religiousLabWidget; break;
            case CivilizationLabController::Kind::Gardens:
                activeWidget = gardenLabWidget; break;
            case CivilizationLabController::Kind::Agriculture:
                activeWidget = agricultureLabWidget; break;
            default: break;
        }
        if (activeWidget) activeWidget->show();
        for (const auto& other : {std::static_pointer_cast<Widget>(architectureLabWidget),
                                  std::static_pointer_cast<Widget>(religiousLabWidget),
                                  std::static_pointer_cast<Widget>(gardenLabWidget),
                                  std::static_pointer_cast<Widget>(agricultureLabWidget)})
            if (other && other != activeWidget) other->hide();
    }
    if (!civilizationLabAutotestApplied_ && sceneContentReady() &&
        !sceneContentLoading()) {
        if (const char* envSeed =
                std::getenv("VULKAN_CIVILIZATION_LAB_AUTOTEST_SEED")) {
            const unsigned long long seed =
                std::strtoull(envSeed, nullptr, 10);
            bool edited = false;
            switch (kind) {
                case CivilizationLabController::Kind::Architecture:
                    if (auto* r = civilizationLabController_.architecture();
                        r && !r->entries.empty()) {
                        r->entries[civilizationLabController_.selectedIndex()].seed = seed;
                        edited = true;
                    }
                    break;
                case CivilizationLabController::Kind::Religious:
                    if (auto* r = civilizationLabController_.religious();
                        r && !r->entries.empty()) {
                        r->entries[civilizationLabController_.selectedIndex()].seed = seed;
                        edited = true;
                    }
                    break;
                case CivilizationLabController::Kind::Gardens:
                    if (auto* r = civilizationLabController_.gardens();
                        r && !r->entries.empty()) {
                        r->entries[civilizationLabController_.selectedIndex()].seed = seed;
                        edited = true;
                    }
                    break;
                case CivilizationLabController::Kind::Agriculture:
                    if (auto* r = civilizationLabController_.agriculture();
                        r && !r->entries.empty()) {
                        r->entries[civilizationLabController_.selectedIndex()].seed = seed;
                        edited = true;
                    }
                    break;
                default: break;
            }
            if (const char* compare =
                    std::getenv("VULKAN_CIVILIZATION_LAB_AUTOTEST_COMPARE");
                compare && compare[0] != '0' && compare[0] != '\0')
                civilizationLabController_.addComparisonEntry();
            if (edited) {
                civilizationLabController_.markChanged();
                civilizationLabController_.refreshDiagnostics();
                std::cout << "[CivilizationLab] autotest edit kind="
                          << civilizationLabController_.kindName()
                          << " seed=" << seed << " entries="
                          << civilizationLabController_.entryCount()
                          << std::endl;
                applyCivilizationLabRecipe();
            }
        }
        civilizationLabAutotestApplied_ = true;
    }
    if (!civilizationLabAutoViewApplied_ && sceneContentReady() &&
        !sceneContentLoading()) {
        if (const char* viewEnv = std::getenv("VULKAN_CIVILIZATION_LAB_VIEW")) {
            const int viewMode = std::clamp(std::atoi(viewEnv), 0, 3);
            applyCivilizationLabView(viewMode);
            civilizationLabAutoViewApplied_ = true;
        }
    }
}

bool MyApp::activeSceneIsBiomeText() const {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return false;
    const scene::SceneType* type = sceneManager_->activeType();
    return type != nullptr && type->id == scene::kProceduralBiomeTextType;
}

void MyApp::syncCinematicSceneRuntime(float sceneTimeSeconds) {
    // The two cinematic scenes are authored at diorama scale (metres), so
    // bladed grass must use a sub-metre tuft size instead of the 10 m default
    // used by the kilometre-scale terrain scenes. Restore the user's value
    // when leaving the cinematic scenes.
    if (sceneRenderer && sceneRenderer->vegetationRenderer) {
        const bool brick = activeSceneIsBrickText();
        const bool biome = activeSceneIsBiomeText();
        if (brick || biome) {
            if (!cinematicGrassScaleSaved_) {
                cinematicSavedBillboardScale_ =
                    sceneRenderer->vegetationRenderer->billboardScale;
                cinematicGrassScaleSaved_ = true;
            }
            sceneRenderer->vegetationRenderer->billboardScale =
                brick ? 0.9f : 0.7f;
        } else if (cinematicGrassScaleSaved_) {
            sceneRenderer->vegetationRenderer->billboardScale =
                cinematicSavedBillboardScale_;
            cinematicGrassScaleSaved_ = false;
        }
    }
    if (activeSceneIsMatrixSphere()) {
        const scene::SceneType* activeType =
            sceneManager_ ? sceneManager_->activeType() : nullptr;
        const SceneDocument* document =
            activeType && activeType->document ? activeType->document.get()
                                               : nullptr;
        if (!matrixSphereRuntime_.configured() ||
            (matrixSphereRuntime_.configuredDocument() != nullptr &&
             matrixSphereRuntime_.configuredDocument() != document)) {
            matrixSphereRuntime_.configure(document);
        }
        matrixSphereRuntime_.update(sceneTimeSeconds);
    }
    if (activeSceneHasHumanCharacter()) {
        const scene::SceneType* activeType =
            sceneManager_ ? sceneManager_->activeType() : nullptr;
        const SceneDocument* document =
            activeType && activeType->document ? activeType->document.get()
                                               : nullptr;
        if (!humanCharacterController_.configured() ||
            humanCharacterController_.configuredDocument() != document) {
            humanCharacterController_.configure(document);
            humanCharacterAppliedPoseKey_.clear();
            humanCharacterAppliedBiomechKey_.clear();
            humanCharacterAppliedModeKey_.clear();
            humanCharacterAppliedViewKey_.clear();
            humanCharacterAppliedCameraIndex_ = -1;
            humanCharacterCameraInitialized_ = false;
            humanCharacterDefaultViewCameraApplied_ = false;
            humanCharacterInteractionEnvApplied_ = false;
        }
        if (!humanCharacterInteractionEnvApplied_) {
            humanCharacterInteractionEnvApplied_ = true;
            const bool anyInteractionEnv =
                std::getenv("VULKAN_HUMAN_INTERACTION_ENABLE") ||
                std::getenv("VULKAN_HUMAN_INTERACTION_ACTION") ||
                std::getenv("VULKAN_HUMAN_INTERACTION_TARGET");
            if (anyInteractionEnv) {
                CharacterInteractionIntent intent =
                    humanCharacterController_.interactionIntent();
                if (const char* target =
                        std::getenv("VULKAN_HUMAN_INTERACTION_TARGET");
                    target && *target) {
                    const auto& env =
                        humanCharacterController_.interactionEnvironment();
                    if (const auto* obj = env.objectByName(target))
                        intent.targetObjectId = obj->id;
                    else
                        intent.targetObjectId = static_cast<uint32_t>(
                            std::strtoul(target, nullptr, 10));
                }
                if (const char* action =
                        std::getenv("VULKAN_HUMAN_INTERACTION_ACTION");
                    action && *action) {
                    CharacterInteractionAction parsed =
                        CharacterInteractionAction::Count;
                    if (characterInteractionActionFromKey(action, parsed))
                        intent.action = parsed;
                }
                if (const char* grasp =
                        std::getenv("VULKAN_HUMAN_INTERACTION_GRASP");
                    grasp && *grasp) {
                    CharacterGraspFamily parsed =
                        CharacterGraspFamily::Count;
                    if (characterGraspFamilyFromKey(grasp, parsed))
                        intent.graspFamily = parsed;
                }
                auto envFlag = [](const char* name, bool fallback) {
                    const char* v = std::getenv(name);
                    if (!v || !*v) return fallback;
                    return std::strcmp(v, "0") != 0;
                };
                intent.useLeftHand =
                    envFlag("VULKAN_HUMAN_INTERACTION_LEFT_HAND",
                            intent.useLeftHand);
                intent.useRightHand =
                    envFlag("VULKAN_HUMAN_INTERACTION_RIGHT_HAND",
                            intent.useRightHand);
                intent.twoHanded =
                    envFlag("VULKAN_HUMAN_INTERACTION_TWO_HANDED",
                            intent.twoHanded);
                intent.contactActive =
                    envFlag("VULKAN_HUMAN_INTERACTION_CONTACT",
                            intent.contactActive);
                intent.graspActive =
                    envFlag("VULKAN_HUMAN_INTERACTION_GRASP_ACTIVE",
                            intent.graspActive);
                intent.environmentalContact =
                    envFlag("VULKAN_HUMAN_INTERACTION_ENVIRONMENT",
                            intent.environmentalContact);
                auto envFloat = [](const char* name, float fallback) {
                    const char* v = std::getenv(name);
                    if (!v || !*v) return fallback;
                    char* end = nullptr;
                    const float parsed = std::strtof(v, &end);
                    return (end && end != v && std::isfinite(parsed))
                        ? parsed : fallback;
                };
                intent.interactionStrength = envFloat(
                    "VULKAN_HUMAN_INTERACTION_STRENGTH",
                    intent.interactionStrength);
                intent.objectMassScale = envFloat(
                    "VULKAN_HUMAN_INTERACTION_MASS_SCALE",
                    intent.objectMassScale);
                if (const char* envObj =
                        std::getenv("VULKAN_HUMAN_INTERACTION_ENV_OBJECT");
                    envObj && *envObj) {
                    const auto& env =
                        humanCharacterController_.interactionEnvironment();
                    if (const auto* obj = env.objectByName(envObj))
                        intent.environmentalObjectId = obj->id;
                }
                if (const char* reach =
                        std::getenv("VULKAN_HUMAN_INTERACTION_REACH_TARGET");
                    reach && *reach) {
                    float x = 0.0f, y = 0.0f, z = 0.0f;
                    if (std::sscanf(reach, "%f,%f,%f", &x, &y, &z) == 3) {
                        intent.hasReachTarget = true;
                        intent.reachTargetWorld = glm::vec3(x, y, z);
                    }
                }
                intent.sanitize();
                humanCharacterController_.setInteractionIntent(intent);
                if (envFlag("VULKAN_HUMAN_INTERACTION_ENABLE", true))
                    humanCharacterController_.setLocomotionEnabled(true);
            }
        }
        const bool clothesLabActive = activeSceneIsClothesLab();
        if (clothesLabWidget) {
            clothesLabWidget->setAvailable(clothesLabActive);
            if (clothesLabActive && !clothesLabWidget->isVisible())
                clothesLabWidget->show();
            if (!clothesLabActive && clothesLabWidget->isVisible())
                clothesLabWidget->hide();
        }
        if (clothesLabActive)
            syncClothesLabRuntime(document, sceneTimeSeconds, true);
        syncHumanCharacterValidationState(document);
        humanCharacterController_.update(sceneTimeSeconds);
        if (clothesLabActive)
            syncClothesLabRuntime(document, sceneTimeSeconds, false);
        if (!humanCharacterStudioAutoShown_ && humanCharacterStudioWidget &&
            activeSceneIsHumanCharacter()) {
            humanCharacterStudioAutoShown_ = true;
            humanCharacterStudioWidget->show();
        }
    }
    if (activeSceneIsBrickText()) {
        if (!brickTextRuntimeConfigured_) {
            BrickTextRuntime::Config cfg;
            cfg.text = "v0.5.1";
            // Scene documents may override the sign text; the active
            // brick-text-cinematic document authors "v0.5.1".
            if (const scene::SceneType* activeType =
                    sceneManager_ ? sceneManager_->activeType() : nullptr;
                activeType && activeType->document) {
                cfg.text = activeType->document->configString("text", cfg.text);
            }
            // Matches BrickTextCinematicLoader's plinth top (y = 6.1) and the
            // sceneConfiguration cell dimensions.
            cfg.origin = glm::vec3(0.0f, 6.1f, 0.0f);
            cfg.cellWidth = 1.62f;
            cfg.cellHeight = 1.34f;
            cfg.brickDepth = 0.95f;
            cfg.mortarDepth = 0.58f;
            brickTextRuntime_.configure(cfg);
            brickTextRuntimeConfigured_ = true;
            std::cout << "[BrickText] configured text=\"" << cfg.text
                      << "\" cells=" << brickTextRuntime_.brickCount()
                      << " bodies=" << brickTextRuntime_.brickCount() * 2u
                      << " finishTime=" << brickTextRuntime_.finishTime()
                      << "s" << std::endl;
        }
        brickTextRuntime_.update(sceneTimeSeconds);
    }
    if (activeSceneIsBiomeText()) {
        if (!biomeTextLabStateReady_) {
            biomeTextRuntime_.initialize(biomeTextLabState_);
            biomeTextLabStateReady_ = true;
            if (!biomeTextLabLogged_) {
                biomeTextLabLogged_ = true;
                std::cout << "[BiomeText] configured " << biomeTextRuntime_.biomeCount()
                          << " natural biomes:";
                for (uint32_t i = 0; i < biomeTextRuntime_.biomeCount(); ++i) {
                    std::cout << " [" << i << "] " << biomeTextRuntime_.biomeName(i)
                              << " base="
                              << ProceduralBiomeTextRuntime::biomeBaseMaterials()[i];
                }
                std::cout << std::endl;
            }
        }
        biomeTextRuntime_.apply(sceneTimeSeconds, biomeTextLabState_);
    }
}

float MyApp::effectiveVegetationLodDistance() const {
    if (!sceneManager_) return settings.impostorDistance;
    const scene::SceneType* type = sceneManager_->activeType();
    if (type == nullptr || type->id != scene::kOpenWorldType)
        return settings.impostorDistance;
    const scene::SceneTab& tab = sceneManager_->activeTab();
    const SceneContentBuilder* builder = tab.builder();
    if (builder == nullptr) return settings.impostorDistance;
    const auto densityField = builder->vegetationDensityField();
    if (!densityField || !densityField->valid() ||
        !densityField->config().enabled) {
        return settings.impostorDistance;
    }
    const float lod = densityField->config().lodDistanceMeters;
    return std::isfinite(lod) && lod >= 0.0f ? lod : settings.impostorDistance;
}

bool MyApp::applyOpenWorldTerrain(
    const OpenWorldTerrainSettings& terrainSettings) {
    if (!sceneManager_ || !activeSceneIsOpenWorld()) return false;
    if (sceneContentBusy() || sceneContentLoading()) return false;
    OpenWorldTerrainSettings snapshot = terrainSettings;
    snapshot.sanitize();
    sceneManager_->setActiveOpenWorldTerrain(snapshot);
    if (worldGenerationCache_)
        worldGenerationCache_->clearCancel();
    scene::LoadOptions options;
    options.openWorldTerrain = snapshot;
    options.worldGenerationCache = worldGenerationCache_;
    options.memoryBudgetController = &memoryBudgetController_;
    options.keepCamera = true;
    sceneManager_->requestGenerate(scene::kOpenWorldType, options);
    std::cout << "[OpenWorld] terrain regeneration requested algorithm="
              << (snapshot.algorithm ==
                          OpenWorldTerrainAlgorithm::FibonacciCurves
                      ? "Fibonacci Curves"
                      : "Classic fBM")
              << std::endl;
    return true;
}

namespace {

weather::Preset climatePresetForState(ClimateWeatherState state) {
    switch (state) {
        case ClimateWeatherState::Clear: return weather::Preset::Clear;
        case ClimateWeatherState::Cloudy: return weather::Preset::PartlyCloudy;
        case ClimateWeatherState::Overcast: return weather::Preset::Overcast;
        case ClimateWeatherState::Rain: return weather::Preset::Rain;
        case ClimateWeatherState::HeavyRain: return weather::Preset::Rain;
        case ClimateWeatherState::Fog: return weather::Preset::Fog;
        case ClimateWeatherState::Snow: return weather::Preset::Snow;
        case ClimateWeatherState::Windy: return weather::Preset::PartlyCloudy;
        case ClimateWeatherState::Storm: return weather::Preset::Storm;
        case ClimateWeatherState::Count:
        default: return weather::Preset::PartlyCloudy;
    }
}

weather::PrecipitationKind climatePrecipitationForState(ClimateWeatherState state) {
    switch (state) {
        case ClimateWeatherState::Rain: return weather::PrecipitationKind::ModerateRain;
        case ClimateWeatherState::HeavyRain: return weather::PrecipitationKind::HeavyRain;
        case ClimateWeatherState::Storm:
            return weather::PrecipitationKind::Thunderstorm;
        default: return weather::PrecipitationKind::NoRain;
    }
}

float climatePrecipitationIntensityForState(ClimateWeatherState state) {
    switch (state) {
        case ClimateWeatherState::Rain: return 1.0f;
        case ClimateWeatherState::HeavyRain: return 1.8f;
        case ClimateWeatherState::Storm: return 2.2f;
        default: return -1.0f;
    }
}

ClimateWeatherState deriveClimateWeatherState(const weather::WeatherSystem* system,
                                              ClimateWeatherState fallback) {
    if (!system) return fallback;
    const weather::PrecipitationSettings& precip = system->precipitationSettings();
    if (precip.enabled) {
        switch (precip.kind) {
            case weather::PrecipitationKind::Thunderstorm:
            case weather::PrecipitationKind::SevereThunderstorm:
                return ClimateWeatherState::Storm;
            case weather::PrecipitationKind::HeavyRain:
            case weather::PrecipitationKind::TorrentialRain:
                return ClimateWeatherState::HeavyRain;
            case weather::PrecipitationKind::Drizzle:
            case weather::PrecipitationKind::LightRain:
            case weather::PrecipitationKind::ModerateRain:
                return ClimateWeatherState::Rain;
            default: break;
        }
    }
    switch (system->preset()) {
        case weather::Preset::Clear: return ClimateWeatherState::Clear;
        case weather::Preset::Overcast: return ClimateWeatherState::Overcast;
        case weather::Preset::Rain: return ClimateWeatherState::Rain;
        case weather::Preset::Storm: return ClimateWeatherState::Storm;
        case weather::Preset::Fog: return ClimateWeatherState::Fog;
        case weather::Preset::Snow: return ClimateWeatherState::Snow;
        case weather::Preset::PartlyCloudy:
        default:
            if (system->snowSettings().amount > 0.5f &&
                system->snowSettings().enabled)
                return ClimateWeatherState::Snow;
            return fallback == ClimateWeatherState::Windy
                       ? ClimateWeatherState::Windy
                       : ClimateWeatherState::Cloudy;
    }
}

} // namespace

void MyApp::applyOpenWorldClimateToWeather(const ClimateConfig& config) {
    if (!activeWeather_) return;
    const ClimateWeatherModifiers mods =
        climateWeatherModifiers(config.weatherState);
    WeatherClimateOverrides overrides;
    overrides.enabled = true;
    overrides.cloudCoverage =
        std::clamp(config.cloudCoverage + mods.cloudCoverageOffset, 0.0f, 1.0f);
    overrides.windScale =
        std::clamp(config.windIntensity / 6.0f, 0.0f, 4.0f) * mods.windScale;
    overrides.temperatureOffsetC =
        config.temperatureOffsetC + mods.temperatureOffsetC;
    activeWeather_->setClimateOverrides(overrides);
    activeWeather_->setTransitionSeconds(config.weatherTransitionSeconds);
    if (activeWeather_->hasWeatherProfile()) {
        activeWeather_->setManualWeatherOverride(true);
    }
    const int seasonIndex = std::clamp(
        static_cast<int>(config.season), 0,
        static_cast<int>(weather::Season::Count) - 1);
    activeWeather_->setSeason(static_cast<weather::Season>(seasonIndex));
    activeWeather_->setSeasonScroll(config.seasonPosition());
    activeWeather_->setPreset(climatePresetForState(config.weatherState));
    activeWeather_->setPrecipitationKind(
        climatePrecipitationForState(config.weatherState), true);
    const float intensity =
        climatePrecipitationIntensityForState(config.weatherState);
    if (intensity > 0.0f) {
        activeWeather_->setPrecipitationIntensityOverride(
            std::min(intensity * config.precipitationIntensity, 4.0f));
    } else {
        activeWeather_->setPrecipitationIntensityOverride(-1.0f);
    }
    activeWeather_->apply();
    // Phase 9: consume the climate weather-state visibility modifier in the
    // existing precipitation/visibility block (no duplicate weather state).
    activeWeather_->precipitationSettings().visibilityScale =
        std::clamp(mods.visibilityScale, 0.05f, 1.0f);
    climateWeatherOverridesApplied_ = true;
}

void MyApp::syncActiveClimate() {
    const ClimateField* field = nullptr;
    const void* tabPtr = nullptr;
    if (activeSceneIsOpenWorld()) {
        if (scene::SceneTab* tab = activeSceneTab()) {
            tabPtr = tab;
            if (tab->builder()) {
                const std::shared_ptr<const ClimateField> shared =
                    tab->builder()->climateField();
                field = shared.get();
            }
        }
    }
    const bool active = field && field->valid() && field->config().enabled;
    if (!active) {
        if (climateWeatherOverridesApplied_ && activeWeather_ &&
            tabPtr == lastClimateTab_ && lastClimateTab_ != nullptr) {
            activeWeather_->setClimateOverrides({});
            activeWeather_->apply();
        }
        if (lastClimateField_ != nullptr || lastClimateTab_ != nullptr ||
            climateRender_.enabled) {
            climateRender_ = ClimateRenderSettings{};
            if (sceneRenderer && sceneRenderer->skyRenderer) {
                sceneRenderer->skyRenderer->setClimateRenderSettings(
                    climateRender_);
            }
        }
        if (lastAtmosphereFogField_ != nullptr || atmosphereFogMap_.valid()) {
            atmosphereFogMap_.clear();
            lastAtmosphereFogField_ = nullptr;
            if (sceneRenderer && sceneRenderer->skyRenderer) {
                sceneRenderer->skyRenderer->setAtmosphereFogMap(atmosphereFogMap_);
            }
        }
        lastClimateField_ = nullptr;
        lastClimateTab_ = nullptr;
        climateWeatherOverridesApplied_ = false;
        return;
    }
    const ClimateConfig& config = field->config();
    // A .vkweather profile attachment or weather preset edit can overwrite the
    // climate-selected preset/precipitation after the first application;
    // re-assert the Open World climate mapping when it drifts so the spatial
    // climate weather state and the live weather block stay consistent.
    bool climateWeatherDrifted = false;
    if (activeWeather_) {
        const weather::Preset expectedPreset =
            climatePresetForState(config.weatherState);
        const weather::PrecipitationKind expectedPrecip =
            climatePrecipitationForState(config.weatherState);
        climateWeatherDrifted =
            activeWeather_->preset() != expectedPreset ||
            activeWeather_->precipitationSettings().kind != expectedPrecip;
    }
    if (field != lastClimateField_ || tabPtr != lastClimateTab_ ||
        climateWeatherDrifted) {
        if (activeWeather_) {
            applyOpenWorldClimateToWeather(config);
            lastClimateField_ = field;
            lastClimateTab_ = tabPtr;
            climateWeatherOverridesApplied_ = true;
        }
        // Phase 9: bake the compact terrain+fog potential map from the same
        // applied ClimateField and hand it to the renderer for terrain-aware
        // local/valley fog (uploaded on the next SkyRenderer::update).
        if (field != lastAtmosphereFogField_) {
            atmosphereFogMap_.build(*field);
            lastAtmosphereFogField_ = field;
            if (sceneRenderer && sceneRenderer->skyRenderer) {
                sceneRenderer->skyRenderer->setAtmosphereFogMap(atmosphereFogMap_);
            }
        }
    }
    ClimateQueryState query;
    query.seasonPosition =
        activeWeather_ ? activeWeather_->seasonScroll()
                       : config.seasonPosition();
    query.weatherState = deriveClimateWeatherState(activeWeather_,
                                                   config.weatherState);
    query.temperatureOffsetC = 0.0f;
    query.precipitationIntensity = 1.0f;
    query.cloudCoverage = -1.0f;
    query.windDirectionDeg = -1.0f;
    query.windIntensity = -1.0f;
    query.snowAccumulation = 1.0f;
    query.snowMelt = 1.0f;
    climateRender_ = field->renderSettings(query);
    if (sceneRenderer && sceneRenderer->skyRenderer) {
        sceneRenderer->skyRenderer->setClimateRenderSettings(climateRender_);
    }
}

void MyApp::updateWildlifeRuntime(float deltaTime) {
    scene::SceneTab* activeTab = activeSceneTab();
    const SceneDocument* activeDocument = activeTab
        ? activeTab->document().get() : nullptr;
    // Diagnostic-only isolated anatomy baseline capture: uses the same
    // WildlifeRenderer unchanged, driven by an explicit immutable snapshot
    // from the committed `wildlife-anatomy-baseline` scene document. This is
    // never active in production Open World/World Genesis scenes.
    if (activeDocument &&
        activeDocument->configObject("wildlifeBaseline") != nullptr) {
        if (!wildlifeBaselineRuntime_.configure(activeDocument)) {
            wildlifeRenderBodies_.clear();
        } else {
            wildlifeBaselineRuntime_.build(camera.getViewProjectionMatrix(),
                                           camera.getPosition(),
                                           wildlifeRenderBodies_);
        }
        wildlifeRuntimeSnapshot_.reset();
        wildlifeSnapshotRevision_ = 0u;
        wildlifeRuntimeTab_ = nullptr;
        wildlifeStepAccumulator_ = 0.0f;
        return;
    }
    wildlifeBaselineRuntime_.reset();
    scene::SceneTab* tab = activeSceneIsOpenWorld() ? activeTab : nullptr;
    std::shared_ptr<WildlifeWorld> wildlifeWorld;
    std::shared_ptr<const WildlifeRenderSnapshot> snapshot;
    if (tab && tab->builder()) {
        wildlifeWorld = tab->builder()->wildlifeWorld();
        snapshot = tab->builder()->wildlifeRenderSnapshot();
    }
    if (!wildlifeWorld || !wildlifeWorld->valid()) {
        wildlifeRenderBodies_.clear();
        wildlifeRuntimeSnapshot_.reset();
        wildlifeSnapshotRevision_ = 0u;
        wildlifeRuntimeTab_ = nullptr;
        wildlifeStepAccumulator_ = 0.0f;
        wildlifeRenderer_.reset();
        return;
    }
    if (tab != wildlifeRuntimeTab_) {
        wildlifeRuntimeTab_ = tab;
        wildlifeStepAccumulator_ = 0.0f;
        wildlifeSnapshotRevision_ = 0u;
        wildlifeRenderer_.reset();
    }
    const WildlifeConfig& cfg = wildlifeWorld->config();
    if (!wildlifeWorld->paused() && deltaTime > 0.0f) {
        wildlifeStepAccumulator_ +=
            deltaTime * cfg.simulationSpeed * cfg.runtimeTimeScale;
        const double stepYears = std::max(1.0e-6,
                                          wildlifeWorld->effectiveTimeStepYears());
        int steps = 0;
        while (wildlifeStepAccumulator_ >= stepYears && steps < 2) {
            if (!wildlifeWorld->step()) break;
            wildlifeStepAccumulator_ -= static_cast<float>(stepYears);
            ++steps;
        }
        // Prevent a stalled frame from queuing unbounded simulated time.
        wildlifeStepAccumulator_ = std::min(wildlifeStepAccumulator_,
                                            static_cast<float>(stepYears) * 2.0f);
    }
    if (!snapshot || wildlifeWorld->stateRevision() != wildlifeSnapshotRevision_) {
        snapshot = wildlifeWorld->createRenderSnapshot();
        wildlifeSnapshotRevision_ = wildlifeWorld->stateRevision();
    }
    wildlifeRuntimeSnapshot_ = snapshot;
    // Authoritative Open World terrain height surface -> read-only ground
    // provider adapter. Null surface keeps the documented Task 04 planar
    // fallback. Provider lifetime is owned here and never points at a scene
    // that could be freed mid-build.
    std::shared_ptr<const HeightFunction> heightSurface =
        tab && tab->builder() ? tab->builder()->terrainHeightSurface() : nullptr;
    if (heightSurface && heightSurface != wildlifeGroundSurface_) {
        std::optional<BoundingBox> bounds;
        if (tab && tab->builder()) {
            if (const auto env = tab->builder()->environmentField();
                env && env->valid())
                bounds = env->bounds();
        }
        wildlifeGroundProvider_ =
            std::make_shared<WildlifeHeightFunctionGroundProvider>(
                heightSurface, bounds, 1u, 0.50f);
        wildlifeGroundSurface_ = heightSurface;
        wildlifeRenderer_.reset();
    } else if (!heightSurface) {
        wildlifeGroundProvider_.reset();
        wildlifeGroundSurface_.reset();
    }
    wildlifeRenderer_.build(*snapshot, wildlifeWorld->profiles(),
                            camera.getViewProjectionMatrix(),
                            camera.getPosition(), wildlifeRenderBodies_,
                            nullptr, wildlifeGroundProvider_.get());
    if (std::getenv("VULKAN_WILDLIFE_GROUND_DIAGNOSTICS") != nullptr &&
        wildlifeRenderer_.stats().poseSolves > 0u) {
        const WildlifeRenderer::Stats& s = wildlifeRenderer_.stats();
        std::cout << "[WildlifeGround] open-world provider="
                  << (wildlifeGroundProvider_ ? wildlifeGroundProvider_->name() : "none")
                  << " queries=" << s.groundQueries
                  << " ok=" << s.groundQuerySuccess
                  << " fail=" << s.groundQueryFailures
                  << " terrain=" << s.terrainContacts
                  << " moderate=" << s.midTangentContacts
                  << " planar=" << s.planarContacts
                  << " invalid=" << s.invalidTargets
                  << " unreachable=" << s.unreachableTargets
                  << " iterations=" << s.solverIterations
                  << " maxSegErr=" << s.maxSegmentLengthError
                  << " contactMaskChanges=" << s.contactChanges
                  << std::endl;
    }
}

void MyApp::updateInsectEcologyRuntime(float deltaTime) {
    scene::SceneTab* tab = activeSceneIsOpenWorld() ? activeSceneTab()
                                                    : nullptr;
    std::shared_ptr<InsectEcologyWorld> insectWorld;
    std::shared_ptr<const InsectRenderSnapshot> snapshot;
    if (tab && tab->builder()) {
        insectWorld = tab->builder()->insectEcologyWorld();
        snapshot = tab->builder()->insectRenderSnapshot();
    }
    if (!insectWorld || !insectWorld->valid()) {
        insectRenderBodies_.clear();
        insectRuntimeSnapshot_.reset();
        insectSnapshotRevision_ = 0u;
        insectRuntimeTab_ = nullptr;
        insectStepAccumulator_ = 0.0f;
        insectRenderer_.reset();
        return;
    }
    if (tab != insectRuntimeTab_) {
        insectRuntimeTab_ = tab;
        insectStepAccumulator_ = 0.0f;
        insectSnapshotRevision_ = 0u;
        insectRenderer_.reset();
    }
    const InsectEcologyConfig& cfg = insectWorld->config();
    if (!insectWorld->paused() && deltaTime > 0.0f) {
        insectStepAccumulator_ +=
            deltaTime * cfg.simulationSpeed * cfg.runtimeTimeScale;
        const double stepYears = std::max(
            1.0e-6, insectWorld->effectiveTimeStepYears());
        int steps = 0;
        while (insectStepAccumulator_ >= stepYears && steps < 2) {
            if (!insectWorld->step()) break;
            insectStepAccumulator_ -= static_cast<float>(stepYears);
            ++steps;
        }
        insectStepAccumulator_ = std::min(insectStepAccumulator_,
                                          static_cast<float>(stepYears) * 2.0f);
    }
    if (!snapshot ||
        insectWorld->stateRevision() != insectSnapshotRevision_) {
        snapshot = insectWorld->createRenderSnapshot();
        insectSnapshotRevision_ = insectWorld->stateRevision();
    }
    insectRuntimeSnapshot_ = snapshot;
    insectRenderer_.build(*snapshot, insectWorld->profiles(),
                          camera.getViewProjectionMatrix(),
                          camera.getPosition(), insectRenderBodies_);
}

void MyApp::syncOpenWorldTerrainWidget(bool forceReload) {
    if (!openWorldTerrainWidget || !sceneManager_) return;
    const bool openWorld = activeSceneIsOpenWorld();
    openWorldTerrainWidget->setAvailable(openWorld);
    openWorldTerrainWidget->setSceneActive(openWorld);
    if (!openWorld) {
        lastOpenWorldWidgetTab_ = nullptr;
        openWorldTerrainWidget->setEnvironmentField(nullptr);
        openWorldTerrainWidget->setVegetationDensityField(nullptr);
        openWorldTerrainWidget->setLinearFeatureNetwork(nullptr);
        openWorldTerrainWidget->setHydrologyField(nullptr);
        openWorldTerrainWidget->setClimateField(nullptr);
        openWorldTerrainWidget->setErosionField(nullptr);
        openWorldTerrainWidget->setEcosystemField(nullptr);
        openWorldTerrainWidget->setEcologicalWorld(nullptr);
        openWorldTerrainWidget->setWildlifeWorld(nullptr);
        openWorldTerrainWidget->setInsectEcologyWorld(nullptr);
        openWorldTerrainWidget->setSurfaceFormationField(nullptr);
        openWorldTerrainWidget->setGeologicalEvolution(nullptr);
        openWorldTerrainWidget->setGeologicalHistoryDiagnostics(nullptr);
        openWorldTerrainWidget->setHydrologicalEvolution(nullptr);
        openWorldTerrainWidget->setWorldGenerationState(nullptr, nullptr);
        openWorldTerrainWidget->setAtmosphereWeatherLive(
            nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
        return;
    }
    scene::SceneTab* tab = activeSceneTab();
    if (!tab) return;
    if (sceneRenderer) {
        weather::WindSettings* wind =
            sceneRenderer->vegetationRenderer
                ? &sceneRenderer->vegetationRenderer->getWindSettings()
                : nullptr;
        openWorldTerrainWidget->setAtmosphereWeatherLive(
            &sceneRenderer->getAtmosphereSettings(),
            &sceneRenderer->getCloudSettings(),
            &sceneRenderer->getSkySettings(), activeWeather_, wind,
            activeLightCollection(), &settings.debugMode,
            [this]() { return camera.getPosition().y; },
            [this](float y) {
                glm::vec3 p = camera.getPosition();
                p.y = y;
                camera.setPose(p, camera.getOrientation());
            });
    }
    openWorldTerrainWidget->setEnvironmentField(
        tab->builder() ? tab->builder()->environmentField() : nullptr);
    openWorldTerrainWidget->setVegetationDensityField(
        tab->builder() ? tab->builder()->vegetationDensityField() : nullptr);
    openWorldTerrainWidget->setLinearFeatureNetwork(
        tab->builder() ? tab->builder()->linearFeatureNetwork() : nullptr);
    openWorldTerrainWidget->setHydrologyField(
        tab->builder() ? tab->builder()->hydrologyField() : nullptr);
    openWorldTerrainWidget->setClimateField(
        tab->builder() ? tab->builder()->climateField() : nullptr);
    openWorldTerrainWidget->setErosionField(
        tab->builder() ? tab->builder()->erosionField() : nullptr);
    openWorldTerrainWidget->setEcosystemField(
        tab->builder() ? tab->builder()->ecosystemField() : nullptr);
    openWorldTerrainWidget->setEcologicalWorld(
        tab->builder() ? tab->builder()->ecologicalWorld() : nullptr);
    openWorldTerrainWidget->setWildlifeWorld(
        tab->builder() ? tab->builder()->wildlifeWorld() : nullptr);
    openWorldTerrainWidget->setInsectEcologyWorld(
        tab->builder() ? tab->builder()->insectEcologyWorld() : nullptr);
    openWorldTerrainWidget->setSurfaceFormationField(
        tab->builder() ? tab->builder()->surfaceFormationField() : nullptr);
    openWorldTerrainWidget->setGeologicalEvolution(
        tab->builder() ? tab->builder()->geologicalEvolution() : nullptr);
    openWorldTerrainWidget->setGeologicalHistoryDiagnostics(
        tab->builder() ? tab->builder()->geologicalHistoryDiagnostics()
                       : nullptr);
    openWorldTerrainWidget->setHydrologicalEvolution(
        tab->builder() ? tab->builder()->hydrologicalEvolution() : nullptr);
    std::shared_ptr<const WorldGenerationManifest> worldManifest;
    std::shared_ptr<const WorldGenerationProgress> worldProgress;
    if (tab->builder()) {
        worldManifest = tab->builder()->worldGenerationManifest();
        worldProgress = tab->builder()->worldGenerationProgress();
    }
    if (worldGenerationCache_) {
        if (!worldManifest) worldManifest = worldGenerationCache_->manifest();
        const WorldGenerationProgress cacheProgress =
            worldGenerationCache_->progress();
        if (cacheProgress.valid)
            worldProgress =
                std::make_shared<WorldGenerationProgress>(cacheProgress);
    }
    openWorldTerrainWidget->setWorldGenerationState(std::move(worldManifest),
                                                    std::move(worldProgress));
    const bool tabChanged = tab != lastOpenWorldWidgetTab_;
    if (tabChanged) {
        lastOpenWorldWidgetTab_ = tab;
        openWorldTerrainWidget->loadApplied(tab->openWorldTerrain());
        openWorldTerrainWidget->setStatus(
            "Loaded this Open World tab's terrain settings.");
        // Memory-budget capture mode shows only the Performance Stats panel;
        // do not let the long Open World Terrain editor cover it.
        static const bool memoryWidgetCapture =
            std::getenv("VULKAN_MEMORY_WIDGET") != nullptr;
        if (memoryWidgetCapture) {
            if (openWorldTerrainWidget->isVisible())
                openWorldTerrainWidget->hide();
        } else if (!openWorldTerrainWidget->isVisible()) {
            openWorldTerrainWidget->show();
        }
    } else if (forceReload && !openWorldTerrainWidget->dirty()) {
        openWorldTerrainWidget->loadApplied(tab->openWorldTerrain());
    }
    openWorldTerrainWidget->setBusy(sceneContentLoading() || sceneContentBusy());
}

void MyApp::setLabSceneActive(bool active) {
    if (proceduralTextureLabWidget)
        proceduralTextureLabWidget->setSceneActive(active);
    if (active == labSceneActive_) {
        if (active && proceduralTextureLabWidget)
            proceduralTextureLabWidget->applyPreviewDebugMode();
        return;
    }
    if (active) {
        labSavedSettingsValid_ = true;
        labSavedDebugMode_ = settings.debugMode;
        labSavedRaycastPixelSize_ = settings.raycastPixelSize;
        labSavedDisplacement_ = settings.displacementEnabled;
        labSavedClouds_ = settings.cloudsEnabled;
        labSavedDroplets_ = settings.dropletsEnabled;
        labSavedWind_ = settings.windParticlesEnabled;
        labSavedWindRaymarch_ = settings.windRaymarchEnabled;
        labSavedVegetation_ = settings.vegetationEnabled;
        labSavedGrassMode_ = settings.grassMode;
        labSavedSdfVegetation_ = settings.sdfVegetation;
        labSavedWeatherEnabled_ = activeWeather_ ? activeWeather_->enabled() : true;
        if (sceneRenderer) {
            captureLiveEnvironment(labSavedEnvironment_);
            labSavedEnvironment_.initialized = true;
        }
        labSceneActive_ = true;
        labRebuildPending_ = false;
        settings.displacementEnabled = true;
        settings.raycastPixelSize = 2;
        settings.cloudsEnabled = false;
        settings.dropletsEnabled = false;
        settings.windParticlesEnabled = false;
        settings.windRaymarchEnabled = false;
        settings.vegetationEnabled = false;
        settings.grassMode = Settings::GrassMode::None;
        settings.sdfVegetation.enabled = false;
        if (activeWeather_) activeWeather_->setEnabled(false);
        labStudioHash_ = 0;
        if (proceduralMaterials_) proceduralMaterials_->requestThumbnails();
        if (proceduralTextureLabWidget) {
            proceduralTextureLabWidget->setSceneActive(true);
            proceduralTextureLabWidget->applyPreviewDebugMode();
        }
        syncLabCompositionTable();
        std::cout << "[ProceduralTextureLab] scene activated: entries="
                  << labState_.entries.size() << " maxActive="
                  << labState_.distribution.maxActiveMaterials << std::endl;
    } else {
        labSceneActive_ = false;
        labRebuildPending_ = false;
        if (proceduralMaterials_) proceduralMaterials_->setActiveLabComposition(false, 0.0f);
        if (labSavedSettingsValid_) {
            settings.debugMode = labSavedDebugMode_;
            settings.raycastPixelSize = labSavedRaycastPixelSize_;
            settings.displacementEnabled = labSavedDisplacement_;
            settings.cloudsEnabled = labSavedClouds_;
            settings.dropletsEnabled = labSavedDroplets_;
            settings.windParticlesEnabled = labSavedWind_;
            settings.windRaymarchEnabled = labSavedWindRaymarch_;
            settings.vegetationEnabled = labSavedVegetation_;
            settings.grassMode = labSavedGrassMode_;
            settings.sdfVegetation = labSavedSdfVegetation_;
            labSavedSettingsValid_ = false;
        }
        if (sceneRenderer && labSavedEnvironment_.initialized)
            restoreLiveEnvironment(labSavedEnvironment_);
        labSavedEnvironment_.initialized = false;
        if (activeWeather_ && activeWeather_->enabled() != labSavedWeatherEnabled_)
            activeWeather_->setEnabled(labSavedWeatherEnabled_);
        labStudioHash_ = 0;
        std::cout << "[ProceduralTextureLab] scene deactivated (cleanup complete)"
                  << std::endl;
    }
}

void MyApp::onLabEdited(bool geometryRebuild) {
    if (geometryRebuild) {
        labRebuildPending_ = true;
        if (sceneManager_ && !sceneContentBusy() && !sceneContentLoading())
            requestLabRebuild();
    }
}

void MyApp::requestLabRebuild() {
    if (!sceneManager_ || !activeSceneIsLab()) {
        labRebuildPending_ = false;
        return;
    }
    if (sceneContentBusy() || sceneContentLoading()) {
        labRebuildPending_ = true;
        return;
    }
    labRebuildPending_ = false;
    scene::LoadOptions options;
    options.labViewer = labState_.viewer;
    options.keepCamera = true;
    sceneManager_->requestGenerate(scene::kProceduralTextureLabType, options);
    std::cout << "[ProceduralTextureLab] geometry rebuild requested shape="
              << labShapeName(labState_.viewer.shape)
              << " scale=" << labState_.viewer.objectScale << std::endl;
}

void MyApp::orbitLabCamera(float yawDeltaDeg, float pitchDeltaDeg) {
    const glm::vec3 pos = camera.getPosition();
    const float radius = glm::length(pos);
    if (!(radius > 1.0e-4f)) return;
    const glm::vec3 dir = pos / radius;
    float yaw = std::atan2(dir.x, dir.z);
    float elevation = std::asin(std::clamp(dir.y, -1.0f, 1.0f));
    yaw += glm::radians(yawDeltaDeg);
    elevation = std::clamp(elevation + glm::radians(pitchDeltaDeg),
                           glm::radians(-85.0f), glm::radians(85.0f));
    const float ce = std::cos(elevation);
    const glm::vec3 newPos(radius * ce * std::sin(yaw),
                           radius * std::sin(elevation),
                           radius * ce * std::cos(yaw));
    const glm::quat orientation =
        glm::angleAxis(yaw, glm::vec3(0.05f, 0.18f, 0.50f)) *
        glm::angleAxis(-elevation, glm::vec3(1.0f, 0.0f, 0.0f));
    camera.setPose(newPos, orientation);
}

void MyApp::zoomLabCamera(float factor) {
    glm::vec3 pos = camera.getPosition();
    const float radius = glm::length(pos);
    if (!(radius > 1.0e-4f)) return;
    const float next = std::clamp(radius * std::clamp(factor, 0.1f, 10.0f),
                                  24.0f, 2400.0f);
    camera.setPose(pos / radius * next, camera.getOrientation());
}

void MyApp::resetLabCamera() {
    const float s = std::clamp(labState_.viewer.objectScale, 0.1f, 4.0f);
    const SceneCameraPose pose = makeSceneCameraPose(
        glm::vec3(120.0f, 100.0f, 150.0f) * s, 38.7f, -30.7f, 0.0f);
    camera.setPose(pose.position, pose.orientation);
    if (sceneManager_ && sceneManager_->tabCount() > 0) {
        sceneManager_->activeTab().camera() = camera;
        sceneManager_->activeTab().setInitialCamera(camera);
    }
}

void MyApp::syncLabCompositionTable() {
    if (!labGpu_ || !labGpu_->ready()) return;
    const bool biomeActive = activeSceneIsBiomeText();
    if (!(labSceneActive_ || biomeActive)) return;
    if (biomeActive && !biomeTextLabStateReady_) return;
    const ProceduralTextureLabState& state =
        biomeActive ? biomeTextLabState_ : labState_;
    float packMs = 0.0f, uploadMs = 0.0f;
    const bool changed = labGpu_->uploadIfChanged(
        this, state,
        proceduralMaterials_ ? &proceduralMaterials_->quality() : nullptr,
        &packMs, &uploadMs);
    labLastPackMs_ = packMs;
    labLastUploadMs_ = uploadMs;
    if (changed && std::getenv("VULKAN_LAB_STATS") != nullptr) {
        std::cout << "[ProceduralTextureLab] table upload active="
                  << labGpu_->activeEntryCount()
                  << " entriesChanged=" << labGpu_->lastChangedEntries()
                  << " bytes=" << labGpu_->lastUploadBytes()
                  << " packMs=" << packMs << " uploadMs=" << uploadMs
                  << " revision=" << labGpu_->lastUploadedRevision() << std::endl;
    }
}

void MyApp::applyLabStudioEnvironment(bool force) {
    if (!labSceneActive_) return;
    const LabStudioSettings& studio = labState_.studio;
    const uint64_t hash = hashLabStudio(studio);
    if (force || hash != labStudioHash_) {
        if (lighting::LightCollection* lights = activeLightCollection()) {
            lights->clear();
            auto addLight = [&](const char* name, const LabStudioLight& l) {
                if (!l.enabled || l.intensity <= 0.0f) return;
                if (l.point) {
                    lighting::PointLight* p = lights->addPoint(
                        name, l.position, l.color, l.intensity,
                        l.attenuation, l.range);
                    p->setCastShadows(studio.shadows);
                } else {
                    lighting::DirectionalLight* d = lights->addDirectional(
                        name, glm::vec3(0.0f, -1.0f, 0.0f), l.color,
                        l.intensity);
                    d->setFromHorizonSpherical(l.azimuthDeg + studio.rigRotationDeg,
                                               l.elevationDeg);
                    d->setCastShadows(studio.shadows);
                }
            };
            addLight("Studio Key", studio.key);
            addLight("Studio Fill", studio.fill);
            addLight("Studio Rim", studio.rim);
            if (studio.ambientIntensity > 0.0f) {
                lighting::DirectionalLight* ambient = lights->addDirectional(
                    "Studio Ambient", glm::vec3(0.0f, -1.0f, 0.0f),
                    studio.ambientColor, studio.ambientIntensity);
                ambient->setFromHorizonSpherical(0.0f, 89.0f);
                ambient->setCastShadows(false);
            }
            if (radialMenuHandler) radialMenuHandler->setLight(lights->firstDirectional());
        }
        labStudioHash_ = hash;
    }
    if (!sceneRenderer) return;
    if (sceneRenderer->skySettings) {
        SkySettings& sky = *sceneRenderer->skySettings;
        sky.mode = SkySettings::Mode::Gradient;
        sky.horizonColor = studio.backgroundColor;
        sky.zenithColor = studio.zenithColor;
        sky.warmth = 0.0f;
        sky.exponent = 1.0f;
        sky.sunFlare = 0.0f;
        sky.moon.enabled = false;
        sky.stars.mapEnabled = false;
        sky.stars.intensity = 0.0f;
        sky.stars.mapIntensity = 0.0f;
        sky.aurora.enabled = false;
    }
    if (sceneRenderer->cloudSettings) sceneRenderer->cloudSettings->enabled = false;
    if (sceneRenderer->atmosphereSettings)
        sceneRenderer->atmosphereSettings->enabled = false;
    if (sceneRenderer->skyRenderer) sceneRenderer->skyRenderer->setCloudsEnabled(false);
    settings.cloudsEnabled = false;
}

void MyApp::refreshLabWidgetProfile() {
    if (!proceduralTextureLabWidget) return;
    ProceduralTextureLabWidget::Profile profile;
    if (sceneRenderer) {
        const app::GpuProfiler::Times& t = profiler_.times();
        profile.gpuFrameMs = t.gpuTotal();
        profile.solidPassMs = t.solidDraw;
        profile.traversalMs = t.octreeTraversal;
        profile.shadingMs = t.octreeShading;
        profile.cpuUpdateMs = t.cpuUpdate;
    }
    profile.uploadMs = labLastUploadMs_;
    profile.packMs = labLastPackMs_;
    profile.maxActive = labState_.distribution.maxActiveMaterials;
    if (labGpu_) {
        profile.activeEntries = labGpu_->activeEntryCount();
        profile.uploads = labGpu_->uploadCount();
        profile.uploadBytes = labGpu_->uploadedBytes();
        profile.lastUploadBytes = labGpu_->lastUploadBytes();
        profile.lastChangedEntries = labGpu_->lastChangedEntries();
    }
    proceduralTextureLabWidget->setProfile(profile);
    std::string status;
    if (useRemote) status = "remote scene";
    else if (sceneManager_ && sceneManager_->contentLoading())
        status = "building viewer geometry...";
    else if (sceneManager_ && !sceneManager_->contentReady())
        status = "loading/rebuilding";
    else status = "ready";
    if (labRebuildPending_) status += " (geometry rebuild queued)";
    proceduralTextureLabWidget->setStatus(status);
}

bool MyApp::ensureWeatherLibrary() {
    if (weatherLibraryLoaded_) return true;
    std::string error;
    if (!weatherDocumentLibrary_.loadBuiltins(&error)) {
        std::cerr << "[Weather] failed to load .vkweather library: " << error
                  << std::endl;
        return false;
    }
    weatherLibraryLoaded_ = true;
    return true;
}

bool MyApp::applyDocumentWeatherProfile(scene::SceneTab& tab, bool preserveLook) {
    SceneEnvironment& environment = tab.world().scene().environment();
    weather::WeatherSystem& system = environment.weather;
    const std::shared_ptr<const SceneDocument>& document = tab.document();
    WeatherProfileReference reference = document
        ? document->weatherProfile : WeatherProfileReference::mediterraneanDefault();
    WeatherSimulationConfig config = document
        ? document->weatherSimulation : WeatherSimulationConfig{};
    if (const char* profileOverride = std::getenv("VULKAN_WEATHER_PROFILE");
        profileOverride && *profileOverride) {
        reference.profileId = profileOverride;
        const SettingsDocument appSettings = SettingsDocument::loadActive();
        reference.path = appSettings.documentPath(
            SettingsDocumentKind::Weather,
            std::string(profileOverride) + settingsDocumentKindExtension(
                SettingsDocumentKind::Weather));
        reference.enabled = true;
    }
    if (!reference.enabled) {
        system.clearWeatherProfile();
        return true;
    }
    if (!ensureWeatherLibrary()) return false;
    std::string sceneDirectory;
    if (!tab.sourcePath().empty()) {
        const std::filesystem::path p(tab.sourcePath());
        sceneDirectory = p.parent_path().string();
    }
    WeatherDocument profile;
    std::string resolvedPath;
    std::string error;
    if (!weatherDocumentLibrary_.resolveReference(reference, sceneDirectory,
                                                  profile, &resolvedPath, &error)) {
        std::cerr << "[Weather] " << error << " for scene '" << tab.typeId()
                  << "'" << std::endl;
        return false;
    }
    // Scene-authored initialEnvironment season/time (and legacy binary
    // WeatherSystem selections) seed the simulation start date/time while the
    // scene still evolves under the profile calendar.
    if ((!document || !document->initialEnvironment.isObject()) && preserveLook) {
        const int seasonIdx = static_cast<int>(system.season());
        if (seasonIdx == static_cast<int>(weather::Season::Spring)) {
            config.startMonth = 3; config.startDay = 21;
        } else if (seasonIdx == static_cast<int>(weather::Season::Summer)) {
            config.startMonth = 6; config.startDay = 21;
        } else if (seasonIdx == static_cast<int>(weather::Season::Autumn)) {
            config.startMonth = 9; config.startDay = 22;
        } else if (seasonIdx == static_cast<int>(weather::Season::Winter)) {
            config.startMonth = 12; config.startDay = 21;
        }
        const int todIdx = static_cast<int>(system.timeOfDay());
        static const double hours[] = {6.0, 9.0, 12.0, 15.0, 18.0, 0.0};
        config.startHour = hours[std::clamp(todIdx, 0,
                                            weather::kTimeOfDayCount - 1)];
    }
    if (document && document->initialEnvironment.isObject()) {
        if (const geojson::Value* weatherBlock =
                documentJsonMember(document->initialEnvironment, "weather");
            weatherBlock && weatherBlock->isObject()) {
            std::string seasonName, timeName;
            if (documentJsonReadString(*weatherBlock, "season", seasonName)) {
                if (seasonName == "Spring") { config.startMonth = 3; config.startDay = 21; }
                else if (seasonName == "Summer") { config.startMonth = 6; config.startDay = 21; }
                else if (seasonName == "Autumn") { config.startMonth = 9; config.startDay = 22; }
                else if (seasonName == "Winter") { config.startMonth = 12; config.startDay = 21; }
            }
            if (documentJsonReadString(*weatherBlock, "timeOfDay", timeName)) {
                if (timeName == "Dawn") config.startHour = 6.0;
                else if (timeName == "Morning") config.startHour = 9.0;
                else if (timeName == "Noon") config.startHour = 12.0;
                else if (timeName == "Afternoon") config.startHour = 15.0;
                else if (timeName == "Sunset") config.startHour = 18.0;
                else if (timeName == "Night") config.startHour = 0.0;
            }
        }
    }
    system.rebindTargets(makeWeatherTargets());
    if (preserveLook) {
        // Migrate existing live look (authored initialEnvironment or a legacy
        // binary scene bundle) into the profile's current seasonal palette so
        // no stored sky/cloud/fog/water/wind/snow/dust value is discarded.
        if (!system.applyWeatherProfile(profile, reference, config, true, &error,
                                        false)) {
            std::cerr << "[Weather] failed to attach climate profile '" <<
                         profile.metadata.id << "': " << error << std::endl;
            return false;
        }
        WeatherDocument customized;
        if (system.exportCurrentAsWeatherDocument(profile.metadata.id,
                                                  profile.metadata.name,
                                                  customized)) {
            if (!system.applyWeatherProfile(customized, reference, config, true,
                                            &error, true)) {
                std::cerr << "[Weather] failed to apply preserved-look climate '"
                          << profile.metadata.id << "': " << error << std::endl;
                return false;
            }
        } else if (!system.applyWeatherProfile(profile, reference, config, true,
                                               &error, true)) {
            std::cerr << "[Weather] failed to apply climate profile '" <<
                         profile.metadata.id << "': " << error << std::endl;
            return false;
        }
    } else if (!system.applyWeatherProfile(profile, reference, config, true,
                                           &error)) {
        std::cerr << "[Weather] failed to apply climate profile '" <<
                     profile.metadata.id << "': " << error << std::endl;
        return false;
    }
    system.setWeatherProfilePath(resolvedPath);
    captureLiveEnvironment(environment);
    std::cout << "[Weather] climate profile '" << profile.metadata.id
              << "' attached to scene '" << tab.typeId()
              << "' dayDuration=" << system.dayDurationMinutes()
              << "min simulationSpeed=" << system.simulationSpeed()
              << std::endl;
    return true;
}

bool MyApp::applyAuthoredSceneEnvironment(scene::SceneTab& tab) {
    if (!sceneRenderer) return false;
    SceneEnvironment& environment = tab.world().scene().environment();
    if (environment.initialized) return false;
    const auto& document = tab.document();
    if (!document || !document->initialEnvironment.isObject() ||
        document->initialEnvironment.object.empty()) {
        return false;
    }
    activeWeather_ = &environment.weather;
    activeWeather_->rebindTargets(makeWeatherTargets());
    weather::WindSettings& wind = sceneRenderer->vegetationRenderer
        ? sceneRenderer->vegetationRenderer->getWindSettings()
        : environment.wind;
    SceneInitialEnvironmentApplicator::apply(
        document->initialEnvironment, sceneRenderer->getSkySettings(),
        sceneRenderer->getCloudSettings(),
        sceneRenderer->getAtmosphereSettings(), wind,
        tab.world().scene().lights(), environment.weather,
        &settings.volumetricSunlight);
    captureLiveEnvironment(environment);
    std::cout << "[SceneEnvironment] applied authored initialEnvironment for '"
              << tab.typeId() << "'\n";
    return true;
}

void MyApp::finishTabSwitch(scene::SceneTab& to) {
    world = &to.world();
    installGlobalLayersForTab(to);
    sceneRenderer->setWorld(world);
    world->setActiveScene(nullptr);
    useRemote = false;
    // Restore this tab's independent weather/environment document into the
    // live renderer blocks. A never-activated tab inherits the current look
    // unless its document authors an initialEnvironment block.
    SceneEnvironment& environment = activeEnvironment();
    if (!environment.initialized) applyAuthoredSceneEnvironment(to);
    if (environment.initialized) {
        restoreLiveEnvironment(environment);
    } else {
        captureLiveEnvironment(environment);
    }
    // Rebind the weather system, Light widget and radial menu to this tab's
    // independent light collection, then reassert deterministic env overrides.
    bindSceneLighting();
    if (!environment.weather.hasWeatherProfile())
        applyDocumentWeatherProfile(to, environment.initialized);
    applyPersistentEnvOverrides();
    if (to.typeId() == scene::kProceduralTextureLabType) {
        setLabSceneActive(true);
        if (activeWeather_) activeWeather_->setEnabled(false);
        if (proceduralMaterials_) proceduralMaterials_->requestThumbnails();
        labStudioHash_ = 0;
    } else if (labSceneActive_) {
        setLabSceneActive(false);
    }

    // The manager already swapped the shared camera value; the material slots
    // are app-global, so re-point them at this tab's scene type.
    materialOverrides_->configurePatterns(sceneMusicReactive(to));
    selectedTestShape_ = to.testShape();
    treeParams_ = to.treeParams();
    testTextConfig_ = to.testTextConfig();
    const bool testScene = sceneTestShapePicker(to);
    if (testScene && proceduralMaterials_)
        proceduralMaterials_->requestThumbnails();
    contentChunksExpected_.store(0);
    contentStreaming_.store(false);

    // Force handler/collector rebuilds: the new scene's layer ids collide with
    // the outgoing scene's slots.
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        knownLayerIds_.clear();
        collectors.clear();
        layerAddHandlers.clear();
        layerRemoveHandlers.clear();
        brushUndo_.clear();
    }
    raymarchSignaturePrimed_ = false;
    raymarchLayerSignature_ = 0;
    markRaymarchWorldDirty();
    raymarchDirty_ = true;
    raymarchDirtyTime_ = 1.0f;
    ensureLayerHandlers();
    syncLayers();
    // Re-subscribe the incoming tab's loader listener only after the new
    // collectors exist; attachTerrainListener rebinds its handler lambdas. A
    // tab whose content is still building is attached by contentLoadFinished.
    if (to.contentReady()) attachTerrainListener(&to);
    else detachTerrainListener();
    refreshTreeImpostorAssets();
    // Switching to an already-loaded tab has no contentLoadFinished callback;
    // rebuild the cards from the incoming tab's layer assets here.
    refreshTreeFoliageAssets();
    if (testSceneWidget) {
        testSceneWidget->setSelected(selectedTestShape_);
        testSceneWidget->setTextConfig(testTextConfig_);
        testSceneWidget->setMaterialBrushes(testMaterialBrushes_);
        testSceneWidget->setSceneActive(testScene);
        if (testScene && !testSceneWidget->isVisible()) testSceneWidget->show();
    }
    if (treeWidget) {
        const tree::TreePreset preset =
            treePresetForShape(selectedTestShape_);
        treeWidget->setParams(treeParams_);
        treeWidget->setPreset(preset);
        treeWidget->setDefaults(preset != tree::TreePreset::Count
                                    ? tree::treePresetParameters(preset)
                                    : tree::TreeParameters{});
        treeWidget->setSceneActive(testScene);
        treeWidget->setTreeActive(testScene && isTreeShape(selectedTestShape_));
        if (testScene && isTreeShape(selectedTestShape_) &&
            !treeWidget->isVisible()) {
            treeWidget->show();
        }
    }

    if (openWorldTerrainWidget) syncOpenWorldTerrainWidget(false);

    // Re-publish the tab's CPU scene into the newly freed GPU slots. Dispatch
    // synchronously so no worker can still be reading the old world.
    if (to.contentReady()) {
        Scene& scene = world->activeScene();
        for (size_t i = 0; i < scene.layerCount(); ++i) {
            Layer* layer = scene.layerAt(i);
            if (!layer || !layer->enabled()) continue;
            if (layer->isGlobal()) continue; // raymarched; nothing to re-emit
            const Layer::Id id = layer->id();
            Octree::OctreeNodeDataHandler updateHandler;
            {
                std::lock_guard<std::mutex> lock(layersSyncMutex_);
                if (id < 0 || static_cast<size_t>(id) >= collectors.size() ||
                    !collectors[static_cast<size_t>(id)])
                    continue;
                updateHandler = collectors[static_cast<size_t>(id)]->updateHandler;
            }
            scene.invalidateTessellationCache(*layer);
            scene.reemitLayer(*layer, updateHandler);
            dispatchLayerEvents(id);
        }
        if (settings.dropletsEnabled) ensureDroplets();
    }
    startSceneServerIfEnabled();
}

void MyApp::startSceneServerIfEnabled() {
    if (!settings.serveScene || sceneServer || !world) return;
    if (auto* local = dynamic_cast<LocalScene*>(&world->activeScene())) {
        // Phase 5 served-scene policy: serving exposes the complete live tree
        // snapshot to pointer-keyed wire IDs, which cannot represent paged-out
        // chunks. Refuse to start if any registered chunk is not Resident.
        if (ChunkResidencyManager* manager = local->chunkResidency()) {
            for (const ChunkResidencyRecord& rec : manager->records()) {
                if (rec.residency != ChunkResidencyState::Resident) {
                    std::cerr << "[MyApp] scene server refused: residency "
                                 "manager has a non-resident chunk (residency="
                              << chunkResidencyStateName(rec.residency)
                              << "); restore/disable residency before serving"
                              << std::endl;
                    settings.serveScene = false;
                    return;
                }
            }
        }
        sceneServer = std::make_unique<SceneServer>(
            *local, static_cast<uint16_t>(std::clamp(settings.serveScenePort, 1024, 65535)));
        if (agent_) agent_->installHandlers(*sceneServer);
        try {
            sceneServer->start();
        } catch (const std::exception& e) {
            std::cerr << "[MyApp] scene server failed to start: " << e.what() << std::endl;
            sceneServer.reset();
            settings.serveScene = false;
        }
    } else {
        std::cerr << "[MyApp] scene server unavailable: the active scene is remote" << std::endl;
        settings.serveScene = false;
    }
}

void MyApp::contentLoadFinished(scene::SceneTab& tab, bool ok) {
    if (!ok) {
        contentStreaming_.store(false);
        std::cerr << "[MyApp] content load failed: "
                  << (sceneManager_ ? sceneManager_->contentError() : std::string())
                  << "\n";
        if (layersWidget) layersWidget->setAllowStructureEdit(!useRemote);
        if (tab.typeId() == scene::kOpenWorldType && openWorldTerrainWidget) {
            openWorldTerrainWidget->setBusy(false);
            openWorldTerrainWidget->setStatus(
                "Open World terrain rebuild failed: " +
                (sceneManager_ ? sceneManager_->contentError()
                               : std::string("unknown error")));
        }
        return;
    }

    const scene::SceneType* loadedType = sceneManager_
        ? sceneManager_->typeFor(tab) : nullptr;
    if (loadedType && sceneTestShapePicker(tab) && proceduralMaterials_)
        proceduralMaterials_->requestThumbnails();

    // A file load replaces the per-scene layer list; keep the app-global tree
    // layers present in non-Madeira tabs.
    installGlobalLayersForTab(tab);
    // A V5 bundle deserialized its complete weather document off-thread. Apply
    // it here, on the main thread after the build join, then restore the live
    // blocks before rebinding the scene-owned WeatherSystem. V4 bundles only
    // replace the lights (handled by LightCollection's locked load).
    LocalScene& local = tab.world().scene();
    SceneEnvironment loadedEnvironment;
    if (local.takeLoadedEnvironment(loadedEnvironment)) {
        local.environment() = std::move(loadedEnvironment);
    }
    // V8 scene bundles carry a self-contained SurfaceEffectStore document.
    // Legacy bundles (V7 and older) resolve to empty stacks instead of leaking
    // the previous scene's edits.
    {
        const bool fromFile = sceneManager_ && sceneManager_->contentIsFile();
        std::string document;
        bool restored = false;
        if (local.takeLoadedSurfaceEffectDocument(document)) {
            std::string loadError;
            if (surfaceEffectStore.loadFromJsonString(
                    document, materials.size(), &loadError)) {
                restored = true;
                std::cout << "[SurfaceEffects] restored scene bundle ("
                          << surfaceEffectStore.size() << " material stacks)\n";
            } else {
                std::cerr << "[SurfaceEffects] scene bundle rejected: "
                          << loadError << " (using empty stacks)\n";
                for (auto& stack : surfaceEffectStore.stacks) stack.clear();
                surfaceEffectStore.markChanged();
            }
        } else if (fromFile) {
            for (auto& stack : surfaceEffectStore.stacks) stack.clear();
            surfaceEffectStore.markChanged();
        }
        // Headless benchmark profiles also apply to non-lab scenes (for
        // example the realism shoreline water case). The lab configures its
        // own slots later in preRenderPass().
        const bool isLabType = sceneManager_ && sceneManager_->activeType() &&
            sceneManager_->activeType()->id == scene::kSurfaceEffectsLabType;
        if (!isLabType && std::getenv("VULKAN_SURFACE_EFFECT_BENCH") != nullptr)
            applySurfaceEffectBenchmarkProfile(0, kSurfaceEffectLabMaterialBase);
        if (restored || fromFile || std::getenv("VULKAN_SURFACE_EFFECT_BENCH") != nullptr) {
            if (!materialManager.syncSurfaceEffects(surfaceEffectStore, this)) {
                std::cerr << "[SurfaceEffects] restored/benchmark upload rejected: "
                          << materialManager.surfaceEffectError() << "\n";
            }
        }
    }
    SceneEnvironment& environment = local.environment();
    if (!environment.initialized) applyAuthoredSceneEnvironment(tab);
    if (environment.initialized) restoreLiveEnvironment(environment);
    bindSceneLighting();
    if (!environment.weather.hasWeatherProfile())
        applyDocumentWeatherProfile(tab, environment.initialized);
    applyPersistentEnvOverrides();
    if (tab.typeId() == scene::kProceduralTextureLabType) {
        setLabSceneActive(true);
        if (activeWeather_) activeWeather_->setEnabled(false);
        if (proceduralMaterials_) proceduralMaterials_->requestThumbnails();
        labStudioHash_ = 0;
    } else if (labSceneActive_) {
        setLabSceneActive(false);
    }

    Settings loaded;
    if (sceneManager_ && sceneManager_->takeLoadedSettings(loaded)) {
        // Server lifecycle is owned by the running process, not by the scene
        // document: loading a file must never open a listener (or move it off
        // the port an agent is connected to) because the file happened to be
        // saved with the toggle on.
        const bool serveScene = settings.serveScene;
        const int serveScenePort = settings.serveScenePort;
        settings = loaded;
        settings.serveScene = serveScene;
        settings.serveScenePort = serveScenePort;
        // Explicit environment/CLI intent wins over any saved settings.
        if (const char* env = std::getenv("VULKAN_SERVE")) {
            if (env[0] != '0') settings.serveScene = true;
        }
        if (const char* env = std::getenv("VULKAN_SERVE_PORT")) {
            settings.serveScenePort = std::clamp(std::atoi(env), 1024, 65535);
        }
    }
    // Volumetric sunlight is stored in the runtime Settings aggregate; a
    // scene load can restore its authored Settings snapshot, so re-assert the
    // headless volumetric overrides here after the load (same contract as the
    // environment overrides re-applied above for weather/sky).
    applyVolumetricEnvOverrides();
    // Subscribe the loader's live listener only for the tab the renderer is
    // actually displaying. The loader is kept alive by SceneTab.
    if (sceneManager_ && sceneManager_->tabAt(sceneManager_->activeIndex()) == &tab) {
        attachTerrainListener(&tab);
    } else {
        detachTerrainListener();
    }

    selectedTestShape_ = tab.testShape();
    treeParams_ = tab.treeParams();
    testTextConfig_ = tab.testTextConfig();

    // The TestScene is the single-object material/shape showcase. Keep the
    // deterministic view the headless captures use (VULKAN_TEST_SCENE_CLEAN):
    // the droplet rain and wind trails are world effects that cost far more
    // than the twenty-node test object itself, and a perforated CSG pattern
    // (the directional swept-sphere examples) exposes the droplets that the
    // solid sphere would otherwise occlude, roughly doubling a full-screen
    // frame. That could push the first rendered frame past the amdgpu watchdog
    // (device lost) even though the pattern itself now marches cheaply.
    // The widgets can re-enable any of these after the load.
    if (tab.typeId() == scene::kTestType) {
        settings.dropletsEnabled = false;
        settings.windParticlesEnabled = false;
        settings.windRaymarchEnabled = false;
        settings.vegetationEnabled = false;
        settings.grassMode = Settings::GrassMode::None;
        settings.cloudsEnabled = false;
    }
    if (tab.typeId() == scene::kProceduralTextureLabType) {
        settings.dropletsEnabled = false;
        settings.windParticlesEnabled = false;
        settings.windRaymarchEnabled = false;
        settings.vegetationEnabled = false;
        settings.grassMode = Settings::GrassMode::None;
        settings.cloudsEnabled = false;
        settings.raycastPixelSize = 2;
        settings.displacementEnabled = true;
    }
    // Headless preset intent survives scene loads/saved settings and the
    // TestScene clean overrides above; applyGraphicsPreset also re-asserts
    // the headless per-gate A/B overrides.
    GraphicsQuality headlessQuality;
    if (headlessGraphicsQuality(headlessQuality)) {
        applyGraphicsPreset(headlessQuality);
        // Graphics profiles are complete Settings snapshots; keep explicit
        // headless volumetric overrides authoritative after the profile load.
        applyVolumetricEnvOverrides();
    }
    // Data-driven scene programs can author presentation/render gates in
    // `graphicsPolicy`. Apply them after the headless preset and keep explicit
    // headless env overrides authoritative.
    if (const auto& document = tab.document(); document) {
        for (const SceneProgram& program : sceneDocumentPrograms(document.get())) {
        if (program.valid() && program.graphicsPolicyValue().isRecord()) {
            const ExpressionValue policy = program.graphicsPolicyValue();
            auto boolPolicy = [&](const char* key, bool fallback) {
                const ExpressionValue* value = policy.findField(key);
                return value && value->isBool() ? value->boolValue() : fallback;
            };
            auto hasPolicy = [&](const char* key) {
                return policy.findField(key) != nullptr;
            };
            if (hasPolicy("droplets") &&
                std::getenv("VULKAN_DROPLETS") == nullptr &&
                std::getenv("VULKAN_NO_DROPLETS") == nullptr) {
                settings.dropletsEnabled = boolPolicy("droplets", false);
            }
            if (hasPolicy("windParticles")) {
                settings.windParticlesEnabled =
                    boolPolicy("windParticles", settings.windParticlesEnabled);
            }
            if (hasPolicy("windRaymarch") &&
                std::getenv("VULKAN_WIND_RAYMARCH") == nullptr) {
                settings.windRaymarchEnabled =
                    boolPolicy("windRaymarch", settings.windRaymarchEnabled);
            }
            if (hasPolicy("displacement") &&
                std::getenv("VULKAN_DISPLACEMENT") == nullptr) {
                settings.displacementEnabled =
                    boolPolicy("displacement", settings.displacementEnabled);
            }
            if (hasPolicy("tessellation") &&
                std::getenv("VULKAN_TESSELLATION") == nullptr) {
                settings.tessellationEnabled =
                    boolPolicy("tessellation", settings.tessellationEnabled);
            }
            if (std::getenv("VULKAN_GRASS") == nullptr &&
                std::getenv("VULKAN_NO_VEG") == nullptr) {
                if (hasPolicy("vegetation")) {
                    const bool on = boolPolicy("vegetation", true);
                    settings.vegetationEnabled = false;
                    settings.grassMode = on ? Settings::GrassMode::Sdf
                                            : Settings::GrassMode::None;
                    if (!on) settings.sdfVegetation.enabled = false;
                }
                if (const ExpressionValue* grass =
                        policy.findField("grassMode");
                    grass && grass->isString()) {
                    const std::string mode = grass->stringValue();
                    if (mode == "sdf")
                        settings.grassMode = Settings::GrassMode::Sdf;
                    else if (mode == "bladed")
                        settings.grassMode = Settings::GrassMode::Bladed;
                    else
                        settings.grassMode = Settings::GrassMode::None;
                }
            }
        }
        }
    }
    // Scene-document startup policy (for example SDF Materials defaults live
    // 3D geometry on unless the user explicitly disables displacement).
    if (const auto& document = tab.document();
        document && std::getenv("VULKAN_DISPLACEMENT") == nullptr &&
        document->configBool("displacementDefault", false)) {
        settings.displacementEnabled = true;
    }
    if (tab.typeId() == scene::kProceduralTextureLabType) {
        settings.dropletsEnabled = false;
        settings.windParticlesEnabled = false;
        settings.windRaymarchEnabled = false;
        settings.vegetationEnabled = false;
        settings.grassMode = Settings::GrassMode::None;
        settings.cloudsEnabled = false;
        settings.raycastPixelSize = 2;
        settings.displacementEnabled = true;
        if (activeWeather_) activeWeather_->setEnabled(false);
        if (proceduralTextureLabWidget)
            proceduralTextureLabWidget->applyPreviewDebugMode();
        labStudioHash_ = 0;
        std::cout << "[ProceduralTextureLab] loader ready shape="
                  << labShapeName(labState_.viewer.shape)
                  << " entries=" << labState_.entries.size()
                  << " maxActive=" << labState_.distribution.maxActiveMaterials
                  << std::endl;
    }

    // New octree content is the ONE geometry source now (terrain does not
    // mesh), so skip the debounce: the first post-load update rebuilds and
    // uploads the raymarch table immediately.
    markRaymarchWorldDirty();
    raymarchDirty_ = true;
    raymarchDirtyTime_ = 1.0f;

    size_t expected = 0;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        for (auto& c : collectors) {
            if (c) expected += c->size();
        }
    }
    contentChunksExpected_.store(
        static_cast<uint32_t>(std::min<size_t>(expected, UINT32_MAX)),
        std::memory_order_relaxed);

    const bool fromFile = sceneManager_ && sceneManager_->contentIsFile();
    // The loader attached any baked layer impostors during the background
    // build; mirror them on the GPU before the first frame that can draw.
    // Phase 0 L7: this synchronous mirror was previously outside every timer.
    const auto impostorUploadStart = std::chrono::steady_clock::now();
    refreshTreeImpostorAssets();
    const double impostorUploadMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - impostorUploadStart).count();
    std::cout << "[load] impostor upload " << impostorUploadMs << " ms"
              << std::endl;
    refreshTreeFoliageAssets();
    startSceneServerIfEnabled();
    startTessellationThreads(fromFile
        ? "[MyApp::loadSceneFromFile] Scene tessellation complete\n"
        : "[MyApp::generateMap] Scene chunk tessellation complete\n");

    if (settings.dropletsEnabled) ensureDroplets();
    contentStreaming_.store(contentChunksExpected_.load(std::memory_order_relaxed) > 0,
                            std::memory_order_relaxed);
    if (layersWidget) {
        layersWidget->setAllowStructureEdit(!useRemote &&
                                            !contentStreaming_.load());
    }

    if (testSceneWidget) {
        const bool testScene = sceneManager_ &&
                               sceneTestShapePicker(sceneManager_->activeTab());
        testSceneWidget->setSelected(selectedTestShape_);
        testSceneWidget->setTextConfig(testTextConfig_);
        testSceneWidget->setMaterialBrushes(testMaterialBrushes_);
        testSceneWidget->setSceneActive(testScene);
        if (testScene && !testSceneWidget->isVisible()) testSceneWidget->show();
    }
    if (treeWidget) {
        const bool testScene = sceneManager_ &&
                               sceneTestShapePicker(sceneManager_->activeTab());
        const tree::TreePreset preset =
            treePresetForShape(selectedTestShape_);
        treeWidget->setParams(treeParams_);
        treeWidget->setPreset(preset);
        treeWidget->setDefaults(preset != tree::TreePreset::Count
                                    ? tree::treePresetParameters(preset)
                                    : tree::TreeParameters{});
        treeWidget->setSceneActive(testScene);
        treeWidget->setTreeActive(testScene && isTreeShape(selectedTestShape_));
        if (testScene && isTreeShape(selectedTestShape_) &&
            !treeWidget->isVisible()) {
            treeWidget->show();
        }
    }

    if (tab.typeId() == scene::kOpenWorldType && openWorldTerrainWidget) {
        if (!openWorldTerrainWidget->dirty())
            openWorldTerrainWidget->loadApplied(tab.openWorldTerrain());
        openWorldTerrainWidget->setStatus("Open World terrain ready.");
        openWorldTerrainWidget->setBusy(false);
    }

    if (sceneRenderer) sceneRenderer->logMemoryUtilization();
    std::cout << "[MyApp] content ready: expected chunk events="
              << contentChunksExpected_.load(std::memory_order_relaxed)
              << (fromFile ? " (file)" : " (generated)") << "\n";
}

void MyApp::applyMusicSceneAudio() {
    if (!sceneManager_ || sceneManager_->tabCount() == 0 ||
        !sceneMusicReactive(sceneManager_->activeTab()) || !mp3Widget ||
        !sceneMaterials_) {
        return;
    }

    const AudioFeatures& af = mp3Widget->audioFeatures();
    scene::MusicAudioFrame frame;
    frame.playing = mp3Widget->musicPlaying() && af.valid;
    if (frame.playing) {
        frame.amplitude = af.amplitude;
        frame.bass = af.bassEnergy;
        frame.mid = af.midEnergy;
        frame.high = af.highEnergy;
        frame.beat = af.beatIntensity;
    }
    sceneMaterials_->updateMusic(frame);
}

void MyApp::loadRemoteScene() {
    if (!useRemote || !remoteScene) return;
    ensureLayerHandlers();
    // The loader callback is meaningless remotely (no local octree to build);
    // RemoteScene ignores it and replays the server snapshot instead.
    HeightmapIslandTerrain loader;
    std::vector<Octree::OctreeNodeDataHandler> ups, dels;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        ups.reserve(collectors.size());
        dels.reserve(collectors.size());
        for (auto& c : collectors) { ups.push_back(c->updateHandler); dels.push_back(c->deleteHandler); }
    }
    remoteScene->loadScene(loader, ups, dels);
    if (remoteScene->failed() || !remoteScene->isConnected()) {
        // Fall back to LocalScene: drop partial remote events, disconnect,
        // and generate locally instead. The renderer never saw a mix because
        // nothing was dispatched yet (dispatch starts below, only on success).
        std::cout << "[MyApp::loadRemoteScene] snapshot failed; falling back to LocalScene\n";
        {
            std::lock_guard<std::mutex> lock(layersSyncMutex_);
            for (auto& c : collectors) c->clear();
        }
        remoteScene->disconnect();
        remoteScene.reset();
        useRemote = false;
        if (world) world->setActiveScene(nullptr);
        if (sceneManager_) sceneManager_->requestGenerate(scene::kMainType, {});
        return;
    }
    std::cout << "[MyApp::loadRemoteScene] snapshot replayed; starting live dispatch\n";
    startRemoteDispatchLoop();
}

void MyApp::postSubmit() {
    // ── Scene manager pump ───────────────────────────────────────────────
    // The manager finalizes finished builds, then consumes tab/content
    // requests. It never runs during frame recording: postSubmit is after
    // present, so the GPU state changes it triggers cannot split a frame.
    if (sceneManager_) {
        // Headless multi-tab validation (VULKAN_TAB_TEST): create, switch,
        // load, switch back and close before the bench exits.
        if (tabTestPhase_ >= 0) {
            if (tabTestPhase_ == 0 && sceneManager_->activeIndex() == 0 &&
                sceneManager_->contentReady()) {
                tabTestPhase_ = 1;
                sceneManager_->requestNewTab(
                    scene::kTestType,
                    scene::LoadOptions{selectedTestShape_}, true);
            } else if (tabTestPhase_ == 1 &&
                       sceneManager_->activeIndex() == 1 &&
                       sceneManager_->contentReady() &&
                       sceneManager_->activeType() != nullptr &&
                       sceneManager_->activeType()->id == scene::kTestType) {
                tabTestPhase_ = 2;
                sceneManager_->requestClose(1);
            } else if (tabTestPhase_ == 2 &&
                       sceneManager_->activeIndex() == 0 &&
                       sceneManager_->tabCount() == 1) {
                tabTestPhase_ = 3;
                // T9: this restarts the bench window (the ready counter goes
                // back to 0), so the means, the percentile samples and the
                // sample gate restart with it; otherwise a multi-phase run
                // mixed the two scenes (mean over both, median over one).
                benchReadyFrames_ = 0;
                benchSampledReadyFrames_ = 0;
                benchFrames_ = 0;
                benchSumGpu_ = benchSumPost_ = benchSumSky_ = 0.0;
                benchSumCpuUpdate_ = benchSumCpuRecord_ = 0.0;
                benchSumCull_ = benchSumBrush_ = benchSumVideo_ = 0.0;
                benchSumCards_ = benchSumImpostors_ = 0.0;
                benchSumTraversal_ = benchSumSolid_ = benchSumVeg_ = 0.0;
                benchSumCpuRecordCull_ = benchSumCpuRecordUbo_ = 0.0;
                benchSumCpuRecordDesc_ = benchSumCpuRecordBarrier_ = 0.0;
                benchGpuSamples_.clear();
                benchCpuUpdateSamples_.clear();
                benchCpuRecordSamples_.clear();
                std::cout << "[MyApp] tab test complete: second tab loaded, "
                             "switched back and closed\n";
            }
        }
        sceneManager_->poll();
        pollGlobalTrees();
        if (sceneManager_->tabCount() == 0) {
            uiActiveTab_ = 0;
        } else if (uiActiveTab_ >= sceneManager_->tabCount()) {
            uiActiveTab_ = sceneManager_->tabCount() - 1;
        }
        pruneSceneWindows();
    }

    // H3 (perf report 29): follow the overlay settings every frame. The widget
    // writes settings.showSDFDebug / showBoundingBoxes directly, so this is the
    // single place that turns them into collection gates (a toggle-on also runs
    // the one-shot re-collection). Steady state is four relaxed atomic loads.
    // S2: the recollect walk reads the octree; do not run it while the content
    // worker holds the tree's write lock.
    if (!sceneContentLoading()) applyDebugOverlaySettings();
    pollBlenderExport();
    // Droplet diagnostics: throttled counter readback (never in the hot path).
    droplets_.updateStats(settings, lastFrameDelta);
    // Lazy bring-up: toggling the master gate on after startup builds the sim.
    // S2: never build it before the octree content exists (the old ordering
    // built a one-node table against an empty tree and never refreshed it).
    if (sceneContentReady() &&
        !sceneContentLoading() &&
        settings.dropletsEnabled && sceneRenderer && !droplets_.ready()) {
        ensureDroplets();
    }

    // Scene server: start/stop with the settings toggle (or VULKAN_SERVE=1).
    // Only a LocalScene can be served; a remote scene already has a server.
    // S2: start it only after the content tree is final.
    if (sceneContentReady() &&
        !sceneContentLoading() &&
        settings.serveScene && !sceneServer && world) {
        startSceneServerIfEnabled();
    } else if (!settings.serveScene && sceneServer) {
        sceneServer->stop();
        sceneServer.reset();
    }
    // VULKAN_STREAM_DIAG=1: periodic chunk-streaming counters (loaded/tracked
    // per layer + the cull's visible counts) so a headless run can be checked
    // for permanently missing regions without reading the UI overlay.
    if (std::getenv("VULKAN_STREAM_DIAG") != nullptr && sceneRenderer) {
        static auto lastDiag = std::chrono::steady_clock::now();
        const auto now = std::chrono::steady_clock::now();
        static int diagTick = 0;
        if (std::chrono::duration<double>(now - lastDiag).count() >= 20.0) {
            lastDiag = now;
            const size_t solidLoaded = sceneRenderer->solidRenderer
                ? sceneRenderer->solidRenderer->getIndirectRenderer().getMeshCount() : 0;
            const size_t waterLoaded = 0; // water is SDF-raymarched
            const StreamStats ss = sceneRenderer->streamStats();
            std::cout << "[stream-diag] tick=" << ++diagTick
                      << " solidLoaded=" << solidLoaded << " waterLoaded=" << waterLoaded
                      << " tracked=" << sceneRenderer->getRegisteredModelCount()
                      << " opaqueVisible=" << sceneRenderer->getLastOpaqueVisible()
                      << " transparentVisible=" << sceneRenderer->getLastTransparentVisible()
                      << " | topoReady=" << ss.topologyReady
                      << " topoUpToDate=" << ss.topologyUpToDate
                      << " topoUnavailable=" << ss.topologyUnavailable
                      << " built=" << ss.residentBuilt
                      << " empty=" << ss.residentEmpty
                      << " failed=" << ss.residentFailed
                      << " cpuFallback=" << ss.cpuFallback
                      << std::endl;
            if (std::getenv("VULKAN_CHUNK_PROFILE") != nullptr)
                sceneRenderer->logChunkMeshProfiles();
        }
    }
    // Mixer edits (src/ui/widgets/scene setup) bump the library revision; the upload
    // is a no-op unless a parameter actually changed.
    materialMixManager.uploadIfDirty(this, materialMixLibrary);

    // Headless validation hook: exercise the same profile/generation path the
    // Procedural Materials widget uses once the scene is ready, without a
    // restart or terrain rebuild. VULKAN_PROCEDURAL_STATS / TEST_EDIT are
    // debug-only; the normal path performs no readback.
    if (!proceduralLiveTestDone_ && proceduralMaterials_ &&
        sceneContentReady() && !sceneContentLoading()) {
        if (const char* edit = std::getenv("VULKAN_PROCEDURAL_TEST_EDIT")) {
            proceduralLiveTestDone_ = true;
            const std::string kind(edit);
            uint32_t targetBase = 57;  // Pavement_Brick_001
            if (kind == "brick") {
                ProceduralTextureSettings& s = proceduralMaterials_->settings(targetBase);
                s.primaryColor = glm::vec3(0.52f, 0.10f, 0.06f);
                s.secondaryColor = glm::vec3(0.72f, 0.26f, 0.12f);
                s.jointDepth = 0.95f;
                s.mossAmount = 0.70f;
                s.erosion = 0.75f;
                s.roughness = 0.55f;
                s.shininess = 0.65f;
                proceduralMaterials_->selectPreview(targetBase);
                proceduralMaterials_->ensureBase(targetBase, false);
                proceduralMaterials_->notifyEdited(targetBase);
            } else if (kind == "color") {
                targetBase = 7;
                ProceduralTextureSettings& s = proceduralMaterials_->settings(targetBase);
                s.primaryColor = glm::vec3(0.42f, 0.08f, 0.06f);
                s.secondaryColor = glm::vec3(0.72f, 0.24f, 0.10f);
                proceduralMaterials_->selectPreview(targetBase);
                proceduralMaterials_->ensureBase(targetBase, false);
                proceduralMaterials_->notifyEdited(targetBase);
            } else if (kind == "group") {
                targetBase = 3;
                proceduralMaterials_->selectPreview(targetBase);
                proceduralMaterials_->ensureBrush(makeProceduralBrush(3), true);
                ProceduralTextureSettings& s = proceduralMaterials_->settings(targetBase);
                s.subtype = 3;  // Tall Grass
                s.colorVariation = 0.95f;
                proceduralMaterials_->notifyEdited(targetBase);
            } else if (kind == "all_families") {
                // Generate one representative of every family synchronously.
                static const uint32_t reps[] = {1, 3, 7, 8, 70, 49, 57, 35, 53, 29, 5, 90, 4};
                for (uint32_t b : reps)
                    proceduralMaterials_->ensureBase(b, true);
                targetBase = reps[0];
            } else if (kind == "all_bases") {
                for (uint32_t b = 0; b < proceduralMaterials_->baseCount(); ++b)
                    proceduralMaterials_->ensureBase(b, true);
                targetBase = 0;
            } else if (kind == "preview") {
                // Select an already-generated base: exercises the preview-only
                // dispatch path (GENERAL transition, no surface/normal work).
                targetBase = 7;
                proceduralMaterials_->ensureBase(targetBase, true);
                proceduralMaterials_->selectPreview(targetBase);
            } else if (kind == "resolution") {
                settings.textureArraySize = 512;
            }
            std::cout << "[ProceduralMaterials] headless live edit: " << kind
                      << " base=" << targetBase << " (no scene rebuild)"
                      << std::endl;
        }
    }
    if (!proceduralStatsLogged_ && proceduralMaterials_ &&
        sceneContentReady() && !sceneContentLoading() &&
        std::getenv("VULKAN_PROCEDURAL_STATS") != nullptr) {
        proceduralStatsLogged_ = true;
        const int pb = proceduralMaterials_->previewBase();
        proceduralMaterials_->logState("stats", pb >= 0 ? static_cast<uint32_t>(pb) : 0u);
    }

    // Video textures: advance playback clocks, publish decoded frames into the
    // array layers and log diagnostics on request. This never blocks: when the
    // requested frame is not decoded yet the layer keeps the previous frame.
    if (videoTextureService) {
        videoTextureService->update(std::clamp(lastFrameDelta, 0.0f, 0.25f));
    }

    if (brushApplyToScenePending && !sceneContentLoading()) {
        brushApplyToScenePending = false;
        applyBrushToScene();
        // The table rebuild itself is deferred to the next update(): postSubmit
        // runs after this frame's submission, so touching the current frame
        // slot's descriptors here would update a set still in use by the
        // pending command buffer (VUID-vkUpdateDescriptorSets-None-03047).
        // update() runs after the slot fence wait, and the dirty timestamp is
        // past the debounce so the next recorded frame already contains the
        // stroke.
        raymarchDirty_ = true;
        raymarchDirtyTime_ = 1.0f;
    }

    // Loader-owned live work (Main's infinite terrain). The listener only set
    // a pending flag during CameraMovedEvent dispatch; the octree apply happens
    // here, after present, so its exclusive tree lock cannot split a frame.
    processTerrainListenerWork();

    // Agent brush tasks are likewise applied after present; each one replies to
    // its waiting WebSocket/HTTP client once the octree edit has completed. The
    // SDF raymarch table refresh follows in the next update().
    if (agent_) agent_->processBrushTasks();

    if (remoteLoadPending && !sceneContentLoading()) {
        remoteLoadPending = false;
        loadRemoteScene();
        if (sceneRenderer) sceneRenderer->logMemoryUtilization();
    }

    // S2: the streaming indicator lives until every layer worker has finished
    // dispatching and the main thread has drained the pending publish queue.
    if (contentStreaming_.load(std::memory_order_relaxed) &&
        !sceneDispatchRunning_.load(std::memory_order_acquire) &&
        sceneRenderer && sceneRenderer->getPendingMeshCount() == 0) {
        contentStreaming_.store(false, std::memory_order_relaxed);
        if (layersWidget) layersWidget->setAllowStructureEdit(!useRemote);
    }
    startPendingAnimationAutoTest();
}



// ── Headless Animation Studio autotest (VULKAN_ANIMATION_AUTOTEST) ──────────
// Drives the real offline pipeline from a scripted camera/light/environment
// project and exits when the render/encode finishes. Used by
// scripts/test_animation_studio.sh and available for CI diagnostics.
void MyApp::checkAnimationAutoTest() {
    if (!animationStudio_) return;
    if (!animationAutoTestParsed_) {
        animationAutoTestParsed_ = true;
        const char* mode = std::getenv("VULKAN_ANIMATION_AUTOTEST");
        if (mode && *mode) {
            animationAutoTestEnabled_ = true;
            if (const char* c = std::getenv("VULKAN_ANIMATION_CANCEL_AFTER"))
                animationAutoTestCancelAfter_ = std::atoi(c);
            if (const char* c = std::getenv("VULKAN_ANIMATION_CANCEL_SEQUENCE"))
                animationAutoTestCancelSequence_ = std::atoi(c);
            if (const char* c = std::getenv("VULKAN_ANIMATION_SIMULATE_ESC"))
                animationAutoTestSimulateEsc_ = std::atoi(c) != 0;
            if (const char* c = std::getenv("VULKAN_ANIMATION_ENCODE_CANCEL_AFTER")) {
                animationAutoTestEncodeCancelAfter_ = std::atoi(c);
                if (animationStudio_)
                    animationStudio_->setEncodeCancelAfterFramesForTest(
                        animationAutoTestEncodeCancelAfter_);
            }
        }
    }
    if (!animationAutoTestEnabled_) return;
    // Dedicated cinematic/scene autotests own a scene type; request its load
    // through SceneManager before waiting for content/raymarch/procedural
    // readiness.
    if (!animationAutoTestStarted_ && !animationAutoTestWallSceneRequested_) {
        const char* modeEnv = std::getenv("VULKAN_ANIMATION_AUTOTEST");
        const std::string mode = modeEnv ? modeEnv : "";
        const char* wantedType = nullptr;
        if (mode == "wall_destruction") wantedType = scene::kWallDestructionType;
        else if (mode == "real_brick_wall" || mode == "real-brick-wall" ||
                 mode == "real_brick_destruction" ||
                 mode == "real-brick-wall-destruction")
            wantedType = scene::kRealBrickWallDestructionType;
        else if (mode == "brick_text") wantedType = scene::kBrickTextCinematicType;
        else if (mode == "procedural_biomes") wantedType = scene::kProceduralBiomeTextType;
        else if (mode == "main" || mode == "main_forest" ||
                 mode == "main_grass_forest" || mode == "main-forest")
            wantedType = scene::kMainType;
        else if (mode == "matrix_sphere" || mode == "matrix-sphere")
            wantedType = scene::kMatrixSphereType;
        else if (ClothesLabShowcaseProject::isAutotestMode(mode))
            wantedType = ClothesLabShowcaseProject::kSceneTypeId;
        else if (StadiumHumanWalkProject::isAutotestMode(mode))
            wantedType = scene::kFootballStadiumHumanWalkType;
        else if (mode == "football_stadium" || mode == "football-stadium" ||
                 mode == "football_stadium_night" || mode == "football-stadium-night")
            wantedType = scene::kFootballStadiumType;
        else if (MadeiraCinematicProject::isAutotestMode(mode))
            wantedType = scene::kMadeiraRiverCinematicType;
        else if (BrushShowcaseProject::isAutotestMode(mode))
            wantedType = scene::kBrushShowcaseType;
        else if (HumanAnatomyValidationProject::isAutotestMode(mode))
            wantedType = HumanAnatomyValidationProject::kSceneTypeId;
        else if (HumanLocomotionValidationProject::isAutotestMode(mode))
            wantedType = HumanLocomotionValidationProject::kSceneTypeId;
        else if (HumanEnvironmentInteractionValidationProject::isAutotestMode(mode))
            wantedType = HumanEnvironmentInteractionValidationProject::kSceneTypeId;
        else if (HumanSocialInteractionValidationProject::isAutotestMode(mode))
            wantedType = HumanSocialInteractionValidationProject::kSceneTypeId;
        else if (HumanVoiceSpeechValidationProject::isAutotestMode(mode))
            wantedType = HumanVoiceSpeechValidationProject::kSceneTypeId;
        else if (mode == "human_walk" || mode == "human-walk" ||
                 mode == "human_character_walk" ||
                 mode == "human_character_walk_in_place" ||
                 mode == "human_walk_in_place" ||
                 mode == "human-walk-in-place")
            wantedType = scene::kHumanCharacterType;
        if (wantedType) {
            animationAutoTestWallSceneRequested_ = true;
            const scene::SceneType* activeType =
                sceneManager_ ? sceneManager_->activeType() : nullptr;
            if (sceneManager_ && (!activeType ||
                activeType->id != std::string(wantedType))) {
                sceneManager_->requestGenerate(wantedType, {});
                return;
            }
        }
    }
    const auto diag = animationStudio_->diagnostics();
    if (!animationAutoTestStarted_ && !animationAutoTestPendingStart_) {
        const bool raymarchReady =
            useRemote || !sceneRenderer || !sceneRenderer->octreeRaymarchRenderer ||
            (raymarchTable_.version != 0 && !raymarchBuildFuture_.valid());
        const bool proceduralPipelinesReady =
            useRemote || !sceneRenderer || !sceneRenderer->octreeRaymarchRenderer ||
            !sceneRenderer->octreeRaymarchRenderer->proceduralPipelinesPending();
        const bool samplesReady =
            useRemote || !sceneRenderer || !sceneRenderer->octreeRaymarchRenderer ||
            (raymarchSamplesPublished_ && !raymarchSamplesFuture_.valid());
        const bool sdfGrassReady = useRemote || sdfGrassSceneReady();
        // Dedicated pitch scenes (stadium) have no biome raymarch samples, so
        // their SDF grass readiness is the uploaded pitch scene itself.
        const scene::SceneType* waitSceneType =
            sceneManager_ ? sceneManager_->activeType() : nullptr;
        const SceneDocument* waitDocument =
            waitSceneType && waitSceneType->document
                ? waitSceneType->document.get() : nullptr;
        const bool waitPitchActive =
            waitDocument != nullptr && settings.sdfVegetation.enabled &&
            SdfPitchGrass::configFromConfiguration(
                waitDocument->sceneConfiguration).enabled;
        const bool waitPitchReady = !waitPitchActive ||
            (sdfPitchSceneBuilt_ && !sdfPitchScene_.containers().empty());
        const bool sdfLeafActiveForWait =
            settings.sdfVegetation.enabled && settings.sdfVegetation.sdfLeaves;
        const bool sdfLeafReady = useRemote || !sceneRenderer ||
            !sceneRenderer->sdfRenderer || !sdfLeafActiveForWait ||
            (sdfLeafSceneBuilt_ && sdfLeafSceneSig_ == sdfLeafSceneSignature());
        const bool globalTreesReady =
            useRemote || !globalTrees_ ||
            (!globalTrees_->building() &&
             (!globalTrees_->complete() || globalTrees_->published()));
        // Scene-local forests (Madeira/Lisbon) stamp off-thread and attach
        // their per-layer foliage/impostor assets through LocalScene's late
        // binding; an offline cinematic must wait for the settled forest
        // before recording frames.
        const bool sceneForestAssetsReadyNow =
            useRemote || sceneForestAssetsReady();
        const bool readyNow = sceneContentReady() && !sceneContentLoading() &&
            proceduralPipelinesReady &&
            (waitPitchActive
                 ? (waitPitchReady && raymarchReady && samplesReady)
                 : (raymarchReady && samplesReady && sdfGrassReady &&
                    sdfLeafReady && globalTreesReady &&
                    sceneForestAssetsReadyNow));
        if (readyNow) {
            // Require consecutive ready frames so the first post-content frame
            // has a chance to request and adopt the live procedural shader
            // variant before the offline render starts.
            if (++animationAutoTestReadyFrames_ >= 3)
                animationAutoTestPendingStart_ = true;
        } else {
            animationAutoTestReadyFrames_ = 0;
        }
        return;
    }
    if (animationAutoTestStarted_ && animationAutoTestCancelAfter_ >= 0 &&
        !animationAutoTestCancelDone_ && diag.renderActive &&
        (animationAutoTestCancelSequence_ < 0 ||
         diag.sequenceIndex == animationAutoTestCancelSequence_) &&
        static_cast<int>(diag.submittedFrames) >= animationAutoTestCancelAfter_) {
        animationAutoTestCancelDone_ = true;
        if (animationAutoTestSimulateEsc_) {
            std::cout << "[AnimationStudioTest] simulating ESC key after "
                      << diag.submittedFrames << " submitted frames\n";
            animationStudio_->simulateEscapeKeyForTest(true);
            return;
        }
        std::cout << "[AnimationStudioTest] cancelling after "
                  << diag.submittedFrames << " submitted frames\n";
        animationStudio_->cancelRender();
        return;
    }
    if (animationAutoTestStarted_ && animationAutoTestEncodeCancelAfter_ >= 0 &&
        !animationAutoTestEncodeCancelDone_ && diag.mp4Encoding &&
        diag.mp4Progress >= animationAutoTestEncodeCancelAfter_) {
        animationAutoTestEncodeCancelDone_ = true;
        std::cout << "[AnimationStudioTest] cancelling MP4 encode after "
                  << diag.mp4Progress << " encoded frames\n";
        animationStudio_->cancelRender();
        return;
    }
    if (animationAutoTestStarted_ && !animationAutoTestPendingStart_ &&
        !diag.renderActive && !diag.mp4Encoding && !diag.offlineSessionActive &&
        diag.state == AnimationStudioController::RenderState::Idle) {
        std::cout << "[AnimationStudioTest] complete encoded=" << diag.encodedFrames
                  << " submitted=" << diag.submittedFrames
                  << " skipped=" << diag.skippedFrames
                  << " failed=" << diag.failedFrames
                  << " error=\"" << diag.errorMessage << "\""
                  << " output=\"" << diag.outputDirectory << "\""
                  << " status=\"" << diag.statusMessage << "\"" << std::endl;
        animationAutoTestEnabled_ = false;
        requestClose();
    }
}

void MyApp::startPendingAnimationAutoTest() {
    if (!animationAutoTestEnabled_ || !animationStudio_ || !animationAutoTestPendingStart_) return;
    const char* modeEnv = std::getenv("VULKAN_ANIMATION_AUTOTEST");
    const std::string mode = modeEnv ? modeEnv : "png";
    animationAutoTestPendingStart_ = false;
    if (animationAutoTestEncodeCancelAfter_ >= 0)
        animationStudio_->setEncodeCancelAfterFramesForTest(animationAutoTestEncodeCancelAfter_);
    auto envInt = [](const char* name, int fallback) {
        const char* v = std::getenv(name);
        return v && *v ? std::atoi(v) : fallback;
    };
    auto envStr = [](const char* name, const std::string& fallback) {
        const char* v = std::getenv(name);
        return std::string(v && *v ? v : fallback.c_str());
    };
    auto logResumeInfo = [&]() {
        const AnimationExportResumeInfo info = animationStudio_->exportResumeInfo();
        std::cout << "[AnimationStudioTest] resume detected=" << (info.detected ? 1 : 0)
                  << " recoverable=" << (info.recoverable ? 1 : 0)
                  << " complete=" << (info.complete ? 1 : 0)
                  << " mismatch=" << (info.identityMismatch ? 1 : 0)
                  << " corrupt=" << (info.manifestCorrupt ? 1 : 0)
                  << " stage=" << static_cast<int>(info.stage)
                  << " completed=" << info.completedFrames
                  << " remaining=" << info.remainingFrames
                  << " total=" << info.totalFrames
                  << " firstMissing=" << info.firstMissingFrame
                  << " invalid=" << info.invalidFrameCount
                  << " animation=\"" << info.animationName << "\""
                  << " sequence=\"" << info.sequenceName << "\""
                  << std::endl;
    };
    const int frames = std::max(1, envInt("VULKAN_ANIMATION_FRAMES", 3));
    const int start = std::max(0, envInt("VULKAN_ANIMATION_START", 0));
    const uint32_t width = static_cast<uint32_t>(std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 320)));
    const uint32_t height = static_cast<uint32_t>(std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 180)));
    const std::string outDir = envStr("VULKAN_ANIMATION_OUTPUT",
        (mode == "wall_destruction" || mode == "real_brick_wall" ||
         mode == "real-brick-wall" || mode == "real_brick_destruction" ||
         mode == "real-brick-wall-destruction" || mode == "brick_text" ||
         mode == "procedural_biomes" || mode == "matrix_sphere" ||
         mode == "matrix-sphere" || mode == "main" || mode == "main_forest" ||
         mode == "main_grass_forest" || mode == "main-forest" ||
         mode == "football_stadium" ||
         mode == "football-stadium" || mode == "football_stadium_night" ||
         mode == "football-stadium-night" || mode == "human_walk" ||
         mode == "human-walk" || mode == "human_character_walk" ||
         mode == "human_walk_in_place" || mode == "human-walk-in-place" ||
         mode == "human_character_walk_in_place" ||
         HumanAnatomyValidationProject::isAutotestMode(mode) ||
         HumanLocomotionValidationProject::isAutotestMode(mode) ||
         HumanEnvironmentInteractionValidationProject::isAutotestMode(mode) ||
         HumanSocialInteractionValidationProject::isAutotestMode(mode) ||
         HumanVoiceSpeechValidationProject::isAutotestMode(mode) ||
         MadeiraCinematicProject::isAutotestMode(mode) ||
         BrushShowcaseProject::isAutotestMode(mode) ||
         ClothesLabShowcaseProject::isAutotestMode(mode) ||
         StadiumHumanWalkProject::isAutotestMode(mode))
            ? SettingsDocument::loadActive().animationOutputDirectory()
            : "animation_autotest");
    // Restart-acceptance runs reuse the exact project document saved by the
    // first process (a user reopening the same .vkanim), instead of rebuilding
    // live editor tracks from scene state that can drift slightly.
    if (envInt("VULKAN_ANIMATION_LOAD_PROJECT", 0) != 0 &&
        mode != "encode" && mode != "vkanim" &&
        std::filesystem::exists(outDir + "/animation_project.anim.json")) {
        std::string loadError;
        if (animationStudio_->loadProject(outDir + "/animation_project.anim.json",
                                          &loadError)) {
            animationStudio_->configureClockForActiveSequence();
            animationStudio_->clock().setFrame(0);
            animationAutoTestStarted_ = true;
            animationAutoTestPendingStart_ = false;
            logResumeInfo();
            const std::string action = envStr("VULKAN_ANIMATION_ACTION", "start");
            bool ok = false;
            std::string actionError;
            if (mode == "sequences") {
                ok = animationStudio_->startRenderAllSequences(true);
                actionError = animationStudio_->lastErrorMessage();
            } else if (action == "restart") {
                ok = animationStudio_->startRestartExport(&actionError);
            } else if (action == "resume") {
                ok = animationStudio_->startResumeExport(&actionError);
            } else {
                ok = animationStudio_->startRender();
                actionError = animationStudio_->lastErrorMessage();
            }
            if (!ok) {
                std::cout << "[AnimationStudioTest] startRender failed: "
                          << (actionError.empty()
                                  ? animationStudio_->lastErrorMessage()
                                  : actionError)
                          << std::endl;
                animationAutoTestEnabled_ = false;
                requestClose();
            }
            return;
        }
    }
    if (mode == "encode") {
        std::string loadError;
        if (!animationStudio_->loadProject(outDir + "/animation_project.anim.json", &loadError)) {
            std::cout << "[AnimationStudioTest] encode load failed: " << loadError << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        animationAutoTestStarted_ = true;
        logResumeInfo();
        if (!animationStudio_->startEncodeCompletedSequence()) {
            std::cout << "[AnimationStudioTest] startEncodeCompletedSequence failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (mode == "sequences") {
        AnimationProject& project = animationStudio_->project();
        project = AnimationProject{};
        project.name = "Animation Sequence Autotest";
        project.sceneTitle = "Autotest Scene";
        project.scenePath = "autotest";
        project.setFrameRate(30.0);
        project.durationSeconds = 0.1;
        project.sequences.clear();
        project.activeSequenceIndex = 0;
        std::string addError;
        if (!animationStudio_->addBulletAnimationSequence(&addError) ||
            !animationStudio_->addParticlePhysicsSequence(&addError)) {
            std::cout << "[AnimationStudioTest] sequence preset creation failed: "
                      << addError << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        RenderSettings base;
        base.width = width;
        base.height = height;
        base.outputDirectory = outDir;
        base.outputMode = OutputMode::Mp4;
        base.streamingEncode = false;
        base.imageFormat = ImageFormat::Png;
        base.videoCodec = VideoCodec::H264;
        base.crf = 28;
        base.audioEnabled = false;
        base.frameRangeAll = true;
        base.frameStart = -1;
        base.frameEnd = -1;
        const bool sequenceResume = envInt("VULKAN_ANIMATION_RESUME", 0) != 0;
        base.resume = sequenceResume;
        base.overwriteExisting = !sequenceResume;
        base.qualityPreset = RenderQualityPreset::Custom;
        base.overrideRaycastPixelSize = -1;
        base.overrideSdfMaxSteps = -1;
        base.overrideSdfSmokeSamples = -1;
        base.overrideShadowMaxSteps = -1;
        base.overrideVegetationRenderScalePercent = -1;
        base.overrideCloudRaymarchSteps = -1;
        base.overrideCloudLightSteps = -1;
        base.overrideReflections = -1;
        base.overrideRefractions = -1;
        base.overrideShadows = -1;
        base.overrideClouds = -1;
        base.overrideVegetation = -1;
        base.overrideRayMarching = -1;
        project.renderSettings = base;
        for (size_t i = 0; i < project.sequences.size(); ++i) {
            AnimationSequence& seq = project.sequences[i];
            seq.renderSettings = base;
            seq.renderSettings.videoPath = (i == 0 ? "bullet_animation.mp4"
                                                   : "particle_physics.mp4");
            seq.durationSeconds = (i == 0) ? (3.0 / 30.0) : (5.0 / 30.0);
        }
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::string saveErr;
        project.saveToFile(outDir + "/animation_project.anim.json", &saveErr);
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        logResumeInfo();
        if (!animationStudio_->startRenderAllSequences(true)) {
            std::cout << "[AnimationStudioTest] startRenderAllSequences failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (mode == "vkanim") {
        const std::string projectPath = envStr("VULKAN_ANIMATION_PROJECT", "");
        std::string loadError;
        std::cout << "[AnimationStudioTest] vkanim load: " << projectPath << std::endl;
        if (projectPath.empty() ||
            !animationStudio_->loadProject(projectPath, &loadError)) {
            std::cout << "[AnimationStudioTest] vkanim load failed: "
                      << (projectPath.empty() ? "VULKAN_ANIMATION_PROJECT not set" : loadError)
                      << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] vkanim load complete, starting render" << std::endl;
        AnimationProject& project = animationStudio_->project();
        RenderSettings& rs = project.activeSequence().renderSettings;
        rs.width = width;
        rs.height = height;
        rs.outputDirectory = outDir;
        rs.manifestPath = "manifest.json";
        rs.videoPath = "autotest.mp4";
        rs.outputMode = OutputMode::Mp4;
        rs.streamingEncode = false;
        rs.imageFormat = ImageFormat::Png;
        rs.videoCodec = VideoCodec::H264;
        rs.crf = 28;
        rs.audioEnabled = false;
        rs.frameRangeAll = true;
        rs.frameStart = -1;
        rs.frameEnd = -1;
        rs.resume = false;
        rs.overwriteExisting = true;
        // Keep the caller's explicit graphics quality preset (maximum via
        // VULKAN_GRAPHICS_QUALITY) instead of overriding with Standard.
        rs.qualityPreset = RenderQualityPreset::Custom;
        rs.overrideRaycastPixelSize = -1;
        rs.overrideSdfMaxSteps = -1;
        rs.overrideSdfSmokeSamples = -1;
        rs.overrideShadowMaxSteps = -1;
        rs.overrideVegetationRenderScalePercent = -1;
        rs.overrideCloudRaymarchSteps = -1;
        rs.overrideCloudLightSteps = -1;
        rs.overrideReflections = -1;
        rs.overrideRefractions = -1;
        rs.overrideShadows = -1;
        rs.overrideClouds = -1;
        rs.overrideVegetation = -1;
        rs.overrideRayMarching = -1;
        project.renderSettings = rs;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        logResumeInfo();
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] vkanim startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    // Shared 4 s / 30 FPS 1280x720 MP4 H.264 render settings for the
    // cinematic autotests. Custom + -1 sentinels preserve the caller's
    // Maximum graphics-quality environment (shadows, reflections, clouds,
    // GI, procedural path, etc.).
    auto makeCinematicRenderSettings = [&](const char* videoName,
                                           const std::string& outDirPath,
                                           uint32_t w, uint32_t h) {
        RenderSettings rs;
        rs.width = w;
        rs.height = h;
        rs.outputDirectory = outDirPath;
        rs.manifestPath = "manifest.json";
        rs.videoPath = videoName;
        rs.outputMode = OutputMode::Mp4;
        rs.streamingEncode = false;
        rs.keepImageSequence = false;
        rs.imageFormat = ImageFormat::Png;
        rs.videoCodec = VideoCodec::H264;
        rs.crf = 18;
        rs.audioEnabled = false;
        rs.frameRangeAll = true;
        rs.frameStart = -1;
        rs.frameEnd = -1;
        // Optional resume of an interrupted long render: completed PNG frames
        // recorded in manifest.json under the same settings are skipped.
        rs.resume = envInt("VULKAN_ANIMATION_RESUME", 0) != 0;
        rs.overwriteExisting = !rs.resume;
        rs.motionBlur = false;
        rs.temporalSamples = 1;
        rs.qualityPreset = RenderQualityPreset::Custom;
        rs.overrideRaycastPixelSize = -1;
        rs.overrideSdfMaxSteps = -1;
        rs.overrideSdfSmokeSamples = -1;
        rs.overrideShadowMaxSteps = -1;
        rs.overrideVegetationRenderScalePercent = -1;
        rs.overrideCloudRaymarchSteps = -1;
        rs.overrideCloudLightSteps = -1;
        rs.overrideReflections = -1;
        rs.overrideRefractions = -1;
        rs.overrideShadows = -1;
        rs.overrideClouds = -1;
        rs.overrideVegetation = -1;
        rs.overrideRayMarching = -1;
        return rs;
    };
    // Quick still-frame inspection hook (diagnostics): render one PNG frame of
    // the cinematic sequence without running the full 120-frame export.
    auto applyPreviewOverride = [&](RenderSettings& rs) {
        if (const char* pf = std::getenv("VULKAN_ANIMATION_PREVIEW_FRAME")) {
            const int frame = std::max(0, std::atoi(pf));
            rs.frameRangeAll = false;
            rs.frameStart = frame;
            rs.frameEnd = frame;
            rs.outputMode = OutputMode::ImageSequence;
            rs.imageFormat = ImageFormat::Png;
            rs.keepImageSequence = true;
        }
        if (const char* dbg = std::getenv("VULKAN_ANIMATION_PREVIEW_DEBUG")) {
            rs.debugPass = std::max(0, std::atoi(dbg));
        }
    };

    if (mode == "human_walk" || mode == "human-walk" ||
        mode == "human_character_walk" || mode == "human_walk_in_place" ||
        mode == "human-walk-in-place" ||
        mode == "human_character_walk_in_place") {
        const bool inPlace =
            mode == "human_walk_in_place" ||
            mode == "human-walk-in-place" ||
            mode == "human_character_walk_in_place";
        const uint32_t walkW = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1280)));
        const uint32_t walkH = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 720)));
        RenderSettings rs = makeCinematicRenderSettings(
            inPlace ? "human_walk_in_place_4s_banner.mp4" : "human_walk_4s_banner.mp4",
            outDir, walkW, walkH);
        applyPreviewOverride(rs);
        const std::string scenePath =
            SettingsDocument::loadActive().documentPath(
                SettingsDocumentKind::Scene, "human-character.vkscene");
        animationStudio_->project() = HumanWalkAnimation::buildProject(
            scenePath, CharacterGaitParameters{}, inPlace, rs);
        AnimationProject& project = animationStudio_->project();
        if (project.sequences.empty()) {
            std::cout << "[AnimationStudioTest] human walk project build failed\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string projectPath;
        if (!saveAnimationAutoTestProject(
                project,
                inPlace ? "human_walk_in_place_4s.vkanim"
                        : "human_walk_4s.vkanim",
                &projectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] human walk save failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] saved recipe project: "
                  << projectPath << " frames=" << HumanWalkAnimation::kFrameCount
                  << " fps=" << HumanWalkAnimation::kFrameRate
                  << " duration=" << HumanWalkAnimation::kDurationSeconds
                  << std::endl;
        if (!inPlace && std::getenv("VULKAN_HUMAN_WALK_WRITE_IN_PLACE")) {
            RenderSettings inPlaceRs = rs;
            inPlaceRs.videoPath = "human_walk_in_place_4s_banner.mp4";
            AnimationProject inPlaceProject = HumanWalkAnimation::buildProject(
                scenePath, CharacterGaitParameters{}, true, inPlaceRs);
            if (!inPlaceProject.sequences.empty()) {
                std::string inPlacePath;
                std::string inPlaceError;
                saveAnimationAutoTestProject(inPlaceProject,
                                             "human_walk_in_place_4s.vkanim",
                                             &inPlacePath, &inPlaceError);
            }
        }
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] human walk startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (HumanAnatomyValidationProject::isAutotestMode(mode)) {
        const uint32_t viewW = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1280)));
        const uint32_t viewH = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 720)));
        std::string viewKey = envStr("VULKAN_HUMAN_ANATOMY_VIEW", "");
        const std::string sweepKey = envStr("VULKAN_HUMAN_ANATOMY_SWEEP", "");
        const bool sweepMode = !sweepKey.empty() &&
                               !humanAnatomySweepFrames().empty();
        std::vector<std::string> customViews;
        const std::string viewList =
            envStr("VULKAN_HUMAN_ANATOMY_VIEWS", "");
        if (!viewList.empty()) {
            size_t cursor = 0;
            while (cursor <= viewList.size()) {
                const size_t comma = viewList.find(',', cursor);
                std::string key = viewList.substr(
                    cursor, comma == std::string::npos
                        ? std::string::npos : comma - cursor);
                while (!key.empty() && std::isspace(
                    static_cast<unsigned char>(key.front()))) key.erase(key.begin());
                while (!key.empty() && std::isspace(
                    static_cast<unsigned char>(key.back()))) key.pop_back();
                if (!key.empty()) {
                    if (!CharacterAnatomyValidation::findCamera(key.c_str())) {
                        std::cout << "[AnimationStudioTest] unknown anatomy validation view: "
                                  << key << std::endl;
                        animationAutoTestEnabled_ = false;
                        requestClose();
                        return;
                    }
                    customViews.push_back(key);
                }
                if (comma == std::string::npos) break;
                cursor = comma + 1;
            }
        }
        if (!sweepMode && customViews.empty() && !viewKey.empty() &&
            !CharacterAnatomyValidation::findCamera(viewKey.c_str())) {
            std::cout << "[AnimationStudioTest] unknown anatomy validation view: "
                      << viewKey << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        RenderSettings rs = HumanAnatomyValidationProject::defaultRenderSettings(
            outDir);
        rs.width = viewW;
        rs.height = viewH;
        applyPreviewOverride(rs);
        const std::string scenePath =
            SettingsDocument::loadActive().documentPath(
                SettingsDocumentKind::Scene,
                HumanAnatomyValidationProject::kSceneFileName);
        std::vector<std::string> sweepViews;
        if (sweepMode) {
            for (const ValidationSweepFrame* frame :
                 activeValidationSweepFrames(sweepKey))
                sweepViews.emplace_back(frame->viewKey);
        }
        animationStudio_->project() =
            HumanAnatomyValidationProject::buildProject(
                scenePath, viewKey, rs,
                sweepMode ? &sweepViews
                          : (customViews.empty() ? nullptr : &customViews));
        AnimationProject& project = animationStudio_->project();
        if (project.sequences.empty()) {
            std::cout << "[AnimationStudioTest] anatomy validation project build failed\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        const std::string projectPath =
            outDir + "/" + HumanAnatomyValidationProject::kProjectFileName;
        std::string saveErr;
        if (!project.saveToFile(projectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] anatomy validation save failed: "
                      << saveErr << std::endl;
        }
        const size_t viewCount = sweepMode
            ? sweepViews.size()
            : (viewKey.empty()
                   ? CharacterAnatomyValidation::cameraViews().size()
                   : 1u);
        std::cout << "[AnimationStudioTest] saved anatomy validation project: "
                  << projectPath << " views=" << viewCount
                  << " view=\"" << (sweepMode ? "sweep"
                                              : (viewKey.empty() ? "all" : viewKey))
                  << "\" frame=\"" << (std::getenv("VULKAN_ANIMATION_PREVIEW_FRAME")
                                           ? std::getenv("VULKAN_ANIMATION_PREVIEW_FRAME")
                                           : "")
                  << "\" fps=" << HumanAnatomyValidationProject::kFrameRate
                  << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] anatomy validation startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (HumanLocomotionValidationProject::isAutotestMode(mode)) {
        const uint32_t locoW = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1280)));
        const uint32_t locoH = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 720)));
        RenderSettings rs = HumanLocomotionValidationProject::defaultRenderSettings(
            outDir);
        rs.width = locoW;
        rs.height = locoH;
        applyPreviewOverride(rs);
        const std::string scenePath =
            SettingsDocument::loadActive().documentPath(
                SettingsDocumentKind::Scene,
                HumanLocomotionValidationProject::kSceneFileName);
        animationStudio_->project() =
            HumanLocomotionValidationProject::buildProject(scenePath, rs);
        AnimationProject& project = animationStudio_->project();
        if (project.sequences.empty()) {
            std::cout << "[AnimationStudioTest] locomotion validation project build failed\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        int requestedSequence = -1;
        const std::string sequenceKey =
            envStr("VULKAN_HUMAN_LOCOMOTION_SEQUENCE", "");
        if (!sequenceKey.empty()) {
            const auto& keys = HumanLocomotionValidationProject::sequenceKeys();
            for (size_t i = 0; i < keys.size(); ++i) {
                if (keys[i] == sequenceKey) {
                    requestedSequence = static_cast<int>(i);
                    break;
                }
                if (std::to_string(i) == sequenceKey) {
                    requestedSequence = static_cast<int>(i);
                    break;
                }
            }
            if (requestedSequence < 0) {
                std::cout << "[AnimationStudioTest] unknown locomotion validation sequence: "
                          << sequenceKey << std::endl;
                animationAutoTestEnabled_ = false;
                requestClose();
                return;
            }
        }
        if (requestedSequence >= 0)
            project.activeSequenceIndex = requestedSequence;
        else
            project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        const std::string projectPath =
            outDir + "/" + HumanLocomotionValidationProject::kProjectFileName;
        std::string saveErr;
        if (!project.saveToFile(projectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] locomotion validation save failed: "
                      << saveErr << std::endl;
        }
        std::cout << "[AnimationStudioTest] saved locomotion validation project: "
                  << projectPath << " sequences=" << project.sequences.size()
                  << " sequence=\""
                  << (requestedSequence >= 0
                          ? HumanLocomotionValidationProject::sequenceKeys()[
                                static_cast<size_t>(requestedSequence)]
                          : std::string("all"))
                  << "\" fps=" << HumanLocomotionValidationProject::kFrameRate
                  << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        const bool started = requestedSequence >= 0
            ? animationStudio_->startRenderSequence(requestedSequence, false)
            : animationStudio_->startRenderAllSequences(false);
        if (!started) {
            std::cout << "[AnimationStudioTest] locomotion validation start render failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (HumanEnvironmentInteractionValidationProject::isAutotestMode(mode)) {
        const uint32_t interW = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1280)));
        const uint32_t interH = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 720)));
        RenderSettings rs =
            HumanEnvironmentInteractionValidationProject::defaultRenderSettings(
                outDir);
        rs.width = interW;
        rs.height = interH;
        applyPreviewOverride(rs);
        const std::string scenePath =
            SettingsDocument::loadActive().documentPath(
                SettingsDocumentKind::Scene,
                HumanEnvironmentInteractionValidationProject::kSceneFileName);
        animationStudio_->project() =
            HumanEnvironmentInteractionValidationProject::buildProject(
                scenePath, rs);
        AnimationProject& project = animationStudio_->project();
        if (project.sequences.empty()) {
            std::cout << "[AnimationStudioTest] interaction validation project build failed\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        int requestedSequence = -1;
        const std::string sequenceKey =
            envStr("VULKAN_HUMAN_INTERACTION_SEQUENCE", "");
        if (!sequenceKey.empty()) {
            const auto& keys =
                HumanEnvironmentInteractionValidationProject::sequenceKeys();
            for (size_t i = 0; i < keys.size(); ++i) {
                if (keys[i] == sequenceKey) {
                    requestedSequence = static_cast<int>(i);
                    break;
                }
                if (std::to_string(i) == sequenceKey) {
                    requestedSequence = static_cast<int>(i);
                    break;
                }
            }
            if (requestedSequence < 0) {
                std::cout << "[AnimationStudioTest] unknown interaction validation sequence: "
                          << sequenceKey << std::endl;
                animationAutoTestEnabled_ = false;
                requestClose();
                return;
            }
        }
        if (requestedSequence >= 0)
            project.activeSequenceIndex = requestedSequence;
        else
            project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        if (envInt("VULKAN_HUMAN_INTERACTION_STILLS", 0) != 0) {
            const auto& stillTimes =
                HumanEnvironmentInteractionValidationProject::sequenceStillTimes();
            for (size_t i = 0; i < project.sequences.size(); ++i) {
                RenderSettings& seqRs = project.sequences[i].renderSettings;
                const int lastFrame = std::max(
                    0, static_cast<int>(std::lround(
                           project.sequences[i].durationSeconds *
                           HumanEnvironmentInteractionValidationProject::kFrameRate)) - 1);
                const double stillTime = i < stillTimes.size()
                    ? stillTimes[i]
                    : project.sequences[i].durationSeconds * 0.55;
                const int frame = std::clamp(
                    static_cast<int>(std::lround(
                        stillTime *
                        HumanEnvironmentInteractionValidationProject::kFrameRate)),
                    0, lastFrame);
                seqRs.outputMode = OutputMode::ImageSequence;
                seqRs.frameRangeAll = false;
                seqRs.frameStart = frame;
                seqRs.frameEnd = frame;
                seqRs.keepImageSequence = true;
                seqRs.imageFormat = ImageFormat::Png;
            }
            std::cout << "[AnimationStudioTest] interaction validation stills mode: "
                      << project.sequences.size() << " single-frame captures"
                      << std::endl;
        }
        const std::string projectPath =
            outDir + "/" +
            HumanEnvironmentInteractionValidationProject::kProjectFileName;
        std::string saveErr;
        if (!project.saveToFile(projectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] interaction validation save failed: "
                      << saveErr << std::endl;
        }
        std::cout << "[AnimationStudioTest] saved interaction validation project: "
                  << projectPath << " sequences=" << project.sequences.size()
                  << " sequence=\""
                  << (requestedSequence >= 0
                          ? HumanEnvironmentInteractionValidationProject::
                                sequenceKeys()[static_cast<size_t>(
                                    requestedSequence)]
                          : std::string("all"))
                  << "\" fps="
                  << HumanEnvironmentInteractionValidationProject::kFrameRate
                  << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        const bool started = requestedSequence >= 0
            ? animationStudio_->startRenderSequence(requestedSequence, false)
            : animationStudio_->startRenderAllSequences(false);
        if (!started) {
            std::cout << "[AnimationStudioTest] interaction validation start render failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (HumanSocialInteractionValidationProject::isAutotestMode(mode)) {
        const uint32_t socialW = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1280)));
        const uint32_t socialH = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 720)));
        RenderSettings rs =
            HumanSocialInteractionValidationProject::defaultRenderSettings(
                outDir);
        rs.width = socialW;
        rs.height = socialH;
        applyPreviewOverride(rs);
        const std::string scenePath =
            SettingsDocument::loadActive().documentPath(
                SettingsDocumentKind::Scene,
                HumanSocialInteractionValidationProject::kSceneFileName);
        animationStudio_->project() =
            HumanSocialInteractionValidationProject::buildProject(
                scenePath, rs);
        AnimationProject& project = animationStudio_->project();
        if (project.sequences.empty()) {
            std::cout << "[AnimationStudioTest] social validation project build failed\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        int requestedSequence = -1;
        const std::string sequenceKey =
            envStr("VULKAN_HUMAN_SOCIAL_SEQUENCE", "");
        if (!sequenceKey.empty()) {
            const auto& keys =
                HumanSocialInteractionValidationProject::sequenceKeys();
            for (size_t i = 0; i < keys.size(); ++i) {
                if (keys[i] == sequenceKey) {
                    requestedSequence = static_cast<int>(i);
                    break;
                }
                if (std::to_string(i) == sequenceKey) {
                    requestedSequence = static_cast<int>(i);
                    break;
                }
            }
            if (requestedSequence < 0) {
                std::cout << "[AnimationStudioTest] unknown social validation sequence: "
                          << sequenceKey << std::endl;
                animationAutoTestEnabled_ = false;
                requestClose();
                return;
            }
        }
        if (requestedSequence >= 0)
            project.activeSequenceIndex = requestedSequence;
        else
            project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        if (envInt("VULKAN_HUMAN_SOCIAL_STILLS", 0) != 0) {
            const auto& stillTimes =
                HumanSocialInteractionValidationProject::sequenceStillTimes();
            for (size_t i = 0; i < project.sequences.size(); ++i) {
                RenderSettings& seqRs = project.sequences[i].renderSettings;
                const int lastFrame = std::max(
                    0, static_cast<int>(std::lround(
                           project.sequences[i].durationSeconds *
                           HumanSocialInteractionValidationProject::kFrameRate)) - 1);
                const double stillTime = i < stillTimes.size()
                    ? stillTimes[i]
                    : project.sequences[i].durationSeconds * 0.55;
                const int frame = std::clamp(
                    static_cast<int>(std::lround(
                        stillTime *
                        HumanSocialInteractionValidationProject::kFrameRate)),
                    0, lastFrame);
                seqRs.outputMode = OutputMode::ImageSequence;
                seqRs.frameRangeAll = false;
                seqRs.frameStart = frame;
                seqRs.frameEnd = frame;
                seqRs.keepImageSequence = true;
                seqRs.imageFormat = ImageFormat::Png;
            }
            std::cout << "[AnimationStudioTest] social validation stills mode: "
                      << project.sequences.size() << " single-frame captures"
                      << std::endl;
        }
        const std::string projectPath =
            outDir + "/" +
            HumanSocialInteractionValidationProject::kProjectFileName;
        std::string saveErr;
        if (!project.saveToFile(projectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] social validation save failed: "
                      << saveErr << std::endl;
        }
        std::cout << "[AnimationStudioTest] saved social validation project: "
                  << projectPath << " sequences=" << project.sequences.size()
                  << " sequence=\""
                  << (requestedSequence >= 0
                          ? HumanSocialInteractionValidationProject::
                                sequenceKeys()[static_cast<size_t>(
                                    requestedSequence)]
                          : std::string("all"))
                  << "\" fps="
                  << HumanSocialInteractionValidationProject::kFrameRate
                  << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        const bool started = requestedSequence >= 0
            ? animationStudio_->startRenderSequence(requestedSequence, false)
            : animationStudio_->startRenderAllSequences(false);
        if (!started) {
            std::cout << "[AnimationStudioTest] social validation start render failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (HumanVoiceSpeechValidationProject::isAutotestMode(mode)) {
        const uint32_t voiceW = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1280)));
        const uint32_t voiceH = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 720)));
        RenderSettings rs =
            HumanVoiceSpeechValidationProject::defaultRenderSettings(outDir);
        rs.width = voiceW;
        rs.height = voiceH;
        applyPreviewOverride(rs);
        const std::string scenePath =
            SettingsDocument::loadActive().documentPath(
                SettingsDocumentKind::Scene,
                HumanVoiceSpeechValidationProject::kSceneFileName);
        animationStudio_->project() =
            HumanVoiceSpeechValidationProject::buildProject(scenePath, rs);
        AnimationProject& project = animationStudio_->project();
        if (project.sequences.empty()) {
            std::cout << "[AnimationStudioTest] voice validation project build failed\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        int requestedSequence = -1;
        const std::string sequenceKey =
            envStr("VULKAN_HUMAN_VOICE_SEQUENCE", "");
        if (!sequenceKey.empty()) {
            const auto& keys =
                HumanVoiceSpeechValidationProject::sequenceKeys();
            for (size_t i = 0; i < keys.size(); ++i) {
                if (keys[i] == sequenceKey) {
                    requestedSequence = static_cast<int>(i);
                    break;
                }
                if (std::to_string(i) == sequenceKey) {
                    requestedSequence = static_cast<int>(i);
                    break;
                }
            }
            if (requestedSequence < 0) {
                std::cout << "[AnimationStudioTest] unknown voice validation sequence: "
                          << sequenceKey << std::endl;
                animationAutoTestEnabled_ = false;
                requestClose();
                return;
            }
        }
        if (requestedSequence >= 0)
            project.activeSequenceIndex = requestedSequence;
        else
            project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        if (envInt("VULKAN_HUMAN_VOICE_STILLS", 0) != 0) {
            const auto& stillTimes =
                HumanVoiceSpeechValidationProject::sequenceStillTimes();
            for (size_t i = 0; i < project.sequences.size(); ++i) {
                RenderSettings& seqRs = project.sequences[i].renderSettings;
                const int lastFrame = std::max(
                    0, static_cast<int>(std::lround(
                           project.sequences[i].durationSeconds *
                           HumanVoiceSpeechValidationProject::kFrameRate)) - 1);
                const double stillTime = i < stillTimes.size()
                    ? stillTimes[i]
                    : project.sequences[i].durationSeconds * 0.55;
                const int frame = std::clamp(
                    static_cast<int>(std::lround(
                        stillTime *
                        HumanVoiceSpeechValidationProject::kFrameRate)),
                    0, lastFrame);
                seqRs.outputMode = OutputMode::ImageSequence;
                seqRs.frameRangeAll = false;
                seqRs.frameStart = frame;
                seqRs.frameEnd = frame;
                seqRs.keepImageSequence = true;
                seqRs.imageFormat = ImageFormat::Png;
            }
            std::cout << "[AnimationStudioTest] voice validation stills mode: "
                      << project.sequences.size() << " single-frame captures"
                      << std::endl;
        }
        if (requestedSequence >= 0 &&
            envInt("VULKAN_HUMAN_VOICE_AUDIO", 0) != 0) {
            const std::string audioSequenceKey =
                HumanVoiceSpeechValidationProject::sequenceKeys()[
                    static_cast<size_t>(requestedSequence)];
            std::string demoKey = audioSequenceKey;
            for (const char* suffix : {"_closeup_three_quarter",
                                       "_closeup_front", "_medium_three_quarter",
                                       "_medium_front"}) {
                const size_t pos = demoKey.rfind(suffix);
                if (pos != std::string::npos) {
                    demoKey = demoKey.substr(0, pos);
                    break;
                }
            }
            project.audioTracks.clear();
            AudioTrack audioTrack;
            audioTrack.name = "Speech Audio";
            const double audioSequenceStart =
                project.sequenceStartTime(requestedSequence);
            for (const SpeechClip& clip : project.speechTracks.empty()
                     ? std::vector<SpeechClip>{}
                     : project.speechTracks[0].clips) {
                if (clip.audioPath.empty() ||
                    clip.id.rfind(demoKey + "_", 0) != 0)
                    continue;
                AudioClip audio;
                audio.name = std::filesystem::path(clip.audioPath).filename().string();
                audio.path = clip.audioPath;
                audio.startTime = audioSequenceStart + clip.startTime;
                audio.duration = clip.duration;
                audio.trimEnd = clip.duration;
                audio.volume = 1.0f;
                audioTrack.clips.push_back(std::move(audio));
            }
            const size_t audioClipCount = audioTrack.clips.size();
            if (!audioTrack.clips.empty())
                project.audioTracks.push_back(std::move(audioTrack));
            RenderSettings& seqRs =
                project.sequences[static_cast<size_t>(requestedSequence)]
                    .renderSettings;
            seqRs.outputMode = OutputMode::Mp4;
            seqRs.audioEnabled = true;
            seqRs.keepImageSequence = false;
            seqRs.videoPath = demoKey + "_with_audio.mp4";
            std::cout << "[AnimationStudioTest] voice validation audio mode: "
                      << audioClipCount << " clip(s) for "
                      << demoKey << std::endl;
        }
        const std::string projectPath =
            outDir + "/" +
            HumanVoiceSpeechValidationProject::kProjectFileName;
        std::string saveErr;
        if (!project.saveToFile(projectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] voice validation save failed: "
                      << saveErr << std::endl;
        }
        std::cout << "[AnimationStudioTest] saved voice validation project: "
                  << projectPath << " sequences=" << project.sequences.size()
                  << " sequence=\""
                  << (requestedSequence >= 0
                          ? HumanVoiceSpeechValidationProject::sequenceKeys()[
                                static_cast<size_t>(requestedSequence)]
                          : std::string("all"))
                  << "\" fps="
                  << HumanVoiceSpeechValidationProject::kFrameRate
                  << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        const bool started = requestedSequence >= 0
            ? animationStudio_->startRenderSequence(requestedSequence, false)
            : animationStudio_->startRenderAllSequences(false);
        if (!started) {
            std::cout << "[AnimationStudioTest] voice validation start render failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (mode == "main" || mode == "main_forest" ||
        mode == "main_grass_forest" || mode == "main-forest") {
        const uint32_t w = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1280)));
        const uint32_t h = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 720)));
        RenderSettings rs = makeCinematicRenderSettings(
            "main_grass_forest_4s_banner.mp4", outDir, w, h);
        applyPreviewOverride(rs);
        // Gather the published global forest trees (roots + crown centers)
        // and SDF grass patch centers, then frame a hero tree at eye level
        // with grass in the foreground and neighbouring trees in view.
        struct MainTree {
            glm::vec3 root{0.0f};
            glm::vec3 crown{0.0f};
            float height = 4.0f;
            int family = 0;
        };
        std::vector<MainTree> trees;
        if (world) {
            Scene& scene = world->activeScene();
            for (size_t li = 0; li < scene.layerCount(); ++li) {
                const Layer* layer = scene.layerAt(li);
                if (!layer) continue;
                const std::shared_ptr<const LayerFoliage> asset = layer->foliage();
                if (!asset) continue;
                const tree::TreeParameters* params =
                    asset->tree ? &asset->tree->params : nullptr;
                const float crownY = params ? params->crownCenterY : 1.3f;
                for (const Transformation& model : asset->transforms) {
                    MainTree info;
                    info.root = model.translate;
                    info.crown = model.translate +
                        model.quaternion * (model.scale *
                                            glm::vec3(0.0f, crownY, 0.0f));
                    info.height = std::max(
                        2.0f * (info.crown.y - info.root.y), 2.0f);
                    info.family = static_cast<int>(asset->family);
                    trees.push_back(info);
                }
            }
        }
        std::vector<glm::vec3> grassPoints;
        for (const SdfInstance& inst : sdfGrassScene_.instances()) {
            if (inst.defIdx < sdfGrassScene_.definitions().size() &&
                sdfGrassScene_.definitions()[inst.defIdx].prim ==
                    SdfPrimitiveType::Grass) {
                grassPoints.push_back(inst.position);
            }
        }
        // Spatial hash of grass patch centers for fast foreground counts.
        constexpr float kGrassCell = 16.0f;
        auto cellKey = [](int ix, int iz) -> long long {
            return (static_cast<long long>(ix) << 32) ^
                   static_cast<unsigned long long>(static_cast<uint32_t>(iz));
        };
        std::unordered_map<long long, std::vector<uint32_t>> grassGrid;
        grassGrid.reserve(2048);
        for (uint32_t i = 0; i < grassPoints.size(); ++i) {
            const int ix = static_cast<int>(std::floor(grassPoints[i].x / kGrassCell));
            const int iz = static_cast<int>(std::floor(grassPoints[i].z / kGrassCell));
            grassGrid[cellKey(ix, iz)].push_back(i);
        }
        GradientPerlinSurface heightFunction(2048.0f, 1.0f / (256.0f * 16.0f), -64.0f);
        auto groundHeight = [&](const glm::vec3& p) {
            return heightFunction.getHeightAt(p.x, p.z);
        };
        auto familyWeight = [](int family) {
            // Cork oak (grey fissured bark) and pine frame best; eucalyptus
            // (red peeling bark) is only a background accent, never the hero.
            return family == 0 ? 1.30f : (family == 2 ? 1.10f : 0.12f);
        };

        glm::vec3 focusRoot(0.0f);
        glm::vec3 camStart(0.0f);
        float chosenRadius = 24.0f;
        float baseAngle = 0.0f;
        float bestScore = -1.0e30f;
        size_t bestFocus = 0;
        auto evaluateCamera = [&](const glm::vec2& camXZ, size_t fi) {
            const MainTree& focus = trees[fi];
            if (camXZ.x * camXZ.x + camXZ.y * camXZ.y >
                3750.0f * 3750.0f) return;
            const float gy = heightFunction.getHeightAt(camXZ.x, camXZ.y);
            if (gy < 18.0f) return;
            const float gyPx = heightFunction.getHeightAt(camXZ.x + 4.0f, camXZ.y);
            const float gyMx = heightFunction.getHeightAt(camXZ.x - 4.0f, camXZ.y);
            const float gyPz = heightFunction.getHeightAt(camXZ.x, camXZ.y + 4.0f);
            const float gyMz = heightFunction.getHeightAt(camXZ.x, camXZ.y - 4.0f);
            const float localSlope = std::max(
                std::max(std::fabs(gyPx - gy), std::fabs(gyMx - gy)),
                std::max(std::fabs(gyPz - gy), std::fabs(gyMz - gy))) * 0.25f;
            if (localSlope > 0.30f) return;
            for (const MainTree& other : trees) {
                const float dx = other.root.x - camXZ.x;
                const float dz = other.root.z - camXZ.y;
                if (dx * dx + dz * dz < 14.0f * 14.0f &&
                    std::fabs(other.root.y - gy) < 30.0f) {
                    return;
                }
            }
            glm::vec2 toFocus(focus.root.x - camXZ.x,
                              focus.root.z - camXZ.y);
            const float dist = glm::length(toFocus);
            if (dist < 1.0f) return;
            toFocus /= dist;
            const float gyMid = heightFunction.getHeightAt(
                camXZ.x + toFocus.x * 12.0f,
                camXZ.y + toFocus.y * 12.0f);
            const float gyNear = heightFunction.getHeightAt(
                camXZ.x + toFocus.x * 4.0f,
                camXZ.y + toFocus.y * 4.0f);
            if (std::fabs(gyMid - gy) > 4.0f ||
                std::fabs(gyNear - gy) > 1.8f) {
                return;
            }

            float visibleTreeWeight = 0.0f;
            for (const MainTree& other : trees) {
                if (&other == &focus) continue;
                const glm::vec2 delta(other.root.x - camXZ.x,
                                      other.root.z - camXZ.y);
                const float od = glm::length(delta);
                if (od < 10.0f || od > 130.0f) continue;
                const float align = glm::dot(delta / od, toFocus);
                if (align < 0.78f) continue; // ~38° half-FOV
                const float proximity = 1.0f - 0.55f * (od / 130.0f);
                visibleTreeWeight += proximity * familyWeight(other.family);
            }
            size_t foregroundGrass = 0;
            size_t nearGrass = 0;
            size_t underGrass = 0;
            const int cx = static_cast<int>(std::floor(camXZ.x / kGrassCell));
            const int cz = static_cast<int>(std::floor(camXZ.y / kGrassCell));
            for (int ox = -2; ox <= 2; ++ox) {
                for (int oz = -2; oz <= 2; ++oz) {
                    auto it = grassGrid.find(cellKey(cx + ox, cz + oz));
                    if (it == grassGrid.end()) continue;
                    for (uint32_t gi : it->second) {
                        const glm::vec3& gp = grassPoints[gi];
                        const float dx = gp.x - camXZ.x;
                        const float dz = gp.z - camXZ.y;
                        const float d2 = dx * dx + dz * dz;
                        if (d2 < 2.5f * 2.5f) {
                            ++underGrass;
                            continue;
                        }
                        if (d2 > 30.0f * 30.0f) continue;
                        const float gd = std::sqrt(d2);
                        if ((dx * toFocus.x + dz * toFocus.y) / gd < 0.25f)
                            continue;
                        ++foregroundGrass;
                        if (gd < 11.0f) ++nearGrass;
                    }
                }
            }
            const float score = visibleTreeWeight * 11.0f +
                static_cast<float>(foregroundGrass) * 0.9f +
                static_cast<float>(nearGrass) * 3.0f +
                static_cast<float>(underGrass > 0 ? 18 : 0) +
                familyWeight(focus.family) * 16.0f -
                std::fabs(dist - 22.0f) * 0.8f -
                localSlope * 15.0f;
            if (score > bestScore) {
                bestScore = score;
                bestFocus = fi;
                camStart = glm::vec3(camXZ.x, gy + 1.64f, camXZ.y);
                chosenRadius = dist;
                baseAngle = std::atan2(camXZ.y - focus.root.z,
                                       camXZ.x - focus.root.x);
                focusRoot = focus.root;
            }
        };

        for (size_t fi = 0; fi < trees.size(); ++fi) {
            const MainTree& focus = trees[fi];
            if (focus.root.x * focus.root.x + focus.root.z * focus.root.z >
                3400.0f * 3400.0f) continue;
            if (focus.root.y < 18.0f) continue;
            const float catX = focus.root.x - 1500.0f;
            const float catZ = focus.root.z - 500.0f;
            if (catX * catX + catZ * catZ < 650.0f * 650.0f) continue;
            // Orbit ring candidates.
            for (int d = 0; d < 16; ++d) {
                const float angle = (static_cast<float>(d) / 16.0f) * 6.28318530718f;
                for (float radius : {18.0f, 22.0f, 26.0f, 30.0f}) {
                    evaluateCamera(glm::vec2(
                        focus.root.x + std::cos(angle) * radius,
                        focus.root.z + std::sin(angle) * radius), fi);
                }
            }
            // SDF grass patch centers around the focus tree: standing on a
            // patch guarantees a lush SDF-grass foreground.
            std::vector<uint32_t> nearPatches;
            const int fcx = static_cast<int>(std::floor(focus.root.x / kGrassCell));
            const int fcz = static_cast<int>(std::floor(focus.root.z / kGrassCell));
            for (int ox = -2; ox <= 2; ++ox) {
                for (int oz = -2; oz <= 2; ++oz) {
                    auto it = grassGrid.find(cellKey(fcx + ox, fcz + oz));
                    if (it == grassGrid.end()) continue;
                    for (uint32_t gi : it->second) {
                        const float dx = grassPoints[gi].x - focus.root.x;
                        const float dz = grassPoints[gi].z - focus.root.z;
                        const float d2 = dx * dx + dz * dz;
                        if (d2 < 16.0f * 16.0f || d2 > 34.0f * 34.0f) continue;
                        nearPatches.push_back(gi);
                    }
                }
            }
            if (nearPatches.size() > 28) {
                std::vector<uint32_t> sampled;
                sampled.reserve(28);
                for (size_t i = 0; i < 28; ++i)
                    sampled.push_back(nearPatches[(i * nearPatches.size()) / 28]);
                nearPatches.swap(sampled);
            }
            for (uint32_t gi : nearPatches) {
                evaluateCamera(glm::vec2(grassPoints[gi].x,
                                         grassPoints[gi].z), fi);
            }
        }
        if (bestScore < -1.0e29f) {
            if (!trees.empty()) {
                bestFocus = 0;
                focusRoot = trees[0].root;
                chosenRadius = 24.0f;
                const float gy = groundHeight(focusRoot);
                camStart = glm::vec3(focusRoot.x, gy + 1.72f,
                                     focusRoot.z + 24.0f);
                baseAngle = std::atan2(1.0f, 0.0f);
            }
        }
        glm::vec3 lookCenter(focusRoot.x, focusRoot.y + 2.6f, focusRoot.z);
        const MainTree& focusTree = trees[bestFocus];
        std::cout << "[AnimationStudioTest] main shot: trees=" << trees.size()
                  << " grassPatches=" << grassPoints.size()
                  << " focusFamily=" << focusTree.family
                  << " camScore=" << bestScore
                  << " focus=(" << focusRoot.x << "," << focusRoot.y << ","
                  << focusRoot.z << ") cam=(" << camStart.x << ","
                  << camStart.y << "," << camStart.z << ") radius="
                  << chosenRadius << " angle=" << baseAngle << std::endl;

        AnimationProject& project = animationStudio_->project();
        project = AnimationProject{};
        project.name = "Main Grass and Forest Cinematic";
        project.description =
            "4 s Maximum-quality Main scene shot: wind-driven SDF-repetition "
            "grass, flowers and small plants in the foreground, SDF-repetition "
            "leaf clusters on biome-appropriate forest trees and distant "
            "forest canopy.";
        project.sceneRecipe.sceneType = "referenced";
        project.sceneRecipe.sceneName = "Main";
        project.setSceneReference(
            SettingsDocument::loadActive().documentPath(
                SettingsDocumentKind::Scene, "main.vkscene"),
            "Main");
        project.sceneRecipe.requiredFeatures =
            {"sdf", "raymarch", "global-forest", "cinematic-camera"};
        project.setFrameRate(30.0);
        project.durationSeconds = 4.0;
        project.ensureDefaultSequence();
        AnimationSequence& seq = project.sequences[0];
        seq.name = "Main Grass Forest";
        seq.durationSeconds = 4.0;
        seq.transition.type = SequenceTransition::Type::Cut;
        seq.overlayLayers = OverlayLayer::brandingDefaults();
        seq.renderSettings = rs;
        project.renderSettings = rs;

        seq.camera.lookAtTargetActive = true;
        auto evalPos = [&](float t) {
            const float u = std::clamp(t / 4.0f, 0.0f, 1.0f);
            const float angle = baseAngle + 0.075f * u;
            const float radius = chosenRadius - 2.4f * u;
            glm::vec3 p(focusRoot.x + std::cos(angle) * radius, 0.0f,
                        focusRoot.z + std::sin(angle) * radius);
            p.y = heightFunction.getHeightAt(p.x, p.z) + 1.64f + 0.10f * u;
            return p;
        };
        AnimationTrack& pos = seq.ensureTrack(
            "camera.position", InterpolationMode::CatmullRom);
        pos.displayName = "Camera Position";
        for (float t : {0.0f, 1.3f, 2.7f, 4.0f})
            pos.addKeyframe(t, AnimationValue::fromVec3(evalPos(t)),
                            InterpolationMode::CatmullRom);
        AnimationTrack& target = seq.ensureTrack(
            "camera.target", InterpolationMode::CatmullRom);
        target.displayName = "Camera Target";
        target.addKeyframe(0.0, AnimationValue::fromVec3(lookCenter),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(2.0, AnimationValue::fromVec3(
                                    lookCenter + glm::vec3(0.0f, 0.25f, 0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(4.0, AnimationValue::fromVec3(
                                    lookCenter + glm::vec3(0.0f, 0.55f, 0.0f)),
                           InterpolationMode::CatmullRom);
        AnimationTrack& fov = seq.ensureTrack("camera.fov",
                                               InterpolationMode::Linear);
        fov.displayName = "Camera FOV";
        fov.addKeyframe(0.0, AnimationValue::fromFloat(58.0f));
        fov.addKeyframe(4.0, AnimationValue::fromFloat(54.0f));
        AnimationTrack& roll = seq.ensureTrack("camera.roll",
                                               InterpolationMode::Linear);
        roll.displayName = "Camera Roll";
        roll.addKeyframe(0.0, AnimationValue::fromFloat(-0.3f));
        roll.addKeyframe(2.0, AnimationValue::fromFloat(0.0f));
        roll.addKeyframe(4.0, AnimationValue::fromFloat(0.25f));
        // Golden-hour light on the island (the climate profile starts at
        // noon; a constant time-of-day key gives warm low sun and long
        // shadows across the meadow).
        AnimationTrack& tod = seq.ensureTrack("environment.timeOfDay",
                                              InterpolationMode::Constant);
        tod.displayName = "Time Of Day";
        tod.addKeyframe(0.0, AnimationValue::fromFloat(4.0f),
                        InterpolationMode::Constant); // Evening
        auto addEnvFloat = [&](const char* id, const char* name, float value) {
            AnimationTrack& track = seq.ensureTrack(id, InterpolationMode::Constant);
            track.displayName = name;
            track.addKeyframe(0.0, AnimationValue::fromFloat(value),
                              InterpolationMode::Constant);
        };
        // Subtle golden-haze atmosphere and a few drifting clouds soften the
        // distant ridge and add depth behind the savanna trees.
        addEnvFloat("environment.atmosphere.density", "Fog Density", 0.00014f);
        addEnvFloat("environment.atmosphere.distanceDensity", "Distance Haze",
                    0.00011f);
        addEnvFloat("environment.clouds.coverage", "Cloud Low Coverage", 0.34f);
        addEnvFloat("environment.clouds.midCoverage", "Cloud Mid Coverage", 0.26f);
        addEnvFloat("environment.clouds.highCoverage", "Cloud High Coverage", 0.18f);
        addEnvFloat("environment.clouds.densityScale", "Cloud Density Scale", 1.0f);
        addEnvFloat("environment.clouds.exposure", "Cloud Exposure", 0.9f);
        addEnvFloat("environment.clouds.timeScale", "Cloud Time Scale", 0.35f);
        // Breezy evening wind: SDF grass leans/bends and leaf clusters flutter
        // through the shared wind field across the shot.
        addEnvFloat("environment.wind.amplitude", "Wind Amplitude", 8.5f);

        project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string savedProjectPath;
        if (!saveAnimationAutoTestProject(project, "main_grass_forest_4s.vkanim",
                                          &savedProjectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] main save failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] saved project: "
                  << savedProjectPath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] main startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (mode == "brick_text") {
        AnimationProject& project = animationStudio_->project();
        project = AnimationProject{};
        project.name = "v0.5.1 Brick Sign Cinematic";
        project.description =
            "4 s alpine-lake cinematic: procedural brick sign \"v0.5.1\" laid "
            "brick-by-brick with mortar filling, water reflection, mountains, "
            "trees, grass, clouds and a 4 s weather cycle.";
        project.sceneRecipe.sceneType = "referenced";
        project.sceneRecipe.sceneName = "Brick Text Cinematic";
        project.setSceneReference(SettingsDocument::loadActive().documentPath(SettingsDocumentKind::Scene, "brick-text-cinematic.vkscene"),
                                  "Brick Text Cinematic");
        project.sceneRecipe.requiredFeatures =
            {"sdf", "raymarch", "dynamic-sdf", "water", "cinematic-camera"};
        project.setFrameRate(30.0);
        project.durationSeconds = 4.0;
        project.ensureDefaultSequence();
        AnimationSequence& seq = project.sequences[0];
        seq.name = "v0.5.1 Brick Sign";
        seq.durationSeconds = 4.0;
        seq.transition.type = SequenceTransition::Type::Cut;
        seq.overlayLayers = OverlayLayer::brandingDefaults();
        const uint32_t w = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1280)));
        const uint32_t h = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 720)));
        RenderSettings rs = makeCinematicRenderSettings(
            "brick_text_v051_banner.mp4", outDir, w, h);
        applyPreviewOverride(rs);
        seq.renderSettings = rs;
        project.renderSettings = rs;

        // Elevated glide that keeps the lake foreground in frame all the way
        // through the shot so the completed sign, mountains, sky and clouds
        // mirror in the water reflection.
        seq.camera.lookAtTargetActive = true;
        AnimationTrack& pos = seq.ensureTrack("camera.position",
                                              InterpolationMode::CatmullRom);
        pos.displayName = "Camera Position";
        pos.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(9.5f, 18.5f, 73.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(1.6, AnimationValue::fromVec3(glm::vec3(6.0f, 19.3f, 70.5f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(3.0, AnimationValue::fromVec3(glm::vec3(2.5f, 19.8f, 68.2f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(4.0, AnimationValue::fromVec3(glm::vec3(-1.8f, 20.0f, 66.0f)),
                        InterpolationMode::CatmullRom);
        AnimationTrack& target = seq.ensureTrack("camera.target",
                                                 InterpolationMode::CatmullRom);
        target.displayName = "Camera Target";
        target.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0.0f, 9.0f, -2.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(2.0, AnimationValue::fromVec3(glm::vec3(0.0f, 9.0f, 0.2f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(4.0, AnimationValue::fromVec3(glm::vec3(0.0f, 9.0f, 1.0f)),
                           InterpolationMode::CatmullRom);
        AnimationTrack& fov = seq.ensureTrack("camera.fov",
                                              InterpolationMode::Linear);
        fov.displayName = "Camera FOV";
        fov.addKeyframe(0.0, AnimationValue::fromFloat(42.5f));
        fov.addKeyframe(4.0, AnimationValue::fromFloat(38.8f));
        AnimationTrack& roll = seq.ensureTrack("camera.roll",
                                               InterpolationMode::Linear);
        roll.displayName = "Camera Roll";
        roll.addKeyframe(0.0, AnimationValue::fromFloat(-1.0f));
        roll.addKeyframe(2.0, AnimationValue::fromFloat(0.0f));
        roll.addKeyframe(4.0, AnimationValue::fromFloat(0.8f));

        // Smooth weather drift across the 4 seconds: late-afternoon sun through
        // a passing grey shower, with explicit linear tracks instead of
        // Constant preset cuts. The scene disables the climate profile so no
        // background simulation overwrites these authored values, and no
        // preset ever forces a ground-dust slab over the alpine lake.
        AnimationTrack& sunAz = seq.ensureTrack("environment.sunAzimuth",
                                                InterpolationMode::Linear);
        sunAz.displayName = "Sun Azimuth";
        sunAz.addKeyframe(0.0, AnimationValue::fromFloat(205.0f));
        sunAz.addKeyframe(2.0, AnimationValue::fromFloat(235.0f));
        sunAz.addKeyframe(4.0, AnimationValue::fromFloat(268.0f));
        AnimationTrack& sunEl = seq.ensureTrack("environment.sunElevation",
                                                InterpolationMode::Linear);
        sunEl.displayName = "Sun Elevation";
        sunEl.addKeyframe(0.0, AnimationValue::fromFloat(30.0f));
        sunEl.addKeyframe(2.0, AnimationValue::fromFloat(22.0f));
        sunEl.addKeyframe(4.0, AnimationValue::fromFloat(12.0f));
        AnimationTrack& wind = seq.ensureTrack("environment.wind.speed",
                                               InterpolationMode::Linear);
        wind.displayName = "Wind Time Scale";
        wind.addKeyframe(0.0, AnimationValue::fromFloat(0.75f));
        wind.addKeyframe(2.0, AnimationValue::fromFloat(1.25f));
        wind.addKeyframe(4.0, AnimationValue::fromFloat(0.85f));
        AnimationTrack& windAmp = seq.ensureTrack("environment.wind.amplitude",
                                                  InterpolationMode::Linear);
        windAmp.displayName = "Wind Amplitude";
        windAmp.addKeyframe(0.0, AnimationValue::fromFloat(4.5f));
        windAmp.addKeyframe(1.0, AnimationValue::fromFloat(5.8f));
        windAmp.addKeyframe(2.7, AnimationValue::fromFloat(9.2f));
        windAmp.addKeyframe(3.5, AnimationValue::fromFloat(6.0f));
        windAmp.addKeyframe(4.0, AnimationValue::fromFloat(4.8f));
        AnimationTrack& wave = seq.ensureTrack("environment.water.waveAmplitude",
                                               InterpolationMode::Linear);
        wave.displayName = "Water Wave Amplitude";
        wave.addKeyframe(0.0, AnimationValue::fromFloat(0.55f));
        wave.addKeyframe(2.0, AnimationValue::fromFloat(1.25f));
        wave.addKeyframe(4.0, AnimationValue::fromFloat(0.65f));
        auto addFloatTrack = [&](const char* id, const char* name,
                                 std::initializer_list<std::pair<double, float>> keys) {
            AnimationTrack& t = seq.ensureTrack(id, InterpolationMode::Linear);
            t.displayName = name;
            for (const auto& [time, value] : keys)
                t.addKeyframe(time, AnimationValue::fromFloat(value));
        };
        auto addVec3Track = [&](const char* id, const char* name,
                                std::initializer_list<std::pair<double, glm::vec3>> keys) {
            AnimationTrack& t = seq.ensureTrack(id, InterpolationMode::Linear);
            t.displayName = name;
            for (const auto& [time, value] : keys)
                t.addKeyframe(time, AnimationValue::fromVec3(value));
        };
        addFloatTrack("environment.clouds.coverage", "Cloud Low Coverage",
                      {{0.0, 0.42f}, {1.0, 0.56f}, {1.9, 0.74f}, {2.7, 0.84f},
                       {3.4, 0.68f}, {4.0, 0.48f}});
        addFloatTrack("environment.clouds.midCoverage", "Cloud Mid Coverage",
                      {{0.0, 0.30f}, {1.0, 0.46f}, {1.9, 0.66f}, {2.7, 0.79f},
                       {3.4, 0.58f}, {4.0, 0.36f}});
        addFloatTrack("environment.clouds.highCoverage", "Cloud High Coverage",
                      {{0.0, 0.22f}, {1.0, 0.36f}, {1.9, 0.56f}, {2.7, 0.70f},
                       {3.4, 0.48f}, {4.0, 0.28f}});
        addFloatTrack("environment.clouds.timeScale", "Cloud Time Scale",
                      {{0.0, 0.06f}, {2.0, 0.12f}, {4.0, 0.07f}});
        addFloatTrack("environment.clouds.exposure", "Cloud Exposure",
                      {{0.0, 1.12f}, {1.0, 1.04f}, {1.9, 0.90f}, {2.7, 0.78f},
                       {3.4, 0.86f}, {4.0, 1.12f}});
        addFloatTrack("environment.clouds.densityScale", "Cloud Density",
                      {{0.0, 1.00f}, {1.0, 1.08f}, {1.9, 1.22f}, {2.7, 1.42f},
                       {3.4, 1.16f}, {4.0, 1.00f}});
        addFloatTrack("environment.atmosphere.density", "Fog Density",
                      {{0.0, 2.4e-5f}, {1.0, 2.8e-5f}, {1.9, 4.2e-5f},
                       {2.7, 8.5e-5f}, {3.4, 4.0e-5f}, {4.0, 2.4e-5f}});
        addFloatTrack("environment.atmosphere.distanceDensity", "Distance Haze",
                      {{0.0, 1.0e-6f}, {1.0, 1.3e-6f}, {1.9, 2.0e-6f},
                       {2.7, 3.6e-6f}, {3.4, 1.8e-6f}, {4.0, 1.0e-6f}});
        addVec3Track("environment.atmosphere.color", "Fog Color",
                     {{0.0, {0.70f, 0.74f, 0.80f}}, {1.0, {0.66f, 0.70f, 0.77f}},
                      {1.9, {0.58f, 0.62f, 0.70f}}, {2.7, {0.49f, 0.54f, 0.62f}},
                      {3.4, {0.63f, 0.68f, 0.75f}}, {4.0, {0.70f, 0.74f, 0.80f}}});
        addFloatTrack("environment.sky.warmth", "Sky Warmth",
                      {{0.0, 0.05f}, {1.0, 0.03f}, {2.7, 0.0f},
                       {3.4, 0.04f}, {4.0, 0.06f}});
        addVec3Track("environment.sky.horizonColor", "Sky Horizon Color",
                     {{0.0, {0.66f, 0.74f, 0.86f}}, {1.0, {0.60f, 0.68f, 0.80f}},
                      {1.9, {0.52f, 0.59f, 0.70f}}, {2.7, {0.42f, 0.47f, 0.56f}},
                      {3.4, {0.56f, 0.65f, 0.77f}}, {4.0, {0.68f, 0.74f, 0.84f}}});
        addVec3Track("environment.sky.zenithColor", "Sky Zenith Color",
                     {{0.0, {0.10f, 0.27f, 0.56f}}, {1.0, {0.09f, 0.23f, 0.47f}},
                      {1.9, {0.07f, 0.17f, 0.36f}}, {2.7, {0.05f, 0.11f, 0.24f}},
                      {3.4, {0.08f, 0.20f, 0.42f}}, {4.0, {0.10f, 0.26f, 0.52f}}});

        project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string savedProjectPath;
        if (!saveAnimationAutoTestProject(project, "brick_text_v051.vkanim",
                                          &savedProjectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] brick_text save failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] saved project: "
                  << savedProjectPath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] brick_text startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (mode == "procedural_biomes") {
        AnimationProject& project = animationStudio_->project();
        project = AnimationProject{};
        project.name = "Procedural Biome Text Cinematic";
        project.description =
            "4 s cinematic of the word \"procedural\" shaded by eight natural "
            "procedural biomes interpolating left-to-right across the word "
            "with time-evolving bands and flowing surface detail.";
        project.sceneRecipe.sceneType = "referenced";
        project.sceneRecipe.sceneName = "Procedural Biome Text";
        project.setSceneReference(SettingsDocument::loadActive().documentPath(SettingsDocumentKind::Scene, "procedural-biome-text.vkscene"),
                                  "Procedural Biome Text");
        project.sceneRecipe.requiredFeatures =
            {"procedural-materials", "procedural-sdf-studio", "text-sdf",
             "cinematic-camera"};
        project.setFrameRate(30.0);
        project.durationSeconds = 4.0;
        project.ensureDefaultSequence();
        AnimationSequence& seq = project.sequences[0];
        seq.name = "Procedural Biomes";
        seq.durationSeconds = 4.0;
        seq.transition.type = SequenceTransition::Type::Cut;
        const uint32_t w = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1280)));
        const uint32_t h = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 720)));
        RenderSettings rs = makeCinematicRenderSettings(
            "procedural_biomes_banner.mp4", outDir, w, h);
        applyPreviewOverride(rs);
        seq.renderSettings = rs;
        project.renderSettings = rs;

        seq.camera.lookAtTargetActive = true;
        AnimationTrack& pos = seq.ensureTrack("camera.position",
                                              InterpolationMode::CatmullRom);
        pos.displayName = "Camera Position";
        pos.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(-5.5f, 6.9f, 46.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(1.5, AnimationValue::fromVec3(glm::vec3(-2.6f, 6.25f, 42.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(2.7, AnimationValue::fromVec3(glm::vec3(2.6f, 6.05f, 41.5f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(4.0, AnimationValue::fromVec3(glm::vec3(5.5f, 6.9f, 45.5f)),
                        InterpolationMode::CatmullRom);
        AnimationTrack& target = seq.ensureTrack("camera.target",
                                                 InterpolationMode::CatmullRom);
        target.displayName = "Camera Target";
        target.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0.0f, 5.9f, 0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(2.0, AnimationValue::fromVec3(glm::vec3(0.0f, 5.85f, 0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(4.0, AnimationValue::fromVec3(glm::vec3(0.0f, 5.9f, 0.0f)),
                           InterpolationMode::CatmullRom);
        AnimationTrack& fov = seq.ensureTrack("camera.fov",
                                              InterpolationMode::Linear);
        fov.displayName = "Camera FOV";
        fov.addKeyframe(0.0, AnimationValue::fromFloat(40.5f));
        fov.addKeyframe(1.5, AnimationValue::fromFloat(37.8f));
        fov.addKeyframe(2.7, AnimationValue::fromFloat(37.5f));
        fov.addKeyframe(4.0, AnimationValue::fromFloat(40.5f));
        AnimationTrack& roll = seq.ensureTrack("camera.roll",
                                               InterpolationMode::Linear);
        roll.displayName = "Camera Roll";
        roll.addKeyframe(0.0, AnimationValue::fromFloat(-1.2f));
        roll.addKeyframe(2.0, AnimationValue::fromFloat(0.0f));
        roll.addKeyframe(4.0, AnimationValue::fromFloat(1.2f));

        // Daylight environment: clear/partly-cloudy afternoon sun with slowly
        // drifting clouds so the eight natural biome palettes read in crisp
        // neutral light rather than a washed-out low-sun haze.
        AnimationTrack& weather = seq.ensureTrack("environment.weatherPreset",
                                                  InterpolationMode::Constant);
        weather.displayName = "Weather Preset";
        weather.addKeyframe(0.0, AnimationValue::fromFloat(1.0f),
                            InterpolationMode::Constant);  // Partly Cloudy
        AnimationTrack& tod = seq.ensureTrack("environment.timeOfDay",
                                              InterpolationMode::Constant);
        tod.displayName = "Time Of Day";
        tod.addKeyframe(0.0, AnimationValue::fromFloat(3.0f),
                        InterpolationMode::Constant);  // Afternoon
        AnimationTrack& sunAz = seq.ensureTrack("environment.sunAzimuth",
                                                InterpolationMode::Linear);
        sunAz.displayName = "Sun Azimuth";
        sunAz.addKeyframe(0.0, AnimationValue::fromFloat(215.0f));
        sunAz.addKeyframe(4.0, AnimationValue::fromFloat(248.0f));
        AnimationTrack& sunEl = seq.ensureTrack("environment.sunElevation",
                                                InterpolationMode::Linear);
        sunEl.displayName = "Sun Elevation";
        sunEl.addKeyframe(0.0, AnimationValue::fromFloat(35.0f));
        sunEl.addKeyframe(4.0, AnimationValue::fromFloat(31.0f));
        auto addBiomeEnvTrack = [&](const char* id, const char* name,
                                    std::initializer_list<std::pair<double, float>> keys) {
            AnimationTrack& t = seq.ensureTrack(id, InterpolationMode::Linear);
            t.displayName = name;
            for (const auto& [time, value] : keys)
                t.addKeyframe(time, AnimationValue::fromFloat(value));
        };
        addBiomeEnvTrack("environment.sky.warmth", "Sky Warmth",
                         {{0.0, 0.03f}, {4.0, 0.06f}});
        {
            AnimationTrack& horizon = seq.ensureTrack(
                "environment.sky.horizonColor", InterpolationMode::Constant);
            horizon.displayName = "Sky Horizon Color";
            horizon.addKeyframe(0.0, AnimationValue::fromVec3(
                                         glm::vec3(0.45f, 0.62f, 0.90f)));
            AnimationTrack& zenith = seq.ensureTrack(
                "environment.sky.zenithColor", InterpolationMode::Constant);
            zenith.displayName = "Sky Zenith Color";
            zenith.addKeyframe(0.0, AnimationValue::fromVec3(
                                        glm::vec3(0.05f, 0.18f, 0.50f)));
        }
        addBiomeEnvTrack("environment.clouds.coverage", "Cloud Low Coverage",
                         {{0.0, 0.54f}, {2.0, 0.62f}, {4.0, 0.56f}});
        addBiomeEnvTrack("environment.clouds.midCoverage", "Cloud Mid Coverage",
                         {{0.0, 0.40f}, {2.0, 0.50f}, {4.0, 0.44f}});
        addBiomeEnvTrack("environment.clouds.highCoverage", "Cloud High Coverage",
                         {{0.0, 0.30f}, {2.0, 0.40f}, {4.0, 0.34f}});
        addBiomeEnvTrack("environment.clouds.timeScale", "Cloud Time Scale",
                         {{0.0, 0.45f}, {4.0, 0.55f}});
        addBiomeEnvTrack("environment.wind.speed", "Wind Speed",
                         {{0.0, 0.55f}, {2.0, 0.75f}, {4.0, 0.60f}});

        project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string savedProjectPath;
        if (!saveAnimationAutoTestProject(project, "procedural_biomes.vkanim",
                                          &savedProjectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] procedural_biomes save failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] saved project: "
                  << savedProjectPath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] procedural_biomes startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (mode == "matrix_sphere" || mode == "matrix-sphere") {
        AnimationProject& project = animationStudio_->project();
        project = AnimationProject{};
        project.name = "Matrix Digital Rain Sphere";
        project.description =
            "4 s isolated-night cinematic: pure analytic SDF sphere with a "
            "translucent green emissive shell, thousands of deterministic "
            "world-vertical 3D glyphs, real alpha-tested glyph shadows and a "
            "sphere-sourced cinematic lens flare (120 frames at 30 FPS).";
        project.sceneRecipe.sceneType = "referenced";
        project.sceneRecipe.sceneName = "Matrix Digital Rain Sphere";
        project.setSceneReference(
            SettingsDocument::loadActive().documentPath(
                SettingsDocumentKind::Scene, "matrix-sphere.vkscene"),
            "Matrix Digital Rain Sphere");
        project.sceneRecipe.requiredFeatures =
            {"scene-document-v1", "sdf-geometry", "matrix-rain-sphere",
             "glyph-shadows", "lens-flare", "cinematic-camera"};
        project.setFrameRate(30.0);
        project.durationSeconds = 4.0;
        project.ensureDefaultSequence();
        AnimationSequence& seq = project.sequences[0];
        seq.name = "Matrix Digital Rain Sphere";
        seq.durationSeconds = 4.0;
        seq.transition.type = SequenceTransition::Type::Cut;
        seq.overlayLayers = OverlayLayer::brandingDefaults();

        const uint32_t w = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1280)));
        const uint32_t h = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 720)));
        RenderSettings rs = makeCinematicRenderSettings(
            "matrix_sphere_banner.mp4", outDir, w, h);
        applyPreviewOverride(rs);
        seq.renderSettings = rs;
        project.renderSettings = rs;

        MatrixSphereSettings ms;
        if (envInt("VULKAN_MATRIX_DISABLE_SHADOWS", 0) != 0)
            ms.glyphShadowsEnabled = false;
        if (envInt("VULKAN_MATRIX_DISABLE_FLARE", 0) != 0)
            ms.lensFlareEnabled = false;
        if (envInt("VULKAN_MATRIX_DISABLE_GLYPHS", 0) != 0) {
            ms.rainBrightness = 0.0f;
            ms.glyphShadowsEnabled = false;
            ms.glyphShadowBetweenSymbols = false;
        }
        ms.clamp();
        seq.matrixSphere = ms;
        seq.camera.up = glm::vec3(0.0f, 1.0f, 0.0f);
        seq.camera.lookAtTargetActive = true;
        seq.camera.autoOrientAlongSpline = false;
        seq.camera.bankInTurns = false;
        seq.camera.defaultFovDegrees = ms.cameraFovDegrees;
        seq.camera.useFocalLength = false;

        const float orbit = glm::radians(ms.cameraOrbitDegrees);
        const float d0 = ms.cameraDistance;
        const float dEnd = std::max(0.5f, d0 - ms.cameraPushIn);
        auto orbitPosition = [&](float distance, float angle) {
            return glm::vec3(std::sin(angle) * distance, 0.10f,
                             std::cos(angle) * distance);
        };
        AnimationTrack& pos = seq.ensureTrack("camera.position",
                                              InterpolationMode::CatmullRom);
        pos.displayName = "Camera Position";
        pos.addKeyframe(0.0, AnimationValue::fromVec3(
                                 orbitPosition(d0, -orbit)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(2.0, AnimationValue::fromVec3(
                                 orbitPosition((d0 + dEnd) * 0.5f, 0.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(4.0, AnimationValue::fromVec3(
                                 orbitPosition(dEnd, orbit)),
                        InterpolationMode::CatmullRom);
        AnimationTrack& target = seq.ensureTrack("camera.target",
                                                 InterpolationMode::CatmullRom);
        target.displayName = "Camera Target";
        target.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(2.0, AnimationValue::fromVec3(glm::vec3(0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(4.0, AnimationValue::fromVec3(glm::vec3(0.0f)),
                           InterpolationMode::CatmullRom);
        AnimationTrack& fov = seq.ensureTrack("camera.fov",
                                              InterpolationMode::Linear);
        fov.displayName = "Camera FOV";
        fov.addKeyframe(0.0, AnimationValue::fromFloat(ms.cameraFovDegrees));
        fov.addKeyframe(4.0, AnimationValue::fromFloat(ms.cameraFovDegrees - 0.5f));
        AnimationTrack& roll = seq.ensureTrack("camera.roll",
                                               InterpolationMode::Constant);
        roll.displayName = "Camera Roll";
        roll.addKeyframe(0.0, AnimationValue::fromFloat(0.0f),
                         InterpolationMode::Constant);

        // Editable Matrix Sphere property tracks (all constant logical values;
        // falling glyphs, character changes, shadows, silhouette and flare are
        // functions of absolute time/camera through these properties).
        auto addFloatTrack = [&](const char* leaf, const char* name, float value) {
            AnimationTrack& t = seq.ensureTrack(
                std::string("matrixSphere.") + leaf,
                InterpolationMode::Constant);
            t.displayName = name;
            t.valueType = AnimationValueType::Float;
            t.addKeyframe(0.0, AnimationValue::fromFloat(value),
                          InterpolationMode::Constant);
        };
        auto addIntTrack = [&](const char* leaf, const char* name, int value) {
            AnimationTrack& t = seq.ensureTrack(
                std::string("matrixSphere.") + leaf,
                InterpolationMode::Constant);
            t.displayName = name;
            t.valueType = AnimationValueType::Int;
            t.addKeyframe(0.0, AnimationValue::fromInt(value),
                          InterpolationMode::Constant);
        };
        auto addBoolTrack = [&](const char* leaf, const char* name, bool value) {
            AnimationTrack& t = seq.ensureTrack(
                std::string("matrixSphere.") + leaf,
                InterpolationMode::Constant);
            t.displayName = name;
            t.valueType = AnimationValueType::Bool;
            t.addKeyframe(0.0, AnimationValue::fromBool(value),
                          InterpolationMode::Constant);
        };
        auto addColorTrack = [&](const char* leaf, const char* name,
                                 const glm::vec3& value) {
            AnimationTrack& t = seq.ensureTrack(
                std::string("matrixSphere.") + leaf,
                InterpolationMode::Constant);
            t.displayName = name;
            t.valueType = AnimationValueType::Color;
            t.addKeyframe(0.0, AnimationValue::fromColor(value, 1.0f),
                          InterpolationMode::Constant);
        };
        addFloatTrack("sphereRadius", "Sphere Radius", ms.sphereRadius);
        addFloatTrack("sphereTransparency", "Shell Transparency", ms.sphereTransparency);
        addFloatTrack("sphereEmissionIntensity", "Shell Emission Intensity", ms.sphereEmissionIntensity);
        addColorTrack("sphereEmissionColor", "Shell Emission Colour", ms.sphereEmissionColor);
        addFloatTrack("sphereRimIntensity", "Shell Rim Intensity", ms.sphereRimIntensity);
        addFloatTrack("sphereInternalIllumination", "Sphere Internal Illumination", ms.sphereInternalIllumination);
        addColorTrack("sphereColor", "Shell Base Colour", ms.sphereColor);
        addFloatTrack("rainDepthDistribution", "Rain Depth Distribution", ms.rainDepthDistribution);
        addFloatTrack("rainDensity", "Rain Volume Density", ms.rainDensity);
        addIntTrack("rainStreamCount", "Rain Stream Count", ms.rainStreamCount);
        addIntTrack("rainCharsPerStream", "Chars Per Stream", ms.rainCharsPerStream);
        addFloatTrack("rainSpeed", "Rain Speed", ms.rainSpeed);
        addFloatTrack("rainSpeedVariation", "Rain Speed Variation", ms.rainSpeedVariation);
        addFloatTrack("rainStreamLength", "Rain Stream Length", ms.rainStreamLength);
        addFloatTrack("rainChangeInterval", "Glyph Change Interval", ms.rainChangeInterval);
        addFloatTrack("rainGlyphSize", "Glyph Size", ms.rainGlyphSize);
        addFloatTrack("rainBrightness", "Glyph Brightness", ms.rainBrightness);
        addIntTrack("rainSeed", "Rain Seed", static_cast<int>(ms.rainSeed));
        addFloatTrack("rainTrailIntensity", "Rain Trail Intensity", ms.rainTrailIntensity);
        addBoolTrack("glyphShadowsEnabled", "Glyph Shadows Enabled", ms.glyphShadowsEnabled);
        addFloatTrack("glyphShadowIntensity", "Glyph Shadow Intensity", ms.glyphShadowIntensity);
        addFloatTrack("glyphShadowSoftness", "Glyph Shadow Softness", ms.glyphShadowSoftness);
        addFloatTrack("glyphShadowBias", "Glyph Shadow Bias", ms.glyphShadowBias);
        addIntTrack("glyphShadowResolution", "Glyph Shadow Resolution", ms.glyphShadowResolution);
        addFloatTrack("glyphShadowOpacity", "Glyph Shadow Opacity", ms.glyphShadowOpacity);
        addFloatTrack("glyphShadowDistance", "Glyph Shadow Distance", ms.glyphShadowDistance);
        addFloatTrack("glyphShadowReceiverStrength", "Glyph Shadow Receiver Strength", ms.glyphShadowReceiverStrength);
        addBoolTrack("glyphShadowOnShell", "Glyph Shadows On Shell", ms.glyphShadowOnShell);
        addBoolTrack("glyphShadowBetweenSymbols", "Glyph Shadows Between Symbols", ms.glyphShadowBetweenSymbols);
        addBoolTrack("lensFlareEnabled", "Lens Flare Enabled", ms.lensFlareEnabled);
        addFloatTrack("lensFlareIntensity", "Lens Flare Intensity", ms.lensFlareIntensity);
        addFloatTrack("lensFlareThreshold", "Lens Flare Threshold", ms.lensFlareThreshold);
        addFloatTrack("lensFlareHaloRadius", "Lens Flare Halo Radius", ms.lensFlareHaloRadius);
        addFloatTrack("lensFlareStreakIntensity", "Lens Flare Streak Intensity", ms.lensFlareStreakIntensity);
        addFloatTrack("lensFlareStreakLength", "Lens Flare Streak Length", ms.lensFlareStreakLength);
        addFloatTrack("lensFlareGhostIntensity", "Lens Flare Ghost Intensity", ms.lensFlareGhostIntensity);
        addIntTrack("lensFlareGhostCount", "Lens Flare Ghost Count", ms.lensFlareGhostCount);
        addFloatTrack("lensFlareChromaticStrength", "Lens Flare Chromatic Strength", ms.lensFlareChromaticStrength);
        addFloatTrack("lensFlareStarburstIntensity", "Lens Flare Starburst Intensity", ms.lensFlareStarburstIntensity);
        addFloatTrack("lensFlareOcclusionStrength", "Lens Flare Occlusion Strength", ms.lensFlareOcclusionStrength);
        addFloatTrack("cameraDistance", "Matrix Camera Distance", ms.cameraDistance);
        addFloatTrack("cameraOrbitDegrees", "Matrix Camera Orbit", ms.cameraOrbitDegrees);
        addFloatTrack("cameraPushIn", "Matrix Camera Push-In", ms.cameraPushIn);
        addFloatTrack("cameraFovDegrees", "Matrix Camera FOV", ms.cameraFovDegrees);

        project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string savedProjectPath;
        if (!saveAnimationAutoTestProject(project, "matrix_sphere.vkanim",
                                          &savedProjectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] matrix_sphere save failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] saved project: "
                  << savedProjectPath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] matrix_sphere startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (BrushShowcaseProject::isAutotestMode(mode)) {
        const scene::SceneType* type =
            sceneTypes_.find(scene::kBrushShowcaseType);
        if (!type || !type->document) {
            std::cout << "[AnimationStudioTest] brush showcase scene document "
                         "missing from registry (expected "
                      << BrushShowcaseProject::kSceneFileName << ")\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        const uint32_t showcaseW = static_cast<uint32_t>(std::max(
            16, envInt("VULKAN_ANIMATION_WIDTH",
                       BrushShowcaseProject::kDefaultWidth)));
        const uint32_t showcaseH = static_cast<uint32_t>(std::max(
            16, envInt("VULKAN_ANIMATION_HEIGHT",
                       BrushShowcaseProject::kDefaultHeight)));
        RenderSettings rs =
            BrushShowcaseProject::defaultRenderSettings(outDir);
        rs.width = showcaseW;
        rs.height = showcaseH;
        rs.resume = envInt("VULKAN_ANIMATION_RESUME", 0) != 0;
        rs.overwriteExisting = !rs.resume;
        applyPreviewOverride(rs);
        const std::string scenePath =
            SettingsDocument::loadActive().documentPath(
                SettingsDocumentKind::Scene,
                BrushShowcaseProject::kSceneFileName);
        std::string buildError;
        AnimationProject built = BrushShowcaseProject::buildProjectFromAssets(
            scenePath, type->document.get(), rs,
            BrushShowcaseProject::kNarrationManifestPath, &buildError);
        if (built.sequences.empty()) {
            std::cout << "[AnimationStudioTest] brush showcase project build "
                         "failed: " << buildError << "\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        animationStudio_->project() = std::move(built);
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string projectPath;
        if (!saveAnimationAutoTestProject(
                animationStudio_->project(),
                BrushShowcaseProject::kProjectFileName, &projectPath,
                &saveErr)) {
            std::cout << "[AnimationStudioTest] brush showcase save failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::string srtError;
        const std::string srtOut =
            (std::filesystem::path(outDir) /
             BrushShowcaseProject::kSrtFileName).string();
        if (!BrushShowcaseProject::writeSrt(
                animationStudio_->project(), srtOut, &srtError)) {
            std::cout << "[AnimationStudioTest] brush showcase SRT failed: "
                      << srtError << std::endl;
        }
        const std::filesystem::path projectDir =
            std::filesystem::path(projectPath).parent_path();
        if (!projectDir.empty()) {
            BrushShowcaseProject::writeSrt(
                animationStudio_->project(),
                (projectDir / BrushShowcaseProject::kSrtFileName).string(),
                nullptr);
        }
        std::cout << "[AnimationStudioTest] saved recipe project: "
                  << projectPath
                  << " frames="
                  << static_cast<int>(std::ceil(
                         animationStudio_->project().durationSeconds *
                         BrushShowcaseProject::kFrameRate -
                         1.0e-7))
                  << " fps=" << BrushShowcaseProject::kFrameRate
                  << " duration="
                  << animationStudio_->project().durationSeconds
                  << " scene=" << scenePath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] brush_showcase startRender "
                         "failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (MadeiraCinematicProject::isAutotestMode(mode)) {
        const scene::SceneType* type =
            sceneTypes_.find(scene::kMadeiraRiverCinematicType);
        if (!type || !type->document) {
            std::cout << "[AnimationStudioTest] madeira scene document missing "
                         "from registry (expected "
                      << MadeiraCinematicProject::kSceneFileName << ")\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        const uint32_t madeiraW = static_cast<uint32_t>(std::max(
            16, envInt("VULKAN_ANIMATION_WIDTH",
                       MadeiraCinematicProject::kDefaultWidth)));
        const uint32_t madeiraH = static_cast<uint32_t>(std::max(
            16, envInt("VULKAN_ANIMATION_HEIGHT",
                       MadeiraCinematicProject::kDefaultHeight)));
        RenderSettings rs = makeCinematicRenderSettings(
            MadeiraCinematicProject::kVideoFileName, outDir, madeiraW,
            madeiraH);
        applyPreviewOverride(rs);
        const std::string scenePath = SettingsDocument::loadActive()
            .documentPath(SettingsDocumentKind::Scene,
                          MadeiraCinematicProject::kSceneFileName);
        AnimationProject built = MadeiraCinematicProject::buildProject(
            scenePath, type->document.get(), rs);
        if (built.sequences.empty()) {
            std::cout << "[AnimationStudioTest] madeira project build failed\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        animationStudio_->project() = std::move(built);
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string projectPath;
        if (!saveAnimationAutoTestProject(
                animationStudio_->project(),
                MadeiraCinematicProject::kProjectFileName, &projectPath,
                &saveErr)) {
            std::cout << "[AnimationStudioTest] madeira save failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] saved recipe project: "
                  << projectPath
                  << " frames=" << MadeiraCinematicProject::kFrameCount
                  << " fps=" << MadeiraCinematicProject::kFrameRate
                  << " duration=" << MadeiraCinematicProject::kDurationSeconds
                  << " scene=" << scenePath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] madeira_river startRender "
                         "failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (ClothesLabShowcaseProject::isAutotestMode(mode)) {
        const scene::SceneType* type =
            sceneTypes_.find(ClothesLabShowcaseProject::kSceneTypeId);
        if (!type || !type->document) {
            std::cout << "[AnimationStudioTest] Clothes Lab showcase scene "
                         "document missing from registry (expected "
                      << ClothesLabShowcaseProject::kSceneFileName << ")\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        const bool extended = ClothesLabShowcaseProject::isExtendedMode(mode);
        const uint32_t showcaseW = static_cast<uint32_t>(std::max(
            16, envInt("VULKAN_ANIMATION_WIDTH",
                       ClothesLabShowcaseProject::kDefaultWidth)));
        const uint32_t showcaseH = static_cast<uint32_t>(std::max(
            16, envInt("VULKAN_ANIMATION_HEIGHT",
                       ClothesLabShowcaseProject::kDefaultHeight)));
        RenderSettings rs = ClothesLabShowcaseProject::defaultRenderSettings(
            outDir, extended);
        rs.width = showcaseW;
        rs.height = showcaseH;
        rs.videoPath = extended ? ClothesLabShowcaseProject::kExtendedVideoFileName
                                : ClothesLabShowcaseProject::kVideoFileName;
        applyPreviewOverride(rs);
        const std::string scenePath = SettingsDocument::loadActive()
            .documentPath(SettingsDocumentKind::Scene,
                          ClothesLabShowcaseProject::kSceneFileName);
        AnimationProject built = ClothesLabShowcaseProject::buildProject(
            scenePath, type->document.get(), rs, extended);
        if (built.sequences.empty()) {
            std::cout << "[AnimationStudioTest] Clothes Lab showcase project "
                         "build failed\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        animationStudio_->project() = std::move(built);
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string projectPath;
        const char* projectName =
            extended ? ClothesLabShowcaseProject::kExtendedProjectFileName
                     : ClothesLabShowcaseProject::kProjectFileName;
        if (!saveAnimationAutoTestProject(animationStudio_->project(), projectName,
                                          &projectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] Clothes Lab showcase save "
                         "failed: " << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        const int frameCount = extended
            ? ClothesLabShowcaseProject::kExtendedFrameCount
            : ClothesLabShowcaseProject::kFrameCount;
        const double duration = extended
            ? ClothesLabShowcaseProject::kExtendedDurationSeconds
            : ClothesLabShowcaseProject::kDurationSeconds;
        std::cout << "[AnimationStudioTest] saved recipe project: "
                  << projectPath << " frames=" << frameCount
                  << " fps=" << ClothesLabShowcaseProject::kFrameRate
                  << " duration=" << duration
                  << " scene=" << scenePath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] Clothes Lab showcase "
                         "startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (StadiumHumanWalkProject::isAutotestMode(mode)) {
        const scene::SceneType* type =
            sceneTypes_.find(scene::kFootballStadiumHumanWalkType);
        if (!type || !type->document) {
            std::cout << "[AnimationStudioTest] stadium human walk scene "
                         "document missing from registry (expected "
                      << StadiumHumanWalkProject::kSceneFileName << ")\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        const uint32_t walkW = static_cast<uint32_t>(std::max(
            16, envInt("VULKAN_ANIMATION_WIDTH",
                       StadiumHumanWalkProject::kDefaultWidth)));
        const uint32_t walkH = static_cast<uint32_t>(std::max(
            16, envInt("VULKAN_ANIMATION_HEIGHT",
                       StadiumHumanWalkProject::kDefaultHeight)));
        RenderSettings rs = makeCinematicRenderSettings(
            StadiumHumanWalkProject::kVideoFileName, outDir, walkW, walkH);
        applyPreviewOverride(rs);
        const std::string scenePath = SettingsDocument::loadActive()
            .documentPath(SettingsDocumentKind::Scene,
                          StadiumHumanWalkProject::kSceneFileName);
        AnimationProject built = StadiumHumanWalkProject::buildProject(
            scenePath, type->document.get(), rs);
        if (built.sequences.empty()) {
            std::cout << "[AnimationStudioTest] stadium human walk project "
                         "build failed\n";
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        animationStudio_->project() = std::move(built);
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string projectPath;
        if (!saveAnimationAutoTestProject(
                animationStudio_->project(),
                StadiumHumanWalkProject::kProjectFileName, &projectPath,
                &saveErr)) {
            std::cout << "[AnimationStudioTest] stadium human walk save "
                         "failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] saved recipe project: "
                  << projectPath
                  << " frames=" << StadiumHumanWalkProject::kFrameCount
                  << " fps=" << StadiumHumanWalkProject::kFrameRate
                  << " duration=" << StadiumHumanWalkProject::kDurationSeconds
                  << " scene=" << scenePath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] stadium human walk "
                         "startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (mode == "football_stadium" || mode == "football-stadium") {
        AnimationProject& project = animationStudio_->project();
        project = AnimationProject{};
        project.name = "Football Stadium \xE2\x80\x94 Spring Flyby";
        project.description =
            "Deterministic 16 s spring daylight SDF stadium cinematic: approach "
            "the +Z main entrance, glide through the x=0 tunnel (z 85->40) "
            "into the bowl, settle at pitch centre and look around a full 360 "
            "degrees at the stands, then fly up and back over the open roof to "
            "an aerial view while keeping the stadium centre framed (480 frames "
            "at 30 FPS, 1920x1080 H.264).";
        AnimationSceneRecipe& recipe = project.sceneRecipe;
        recipe.sceneType = "football-stadium";
        recipe.sceneName = "Football Stadium";
        recipe.worldSize = 512.0f;
        recipe.chunkSize = 16.0f;
        recipe.seed = 20261221ull;
        auto jsonNumber = [](double value) {
            geojson::Value v;
            v.type = geojson::Value::Type::Number;
            v.number = value;
            return v;
        };
        auto jsonString = [](const std::string& value) {
            geojson::Value v;
            v.type = geojson::Value::Type::String;
            v.string = value;
            return v;
        };
        auto jsonBool = [](bool value) {
            geojson::Value v;
            v.type = geojson::Value::Type::Bool;
            v.boolean = value;
            return v;
        };
        if (const scene::SceneType* stadiumType =
                sceneTypes_.find(scene::kFootballStadiumType);
            stadiumType && stadiumType->document) {
            const SceneDocument& doc = *stadiumType->document;
            recipe.worldSize = doc.worldSize;
            recipe.chunkSize = doc.chunkSize;
            recipe.seed = doc.seed;
            recipe.sceneConfiguration = doc.sceneConfiguration;
            recipe.terrainConfiguration = doc.terrainConfiguration;
            recipe.initialEnvironment = doc.initialEnvironment;
            recipe.proceduralSeeds = doc.proceduralSeeds;
            recipe.materials = doc.materials;
            recipe.dependencyVersions = doc.dependencyVersions;
            recipe.requiredFeatures = doc.requiredFeatures;
            recipe.objects = doc.objects;
            recipe.assets = doc.assets;
            recipe.dynamicLayers.clear();
            for (const SceneDocumentLayer& layer : doc.dynamicLayers) {
                geojson::Value entry;
                entry.type = geojson::Value::Type::Object;
                if (layer.id >= 0) {
                    animationJsonSetMember(
                        entry, "layerId", jsonString(std::to_string(layer.id)));
                }
                animationJsonSetMember(entry, "id",
                                       jsonNumber(static_cast<double>(layer.id)));
                animationJsonSetMember(entry, "name", jsonString(layer.name));
                animationJsonSetMember(entry, "renderer",
                                       jsonString(layer.renderer));
                if (!layer.role.empty())
                    animationJsonSetMember(entry, "role",
                                           jsonString(layer.role));
                animationJsonSetMember(entry, "enabled",
                                       jsonBool(layer.enabled));
                recipe.dynamicLayers.push_back(std::move(entry));
            }
        } else {
            recipe.requiredFeatures = {"scene-document-v1", "procedural-sdf",
                                       "football-stadium", "composite-brushes",
                                       "layer-impostors"};
        }
        project.setSceneReference(SettingsDocument::loadActive().documentPath(SettingsDocumentKind::Scene, "football-stadium.vkscene"),
                                  "Football Stadium", 0, "football-stadium");
        project.setFrameRate(30.0);
        project.durationSeconds = 16.0;
        project.ensureDefaultSequence();
        AnimationSequence& seq = project.sequences[0];
        seq.name = "Spring Stadium Flyby";
        seq.durationSeconds = 16.0;
        seq.transition.type = SequenceTransition::Type::Cut;
        // Every animation exports with the bottom-left transparent WebM branding
        // banner; authored sky/atmosphere clouds remain from the scene recipe.
        seq.overlayLayers = OverlayLayer::brandingDefaults();
        const uint32_t stadiumW = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1920)));
        const uint32_t stadiumH = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 1080)));
        RenderSettings rs = makeCinematicRenderSettings(
            "football_stadium_spring_flyby_banner.mp4", outDir, stadiumW, stadiumH);
        applyPreviewOverride(rs);
        seq.renderSettings = rs;
        project.renderSettings = rs;

        seq.camera.lookAtTargetActive = true;
        seq.camera.showPath = true;
        // 8 s / 240 frames @ 30 FPS, three editable phases:
        //   0.0-3.0 s  approach +Z main entrance (x=0), glide through the
        //              tunnel (z 85->40, opening x +/-2.7, y 0.2..6.2) and
        //              settle at pitch centre (0, 2.2, 0).
        //   3.0-6.0 s  near-stationary at centre while camera.target orbits
        //              360 degrees (8 keys, 45 degrees / 0.375 s each,
        //              starting facing -Z into the field) at radius 20 m and
        //              target height 4.0 m to frame stands and pitch.
        //   6.0-8.0 s  fly upward and backward (+Z) through the open central
        //              roof (y >= 24 m before z passes the +/-43.5 inner roof
        //              edge / facade) to an aerial view; target settles on the
        //              stadium centre (0, 2.0, 0) so the exit keeps the
        //              stadium framed.
        AnimationTrack& pos = seq.ensureTrack("camera.position",
                                              InterpolationMode::CatmullRom);
        pos.displayName = "Camera Position";
        // Entrance approach (outside z=112 -> outer mouth z=85).
        pos.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0.0f, 3.2f, 112.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(0.85, AnimationValue::fromVec3(glm::vec3(0.0f, 3.2f, 98.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(1.55, AnimationValue::fromVec3(glm::vec3(0.0f, 3.2f, 85.0f)),
                        InterpolationMode::CatmullRom);
        // Tunnel (z 85 -> 40, straight x=0 centre line, eye height ~3.2 m
        // inside the x +/-2.7, y 0.2..6.2 opening).
        pos.addKeyframe(1.95, AnimationValue::fromVec3(glm::vec3(0.0f, 3.2f, 72.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(2.30, AnimationValue::fromVec3(glm::vec3(0.0f, 3.2f, 57.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(2.60, AnimationValue::fromVec3(glm::vec3(0.0f, 3.1f, 43.0f)),
                        InterpolationMode::CatmullRom);
        // Emerging into the bowl and moving to pitch centre.
        pos.addKeyframe(2.82, AnimationValue::fromVec3(glm::vec3(0.0f, 2.6f, 20.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(3.00, AnimationValue::fromVec3(glm::vec3(0.0f, 2.2f, 0.0f)),
                        InterpolationMode::CatmullRom);
        // Near-stationary look-around hold at centre (3.0-6.0 s).
        pos.addKeyframe(3.15, AnimationValue::fromVec3(glm::vec3(0.0f, 2.2f, 0.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(4.50, AnimationValue::fromVec3(glm::vec3(0.0f, 2.2f, 0.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(5.85, AnimationValue::fromVec3(glm::vec3(0.0f, 2.2f, 0.0f)),
                        InterpolationMode::CatmullRom);
        // Fly-out: rise through the open centre, then climb/back over the
        // +Z stand and roof (kept above the ~23.5 m roof once past z=43.5).
        pos.addKeyframe(6.00, AnimationValue::fromVec3(glm::vec3(0.0f, 2.3f, 0.2f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(6.30, AnimationValue::fromVec3(glm::vec3(0.0f, 6.5f, 2.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(6.65, AnimationValue::fromVec3(glm::vec3(0.0f, 17.0f, 6.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(7.00, AnimationValue::fromVec3(glm::vec3(0.0f, 30.0f, 16.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(7.35, AnimationValue::fromVec3(glm::vec3(0.0f, 44.0f, 38.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(7.70, AnimationValue::fromVec3(glm::vec3(0.0f, 57.0f, 78.0f)),
                        InterpolationMode::CatmullRom);
        pos.addKeyframe(8.00, AnimationValue::fromVec3(glm::vec3(0.0f, 68.0f, 122.0f)),
                        InterpolationMode::CatmullRom);

        AnimationTrack& target = seq.ensureTrack("camera.target",
                                                 InterpolationMode::CatmullRom);
        target.displayName = "Camera Target";
        // Outside approach: look through the tunnel toward the stadium centre.
        target.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0.0f, 4.0f, 0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(1.55, AnimationValue::fromVec3(glm::vec3(0.0f, 3.6f, 0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(2.60, AnimationValue::fromVec3(glm::vec3(0.0f, 3.4f, 0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(2.85, AnimationValue::fromVec3(glm::vec3(0.0f, 3.7f, -10.0f)),
                           InterpolationMode::CatmullRom);
        // 360-degree look-around: target orbits camera(0, 2.2, 0) at 20 m
        // radius, y=4.0 m, in 45-degree steps from facing -Z (3.0 s) back to
        // -Z (6.0 s); smooth Catmull-Rom interpolation between the 9 keys.
        target.addKeyframe(3.000, AnimationValue::fromVec3(glm::vec3(0.0f, 4.0f, -20.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(3.375, AnimationValue::fromVec3(glm::vec3(-14.142f, 4.0f, -14.142f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(3.750, AnimationValue::fromVec3(glm::vec3(-20.0f, 4.0f, 0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(4.125, AnimationValue::fromVec3(glm::vec3(-14.142f, 4.0f, 14.142f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(4.500, AnimationValue::fromVec3(glm::vec3(0.0f, 4.0f, 20.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(4.875, AnimationValue::fromVec3(glm::vec3(14.142f, 4.0f, 14.142f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(5.250, AnimationValue::fromVec3(glm::vec3(20.0f, 4.0f, 0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(5.625, AnimationValue::fromVec3(glm::vec3(14.142f, 4.0f, -14.142f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(6.000, AnimationValue::fromVec3(glm::vec3(0.0f, 4.0f, -20.0f)),
                           InterpolationMode::CatmullRom);
        // Fly-out: smoothly settle the target on the stadium centre and hold
        // it there while the camera climbs/backs away to the aerial view.
        target.addKeyframe(6.15, AnimationValue::fromVec3(glm::vec3(0.0f, 3.6f, -12.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(6.30, AnimationValue::fromVec3(glm::vec3(0.0f, 2.8f, -4.5f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(6.45, AnimationValue::fromVec3(glm::vec3(0.0f, 2.0f, 0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(6.80, AnimationValue::fromVec3(glm::vec3(0.0f, 2.0f, 0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(7.20, AnimationValue::fromVec3(glm::vec3(0.0f, 2.0f, 0.0f)),
                           InterpolationMode::CatmullRom);
        target.addKeyframe(8.00, AnimationValue::fromVec3(glm::vec3(0.0f, 2.0f, 0.0f)),
                           InterpolationMode::CatmullRom);

        AnimationTrack& fov = seq.ensureTrack("camera.fov",
                                              InterpolationMode::Linear);
        fov.displayName = "Camera FOV";
        fov.addKeyframe(0.0, AnimationValue::fromFloat(58.0f));
        fov.addKeyframe(1.55, AnimationValue::fromFloat(56.0f));
        fov.addKeyframe(2.60, AnimationValue::fromFloat(50.0f));
        fov.addKeyframe(3.00, AnimationValue::fromFloat(55.0f));
        fov.addKeyframe(4.50, AnimationValue::fromFloat(60.0f));
        fov.addKeyframe(6.00, AnimationValue::fromFloat(56.0f));
        fov.addKeyframe(7.00, AnimationValue::fromFloat(53.0f));
        fov.addKeyframe(8.00, AnimationValue::fromFloat(58.0f));
        AnimationTrack& roll = seq.ensureTrack("camera.roll",
                                               InterpolationMode::Linear);
        roll.displayName = "Camera Roll";
        roll.addKeyframe(0.0, AnimationValue::fromFloat(0.0f));
        roll.addKeyframe(1.55, AnimationValue::fromFloat(0.0f));
        roll.addKeyframe(2.60, AnimationValue::fromFloat(0.0f));
        roll.addKeyframe(3.00, AnimationValue::fromFloat(0.0f));
        roll.addKeyframe(6.00, AnimationValue::fromFloat(0.0f));
        roll.addKeyframe(6.80, AnimationValue::fromFloat(-1.0f));
        roll.addKeyframe(7.40, AnimationValue::fromFloat(0.6f));
        roll.addKeyframe(8.00, AnimationValue::fromFloat(0.8f));

        // Spring daylight: re-assert the selection and authored look as frame
        // tracks so they survive the animation host's weather reset order.
        auto constantTrack = [&](const char* id, const char* name,
                                 const AnimationValue& value) {
            AnimationTrack& t = seq.ensureTrack(id, InterpolationMode::Constant);
            t.displayName = name;
            t.addKeyframe(0.0, value, InterpolationMode::Constant);
            t.addKeyframe(8.0, value, InterpolationMode::Constant);
        };
        constantTrack("environment.season", "Season (Spring)",
                      AnimationValue::fromFloat(0.0f));
        constantTrack("environment.timeOfDay", "Time Of Day (Afternoon)",
                      AnimationValue::fromFloat(3.0f));
        constantTrack("environment.weatherPreset", "Weather (Partly Cloudy)",
                      AnimationValue::fromFloat(1.0f));
        constantTrack("environment.sunAzimuth", "Sun Azimuth",
                      AnimationValue::fromFloat(225.0f));
        constantTrack("environment.sunElevation", "Sun Elevation",
                      AnimationValue::fromFloat(35.0f));
        constantTrack("environment.sky.horizonColor", "Sky Horizon Color",
                      AnimationValue::fromVec3(glm::vec3(0.56f, 0.75f, 0.95f)));
        constantTrack("environment.sky.zenithColor", "Sky Zenith Color",
                      AnimationValue::fromVec3(glm::vec3(0.07f, 0.24f, 0.58f)));
        constantTrack("environment.sky.warmth", "Sky Warmth",
                      AnimationValue::fromFloat(0.08f));
        constantTrack("environment.clouds.coverage", "Cloud Low Coverage",
                      AnimationValue::fromFloat(0.58f));
        constantTrack("environment.clouds.midCoverage", "Cloud Mid Coverage",
                      AnimationValue::fromFloat(0.48f));
        constantTrack("environment.clouds.highCoverage", "Cloud High Coverage",
                      AnimationValue::fromFloat(0.38f));
        constantTrack("environment.clouds.exposure", "Cloud Exposure",
                      AnimationValue::fromFloat(1.05f));
        {
            AnimationTrack& t = seq.ensureTrack("environment.clouds.timeScale",
                                                InterpolationMode::Linear);
            t.displayName = "Cloud Time Scale";
            t.addKeyframe(0.0, AnimationValue::fromFloat(0.45f));
            t.addKeyframe(4.0, AnimationValue::fromFloat(0.53f));
            t.addKeyframe(8.0, AnimationValue::fromFloat(0.62f));
            AnimationTrack& w = seq.ensureTrack("environment.wind.speed",
                                                InterpolationMode::Linear);
            w.displayName = "Wind Speed";
            w.addKeyframe(0.0, AnimationValue::fromFloat(0.55f));
            w.addKeyframe(4.0, AnimationValue::fromFloat(0.70f));
            w.addKeyframe(8.0, AnimationValue::fromFloat(0.62f));
        }

        // Keep the deterministic simulation weather block aligned with the
        // authored spring-day environment so the simulation state pass does
        // not rewrite the season/preset after hostReset() and the explicit
        // snow-off block survives every frame (snow stays disabled).
        {
            geojson::Value simWeather;
            simWeather.type = geojson::Value::Type::Object;
            animationJsonSetMember(simWeather, "enabled", jsonBool(true));
            animationJsonSetMember(simWeather, "preset", jsonNumber(1.0));
            animationJsonSetMember(simWeather, "season", jsonNumber(0.0));
            animationJsonSetMember(simWeather, "timeOfDay", jsonNumber(3.0));
            animationJsonSetMember(simWeather, "snow", jsonNumber(0.0));
            animationJsonSetMember(simWeather, "temperatureC", jsonNumber(20.0));
            project.simulation.weather = simWeather;
            geojson::Value simSnow;
            simSnow.type = geojson::Value::Type::Object;
            animationJsonSetMember(simSnow, "enabled", jsonBool(false));
            animationJsonSetMember(simSnow, "amount", jsonNumber(0.0));
            project.simulation.snow = simSnow;
        }

        // Double the authored 8 s timeline to a 16 s film: every camera
        // and environment key is scaled uniformly so motion timing,
        // Catmull-Rom segments and constant tracks all end at 16 s.
        for (AnimationTrack& track : seq.tracks) {
            for (AnimationKeyframe& key : track.keyframes)
                key.timeSeconds *= 2.0;
            track.sortKeyframes();
        }
        project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string projectPath;
        if (!saveAnimationAutoTestProject(project,
                                          "football_stadium_spring_flyby.vkanim",
                                          &projectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] football stadium save failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] saved recipe project: "
                  << projectPath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] football_stadium startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (mode == "football_stadium_night" || mode == "football-stadium-night") {
        AnimationProject& project = animationStudio_->project();
        project = AnimationProject{};
        project.name = "Football Stadium \xE2\x80\x94 Night Flyby";
        project.description =
            "Deterministic 16 s night SDF stadium flyby: moonlit sky establishing "
            "shot, open main entrance pass, interior corridor into the bowl, "
            "seat/field orbit and exit through the open entrance (240 frames at "
            "30 FPS, 1920x1080 H.264).";
        AnimationSceneRecipe& recipe = project.sceneRecipe;
        recipe.sceneType = "football-stadium";
        recipe.sceneName = "Football Stadium";
        recipe.worldSize = 512.0f;
        recipe.chunkSize = 16.0f;
        recipe.seed = 20261221ull;
        auto jsonNumber = [](double value) {
            geojson::Value v;
            v.type = geojson::Value::Type::Number;
            v.number = value;
            return v;
        };
        auto jsonString = [](const std::string& value) {
            geojson::Value v;
            v.type = geojson::Value::Type::String;
            v.string = value;
            return v;
        };
        auto jsonBool = [](bool value) {
            geojson::Value v;
            v.type = geojson::Value::Type::Bool;
            v.boolean = value;
            return v;
        };
        auto jsonObject = [] {
            geojson::Value v;
            v.type = geojson::Value::Type::Object;
            return v;
        };
        auto jsonVec3 = [&](const glm::vec3& value) {
            geojson::Value v;
            v.type = geojson::Value::Type::Array;
            for (int i = 0; i < 3; ++i) v.array.push_back(jsonNumber(value[i]));
            return v;
        };
        if (const scene::SceneType* stadiumType =
                sceneTypes_.find(scene::kFootballStadiumType);
            stadiumType && stadiumType->document) {
            const SceneDocument& doc = *stadiumType->document;
            recipe.worldSize = doc.worldSize;
            recipe.chunkSize = doc.chunkSize;
            recipe.seed = doc.seed;
            recipe.sceneConfiguration = doc.sceneConfiguration;
            recipe.terrainConfiguration = doc.terrainConfiguration;
            recipe.initialEnvironment = doc.initialEnvironment;
            recipe.proceduralSeeds = doc.proceduralSeeds;
            recipe.materials = doc.materials;
            recipe.dependencyVersions = doc.dependencyVersions;
            recipe.requiredFeatures = doc.requiredFeatures;
            recipe.objects = doc.objects;
            recipe.assets = doc.assets;
            recipe.dynamicLayers.clear();
            for (const SceneDocumentLayer& layer : doc.dynamicLayers) {
                geojson::Value entry = jsonObject();
                if (layer.id >= 0) {
                    animationJsonSetMember(
                        entry, "layerId", jsonString(std::to_string(layer.id)));
                }
                animationJsonSetMember(entry, "id",
                                       jsonNumber(static_cast<double>(layer.id)));
                animationJsonSetMember(entry, "name", jsonString(layer.name));
                animationJsonSetMember(entry, "renderer",
                                       jsonString(layer.renderer));
                if (!layer.role.empty())
                    animationJsonSetMember(entry, "role",
                                           jsonString(layer.role));
                animationJsonSetMember(entry, "enabled",
                                       jsonBool(layer.enabled));
                recipe.dynamicLayers.push_back(std::move(entry));
            }
        } else {
            recipe.requiredFeatures = {"scene-document-v1", "procedural-sdf",
                                       "football-stadium", "composite-brushes",
                                       "layer-impostors"};
        }
        // Night recipe environment (used by AnimationAppSceneHost::hostReset
        // before commands/tracks; tracks below reassert the live values).
        geojson::Value nightEnv = jsonObject();
        {
            geojson::Value weather = jsonObject();
            animationJsonSetMember(weather, "enabled", jsonBool(true));
            animationJsonSetMember(weather, "preset", jsonString("Clear"));
            animationJsonSetMember(weather, "season", jsonString("Spring"));
            animationJsonSetMember(weather, "timeOfDay", jsonString("Night"));
            animationJsonSetMember(nightEnv, "weather", std::move(weather));
            geojson::Value snow = jsonObject();
            animationJsonSetMember(snow, "enabled", jsonBool(false));
            animationJsonSetMember(snow, "amount", jsonNumber(0.0));
            animationJsonSetMember(nightEnv, "snow", std::move(snow));
            geojson::Value sky = jsonObject();
            animationJsonSetMember(sky, "horizonColor", jsonVec3(glm::vec3(0.025f, 0.040f, 0.070f)));
            animationJsonSetMember(sky, "zenithColor", jsonVec3(glm::vec3(0.002f, 0.010f, 0.045f)));
            animationJsonSetMember(sky, "warmth", jsonNumber(0.0));
            animationJsonSetMember(sky, "exponent", jsonNumber(1.05));
            animationJsonSetMember(sky, "sunFlare", jsonNumber(0.35));
            animationJsonSetMember(sky, "starIntensity", jsonNumber(1.0));
            animationJsonSetMember(sky, "milkyWayIntensity", jsonNumber(0.9));
            animationJsonSetMember(sky, "starMapEnabled", jsonBool(true));
            animationJsonSetMember(sky, "moonEnabled", jsonBool(true));
            animationJsonSetMember(sky, "moonBrightness", jsonNumber(1.15));
            animationJsonSetMember(sky, "auroraIntensity", jsonNumber(0.0));
            animationJsonSetMember(sky, "auroraEnabled", jsonBool(false));
            animationJsonSetMember(nightEnv, "sky", std::move(sky));
            geojson::Value moon = jsonObject();
            animationJsonSetMember(moon, "enabled", jsonBool(true));
            animationJsonSetMember(moon, "azimuthDeg", jsonNumber(190.0));
            animationJsonSetMember(moon, "elevationDeg", jsonNumber(17.0));
            animationJsonSetMember(moon, "brightness", jsonNumber(1.15));
            animationJsonSetMember(moon, "orbitSpeed", jsonNumber(0.0));
            animationJsonSetMember(moon, "moonlightEnabled", jsonBool(true));
            animationJsonSetMember(moon, "moonlightIntensity", jsonNumber(1.0));
            animationJsonSetMember(nightEnv, "moon", std::move(moon));
            geojson::Value clouds = jsonObject();
            animationJsonSetMember(clouds, "enabled", jsonBool(true));
            animationJsonSetMember(clouds, "lowCoverage", jsonNumber(0.12));
            animationJsonSetMember(clouds, "midCoverage", jsonNumber(0.08));
            animationJsonSetMember(clouds, "highCoverage", jsonNumber(0.06));
            animationJsonSetMember(clouds, "densityScale", jsonNumber(1.0));
            animationJsonSetMember(clouds, "timeScale", jsonNumber(0.32));
            animationJsonSetMember(clouds, "windResponse", jsonNumber(1.0));
            animationJsonSetMember(clouds, "exposure", jsonNumber(0.62));
            animationJsonSetMember(clouds, "shadowStrength", jsonNumber(0.45));
            animationJsonSetMember(clouds, "raymarchSteps", jsonNumber(24));
            animationJsonSetMember(clouds, "lightSteps", jsonNumber(5));
            animationJsonSetMember(clouds, "cloudTint", jsonVec3(glm::vec3(0.55f, 0.62f, 0.78f)));
            animationJsonSetMember(nightEnv, "clouds", std::move(clouds));
            geojson::Value atmosphere = jsonObject();
            animationJsonSetMember(atmosphere, "enabled", jsonBool(true));
            animationJsonSetMember(atmosphere, "density", jsonNumber(3.8e-5));
            animationJsonSetMember(atmosphere, "distanceDensity", jsonNumber(1.8e-6));
            animationJsonSetMember(atmosphere, "scatteringScale", jsonNumber(1.0));
            animationJsonSetMember(atmosphere, "sunScattering", jsonNumber(0.25));
            animationJsonSetMember(atmosphere, "ambientTinting", jsonNumber(0.25));
            animationJsonSetMember(atmosphere, "color", jsonVec3(glm::vec3(0.26f, 0.34f, 0.48f)));
            animationJsonSetMember(nightEnv, "atmosphere", std::move(atmosphere));
            geojson::Value wind = jsonObject();
            animationJsonSetMember(wind, "enabled", jsonBool(true));
            animationJsonSetMember(wind, "speed", jsonNumber(0.35));
            animationJsonSetMember(wind, "fbmAmplitude", jsonNumber(4.0));
            animationJsonSetMember(wind, "strength", jsonNumber(2.0));
            animationJsonSetMember(wind, "fbmFrequency", jsonNumber(0.002));
            animationJsonSetMember(wind, "fbmSeed", jsonNumber(12.0));
            animationJsonSetMember(nightEnv, "wind", std::move(wind));
            geojson::Value sun = jsonObject();
            animationJsonSetMember(sun, "azimuth", jsonNumber(300.0));
            animationJsonSetMember(sun, "elevation", jsonNumber(-35.0));
            animationJsonSetMember(sun, "intensity", jsonNumber(0.12));
            animationJsonSetMember(sun, "color", jsonVec3(glm::vec3(0.55f, 0.68f, 1.0f)));
            animationJsonSetMember(nightEnv, "sun", std::move(sun));
        }
        recipe.initialEnvironment = std::move(nightEnv);

        project.setSceneReference(
            SettingsDocument::loadActive().documentPath(
                SettingsDocumentKind::Scene, "football-stadium.vkscene"),
            "Football Stadium", 0, "football-stadium");
        project.setFrameRate(30.0);
        project.durationSeconds = 16.0;
        project.ensureDefaultSequence();
        AnimationSequence& seq = project.sequences[0];
        seq.name = "Night Stadium Flyby";
        seq.durationSeconds = 16.0;
        seq.transition.type = SequenceTransition::Type::Cut;
        seq.overlayLayers = OverlayLayer::brandingDefaults();
        const uint32_t nightW = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1920)));
        const uint32_t nightH = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 1080)));
        RenderSettings rs = makeCinematicRenderSettings(
            "football_stadium_night_flyby_banner.mp4", outDir, nightW, nightH);
        applyPreviewOverride(rs);
        seq.renderSettings = rs;
        project.renderSettings = rs;

        seq.camera.lookAtTargetActive = true;
        seq.camera.showPath = true;
        AnimationTrack& pos = seq.ensureTrack("camera.position",
                                              InterpolationMode::CatmullRom);
        pos.displayName = "Camera Position";
        struct CamKey { double t; glm::vec3 p; InterpolationMode interp; };
        const CamKey posKeys[] = {
            {0.0,  {38.0f, 44.0f, 172.0f}, InterpolationMode::CatmullRom},
            {1.1,  {24.0f, 32.0f, 138.0f}, InterpolationMode::CatmullRom},
            {2.0,  {6.0f, 18.0f, 112.0f},  InterpolationMode::CatmullRom},
            {2.7,  {0.0f, 7.0f, 94.0f},    InterpolationMode::Linear},
            {3.15, {0.0f, 4.4f, 83.5f},    InterpolationMode::Linear},
            {3.5,  {0.0f, 4.2f, 67.0f},    InterpolationMode::Linear},
            {4.0,  {0.0f, 5.8f, 44.0f},    InterpolationMode::CatmullRom},
            {4.6,  {-26.0f, 10.5f, 28.0f}, InterpolationMode::CatmullRom},
            {5.2,  {-42.0f, 13.5f, 2.0f},  InterpolationMode::CatmullRom},
            {5.8,  {-14.0f, 15.5f, -30.0f}, InterpolationMode::CatmullRom},
            {6.4,  {30.0f, 13.0f, -18.0f}, InterpolationMode::CatmullRom},
            {6.9,  {18.0f, 9.5f, 14.0f},   InterpolationMode::CatmullRom},
            {7.3,  {0.0f, 5.6f, 38.0f},    InterpolationMode::Linear},
            {7.65, {0.0f, 4.4f, 67.0f},    InterpolationMode::Linear},
            {8.0,  {0.0f, 7.0f, 104.0f},   InterpolationMode::CatmullRom},
        };
        for (const CamKey& key : posKeys)
            pos.addKeyframe(key.t, AnimationValue::fromVec3(key.p), key.interp);
        AnimationTrack& target = seq.ensureTrack("camera.target",
                                                 InterpolationMode::CatmullRom);
        target.displayName = "Camera Target";
        const CamKey targetKeys[] = {
            {0.0,  {0.0f, 58.0f, 0.0f},    InterpolationMode::CatmullRom},
            {1.1,  {0.0f, 34.0f, 0.0f},    InterpolationMode::CatmullRom},
            {2.0,  {0.0f, 18.0f, 10.0f},   InterpolationMode::CatmullRom},
            {2.7,  {0.0f, 6.5f, 20.0f},    InterpolationMode::Linear},
            {3.15, {0.0f, 4.4f, 20.0f},    InterpolationMode::Linear},
            {3.5,  {0.0f, 4.6f, 10.0f},    InterpolationMode::Linear},
            {4.0,  {0.0f, 5.5f, 0.0f},     InterpolationMode::CatmullRom},
            {4.6,  {-44.0f, 10.0f, 16.0f}, InterpolationMode::CatmullRom},
            {5.2,  {-50.0f, 11.0f, -12.0f}, InterpolationMode::CatmullRom},
            {5.8,  {12.0f, 12.0f, -38.0f}, InterpolationMode::CatmullRom},
            {6.4,  {44.0f, 11.0f, -8.0f},  InterpolationMode::CatmullRom},
            {6.9,  {0.0f, 7.0f, 36.0f},    InterpolationMode::CatmullRom},
            {7.3,  {0.0f, 5.0f, 80.0f},    InterpolationMode::Linear},
            {7.65, {0.0f, 4.6f, 100.0f},   InterpolationMode::Linear},
            {8.0,  {0.0f, 11.0f, 20.0f},   InterpolationMode::CatmullRom},
        };
        for (const CamKey& key : targetKeys)
            target.addKeyframe(key.t, AnimationValue::fromVec3(key.p), key.interp);
        AnimationTrack& fov = seq.ensureTrack("camera.fov",
                                              InterpolationMode::Linear);
        fov.displayName = "Camera FOV";
        fov.addKeyframe(0.0, AnimationValue::fromFloat(58.0f));
        fov.addKeyframe(1.1, AnimationValue::fromFloat(56.0f));
        fov.addKeyframe(2.0, AnimationValue::fromFloat(52.0f));
        fov.addKeyframe(3.5, AnimationValue::fromFloat(48.0f));
        fov.addKeyframe(4.6, AnimationValue::fromFloat(43.0f));
        fov.addKeyframe(6.4, AnimationValue::fromFloat(44.0f));
        fov.addKeyframe(7.3, AnimationValue::fromFloat(50.0f));
        fov.addKeyframe(8.0, AnimationValue::fromFloat(58.0f));
        AnimationTrack& roll = seq.ensureTrack("camera.roll",
                                               InterpolationMode::Linear);
        roll.displayName = "Camera Roll";
        roll.addKeyframe(0.0, AnimationValue::fromFloat(0.0f));
        roll.addKeyframe(1.1, AnimationValue::fromFloat(-1.0f));
        roll.addKeyframe(3.5, AnimationValue::fromFloat(0.4f));
        roll.addKeyframe(5.2, AnimationValue::fromFloat(1.0f));
        roll.addKeyframe(6.4, AnimationValue::fromFloat(-0.6f));
        roll.addKeyframe(8.0, AnimationValue::fromFloat(0.6f));

        auto constantTrack = [&](const char* id, const char* name,
                                 const AnimationValue& value) {
            AnimationTrack& t = seq.ensureTrack(id, InterpolationMode::Constant);
            t.displayName = name;
            t.addKeyframe(0.0, value, InterpolationMode::Constant);
            t.addKeyframe(8.0, value, InterpolationMode::Constant);
        };
        constantTrack("environment.season", "Season (Spring)",
                      AnimationValue::fromFloat(0.0f));
        constantTrack("environment.timeOfDay", "Time Of Day (Night)",
                      AnimationValue::fromFloat(5.0f));
        constantTrack("environment.weatherPreset", "Weather (Clear Night)",
                      AnimationValue::fromFloat(0.0f));
        constantTrack("environment.sunAzimuth", "Sun Azimuth",
                      AnimationValue::fromFloat(300.0f));
        constantTrack("environment.sunElevation", "Sun Elevation",
                      AnimationValue::fromFloat(-35.0f));
        constantTrack("environment.atmosphere.density", "Fog Density",
                      AnimationValue::fromFloat(3.8e-5f));
        constantTrack("environment.atmosphere.distanceDensity", "Distance Haze",
                      AnimationValue::fromFloat(1.8e-6f));
        constantTrack("environment.atmosphere.color", "Fog Color",
                      AnimationValue::fromVec3(glm::vec3(0.26f, 0.34f, 0.48f)));
        constantTrack("environment.sky.horizonColor", "Night Horizon Color",
                      AnimationValue::fromVec3(glm::vec3(0.025f, 0.040f, 0.070f)));
        constantTrack("environment.sky.zenithColor", "Night Zenith Color",
                      AnimationValue::fromVec3(glm::vec3(0.002f, 0.010f, 0.045f)));
        constantTrack("environment.sky.warmth", "Sky Warmth",
                      AnimationValue::fromFloat(0.0f));
        constantTrack("environment.clouds.coverage", "Cloud Low Coverage",
                      AnimationValue::fromFloat(0.12f));
        constantTrack("environment.clouds.midCoverage", "Cloud Mid Coverage",
                      AnimationValue::fromFloat(0.08f));
        constantTrack("environment.clouds.highCoverage", "Cloud High Coverage",
                      AnimationValue::fromFloat(0.06f));
        constantTrack("environment.clouds.exposure", "Cloud Exposure",
                      AnimationValue::fromFloat(0.62f));
        {
            AnimationTrack& t = seq.ensureTrack("environment.clouds.timeScale",
                                                InterpolationMode::Linear);
            t.displayName = "Cloud Time Scale";
            t.addKeyframe(0.0, AnimationValue::fromFloat(0.28f));
            t.addKeyframe(8.0, AnimationValue::fromFloat(0.38f));
            AnimationTrack& w = seq.ensureTrack("environment.wind.speed",
                                                InterpolationMode::Linear);
            w.displayName = "Wind Speed";
            w.addKeyframe(0.0, AnimationValue::fromFloat(0.30f));
            w.addKeyframe(4.0, AnimationValue::fromFloat(0.40f));
            w.addKeyframe(8.0, AnimationValue::fromFloat(0.34f));
        }
        {
            geojson::Value simWeather = jsonObject();
            animationJsonSetMember(simWeather, "enabled", jsonBool(true));
            animationJsonSetMember(simWeather, "preset", jsonNumber(0.0));
            animationJsonSetMember(simWeather, "season", jsonNumber(0.0));
            animationJsonSetMember(simWeather, "timeOfDay", jsonNumber(5.0));
            animationJsonSetMember(simWeather, "snow", jsonNumber(0.0));
            animationJsonSetMember(simWeather, "temperatureC", jsonNumber(14.0));
            project.simulation.weather = simWeather;
            geojson::Value simSnow = jsonObject();
            animationJsonSetMember(simSnow, "enabled", jsonBool(false));
            animationJsonSetMember(simSnow, "amount", jsonNumber(0.0));
            project.simulation.snow = simSnow;
        }
        // Double the authored 8 s timeline to a 16 s film: every camera
        // and environment key is scaled uniformly so motion timing,
        // Catmull-Rom segments and constant tracks all end at 16 s.
        for (AnimationTrack& track : seq.tracks) {
            for (AnimationKeyframe& key : track.keyframes)
                key.timeSeconds *= 2.0;
            track.sortKeyframes();
        }
        project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string projectPath;
        if (!saveAnimationAutoTestProject(project,
                                          "football_stadium_night_flyby.vkanim",
                                          &projectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] football stadium night save failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] saved recipe project: "
                  << projectPath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] football_stadium_night startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (mode == "wall_destruction") {
        AnimationProject& project = animationStudio_->project();
        project = AnimationProject{};
        project.name = "SDF Brick Wall Destruction";
        project.description =
            "Deterministic 4 s SDF rigid-body Voronoi wall destruction movie "
            "(120 frames at 30 FPS, 480 fixed 120 Hz steps).";
        project.sceneRecipe.sceneType = "referenced";
        project.sceneRecipe.sceneName = "Wall Destruction";
        project.setSceneReference(SettingsDocument::loadActive().documentPath(SettingsDocumentKind::Scene, "wall-destruction.vkscene"),
                                  "Wall Destruction");
        project.sceneRecipe.requiredFeatures = {"sdf", "raymarch", "dynamic-sdf"};
        project.setFrameRate(30.0);
        project.durationSeconds = 4.0;
        project.ensureDefaultSequence();
        AnimationSequence& seq = project.sequences[0];
        seq.name = "Brick Wall Destruction";
        seq.durationSeconds = 4.0;
        seq.overlayLayers = OverlayLayer::brandingDefaults();
        seq.transition.type = SequenceTransition::Type::Cut;
        seq.wallDestruction.enabled = true;
        seq.wallDestruction.clamp();
        const uint32_t wallW = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1920)));
        const uint32_t wallH = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 1080)));
        RenderSettings rs;
        rs.width = wallW;
        rs.height = wallH;
        rs.outputDirectory = outDir;
        rs.manifestPath = "manifest.json";
        rs.videoPath = "brick_wall_destruction_banner.mp4";
        rs.outputMode = OutputMode::Mp4;
        rs.streamingEncode = false;
        rs.keepImageSequence = false;
        rs.imageFormat = ImageFormat::Png;
        rs.videoCodec = VideoCodec::H264;
        rs.crf = 18;
        rs.audioEnabled = false;
        rs.frameRangeAll = true;
        rs.frameStart = -1;
        rs.frameEnd = -1;
        // Optional resume of an interrupted long render: completed PNG frames
        // recorded in manifest.json under the same settings are skipped.
        rs.resume = envInt("VULKAN_ANIMATION_RESUME", 0) != 0;
        rs.overwriteExisting = !rs.resume;
        rs.motionBlur = false;
        rs.temporalSamples = 1;
        // Custom with -1 override sentinels preserves the caller's Maximum
        // graphics quality environment settings (SDF shadows, reflections,
        // refractions, diffuse GI, clouds, procedural materials, etc.).
        rs.qualityPreset = RenderQualityPreset::Custom;
        rs.overrideRaycastPixelSize = -1;
        rs.overrideSdfMaxSteps = -1;
        rs.overrideSdfSmokeSamples = -1;
        rs.overrideShadowMaxSteps = -1;
        rs.overrideVegetationRenderScalePercent = -1;
        rs.overrideCloudRaymarchSteps = -1;
        rs.overrideCloudLightSteps = -1;
        rs.overrideReflections = -1;
        rs.overrideRefractions = -1;
        rs.overrideShadows = -1;
        rs.overrideClouds = -1;
        rs.overrideVegetation = -1;
        rs.overrideRayMarching = -1;
        applyPreviewOverride(rs);
        seq.renderSettings = rs;
        project.renderSettings = rs;
        // Cinematic push-in on the 4 x 3 m wall: read the impact, then widen
        // the framing slightly to follow the falling fragments and debris.
        seq.camera.lookAtTargetActive = true;
        AnimationTrack& posTrack = seq.ensureTrack("camera.position",
                                                   InterpolationMode::CatmullRom);
        posTrack.displayName = "Camera Position";
        posTrack.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(2.95f, 2.20f, 6.55f)),
                             InterpolationMode::CatmullRom);
        posTrack.addKeyframe(1.0, AnimationValue::fromVec3(glm::vec3(2.45f, 1.98f, 5.85f)),
                             InterpolationMode::CatmullRom);
        posTrack.addKeyframe(4.0, AnimationValue::fromVec3(glm::vec3(1.88f, 1.80f, 5.35f)),
                             InterpolationMode::CatmullRom);
        AnimationTrack& targetTrack = seq.ensureTrack("camera.target",
                                                      InterpolationMode::Linear);
        targetTrack.displayName = "Camera Target";
        targetTrack.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0.0f, 1.50f, 0.0f)));
        targetTrack.addKeyframe(4.0, AnimationValue::fromVec3(glm::vec3(0.05f, 1.18f, 0.15f)));
        AnimationTrack& fovTrack = seq.ensureTrack("camera.fov",
                                                   InterpolationMode::Linear);
        fovTrack.displayName = "Camera FOV";
        fovTrack.addKeyframe(0.0, AnimationValue::fromFloat(43.0f));
        fovTrack.addKeyframe(4.0, AnimationValue::fromFloat(40.0f));
        project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string savedProjectPath;
        if (!saveAnimationAutoTestProject(project, "brick_wall_destruction.vkanim",
                                          &savedProjectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] wall_destruction save failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] saved project: "
                  << savedProjectPath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] wall_destruction startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (mode == "real_brick_wall" || mode == "real-brick-wall" ||
        mode == "real_brick_destruction" ||
        mode == "real-brick-wall-destruction") {
        AnimationProject& project = animationStudio_->project();
        project = AnimationProject{};
        project.name = "Real Brick Wall Destruction";
        project.description =
            "Deterministic 12 s individual-brick masonry destruction film "
            "(360 frames at 30 FPS, 1440 fixed 120 Hz steps). No Voronoi "
            "fracture or arbitrary fragment subdivision.";
        project.sceneRecipe.sceneType = "referenced";
        project.sceneRecipe.sceneName = "Real Brick Wall Destruction";
        project.setSceneReference(
            SettingsDocument::loadActive().documentPath(
                SettingsDocumentKind::Scene,
                "real-brick-wall-destruction.vkscene"),
            "Real Brick Wall Destruction");
        project.sceneRecipe.requiredFeatures = {
            "sdf", "raymarch", "dynamic-sdf", "masonry-destruction"};
        project.setFrameRate(30.0);
        project.durationSeconds = 12.0;
        project.ensureDefaultSequence();
        AnimationSequence& seq = project.sequences[0];
        seq.name = "Real Brick Wall Destruction";
        seq.durationSeconds = 12.0;
        seq.overlayLayers = OverlayLayer::brandingDefaults();
        seq.transition.type = SequenceTransition::Type::Cut;
        seq.realBrickDestruction.enabled = true;
        seq.realBrickDestruction.clamp();
        const uint32_t brickW = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_WIDTH", 1920)));
        const uint32_t brickH = static_cast<uint32_t>(
            std::max(16, envInt("VULKAN_ANIMATION_HEIGHT", 1080)));
        RenderSettings rs;
        rs.width = brickW;
        rs.height = brickH;
        rs.outputDirectory = outDir;
        rs.manifestPath = "manifest.json";
        rs.videoPath = "real_brick_wall_destruction_banner.mp4";
        rs.outputMode = OutputMode::Mp4;
        rs.streamingEncode = false;
        rs.keepImageSequence = false;
        rs.imageFormat = ImageFormat::Png;
        rs.videoCodec = VideoCodec::H264;
        rs.crf = 18;
        rs.audioEnabled = false;
        rs.frameRangeAll = true;
        rs.frameStart = -1;
        rs.frameEnd = -1;
        // Optional resume of an interrupted long render: completed PNG frames
        // recorded in manifest.json under the same settings are skipped.
        rs.resume = envInt("VULKAN_ANIMATION_RESUME", 0) != 0;
        rs.overwriteExisting = !rs.resume;
        rs.motionBlur = false;
        rs.temporalSamples = 1;
        rs.qualityPreset = RenderQualityPreset::Custom;
        rs.overrideRaycastPixelSize = -1;
        rs.overrideSdfMaxSteps = -1;
        rs.overrideSdfSmokeSamples = -1;
        rs.overrideShadowMaxSteps = -1;
        rs.overrideVegetationRenderScalePercent = -1;
        rs.overrideCloudRaymarchSteps = -1;
        rs.overrideCloudLightSteps = -1;
        rs.overrideReflections = -1;
        rs.overrideRefractions = -1;
        rs.overrideShadows = -1;
        rs.overrideClouds = -1;
        rs.overrideVegetation = -1;
        rs.overrideRayMarching = -1;
        applyPreviewOverride(rs);
        seq.renderSettings = rs;
        project.renderSettings = rs;
        seq.camera.lookAtTargetActive = true;
        AnimationTrack& posTrack = seq.ensureTrack("camera.position",
                                                   InterpolationMode::CatmullRom);
        posTrack.displayName = "Camera Position";
        posTrack.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(3.30f, 2.05f, 6.20f)),
                             InterpolationMode::CatmullRom);
        posTrack.addKeyframe(2.0, AnimationValue::fromVec3(glm::vec3(2.55f, 1.65f, 4.90f)),
                             InterpolationMode::CatmullRom);
        posTrack.addKeyframe(5.0, AnimationValue::fromVec3(glm::vec3(2.35f, 1.55f, 4.60f)),
                             InterpolationMode::CatmullRom);
        posTrack.addKeyframe(8.0, AnimationValue::fromVec3(glm::vec3(2.60f, 1.65f, 4.80f)),
                             InterpolationMode::CatmullRom);
        posTrack.addKeyframe(12.0, AnimationValue::fromVec3(glm::vec3(3.45f, 2.00f, 5.90f)),
                             InterpolationMode::CatmullRom);
        AnimationTrack& targetTrack = seq.ensureTrack("camera.target",
                                                      InterpolationMode::Linear);
        targetTrack.displayName = "Camera Target";
        targetTrack.addKeyframe(0.0, AnimationValue::fromVec3(glm::vec3(0.0f, 1.05f, 0.0f)));
        targetTrack.addKeyframe(2.0, AnimationValue::fromVec3(glm::vec3(0.0f, 0.80f, 0.0f)));
        targetTrack.addKeyframe(5.0, AnimationValue::fromVec3(glm::vec3(0.0f, 0.72f, -0.10f)));
        targetTrack.addKeyframe(8.0, AnimationValue::fromVec3(glm::vec3(0.0f, 0.62f, -0.25f)));
        targetTrack.addKeyframe(12.0, AnimationValue::fromVec3(glm::vec3(0.0f, 0.55f, -0.35f)));
        AnimationTrack& fovTrack = seq.ensureTrack("camera.fov",
                                                   InterpolationMode::Linear);
        fovTrack.displayName = "Camera FOV";
        fovTrack.addKeyframe(0.0, AnimationValue::fromFloat(40.0f));
        fovTrack.addKeyframe(2.0, AnimationValue::fromFloat(38.0f));
        fovTrack.addKeyframe(5.0, AnimationValue::fromFloat(38.0f));
        fovTrack.addKeyframe(8.0, AnimationValue::fromFloat(39.0f));
        fovTrack.addKeyframe(12.0, AnimationValue::fromFloat(40.0f));
        project.activeSequenceIndex = 0;
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        std::string saveErr;
        std::string savedProjectPath;
        if (!saveAnimationAutoTestProject(project, "real_brick_wall_destruction.vkanim",
                                          &savedProjectPath, &saveErr)) {
            std::cout << "[AnimationStudioTest] real_brick_wall save failed: "
                      << saveErr << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
            return;
        }
        std::cout << "[AnimationStudioTest] saved project: "
                  << savedProjectPath << std::endl;
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] real_brick_wall startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    if (mode == "crossfade") {
        AnimationProject& project = animationStudio_->project();
        project = AnimationProject{};
        project.name = "Animation Crossfade Autotest";
        project.sceneTitle = "Autotest Scene";
        project.scenePath = "autotest";
        project.setFrameRate(30.0);
        project.durationSeconds = 0.2;
        project.ensureDefaultSequence();
        AnimationSequence& outgoing = project.sequences[0];
        outgoing.name = "Outgoing";
        outgoing.durationSeconds = 0.2;
        RenderSettings rs;
        rs.width = width;
        rs.height = height;
        rs.qualityPreset = RenderQualityPreset::Standard;
        rs.outputDirectory = outDir;
        rs.manifestPath = "manifest.json";
        rs.videoPath = "autotest.mp4";
        rs.frameRangeAll = true;
        rs.frameStart = -1;
        rs.frameEnd = -1;
        rs.resume = true;
        rs.encoderQueueCapacity = std::max(1, envInt("VULKAN_ANIMATION_QUEUE", 2));
        rs.readbackRingSize = std::clamp(envInt("VULKAN_ANIMATION_RING", 2), 1, 3);
        rs.outputMode = OutputMode::ImageSequence;
        rs.imageFormat = ImageFormat::Png;
        rs.audioEnabled = false;
        outgoing.renderSettings = rs;
        outgoing.transition.type = SequenceTransition::Type::CrossFade;
        outgoing.transition.durationSeconds = 0.1;
        AnimationSequence& incoming = project.addSequence("Incoming");
        incoming.durationSeconds = 0.2;
        incoming.renderSettings = rs;
        incoming.transition.type = SequenceTransition::Type::Cut;
        project.renderSettings = rs;
        project.activeSequenceIndex = 0;
        const glm::vec3 basePos = camera.getPosition();
        const glm::vec3 target = basePos + camera.getForward() * 500.0f;
        auto setupSequence = [&](AnimationSequence& s, float fov) {
            s.camera.lookAtTargetActive = true;
            AnimationTrack& pos = s.ensureTrack("camera.position", InterpolationMode::Linear);
            pos.addKeyframe(0.0, AnimationValue::fromVec3(basePos));
            pos.addKeyframe(s.durationSeconds, AnimationValue::fromVec3(basePos));
            AnimationTrack& tgt = s.ensureTrack("camera.target", InterpolationMode::Linear);
            tgt.addKeyframe(0.0, AnimationValue::fromVec3(target));
            tgt.addKeyframe(s.durationSeconds, AnimationValue::fromVec3(target));
            AnimationTrack& f = s.ensureTrack("camera.fov", InterpolationMode::Linear);
            f.addKeyframe(0.0, AnimationValue::fromFloat(fov));
            f.addKeyframe(s.durationSeconds, AnimationValue::fromFloat(fov));
        };
        setupSequence(outgoing, 60.0f);
        setupSequence(incoming, 30.0f);
        animationStudio_->configureClockForActiveSequence();
        animationStudio_->clock().setFrame(0);
        std::string saveErr;
        project.saveToFile(outDir + "/animation_project.anim.json", &saveErr);
        animationAutoTestStarted_ = true;
        animationAutoTestPendingStart_ = false;
        if (!animationStudio_->startRender()) {
            std::cout << "[AnimationStudioTest] startRender failed: "
                      << animationStudio_->lastErrorMessage() << std::endl;
            animationAutoTestEnabled_ = false;
            requestClose();
        }
        return;
    }
    AnimationProject& project = animationStudio_->project();
    project = AnimationProject{};
    project.name = "Animation Autotest";
    project.sceneTitle = "Autotest Scene";
    project.scenePath = "autotest";
    project.setFrameRate(30.0);
    project.durationSeconds = static_cast<double>(frames + 2) / 30.0;
    project.ensureDefaultSequence();
    AnimationSequence& seq = project.sequences[0];
    seq.name = "Autotest";
    seq.durationSeconds = project.durationSeconds;
    RenderSettings& rs = seq.renderSettings;
    rs.width = width;
    rs.height = height;
    rs.qualityPreset = RenderQualityPreset::Standard;
    rs.outputDirectory = outDir;
    rs.manifestPath = "manifest.json";
    rs.videoPath = "autotest.mp4";
    rs.frameRangeAll = false;
    rs.frameStart = start;
    rs.frameEnd = start + frames - 1;
    rs.resume = true;
    rs.overwriteExisting = envInt("VULKAN_ANIMATION_OVERWRITE", 0) != 0;
    rs.encoderQueueCapacity = std::max(1, envInt("VULKAN_ANIMATION_QUEUE", 2));
    rs.readbackRingSize = std::clamp(envInt("VULKAN_ANIMATION_RING", 2), 1, 3);
    rs.motionBlur = mode == "motion";
    rs.temporalSamples = mode == "motion" ? std::max(2, envInt("VULKAN_ANIMATION_SAMPLES", 4)) : 1;
    if (mode == "mp4") {
        rs.outputMode = OutputMode::Mp4;
        rs.streamingEncode = false;
        rs.imageFormat = ImageFormat::Png;
        rs.videoCodec = VideoCodec::H264;
        rs.crf = 28;
    } else if (mode == "stream") {
        rs.outputMode = OutputMode::Mp4;
        rs.streamingEncode = true;
        rs.videoCodec = VideoCodec::H264;
        rs.crf = 28;
    } else if (mode == "exr") {
        rs.outputMode = OutputMode::ImageSequence;
        rs.imageFormat = ImageFormat::Exr;
    } else {
        rs.outputMode = OutputMode::ImageSequence;
        rs.imageFormat = ImageFormat::Png;
    }
    if (mode == "mp4" || mode == "stream") {
        rs.audioEnabled = false; // no audio clips in the default autotest scene
    }
    project.renderSettings = rs;

    const glm::vec3 basePos = camera.getPosition();
    const glm::vec3 fwd = camera.getForward();
    const glm::vec3 right = camera.getRight();
    const double dur = std::max(0.2, seq.durationSeconds);
    AnimationTrack& pos = seq.ensureTrack("camera.position", InterpolationMode::CatmullRom);
    pos.displayName = "Camera Position";
    pos.defaultInterpolation = InterpolationMode::CatmullRom;
    pos.addKeyframe(0.0, AnimationValue::fromVec3(basePos));
    pos.addKeyframe(0.5 * dur, AnimationValue::fromVec3(basePos + right * 40.0f + fwd * 20.0f),
                    InterpolationMode::CatmullRom);
    pos.addKeyframe(dur, AnimationValue::fromVec3(basePos + right * 80.0f + fwd * 40.0f),
                    InterpolationMode::CatmullRom);
    AnimationModifier sine;
    sine.type = AnimationModifierType::Sine;
    sine.amplitude = glm::vec4(0.0f, 3.0f, 0.0f, 0.0f);
    sine.frequency = 0.5f;
    pos.modifiers.push_back(sine);
    AnimationTrack& target = seq.ensureTrack("camera.target", InterpolationMode::Linear);
    target.displayName = "Camera Target";
    target.addKeyframe(0.0, AnimationValue::fromVec3(basePos + fwd * 500.0f));
    target.addKeyframe(dur, AnimationValue::fromVec3(basePos + right * 80.0f + fwd * 540.0f));
    seq.camera.lookAtTargetActive = true;
    AnimationTrack& fovTrack = seq.ensureTrack("camera.fov", InterpolationMode::Linear);
    fovTrack.displayName = "Camera FOV";
    fovTrack.addKeyframe(0.0, AnimationValue::fromFloat(60.0f));
    fovTrack.addKeyframe(dur, AnimationValue::fromFloat(48.0f));
    if (lighting::LightCollection* lights = activeLightCollection()) {
        const std::vector<lighting::Light*> all = lights->all();
        if (!all.empty() && all[0]) {
            const uint32_t id = all[0]->id();
            AnimationTrack& li = seq.ensureTrack("light." + std::to_string(id) + ".intensity",
                                                 InterpolationMode::Linear);
            li.displayName = "Light Intensity";
            li.addKeyframe(0.0, AnimationValue::fromFloat(1.0f));
            li.addKeyframe(dur, AnimationValue::fromFloat(1.6f));
        }
    }
    if (sceneRenderer) {
        AnimationTrack& density = seq.ensureTrack("environment.atmosphere.density",
                                                  InterpolationMode::Linear);
        density.displayName = "Atmosphere Density";
        density.addKeyframe(0.0, AnimationValue::fromFloat(sceneRenderer->getAtmosphereSettings().density));
        density.addKeyframe(dur, AnimationValue::fromFloat(sceneRenderer->getAtmosphereSettings().density * 1.5f));
        AnimationTrack& clouds = seq.ensureTrack("environment.clouds.coverage",
                                                 InterpolationMode::Linear);
        clouds.displayName = "Cloud Coverage";
        clouds.addKeyframe(0.0, AnimationValue::fromFloat(sceneRenderer->getCloudSettings().lowCoverage));
        clouds.addKeyframe(dur, AnimationValue::fromFloat(std::min(1.0f, sceneRenderer->getCloudSettings().lowCoverage + 0.15f)));
    }
    if (const char* audioPath = std::getenv("VULKAN_ANIMATION_AUDIO"); audioPath && *audioPath) {
        std::string audioError;
        if (!animationStudio_->importAudioFile(audioPath, &audioError)) {
            std::cout << "[AnimationStudioTest] audio import failed: " << audioError << std::endl;
        } else if (!project.audioTracks.empty() && !project.audioTracks[0].clips.empty()) {
            AudioClip& clip = project.audioTracks[0].clips.back();
            clip.startTime = 0.0;
            clip.trimStart = 0.0;
            clip.trimEnd = clip.duration;
            clip.volume = 0.8f;
            clip.fadeIn = 0.01f;
            clip.fadeOut = 0.01f;
            // The default autotest disabled audio for video-only checks.
            if (mode == "mp4" || mode == "stream") {
                rs.audioEnabled = true;
                project.renderSettings = rs;
                project.activeSequence().renderSettings = rs;
            }
        }
    }
    project.activeSequenceIndex = 0;
    animationStudio_->configureClockForActiveSequence();
    animationStudio_->clock().setFrame(start);
    std::string saveErr;
    animationStudio_->project().saveToFile(outDir + "/animation_project.anim.json", &saveErr);
    animationAutoTestStarted_ = true;
    animationAutoTestPendingStart_ = false;
    logResumeInfo();
    const std::string action = envStr("VULKAN_ANIMATION_ACTION", "start");
    bool startOk = false;
    std::string actionError;
    if (action == "restart") {
        startOk = animationStudio_->startRestartExport(&actionError);
    } else if (action == "resume") {
        startOk = animationStudio_->startResumeExport(&actionError);
    } else {
        startOk = animationStudio_->startRender();
        actionError = animationStudio_->lastErrorMessage();
    }
    if (!startOk) {
        std::cout << "[AnimationStudioTest] startRender failed: "
                  << (actionError.empty() ? animationStudio_->lastErrorMessage() : actionError)
                  << std::endl;
        animationAutoTestEnabled_ = false;
        requestClose();
    }
}

void MyApp::publishAnimationEditorRenderStatus() {
    if (!animationEditor_ || !animationStudio_) return;
    const AnimationStudioController::Diagnostics d = animationStudio_->diagnostics();
    AnimationEditorRenderStatus status;
    status.currentFrame = d.currentFrame;
    status.totalFrames = d.totalFrames;
    status.submittedFrames = d.submittedFrames;
    status.encodedFrames = d.encodedFrames;
    status.failedFrames = d.failedFrames;
    status.mp4Progress = d.mp4Progress;
    status.mp4Total = d.mp4Total;
    status.elapsedSeconds = d.elapsedSeconds;
    status.estimatedRemainingSeconds = d.estimatedRemainingSeconds;
    status.outputDirectory = d.outputDirectory;
    status.statusMessage = d.statusMessage;
    status.error = d.errorMessage;
    if (!d.videoPath.empty()) {
        std::error_code ec;
        const std::filesystem::path p = std::filesystem::absolute(d.videoPath, ec);
        status.videoPath = ec ? d.videoPath : p.lexically_normal().string();
    }
    if (d.state == AnimationStudioRenderState::Mp4Stage2) {
        status.state = "encoding";
        status.active = true;
    } else if (d.renderActive || d.offlineSessionActive) {
        status.state = "rendering";
        status.active = true;
    } else if (!d.errorMessage.empty()) {
        status.state = "failed";
        status.active = false;
    } else if (!status.videoPath.empty()) {
        std::error_code ec;
        const bool exists = std::filesystem::is_regular_file(status.videoPath, ec) &&
                            std::filesystem::file_size(status.videoPath, ec) > 0;
        status.state = exists ? "completed" : "idle";
        status.active = !exists && d.renderActive;
    } else {
        status.state = "idle";
        status.active = false;
    }
    animationEditor_->updateRenderStatus(status);
}

bool MyApp::renderOfflineFrame() {
    if (!animationStudio_) return false;
    if (animationEditor_ && animationEditor_->consumeCancelRequest()) {
        animationStudio_->cancelRender();
        publishAnimationEditorRenderStatus();
        return false;
    }
    if (animationAutoTestEnabled_ && animationAutoTestCancelAfter_ >= 0 &&
        !animationAutoTestCancelDone_) {
        const auto diag = animationStudio_->diagnostics();
        if (diag.renderActive &&
            (animationAutoTestCancelSequence_ < 0 ||
             diag.sequenceIndex == animationAutoTestCancelSequence_) &&
            static_cast<int>(diag.submittedFrames) >= animationAutoTestCancelAfter_) {
            animationAutoTestCancelDone_ = true;
            if (animationAutoTestSimulateEsc_) {
                std::cout << "[AnimationStudioTest] simulating ESC key after "
                          << diag.submittedFrames << " submitted frames\n";
                animationStudio_->simulateEscapeKeyForTest(true);
                return true;
            }
            std::cout << "[AnimationStudioTest] cancelling after "
                      << diag.submittedFrames << " submitted frames\n";
            animationStudio_->cancelRender();
            publishAnimationEditorRenderStatus();
            return true;
        }
    }
    if (animationAutoTestEnabled_ && animationAutoTestEncodeCancelAfter_ >= 0 &&
        !animationAutoTestEncodeCancelDone_) {
        const auto diag = animationStudio_->diagnostics();
        if (diag.mp4Encoding &&
            diag.mp4Progress >= animationAutoTestEncodeCancelAfter_) {
            animationAutoTestEncodeCancelDone_ = true;
            std::cout << "[AnimationStudioTest] cancelling MP4 encode after "
                      << diag.mp4Progress << " encoded frames\n";
            animationStudio_->cancelRender();
            publishAnimationEditorRenderStatus();
            return true;
        }
    }
    const bool active = animationStudio_->driveOfflineFrame();
    publishAnimationEditorRenderStatus();
    return active;
}

// ── Phase 5 renderer/world chunk residency coordination ────────────────────

uint64_t MyApp::currentSceneContentEpoch() const {
    if (world == nullptr) return 0u;
    const Scene& scene = world->activeScene();
    const auto* local = dynamic_cast<const LocalScene*>(&scene);
    return local != nullptr ? local->chunkContentEpoch() : 0u;
}

bool MyApp::isRaymarchResultCurrent(const RaymarchBuildResult& result,
                                    const Scene* sourceScene) const {
    if (world == nullptr || useRemote || sourceScene == nullptr ||
        sourceScene != &world->activeScene())
        return false;
    const auto* local = dynamic_cast<const LocalScene*>(sourceScene);
    if (local == nullptr) return false;
    if (result.generation != raymarchBuildGeneration_) return false;
    if (result.sceneIdentity != sourceScene) return false;
    if (result.sceneIdentity != raymarchBuildScene_) return false;
    if (result.contentEpoch != raymarchBuildContentEpoch_) return false;
    if (result.contentEpoch != local->chunkContentEpoch()) return false;
    return true;
}

void MyApp::invalidateForChunkResidencyEvent(const ChunkKey& key,
                                             bool clearCollector,
                                             bool skipEpochBump) {
    LocalScene* local = coordinatedResidencyScene_;
    if (local == nullptr && world != nullptr) {
        local = dynamic_cast<LocalScene*>(&world->activeScene());
    }
    if (!skipEpochBump && local != nullptr)
        local->bumpChunkContentEpoch();
    ChunkResidencyRecord rec;
    bool haveRecord = false;
    ChunkResidencyManager* manager = coordinatedResidencyManager_;
    if (manager == nullptr && local != nullptr)
        manager = local->chunkResidency();
    if (manager != nullptr) haveRecord = manager->record(key, rec);
    const Layer::Id layer = static_cast<Layer::Id>(key.layerId);
    if (local != nullptr) {
        local->invalidateChunkPointerCaches();
    }
    if (clearCollector) {
        std::shared_ptr<UniqueChangeCollector> collector;
        {
            std::lock_guard<std::mutex> lock(layersSyncMutex_);
            if (layer >= 0 && static_cast<size_t>(layer) < collectors.size())
                collector = collectors[static_cast<size_t>(layer)];
        }
        if (collector) {
            if (haveRecord) {
                (void)collector->discardCube(rec.cubeMin, rec.cubeLength);
            } else {
                collector->clear();
            }
        }
    }
    if (sceneRenderer != nullptr) {
        sceneRenderer->invalidateChunkPointerState(layer);
        if (sceneRenderer->debugCubeRenderer)
            sceneRenderer->debugCubeRenderer->clearCubes();
        if (sceneRenderer->boundingBoxRenderer)
            sceneRenderer->boundingBoxRenderer->clearCubes();
        if (sceneRenderer->debugSDFRenderer)
            sceneRenderer->debugSDFRenderer->clearCubes();
        if (sceneRenderer->sdfRenderer)
            sceneRenderer->sdfRenderer->clearLava();
    }
    surfaceWater_.notifyTerrainChanged();
    if (surfaceMappingManager_ && world != nullptr) {
        std::vector<std::shared_ptr<Octree>> solidTrees;
        Scene& active = world->activeScene();
        for (size_t i = 0; i < active.layerCount(); ++i) {
            Layer* l = active.layerAt(i);
            if (!l || !l->enabled() ||
                l->renderer() != LayerRendererType::Solid)
                continue;
            if (std::shared_ptr<Octree> tree = l->octreeRef())
                solidTrees.push_back(std::move(tree));
        }
        surfaceMappingManager_->invalidateSceneContent(solidTrees);
    }
    compressedPacked_ = false;
    if (local != nullptr) local->clearCompressedLayerDocuments();
    raymarchFullRebuild_ = true;
    raymarchDirtyRegion_ = RaymarchDirtyRegion{};
    raymarchDirty_ = true;
    raymarchDirtyTime_ = 1.0f;
    raymarchFirstBuildWait_ = 0.0f;
}

void MyApp::consumeChunkResidencyInvalidations() {
    std::vector<PendingChunkInvalidation> pending;
    {
        std::lock_guard<std::mutex> lock(residencyInvalidationMutex_);
        pending.swap(residencyPendingInvalidations_);
    }
    residencyInvalidationPending_.store(false, std::memory_order_release);
    for (const PendingChunkInvalidation& inv : pending) {
        invalidateForChunkResidencyEvent(inv.key, inv.clearCollector, true);
    }
}

bool MyApp::bindChunkResidency(LocalScene& scene) {
    if (useRemote || world == nullptr || &world->activeScene() != &scene ||
        sceneRenderer == nullptr || sceneRenderer->world() != world)
        return false;
    ChunkResidencyManager* manager = scene.chunkResidency();
    if (manager == nullptr) return false;
    if (chunkResidencyGate_ && coordinatedResidencyScene_ == &scene &&
        coordinatedResidencyManager_ == manager)
        return true;
    unbindChunkResidency();

    app::RendererChunkQuiescenceGate::Callbacks callbacks;
    callbacks.sceneServedByServer = [this, &scene]() {
        return sceneServer && sceneServer->running() &&
               sceneServer->serves(scene);
    };
    callbacks.isSupportedAndCoordinated =
        [this, &scene](const ChunkQuiescenceRequest& request,
                       std::string* reason) {
            if (useRemote || world == nullptr ||
                &world->activeScene() != &scene ||
                coordinatedResidencyScene_ != &scene ||
                coordinatedResidencyManager_ == nullptr ||
                sceneRenderer == nullptr || sceneRenderer->world() != world) {
                if (reason) *reason = "scene is not the coordinated active LocalScene";
                return false;
            }
            Layer* layer = scene.findLayer(
                static_cast<Layer::Id>(request.key.layerId));
            if (layer == nullptr || layer->isGlobal() ||
                layer->renderer() == LayerRendererType::Video ||
                !layer->hasOctree()) {
                if (reason) *reason = "layer is unsupported for exact chunk residency";
                return false;
            }
            return true;
        };
    callbacks.hasInFlightOlderEpochTableBuild = [this]() {
        // Any live table future can become stale on the next epoch bump; wait
        // for refreshRaymarchTable to consume/discard it before detaching.
        return raymarchBuildFuture_.valid();
    };
    callbacks.hasActiveLayerDispatch = [this]() {
        return layerDispatchInFlight_.load(std::memory_order_acquire) != 0u ||
               sceneDispatchRunning_.load(std::memory_order_acquire);
    };
    callbacks.hasWholeTreeOperation = [this, &scene]() {
        return scene.wholeTreeOperationActive() || blenderExport_.running() ||
               sceneContentLoading();
    };
    callbacks.hasUnsupportedDerivedConsumer =
        [this, manager](const ChunkQuiescenceRequest& request,
                        std::string* reason) {
            if (!droplets_.ready()) return false;
            ChunkResidencyRecord rec;
            if (!manager->record(request.key, rec)) return false;
            if (!droplets_.regionIntersectsCube(rec.cubeMin, rec.cubeLength))
                return false;
            if (reason)
                *reason = "active droplet collision region overlaps chunk and cannot be partially invalidated";
            return true;
        };
    callbacks.hasUnconsumedInvalidation = [this]() {
        return residencyInvalidationPending_.load(std::memory_order_acquire);
    };
    callbacks.preparePreDetachInvalidation =
        [this](const ChunkQuiescenceRequest& request, std::string* reason) {
            invalidateForChunkResidencyEvent(request.key, true);
            if (reason) reason->clear();
            return true;
        };
    callbacks.onPageOutCommitted =
        [this](const ChunkQuiescenceRequest& request) {
            invalidateForChunkResidencyEvent(request.key, true);
        };
    callbacks.onLifecycleEvent = [this](const ChunkLifecycleEvent& event) {
        switch (event.kind) {
            case ChunkLifecycleEvent::Kind::PageInRequested:
            case ChunkLifecycleEvent::Kind::PageInCompleted:
            case ChunkLifecycleEvent::Kind::PageOutAborted:
            case ChunkLifecycleEvent::Kind::Unregistered: {
                LocalScene* local = coordinatedResidencyScene_;
                if (local != nullptr) local->bumpChunkContentEpoch();
                PendingChunkInvalidation inv;
                inv.key = event.key;
                inv.clearCollector = true;
                ChunkResidencyRecord rec;
                if (coordinatedResidencyManager_ != nullptr &&
                    coordinatedResidencyManager_->record(event.key, rec)) {
                    inv.cubeMin = rec.cubeMin;
                    inv.cubeLength = rec.cubeLength;
                    inv.hasBounds = true;
                }
                {
                    std::lock_guard<std::mutex> lock(
                        residencyInvalidationMutex_);
                    residencyPendingInvalidations_.push_back(inv);
                }
                residencyInvalidationPending_.store(true,
                                                     std::memory_order_release);
                break;
            }
            default:
                break;
        }
    };

    auto gate = std::make_unique<app::RendererChunkQuiescenceGate>(
        std::move(callbacks));
    coordinatedResidencyScene_ = &scene;
    coordinatedResidencyManager_ = manager;
    chunkResidencyGate_ = std::move(gate);
    manager->setExternalConsumerGate(chunkResidencyGate_.get());
    manager->addListener(chunkResidencyGate_.get());
    {
        ProgressiveResidencyCoordinatorConfig coordinatorConfig;
        coordinatorConfig.pollManagerCompletions = false;
        progressiveResidencyCoordinator_ =
            std::make_unique<ProgressiveResidencyCoordinator>(
                *manager, ++progressiveResidencyBindingSerial_,
                [&scene]() { return scene.chunkContentEpoch(); },
                coordinatorConfig);
        (void)progressiveResidencyCoordinator_->bind();
    }
    if (!residencyGateBindingLogged_) {
        residencyGateBindingLogged_ = true;
        std::cout << "[residency] renderer/world gate bound to active LocalScene"
                  << std::endl;
    }
    return true;
}

void MyApp::unbindChunkResidency() {
    if (chunkResidencyGate_ == nullptr && coordinatedResidencyManager_ == nullptr)
        return;
    if (progressiveResidencyCoordinator_ != nullptr) {
        progressiveResidencyCoordinator_->unbind();
        progressiveResidencyCoordinator_.reset();
    }
    resetProgressiveGpuValidationDriver();
    ChunkResidencyManager* manager = coordinatedResidencyManager_;
    app::RendererChunkQuiescenceGate* gate = chunkResidencyGate_.get();
    if (manager != nullptr) {
        (void)manager->cancelAllPageOut(
            ChunkPageOutRefusalReason::PageOutCancelled,
            "residency gate unbinding");
        if (gate != nullptr) manager->removeListener(gate);
        manager->setExternalConsumerGate(nullptr);
    }
    coordinatedResidencyManager_ = nullptr;
    coordinatedResidencyScene_ = nullptr;
    chunkResidencyGate_.reset();
    residencyInvalidationPending_.store(false, std::memory_order_release);
    std::lock_guard<std::mutex> lock(residencyInvalidationMutex_);
    residencyPendingInvalidations_.clear();
    if (residencyGateBindingLogged_) {
        residencyGateBindingLogged_ = false;
        std::cout << "[residency] renderer/world gate unbound" << std::endl;
    }
}

void MyApp::pumpChunkResidency() {
    if (world == nullptr || useRemote) {
        if (chunkResidencyGate_ || coordinatedResidencyManager_)
            unbindChunkResidency();
        return;
    }
    LocalScene* local =
        dynamic_cast<LocalScene*>(&world->activeScene());
    if (local == nullptr || !local->chunkResidencyEnabled()) {
        if (chunkResidencyGate_ || coordinatedResidencyManager_)
            unbindChunkResidency();
        return;
    }
    if (chunkResidencyGate_ == nullptr ||
        coordinatedResidencyScene_ != local ||
        coordinatedResidencyManager_ != local->chunkResidency()) {
        if (chunkResidencyGate_ != nullptr) unbindChunkResidency();
        if (!bindChunkResidency(*local)) return;
    }
    consumeChunkResidencyInvalidations();
    if (chunkResidencyGate_ != nullptr) {
        std::string blockedReason;
        if (chunkResidencyGate_->residencyTransitionsBlocked(&blockedReason,
                                                             nullptr))
            return;
    }
    if (local->chunkResidency() != nullptr) {
        (void)local->pollChunkResidency();
    }
    if (progressiveResidencyCoordinator_ != nullptr) {
        (void)progressiveResidencyCoordinator_->pump();
    }
    consumeChunkResidencyInvalidations();
}

void MyApp::resetProgressiveGpuValidationDriver() {
    progressiveGpuLastValid_ = false;
    progressiveGpuTestBootstrapped_ = false;
    progressiveGpuLastVersion_ = ProgressiveVersion{};
    progressiveGpuLastSource_ = ProgressiveSourceIdentity{};
    progressiveGpuTestController_ = ProgressiveRepresentationController{};
    progressiveGpuTestSteps_.clear();
    progressiveGpuTestStages_.clear();
    progressiveGpuTestSource_ = ProgressiveSourceIdentity{};
    progressiveGpuTestNextStep_ = 0u;
    progressiveGpuTestPublishedStep_ = 0u;
    progressiveGpuTestTargetStep_ = 0u;
    progressiveGpuTestTargetName_.clear();
    progressiveGpuTestDriverReady_ = false;
    progressiveGpuTestInvalidated_ = false;
    progressiveGpuTestPublishChunk_ = 0u;
    progressiveGpuTestInvalidateCycles_ = 0u;
    progressiveGpuTestInvalidationsDone_ = 0u;
    progressiveGpuBenchWarmupSeen_ = 0u;
    progressiveGpuBenchFramesSeen_ = 0u;
    progressiveGpuBenchStageReady_ = false;
    progressiveGpuBenchCompleted_ = false;
    progressiveGpuBenchSumGpu_ = 0.0;
    progressiveGpuBenchSumTraversal_ = 0.0;
    progressiveGpuBenchSumSolidShade_ = 0.0;
    progressiveGpuBenchSumWaterShade_ = 0.0;
    progressiveGpuBenchSumPost_ = 0.0;
    progressiveGpuBenchSumSky_ = 0.0;
    progressiveGpuBenchSumSolid_ = 0.0;
    progressiveGpuBenchSumWater_ = 0.0;
    progressiveGpuBenchSumCpuUpdate_ = 0.0;
    progressiveGpuBenchSumCpuRecord_ = 0.0;
    progressiveGpuBenchGpuSamples_.clear();
    progressiveGpuBenchTraversalSamples_.clear();
    progressiveGpuBenchSolidShadeSamples_.clear();
    progressiveGpuBenchWaterShadeSamples_.clear();
}

bool MyApp::applyProgressiveGpuValidationSteps(std::size_t beginStep,
                                                std::size_t endStep) {
    if (endStep <= beginStep) return true;
    if (!world || endStep > progressiveGpuTestSteps_.size()) return false;
    Scene& scene = world->activeScene();
    const auto captureStart = std::chrono::steady_clock::now();
    std::vector<ProgressiveChildExpansion> expansions;
    expansions.reserve(endStep - beginStep);
    for (std::size_t stepIndex = beginStep; stepIndex < endStep;
         ++stepIndex) {
        const ProgressiveGpuTestStep& step =
            progressiveGpuTestSteps_[stepIndex];
        Layer* layer = nullptr;
        for (size_t i = 0; i < scene.layerCount(); ++i) {
            Layer* candidate = scene.layerAt(i);
            if (candidate && candidate->id() == step.layerId) {
                layer = candidate;
                break;
            }
        }
        if (!layer || !layer->hasOctree()) return false;
        std::shared_ptr<Octree> tree = layer->octreeRef();
        if (!tree || !tree->root || !tree->allocator) return false;
        const std::uint32_t layerId =
            static_cast<std::uint32_t>(step.layerId);
        WorkIdentity parent(MortonCode::root(), layerId, 1u);
        for (std::uint8_t slot : step.path) {
            MortonCode childCode;
            if (!parent.mortonCode().tryChild(slot, childCode)) return false;
            const std::uint64_t workId =
                parent.workId() * 9u +
                static_cast<std::uint64_t>(slot + 1u);
            parent = WorkIdentity(childCode, layerId, workId);
        }
        std::array<WorkIdentity, 8> childIds{};
        for (int slot = 0; slot < 8; ++slot) {
            MortonCode childCode;
            if (!parent.mortonCode().tryChild(
                    static_cast<std::uint8_t>(slot), childCode)) {
                childIds[static_cast<std::size_t>(slot)] = WorkIdentity{};
                continue;
            }
            const std::uint64_t workId =
                parent.workId() * 9u +
                static_cast<std::uint64_t>(slot + 1u);
            childIds[static_cast<std::size_t>(slot)] =
                WorkIdentity(childCode, layerId, workId);
        }
        ProgressiveChildGroup group;
        std::vector<ProgressiveNode> children;
        ProgressiveSourceIdentity captureSource =
            progressiveGpuTestSource_;
        // Task D validates each capture against the tree's actual generation;
        // combined multi-layer node sets carry an aggregate source token.
        captureSource.treeGeneration = step.treeGeneration;
        const ProgressiveStatus captureStatus =
            ProgressiveOctreeCapture::captureDirectChildrenAtPath(
                *tree, step.path, parent, childIds, captureSource, group,
                children);
        if (captureStatus != ProgressiveStatus::Ok) {
            std::cerr << "[Task G] progressive validation capture failed "
                         "layer="
                      << layerId << " pathLen=" << step.path.size()
                      << " status=" << progressiveStatusName(captureStatus)
                      << std::endl;
            return false;
        }
        expansions.push_back(ProgressiveChildExpansion{
            std::move(group), std::move(children)});
    }
    const auto captureEnd = std::chrono::steady_clock::now();
    const ProgressiveStatus status =
        progressiveGpuTestController_.applyRefinementBatch(
            expansions, progressiveGpuTestSource_);
    const auto applyEnd = std::chrono::steady_clock::now();
    const double captureMs = std::chrono::duration<double, std::milli>(
        captureEnd - captureStart).count();
    const double applyMs =
        std::chrono::duration<double, std::milli>(applyEnd - captureEnd)
            .count();
    std::cout << "[Task G] refinementBatch steps="
              << (endStep - beginStep) << " captureMs=" << captureMs
              << " applyMs=" << applyMs << " nodes="
              << progressiveGpuTestController_.current().nodeCount()
              << std::endl;
    if (status != ProgressiveStatus::Ok) {
        std::cerr << "[Task G] progressive validation batch rejected status="
                  << progressiveStatusName(status) << " steps="
                  << (endStep - beginStep) << " diagnostic="
                  << progressiveStatusName(
                         progressiveGpuTestController_.lastDiagnostic().status)
                  << std::endl;
        return false;
    }
    return true;
}

bool MyApp::initializeProgressiveGpuValidationDriver() {
    if (progressiveGpuTestDriverReady_) return true;
    if (!world || useRemote || !sceneContentReady() || sceneContentLoading() ||
        raymarchTable_.version == 0 || raymarchBuildFuture_.valid())
        return false;
    if (progressiveGpuTestBootstrapped_) return false;
    progressiveGpuTestBootstrapped_ = true;
    Scene& scene = world->activeScene();
    struct EligibleLayer {
        Layer* layer = nullptr;
        std::shared_ptr<Octree> tree;
    };
    std::vector<EligibleLayer> eligible;
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        Layer* layer = scene.layerAt(i);
        if (!layer || !layer->hasOctree() ||
            (layer->renderer() != LayerRendererType::Solid &&
             layer->renderer() != LayerRendererType::Water))
            continue;
        std::shared_ptr<Octree> tree = layer->octreeRef();
        if (!tree || !tree->root || !tree->allocator) continue;
        eligible.push_back({layer, std::move(tree)});
        if (eligible.size() >= 8u) break;
    }
    if (eligible.empty()) {
        std::cerr << "[Task G] no eligible progressive layer in active scene"
                  << std::endl;
        return false;
    }
    // Layers are independent Octrees with independent structure generations.
    // Task D capture validates each tree against its actual generation; the
    // combined immutable NodeSet uses a deterministic aggregate token when the
    // generations differ (matching Task E's mixed-component identity policy).
    auto combinedTreeGeneration =
        [](const std::vector<std::pair<std::int32_t, std::uint64_t>>& layers,
           std::uint64_t contentEpoch, std::uint64_t sourceRevision,
           std::uint64_t snapshot) -> std::uint64_t {
        if (layers.empty()) return 1u;
        bool mixed = false;
        for (const auto& [id, gen] : layers) {
            (void)id;
            if (gen != layers.front().second) mixed = true;
        }
        if (!mixed) return layers.front().second;
        std::uint64_t hash = 1469598103934665603ull;
        auto mix = [&hash](std::uint64_t value) {
            hash ^= value;
            hash *= 1099511628211ull;
        };
        mix(0x5441534b4731ull);
        mix(contentEpoch);
        mix(sourceRevision);
        mix(snapshot);
        for (const auto& [id, gen] : layers) {
            mix(static_cast<std::uint64_t>(static_cast<std::uint32_t>(id)));
            mix(gen);
        }
        return hash == 0u ? 1u : hash;
    };
    std::vector<std::pair<std::int32_t, std::uint64_t>> layerGenerations;
    layerGenerations.reserve(eligible.size());
    for (const EligibleLayer& entry : eligible) {
        layerGenerations.emplace_back(
            static_cast<std::int32_t>(entry.layer->id()),
            entry.tree->structureGeneration());
    }
    ProgressiveSourceIdentity source;
    source.contentEpoch = currentSceneContentEpoch();
    source.sourceRevision = raymarchTable_.version;
    source.sourceSnapshotId = 1u;
    source.treeGeneration = combinedTreeGeneration(
        layerGenerations, source.contentEpoch, source.sourceRevision,
        source.sourceSnapshotId);
    std::vector<EligibleLayer>& layers = eligible;

    std::vector<ProgressiveLayerRoot> roots;
    std::vector<ProgressiveNode> nodes;
    for (const EligibleLayer& entry : layers) {
        const std::uint32_t layerId =
            static_cast<std::uint32_t>(entry.layer->id());
        const std::uint32_t rendererKind =
            entry.layer->renderer() == LayerRendererType::Water ? 1u : 0u;
        const WorkIdentity rootIdentity(MortonCode::root(), layerId, 1u);
        ProgressiveSourceIdentity layerSource = source;
        layerSource.treeGeneration = entry.tree->structureGeneration();
        ProgressiveNodeSet captured;
        if (ProgressiveOctreeCapture::captureInitialNodeSet(
                *entry.tree, static_cast<std::int32_t>(layerId), rendererKind,
                rootIdentity, layerSource, captured) != ProgressiveStatus::Ok) {
            std::cerr << "[Task G] initial progressive layer capture failed id="
                      << layerId << std::endl;
            continue;
        }
        if (captured.rootCount() != 1u || captured.nodeCount() != 1u) continue;
        roots.push_back(captured.roots().front());
        nodes.push_back(captured.nodes().front());
    }
    if (roots.empty()) return false;
    ProgressiveNodeSet initial;
    if (ProgressiveNodeSet::create(source, roots, nodes, {}, initial) !=
        ProgressiveStatus::Ok) {
        std::cerr << "[Task G] initial progressive NodeSet invalid" << std::endl;
        return false;
    }

    // Precompute deterministic Task D direct-child expansions from the
    // actual scene trees. Layer roots are expanded first (multiple-root first
    // stage), followed by per-layer breadth-first descendants.
    std::size_t maxSteps = 2048u;
    if (const char* env = std::getenv("VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_MAX_STEPS")) {
        const long value = std::atol(env);
        if (value > 0) maxSteps = static_cast<std::size_t>(value);
    }
    progressiveGpuTestPublishChunk_ = 0u;
    if (const char* env = std::getenv(
            "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_PUBLISH_CHUNK")) {
        const long value = std::atol(env);
        if (value > 0)
            progressiveGpuTestPublishChunk_ =
                static_cast<std::size_t>(value);
    }
    progressiveGpuTestInvalidateCycles_ = 0u;
    progressiveGpuTestInvalidationsDone_ = 0u;
    if (std::getenv("VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_INVALIDATE") !=
        nullptr) {
        progressiveGpuTestInvalidateCycles_ = 1u;
        if (const char* env = std::getenv(
                "VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_INVALIDATE_CYCLES")) {
            const long value = std::atol(env);
            if (value > 0)
                progressiveGpuTestInvalidateCycles_ =
                    static_cast<std::size_t>(value);
        }
    }
    std::vector<ProgressiveGpuTestStep> rootSteps;
    std::vector<ProgressiveGpuTestStep> descendantSteps;
    std::size_t totalCollected = 0u;
    for (const EligibleLayer& entry : layers) {
        std::vector<ProgressiveGpuTestStep> perLayer;
        {
            std::shared_lock<std::shared_mutex> lock(entry.tree->treeMutex);
            struct QueuedNode {
                const OctreeNode* node = nullptr;
                std::vector<std::uint8_t> path;
            };
            std::deque<QueuedNode> queue;
            queue.push_back({entry.tree->root, {}});
            while (!queue.empty() &&
                   totalCollected + perLayer.size() < maxSteps) {
                QueuedNode current = std::move(queue.front());
                queue.pop_front();
                if (!current.node || current.node->isLeaf()) continue;
                if (current.node->getType() != SpaceType::Surface) continue;
                perLayer.push_back(ProgressiveGpuTestStep{
                    static_cast<std::int32_t>(entry.layer->id()),
                    current.path, entry.tree->structureGeneration()});
                OctreeNode* children[8] = {};
                current.node->getChildren(*entry.tree->allocator, children);
                for (int slot = 0; slot < 8; ++slot) {
                    if (!children[slot] ||
                        children[slot]->getType() != SpaceType::Surface)
                        continue;
                    std::vector<std::uint8_t> childPath = current.path;
                    childPath.push_back(static_cast<std::uint8_t>(slot));
                    queue.push_back({children[slot], std::move(childPath)});
                }
            }
        }
        if (!perLayer.empty()) {
            rootSteps.push_back(perLayer.front());
            for (std::size_t i = 1u; i < perLayer.size(); ++i)
                descendantSteps.push_back(std::move(perLayer[i]));
            totalCollected += perLayer.size();
        }
    }
    progressiveGpuTestSteps_.clear();
    for (auto& step : rootSteps) progressiveGpuTestSteps_.push_back(std::move(step));
    for (auto& step : descendantSteps)
        progressiveGpuTestSteps_.push_back(std::move(step));

    const std::size_t totalSteps = progressiveGpuTestSteps_.size();
    const std::size_t rootCount = rootSteps.size();
    const std::size_t firstCount = totalSteps == 0u ? 0u : std::min(totalSteps, std::max<std::size_t>(1u, rootCount));
    const std::size_t remaining = totalSteps > firstCount ? totalSteps - firstCount : 0u;
    const std::size_t intermediateCount =
        std::min(totalSteps, firstCount + (remaining > 0u ? std::max<std::size_t>(1u, remaining / 3u) : 0u));
    const std::size_t furtherCount =
        std::min(totalSteps, firstCount + (remaining > 0u ? std::max<std::size_t>(1u, (remaining * 2u) / 3u) : 0u));
    progressiveGpuTestStages_ = {
        {0u, "initial"},
        {firstCount, "first"},
        {intermediateCount, "intermediate"},
        {furtherCount, "further"},
        {totalSteps, "converged"}};
    const char* stageEnv =
        std::getenv("VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_STAGE");
    progressiveGpuTestTargetName_ =
        (stageEnv && *stageEnv) ? std::string(stageEnv) : std::string("converged");
    progressiveGpuTestTargetStep_ = totalSteps;
    bool foundTarget = false;
    for (const ProgressiveGpuTestStageLog& stage : progressiveGpuTestStages_) {
        if (stage.name == progressiveGpuTestTargetName_) {
            progressiveGpuTestTargetStep_ = stage.count;
            foundTarget = true;
            break;
        }
    }
    if (!foundTarget) {
        progressiveGpuTestTargetName_ = "converged";
        progressiveGpuTestTargetStep_ = totalSteps;
    }
    progressiveGpuTestController_ =
        ProgressiveRepresentationController(initial, source);
    progressiveGpuTestSource_ = source;
    progressiveGpuTestNextStep_ = 0u;
    progressiveGpuTestPublishedStep_ = 0u;
    progressiveGpuTestDriverReady_ = true;
    std::cout << "[Task G] validation driver initialized layers=" << roots.size()
              << " steps=" << totalSteps << " first=" << firstCount
              << " intermediate=" << intermediateCount
              << " further=" << furtherCount << " target="
              << progressiveGpuTestTargetName_ << " ("
              << progressiveGpuTestTargetStep_ << ")" << std::endl;
    return true;
}

bool MyApp::pumpProgressiveGpuValidationDriver(uint32_t frameIndex) {
    if (!sceneRenderer || !sceneRenderer->octreeRaymarchRenderer) return false;
    OctreeRaymarchRenderer& renderer = *sceneRenderer->octreeRaymarchRenderer;
    const char* testEnv = std::getenv("VULKAN_PROGRESSIVE_GPU_STREAMING_TEST");
    if (testEnv == nullptr || std::strcmp(testEnv, "1") != 0) return false;

    auto logStage = [&](const std::string& name, std::size_t step) {
        const ProgressiveGpuStreamingCoordinator* coordinator =
            renderer.progressiveGpuCoordinator();
        const ProgressiveGpuRepresentationMetadata meta =
            coordinator ? coordinator->publishedMetadata()
                        : ProgressiveGpuRepresentationMetadata{};
        std::cout << "[Task G] stage=" << name << " step=" << step
                  << " total=" << progressiveGpuTestSteps_.size()
                  << " nodes=" << meta.nodeCount
                  << " roots=" << meta.rootCount
                  << " version=" << meta.version.primary << ":"
                  << meta.version.secondary
                  << " publicationSeq=" << meta.publicationSequence
                  << " sourceEpoch=" << meta.sourceIdentity.contentEpoch
                  << " sourceSnapshot=" << meta.sourceIdentity.sourceSnapshotId
                  << " retired="
                  << (coordinator ? coordinator->retiredRepresentationCount()
                                  : 0u)
                  << std::endl;
    };

    if (!progressiveGpuTestDriverReady_) {
        if (!initializeProgressiveGpuValidationDriver()) return false;
        if (!renderer.uploadProgressive(frameIndex,
                                        progressiveGpuTestController_.current(),
                                        progressiveGpuTestSource_, true)) {
            std::cerr << "[Task G] initial progressive GPU publication failed"
                      << std::endl;
            return false;
        }
        progressiveGpuTestPublishedStep_ = 0u;
        progressiveGpuTestNextStep_ = 0u;
        progressiveGpuLastValid_ = true;
        progressiveGpuLastVersion_ = progressiveGpuTestController_.current().version();
        progressiveGpuLastSource_ = progressiveGpuTestSource_;
        progressiveGpuBenchStageReady_ =
            progressiveGpuTestPublishedStep_ >= progressiveGpuTestTargetStep_ &&
            progressiveGpuTestInvalidationsDone_ >=
                progressiveGpuTestInvalidateCycles_;
        logStage("initial", 0u);
        return true;
    }
    if (!renderer.hasPublishedProgressiveGpuRepresentation()) {
        if (!renderer.uploadProgressive(frameIndex,
                                        progressiveGpuTestController_.current(),
                                        progressiveGpuTestSource_, true))
            return false;
        progressiveGpuBenchStageReady_ =
            progressiveGpuTestPublishedStep_ >= progressiveGpuTestTargetStep_;
        logStage("initial", progressiveGpuTestPublishedStep_);
        return true;
    }

    const bool cyclesRemain =
        progressiveGpuTestInvalidationsDone_ <
        progressiveGpuTestInvalidateCycles_;
    const bool invalidateNow =
        cyclesRemain &&
        ((progressiveGpuTestPublishedStep_ == 0u &&
          progressiveGpuTestInvalidationsDone_ == 0u) ||
         (progressiveGpuTestTargetStep_ == 0u &&
          progressiveGpuTestPublishedStep_ == 0u) ||
         (progressiveGpuTestTargetStep_ > 0u &&
          progressiveGpuTestPublishedStep_ >=
              progressiveGpuTestTargetStep_));
    if (invalidateNow) {
        progressiveGpuTestInvalidated_ = true;
        ++progressiveGpuTestInvalidationsDone_;
        std::cout << "[Task G] invalidation cycle="
                  << progressiveGpuTestInvalidationsDone_ << "/"
                  << progressiveGpuTestInvalidateCycles_ << std::endl;
        ProgressiveSourceIdentity fresh = progressiveGpuTestSource_;
        fresh.contentEpoch = progressiveGpuTestSource_.contentEpoch + 1u;
        fresh.sourceSnapshotId =
            progressiveGpuTestSource_.sourceSnapshotId + 1u;
        renderer.invalidateProgressiveGpuSource(fresh.contentEpoch);
        Scene& scene = world->activeScene();
        std::vector<ProgressiveLayerRoot> roots;
        std::vector<ProgressiveNode> nodes;
        std::vector<std::pair<std::int32_t, std::uint64_t>> freshGenerations;
        for (const ProgressiveLayerRoot& oldRoot :
             progressiveGpuTestController_.current().roots()) {
            Layer* layer = nullptr;
            for (size_t i = 0; i < scene.layerCount(); ++i) {
                Layer* candidate = scene.layerAt(i);
                if (candidate && candidate->id() == oldRoot.layerId) {
                    layer = candidate;
                    break;
                }
            }
            if (!layer || !layer->hasOctree()) continue;
            std::shared_ptr<Octree> tree = layer->octreeRef();
            if (!tree) continue;
            const WorkIdentity rootIdentity(
                MortonCode::root(), static_cast<std::uint32_t>(layer->id()),
                1u);
            ProgressiveSourceIdentity layerSource = fresh;
            layerSource.treeGeneration = tree->structureGeneration();
            ProgressiveNodeSet captured;
            if (ProgressiveOctreeCapture::captureInitialNodeSet(
                    *tree, oldRoot.layerId, oldRoot.rendererKind, rootIdentity,
                    layerSource, captured) != ProgressiveStatus::Ok)
                continue;
            freshGenerations.emplace_back(oldRoot.layerId,
                                          tree->structureGeneration());
            roots.push_back(captured.roots().front());
            nodes.push_back(captured.nodes().front());
        }
        if (!freshGenerations.empty()) {
            bool mixed = false;
            for (const auto& [id, gen] : freshGenerations) {
                (void)id;
                if (gen != freshGenerations.front().second) mixed = true;
            }
            if (!mixed) {
                fresh.treeGeneration = freshGenerations.front().second;
            } else {
                std::uint64_t hash = 1469598103934665603ull;
                auto mix = [&hash](std::uint64_t value) {
                    hash ^= value;
                    hash *= 1099511628211ull;
                };
                mix(0x5441534b4731ull);
                mix(fresh.contentEpoch);
                mix(fresh.sourceRevision);
                mix(fresh.sourceSnapshotId);
                for (const auto& [id, gen] : freshGenerations) {
                    mix(static_cast<std::uint64_t>(
                        static_cast<std::uint32_t>(id)));
                    mix(gen);
                }
                fresh.treeGeneration = hash == 0u ? 1u : hash;
            }
        }
        ProgressiveNodeSet freshInitial;
        if (!roots.empty() &&
            ProgressiveNodeSet::create(fresh, roots, nodes, {}, freshInitial) ==
                ProgressiveStatus::Ok) {
            progressiveGpuTestController_ =
                ProgressiveRepresentationController(freshInitial, fresh);
            progressiveGpuTestSource_ = fresh;
            progressiveGpuTestNextStep_ = 0u;
            progressiveGpuTestPublishedStep_ = 0u;
            if (!renderer.uploadProgressive(
                    frameIndex, progressiveGpuTestController_.current(), fresh,
                    true))
                return false;
            progressiveGpuBenchStageReady_ =
                progressiveGpuTestPublishedStep_ >=
                    progressiveGpuTestTargetStep_ &&
                progressiveGpuTestInvalidationsDone_ >=
                    progressiveGpuTestInvalidateCycles_;
            logStage("fresh", 0u);
            return true;
        }
    }

    if (progressiveGpuTestPublishedStep_ < progressiveGpuTestTargetStep_) {
        std::size_t nextBoundary = progressiveGpuTestTargetStep_;
        if (progressiveGpuTestPublishChunk_ > 0u) {
            nextBoundary = std::min(
                progressiveGpuTestTargetStep_,
                progressiveGpuTestPublishedStep_ +
                    progressiveGpuTestPublishChunk_);
        } else {
            std::vector<std::size_t> uniqueCounts;
            for (const ProgressiveGpuTestStageLog& stage :
                 progressiveGpuTestStages_)
                uniqueCounts.push_back(stage.count);
            std::sort(uniqueCounts.begin(), uniqueCounts.end());
            uniqueCounts.erase(
                std::unique(uniqueCounts.begin(), uniqueCounts.end()),
                uniqueCounts.end());
            for (std::size_t count : uniqueCounts) {
                if (count > progressiveGpuTestPublishedStep_ &&
                    count <= progressiveGpuTestTargetStep_) {
                    nextBoundary = count;
                    break;
                }
            }
        }
        if (!applyProgressiveGpuValidationSteps(
                progressiveGpuTestNextStep_, nextBoundary))
            return false;
        progressiveGpuTestNextStep_ = nextBoundary;
        if (!renderer.uploadProgressive(
                frameIndex, progressiveGpuTestController_.current(),
                progressiveGpuTestSource_, false))
            return false;
        progressiveGpuTestPublishedStep_ = progressiveGpuTestNextStep_;
        progressiveGpuLastValid_ = true;
        progressiveGpuLastVersion_ =
            progressiveGpuTestController_.current().version();
        progressiveGpuLastSource_ = progressiveGpuTestSource_;
        for (const ProgressiveGpuTestStageLog& stage :
             progressiveGpuTestStages_) {
            if (stage.count == progressiveGpuTestPublishedStep_)
                logStage(stage.name, stage.count);
        }
        progressiveGpuBenchStageReady_ =
            progressiveGpuTestPublishedStep_ >=
                progressiveGpuTestTargetStep_ &&
            progressiveGpuTestInvalidationsDone_ >=
                progressiveGpuTestInvalidateCycles_;
        return true;
    }

    const bool rebound = renderer.pumpProgressiveGpuStreaming(frameIndex);
    progressiveGpuBenchStageReady_ =
        progressiveGpuTestPublishedStep_ >= progressiveGpuTestTargetStep_ &&
        progressiveGpuTestInvalidationsDone_ >=
            progressiveGpuTestInvalidateCycles_;
    if (rebound) return true;
    return renderer.hasPublishedProgressiveGpuRepresentation();
}

bool MyApp::pumpProgressiveGpuStreaming(uint32_t frameIndex) {
    if (!sceneRenderer || !sceneRenderer->octreeRaymarchRenderer) return false;
    OctreeRaymarchRenderer& renderer =
        *sceneRenderer->octreeRaymarchRenderer;
    if (!renderer.progressiveGpuStreamingEnabled()) return false;

    const char* testEnv = std::getenv("VULKAN_PROGRESSIVE_GPU_STREAMING_TEST");
    const bool validationDriver =
        testEnv != nullptr && std::strcmp(testEnv, "1") == 0;
    if (validationDriver && !progressiveResidencyCoordinator_)
        return pumpProgressiveGpuValidationDriver(frameIndex);

    if (renderer.hasPublishedProgressiveGpuRepresentation()) {
        const bool rebound = renderer.pumpProgressiveGpuStreaming(frameIndex);
        if (rebound) return true;
        return renderer.hasPublishedProgressiveGpuRepresentation();
    }

    if (!progressiveResidencyCoordinator_) return false;
    ProgressiveRepresentationController& controller =
        progressiveResidencyCoordinator_->progressiveController();
    if (!controller.hasValidRepresentation()) return false;
    const ProgressiveNodeSet& nodeSet = controller.current();
    if (!nodeSet.initialized()) return false;
    const ProgressiveSourceIdentity& source = controller.sourceIdentity();
    if (source != progressiveResidencyCoordinator_->activeSourceIdentity())
        return false;
    if (progressiveGpuLastValid_ &&
        progressiveGpuLastVersion_ == nodeSet.version() &&
        progressiveGpuLastSource_ == source)
        return false;
    const bool freshBase =
        !progressiveGpuLastValid_ || progressiveGpuLastSource_ != source;
    if (!renderer.uploadProgressive(frameIndex, nodeSet, source, freshBase))
        return false;
    progressiveGpuLastValid_ = true;
    progressiveGpuLastVersion_ = nodeSet.version();
    progressiveGpuLastSource_ = source;
    return true;
}

bool MyApp::startRuntimeResidencyCapture(const std::string& name) {
    if (runtimeResidencyCaptureFuture_.valid()) return false;
    runtimeResidencyCaptureOk_ = false;
    const std::string path = runtimeResidencyDir_ + "/" + name + ".png";
    runtimeResidencyCaptureFuture_ = std::async(
        std::launch::async, [this, path]() {
            VulkanApp::FrameCaptureParams params;
            params.format = "png";
            params.includeUi = false;
            std::vector<std::uint8_t> bytes;
            std::string contentType;
            std::string error;
            std::uint32_t width = 0u, height = 0u;
            bool ok = captureFrameImage(params, bytes, contentType, width,
                                        height, error, 60000);
            if (ok) {
                std::ofstream out(path, std::ios::binary | std::ios::trunc);
                if (out) {
                    out.write(reinterpret_cast<const char*>(bytes.data()),
                              static_cast<std::streamsize>(bytes.size()));
                    ok = out.good();
                } else {
                    ok = false;
                    error = "cannot open capture output";
                }
            }
            runtimeResidencyCaptureOk_ = ok;
            if (ok) {
                std::cout << "[residency-runtime] capture " << path
                          << " (" << width << "x" << height << ", "
                          << bytes.size() << " bytes)" << std::endl;
            } else {
                std::cerr << "[residency-runtime] capture failed: " << error
                          << std::endl;
            }
        });
    return true;
}

void MyApp::pumpChunkResidencyRuntimeValidation() {
    const char* env = std::getenv("VULKAN_RESIDENCY_TEST");
    if (env == nullptr || *env == '\0' || std::strcmp(env, "0") == 0)
        return;
    if (!runtimeResidencyProbeEnabled_) {
        runtimeResidencyProbeEnabled_ = true;
        const char* dir = std::getenv("VULKAN_RESIDENCY_TEST_DIR");
        runtimeResidencyDir_ =
            (dir && *dir) ? dir : "logs/renderer-world-chunk-residency/runtime";
        std::filesystem::create_directories(runtimeResidencyDir_);
    }
    LocalScene* local =
        world ? dynamic_cast<LocalScene*>(&world->activeScene()) : nullptr;
    if (local == nullptr) return;
    ChunkResidencyManager* manager = local->chunkResidency();
    auto logRecord = [&](const ChunkKey& key, ChunkResidencyRecord& out) {
        return manager != nullptr && manager->record(key, out);
    };
    if (runtimeResidencyPhase_ == 0) {
        if (sceneContentLoading() || !sceneContentReady() ||
            raymarchTable_.version == 0 || raymarchBuildFuture_.valid())
            return;
        Layer* layer = local->findLayer(LAYER_OPAQUE);
        std::shared_ptr<Octree> tree = layer ? layer->octreeRef() : nullptr;
        if (!layer || !tree || !tree->root || !tree->allocator ||
            tree->chunkSize <= 0.0f) {
            std::cerr << "[residency-runtime] no opaque octree/chunk size"
                      << std::endl;
            runtimeResidencyPhase_ = 99;
            return;
        }
        const glm::vec3 rootMin = tree->getMin();
        const float rootLength = tree->getLengthX();
        const float cell = tree->chunkSize;
        const float eps = 1e-4f * std::max(1.0f, cell);
        std::vector<ChunkKey> keys;
        {
            std::shared_lock<std::shared_mutex> treeLock(tree->treeMutex);
            std::function<void(OctreeNode*, const BoundingCube&, int)> walk =
                [&](OctreeNode* node, const BoundingCube& cube, int depth) {
                    if (node == nullptr || keys.size() >= 4u || depth > 32)
                        return;
                    const float edge = cube.getLengthX();
                    if (std::fabs(edge - cell) <= eps) {
                        if (edge < rootLength - eps &&
                            node->getType() == SpaceType::Surface) {
                            ChunkKey key;
                            key.worldIdHash =
                                ChunkStoreManifest::hashWorldId(
                                    "phase5-runtime-validation");
                            key.layerId =
                                static_cast<std::uint32_t>(layer->id());
                            key.gridX = static_cast<std::int32_t>(
                                std::llround((cube.getMin().x - rootMin.x) /
                                             cell));
                            key.gridY = static_cast<std::int32_t>(
                                std::llround((cube.getMin().y - rootMin.y) /
                                             cell));
                            key.gridZ = static_cast<std::int32_t>(
                                std::llround((cube.getMin().z - rootMin.z) /
                                             cell));
                            key.chunkLevel = 0u;
                            if (std::find(keys.begin(), keys.end(), key) ==
                                keys.end())
                                keys.push_back(key);
                        }
                        return;
                    }
                    if (node->isLeaf()) return;
                    OctreeNode* children[8] = {};
                    node->getChildren(*tree->allocator, children);
                    for (int i = 0; i < 8 && keys.size() < 4u; ++i)
                        if (children[i] != nullptr)
                            walk(children[i], cube.getChild(i), depth + 1);
                };
            walk(tree->root,
                 BoundingCube(rootMin, rootLength), 0);
        }
        if (keys.empty()) {
            std::cerr << "[residency-runtime] no eligible non-root chunk"
                      << std::endl;
            runtimeResidencyPhase_ = 99;
            return;
        }
        const std::string storeDir = runtimeResidencyDir_ + "/store";
        std::error_code ec;
        std::filesystem::remove_all(storeDir, ec);
        std::filesystem::create_directories(storeDir, ec);
        ChunkStoreManifest::Spec spec;
        spec.worldId = "phase5-runtime-validation";
        spec.worldIdHash = ChunkStoreManifest::hashWorldId(spec.worldId);
        spec.latticeOrigin = rootMin;
        spec.chunkSize = cell;
        spec.hierarchyPolicy = ChunkStoreManifest::HierarchyPolicy::FixedChunkCell;
        spec.rootMin = rootMin;
        spec.rootLength = rootLength;
        spec.layers = {{0u, "Opaque", 0u},
                       {1u, "Transparent", 1u}};
        std::string manifestError;
        ChunkStoreManifest manifest =
            ChunkStoreManifest::create(spec, &manifestError);
        if (manifest.spec().worldId.empty()) {
            std::cerr << "[residency-runtime] invalid manifest: "
                      << manifestError << std::endl;
            runtimeResidencyPhase_ = 99;
            return;
        }
        std::unique_ptr<ChunkStore> unique;
        ChunkResult created =
            ChunkStore::create(storeDir, manifest, unique);
        if (!created.success) {
            std::cerr << "[residency-runtime] store create failed: "
                      << created.error.message << std::endl;
            runtimeResidencyPhase_ = 99;
            return;
        }
        std::shared_ptr<ChunkStore> store(std::move(unique));
        ChunkResidencyConfig config;
        config.enabled = true;
        config.store = store;
        config.enablePressurePolicy = false;
        config.pageOutDistance = 0.0f;
        config.maxChunksSavedPerMaintenance = 4u;
        config.maxChunksPagedOutPerMaintenance = 1u;
        config.pager.codec.maxSnapshotBytes = 64ull << 20;
        config.pager.codec.maxUncompressedBytes = 64ull << 20;
        config.pager.codec.maxStoredBytes = 64ull << 20;
        config.pager.maxSaveScratchBytes = 256ull << 20;
        config.pager.maxLoadScratchBytes = 256ull << 20;
        ChunkResult enabled = local->enableChunkResidency(
            config, &memoryBudgetController_);
        if (!enabled.success) {
            std::cerr << "[residency-runtime] enable failed: "
                      << enabled.error.message << std::endl;
            runtimeResidencyPhase_ = 99;
            return;
        }
        manager = local->chunkResidency();
        if (!bindChunkResidency(*local)) {
            std::cerr << "[residency-runtime] gate bind failed" << std::endl;
            runtimeResidencyPhase_ = 99;
            return;
        }
        runtimeResidencyKeys_ = std::move(keys);
        int registered = 0;
        for (const ChunkKey& key : runtimeResidencyKeys_) {
            ChunkResult reg = local->registerChunkInLayer(*layer, key);
            if (!reg.success) {
                std::cerr << "[residency-runtime] register failed chunks="
                          << registered << ": " << reg.error.message
                          << std::endl;
                continue;
            }
            ++registered;
            if (!manager->requestSave(key).success) {
                std::cerr << "[residency-runtime] save request failed"
                          << std::endl;
            }
        }
        std::cout << "[residency-runtime] initialized store=" << storeDir
                  << " rootLength=" << rootLength << " chunkSize=" << cell
                  << " keys=" << registered << std::endl;
        if (registered == 0) {
            runtimeResidencyPhase_ = 99;
            return;
        }
        runtimeResidencyPhase_ = 1;
        return;
    }
    if (manager == nullptr) return;
    if (runtimeResidencyPhase_ == 1) {
        bool clean = true;
        for (const ChunkKey& key : runtimeResidencyKeys_) {
            ChunkResidencyRecord rec;
            if (!logRecord(key, rec) ||
                rec.residency != ChunkResidencyState::Resident ||
                rec.durability != ChunkDurabilityState::CleanPersisted ||
                rec.saveInFlight)
                clean = false;
        }
        if (!clean || raymarchBuildFuture_.valid() || raymarchDirty_)
            return;
        runtimeResidencyTableVersion_ = raymarchTable_.version;
        if (!startRuntimeResidencyCapture("baseline")) return;
        std::cout << "[residency-runtime] baseline table revision="
                  << runtimeResidencyTableVersion_ << std::endl;
        runtimeResidencyPhase_ = 2;
        return;
    }
    if (runtimeResidencyPhase_ == 2) {
        if (!runtimeResidencyCaptureFuture_.valid()) return;
        runtimeResidencyCaptureFuture_.get();
        if (!runtimeResidencyCaptureOk_) {
            runtimeResidencyPhase_ = 99;
            requestClose();
            return;
        }
        // Start a full table build so the page-out is issued while a build is
        // genuinely in flight (gate must return Pending until it drains).
        raymarchFullRebuild_ = true;
        raymarchDirtyRegion_ = RaymarchDirtyRegion{};
        raymarchDirty_ = true;
        raymarchDirtyTime_ = 1.0f;
        runtimeResidencyPhase_ = 20;
        return;
    }
    if (runtimeResidencyPhase_ == 20) {
        if (!raymarchBuildFuture_.valid()) return;
        ChunkResult req = manager->requestPageOut(runtimeResidencyKeys_[0],
                                                  &runtimeResidencyRequestId_);
        if (!req.success) {
            std::cerr << "[residency-runtime] requestPageOut failed: "
                      << req.error.message << std::endl;
            runtimeResidencyPhase_ = 99;
            return;
        }
        std::cout << "[residency-runtime] page-out requested while table "
                     "build in flight (id="
                  << runtimeResidencyRequestId_ << ")" << std::endl;
        runtimeResidencyPhase_ = 21;
        return;
    }
    if (runtimeResidencyPhase_ == 21) {
        ChunkResidencyRecord rec;
        if (!logRecord(runtimeResidencyKeys_[0], rec) ||
            rec.residency != ChunkResidencyState::PagedOut)
            return;
        if (raymarchBuildFuture_.valid() || raymarchDirty_) return;
        if (raymarchTable_.version <= runtimeResidencyTableVersion_) return;
        runtimeResidencyTableVersion_ = raymarchTable_.version;
        if (!startRuntimeResidencyCapture("paged_out")) return;
        std::cout << "[residency-runtime] paged-out table revision="
                  << runtimeResidencyTableVersion_ << std::endl;
        runtimeResidencyPhase_ = 3;
        return;
    }
    if (runtimeResidencyPhase_ == 3) {
        if (!runtimeResidencyCaptureFuture_.valid()) return;
        runtimeResidencyCaptureFuture_.get();
        if (!runtimeResidencyCaptureOk_) {
            runtimeResidencyPhase_ = 99;
            requestClose();
            return;
        }
        ChunkResult req = manager->requestPageIn(
            runtimeResidencyKeys_[0], ChunkPriority::High);
        if (!req.success) {
            std::cerr << "[residency-runtime] requestPageIn failed: "
                      << req.error.message << std::endl;
            runtimeResidencyPhase_ = 99;
            return;
        }
        runtimeResidencyPhase_ = 4;
        return;
    }
    if (runtimeResidencyPhase_ == 4) {
        ChunkResidencyRecord rec;
        if (!logRecord(runtimeResidencyKeys_[0], rec) ||
            rec.residency != ChunkResidencyState::Resident ||
            rec.loadInFlight)
            return;
        if (raymarchBuildFuture_.valid() || raymarchDirty_) return;
        if (raymarchTable_.version <= runtimeResidencyTableVersion_) return;
        runtimeResidencyTableVersion_ = raymarchTable_.version;
        if (!startRuntimeResidencyCapture("page_in")) return;
        std::cout << "[residency-runtime] page-in table revision="
                  << runtimeResidencyTableVersion_ << std::endl;
        runtimeResidencyPhase_ = 5;
        return;
    }
    if (runtimeResidencyPhase_ == 5) {
        if (!runtimeResidencyCaptureFuture_.valid()) return;
        runtimeResidencyCaptureFuture_.get();
        if (!runtimeResidencyCaptureOk_) {
            runtimeResidencyPhase_ = 99;
            requestClose();
            return;
        }
        ++runtimeResidencyCycles_;
        if (runtimeResidencyCycles_ < 3) {
            // Repeat cycles without captures to exercise pointer/index reuse.
            ChunkResult req = manager->requestPageOut(
                runtimeResidencyKeys_[0], &runtimeResidencyRequestId_);
            if (!req.success) {
                std::cerr << "[residency-runtime] repeat request failed: "
                          << req.error.message << std::endl;
                runtimeResidencyPhase_ = 99;
                return;
            }
            runtimeResidencyPhase_ = 6;
            return;
        }
        std::cout << "[residency-runtime] PASS cycles="
                  << runtimeResidencyCycles_ << " finalTableRevision="
                  << runtimeResidencyTableVersion_ << std::endl;
        runtimeResidencyPhase_ = 99;
        requestClose();
        return;
    }
    if (runtimeResidencyPhase_ == 6) {
        ChunkResidencyRecord rec;
        if (!logRecord(runtimeResidencyKeys_[0], rec) ||
            rec.residency != ChunkResidencyState::PagedOut)
            return;
        if (raymarchBuildFuture_.valid() || raymarchDirty_) return;
        if (!manager->requestPageIn(runtimeResidencyKeys_[0],
                                    ChunkPriority::High).success) {
            runtimeResidencyPhase_ = 99;
            return;
        }
        runtimeResidencyPhase_ = 7;
        return;
    }
    if (runtimeResidencyPhase_ == 7) {
        ChunkResidencyRecord rec;
        if (!logRecord(runtimeResidencyKeys_[0], rec) ||
            rec.residency != ChunkResidencyState::Resident ||
            rec.loadInFlight)
            return;
        if (raymarchBuildFuture_.valid() || raymarchDirty_) return;
        ++runtimeResidencyCycles_;
        if (runtimeResidencyCycles_ < 3) {
            if (!manager->requestPageOut(runtimeResidencyKeys_[0],
                                         &runtimeResidencyRequestId_).success) {
                runtimeResidencyPhase_ = 99;
                return;
            }
            runtimeResidencyPhase_ = 6;
            return;
        }
        // Exercise cancellation, server-startup refusal with a paged-out
        // chunk, then served-scene refusal after restoring all chunks.
        std::uint64_t cancelId = 0;
        if (manager->requestPageOut(runtimeResidencyKeys_[0], &cancelId).success) {
            (void)manager->cancelPageOutRequest(cancelId);
            ChunkResidencyRecord cancelled;
            const bool restored =
                manager->record(runtimeResidencyKeys_[0], cancelled) &&
                cancelled.residency == ChunkResidencyState::Resident;
            std::cout << "[residency-runtime] cancellation cancelled="
                      << (cancelId != 0u) << " restored=" << restored
                      << std::endl;
        }
        consumeChunkResidencyInvalidations();
        std::uint64_t detachId = 0;
        (void)manager->requestPageOut(runtimeResidencyKeys_[0], &detachId);
        (void)manager->processPageOutRequests(4);
        settings.serveScene = true;
        settings.serveScenePort = 19123;
        startSceneServerIfEnabled();
        const bool serverRefused =
            !(sceneServer && sceneServer->running());
        settings.serveScene = false;
        std::cout << "[residency-runtime] server-startup-guard refused="
                  << serverRefused << std::endl;
        (void)manager->requestPageIn(runtimeResidencyKeys_[0],
                                     ChunkPriority::High);
        runtimeResidencyPhase_ = 8;
        return;
    }
    if (runtimeResidencyPhase_ == 8) {
        ChunkResidencyRecord rec;
        if (!logRecord(runtimeResidencyKeys_[0], rec) ||
            rec.residency != ChunkResidencyState::Resident ||
            rec.loadInFlight)
            return;
        if (raymarchBuildFuture_.valid() || raymarchDirty_) return;
        settings.serveScene = true;
        settings.serveScenePort = 19123;
        startSceneServerIfEnabled();
        const bool served = sceneServer && sceneServer->running();
        if (served) {
            ChunkPageOutRefusalReason reason = ChunkPageOutRefusalReason::None;
            const ChunkResult refused =
                manager->requestPageOut(runtimeResidencyKeys_[0]);
            reason = manager->record(runtimeResidencyKeys_[0], rec)
                         ? rec.lastPageOutRefusal
                         : ChunkPageOutRefusalReason::None;
            std::cout << "[residency-runtime] served-refusal "
                         "refused="
                      << !refused.success
                      << " reason=" << chunkPageOutRefusalReasonName(reason)
                      << std::endl;
            sceneServer->stop();
            sceneServer.reset();
        } else {
            std::cout << "[residency-runtime] served-refusal skipped "
                         "(server unavailable)"
                      << std::endl;
        }
        settings.serveScene = false;
        std::cout << "[residency-runtime] PASS cycles="
                  << runtimeResidencyCycles_ << " finalTableRevision="
                  << raymarchTable_.version << std::endl;
        runtimeResidencyPhase_ = 99;
        requestClose();
    }
}
