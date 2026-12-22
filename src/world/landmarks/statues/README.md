# `src/world/landmarks/statues/`

Statue and monument landmark data note. Cristo Rei and Padrão dos
Descobrimentos are `.vkmodel` documents in
[`assets/models/`](../../../../assets/models/README.md); there are no C++ model
classes here. Both are placed by `assets/scenes/lisbon.vkscene`
(`sceneConfiguration.models`) through the generic `ModelDocument` interpreter.

**API reference:** [API.md](API.md)

| Document | Content |
|---|---|
| `cristo-rei.vkmodel` | 25 m square four-arch pedestal, chapel, 82 m statue platform, 28 m Christ figure with 28 m arm span and terrace/plaza. |
| `padrao-descobrimentos.vkmodel` | 46 × 20 m caravel ensemble, 52 m roof terrace, 33 figures, sails, north facade and 50 m compass rose. |

The far billboard is baked from each document's `impostor.solids`; materials
and dimensions are stored in the `.vkmodel` files.
