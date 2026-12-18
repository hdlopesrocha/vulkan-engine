# `src/server/web/`

Vue 3 + Vite single-page viewer for the octree chunk stream. The built bundle is served by the C++ `WebServer` at `/`, and the same source runs under Vite's development server.

## Contents

| File / folder | Purpose |
|---|---|
| `index.html` | Vite entry document; mounts `#app` and loads `/src/main.js`. |
| `package.json`, `package-lock.json` | Package metadata and npm scripts (`dev`, `build`, `preview`); depends on Vue 3, Vite 6 and `@vitejs/plugin-vue`. |
| `vite.config.js` | Vue plugin, relative asset base (`base: './'`), `dist` output, and a dev proxy for `/ws` and `/health` to `localhost:8080`. |
| `src/` | Viewer source: Vue shell, shared store, CHK1 codec, WebGL renderer, camera, math and components (see `src/README.md`). |
| `dist/` | Generated production bundle written by `npm run build`; ignored by git and served by `WebServer`. |
| `node_modules/` | Installed npm dependencies; generated and ignored by git. |

## Notes

Run `npm install` once, then `npm run dev` and open `http://localhost:5173`; the dev proxy forwards WebSocket and health requests to a local `bin/server` on port 8080. `npm run build` writes `dist/` for `WebServer` to serve. Open the viewer through the server (`http://localhost:8080/`), not as a `file://` HTML page, because the WebSocket connection carries the scene data.
