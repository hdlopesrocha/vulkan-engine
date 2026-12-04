# Performance audit iteration 2: template and remediation plan

Companion to [`performance.tex`](performance.tex). That file is the current
audit; this file is the reusable template for the next iteration and the
execution plan for the five issues it found.

**Current audit:** post-remediation load and the foliage cost. 17 pages, five
new issues (1 critical, 3 high, 1 low) plus one benchmark-attribution fix
already landed. The measured baseline is a clean `-O0 -g -DDEBUG` run of the
Main scene after the iteration-1 remediation (`34e9b249`) and the leaf-card
foliage (`76be6d77`, `d85b3c53`): 22.77 s `LocalScene::loadScene`, 14.42 s
forest (9.23 s impostor bake + 5.20 s stamp), 683,522-node table, 161,664 leaf
cards, 365.50 ms content-ready frame, 48.34 ms steady GPU frame.

## Iteration 2 issue snapshot

| ID | Severity | Issue | Primary fix | Done when |
|---|---|---|---|---|
| N1 | High | Content-ready frame rebuilds 161,664 cards on the render thread (316.43 ms) although the forest workers built the same vectors | Concatenate `LayerFoliage::instances`; rebuild only on settings change, on a worker | First frame ≤ ~70 ms; card count/order and capture unchanged |
| N2 | Critical | A table revision is visible after 2.76 s (706.8 ms build + 2,052.7 ms samples), not one frame | Layer-slice table rebuild + bucket-scoped vegetation | One-layer edit visible in ≤ 200–500 ms; full-rebuild hash identical |
| N3 | High | Forest-view frame 227.28 ms vs 119.61 ms terrain-only; cards add 41.30 ms and branches 66.37 ms | Per-cluster card LOD and cluster culling | Cork frame 190–205 ms; first ring and impostor hand-off unchanged |
| N4 | High | 36-view impostor bake is 9.23 s of the 14.42 s forest | Bake quality tier (views/mips) or GPU bake | Bake ≤ 6 s; load 18–20 s; far capture unchanged |
| N5 | Low | `octreeT` still absorbs the previous queue tail (`TOP_OF_PIPE`); depth/water slots dead | `ALL_COMMANDS`/`COLOR_ATTACHMENT_OUTPUT`; remove dead slots | Traversal attribution independent of the card draw; no zero-only intervals |

The benchmark-attribution fix is not an open issue: `VULKAN_BENCH_REPORT` used
to average the loading frames (867 frames, 2.905 ms GPU) and now waits for
`!sceneContentLoading()` plus the first raymarch revision (257 frames,
48.344 ms). It is recorded in `performance.tex` §Remediation.

## Iteration 1 execution status

The plan landed in `34e9b249` (`perf: execute the octree population and
render-stall plan`), followed by the foliage commits. The Main scene was
re-recorded with `VULKAN_GENERATE_SCENE=main`, the default camera, 256 ready
frames and `VULKAN_HIDE_UI=1`; the fixed-camera A/B/C used the cork camera with
`VULKAN_NO_VEG=1`.

| Measurement | Iteration 1 | Iteration 2 | Notes |
|---|---:|---:|---|
| `LocalScene::loadScene` | 55.35 s | **22.77 s** | 2.43×; forest parallel |
| Forest stamping | 45.66 s | **14.42 s** | bake 9.23 + stamp 5.20 |
| Stamp phase | 44.64 s serial sum | **5.20 s** | equals slowest unit; 6.7× / 74.5% |
| Impostor bake phase | not measured | **9.23 s** | new 36-view content |
| First table-publish frame | 3,561.86 ms | **232.69 ms** | table work off-thread |
| True content-ready frame | 3,561.86 ms | **365.50 ms** | card rebuild 316.43 ms |
| Table build | render thread | **706.8 ms worker** | no render-thread BFS |
| Vegetation samples | render thread | **2,052.7 ms worker** | 404,179 samples |
| Publish (swap/upload/enqueue) | seconds | **74.1 ms** | main-thread cost |
| Table nodes | 777,530 | **683,522** | SDF foliage removed |
| Table headroom | 8,902 (1.13%) | **102,910 (13.1%)** | per-layer budget retained |
| Node upload | 74.64 MB host memcpy | **65.62 MB device-local, 43.2 ms** | staged |
| CPU samples / derive | — | **10,681 derive groups** | 683,522 / 64 |
| `octree` interval | 189.8 ms mislabelled | **41.77 + 5.74 ms** | split; sum 99.8% of frame |
| Steady GPU | 95.8 ms pass sum | **48.34 ms total** | default camera |
| Leaf cards | none | **161,664** | 12.93 MB, one draw |
| Impostor atlases | 9 × 12 MiB | **9 × 12 MiB** | 108 MiB, unchanged size |
| Benchmark average | 2.905 ms (867 frames) | **48.344 ms (257 frames)** | attribution fixed |

| Issue | Status |
|---|---|
| C1 | **Closed** — stamp phase at its 5.20 s critical-path floor; bake is new content |
| C2 | **Partial** — table build/samples off-thread and publish 74.1 ms; incremental layer-slice table + scoped vegetation landed (N2), terrain slice rebuild is the remaining edit-latency floor |
| H1 | **Closed** — 683,522 / 786,432 (86.9%), 102,910 nodes headroom; per-layer retry retained |
| H2 | **Closed** — device-local node/root, staged upload, 43.2 ms for 65.62 MB |
| H3 | **Partial** — split and labels correct; `TOP_OF_PIPE`/`BOTTOM_OF_PIPE` and dead slots remain (N5) |
| H4 | **Mostly closed** — remaining idles are the documented texture/vegetation rebuild and pane teardown exceptions |
| M1 | **Closed** — forest bake/stamp, card build/drain/upload, table build/sample/publish timers |
| M2 | **Closed** — two-table ping-pong retains capacity |
| M3 | **Partial** — one shared CPU table per revision; each pane still owns its GPU revision |
| M4 | **Closed** — queue map logged once; no queues added |
| L1 | **Closed** — initial `UploadManager::flush()` removed |
| L2 | **Closed** — `[frame] acquire-timeout` logged separately |

## Template for `performance.tex`

### File skeleton

Copy this block into the next `performance.tex` and replace the angle-bracket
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
6. **Compile the PDF.** `pdflatex -interaction=nonstopmode -halt-on-error
   -output-directory=/tmp/opencode performance.tex`; the PDF/aux files are
   git-ignored. Run it twice for references. Check for overfull boxes and
   undefined references.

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

The report's recommended order (N1 → N4 → N2 → N3 → N5) is the same work; the
phases move N5 first because it is a measurement fix that makes N3's A/B
trustworthy.

### Issue-by-issue plan

#### N1 — Reuse the worker-built cards

- **Goal:** no 161k-card rebuild on the render thread.
- **Touch:** `MyApp.cpp` (`refreshTreeFoliageAssets`),
  `utils/LayerFoliage.hpp` (settings/revision signature),
  `utils/MainSceneLoader.hpp` (already builds the vectors).
- **Approach:** compare the asset revision and the current
  `Settings::foliage` hash. If current, reserve the total and append each
  layer's `instances` in layer order. Rebuild only on a settings change, on a
  worker. Skip the frame-fence drain on first attach; keep it for the
  replacement path.
- **Validation:** card count/order hash, per-layer seed, fixed-camera capture,
  table hash, syncval.
- **Done when:** the content-ready frame is ≤ ~70 ms and the card log shows a
  concatenate cost below 20 ms.

#### N2 — Make a revision incremental

- **Goal:** one-layer edit visible in ≤ 200–500 ms.
- **Touch:** `MyApp.cpp` (paint funnel and refresh), `utils/LocalScene.cpp`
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

**Iteration 3 status (implemented).** The paint funnel now records the edited
layer and a padded world AABB (`RaymarchDirtyRegion`) in
`applyBrushEventToLayer`; undo and live terrain expansion mark the whole layer,
and a layer-list change forces a full build. The worker copies the current
published table into the ping-pong target and calls
`LocalScene::buildRaymarchTableIncremental`, which rebuilds only the dirty
layer's contiguous BFS slice, splices it, patches every shifted absolute child
base (`meta.y`) and later `layerRoots[].nodeIndex`, and falls back to the full
walk on a cap, a layer-list/signature mismatch or a non-surface root. Table
bytes are unchanged: the full build still hashes to `14460719875104966031`, and
`VULKAN_RAYMARCH_VERIFY=1` rebuilds the full table after every incremental
revision and logs `VERIFY MATCH` only when the node bytes and layer roots are
identical.

Vegetation keeps an immutable shared bucket set (`shared_ptr<const
vector<VegetationBucket>>`); a bucket carries its integer 512 m chunk
coordinate, and the worker re-places only the buckets intersecting the dirty
AABB plus the cubes of sample-seeding nodes in the edited layer. Unchanged
buckets are reused by pointer, so an edit no longer copies or re-places 404k
samples. A tree or water layer never seeds blades, so its edits reuse the whole
previous set (`samples 0.05 ms` measured). The publish path still calls
`clearAllInstances` + `generateForSamples` for every bucket; measured publish
remains the same order as the audit (60–160 ms in debug, with noisy outliers
under GPU contention).

Measured debug (`-O0`) wall times on the shared host, one Opaque stroke
(378k-node slice): build 474–898 ms (slice build 420–687 ms, splice 17–75 ms),
scoped samples 48–127 ms replacing 4 of 8 buckets, publish 60–160 ms
(occasional multi-second driver-contention outlier). A tree-layer stroke
rebuilds a 15k-node slice in ~22 ms + 5 ms splice and reuses the sample set.
The sampling half of N2 is now ~20–40× cheaper; the remaining floor is the
terrain layer's whole-slice rebuild, so the 200–500 ms end-to-end target still
depends on that slice (roughly 0.4–0.7 s debug here) and should be re-measured
in a release run on an idle host.

#### N3 — Card LOD for the forest view

- **Goal:** halve card overdraw outside the first ring without changing the
  close view.
- **Touch:** `foliage/FoliageSystem.cpp`, `foliage/FoliageSettings.hpp`,
  `MyApp.cpp`, `docs/foliage.md`.
- **Approach:** per-cluster distance/screen-size tier emitting 16/8/4 cards;
  per-cluster bounding-sphere cull when the flat vector is built. Keep the
  nearest ring at 16 cards and the same seed so the close capture is
  identical. Keep the impostor hand-off unchanged.
- **Validation:** three fixed cameras, card count/order hash, no alpha pop,
  GPU-assisted.
- **Done when:** the cork frame is 190–205 ms and the first-ring capture is
  pixel-identical.

#### N4 — Cut the impostor bake work

- **Goal:** bake phase ≤ 6 s without changing the near tree.
- **Touch:** `utils/TreeImpostor.cpp`, `utils/LayerImpostor.hpp`,
  `docs/procedural_tree.md`.
- **Approach:** quality tier: full 36 views for the two nearest yaw columns,
  half resolution for the rest, shorter mip chain at the coarse tier. Keep the
  atlas dimensions and a valid mip chain. A GPU bake is the longer-term
  option, not the first step.
- **Validation:** full-tier atlas hash, far capture at the hand-off distance,
  card/tree count, GPU-assisted.
- **Done when:** the forest log shows bake ≤ 6 s and the far capture matches.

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

### Dependency graph

```
N5 (independent)
N1 (independent)
N4 (independent)
N2 ──> N3 (card LOD uses the same fixed-camera A/B; no code dependency)
```

### Acceptance metrics

| Metric | Iteration 2 | Target | Source |
|---|---|---|---|
| `LocalScene::loadScene` | 22.77 s | ≤ 20 s | run log |
| Forest | 14.42 s | ≤ 11 s | run log |
| Impostor bake | 9.23 s | ≤ 6 s | `[forest]` |
| Stamp phase | 5.20 s | ≤ 5.2 s (floor) | `[forest]` |
| Content-ready frame | 365.50 ms | ≤ 70 ms | `[frame]` |
| Card rebuild | 316.43 ms | ≤ 20 ms | `[foliage]` |
| Edit-to-visible | 2.76 s | ≤ 0.5 s | `[raymarch]` |
| Cork frame | 227.28 ms | 190–205 ms | `[gpu]` |
| Table nodes | 683,522 | unchanged | table hash |
| Table headroom | 13.1% | ≥ 10% | table line |
| Node upload | 43.2 ms | ≤ 50 ms | upload line |
| Steady GPU | 48.34 ms | ≤ 48 ms | `[Bench]` |
| Traversal attribution | card toggle moves `octreeT` 5 ms | 0 ms | A/B |
| Benchmark average | 48.344 ms / 257 frames | ready frames only | `[Bench]` |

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

- N1's worker-built vectors must be byte-identical to the render-thread rebuild;
  the settings hash is the only guard. A stale hash would show the previous
  season's cards.
- N2's slice swap assumes the table's child links are absolute indices. They
  are today; a format change breaks the incremental path silently, so keep the
  full-rebuild hash gate.
- N3 changes the card count; the forest test's deterministic repeat and the
  fixed-camera captures are the visual gate, not a count assertion.
- N4's quality tier changes the impostor atlas; the hand-off distance capture
  is the only place a coarse side view can pop.
- The 9.23 s bake is debug CPU rasterisation on 16 threads; a release build
  moves it, but the share of load should remain the same.
- The benchmark average now includes the first content-ready frame. That is
  intentional: it is a real frame. If a future run needs a pure steady-state
  number, add a warm-up window instead of counting load frames.
