#!/usr/bin/env bash
# CPU-only Clothes Lab test runner (no Vulkan device, window or GPU).
# Usage: scripts/test_clothes_lab.sh [phase1|phase2|...|all]
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/clothes-lab
OUT="${TMPDIR:-/tmp}/clothes_lab_test"

CORE_IO_SRCS=(
    src/core/io/DocumentJson.cpp
    src/core/io/GeoJsonValue.cpp
    src/core/io/JsonWriter.cpp
)
CORE_CHARACTER_SRCS=(
    src/core/character/CharacterBoneId.cpp
    src/core/character/CharacterRegion.cpp
    src/core/character/CharacterSkeleton.cpp
    src/core/character/SkeletalMorphology.cpp
    src/core/character/JointConstraint.cpp
    src/core/character/SkeletonPose.cpp
    src/core/character/BodyProportions.cpp
    src/core/character/GeometryTemplateKey.cpp
)
GEOMETRY_CHARACTER_SRCS=(
    src/geometry/character/CharacterSdfModel.cpp
    src/geometry/character/CharacterGeometryTemplate.cpp
    src/geometry/character/CharacterMaterialStyle.cpp
)
CLOTHING_SRCS=( $(find src/core/clothing src/geometry/clothing src/world/clothing -name '*.cpp' 2>/dev/null | sort) )
CLOTHING_APP_SRCS=(
    src/app/controllers/ClothesLabController.cpp
    src/app/controllers/ClothesLabRenderPacker.cpp
    src/core/character/PosePresetCatalogue.cpp
    src/core/character/CharacterGaitParameters.cpp
    src/core/character/HandParameters.cpp
    src/core/character/FingerParameters.cpp
    src/core/character/FacialParameters.cpp
    src/core/character/FacialExpression.cpp
    src/core/character/FacialAction.cpp
    src/world/characters/CharacterGait.cpp
)

build_and_run() {
    local test_file="$1"
    local log_name="$2"
    shift 2
    g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
        "$test_file" \
        "${CORE_IO_SRCS[@]}" \
        "${CORE_CHARACTER_SRCS[@]}" \
        "${GEOMETRY_CHARACTER_SRCS[@]}" \
        "${CLOTHING_SRCS[@]}" \
        "$@" \
        -o "$OUT"
    "$OUT" | tee "logs/clothes-lab/${log_name}.log"
}

build_app_binary() {
    local test_file="$1"
    local output="$2"
    shift 2
    g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
        "$test_file" \
        "${CORE_IO_SRCS[@]}" \
        "${CORE_CHARACTER_SRCS[@]}" \
        "${GEOMETRY_CHARACTER_SRCS[@]}" \
        "${CLOTHING_SRCS[@]}" \
        "${CLOTHING_APP_SRCS[@]}" \
        "$@" \
        -o "$output"
}

build_and_run_app() {
    local test_file="$1"
    local log_name="$2"
    shift 2
    g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
        "$test_file" \
        "${CORE_IO_SRCS[@]}" \
        "${CORE_CHARACTER_SRCS[@]}" \
        "${GEOMETRY_CHARACTER_SRCS[@]}" \
        "${CLOTHING_SRCS[@]}" \
        "${CLOTHING_APP_SRCS[@]}" \
        "$@" \
        -o "$OUT"
    "$OUT" | tee "logs/clothes-lab/${log_name}.log"
}

phase="${1:-all}"
case "$phase" in
    phase1)
        build_and_run tests/clothes_lab_geometry_test.cpp \
            clothes_lab_geometry_test
        ;;
    phase2)
        build_and_run tests/clothes_lab_fitting_test.cpp \
            clothes_lab_fitting_test
        ;;
    phase3)
        build_and_run tests/clothes_lab_animation_test.cpp \
            clothes_lab_animation_test
        ;;
    phase4)
        build_and_run tests/clothes_lab_catalogue_test.cpp \
            clothes_lab_catalogue_test
        ;;
    phase4-export)
        CLOTHES_EXPORT_CATALOGUE=1 build_and_run \
            tests/clothes_lab_catalogue_test.cpp clothes_lab_catalogue_test
        ;;
    phase5)
        build_and_run tests/clothes_lab_fabric_test.cpp \
            clothes_lab_fabric_test
        build_and_run tests/clothes_lab_outfit_test.cpp \
            clothes_lab_outfit_test
        ;;
    phase6)
        build_and_run tests/clothes_lab_outfit_test.cpp \
            clothes_lab_outfit_test
        ;;
    phase7)
        build_and_run_app tests/clothes_lab_interface_test.cpp \
            clothes_lab_interface_test
        ;;
    phase8)
        build_and_run_app tests/clothes_lab_details_test.cpp \
            clothes_lab_details_test
        ;;
    phase9)
        build_and_run_app tests/clothes_lab_stress_test.cpp \
            clothes_lab_stress_test
        ;;
    phase10)
        build_and_run_app tests/clothes_lab_showcase_controller_test.cpp \
            clothes_lab_showcase_controller_test
        ;;
    phase9-bench)
        mkdir -p logs/clothes-lab/benchmarks
        build_app_binary tests/clothes_lab_benchmark_test.cpp \
            "${TMPDIR:-/tmp}/clothes_lab_benchmark_test"
        "${TMPDIR:-/tmp}/clothes_lab_benchmark_test" \
            > logs/clothes-lab/benchmarks/clothes_lab_cpu_benchmark.json
        python3 -m json.tool \
            logs/clothes-lab/benchmarks/clothes_lab_cpu_benchmark.json \
            > /dev/null
        echo "Clothes Lab CPU benchmark written to logs/clothes-lab/benchmarks/clothes_lab_cpu_benchmark.json"
        ;;
    all)
        build_and_run tests/clothes_lab_geometry_test.cpp \
            clothes_lab_geometry_test
        build_and_run tests/clothes_lab_fitting_test.cpp \
            clothes_lab_fitting_test
        build_and_run tests/clothes_lab_animation_test.cpp \
            clothes_lab_animation_test
        build_and_run tests/clothes_lab_catalogue_test.cpp \
            clothes_lab_catalogue_test
        build_and_run tests/clothes_lab_fabric_test.cpp \
            clothes_lab_fabric_test
        build_and_run tests/clothes_lab_outfit_test.cpp \
            clothes_lab_outfit_test
        build_and_run_app tests/clothes_lab_interface_test.cpp \
            clothes_lab_interface_test
        build_and_run_app tests/clothes_lab_details_test.cpp \
            clothes_lab_details_test
        build_and_run_app tests/clothes_lab_stress_test.cpp \
            clothes_lab_stress_test
        build_and_run_app tests/clothes_lab_showcase_controller_test.cpp \
            clothes_lab_showcase_controller_test
        scripts/test_clothes_lab_showcase.sh
        ;;
    *)
        echo "Unknown Clothes Lab test phase: $phase" >&2
        exit 2
        ;;
esac
