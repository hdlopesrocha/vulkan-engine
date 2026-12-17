#!/usr/bin/env python3
"""Parse an iteration-4 RenderDoc XML export into report statistics.

The full .rdc/.xml stay outside the repository; only the derived counts are
committed under docs/reports/renderdoc/data/iteration4/capture_stats.json.

Usage:
  renderdoccmd convert -f capture.rdc -i rdc -c xml -o /tmp/capture.xml
  python3 docs/reports/renderdoc/tools/parse_capture_iteration4.py \
      /tmp/capture.xml capture.rdc [tag]
"""
import json
import os
import sys
import xml.etree.ElementTree as ET

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.dirname(os.path.abspath(__file__)))))
OUT_DIR = os.path.join(ROOT, "docs", "renderdoc", "data", "iteration4")


def count_prefix(names, prefixes):
    return sum(v for k, v in names.items() if k.startswith(tuple(prefixes)))


def main():
    if len(sys.argv) not in (3, 4):
        print(__doc__)
        return 2
    xml_path, rdc_path = sys.argv[1], sys.argv[2]
    tag = sys.argv[3] if len(sys.argv) == 4 else os.path.basename(rdc_path).split("_frame")[0]
    root = ET.parse(xml_path).getroot()

    names = {}
    for chunk in root.find("chunks"):
        name = chunk.attrib.get("name", "")
        names[name] = names.get(name, 0) + 1

    draw_names = {
        k: v for k, v in names.items()
        if k in ("vkCmdDraw", "vkCmdDrawIndexed", "vkCmdDrawIndirect",
                 "vkCmdDrawIndexedIndirect", "vkCmdDrawIndirectCount",
                 "vkCmdDrawIndexedIndirectCount", "vkCmdDrawMeshTasksEXT",
                 "vkCmdDrawMeshTasksIndirectEXT")
    }
    dispatch_names = {
        k: v for k, v in names.items()
        if k in ("vkCmdDispatch", "vkCmdDispatchIndirect")
    }
    stats = {
        "tag": tag,
        "capture": os.path.basename(rdc_path),
        "capture_size_bytes": os.path.getsize(rdc_path) if os.path.exists(rdc_path) else 0,
        "driver": root.findtext("header/driver/id") or "Vulkan",
        "chunks": len(names) and sum(names.values()) or 0,
        "unique_chunk_names": len(names),
        "draws": sum(draw_names.values()),
        "draw_calls": draw_names,
        "dispatches": sum(dispatch_names.values()),
        "dispatch_calls": dispatch_names,
        "pipeline_barriers": count_prefix(names, ["vkCmdPipelineBarrier"]),
        "pipeline_binds": names.get("vkCmdBindPipeline", 0),
        "descriptor_binds": names.get("vkCmdBindDescriptorSets", 0),
        "descriptor_updates": names.get("vkUpdateDescriptorSets", 0),
        "begin_rendering": names.get("vkCmdBeginRendering", 0),
        "end_rendering": names.get("vkCmdEndRendering", 0),
        "command_buffers": names.get("vkBeginCommandBuffer", 0),
        "queue_submits": count_prefix(names, ["vkQueueSubmit"]),
        "images": names.get("vkCreateImage", 0),
        "buffers": names.get("vkCreateBuffer", 0),
        "image_views": names.get("vkCreateImageView", 0),
        "shader_modules": names.get("vkCreateShaderModule", 0),
        "graphics_pipelines": names.get("vkCreateGraphicsPipelines", 0),
        "compute_pipelines": names.get("vkCreateComputePipelines", 0),
        "copy_commands": count_prefix(names, ["vkCmdCopy", "vkCmdBlit"]),
        "clears": count_prefix(names, ["vkCmdClear"]),
    }
    os.makedirs(OUT_DIR, exist_ok=True)
    out = os.path.join(OUT_DIR, "capture_%s.json" % tag)
    with open(out, "w") as f:
        json.dump(stats, f, indent=2)
        f.write("\n")
    print("wrote", out)
    print(json.dumps({k: v for k, v in stats.items()
                      if k not in ("draw_calls", "dispatch_calls")}, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
