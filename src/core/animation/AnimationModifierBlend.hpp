#pragma once

#include <string_view>

enum class AnimationModifierBlend {
    Add = 0,
    Multiply = 1,
    Replace = 2
};

inline const char* animationModifierBlendName(AnimationModifierBlend blend) {
    switch (blend) {
        case AnimationModifierBlend::Add: return "add";
        case AnimationModifierBlend::Multiply: return "multiply";
        case AnimationModifierBlend::Replace: return "replace";
    }
    return "add";
}

inline bool animationModifierBlendFromName(const char* name, AnimationModifierBlend& out) {
    if (!name) return false;
    if (std::string_view(name) == "add") { out = AnimationModifierBlend::Add; return true; }
    if (std::string_view(name) == "multiply") { out = AnimationModifierBlend::Multiply; return true; }
    if (std::string_view(name) == "replace") { out = AnimationModifierBlend::Replace; return true; }
    return false;
}
