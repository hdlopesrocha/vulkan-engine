#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/animation/AnimationCommand.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"

// Builders for first-class serializable animation commands. Brush builders
// snapshot the complete BrushEntry (via brushEntryToJson) so replay never
// depends on mutable UI selection state.
class AnimationCommandFactory {
public:
    static AnimationCommand make(const std::string& type,
                                 const std::string& target,
                                 const geojson::Value& parameters,
                                 double timeSeconds = 0.0,
                                 int64_t frameIndex = 0,
                                 uint64_t sequence = 0,
                                 const std::string& description = std::string(),
                                 const std::string& group = std::string(),
                                 uint64_t seed = 0);
    static AnimationCommand createBrush(const std::string& brushId,
                                        const BrushEntry& entry,
                                        double timeSeconds = 0.0,
                                        int64_t frameIndex = 0,
                                        uint64_t sequence = 0);
    static AnimationCommand editBrush(const std::string& brushId,
                                      const BrushEntry& entry,
                                      double timeSeconds = 0.0,
                                      int64_t frameIndex = 0,
                                      uint64_t sequence = 0);
    static AnimationCommand moveBrush(const std::string& brushId,
                                      const glm::vec3& position,
                                      double timeSeconds = 0.0,
                                      int64_t frameIndex = 0,
                                      uint64_t sequence = 0);
    static AnimationCommand moveBrushBy(const std::string& brushId,
                                        const glm::vec3& delta,
                                        double timeSeconds = 0.0,
                                        int64_t frameIndex = 0,
                                        uint64_t sequence = 0);
    static AnimationCommand rotateBrush(const std::string& brushId,
                                        float yawDeg, float pitchDeg, float rollDeg,
                                        double timeSeconds = 0.0,
                                        int64_t frameIndex = 0,
                                        uint64_t sequence = 0);
    static AnimationCommand scaleBrush(const std::string& brushId,
                                       const glm::vec3& scale,
                                       double timeSeconds = 0.0,
                                       int64_t frameIndex = 0,
                                       uint64_t sequence = 0);
    static AnimationCommand setBrushOperation(const std::string& brushId,
                                              int brushMode, int targetLayer,
                                              double timeSeconds = 0.0,
                                              int64_t frameIndex = 0,
                                              uint64_t sequence = 0);
    static AnimationCommand setBrushFalloff(const std::string& brushId,
                                            float minSize, bool useEffect,
                                            int effectType, float effectAmplitude,
                                            float effectFrequency,
                                            double timeSeconds = 0.0,
                                            int64_t frameIndex = 0,
                                            uint64_t sequence = 0);
    static AnimationCommand setBrushMaterial(const std::string& brushId,
                                             int materialIndex,
                                             const glm::vec3& hsv, float opacity,
                                             double timeSeconds = 0.0,
                                             int64_t frameIndex = 0,
                                             uint64_t sequence = 0);
    static AnimationCommand applyBrush(const std::string& brushId,
                                       const BrushEntry& entry,
                                       const glm::vec3& sweepStart,
                                       double timeSeconds = 0.0,
                                       int64_t frameIndex = 0,
                                       uint64_t sequence = 0,
                                       uint64_t seed = 0);
    static AnimationCommand removeBrush(const std::string& brushId,
                                        double timeSeconds = 0.0,
                                        int64_t frameIndex = 0,
                                        uint64_t sequence = 0);
};
