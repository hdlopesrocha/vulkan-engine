#include "src/core/animation/AnimationCommandStatus.hpp"

#include <string_view>

const char* animationCommandStatusName(AnimationCommandStatus status) {
    switch (status) {
        case AnimationCommandStatus::Pending: return "pending";
        case AnimationCommandStatus::Validated: return "validated";
        case AnimationCommandStatus::Executing: return "executing";
        case AnimationCommandStatus::Completed: return "completed";
        case AnimationCommandStatus::Failed: return "failed";
        case AnimationCommandStatus::Cancelled: return "cancelled";
        case AnimationCommandStatus::Skipped: return "skipped";
    }
    return "pending";
}

bool animationCommandStatusFromName(const char* name, AnimationCommandStatus& out) {
    if (!name) return false;
    const std::string_view value(name);
    if (value == "pending") { out = AnimationCommandStatus::Pending; return true; }
    if (value == "validated") { out = AnimationCommandStatus::Validated; return true; }
    if (value == "executing") { out = AnimationCommandStatus::Executing; return true; }
    if (value == "completed") { out = AnimationCommandStatus::Completed; return true; }
    if (value == "failed") { out = AnimationCommandStatus::Failed; return true; }
    if (value == "cancelled") { out = AnimationCommandStatus::Cancelled; return true; }
    if (value == "skipped") { out = AnimationCommandStatus::Skipped; return true; }
    return false;
}
