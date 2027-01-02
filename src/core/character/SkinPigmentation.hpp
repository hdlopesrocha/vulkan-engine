#pragma once

// Authoring controls for the reduced-basis dermatological skin pigmentation
// model. All values are normalised artistic controls in [0, 1], not measured
// physiological concentrations. The model combines eumelanin, pheomelanin,
// oxygenated and deoxygenated haemoglobin and carotenoid contributions; the
// derived skin appearance comes from SkinOpticalModel, never from an authored
// undertone RGB or an identity category.
struct SkinPigmentation {
    // When false the legacy scalar SkinParameters::melanin three-stop path is
    // authoritative, preserving old scene/profile appearance. The chromophore
    // controls below stay stored and are not overwritten by legacy edits.
    bool useChromophoreModel = true;

    float eumelanin = 0.12f;
    float pheomelanin = 0.07f;
    float oxyHaemoglobin = 0.45f;
    float deoxyHaemoglobin = 0.25f;
    float carotenoid = 0.22f;

    void sanitize();
    bool valid() const;

    // Explicit user-invoked compatibility conversion from the legacy scalar
    // melanin control. It enables the chromophore model and maps the scalar to
    // eumelanin/pheomelanin while keeping the authored blood/carotenoid
    // values. It is never called implicitly by legacy edits or loading.
    void deriveFromLegacyMelanin(float legacyMelanin);

    bool operator==(const SkinPigmentation& other) const;
    bool operator!=(const SkinPigmentation& other) const {
        return !(*this == other);
    }
};
