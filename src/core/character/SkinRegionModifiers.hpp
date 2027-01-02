#pragma once

// Per-region multiplicative modifiers on the global skin parameters. Values
// around 1.0 mean "use the global control"; palms/soles/face/lips/eyelids
// ship with anatomically motivated defaults. The original eight modifiers keep
// their meaning and defaults; the appended modifiers control regional
// thickness, procedural detail layers and the dialect of the dermatological
// pigmentation model. The legacy regional melanin modifier remains active in
// both legacy and chromophore modes (it scales eumelanin/pheomelanin in the
// model path).
struct SkinRegionModifiers {
    float elasticity = 1.0f;
    float tension = 1.0f;
    float roughness = 1.0f;
    float pore = 1.0f;
    float wrinkle = 1.0f;
    float sss = 1.0f;
    float oiliness = 1.0f;
    float melanin = 1.0f;

    float thickness = 1.0f;
    float poreFrequency = 1.0f;
    float poreIntensity = 1.0f;
    float microNormal = 1.0f;
    float fineDetail = 1.0f;
    float macroColour = 1.0f;
    float follicle = 1.0f;
    float freckle = 1.0f;

    // Task 04 regional chromophore multipliers (explicit parameter controls;
    // defaults are anatomical authoring choices, not population statistics).
    float eumelanin = 1.0f;
    float pheomelanin = 1.0f;
    float oxyHaemoglobin = 1.0f;
    float deoxyHaemoglobin = 1.0f;
    float carotenoid = 1.0f;

    void sanitize();
};
