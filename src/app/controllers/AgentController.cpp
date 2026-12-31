#include "src/app/controllers/AgentController.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include <GLFW/glfw3.h>

#include "src/server/AgentApi.hpp"
#include "src/server/AnimationEditorApi.hpp"
#include "src/server/AgentRenderRequest.hpp"
#include "src/server/AgentRenderResult.hpp"
#include "src/server/SceneServer.hpp"
#include "src/app/scenes/SceneManager.hpp"
#include "src/app/scenes/SceneTab.hpp"
#include "src/app/scenes/SceneTypeRegistry.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/render/gpu/includes/debug/DebugMode.hpp"
#include "src/world/layers/Layer.hpp"
#include "src/ui/input/Brush3dManager.hpp"
#include "src/core/math/Camera.hpp"
#include "src/core/math/Math.hpp"
#include "src/render/scene/world/World.hpp"
#include "src/render/scene/SceneRenderer.hpp"
#include "src/render/passes/sdf/SdfRenderer.hpp"
#include "src/geometry/text/TextObject.hpp"
#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/app/controllers/AgentJsonHelpers.hpp"
#include "src/app/controllers/BrushHistoryEvent.hpp"
#include "src/app/controllers/BrushUndoHistory.hpp"
#include "src/app/controllers/BrushSdfFactory.hpp"

namespace app {

using namespace agent_helpers;
using namespace brush;

AgentController::AgentController(AgentContext context) : ctx_(std::move(context)) {}

void AgentController::installHandlers(SceneServer& server) {
    server.setTextHandler([this](const std::string& payload) { return text(payload); });
    server.setRenderHandler([this](const AgentRenderRequest& request,
                                   AgentRenderResult& out, std::string& error) {
        return render(request, out, error);
    });
    server.setAnimationVideoHandler(
        [this](const std::string& query, std::string& filePath,
               std::string& contentType, std::string& error, int& status) {
            if (!ctx_.animationEditor) {
                status = 503;
                error = "animation editor API unavailable";
                return false;
            }
            return ctx_.animationEditor->resolveVideo(query, filePath, contentType, error, status);
        });
}

// The engine is driven from tools (LLM agents, scripts) over the same web
// server that already streams the chunk ladder:
//
//   GET  /state   -> JSON snapshot (scene, camera, layers, brush)
//   GET  /render  -> one captured frame (PNG/JPEG) with optional camera query
//   WS   text     -> JSON commands, one response per command
//
// Commands mutate the scene only on the render thread: the transport thread
// parks a task in tasks_ and blocks on the result; update()/updateBoot()
// drains the queue. Brush edits additionally park in brushTasks_ and are
// applied from postSubmit(), after the current frame is presented.



bool AgentController::enqueue(const std::string& payload, std::string& response, int timeoutMs) {
    auto result = std::make_shared<AgentResult>();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        tasks_.push_back(AgentTask{payload, result});
    }
    std::unique_lock<std::mutex> lock(result->mutex);
    if (!result->cv.wait_for(lock, std::chrono::milliseconds(std::max(0, timeoutMs)),
                             [&]() { return result->done; })) {
        response = agentErrorJson("timed out waiting for the render thread (is the app loading?)");
        return false;
    }
    response = result->response;
    return true;
}

void AgentController::drainTasks() {
    for (;;) {
        AgentTask task;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (tasks_.empty()) break;
            task = std::move(tasks_.front());
            tasks_.pop_front();
        }
        bool deferred = false;
        std::string response;
        try {
            response = execute(task.json, task.result, deferred);
        } catch (const std::exception& e) {
            response = agentErrorJson(std::string("command failed: ") + e.what());
        } catch (...) {
            response = agentErrorJson("command failed with an unknown error");
        }
        if (deferred) continue;
        {
            std::lock_guard<std::mutex> lock(task.result->mutex);
            task.result->response = std::move(response);
            task.result->done = true;
        }
        task.result->cv.notify_all();
    }
}

void AgentController::processBrushTasks() {
    for (;;) {
        AgentBrushTask task;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (brushTasks_.empty()) break;
            task = std::move(brushTasks_.front());
            brushTasks_.pop_front();
        }

        agentjson::Value out = agentjson::Value::object();
        out["ok"] = agentjson::Value(false);
        std::string error;
        if (!ctx_.world || !ctx_.sceneRenderer) {
            error = "no active scene";
        } else if (ctx_.useRemote) {
            error = "the active scene is remote; the server owns its octree";
        } else if (ctx_.contentLoading()) {
            error = "scene content is loading; retry after contentReady";
        } else {
            const Layer::Id layer = task.entry.targetLayer;
            Layer* layerPtr = ctx_.world->activeScene().findLayer(layer);
            Octree* tree = layerPtr ? layerPtr->octree() : nullptr;
            if (!tree) {
                error = "target layer has no octree";
            } else {
                ctx_.brushUndo.ensureBase(layer, *tree);
                app::BrushHistoryEvent event;
                event.entry = task.entry;
                event.sweepStart = task.sweepStart;
                event.timestamp = glfwGetTime();
                computeBrushBounds(task.entry, task.sweepStart,
                                   event.boundsCenter, event.boundsRadius);
                ctx_.brushUndo.record(layer, event);
                ctx_.applyBrushEvent(task.entry, task.sweepStart, layer);
                ctx_.dispatchAllEvents();
                // postSubmit is after this frame's submit; the raymarch table
                // upload must wait for the next frame slot's fence wait in
                // update(). applyBrushEvent() already marks the table
                // dirty; the immediate timestamp bypasses the debounce so the
                // very next recorded frame contains the stroke.
                ctx_.raymarchDirty = true;
                ctx_.raymarchDirtyTime = 1.0f;
                out["ok"] = agentjson::Value(true);
                out["layer"] = agentjson::Value(static_cast<double>(layer));
                out["brushMode"] = agentjson::Value(static_cast<double>(task.entry.brushMode));
                out["position"] = agentVec3(task.entry.translate);
                out["sweepStart"] = agentVec3(task.sweepStart);
            }
        }
        if (!error.empty()) out["error"] = agentjson::Value(error);

        {
            std::lock_guard<std::mutex> lock(task.result->mutex);
            task.result->response = agentjson::dump(out);
            task.result->done = true;
        }
        task.result->cv.notify_all();
    }
}

std::string AgentController::text(const std::string& payload) {
    std::string parseError;
    const agentjson::Value command = agentjson::parse(payload, parseError);
    if (!parseError.empty() || !command.isObject())
        return agentErrorJson(parseError.empty() ? "command must be a JSON object" : parseError);

    // Animation Graph Editor transport bridge. Project/registry/validation
    // commands are pure CPU and can answer directly on this transport thread;
    // render status/cancel use the mutex-protected snapshot in
    // AnimationEditorApi so polling keeps working while the offline render
    // loop bypasses update()/drainTasks(). Only render.start is marshalled onto
    // the render thread (it calls AnimationStudioController).
    {
        const std::string animCmd = command.getString("cmd");
        if (animCmd.rfind("animation.", 0) == 0) {
            if (!ctx_.animationEditor) {
                return agentErrorJson("animation editor API unavailable (start the app with --serve)");
            }
            if (animCmd == "animation.render.start") {
                if (ctx_.animationEditor->isRenderBusy())
                    return agentErrorJson("a render is already in progress");
                std::string response;
                if (!enqueue(payload, response)) return response;
                return response;
            }
            return ctx_.animationEditor->handleText(payload);
        }
    }

    if (command.getString("cmd") == "render") {
        // The render-thread half applies the camera override (if any); the
        // actual capture is queued by this transport thread afterwards, so the
        // camera is guaranteed to be current.
        std::string ack;
        if (!enqueue(payload, ack, 15000)) return ack;
        {
            std::string ackError;
            const agentjson::Value ackValue = agentjson::parse(ack, ackError);
            if (!ackError.empty() || !ackValue.getBool("ok", false)) return ack;
        }
        AgentRenderRequest request;
        if (!parseRenderRequest(command, request))
            return agentjson::dump(agentErrorResult(command, "invalid render request"));
        AgentRenderResult result;
        std::string error;
        if (!ctx_.captureFrame(request, result, error))
            return agentjson::dump(agentErrorResult(command, error));
        agentjson::Value out = agentOkResult(command);
        out["cmd"] = agentjson::Value("render");
        out["width"] = agentjson::Value(static_cast<double>(result.width));
        out["height"] = agentjson::Value(static_cast<double>(result.height));
        out["mime"] = agentjson::Value(result.contentType);
        out["image_base64"] = agentjson::Value(agentjson::base64Encode(result.bytes));
        return agentjson::dump(out);
    }

    std::string response;
    enqueue(payload, response);
    return response;
}

bool AgentController::parseRenderRequest(const agentjson::Value& command,
                                    AgentRenderRequest& request) const {
    request.format = agentLower(command.getString("format", "png"));
    if (request.format == "jpg" || request.format == "jpeg") request.format = "jpeg";
    else request.format = "png";
    request.includeUi = agentBoolish(command.find("ui"),
                                     agentBoolish(command.find("includeUi"), false));

    const agentjson::Value* cameraOverride = command.find("camera");
    const agentjson::Value& source =
        (cameraOverride && cameraOverride->isObject()) ? *cameraOverride : command;

    const agentjson::Value* position = source.find("position");
    if (!position) position = source.find("pos");
    if (position) {
        glm::vec3 v;
        if (!agentReadVec3(position, v)) return false;
        request.position[0] = v.x;
        request.position[1] = v.y;
        request.position[2] = v.z;
        request.hasPosition = true;
    }
    const agentjson::Value* orientation = source.find("orientation");
    if (!orientation) orientation = source.find("quat");
    if (orientation) {
        if (!orientation->isArray() || orientation->items().size() < 4) return false;
        for (int i = 0; i < 4; ++i) {
            if (!orientation->items()[i].isNumber()) return false;
            request.orientation[i] = static_cast<float>(orientation->items()[i].asNumber());
        }
        request.hasOrientation = true;
    }
    const agentjson::Value* target = source.find("target");
    if (target) {
        glm::vec3 v;
        if (!agentReadVec3(target, v)) return false;
        request.target[0] = v.x;
        request.target[1] = v.y;
        request.target[2] = v.z;
        request.hasTarget = true;
    }
    const agentjson::Value* up = source.find("up");
    if (up) {
        glm::vec3 v;
        if (!agentReadVec3(up, v)) return false;
        request.up[0] = v.x;
        request.up[1] = v.y;
        request.up[2] = v.z;
        request.hasUp = true;
    }
    const agentjson::Value* fov = source.find("fov");
    if (!fov) fov = command.find("fov");
    if (fov) {
        if (!fov->isNumber()) return false;
        request.fov = static_cast<float>(fov->asNumber());
        request.hasFov = true;
    }
    return true;
}

bool AgentController::render(const AgentRenderRequest& request, AgentRenderResult& out,
                        std::string& error) {
    // Apply the optional camera override on the render thread first. Sending
    // this as a normal queued command keeps the same FIFO ordering as WS
    // camera commands: /render always captures the pose the agent just set.
    agentjson::Value prep = agentjson::Value::object();
    prep["cmd"] = agentjson::Value("render");
    if (request.hasPosition) {
        agentjson::Value v = agentjson::Value::array();
        for (float f : request.position) v.push(agentjson::Value(f));
        prep["position"] = v;
    }
    if (request.hasOrientation) {
        agentjson::Value v = agentjson::Value::array();
        for (float f : request.orientation) v.push(agentjson::Value(f));
        prep["orientation"] = v;
    }
    if (request.hasTarget) {
        agentjson::Value v = agentjson::Value::array();
        for (float f : request.target) v.push(agentjson::Value(f));
        prep["target"] = v;
    }
    if (request.hasUp) {
        agentjson::Value v = agentjson::Value::array();
        for (float f : request.up) v.push(agentjson::Value(f));
        prep["up"] = v;
    }
    if (request.hasFov) prep["fov"] = agentjson::Value(request.fov);

    std::string ack;
    if (!enqueue(agentjson::dump(prep), ack, 15000)) {
        error = ack;
        return false;
    }
    {
        std::string ackError;
        const agentjson::Value ackValue = agentjson::parse(ack, ackError);
        if (!ackError.empty() || !ackValue.getBool("ok", false)) {
            error = ackValue.getString("error", ack);
            return false;
        }
    }
    return ctx_.captureFrame(request, out, error);
}

void AgentController::applyCameraPose(const glm::vec3& position, const glm::quat& orientation) {
    glm::quat q = orientation;
    if (!(glm::length(q) > 1.0e-6f)) q = glm::quat(1, 0, 0, 0);
    q = glm::normalize(q);
    ctx_.camera.setPose(position, q);
    // Keep the active tab's stored camera in sync so switching tabs away and
    // back does not restore the pre-agent pose.
    if (ctx_.sceneManager) ctx_.sceneManager->activeCamera().setPose(position, q);
}

void AgentController::cameraSnapshot(agentjson::Value& out) const {
    out["position"] = agentVec3(ctx_.camera.getPosition());
    out["orientation"] = agentQuat(ctx_.camera.getOrientation());
    out["forward"] = agentVec3(ctx_.camera.getForward());
    out["up"] = agentVec3(ctx_.camera.getUp());
    out["fov"] = agentjson::Value(fovDegrees_);
    out["nearPlane"] = agentjson::Value(ctx_.settings.nearPlane);
    out["farPlane"] = agentjson::Value(ctx_.settings.farPlane);
}

std::string AgentController::execute(const std::string& payload,
                                       const std::shared_ptr<AgentResult>& result,
                                       bool& deferred) {
    deferred = false;
    std::string parseError;
    const agentjson::Value command = agentjson::parse(payload, parseError);
    if (!parseError.empty() || !command.isObject())
        return agentErrorJson(parseError.empty() ? "command must be a JSON object" : parseError);

    const std::string name = command.getString("cmd");
    if (name.empty()) return agentErrorJson("missing cmd");
    if (name.rfind("animation.", 0) == 0) {
        if (!ctx_.animationEditor) return agentErrorJson("animation editor API unavailable");
        return ctx_.animationEditor->handleText(payload);
    }
    auto error = [&](const std::string& message) {
        return agentjson::dump(agentErrorResult(command, message));
    };

    agentjson::Value out = agentOkResult(command);
    out["cmd"] = agentjson::Value(name);

    // Applies the common camera fields (position/pos, orientation/quat, yaw/
    // pitch/roll, target/up, fov) from an object. Returns an error string.
    auto applyCameraObject = [&](const agentjson::Value& src) -> std::string {
        glm::vec3 position = ctx_.camera.getPosition();
        glm::quat orientation = ctx_.camera.getOrientation();
        bool changed = false;

        const agentjson::Value* pos = src.find("position");
        if (!pos) pos = src.find("pos");
        if (pos) {
            if (!agentReadVec3(pos, position)) return "position must be [x,y,z]";
            changed = true;
        }
        const agentjson::Value* quat = src.find("orientation");
        if (!quat) quat = src.find("quat");
        if (quat) {
            if (!agentReadQuat(quat, orientation)) return "orientation must be [x,y,z,w]";
            changed = true;
        }
        const agentjson::Value* yaw = src.find("yaw");
        const agentjson::Value* pitch = src.find("pitch");
        const agentjson::Value* roll = src.find("roll");
        if (yaw || pitch || roll) {
            const float y = yaw ? static_cast<float>(yaw->asNumber(0.0)) : 0.0f;
            const float p = pitch ? static_cast<float>(pitch->asNumber(0.0)) : 0.0f;
            const float r = roll ? static_cast<float>(roll->asNumber(0.0)) : 0.0f;
            orientation = Math::eulerToQuat(y, p, r);
            changed = true;
        }
        const agentjson::Value* target = src.find("target");
        if (target) {
            glm::vec3 t;
            if (!agentReadVec3(target, t)) return "target must be [x,y,z]";
            glm::vec3 up(0.0f, 1.0f, 0.0f);
            if (const agentjson::Value* upValue = src.find("up")) {
                if (!agentReadVec3(upValue, up)) return "up must be [x,y,z]";
            }
            orientation = agentLookAtQuat(position, t, up);
            changed = true;
        }
        if (const agentjson::Value* fov = src.find("fov")) {
            if (!fov->isNumber()) return "fov must be a number";
            fovDegrees_ = glm::clamp(static_cast<float>(fov->asNumber()), 10.0f, 150.0f);
            changed = true;
        }
        if (changed) applyCameraPose(position, orientation);
        return {};
    };

    auto layerById = [&](int id) -> Layer* {
        if (!ctx_.world) return nullptr;
        return ctx_.world->activeScene().findLayer(static_cast<Layer::Id>(id));
    };

    auto editableError = [&]() -> std::string {
        if (!ctx_.world || !ctx_.sceneRenderer) return "no active renderable scene";
        if (ctx_.useRemote) return "the active scene is remote; the server owns its octree";
        if (ctx_.contentLoading()) return "scene content is loading; retry when contentReady is true";
        return {};
    };

    auto sceneState = [&]() -> agentjson::Value {
        agentjson::Value scene = agentjson::Value::object();
        scene["tabCount"] = agentjson::Value(static_cast<double>(ctx_.sceneManager ? ctx_.sceneManager->tabCount() : 0));
        scene["activeIndex"] = agentjson::Value(static_cast<double>(ctx_.sceneManager ? ctx_.sceneManager->activeIndex() : 0));
        scene["contentReady"] = agentjson::Value(ctx_.sceneManager ? ctx_.sceneManager->contentReady() : false);
        scene["contentLoading"] = agentjson::Value(ctx_.sceneManager ? ctx_.sceneManager->contentLoading() : false);
        scene["contentBusy"] = agentjson::Value(ctx_.sceneManager ? ctx_.sceneManager->contentBusy() : false);
        scene["remote"] = agentjson::Value(ctx_.useRemote);
        if (ctx_.sceneManager) {
            const scene::SceneTab& tab = ctx_.sceneManager->activeTab();
            scene["type"] = agentjson::Value(tab.typeId());
            scene["name"] = agentjson::Value(tab.name());
            scene["path"] = agentjson::Value(tab.sourcePath());
            if (const auto& document = tab.document();
                document && !document->displayName.empty()) {
                scene["typeName"] = agentjson::Value(document->displayName);
            } else if (const scene::SceneType* type = ctx_.sceneManager->activeType()) {
                scene["typeName"] = agentjson::Value(type->displayName);
            }
            scene["contentError"] = agentjson::Value(ctx_.sceneManager->contentError());
            scene["contentPath"] = agentjson::Value(ctx_.sceneManager->contentPath());
        }
        if (ctx_.world) {
            scene["layerCount"] = agentjson::Value(static_cast<double>(ctx_.world->activeScene().layerCount()));
        }
        return scene;
    };

    auto layersArray = [&]() -> agentjson::Value {
        agentjson::Value layers = agentjson::Value::array();
        if (!ctx_.world) return layers;
        Scene& scene = ctx_.world->activeScene();
        for (size_t i = 0; i < scene.layerCount(); ++i) {
            if (const Layer* layer = scene.layerAt(i))
                layers.push(agentLayerJson(*layer, i, ctx_.sceneRenderer));
        }
        return layers;
    };

    auto brushState = [&]() -> agentjson::Value {
        agentjson::Value brush = agentjson::Value::object();
        brush["selectedIndex"] = agentjson::Value(static_cast<double>(ctx_.brushManager.getSelectedIndex()));
        brush["count"] = agentjson::Value(static_cast<double>(ctx_.brushManager.entries.size()));
        agentjson::Value entries = agentjson::Value::array();
        for (size_t i = 0; i < ctx_.brushManager.entries.size(); ++i)
            entries.push(agentBrushJson(ctx_.brushManager.entries[i], static_cast<int>(i),
                                        static_cast<int>(i) == ctx_.brushManager.getSelectedIndex()));
        brush["entries"] = entries;
        return brush;
    };

    auto textState = [&]() -> agentjson::Value {
        agentjson::Value t = agentjson::Value::object();
        if (!ctx_.sceneRenderer || !ctx_.sceneRenderer->sdfRenderer) return t;
        const text::TextObject& object = ctx_.sceneRenderer->sdfRenderer->textObject();
        const text::TextObject::Config& cfg = object.config();
        const text::TextStats& st = object.stats();
        t["enabled"] = agentjson::Value(cfg.enabled);
        t["text"] = agentjson::Value(cfg.text);
        t["font"] = agentjson::Value(cfg.fontPath);
        t["height"] = agentjson::Value(cfg.heightMeters);
        t["width"] = agentjson::Value(cfg.widthMeters);
        t["depth"] = agentjson::Value(cfg.depthMeters);
        t["letterSpacing"] = agentjson::Value(cfg.letterSpacingEm);
        t["wordSpacing"] = agentjson::Value(cfg.wordSpacingEm);
        t["lineSpacing"] = agentjson::Value(cfg.lineSpacing);
        t["position"] = agentVec3(cfg.position);
        t["rotation"] = agentVec3(glm::degrees(cfg.rotation));
        t["scale"] = agentjson::Value(cfg.scale);
        t["color"] = agentVec3(glm::vec3(cfg.color));
        t["roughness"] = agentjson::Value(cfg.roughness);
        t["metallic"] = agentjson::Value(cfg.metallic);
        t["emission"] = agentjson::Value(cfg.emissionIntensity);
        t["glyphs"] = agentjson::Value(static_cast<unsigned>(st.glyphCount));
        t["uniqueGlyphs"] = agentjson::Value(static_cast<unsigned>(st.uniqueGlyphCount));
        t["pixelsPerEm"] = agentjson::Value(static_cast<unsigned>(st.pixelsPerEm));
        t["atlasWidth"] = agentjson::Value(static_cast<unsigned>(st.atlasWidth));
        t["atlasHeight"] = agentjson::Value(static_cast<unsigned>(st.atlasHeight));
        t["boundsWidth"] = agentjson::Value(st.widthMeters);
        t["boundsHeight"] = agentjson::Value(st.heightMeters);
        t["xStretch"] = agentjson::Value(st.xStretch);
        t["error"] = agentjson::Value(object.error());
        return t;
    };

    auto deferBrush = [&](const BrushEntry& entry, const glm::vec3& sweepStart) -> std::string {
        if (!result) return "internal error: no deferred result slot";
        AgentBrushTask task;
        task.entry = entry;
        task.sweepStart = sweepStart;
        task.result = result;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            brushTasks_.push_back(std::move(task));
        }
        deferred = true;
        return {};
    };

    if (name == "ping") {
        out["pong"] = agentjson::Value(true);
        return agentjson::dump(out);
    }

    if (name == "capabilities" || name == "help") {
        static const char* kCommands[] = {
            "state", "ping", "capabilities",
            "camera.get", "camera.set", "camera.lookAt", "camera.translate",
            "camera.rotate", "camera.fov",
            "scene.info", "scene.list", "scene.types", "scene.switch", "scene.close",
            "scene.load", "scene.generate", "scene.new", "scene.save",
            "layers.list", "layer.add", "layer.remove", "layer.setEnabled",
            "layer.rename", "layer.setRenderer", "layer.setImpostorEnabled",
            "brush.list", "brush.add", "brush.select", "brush.set", "brush.apply",
            "brush.stroke", "brush.undo", "brush.clearHistory",
            "mixer.set", "mixer.list",
            "debug.set", "debug.list",
            "text.state", "text.set", "text.clear",
            "vehicle.scenario",
            "render",
        };
        agentjson::Value commands = agentjson::Value::array();
        for (const char* cmd : kCommands) commands.push(agentjson::Value(cmd));
        out["commands"] = commands;
        out["http"] = agentjson::Value("/state, /render[?format=png|jpg&pos=x,y,z&target=x,y,z&fov=60&ui=0]");
        out["scene"] = sceneState();
        agentjson::Value cam = agentjson::Value::object();
        cameraSnapshot(cam);
        out["camera"] = cam;
        out["brush"] = brushState();
        return agentjson::dump(out);
    }

    if (name == "state" || name == "scene.info") {
        out["app"] = agentjson::Value("vulkan-engine");
        out["scene"] = sceneState();
        agentjson::Value cam = agentjson::Value::object();
        cameraSnapshot(cam);
        out["camera"] = cam;
        out["layers"] = layersArray();
        out["brush"] = brushState();
        out["render"] = agentjson::Value::object();
        int width = 0, height = 0;
        bool captureAvailable = false;
        ctx_.renderInfo(width, height, captureAvailable);
        out["render"]["width"] = agentjson::Value(static_cast<double>(width));
        out["render"]["height"] = agentjson::Value(static_cast<double>(height));
        out["render"]["captureAvailable"] = agentjson::Value(captureAvailable);
        out["text"] = textState();
        return agentjson::dump(out);
    }

    // ── Font-to-SDF text ─────────────────────────────────────────────────
    if (name == "text.state") {
        out["text"] = textState();
        return agentjson::dump(out);
    }
    if (name == "text.clear") {
        if (!ctx_.sceneRenderer || !ctx_.sceneRenderer->sdfRenderer)
            return error("no active SDF renderer");
        text::TextObject::Config& cfg =
            ctx_.sceneRenderer->sdfRenderer->textObject().config();
        cfg.text.clear();
        ctx_.sceneRenderer->sdfRenderer->applyText();
        out["text"] = textState();
        return agentjson::dump(out);
    }
    if (name == "text.set") {
        if (!ctx_.sceneRenderer || !ctx_.sceneRenderer->sdfRenderer)
            return error("no active SDF renderer");
        auto& object = ctx_.sceneRenderer->sdfRenderer->textObject();
        text::TextObject::Config& cfg = object.config();
        bool changed = false;
        if (const auto* v = command.find("enabled")) {
            if (!v->isBool()) return error("enabled must be a boolean");
            cfg.enabled = v->asBool();
            changed = true;
        }
        if (const auto* v = command.find("text")) {
            if (!v->isString()) return error("text must be a string");
            cfg.text = v->asString();
            cfg.enabled = true;
            changed = true;
        }
        const auto* font = command.find("font");
        if (!font) font = command.find("fontPath");
        if (font) {
            if (!font->isString()) return error("font must be a string path");
            cfg.fontPath = font->asString();
            changed = true;
        }
        if (command.getBool("reloadFont", false)) {
            object.reloadFont();
            changed = true;
        }
        const auto* height = command.find("height");
        if (height) {
            if (!height->isNumber()) return error("height must be a number (metres)");
            cfg.heightMeters = std::clamp(static_cast<float>(height->asNumber()), 0.01f, 100.0f);
            changed = true;
        }
        const auto* width = command.find("width");
        if (width) {
            if (!width->isNumber()) return error("width must be a number (metres, 0 = auto)");
            cfg.widthMeters = std::clamp(static_cast<float>(width->asNumber()), 0.0f, 100.0f);
            changed = true;
        }
        const auto* depth = command.find("depth");
        if (depth) {
            if (!depth->isNumber()) return error("depth must be a number (metres)");
            cfg.depthMeters = std::clamp(static_cast<float>(depth->asNumber()), 0.001f, 10.0f);
            changed = true;
        }
        const auto* spacing = command.find("letterSpacing");
        if (spacing) {
            cfg.letterSpacingEm = static_cast<float>(spacing->asNumber());
            changed = true;
        }
        const auto* wordSpacing = command.find("wordSpacing");
        if (wordSpacing) {
            cfg.wordSpacingEm = static_cast<float>(wordSpacing->asNumber());
            changed = true;
        }
        const auto* lineSpacing = command.find("lineSpacing");
        if (lineSpacing) {
            cfg.lineSpacing = std::clamp(static_cast<float>(lineSpacing->asNumber()), 0.5f, 3.0f);
            changed = true;
        }
        const auto* position = command.find("position");
        if (position) {
            if (!agentReadVec3(position, cfg.position)) return error("position must be [x,y,z]");
            changed = true;
        }
        const auto* rotation = command.find("rotation");
        if (rotation) {
            glm::vec3 degrees;
            if (!agentReadVec3(rotation, degrees)) return error("rotation must be [x,y,z] degrees");
            cfg.rotation = glm::radians(degrees);
            changed = true;
        }
        const auto* scale = command.find("scale");
        if (scale) {
            cfg.scale = std::clamp(static_cast<float>(scale->asNumber()), 0.01f, 100.0f);
            changed = true;
        }
        const auto* color = command.find("color");
        if (color) {
            if (!color->isArray() || color->items().size() < 3)
                return error("color must be [r,g,b] or [r,g,b,a]");
            cfg.color = glm::vec4(
                static_cast<float>(color->items()[0].asNumber()),
                static_cast<float>(color->items()[1].asNumber()),
                static_cast<float>(color->items()[2].asNumber()),
                color->items().size() > 3 ? static_cast<float>(color->items()[3].asNumber()) : 1.0f);
            changed = true;
        }
        const auto* roughness = command.find("roughness");
        if (roughness) {
            cfg.roughness = std::clamp(static_cast<float>(roughness->asNumber()), 0.0f, 1.0f);
            changed = true;
        }
        const auto* metallic = command.find("metallic");
        if (metallic) {
            cfg.metallic = std::clamp(static_cast<float>(metallic->asNumber()), 0.0f, 1.0f);
            changed = true;
        }
        const auto* emission = command.find("emission");
        if (emission) {
            cfg.emissionIntensity = std::max(0.0f, static_cast<float>(emission->asNumber()));
            changed = true;
        }
        if (changed) ctx_.sceneRenderer->sdfRenderer->applyText();
        out["text"] = textState();
        return agentjson::dump(out);
    }

    // ── Camera ────────────────────────────────────────────────────────────
    if (name == "camera.get") {
        agentjson::Value cam = agentjson::Value::object();
        cameraSnapshot(cam);
        out["camera"] = cam;
        return agentjson::dump(out);
    }
    if (name == "camera.set" || name == "camera.lookAt") {
        if (name == "camera.lookAt" && !command.find("target"))
            return error("camera.lookAt requires target [x,y,z]");
        const std::string e = applyCameraObject(command);
        if (!e.empty()) return error(e);
        agentjson::Value cam = agentjson::Value::object();
        cameraSnapshot(cam);
        out["camera"] = cam;
        return agentjson::dump(out);
    }
    if (name == "camera.translate") {
        glm::vec3 delta;
        if (!agentReadVec3(command.find("delta"), delta)) return error("delta must be [x,y,z]");
        ctx_.camera.translate(delta);
        applyCameraPose(ctx_.camera.getPosition(), ctx_.camera.getOrientation());
        agentjson::Value cam = agentjson::Value::object();
        cameraSnapshot(cam);
        out["camera"] = cam;
        return agentjson::dump(out);
    }
    if (name == "camera.rotate") {
        const float yaw = static_cast<float>(command.getNumber("yaw", 0.0));
        const float pitch = static_cast<float>(command.getNumber("pitch", 0.0));
        const float roll = static_cast<float>(command.getNumber("roll", 0.0));
        ctx_.camera.rotateEuler(yaw, pitch, roll);
        applyCameraPose(ctx_.camera.getPosition(), ctx_.camera.getOrientation());
        agentjson::Value cam = agentjson::Value::object();
        cameraSnapshot(cam);
        out["camera"] = cam;
        return agentjson::dump(out);
    }
    if (name == "camera.fov") {
        const agentjson::Value* fov = command.find("fov");
        if (!fov || !fov->isNumber()) return error("fov must be a number");
        fovDegrees_ = glm::clamp(static_cast<float>(fov->asNumber()), 10.0f, 150.0f);
        out["fov"] = agentjson::Value(fovDegrees_);
        return agentjson::dump(out);
    }

    // ── Scene documents ───────────────────────────────────────────────────
    if (name == "scene.list") {
        agentjson::Value tabs = agentjson::Value::array();
        if (ctx_.sceneManager) {
            for (size_t i = 0; i < ctx_.sceneManager->tabCount(); ++i) {
                const scene::SceneTab* tab = ctx_.sceneManager->tabAt(i);
                if (!tab) continue;
                agentjson::Value entry = agentjson::Value::object();
                entry["index"] = agentjson::Value(static_cast<double>(i));
                entry["type"] = agentjson::Value(tab->typeId());
                entry["name"] = agentjson::Value(tab->name());
                entry["path"] = agentjson::Value(tab->sourcePath());
                entry["active"] = agentjson::Value(i == ctx_.sceneManager->activeIndex());
                entry["contentReady"] = agentjson::Value(tab->contentReady());
                tabs.push(entry);
            }
        }
        out["tabs"] = tabs;
        return agentjson::dump(out);
    }
    if (name == "scene.types") {
        agentjson::Value types = agentjson::Value::array();
        for (const scene::SceneType& type : ctx_.sceneTypes.all()) {
            agentjson::Value entry = agentjson::Value::object();
            entry["id"] = agentjson::Value(type.id);
            entry["name"] = agentjson::Value(type.displayName);
            entry["testShapePicker"] = agentjson::Value(type.testShapePicker);
            entry["musicReactive"] = agentjson::Value(type.musicReactive);
            entry["editable"] = agentjson::Value(type.editable);
            types.push(entry);
        }
        out["types"] = types;
        return agentjson::dump(out);
    }
    if (name == "scene.switch") {
        if (!ctx_.sceneManager) return error("no scene manager");
        const int index = command.getInt("index", -1);
        if (index < 0 || static_cast<size_t>(index) >= ctx_.sceneManager->tabCount())
            return error("index out of range");
        ctx_.sceneManager->requestSwitch(static_cast<size_t>(index));
        out["index"] = agentjson::Value(index);
        out["requested"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "scene.close") {
        if (!ctx_.sceneManager) return error("no scene manager");
        const int index = command.getInt("index", -1);
        if (index < 0 || static_cast<size_t>(index) >= ctx_.sceneManager->tabCount())
            return error("index out of range");
        if (ctx_.sceneManager->tabCount() <= 1) return error("cannot close the only scene");
        ctx_.sceneManager->requestClose(static_cast<size_t>(index));
        out["index"] = agentjson::Value(index);
        out["requested"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "scene.load") {
        if (!ctx_.sceneManager) return error("no scene manager");
        if (ctx_.sceneManager->contentLoading() || ctx_.sceneManager->contentBusy())
            return error("scene content is busy; retry when contentLoading is false");
        const std::string path = command.getString("path");
        if (path.empty()) return error("path is required");
        ctx_.sceneManager->requestLoadFile(path);
        out["path"] = agentjson::Value(path);
        out["requested"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "scene.generate" || name == "scene.new") {
        if (!ctx_.sceneManager) return error("no scene manager");
        if (ctx_.sceneManager->contentLoading() || ctx_.sceneManager->contentBusy())
            return error("scene content is busy; retry when contentLoading is false");
        const std::string typeId = command.getString("type", scene::kMainType);
        if (!ctx_.sceneTypes.find(typeId)) return error("unknown scene type: " + typeId);
        scene::LoadOptions options;
        const int shape = command.getInt("shape", static_cast<int>(ctx_.selectedTestShape));
        if (shape >= 0 && shape < static_cast<int>(TestShape::Count))
            options.testShape = static_cast<TestShape>(shape);
        if (const auto* text = command.find("text")) {
            if (!text->isObject()) return error("text must be an object");
            TestTextConfig config = ctx_.testTextConfig;
            config.character = text->getString("character", config.character);
            const std::string font = text->getString("font",
                text->getString("fontPath", config.fontPath));
            if (!font.empty()) config.fontPath = font;
            config.heightMeters = static_cast<float>(
                text->getNumber("height", config.heightMeters));
            config.widthMeters = static_cast<float>(
                text->getNumber("width", config.widthMeters));
            config.depthMeters = static_cast<float>(
                text->getNumber("depth", config.depthMeters));
            ctx_.testTextConfig = config;
        }
        options.testText = ctx_.testTextConfig;
        options.keepCamera = command.getBool("keepCamera", false);
        if (name == "scene.new")
            ctx_.sceneManager->requestNewTab(typeId, options, true);
        else
            ctx_.sceneManager->requestGenerate(typeId, options);
        out["type"] = agentjson::Value(typeId);
        out["requested"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "scene.save") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        const std::string path = command.getString("path");
        if (path.empty()) return error("path is required");
        if (std::filesystem::path(path).extension() ==
            settingsDocumentKindExtension(SettingsDocumentKind::Scene)) {
            if (!ctx_.sceneManager) return error("no scene manager");
            const auto& document = ctx_.sceneManager->activeTab().document();
            if (!document) {
                return error("active tab has no .vkscene document; use a .scene path for an editable binary snapshot");
            }
            SceneDocument copy = *document;
            std::string saveError;
            if (!copy.saveToFile(path, &saveError))
                return error("scene document save failed: " + saveError);
            out["path"] = agentjson::Value(path);
            out["saved"] = agentjson::Value(true);
            return agentjson::dump(out);
        }
        auto* local = dynamic_cast<LocalScene*>(&ctx_.world->activeScene());
        if (!local) return error("only a local scene can be saved");
        if (ctx_.surfaceEffectStoreDocument)
            local->setSurfaceEffectDocument(ctx_.surfaceEffectStoreDocument());
        local->save(path, &ctx_.settings);
        std::error_code ec;
        if (!std::filesystem::exists(path, ec))
            return error("save did not produce " + path);
        out["path"] = agentjson::Value(path);
        out["saved"] = agentjson::Value(true);
        return agentjson::dump(out);
    }

    // ── Layers ────────────────────────────────────────────────────────────
    if (name == "layers.list" || name == "layer.list") {
        out["layers"] = layersArray();
        return agentjson::dump(out);
    }
    if (name == "layer.add") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        const std::string rendererName = agentLower(command.getString("renderer", "solid"));
        LayerRendererType rendererType = LayerRendererType::Solid;
        if (rendererName == "solid") rendererType = LayerRendererType::Solid;
        else if (rendererName == "water") rendererType = LayerRendererType::Water;
        else if (rendererName == "video") rendererType = LayerRendererType::Video;
        else return error("renderer must be solid, water or video");
        Scene& scene = ctx_.world->activeScene();
        const std::string layerName = command.getString("name", "Layer");
        Layer* added = scene.addLayer(layerName, rendererType);
        if (!added) return error("failed to add layer");
        ctx_.sceneRenderer->ensureLayerStates(static_cast<size_t>(added->id()) + 1);
        ctx_.syncLayers();
        out["layer"] = agentLayerJson(*added, scene.layerCount() - 1, ctx_.sceneRenderer);
        return agentjson::dump(out);
    }
    if (name == "layer.remove") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        const int id = command.getInt("id", -1);
        Layer* layer = layerById(id);
        if (!layer) return error("unknown layer id");
        if (layer->isGlobal()) return error("global layers are owned by the app");
        if (ctx_.world->activeScene().layerCount() <= 1) return error("cannot remove the only layer");
        const Layer::Id removedId = layer->id();
        ctx_.sceneRenderer->removeAllLayerMeshes(removedId);
        if (!ctx_.world->activeScene().removeLayer(*layer)) return error("failed to remove layer");
        ctx_.syncLayers();
        out["id"] = agentjson::Value(static_cast<double>(removedId));
        out["removed"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "debug.list") {
        agentjson::Value modes = agentjson::Value::array();
        for (int i = 0; i < static_cast<int>(DebugMode::Count); ++i) {
            agentjson::Value entry = agentjson::Value::object();
            entry["index"] = agentjson::Value(static_cast<double>(i));
            entry["name"] = agentjson::Value(kDebugModeNames[i]);
            modes.push(entry);
        }
        out["modes"] = modes;
        return agentjson::dump(out);
    }
    if (name == "debug.set") {
        const int mode = command.getInt("mode", 0);
        if (mode < 0 || mode >= static_cast<int>(DebugMode::Count))
            return error("unknown debug mode index");
        ctx_.settings.debugMode = mode;
        out["mode"] = agentjson::Value(static_cast<double>(mode));
        out["name"] = agentjson::Value(kDebugModeNames[mode]);
        return agentjson::dump(out);
    }
    if (name == "layer.setEnabled") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        const int id = command.getInt("id", -1);
        Layer* layer = layerById(id);
        if (!layer) return error("unknown layer id");
        const bool enabled = agentBoolish(command.find("enabled"), true);
        // Impostor-backed layers are raymarched and have no chunk meshes to
        // free/repopulate; their gate changes only the real/billboard mode.
        const bool impostorBacked = layer->impostor() != nullptr;
        if (!enabled) {
            if (!impostorBacked) ctx_.sceneRenderer->removeAllLayerMeshes(layer->id());
            layer->setEnabled(false);
        } else {
            layer->setEnabled(true);
            if (!impostorBacked) ctx_.repopulateLayer(layer->id());
        }
        // Global tree layers are raymarched: their table membership depends on
        // enabled/impostor state, so force the next revision.
        if (layer->isGlobal()) {
            ctx_.markRaymarchWorldDirty();
            ctx_.raymarchDirty = true;
            ctx_.raymarchDirtyTime = 1.0f;
        }
        out["id"] = agentjson::Value(static_cast<double>(layer->id()));
        out["enabled"] = agentjson::Value(enabled);
        return agentjson::dump(out);
    }
    if (name == "layer.setImpostorEnabled") {
        const int id = command.getInt("id", -1);
        Layer* layer = layerById(id);
        if (!layer) return error("unknown layer id");
        if (!layer->impostor()) return error("layer has no impostor asset");
        const bool enabled = agentBoolish(command.find("enabled"), true);
        layer->setImpostorEnabled(enabled);
        ctx_.refreshTreeImpostorAssets();
        out["id"] = agentjson::Value(static_cast<double>(layer->id()));
        out["impostorEnabled"] = agentjson::Value(enabled);
        return agentjson::dump(out);
    }
    if (name == "layer.rename") {
        const int id = command.getInt("id", -1);
        Layer* layer = layerById(id);
        if (!layer) return error("unknown layer id");
        const std::string newName = command.getString("name");
        if (newName.empty()) return error("name is required");
        layer->setName(newName);
        out["id"] = agentjson::Value(static_cast<double>(layer->id()));
        out["name"] = agentjson::Value(layer->name());
        return agentjson::dump(out);
    }
    if (name == "layer.setRenderer") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        const int id = command.getInt("id", -1);
        Layer* layer = layerById(id);
        if (!layer) return error("unknown layer id");
        if (layer->isGlobal()) return error("global layers are always solid");
        const std::string rendererName = agentLower(command.getString("renderer", "solid"));
        LayerRendererType rendererType = LayerRendererType::Solid;
        if (rendererName == "solid") rendererType = LayerRendererType::Solid;
        else if (rendererName == "water") rendererType = LayerRendererType::Water;
        else if (rendererName == "video") rendererType = LayerRendererType::Video;
        else return error("renderer must be solid, water or video");
        ctx_.sceneRenderer->removeAllLayerMeshes(layer->id());
        layer->setRenderer(rendererType);
        ctx_.repopulateLayer(layer->id());
        out["id"] = agentjson::Value(static_cast<double>(layer->id()));
        out["renderer"] = agentjson::Value(rendererName);
        return agentjson::dump(out);
    }

    // ── Reusable explicit-weight Texture Mixers ──────────────────────────
    if (name == "mixer.list") {
        agentjson::Value materialPairs = agentjson::Value::array();
        for (size_t i = 0; i < ctx_.materialMixLibrary.textureMixerCount(); ++i) {
            const TextureMaterialMixer& mixer = ctx_.materialMixLibrary.textureMixer(static_cast<uint32_t>(i));
            agentjson::Value item = agentjson::Value::object();
            item["id"] = agentjson::Value(static_cast<double>(i));
            item["name"] = agentjson::Value(mixer.name);
            agentjson::Value pairArray = agentjson::Value::array();
            for (const TextureMaterialMixer::Entry& entry : mixer.entries) {
                agentjson::Value pair = agentjson::Value::array();
                pair.push(agentjson::Value(static_cast<double>(entry.material)));
                pair.push(agentjson::Value(static_cast<double>(entry.weight)));
                pairArray.push(std::move(pair));
            }
            item["materials"] = std::move(pairArray);
            materialPairs.push(std::move(item));
        }
        out["mixers"] = std::move(materialPairs);
        return agentjson::dump(out);
    }
    if (name == "mixer.set") {
        const int requested = command.getInt("id", -1);
        TextureMaterialMixer mixer;
        if (requested >= 0 && static_cast<size_t>(requested) < ctx_.materialMixLibrary.textureMixerCount())
            mixer = ctx_.materialMixLibrary.textureMixer(static_cast<uint32_t>(requested));
        if (const agentjson::Value* nm = command.find("name"))
            if (nm->isString()) mixer.name = nm->asString();
        if (const agentjson::Value* mats = command.find("materials")) {
            if (!mats->isArray()) return error("materials must be an array");
            mixer.entries.clear();
            for (const agentjson::Value& item : mats->items()) {
                uint32_t material = 0;
                float weight = 0.0f;
                if (item.isArray() && item.items().size() >= 2) {
                    material = static_cast<uint32_t>(item.items()[0].asNumber());
                    weight = static_cast<float>(item.items()[1].asNumber());
                } else if (item.isObject()) {
                    const agentjson::Value* m = item.find("material");
                    const agentjson::Value* w = item.find("weight");
                    if (!m || !w || !m->isNumber() || !w->isNumber())
                        return error("each material needs material and weight");
                    material = static_cast<uint32_t>(m->asNumber());
                    weight = static_cast<float>(w->asNumber());
                } else {
                    return error("materials entries must be [material,weight] or objects");
                }
                if (material >= ctx_.materialMixLibrary.materialCount())
                    return error("material index out of range");
                if (mixer.addMaterial(material, weight) < 0)
                    return error("invalid material weight or too many contributions");
            }
        }
        if (mixer.entries.empty()) return error("mixer has no materials");
        mixer.normalize();
        int mixerId = requested;
        if (mixerId >= 0 && static_cast<size_t>(mixerId) < ctx_.materialMixLibrary.textureMixerCount()) {
            ctx_.materialMixLibrary.textureMixer(static_cast<uint32_t>(mixerId)).replace(mixer);
            ctx_.materialMixLibrary.touch();
        } else {
            mixerId = static_cast<int>(ctx_.materialMixLibrary.addTextureMixer(std::move(mixer)));
        }
        BrushEntry* selected = ctx_.brushManager.getSelectedEntry();
        if (selected) {
            selected->textureMixerId = mixerId;
            selected->textureMixerBrush = ctx_.materialMixLibrary.bindTextureMixer(
                static_cast<uint32_t>(mixerId));
        }
        out["id"] = agentjson::Value(static_cast<double>(mixerId));
        out["mixer"] = agentjson::Value(mixerId >= 0 ? "ok" : "budget exhausted");
        return agentjson::dump(out);
    }

    // ── Brush ─────────────────────────────────────────────────────────────
    if (name == "brush.list") {
        out["brush"] = brushState();
        return agentjson::dump(out);
    }
    if (name == "brush.add") {
        ctx_.brushManager.addEntry();
        BrushEntry* entry = ctx_.brushManager.getSelectedEntry();
        if (!entry) return error("failed to add brush");
        std::string e;
        if (!agentApplyBrushFields(command, *entry, e)) return error(e);
        out["index"] = agentjson::Value(static_cast<double>(ctx_.brushManager.getSelectedIndex()));
        out["brush"] = agentBrushJson(*entry, ctx_.brushManager.getSelectedIndex(), true);
        return agentjson::dump(out);
    }
    if (name == "brush.select") {
        const int index = command.getInt("index", -1);
        if (index < 0 || static_cast<size_t>(index) >= ctx_.brushManager.entries.size())
            return error("index out of range");
        ctx_.brushManager.setSelectedIndex(index);
        out["index"] = agentjson::Value(index);
        return agentjson::dump(out);
    }
    if (name == "brush.set") {
        BrushEntry* entry = ctx_.brushManager.getSelectedEntry();
        if (!entry) return error("no brush entries");
        std::string e;
        if (!agentApplyBrushFields(command, *entry, e)) return error(e);
        out["brush"] = agentBrushJson(*entry, ctx_.brushManager.getSelectedIndex(), true);
        return agentjson::dump(out);
    }
    if (name == "brush.apply" || name == "brush.stroke") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        BrushEntry entry;
        glm::vec3 sweepStart(0.0f);
        if (name == "brush.stroke") {
            std::string parseErr;
            if (!agentApplyBrushFields(command, entry, parseErr)) return error(parseErr);
            glm::vec3 from, to;
            const bool hasFrom = agentReadVec3(command.find("from"), from);
            const bool hasTo = agentReadVec3(command.find("to"), to) ||
                               agentReadVec3(command.find("position"), to);
            if (!hasTo) return error("brush.stroke requires to or position [x,y,z]");
            if (!hasFrom) from = to;
            entry.translate = to;
            entry.previousTranslate = from;
            entry.sweepMode = true;
            sweepStart = from;
        } else {
            const BrushEntry* selected = ctx_.brushManager.getSelectedEntry();
            if (!selected) return error("no brush entries");
            entry = *selected;
            sweepStart = entry.sweepMode ? entry.previousTranslate : entry.translate;
            if (entry.useInterpolation)
                entry.interpolationTarget.previousTranslate = entry.interpolationTarget.translate;
        }
        if (!ctx_.world->activeScene().validLayer(entry.targetLayer))
            return error("target layer does not exist");
        if (entry.brushMode < 0 || entry.brushMode > 2)
            return error("brushMode must be 0 (add), 1 (remove) or 2 (paint)");
        const std::string deferError = deferBrush(entry, sweepStart);
        if (!deferError.empty()) return error(deferError);
        return {};
    }
    if (name == "brush.undo") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        const int layer = command.getInt("layer", -1);
        if (!ctx_.world->activeScene().validLayer(layer)) return error("unknown layer id");
        ctx_.undoBrushLayer(static_cast<Layer::Id>(layer), command.getBool("group", false));
        out["layer"] = agentjson::Value(layer);
        out["undone"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "brush.clearHistory") {
        ctx_.brushUndo.clear();
        out["cleared"] = agentjson::Value(true);
        return agentjson::dump(out);
    }

    // ── Vehicle Lab headless scenario control ─────────────────────────────
    if (name == "vehicle.scenario") {
        if (!ctx_.applyVehicleScenario)
            return error("Vehicle Lab scenario control unavailable");
        const std::string scenario =
            command.getString("scenario", command.getString("value", ""));
        if (scenario.empty()) return error("scenario must not be empty");
        std::string scenarioError;
        if (!ctx_.applyVehicleScenario(scenario, scenarioError))
            return error("vehicle scenario failed: " + scenarioError);
        out["scenario"] = agentjson::Value(scenario);
        return agentjson::dump(out);
    }

    // ── Render preparation ────────────────────────────────────────────────
    // The actual capture is performed by the transport thread (HTTP /render or
    // the WS render handler) after this ack. Applying the optional camera here
    // keeps it ordered behind earlier camera commands and in front of capture.
    if (name == "render") {
        const agentjson::Value* cameraObj = command.find("camera");
        const agentjson::Value& source =
            (cameraObj && cameraObj->isObject()) ? *cameraObj : command;
        const std::string e = applyCameraObject(source);
        if (!e.empty()) return error(e);
        out["queued"] = agentjson::Value(true);
        return agentjson::dump(out);
    }

    return error("unknown cmd: " + name);
}

} // namespace app
