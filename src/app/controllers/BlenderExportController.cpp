#include "src/app/controllers/BlenderExportController.hpp"

#include <iostream>
#include <utility>

#include "src/world/scenes/LocalScene.hpp"

namespace app {

BlenderExportController::~BlenderExportController() {
    cancelAndJoin();
}

bool BlenderExportController::start(LocalScene& scene,
                                    blender_export::Options options,
                                    const blender_export::Extras& extras) {
    if (running_.exchange(true)) {
        std::cout << "[BlenderExport] export already running\n";
        return false;
    }

    options.cancel = &cancel_;
    cancel_.store(false, std::memory_order_relaxed);
    finished_.store(false, std::memory_order_relaxed);
    progress_.store(0.0f, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        phase_ = "starting";
        stats_ = blender_export::Stats{};
        statusReady_ = false;
    }

    std::cout << "[BlenderExport] exporting -> " << options.outputPath
              << " (background)\n";
    try {
        thread_ = std::thread([this, &scene, options, extras]() {
            const blender_export::Stats stats = blender_export::exportSceneToBlender(
                scene, options, extras,
                [this](float fraction, const std::string& phase) {
                    progress_.store(fraction, std::memory_order_relaxed);
                    std::lock_guard<std::mutex> lock(mutex_);
                    phase_ = phase;
                });
            {
                std::lock_guard<std::mutex> lock(mutex_);
                stats_ = stats;
                statusReady_ = true;
                phase_ = "done";
            }
            running_.store(false, std::memory_order_release);
            finished_.store(true, std::memory_order_release);
        });
    } catch (const std::exception& e) {
        running_.store(false, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stats_.ok = false;
            stats_.error = std::string("thread creation failed: ") + e.what();
            statusReady_ = true;
        }
        std::cerr << "[BlenderExport] " << e.what() << "\n";
        return false;
    }
    return true;
}

void BlenderExportController::poll() {
    if (!finished_.exchange(false, std::memory_order_acquire)) return;
    if (thread_.joinable()) thread_.join();

    std::lock_guard<std::mutex> lock(mutex_);
    if (stats_.ok) {
        const std::string& wrote = stats_.blendWritten ? stats_.blendPath
                                                       : stats_.outputPath;
        std::cout << "[BlenderExport] ok: " << wrote << "\n";
        if (!stats_.warning.empty()) {
            std::cerr << "[BlenderExport] warning: " << stats_.warning << "\n";
        }
    } else {
        std::cerr << "[BlenderExport] failed: " << stats_.error << "\n";
    }
    statusPending_ = true;
}

void BlenderExportController::cancelAndJoin() {
    cancel_.store(true, std::memory_order_relaxed);
    if (thread_.joinable()) thread_.join();
    running_.store(false, std::memory_order_relaxed);
    finished_.store(false, std::memory_order_relaxed);
}

std::string BlenderExportController::phase() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return phase_;
}

bool BlenderExportController::takeStatus(blender_export::Stats& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!statusPending_) return false;
    out = stats_;
    statusPending_ = false;
    return true;
}

} // namespace app
