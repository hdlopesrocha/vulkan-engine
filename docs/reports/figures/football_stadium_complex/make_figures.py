#!/usr/bin/env python3
"""Build compact report figures from the fixed-camera day/night captures.

Inputs are the raw 1280x720 PNG renders and manifests under
logs/football-stadium-complex/renders/{day,night}/ produced by
scripts/render_football_stadium_complex.sh. The script writes JPEG contact
sheets and paired day/night comparison figures next to this file.
"""
from __future__ import annotations

import json
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", ".."))
RENDERS = os.path.join(ROOT, "logs/football-stadium-complex/renders")
OUT = os.path.dirname(os.path.abspath(__file__))

GROUPS = {
    "exterior_site": [
        "aerial_southeast", "aerial_northwest", "aerial_southwest",
        "aerial_northeast", "aerial_site_overview", "main_entrance_south",
        "main_approach_pedestrian", "main_ramp_entrance", "arrival_plaza_north",
        "ticket_facade", "cafeteria_exterior", "vip_facade",
        "vip_exterior_approach", "upper_lift_north_facade", "boh_service_exterior",
        "parking_east_empty", "parking_road_junction", "parking_accessible_promenade",
        "forest_edge_parking_roads", "forest_trail",
    ],
    "interior_facilities": [
        "main_access_hall", "ticket_hall", "concourse_south_ring",
        "concourse_north_facilities", "concourse_east_doors", "concourse_west_doors",
        "public_toilet_e", "accessible_toilet_e", "cafeteria_interior",
        "medical_east", "boh_corridor", "boh_operations", "boh_technical_plant",
        "vip_reception", "vip_l1_restaurant", "vip_l2_lounge",
        "vip_l2_panoramic_pitch", "vip_l2_partition", "vip_stair_core",
        "upper_lift_top_lobby",
    ],
    "seating_rainbow": [
        "bowl_rainbow_south", "bowl_rainbow_overview", "bowl_rainbow_corner",
        "bowl_rainbow_corner_se", "bowl_rainbow_corner_sw",
        "bowl_rainbow_corner_ne", "bowl_rainbow_corner_nw",
        "bowl_rainbow_tiers_same_contour", "seat_lod_near_transition",
        "seat_lod_far_transition",
    ],
}

PAIRS = [
    "aerial_site_overview", "main_entrance_south", "main_access_hall",
    "cafeteria_interior", "vip_l2_panoramic_pitch", "parking_east_empty",
    "forest_trail", "bowl_rainbow_overview", "bowl_rainbow_corner_se",
    "seat_lod_near_transition",
]

SINGLES = [
    ("day", "aerial_site_overview"),
    ("day", "main_entrance_south"),
    ("day", "main_approach_pedestrian"),
    ("day", "cafeteria_interior"),
    ("day", "vip_l2_panoramic_pitch"),
    ("day", "parking_east_empty"),
    ("day", "forest_trail"),
    ("day", "bowl_rainbow_overview"),
    ("day", "bowl_rainbow_corner_se"),
    ("day", "seat_lod_near_transition"),
    ("night", "main_entrance_south"),
    ("night", "vip_reception"),
    ("night", "parking_east_empty"),
    ("night", "forest_trail"),
    ("night", "bowl_rainbow_overview"),
]


def font(size: int):
    try:
        return ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", size)
    except OSError:
        return ImageFont.load_default()


def load_manifests():
    data = {}
    for mode in ("day", "night"):
        path = os.path.join(RENDERS, mode, "manifest.json")
        manifest = json.load(open(path, encoding="utf-8"))
        data[mode] = {
            view["name"]: os.path.join(RENDERS, mode, view["file"])
            for view in manifest["views"]
        }
    return data


def contact_sheet(mode: str, group: str, names, paths, cols=4, tw=420, th=236):
    rows = (len(names) + cols - 1) // cols
    gap, label_h = 10, 28
    width = cols * tw + (cols + 1) * gap
    height = rows * (th + label_h) + (rows + 1) * gap + 34
    canvas = Image.new("RGB", (width, height), (22, 26, 32))
    draw = ImageDraw.Draw(canvas)
    title_font = font(20)
    label_font = font(16)
    draw.text((gap, 6), f"Football Stadium complex - {mode} - {group} ({len(names)} fixed cameras)",
              fill=(235, 240, 245), font=title_font)
    for index, name in enumerate(names):
        row, col = divmod(index, cols)
        x = gap + col * (tw + gap)
        y = 34 + gap + row * (th + label_h + gap)
        image = Image.open(paths[name]).convert("RGB").resize((tw, th), Image.LANCZOS)
        canvas.paste(image, (x, y))
        draw.text((x + 2, y + th + 3), f"{index + 1:02d} {name}",
                  fill=(225, 232, 240), font=label_font)
    out = os.path.join(OUT, f"{mode}_{group}.jpg")
    canvas.save(out, quality=88, optimize=True)
    print(out, canvas.size, os.path.getsize(out))


def paired_figure(name: str, paths, half_w=640, half_h=360):
    gap, label_h, top = 10, 30, 34
    width = 2 * half_w + 3 * gap
    height = top + half_h + label_h + gap
    canvas = Image.new("RGB", (width, height), (22, 26, 32))
    draw = ImageDraw.Draw(canvas)
    title_font = font(20)
    label_font = font(17)
    draw.text((gap, 6), f"{name}: day (left) vs night (right)",
              fill=(235, 240, 245), font=title_font)
    for index, mode in enumerate(("day", "night")):
        x = gap + index * (half_w + gap)
        y = top
        image = Image.open(paths[mode][name]).convert("RGB").resize((half_w, half_h), Image.LANCZOS)
        canvas.paste(image, (x, y))
        draw.text((x + 2, y + half_h + 5), mode, fill=(225, 232, 240), font=label_font)
    out = os.path.join(OUT, f"pair_{name}.jpg")
    canvas.save(out, quality=88, optimize=True)
    print(out, canvas.size, os.path.getsize(out))


def single(mode: str, name: str, paths):
    image = Image.open(paths[mode][name]).convert("RGB")
    out = os.path.join(OUT, f"single_{mode}_{name}.jpg")
    image.save(out, quality=90, optimize=True)
    print(out, image.size, os.path.getsize(out))


def main():
    manifests = load_manifests()
    for mode in ("day", "night"):
        paths = manifests[mode]
        for group, names in GROUPS.items():
            missing = [name for name in names if name not in paths]
            if missing:
                raise SystemExit(f"missing {mode} views: {missing}")
            contact_sheet(mode, group, names, paths)
    for name in PAIRS:
        paired_figure(name, manifests)
    for mode, name in SINGLES:
        single(mode, name, manifests)


if __name__ == "__main__":
    main()
