#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

#include "src/world/scenes/export/BlenderExport.hpp"

class LocalScene;

namespace app {

// Owns the background Blender export worker and its progress/status snapshot.
// Scene/camera/vegetation inputs are collected by the caller (they are app
// state); this class only manages the job lifetime.
class BlenderExportController {
public:
    BlenderExportController() = default;
    ~BlenderExportController();

    BlenderExportController(const BlenderExportController&) = delete;
    BlenderExportController& operator=(const BlenderExportController&) = delete;

    // Fails when an export is already running. `options.cancel` is overwritten
    // with this controller's cancel flag.
    bool start(LocalScene& scene, blender_export::Options options,
               const blender_export::Extras& extras);

    // Main thread: joins a finished worker and publishes its status snapshot.
    void poll();

    // Shutdown: cooperative cancel followed by a join.
    void cancelAndJoin();

    bool running() const { return running_.load(std::memory_order_acquire); }
    bool statusPending() const { return statusPending_; }
    float progress() const { return progress_.load(std::memory_order_relaxed); }
    std::string phase() const;
    void requestCancel() { cancel_.store(true, std::memory_order_relaxed); }

    // Transfers the finished job's stats to the UI once.
    bool takeStatus(blender_export::Stats& out);

private:
    std::atomic<bool> running_{false};
    std::atomic<bool> finished_{false};
    std::atomic<bool> cancel_{false};
    std::atomic<float> progress_{0.0f};
    mutable std::mutex mutex_;
    std::string phase_;
    blender_export::Stats stats_;
    std::thread thread_;
    bool statusPending_ = false;
    bool statusReady_ = false;
};

} // namespace app
