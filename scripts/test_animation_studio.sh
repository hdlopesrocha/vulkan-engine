#!/usr/bin/env bash
# Animation Studio tests.
#
# Default (fast, no GPU): deterministic AnimationClock tests, animation data
# model / interpolation / modifiers / camera presets / project JSON tests and
# offline render-manifest tests.
#
# With --gpu (or ANIMATION_STUDIO_GPU=1): additionally exercises the real
# Vulkan offline pipeline through bin/app (requires `make -j8 debug` and a
# working Vulkan device):
#   * PNG image sequence + manifest (3 frames) and validation-clean log
#   * exactly 30 frames for one second, ordered, exact i/30 timestamps
#   * MP4 two-stage (H.264) and streaming MP4 with imported AAC audio
#   * per-sequence effect animations (bullet/smoke + particle physics) rendered
#     to distinct MP4 files on their own local timelines
#   * encoding a completed image sequence without rendering
#   * EXR sequence structure/header/scanline + two-stage EXR->MP4 encode
#   * interrupted render (cancel after 2 frames) + resume (skips completed)
#   * temporal supersampling / motion blur accumulation
#   * crossfade overlap rendering (9 frames, linear-light dissolve check)
#   * independent-frame render (start frame 2) vs sequential frames 0..2
#   * deterministic video-scene repeat/direct render checks
#   * visual reproducibility between repeated renders (png_diff tolerance)
set -euo pipefail
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
cd "$(dirname "$0")/.."

RUN_GPU="${ANIMATION_STUDIO_GPU:-0}"
for arg in "$@"; do
    case "$arg" in
        --gpu) RUN_GPU=1 ;;
        --cpu) RUN_GPU=0 ;;
        *) echo "usage: $0 [--gpu|--cpu]" >&2; exit 2 ;;
    esac
done

mkdir -p logs/animation-studio logs/animation-command-lab
OUT_DIR="${TMPDIR:-/tmp}"
CORE_SRCS=(
    src/core/io/JsonWriter.cpp
    src/core/io/GeoJsonValue.cpp
    src/core/animation/AnimationClock.cpp
    src/core/animation/AnimationValue.cpp
    src/core/animation/AnimationModifier.cpp
    src/core/animation/AnimationTrack.cpp
    src/core/character/CharacterBoneId.cpp
    src/core/character/FacialAction.cpp
    src/core/character/FacialExpression.cpp
    src/core/animation/AnimationPropertyRegistry.cpp
    src/core/animation/AnimationSequence.cpp
    src/core/animation/OverlayLayer.cpp
    src/core/animation/OverlayLayerType.cpp
    src/core/animation/CameraPresetFactory.cpp
    src/core/animation/AnimationProject.cpp
    src/core/animation/PlanetaryCameraTrajectory.cpp
    src/core/animation/PlanetaryTrajectoryKey.cpp
    src/core/animation/LunarBodyReference.cpp
    src/core/animation/EarthBodyReference.cpp
    src/core/planetary/CelestialBodyState.cpp
    src/core/planetary/PlanetaryBodyId.cpp
    src/core/planetary/PlanetaryFrameSystem.cpp
    src/core/planetary/PlanetaryGeodeticCoordinate.cpp
    src/core/planetary/PlanetaryReferenceFrame.cpp
    src/core/planetary/PlanetaryRenderOrigin.cpp
    src/core/planetary/PlanetaryRigidTransform.cpp
    src/core/animation/AnimationJson.cpp
    src/core/animation/AnimationCommandStatus.cpp
    src/core/animation/AnimationRecordingMode.cpp
    src/core/animation/AnimationExtrapolationMode.cpp
    src/core/animation/AnimationCommand.cpp
    src/core/animation/AnimationAsset.cpp
    src/core/animation/AnimationAssetManifest.cpp
    src/core/animation/AnimationSceneRecipe.cpp
    src/core/animation/AnimationSimulationConfig.cpp
    src/core/animation/AnimationSimulationState.cpp
    src/core/animation/AnimationSimulationRuntime.cpp
    src/core/animation/AnimationCommandLog.cpp
    src/core/animation/AnimationCommandRegistry.cpp
    src/core/animation/AnimationCpuSceneHost.cpp
    src/core/animation/AnimationLogicalCheckpoint.cpp
    src/core/animation/AnimationCommandRuntime.cpp
    src/core/voice/VoiceExpression.cpp
    src/core/voice/SpeechTimingJson.cpp
    src/core/voice/SpeechClipEventType.cpp
    src/core/voice/SpeechTiming.cpp
    src/core/voice/Phoneme.cpp
    src/core/voice/Viseme.cpp
    src/core/voice/SpeechAlignmentSource.cpp
    src/core/settings/SdfWallDestructionSettings.cpp
    src/core/settings/SdfMasonryWallDestructionSettings.cpp
    src/core/settings/MatrixSphereSettings.cpp
)
COMMAND_SRCS=(
    src/geometry/sdf/composition/BrushEntryJson.cpp
    src/geometry/sdf/composition/CompositeBrush.cpp
    src/commands/animation/AnimationCommandFactory.cpp
    src/core/commands/CommandManager.cpp
    src/core/events/EventManager.cpp
    src/app/commands/CommandRouter.cpp
)

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/animation_clock_test.cpp \
    src/core/animation/AnimationClock.cpp \
    -o "$OUT_DIR/animation_clock_test"
"$OUT_DIR/animation_clock_test" | tee logs/animation-studio/animation_clock_test.log

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    $SETTINGS_DOC_SRCS src/core/io/DocumentJson.cpp \
    tests/animation_project_test.cpp \
    "${CORE_SRCS[@]}" \
    -o "$OUT_DIR/animation_project_test"
"$OUT_DIR/animation_project_test" | tee logs/animation-command-lab/animation_project_test.log

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -I. -Ithird_party \
    $SETTINGS_DOC_SRCS src/core/io/DocumentJson.cpp \
    tests/animation_command_test.cpp \
    "${CORE_SRCS[@]}" "${COMMAND_SRCS[@]}" \
    -o "$OUT_DIR/animation_command_test"
"$OUT_DIR/animation_command_test" | tee logs/animation-command-lab/animation_command_test.log

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    $SETTINGS_DOC_SRCS \
    tests/animation_weather_test.cpp \
    src/world/weather/WeatherSystem.cpp \
    src/world/weather/AtmosphereScaleMode.cpp \
    src/world/weather/CloudDynamicsSettings.cpp \
    src/world/weather/CloudMorphologyProfile.cpp \
    src/world/weather/CloudMorphologySettings.cpp \
    src/world/weather/WeatherEvolution.cpp \
    src/world/weather/WeatherEvolutionMode.cpp \
    src/world/weather/WeatherEvolutionSettings.cpp \
    src/world/weather/WeatherEvolutionStage.cpp \
    src/world/weather/WeatherLabModel.cpp \
    src/world/weather/WeatherRegion.cpp \
    src/world/weather/WeatherRegionType.cpp \
    src/world/weather/WeatherScenario.cpp \
    src/world/weather/WaterProfiles.cpp \
    src/world/weather/PrecipitationKind.cpp \
    src/world/weather/PrecipitationSettings.cpp \
    src/world/weather/SurfaceWaterSettings.cpp \
    src/world/weather/WeatherSimulation.cpp \
    src/world/weather/SolarCalculator.cpp \
    src/world/weather/document/ClimateHemisphere.cpp \
    src/world/weather/document/DailyCyclePhase.cpp \
    src/world/weather/document/DailyCycleSample.cpp \
    src/world/weather/document/MonthlyClimateSample.cpp \
    src/world/weather/document/WeatherAstronomyConfig.cpp \
    src/world/weather/document/WeatherAuroraConfig.cpp \
    src/world/weather/document/WeatherDistribution.cpp \
    src/world/weather/document/WeatherDocument.cpp \
    src/world/weather/document/WeatherDocumentLibrary.cpp \
    src/world/weather/document/WeatherDocumentMetadata.cpp \
    src/world/weather/document/WeatherEventDefinition.cpp \
    src/world/weather/document/WeatherEventType.cpp \
    src/world/weather/document/WeatherProfileReference.cpp \
    src/world/weather/document/WeatherSeasonPhaseType.cpp \
    src/world/weather/document/WeatherSeasonalPhase.cpp \
    src/world/weather/document/WeatherSimulationConfig.cpp \
    src/world/weather/document/WeatherSimulationProfile.cpp \
    src/world/weather/document/WeatherStateJson.cpp \
    src/core/io/DocumentJson.cpp \
    src/world/weather/WeatherState.cpp \
    src/world/weather/WeatherPreset.cpp \
    src/world/weather/WeatherSeason.cpp \
    src/world/weather/WeatherTimeOfDay.cpp \
    src/world/weather/SnowSettings.cpp \
    src/world/weather/DustSettings.cpp \
    src/world/weather/StarSettings.cpp \
    src/world/weather/NightSettings.cpp \
    src/world/weather/MoonSettings.cpp \
    src/world/weather/AuroraSettings.cpp \
    src/world/lighting/LightCollection.cpp \
    src/world/lighting/Light.cpp \
    src/world/lighting/DirectionalLight.cpp \
    src/world/lighting/PointLight.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/animation/AnimationJson.cpp \
    src/core/animation/AnimationSimulationConfig.cpp \
    src/core/animation/AnimationSimulationState.cpp \
    src/core/animation/AnimationSimulationRuntime.cpp \
    -o "$OUT_DIR/animation_weather_test"
"$OUT_DIR/animation_weather_test" | tee logs/animation-command-lab/animation_weather_test.log

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/animation_offline_test.cpp \
    src/render/offline/RenderManifest.cpp \
    src/render/offline/ExportRecovery.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/GeoJsonValue.cpp \
    -o "$OUT_DIR/animation_offline_test"
"$OUT_DIR/animation_offline_test" | tee logs/animation-studio/animation_offline_test.log

OVERLAY_FFMPEG_CFLAGS=()
OVERLAY_FFMPEG_LIBS=()
if pkg-config --exists libavformat libavcodec libavutil libswscale libswresample; then
    OVERLAY_FFMPEG_CFLAGS=(-DHAVE_FFMPEG $(pkg-config --cflags libavformat libavcodec libavutil libswscale libswresample))
    OVERLAY_FFMPEG_LIBS=($(pkg-config --libs libavformat libavcodec libavutil libswscale libswresample))
fi
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    "${OVERLAY_FFMPEG_CFLAGS[@]}" \
    tests/animation_overlay_test.cpp \
    src/render/offline/OverlayCompositor.cpp \
    src/render/offline/OverlayVideoDecoder.cpp \
    src/core/animation/OverlayLayer.cpp \
    src/core/animation/OverlayLayerType.cpp \
    "${OVERLAY_FFMPEG_LIBS[@]}" \
    -o "$OUT_DIR/animation_overlay_test"
"$OUT_DIR/animation_overlay_test" | tee logs/animation-studio/animation_overlay_test.log

if [ "$RUN_GPU" != "1" ]; then
    echo "Animation Studio CPU tests passed (run with --gpu for the headless Vulkan/encoder acceptance suite)."
    exit 0
fi

BIN="./bin/app"
if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2
    exit 1
fi
if ! command -v ffprobe >/dev/null 2>&1; then
    echo "FAIL: ffprobe is required for the MP4 acceptance checks" >&2
    exit 1
fi

APP_ABS="$(realpath "$BIN")"
LOG_DIR="$(realpath logs/animation-studio)"
RUN_CWD="/tmp/opencode/vulkan-animation-studio-test-cwd"
rm -rf "$RUN_CWD"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "$RUN_CWD/${name}"
done
if [ -f bin/pipeline_cache.bin ]; then
    cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
fi

# Generate a small stereo 48 kHz test tone for AAC sync/encode verification.
python3 - "$RUN_CWD/test_tone.wav" <<'PY'
import math, struct, sys, wave
path = sys.argv[1]
with wave.open(path, "wb") as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000)
    frames = []
    for i in range(int(0.5 * 48000)):
        v = int(12000 * math.sin(2 * math.pi * 440 * i / 48000))
        frames.append(struct.pack("<hh", v, v))
    w.writeframes(b"".join(frames))
PY

common_env() {
    env VULKAN_TEST_SCENE=1 VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 \
        VULKAN_GRAPHICS_QUALITY=maximum \
        VULKAN_ANIMATION_WIDTH=320 VULKAN_ANIMATION_HEIGHT=180 "$@"
}

run_autotest() {
    local log="$1"; shift
    (cd "$RUN_CWD" && common_env "$@" timeout 900 "$APP_ABS" > "$log" 2>&1)
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" >/dev/null; then
        echo "FAIL: Vulkan validation/device-loss error in $log" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" | head >&2
        exit 1
    fi
    if ! grep -q '\[AnimationStudioTest\] complete' "$log"; then
        echo "FAIL: autotest did not finish in $log" >&2
        tail -30 "$log" >&2
        exit 1
    fi
    if grep -q '\[AnimationStudioTest\] complete.*failed=[1-9]' "$log"; then
        echo "FAIL: autotest reported failed frames in $log" >&2
        grep '\[AnimationStudioTest\] complete' "$log" | tail -2 >&2
        exit 1
    fi
}

run_video_autotest() {
    local log="$1"; shift
    (cd "$RUN_CWD" && env VULKAN_TEST_SCENE=1 VULKAN_HIDE_UI=1 \
        VULKAN_GRAPHICS_QUALITY=maximum \
        VULKAN_TEST_SHAPE=70 VULKAN_TEST_SCENE_CLEAN=1 \
        VULKAN_ANIMATION_WIDTH=320 VULKAN_ANIMATION_HEIGHT=180 \
        "$@" timeout 900 "$APP_ABS" > "$log" 2>&1)
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" >/dev/null; then
        echo "FAIL: Vulkan validation/device-loss error in $log" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" | head >&2
        exit 1
    fi
    if ! grep -q '\[AnimationStudioTest\] complete' "$log"; then
        echo "FAIL: autotest did not finish in $log" >&2
        tail -30 "$log" >&2
        exit 1
    fi
    if grep -q '\[AnimationStudioTest\] complete.*failed=[1-9]' "$log"; then
        echo "FAIL: autotest reported failed frames in $log" >&2
        grep '\[AnimationStudioTest\] complete' "$log" | tail -2 >&2
        exit 1
    fi
}

echo
echo "=== GPU: PNG sequence + manifest + validation ==="
PNG_DIR="${LOG_DIR}/gpu_png"
rm -rf "$PNG_DIR"; mkdir -p "$PNG_DIR"
run_autotest "$PNG_DIR/run.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_OUTPUT="$PNG_DIR"
for f in frame_000000.png frame_000001.png frame_000002.png manifest.json animation_project.anim.json; do
    [ -s "$PNG_DIR/$f" ] || { echo "FAIL: missing PNG test output $f" >&2; exit 1; }
done
if grep -q "\[Droplets\] simulation ready" "$PNG_DIR/run.log"; then
    echo "FAIL: Main/default render unexpectedly built the droplet simulation" >&2; exit 1
fi
if grep -q "\[SdfRenderer\] scene: smoke instances" "$PNG_DIR/run.log"; then
    echo "FAIL: Main/default render unexpectedly enabled the smoke/bullet scene" >&2; exit 1
fi
grep -q "\[SdfRenderer\] scene: smoke DISABLED/empty" "$PNG_DIR/run.log" || {
    echo "FAIL: expected Main/default SDF smoke scene to be disabled" >&2; exit 1
}
echo "ok: Main/default render leaves smoke, bullet and droplet effects disabled"
python3 - "$PNG_DIR/manifest.json" <<'PYCHECK'
import json, sys
m = json.load(open(sys.argv[1]))
assert m["completedFrames"] == 3, m
assert m["frameRate"]["numerator"] == 30 and m["frameRate"]["denominator"] == 1, m
assert m["outputMode"] == "image_sequence" and m["missingFrames"] == [], m
assert all(e["status"] == "complete" and e["frame"] == i for i, e in enumerate(m["frames"])), m
assert all(e["bytes"] > 0 and e["checksum"] != "0" for e in m["frames"]), m
ts = [e["timestamp"] for e in m["frames"]]
assert abs(ts[0] - 0.0) < 1e-12 and abs(ts[1] - 1/30) < 1e-12, ts
print("ok: PNG manifest (3 frames, 30 FPS, exact timestamps, checksums)")
PYCHECK

echo
echo "=== GPU: exactly 30 frames for one second (no skipped frames) ==="
SEC_DIR="${LOG_DIR}/gpu_30fps"
rm -rf "$SEC_DIR"; mkdir -p "$SEC_DIR"
run_autotest "$SEC_DIR/run.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=30 VULKAN_ANIMATION_OUTPUT="$SEC_DIR"
python3 - "$SEC_DIR/manifest.json" <<'PYCHECK'
import json, sys
m = json.load(open(sys.argv[1]))
frames = m["frames"]
assert m["completedFrames"] == 30 and len(frames) == 30, m["completedFrames"]
assert [e["frame"] for e in frames] == list(range(30)), "frame ordering/skip violation"
for i, e in enumerate(frames):
    assert e["status"] == "complete", (i, e)
    assert abs(e["timestamp"] - i / 30.0) < 1e-12, (i, e["timestamp"])
print("ok: 30 ordered frames at exact i/30 timestamps (1.000 s)")
PYCHECK

echo
echo "=== GPU: visual reproducibility (repeat render tolerance) ==="
PNG_DIR2="${LOG_DIR}/gpu_png_repeat"
rm -rf "$PNG_DIR2"; mkdir -p "$PNG_DIR2"
run_autotest "$PNG_DIR2/run.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_OUTPUT="$PNG_DIR2"
python3 - "$PNG_DIR/frame_000002.png" "$PNG_DIR2/frame_000002.png" <<'PYCHECK'
import subprocess, sys
out = subprocess.check_output(["python3", "scripts/png_diff.py", sys.argv[1], sys.argv[2]], text=True)
print(out.strip())
vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
assert float(vals["mean"]) <= 0.05, out
assert float(vals["differing"]) <= 0.5, out
PYCHECK
echo "ok: repeated render within tolerance"

echo
echo "=== GPU: independent-frame render vs sequential ==="
DIRECT_DIR="${LOG_DIR}/gpu_png_direct"
rm -rf "$DIRECT_DIR"; mkdir -p "$DIRECT_DIR"
run_autotest "$DIRECT_DIR/run.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=1 VULKAN_ANIMATION_START=2 VULKAN_ANIMATION_OUTPUT="$DIRECT_DIR"
python3 - "$PNG_DIR/frame_000002.png" "$DIRECT_DIR/frame_000002.png" <<'PYCHECK'
import subprocess, sys
out = subprocess.check_output(["python3", "scripts/png_diff.py", sys.argv[1], sys.argv[2]], text=True)
print(out.strip())
vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
assert float(vals["mean"]) <= 0.05, out
assert float(vals["differing"]) <= 0.5, out
PYCHECK
echo "ok: direct frame 2 matches sequential frames 0..2 within tolerance"

echo
echo "=== GPU: deterministic video scene ==="
VID_DIR="${LOG_DIR}/gpu_video_det"
rm -rf "$VID_DIR"; mkdir -p "$VID_DIR"
run_video_autotest "$VID_DIR/run1.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=2 VULKAN_ANIMATION_OUTPUT="$VID_DIR"
run_video_autotest "$VID_DIR/run2.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=2 VULKAN_ANIMATION_OUTPUT="${VID_DIR}/repeat"
python3 - "$VID_DIR" <<'PYCHECK'
import subprocess, sys
for f in ("frame_000000.png", "frame_000001.png"):
    out = subprocess.check_output(["python3", "scripts/png_diff.py",
                                   f"{sys.argv[1]}/{f}", f"{sys.argv[1]}/repeat/{f}"], text=True)
    vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
    assert float(vals["mean"]) <= 0.05, (f, out)
    assert float(vals["differing"]) <= 0.5, (f, out)
print("ok: repeated video-scene renders match within tolerance")
PYCHECK
VID_DIRECT="${LOG_DIR}/gpu_video_direct"
rm -rf "$VID_DIRECT"; mkdir -p "$VID_DIRECT"
run_video_autotest "$VID_DIRECT/run.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=1 VULKAN_ANIMATION_START=1 VULKAN_ANIMATION_OUTPUT="$VID_DIRECT"
python3 - "$VID_DIR/frame_000001.png" "$VID_DIRECT/frame_000001.png" <<'PYCHECK'
import subprocess, sys
out = subprocess.check_output(["python3", "scripts/png_diff.py", sys.argv[1], sys.argv[2]], text=True)
print(out.strip())
vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
assert float(vals["mean"]) <= 0.05, out
assert float(vals["differing"]) <= 0.5, out
PYCHECK
echo "ok: direct video frame 1 matches sequential frame 1 within tolerance"

echo
echo "=== GPU: MP4 two-stage (H.264 + AAC) ==="
MP4_DIR="${LOG_DIR}/gpu_mp4"
rm -rf "$MP4_DIR"; mkdir -p "$MP4_DIR"
run_autotest "$MP4_DIR/run.log" VULKAN_ANIMATION_AUTOTEST=mp4 \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_AUDIO="${RUN_CWD}/test_tone.wav" \
    VULKAN_ANIMATION_OUTPUT="$MP4_DIR"
[ -s "$MP4_DIR/autotest.mp4" ] || { echo "FAIL: two-stage MP4 missing" >&2; exit 1; }
ffprobe -v error -show_entries stream=codec_name,codec_type,width,height,r_frame_rate,nb_frames,duration,sample_rate,channels -of json "$MP4_DIR/autotest.mp4" > "$MP4_DIR/probe.json"
python3 - "$MP4_DIR/probe.json" <<'PYCHECK'
import json, sys
j = json.load(open(sys.argv[1]))
streams = j["streams"]
v = [s for s in streams if s["codec_type"] == "video"][0]
a = [s for s in streams if s["codec_type"] == "audio"]
assert v["codec_name"] == "h264" and v["width"] == 320 and v["height"] == 180, v
assert v["r_frame_rate"] == "30/1" and int(v["nb_frames"]) == 3, v
assert abs(float(v["duration"]) - 0.1) < 1e-3, v
assert a and a[0]["codec_name"] == "aac" and a[0]["sample_rate"] == "48000", a
assert abs(float(a[0]["duration"]) - 0.1) <= 0.02, a
print("ok: two-stage MP4 H.264 3 frames @30fps + AAC audio")
PYCHECK

echo
echo "=== GPU: MP4 streaming + AAC ==="
STREAM_DIR="${LOG_DIR}/gpu_stream"
rm -rf "$STREAM_DIR"; mkdir -p "$STREAM_DIR"
run_autotest "$STREAM_DIR/run.log" VULKAN_ANIMATION_AUTOTEST=stream \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_AUDIO="${RUN_CWD}/test_tone.wav" \
    VULKAN_ANIMATION_OUTPUT="$STREAM_DIR"
[ -s "$STREAM_DIR/autotest.mp4" ] || { echo "FAIL: streaming MP4 missing" >&2; exit 1; }
ffprobe -v error -show_entries stream=codec_name,codec_type,r_frame_rate,nb_frames,duration -of json "$STREAM_DIR/autotest.mp4" > "$STREAM_DIR/probe.json"
python3 - "$STREAM_DIR/probe.json" <<'PYCHECK'
import json, sys
streams = json.load(open(sys.argv[1]))["streams"]
v = [s for s in streams if s["codec_type"] == "video"][0]
a = [s for s in streams if s["codec_type"] == "audio"]
assert v["codec_name"] == "h264" and v["r_frame_rate"] == "30/1" and int(v["nb_frames"]) == 3, v
assert abs(float(v["duration"]) - 0.1) < 1e-3, v
assert a and a[0]["codec_name"] == "aac", a
print("ok: streaming MP4 H.264 3 frames @30fps + AAC audio")
PYCHECK

echo
echo "=== GPU: encode completed image sequence without re-rendering ==="
rm -f "$MP4_DIR/autotest.mp4"
run_autotest "$MP4_DIR/run_encode_only.log" VULKAN_ANIMATION_AUTOTEST=encode \
    VULKAN_ANIMATION_OUTPUT="$MP4_DIR"
[ -s "$MP4_DIR/autotest.mp4" ] || { echo "FAIL: encode-only MP4 missing" >&2; exit 1; }
if grep -q "offline render start" "$MP4_DIR/run_encode_only.log"; then
    echo "FAIL: encode-only mode rendered frames again" >&2; exit 1
fi
echo "ok: completed image sequence encoded without rendering"

echo
echo "=== GPU: EXR image sequence + header/scanline + two-stage MP4 ==="
EXR_DIR="${LOG_DIR}/gpu_exr"
rm -rf "$EXR_DIR"; mkdir -p "$EXR_DIR"
run_autotest "$EXR_DIR/run.log" VULKAN_ANIMATION_AUTOTEST=exr \
    VULKAN_ANIMATION_FRAMES=2 VULKAN_ANIMATION_OUTPUT="$EXR_DIR"
for f in frame_000000.exr frame_000001.exr manifest.json; do
    [ -s "$EXR_DIR/$f" ] || { echo "FAIL: missing EXR test output $f" >&2; exit 1; }
done
python3 - "$EXR_DIR/frame_000000.exr" <<'PYCHECK'
import struct, sys
path = sys.argv[1]
d = open(path, "rb").read()
assert len(d) >= 8 and struct.unpack("<I", d[:4])[0] == 0x01312f76, "bad EXR magic"
ver = struct.unpack("<I", d[4:8])[0]
assert (ver & 0xff) == 2 and (ver & ~0xff) == 0, f"bad EXR version flags {ver:#x}"
pos = 8
attrs = {}
def cstr(p):
    end = d.index(b"\x00", p)
    return d[p:end].decode("ascii"), end + 1
while True:
    name, pos = cstr(pos)
    if not name:
        break
    typ, pos = cstr(pos)
    size = struct.unpack("<I", d[pos:pos+4])[0]
    pos += 4
    attrs[name] = (typ, d[pos:pos+size])
    pos += size
assert attrs.get("compression", ("", b""))[1] == b"\x00", "EXR must be uncompressed"
chtype, chdata = attrs["channels"]
assert chtype == "chlist" and chdata.endswith(b"\x00")
channels = []
cp = 0
while cp < len(chdata) and chdata[cp] != 0:
    end = chdata.index(b"\x00", cp)
    name = chdata[cp:end].decode("ascii")
    cp = end + 1
    pixel_type = struct.unpack("<i", chdata[cp:cp+4])[0]
    xs, ys = struct.unpack("<ii", chdata[cp+8:cp+16])
    assert pixel_type == 1 and xs == 1 and ys == 1, (name, pixel_type, xs, ys)
    channels.append(name)
    cp += 16
assert channels == ["A", "B", "G", "R"], channels
dtyp, dwin = attrs["dataWindow"]
assert dtyp == "box2i" and len(dwin) == 16
x0, y0, x1, y1 = struct.unpack("<iiii", dwin)
w, h = x1 - x0 + 1, y1 - y0 + 1
assert (x0, y0, w, h) == (0, 0, 320, 180), (x0, y0, w, h)
table = pos
scan_bytes = w * 4 * 2
assert len(d) >= table + h * 8 + h * (8 + scan_bytes), "EXR truncated"
for y in range(h):
    off = struct.unpack("<Q", d[table + y*8:table + y*8 + 8])[0]
    sy, ds = struct.unpack("<ii", d[off:off+8])
    assert sy == y and ds == scan_bytes, (y, sy, ds)
    if y == 0:
        alpha = struct.unpack("<H", d[off+8:off+10])[0]
        assert alpha == 0x3c00, f"EXR alpha half != 1.0: {alpha:#x}"
last_off = struct.unpack("<Q", d[table + (h-1)*8:table + (h-1)*8 + 8])[0]
assert len(d) == last_off + 8 + scan_bytes, "EXR trailing/short data"
print("ok: EXR header/channels/dataWindow/offset table/scanlines and alpha half valid")
PYCHECK
run_autotest "$EXR_DIR/run_encode_only.log" VULKAN_ANIMATION_AUTOTEST=encode \
    VULKAN_ANIMATION_OUTPUT="$EXR_DIR"
[ -s "$EXR_DIR/autotest.mp4" ] || { echo "FAIL: EXR two-stage MP4 missing" >&2; exit 1; }
if grep -q "offline render start" "$EXR_DIR/run_encode_only.log"; then
    echo "FAIL: EXR encode-only mode rendered frames again" >&2; exit 1
fi
ffprobe -v error -show_entries stream=codec_name,codec_type,width,height,r_frame_rate,nb_frames -of json \
    "$EXR_DIR/autotest.mp4" > "$EXR_DIR/probe.json"
python3 - "$EXR_DIR/probe.json" <<'PYCHECK'
import json, sys
streams = json.load(open(sys.argv[1]))["streams"]
v = [s for s in streams if s["codec_type"] == "video"][0]
assert v["codec_name"] == "h264" and v["width"] == 320 and v["height"] == 180, v
assert v["r_frame_rate"] == "30/1" and int(v["nb_frames"]) == 2, v
print("ok: EXR two-stage encode produced H.264 2 frames at 30 fps")
PYCHECK

echo
echo "=== GPU: crossfade overlap dissolve ==="
XFADE_DIR="${LOG_DIR}/gpu_crossfade"
rm -rf "$XFADE_DIR"; mkdir -p "$XFADE_DIR"
run_autotest "$XFADE_DIR/run.log" VULKAN_ANIMATION_AUTOTEST=crossfade \
    VULKAN_TEST_SCENE_CLEAN=1 VULKAN_ANIMATION_OUTPUT="$XFADE_DIR"
python3 - "$XFADE_DIR" <<'PYCHECK'
import json, sys
from pathlib import Path
sys.path.insert(0, "scripts")
from png_diff import read_png
d = Path(sys.argv[1])
m = json.load(open(d / "manifest.json"))
assert m["completedFrames"] == 9, m["completedFrames"]
frames = m["frames"]
assert [e["frame"] for e in frames] == list(range(9)), [e.get("frame") for e in frames]
for i, e in enumerate(frames):
    assert e["status"] == "complete", (i, e)
    assert abs(e["timestamp"] - i / 30.0) < 1e-12, (i, e["timestamp"])
def srgb_to_lin(c):
    s = c / 255.0
    return s / 12.92 if s <= 0.04045 else ((s + 0.055) / 1.055) ** 2.4
def lin_to_srgb(x):
    x = max(0.0, min(1.0, x))
    s = 12.92 * x if x <= 0.0031308 else 1.055 * (x ** (1.0 / 2.4)) - 0.055
    return max(0, min(255, round(s * 255.0)))
def load(idx):
    w, h, ch, data = read_png(str(d / f"frame_{idx:06d}.png"))
    return w, h, ch, data
w, h, ch, out = load(2)
_, _, _, inc = load(6)
_, _, _, mid = load(4)
assert (w, h) == (320, 180)
wgt = 1.0 / 3.0
total = 0
differing = 0
maxd = 0
called = 0
for i in range(0, w * h * ch, ch):
    for c in range(3):
        exp = lin_to_srgb(srgb_to_lin(out[i + c]) * (1.0 - wgt) +
                          srgb_to_lin(inc[i + c]) * wgt)
        diff = abs(mid[i + c] - exp)
        total += diff
        if diff > 6:
            differing += 1
        if diff > maxd:
            maxd = diff
    called += 1
mean = total / (w * h * 3.0)
print(f"ok: crossfade 9 frames; mid-frame dissolve mean={mean:.4f} differing={100.0*differing/(w*h*3):.4f}% max={maxd}")
assert mean <= 1.5, mean
assert differing / (w * h * 3.0) <= 0.02, differing
shots_diff = sum(1 for i in range(0, w * h * ch, ch)
                 if abs(out[i] - inc[i]) + abs(out[i+1] - inc[i+1]) + abs(out[i+2] - inc[i+2]) > 6)
assert shots_diff > w * h * 0.05, f"outgoing/incoming shots too similar: {shots_diff}"
PYCHECK

echo
echo "=== GPU: temporal supersampling / motion blur ==="
MOTION_DIR="${LOG_DIR}/gpu_motion"
rm -rf "$MOTION_DIR"; mkdir -p "$MOTION_DIR"
run_autotest "$MOTION_DIR/run.log" VULKAN_ANIMATION_AUTOTEST=motion \
    VULKAN_ANIMATION_FRAMES=2 VULKAN_ANIMATION_SAMPLES=4 VULKAN_ANIMATION_OUTPUT="$MOTION_DIR"
python3 - "$MOTION_DIR/manifest.json" <<'PYCHECK'
import json, sys
m = json.load(open(sys.argv[1]))
assert m["temporalSamples"] == 4 and m["motionBlur"] is True and m["completedFrames"] == 2, m
print("ok: 4-sample temporal accumulation manifest")
PYCHECK

echo
echo "=== GPU: cancel + resume completed frames ==="
RESUME_DIR="${LOG_DIR}/gpu_resume"
rm -rf "$RESUME_DIR"; mkdir -p "$RESUME_DIR"
run_autotest "$RESUME_DIR/run1_cancel.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_CANCEL_AFTER=2 \
    VULKAN_ANIMATION_OUTPUT="$RESUME_DIR"
grep -q "render cancelled" "$RESUME_DIR/run1_cancel.log" || { echo "FAIL: cancellation not logged" >&2; exit 1; }
if [ ! -s "$RESUME_DIR/manifest.json" ]; then
    echo "FAIL: cancelled render left no resumable manifest" >&2; exit 1
fi
run_autotest "$RESUME_DIR/run2_resume.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_LOAD_PROJECT=1 VULKAN_ANIMATION_OUTPUT="$RESUME_DIR"
grep -q "skipped=[1-9]" "$RESUME_DIR/run2_resume.log" || {
    echo "FAIL: resumed render did not skip completed frames" >&2; exit 1
}
python3 - "$RESUME_DIR/manifest.json" <<'PYCHECK'
import json, sys
m = json.load(open(sys.argv[1]))
assert m["completedFrames"] == 3, m
assert sorted(e["frame"] for e in m["frames"]) == [0, 1, 2], m
print("ok: resume skipped completed frames and finished all 3")
PYCHECK

echo
echo "=== GPU: ESC cancellation + resume ==="
ESC_DIR="${LOG_DIR}/gpu_resume_esc"
rm -rf "$ESC_DIR"; mkdir -p "$ESC_DIR"
run_autotest "$ESC_DIR/run1_cancel.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_CANCEL_AFTER=2 \
    VULKAN_ANIMATION_SIMULATE_ESC=1 VULKAN_ANIMATION_OUTPUT="$ESC_DIR"
grep -q "simulating ESC key" "$ESC_DIR/run1_cancel.log" || { echo "FAIL: ESC cancellation was not simulated" >&2; exit 1; }
grep -q "render cancelled" "$ESC_DIR/run1_cancel.log" || { echo "FAIL: ESC did not cancel render" >&2; exit 1; }
[ -s "$ESC_DIR/manifest.json" ] || { echo "FAIL: ESC cancel left no manifest" >&2; exit 1; }
run_autotest "$ESC_DIR/run2_resume.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_LOAD_PROJECT=1 VULKAN_ANIMATION_OUTPUT="$ESC_DIR"
grep -q "skipped=[1-9]" "$ESC_DIR/run2_resume.log" || {
    echo "FAIL: ESC-resumed render did not skip completed frames" >&2; exit 1;
}
grep -q "resume detected=1 recoverable=1" "$ESC_DIR/run2_resume.log" || {
    echo "FAIL: ESC-resumed render did not detect recoverable export" >&2; exit 1;
}
python3 - "$ESC_DIR" "$PNG_DIR" <<'PYCHECK'
import json, subprocess, sys
from pathlib import Path
d = Path(sys.argv[1]); ref = Path(sys.argv[2])
m = json.load(open(d / "manifest.json"))
assert m["completedFrames"] == 3 and m["missingFrames"] == [], m
out = subprocess.check_output(["python3", "scripts/png_diff.py",
                               str(d / "frame_000002.png"), str(ref / "frame_000002.png")], text=True)
vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
assert float(vals["mean"]) <= 0.05, out
print("ok: ESC cancel preserved manifest; resume matched uninterrupted frame 2")
PYCHECK

echo
echo "=== GPU: missing frame recovery (individual frame validation) ==="
MISSING_DIR="${LOG_DIR}/gpu_resume_missing"
rm -rf "$MISSING_DIR"; mkdir -p "$MISSING_DIR"
run_autotest "$MISSING_DIR/run1.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_OUTPUT="$MISSING_DIR"
rm -f "$MISSING_DIR/frame_000001.png"
run_autotest "$MISSING_DIR/run2_resume.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_LOAD_PROJECT=1 VULKAN_ANIMATION_OUTPUT="$MISSING_DIR"
grep -qE "resume detected=1 .*recoverable=1 .*stage=1 completed=2 remaining=1 total=3 firstMissing=1" \
    "$MISSING_DIR/run2_resume.log" || {
    echo "FAIL: missing frame 1 was not identified individually" >&2; exit 1;
}
grep -q "skipped=2" "$MISSING_DIR/run2_resume.log" || {
    echo "FAIL: missing-frame resume did not skip the 2 valid frames" >&2; exit 1;
}
python3 - "$MISSING_DIR" "$PNG_DIR" <<'PYCHECK'
import json, subprocess, sys
from pathlib import Path
d = Path(sys.argv[1]); ref = Path(sys.argv[2])
m = json.load(open(d / "manifest.json"))
assert m["completedFrames"] == 3 and sorted(e["frame"] for e in m["frames"]) == [0, 1, 2], m
out = subprocess.check_output(["python3", "scripts/png_diff.py",
                               str(d / "frame_000001.png"), str(ref / "frame_000001.png")], text=True)
vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
assert float(vals["mean"]) <= 0.05, out
print("ok: missing middle frame re-rendered, other frames reused, output matches")
PYCHECK

echo
echo "=== GPU: corrupted frame recovery (checksum validation) ==="
CORRUPT_DIR="${LOG_DIR}/gpu_resume_corrupt"
rm -rf "$CORRUPT_DIR"; mkdir -p "$CORRUPT_DIR"
run_autotest "$CORRUPT_DIR/run1.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_OUTPUT="$CORRUPT_DIR"
python3 - "$CORRUPT_DIR/frame_000001.png" <<'PYCORRUPT'
import sys
path = sys.argv[1]
data = bytearray(open(path, "rb").read())
data[len(data) // 2] ^= 0x5A
open(path, "wb").write(data)
PYCORRUPT
run_autotest "$CORRUPT_DIR/run2_resume.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_LOAD_PROJECT=1 VULKAN_ANIMATION_OUTPUT="$CORRUPT_DIR"
grep -qE "resume detected=1 .*recoverable=1 .*stage=1 completed=2 remaining=1 total=3 firstMissing=1 invalid=1" \
    "$CORRUPT_DIR/run2_resume.log" || {
    echo "FAIL: corrupted frame 1 was not detected by validation" >&2; exit 1;
}
grep -q "skipped=2" "$CORRUPT_DIR/run2_resume.log" || {
    echo "FAIL: corrupt-frame resume did not skip valid frames" >&2; exit 1;
}
python3 - "$CORRUPT_DIR" "$PNG_DIR" <<'PYCHECK'
import json, subprocess, sys
from pathlib import Path
d = Path(sys.argv[1]); ref = Path(sys.argv[2])
m = json.load(open(d / "manifest.json"))
assert m["completedFrames"] == 3 and m["frames"][1]["status"] == "complete", m
out = subprocess.check_output(["python3", "scripts/png_diff.py",
                               str(d / "frame_000001.png"), str(ref / "frame_000001.png")], text=True)
vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
assert float(vals["mean"]) <= 0.05, out
print("ok: corrupted frame 1 rejected by checksum and re-rendered")
PYCHECK

echo
echo "=== GPU: manifest identity mismatch blocks silent resume; restart renders fresh ==="
MISMATCH_DIR="${LOG_DIR}/gpu_resume_mismatch"
rm -rf "$MISMATCH_DIR"; mkdir -p "$MISMATCH_DIR"
run_autotest "$MISMATCH_DIR/run1.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_OUTPUT="$MISMATCH_DIR"
(cd "$RUN_CWD" && common_env VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=2 VULKAN_ANIMATION_OUTPUT="$MISMATCH_DIR" \
    timeout 900 "$APP_ABS" > "$MISMATCH_DIR/run2_mismatch.log" 2>&1)
if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$MISMATCH_DIR/run2_mismatch.log" >/dev/null; then
    echo "FAIL: validation error in mismatch run" >&2; exit 1
fi
grep -qE "resume detected=1 .*recoverable=0 .*mismatch=1" "$MISMATCH_DIR/run2_mismatch.log" || {
    echo "FAIL: identity mismatch not reported in resume info" >&2; exit 1;
}
grep -q "does not match" "$MISMATCH_DIR/run2_mismatch.log" || {
    echo "FAIL: identity mismatch was not explained" >&2; exit 1;
}
grep -q "Restart Export" "$MISMATCH_DIR/run2_mismatch.log" || {
    echo "FAIL: mismatch did not offer fresh export" >&2; exit 1;
}
[ -s "$MISMATCH_DIR/frame_000002.png" ] || { echo "FAIL: mismatch run deleted old frames" >&2; exit 1; }
run_autotest "$MISMATCH_DIR/run3_restart.log" VULKAN_ANIMATION_AUTOTEST=png \
    VULKAN_ANIMATION_FRAMES=2 VULKAN_ANIMATION_ACTION=restart \
    VULKAN_ANIMATION_OUTPUT="$MISMATCH_DIR"
grep -q "restarting export from beginning" "$MISMATCH_DIR/run3_restart.log" || {
    echo "FAIL: restart action did not discard progress" >&2; exit 1;
}
python3 - "$MISMATCH_DIR" <<'PYCHECK'
import json, sys
from pathlib import Path
d = Path(sys.argv[1])
m = json.load(open(d / "manifest.json"))
assert m["completedFrames"] == 2 and sorted(e["frame"] for e in m["frames"]) == [0, 1], m
assert not (d / "frame_000002.png").exists(), "restart left old frame_000002.png"
print("ok: mismatch refused reuse; confirmed restart discarded old progress and re-rendered")
PYCHECK

echo
echo "=== GPU: MP4 encode interruption + MP4-only re-encode without re-rendering ==="
MP4RES_REF="${LOG_DIR}/gpu_mp4_resume_ref"
rm -rf "$MP4RES_REF"; mkdir -p "$MP4RES_REF"
run_autotest "$MP4RES_REF/run.log" VULKAN_ANIMATION_AUTOTEST=mp4 \
    VULKAN_ANIMATION_FRAMES=4 VULKAN_ANIMATION_OUTPUT="$MP4RES_REF"
MP4RES_DIR="${LOG_DIR}/gpu_mp4_resume"
rm -rf "$MP4RES_DIR"; mkdir -p "$MP4RES_DIR"
run_autotest "$MP4RES_DIR/run1_cancel.log" VULKAN_ANIMATION_AUTOTEST=mp4 \
    VULKAN_ANIMATION_FRAMES=4 VULKAN_ANIMATION_ENCODE_CANCEL_AFTER=2 \
    VULKAN_ANIMATION_OUTPUT="$MP4RES_DIR"
grep -q "MP4 encoding cancelled" "$MP4RES_DIR/run1_cancel.log" || {
    echo "FAIL: MP4 encode interruption was not logged" >&2; exit 1;
}
if [ -e "$MP4RES_DIR/autotest.mp4" ] || [ -e "$MP4RES_DIR/autotest.mp4.tmp.mp4" ]; then
    echo "FAIL: interrupted MP4 encode left final or temp video output" >&2; exit 1;
fi
for f in frame_000000.png frame_000001.png frame_000002.png frame_000003.png manifest.json; do
    [ -s "$MP4RES_DIR/$f" ] || { echo "FAIL: interrupted MP4 encode lost $f" >&2; exit 1; }
done
python3 - "$MP4RES_DIR/manifest.json" <<'PYCHECK'
import json, sys
m = json.load(open(sys.argv[1]))
assert m["completedFrames"] == 4 and m["mp4EncodingComplete"] is False, m
assert m["remainingFrames"] == 0, m
print("ok: interrupted MP4 encode preserved 4-frame image sequence and resumable manifest")
PYCHECK
sha256sum "$MP4RES_DIR"/frame_0000*.png > "$MP4RES_DIR/frames_before.sha256"
run_autotest "$MP4RES_DIR/run2_encode.log" VULKAN_ANIMATION_AUTOTEST=mp4 \
    VULKAN_ANIMATION_FRAMES=4 VULKAN_ANIMATION_LOAD_PROJECT=1 VULKAN_ANIMATION_OUTPUT="$MP4RES_DIR"
grep -qE "resume detected=1 .*recoverable=1 .*stage=2 completed=4 remaining=0" \
    "$MP4RES_DIR/run2_encode.log" || {
    echo "FAIL: completed sequence was not classified as MP4-only re-encode" >&2; exit 1;
}
grep -q "reusing completed image sequence" "$MP4RES_DIR/run2_encode.log" || {
    echo "FAIL: MP4 re-encode did not reuse completed image sequence" >&2; exit 1;
}
if grep -q "offline render start" "$MP4RES_DIR/run2_encode.log"; then
    echo "FAIL: MP4-only re-encode rendered animation frames again" >&2; exit 1;
fi
sha256sum -c "$MP4RES_DIR/frames_before.sha256" >/dev/null
[ -s "$MP4RES_DIR/autotest.mp4" ] || { echo "FAIL: re-encoded MP4 missing" >&2; exit 1; }
[ ! -e "$MP4RES_DIR/autotest.mp4.tmp.mp4" ] || { echo "FAIL: re-encode left temp MP4" >&2; exit 1; }
python3 - "$MP4RES_DIR/manifest.json" <<'PYCHECK'
import json, sys
m = json.load(open(sys.argv[1]))
assert m["completedFrames"] == 4 and m["mp4EncodingComplete"] is True, m
print("ok: MP4 manifest marked complete after re-encode")
PYCHECK
ffprobe -v error -show_entries stream=codec_name,codec_type,width,height,r_frame_rate,nb_frames -of json \
    "$MP4RES_DIR/autotest.mp4" > "$MP4RES_DIR/probe.json"
ffprobe -v error -show_entries stream=codec_name,codec_type,width,height,r_frame_rate,nb_frames -of json \
    "$MP4RES_REF/autotest.mp4" > "$MP4RES_REF/probe.json"
python3 - "$MP4RES_DIR" "$MP4RES_REF" <<'PYCHECK'
import json, subprocess, sys
from pathlib import Path
d = Path(sys.argv[1]); ref = Path(sys.argv[2])
for root in (d, ref):
    streams = json.load(open(root / "probe.json"))["streams"]
    v = [s for s in streams if s["codec_type"] == "video"][0]
    assert v["codec_name"] == "h264" and v["width"] == 320 and v["height"] == 180, v
    assert v["r_frame_rate"] == "30/1" and int(v["nb_frames"]) == 4, v
# The re-encoded MP4 was produced from the preserved frames; those frames must
# match the uninterrupted reference render pixel-for-pixel within tolerance.
for frame in range(4):
    name = f"frame_{frame:06d}.png"
    out = subprocess.check_output(["python3", "scripts/png_diff.py",
                                   str(d / name), str(ref / name)], text=True)
    vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
    assert float(vals["mean"]) <= 0.05, (frame, out)
print("ok: re-encoded MP4 has 4 frames and preserved frames match uninterrupted reference")
PYCHECK

echo
echo "=== GPU: per-sequence effect animations rendered to MP4 (Maximum) ==="
SEQ_DIR="${LOG_DIR}/gpu_sequences"
rm -rf "$SEQ_DIR"; mkdir -p "$SEQ_DIR"
run_autotest "$SEQ_DIR/run.log" VULKAN_ANIMATION_AUTOTEST=sequences \
    VULKAN_TEST_SCENE_CLEAN=1 VULKAN_ANIMATION_OUTPUT="$SEQ_DIR"
[ -s "$SEQ_DIR/bullet_animation/bullet_animation.mp4" ] || {
    echo "FAIL: bullet animation sequence MP4 missing" >&2; exit 1;
}
[ -s "$SEQ_DIR/particle_physics/particle_physics.mp4" ] || {
    echo "FAIL: particle physics sequence MP4 missing" >&2; exit 1;
}
grep -q "\[Droplets\] simulation ready" "$SEQ_DIR/run.log" || {
    echo "FAIL: particle physics sequence did not initialize droplets" >&2; exit 1;
}
grep -q "sequence=0" "$SEQ_DIR/run.log" && grep -q "sequence=1" "$SEQ_DIR/run.log" || {
    echo "FAIL: batch render did not log both sequence-local timelines" >&2; exit 1;
}
ffprobe -v error -show_entries stream=codec_name,codec_type,width,height,r_frame_rate,nb_frames -of json \
    "$SEQ_DIR/bullet_animation/bullet_animation.mp4" > "$SEQ_DIR/bullet_probe.json"
ffprobe -v error -show_entries stream=codec_name,codec_type,width,height,r_frame_rate,nb_frames -of json \
    "$SEQ_DIR/particle_physics/particle_physics.mp4" > "$SEQ_DIR/particle_probe.json"
python3 - "$SEQ_DIR" <<'PYCHECK'
import json, sys
from pathlib import Path
root = Path(sys.argv[1])
for name, frames in (("bullet_probe.json", 3), ("particle_probe.json", 5)):
    streams = json.load(open(root / name))["streams"]
    v = [s for s in streams if s["codec_type"] == "video"][0]
    assert v["codec_name"] == "h264" and v["width"] == 320 and v["height"] == 180, v
    assert v["r_frame_rate"] == "30/1" and int(v["nb_frames"]) == frames, (name, v)
print("ok: distinct per-sequence MP4s use local durations (3 and 5 frames at 30 fps)")
PYCHECK

echo
echo "=== GPU: batch sequence interruption + resume (preserve completed sequences/physics frames) ==="
BATCH_DIR="${LOG_DIR}/gpu_sequences_resume"
rm -rf "$BATCH_DIR"; mkdir -p "$BATCH_DIR"
run_autotest "$BATCH_DIR/run1_cancel.log" VULKAN_ANIMATION_AUTOTEST=sequences \
    VULKAN_TEST_SCENE_CLEAN=1 VULKAN_ANIMATION_RESUME=1 \
    VULKAN_ANIMATION_CANCEL_SEQUENCE=1 VULKAN_ANIMATION_CANCEL_AFTER=2 \
    VULKAN_ANIMATION_OUTPUT="$BATCH_DIR"
[ -s "$BATCH_DIR/bullet_animation/bullet_animation.mp4" ] || {
    echo "FAIL: completed first sequence MP4 not preserved after batch cancellation" >&2; exit 1;
}
if [ -e "$BATCH_DIR/particle_physics/particle_physics.mp4" ]; then
    echo "FAIL: interrupted second sequence unexpectedly produced final MP4" >&2; exit 1;
fi
[ -s "$BATCH_DIR/particle_physics/manifest.json" ] || {
    echo "FAIL: interrupted sequence left no resumable manifest" >&2; exit 1;
}
python3 - "$BATCH_DIR" <<'PYCHECK'
import json, sys
from pathlib import Path
root = Path(sys.argv[1])
bt = json.load(open(root / "bullet_animation/manifest.json"))
assert bt["completedFrames"] == 3 and bt["mp4EncodingComplete"] is True, bt
pt = json.load(open(root / "particle_physics/manifest.json"))
assert 1 <= pt["completedFrames"] < 5, pt
assert pt["mp4EncodingComplete"] is False, pt
assert (root / "particle_physics/frame_000000.png").stat().st_size > 0
print("ok: batch cancel preserved sequence 0 and partial sequence 1 frames/manifest")
PYCHECK
sha256sum "$BATCH_DIR/bullet_animation/bullet_animation.mp4" > "$BATCH_DIR/bullet_before.sha256"
run_autotest "$BATCH_DIR/run2_resume.log" VULKAN_ANIMATION_AUTOTEST=sequences \
    VULKAN_TEST_SCENE_CLEAN=1 VULKAN_ANIMATION_RESUME=1 VULKAN_ANIMATION_LOAD_PROJECT=1 \
    VULKAN_ANIMATION_OUTPUT="$BATCH_DIR"
grep -q "resuming export:" "$BATCH_DIR/run2_resume.log" || {
    echo "FAIL: batch resume did not resume the interrupted sequence" >&2; exit 1;
}
if grep -q "offline render start:.*sequence=0" "$BATCH_DIR/run2_resume.log"; then
    echo "FAIL: batch resume re-rendered the already completed sequence 0" >&2; exit 1;
fi
if grep -q "MP4 encode start:.*bullet_animation.mp4" "$BATCH_DIR/run2_resume.log"; then
    echo "FAIL: batch resume re-encoded the already completed sequence 0 MP4" >&2; exit 1;
fi
sha256sum -c "$BATCH_DIR/bullet_before.sha256" >/dev/null
[ -s "$BATCH_DIR/particle_physics/particle_physics.mp4" ] || {
    echo "FAIL: resumed batch did not finish sequence 1 MP4" >&2; exit 1;
}
python3 - "$BATCH_DIR" "$SEQ_DIR" <<'PYCHECK'
import json, subprocess, sys
from pathlib import Path
res = Path(sys.argv[1]); ref = Path(sys.argv[2])
for slug, frames in (("bullet_animation", 3), ("particle_physics", 5)):
    m = json.load(open(res / slug / "manifest.json"))
    assert m["completedFrames"] == frames and m["mp4EncodingComplete"] is True, (slug, m)
    assert m["missingFrames"] == [], (slug, m)
# Resumed particle-physics sequence frames must match the uninterrupted reference.
for frame in range(5):
    name = f"frame_{frame:06d}.png"
    out = subprocess.check_output(["python3", "scripts/png_diff.py",
                                   str(res / "particle_physics" / name),
                                   str(ref / "particle_physics" / name)], text=True)
    vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
    assert float(vals["mean"]) <= 0.05, (frame, out)
print("ok: batch resume preserved completed sequence 0 and deterministically matched physics sequence 1")
PYCHECK

echo
echo "=== GPU: deterministic temporal sampling after resume ==="
MOTION_RESUME_REF="${LOG_DIR}/gpu_motion_resume_ref"
MOTION_RESUME_DIR="${LOG_DIR}/gpu_motion_resume"
rm -rf "$MOTION_RESUME_REF" "$MOTION_RESUME_DIR"; mkdir -p "$MOTION_RESUME_REF" "$MOTION_RESUME_DIR"
run_autotest "$MOTION_RESUME_REF/run.log" VULKAN_ANIMATION_AUTOTEST=motion \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_SAMPLES=4 VULKAN_ANIMATION_OUTPUT="$MOTION_RESUME_REF"
run_autotest "$MOTION_RESUME_DIR/run1_cancel.log" VULKAN_ANIMATION_AUTOTEST=motion \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_SAMPLES=4 VULKAN_ANIMATION_CANCEL_AFTER=2 \
    VULKAN_ANIMATION_OUTPUT="$MOTION_RESUME_DIR"
run_autotest "$MOTION_RESUME_DIR/run2_resume.log" VULKAN_ANIMATION_AUTOTEST=motion \
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_SAMPLES=4 VULKAN_ANIMATION_LOAD_PROJECT=1 VULKAN_ANIMATION_OUTPUT="$MOTION_RESUME_DIR"
grep -q "skipped=[1-9]" "$MOTION_RESUME_DIR/run2_resume.log" || {
    echo "FAIL: motion-blur resume did not skip completed frames" >&2; exit 1;
}
python3 - "$MOTION_RESUME_DIR" "$MOTION_RESUME_REF" <<'PYCHECK'
import json, subprocess, sys
from pathlib import Path
d = Path(sys.argv[1]); ref = Path(sys.argv[2])
m = json.load(open(d / "manifest.json"))
assert m["completedFrames"] == 3 and m["temporalSamples"] == 4 and m["motionBlur"] is True, m
for frame in range(3):
    name = f"frame_{frame:06d}.png"
    out = subprocess.check_output(["python3", "scripts/png_diff.py",
                                   str(d / name), str(ref / name)], text=True)
    vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
    assert float(vals["mean"]) <= 0.05, (frame, out)
print("ok: resumed 4-sample temporal accumulation matches uninterrupted reference")
PYCHECK

echo
echo "=== GPU: deterministic crossfade sequence after resume ==="
XFADE_RESUME_DIR="${LOG_DIR}/gpu_crossfade_resume"
rm -rf "$XFADE_RESUME_DIR"; mkdir -p "$XFADE_RESUME_DIR"
run_autotest "$XFADE_RESUME_DIR/run1_cancel.log" VULKAN_ANIMATION_AUTOTEST=crossfade \
    VULKAN_TEST_SCENE_CLEAN=1 VULKAN_ANIMATION_CANCEL_AFTER=4 \
    VULKAN_ANIMATION_OUTPUT="$XFADE_RESUME_DIR"
run_autotest "$XFADE_RESUME_DIR/run2_resume.log" VULKAN_ANIMATION_AUTOTEST=crossfade \
    VULKAN_TEST_SCENE_CLEAN=1 VULKAN_ANIMATION_LOAD_PROJECT=1 VULKAN_ANIMATION_OUTPUT="$XFADE_RESUME_DIR"
grep -q "skipped=[1-9]" "$XFADE_RESUME_DIR/run2_resume.log" || {
    echo "FAIL: crossfade resume did not skip completed frames" >&2; exit 1;
}
python3 - "$XFADE_RESUME_DIR" "$XFADE_DIR" <<'PYCHECK'
import json, subprocess, sys
from pathlib import Path
d = Path(sys.argv[1]); ref = Path(sys.argv[2])
m = json.load(open(d / "manifest.json"))
assert m["completedFrames"] == 9 and m["missingFrames"] == [], m
for frame in range(9):
    name = f"frame_{frame:06d}.png"
    out = subprocess.check_output(["python3", "scripts/png_diff.py",
                                   str(d / name), str(ref / name)], text=True)
    vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
    assert float(vals["mean"]) <= 0.05, (frame, out)
print("ok: resumed crossfade dissolve matches uninterrupted reference for all 9 frames")
PYCHECK

echo
echo "=== GPU: recipe/command .vkanim rebuild + repeated deterministic MP4 (Maximum) ==="
VKANIM_DIR="${LOG_DIR}/gpu_vkanim"
rm -rf "$VKANIM_DIR"; mkdir -p "$VKANIM_DIR"
python3 - "$VKANIM_DIR/acceptance.vkanim" <<'PYGEN'
import json, sys
target = {
    "sdfType": 6, "scale": [300, 100, 300], "translate": [0, 0, 0],
    "yaw": 0, "pitch": 0, "roll": 0, "rot": [1, 0, 0, 0], "minSize": 16,
    "capsuleA": [0, -1, 0], "capsuleB": [0, 1, 0], "capsuleRadius": 0.5,
    "torusRadii": [0.5, 0.25], "taperedCylinderRadii": [0.25, 0.5],
    "taperedCapsuleRadii": [0.5, 0.25], "prismSides": 6, "prismRadius": 1,
    "prismHalfDepth": 1, "sweepMode": False, "previousTranslate": [0, 0, 0],
    "svgPath": "assets/svg/test_logo.svg", "svgTintFromFill": True,
}
entry = {
    "schemaVersion": 1, "sdfType": 0, "brushMode": 0, "targetLayer": 0,
    "materialIndex": 0, "textureMixerId": -1, "textureMixerBrush": -1,
    "textureMixerBlend": 0.5, "scale": [120, 120, 120],
    "translate": [0, 0, 0], "yaw": 0, "pitch": 0, "roll": 0,
    "rot": [1, 0, 0, 0], "snapTranslation": [0, 0, 0],
    "surfaceNormal": [0, 1, 0], "minSize": 16, "useEffect": True,
    "effectType": 2, "effectAmplitude": 12, "effectFrequency": 0.01,
    "effectThreshold": 0.1, "effectCellSize": 64, "effectBrightness": 0,
    "effectContrast": 1, "capsuleA": [0, -1, 0], "capsuleB": [0, 1, 0],
    "capsuleRadius": 0.5, "torusRadii": [0.5, 0.25],
    "taperedCylinderRadii": [0.25, 0.5], "taperedCapsuleRadii": [0.5, 0.25],
    "prismSides": 6, "prismRadius": 1, "prismHalfDepth": 1,
    "sweepMode": False, "previousTranslate": [0, 0, 0],
    "useSecondarySdf": True, "secondarySdfType": 2,
    "secondarySdfOperation": "displace", "secondarySdfDisplacement": 4,
    "secondarySdfRepeat": 32, "secondarySdfSegmentTime": 0,
    "secondarySdfVelocity": [0, 1, 0], "secondarySdfIntensity": 1,
    "secondarySdfRadius": 8, "secondarySdfHeight": 16,
    "secondarySdfTopRadius": 0, "secondarySdfVariation": 0,
    "secondarySdfAxis": [0, 1, 0], "secondarySdfAxisMode": 0,
    "secondarySdfCaps": True, "secondarySdfTargetType": 0,
    "secondarySdfBlend": 0, "secondarySdfBlendEasing": 1,
    "secondarySdfBlendRamp": 0, "secondarySdfBlendRampOffset": 0,
    "secondarySdfBlendRampLength": 0, "secondarySdfTargetRadius": 8,
    "secondarySdfTargetHeight": 16, "secondarySdfTargetTopRadius": 0,
    "renderEnabled": True, "opacity": 0.5, "hsv": [30, 0.7, 0.85],
    "svgPath": "assets/svg/test_logo.svg", "svgTintFromFill": True,
    "useInterpolation": False, "interpolationFactor": 0.5,
    "interpolationTarget": target, "useComposite": False,
    "composite": {"primitives": [], "operations": [],
                  "root": {"index": 0, "isOperation": False}, "hasRoot": False},
}
def cmd(cid, typ, time, frame, seq, target_id, params, deps=(), desc="", group="Scene"):
    return {"id": cid, "type": typ, "schemaVersion": 1, "time": time,
            "frame": frame, "sequence": seq, "target": target_id,
            "parameters": params, "dependencies": list(deps),
            "randomSeed": "424242", "description": desc, "group": group,
            "metadata": None, "enabled": True, "recorded": True,
            "status": "pending", "error": "", "validation": ""}
rs = {
    "outputMode": "mp4", "imageFormat": "png", "videoCodec": "h264",
    "streamingEncode": False, "keepImageSequence": True, "width": 320,
    "height": 180, "qualityPreset": "Custom", "temporalSamples": 1,
    "motionBlur": False, "shutterAngleDeg": 180.0, "frameRangeAll": True,
    "frameStart": -1, "frameEnd": -1, "outputDirectory": "out",
    "videoPath": "autotest.mp4", "manifestPath": "manifest.json",
    "encoderQueueCapacity": 2, "readbackRingSize": 2, "resume": False,
    "overwriteExisting": True, "cacheEnabled": False, "crf": 28,
    "bitrateKbps": 0, "preset": "medium", "audioEnabled": False,
    "audioBitrateKbps": 192, "debugPass": 0,
    "overrideRaycastPixelSize": -1, "overrideSdfMaxSteps": -1,
    "overrideSdfSmokeSamples": -1, "overrideShadowMaxSteps": -1,
    "overrideVegetationRenderScalePercent": -1,
    "overrideCloudRaymarchSteps": -1, "overrideCloudLightSteps": -1,
    "overrideReflections": -1, "overrideRefractions": -1,
    "overrideShadows": -1, "overrideClouds": -1, "overrideVegetation": -1,
    "overrideRayMarching": -1,
}
key0 = {"time": 0.0, "value": {"type": "float", "components": [64], "raw": [64, 0, 0, 0]},
        "interpolation": "inherit", "useCustomTangents": False,
        "bezierIn": [0.333333, 0.333333], "bezierOut": [0.333333, 0.333333]}
key1 = {"time": 0.1, "value": {"type": "float", "components": [50], "raw": [50, 0, 0, 0]},
        "interpolation": "inherit", "useCustomTangents": False,
        "bezierIn": [0.333333, 0.333333], "bezierOut": [0.333333, 0.333333]}
proj = {
    "format": "vulkan-animation",
    "compatibilityFormat": "vulkan-engine-animation-project",
    "version": 2,
    "metadata": {"name": "Command Acceptance", "description": "repeatable vkanim",
                 "engineVersion": "0.1.0", "createdUtc": ""},
    "name": "Command Acceptance",
    "scene": {"path": "", "title": "Command Recipe", "contentVersion": "0"},
    "timeline": {"frameRate": {"numerator": 30, "denominator": 1, "value": 30.0},
                 "duration": 0.1, "looping": False},
    "frameRate": {"numerator": 30, "denominator": 1, "value": 30.0},
    "duration": 0.1, "looping": False,
    "resolution": {"width": 320, "height": 180},
    "renderSettings": rs, "activeSequence": 0,
    "sceneRecipe": {
        "sceneType": "empty", "sceneName": "Command Recipe",
        "worldSize": 512, "chunkSize": 64, "seed": "424242",
        "sceneConfiguration": {"description": "headless acceptance recipe"},
        "terrainConfiguration": {"generator": "deterministic", "seed": 424242},
        "initialEnvironment": {
            "sky": {"warmth": 0.35, "horizonColor": [0.55, 0.65, 0.85],
                    "zenithColor": [0.06, 0.16, 0.4]},
            "clouds": {"lowCoverage": 0.65, "cloudTint": [0.9, 0.92, 1.0]},
            "atmosphere": {"density": 0.00007, "distanceDensity": 0.000004},
            "wind": {"speed": 0.9, "amplitude": 18},
            "weather": {"preset": "PartlyCloudy", "season": "Summer",
                        "timeOfDay": "Afternoon", "enabled": True},
        },
        "proceduralSeeds": {"terrain": 424242, "forest": 7},
        "materials": {"sphere_mat": {"roughness": 0.4}},
        "dynamicLayers": [{"layerId": "3", "name": "Details",
                           "renderer": "Solid", "enabled": True}],
        "objects": [], "assets": [],
        "requiredFeatures": ["vulkan1.3", "dynamicRendering"],
        "dependencyVersions": {"engine": "0.1.0"},
    },
    "commandLog": {
        "schemaVersion": 1, "nextSequence": "5",
        "commands": [
            cmd("cmd_000001", "CreateBrush", 0.0, 0, 1, "brush_001",
                {"brushId": "brush_001", "entry": entry}, desc="Create sphere brush", group="Brush"),
            cmd("cmd_000002", "ApplyBrush", 0.0, 0, 2, "brush_001",
                {"brushId": "brush_001", "entry": entry, "sweepStart": [0, 0, 0],
                 "targetLayer": 0, "operation": 0, "seed": "777"},
                deps=["cmd_000001"], desc="Stamp sphere once", group="Brush"),
            cmd("cmd_000003", "ConfigureSky", 0.033333333333, 1, 3, "sky",
                {"warmth": 0.5}, desc="Warm sky", group="Environment"),
            cmd("cmd_000004", "SetWeatherPreset", 0.066666666666, 2, 4, "weather",
                {"preset": "Overcast"}, desc="Overcast weather", group="Environment"),
        ],
    },
    "simulation": {
        "fixedTimeStep": 0.016666666666666666, "seed": "424242",
        "deterministic": True, "checkpointsEnabled": True,
        "weather": {"preset": "PartlyCloudy", "season": "Summer",
                    "timeOfDay": "Afternoon", "variation": 0.04},
        "wind": {"speed": 0.9, "amplitude": 18},
        "water": {"waveAmplitude": 1.2}, "clouds": {"coverage": 0.55},
        "fog": {"density": 0.00007}, "snow": {"amount": 0.0},
        "dayNight": {"enabled": False, "secondsPerDay": 0.0}, "particles": {},
    },
    "sequences": [{
        "name": "Acceptance", "duration": 0.1,
        "camera": {"up": [0, 1, 0], "sensorHeightMm": 24,
                   "defaultFocalLengthMm": 50, "defaultFovDegrees": 60,
                   "useFocalLength": False, "lookAtTargetActive": False,
                   "autoOrientAlongSpline": False, "bankInTurns": False,
                   "bankStrength": 0, "showPath": False},
        "renderSettings": rs, "transition": {"type": "cut", "duration": 0.0},
        "tracks": [{"propertyId": "camera.fov", "targetId": "camera.fov",
                    "displayName": "Camera FOV", "enabled": True,
                    "valueType": "float", "defaultInterpolation": "linear",
                    "extrapolation": "hold", "keyframes": [key0, key1],
                    "modifiers": [], "constraints": []}],
    }],
    "audioTracks": [],
}
assert "octree" not in json.dumps(proj).lower()
assert "topology" not in json.dumps(proj).lower()
open(sys.argv[1], "w").write(json.dumps(proj, indent=2))
PYGEN
run_vkanim() {
    local log="$1"; shift
    (cd "$RUN_CWD" && env VULKAN_TEST_SCENE=1 VULKAN_HIDE_UI=1 \
        VULKAN_GRAPHICS_QUALITY=maximum VULKAN_TEST_SHAPE=70 \
        VULKAN_TEST_SCENE_CLEAN=1 VULKAN_ANIMATION_WIDTH=320 \
        VULKAN_ANIMATION_HEIGHT=180 VULKAN_ANIMATION_AUTOTEST=vkanim \
        VULKAN_ANIMATION_PROJECT="$VKANIM_DIR/acceptance.vkanim" \
        "$@" timeout 900 "$APP_ABS" > "$log" 2>&1)
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" >/dev/null; then
        echo "FAIL: Vulkan validation/device-loss error in $log" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" | head >&2
        exit 1
    fi
    if ! grep -q '\[AnimationStudioTest\] complete' "$log"; then
        echo "FAIL: vkanim autotest did not finish in $log" >&2
        tail -40 "$log" >&2
        exit 1
    fi
    if grep -q '\[AnimationStudioTest\] complete.*failed=[1-9]' "$log"; then
        echo "FAIL: vkanim autotest reported failed frames in $log" >&2
        grep '\[AnimationStudioTest\] complete' "$log" | tail -2 >&2
        exit 1
    fi
}
run_vkanim "$VKANIM_DIR/run1.log" VULKAN_ANIMATION_OUTPUT="$VKANIM_DIR/run1"
run_vkanim "$VKANIM_DIR/run2.log" VULKAN_ANIMATION_OUTPUT="$VKANIM_DIR/run2"
[ -s "$VKANIM_DIR/run1/autotest.mp4" ] || { echo "FAIL: vkanim run1 MP4 missing" >&2; exit 1; }
[ -s "$VKANIM_DIR/run2/autotest.mp4" ] || { echo "FAIL: vkanim run2 MP4 missing" >&2; exit 1; }
ffprobe -v error -show_entries stream=codec_name,codec_type,width,height,r_frame_rate,nb_frames -of json "$VKANIM_DIR/run1/autotest.mp4" > "$VKANIM_DIR/probe.json"
python3 - "$VKANIM_DIR/probe.json" "$VKANIM_DIR/run1/autotest.mp4" "$VKANIM_DIR/run2/autotest.mp4" "$VKANIM_DIR" <<'PYCHECK'
import json, subprocess, sys
streams = json.load(open(sys.argv[1]))["streams"]
v = [s for s in streams if s["codec_type"] == "video"][0]
assert v["codec_name"] == "h264" and v["width"] == 320 and v["height"] == 180, v
assert v["r_frame_rate"] == "30/1" and int(v["nb_frames"]) == 3, v
# Decode both repeated renders and compare frames within tolerance.
import pathlib
root = pathlib.Path(sys.argv[4])
for run in ("run1", "run2"):
    for frame in range(3):
        out = root / run / f"decoded_{frame}.png"
        subprocess.check_call(["ffmpeg", "-y", "-v", "error", "-i", sys.argv[2 if run == "run1" else 3],
                               "-vf", f"select=eq(n\\,{frame})", "-vframes", "1", str(out)])
for frame in range(3):
    out = subprocess.check_output(["python3", "scripts/png_diff.py",
                                   str(root / "run1" / f"decoded_{frame}.png"),
                                   str(root / "run2" / f"decoded_{frame}.png")], text=True)
    vals = dict(tok.split("=") for tok in out.split() if "=" in tok)
    assert float(vals["mean"]) <= 0.05, (frame, out)
    assert float(vals["differing"]) <= 0.5, (frame, out)
print("ok: repeated .vkanim rebuild/render MP4 frames match within tolerance")
PYCHECK
python3 - "$VKANIM_DIR/acceptance.vkanim" <<'PYCHECK'
import json, sys
text = open(sys.argv[1]).read()
doc = json.loads(text)
assert doc["format"] == "vulkan-animation" and doc["version"] == 2
for bad in ("octree", "topology", "childBlocks", "gpuBuffer"):
    assert bad not in text, bad
assert len(doc["commandLog"]["commands"]) == 4
print("ok: acceptance .vkanim has recipe/log/simulation and no octree payload")
PYCHECK

echo
echo "All Animation Studio CPU + GPU acceptance tests passed."
