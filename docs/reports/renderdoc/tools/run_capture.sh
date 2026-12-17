#!/usr/bin/env bash
# RenderDoc capture of one scene, triggered when the engine reports a ready
# scene. Pair with rdtrigger.c (build it next to this script):
#
#   gcc -O2 -fPIC -shared -I/opt/renderdoc/include -o librdtrigger.so \
#       rdtrigger.c -ldl -lpthread
#
#   usage: run_capture.sh <scene> <ready_regex> <exit_frames> <tag>
#   example: run_capture.sh main '683522 nodes' 3000 main
#
# The shim resolves RENDERDOC_GetAPI at its exported offset inside the loaded
# librenderdoc.so. Compute it with:
#   nm -D /opt/renderdoc/lib/librenderdoc.so | awk '/ RENDERDOC_GetAPI$/{print $1}'
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
OUT=${RDOC_OUT:-$ROOT/logs/perf/iteration4}
RENDERDOC=${RENDERDOC:-/opt/renderdoc/bin/renderdoccmd}
SCENE=${1:-main}
READY=${2:-683522 nodes}
FRAMES=${3:-3000}
TAG=${4:-main}
mkdir -p "$OUT"
rm -f "$OUT/$TAG.done" "$OUT/$TAG.go" "$OUT/$TAG.lock" "$OUT"/${TAG}_frame*.rdc "$OUT/$TAG.log"
cd "$ROOT/bin" || exit 1

OFFSET=$(nm -D /opt/renderdoc/lib/librenderdoc.so | awk '/ RENDERDOC_GetAPI$/{print $1}')
if [ -z "$OFFSET" ]; then echo "cannot find RENDERDOC_GetAPI offset"; exit 1; fi

echo "=== capture $TAG: scene=$SCENE ready='$READY' exit_after=$FRAMES offset=0x$OFFSET"
env VULKAN_GENERATE_SCENE="$SCENE" VULKAN_HIDE_UI=1 VULKAN_REMOTE=off \
    VULKAN_CAMERA_PATH=static VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
    LD_PRELOAD="$HERE/librdtrigger.so" \
    RDT_MARKER="$OUT/$TAG.go" RDT_TIMEOUT=240 \
    RDT_DONE="$OUT/$TAG.done" RDT_LOCK="$OUT/$TAG.lock" \
    RDT_TEMPLATE="$OUT/$TAG" RDT_GETAPI_OFFSET="0x$OFFSET" \
    "$RENDERDOC" capture -c "$OUT/$TAG" -d "$ROOT/bin" -w ./app --local \
      >"$OUT/$TAG.log" 2>&1 &
RUNPID=$!

READY_HIT=0
for _ in $(seq 1 1200); do
  if grep -qE "$READY" "$OUT/$TAG.log" 2>/dev/null; then READY_HIT=1; break; fi
  if ! kill -0 $RUNPID 2>/dev/null; then break; fi
  sleep 0.25
done
[ "$READY_HIT" = 1 ] && echo "ready line seen; triggering" \
                     || echo "WARNING: readiness line not seen; triggering anyway"
touch "$OUT/$TAG.go"

wait $RUNPID
echo "renderdoccmd exit=$?"
cat "$OUT/$TAG.done" 2>/dev/null
ls -la "$OUT"/${TAG}_frame*.rdc 2>/dev/null
