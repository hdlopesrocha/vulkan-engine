#!/usr/bin/env bash
# Snapshot / restore the RADV pipeline cache around a shader A/B (T10).
#
# A shader edit invalidates the entries in bin/pipeline_cache.bin and the next
# run recompiles the large OctreeRaymarch split pipelines (plus the small lazy
# march-telemetry debug module) on the 680M test machine. Save the warm cache
# before an A/B and restore it afterwards so the control run starts warm again.
#
# Per-variant snapshots (T10): a snapshot records the OctreeRaymarch shader
# variant it was taken for. The variant id is a hash over the six SPIR-V
# modules those pipelines are built from (Fullscreen.vert,
# OctreeRaymarchTelemetry, OctreeRaymarchTrace, OctreeRaymarchShade,
# OctreeRaymarchWaterShade, OctreeDerive), i.e. exactly the
# inputs RADV keys its cache entries by:
#   scripts/pipeline_cache_snapshot.sh variant                 # rm-<12 hex>
#   scripts/pipeline_cache_snapshot.sh save-variant            # names it
#   scripts/pipeline_cache_snapshot.sh save-variant control
#   scripts/pipeline_cache_snapshot.sh restore-variant control
# `save-variant` without a label snapshots under the variant id itself, so a
# warm cache survives switching between two shader edits. `restore-variant`
# only restores a snapshot whose variant matches the current bin/shaders/ and
# refuses (with the candidate list) otherwise; use plain `restore <name>` to
# force a specific snapshot across variants. The app logs the same variant set
# per run as `[OctreeRaymarchRenderer] pipeline variant <fp> (...)` together
# with one compile time per pipeline, so a run log and a snapshot can be paired.
#
# Snapshot layout:
#   <SNAPSHOT_DIR>/<UTC timestamp>-<name>/pipeline_cache.bin
#   <SNAPSHOT_DIR>/<UTC timestamp>-<name>/meta.txt
# SNAPSHOT_DIR defaults to logs/pipeline_cache/. The script writes a
# `.gitignore` containing '*' into that directory, so snapshots stay out of
# git without a root .gitignore entry (bin/ is already ignored).
#
# Save and restore refuse to run while bin/app holds the single-instance lock
# (${XDG_RUNTIME_DIR:-/tmp}/vulkan-engine-app-<uid>.lock): the app reads the
# cache only at startup and rewrites it on exit, so a mid-run copy is lost or
# stale.
#
# Usage:
#   scripts/pipeline_cache_snapshot.sh save main-128step
#   scripts/pipeline_cache_snapshot.sh list
#   scripts/pipeline_cache_snapshot.sh restore main-128step
#   scripts/pipeline_cache_snapshot.sh restore 20261206T221500Z-main-128step
#   scripts/pipeline_cache_snapshot.sh variant
#   scripts/pipeline_cache_snapshot.sh save-variant
#   scripts/pipeline_cache_snapshot.sh save-variant control
#   scripts/pipeline_cache_snapshot.sh restore-variant control
#
# Environment:
#   CACHE_FILE        default <root>/bin/pipeline_cache.bin
#   DEVICE_CACHE_DIR  default <root>/bin/cache/pipelines
#   SNAPSHOT_DIR      default <root>/logs/pipeline_cache
#
# Bash + coreutils + awk. python3 (stdlib) is used only for the flock probe
# when available; without it the lock owner PID is checked instead.
# `restore <name>` picks the newest snapshot whose directory ends in -<name>;
# the full directory name selects one exactly.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CACHE_FILE="${CACHE_FILE:-$ROOT/bin/pipeline_cache.bin}"
DEVICE_CACHE_DIR="${DEVICE_CACHE_DIR:-$ROOT/bin/cache/pipelines}"
SNAPSHOT_DIR="${SNAPSHOT_DIR:-$ROOT/logs/pipeline_cache}"

# The OctreeRaymarch pipeline modules, in the same fixed order the renderer
# hashes them (vulkan/renderer/octree/OctreeRaymarchRenderer.cpp,
# kPipelineModules). Paths are relative to bin/, where the app runs.
OCTREE_VARIANT_SCHEMA="octree-raymarch-pipeline-v3"
OCTREE_MODULES=(
    "shaders/renderer/Fullscreen.vert.spv"
    "shaders/renderer/octree/OctreeRaymarchTelemetry.frag.spv"
    "shaders/renderer/octree/OctreeRaymarchTrace.frag.spv"
    "shaders/renderer/octree/OctreeRaymarchShade.frag.spv"
    "shaders/renderer/octree/OctreeRaymarchWaterShade.frag.spv"
    "shaders/computation/octree/OctreeDerive.comp.spv"
)

usage() {
    cat <<'EOF'
Snapshot / restore bin/pipeline_cache.bin around a shader A/B (T10).

Usage:
  scripts/pipeline_cache_snapshot.sh save <name>
  scripts/pipeline_cache_snapshot.sh restore <name>
  scripts/pipeline_cache_snapshot.sh list
  scripts/pipeline_cache_snapshot.sh variant
  scripts/pipeline_cache_snapshot.sh save-variant [label]
  scripts/pipeline_cache_snapshot.sh restore-variant [label]

Snapshots live in logs/pipeline_cache/<UTC timestamp>-<name>/ (pipeline_cache.bin
plus meta.txt with the cache and shader-tree hashes). `restore <name>` picks the
newest snapshot with that name; a full directory name restores exactly that one.
save/restore refuse to run while bin/app holds the single-instance lock.

variant prints rm-<12 hex>, the OctreeRaymarch shader variant of the current
bin/shaders/ (hash over the six SPIR-V modules the raymarch pipelines use,
including the telemetry-only debug module).
save-variant snapshots under that id (plus an optional label); restore-variant
restores the newest snapshot whose recorded variant still matches the current
bin/shaders/, and refuses if none does.

Environment:
  CACHE_FILE        default <root>/bin/pipeline_cache.bin (legacy raw mirror)
  DEVICE_CACHE_DIR  default <root>/bin/cache/pipelines (device-specific cache)
  SNAPSHOT_DIR      default <root>/logs/pipeline_cache

Snapshots record both the legacy raw cache and the device-specific cache files
under <snapshot>/device_cache/; restore replaces both so the validated
device-specific cache and the raw mirror stay in sync (older snapshots without
device_cache remove device files so the restored raw cache is used).
EOF
}

die() {
    echo "error: $*" >&2
    exit 1
}

usage_error() {
    echo "error: $*" >&2
    echo >&2
    usage >&2
    exit 2
}

fmt_bytes() {
    awk -v b="${1:-0}" 'BEGIN {
        if (b >= 1048576) printf "%.2f MiB", b / 1048576;
        else if (b >= 1024) printf "%.1f KiB", b / 1024;
        else printf "%d B", b;
    }'
}

file_bytes() {
    if [[ -f "$1" ]]; then
        stat -c %s "$1" 2>/dev/null || echo 0
    else
        echo 0
    fi
}

sha256_file() {
    command -v sha256sum >/dev/null 2>&1 || { echo "none"; return 0; }
    sha256sum "$1" | cut -d' ' -f1
}

# One hash over the shader binaries the app loads, so `list` can say whether a
# snapshot still matches the tree. RADV keys cache entries by shader code (the
# SPIR-V), so a matching hash means the restored cache is usable as-is. Falls
# back to the GLSL sources when bin/shaders/ has not been generated yet.
shader_hash_scope() {
    if [[ -d "$ROOT/bin/shaders" ]] &&
        [[ -n "$(find "$ROOT/bin/shaders" -type f -name '*.spv' -print -quit 2>/dev/null)" ]]; then
        echo spirv
    elif [[ -d "$ROOT/shaders" ]]; then
        echo source
    else
        echo none
    fi
}

shader_tree_hash() {
    command -v sha256sum >/dev/null 2>&1 || { echo "none"; return 0; }
    case "$(shader_hash_scope)" in
        spirv)
            (
                cd "$ROOT"
                find bin/shaders -type f -name '*.spv' -print0 | LC_ALL=C sort -z |
                    xargs -0 -r sha256sum | sha256sum | cut -d' ' -f1
            )
            ;;
        source)
            (
                cd "$ROOT"
                find shaders -type f ! -name '*.md' -print0 | LC_ALL=C sort -z |
                    xargs -0 -r sha256sum | sha256sum | cut -d' ' -f1
            )
            ;;
        *)
            echo none
            ;;
    esac
}

meta_value() {
    local file="$1" key="$2"
    [[ -f "$file" ]] || { echo ""; return 0; }
    sed -n "s/^${key}=//p" "$file" | head -1
}

# T10 per-variant cache id. Hashes exactly the modules the OctreeRaymarch
# pipelines are built from, in the renderer's fixed order, with a schema salt
# that changes whenever this naming contract does. RADV keys its cache entries
# by shader code, so two snapshots with the same id warm the same pipelines.
require_sha256() {
    command -v sha256sum >/dev/null 2>&1 ||
        die "sha256sum is required for variant snapshots (coreutils)"
}

# The variant id is only meaningful for the modules the app actually loads, so
# variant commands require a compiled bin/shaders tree.
require_octree_modules() {
    local rel missing=""
    for rel in "${OCTREE_MODULES[@]}"; do
        [[ -f "$ROOT/bin/$rel" ]] || missing+=" $rel"
    done
    [[ -z "$missing" ]] ||
        die "missing compiled shaders under $ROOT/bin/shaders/:$missing (run 'make shaders' first)"
}

octree_variant_hash() {
    require_sha256
    local rel digest
    {
        printf '%s\n' "$OCTREE_VARIANT_SCHEMA"
        for rel in "${OCTREE_MODULES[@]}"; do
            printf '%s\n' "$rel"
            if [[ -f "$ROOT/bin/$rel" ]]; then
                digest="$(sha256sum "$ROOT/bin/$rel" | cut -d' ' -f1)"
                printf '%s\n' "$digest"
            else
                printf 'missing\n'
            fi
        done
    } | sha256sum | cut -d' ' -f1
}

octree_variant_id() {
    local hash
    hash="$(octree_variant_hash)"
    printf 'rm-%s\n' "${hash:0:12}"
}

# A snapshot is only usable for the current shaders when its recorded variant
# matches. Legacy snapshots (no variant= line) report "unknown".
snapshot_variant() {
    local dir="$1" variant
    variant="$(meta_value "$dir/meta.txt" variant)"
    if [[ -n "$variant" ]]; then
        printf '%s\n' "$variant"
    else
        printf 'unknown\n'
    fi
}

app_lock_path() {
    local runtime_dir="${XDG_RUNTIME_DIR:-}"
    # Mirror app/SingleInstanceLock.cpp: only an absolute XDG_RUNTIME_DIR is
    # used, otherwise /tmp.
    if [[ "$runtime_dir" != /* ]]; then
        runtime_dir=/tmp
    fi
    printf '%s/vulkan-engine-app-%s.lock\n' "$runtime_dir" "$(id -u)"
}

# Prints the owner PID (may be empty) and returns 0 when the lock is held.
lock_owner_pid() {
    local lock="$1" out=""
    [[ -e "$lock" ]] || return 1

    if command -v python3 >/dev/null 2>&1; then
        local status=0
        out="$(python3 - "$lock" <<'PY'
import fcntl
import os
import sys

path = sys.argv[1]
try:
    fd = os.open(path, os.O_RDONLY | getattr(os, "O_CLOEXEC", 0))
except FileNotFoundError:
    sys.exit(1)
except OSError:
    sys.exit(2)
try:
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        try:
            sys.stdout.write(os.pread(fd, 32, 0).decode("utf-8", "replace").strip())
        except OSError:
            pass
        sys.exit(0)
    # Free: drop the probe lock and report "not running".
    fcntl.flock(fd, fcntl.LOCK_UN)
    sys.exit(1)
finally:
    os.close(fd)
PY
        )" || status=$?
        case "$status" in
            0)
                printf '%s\n' "$out"
                return 0
                ;;
            1) return 1 ;;
            *) return 2 ;;
        esac
    fi

    # No python3: fall back to the owner PID the app wrote after acquiring.
    local pid=""
    pid="$(head -c 32 "$lock" 2>/dev/null | tr -cd '0-9' || true)"
    if [[ -n "$pid" ]] && kill -0 "$pid" 2>/dev/null; then
        printf '%s\n' "$pid"
        return 0
    fi
    return 1
}

require_app_stopped() {
    local lock pid="" rc=0
    lock="$(app_lock_path)"
    pid="$(lock_owner_pid "$lock")" || rc=$?
    case "$rc" in
        0)
            if [[ -n "$pid" ]]; then
                die "bin/app is running (pid $pid, lock $lock); close it, then retry"
            fi
            die "bin/app is running (lock $lock is held); close it, then retry"
            ;;
        1) return 0 ;;
        *)
            # An unreadable lock must not turn into a silent restore while the
            # app is running.
            die "cannot read the single-instance lock $lock; close bin/app and retry"
            ;;
    esac
}

ensure_snapshot_dir() {
    mkdir -p "$SNAPSHOT_DIR"
    # Self-ignoring: logs/ has no broad .bin rule, and the snapshot cache files
    # are ~17 MB each. A '*' ignore also hides this file itself.
    if [[ ! -f "$SNAPSHOT_DIR/.gitignore" ]]; then
        printf '*\n' > "$SNAPSHOT_DIR/.gitignore"
    fi
}

validate_name() {
    local name="${1:-}"
    [[ -n "$name" ]] || usage_error "missing snapshot name"
    if [[ ! "$name" =~ ^[A-Za-z0-9][A-Za-z0-9._-]*$ ]]; then
        usage_error "invalid name '$name' (allowed: letters, digits, '.', '_', '-'; must not start with '.')"
    fi
}

# Shared save body: `dir_name` is the snapshot directory suffix, `label` is
# what the user called it (may be empty for a bare variant snapshot) and
# `variant` is the OctreeRaymarch variant id (empty for a legacy-style save
# that only records what it can compute).
write_snapshot() {
    local dir_name="$1" label="$2" variant="$3"

    require_app_stopped
    [[ -f "$CACHE_FILE" ]] ||
        die "no pipeline cache at $CACHE_FILE; run bin/app once to create it"
    local cache_bytes
    cache_bytes="$(file_bytes "$CACHE_FILE")"
    [[ "$cache_bytes" -gt 0 ]] || die "pipeline cache $CACHE_FILE is empty"

    ensure_snapshot_dir

    local stamp base dir n=2
    stamp="$(date -u +%Y%m%dT%H%M%SZ)"
    base="$SNAPSHOT_DIR/$stamp-$dir_name"
    dir="$base"
    while ! mkdir "$dir" 2>/dev/null; do
        dir="$base-$n"
        n=$((n + 1))
        [[ $n -le 100 ]] || die "cannot create a snapshot directory under $SNAPSHOT_DIR"
    done

    cp -- "$CACHE_FILE" "$dir/pipeline_cache.bin"
    local copied_bytes cache_sha shader_sha shader_scope git_head dirty
    copied_bytes="$(file_bytes "$dir/pipeline_cache.bin")"
    if [[ "$copied_bytes" != "$cache_bytes" ]]; then
        rm -rf "$dir"
        die "copy failed ($copied_bytes of $cache_bytes bytes); snapshot removed"
    fi
    local device_cache_state="none"
    if [[ -d "$DEVICE_CACHE_DIR" ]] &&
        compgen -G "$DEVICE_CACHE_DIR/*.bin" >/dev/null; then
        mkdir -p "$dir/device_cache"
        cp -a -- "$DEVICE_CACHE_DIR"/. "$dir/device_cache"/
        device_cache_state="captured"
    fi
    cache_sha="$(sha256_file "$dir/pipeline_cache.bin")"
    shader_sha="$(shader_tree_hash)"
    shader_scope="$(shader_hash_scope)"
    git_head="$(git -C "$ROOT" rev-parse --short HEAD 2>/dev/null || echo none)"
    dirty=no
    if [[ -n "$(git -C "$ROOT" status --porcelain -- shaders 2>/dev/null || true)" ]]; then
        dirty=yes
    fi

    {
        printf 'name=%s\n' "$dir_name"
        printf 'label=%s\n' "$label"
        printf 'variant=%s\n' "$variant"
        printf 'created=%s\n' "$(date -u +%Y-%m-%dT%H:%M:%SZ)"
        printf 'source=%s\n' "$CACHE_FILE"
        printf 'cache_bytes=%s\n' "$copied_bytes"
        printf 'cache_sha256=%s\n' "$cache_sha"
        printf 'device_cache=%s\n' "$device_cache_state"
        printf 'shader_tree_sha256=%s\n' "$shader_sha"
        printf 'shader_hash_scope=%s\n' "$shader_scope"
        printf 'git_head=%s\n' "$git_head"
        printf 'shaders_dirty=%s\n' "$dirty"
    } > "$dir/meta.txt"

    echo "saved $dir"
    echo "  cache:  $(fmt_bytes "$copied_bytes") (sha256 ${cache_sha:0:12})"
    echo "  shaders: ${shader_sha:0:12} [$shader_scope] (git $git_head, dirty=$dirty)"
    if [[ -n "$variant" ]]; then
        echo "  variant: $variant"
        echo "  restore with: scripts/pipeline_cache_snapshot.sh restore $dir_name"
        echo "                scripts/pipeline_cache_snapshot.sh restore-variant${label:+ $label}"
    else
        echo "  restore with: scripts/pipeline_cache_snapshot.sh restore $dir_name"
    fi
}

cmd_save() {
    local name="${1:-}"
    validate_name "$name"
    shift
    [[ $# -eq 0 ]] || usage_error "save takes exactly one name"

    local variant=""
    if command -v sha256sum >/dev/null 2>&1; then
        variant="$(octree_variant_id)"
    fi
    write_snapshot "$name" "$name" "$variant"
}

# T10: snapshot the warm cache under the current OctreeRaymarch shader
# variant, so each side of an A/B keeps its own warm entry set and a restore
# can never pair a cache with shaders it was not built from.
cmd_save_variant() {
    local label="${1:-}"
    shift || true
    [[ $# -eq 0 ]] || usage_error "save-variant takes at most one label"
    if [[ -n "$label" ]]; then
        validate_name "$label"
        [[ "$label" != rm-* ]] ||
            usage_error "label '$label' collides with the rm-<hash> variant id prefix"
    fi

    local variant dir_name
    require_octree_modules
    variant="$(octree_variant_id)"
    dir_name="$variant"
    [[ -z "$label" ]] || dir_name="$variant-$label"
    write_snapshot "$dir_name" "$label" "$variant"
}

snapshot_dirs() {
    local dirs=() d
    shopt -s nullglob
    for d in "$SNAPSHOT_DIR"/*/; do
        dirs+=("${d%/}")
    done
    shopt -u nullglob
    [[ ${#dirs[@]} -eq 0 ]] && return 0
    printf '%s\n' "${dirs[@]}" | sort -r
}

cmd_variant() {
    [[ $# -eq 0 ]] || usage_error "variant takes no arguments"
    require_octree_modules
    octree_variant_id
}

cmd_list() {
    [[ $# -eq 0 ]] || usage_error "list takes no arguments"
    if [[ ! -d "$SNAPSHOT_DIR" ]] || [[ -z "$(snapshot_dirs)" ]]; then
        echo "no snapshots in $SNAPSHOT_DIR"
        return 0
    fi

    local current_sha current_variant
    current_sha="$(shader_tree_hash)"
    current_variant=""
    if command -v sha256sum >/dev/null 2>&1; then
        current_variant="$(octree_variant_id)"
    fi
    printf '%-38s %-24s %10s  %-9s %s\n' "SNAPSHOT" "NAME" "SIZE" "SHADERS" "VARIANT"
    local dir id name bytes sha state variant vstate
    while IFS= read -r dir; do
        id="$(basename "$dir")"
        name="$(meta_value "$dir/meta.txt" name)"
        [[ -n "$name" ]] || name="${id#*-}"
        bytes="$(file_bytes "$dir/pipeline_cache.bin")"
        sha="$(meta_value "$dir/meta.txt" shader_tree_sha256)"
        if [[ -z "$sha" ]]; then
            state="unknown"
        elif [[ "$sha" == "$current_sha" ]]; then
            state="match"
        else
            state="differs"
        fi
        variant="$(snapshot_variant "$dir")"
        if [[ "$variant" == unknown ]]; then
            vstate="unknown"
        elif [[ -z "$current_variant" || "$variant" != "$current_variant" ]]; then
            vstate="differs"
        else
            vstate="match"
        fi
        printf '%-38s %-24s %10s  %-9s %s (%s)\n' "$id" "$name" \
            "$(fmt_bytes "$bytes")" "$state" "$variant" "$vstate"
    done < <(snapshot_dirs)
    echo
    echo "current shader tree: ${current_sha:0:12}"
    [[ -z "$current_variant" ]] || echo "current variant:     $current_variant"
    echo "restore: scripts/pipeline_cache_snapshot.sh restore <name>"
    echo "variant: scripts/pipeline_cache_snapshot.sh restore-variant [label]"
}

resolve_snapshot() {
    local want="$1" dir newest=""
    if [[ -d "$SNAPSHOT_DIR/$want" ]]; then
        printf '%s\n' "$SNAPSHOT_DIR/$want"
        return 0
    fi
    while IFS= read -r dir; do
        [[ -n "$dir" ]] || continue
        if [[ "$(basename "$dir")" == *-"$want" ]]; then
            newest="$dir"
        fi
    done < <(snapshot_dirs)
    if [[ -n "$newest" ]]; then
        printf '%s\n' "$newest"
        return 0
    fi
    return 1
}

# Newest snapshot for the current OctreeRaymarch variant, optionally narrowed
# to a label (`rm-<hash>-<label>` directories, or a matching meta label).
resolve_variant_snapshot() {
    local want_variant="$1" want_label="${2:-}" dir newest=""
    while IFS= read -r dir; do
        [[ -n "$dir" ]] || continue
        [[ "$(snapshot_variant "$dir")" == "$want_variant" ]] || continue
        if [[ -n "$want_label" ]]; then
            local label
            label="$(meta_value "$dir/meta.txt" label)"
            [[ "$label" == "$want_label" ]] || continue
        fi
        newest="$dir"
    done < <(snapshot_dirs)
    if [[ -n "$newest" ]]; then
        printf '%s\n' "$newest"
        return 0
    fi
    return 1
}

# Shared restore body: validates the snapshot checksum, replaces the cache
# atomically and reports how the shader tree relates to the snapshot.
restore_from_dir() {
    local src="$1"
    local image="$src/pipeline_cache.bin"
    [[ -f "$image" ]] || die "snapshot $src has no pipeline_cache.bin"
    local bytes
    bytes="$(file_bytes "$image")"
    [[ "$bytes" -gt 0 ]] || die "snapshot cache $image is empty"

    local want_sha have_sha
    want_sha="$(meta_value "$src/meta.txt" cache_sha256)"
    if [[ -n "$want_sha" ]]; then
        have_sha="$(sha256_file "$image")"
        [[ "$have_sha" == "$want_sha" ]] ||
            die "snapshot cache checksum mismatch ($have_sha != $want_sha); refusing to restore"
    else
        echo "warning: $src/meta.txt missing a checksum; restoring without verification" >&2
    fi

    require_app_stopped
    mkdir -p "$(dirname "$CACHE_FILE")"

    # Replace atomically: a crash mid-copy must not leave a torn cache that
    # RADV would reject at startup.
    local tmp="$CACHE_FILE.restore.$$"
    cp -- "$image" "$tmp"
    mv -f -- "$tmp" "$CACHE_FILE"

    # Keep the validated device-specific cache and the raw mirror in sync:
    # restore captured device files, or remove existing device files for an
    # older snapshot so the app loads the restored legacy raw cache instead.
    if [[ -d "$src/device_cache" ]]; then
        mkdir -p "$DEVICE_CACHE_DIR"
        rm -f "$DEVICE_CACHE_DIR"/*.bin "$DEVICE_CACHE_DIR"/*.tmp.* 2>/dev/null || true
        cp -a -- "$src/device_cache"/. "$DEVICE_CACHE_DIR"/
        echo "restored device cache files -> $DEVICE_CACHE_DIR"
    elif [[ -d "$DEVICE_CACHE_DIR" ]]; then
        rm -f "$DEVICE_CACHE_DIR"/*.bin "$DEVICE_CACHE_DIR"/*.tmp.* 2>/dev/null || true
        echo "removed device cache files in $DEVICE_CACHE_DIR (snapshot predates device cache)"
    fi

    echo "restored $(basename "$src") -> $CACHE_FILE ($(fmt_bytes "$bytes"))"

    local snap_sha current_sha
    snap_sha="$(meta_value "$src/meta.txt" shader_tree_sha256)"
    current_sha="$(shader_tree_hash)"
    if [[ -z "$snap_sha" ]] || [[ "$snap_sha" == "none" ]]; then
        echo "  shader tree: snapshot did not record a hash; a changed shader recompiles its entries"
    elif [[ "$snap_sha" == "$current_sha" ]]; then
        echo "  shaders match the snapshot: the next run should load the warm cache"
    else
        echo "  warning: shaders changed since this snapshot (${snap_sha:0:12} -> ${current_sha:0:12});" >&2
        echo "  RADV will recompile the changed pipelines, the rest stays warm" >&2
    fi
    local snap_variant current_variant
    snap_variant="$(snapshot_variant "$src")"
    current_variant=""
    if command -v sha256sum >/dev/null 2>&1; then
        current_variant="$(octree_variant_id)"
    fi
    if [[ "$snap_variant" != unknown && -n "$current_variant" ]]; then
        if [[ "$snap_variant" == "$current_variant" ]]; then
            echo "  variant: $snap_variant matches bin/shaders/"
        else
            echo "  warning: variant $snap_variant does not match the current $current_variant;" >&2
            echo "  RADV recompiles the OctreeRaymarch pipelines for the current shaders" >&2
        fi
    fi
}

cmd_restore() {
    local name="${1:-}"
    validate_name "$name"
    shift
    [[ $# -eq 0 ]] || usage_error "restore takes exactly one name"

    [[ -d "$SNAPSHOT_DIR" ]] || die "no snapshots in $SNAPSHOT_DIR"
    local src
    src="$(resolve_snapshot "$name")" ||
        die "no snapshot named '$name' in $SNAPSHOT_DIR (run list)"
    restore_from_dir "$src"
}

# T10: restore only a snapshot built from the current bin/shaders/. Refusing on
# a variant mismatch is the point: a cache from the other side of an A/B is
# warm for the wrong shader and would silently pay the full recompile while
# looking like a restored control.
cmd_restore_variant() {
    local label="${1:-}"
    shift || true
    [[ $# -eq 0 ]] || usage_error "restore-variant takes at most one label"
    [[ -z "$label" ]] || validate_name "$label"

    [[ -d "$SNAPSHOT_DIR" ]] || die "no snapshots in $SNAPSHOT_DIR"
    local variant
    require_octree_modules
    variant="$(octree_variant_id)" || die "cannot compute the OctreeRaymarch variant"
    local src
    if src="$(resolve_variant_snapshot "$variant" "$label")"; then
        restore_from_dir "$src"
        return 0
    fi

    # No match: report what exists so the caller can either build the variant
    # (run the app once warm, then save-variant) or force a cross-variant
    # restore with plain `restore <name>`.
    local dir seen=""
    echo "error: no snapshot for variant $variant${label:+ (label '$label')} in $SNAPSHOT_DIR" >&2
    while IFS= read -r dir; do
        [[ -n "$dir" ]] || continue
        seen+="  $(basename "$dir")  variant=$(snapshot_variant "$dir")"$'\n'
    done < <(snapshot_dirs)
    if [[ -n "$seen" ]]; then
        echo "available snapshots:" >&2
        printf '%s' "$seen" >&2
    fi
    echo "run the app once on the current shaders, then: scripts/pipeline_cache_snapshot.sh save-variant${label:+ $label}" >&2
    echo "to force a snapshot from another variant: scripts/pipeline_cache_snapshot.sh restore <snapshot>" >&2
    exit 1
}

main() {
    local cmd="${1:-}"
    case "$cmd" in
        save)
            shift
            cmd_save "$@"
            ;;
        restore)
            shift
            cmd_restore "$@"
            ;;
        variant)
            shift
            cmd_variant "$@"
            ;;
        save-variant)
            shift
            cmd_save_variant "$@"
            ;;
        restore-variant)
            shift
            cmd_restore_variant "$@"
            ;;
        list)
            shift
            cmd_list "$@"
            ;;
        -h|--help|help|"")
            usage
            [[ -n "$cmd" ]] || exit 2
            ;;
        *)
            echo "error: unknown command '$cmd'" >&2
            echo >&2
            usage >&2
            exit 2
            ;;
    esac
}

main "$@"
