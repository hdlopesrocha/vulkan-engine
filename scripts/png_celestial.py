#!/usr/bin/env python3
"""Celestial-sphere capture statistics (star photo + moon).

Commands:
    stats IMAGE              lit=<count> pct=<percent> maxrun=<px>
    moon IMAGE [CROP]        peak=<lum> peakR=.. peakG=.. peakB=..
                             mean=<lum> meanR=.. meanG=.. meanB=..
    diff IMAGE BASE [CROP]   same fields, measured on max(IMAGE - BASE, 0)
                             so the night dome/star field does not dilute the
                             moon colour (capture BASE with the moon disabled)

`stats` is the same lit-pixel/max-run measure used by png_stars.py but works on
any PNG; `moon` looks at a centred square crop (default 40 px, matching a ~0.5°
disc at 720p/60°) and reports the brightest pixel and the crop means. The colour
is read from the peak pixel; the ratio between its channels is what the sky
tests assert (the lunar phase scales all channels equally, so it cannot
confound the reddening check).

Exit 0 on success, 2 when the image cannot be read.
"""
import sys

from png_diff import read_png

THRESHOLD = 60.0


def luminance(r, g, b):
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def cmd_stats(path):
    w, h, ch, px = read_png(path)
    lit = 0
    max_run = 0
    for y in range(h):
        run = 0
        base = y * w * ch
        for x in range(w):
            i = base + x * ch
            if (px[i] + px[i + 1] + px[i + 2]) / 3.0 > THRESHOLD:
                lit += 1
                run += 1
                max_run = max(max_run, run)
            else:
                run = 0
    print(f"lit={lit} pct={100.0 * lit / (w * h):.4f} maxrun={max_run}")


def _crop_stats(px, w, h, ch, crop, base_px=None):
    cx, cy = w // 2, h // 2
    half = crop // 2
    x0, x1 = max(0, cx - half), min(w, cx + half)
    y0, y1 = max(0, cy - half), min(h, cy + half)
    peak = -1.0
    peak_rgb = (0, 0, 0)
    sr = sg = sb = 0
    count = 0
    for y in range(y0, y1):
        row = y * w * ch
        for x in range(x0, x1):
            i = row + x * ch
            if base_px is None:
                r, g, b = px[i], px[i + 1], px[i + 2]
            else:
                # Positive per-channel difference: the moon is additive, so
                # this isolates its radiance from the night dome/star field.
                r = max(px[i] - base_px[i], 0)
                g = max(px[i + 1] - base_px[i + 1], 0)
                b = max(px[i + 2] - base_px[i + 2], 0)
            lum = luminance(r, g, b)
            sr += r
            sg += g
            sb += b
            count += 1
            if lum > peak:
                peak = lum
                peak_rgb = (r, g, b)
    if count == 0:
        print("error: empty crop", file=sys.stderr)
        return None
    mr, mg, mb = sr / count, sg / count, sb / count
    pr, pg, pb = peak_rgb
    print(f"peak={peak:.2f} peakR={pr} peakG={pg} peakB={pb} "
          f"mean={luminance(mr, mg, mb):.2f} meanR={mr:.2f} meanG={mg:.2f} meanB={mb:.2f}")
    return 0


def cmd_moon(path, crop):
    w, h, ch, px = read_png(path)
    result = _crop_stats(px, w, h, ch, crop)
    return 2 if result is None else result


def cmd_moon_diff(path, baseline, crop):
    w, h, ch, px = read_png(path)
    bw, bh, bch, bpx = read_png(baseline)
    if (w, h, ch) != (bw, bh, bch):
        print("error: image and baseline sizes differ", file=sys.stderr)
        return 2
    result = _crop_stats(px, w, h, ch, crop, bpx)
    return 2 if result is None else result


def main():
    if len(sys.argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    cmd = sys.argv[1]
    try:
        if cmd == "stats" and len(sys.argv) == 3:
            cmd_stats(sys.argv[2])
            return 0
        if cmd == "moon" and len(sys.argv) in (3, 4):
            crop = int(sys.argv[3]) if len(sys.argv) == 4 else 40
            return cmd_moon(sys.argv[2], crop)
        if cmd == "diff" and len(sys.argv) in (4, 5):
            crop = int(sys.argv[4]) if len(sys.argv) == 5 else 40
            return cmd_moon_diff(sys.argv[2], sys.argv[3], crop)
    except Exception as exc:  # noqa: BLE001 - CLI tool, print the reason
        print(f"error: {exc}", file=sys.stderr)
        return 2
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())
