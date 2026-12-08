#!/usr/bin/env python3
"""Import downloaded texture packs into the engine layout.

Each `assets/textures/*.zip` contains one Poly Haven-style material pack whose maps use
vendor names (`baseColor`, `normal`, `roughness`, `height`, `ambientOcclusion`,
or `COLOR`, `NRM`, `ROUGH`, `DISP`, `OCC`, ...). This script renames them to the
engine's fixed five-map layout:

    assets/textures/<Pack>/COLOR.jpg    albedo
    assets/textures/<Pack>/NORMAL.jpg   tangent-space normal
    assets/textures/<Pack>/HEIGHT.jpg   height / displacement
    assets/textures/<Pack>/ROUGH.jpg    roughness
    assets/textures/<Pack>/OCC.jpg      ambient occlusion

Pack folders are named in the engine's `Title_Snake_Case` style. All maps are
converted to JPEG (quality 92, normal maps 95) so the repository stays small and
matches the existing packs. A missing ambient-occlusion map is replaced by a
neutral white one, and a source that ships a specular map instead of roughness
gets `ROUGH.jpg` from the inverted grayscale specular.

Usage
-----
    ./scripts/import_textures.py                 # import every assets/textures/*.zip
    ./scripts/import_textures.py --keep-zips     # keep the source archives
    ./scripts/import_textures.py --dry-run       # print the plan only

The script never overwrites an existing pack folder unless `--overwrite` is
given, and it skips the vendor `Material_<id>` thumbnail.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import sys
import tempfile
import zipfile

from PIL import Image, ImageOps

# Vendor role names, matched as a suffix of the file stem. The keys are the
# engine's fixed map names; order matters because the longest match wins.
# SPEC is only a fallback source for ROUGH.
ROLE_SUFFIXES = {
    "COLOR": ("_basecolor", "_base color", "_albedo", "_color", "_col"),
    "NORMAL": ("_normal", "_nrm", "_norm"),
    "HEIGHT": ("_height", "_displacement", "_disp"),
    "ROUGH": ("_roughness", "_rough"),
    "OCC": ("_ambientocclusion", "_ambient occlusion", "_ao", "_occ"),
    "SPEC": ("_spec",),
}

THUMBNAIL = re.compile(r"^material[_\s-]*\d+", re.IGNORECASE)


def canonical_pack_name(raw: str) -> str:
    """`Stone Path 002` -> `Stone_Path_002`; keeps digits and case."""
    tokens = re.split(r"[_\s]+", raw.strip())
    return "_".join(token[:1].upper() + token[1:] for token in tokens if token)


def classify(file_name: str) -> tuple[str, str] | None:
    """Returns (pack, role) for one source file, or None for thumbnails etc."""
    stem, _ = os.path.splitext(file_name)
    if THUMBNAIL.match(stem):
        return None
    lowered = stem.lower()
    for role, suffixes in ROLE_SUFFIXES.items():
        for suffix in suffixes:
            if lowered.endswith(suffix):
                pack = stem[: len(stem) - len(suffix)]
                return canonical_pack_name(pack), role
    return None


def collect_plan(zip_path: str) -> dict[str, dict[str, str]]:
    """Maps pack -> role -> member path inside the archive."""
    plan: dict[str, dict[str, str]] = {}
    with zipfile.ZipFile(zip_path) as archive:
        for member in archive.namelist():
            if member.endswith("/"):
                continue
            classified = classify(os.path.basename(member))
            if classified is None:
                continue
            pack, role = classified
            plan.setdefault(pack, {})[role] = member
    return plan


# Packs whose role split is broken in the download (mislabelled or stray maps).
# The engine pack name maps to explicit member names inside the archive.
OVERRIDES: dict[str, dict[str, str]] = {
    "Grass_003": {
        "COLOR": "Grass_003_COLOR.jpg",
        "NORMAL": "Grass_003_NRM.jpg",
        "HEIGHT": "Grass_003_DISP.png",
        # The source names the roughness map `Grass_0034_ROUGH`; there is no AO.
        "ROUGH": "Grass_0034_ROUGH.jpg",
    },
}


def neutral_ao(path: str) -> None:
    Image.new("RGB", (512, 512), (255, 255, 255)).save(path, "JPEG", quality=90)


def convert(source: str, target: str, role: str) -> None:
    quality = 95 if role in ("NORMAL", "HEIGHT") else 92
    with Image.open(source) as image:
        image = image.convert("RGB")
        image.save(target, "JPEG", quality=quality, optimize=True)


def convert_spec_to_rough(source: str, target: str) -> None:
    # Specular-only packs: bright specular detail maps to lower roughness.
    with Image.open(source) as image:
        image = ImageOps.invert(image.convert("L")).convert("RGB")
        image.save(target, "JPEG", quality=92, optimize=True)


def import_archive(zip_path: str, textures_dir: str, overwrite: bool,
                   dry_run: bool) -> list[str]:
    imported: list[str] = []
    base = os.path.basename(zip_path)
    plan = collect_plan(zip_path)
    if base in ("drive-download-20261207T134402Z-1-001.zip",):
        # The broken Grass_003 archive also contains a stray Grass_004 OCC map.
        plan = {"Grass_003": OVERRIDES["Grass_003"]}
    for pack, roles in sorted(plan.items()):
        target_dir = os.path.join(textures_dir, pack)
        if os.path.isdir(target_dir) and not overwrite:
            print(f"[textures] {pack}: already imported, skipping")
            continue
        missing = [role for role in ("COLOR", "NORMAL", "HEIGHT")
                   if role not in roles]
        rough_from_spec = "ROUGH" not in roles and "SPEC" in roles
        if not rough_from_spec and "ROUGH" not in roles:
            missing.append("ROUGH")
        if missing:
            print(f"[textures] {pack}: missing {missing}, skipping",
                  file=sys.stderr)
            continue
        planned = sorted(roles)
        if rough_from_spec:
            planned.remove("SPEC")
            planned.append("ROUGH(from SPEC)")
        print(f"[textures] {pack}: {', '.join(planned)}")
        if dry_run:
            imported.append(pack)
            continue
        with tempfile.TemporaryDirectory() as temp:
            with zipfile.ZipFile(zip_path) as archive:
                def extract(member: str) -> str:
                    source = os.path.join(temp, os.path.basename(member))
                    with archive.open(member) as handle, open(source, "wb") as out:
                        shutil.copyfileobj(handle, out)
                    return source

                os.makedirs(target_dir, exist_ok=True)
                for role in ("COLOR", "NORMAL", "HEIGHT", "ROUGH", "OCC"):
                    if role == "ROUGH" and rough_from_spec:
                        source = extract(roles["SPEC"])
                        convert_spec_to_rough(
                            source, os.path.join(target_dir, "ROUGH.jpg"))
                    elif role in roles:
                        source = extract(roles[role])
                        convert(source, os.path.join(target_dir, f"{role}.jpg"), role)
            if "OCC" not in roles:
                neutral_ao(os.path.join(target_dir, "OCC.jpg"))
        imported.append(pack)
    return imported


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    parser.add_argument("--textures", default=os.path.join(root, "assets", "textures"))
    parser.add_argument("--keep-zips", action="store_true")
    parser.add_argument("--overwrite", action="store_true")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()

    archives = sorted(
        os.path.join(args.textures, name)
        for name in os.listdir(args.textures)
        if name.lower().endswith(".zip"))
    if not archives:
        print("[textures] no assets/textures/*.zip to import")
        return 0

    imported: list[str] = []
    for archive in archives:
        imported.extend(import_archive(archive, args.textures, args.overwrite,
                                       args.dry_run))
    if imported and not args.dry_run and not args.keep_zips:
        for archive in archives:
            os.remove(archive)
        print(f"[textures] removed {len(archives)} source archive(s)")
    print(f"[textures] {len(set(imported))} pack(s) imported")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
