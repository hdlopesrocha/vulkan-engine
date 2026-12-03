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
* **Usage:** sampled by `shaders/includes/sky/CelestialSphere.glsl` through
  scene descriptor binding 29. If the file is missing the engine falls back to
  the procedural direction-space star field
  (`shaders/includes/sky/Stars.glsl`).

The file is copied to `bin/textures/sky/` by the normal build (the Makefile
stages the whole `textures/` tree). Do not rename or re-encode it without
updating the credit above.
