#pragma once

#include "src/core/commands/Command.hpp"

class SetCameraMotionCommand : public Command {
public:
    SetCameraMotionCommand(float moveSpeed_, float angularSpeedRad_) : moveSpeed(moveSpeed_), angularSpeedRad(angularSpeedRad_) {}
    const char* name() const override { return "SetCameraMotionCommand"; }

    float moveSpeed;
    float angularSpeedRad;
};
