# `assets/videos/base/`

Committed default video textures: three square, short-GOP H.264 clips that
`MyApp` loads into the video texture array at setup. These are the only video
clips tracked by git; the engine loads converted clips only.

## Contents

| File / folder | Purpose |
|---|---|
| `216170.mp4` | Default converted clip loaded into a video slot at startup. |
| `352596.mp4` | Default converted clip loaded into a video slot at startup. |
| `64811-510851140.mp4` | Default converted clip loaded into a video slot at startup. |

Files are 1024x1024, carry the `engine-video-texture` comment tag, and are
deduplicated by basename against `assets/videos/extra/`.

## Notes

- Regenerate from `assets/videos/raw/base/` with `scripts/convert_videos.sh`.
- Every build stages this folder to `bin/assets/videos/base/` (copy only); the app
  scans the staged copy first.
- See `assets/videos/README.md` for conversion defaults and the Video Textures widget.
