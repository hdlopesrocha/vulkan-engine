#!/usr/bin/env python3
"""Summarize the phase-4 RenderDoc capture XML into a small JSON file.

Usage:
  renderdoccmd convert -f main_capture.rdc -i rdc -c xml -o /tmp/.../main.xml
  python3 docs/reports/renderdoc/tools/parse_renderdoc_phase4.py /tmp/.../main.xml

The full .rdc/.xml stay outside the repository; only the derived counts are
committed under docs/reports/renderdoc/data/phase4/capture_stats.json.
"""
import json
import os
import sys
import xml.etree.ElementTree as ET

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.dirname(os.path.abspath(__file__))))),
    "docs", "renderdoc", "data", "phase4", "capture_stats.json")


def count(prefix, names):
    return sum(v for k, v in names.items() if k.startswith(prefix))


def main():
    if len(sys.argv) not in (2, 3):
        print(__doc__)
        return 2
    xml_path = sys.argv[1]
    rdc_path = sys.argv[2] if len(sys.argv) == 3 else xml_path + ".rdc"
    root = ET.parse(xml_path).getroot()
    chunks = list(root.find("chunks"))
    names = {}
    for chunk in chunks:
        name = chunk.attrib.get("name", "")
        names[name] = names.get(name, 0) + 1

    driver = root.findtext("header/driver/id") or "Vulkan"
    stats = {
        "capture": "main_capture_frame4356.rdc",
        "capture_frame": 4356,
        "capture_size_bytes": os.path.getsize(rdc_path)
            if os.path.exists(rdc_path) else 0,
        "xml_source": os.path.basename(xml_path),
        "driver": driver,
        "chunks": len(chunks),
        "unique_chunk_names": len(names),
        "draws": count("vkCmdDraw", names),
        "draw_calls": {k: v for k, v in names.items()
                       if k.startswith("vkCmdDraw")},
        "dispatches": count("vkCmdDispatch", names),
        "pipeline_barriers": count("vkCmdPipelineBarrier", names),
        "pipeline_binds": names.get("vkCmdBindPipeline", 0),
        "descriptor_binds": names.get("vkCmdBindDescriptorSets", 0),
        "descriptor_updates": names.get("vkUpdateDescriptorSets", 0),
        "begin_rendering": names.get("vkCmdBeginRendering", 0),
        "end_rendering": names.get("vkCmdEndRendering", 0),
        "command_buffers": names.get("vkBeginCommandBuffer", 0),
        "queue_submits": count("vkQueueSubmit", names),
        "images": names.get("vkCreateImage", 0),
        "buffers": names.get("vkCreateBuffer", 0),
        "shader_modules": names.get("vkCreateShaderModule", 0),
        "graphics_pipelines": names.get("vkCreateGraphicsPipelines", 0),
        "compute_pipelines": names.get("vkCreateComputePipelines", 0),
    }
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as f:
        json.dump(stats, f, indent=2)
        f.write("\n")
    print("wrote", OUT)
    return 0


if __name__ == "__main__":
    sys.exit(main())
