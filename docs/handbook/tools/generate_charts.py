#!/usr/bin/env python3
"""Regenerate the quantitative charts used by the Vulkan Engine handbook.

All measured values below are taken from committed engine measurements and
reports in this repository.  The script is deterministic and writes only into
docs/handbook/figures/charts/.  Run from anywhere:

    python3 docs/handbook/tools/generate_charts.py
"""
from __future__ import annotations

import os
import subprocess
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / "docs" / "handbook" / "figures" / "charts"
OUT.mkdir(parents=True, exist_ok=True)

NAVY = "#18202e"
BLUE = "#165ca8"
ORANGE = "#c4561e"
GREEN = "#1c784a"
RED = "#b03030"
CYAN = "#17879c"
GREY = "#667080"

plt.rcParams.update({
    "font.family": "DejaVu Sans",
    "font.size": 9,
    "axes.titlesize": 10,
    "axes.titleweight": "bold",
    "axes.edgecolor": "#4a5568",
    "axes.labelcolor": NAVY,
    "text.color": NAVY,
    "xtick.color": "#3a4454",
    "ytick.color": "#3a4454",
    "axes.grid": True,
    "grid.color": "#dfe5ee",
    "grid.linewidth": 0.6,
    "figure.facecolor": "white",
    "savefig.facecolor": "white",
    "savefig.bbox": "tight",
})


def save(fig, name: str) -> None:
    fig.savefig(OUT / name, dpi=180)
    plt.close(fig)


def chart_pipeline_startup() -> None:
    """Archived pipeline-management benchmark table (AMD 680M debug build)."""
    labels = ["Cold\n(empty cache)", "Cold\n(registry off)", "Warm\n(cache)", "Warm\n(2 workers)", "Warm\n(registry off)"]
    scene_ready_s = [349.77, 350.65, 21.63, 17.74, 21.26]
    compile_ms = [352842.0, 353731.0, 11.92, 10.24, 23.97]
    x = np.arange(len(labels))
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(10.2, 3.6))
    colors = [RED, RED, GREEN, GREEN, GREEN]
    ax1.bar(x, scene_ready_s, color=colors, width=0.65)
    ax1.set_xticks(x, labels, fontsize=7.3)
    ax1.set_ylabel("Time to scene-ready (s)")
    ax1.set_title("End-to-end startup")
    ax1.set_yscale("log")
    for xi, v in zip(x, scene_ready_s):
        ax1.text(xi, v * 1.08, f"{v:.1f}", ha="center", fontsize=7)
    ax1.set_ylim(8, 900)
    ax2.bar(x, compile_ms, color=colors, width=0.65)
    ax2.set_xticks(x, labels, fontsize=7.3)
    ax2.set_ylabel("Driver compile-call total (ms)")
    ax2.set_title("Pipeline compilation (log scale)")
    ax2.set_yscale("log")
    for xi, v in zip(x, compile_ms):
        txt = f"{v:.1f} ms" if v < 1000 else f"{v/1000:.0f} s"
        ax2.text(xi, v * 1.35, txt, ha="center", fontsize=7)
    ax2.set_ylim(1, 1.5e6)
    fig.suptitle("Unified pipeline management: persistent cache and registry impact", y=1.03, fontweight="bold")
    save(fig, "pipeline-startup.png")


def chart_forest_scaling() -> None:
    """Archived forest-density scaling tables (Madeira measurement runs)."""
    trees = np.array([0, 7200, 15000])
    cpu_gib = np.array([2.36, 7.25, 12.10])
    gpu_mb = np.array([6008, 7086, 7977])
    cards_m = np.array([0, 10.7776, 22.453296])
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(9.6, 3.6))
    ax1.plot(trees, cpu_gib, "-o", color=ORANGE, lw=2, label="CPU RSS (GiB)")
    ax1.plot(trees, gpu_mb / 1024.0, "-s", color=BLUE, lw=2, label="GPU VRAM (GiB)")
    ax1.set_xlabel("Generated tree instances")
    ax1.set_ylabel("Memory (GiB)")
    ax1.set_title("Forest memory scaling")
    ax1.legend(frameon=False, fontsize=8)
    ax1.set_xticks(trees)
    for x, a, b in zip(trees, cpu_gib, gpu_mb / 1024.0):
        ax1.annotate(f"{a:.2f}", (x, a), textcoords="offset points", xytext=(0, 6), ha="center", fontsize=7)
        ax1.annotate(f"{b:.2f}", (x, b), textcoords="offset points", xytext=(0, -12), ha="center", fontsize=7)
    ax2.bar([str(t) for t in trees], cards_m, color=[GREY, CYAN, GREEN], width=0.6)
    ax2.set_xlabel("Generated tree instances")
    ax2.set_ylabel("Leaf-card instances (millions)")
    ax2.set_title("Instanced foliage stream")
    for i, v in enumerate(cards_m):
        ax2.text(i, v + 0.4, f"{v:.2f}M", ha="center", fontsize=8)
    ax2.set_ylim(0, 26)
    fig.suptitle("Procedural forest density: measured memory and card scaling (Madeira)", y=1.03, fontweight="bold")
    save(fig, "forest-scaling.png")


def chart_svso_work() -> None:
    """docs/specs/virtual_sdf_octree.md measured Sand_007 debug-view capture (320x180, 3 frames)."""
    modes = ["Baseline\n(SVSO off)", "SVSO on\n(shared, depth 6)"]
    exact = np.array([1348140, 162665])
    virt = np.array([0, 9956012])
    total = exact + virt
    gpu = np.array([104.595, 105.434])
    x = np.arange(2)
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(9.6, 3.6))
    ax1.bar(x, exact, color=BLUE, width=0.55, label="exact field evals")
    ax1.bar(x, virt, bottom=exact, color=ORANGE, width=0.55, label="virtual sample evals")
    ax1.set_xticks(x, modes)
    ax1.set_ylabel("SDF field evaluations (log scale)")
    ax1.set_yscale("log")
    ax1.set_title("Work accounting")
    ax1.set_ylim(1e5, 3e7)
    for xi, a, b in zip(x, exact, virt):
        ax1.text(xi, a + b + 1.5e6, f"total {a+b:,}", ha="center", fontsize=7.5)
    ax1.legend(frameon=False, fontsize=7.2, loc="upper left")
    ax2.bar(x, gpu, color=[GREY, CYAN], width=0.55)
    ax2.set_xticks(x, modes)
    ax2.set_ylabel("Mean GPU traversal (ms)")
    ax2.set_title("GPU traversal time")
    ax2.set_ylim(0, 140)
    for xi, v in zip(x, gpu):
        ax2.text(xi, v + 3, f"{v:.1f} ms", ha="center", fontsize=8)
    fig.suptitle("Experimental Shared Virtual SDF Octree: pruning does not yet pay for virtual samples", y=1.03, fontweight="bold")
    save(fig, "svso-work.png")


def chart_source_inventory() -> None:
    """Count non-empty source lines per architecture layer in this checkout."""
    groups = {
        "core": ROOT / "src" / "core",
        "geometry": ROOT / "src" / "geometry",
        "world": ROOT / "src" / "world",
        "commands": ROOT / "src" / "commands",
        "events": ROOT / "src" / "events",
        "render": ROOT / "src" / "render",
        "ui": ROOT / "src" / "ui",
        "app": ROOT / "src" / "app",
        "server": ROOT / "src" / "server",
        "shaders": ROOT / "shaders",
        "tests": ROOT / "tests",
        "scripts": ROOT / "scripts",
    }
    exts = {".cpp", ".hpp", ".h", ".c", ".vert", ".frag", ".comp", ".geom", ".tesc", ".tese", ".glsl", ".py", ".sh"}
    counts: dict[str, int] = {}
    for name, base in groups.items():
        if not base.is_dir():
            continue
        total = 0
        for p in base.rglob("*"):
            if not p.is_file() or p.suffix not in exts:
                continue
            try:
                with p.open("r", encoding="utf-8", errors="ignore") as f:
                    total += sum(1 for line in f if line.strip())
            except OSError:
                continue
        if total > 0:
            counts[name] = total
    items = sorted(counts.items(), key=lambda kv: kv[1], reverse=True)
    labels = [k for k, _ in items]
    vals = np.array([v for _, v in items]) / 1000.0
    fig, ax = plt.subplots(figsize=(8.8, 4.2))
    bars = ax.bar(labels, vals, color=[BLUE if v > 12 else CYAN for v in vals], width=0.68)
    ax.set_ylabel("Non-empty source lines (thousands)")
    ax.set_title("Source footprint by architecture layer (current working tree)")
    ax.tick_params(axis="x", rotation=32)
    for b, (k, v) in zip(bars, items):
        ax.text(b.get_x() + b.get_width() / 2, b.get_height() + 1.5,
                f"{v:,}", ha="center", fontsize=6.5)
    ax.set_ylim(0, max(vals) * 1.16)
    ax.grid(axis="x", visible=False)
    save(fig, "source-inventory.png")


def dot_graph(name: str, dot_source: str) -> None:
    dot_file = OUT / f"{name}.dot"
    dot_file.write_text(dot_source, encoding="utf-8")
    subprocess.run(["dot", "-Tpdf", str(dot_file), "-o", str(OUT / f"{name}.pdf")], check=True)
    subprocess.run(["dot", "-Tpng", "-Gdpi=150", str(dot_file), "-o", str(OUT / f"{name}.png")], check=True)


def architecture_graph() -> None:
    dot_graph("architecture-map", r'''
digraph G {
  graph [rankdir=TB, bgcolor="white", pad=0.25, nodesep=0.28, ranksep=0.46,
         fontname="DejaVu Sans", fontsize=11, label="Vulkan Engine — application and subsystem map", labelloc=t, fontcolor="#18202e"];
  node  [shape=box, style="rounded,filled", fontname="DejaVu Sans", fontsize=9.5,
         color="#165ca8", fillcolor="#eef2f7", penwidth=1.1, margin="0.12,0.06"];
  edge  [color="#4a5568", penwidth=1.0, arrowsize=0.65, fontname="DejaVu Sans", fontsize=8];

  subgraph cluster_entry { label="Entry & orchestration"; style="rounded,dashed"; color="#8a97aa";
    main [label="main.cpp / CommandLine"];
    app  [label="MyApp\nframe orchestration & state"];
    ctrl [label="src/app/ controllers\nagent · bench · droplets · profiler\nexport · brush · scene overrides", fillcolor="#e7f0fa"];
  }
  subgraph cluster_runtime { label="Vulkan runtime"; style="rounded,dashed"; color="#8a97aa";
    vkapp [label="VulkanApp\ninstance · device · 3 frames\ncommand buffers · async queue", fillcolor="#fff1e8", color="#c4561e"];
    mem   [label="VulkanResourceManager + VMA\nbuffers · images · staging ring", fillcolor="#fff1e8", color="#c4561e"];
    pipes [label="PipelineManager\ncanonical registry · async compile\nshader/layout reuse · persistent cache", fillcolor="#fff1e8", color="#c4561e"];
    renderers [label="SceneRenderer\nsceneview · post · sky · octree\nsolid · water · vegetation · video\nsdf · indirect · debug · wind", fillcolor="#fff1e8", color="#c4561e"];
  }
  subgraph cluster_world { label="Scene, content & world state"; style="rounded,dashed"; color="#8a97aa";
    scenes [label="src/world/scenes/\nScene · LocalScene · RemoteScene\nMain · OpenWorld · Lisbon · Madeira\nDesert · Stadium · Cinematics · Validation\nTest · Lab · SurfaceMapping · Lighting · Music", fillcolor="#eaf6ef", color="#1c784a"];
    weather [label="src/world/weather/ + src/world/lighting/\nWeatherSystem · Sky · Clouds\nAtmosphere · Water · Wind · Lights", fillcolor="#eaf6ef", color="#1c784a"];
    models [label="src/world/ + terrain/vegetation/\ntrees · plants · OSM masks\nmaterial rules · biome forest", fillcolor="#eaf6ef", color="#1c784a"];
    planetary [label="src/core/planetary/ + src/world/planetary/\n7 frames · Earth/Moon body state\ngeodetic/tangent · local-origin rebase\ndeterministic camera trajectory", fillcolor="#e7f0fa"];
  }
  subgraph cluster_algorithms { label="Geometry & materials"; style="rounded,dashed"; color="#8a97aa";
    octree [label="src/geometry/octree/\nOctree · Surface Nets\nLOD · simplification · serialization"];
    sdf [label="src/geometry/sdf/\nprimitives · CSG/blends\neffects · composite brushes\ntext SDF"];
    raymarch [label="Octree raymarch\ntrace → solid/water shade\nLipschitz march · SVSO experimental"];
    proc [label="Procedural materials\n113 base profiles · 161 material files\n14 categories · 112 recipes\nSDF graph studio · Lab composition"];
    mapping [label="Surface mapping\nTriplanar · SDF Surface-Following\nSmoothed Geodesic Splines"];
    text [label="src/geometry/text/\nFreeType + HarfBuzz\nglyph SDF atlas"];
  }
  subgraph cluster_services { label="Services, tools & contracts"; style="rounded,dashed"; color="#8a97aa";
    services [label="render/ + geometry/procedural/\nvideo · impostor · audio\nprocedural catalogues · droplets\ntopology compute"];
    server [label="src/server/ + src/app/controllers/\nHTTP/WebSocket agent API\nchunk streaming", fillcolor="#f3eefb", color="#6b4fa3"];
    widgets [label="src/ui/widgets/\nImGui panels & weather tabs", fillcolor="#f3eefb", color="#6b4fa3"];
    tests [label="tests/ + scripts/\nCPU mirrors · headless validation\nbenchmarks & captures", fillcolor="#f3eefb", color="#6b4fa3"];
  }

  main -> app -> vkapp;
  app -> ctrl;
  vkapp -> mem;
  vkapp -> pipes;
  vkapp -> renderers;
  app -> scenes;
  app -> weather;
  app -> planetary;
  renderers -> planetary;
  app -> models;
  scenes -> octree;
  scenes -> weather;
  octree -> sdf;
  renderers -> raymarch;
  raymarch -> octree;
  raymarch -> proc;
  raymarch -> mapping;
  renderers -> weather;
  renderers -> models;
  renderers -> proc;
  proc -> services;
  renderers -> services;
  app -> server;
  app -> widgets;
  sdf -> text;
  services -> vkapp;
  tests -> app [style=dashed, label="validates"];
  server -> scenes [style=dashed];
}
''')


def chart_frame_passes() -> None:
    """Compact two-lane overview of the current frame pipeline."""
    from matplotlib.patches import FancyBboxPatch, FancyArrowPatch

    fig, ax = plt.subplots(figsize=(10.6, 4.2))
    ax.set_xlim(0, 106)
    ax.set_ylim(0, 42)
    ax.axis("off")

    lanes = [
        (27.0, "CPU update / recording", "#eef4fb", "#165ca8"),
        (9.5, "GPU queues and passes", "#fff4ec", "#c4561e"),
    ]
    for y, title, fc, ec in lanes:
        ax.add_patch(FancyBboxPatch((1.0, y), 104.0, 12.8, boxstyle="round,pad=0.2,rounding_size=0.8",
                                    fc=fc, ec=ec, lw=0.9, alpha=0.55))
        ax.text(2.2, y + 11.9, title, fontsize=8.2, fontweight="bold", color=NAVY,
                va="top", ha="left")

    def box(x, y, w, h, title, sub="", fc="#ffffff", ec=BLUE):
        ax.add_patch(FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.15,rounding_size=0.7",
                                    fc=fc, ec=ec, lw=1.0))
        if sub:
            ax.text(x + w / 2, y + h * 0.62, title, ha="center", va="center",
                    fontsize=7.6, fontweight="bold", color=NAVY)
            ax.text(x + w / 2, y + h * 0.30, sub, ha="center", va="center",
                    fontsize=6.2, color="#3a4454")
        else:
            ax.text(x + w / 2, y + h / 2, title, ha="center", va="center",
                    fontsize=7.6, fontweight="bold", color=NAVY)

    def arrow(x1, y1, x2, y2, style="-|>", color="#4a5568", rad=0.0):
        ax.add_patch(FancyArrowPatch((x1, y1), (x2, y2), arrowstyle=style,
                                     mutation_scale=10, lw=1.0, color=color,
                                     connectionstyle=f"arc3,rad={rad}"))

    cpu_y = 28.5
    box(3.0, cpu_y, 22.0, 9.2, "update", "input · controllers\nweather · content workers")
    box(28.0, cpu_y, 23.0, 9.2, "preRenderPass", "settings → UBO · variants\nSVSO config · scene sync")
    box(54.0, cpu_y, 25.0, 9.2, "record", "pass order · barriers\npush constants · draws")
    box(82.0, cpu_y, 20.0, 9.2, "submit + present", "timeline waits\nswapchain fence")
    for x1, x2 in [(25.0, 28.0), (51.0, 54.0), (79.0, 82.0)]:
        arrow(x1, cpu_y + 4.6, x2, cpu_y + 4.6)

    gpu_y = 10.5
    box(3.0, gpu_y, 17.5, 9.2, "compute pre-passes", "octree derive · cull\nparticles · procedural gen\nsurface mapping", fc="#ffffff", ec=ORANGE)
    box(22.0, gpu_y, 21.0, 9.2, "octree trace", "flat / procedural /\nvirtual SVSO / telemetry\nhit record 48 B/px", fc="#ffffff", ec=ORANGE)
    box(44.5, gpu_y, 16.5, 9.2, "split shading", "solid shade\nwater shade", fc="#ffffff", ec=ORANGE)
    box(62.5, gpu_y, 19.5, 9.2, "raster scene", "indirect solid · SDF effects\nvegetation · foliage · video\nsky · impostors", fc="#eaf6ef", ec=GREEN)
    box(83.5, gpu_y, 19.0, 9.2, "post-process", "composite · atmosphere\nclouds/fog · debug overlays", fc="#eaf6ef", ec=GREEN)
    for x1, x2 in [(20.5, 22.0), (43.0, 44.5), (61.0, 62.5), (82.0, 83.5)]:
        arrow(x1, gpu_y + 4.6, x2, gpu_y + 4.6)

    arrow(66.5, cpu_y, 15.0, gpu_y + 9.2, rad=0.08, color=BLUE, style="-|>")
    ax.text(42.0, 22.6, "command buffers · per-producer timeline semaphores · frame slots 0..2",
            ha="center", fontsize=7.2, color="#3a4454")
    ax.text(42.0, 1.2, "SDF shadows run in-shader; sky/equirect probe and post composite share the same producer timelines (detailed swimlane in chapter 7).",
            ha="left", fontsize=6.7, color="#4a5568", style="italic")
    ax.set_title("Typical scene frame: producer groups, split octree trace/shade and composite", fontweight="bold", fontsize=10.5)
    save(fig, "frame-passes.png")
    fig.savefig(OUT / "frame-passes.pdf")
    plt.close(fig)


def dependency_graph() -> None:
    """Layer include dependency graph derived from project #include lines."""
    import re
    roots = ["src", "tests"]
    files = []
    for r in roots:
        for p in (ROOT / r).rglob("*"):
            if p.is_file() and p.suffix in {".cpp", ".hpp", ".h", ".c", ".tpp"}:
                files.append(p)
    file_set = {p.as_posix() for p in files}
    inc_re = re.compile(r'^\s*#\s*include\s*["<]([^">]+)[">]')
    def layer_of(p: Path) -> str:
        rel = p.relative_to(ROOT).parts
        if rel[0] == "src" and len(rel) > 2:
            return rel[1]
        return rel[0]
    edges: dict[tuple[str, str], int] = {}
    for p in files:
        cur = layer_of(p)
        for ln in p.read_text(encoding="utf-8", errors="ignore").splitlines():
            m = inc_re.match(ln)
            if not m:
                continue
            target = m.group(1)
            cands = [
                (p.parent / target).resolve().as_posix(),
                (ROOT / target).resolve().as_posix(),
            ]
            hit = next((c for c in cands if c in file_set), None)
            if not hit:
                continue
            dst = layer_of(Path(hit))
            if dst != cur:
                edges[(cur, dst)] = edges.get((cur, dst), 0) + 1
    colors = {"core": "#165ca8", "geometry": "#17879c", "world": "#1c784a", "commands": "#8a5a20", "events": "#8a5a20", "render": "#c4561e", "server": "#6b4fa3", "ui": "#6b4fa3", "app": "#18202e", "tests": "#a07020", "shaders": "#c4561e"}
    nodes = ["core", "geometry", "world", "commands", "events", "render", "server", "ui", "app", "tests"]
    lines = [
        'digraph G {',
        '  graph [rankdir=LR, bgcolor="white", pad=0.25, nodesep=0.28, ranksep=0.7,',
        '         fontname="DejaVu Sans", fontsize=10, label="Layered include dependency graph (#include counts, acyclic contract layer)", labelloc=t, fontcolor="#18202e"];',
        '  node [shape=box, style="rounded,filled", fontname="DejaVu Sans", fontsize=9.5, color="#165ca8", fillcolor="#eef2f7"];',
        '  edge [color="#8391a5", arrowsize=0.55, fontname="DejaVu Sans", fontsize=7];',
    ]
    for n in nodes:
        lines.append(f'  "{n}" [fillcolor="#eef2f7", color="{colors.get(n, "#667080")}"];')
    for (a, b), w in sorted(edges.items()):
        if w >= 2:
            lines.append(f'  "{a}" -> "{b}" [penwidth="{min(1.0 + 0.22 * np.log1p(w), 2.6):.2f}", label="{w}"];')
    lines.append('}')
    dot_graph("folder-dependencies", "\n".join(lines))



def chart_hydrological_evolution() -> None:
    """Phase 13 CPU benchmark (dynamic hydrological landscapes)."""
    presets = ["Meander", "Mountain", "Basin", "Delta", "Coast", "Canyon"]
    sim_ms = [206.72, 190.01, 203.18, 205.00, 190.58, 185.05]
    state_mb = [1.698975, 1.628639, 1.706303, 1.705763, 1.599447, 1.587211]
    res_m = [128.0, 64.0, 32.0]
    res_ms = [5.98, 16.21, 47.91]
    res_mb = [0.125527, 0.330355, 0.979811]
    x = np.arange(len(presets))
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(10.4, 3.7))
    ax1.bar(x - 0.18, sim_ms, width=0.36, color=BLUE, label="simulation (ms)")
    ax1.set_xticks(x, presets, fontsize=7.5)
    ax1.set_ylabel("Simulation (ms)")
    ax1.set_ylim(0, 260)
    ax1b = ax1.twinx()
    ax1b.bar(x + 0.18, state_mb, width=0.36, color=ORANGE, label="state (MiB)")
    ax1b.set_ylabel("State (MiB)")
    ax1b.set_ylim(0, 2.1)
    ax1b.grid(False)
    ax1.set_title("Six presets (8,192 m, 128 m, 8 steps)")
    ax2.plot(res_m, res_ms, marker="o", color=BLUE, label="simulation (ms)")
    ax2.set_xlabel("Resolution (m)")
    ax2.set_ylabel("Simulation (ms)")
    ax2.invert_xaxis()
    ax2.set_xticks(res_m, [f"{v:.0f}" for v in res_m])
    ax2b = ax2.twinx()
    ax2b.plot(res_m, res_mb, marker="s", color=ORANGE, label="state (MiB)")
    ax2b.set_ylabel("State (MiB)")
    ax2b.grid(False)
    ax2.set_title("Resolution sweep (1,024 m map, 4 steps)")
    lines1, labels1 = ax1.get_legend_handles_labels()
    lines2, labels2 = ax1b.get_legend_handles_labels()
    ax1.legend(lines1 + lines2, labels1 + labels2, fontsize=7, loc="lower left")
    lines3, labels3 = ax2.get_legend_handles_labels()
    lines4, labels4 = ax2b.get_legend_handles_labels()
    ax2.legend(lines3 + lines4, labels3 + labels4, fontsize=7, loc="upper right")
    save(fig, "hydrological-evolution.png")

def chart_persistent_living_worlds() -> None:
    """Phase 14 CPU benchmark (persistent living worlds)."""
    sizes = [512.0, 1024.0, 2048.0]
    cells = [81, 289, 1089]
    sim_ms = [2.6086, 9.7540, 46.8452]
    memory_mib = [250308 / 1048576.0, 1277812 / 1048576.0,
                  2846220 / 1048576.0]
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(10.4, 3.7))
    x = np.arange(len(sizes))
    ax1.plot(sizes, sim_ms, marker="o", color=BLUE, label="simulation (ms)")
    ax1.set_xlabel("World extent (m, 64 m grid)")
    ax1.set_ylabel("Simulation (ms)")
    ax1.set_xticks(sizes, [f"{int(v)} m" for v in sizes])
    ax1b = ax1.twinx()
    ax1b.plot(sizes, memory_mib, marker="s", color=ORANGE,
              label="state + snapshot (MiB)")
    ax1b.set_ylabel("Memory (MiB)")
    ax1b.grid(False)
    ax1.set_title("World-size scaling (120 yr, 8 steps)")
    labels = ["Detailed", "Hierarchical"]
    h_sim = [9.7938, 7.9161]
    h_mem = [1277812 / 1048576.0, 520108 / 1048576.0]
    hx = np.arange(len(labels))
    ax2.bar(hx - 0.18, h_sim, width=0.36, color=BLUE,
            label="simulation (ms)")
    ax2.set_xticks(hx, labels)
    ax2.set_ylabel("Simulation (ms)")
    ax2.set_ylim(0, 12.5)
    ax2b = ax2.twinx()
    ax2b.bar(hx + 0.18, h_mem, width=0.36, color=ORANGE,
             label="memory (MiB)")
    ax2b.set_ylabel("Memory (MiB)")
    ax2b.grid(False)
    ax2.set_title("Hierarchical representation (1,024 m, 64 m)")
    l1, lb1 = ax1.get_legend_handles_labels()
    l2, lb2 = ax1b.get_legend_handles_labels()
    ax1.legend(l1 + l2, lb1 + lb2, fontsize=7, loc="upper left")
    l3, lb3 = ax2.get_legend_handles_labels()
    l4, lb4 = ax2b.get_legend_handles_labels()
    ax2.legend(l3 + l4, lb3 + lb4, fontsize=7, loc="upper right")
    save(fig, "persistent-living-worlds.png")



def chart_wildlife_ecosystem() -> None:
    """Phase 15 CPU benchmark (persistent wildlife/animal ecosystem)."""
    cases = ["Hier.\n2048 m", "Flat\n2048 m", "Dense\n4096 m", "Eco\n512 m"]
    step_ms = [2.185, 10.344, 9.029, 0.767]
    memory_mib = [232229 / 1048576.0, 773405 / 1048576.0,
                  682845 / 1048576.0, 42407 / 1048576.0]
    render_ms = [0.049, 0.024, 0.137, 0.009]
    reuse_ms = [0.012, 0.012, 0.055, 0.001]
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(10.4, 3.7))
    x = np.arange(len(cases))
    ax1.bar(x - 0.18, step_ms, width=0.36, color=BLUE,
            label="step (ms)")
    ax1.set_xticks(x, cases)
    ax1.set_ylabel("Simulation step (ms)")
    ax1.set_ylim(0, 12.5)
    ax1b = ax1.twinx()
    ax1b.bar(x + 0.18, memory_mib, width=0.36, color=ORANGE,
             label="state memory (MiB)")
    ax1b.set_ylabel("Memory (MiB)")
    ax1b.grid(False)
    ax1.set_title("Wildlife CPU scaling (6/6/6/12 steps)")
    ax2.bar(x - 0.18, render_ms, width=0.36, color=GREEN,
            label="renderer build (ms)")
    ax2.bar(x + 0.18, reuse_ms, width=0.36, color=CYAN,
            label="cached pose reuse (ms)")
    ax2.set_xticks(x, cases)
    ax2.set_ylabel("Renderer CPU time (ms)")
    ax2.set_title("Snapshot batching / pose cache")
    l1, lb1 = ax1.get_legend_handles_labels()
    l2, lb2 = ax1b.get_legend_handles_labels()
    ax1.legend(l1 + l2, lb1 + lb2, fontsize=7, loc="upper right")
    l3, lb3 = ax2.get_legend_handles_labels()
    ax2.legend(l3, lb3, fontsize=7, loc="upper right")
    save(fig, "wildlife-ecosystem.png")


def chart_insect_ecology() -> None:
    """Phase 16 CPU benchmark (insect/pollination/soil/fungal ecology)."""
    density_labels = ["0.5x", "1x", "2x", "4x"]
    density_step = [1.771, 1.799, 1.887, 2.215]
    density_mem = [565194 / 1048576.0, 587002 / 1048576.0,
                   690842 / 1048576.0, 889098 / 1048576.0]
    density_pop = [7717, 13062, 19835, 26494]
    interval_labels = ["1/24 yr", "1/12 yr", "1/6 yr", "1/2 yr"]
    interval_step = [1.663, 1.761, 2.227, 2.187]
    interval_pop = [9842, 13062, 16742, 701]
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(10.4, 3.7))
    x = np.arange(len(density_labels))
    ax1.bar(x - 0.18, density_step, width=0.36, color=BLUE,
            label="step (ms)")
    ax1.set_xticks(x, density_labels)
    ax1.set_ylabel("Simulation step (ms)")
    ax1.set_ylim(0, 3.0)
    ax1b = ax1.twinx()
    ax1b.bar(x + 0.18, density_mem, width=0.36, color=ORANGE,
             label="state memory (MiB)")
    ax1b.set_ylabel("Memory (MiB)")
    ax1b.grid(False)
    ax1.set_title("Population scale (512 m, 8 steps)")
    ax2.bar(x - 0.18, interval_step, width=0.36, color=GREEN,
            label="step (ms)")
    ax2.set_xticks(x, interval_labels)
    ax2.set_ylabel("Simulation step (ms)")
    ax2.set_ylim(0, 3.0)
    ax2b = ax2.twinx()
    ax2b.plot(x + 0.18, interval_pop, color=CYAN, marker="o",
              label="total population")
    ax2b.set_ylabel("Total population")
    ax2b.grid(False)
    ax2.set_title("Simulation interval (8 steps)")
    l1, lb1 = ax1.get_legend_handles_labels()
    l2, lb2 = ax1b.get_legend_handles_labels()
    ax1.legend(l1 + l2, lb1 + lb2, fontsize=7, loc="upper left")
    l3, lb3 = ax2.get_legend_handles_labels()
    l4, lb4 = ax2b.get_legend_handles_labels()
    ax2.legend(l3 + l4, lb3 + lb4, fontsize=7, loc="upper right")
    save(fig, "insect-ecology.png")


def main() -> None:
    chart_pipeline_startup()
    chart_forest_scaling()
    chart_svso_work()
    chart_hydrological_evolution()
    chart_persistent_living_worlds()
    chart_wildlife_ecosystem()
    chart_insect_ecology()
    chart_source_inventory()
    architecture_graph()
    chart_frame_passes()
    dependency_graph()
    print("Wrote handbook charts to", OUT)


if __name__ == "__main__":
    main()
