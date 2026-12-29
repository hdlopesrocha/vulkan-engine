#pragma once

#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// One compact bone binding for a garment component/station. Bone keys are the
// stable semantic CharacterBoneId keys; weights are normalized during compile.
// localTranslation/localRotation are in the bone rest frame and only describe
// attachment offsets when a component needs an additional local transform.
struct GarmentBoneBinding {
    std::string boneKey = "skeleton.chest";
    float weight = 1.0f;
    glm::vec3 localTranslation{0.0f};
    glm::quat localRotation{1.0f, 0.0f, 0.0f, 0.0f};
    geojson::Value extraFields;

    void sanitize();
    bool validate(std::string* error = nullptr) const;
    bool resolve(CharacterBoneId& out) const;
    uint64_t contentHash() const;
};

bool garmentMirrorBoneKey(const std::string& key, std::string& out);
bool garmentMirrorBoneId(CharacterBoneId bone, CharacterBoneId& out);
