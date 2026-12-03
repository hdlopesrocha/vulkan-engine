#pragma once

#include "types/GraphicsQuality.hpp"
#include "types/Settings.hpp"

// Command that applies a graphics-quality preset to the runtime settings:
//   Maximum — water blur on, geometry/wave tessellation on, shadows on,
//             reflections/refractions on, volumetric clouds on, ray marching
//             on. Diffuse GI is deliberately NOT part of the preset: it is the
//             most expensive secondary effect and stays an explicit opt-in
//             checkbox in Settings.
//   Minimal — all of the above off (blur, tessellation, shadows, reflections,
//             refractions, diffuse GI, clouds and ray marching included), so
//             the renderer falls back to the cheapest paths.
//
// Global-only and renderer-agnostic: the preset edits Settings fields that
// gate the per-material water features (blurEnabled, etc.) without holding
// renderer types, so the headless server can
// still include it. The per-layer WaterSettings are authored values and are
// never touched.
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
        settings.enableShadows = true;
        // Secondary ray gates on: water mirror/refraction lobes. Diffuse GI
        // stays a separate opt-in (see the header comment).
        settings.enableReflections = true;
        settings.enableRefractions = true;
        // Volumetric clouds on (sky + shadows + reflections).
        settings.cloudsEnabled = true;
        // Ray marching on (generic SDF renderer: fire/smoke).
        settings.rayMarchingEnabled = true;
        // SDF march tiers (perf report 25 M12): Maximum keeps the reference
        // budgets (64 steps, 2x2 raycast, 12 smoke samples). Streams through
        // the SdfParamsUBO setters (no idle, no rebuild), so unlike
        // textureArraySize this tier IS preset-safe.
        settings.sdfMaxSteps = 64;
        settings.sdfSmokeSamples = 12;
        settings.raycastPixelSize = 2;
        // Full-resolution vegetation offscreen (perf report 22 M12).
        settings.vegetationRenderScale = 1.0f;
        // NOTE: Settings::textureArraySize is deliberately NOT touched by the
        // presets. Changing it forces a full array rebuild (device idle, every
        // triple re-decoded/re-uploaded, mixer regenerated), which the run log
        // measures at 15-31 s per switch - the preset buttons must stay
        // instant. The resolution tier remains an explicit choice in the
        // settings UI (documented there as a one-frame hitch); the preset
        // edits only the render-feature gates.
    }

    static void applyMinimal(Settings& settings) {
        // The global tessellation toggle drives both the solid and the water
        // TCS (tess level collapses to 1 when it is off).
        settings.tessellationEnabled = false;
        // SDF shadow rays off (the solid pass then uses the unshadowed
        // direct-lighting path).
        settings.enableShadows = false;
        // Secondary water lobes and diffuse GI off: no mirror/bed march and
        // no hemisphere rays (each toggle removes its march, not just its
        // contribution).
        settings.enableReflections = false;
        settings.enableRefractions = false;
        settings.diffuseGIEnabled = false;
        // Volumetric clouds off (no sky raymarch, no cloud shadows).
        settings.cloudsEnabled = false;
        // Ray marching off: the generic SDF pass (fire/smoke)
        // is skipped, leaving cleared targets.
        settings.rayMarchingEnabled = false;
        // SDF march tiers (perf report 25 M12): Minimal marches cheaper when
        // the user re-enables marching (32 steps, 4x4 raycast, 6 smoke
        // samples). Off stays off via rayMarchingEnabled above.
        settings.sdfMaxSteps = 32;
        settings.sdfSmokeSamples = 6;
        settings.raycastPixelSize = 4;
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
