#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

#include "src/app/controllers/AgentContext.hpp"
#include "src/server/Value.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"

class SceneServer;
struct AgentRenderRequest;
struct AgentRenderResult;

namespace app {

// Owns the agent command queues and the JSON command dispatch. Transport
// threads park work here; render-thread pumps execute it and wake the waiter.
class AgentController {
public:
    struct AgentResult {
        std::mutex mutex;
        std::condition_variable cv;
        bool done = false;
        std::string response;
    };
    struct AgentTask {
        std::string json;
        std::shared_ptr<AgentResult> result;
    };
    struct AgentBrushTask {
        BrushEntry entry;
        glm::vec3 sweepStart = glm::vec3(0.0f);
        std::shared_ptr<AgentResult> result;
    };

    explicit AgentController(AgentContext context);
    AgentController(const AgentController&) = delete;
    AgentController& operator=(const AgentController&) = delete;

    void installHandlers(SceneServer& server);

    // Transport-thread entry points; self-contained JSON replies, never throw.
    std::string text(const std::string& payload);
    bool render(const AgentRenderRequest& request, AgentRenderResult& out,
                std::string& error);

    // Render-thread pumps: drainTasks from update/updateBoot, processBrushTasks
    // from postSubmit after the frame has been presented.
    void drainTasks();
    void processBrushTasks();

    float fovDegrees() const { return fovDegrees_; }

private:
    bool enqueue(const std::string& payload, std::string& response,
                 int timeoutMs = 30000);
    bool parseRenderRequest(const agentjson::Value& command,
                            AgentRenderRequest& request) const;
    void applyCameraPose(const glm::vec3& position, const glm::quat& orientation);
    void cameraSnapshot(agentjson::Value& out) const;
    std::string execute(const std::string& payload,
                        const std::shared_ptr<AgentResult>& result, bool& deferred);

    AgentContext ctx_;
    std::mutex mutex_;
    std::deque<AgentTask> tasks_;
    std::deque<AgentBrushTask> brushTasks_;
    float fovDegrees_ = 60.0f;
};

} // namespace app
