# `sounds/`

Alert audio and the scripts that produce and play it. The mp3 files, `play.sh`,
`say.sh` and `edge_tts_say.py` are committed; `.dynamic/` and the queue files are
runtime state and ignored by git.

## Contents

| File / folder | Purpose |
|---|---|
| `build*.mp3`, `debug*.mp3` | Build and debug start, success and error announcements. |
| `run*.mp3`, `clean.mp3`, `cloc.mp3`, `shaders*.mp3` | Run, clean, line-count and shader-phase announcements. |
| `setup-*.mp3` | Startup-step announcements enqueued by `playSetupAlert()` in `MyApp.cpp`. |
| `play.sh` | Enqueues (`--enqueue`) and plays (`--drain`) alerts one at a time. |
| `say.sh` | Synthesizes runtime text (cloc count, commit subject, compiler diagnostic) and queues it. |
| `edge_tts_say.py` | Edge neural TTS helper; tries `api.msedgeservices.com`, then the legacy host. |
| `.dynamic/`, `.queue.d/`, `.queue.lock` | Local TTS cache, playback queue and player lock; ignored. |

## Notes

- `make sounds` regenerates the checked-in mp3s from `SOUND_PHRASES` through
  `say.sh --save`; the default voice is `en-US-AriaNeural`.
- `make` / `make debug` announce the build phase and result, and speak the first
  compiler diagnostic after a failure. `make commit` speaks the commit subject
  and archives the full message under `logs/`.
- Alerts are serialized through the queue, so build and app voices never
  overlap. A missing player or edge-tts leaves the alert silent; there is no
  robotic fallback. Players are tried in order: mpv, ffplay, mpg123, cvlc.
