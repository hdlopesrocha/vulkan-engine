#!/usr/bin/env python3
"""Build compact report figures for STADIUM-MAT-03.

Inputs:
- logs/stadium-material-fidelity-implementation/before/renders/{day,night}
  (fresh baseline live compact-stadium Maximum captures);
- logs/stadium-material-fidelity-implementation/after/renders/{day,night}
  (fresh post-correction live compact-stadium Maximum captures);
- after extra close-ups/debug channels under
  logs/stadium-material-fidelity-implementation/after/extra/{live_day,live_night};
- before extra close-ups/debug channels from the STADIUM-MAT-02 audit baseline
  under logs/stadium-material-fidelity-audit/extra/{live_day,live_night}
  (same stadium model/material/shader hashes as the baseline HEAD).
"""
from __future__ import annotations
import json, os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", ".."))
IMPL = os.path.join(ROOT, "logs/stadium-material-fidelity-implementation")
BEFORE = os.path.join(IMPL, "before")
AFTER = os.path.join(IMPL, "after")
AUDIT = os.path.join(ROOT, "logs/stadium-material-fidelity-audit")
OUT = os.path.dirname(os.path.abspath(__file__))

def font(size):
    try:
        return ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", size)
    except OSError:
        return ImageFont.load_default()

def load_wrapper(base, mode):
    path = os.path.join(base, "renders", mode, "manifest.json")
    if not os.path.exists(path):
        return {}
    m = json.load(open(path, encoding="utf-8"))
    return {v["name"]: os.path.join(base, "renders", mode, v["file"]) for v in m.get("views", [])}

def load_extra(base, session):
    d = os.path.join(base, "extra", session)
    mp = os.path.join(d, "extra_manifest.json")
    if not os.path.exists(mp):
        return {}, {}
    m = json.load(open(mp, encoding="utf-8"))
    views = {v["name"]: os.path.join(d, v["file"]) for v in m.get("views", [])}
    debug = {(e["camera_id"], e["debug_mode"]): os.path.join(d, e["file"])
             for e in m.get("debug_views", [])}
    return views, debug

def contact_sheet(title, items, out_name, cols=4, tw=400, th=225, label_h=20, q=86):
    items = [(l, p) for l, p in items if p and os.path.exists(p)]
    if not items:
        return
    rows = (len(items) + cols - 1) // cols
    gap, top = 8, 34
    W = cols * tw + (cols + 1) * gap
    H = top + rows * (th + label_h + gap) + gap
    canvas = Image.new("RGB", (W, H), (22, 26, 32))
    draw = ImageDraw.Draw(canvas)
    draw.text((gap, 7), title, fill=(235, 240, 245), font=font(18))
    lf = font(13)
    for i, (label, path) in enumerate(items):
        r, c = divmod(i, cols)
        x = gap + c * (tw + gap)
        y = top + gap + r * (th + label_h + gap)
        canvas.paste(Image.open(path).convert("RGB").resize((tw, th), Image.LANCZOS), (x, y))
        draw.text((x + 2, y + th + 2), label, fill=(225, 232, 240), font=lf)
    out = os.path.join(OUT, out_name)
    canvas.save(out, quality=q, optimize=True)
    print(out, canvas.size, os.path.getsize(out))

def paired_rows(title, rows, out_name, left_tag, right_tag, hw=520, hh=293, q=86):
    rows = [r for r in rows if all(p and os.path.exists(p) for p in r[1:])]
    if not rows:
        return
    gap, label_h, top = 8, 20, 34
    W = 2 * hw + 3 * gap
    H = top + len(rows) * (hh + label_h + gap) + gap
    canvas = Image.new("RGB", (W, H), (22, 26, 32))
    draw = ImageDraw.Draw(canvas)
    draw.text((gap, 7), title, fill=(235, 240, 245), font=font(18))
    lf = font(14)
    for row, (label, a, b) in enumerate(rows):
        y = top + gap + row * (hh + label_h + gap)
        for col, (tag, path) in enumerate(((left_tag, a), (right_tag, b))):
            x = gap + col * (hw + gap)
            canvas.paste(Image.open(path).convert("RGB").resize((hw, hh), Image.LANCZOS), (x, y))
            draw.text((x + 2, y + hh + 2), f"{label} - {tag}", fill=(225, 232, 240), font=lf)
    out = os.path.join(OUT, out_name)
    canvas.save(out, quality=q, optimize=True)
    print(out, canvas.size, os.path.getsize(out))

def main():
    bd = load_wrapper(BEFORE, "day")
    # Baseline night comparison uses the STADIUM-MAT-02 audit capture set.
    bn_manifest = os.path.join(AUDIT, "live_renders/night/manifest.json")
    bn = {}
    if os.path.exists(bn_manifest):
        _m = json.load(open(bn_manifest, encoding="utf-8"))
        bn = {v["name"]: os.path.join(AUDIT, "live_renders/night", v["file"])
              for v in _m.get("views", [])}
    ad, an = load_wrapper(AFTER, "day"), load_wrapper(AFTER, "night")
    bxd, bxn = load_extra(AUDIT, "live_day")
    _, _ = load_extra(AUDIT, "live_night")
    axd, axdebug = load_extra(AFTER, "live_day")
    axn, axndebug = load_extra(AFTER, "live_night")

    day_names = ["main_entrance_south", "aerial_southeast", "ticket_facade",
                 "main_access_hall", "concourse_south_ring", "cafeteria_interior",
                 "vip_l2_panoramic_pitch", "close_concrete_steel_bowl",
                 "close_vip_glass_facade", "close_roof_acrylic_rim"]
    paired_rows("Maximum live day - STADIUM-MAT-03 before (baseline d92a097f) vs after",
                [(n, bd.get(n), ad.get(n)) for n in day_names],
                "before_after_day.jpg", "before d92a097f", "after STADIUM-MAT-03")
    night_names = ["main_entrance_south", "main_access_hall",
                   "concourse_south_ring", "cafeteria_interior",
                   "vip_l2_panoramic_pitch", "close_vip_glass_facade",
                   "close_roof_acrylic_rim", "close_scoreboard_led",
                   "close_advertising_led", "pitch_floodlit_corner"]
    paired_rows("Maximum live night - STADIUM-MAT-03 before (baseline d92a097f) vs after",
                [(n, bn.get(n), an.get(n)) for n in night_names],
                "before_after_night.jpg", "before d92a097f", "after STADIUM-MAT-03")

    contact_sheet("After live day - architectural/extra close-up review set (live compact-stadium)",
                  [(k, v) for k, v in axd.items()], "after_day_gallery.jpg", cols=4)
    arch = ["main_entrance_south", "aerial_southeast", "macro_concrete_facade_wall",
            "macro_roof_rib_structure", "close_scoreboard_led", "close_advertising_led",
            "macro_floodlight_lamps", "macro_scoreboard_feet", "macro_polymer_seat",
            "close_roof_acrylic_rim", "close_vip_glass_facade", "macro_vip_partition_wood"]
    contact_sheet("After live day - facade, composites, glass/acrylic and materials",
                  [(n, axd.get(n)) for n in arch], "after_architecture.jpg", cols=4)
    inter = ["cafeteria_interior", "public_toilet_e", "accessible_toilet_e",
             "medical_east", "boh_corridor", "vip_reception", "vip_l1_restaurant",
             "macro_bathroom_tiles_fixtures", "macro_kitchen_finish",
             "macro_corridor_floor", "ticket_hall", "concourse_south_ring"]
    contact_sheet("After live day - interiors, wet rooms, kitchen and finishes",
                  [(n, axd.get(n)) for n in inter], "after_interiors.jpg", cols=4)
    paired_rows("Extra live day interiors - audit baseline vs after",
                [(n, bxd.get(n), axd.get(n)) for n in
                 ("public_toilet_e", "accessible_toilet_e", "cafeteria_interior",
                  "macro_bathroom_tiles_fixtures", "macro_corridor_floor",
                  "macro_concrete_facade_wall", "macro_kitchen_finish",
                  "macro_roof_rib_structure")],
                "before_after_interiors.jpg", "before (audit a5ae5249)", "after STADIUM-MAT-03")
    modes_order = ["ShadingNormal", "Albedo", "HeightBump", "Roughness",
                   "AmbientOcclusion", "ReflectionColor", "Fresnel", "SurfaceWetness"]
    debug_items = []
    for cam in ("main_entrance_south", "main_access_hall", "public_toilet_e"):
        for m in modes_order:
            debug_items.append((f"{cam} / {m}", axdebug.get((cam, m))))
    contact_sheet("After live day - material debug channels (albedo/roughness/normal/height/AO/reflection/Fresnel/wetness)",
                  debug_items, "debug_channels.jpg", cols=8, tw=240, th=135, label_h=18, q=88)
    contact_sheet("After live night - extra facade/composites/wet-room review",
                  [(k, v) for k, v in axn.items()], "after_night_extra.jpg", cols=4)

if __name__ == "__main__":
    main()
