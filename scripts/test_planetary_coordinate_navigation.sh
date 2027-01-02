#!/usr/bin/env bash
# CPU contract test for the multi-scale planetary coordinate/navigation
# foundation: reference frames, double precision transforms, geodetic/tangent
# math, Moon physical state, local-origin rebasing, deterministic trajectory
# and the six-stage Moon-to-Earth journey fixture. No Vulkan device needed.
#
# Usage: scripts/test_planetary_coordinate_navigation.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/moon-to-earth-coordinate-navigation
OUT="${TMPDIR:-/tmp}/open-code/planetary_coordinate_navigation_test"
mkdir -p "$(dirname "$OUT")"

echo "=== building planetary coordinate navigation test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wshadow -Wno-unused-parameter \
    -I. -Ithird_party \
    tests/planetary_coordinate_navigation_test.cpp \
    src/core/planetary/CelestialBodyState.cpp \
    src/core/planetary/PlanetaryBodyId.cpp \
    src/core/planetary/PlanetaryFrameSystem.cpp \
    src/core/planetary/PlanetaryGeodeticCoordinate.cpp \
    src/core/planetary/PlanetaryReferenceFrame.cpp \
    src/core/planetary/PlanetaryRenderOrigin.cpp \
    src/core/planetary/PlanetaryRigidTransform.cpp \
    src/core/animation/PlanetaryCameraTrajectory.cpp \
    src/core/animation/PlanetaryTrajectoryKey.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/world/planetary/MoonToEarthJourney.cpp \
    src/world/weather/MoonRuntime.cpp \
    src/world/weather/MoonSettings.cpp \
    src/world/botanical/BotanicalPlanetaryCoordinate.cpp \
    -o "$OUT"

echo "=== running ==="
"$OUT" | tee logs/moon-to-earth-coordinate-navigation/test.log
