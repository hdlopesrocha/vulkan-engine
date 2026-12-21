// Visual language shared by graph nodes, the timeline, node library and
// validation panels. Categories come from the real command registry; the
// colours/icons are presentation-only and never encode command semantics.

export const CATEGORY_STYLE = {
  Scene: { color: '#60a5fa', bg: '#172554', icon: 'SC', short: 'Scene' },
  Layer: { color: '#38bdf8', bg: '#082f49', icon: 'LY', short: 'Layer' },
  Object: { color: '#34d399', bg: '#064e3b', icon: 'OB', short: 'Object' },
  Material: { color: '#a3e635', bg: '#365314', icon: 'MT', short: 'Material' },
  Brush: { color: '#f472b6', bg: '#500724', icon: 'BR', short: 'Brush' },
  Environment: { color: '#fbbf24', bg: '#451a03', icon: 'EN', short: 'Env' },
  Render: { color: '#c084fc', bg: '#3b0764', icon: 'RD', short: 'Render' },
  Camera: { color: '#fb7185', bg: '#4c0519', icon: 'CM', short: 'Camera' },
  Property: { color: '#2dd4bf', bg: '#134e4a', icon: 'PR', short: 'Property' },
  Unknown: { color: '#94a3b8', bg: '#1e293b', icon: '??', short: 'Unknown' },
};

export const KIND_STYLE = {
  project: { color: '#e2e8f0', bg: '#111827', icon: 'P', short: 'Project' },
  recipe: { color: '#60a5fa', bg: '#111c33', icon: 'R', short: 'Recipe' },
  resource: { color: '#34d399', bg: '#0f2a22', icon: 'S', short: 'Resource' },
  simulation: { color: '#fbbf24', bg: '#2a1c08', icon: 'SIM', short: 'Simulation' },
  render: { color: '#c084fc', bg: '#251036', icon: 'RD', short: 'Render' },
  sequence: { color: '#38bdf8', bg: '#0b2534', icon: 'SEQ', short: 'Sequence' },
  track: { color: '#2dd4bf', bg: '#0d2b29', icon: 'TRK', short: 'Track' },
  keyframe: { color: '#93c5fd', bg: '#172033', icon: 'K', short: 'Keyframe' },
  property: { color: '#2dd4bf', bg: '#0f2424', icon: 'PR', short: 'Property' },
  brush: { color: '#f472b6', bg: '#2d0b1d', icon: 'BR', short: 'Brush' },
  command: { color: '#94a3b8', bg: '#111827', icon: 'CMD', short: 'Command' },
};

export function styleForNode(node) {
  if (!node) return CATEGORY_STYLE.Unknown;
  if (node.kind === 'command') {
    const cat = node.data?.category || 'Unknown';
    return CATEGORY_STYLE[cat] || CATEGORY_STYLE.Unknown;
  }
  return KIND_STYLE[node.kind] || CATEGORY_STYLE.Unknown;
}

export const EDGE_STYLE = {
  dependency: { color: '#f59e0b', width: 2.4, dash: '', label: 'depends', marker: 'dep' },
  temporal: { color: '#475569', width: 1.3, dash: '4 6', label: '', marker: '' },
  'sequence-membership': { color: '#38bdf8', width: 1.3, dash: '2 4', label: 'occurs in', marker: '' },
  contains: { color: '#64748b', width: 1.2, dash: '', label: '', marker: '' },
  property: { color: '#2dd4bf', width: 1.4, dash: '6 4', label: 'animates', marker: '' },
  keyframe: { color: '#94a3b8', width: 1.1, dash: '', label: '', marker: '' },
  'brush-lifecycle': { color: '#f472b6', width: 1.6, dash: '1 4', label: '', marker: '' },
  target: { color: '#84cc16', width: 1.3, dash: '9 4', label: 'targets', marker: '' },
  structure: { color: '#6b7280', width: 1.2, dash: '', label: '', marker: '' },
};

export function edgeStyleFor(kind) {
  return EDGE_STYLE[kind] || EDGE_STYLE.contains;
}

export function formatTime(seconds, digits = 2) {
  const s = Number(seconds);
  if (!Number.isFinite(s)) return '0.00';
  return s.toFixed(digits);
}

export function formatNumber(v, digits = 3) {
  if (typeof v !== 'number' || !Number.isFinite(v)) return String(v ?? '');
  if (Number.isInteger(v)) return String(v);
  return String(Number(v.toFixed(digits)));
}
