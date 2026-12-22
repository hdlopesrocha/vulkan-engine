#pragma once

// Reusable deterministic walking-gait parameters (metres, seconds, radians).
// CharacterGait supports forward root motion and an in-place loop mode.
struct CharacterGaitParameters {
    float speed = 0.75f;             // forward speed (m/s)
    float cycleSeconds = 1.0f;       // full two-step gait cycle duration
    float stanceFraction = 0.60f;    // fraction of cycle each foot is planted
    float startZ = -1.5f;            // root start along forward +Z
    float footLift = 0.085f;         // swing foot clearance (m)
    float heelStrikePitch = 0.10f;   // toes-up foot pitch at contact (rad)
    float toeOffPitch = -0.24f;      // heel-rise/plantarflexion at toe-off (rad)
    float pelvisBaseOffset = -0.045f;// stance knee bend crouch (m)
    float pelvisBob = 0.015f;        // vertical oscillation amplitude (m)
    float pelvisSway = 0.018f;       // lateral root sway amplitude (m)
    float pelvisYaw = 0.085f;        // pelvic axial rotation (rad)
    float pelvisRoll = 0.030f;       // pelvic lateral tilt (rad)
    float spineLean = 0.040f;        // forward torso inclination (rad)
    float spineCounterYaw = 0.035f;  // lumbar counter-rotation (rad)
    float chestCounterYaw = 0.110f;  // thoracic counter-rotation (rad)
    float armSwing = 0.32f;          // shoulder swing amplitude (rad)
    float armAbduction = 0.075f;     // resting arm outward clearance (rad)
    float elbowBaseFlex = 0.34f;     // base elbow flexion (rad)
    float elbowSwingFlex = 0.22f;    // extra flexion when arm swings forward
    float wristSwing = 0.055f;       // subtle wrist compensation (rad)
    float headStabilization = 0.75f; // 0..1 inverse torso yaw compensation
    float stanceWidth = 0.095f;      // ankle lateral half-spacing (m)

    bool valid() const;
};
