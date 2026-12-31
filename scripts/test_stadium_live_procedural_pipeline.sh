#!/usr/bin/env bash
# CPU/static/SPIR-V contract tests for the live procedural shading pipeline:
# RADV Mesa 25.2.8 compact-stadium module selection, probe log parsing
# (compile/adoption/live-variant vs flat fallback), shader variant artifacts,
# SPIR-V validation and flat-path baseline preservation.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="logs/stadium-live-procedural-validation/tests"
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
expected_flat_hash="1773ae3f8f7ca8857e69e3cb82c537c018edd0026d6ce33e68db0338d70b0a40"
flat_hash=$(sha256sum "$FLAT" | awk '{print $1}')
if [ "$flat_hash" != "$expected_flat_hash" ]; then
    echo "FAIL: flat solid-shade SPIR-V changed (got ${flat_hash}, baseline ${expected_flat_hash})" >&2
    exit 1
fi
sha256sum "$FLAT" "$PROC" "$COMPACT" "$VERT" > "$OUT/shader_hashes.txt"
cat "$OUT/shader_hashes.txt"

spirv-dis "$COMPACT" > "$OUT/compact_stadium.dis"
for symbol in proc3StadiumMicroHeight proc3StadiumApplyWeathering \
              proc3StadiumLedEmission proc3StadiumIsOptical \
              proc3StadiumDecodeWeather; do
    grep -q "OpName.*${symbol}" "$OUT/compact_stadium.dis" || {
        echo "FAIL: compact-stadium SPIR-V missing live stadium symbol ${symbol}" >&2
        exit 1
    }
done
# The full procedural module keeps the generic live dynamic/Graph paths.
spirv-dis "$PROC" > "$OUT/full_procedural.dis"
for symbol in proc3StadiumApplyWeathering procGraphEvaluateValueLod; do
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
echo "source wiring/guard checks: PASS"
echo "stadium live procedural pipeline test: ALL PASS"
