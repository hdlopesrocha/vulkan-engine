# Christ Redeemer (Cristo Rei) scene

`Christ Redeemer (Lisbon)` is a standalone SDF monument scene based on Lisbon's
**Cristo Rei** (Christ the King) in Almada. It uses the same
`SceneLoaderCallback` + `SceneTypeRegistry` path as the other procedural
scenes, but the content is a single hand-authored monument rather than a
terrain heightfield.

Start it from **File → Generate Scene → Christ Redeemer (Lisbon)**, or with the
headless shortcuts:

```sh
VULKAN_CHRIST_REDEEMER=1 make run-debug
# self-exiting capture:
VULKAN_GENERATE_SCENE=christ-redeemer VULKAN_BENCH_EXIT_AFTER=2 bin/app
```

The agent API uses the stable type id:

```sh
python3 scripts/agent_client.py cmd '{"cmd":"scene.generate","type":"christ-redeemer"}'
```

## Scale and composition

World units are metres. The model follows the real monument's proportions:

| Part | Size / position |
|---|---|
| Circular plaza | 220 m radius, top at `y = 0` |
| Three terraces | radii 32 / 27 / 23 m, `y = 0..4.5` |
| Pedestal tower | 18 × 76 × 14 m, base at `y = 4.5`, top at `y = 82` |
| Rounded arch passage | 8.4 m wide, crown at ~`y = 42.5` |
| Top platform / statue plinth | `y = 82..85` |
| Figure | ~27 m tall, from `y = 85` to `y = 112` |
| Arm span | ~28.4 m |

The figure faces +Z (the river-facing side of the real monument). The scene is
deliberately local: the plaza is the only ground, so the monument is framed
against the engine sky instead of the full Lisbon city scene.

## SDF construction

The scene is built entirely from `SignedDistanceFunction` primitives:

- **Plaza and terraces** — large `CylinderDistanceFunction` slabs with the
  stone-floor material.
- **Pedestal** — `BoxDistanceFunction` tower, base band, corner pilasters, side
  ribs, cornice, top platform and plinth. The rounded arch is a box opening
  followed by a `CylinderDistanceFunction` crown rotated to the Z axis, both
  applied with `DeleteSignedDistanceOperation` to cut a tunnel through the
  tower. A shallow cross relief sits on the river-facing facade.
- **Robe** — `RobeDistanceFunction` (new): a flared, elliptical solid of
  revolution with a smooth waist profile and twelve vertical flutes. The radius
  profile eases from the hem through the waist to the shoulders, while the
  flutes twist slightly with height and are scaled by a conservative fold
  Lipschitz factor.
- **Body and head** — ellipsoids for the chest, shoulder mantle, head, hair,
  beard, nose and ears; a capsule for the neck; a capsule for the brow; shallow
  ellipsoid eye sockets are deleted after the face is unioned.
- **Arms and hands** — tapered capsules for the upper arm and forearm, an
  ellipsoid palm, four tapered-capsule fingers and a thumb per hand.
- **Details** — a `TaperedCylinderDistanceFunction` belt and a
  `TorusDistanceFunction` collar.

Every part is stamped with `AddSignedDistanceOperation` into the opaque layer;
the arch and eye sockets use `DeleteSignedDistanceOperation`. The statue uses
finer leaf sizes (`0.25 m` for the robe/body, `0.12 m` for the face, `0.10 m`
for fingers and eye sockets) while the plaza uses `2 m` and the pedestal
`0.4–0.8 m`, keeping the node budget focused on the figure.

Materials come from the existing packs: `Wall_Stone_010` for the
pedestal, `Stone_Floor_002` for the plaza and statue, with triplanar mapping
and HSV tints to read as pale limestone against grey concrete.

## Camera

The default pose is a raised three-quarter-front view at `(0, 70, 130)` with
zero yaw and a slight downward pitch (`-6°`), far plane `1500 m`. It keeps the
statue, the pedestal arch, the cross relief and the plaza steps in frame. An
explicit `VULKAN_CAMERA` override still wins.

## Files

| File | Role |
|---|---|
| `scenes/ChristRedeemerSceneLoader.hpp` | Monument composition, materials, tile sizes and camera. |
| `sdf/primitives/RobeDistanceFunction.*` | Fluted elliptical robe field used by the figure. |
| `scenes/SceneType.*` | `christ-redeemer` type registration and display name. |
| `MyApp.cpp` | `VULKAN_CHRIST_REDEEMER` and `VULKAN_GENERATE_SCENE=christ-redeemer` shortcuts. |

See also [scenes/README.md](../scenes/README.md),
[sdf/primitives/README.md](../sdf/primitives/README.md) and
[math/README.md](../math/README.md).
