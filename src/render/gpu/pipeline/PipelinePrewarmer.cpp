#include "src/render/gpu/pipeline/PipelinePrewarmer.hpp"

#include <algorithm>
#include <set>
#include <utility>

PipelinePrewarmer::PipelinePrewarmer(AsyncPipelineCompiler& compiler)
    : compiler_(compiler) {}

void PipelinePrewarmer::declareScene(
    const std::string& sceneName, std::vector<Requirement> requirements) {
    std::lock_guard<std::mutex> lock(mutex_);
    scenes_[sceneName] = std::move(requirements);
}

void PipelinePrewarmer::clearScene(const std::string& sceneName) {
    std::lock_guard<std::mutex> lock(mutex_);
    scenes_.erase(sceneName);
}

bool PipelinePrewarmer::activateScene(const std::string& sceneName,
                                      bool waitForEssential) {
    std::vector<Requirement> requirements;
    std::vector<std::string> previousOptional;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = scenes_.find(sceneName);
        if (it == scenes_.end()) return false;
        requirements = it->second; // copy (jobs are cheap std::function copies)
        previousOptional = activeOptionalKeys_;
        if (activeScene_ != sceneName) ++counters_.sceneSwitches;
        activeScene_ = sceneName;
        activeOptionalKeys_.clear();
    }

    std::set<std::string> newKeys;
    for (const Requirement& requirement : requirements)
        newKeys.insert(requirement.key);

    // Cancel stale queued optional work from the previous scene. Ready
    // pipelines are retained in the registry and reused by future scenes.
    for (const std::string& oldKey : previousOptional) {
        if (newKeys.find(oldKey) != newKeys.end()) continue;
        if (compiler_.cancel(oldKey)) {
            std::lock_guard<std::mutex> lock(mutex_);
            ++counters_.cancelled;
        }
    }

    std::vector<std::string> essentialKeys;
    std::vector<std::string> optionalKeys;
    for (const Requirement& requirement : requirements) {
        if (compiler_.isReady(requirement.key)) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                ++counters_.reused;
            }
            if (!requirement.essential)
                optionalKeys.push_back(requirement.key);
            continue;
        }
        if (requirement.essential) essentialKeys.push_back(requirement.key);
        else optionalKeys.push_back(requirement.key);

        if (compiler_.enqueue(requirement.key, requirement.priority,
                              requirement.create)) {
            std::lock_guard<std::mutex> lock(mutex_);
            ++counters_.queued;
        }
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        activeOptionalKeys_ = optionalKeys;
    }

    if (!waitForEssential) return true;
    bool allReady = true;
    for (const std::string& key : essentialKeys) {
        if (!compiler_.waitFor(key)) {
            allReady = false;
            std::lock_guard<std::mutex> lock(mutex_);
            ++counters_.essentialFailures;
        }
    }
    return allReady;
}

bool PipelinePrewarmer::isActive(const std::string& sceneName) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return activeScene_ == sceneName;
}

std::string PipelinePrewarmer::activeScene() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return activeScene_;
}

PipelinePrewarmer::Counters PipelinePrewarmer::counters() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return counters_;
}
