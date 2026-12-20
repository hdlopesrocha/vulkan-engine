#pragma once

#include "src/core/types/GraphicsQuality.hpp"
#include "src/core/settings/Settings.hpp"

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

    // Global Settings only; the authored per-layer WaterSettings stay untouched.
    void execute(Settings& settings) const {
        switch (quality_) {
        case GraphicsQuality::Maximum:
            applyMaximum(settings);
            break;
        case GraphicsQuality::Minimal:
            applyMinimal(settings);
            break;
        }
    }

private:
    static void applyMaximum(Settings& settings) {
        settings.tessellationEnabled = true;
        // True raymarched displacement and the live 3D procedural SDF CSG
        // geometry are part of the full-quality path.
        settings.displacementEnabled = true;
        // Every ray-march technique on: SDF sun shadows, water mirror and
        // Snell lobes, one-bounce diffuse GI, the volumetric-cloud sky march
        // and its ground shadows/reflections, the generic SDF pass (fire and
        // smoke), the wind isosurface visualization and the ray-marched
        // droplets.
        settings.enableShadows = true;
        settings.enableReflections = true;
        settings.enableRefractions = true;
        settings.diffuseGIEnabled = true;
        settings.cloudsEnabled = true;
        settings.rayMarchingEnabled = true;
        settings.windRaymarchEnabled = true;
        // Particle physics moved to Animation Studio: never auto-enable the
        // droplet simulation for the main scene under Maximum.
        settings.dropletsEnabled = false;
        // SDF march tiers (perf report 25 M12): Maximum keeps the reference
        // budgets (64 steps, 2x2 raycast, 12 smoke samples). Streams through
        // the SdfParamsUBO setters (no idle, no rebuild), so unlike
        // textureArraySize this tier IS preset-safe.
        settings.sdfMaxSteps = 64;
        settings.sdfSmokeSamples = 12;
        settings.raycastPixelSize = 2;
        // Full-resolution vegetation offscreen (perf report 22 M12) and
        // bladed grass back on. Presets never touch the tree families.
        settings.vegetationRenderScale = 1.0f;
        settings.grassMode = Settings::GrassMode::Bladed;
        // NOTE: Settings::textureArraySize is deliberately NOT touched by the
        // presets. Changing it forces a full array rebuild (device idle, every
        // triple re-decoded/re-uploaded, mixer regenerated), which the run log
        // measures at 15-31 s per switch - the preset buttons must stay
        // instant. The resolution tier remains an explicit choice in the
        // settings UI (documented there as a one-frame hitch); the preset
        // edits only the render-feature gates.
    }

    static void applyMinimal(Settings& settings) {
        // One march only: the octree primary ray that renders Solid and Water
        // as a flat base surface. Both displacement paths stay off: the legacy
        // tessellation height offset and the true-displacement master (which
        // also gates true 3D procedural SDF CSG geometry). The material
        // authoring values are untouched; enabling the master re-enables them.
        settings.tessellationEnabled = false;
        settings.displacementEnabled = false;
        // No secondary shadows/reflection/refraction/GI rays: each toggle
        // removes its march, not just its contribution.
        settings.enableShadows = false;
        settings.enableReflections = false;
        settings.enableRefractions = false;
        settings.diffuseGIEnabled = false;
        // No volumetric-cloud sky march (and no cloud shadows/reflections).
        settings.cloudsEnabled = false;
        // No generic SDF pass, wind isosurface, wind trails or ray-marched
        // droplets. The shared wind master is renderer-owned and is switched
        // off by MyApp's preset handler alongside the atmospheric rays.
        settings.rayMarchingEnabled = false;
        settings.windRaymarchEnabled = false;
        settings.windParticlesEnabled = false;
        settings.dropletsEnabled = false;
        // SDF march tiers (perf report 25 M12): Minimal marches cheaper when
        // the user re-enables marching (32 steps, 4x4 raycast, 6 smoke
        // samples). Off stays off via rayMarchingEnabled above.
        settings.sdfMaxSteps = 32;
        settings.sdfSmokeSamples = 6;
        settings.raycastPixelSize = 4;
        // Grass is disabled; the tree families and their layers stay on.
        settings.grassMode = Settings::GrassMode::None;
        // Vegetation intentionally stays at FULL resolution on the preset.
        // The half-res target (perf report 22 M12) made thin billboards lose
        // coverage: at 0.5 scale a distant billboard covers few texels, the
        // composite's upsampling averaged its alpha with the cleared
        // surroundings, and the billboard side visibly faded out while the
        // larger impostor quads stayed solid - a fake gap in the middle of
        // the billboard->impostor transition that persisted through the
        // cross-fade removal. The composite now also reconstructs coverage
        // from the closest depth tap (PostProcessRenderer.frag), so a manual scale
        // reduction is safe, but the default Minimal look keeps full detail.
        settings.vegetationRenderScale = 1.0f;
        // Settings::textureArraySize intentionally untouched: see applyMaximum.
        // The 512 tier is still selectable in the settings UI, but switching
        // presets must not trigger the synchronous full-array rebuild.
    }

    GraphicsQuality quality_;
};
