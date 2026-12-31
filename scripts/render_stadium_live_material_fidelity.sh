#!/usr/bin/env bash
# Live day/night Material Fidelity validation harness for the Football Stadium.
# Uses the existing live validation wrapper with the task evidence roots under
# logs/stadium-live-material-fidelity/ and requires live compact-stadium
# compile/adoption/selection proof (no flat fallback accepted). Run under the
# shared build/GPU lock.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
export VULKAN_STADIUM_LIVE_OUT_ROOT="${VULKAN_STADIUM_LIVE_OUT_ROOT:-${ROOT}/logs/stadium-live-material-fidelity/renders}"
export VULKAN_STADIUM_LIVE_PROBE_ROOT="${VULKAN_STADIUM_LIVE_PROBE_ROOT:-${ROOT}/logs/stadium-live-material-fidelity/live}"
exec scripts/render_stadium_live_validation.sh
