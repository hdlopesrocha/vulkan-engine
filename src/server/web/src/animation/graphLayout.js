// Deterministic automatic layout for the Animation Graph Editor.
//
// Layout coordinates are presentation data only. Group nodes use absolute
// canvas positions; child nodes use positions relative to their parent group
// (matching Vue Flow's parentNode/extent semantics). Saved layout entries are
// overlaid on the automatic layout so manual node moves persist separately
// from the `.vkanim` execution data.

export const NODE_SIZE = {
  group: { width: 320, height: 180 },
  project: { width: 280, height: 112 },
  recipe: { width: 280, height: 106 },
  simulation: { width: 280, height: 104 },
  render: { width: 252, height: 98 },
  sequence: { width: 296, height: 118 },
  track: { width: 266, height: 108 },
  keyframe: { width: 192, height: 80 },
  property: { width: 236, height: 90 },
  resource: { width: 226, height: 86 },
  brush: { width: 236, height: 98 },
  command: { width: 264, height: 108 },
};

export function nodeSize(node) {
  const s = NODE_SIZE[node?.kind] || { width: 244, height: 92 };
  return { width: s.width, height: s.height };
}

const GROUP_ORDER = {
  'group:project': 0,
  'group:resources': 1,
  'group:properties': 2,
  'group:brushes': 3,
};

function groupSortKey(node) {
  const id = node.id;
  if (id in GROUP_ORDER) return [GROUP_ORDER[id], 0, id];
  if (id.startsWith('group:sequence:')) return [4, Number(id.split(':')[2]) || 0, id];
  if (id.startsWith('group:brush:')) return [5, 0, id];
  if (id.startsWith('group:commands:') || id.startsWith('group:time-') ||
      id.startsWith('group:target:') || id.startsWith('group:temporal:')) return [6, 0, id];
  return [9, 0, id];
}

export function computeAutoLayout(graph) {
  const nodesById = new Map(graph.nodes.map((n) => [n.id, n]));
  const groupNodes = graph.nodes.filter((n) => n.kind === 'group');
  groupNodes.sort((a, b) => {
    const ka = groupSortKey(a); const kb = groupSortKey(b);
    return ka[0] - kb[0] || ka[1] - kb[1] || ka[2].localeCompare(kb[2]);
  });

  const positions = {};
  const groupSizes = {};
  const placedGroups = [];

  const PADDING = 20;
  const HEADER = 50;
  const GAP = 18;

  for (const group of groupNodes) {
    const childIds = Array.isArray(group.data?.childIds) ? group.data.childIds : [];
    const children = childIds.map((id) => nodesById.get(id)).filter((n) => n && n.kind !== 'group');
    const count = children.length;
    const cols = Math.max(1, Math.min(4, Math.ceil(Math.sqrt(Math.max(1, count)))));
    let maxW = 0;
    let maxH = 0;
    for (const child of children) {
      const s = nodeSize(child);
      maxW = Math.max(maxW, s.width);
      maxH = Math.max(maxH, s.height);
    }
    if (!children.length) { maxW = 240; maxH = 90; }
    const cellW = maxW + GAP;
    const cellH = maxH + GAP;
    const rows = Math.max(1, Math.ceil(count / cols));
    const width = Math.max(280, PADDING * 2 + cols * maxW + (cols - 1) * GAP);
    const height = HEADER + PADDING * 2 + rows * maxH + (rows - 1) * GAP;
    groupSizes[group.id] = { width, height };
    for (let i = 0; i < children.length; i++) {
      const col = i % cols;
      const row = Math.floor(i / cols);
      positions[children[i].id] = {
        x: PADDING + col * cellW,
        y: HEADER + PADDING + row * cellH,
      };
    }
  }

  // Pack groups into rows.
  const MAX_ROW_WIDTH = 2600;
  let cursorX = 0;
  let cursorY = 0;
  let rowHeight = 0;
  const GROUP_GAP = 44;
  for (const group of groupNodes) {
    const size = groupSizes[group.id];
    if (!size) continue;
    if (cursorX > 0 && cursorX + size.width > MAX_ROW_WIDTH) {
      cursorX = 0;
      cursorY += rowHeight + GROUP_GAP;
      rowHeight = 0;
    }
    positions[group.id] = { x: cursorX, y: cursorY };
    placedGroups.push(group.id);
    cursorX += size.width + GROUP_GAP;
    rowHeight = Math.max(rowHeight, size.height);
  }

  // Any unparented non-group nodes (defensive fallback).
  let extraX = 0;
  const extraY = cursorY + (rowHeight > 0 ? rowHeight + GROUP_GAP : 0);
  for (const node of graph.nodes) {
    if (node.kind === 'group') continue;
    if (positions[node.id]) continue;
    positions[node.id] = { x: extraX, y: extraY };
    extraX += nodeSize(node).width + GAP;
  }
  return { positions, groupSizes };
}

export function layoutGraph(graph, savedPositions = {}, savedGroupSizes = {}) {
  const auto = computeAutoLayout(graph);
  const positions = {};
  const groupSizes = { ...auto.groupSizes, ...(savedGroupSizes || {}) };
  for (const node of graph.nodes) {
    const saved = savedPositions?.[node.id];
    if (saved && Number.isFinite(saved.x) && Number.isFinite(saved.y)) {
      positions[node.id] = { x: saved.x, y: saved.y };
    } else if (auto.positions[node.id]) {
      positions[node.id] = auto.positions[node.id];
    } else {
      positions[node.id] = { x: 0, y: 0 };
    }
  }
  return { positions, groupSizes };
}
