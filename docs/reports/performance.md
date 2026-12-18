# Performance audit iteration 3: verified fixes and template

This file is the iteration-3 audit archive, the reusable report template and
the execution record for the five issues that iteration found. The current
consolidated CPU/GPU report is [`performance.tex`](performance.tex); the
RenderDoc + callgrind iteration lives in
[`renderdoc/performance_iteration4.tex`](renderdoc/performance_iteration4.tex)
with its actionable plan in
[`renderdoc/iteration4_plan.md`](renderdoc/iteration4_plan.md). The newer
rendering-techniques inventory and same-detail ray-marcher culling/occlusion
plan is [`performance_report.tex`](performance_report.tex).

**Iteration-3 audit:** 20 pages, five issues found and fixed. The post-fix clean
run is a `-O0 -g -DDEBUG` Main scene after the iteration-1 remediation
(`34e9b249`), the leaf-card foliage (`76be6d77`, `d85b3c53`) and the five fixes:
**18.73 s** `LocalScene::loadScene`, **10.60 s** forest (**5.35 s** impostor
bake + **5.26 s** stamp), **683,522**-node table, **161,664** leaf cards,
**100.14 ms** card-ready frame, **203.91 ms** table-publish frame, **46.83 ms**
steady GPU. The pre-fix audit baseline was 22.77 s load, 14.42 s forest,
365.50 ms card frame and 48.34 ms steady GPU.

## Iteration 2 issue snapshot and result

| ID | Severity | Issue | Result |
|---|---|---|---|
| N1 | High | Content-ready frame rebuilt 161,664 cards on the render thread (316.43 ms) although the forest workers built the same vectors | **Fixed** — card build 7.84 ms, 9 layers reused / 0 rebuilt, content-ready frame 100.14 ms; settings hash closes the load-time race |
| N2 | Critical | A table revision was visible after 2.76 s (706.8 ms build + 2,052.7 ms samples), not one frame | **Fixed** — one slice + scoped buckets: 0.46–0.58 s build, 0.09–0.12 s samples, 0.13 s publish; edit-to-visible 0.94–1.21 s; `VERIFY MATCH` |
| N3 | High | Forest-view frame 227.28 ms vs 119.61 ms terrain-only; cards added 41.30 ms | **Fixed (near target)** — 74,150/161,664 cards dropped, card pass 35.57 ms, cork frame 207.84 ms (2.8 ms over 205 ms) |
| N4 | High | 36-view impostor bake was 9.23 s of the 14.42 s forest | **Fixed** — pitch-row tier: bake 5.35 s, load 18.73 s; full-quality control 10.57 s / 24.54 s; far A/B within noise. These measurements predate the 90-degree top-down row; the current atlas is 48 views. |
| N5 | Low | `octreeT` absorbed the previous queue tail; depth/water slots dead | **Fixed** — Synchronization2 `ALL_COMMANDS`, dead intervals retired, card toggle no longer moves `octreeT` |

The benchmark-attribution fix also landed: `VULKAN_BENCH_REPORT` now waits for
`!sceneContentLoading()` plus the first raymarch revision, so it reports 257
ready frames instead of 867 frames including the load.

## Iteration 1/2 execution status and post-fix result

| Measurement | Iteration 1 | Iteration 2 pre-fix | Iteration 3 post-fix |
|---|---:|---:|---:|
| `LocalScene::loadScene` | 55.35 s | 22.77 s | **18.73 s** |
| Forest total | 45.66 s | 14.42 s | **10.60 s** |
| Impostor bake / stamp | — | 9.23 / 5.20 s | **5.35 / 5.26 s** |
| Table nodes | 777,530 | 683,522 | **683,522** |
| Table headroom | 8,902 (1.13%) | 102,910 (13.1%) | **102,910 (13.1%)** |
| Table build / samples | render thread | 706.8 / 2,052.7 ms worker | **793.8 / 1,970.3 ms worker** |
| Publish | seconds | 74.1 ms | **43.3 ms** |
| Card build / upload | render thread | 316.43 / 11.60 ms | **7.84 / 36.16 ms** |
| Content-ready frame | 3,561.86 ms | 365.50 ms | **100.14 ms** |
| Table-publish frame | 3,561.86 ms | 232.69 ms | **203.91 ms** |
| Steady GPU | 95.8 ms pass sum | 48.34 ms | **46.83 ms** |
| Cork cards / no cards | — | 227.28 / 185.98 ms | **207.84 / 172.27 ms** |
| Edit-to-visible | — | 2.76 s worker | **0.94–1.21 s second stroke** |

| Issue | Status |
|---|---|
| C1 | **Closed** — stamp phase at its 5.26 s critical-path floor; bake 5.35 s with the tier |
| C2 | **Closed for the table path** — incremental slice + scoped samples + 43.3 ms publish; first-stroke undo snapshot is the residual |
| H1 | **Closed** — 683,522 / 786,432 (86.9%), 102,910 nodes headroom |
| H2 | **Closed** — device-local node/root, 15.9 ms upload for 65.62 MB |
| H3 | **Closed** — Synchronization2 intervals; dead slots retired |
| H4 | **Mostly closed** — remaining idles are the documented major-rebuild/teardown exceptions |
| M1 | **Closed** — forest bake/stamp, card build/drain/upload, table build/sample/publish and incremental timers |
| M2 | **Closed** — two-table ping-pong retains capacity |
| M3 | **Partial** — one shared CPU table per revision; each pane still owns its GPU revision |
| M4 | **Closed** — queue map logged once; no queues added |
| L1 | **Closed** — initial `UploadManager::flush()` removed |
| L2 | **Closed** — `[frame] acquire-timeout` logged separately |

## Iteration 3 fix verification

| Check | Result |
|---|---|
| N1 card hash/order | 9 reused, 0 rebuilt; same 161,664 cards; settings hash guard |
| N2 table hash | full `14460719875104966031`; incremental `VERIFY MATCH` |
| N2 vegetation | `scoped placement VERIFY MATCH` (404,215 samples, 18 buckets) |
| N2 stroke latency | 0.46–0.58 s build, 0.09–0.12 s samples, 0.13 s publish, 0.94–1.21 s end-to-end |
| N3 card drop | 74,150 / 161,664 (45.9%); cork frame 207.84 ms, target 190–205 ms |
| N4 bake A/B | tier 5.35 s vs full 10.57 s; load 18.73 vs 24.54 s; 800 m diff below repeat noise |
| N5 intervals | `imgui` 0.37 → 0.00008 ms; card toggle leaves `octreeT` at 116.1–116.7 ms |
| Tree regression | `scripts/test_trees.sh` passes (9 layers, 108 instances, repeats, families, cork toggle) |
| Validation | normal debug validation clean; GPU-assisted aborts in `vkCreateDevice` on this host |

## Template for a performance report

### File skeleton

Copy this block into a new report source and replace the angle-bracket
placeholders. Keep the section order: it moves from the claim, through the
measurements, to the fixes, and ends with the reproducible commands.

```latex
\documentclass[11pt,a4paper]{article}
\usepackage[margin=1in]{geometry}
\usepackage{booktabs}
\usepackage{longtable}
\usepackage{graphicx}
\usepackage{hyperref}
\usepackage{listings}
\usepackage{xcolor}
\usepackage{enumitem}
\usepackage{caption}
\usepackage{amsmath}
\usepackage{amssymb}
\usepackage{tcolorbox}
\tcbuselibrary{breakable}

\hypersetup{colorlinks=true,linkcolor=blue,filecolor=magenta,urlcolor=cyan}
\tcbset{promptbox/.style={colback=blue!5!white,colframe=blue!75!black,
  title={#1},fonttitle=\bfseries,before skip=6pt,after skip=6pt,breakable}}
\setlength{\emergencystretch}{3em}
\sloppy

\title{Performance Audit: Vulkan Engine \\
\large <Scope: the one sentence a reader can repeat>}
\author{}
\date{\today}

\begin{document}
\maketitle

\begin{abstract}
<One paragraph: the measured wall time, the measured counter, the single
largest share, the issue counts and the score. Every number here must appear
again in the measured-budget table.>
\end{abstract}

\tableofcontents
\newpage

\section{Executive Summary}
\subsection{Scope and Method}
<What is in scope, what is out, exact build flags, exact command, device and
swapchain if relevant. State whether the run was clean or under host load.>
\subsection{Headline Numbers}
<5-8 bullet items. Each: number, denominator, source.>
\subsection{Iteration N-1 Scorecard}
<Table: old ID, status, measured outcome.>
\subsection{Issue Register}
<Table: new ID, severity, measured cost, one-line fix.>
\subsection{Recommended Order}
<Order + why. Put measurement fixes before the items they make measurable.>

\section{The Gate}
<Population gate and runtime gate. State the hash/capture that must match.>

\section{Measured Budgets}
<booktabs table: measurement, value, evidence (file:line or log line).
Separate the clean run from the variance run and from retired baselines.>

\section{Remediation Results}
<Old issue by old issue: status, measured before/after, residual.>

\section{<Population/Foliage Anatomy>}
<Where the time goes; the independent units; the data structure; cost model.>

\section{<First-Frame/Stall Anatomy>}
<Frame order; fence wait and update() ordering; interactive paths; noise.>

\section{New Issues}
\subsection{N1: <title>}
\label{sec:n1}
\textbf{Severity: <level>.}
\textbf{Evidence.} <file:line, measured cost>
\textbf{Mechanism.} <why the cost exists>
\textbf{Fix.} <minimal change>
\textbf{Expected effect.} <range + assumptions>
\textbf{Validation.} <hash/capture/validation>
\begin{tcolorbox}[promptbox={Prompt --- N1: <short goal>}]
<copy-paste implementation brief: goal, steps, files, validation>
\end{tcolorbox}

\section{Deliberately Unchanged}
<What this audit does not touch and why.>

\section{Implementation Roadmap and Expected Deltas}
<Table: item, change, estimated effect, dependency.>

\section{Overall Score}
\subsection{Rubric (This Audit's Scope)}
<Weighted table with a justification per row.>
\subsection{Overall: <scope>/10 Scope, <combined>/10 Combined}
<Arithmetic, then one paragraph: is the design wrong or are the seams wrong?>

\appendix
\section{Measurement Commands}
<Exact commands, including the debug build and the capture.>
\section{Profiler Slot Map}
<Slot pair, writer, readback field, whether it is alive.>

\end{document}
```

### Section contract

| Section | Must contain | Must not contain |
|---|---|---|
| Abstract | Measured load/frame, the dominant share, issue count, score | Unmeasured claims, promises |
| Scope and Method | Build flags, command, clean/variance status, device | “The engine is slow” without a number |
| The Gate | The exact hash/capture that must match | A vague “no regressions” |
| Measured Budgets | Every headline number with file:line or log line | A number that appears only in prose |
| Anatomy | The order of work and the independent units | A fix proposal before the mechanism |
| Remediation Results | Old status, measured before/after, residual | A deletion of the evidence that it was once a problem |
| Issue sections | Evidence, measured cost, mechanism, fix, effect, validation | A fix without a validation clause |
| Roadmap | Item, change, effect, dependency | A different order from the prose |
| Score | Weighted arithmetic and one design verdict | A score without the rubric |
| Appendices | Reproducible commands and the real slot map | Stale slot names |

### Evidence rules

1. **Measured vs inferred.** Mark inferences as inferences. This iteration
   does this for the card LOD and bake-tier deltas: the 41.30 ms card and
   66.37 ms branch costs are measured; the 20–40% saving is an estimate.
2. **Clean vs loaded.** Keep a clean run and a variance run. Report shares and
   counts as portable; report wall times as host-dependent. The tree logs
   taken before the final instrumentation measured 21.4–22.4 s load and
   13.1–14.3 s forest against the clean 22.77 / 14.42 s.
3. **File:line, not file.** A claim about a loop, lock, submit or memory
   property must point at the line that proves it.
4. **Counts before adjectives.** 683,522 nodes, 65.62 MB, 404,179 samples,
   161,664 cards, 10,104 clusters, 108 MiB of atlases. Put the count in the
   table, then use it in prose.
5. **Do not cite a retired audit by filename.** If a deleted report is needed
   for trend, call it “the retired setup audit” and quote only its number.
6. **Compile the PDF.** From `docs/reports/`, create
   `../../logs/reports/performance` and run
   `pdflatex -interaction=nonstopmode -halt-on-error
   -output-directory=../../logs/reports/performance performance.tex`; the PDF
   and aux files stay under `logs/` and are git-ignored. Run it twice for
   references. Check for overfull boxes and undefined references.

### Severity rubric

| Severity | Test |
|---|---|
| Critical | A measured wall-clock or interactive stall that changes what the user can do; or a correctness failure that silently drops content |
| High | A large recurring cost, a correctness margin below 2%, or a measurement that invalidates a decision |
| Medium | A per-revision or per-pane cost with a clear bounded fix, or a missing attribution that blocks the other fixes |
| Low | Hygiene: a misleading log value, a latent first-frame wait, a stale label |

## Plan to tackle all issues

### Execution principles

1. **Measure first, then move one variable.** N1 is a pure removal of
   duplicated work and N5 is measurement hygiene; land them before the large
   rebuilds so the next A/B has trustworthy numbers.
2. **One workstream per phase.** Do not combine the card reuse with the
   slice rebuild; both change the content-ready path and make a regression
   ambiguous.
3. **Every phase keeps the gate.** Population phases compare card count/order,
   per-layer seeds and the full table hash. Runtime phases compare the same
   table hash and a fixed-camera capture.
4. **Validation is not optional.** Every phase runs `make -j8 debug`,
   `make shaders`, GPU-assisted validation and synchronization validation.
5. **Update the audit after each phase.** Change the measured budget, the
   issue state, the roadmap delta and the score. Do not leave
   `performance.tex` describing a tree that no longer exists.

### Phase order

| Phase | Items | Why this order | Exit criterion |
|---|---|---|---|
| 0. Attribution | N5 | Cheap; makes N3/N2 numbers honest | Traversal independent of card draw; dead slots removed |
| 1. Card reuse | N1 | Largest removed duplicate per line changed; no content risk | Content-ready frame ≤ ~70 ms; card hash/capture match |
| 2. Bake tier | N4 | Largest remaining load item; needs a quality decision | Bake ≤ 6 s; load 18–20 s; far capture match |
| 3. Incremental revision | N2 | Largest interactive item; depends on the slice format | One-layer edit ≤ 200–500 ms; full-rebuild hash match |
| 4. Card LOD | N3 | Frame-rate headroom; last because it changes content counts | Cork frame 190–205 ms; first ring unchanged |

All phases landed. The report's recommended order (N1 → N4 → N2 → N3 → N5)
is the same work; the phases moved N5 first because it is a measurement fix
that makes N3's A/B trustworthy.

### Issue-by-issue plan

#### N1 — Reuse the worker-built cards

- **Goal:** no 161k-card rebuild on the render thread.
- **Touch:** `MyApp.cpp` (`refreshTreeFoliageAssets`),
  `utils/LayerFoliage.hpp` (settings/revision signature),
  `scenes/MainSceneLoader.hpp` (already builds the vectors).
- **Approach:** compare the asset revision and the current
  `Settings::foliage` hash. If current, reserve the total and append each
  layer's `instances` in layer order. Rebuild only on a settings change, on a
  worker. Skip the frame-fence drain on first attach; keep it for the
  replacement path.
- **Validation:** card count/order hash, per-layer seed, fixed-camera capture,
  table hash, syncval.
- **Done when:** the content-ready frame is ≤ ~70 ms and the card log shows a
  concatenate cost below 20 ms.
- **Landed:** card build **7.84 ms**, content-ready frame **100.14 ms**, 9
  layers reused / 0 rebuilt; `foliage::hashSettings()` in
  `LayerFoliage::settingsHash` closes the load-time race. The upload (36 ms)
  and frame floor make up the remaining 100 ms.

#### N2 — Make a revision incremental

- **Goal:** one-layer edit visible in ≤ 200–500 ms.
- **Touch:** `MyApp.cpp` (paint funnel and refresh), `scenes/LocalScene.cpp`
  (slice build and vegetation buckets),
  `vulkan/renderer/octree/OctreeRaymarchRenderer.cpp` (root swap).
- **Approach:** record the edited layer and dirty AABB at the paint funnel.
  Build only that layer's contiguous BFS slice into the ping-pong table and
  reuse the other slices. Swap the layer root and bump the version. Regenerate
  only the vegetation buckets intersecting the dirty AABB.
- **Validation:** full-rebuild hash equivalence, fixed-camera capture after the
  edit, syncval and GPU-assisted validation on the slice swap.
- **Done when:** the edit appears within 200–500 ms of the stroke and the full
  rebuild still produces the same hash.

**Landed.** The paint funnel records the edited layer and a padded world AABB
(`RaymarchDirtyRegion`); undo and live terrain expansion mark the whole layer,
and a layer-list change forces a full build. The worker copies the current
published table into the ping-pong target and calls
`LocalScene::buildRaymarchTableIncremental`, which rebuilds only the dirty
layer's contiguous BFS slice, splices it, patches every shifted absolute child
base (`meta.y`) and later `layerRoots[].nodeIndex`, and falls back to the full
walk on a cap, a layer-list/signature mismatch or a non-surface root. Table
bytes are unchanged: the full build hashes to `14460719875104966031`, and
`VULKAN_RAYMARCH_VERIFY=1` logs `VERIFY MATCH` for the node bytes and roots.

Vegetation keeps an immutable shared bucket set (`shared_ptr<const
vector<VegetationBucket>>`); a bucket carries its integer 512 m chunk
coordinate, and the worker re-places only the buckets intersecting the dirty
AABB plus the cubes of sample-seeding nodes in the edited layer. Unchanged
buckets are reused by pointer, so an edit no longer copies or re-places 404k
samples. A tree or water layer never seeds blades, so its edits reuse the whole
previous set. The scoped placement verification logs `VERIFY MATCH`.

Measured debug (`-O0`): a second Opaque stroke rebuilt a 377k-node slice in
**0.46–0.58 s**, scoped samples **0.09–0.12 s** (4–6 of 8–18 buckets), publish
**0.13 s**, and edit-to-visible **0.94–1.21 s** including the brush apply and
frame boundary. The first stroke on a layer still pays the **68.7 MiB** undo
snapshot on the render thread (about 2 s). The remaining floor is the terrain
layer's whole-slice rebuild; a region-limited BFS is the next step.

#### N3 — Card LOD for the forest view

- **Goal:** halve card overdraw outside the first ring without changing the
  close view.
- **Touch:** `models/tree/foliage/FoliageSystem.cpp`, `models/tree/foliage/FoliageSettings.hpp`,
  `MyApp.cpp`, `docs/specs/foliage.md`.
- **Approach:** per-cluster distance/screen-size tier emitting 16/8/4 cards;
  per-cluster bounding-sphere cull when the flat vector is built. Keep the
  nearest ring at 16 cards and the same seed so the close capture is
  identical. Keep the impostor hand-off unchanged.
- **Validation:** three fixed cameras, card count/order hash, no alpha pop,
  GPU-assisted.
- **Done when:** the cork frame is 190–205 ms and the first-ring capture is
  pixel-identical.
- **Landed:** deterministic rank 0..15 packed in
  `FoliageInstance::atlasCell`; the vertex shader keeps 16/8/4 cards by
  projected size. At the cork camera **74,150/161,664 cards (45.9%)** drop,
  card pass **41.30 → 35.57 ms**, frame **227.28 → 207.84 ms**. The 205 ms
  upper bound is a **2.8 ms near miss**; the near ring is intentionally
  unchanged.

#### N4 — Cut the impostor bake work

- **Goal:** bake phase ≤ 6 s without changing the near tree.
- **Touch:** `utils/TreeImpostor.cpp`, `utils/LayerImpostor.hpp`,
  `docs/specs/procedural_tree.md`.
- **Approach:** pitch-row quality tier: row 1 (22°, the common horizontal view)
  at full 256 px colour / 128 px shading; rows 0 and 2 at half resolution,
  replicated into the fixed atlas cell. Keep the atlas dimensions and the
  12-level mip chain. `VULKAN_BAKE_FULL_QUALITY=1` is the A/B control. A GPU
  bake is the longer-term option.
- **Validation:** full-tier atlas hash, far capture at the hand-off distance,
  card/tree count, GPU-assisted.
- **Done when:** the forest log shows bake ≤ 6 s and the far capture matches.
- **Landed:** bake **5.35 s**, load **18.73 s**; full-quality control 10.57 s
  bake / 24.54 s load. Row 1 is bit-identical; rows 0/2 are exact 2×2
  upscales (0 bad blocks, ±0.05% coverage). At 800 m the tier/full diff
  (mean 1.12 / 5.27%) is below the repeat noise (1.48 / 6.46%).

#### N5 — Honest pass timestamps

- **Goal:** traversal no longer absorbs the previous frame's queue tail.
- **Touch:** `app/GpuProfiler.cpp` (`markTop`/`markBottom`, readback, slot map).
- **Approach:** use `ALL_COMMANDS` or `COLOR_ATTACHMENT_OUTPUT` for the start
  and end stages; delete the dead depth/water slots and the stale stall-dump
  names.
- **Validation:** a card-on/card-off A/B must not move the traversal interval;
  the interval sum stays within 100–110% of the frame.
- **Done when:** the card toggle changes only the shading interval and
  `depth`/`water` are gone from the log.
- **Landed:** `vkCmdWriteTimestamp2` + `ALL_COMMANDS`; `imgui` 0.37 →
  0.00008 ms; cork `octreeT` 116.2–116.7 ms with cards and 116.1–116.2 ms
  without. GPU-assisted validation aborts in `vkCreateDevice` on this host;
  normal debug validation is clean.

### Dependency graph

```
N5 (independent)
N1 (independent)
N4 (independent)
N2 ──> N3 (card LOD uses the same fixed-camera A/B; no code dependency)
```

### Acceptance metrics

| Metric | Iteration 2 | Iteration 3 | Target | Source |
|---|---|---|---|---|
| `LocalScene::loadScene` | 22.77 s | **18.73 s** | ≤ 20 s | run log |
| Forest | 14.42 s | **10.60 s** | ≤ 11 s | run log |
| Impostor bake | 9.23 s | **5.35 s** | ≤ 6 s | `[forest]` |
| Stamp phase | 5.20 s | **5.26 s** | ≤ 5.2 s (floor) | `[forest]` |
| Content-ready frame | 365.50 ms | **100.14 ms** | ≤ 70 ms | `[frame]` |
| Card rebuild | 316.43 ms | **7.84 ms** | ≤ 20 ms | `[foliage]` |
| Edit-to-visible | 2.76 s | **0.94–1.21 s** | ≤ 0.5 s | `[raymarch]` |
| Cork frame | 227.28 ms | **207.84 ms** | 190–205 ms | `[gpu]` |
| Table nodes | 683,522 | **683,522** | unchanged | table hash |
| Table headroom | 13.1% | **13.1%** | ≥ 10% | table line |
| Node upload | 43.2 ms | **15.9 ms** | ≤ 50 ms | upload line |
| Steady GPU | 48.34 ms | **46.83 ms** | ≤ 48 ms | `[Bench]` |
| Traversal attribution | card toggle moves `octreeT` 5 ms | **0.1–0.5 ms** | 0 ms | A/B |
| Benchmark average | 48.344 ms / 257 frames | **46.827 ms / 257 frames** | ready frames only | `[Bench]` |

### Definition of done for each phase

- [ ] `make -j8 debug` passes, no new warnings.
- [ ] `make shaders` passes.
- [ ] GPU-assisted validation and synchronization validation are clean.
- [ ] Table hash, per-layer card count/order and fixed-camera capture match.
- [ ] The new timers/log lines are present and bounded.
- [ ] `performance.tex` measured budgets, issue status, roadmap and score are
      updated.
- [ ] Affected `README.md`/`API.md` files are updated in the same change.

## Updating `performance.tex` after a phase

1. Re-run the measurement command from the appendix and record the clean run.
2. Update the measured-budget table and the abstract's headline numbers.
3. Change the issue's severity/status; do not delete the evidence that it was
   once a problem. Add a short “landed in <commit>” line.
4. Update the roadmap's expected delta to the measured delta.
5. Recompute the rubric only if the scope weights changed; otherwise keep the
   formula and update the justification.
6. Rebuild the PDF twice and check for overfull boxes and undefined references.

## Open risks

- N1's worker-built vectors are reused only when the asset revision and
  `foliage::hashSettings()` match. A future builder field must be added to the
  hash or the stale vector will be published.
- N2's slice swap assumes absolute child indices and a stable layer list. Keep
  `VULKAN_RAYMARCH_VERIFY=1` in the gate; a format change must update the
  splice and the hash check together.
- The first brush stroke still pays the 68.7 MiB undo snapshot on the render
  thread; move it to a worker or precompute it at load if first-stroke latency
  matters.
- N2's terrain slice rebuild is 0.46–0.58 s; the 0.5 s end-to-end target needs
  a region-limited BFS.
- N3 is 2.8 ms over the 205 ms target; near-ring overdraw or a card depth
  prepass is the next lever and needs a visual gate.
- N4's half-resolution off-axis rows soften steep-pitch detail; a golden-image
  gate needs a tier-aware reference.
- The 5.35 s bake is debug CPU rasterisation on 16 threads; a release build
  moves it, but the share of load should remain the same.
- The benchmark average starts after content and the first raymarch revision;
  it includes the first ready frame intentionally.
