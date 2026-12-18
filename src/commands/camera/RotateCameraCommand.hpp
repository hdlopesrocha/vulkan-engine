#pragma once

#include "src/core/commands/Command.hpp"

class RotateCameraCommand : public Command {
public:
    RotateCameraCommand(float yaw_, float pitch_, float roll_) : yaw(yaw_), pitch(pitch_), roll(roll_) {}
    const char* name() const override { return "RotateCameraCommand"; }

    float yaw;
    float pitch;
    float roll;
};
