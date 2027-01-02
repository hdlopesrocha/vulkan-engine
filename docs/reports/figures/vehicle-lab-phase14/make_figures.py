#!/usr/bin/env python3
"""Compose committed Vehicle Lab Phase 14 evidence contact sheets from the
genuine Maximum captures under logs/vehicle-lab-phase14/."""
import json
import os
import shutil
import sys
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", ".."))
CAP = os.path.join(ROOT, "logs/vehicle-lab-phase14/captures/maximum")
BEFORE = os.path.join(ROOT, "logs/vehicle-lab-phase14/before")
OUT = os.path.dirname(os.path.abspath(__file__))

CATEGORIES = [
    ("hatchback", "Hatchback"),
    ("sedan", "Executive Sedan"),
    ("sportscoupe", "Sports Coupe"),
    ("stationwagon", "Station Wagon"),
    ("suv", "SUV"),
    ("pickup", "Pickup"),
    ("supercar", "Supercar"),
]

def font(size=18):
    try:
        return ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", size)
    except Exception:
        return ImageFont.load_default()

def tile(path, w, h, label):
    img = Image.open(path).convert("RGB")
    img = img.resize((w, h), Image.LANCZOS)
    canvas = Image.new("RGB", (w, h + 26), (20, 22, 26))
    canvas.paste(img, (0, 0))
    d = ImageDraw.Draw(canvas)
    d.text((6, h + 4), label, fill=(235, 238, 242), font=font(16))
    return canvas

def contact(paths_labels, cols, tile_w, tile_h, out_name):
    rows = (len(paths_labels) + cols - 1) // cols
    cell_h = tile_h + 26
    canvas = Image.new("RGB", (cols * tile_w, rows * cell_h), (12, 14, 17))
    for i, (path, label) in enumerate(paths_labels):
        if not os.path.exists(path):
            raise FileNotFoundError(path)
        canvas.paste(tile(path, tile_w, tile_h, label),
                     ((i % cols) * tile_w, (i // cols) * cell_h))
    canvas.save(os.path.join(OUT, out_name))
    print("wrote", out_name, canvas.size)

def main():
    os.makedirs(OUT, exist_ok=True)
    # Before / after (Phase 13 genuine baseline vs Phase 14).
    ba = [
        (os.path.join(BEFORE, "before_sedan_front_three_quarter.png"), "BEFORE Phase 13: sedan front 3/4"),
        (os.path.join(BEFORE, "before_sedan_side.png"), "BEFORE Phase 13: sedan side"),
        (os.path.join(CAP, "sedan_04_front_three_quarter.png"), "AFTER Phase 14: sedan front 3/4"),
        (os.path.join(CAP, "sedan_03_side.png"), "AFTER Phase 14: sedan side"),
    ]
    contact(ba, 2, 640, 360, "before_after_sedan.png")

    side = [(os.path.join(CAP, f"{k}_03_side.png"), label) for k, label in CATEGORIES]
    contact(side, 2, 480, 270, "categories_side.png")

    front34 = [(os.path.join(CAP, f"{k}_04_front_three_quarter.png"), label)
               for k, label in CATEGORIES]
    contact(front34, 2, 480, 270, "categories_front_three_quarter.png")

    rear34 = [(os.path.join(CAP, f"{k}_05_rear_three_quarter.png"), label)
              for k, label in CATEGORIES]
    contact(rear34, 2, 480, 270, "categories_rear_three_quarter.png")

    front_rear = []
    for k, label in CATEGORIES:
        front_rear.append((os.path.join(CAP, f"{k}_01_front.png"), f"{label}: front"))
        front_rear.append((os.path.join(CAP, f"{k}_02_rear.png"), f"{label}: rear"))
    contact(front_rear, 4, 360, 203, "categories_front_rear.png")

    creator = [
        (os.path.join(CAP, "creator_sporty_front_three_quarter.png"), "Creator: sporty front 3/4"),
        (os.path.join(CAP, "creator_sporty_side.png"), "Creator: sporty side"),
        (os.path.join(CAP, "creator_executive_front_three_quarter.png"), "Creator: executive front 3/4"),
        (os.path.join(CAP, "creator_executive_side.png"), "Creator: executive side"),
    ]
    contact(creator, 2, 640, 360, "creator_parameters.png")

    shutil.copyfile(os.path.join(CAP, "lineup_all_categories.png"),
                    os.path.join(OUT, "lineup.png"))
    shutil.copyfile(os.path.join(CAP, "manifest.json"),
                    os.path.join(OUT, "capture_manifest.json"))
    shutil.copyfile(os.path.join(CAP, "manifest.tsv"),
                    os.path.join(OUT, "capture_manifest.tsv"))
    if os.path.exists(os.path.join(BEFORE, "manifest.tsv")):
        shutil.copyfile(os.path.join(BEFORE, "manifest.tsv"),
                        os.path.join(OUT, "before_manifest.tsv"))
    summary = {
        "after_views": len(json.load(open(os.path.join(CAP, "manifest.json")))["views"]),
        "before_views": len([l for l in open(os.path.join(BEFORE, "manifest.tsv")) if l.strip()]) - 1,
        "categories": [k for k, _ in CATEGORIES],
        "note": "Contact sheets are composed from genuine Maximum 1280x720 engine captures; see logs/vehicle-lab-phase14/ for raw evidence.",
    }
    json.dump(summary, open(os.path.join(OUT, "evidence.json"), "w"), indent=2)
    print("wrote evidence.json")

if __name__ == "__main__":
    main()
