# Performance audit template and remediation plan

Companion to [`performance.tex`](performance.tex). That file is the current
audit; this file is the reusable template for the next iteration and the
execution plan for the 12 issues it found.

**Current audit:** octree population, raymarch-table revisions and render-loop
stalls. 20 pages, 12 issues (2 critical, 4 high, 4 medium, 2 low). The measured
baseline is a clean `-O0 -g -DDEBUG` run of the main scene: 55.35 s
`LocalScene::loadScene`, 45.66 s forest stamping, 777,530-node table,
3,561.86 ms first post-load frame.

## Current issue snapshot

| ID | Severity | Issue | Primary fix | Done when |
|---|---|---|---|---|
| C1 | Critical | Nine forest units are stamped serially; 45.66 s of the 55.35 s load | Fan the independent layers out over a fixed pool; keep instance order | Load ≤ 25 s; per-layer node hash and impostor atlas unchanged |
| C2 | Critical | Full table build + 74.64 MB upload + 404k grass samples on the render thread | Worker build + deferred publish; vegetation on the same worker | First-frame excess ≤ 200 ms; brush publish ≤ 200 ms + 1 frame |
| H1 | High | Table at 98.87% of the 786,432-node cap; overflow silently drops tail layers | Per-layer budget, uniform pruning, loud failure | A 100.1%-cap scene logs the overflow and still renders every layer |
| H2 | High | Node table is host-visible/coherent and copied in full per revision | Device-local node/root buffers, staging upload, host shadow | Node table is device-local; table hash and fixed-camera capture unchanged |
| H3 | High | `octree` GPU interval spans traversal + sky + shading; stall dump uses a stale slot map | Split traversal/shading, move sky out, rewrite `dumpStall` | Interval sum ≤ 110% of `[gpu]` total; stall dump names the real stuck pass |
| H4 | High | `vkDeviceWaitIdle` on action/reset/tab-switch/pane paths | Fence-scoped destroys/rebinds and an empty revision | No device idle on interactive paths; sync validation clean |
| M1 | Medium | No timers for build/upload/vegetation/first frame | Scoped timers with one line per event | Every phase in the budget table is measured, not estimated |
| M2 | Medium | Fresh 74.6 MB vector and 32k reserve per rebuild | Reserve from the previous size; ping-pong CPU tables | No growth copies; transient peak ≤ ~150 MB |
| M3 | Medium | Each tiled pane deep-copies the table per revision | Shared immutable CPU table; one GPU revision per version | One table copy per revision total, not one per pane |
| M4 | Medium | Marches are a serial chain; scene queues alias on the recorded device | Collapse async submits when queues alias; log the capability | Queue labels match hardware; no queue added |
| L1 | Low | Initial `UploadManager::flush()` can block the first ready frame | Remove or time-box the raymarch-path flush | First ready frame has no unbounded transfer wait |
| L2 | Low | Boot `[frame]` values are the 1 s acquire timeout | Label the timeout separately | Boot log distinguishes acquire timeout from render work |

## Execution status

The plan landed in `34e9b249` (`perf: execute the octree population and
render-stall plan`). The main scene was re-recorded with
`VULKAN_GENERATE_SCENE=main`, clear weather, afternoon, 8 ready frames, and
`VULKAN_HIDE_UI=1`.

| Measurement | Before | After | Notes |
|---|---:|---:|---|
| `LocalScene::loadScene` | 55.35 s | **16.16 s** | Nine forest units parallel |
| Forest stamping | 45.66 s | **7.75 s** | 9 workers; per-layer content preserved |
| First post-load frame | 3,561.86 ms | **218.74 ms** | Next frame 122.24 ms |
| Table build | render thread | **814 ms worker** | No render-thread BFS |
| Vegetation samples | render thread | **1,958 ms worker** | 404,179 samples |
| Publish (swap/upload/enqueue) | seconds | **49.42 ms** | Main-thread cost |
| Table nodes | 777,530 | **777,530** | Normal-scene hash unchanged |
| Node upload | 74.64 MB host memcpy | **16.77 ms staged upload** | Device-local node/root |
| `octree` interval | 189.8 ms mislabelled | **41.37 + 5.45 ms** | traversal + shading; 47.98 total |
| GPU pass sum | 95.8 ms | **47.98 ms** | `[gpu] total` now includes traversal |

H1 was exercised with `VULKAN_TREE_NODES=1000`: the first pass reached the
786,432 cap with 11,247 pruned children, then rebuilt with a per-layer budget
of 71,493 and published 421,835 nodes across all 11 layers. L2 produced
`[frame] acquire-timeout` lines instead of phantom 1 s render frames.

| Issue | Status |
|---|---|
| C1 | **Done** — nine independent stamps run concurrently; per-layer instance order preserved |
| C2 | **Done** — worker build + samples, deferred publish, one-frame edit latency; brush preview stays live |
| H1 | **Done** — global cap retries with a per-layer budget; loud error if capacity cannot hold every layer |
| H2 | **Done** — device-local node/root tables, staged upload, transfer→shader barrier |
| H3 | **Done** — traversal/shading split; real stall slot map; `gpuTotal` includes traversal |
| H4 | **Mostly done** — action/reset/tab-switch use frame/pending fences; scene-view teardown and texture-array rebuild keep the documented device-idle exception because ImGui descriptor-set removal needs the whole device quiescent |
| M1 | **Done** — build/sample/publish/upload timers in the run log |
| M2 | **Done** — two-table ping-pong; the next build target reserves the published size |
| M3 | **CPU sharing done** — one immutable table copy per revision shared by panes; each pane still owns its descriptor set/GPU revision |
| M4 | **Capability logging done** — the boot log names every aliased queue; collapsing the async submits is CPU-overhead work only and remains a frame-graph refactor |
| L1 | **Done** — the blocking initial `UploadManager::flush()` is removed |
| L2 | **Done** — `[frame] acquire-timeout` is logged separately |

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
\subsection{Issue Register}
<Table: ID, severity, measured cost, one-line fix.>
\subsection{Recommended Order}
<Order + why. Put measurement fixes before the items they make measurable.>

\section{The Gate}
<Population gate and runtime gate. State the hash/capture that must match.>

\section{Measured Budgets}
<booktabs table: measurement, value, evidence (file:line or log line).
Separate the clean run from the variance run and from retired baselines.>

\section{<Population Anatomy>}
<Where the time goes; the independent units; the data structure; cost model.>

\section{<Render-Stall Anatomy>}
<Frame order; fence wait and update() ordering; interactive paths; noise.>

\section{<Parallel Work While the Octree Changes>}
<Who reads the table; who could overlap; queue topology; why a revision
serialises the frame.>

\section{Critical Issues}
\subsection{C1: <title>}
\label{sec:c1}
\textbf{Severity: Critical.}
\textbf{Evidence.} <file:line, measured cost>
\textbf{Mechanism.} <why the cost exists>
\textbf{Fix.} <minimal change>
\textbf{Expected effect.} <range + assumptions>
\textbf{Validation.} <hash/capture/validation>
\begin{tcolorbox}[promptbox={Prompt --- C1: <short goal>}]
<copy-paste implementation brief: goal, steps, files, validation>
\end{tcolorbox}

\section{High-Severity Issues}
% H1..H4 follow the same six-field shape.

\section{Medium-Severity Issues}
% M1..M4.

\section{Low-Severity / Hygiene Issues}
% L1..L2.

\section{Deliberately Unchanged}
<What this audit does not touch and why.>

\section{Implementation Roadmap and Expected Deltas}
<Table: item, change, estimated effect.>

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
| Issue sections | Evidence, measured cost, mechanism, fix, effect, validation | A fix without a validation clause |
| Roadmap | Item, change, effect, dependency | A different order from the prose |
| Score | Weighted arithmetic and one design verdict | A score without the rubric |
| Appendices | Reproducible commands and the real slot map | Stale slot names |

### Evidence rules

1. **Measured vs inferred.** Mark inferences as inferences. The current audit
   does this for the 3.56 s first-frame split: the table, vegetation and
   atlas/pipeline work share the frame, and there is no timer that separates
   them.
2. **Clean vs loaded.** Keep a clean run and a variance run. Report shares and
   counts as portable; report wall times as host-dependent.
3. **File:line, not file.** A claim about a loop, lock, submit or memory
   property must point at the line that proves it.
4. **Counts before adjectives.** 777,530 nodes, 74.64 MB, 404,179 samples,
   12,149 derive groups. Put the count in the table, then use it in prose.
5. **Do not cite a retired audit by filename.** If a deleted report is needed
   for trend, call it “the retired setup audit” and quote only its number.
6. **Compile the PDF.** `pdflatex -interaction=nonstopmode -halt-on-error
   -output-directory=/tmp/opencode performance.tex`; the PDF/aux files are
   git-ignored. Check for overfull boxes and undefined references.

### Severity rubric

| Severity | Test |
|---|---|
| Critical | A measured wall-clock or interactive stall that changes what the user can do; or a correctness failure that silently drops content |
| High | A large recurring cost, a correctness margin below 2%, or a measurement that invalidates a decision |
| Medium | A per-revision or per-pane cost with a clear bounded fix, or a missing attribution that blocks the other fixes |
| Low | Hygiene: a misleading log value, a latent first-frame wait, a stale label |

## Plan to tackle all issues

### Execution principles

1. **Measure first, then move one variable.** M1 and H3 are cheap; land them
   before the large rebuilds so the next A/B has trustworthy numbers. C1 can
   start immediately because its metric is the load wall time.
2. **One workstream per phase.** Do not combine the forest parallelisation
   with the table worker; both change the content-ready path and make a
   regression ambiguous.
3. **Every phase keeps the gate.** Population phases compare per-layer node
   hashes, impostor atlas hashes and the full table hash. Runtime phases compare
   the same table hash and a fixed-camera capture. A scheduling change may
   move a revision by one frame at the edit point, never more.
4. **Validation is not optional.** Every phase runs `make -j8 debug`,
   `make shaders`, GPU-assisted validation and synchronization validation.
5. **Update the audit after each phase.** Change the measured budget, the
   issue state, the roadmap delta and the score. Do not leave `performance.tex`
   describing a tree that no longer exists.

### Phase order

| Phase | Items | Why this order | Exit criterion |
|---|---|---|---|
| 0. Baseline and attribution | M1, H3, L2 | Makes the rest measurable; three small diffs | Build/upload/vegetation/first-frame timers exist; interval sum matches wall time; boot timeout labelled |
| 1. Population | C1 | Largest single wall-clock item; independent of the render table | Forest 45.7 s → 9–11 s; load 55.3 s → 19–25 s; hashes match |
| 2. Table publish | C2 | Largest interactive item; needs phase 0's timers | First-frame excess ≤ 200 ms; brush publish ≤ 200 ms + 1 frame |
| 3. Capacity and idles | H1, H4 | Cheap correctness/UX wins after the big paths move | Overflow is loud and uniform; no device idle on interactive paths |
| 4. Memory path | H2, M2 | Now the table build is off-thread; fix how the bytes reach the GPU | Device-local node table; no growth copies; transient peak ≤ ~150 MB |
| 5. Sharing and queues | M3, M4 | Depends on the immutable revision from phase 4 | One table copy per revision; queue labels match hardware |
| 6. Latent waits | L1 | Low risk, do last | First ready frame has no unbounded flush |

The report's recommended order (C1 → C2 → H4 → H1 → M1 → H2 → M2 → H3 → M3
→ M4 → L1 → L2) is the same work; the phases only group the measurement fixes
so they can be landed early. If the team prefers the report order literally,
keep the same exit criteria and validation.

### Issue-by-issue plan

#### C1 — Parallel forest, same layer content

- **Goal:** stamp the nine `(family, generation)` units concurrently without
  changing a single node or instance.
- **Touch:** `utils/MainSceneLoader.hpp` (extract the generation-loop body;
  dispatch nine units; join at the end of the forest block). Only touch
  `utils/TreeImpostor.cpp` if `bake` shares mutable state.
- **Approach:** each worker owns its layer, `TreeHandler`, impostor slot and
  timer. Keep the twelve instances sequential and in the same order. Do not
  parallelise within a layer. Join before `layerImpostors()` is consumed; the
  terrain/water section is independent of the forest.
- **Validation:** per-layer canonical node-array hash; impostor atlas hash
  with the fixed seed; full table hash; 108 instances and 9 layers unchanged.
- **Done when:** load ≤ 25 s on an idle host, forest ≤ 11 s, all hashes match,
  GPU-assisted validation clean.

#### C2 — Worker table build and deferred publish

- **Goal:** remove the BFS, the 74.64 MB copy and the 404k-sample vegetation
  placement from the render thread.
- **Touch:** `MyApp.cpp` (`refreshRaymarchTable`, the brush refresh path, the
  update order), `utils/LocalScene.cpp` (no format change),
  `vulkan/renderer/octree/OctreeRaymarchRenderer.cpp` (publish only).
- **Approach:** add a second CPU table and a worker-owned rebuild job guarded
  by an atomic in-flight bit. Build and place vegetation into the worker's
  table/instance set. At the top of `update()`, swap the table, bump the
  version and let the existing `upload(currentFrame)` publish. Keep the
  current-frame brush path behind a debug flag for A/B. Record sky/brush/SDF
  before the refresh so non-readers can overlap.
- **Validation:** table hash identical; fixed-camera capture identical with a
  one-frame allowance; synchronization validation and GPU-assisted validation
  on the deferred publish.
- **Done when:** first-frame excess ≤ 200 ms; brush stall ≤ 200 ms + 1 frame;
  no table work on the render thread.

#### H1 — Capacity accounting

- **Goal:** never lose whole layers silently at the 786,432-node cap.
- **Touch:** `utils/LocalScene.cpp` (layer loop and child pruning),
  `vulkan/renderer/octree/OctreeRaymarchRenderer.hpp` (cap comment),
  `MyApp.cpp`/UI for the error surface.
- **Approach:** reserve a per-layer slice, prune uniformly inside each layer,
  and log an error naming any skipped layer. Keep the cap; compute it from the
  device range and root count. Longer term, remove the single-range limit.
- **Validation:** a synthetic scene at 100.1% of the cap logs the overflow and
  still renders every layer; the normal scene's table hash is unchanged.
- **Done when:** no silent layer loss; the 100.1% test is in the suite.

#### H2 — Device-local node table and staging upload

- **Goal:** stop the hottest random-access structure from living in mapped
  host memory on discrete GPUs.
- **Touch:** `vulkan/renderer/octree/OctreeRaymarchRenderer.cpp` (buffer
  creation, upload, barriers), `MyApp.cpp` (publish ordering), streaming
  helpers.
- **Approach:** keep a host shadow; allocate node/root as
  `DEVICE_LOCAL | TRANSFER_DST`; stage through `UploadManager`; replace the
  HOST barrier with transfer→compute/fragment barriers plus the existing
  timeline wait. Keep the payload path unchanged. Log the selected memory type
  and heap once at init.
- **Validation:** table hash identical; fixed-camera capture identical;
  GPU-assisted validation for the new barriers; log confirms device-local
  placement.
- **Done when:** no host-visible node table on a discrete device; the log
  proves the placement.

#### H3 — Honest GPU intervals and stall map

- **Goal:** make the `octree` number mean the march, and make a stall name the
  pass that is stuck.
- **Touch:** `MyApp.cpp` (interval marks), `app/GpuProfiler.cpp` (readback and
  `dumpStall`), `app/GpuProfiler.hpp` (docs).
- **Approach:** traversal in slots 0/1, shading in 2/3, sky outside the span.
  Use `ALL_COMMANDS`/`COLOR_ATTACHMENT_OUTPUT` where appropriate. Rewrite
  `dumpStall` against the real slot map and print 0/1 first. Under DEBUG,
  assert the interval sum stays within 100–110% of the wall frame.
- **Validation:** a known single-pass scene reports ≤ its wall time; the
  interval sum matches the `[gpu]` total; the stall dump's labels match the
  writer.
- **Done when:** no interval can exceed the frame; the stale `rt`/water names
  are gone.

#### H4 — Remove interactive device idles

- **Goal:** no full-device drain on action, reset, tab switch, scene-view
  destroy or pane resize.
- **Touch:** `MyApp.cpp` (`action`, `resetSceneState`, `prepareTabSwitch`,
  `destroySceneView`, pane resize; texture rebuild stays the documented
  exception).
- **Approach:** use the frame-slot fence wait and
  `deferDestroyUntilFence()`; bind an empty revision instead of clearing all
  slots under idle. Keep `vkDeviceWaitIdle` for swapchain and device teardown.
- **Validation:** synchronization validation on each converted path; a manual
  rebuild must not produce a frame with zero submitted work.
- **Done when:** none of the interactive paths contains a device idle.

#### M1 — Per-phase timers

- **Goal:** replace the estimates in the first-frame split with measurements.
- **Touch:** `MyApp.cpp` (scoped timers), `utils/LocalScene.cpp`
  (`buildRaymarchTable`), `OctreeRaymarchRenderer::upload`,
  `generateVegetationFromRaymarchTable`.
- **Approach:** one line per event, no per-frame spam: per-layer BFS nodes and
  microseconds, allocation vs memcpy vs descriptor bind, vegetation clear vs
  placement vs buckets, first-frame init by renderer, and `[stall]` when
  `update()` exceeds 50 ms.
- **Validation:** the new lines appear once per rebuild and contain the
  numbers the audit table needs.
- **Done when:** every estimated row in `performance.tex` is measured.

#### M2 — Reuse table capacity

- **Goal:** remove the 95 MB of doubling copies and the 300 MB transient peak
  per rebuild.
- **Touch:** `utils/LocalScene.cpp` (reserve), `MyApp.cpp` (table ownership).
- **Approach:** reserve once from the previous table size × 1.1 or the cap;
  keep two CPU tables and swap, retaining capacity.
- **Validation:** table hash unchanged; `malloc`/copy counters show no growth
  copies; transient peak target ≤ ~150 MB.
- **Done when:** a rebuild reuses capacity and the peak is bounded.

#### M3 — Share the table across panes

- **Goal:** one CPU table and one GPU revision per version, not one per pane.
- **Touch:** `MyApp.cpp` (`updateSceneViewRenderers`),
  `vulkan/renderer/sceneview/SceneViewRenderer.*`.
- **Approach:** share an immutable CPU table through a reference-counted
  handle; give each pane its own descriptor set, not its own buffer. Copy only
  for visible panes if sharing is not yet possible; reuse vector capacity.
- **Validation:** P panes show the same table hash and the same capture;
  memory accounting shows one node buffer per revision.
- **Done when:** four panes no longer multiply the table footprint.

#### M4 — Queue capability and submit collapsing

- **Goal:** make the labels honest and remove avoidable CPU submits on aliased
  devices.
- **Touch:** `vulkan/renderer/SceneQueues.*` (log once),
  `MyApp.cpp`/`SceneRenderer` (merge async submissions when queues alias).
- **Approach:** do not add queues. Collapse tasks that share a queue into one
  command buffer where the dependency graph allows it; log the queue map once
  at startup.
- **Validation:** frame capture unchanged; submit/semaphore counts drop on an
  aliased device; no validation errors.
- **Done when:** the queue map matches the hardware and the submit count is
  lower.

#### L1 — Initial upload flush

- **Goal:** no unbounded transfer wait on the first ready frame.
- **Touch:** `MyApp.cpp` (initial `UploadManager::flush`), `UploadManager`.
- **Approach:** skip the flush on the raymarch path; otherwise time-box it
  (only when queues are non-empty, at most 2 ms) and let the rest stream.
- **Validation:** first ready frame log shows no flush wait; first frame still
  shows sky/terrain.
- **Done when:** the latent block is gone or bounded.

#### L2 — Acquire-timeout label

- **Goal:** stop 1 s boot `[frame]` values from looking like render stalls.
- **Touch:** `vulkan/core/VulkanApp.cpp` (`[frame]` probe, `VK_TIMEOUT`
  branch).
- **Approach:** log the timeout separately or exclude it from the probe.
- **Validation:** the boot log no longer has unexplained 1 s values.
- **Done when:** boot timings are unambiguous.

### Dependency graph

```
M1 ─┬─> C2 ─┬─> H2 ─> M3
    │        └─> M2
H3 ─┘
C1 ─────────────────────> H1 ─> H4 ─> L1
L2 (independent)
M4 depends on the queue map only; can land with M3.
```

### Acceptance metrics

| Metric | Baseline | Target | Source |
|---|---|---|---|
| `LocalScene::loadScene` | 55.35 s | ≤ 25 s | run log |
| Forest stamping | 45.66 s | 9–11 s | run log |
| First post-load frame | 3,561.86 ms | ≤ 200 ms over steady | `[frame]` |
| Brush publish | seconds (estimated) | ≤ 200 ms + 1 frame | new timers |
| Table nodes | 777,530 | unchanged | table hash |
| Node-table copy per revision | 74.64 MB host copy | staged device-local transfer | upload timer / memory log |
| Table growth copies | ~95 MB | 0 | allocator/copy counters |
| Pane table copies | P × 74.64 MB | 1 per revision | memory accounting |
| `octree` interval | 189.8 ms vs 95.8 ms other passes | march-only, ≤ frame | GPU profiler |
| Interactive device idles | present | 0 | syncval / code search |
| Boot phantom 1 s frames | present | labelled | run log |

### Definition of done for each phase

- [ ] `make -j8 debug` passes, no new warnings.
- [ ] `make shaders` passes.
- [ ] GPU-assisted validation and synchronization validation are clean.
- [ ] Per-layer node hash, impostor atlas hash and full table hash match.
- [ ] Fixed-camera capture is pixel-identical (one-frame allowance only for
      deferred publish at the edit point).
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
6. Rebuild the PDF and check for overfull boxes and undefined references.

## Open risks

- Parallel forest stamping is memory-bandwidth-bound; the 9–11 s estimate
  assumes the allocator does not serialise. Measure the achieved parallelism
  before promising a load number.
- The one-frame deferred publish is a visible change for brush edits. Keep the
  old path behind a debug flag until the capture gate is green.
- The device-local table change can expose a latent barrier bug. Land it with
  GPU-assisted validation on the smallest scene that still exercises a
  revision.
- The 98.87% cap is the largest correctness risk; land H1 before adding any
  scene content or widening the map.
