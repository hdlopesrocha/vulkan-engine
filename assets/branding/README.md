# `assets/branding/`

Project logo artwork, animated branding media and README/social branding.
This folder is staged to `bin/assets/branding/` so Animation Studio's default
2D overlay layer can composite the green-screen animated banner
`developed-by-banner.mp4` (with chroma key enabled) over exported animation
frames; `logo.png` remains available for image overlay layers and static
branding.

## Contents

| File | Purpose |
|---|---|
| `logo.png` | Production logo: 512x512 RGBA PNG with a transparent background, translucent cube/glow artwork, an organically feathered outer alpha and a tightly cropped emblem that fills the frame edge-to-edge vertically; also used by the README and image overlay layers. |
| `logo-master.webp` | 1600x1600 RGB AI-generated master image (`opencode/muse-image-2.0`), preserved as the source for deterministic post-processing. The master carries the emblem on a navy backdrop; the final logo removes it. |
| `developed-by-banner.mp4` | Animated 3D branding banner: 1280x720, 30 FPS, 120 frames / 4 s seamless H.264 loop on a pure green `#00FF00` chroma-key field. Bottom-left shows a 3D sphere-traced SDF blob whose tunnel is smoothly carved away by an amber laser from the top-right front and heals over the loop, a morphing adaptive octree whose nodes subdivide/deform with the carved SDF and retract around the laser tunnel, a bold rounded Russo One 3D extruded SDF wordmark "developed by: hdlopesrocha" that ripples like blobs and carries adaptive octree cube lattices/nodes of its own, plus SDF contour rings and moving raymarch beads. Animation Studio's default overlay is this Video layer with the green key enabled (similarity 0.60, smoothness 0.20), so final exports ignore the green. |

## Design

The emblem visualizes the engine's core algorithms in one compact mark:

- **Adaptive octree lattice** — recursive wireframe cubes, large at the
  perimeter and subdividing toward the surface, matching the flattened adaptive
  octree node table used by the raymarcher.
- **Signed distance field + smooth CSG zero set** — the luminous cyan/teal
  organic body is a smooth-blended SDF form with a torus-like cavity; contour
  isolines and Voronoi/fBm cell textures across its surface echo procedural
  materials, strata, cracks and generated micro-detail.
- **Sphere-traced primary ray** — the warm amber beam crosses the octree cells,
  with glowing dots marking march samples and a bright hit point where the ray
  reaches the SDF surface.
- **Palette** — cyan/teal linework, dark blue cube shading and an amber
  highlight, matching the futuristic editor theme in
  `src/core/theme/ImGuiTheme.cpp`. The navy field is removed in the final PNG;
  the logo composites cleanly over dark, checker and white backgrounds.

## Background removal and border opacity

`logo.png` is 512x512 RGBA. The master's dark navy backdrop is keyed out with
alpha, while the solid cyan SDF body stays fully opaque and foreground colours
are un-premultiplied relative to the navy field so the translucent cube
linework and glow survive on any background. An irregular organic feather
fades the remaining outer artwork toward transparency instead of ending in a
square or circular clip.

After masking, the artwork is trimmed to its visible alpha bounds and re-centred
on a fresh 512x512 canvas at the maximum uniform fit: the visible artwork spans
roughly 479x510 px, filling the frame vertically to 1 px from each edge and
leaving 16--17 px on the left and right due to the emblem's aspect ratio.
Measured on the shipped image: about 49.8% of pixels are fully opaque, 22.0%
are partially transparent (feathered outer artwork and translucent cubes) and
28.2% are fully transparent. All outer-frame pixels and corners have
`alpha = 0`.

The outer alpha mask is procedural and deterministic: a domain-warped angular
radial field with low-frequency lobes is eroded by multi-octave 2D value-noise
fBm and passed through a smoothstep feather, then hard-zeroed on the outer
frame. The background keying and outer mask live in `remove_navy_background()`
and `organic_alpha()` in `scripts/process_logo.py`.

## AI provenance and regeneration

The master artwork was generated with the image model
`opencode/muse-image-2.0` from this prompt:

> Square 1:1 app-icon logo emblem for a modern Vulkan real-time 3D engine, no
> text, no letters, no watermark, no border, no rounded-square frame, no
> circular badge. Centered compact iconic composition on a deep midnight navy
> background that fills the whole canvas right to the edges. Core motif: an
> isometric adaptive octree cube lattice, recursive cubes subdividing into
> smaller octants toward the center and fading into sparse large cubes at the
> perimeter; nested inside and emerging from the lattice is a smooth-blended
> signed-distance-field (SDF) organic form — a seamless smooth-union of a
> sphere, rounded box and capsule with a torus cutout, glowing luminous cyan
> and teal with subtle procedural fBm noise, Voronoi cell facets, contour
> isolines and eroded strata across its surface. A single sharp warm amber-gold
> camera ray pierces diagonally through the octree cells and terminates in a
> bright hit point on the SDF surface, showing sphere-tracing steps as small
> glowing dots along the ray. Style: refined geometric vector-like emblem,
> crisp luminous lines, subtle volumetric glow, deep navy #07111c field, cyan
> #33f2ff primary, teal #0e7f92 secondary, warm amber #ffb347 accent, high
> contrast, balanced silhouette, uncluttered, readable at 64 pixels, modern
> game-engine / graphics-research branding, no photorealistic scenery, no
> landscape, no people, no UI, no text.

`scripts/process_logo.py` crops the master to a 1538x1538 square centred on the
emblem cluster, applies a subtle colour/contrast grade, keys out the navy
backdrop, applies the procedural organic outer mask, trims the result to its
visible alpha bounds (3% alpha floor) and re-centres it at maximum uniform
fill on the final 512x512 RGBA PNG (`CONTENT_FILL = 1.0`). Regenerate from the
repository root (requires Python 3 with Pillow and NumPy):

```sh
python3 scripts/process_logo.py --preview logs/logo/preview.png
```

`--preview` writes a local three-background contact sheet (dark navy,
transparency checker, white) under the ignored `logs/` tree for review.

## Animation Studio branding banner

`developed-by-banner.mp4` is generated procedurally by
`scripts/generate_branding_banner.py` (Pillow + NumPy + FFmpeg, multi-process
frame rendering):

- **3D octree + SDF logo** — a smooth-union SDF blob (breathing ellipsoid
  lobes) is sphere-traced per pixel with normals, lighting, Fresnel rim,
  animated contour lines and Voronoi facets. A tunnel aligned with the laser
  axis is smoothly carved out by the ray (carve progress follows a raised
  cosine loop: solid at the loop seam, fully open in the middle, with smooth
  radius growth and amber-heated tunnel walls). Around it an adaptive octree
  is rebuilt from the carved SDF corner signs each frame: surface cells
  subdivide, interior-solid nodes are skipped, cube corners deform along the
  SDF gradient, and nodes along the laser tunnel shrink/retract or disappear
  according to the local removal amount.
- **Smooth rounded bold 3D SDF blob text** — "developed by:" and "hdlopesrocha"
  use the rounded Russo One font, built from exact 2D signed distance fields
  (Felzenszwalb EDT) and extruded into layered opaque 3D block slices. A column
  wave plus travelling metaball bulges (subtracted from the SDF) makes the
  glyphs swell and wobble like blobs, while SDF contour rings and glow travel
  outward. The same adaptive octree cube effect is applied to the text:
  quadtree-like cubes are rebuilt each frame from the warped text SDF, deform
  along its gradient, surround and overlay the glyphs with matching faces and
  wireframes, and subdivide/retract as the letters blob-animate.
- **Ray animation** — an amber raymarch laser comes from the top-right front
  (its 3D world direction has a strong toward-camera component) and aims at the
  ray entry lip/rim on the SDF blob/octree, with moving sphere-trace beads,
  a pulsing hit spark and a glowing carving tunnel; the hit point tracks the
  morphing blob.

The clip is a seamless 4 s loop and stays small (~1.5 MiB) because the backdrop
is flat green. Regenerate with:

```sh
python3 scripts/generate_branding_banner.py --preview-only   # 6-frame keyed preview
python3 scripts/generate_branding_banner.py                  # full MP4 + preview
```

Frames and the keyed three-background contact sheet are written under
`logs/branding-banner/` (ignored). In Animation Studio the default
`brandingDefaults()` overlay is this Video layer at `(0,0)` intrinsic 1280x720
with `chromaKey=true`, green key colour, similarity `0.60` and smoothness
`0.20`; `OverlayCompositor` decodes it through `OverlayVideoDecoder` (FFmpeg)
at each frame timestamp and removes the green before blending.
