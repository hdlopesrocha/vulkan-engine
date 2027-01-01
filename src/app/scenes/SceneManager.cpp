#include "src/app/scenes/SceneManager.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"

#include "src/world/trees/TreeParameters.hpp"
#include "src/world/scenes/LoadContext.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/SceneLightPresets.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/app/scenes/SceneTypeRegistry.hpp"
#include "src/world/scenes/TestShapeMaterials.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentCamera.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>

namespace scene {
namespace {

bool looksLikeSceneDocument(const std::string& path) {
    if (std::filesystem::path(path).extension() ==
        settingsDocumentKindExtension(SettingsDocumentKind::Scene)) return true;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char ch = 0;
    while (in.get(ch)) {
        if (!std::isspace(static_cast<unsigned char>(ch))) return ch == '{';
    }
    return false;
}

bool effectiveTestShapePicker(const SceneType* type,
                              const SceneDocument* document) {
    if (document) return document->testShapePicker;
    return type != nullptr && type->testShapePicker;
}

SceneCameraPose poseFromDocument(const SceneDocumentCamera& camera) {
    if (!camera.valid) return {};
    SceneCameraPose pose = makeSceneCameraPose(
        camera.position, camera.yawDeg, camera.pitchDeg, camera.rollDeg);
    pose.farPlane = camera.farPlane;
    return pose;
}

} // namespace

SceneManager::SceneManager(SceneTypeRegistry& registry, Camera& liveCamera,
                           World*& liveWorld)
    : registry_(registry), liveCamera_(liveCamera), liveWorld_(liveWorld) {}

SceneManager::~SceneManager() {
    if (buildThread_.joinable()) buildThread_.join();
    for (auto& tab : tabs_) {
        if (tab) tab->world().stopPools();
    }
}

void SceneManager::createInitialTab() {
    if (!tabs_.empty()) return;
    tabs_.push_back(std::make_unique<SceneTab>(
        kEmptyType, "Scene 1", std::make_unique<World>(), liveCamera_));
    tabs_.front()->setContentReady(true);
    if (const SceneType* emptyType = registry_.find(kEmptyType)) {
        tabs_.front()->setDocument(emptyType->document);
    }
    if (tabs_.front()->document()) {
        applySceneLightPreset(tabs_.front()->world().scene().lights(),
                              *tabs_.front()->document());
    } else {
        applySceneLightPreset(tabs_.front()->world().scene().lights(), kEmptyType);
    }
    activeIndex_ = 0;
    liveWorld_ = &tabs_.front()->world();
    liveCamera_ = tabs_.front()->camera();
}

void SceneManager::stopPools() {
    if (buildThread_.joinable()) buildThread_.join();
    loading_.store(false, std::memory_order_release);
    for (auto& tab : tabs_) {
        if (tab) tab->world().stopPools();
    }
}

SceneTab* SceneManager::tabAt(size_t index) {
    return index < tabs_.size() ? tabs_[index].get() : nullptr;
}

const SceneTab* SceneManager::tabAt(size_t index) const {
    return index < tabs_.size() ? tabs_[index].get() : nullptr;
}

SceneTab& SceneManager::activeTab() {
    if (tabs_.empty()) {
        throw std::runtime_error("SceneManager has no active tab");
    }
    return *tabs_[activeIndex_];
}

const SceneTab& SceneManager::activeTab() const {
    if (tabs_.empty()) {
        throw std::runtime_error("SceneManager has no active tab");
    }
    return *tabs_[activeIndex_];
}

World& SceneManager::activeWorld() { return activeTab().world(); }
Camera& SceneManager::activeCamera() { return liveCamera_; }

void SceneManager::resetActiveCameraToInitial() {
    SceneTab& tab = activeTab();
    const Camera& initial = tab.initialCamera();
    liveCamera_.setPose(initial.getPosition(), initial.getOrientation());
    tab.camera() = liveCamera_;
    std::cout << "[SceneManager] camera reset to scene pose ("
              << initial.getPosition().x << ", " << initial.getPosition().y
              << ", " << initial.getPosition().z << ")\n";
}

const SceneType* SceneManager::typeFor(const SceneTab& tab) const {
    return registry_.find(tab.typeId());
}

bool SceneManager::contentBusy() const {
    return loading_.load(std::memory_order_acquire) ||
           (host_ != nullptr && host_->gpuBusy());
}

float SceneManager::contentElapsedSeconds() const {
    if (contentStart_.time_since_epoch().count() == 0) return 0.0f;
    const auto now = std::chrono::steady_clock::now();
    return static_cast<float>(
        std::chrono::duration<double>(now - contentStart_).count());
}

bool SceneManager::takeLoadedSettings(Settings& out) {
    if (!hasLoadedSettings_) return false;
    out = loadedSettings_;
    hasLoadedSettings_ = false;
    return true;
}

void SceneManager::requestSwitch(size_t index) {
    if (index < tabs_.size()) pendingSwitch_ = index;
}

void SceneManager::requestClose(size_t index) {
    if (index >= tabs_.size() || tabs_.size() <= 1) return;
    if (index == activeIndex_) {
        // Activate a neighbour first; erase the old slot afterwards.
        pendingSwitch_ = (index == 0) ? 1 : index - 1;
        pendingErase_ = index;
    } else {
        pendingErase_ = index;
    }
}

void SceneManager::requestNewTab(const std::string& typeId,
                                 const LoadOptions& options, bool generate) {
    pendingNewTab_ = PendingTab{typeId, options, generate};
}

void SceneManager::requestGenerate(const std::string& typeId,
                                   const LoadOptions& options) {
    // The active view is about to be replaced; do not report it ready while
    // the request waits behind a streaming tab.
    activeTab().setContentReady(false);
    pendingLoad_ = PendingLoad{activeIndex_, typeId, std::string(), options};
}

void SceneManager::requestLoadFile(std::string path) {
    activeTab().setContentReady(false);
    pendingLoad_ = PendingLoad{activeIndex_, std::string(), std::move(path),
                               LoadOptions{}};
}

void SceneManager::requestReplaceDocument(
    std::shared_ptr<const SceneDocument> document) {
    if (!document) return;
    SceneTab& tab = activeTab();
    // Same-type in-place rebuilds preserve tab.document(); replace it with the
    // edited document before queueing the deferred load.
    tab.setDocument(std::move(document));
    tab.setContentReady(false);
    LoadOptions options;
    options.keepCamera = true;
    pendingLoad_ = PendingLoad{activeIndex_, tab.typeId(), std::string(),
                               options};
}

void SceneManager::requestTestShape(TestShape shape) {
    const SceneType* type = activeType();
    if (!effectiveTestShapePicker(type, activeTab().document().get())) return;
    requestTestShape(shape, activeTab().treeParams(),
                     activeTab().testTextConfig(),
                     activeTab().testMaterialBrushes());
}

void SceneManager::requestTestShape(TestShape shape,
                                    const tree::TreeParameters& treeParams) {
    const SceneType* type = activeType();
    if (!effectiveTestShapePicker(type, activeTab().document().get())) return;
    requestTestShape(shape, treeParams, activeTab().testTextConfig(),
                     activeTab().testMaterialBrushes());
}

void SceneManager::requestTestShape(TestShape shape,
                                    const tree::TreeParameters& treeParams,
                                    const TestTextConfig& testText) {
    requestTestShape(shape, treeParams, testText,
                     activeTab().testMaterialBrushes());
}

void SceneManager::requestTestShape(
    TestShape shape, const tree::TreeParameters& treeParams,
    const TestTextConfig& testText,
    const std::array<int, 2>& materialBrushes) {
    const SceneType* type = activeType();
    if (!effectiveTestShapePicker(type, activeTab().document().get())) return;
    // A parameter-only edit of the shape already on screen should not yank the
    // camera back to the loader's framing pose on every rebuild.
    pendingTestKeepCamera_ = activeTab().testShape() == shape;
    activeTab().setTestShape(shape);
    activeTab().setTreeParams(treeParams);
    activeTab().setTestTextConfig(testText);
    activeTab().setTestMaterialBrushes(materialBrushes);
    // Do not clear contentReady here: the request can sit behind a streaming
    // tab and a tab switch drops it. startLoad() marks the tab unready when the
    // rebuild actually begins, so an abandoned request leaves the old tree
    // intact and displayable.
    if (contentBusy()) {
        pendingTestReload_ = true;
    } else {
        queueTestShapeReload();
    }
}

void SceneManager::setActiveTreeParams(const tree::TreeParameters& treeParams) {
    const SceneType* type = activeType();
    if (!effectiveTestShapePicker(type, activeTab().document().get())) return;
    activeTab().setTreeParams(treeParams);
}

void SceneManager::setActiveTestTextConfig(const TestTextConfig& testText) {
    const SceneType* type = activeType();
    if (!effectiveTestShapePicker(type, activeTab().document().get())) return;
    activeTab().setTestTextConfig(testText);
}

void SceneManager::setActiveOpenWorldTerrain(
    const OpenWorldTerrainSettings& settings) {
    const SceneType* type = activeType();
    if (!type || type->id != kOpenWorldType) return;
    OpenWorldTerrainSettings sanitized = settings;
    sanitized.sanitize();
    activeTab().setOpenWorldTerrain(sanitized);
}

void SceneManager::queueTestShapeReload() {
    const SceneType* type = activeType();
    if (!effectiveTestShapePicker(type, activeTab().document().get())) return;
    LoadOptions options;
    options.testShape = activeTab().testShape();
    options.treeParams = activeTab().treeParams();
    options.testText = activeTab().testTextConfig();
    options.testMaterialBrushes = activeTab().testMaterialBrushes();
    options.keepCamera = pendingTestKeepCamera_;
    pendingTestKeepCamera_ = false;
    pendingLoad_ = PendingLoad{activeIndex_, activeTab().typeId(), std::string(),
                               options};
}

void SceneManager::poll() {
    // A finished build must be finalized before any tab/content request: the
    // host starts tessellation there and may raise gpuBusy().
    if (loading_.load(std::memory_order_acquire) &&
        buildDone_.load(std::memory_order_acquire)) {
        finalizeBuild();
    }

    if (contentBusy()) return;

    if (pendingSwitch_) {
        const size_t index = *pendingSwitch_;
        pendingSwitch_.reset();
        if (index < tabs_.size() && index != activeIndex_) switchTo(index);
    }
    if (pendingErase_) {
        const size_t index = *pendingErase_;
        pendingErase_.reset();
        eraseTab(index);
    }
    if (pendingNewTab_) {
        const PendingTab pending = std::move(*pendingNewTab_);
        pendingNewTab_.reset();
        createTab(pending.typeId, pending.options);
        if (pending.generate && pendingLoad_) {
            // createTab already queued the load for the new active tab.
        }
    }
    if (pendingTestReload_) {
        pendingTestReload_ = false;
        if (!loading_.load(std::memory_order_acquire)) queueTestShapeReload();
    }
    if (pendingLoad_) {
        const PendingLoad load = std::move(*pendingLoad_);
        pendingLoad_.reset();
        startLoad(load);
    }
}

void SceneManager::switchTo(size_t index) {
    if (index >= tabs_.size() || index == activeIndex_) return;

    SceneTab& from = *tabs_[activeIndex_];
    SceneTab& to = *tabs_[index];
    // Persist the live camera before anything on the GPU is torn down.
    from.camera() = liveCamera_;

    if (host_) host_->prepareTabSwitch(from, to);

    activeIndex_ = index;
    liveWorld_ = &to.world();
    liveCamera_ = to.camera();
    pendingTestReload_ = false;

    if (host_) host_->finishTabSwitch(to);
    std::cout << "[SceneManager] activated tab '" << to.name() << "'\n";
}

void SceneManager::eraseTab(size_t index) {
    if (index >= tabs_.size() || tabs_.size() <= 1) return;
    if (index == activeIndex_) return; // switch away first

    SceneTab& tab = *tabs_[index];
    if (host_) host_->tabAboutToClose(tab);
    tab.world().stopPools();
    tabs_.erase(tabs_.begin() + static_cast<std::ptrdiff_t>(index));
    if (index < activeIndex_) --activeIndex_;
    std::cout << "[SceneManager] closed scene tab\n";
}

void SceneManager::createTab(const std::string& typeId,
                             const LoadOptions& options) {
    const SceneType* type = registry_.find(typeId);
    std::string name = type ? type->displayName
                            : "Scene " + std::to_string(tabs_.size() + 1);
    if (typeId == kEmptyType) {
        name = "Scene " + std::to_string(tabs_.size() + 1);
    } else if (effectiveTestShapePicker(
                   type, type && type->document ? type->document.get() : nullptr)) {
        name += ": " +
                std::string(kTestShapeNames[static_cast<size_t>(options.testShape)]);
    }

    auto tab = std::make_unique<SceneTab>(
        typeId, name,
        std::make_unique<World>(options.memoryBudgetController), liveCamera_);
    tab->setTestShape(options.testShape);
    tab->setTreeParams(options.treeParams);
    tab->setTestTextConfig(options.testText);
    tab->setTestMaterialBrushes(options.testMaterialBrushes);
    tab->setOpenWorldTerrain(options.openWorldTerrain);
    if (type && type->document) {
        tab->setDocument(type->document);
        if (typeId == kOpenWorldType) {
            OpenWorldTerrainSettings terrain;
            terrain.readConfiguration(type->document->terrainConfiguration);
            tab->setOpenWorldTerrain(terrain);
        }
    }
    // A new tab starts with the preset for its type. Regenerating the same tab
    // with the same type keeps its (possibly edited) collection; switching the
    // type replaces it in startLoad().
    if (type && type->document) {
        applySceneLightPreset(tab->world().scene().lights(), *type->document);
    } else {
        applySceneLightPreset(tab->world().scene().lights(), typeId);
    }
    if (host_) host_->tabCreated(*tab);

    tabs_.push_back(std::move(tab));
    const size_t index = tabs_.size() - 1;
    std::cout << "[SceneManager] created scene tab '" << name << "'\n";

    switchTo(index);
    if (typeId != kEmptyType) {
        pendingLoad_ = PendingLoad{index, typeId, std::string(), options};
    }
}

void SceneManager::startLoad(const PendingLoad& load) {
    if (load.tabIndex >= tabs_.size()) return;
    SceneTab& tab = *tabs_[load.tabIndex];
    const std::string previousTypeId = tab.typeId();
    const bool requestedFile = !load.filePath.empty();
    bool fromBinaryFile = false;
    std::shared_ptr<const SceneDocument> fileDocument;
    std::string effectiveTypeId = load.typeId;

    if (requestedFile) {
        std::error_code ec;
        if (!std::filesystem::exists(load.filePath, ec) || ec) {
            contentError_ = "cannot open " + load.filePath;
            tab.setContentReady(false);
            std::cerr << "[SceneManager] " << contentError_ << "\n";
            return;
        }
        if (looksLikeSceneDocument(load.filePath)) {
            auto document = std::make_shared<SceneDocument>();
            std::string loadError;
            if (!document->loadFromFile(load.filePath, &loadError)) {
                contentError_ = "invalid scene document " + load.filePath +
                                ": " + loadError;
                tab.setContentReady(false);
                std::cerr << "[SceneManager] " << contentError_ << "\n";
                return;
            }
            if (!registry_.find(document->sceneType)) {
                contentError_ = "unknown scene type '" + document->sceneType +
                                "' in " + load.filePath;
                tab.setContentReady(false);
                std::cerr << "[SceneManager] " << contentError_ << "\n";
                return;
            }
            fileDocument = std::move(document);
            effectiveTypeId = fileDocument->sceneType;
        } else {
            fromBinaryFile = true;
        }
    }

    LoadOptions options = load.options;
    const SceneType* type = fromBinaryFile
                                ? nullptr
                                : registry_.find(effectiveTypeId);
    // Same-type in-place rebuilds (TestShape dropdown, Open World terrain
    // apply, regenerate) keep a loaded custom `.vkscene` document and its
    // source path instead of replacing them with the built-in registry copy.
    const bool preserveDocument = !requestedFile && !fromBinaryFile &&
                                  type != nullptr &&
                                  previousTypeId == effectiveTypeId &&
                                  tab.document() != nullptr;
    const std::string preservedSourcePath =
        preserveDocument ? tab.sourcePath() : std::string();
    std::shared_ptr<const SceneDocument> activeDocument;
    if (fileDocument) {
        activeDocument = fileDocument;
    } else if (!fromBinaryFile && type) {
        activeDocument = preserveDocument ? tab.document() : type->document;
    }
    options.document = activeDocument;
    if (!fromBinaryFile && activeDocument &&
        effectiveTypeId == kOpenWorldType && !preserveDocument) {
        OpenWorldTerrainSettings terrain;
        terrain.readConfiguration(activeDocument->terrainConfiguration);
        tab.setOpenWorldTerrain(terrain);
    }
    if (effectiveTestShapePicker(type, activeDocument.get())) {
        tab.setTestShape(options.testShape);
        tab.setTreeParams(options.treeParams);
        tab.setTestTextConfig(options.testText);
        tab.setTestMaterialBrushes(options.testMaterialBrushes);
    } else {
        options.testShape = tab.testShape();
        options.testText = tab.testTextConfig();
        // Keep a headless/test material override (for example the dedicated
        // Surface Mapping scene's checkerboard/stone picker); otherwise keep
        // the tab's stored picks.
        if (options.testMaterialBrushes[0] == kNoTestMaterialOverride)
            options.testMaterialBrushes = tab.testMaterialBrushes();
        // The Open World tab owns its terrain algorithm/parameters; menu and
        // programmatic regenerate requests with default options must not reset
        // it.
        if (type && type->id == kOpenWorldType) {
            options.openWorldTerrain = tab.openWorldTerrain();
        }
    }
    if (!fromBinaryFile && !type) {
        contentError_ = "unknown scene type " + effectiveTypeId;
        tab.setContentReady(false);
        std::cerr << "[SceneManager] " << contentError_ << "\n";
        return;
    }
    if (!fromBinaryFile && effectiveTypeId != kEmptyType && !type->makeBuilder) {
        contentError_ = "scene type has no builder: " + effectiveTypeId;
        tab.setContentReady(false);
        std::cerr << "[SceneManager] " << contentError_ << "\n";
        return;
    }

    // Apply the scene camera pose before the GPU reset. An explicit
    // VULKAN_CAMERA override always wins. Live in-place edits keep the user's
    // current camera.
    float requestedFarPlane = 0.0f;
    if (!fromBinaryFile && !cameraPoseOverride_ && !options.keepCamera) {
        SceneCameraPose pose;
        if (type && type->cameraPose) {
            pose = type->cameraPose(options);
        } else if (activeDocument) {
            pose = poseFromDocument(activeDocument->camera);
        }
        if (pose.valid) {
            liveCamera_.setPose(pose.position, pose.orientation);
            tab.camera() = liveCamera_;
            tab.setInitialCamera(liveCamera_);
            requestedFarPlane = pose.farPlane;
            std::cout << "[SceneManager] scene camera: (" << pose.position.x
                      << ", " << pose.position.y << ", " << pose.position.z
                      << ")\n";
        }
    }

    // Names are updated when a tab is regenerated in place (e.g. TestShape
    // dropdown) or a file is loaded into the current tab.
    if (fromBinaryFile) {
        const std::string stem =
            std::filesystem::path(load.filePath).stem().string();
        tab.setName(stem.empty() ? load.filePath : stem);
        tab.setTypeId(kEmptyType);
        tab.setSourcePath(load.filePath);
        tab.setDocument(nullptr);
    } else {
        const bool testShapePicker =
            effectiveTestShapePicker(type, activeDocument.get());
        std::string name = type->displayName;
        if (testShapePicker) {
            name += ": " + std::string(kTestShapeNames[
                static_cast<size_t>(options.testShape)]);
        }
        if ((fileDocument || preserveDocument) && activeDocument &&
            !activeDocument->displayName.empty()) {
            name = activeDocument->displayName;
            if (testShapePicker) {
                name += ": " + std::string(kTestShapeNames[
                    static_cast<size_t>(options.testShape)]);
            }
        }
        tab.setName(name);
        tab.setTypeId(effectiveTypeId);
        tab.setSourcePath(fileDocument ? load.filePath : preservedSourcePath);
        tab.setDocument(activeDocument);
    }

    if (fromBinaryFile) {
        // A bundle may be V1-V3 (no light block): start from the neutral
        // default; LocalScene::load() replaces this atomically when the bundle
        // carries a V4 light collection. Never inherit the previous tab's
        // lights into a file.
        applySceneLightPreset(tab.world().scene().lights(), kEmptyType);
    } else if (fileDocument) {
        applySceneLightPreset(tab.world().scene().lights(), *fileDocument);
    } else if (previousTypeId != effectiveTypeId) {
        if (activeDocument) {
            applySceneLightPreset(tab.world().scene().lights(), *activeDocument);
        } else {
            applySceneLightPreset(tab.world().scene().lights(), effectiveTypeId);
        }
    }

    if (!fromBinaryFile) tab.setTestMaterialBrushes(options.testMaterialBrushes);
    if (host_) host_->prepareContentLoad(tab);
    if (host_) host_->prepareLoadOptions(options);
    // prepareLoadOptions supplies the app-wide Task 27 memory budget
    // controller; attach it to the tab's existing LocalScene/layer octrees
    // before the content build creates/replaces any layers.
    tab.world().scene().setMemoryBudgetController(
        options.memoryBudgetController);
    // prepareLoadOptions may have filled the app-owned tree snapshot (menu /
    // environment requests arrive with default options). Keep the tab's copy
    // identical to what the loader is about to use, so the editor and the
    // in-place rebuilds see the same parameters.
    if (effectiveTestShapePicker(type, activeDocument.get())) {
        tab.setTestShape(options.testShape);
        tab.setTreeParams(options.treeParams);
        tab.setTestTextConfig(options.testText);
        tab.setTestMaterialBrushes(options.testMaterialBrushes);
    }
    LoadContext context = host_ ? host_->makeLoadContext(tab) : LoadContext{};
    // Loaders that install persistent listeners (Main's infinite terrain) keep
    // the app-owned settings pointer and read it on the main thread.
    options.settings = context.settings;

    // Scenes that span more than the default view distance request their own
    // far plane alongside the camera pose. Keep the user's setting otherwise.
    if (requestedFarPlane > 0.0f && context.settings) {
        context.settings->farPlane = requestedFarPlane;
        std::cout << "[SceneManager] scene far plane: " << requestedFarPlane
                  << "\n";
    }

    const bool fileBackedRebuild = preserveDocument && !preservedSourcePath.empty();
    contentIsFile_ = requestedFile || fileBackedRebuild;
    contentPath_ = requestedFile ? load.filePath : preservedSourcePath;
    contentError_.clear();
    contentStart_ = std::chrono::steady_clock::now();
    hasLoadedSettings_ = false;
    buildFailed_.store(false, std::memory_order_relaxed);
    buildDone_.store(false, std::memory_order_relaxed);
    tab.setContentReady(false);
    loading_.store(true, std::memory_order_release);

    const std::string typeId = effectiveTypeId;
    try {
        buildThread_ = std::thread(
            [this, tabIndex = load.tabIndex, fromBinaryFile, typeId, options,
             context = std::move(context)]() mutable {
                bool ok = true;
                try {
                    LocalScene& scene = tabs_[tabIndex]->world().scene();
                    if (fromBinaryFile) {
                        Settings loaded =
                            context.settings ? *context.settings : Settings{};
                        scene.load(contentPath_, std::move(context.updateHandlers),
                                   std::move(context.deleteHandlers), &loaded);
                        // A file replaces the procedural document, so no
                        // procedural event listener may survive it.
                        tabs_[tabIndex]->setBuilder(nullptr);
                        loadedSettings_ = loaded;
                        hasLoadedSettings_ = true;
                    } else if (typeId != kEmptyType) {
                        const SceneType* sceneType = registry_.find(typeId);
                        if (!sceneType || !sceneType->makeBuilder) {
                            throw std::runtime_error("unknown scene type " + typeId);
                        }
                        auto builder = sceneType->makeBuilder(options);
                        if (!builder) {
                            throw std::runtime_error(
                                "scene type produced no builder: " + typeId);
                        }
                        scene.loadScene(*builder, std::move(context.updateHandlers),
                                        std::move(context.deleteHandlers));
                        // Keep the builder alive: its event listener and the
                        // height-field objects it owns must outlive the build.
                        tabs_[tabIndex]->setBuilder(std::move(builder));
                    } else {
                        tabs_[tabIndex]->setBuilder(nullptr);
                    }
                } catch (const std::exception& e) {
                    ok = false;
                    contentError_ = e.what();
                    std::cerr << "[SceneManager] content build failed: "
                              << contentError_ << "\n";
                } catch (...) {
                    ok = false;
                    contentError_ = "unknown exception";
                    std::cerr << "[SceneManager] content build failed (unknown exception)\n";
                }
                buildFailed_.store(!ok, std::memory_order_relaxed);
                buildDone_.store(true, std::memory_order_release);
            });
    } catch (const std::exception& e) {
        loading_.store(false, std::memory_order_release);
        contentError_ = std::string("thread creation failed: ") + e.what();
        tab.setContentReady(false);
        std::cerr << "[SceneManager] " << contentError_ << "\n";
    }
}

void SceneManager::finalizeBuild() {
    if (buildThread_.joinable()) buildThread_.join();
    loading_.store(false, std::memory_order_release);
    buildDone_.store(false, std::memory_order_relaxed);

    const bool ok = !buildFailed_.load(std::memory_order_relaxed);
    SceneTab& tab = activeTab();
    tab.setContentReady(ok);
    if (host_) host_->contentLoadFinished(tab, ok);
}

} // namespace scene
