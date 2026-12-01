#pragma once

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "../types/Settings.hpp"
#include "SceneTab.hpp"
#include "SceneType.hpp"

namespace scene {

// Everything the manager needs from the application for one content build.
// The host snapshots the current layer handlers and material slots on the main
// thread; the build thread must not read live app state.
struct LoadContext {
    std::vector<Octree::OctreeNodeDataHandler> updateHandlers;
    std::vector<Octree::OctreeNodeDataHandler> deleteHandlers;
    int videoBrushIndex = -1;
    int sdfGivenBrushIndex = -1;
    size_t patternMaterialBase = 0;
    Settings* settings = nullptr; // current settings (file loads write it back)
};

// Application-side hooks. SceneManager owns tabs, cameras and the content
// build thread; the host owns Vulkan/GPU state and renderer wiring. Keeping the
// boundary here lets scenes stay CPU-only and testable while the app decides
// how a frame is bound to the active tab.
class SceneHost {
public:
    virtual ~SceneHost() = default;

    // Main thread, before a build starts: quiesce/evict GPU state and prepare
    // layer handlers for the tab that is about to be rebuilt.
    virtual void prepareContentLoad(SceneTab& tab) = 0;
    // Main thread: fill material indices/options for the loader factory.
    virtual void prepareLoadOptions(LoadOptions& options) = 0;
    // Main thread: snapshot per-layer handlers and current settings.
    virtual LoadContext makeLoadContext(SceneTab& tab) = 0;
    // Main thread, after the build thread joined: finalize GPU/CPU wiring
    // (tessellation, droplets, scene server, UI state).
    virtual void contentLoadFinished(SceneTab& tab, bool ok) = 0;

    // Main thread, around a tab switch: evict the outgoing tab's GPU state,
    // then rebind and re-emit the incoming tab.
    virtual void prepareTabSwitch(SceneTab& from, SceneTab& to) = 0;
    virtual void finishTabSwitch(SceneTab& to) = 0;

    // Extra application-side work that must block tab/content requests
    // (chunk streaming, pending mesh uploads, dispatch threads).
    virtual bool gpuBusy() const { return false; }

    virtual void tabCreated(SceneTab&) {}
    virtual void tabAboutToClose(SceneTab&) {}
};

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
    void requestLoadFile(std::string path);
    // Rebuilds the active Test tab with the selected shape. Ignored for other
    // scene types; deferred while content is busy.
    void requestTestShape(TestShape shape);
    // Same, but snapshots the tree inputs for the rebuild (live tree editor).
    void requestTestShape(TestShape shape, const tree::TreeParameters& treeParams);
    // Stores the live tree inputs on the active Test tab without rebuilding;
    // a later shape selection or Regenerate then uses them.
    void setActiveTreeParams(const tree::TreeParameters& treeParams);

    // An explicit VULKAN_CAMERA pose wins over loader-provided poses.
    void setCameraPoseOverride(bool enabled) { cameraPoseOverride_ = enabled; }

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
