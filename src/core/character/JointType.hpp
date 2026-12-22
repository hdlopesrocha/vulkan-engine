#pragma once

enum class JointType {
    BallAndSocket = 0,
    Hinge,
    Pivot,
    Condyloid,
    Saddle,
    Gliding,
    Vertebral,
    Count
};

const char* jointTypeName(JointType type);
