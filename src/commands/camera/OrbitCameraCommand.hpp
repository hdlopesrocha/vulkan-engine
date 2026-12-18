#pragma once

#include "src/core/commands/Command.hpp"

class OrbitCameraCommand : public Command {
public:
    OrbitCameraCommand(float yawDeltaDeg_, float pitchDeltaDeg_) : yawDeltaDeg(yawDeltaDeg_), pitchDeltaDeg(pitchDeltaDeg_) {}
    const char* name() const override { return "OrbitCameraCommand"; }

    float yawDeltaDeg;
    float pitchDeltaDeg;
};
