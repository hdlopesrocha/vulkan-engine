#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "src/world/trees/TreeParameters.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/world/scenes/LoadContext.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/SceneHost.hpp"
#include "src/app/scenes/SceneTab.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/app/scenes/SceneTypeRegistry.hpp"

namespace scene {

// Owns the dynamic scene documents and their cameras, the deferred tab/content
// request queue and the background content build. It contains no Vulkan calls:
// the active tab is mirrored into the live World*/Camera* references and all
// GPU work runs through SceneHost.
class SceneManager {
public:
    SceneManager(SceneTypeRegistry& registry, Camera& liveCamera, World*& liveWorld);
    ~SceneManager();

    SceneManager(const SceneManager&) = delete;
    SceneManager& operator=(const SceneManager&) = delete;

    void setHost(SceneHost* host) { host_ = host; }
    SceneHost* host() const { return host_; }

    // Starts the default empty tab and binds it to the live camera/world.
    void createInitialTab();

    // Joins the content builder and stops every tab's CPU pools. Terminal:
    // ThreadPool::stop cannot be restarted, so only call at shutdown (or on
    // the device-lost path).
    void stopPools();

    // ── Tab queries ───────────────────────────────────────────────────────
    size_t tabCount() const { return tabs_.size(); }
    SceneTab* tabAt(size_t index);
    const SceneTab* tabAt(size_t index) const;
    size_t activeIndex() const { return activeIndex_; }
    SceneTab& activeTab();
    const SceneTab& activeTab() const;
    World& activeWorld();
    Camera& activeCamera();

    const SceneType* typeFor(const SceneTab& tab) const;
    const SceneType* activeType() const { return typeFor(activeTab()); }

    // ── Deferred requests (UI / menu / env) ───────────────────────────────
    void requestSwitch(size_t index);
    void requestClose(size_t index);
    void requestNewTab(const std::string& typeId, const LoadOptions& options,
                       bool generate);
    void requestGenerate(const std::string& typeId, const LoadOptions& options);
    // Defers a `.vkscene` scene document (builder recipe) or a legacy
    // binary `.scene` bundle load into the active tab.
    void requestLoadFile(std::string path);
    // Rebuilds the active tab from an edited in-memory scene document of the
    // same type, keeping the live camera (live laboratory recipe regeneration).
    void requestReplaceDocument(std::shared_ptr<const SceneDocument> document);
    // Rebuilds the active Test tab with the selected shape. Ignored for other
    // scene types; deferred while content is busy.
    void requestTestShape(TestShape shape);
    // Same, but snapshots the tree inputs for the rebuild (live tree editor).
    void requestTestShape(TestShape shape, const tree::TreeParameters& treeParams);
    // Same, plus the single-glyph text inputs for TestShape::Text.
    void requestTestShape(TestShape shape, const tree::TreeParameters& treeParams,
                          const TestTextConfig& testText);
    // Same, plus the per-role Test-scene texture picks (loaded/procedural).
    void requestTestShape(TestShape shape, const tree::TreeParameters& treeParams,
                          const TestTextConfig& testText,
                          const std::array<int, 2>& materialBrushes);
    // Stores the live tree inputs on the active Test tab without rebuilding;
    // a later shape selection or Regenerate then uses them.
    void setActiveTreeParams(const tree::TreeParameters& treeParams);
    // Stores the live text inputs on the active Test tab without rebuilding.
    void setActiveTestTextConfig(const TestTextConfig& testText);
    // Stores the Open World terrain algorithm/parameter snapshot on the active
    // tab. Ignored unless the active scene type is exactly kOpenWorldType.
    void setActiveOpenWorldTerrain(const OpenWorldTerrainSettings& settings);

    // An explicit VULKAN_CAMERA pose wins over loader-provided poses.
    void setCameraPoseOverride(bool enabled) { cameraPoseOverride_ = enabled; }

    // Restore the active scene's initial camera pose (the pose its loader
    // applied when the tab was first framed). Position and orientation only:
    // the current projection, far plane and camera speed settings stay.
    void resetActiveCameraToInitial();

    // ── Content state ─────────────────────────────────────────────────────
    bool contentLoading() const {
        return loading_.load(std::memory_order_acquire);
    }
    bool contentReady() const { return activeTab().contentReady(); }
    bool contentBusy() const;
    const std::string& contentError() const { return contentError_; }
    bool contentIsFile() const { return contentIsFile_; }
    const std::string& contentPath() const { return contentPath_; }
    float contentElapsedSeconds() const;
    // Transfers the Settings block written by a file load to the host.
    bool takeLoadedSettings(Settings& out);

    // ── Main-thread pump ──────────────────────────────────────────────────
    // Consumes finished builds and the deferred requests, never during a
    // frame. Call once after present.
    void poll();

private:
    struct PendingLoad {
        size_t tabIndex = 0;
        std::string typeId;
        std::string filePath;
        LoadOptions options;
    };
    struct PendingTab {
        std::string typeId;
        LoadOptions options;
        bool generate = true;
    };

    void switchTo(size_t index);
    void eraseTab(size_t index);
    void createTab(const std::string& typeId, const LoadOptions& options);
    void startLoad(const PendingLoad& load);
    void finalizeBuild();
    void queueTestShapeReload();

    SceneTypeRegistry& registry_;
    Camera& liveCamera_;
    World*& liveWorld_;
    SceneHost* host_ = nullptr;

    std::vector<std::unique_ptr<SceneTab>> tabs_;
    size_t activeIndex_ = 0;

    std::optional<size_t> pendingSwitch_;
    std::optional<size_t> pendingErase_;
    std::optional<PendingTab> pendingNewTab_;
    std::optional<PendingLoad> pendingLoad_;
    bool pendingTestReload_ = false;
    bool pendingTestKeepCamera_ = false;
    bool cameraPoseOverride_ = false;

    std::thread buildThread_;
    std::atomic<bool> loading_{false};
    std::atomic<bool> buildDone_{false};
    std::atomic<bool> buildFailed_{false};
    std::string contentError_;
    std::string contentPath_;
    bool contentIsFile_ = false;
    std::chrono::steady_clock::time_point contentStart_{};

    Settings loadedSettings_;
    bool hasLoadedSettings_ = false;
};

} // namespace scene
