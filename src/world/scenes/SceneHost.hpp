#pragma once

#include "src/world/scenes/LoadContext.hpp"

namespace scene {

class SceneTab;
struct LoadOptions;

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
    // Main thread: fill material indices/options for the scene builder factory.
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

} // namespace scene
