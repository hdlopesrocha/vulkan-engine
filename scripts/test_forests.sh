#!/usr/bin/env bash
# Backwards-compatible alias for the old one-family forest test.
#
# The procedural scene now owns nine tree layers (cork/eucalyptus/pine x
# young/mature/old), so the regression lives in test_trees.sh and writes its
# captures to logs/trees/. Keep this entry point for old references.
set -euo pipefail
exec "$(dirname "$0")/test_trees.sh" "$@"
