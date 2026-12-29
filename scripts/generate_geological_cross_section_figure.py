#!/usr/bin/env python3
"""Generate the LaTeX/TikZ geological cross-section figure from actual
simulated cross_section.json produced by geological_time_debug_maps."""
import argparse
import json
from pathlib import Path

COLORS = {
    "initial-substrate": "substrate",
    "sedimentary": "sedimentary",
    "alluvial": "alluvial",
    "sand": "sand",
    "gravel": "gravel",
    "volcanic": "volcanic",
    "glacial-till": "till",
    "coastal-sediment": "coastal",
    "weathered": "weathered",
}
LABELS = {
    "initial-substrate": "Initial substrate",
    "sedimentary": "Sedimentary",
    "alluvial": "Alluvial",
    "sand": "Sand",
    "gravel": "Gravel",
    "volcanic": "Volcanic",
    "glacial-till": "Glacial till",
    "coastal-sediment": "Coastal sediment",
    "weathered": "Weathered",
}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("json_path")
    parser.add_argument("output_tex")
    parser.add_argument("--title", default="")
    args = parser.parse_args()
    data = json.loads(Path(args.json_path).read_text())
    columns = data["columns"]
    if len(columns) < 2:
        raise SystemExit("not enough columns")
    start_x = data["startX"]
    end_x = data["endX"]
    min_el = float(data["minElevation"])
    max_el = float(data["maxElevation"])
    if max_el - min_el < 1.0:
        max_el = min_el + 1.0
    width_cm = 13.0
    height_cm = 5.2
    half_col = 0.5 * width_cm / max(1, len(columns) - 1) * 1.04

    def px(x):
        return (x - start_x) / (end_x - start_x) * width_cm

    def pe(elev):
        return (elev - min_el) / (max_el - min_el) * height_cm

    used_types = []
    for col in columns:
        for layer in col["layers"]:
            if layer["type"] not in used_types:
                used_types.append(layer["type"])

    lines = []
    lines.append("% Generated from actual simulated GeologicalState cross_section.json;")
    lines.append("% edit scripts/generate_geological_cross_section_figure.py, not by hand.")
    lines.append("\\begin{tikzpicture}[x=1cm,y=1cm]")
    for name, color in COLORS.items():
        rgb = {
            "substrate": "108,92,76",
            "sedimentary": "184,148,92",
            "alluvial": "174,154,108",
            "sand": "220,194,122",
            "gravel": "140,134,122",
            "volcanic": "76,64,72",
            "till": "140,150,158",
            "coastal": "192,176,128",
            "weathered": "108,128,76",
        }.get(color, "128,128,128")
        lines.append(f"\\definecolor{{{color}}}{{RGB}}{{{rgb}}}")
    lines.append("\\clip (0,0) rectangle (%.2f,%.2f);" % (width_cm, height_cm))
    # Draw strata from the oldest/initial substrate upward per adjacent pair.
    for i in range(len(columns)):
        col = columns[i]
        x = px(col["x"])
        # Water fill between surface and sea level if flooded.
        if col["surface"] < col["seaLevel"]:
            surface_y = pe(col["surface"])
            sea_y = pe(col["seaLevel"])
            lines.append(
                "\\fill[blue!35!black!55] (%.3f,%.3f) rectangle (%.3f,%.3f);"
                % (x - half_col, surface_y, x + half_col, sea_y)
            )
        for layer in col["layers"]:
            color = COLORS.get(layer["type"], "substrate")
            top = max(min_el, min(max_el, layer["top"]))
            bottom = max(min_el, min(max_el, layer["bottom"]))
            if layer["type"] == "initial-substrate":
                bottom = min_el
            if top - bottom < 0.8:
                continue
            lines.append(
                "\\fill[%s] (%.3f,%.3f) rectangle (%.3f,%.3f);"
                % (color, x - half_col, pe(bottom), x + half_col, pe(top))
            )
    # Surface profile line.
    surface_points = " ".join(
        "(%.3f,%.3f)" % (px(c["x"]), pe(c["surface"])) for c in columns
    )
    lines.append(
        "\\draw[black!85,line width=0.8pt] plot coordinates {%s};"
        % surface_points
    )
    # Sea level reference line (final sea level of first column).
    sea_level = columns[0]["seaLevel"]
    if min_el <= sea_level <= max_el:
        sy = pe(sea_level)
        lines.append(
            "\\draw[cyan!70!blue,dashed,line width=0.55pt] (0,%.3f) -- (%.2f,%.3f);"
            % (sy, width_cm, sy)
        )
        lines.append(
            "\\node[anchor=south west,font=\\tiny,text=cyan!70!blue] at (0.02,%.3f) {sea level %.0f m};"
            % (sy + 0.05, sea_level)
        )
    lines.append(
        "\\draw[black!65,line width=0.5pt] (0,0) rectangle (%.2f,%.2f);"
        % (width_cm, height_cm)
    )
    lines.append(
        "\\node[anchor=north west,font=\\scriptsize] at (0,%.2f) {%.0f m};"
        % (-0.12, min_el)
    )
    lines.append(
        "\\node[anchor=south west,font=\\scriptsize] at (0,%.2f) {%.0f m};"
        % (height_cm + 0.05, max_el)
    )
    lines.append(
        "\\node[anchor=north,font=\\scriptsize] at (%.2f,%.2f) {x = %.0f m};"
        % (width_cm * 0.5, -0.22, start_x)
    )
    lines.append(
        "\\node[anchor=north,font=\\scriptsize] at (0,%.2f) {%.0f m};"
        % (-0.22, start_x)
    )
    lines.append(
        "\\node[anchor=north,font=\\scriptsize] at (%.2f,%.2f) {%.0f m};"
        % (width_cm, -0.22, end_x)
    )
    # Legend.
    legend_y = -0.62
    lines.append(
        "\\node[anchor=west,font=\\scriptsize] at (0,%.2f) {Layers:};"
        % legend_y
    )
    x_cur = 1.15
    for name in used_types:
        color = COLORS.get(name, "substrate")
        lines.append(
            "\\fill[%s] (%.2f,%.2f) rectangle ++(0.22,0.16);"
            % (color, x_cur, legend_y - 0.08)
        )
        lines.append(
            "\\node[anchor=west,font=\\tiny] at (%.2f,%.2f) {%s};"
            % (x_cur + 0.27, legend_y, LABELS.get(name, name))
        )
        x_cur += 1.75
    lines.append("\\end{tikzpicture}")
    out = Path(args.output_tex)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines) + "\n")
    print(f"wrote {out} with {len(columns)} actual columns and {len(used_types)} layer classes")


if __name__ == "__main__":
    main()
