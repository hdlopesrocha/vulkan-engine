#pragma once

#include <string>
#include <vector>

#include "src/core/animation/AnimationPropertyDescriptor.hpp"

// Central registry of animatable properties. Lookups return pointers into the
// stable vector; registerProperty replaces an existing descriptor with the
// same id and appends otherwise (preserving registration order for the UI).
class AnimationPropertyRegistry {
public:
    AnimationPropertyRegistry();

    // Registers the engine-independent built-in property catalogue (camera,
    // sun/environment, weather, water, wind, settings). Dynamic scene objects
    // (lights, layers, procedural materials) are added by the controller.
    void registerBuiltins();

    void registerProperty(const AnimationPropertyDescriptor& descriptor);
    void removeProperty(const std::string& id);
    void clear();
    const AnimationPropertyDescriptor* find(const std::string& id) const;
    const std::vector<AnimationPropertyDescriptor>& descriptors() const { return descriptors_; }
    std::vector<std::string> categories() const;

private:
    std::vector<AnimationPropertyDescriptor> descriptors_;
};
