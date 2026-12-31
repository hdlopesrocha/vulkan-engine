#pragma once

#include <array>

// Task 08 compact upper-limb articulation parameters (degrees). Positive
// values mean elbow flexion, forearm pronation, wrist flexion, radial wrist
// deviation, finger flexion/abduction, and thumb opposition. Forearm
// pronation/supination is a rigid analytic approximation on the existing
// clavicle/scapula/shoulder -> elbow -> wrist hierarchy; no new general
// animation, IK or physics framework is introduced.
struct UpperLimbMotion {
    float elbowFlexionDeg = 0.0f;
    float forearmPronationDeg = 0.0f;
    float wristFlexionDeg = 0.0f;
    float wristRadialDeviationDeg = 0.0f;
    std::array<float, 5> fingerFlexionDeg{0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    std::array<float, 5> fingerAbductionDeg{0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    float thumbOppositionDeg = 0.0f;
    float thumbRepositionDeg = 0.0f;

    bool neutral() const {
        if (elbowFlexionDeg != 0.0f || forearmPronationDeg != 0.0f ||
            wristFlexionDeg != 0.0f || wristRadialDeviationDeg != 0.0f ||
            thumbOppositionDeg != 0.0f || thumbRepositionDeg != 0.0f)
            return false;
        for (size_t i = 0; i < fingerFlexionDeg.size(); ++i)
            if (fingerFlexionDeg[i] != 0.0f ||
                fingerAbductionDeg[i] != 0.0f)
                return false;
        return true;
    }

    static UpperLimbMotion grasp(float amount = 1.0f) {
        const float a = amount < 0.0f ? 0.0f
                      : (amount > 1.0f ? 1.0f : amount);
        UpperLimbMotion m;
        m.fingerFlexionDeg = {28.0f * a, 55.0f * a, 55.0f * a,
                              55.0f * a, 55.0f * a};
        m.thumbOppositionDeg = 38.0f * a;
        m.wristFlexionDeg = 8.0f * a;
        m.elbowFlexionDeg = 22.0f * a;
        return m;
    }
};
