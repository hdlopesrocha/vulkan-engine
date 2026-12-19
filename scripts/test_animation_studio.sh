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
#   * encoding a completed image sequence without rendering
#   * EXR sequence structure/header/scanline + two-stage EXR->MP4 encode
#   * interrupted render (cancel after 2 frames) + resume (skips completed)
#   * temporal supersampling / motion blur accumulation
#   * crossfade overlap rendering (9 frames, linear-light dissolve check)
#   * independent-frame render (start frame 2) vs sequential frames 0..2
#   * deterministic video-scene repeat/direct render checks
#   * visual reproducibility between repeated renders (png_diff tolerance)
set -euo pipefail
cd "$(dirname "$0")/.."

RUN_GPU="${ANIMATION_STUDIO_GPU:-0}"
for arg in "$@"; do
    case "$arg" in
        --gpu) RUN_GPU=1 ;;
        --cpu) RUN_GPU=0 ;;
        *) echo "usage: $0 [--gpu|--cpu]" >&2; exit 2 ;;
    esac
done

mkdir -p logs/animation-studio
OUT_DIR="${TMPDIR:-/tmp}"
CORE_SRCS=(
    src/core/io/JsonWriter.cpp
    src/core/io/GeoJsonValue.cpp
    src/core/animation/AnimationClock.cpp
    src/core/animation/AnimationValue.cpp
    src/core/animation/AnimationModifier.cpp
    src/core/animation/AnimationTrack.cpp
    src/core/animation/AnimationPropertyRegistry.cpp
    src/core/animation/AnimationSequence.cpp
    src/core/animation/CameraPresetFactory.cpp
    src/core/animation/AnimationProject.cpp
)

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/animation_clock_test.cpp \
    src/core/animation/AnimationClock.cpp \
    -o "$OUT_DIR/animation_clock_test"
"$OUT_DIR/animation_clock_test" | tee logs/animation-studio/animation_clock_test.log

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/animation_project_test.cpp \
    "${CORE_SRCS[@]}" \
    -o "$OUT_DIR/animation_project_test"
"$OUT_DIR/animation_project_test" | tee logs/animation-studio/animation_project_test.log

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/animation_offline_test.cpp \
    src/render/offline/RenderManifest.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/GeoJsonValue.cpp \
    -o "$OUT_DIR/animation_offline_test"
"$OUT_DIR/animation_offline_test" | tee logs/animation-studio/animation_offline_test.log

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
python3 - "$PNG_DIR/manifest.json" <<'PYCHECK'
import json, sys
m = json.load(open(sys.argv[1]))
assert m["completedFrames"] == 3, m
assert m["frameRate"]["numerator"] == 30 and m["frameRate"]["denominator"] == 1, m
assert all(e["status"] == "complete" and e["frame"] == i for i, e in enumerate(m["frames"])), m
ts = [e["timestamp"] for e in m["frames"]]
assert abs(ts[0] - 0.0) < 1e-12 and abs(ts[1] - 1/30) < 1e-12, ts
print("ok: PNG manifest (3 frames, 30 FPS, exact timestamps)")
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
    VULKAN_ANIMATION_FRAMES=3 VULKAN_ANIMATION_OUTPUT="$RESUME_DIR"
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
echo "All Animation Studio CPU + GPU acceptance tests passed."
