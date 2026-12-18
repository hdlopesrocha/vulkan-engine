#pragma once

#include <cstddef>
#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/server/Value.hpp"

class BrushEntry;
class Layer;
class SceneRenderer;

namespace app::agent_helpers {

agentjson::Value agentVec3(const glm::vec3& v);
agentjson::Value agentQuat(const glm::quat& q);
bool agentReadNumber(const agentjson::Value& value, float& out);
bool agentReadVec3(const agentjson::Value* value, glm::vec3& out);
bool agentReadQuat(const agentjson::Value* value, glm::quat& out);
bool agentBoolish(const agentjson::Value* value, bool fallback);
std::string agentLower(std::string text);
agentjson::Value agentOkResult(const agentjson::Value& command);
agentjson::Value agentErrorResult(const agentjson::Value& command, const std::string& message);
std::string agentErrorJson(const std::string& message, const std::string& idJson = {});
glm::quat agentLookAtQuat(const glm::vec3& eye, const glm::vec3& target,
                          const glm::vec3& upHint);
agentjson::Value agentLayerJson(const Layer& layer, std::size_t index,
                                const SceneRenderer* renderer);
agentjson::Value agentBrushJson(const BrushEntry& e, int index, bool selected);
bool agentApplyBrushFields(const agentjson::Value& src, BrushEntry& e, std::string& error);

} // namespace app::agent_helpers
