#pragma once

#include <array>
#include <cmath>
#include <algorithm>

// Task 09 compact lower-limb articulation parameters (degrees). Positive
// values mean hip flexion (thigh forward), hip abduction, internal hip
// rotation, knee flexion, tibial external rotation, ankle dorsiflexion
// (toes up), foot inversion, forefoot abduction, toe flexion (downward) and
// hallux flexion. This is a bounded analytical approximation on the existing
// pelvis -> hip -> knee -> ankle -> tarsal -> toe hierarchy; no general IK,
// physics or soft-tissue simulation is introduced.
struct LowerLimbMotion {
    float hipFlexionDeg = 0.0f;
    float hipAbductionDeg = 0.0f;
    float hipRotationDeg = 0.0f;
    float kneeFlexionDeg = 0.0f;
    float tibialRotationDeg = 0.0f;
    float ankleDorsiflexionDeg = 0.0f;
    float footInversionDeg = 0.0f;
    float footAbductionDeg = 0.0f;
    std::array<float, 5> toeFlexionDeg{0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    std::array<float, 5> toeSpreadDeg{0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    float halluxFlexionDeg = 0.0f;
    float halluxAbductionDeg = 0.0f;

    bool neutral() const {
        if (hipFlexionDeg != 0.0f || hipAbductionDeg != 0.0f ||
            hipRotationDeg != 0.0f || kneeFlexionDeg != 0.0f ||
            tibialRotationDeg != 0.0f || ankleDorsiflexionDeg != 0.0f ||
            footInversionDeg != 0.0f || footAbductionDeg != 0.0f ||
            halluxFlexionDeg != 0.0f || halluxAbductionDeg != 0.0f)
            return false;
        for (size_t i = 0; i < 5; ++i)
            if (toeFlexionDeg[i] != 0.0f || toeSpreadDeg[i] != 0.0f)
                return false;
        return true;
    }

    static LowerLimbMotion standing() { return LowerLimbMotion{}; }

    static LowerLimbMotion walking(float phase01, bool left = true) {
        const float p = phase01 - static_cast<float>(static_cast<int>(phase01));
        const float a = left ? p : p + 0.5f;
        const float s = std::sin(a * 6.2831853f);
        LowerLimbMotion m;
        m.hipFlexionDeg = 22.0f * s;
        m.kneeFlexionDeg = std::max(0.0f, 45.0f * std::sin((a + 0.10f) * 6.2831853f) + 8.0f * (0.5f - 0.5f * s));
        m.ankleDorsiflexionDeg = 10.0f * std::cos(a * 6.2831853f);
        m.toeFlexionDeg = {8.0f, 8.0f, 8.0f, 8.0f, 8.0f};
        return m;
    }

    static LowerLimbMotion squat() {
        LowerLimbMotion m;
        m.hipFlexionDeg = 82.0f;
        m.kneeFlexionDeg = 105.0f;
        m.ankleDorsiflexionDeg = 24.0f;
        m.footAbductionDeg = 6.0f;
        return m;
    }

    static LowerLimbMotion sit() {
        LowerLimbMotion m;
        m.hipFlexionDeg = 85.0f;
        m.kneeFlexionDeg = 85.0f;
        m.ankleDorsiflexionDeg = 5.0f;
        return m;
    }

    static LowerLimbMotion toeOff() {
        LowerLimbMotion m;
        m.hipFlexionDeg = -12.0f;
        m.kneeFlexionDeg = 22.0f;
        m.ankleDorsiflexionDeg = -28.0f;
        m.toeFlexionDeg = {-28.0f, -18.0f, -18.0f, -18.0f, -18.0f};
        m.halluxFlexionDeg = -24.0f;
        return m;
    }

    static LowerLimbMotion heelContact() {
        LowerLimbMotion m;
        m.hipFlexionDeg = 20.0f;
        m.kneeFlexionDeg = 6.0f;
        m.ankleDorsiflexionDeg = 12.0f;
        m.toeFlexionDeg = {-6.0f, -6.0f, -6.0f, -6.0f, -6.0f};
        return m;
    }

    static LowerLimbMotion footPlacement() {
        LowerLimbMotion m;
        m.hipFlexionDeg = 12.0f;
        m.hipAbductionDeg = 7.0f;
        m.hipRotationDeg = 5.0f;
        m.kneeFlexionDeg = 14.0f;
        m.tibialRotationDeg = 5.0f;
        m.ankleDorsiflexionDeg = 6.0f;
        m.footInversionDeg = 8.0f;
        m.footAbductionDeg = 5.0f;
        return m;
    }

    static LowerLimbMotion singleLegSupport() {
        LowerLimbMotion m;
        m.hipFlexionDeg = 5.0f;
        m.hipAbductionDeg = 4.0f;
        m.kneeFlexionDeg = 8.0f;
        m.ankleDorsiflexionDeg = 4.0f;
        m.footInversionDeg = 3.0f;
        return m;
    }
};
