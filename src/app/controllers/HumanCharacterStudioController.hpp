#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/animation/AnimationValue.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/geometry/character/CharacterGeometryLibrary.hpp"
#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/world/characters/CharacterDiagnostics.hpp"
#include "src/world/characters/CharacterInstance.hpp"

class SceneDocument;

// Application-side owner of the Human Character Studio runtime for the active
// scene: shared geometry library, character instance/skeleton pose, compact
// dynamic SDF body snapshot and animation property application. The controller
// never rebuilds an octree per frame; it publishes analytic SDF capsule and
// ellipsoid records through the existing octree raymarch dynamic-body path.
class HumanCharacterStudioController {
public:
    HumanCharacterStudioController();
    ~HumanCharacterStudioController();

    bool configure(const SceneDocument* document);
    void clear();
    bool configured() const { return configured_; }
    const SceneDocument* configuredDocument() const { return document_; }

    const CharacterInstance& character() const { return character_; }
    CharacterInstance& character() { return character_; }
    const CharacterGeometryLibrary& geometryLibrary() const {
        return library_;
    }
    const CharacterDefinition& definition() const {
        return character_.definition();
    }
    const std::vector<DynamicSdfBodyGpu>& bodies() const { return bodies_; }
    const CharacterDiagnostics& diagnostics() const { return diagnostics_; }

    // Applies Character.* timeline values (stable semantic property ids).
    void applyAnimationValues(
        const std::unordered_map<std::string, AnimationValue>& values);
    // Rebuilds the compact dynamic-body snapshot when pose/visibility changed.
    void update(float sceneTimeSeconds);

    bool setRegionVisible(CharacterRegion region, bool visible);
    bool isRegionVisible(CharacterRegion region) const;

    bool currentPropertyValue(const std::string& id,
                              AnimationValue& out) const;

    // Reserved facial/expression channels stored for future facial geometry.
    float jawOpen() const { return jawOpen_; }
    float leftEyeBlink() const { return leftEyeBlink_; }
    float rightEyeBlink() const { return rightEyeBlink_; }
    float breathing() const { return breathing_; }

private:
    void rebuildBodies();
    void updateDiagnostics();

    CharacterGeometryLibrary library_;
    CharacterInstance character_;
    std::vector<DynamicSdfBodyGpu> bodies_;
    CharacterDiagnostics diagnostics_;
    const SceneDocument* document_ = nullptr;
    bool configured_ = false;
    bool poseDirty_ = true;
    float breathing_ = 0.0f;
    float jawOpen_ = 0.0f;
    float leftEyeBlink_ = 0.0f;
    float rightEyeBlink_ = 0.0f;
};
