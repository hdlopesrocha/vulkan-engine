#!/usr/bin/env python3
"""Mean colour / luminance statistics for a rectangular region of a PNG.

Usage:
    png_region_stats.py IMAGE.png X0 Y0 X1 Y1

X0..Y1 are FRACTIONS of the image (0..1), so the same window works across
resolutions. Prints:
    mean=r,g,b lum=<0..255> std=<0..255> n=<pixels>

Used by the cloud-shadow consistency test to follow the illumination of one
fixed patch of terrain (and one patch of fog) through a sequence of captures
taken at increasing cloud times.

Exit 0 on success, 2 on a bad image / arguments.
"""
import sys

from png_diff import read_png


def main():
    if len(sys.argv) != 6:
        print(__doc__, file=sys.stderr)
        return 2
    try:
        x0, y0, x1, y1 = (float(v) for v in sys.argv[2:6])
        w, h, ch, px = read_png(sys.argv[1])
    except Exception as exc:  # noqa: BLE001 - CLI tool, print the reason
        print(f"error: {exc}", file=sys.stderr)
        return 2
    ax, ay = int(max(0.0, min(1.0, x0)) * w), int(max(0.0, min(1.0, y0)) * h)
    bx, by = int(max(0.0, min(1.0, x1)) * w), int(max(0.0, min(1.0, y1)) * h)
    if bx <= ax or by <= ay:
        print("error: empty region", file=sys.stderr)
        return 2
    sr = sg = sb = 0.0
    lums = []
    n = 0
    for y in range(ay, by):
        base = y * w * ch
        for x in range(ax, bx):
            i = base + x * ch
            r, g, b = px[i], px[i + 1], px[i + 2]
            sr += r
            sg += g
            sb += b
            lums.append(0.2126 * r + 0.7152 * g + 0.0722 * b)
            n += 1
    mean_r, mean_g, mean_b = sr / n, sg / n, sb / n
    mean_l = sum(lums) / n
    var = sum((v - mean_l) ** 2 for v in lums) / n
    print(f"mean={mean_r:.2f},{mean_g:.2f},{mean_b:.2f} "
          f"lum={mean_l:.3f} std={var ** 0.5:.3f} n={n}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
