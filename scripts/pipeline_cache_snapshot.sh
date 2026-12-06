#!/usr/bin/env bash
# Snapshot / restore the RADV pipeline cache around a shader A/B (T10).
#
# A shader edit invalidates the entries in bin/pipeline_cache.bin and the next
# run recompiles the large OctreeRaymarch pipelines (354 s single-pass + 249 s
# split on the 680M test machine, docs/renderdoc/iteration4_plan.md T10). Save
# the warm cache before an A/B and restore it afterwards so the control run
# starts warm again.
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
#
# Environment:
#   CACHE_FILE    default <root>/bin/pipeline_cache.bin
#   SNAPSHOT_DIR  default <root>/logs/pipeline_cache
#
# Bash + coreutils + awk. python3 (stdlib) is used only for the flock probe
# when available; without it the lock owner PID is checked instead.
# `restore <name>` picks the newest snapshot whose directory ends in -<name>;
# the full directory name selects one exactly.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CACHE_FILE="${CACHE_FILE:-$ROOT/bin/pipeline_cache.bin}"
SNAPSHOT_DIR="${SNAPSHOT_DIR:-$ROOT/logs/pipeline_cache}"

usage() {
    cat <<'EOF'
Snapshot / restore bin/pipeline_cache.bin around a shader A/B (T10).

Usage:
  scripts/pipeline_cache_snapshot.sh save <name>
  scripts/pipeline_cache_snapshot.sh restore <name>
  scripts/pipeline_cache_snapshot.sh list

Snapshots live in logs/pipeline_cache/<UTC timestamp>-<name>/ (pipeline_cache.bin
plus meta.txt with the cache and shader-tree hashes). `restore <name>` picks the
newest snapshot with that name; a full directory name restores exactly that one.
save/restore refuse to run while bin/app holds the single-instance lock.

Environment:
  CACHE_FILE    default <root>/bin/pipeline_cache.bin
  SNAPSHOT_DIR  default <root>/logs/pipeline_cache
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

cmd_save() {
    local name="${1:-}"
    validate_name "$name"
    shift
    [[ $# -eq 0 ]] || usage_error "save takes exactly one name"

    require_app_stopped
    [[ -f "$CACHE_FILE" ]] ||
        die "no pipeline cache at $CACHE_FILE; run bin/app once to create it"
    local cache_bytes
    cache_bytes="$(file_bytes "$CACHE_FILE")"
    [[ "$cache_bytes" -gt 0 ]] || die "pipeline cache $CACHE_FILE is empty"

    ensure_snapshot_dir

    local stamp base dir n=2
    stamp="$(date -u +%Y%m%dT%H%M%SZ)"
    base="$SNAPSHOT_DIR/$stamp-$name"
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
    cache_sha="$(sha256_file "$dir/pipeline_cache.bin")"
    shader_sha="$(shader_tree_hash)"
    shader_scope="$(shader_hash_scope)"
    git_head="$(git -C "$ROOT" rev-parse --short HEAD 2>/dev/null || echo none)"
    dirty=no
    if [[ -n "$(git -C "$ROOT" status --porcelain -- shaders 2>/dev/null || true)" ]]; then
        dirty=yes
    fi

    {
        printf 'name=%s\n' "$name"
        printf 'created=%s\n' "$(date -u +%Y-%m-%dT%H:%M:%SZ)"
        printf 'source=%s\n' "$CACHE_FILE"
        printf 'cache_bytes=%s\n' "$copied_bytes"
        printf 'cache_sha256=%s\n' "$cache_sha"
        printf 'shader_tree_sha256=%s\n' "$shader_sha"
        printf 'shader_hash_scope=%s\n' "$shader_scope"
        printf 'git_head=%s\n' "$git_head"
        printf 'shaders_dirty=%s\n' "$dirty"
    } > "$dir/meta.txt"

    echo "saved $dir"
    echo "  cache:  $(fmt_bytes "$copied_bytes") (sha256 ${cache_sha:0:12})"
    echo "  shaders: ${shader_sha:0:12} [$shader_scope] (git $git_head, dirty=$dirty)"
    echo "  restore with: scripts/pipeline_cache_snapshot.sh restore $name"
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

cmd_list() {
    [[ $# -eq 0 ]] || usage_error "list takes no arguments"
    if [[ ! -d "$SNAPSHOT_DIR" ]] || [[ -z "$(snapshot_dirs)" ]]; then
        echo "no snapshots in $SNAPSHOT_DIR"
        return 0
    fi

    local current_sha
    current_sha="$(shader_tree_hash)"
    printf '%-38s %-22s %10s  %s\n' "SNAPSHOT" "NAME" "SIZE" "SHADERS"
    local dir id name bytes sha state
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
        printf '%-38s %-22s %10s  %s\n' "$id" "$name" "$(fmt_bytes "$bytes")" "$state"
    done < <(snapshot_dirs)
    echo
    echo "current shader tree: ${current_sha:0:12}"
    echo "restore: scripts/pipeline_cache_snapshot.sh restore <name>"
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

cmd_restore() {
    local name="${1:-}"
    validate_name "$name"
    shift
    [[ $# -eq 0 ]] || usage_error "restore takes exactly one name"

    [[ -d "$SNAPSHOT_DIR" ]] || die "no snapshots in $SNAPSHOT_DIR"
    local src
    src="$(resolve_snapshot "$name")" ||
        die "no snapshot named '$name' in $SNAPSHOT_DIR (run list)"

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
