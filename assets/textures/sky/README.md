# Sky textures

## `milkyway.jpg` — real all-sky panorama

* **Source:** ESO — *The Milky Way panorama* (`eso0932a`),
  <https://www.eso.org/public/images/eso0932a/>
* **Credit:** ESO/S. Brunier
* **Licence:** Creative Commons Attribution 4.0 International (CC BY 4.0),
  as used by the ESO Public Image Archive. The image is redistributed here
  unmodified (only the filename changed) for use as the engine's celestial
  sphere.
* **Projection:** equirectangular, 6000 × 3000, 2:1. The horizontal axis is a
  full 360° (longitude) and the vertical axis is 180° (latitude). The Milky Way
  is the bright band across the middle; the south celestial pole is at the
  bottom edge.
* **Usage:** sampled by `shaders/includes/weather/CelestialSphere.glsl` through
  scene descriptor binding 29. If the file is missing the engine falls back to
  the procedural direction-space star field
  (`shaders/includes/weather/Stars.glsl`).

The file is copied to `bin/assets/textures/sky/` by the normal build (the Makefile
stages the whole `assets/textures/` tree). Do not rename or re-encode it without
updating the credit above.

## `moon/` — real lunar albedo, normal and surface maps

* **Source:** NASA Scientific Visualization Studio, *CGI Moon Kit* (SVS 4720),
  <https://svs.gsfc.nasa.gov/4720>. Albedo: `lroc_color_2k.jpg` (LROC WAC
  natural-colour mosaic). Displacement: `ldem_3_8bit.jpg` (LOLA elevation).
* **Credit:** NASA's Scientific Visualization Studio / LRO LROC and LOLA teams.
  NASA media is generally not copyrighted; see the NASA media usage
  guidelines. The maps are redistributed here for the engine's celestial moon.
* **Files:**
  * `lroc_color_2k.jpg` — sRGB equirectangular albedo, 2048×1024.
  * `ldem_3_8bit.jpg` — source elevation preview, 1024×512.
  * `moon_normal.png` — tangent-space normal map generated from the elevation
    (x = −dh/du, y = +dh/dv), 2048×1024.
  * `moon_surface.png` — packed linear map: R roughness, G ambient occlusion,
    B height, 2048×1024.
* **Usage:** sampled by the moon path in
  `shaders/includes/weather/CelestialSphere.glsl` through scene descriptor
  bindings 30 (albedo), 31 (normal) and 32 (packed surface). Missing files fall
  back to a 1×1 neutral pixel and the procedural moon.
* **Regeneration:** the normal/surface maps are derived from
  `ldem_3_8bit.jpg`; the generator is documented in
  `scripts/README.md` (weather/moon asset notes).
