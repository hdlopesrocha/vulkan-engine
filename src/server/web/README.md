# `src/server/web/`

Vue 3 + Vite single-page application containing the octree chunk viewer and the Animation Graph Editor workspace. The built bundle is served by the C++ `WebServer` at `/`, and the same source runs under Vite's development server. The WebGL viewer remains the default workspace; **Animation Graph** switches to the node/timeline editor inside the same app (no second frontend or SPA route).

## Contents

| File / folder | Purpose |
|---|---|
| `index.html` | Vite entry document; mounts `#app` and loads `/src/main.js`. |
| `package.json`, `package-lock.json` | Package metadata and npm scripts (`dev`, `build`, `preview`); depends on Vue 3, Vite 6, `@vitejs/plugin-vue` and the `@vue-flow/core`, `@vue-flow/background`, `@vue-flow/minimap` graph canvas packages. |
| `vite.config.js` | Vue plugin, relative asset base (`base: './'`), `dist` output, and a dev proxy for `/ws`, `/health` and `/animation` to `localhost:8080`. |
| `src/` | Viewer + Animation Graph Editor source: Vue shell, shared viewer store, CHK1 codec, WebGL renderer, camera/math, pure editor data modules and components (see `src/README.md`). |
| `dist/` | Generated production bundle written by `npm run build`; tracked in git and served by `WebServer` (also staged to `bin/web/`). |
| `node_modules/` | Installed npm dependencies; generated and ignored by git. |

## Notes

Run `npm install` once, then `npm run dev` and open `http://localhost:5173`; the dev proxy forwards WebSocket, health and `/animation` requests to a local server on port 8080. `npm run build` writes `dist/` for `WebServer` to serve. Open the app through the server (`http://localhost:8080/`), not as a `file://` HTML page, because the WebSocket connections carry scene data and editor commands. The editor needs the engine server (`bin/server` serves CPU project editing/validation/save/load; the Vulkan app `bin/app --serve` additionally renders through the existing offline pipeline and serves the MP4 via `GET /animation/video`). CPU editor tests run via `scripts/test_animation_graph_editor.sh`; `--build` also runs `npm run build`.
