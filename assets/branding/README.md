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
| `developed-by-banner.mp4` | Animated 3D branding banner: 1280x720, 30 FPS, 120 frames / 4 s seamless H.264 loop on a pure green `#00FF00` chroma-key field. Bottom-left shows a smooth wobbly 3D sphere-traced SDF blob as blue frosted glass with reflections, a surface-following plasma Voronoi texture and camera-view-generated plasma pulse lines, an extra-soft wide ray-carved tunnel healed over the loop, an accumulating glowing orb at the SDF-centre focus fed by intense plasma rays from the wordmark, an emissive lens flare shining from that orb inside the hole, and an intensified radial burst/spike/ember burst around it; a morphing adaptive octree whose nodes subdivide/deform with the carved SDF, retract around the tunnel, and warm/light up at cube edges and vertices crossed by the wordmark rays (warm ray-light glow plus haloed white-hot node glints); a bold rounded Russo One raymarched 3D SDF wordmark "developed by: hdlopesrocha" with smooth rounded-extrusion normals, procedural volumetric material, raymarched volumetric lightning and adaptive octree cubes on the text, plus SDF contour rings and intense comet-like plasma rays emitted across "hdlopesrocha" that arc into the accumulating SDF-centre orb and its lens flare. Animation Studio's default overlay is this Video layer with the green key enabled (similarity 0.60, smoothness 0.20), so final exports ignore the green. |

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

- **3D octree + SDF logo** — a smooth wobbly smooth-union SDF blob (breathing
  ellipsoid plus heavily smooth-blended lobes, matching the original logo's
  organic form) is sphere-traced as **blue frosted glass**: deep translucent
  blue glass body, blurred internal scattering rim, procedural sky/light
  environment reflections weighted by Fresnel, and broad soft + tight
  specular highlights. Its surface carries a true 3D plasma Voronoi material
  evaluated on surface points (F2-F1 glowing cell borders, per-cell plasma tone
  variation and domain-warped plasma flow) plus plasma pulsed lines generated
  from the camera view direction (wavefront sheets along the view vector and
  concentric pulses expanding from the view axis, evaluated in 3D so they wrap
  around the wobbling blob). The laser's noise-cycled direction carves an
  extra-soft, wide tunnel (smooth-subtraction blend k=0.27, radius 0.40) along
  its active 3D ray from the visible surface entry inward; carve progress
  follows a raised cosine loop (solid at the seam, fully open mid-loop) and the
  tunnel walls glow emissive with amber/plasma light. Around it an adaptive
  octree is rebuilt from the carved SDF corner signs each frame: surface cells
  subdivide, interior-solid nodes are skipped, cube corners deform along the
  SDF gradient, and nodes along the current laser tunnel shrink/retract or
  disappear according to the local removal amount.
- **Real smoothed 3D SDF text with procedural volumetric material** —
  "developed by:" and "hdlopesrocha" use the smooth rounded Russo One font
  (no drop shadow, no dark keyline, no stacked slices): each frame's exact 2D
  glyph SDF (Felzenszwalb EDT, warped by a column wave and travelling metaball
  bulges so the letters blob-animate) is turned into a rounded-extrusion 3D SDF
  and sphere-traced with real 3D normals and lighting. The text carries a
  procedural 3D material (flowing fBm tone, strata/cell bands, cyan/teal
  gradient, key light, specular highlight, Fresnel rim) and raymarched
  volumetric lightning: domain-warped 3D electric filaments are evaluated on
  the surface and integrated at several interior depths along the view ray,
  then emitted with a soft glow bloom. The same adaptive octree cube effect is
  applied to the text: quadtree-like cubes are rebuilt each frame from the
  warped text SDF, deform along its gradient, and surround/overlay the glyphs
  with matching faces and wireframes.
- **Ray animation** — the standalone laser beam is gone. 26 intense
  comet-like plasma rays are emitted across the "hdlopesrocha" wordmark glyphs
  (cool-white source glints, white-hot cores with amber/cyan curved trails) and
  arc in from above and below into a luminous glowing orb accumulating at the
  SDF-centre focus inside the soft carved hole. A deterministic per-spark
  arrival pulse (`orb_energy`) drives the orb's radius, white-hot core, warm
  bloom, internal plasma swirl, glass shell highlight and lens flare, so it
  swells and brightens as rays are absorbed and loops seamlessly. The orb's
  **emissive lens flare** includes an inner core, warm bloom, anamorphic
  horizontal/vertical streaks, six-point star needles, cyan/violet halo rings,
  orbiting sparks and larger ghost discs along the optic axis from the logo
  scene; the tunnel walls glow emissive. Where the wordmark rays cross the
  adaptive **octree**, they illuminate its cube edges/faces and node vertices:
  the shared `text_ray_paths` geometry feeds `octree_ray_light_field`, a warm
  per-pixel light halo along every active ray trail that brightens/warms
  crossed octree pixels and strengthens their alpha, while projected cube
  vertices near a ray get warm haloed white-hot node glints. Around the
  surface hole the carved crater keeps its pulsing flare, radial energy spikes
  and orbiting plasma embers while the retracting octree nodes and soft tunnel
  follow the noise-cycled carve axis.

The clip is a seamless 4 s loop and stays compact (~2.5 MiB) because the
backdrop is flat green. Regenerate with:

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
