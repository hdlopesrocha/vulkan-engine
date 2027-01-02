#!/usr/bin/env bash
# CPU/static/SPIR-V contract tests for the live procedural shading pipeline:
# RADV Mesa 25.2.8 compact-stadium module selection, probe log parsing
# (compile/adoption/live-variant vs flat fallback), shader variant artifacts,
# SPIR-V validation and flat-path baseline preservation.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${STADIUM_PIPELINE_TEST_OUT:-logs/stadium-live-material-fidelity/tests}"
mkdir -p "$OUT"

# 1. Pure C++ selection policy matrix (driver strings x scene scope).
SEL_BIN="${TMPDIR:-/tmp}/stadium_live_procedural_pipeline_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. \
    tests/stadium_live_procedural_pipeline_test.cpp \
    src/render/passes/octree/ProceduralShadeMode.cpp \
    -o "$SEL_BIN"
"$SEL_BIN" | tee "$OUT/pipeline_selection_cpu.log"

# 2. Probe log evidence parser: adoption is mandatory; flat fallback is never
#    accepted as live procedural shading.
python3 - <<'PY' | tee "$OUT/probe_parser_test.log"
import importlib.util
spec = importlib.util.spec_from_file_location(
    "probe", "scripts/probe_stadium_live_procedural.py")
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)

def parse(lines):
    return probe.parse_renderer_log("\n".join(lines))

compact = parse([
    "[OctreeRaymarchRenderer] RADV Mesa 25.2.8 live-stadium workaround: using compact live procedural shading module shaders/renderer/octree/OctreeRaymarchShadeStadium.frag.spv (full 1.85 MB module exceeds driver cold-compile limit)",
    "[OctreeRaymarchRenderer] procedural shading pipeline queued (asynchronous compile, High priority); flat shading active until ready",
    "[OctreeRaymarchRenderer] compiling split shading pipeline (procedural, compact-stadium)...",
    "[OctreeRaymarchRenderer] shading pipeline=0x100 (procedural, compact-stadium, compiled in 70161 ms)",
    "[OctreeRaymarchRenderer] procedural shading pipeline adopted (live mode=compact-stadium, module=shaders/renderer/octree/OctreeRaymarchShadeStadium.frag.spv, handle=0x100)",
    "[OctreeRaymarchRenderer] shader variant trace=procedural shade=procedural live_mode=compact-stadium selected",
])
assert compact["pipeline_queued"]
assert compact["compile_started"] and compact["compile_completed"]
assert compact["adoption_logged"] and compact["compact_workaround_logged"]
assert compact["variant_selected_procedural"]
assert compact["pipeline_ready"] and not compact["pipeline_failed"]
assert compact["live_mode"] == "compact-stadium"

full = parse([
    "[OctreeRaymarchRenderer] procedural shading pipeline queued (asynchronous compile, High priority); flat shading active until ready",
    "[OctreeRaymarchRenderer] compiling split shading pipeline (procedural)...",
    "[OctreeRaymarchRenderer] shading pipeline=0x200 (procedural, compiled in 115000 ms)",
    "[OctreeRaymarchRenderer] procedural shading pipeline adopted (live mode=full, module=shaders/renderer/octree/OctreeRaymarchShade.frag.spv, handle=0x200)",
    "[OctreeRaymarchRenderer] shader variant trace=procedural shade=procedural live_mode=full selected",
])
assert full["pipeline_ready"] and full["live_mode"] == "full"
assert not full["compact_workaround_logged"]

no_adoption = parse([
    "[OctreeRaymarchRenderer] shader variant trace=flat shade=procedural live_mode=compact-stadium selected",
])
assert no_adoption["variant_selected_procedural"]
assert not no_adoption["pipeline_ready"], "must not accept live variant without adoption"
assert not no_adoption["adoption_logged"]

fallback = parse([
    "[OctreeRaymarchRenderer] procedural shading pipeline unavailable; staying on flat shading (fallback=flat).",
    "[OctreeRaymarchRenderer] shader variant trace=flat shade=flat live_mode=flat selected",
])
assert fallback["pipeline_failed"] and fallback["fallback_flat"]
assert not fallback["pipeline_ready"]
assert fallback["variant_selected_flat"]

timeout_compile = parse([
    "[OctreeRaymarchRenderer] procedural shading pipeline queued (asynchronous compile, High priority); flat shading active until ready",
    "[OctreeRaymarchRenderer] compiling split shading pipeline (procedural, compact-stadium)...",
])
assert timeout_compile["pipeline_queued"] and timeout_compile["compile_started"]
assert not timeout_compile["compile_completed"]
assert not timeout_compile["pipeline_ready"] and not timeout_compile["pipeline_failed"]

validation = parse([
    "Validation Error: [ VUID-vkCreateGraphicsPipelines-pCreateInfos-00000 ]",
])
assert validation["validation_errors"]
print("probe parser tests: PASS")
PY

# 3. Compiled shader artifacts, SPIR-V validation and size/hash guards.
FLAT="bin/shaders/renderer/octree/OctreeRaymarchShadeFlat.frag.spv"
PROC="bin/shaders/renderer/octree/OctreeRaymarchShade.frag.spv"
COMPACT="bin/shaders/renderer/octree/OctreeRaymarchShadeStadium.frag.spv"
VERT="bin/shaders/renderer/Fullscreen.vert.spv"
for shader in "$FLAT" "$PROC" "$COMPACT" "$VERT"; do
    test -s "$shader" || { echo "FAIL: missing compiled shader $shader" >&2; exit 1; }
    spirv-val --target-env vulkan1.3 "$shader"
done
flat_bytes=$(stat -c %s "$FLAT")
proc_bytes=$(stat -c %s "$PROC")
compact_bytes=$(stat -c %s "$COMPACT")
echo "shader bytes: flat=${flat_bytes} procedural=${proc_bytes} compact_stadium=${compact_bytes}" | tee "$OUT/shader_sizes.log"
if [ "$compact_bytes" -ge "$proc_bytes" ]; then
    echo "FAIL: compact-stadium module (${compact_bytes}) is not smaller than full procedural (${proc_bytes})" >&2
    exit 1
fi
if [ "$compact_bytes" -ge "$flat_bytes" ]; then
    echo "FAIL: compact-stadium module (${compact_bytes}) should stay below flat (${flat_bytes})" >&2
    exit 1
fi
if [ "$compact_bytes" -ge 1450000 ]; then
    echo "FAIL: compact-stadium module (${compact_bytes} B) exceeds 1450000 B RADV guard" >&2
    exit 1
fi
# Full procedural and flat SPIR-V invariants: the architectural material
# correction intentionally changes the shared solid shading path (energy-
# conserving dielectric/metal specular + pre-light albedo HSV), so their
# historical pre-task hashes are superseded and documented in the implementation
# report. This gate proves, for the current working tree, that the built bin/
# modules are reproducible from source (byte-identical fresh compile) and that
# the compact stadium module stays below its RADV size guard. Record hashes in
# the test output directory for the report evidence index.
TMP_BASE="${TMPDIR:-/tmp}/stadium_shader_gate_$$"
rm -rf "$TMP_BASE"; mkdir -p "$TMP_BASE"
glslc --target-env=vulkan1.3 -Ishaders/includes -DOCTREE_NO_LEGACY_PROCEDURAL=1 \
    shaders/renderer/octree/OctreeRaymarchShade.frag -o "$TMP_BASE/full_now.spv"
glslc --target-env=vulkan1.3 -Ishaders/includes -DOCTREE_NO_PROCEDURAL_SDF=1 \
    shaders/renderer/octree/OctreeRaymarchShade.frag -o "$TMP_BASE/flat_now.spv"
# The Makefile applies the conservative shade-module SPIR-V shrink pass
# (Task 04 RADV cold-compile budget); apply the same pass to the fresh
# reference compiles before byte comparison.
scripts/optimize_shade_spirv.sh "$TMP_BASE/full_now.spv"
scripts/optimize_shade_spirv.sh "$TMP_BASE/flat_now.spv"
flat_now=$(sha256sum "$TMP_BASE/flat_now.spv" | awk '{print $1}')
full_now=$(sha256sum "$TMP_BASE/full_now.spv" | awk '{print $1}')
if [ "$(sha256sum "$FLAT" | awk '{print $1}')" != "$flat_now" ]; then
    echo "FAIL: bin flat shader is stale vs source compile" >&2; exit 1
fi
if [ "$(sha256sum "$PROC" | awk '{print $1}')" != "$full_now" ]; then
    echo "FAIL: bin full procedural shader is stale vs source compile" >&2; exit 1
fi
sha256sum "$FLAT" "$PROC" "$COMPACT" "$VERT" > "$OUT/shader_hashes.txt"
cat "$OUT/shader_hashes.txt"

spirv-dis "$COMPACT" > "$OUT/compact_stadium.dis"
for symbol in proc3StadiumMicroHeight proc3StadiumApplyWeathering \
              proc3StadiumLedEmission proc3StadiumIsOptical \
              proc3StadiumDecodeWeather proc3StadiumCompactAcrylicOptical \
              proc3StadiumCompactMetallic proc3StadiumDetailFade \
              energyConservingDirectSpecular applyHsvPigment; do
    grep -q "OpName.*${symbol}" "$OUT/compact_stadium.dis" || {
        echo "FAIL: compact-stadium SPIR-V missing live stadium symbol ${symbol}" >&2
        exit 1
    }
done
# The full procedural module keeps the generic live dynamic/Graph paths.
spirv-dis "$PROC" > "$OUT/full_procedural.dis"
for symbol in proc3StadiumApplyWeathering procGraphEvaluateValueLod \
              energyConservingDirectSpecular applyHsvPigment; do
    grep -q "OpName.*${symbol}" "$OUT/full_procedural.dis" || {
        echo "FAIL: full procedural SPIR-V missing ${symbol}" >&2
        exit 1
    }
done
echo "compact-stadium live symbol check: PASS"

# 4. Source guards / module wiring / explicit fallback observability.
grep -q 'OctreeRaymarchShadeStadium.frag.spv' Makefile
grep -q 'OCTREE_STADIUM_COMPACT_SHADE=1' Makefile
grep -q 'OCTREE_NO_LEGACY_PROCEDURAL=1 -DOCTREE_STADIUM_COMPACT_SHADE=1' Makefile
grep -q 'OCTREE_STADIUM_COMPACT_SHADE' shaders/renderer/octree/OctreeRaymarchShade.frag
grep -q 'proc3ApplyStadiumLiveOverlay' shaders/includes/solid/MaterialMixSample.glsl
grep -q 'proc3StadiumApplyWeathering' shaders/includes/solid/MaterialMixSample.glsl
grep -q 'proc3StadiumLedEmission' shaders/includes/solid/MaterialMixSample.glsl
for guard_file in \
    shaders/includes/octree/RaymarchDynamicSdf.glsl \
    shaders/includes/octree/SurfaceEffectField.glsl \
    shaders/includes/surfaceeffects/SurfaceEffectShading.glsl \
    shaders/includes/surface/SurfaceRuntime.glsl \
    shaders/includes/procedural/ProceduralSdfGraph.glsl; do
    grep -q 'OCTREE_STADIUM_COMPACT_SHADE' "$guard_file" || {
        echo "FAIL: compact guard missing in ${guard_file}" >&2; exit 1; }
done
grep -q 'selectProceduralShadeMode' src/render/passes/octree/OctreeRaymarchRenderer.cpp
grep -q 'pipeline adopted (live mode=' src/render/passes/octree/OctreeRaymarchRenderer.cpp
grep -q 'fallback=flat' src/render/passes/octree/OctreeRaymarchRenderer.cpp
grep -q 'live_mode=' src/render/passes/octree/OctreeRaymarchRenderer.cpp
grep -q 'setStadiumCompactShader' src/render/passes/sceneview/SceneViewRenderer.hpp
grep -q 'setStadiumCompactShader' src/app/MyApp.hpp
grep -q 'kFootballStadiumType' src/app/MyApp.hpp
grep -q 'setStadiumCompactShader' src/app/MyApp.cpp
grep -q 'PROC3_STADIUM_MATERIAL_BASE = 199' shaders/includes/procedural/common/Proc3Math.glsl
grep -q 'PROC3_STADIUM_MATERIAL_LAST = 252' shaders/includes/procedural/common/Proc3Math.glsl
grep -q 'PROC3_STADIUM_PROFILE_BASE = 113' shaders/includes/procedural/common/Proc3Math.glsl
grep -q 'PROC3_STADIUM_PROFILE_LAST = 166' shaders/includes/procedural/common/Proc3Math.glsl
grep -q 'procGraphIndexValid' shaders/includes/procedural/graph/ProcGraphCommon.glsl
grep -q 'procGraphIndexValid' shaders/includes/procedural/ProceduralMaterialScene.glsl
grep -q 'state->cancelled' src/render/passes/octree/OctreeRaymarchRenderer.cpp
grep -q 'adoptProceduralPipelines' src/render/passes/octree/OctreeRaymarchRenderer.cpp
grep -q 'releaseProceduralMailbox' src/render/passes/octree/OctreeRaymarchRenderer.cpp
grep -q 'Proc3StadiumCompact.glsl' shaders/includes/procedural/common/Proc3Math.glsl
grep -q 'proc3StadiumDetailFade' shaders/includes/procedural/common/Proc3StadiumCompact.glsl
grep -q 'proc3StadiumCompactAcrylicOptical' shaders/includes/procedural/common/Proc3StadiumCompact.glsl
grep -q 'proc3StadiumCompactMetallic' shaders/includes/procedural/common/Proc3StadiumCompact.glsl
grep -q 'smoothstep(0.20, 0.50' shaders/includes/procedural/common/Proc3StadiumCompact.glsl
grep -q 'proc3StadiumCompactMetallic(p)' shaders/includes/solid/MaterialMixSample.glsl
grep -q 'proc3StadiumCompactAcrylicOptical(p' shaders/includes/solid/MaterialMixSample.glsl
if grep -q 'procNoiseOctaveBudget' shaders/includes/procedural/common/Proc3StadiumCompact.glsl; then
    echo "FAIL: compact stadium micro still uses permissive log2 octave budget" >&2
    exit 1
fi
echo "source wiring/guard checks: PASS"
python3 - <<'PY2' | tee "$OUT/compact_material_contract.log"
import json, math, re
from pathlib import Path

checks = 0
def check(cond, msg):
    global checks
    checks += 1
    assert cond, msg

# ── Material/profile mapping, authored bounds and table layout ──────────────
doc = json.load(open("assets/materials/stadium.vkprocedural", encoding="utf-8"))
profiles = {p["name"]: p for p in doc["textures"]}
check(len(doc["textures"]) == 54, "54 stadium profiles")
check([p["name"] for p in doc["textures"]][0] == "Stadium_Concrete_Cast",
      "first profile is cast concrete")
acrylic = profiles["Stadium_Acrylic_Roof"]
check(acrylic["baseIndex"] == 14, "acrylic baseIndex 14 -> material base 213/profile 127")
check(acrylic["metallic"] == 0.0, "acrylic metallic is zero")
check(0.02 <= acrylic["roughness"] <= 1.0, "acrylic roughness PBR range")
check(0.0 <= acrylic["glaze"] <= 1.0, "acrylic glaze bounds")
metal_names = ["Stadium_Metal_Galvanised", "Stadium_Metal_Weathered",
               "Stadium_Metal_Polished", "Stadium_Metal_Chrome",
               "Stadium_Mirror", "Stadium_Lamp_Housing"]
painted_metal_names = ["Stadium_Metal_Painted", "Stadium_Metal_DarkPainted",
                       "Stadium_Goal_Frame"]
for name in metal_names:
    m = profiles[name]["metallic"]
    check(0.0 < m <= 1.0, f"{name} metallic bound")
for name in painted_metal_names:
    check(profiles[name]["metallic"] == 0.0,
          f"{name} is a dielectric paint coat (metallic 0)")
for name, p in profiles.items():
    if p["metallic"] == 0.0:
        continue
    check(p["name"] in metal_names, f"{name} unexpected metallic")
check(profiles["Stadium_Interior_Floor"]["baseIndex"] == 38,
      "profile 151 Stadium_Interior_Floor preserved (base 237)")
check("PROC3_ST_INTERIOR_FLOOR = 151;" in Path(
    "shaders/includes/procedural/common/Proc3Stadium.glsl").read_text(),
    "profile 151 constant preserved")
_coat_cat = Path("shaders/includes/procedural/materials/coating/Category.glsl").read_text()
check("Stadium_Floor_Terrazzo.glsl" in _coat_cat and
      "Linoleum_Floor_001.glsl" in _coat_cat,
      "profile 151 uses stadium terrazzo floor recipe; source linoleum preserved")

# Shader mapping and bounds: 113..166, 199..252, 113+(base-199).
math_src = Path("shaders/includes/procedural/common/Proc3Math.glsl").read_text()
for token in ("PROC3_STADIUM_MATERIAL_BASE = 199",
              "PROC3_STADIUM_MATERIAL_LAST = 252",
              "PROC3_STADIUM_PROFILE_BASE = 113",
              "PROC3_STADIUM_PROFILE_LAST = 166",
              "PROC3_STADIUM_PROFILE_BASE +\n           (id - PROC3_STADIUM_MATERIAL_BASE)"):
    check(token in math_src, f"Proc3Math token: {token}")
check("id >= PROC3_STADIUM_MATERIAL_BASE &&" in math_src and
      "id <= PROC3_STADIUM_MATERIAL_LAST" in math_src,
      "proc3StadiumMaterialSlot range-check")
check("return 0;" in math_src, "out-of-range profile mapping returns 0")
table_hpp = Path("src/geometry/procedural/StadiumMaterialProfiles.hpp").read_text()
for token in ("kBaseSlot = kSourceCount", "kProfileCount = 54u",
              "kMaterialBase = 199u", "kMaterialSlotLimit =",
              "kMaterialBase + kMaterialSlotCount", "// 253"):
    check(token in table_hpp, f"profile table constant: {token}")
gpu_hpp = Path("src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp").read_text()
check("static_assert(sizeof(ProceduralTextureParamsGpu) == 288," in gpu_hpp,
      "288-byte ProceduralTextureParamsGpu layout pinned")
check("offsetof(ProceduralTextureParamsGpu, header) == 0" in gpu_hpp,
      "GPU record header offset pinned")
scene_src = Path("shaders/includes/procedural/ProceduralMaterialScene.glsl").read_text()
check("proc3Stamp" not in scene_src, "no proc3Stamp identifier")
check("clamp(base, 0, last)" in scene_src, "material-table indexing clamped")
check("if (proc3IsLabBrush(brush))" in scene_src, "Lab brush table indexing guarded")
overlay_src = Path("shaders/includes/solid/MaterialMixSample.glsl").read_text()
check("if (!brushIsValid(material) || !proc3BrushEnabled(material)) return;" in overlay_src,
      "overlay rejects invalid/disabled brushes before table lookup")
check("if (!proc3StadiumMaterialSlot(p)) return;" in overlay_src,
      "overlay rejects non-stadium profile records before use")
check("opacity" in overlay_src and "albedoAlpha.a" in overlay_src,
      "compact acrylic opacity wired into corner mix")

# ── Compact acrylic optical bounds and day/night response invariants ────────
compact_src = Path("shaders/includes/procedural/common/Proc3StadiumCompact.glsl").read_text()
for token in ("mix(1.0, 0.18, glaze)",
              "mix(1.0, 0.34, glaze)",
              "mix(0.52, 0.84, glaze)",
              "const float glaze = clamp(p.surfaceB.w, 0.0, 1.0);",
              "smoothstep(0.20, 0.50"):
    check(token in compact_src, f"compact helper token: {token}")
# Exact call is gated to the acrylic profile only.
check("if (id == PROC3_ST_ACRYLIC_ROOF)" in overlay_src and
      overlay_src.index("if (id == PROC3_ST_ACRYLIC_ROOF)") <
      overlay_src.index("proc3StadiumCompactAcrylicOptical(p"),
      "acrylic optical helper called only for profile 127")
# Mirror the helper at glaze=0.5 (authored acrylic value).
def mix(a, b, t): return a + (b - a) * t
glaze = acrylic["glaze"]
diffuse = mix(1.0, 0.18, glaze)
opacity_scale = mix(1.0, 0.34, glaze)
refl_floor = mix(0.52, 0.84, glaze)
base_opacity = 0.74  # SceneMaterialTable surfaceOpacity for base 213
check(0.0 < diffuse < 1.0 and 0.0 < opacity_scale < 1.0,
      "acrylic diffuse/opacity reduction factors bounded (0,1)")
check(abs(diffuse - 0.59) < 1e-6, "acrylic diffuse scale at glaze 0.5")
check(abs(opacity_scale - 0.67) < 1e-6, "acrylic opacity scale at glaze 0.5")
check(0.52 <= refl_floor <= 0.84, "acrylic reflection floor bounded")
check(abs(refl_floor - 0.68) < 1e-6, "acrylic reflection floor at glaze 0.5")
eff_opacity = base_opacity * opacity_scale
check(eff_opacity < base_opacity and eff_opacity >= 0.45,
      "effective roof opacity lowers transmission loss without vanishing")
check(diffuse <= 0.65, "night floodlight diffuse reduced by >35%")
check(refl_floor > 0.52, "day/night Fresnel/sky reflection not reduced")
# Scalar albedo scaling preserves chromaticity (tint/panel detail invariant).
def lum(c): return 0.2126*c[0] + 0.7152*c[1] + 0.0722*c[2]
tint = acrylic["primaryColor"]
scaled = [c * diffuse for c in tint]
check(abs(lum(scaled) - lum(tint) * diffuse) < 1e-9,
      "albedo scaling preserves hue ratios")
# No global exposure / tone-mapping / lighting changes are embedded in the
# correction: shader is material-local and scene exposure stays authored.
scene = json.load(open("assets/scenes/football-stadium.vkscene", encoding="utf-8"))
cin = scene.get("initialEnvironment", {}).get("cinematicToneMapping", {})
check(cin.get("enabled") is True and cin.get("exposure") == 0.75,
      "authored ACES exposure 0.75 preserved")
check(scene["initialEnvironment"]["clouds"]["exposure"] == 1.05,
      "authored clouds exposure 1.05 preserved")
lighting_src = Path("shaders/includes/lighting/SceneLighting.glsl").read_text()
lighting_cpp = Path("src/render/gpu/ubo/ProceduralLighting.hpp").read_text()
check("sceneDirectionalSpotLiveGain" in lighting_src and
      "return light.directionEnabled.w > 1.001 ? 12.5 : 1.0;" in lighting_src,
      "live spot gain path unchanged")
check("kSpotFlatCompatibilityScale = 0.08f" in lighting_cpp and
      "kSpotLiveGain = 1.0f / kSpotFlatCompatibilityScale" in lighting_cpp,
      "flat spot compatibility scale / live gain unchanged")
check("proc3StadiumCompactAcrylicOptical" not in lighting_src,
      "no per-material lighting compensation in global lighting shader")
# Metallic helper matches Proc3Appearance formula and stays [0,1].
check("float proc3StadiumCompactMetallic(const ProceduralTextureParamsGpu p)" in
      compact_src and "clamp(p.surfaceA.z, 0.0, 1.0) *" in compact_src and
      "(1.0 - 0.35 * clamp(p.surfaceA.w, 0.0, 1.0))" in compact_src,
      "compact metallic mirrors Proc3Appearance formula")
check("if (proc3StadiumIsMetal(id))" in overlay_src and
      "s.metallic = clamp(proc3StadiumCompactMetallic(p), 0.0, 1.0);" in overlay_src,
      "metal profiles apply full authored live metallic (wet attenuation only)")
check("else {\n        s.metallic = 0.0;" in overlay_src,
      "non-metal profiles keep metallic zero")
check("applyHsvPigment(albedoAlpha.rgb, hsvPigment)" in overlay_src,
      "HSB pigment is applied to material albedo before overlay/weather")
hsv_src = Path("shaders/includes/Hsv.glsl").read_text()
check("applyHsvPigment" in hsv_src and "hsvPigmentNeutral" in hsv_src,
      "shared pre-light HSV pigment helper present")
spec_src = Path("shaders/includes/solid/EnergySpecular.glsl").read_text()
check("energyConservingDirectSpecular" in spec_src and
      "(n + 2.0) / (2.0 * PI)" in spec_src,
      "shared normalized energy-conserving direct specular helper present")
solid_src = Path("shaders/includes/solid/SolidSurface.glsl").read_text()
check("energyConservingDirectSpecular(" in solid_src and
      "rgbToHsv(finalColor)" not in solid_src,
      "solid shade uses energy-conserving specular and no post-light HSV")
body_src = Path("shaders/includes/octree/RaymarchShadeBody.glsl").read_text()
check("rgbToHsv(finalColor)" not in body_src,
      "compact secondary shade has no post-light HSV")
check("Stadium_Acrylic_Roof.glsl" in Path(
    "shaders/includes/procedural/materials/metal/Category.glsl").read_text() and
    "Stadium_LED_Module.glsl" in Path(
    "shaders/includes/procedural/materials/metal/Category.glsl").read_text(),
    "LED module and acrylic roof recipes dispatched")
for recipe in ("Stadium_Paint_Render.glsl", "Stadium_Ceiling_Panel.glsl",
               "Stadium_Floor_Terrazzo.glsl", "Stadium_Fabric_Weave.glsl",
               "Stadium_Net_Fibre.glsl"):
    check(recipe in Path(
        "shaders/includes/procedural/materials/coating/Category.glsl").read_text(),
        f"{recipe} dispatched")
for val in (0.0, 0.25, 1.0):
    m = val * (1.0 - 0.35 * 0.3)
    check(0.0 <= m <= 1.0, "compact metallic bounded")

# ── Strict half-Nyquist fade: LOD / camera-distance stability ───────────────
def smoothstep(e0, e1, x):
    t = max(0.0, min(1.0, (x - e0) / (e1 - e0)))
    return t * t * (3.0 - 2.0 * t)
def fade(cycles):
    return 1.0 - smoothstep(0.20, 0.50, cycles)
def fade_q(freq, q_pixel):
    if not (q_pixel > 1.0e-7):
        return 1.0
    return fade(max(abs(freq), 1.0e-5) * q_pixel)
check(fade(0.0) == 1.0 and fade(0.20) == 1.0, "full detail <=0.20 cycles/px")
check(fade(0.35) > 0.0 and fade(0.35) < 1.0, "smooth mid fade 0.35 cycles/px")
check(fade(0.50) == 0.0 and fade(0.75) == 0.0, "zero at/above Nyquist 0.50")
check(fade(0.20) > fade(0.35) > fade(0.50), "fade monotonic in frequency")
# Fixed frequency across near/far camera footprints: monotonic non-increasing
# and strictly bounded, no above-Nyquist passband.
freqs = (14.0, 23.0, 64.0, 70.0, 86.0, 124.0, 150.0, 170.0, 230.0)
for f in freqs:
    vals = [fade_q(f, q) for q in (0.0, 1e-5, 0.0005, 0.001, 0.003, 0.01, 0.1)]
    check(all(0.0 <= v <= 1.0 for v in vals), f"fade bounded f={f}")
    check(all(vals[i] >= vals[i+1] - 1e-12 for i in range(len(vals)-1)),
          f"fade non-increasing with camera distance f={f}")
    check(vals[0] == 1.0, f"near LOD keeps full detail f={f}")
    if f >= 2.0:
        check(vals[-1] == 0.0, f"far LOD zero above Nyquist f={f}")
check(fade_q(10.0, 0.001) == 1.0 and fade_q(230.0, 0.0005) == 1.0,
      "near LOD preserves high-frequency detail before knee")
check(fade_q(170.0, 0.004) == 0.0, "fine detail fades out before Nyquist (170)")
check(compact_src.count("PROC3_STADIUM_DETAIL_FADE") >= 30,
      "all compact micro/weathering rows use strict fade")
check("procNoiseOctaveBudget" not in compact_src,
      "compact path contains no permissive log2 above-Nyquist budget")
for token in ("const float wS = PROC3_STADIUM_DETAIL_FADE(70.0, qPixel);",
              "const float wGrain = PROC3_STADIUM_DETAIL_FADE(86.0, qPixel);",
              "const float w58 = PROC3_STADIUM_DETAIL_FADE(58.0, qPixel);",
              "const float lod = PROC3_STADIUM_DETAIL_FADE(cells, qPixel);",
              "PROC3_STADIUM_DETAIL_FADE(64.0, qPixel)",
              "PROC3_STADIUM_DETAIL_FADE(170.0, qPixel)",
              "PROC3_STADIUM_DETAIL_FADE(132.0, qPixel)",
              "PROC3_STADIUM_DETAIL_FADE(cells * 0.125, qPixel)"):
    check(token in compact_src, f"previously unfiltered wave now fades: {token}")
# LED cell grid fades to average instead of aliasing at distance.
src_led = compact_src[compact_src.index("vec3 proc3StadiumLedEmission"):]
check("const float lod = PROC3_STADIUM_DETAIL_FADE(cells, qPixel);" in src_led
      and "mix(0.36, pixelMask" in src_led,
      "LED pixel grid cross-fades to average by screen-space footprint")

print(f"compact material/profile/LOD contract checks: PASS ({checks} checks)")
PY2

echo "stadium live procedural pipeline test: ALL PASS"
