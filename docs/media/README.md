# `docs/media/`

Committed landing-page media referenced from the root `README.md`. This folder
is documentation media, not runtime data; the build does not stage it into
`bin/assets/`.

## Contents

| File | Purpose |
|---|---|
| `brick-text-cinematic.gif` | README hero animation for the v0.5.0 brick-text cinematic scene: 800x450, 10 FPS, 40 frames (4 s), looping 128-colour GIF with Bayer dithering, about 7.6 MiB so it stays below GitHub's 10 MB inline-image limit. |

## Source and regeneration

The GIF is converted from the Maximum-quality brick-text cinematic render
`logs/brick-text-cinematic/render/out.mp4`, which is byte-identical to the
tracked export `output/animations/brick_text_v050.mp4`. GitHub READMEs do not
play committed MP4 files inline (only GitHub-hosted `user-attachments` videos
receive a player), so the README embeds the GIF and wraps it in a link to the
tracked MP4. Regenerate from the repository root:

```sh
ffmpeg -y -i output/animations/brick_text_v050.mp4 \
  -vf "fps=10,scale=800:-1:flags=lanczos,split[s0][s1];[s0]palettegen=max_colors=128:stats_mode=diff[p];[s1][p]paletteuse=dither=bayer:bayer_scale=5:diff_mode=rectangle" \
  -loop 0 docs/media/brick-text-cinematic.gif
```
