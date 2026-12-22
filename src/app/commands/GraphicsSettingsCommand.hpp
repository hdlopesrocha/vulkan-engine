#pragma once

#include "src/core/types/GraphicsQuality.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsSerializer.hpp"

// Command that applies a graphics-quality preset to the runtime settings.
//
// Minimal (the application default) keeps exactly ONE ray march: the primary
// octree SDF ray over the Solid and Water layers (the only terrain renderer).
// Every secondary ray-march technique is switched off, so each disabled pass
// costs nothing:
//   - SDF sun shadows                      (enableShadows)
//   - water mirror / solid env reflection  (enableReflections)
//   - water Snell / bed refraction         (enableRefractions)
//   - diffuse GI hemisphere rays           (diffuseGIEnabled)
//   - sky volumetric-cloud raymarch        (cloudsEnabled)
//   - generic SDF raymarch (fire/smoke)    (rayMarchingEnabled)
//   - wind-velocity isosurface march       (windRaymarchEnabled)
// Ray-marched droplets (particle physics) are an Animation Studio effect:
// Maximum leaves the main-scene particle simulation off; Animation Studio
// `effects.particles.*` tracks enable it per sequence and the explicit
// VULKAN_DROPLETS override remains available for diagnostics.
// Grass is off (GrassMode::None); the tree families and their layers stay
// enabled. The primary march intersects the flat base octree SDF: both
// tessellation displacement and the true-displacement/3D procedural SDF CSG
// master (displacementEnabled) are off. The Minimal march tiers (32 steps,
// 6 smoke samples, 4x4 raycast) complete the cheap path.
//
// Maximum enables every ray-march technique above, restores tessellation,
// true displacement / 3D procedural SDF CSG, bladed grass and the reference
// march tiers (64 steps, 12 smoke samples, 2x2 raycast).
//
// Global-only and renderer-agnostic: the preset edits Settings fields that
// gate the per-material water features (blurEnabled, etc.) without holding
// renderer types, so the headless server can still include it. The per-layer
// WaterSettings are authored values and are never touched. MyApp additionally
// drives the two renderer-owned masters that are not in Settings: atmospheric
// rays and the shared wind field.
//
// The presets never touch Settings::textureArraySize: changing it is a full
// synchronous array rebuild (device idle + re-decode/re-upload of every
// triple + mixer refresh, measured at 15-31 s), which must not ride a preset
// button. That tier stays an explicit settings-UI choice.
class GraphicsSettingsCommand {
public:
    explicit GraphicsSettingsCommand(GraphicsQuality quality) : quality_(quality) {}

    // Global Settings only; the authored per-layer WaterSettings stay
    // untouched. Loads the complete profile from assets/settings/
    // minimal.vksettings or maximum.vksettings when available; a missing or
    // invalid profile falls back to the matching built-in preset values.
    void execute(Settings& settings) const {
        SettingsDocument profile;
        std::string profileError;
        if (SettingsDocument::loadGraphicsProfile(quality_, profile,
                                                  &profileError)) {
            profile.applyTo(settings);
            return;
        }
        applyBuiltinGraphicsPreset(settings, quality_);
    }

private:
    GraphicsQuality quality_;
};
