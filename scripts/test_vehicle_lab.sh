#!/usr/bin/env bash
# CPU contract test for the Vehicle Lab architecture, assets, component
# libraries, creator workflow, interaction state and octree stamping.
# No Vulkan device or window is used. Objects are cached under
# logs/vehicle-lab/obj so repeated runs are incremental.
#
# Usage: scripts/test_vehicle_lab.sh [CLEAN=1]
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/vehicle-lab
BUILD_DIR="logs/vehicle-lab/testbuild"
OBJ_DIR="logs/vehicle-lab/obj"
mkdir -p "$OBJ_DIR" "$BUILD_DIR"
if [ "${CLEAN:-0}" = "1" ]; then rm -rf "$OBJ_DIR"; mkdir -p "$OBJ_DIR"; fi

SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
MEMORY_SRCS="src/core/memory/MemoryCategory.cpp src/core/memory/MemorySubsystem.cpp \
    src/core/memory/MemoryRegionId.cpp src/core/memory/MemoryPressureLevel.cpp \
    src/core/memory/MemoryAllocationOutcome.cpp src/core/memory/MemoryRequestPriority.cpp \
    src/core/memory/HostMemoryInfo.cpp src/core/memory/MemoryBudgetConfig.cpp \
    src/core/memory/MemoryAccounting.cpp src/core/memory/MemoryReservation.cpp \
    src/core/memory/GpuResourceKind.cpp src/core/memory/GpuMemoryAccounting.cpp \
    src/core/memory/MemoryRegionResidency.cpp src/core/memory/MemoryBudgetController.cpp \
    src/core/memory/MemoryDiagnostics.cpp"
SDF_SRCS=$(find src/geometry/sdf -name '*.cpp' | sort)
OCTREE_SRCS=$(find src/geometry/octree -maxdepth 1 -name '*.cpp' | sort)
TERRAIN_SRCS=$(find src/geometry/octree/terrain -maxdepth 1 -name '*.cpp' | sort)
MATH_SRCS=$(find src/core/math -maxdepth 1 -name '*.cpp' | sort)
GEOM_SRCS=$(find src/core/math/geometry -maxdepth 1 -name '*.cpp' | sort)
VEHICLE_SRCS=$(find src/world/vehicles -name '*.cpp' | sort)
SOURCES="tests/vehicle_lab_test.cpp src/app/controllers/VehicleLabController.cpp \
    $VEHICLE_SRCS src/core/io/DocumentJson.cpp src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp src/core/io/FileReader.cpp \
    src/world/scenes/document/SceneDocumentCamera.cpp \
    src/world/scenes/document/SceneDocumentLight.cpp \
    src/world/scenes/document/SceneDocumentLayer.cpp \
    src/world/scenes/document/SceneDocument.cpp \
    src/world/scenes/document/SceneDocumentLibrary.cpp \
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
    src/world/weather/WeatherState.cpp src/world/weather/WeatherSeason.cpp \
    src/world/weather/WeatherPreset.cpp src/world/weather/NightSettings.cpp \
    src/world/weather/StarSettings.cpp src/world/weather/MoonSettings.cpp \
    src/world/weather/AuroraSettings.cpp src/world/weather/SnowSettings.cpp \
    src/world/weather/DustSettings.cpp \
    src/geometry/brushes/brush/SimpleBrush.cpp \
    src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.cpp \
    $SETTINGS_DOC_SRCS $MEMORY_SRCS $SDF_SRCS $OCTREE_SRCS $TERRAIN_SRCS $MATH_SRCS $GEOM_SRCS \
    src/core/animation/AnimationAsset.cpp \
    src/core/animation/AnimationAssetManifest.cpp \
    src/core/animation/AnimationJson.cpp"
OUT="${TMPDIR:-/tmp}/vehicle_lab_test"
MAKEFILE="$BUILD_DIR/Makefile"
{
  echo "CXX = g++"
  echo 'CXXFLAGS = -std=c++23 -O0 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party'
  echo "OBJ_DIR = $OBJ_DIR"
  echo "LDLIBS = -lstb -lz -lpthread"
  echo "SOURCES := $(echo $SOURCES)"
  echo 'OBJECTS := $(foreach s,$(SOURCES),$(OBJ_DIR)/$(subst /,_,$(s)).o)'
  echo "all: $OUT"
  for src in $SOURCES; do
    obj="$OBJ_DIR/$(echo "$src" | tr '/' '_').o"
    printf '%s: %s\n' "$obj" "$src"
    printf '\t@mkdir -p $(OBJ_DIR)\n'
    printf '\t@$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@\n'
  done
  printf '%s: $(OBJECTS)\n' "$OUT"
  printf '\t@$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)\n'
  echo '-include $(OBJECTS:.o=.d)'
} > "$MAKEFILE"
make --no-print-directory -f "$MAKEFILE" -j4
"$OUT" | tee logs/vehicle-lab/vehicle_lab_test.log
