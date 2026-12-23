#pragma once

// Per-region multiplicative modifiers on the global skin parameters. Values
// around 1.0 mean "use the global control"; palms/soles/face/lips/eyelids
// ship with anatomically motivated defaults.
struct SkinRegionModifiers {
    float elasticity = 1.0f;
    float tension = 1.0f;
    float roughness = 1.0f;
    float pore = 1.0f;
    float wrinkle = 1.0f;
    float sss = 1.0f;
    float oiliness = 1.0f;
    float melanin = 1.0f;

    void sanitize();
};
