// Shared reactive state and actions for the Animation Graph Editor.
//
// Mirrors the existing viewer convention (module-level Vue refs, no Pinia).
// The raw `project` object is the only project model in the browser; graph and
// timeline data are computed views over it. Server validation remains
// authoritative and is scheduled after edits.

import { ref, computed } from 'vue';
import { resolveWsUrl } from '../store.js';
import { AnimationSocket } from './animationSocket.js';
import { AnimationRenderClient, initialRenderState } from './renderClient.js';
import { EditHistory } from './history.js';
import {
  cloneJson, clonePath, getPath, setPath, deletePath, isObject,
  buildGraph, buildTimeline, sequenceLayout, getFps, rationalFps,
  frameToTime, timeToFrame, snapTimeToFrame, commandLog, findCommand,
  createCommand, duplicateCommand, deleteCommand, setCommandTime,
  addDependency, removeDependency,
  addKeyframe, removeKeyframe, moveKeyframe, duplicateKeyframe,
  setAnimationValueComponents, makeAnimationValueJson, valueComponents,
  addSequence, duplicateSequence, removeSequence, moveSequence,
  addTrack, removeTrack, addModifier, removeModifier, moveModifier,
  addConstraint, removeConstraint, projectIdentity, serializeProject,
  parseProject, deepClone,
} from './projectAdapter.js';
import { computeAutoLayout, layoutGraph } from './graphLayout.js';

const LAYOUT_PREFIX = 'animationGraph.layout.v1:';
const LAST_PROJECT_KEY = 'animationGraph.lastProjectPath';

// ── Reactive state ─────────────────────────────────────────────────────────

export const connectionStatus = ref('disconnected');
export const connectionError = ref('');
export const registry = ref({
  commands: [], categories: [], properties: [], enums: {},
  brushEntrySchema: [], brushEntryDefaults: {}, renderSettingsFields: [],
  cameraConfigFields: [], modifierTypes: [],
});
export const registryLoaded = ref(false);
export const projects = ref([]);
export const projectRoot = ref('');
export const project = ref(null);
export const projectPath = ref('');
export const dirty = ref(false);
export const globalError = ref('');
export const actionError = ref('');
export const validation = ref({ ok: true, valid: true, errors: [], warnings: [], commandErrors: {}, checked: false });
export const validating = ref(false);
export const validationStale = ref(false);
export const selectedNodeIds = ref([]);
export const selectedEdgeId = ref('');
export const organization = ref('category');
export const searchQuery = ref('');
export const snapFrames = ref(true);
export const showTemporalEdges = ref(true);
export const currentFrame = ref(0);
export const playing = ref(false);
export const layout = ref({ positions: {}, collapsed: {} });
export const focusRequest = ref(null);
export const graphActions = ref(null);
export const renderState = ref(initialRenderState());
export const historyVersion = ref(0);

const history = new EditHistory(120);
let socket = null;
let renderClient = null;
let validationTimer = null;
let validationRequestSerial = 0;
let playbackRaf = 0;
let playbackLastTime = 0;
let layoutSaveTimer = null;
let lastProjectKey = '';
let editorInitialized = false;
let renderUnsub = null;

// ── Socket / request helpers ───────────────────────────────────────────────

function ensureSocket() {
  if (!socket) {
    socket = new AnimationSocket({
      urlProvider: () => resolveWsUrl(),
      onStatus: (state, error) => {
        connectionStatus.value = state;
        connectionError.value = error || '';
      },
    });
  }
  return socket;
}

export async function sendCommand(payload) {
  return ensureSocket().request(payload);
}

function currentProjectIdentity() {
  return projectIdentity(project.value, projectPath.value);
}

export function layoutStorageKey(identity = currentProjectIdentity()) {
  return `${LAYOUT_PREFIX}${identity}`;
}

function saveLayoutLocal() {
  if (!project.value) return;
  try {
    localStorage.setItem(layoutStorageKey(), JSON.stringify(layout.value));
    lastProjectKey = currentProjectIdentity();
  } catch (e) { /* storage unavailable */ }
}

function scheduleLayoutSave() {
  clearTimeout(layoutSaveTimer);
  layoutSaveTimer = setTimeout(saveLayoutLocal, 120);
}

function loadLayoutLocal() {
  layout.value = { positions: {}, collapsed: {} };
  try {
    const raw = localStorage.getItem(layoutStorageKey());
    if (!raw) return;
    const parsed = JSON.parse(raw);
    if (parsed && typeof parsed === 'object') {
      layout.value = {
        positions: parsed.positions && typeof parsed.positions === 'object' ? parsed.positions : {},
        collapsed: parsed.collapsed && typeof parsed.collapsed === 'object' ? parsed.collapsed : {},
      };
    }
  } catch (e) { layout.value = { positions: {}, collapsed: {} }; }
}

// ── Derived graph / timeline ───────────────────────────────────────────────

export const commandMetaByType = computed(() => {
  const map = new Map();
  for (const meta of registry.value.commands || []) {
    if (meta && meta.type) map.set(meta.type, meta);
  }
  return map;
});

export const propertyMetaById = computed(() => {
  const map = new Map();
  for (const p of registry.value.properties || []) {
    if (p && p.id) map.set(p.id, p);
  }
  return map;
});

export const graphModel = computed(() => {
  if (!project.value) return { nodes: [], edges: [], groups: [] };
  const graph = buildGraph(project.value, {
    registry: registry.value,
    organization: organization.value,
  });
  if (!showTemporalEdges.value) {
    graph.edges = graph.edges.filter((e) => e.kind !== 'temporal');
  }
  return graph;
});

export const layoutResult = computed(() => {
  const graph = graphModel.value;
  return layoutGraph(graph, layout.value.positions, {});
});

export const selectableGraph = computed(() => {
  const nodes = graphModel.value.nodes.map((n) => {
    const pos = layoutResult.value.positions[n.id] || { x: 0, y: 0 };
    const size = layoutResult.value.groupSizes[n.id];
    const collapsed = !!layout.value.collapsed[n.id];
    return {
      ...n,
      position: pos,
      collapsed,
      groupSize: size,
    };
  });
  return { nodes, edges: graphModel.value.edges };
});

export const timelineModel = computed(() => {
  if (!project.value) {
    return {
      layout: { sequences: [], combinedDuration: 0 },
      commands: [], tracks: [], marks: { commands: [], brushCommands: [], environmentCommands: [], cameraCommands: [], simulation: [] },
      duration: 0, fps: 30,
    };
  }
  const time = buildTimeline(project.value);
  return {
    ...time,
    duration: Math.max(time.layout.combinedDuration, 0.001),
    fps: getFps(project.value),
  };
});

export const totalFrames = computed(() => {
  if (!project.value) return 0;
  const fps = getFps(project.value);
  const dur = timelineModel.value.duration;
  return Math.max(1, Math.ceil(dur * fps - 1e-9));
});

export const currentTimeSeconds = computed(() => {
  if (!project.value) return 0;
  return frameToTime(project.value, currentFrame.value);
});

export const graphNodeById = computed(() => {
  const map = new Map();
  for (const node of graphModel.value.nodes) map.set(node.id, node);
  return map;
});

export const selectedNodes = computed(() => {
  const ids = new Set(selectedNodeIds.value);
  return graphModel.value.nodes.filter((n) => ids.has(n.id));
});

export const selectedNode = computed(() => {
  if (selectedNodeIds.value.length !== 1) return null;
  return graphNodeById.value.get(selectedNodeIds.value[0]) || null;
});

export const selectedEdge = computed(() => {
  if (!selectedEdgeId.value) return null;
  return graphModel.value.edges.find((e) => e.id === selectedEdgeId.value) || null;
});

export const canUndo = computed(() => { void historyVersion.value; return history.canUndo; });
export const canRedo = computed(() => { void historyVersion.value; return history.canRedo; });
export const undoLabel = computed(() => { void historyVersion.value; return history.undoLabel; });
export const redoLabel = computed(() => { void historyVersion.value; return history.redoLabel; });

export const issuesByNode = computed(() => {
  const map = new Map();
  const v = validation.value;
  const add = (nodeId, severity, message, issue) => {
    if (!nodeId) return;
    if (!map.has(nodeId)) map.set(nodeId, []);
    map.get(nodeId).push({ severity, message, issue });
  };
  for (const issue of v.errors || []) {
    const id = issueNodeId(issue);
    add(id, 'error', issue.message || 'Validation error', issue);
  }
  for (const issue of v.warnings || []) {
    const obj = typeof issue === 'string' ? { message: issue } : issue;
    const id = issueNodeId(obj);
    add(id, 'warning', obj.message || 'Validation warning', obj);
  }
  return map;
});

export const validationIssueCount = computed(() => {
  const v = validation.value;
  return (v.errors?.length || 0) + (v.warnings?.length || 0);
});

export function issueNodeId(issue) {
  if (issue && issue.commandId) return `command:${issue.commandId}`;
  if (issue && typeof issue.message === 'string') {
    const m = issue.message.match(/command '([^']+)'/);
    if (m) return `command:${m[1]}`;
  }
  return '';
}

export function nodeIssues(nodeId) {
  return issuesByNode.value.get(nodeId) || [];
}

export function nodeValidationState(nodeId) {
  const issues = nodeIssues(nodeId);
  if (!issues.length) return 'ok';
  return issues.some((i) => i.severity === 'error') ? 'error' : 'warning';
}

// ── Local edit transactions ────────────────────────────────────────────────

function markEdited() {
  dirty.value = true;
  validationStale.value = true;
  scheduleValidation();
}

function scheduleValidation() {
  clearTimeout(validationTimer);
  validationTimer = setTimeout(() => { validateCurrentProject(); }, 220);
}

export function runProjectEdit(label, paths, mutator, { layoutPaths = [] } = {}) {
  if (!project.value) return { ok: false, error: 'No project loaded' };
  actionError.value = '';
  const entries = [];
  for (const path of paths) {
    entries.push({ root: 'project', path, before: clonePath(project.value, path) });
  }
  for (const path of layoutPaths) {
    entries.push({ root: 'layout', path, before: clonePath(layout.value, path) });
  }
  let result;
  try {
    result = mutator(project.value, layout.value);
  } catch (e) {
    actionError.value = e?.message || String(e);
    return { ok: false, error: actionError.value };
  }
  if (result && result.ok === false) {
    actionError.value = result.error || 'Edit rejected';
    return result;
  }
  const patches = [];
  for (const entry of entries) {
    const root = entry.root === 'project' ? project.value : layout.value;
    const after = clonePath(root, entry.path);
    if (JSON.stringify(entry.before) !== JSON.stringify(after)) {
      patches.push({ root: entry.root, path: entry.path, before: entry.before, after });
    }
  }
  if (patches.length) {
    history.record(label, patches);
    historyVersion.value++;
    if (patches.some((p) => p.root === 'layout')) {
      scheduleLayoutSave();
      if (!patches.some((p) => p.root === 'project')) actionError.value = '';
    }
    if (patches.some((p) => p.root === 'project')) markEdited();
  }
  return result && typeof result === 'object' ? result : { ok: true };
}

export function runLayoutEdit(label, paths, mutator) {
  return runProjectEdit(label, [], mutator, { layoutPaths: paths });
}

export function undo() {
  pausePlayback();
  const roots = { project: project.value, layout: layout.value };
  const entry = history.undo(roots);
  if (!entry) return false;
  historyVersion.value++;
  const touchedProject = entry.patches.some((p) => p.root === 'project');
  const touchedLayout = entry.patches.some((p) => p.root === 'layout');
  if (touchedProject) markEdited();
  if (touchedLayout) scheduleLayoutSave();
  // Clear stale selection IDs that no longer exist in the rebuilt graph.
  const ids = new Set(graphModel.value.nodes.map((n) => n.id));
  selectedNodeIds.value = selectedNodeIds.value.filter((id) => ids.has(id));
  return true;
}

export function redo() {
  pausePlayback();
  const roots = { project: project.value, layout: layout.value };
  const entry = history.redo(roots);
  if (!entry) return false;
  historyVersion.value++;
  const touchedProject = entry.patches.some((p) => p.root === 'project');
  const touchedLayout = entry.patches.some((p) => p.root === 'layout');
  if (touchedProject) markEdited();
  if (touchedLayout) scheduleLayoutSave();
  return true;
}

// ── Project lifecycle ──────────────────────────────────────────────────────

export async function loadRegistry() {
  const response = await sendCommand({ cmd: 'animation.registry' });
  if (!response || response.ok !== true) throw new Error(response?.error || 'registry request failed');
  registry.value = {
    commands: response.commands || [],
    categories: response.categories || [],
    properties: response.properties || [],
    enums: response.enums || {},
    brushEntrySchema: response.brushEntrySchema || [],
    brushEntryDefaults: response.brushEntryDefaults || {},
    renderSettingsFields: response.renderSettingsFields || [],
    cameraConfigFields: response.cameraConfigFields || [],
    modifierTypes: response.modifierTypes || [],
  };
  registryLoaded.value = true;
}

export async function refreshProjects() {
  const response = await sendCommand({ cmd: 'animation.projects.list' });
  if (!response || response.ok !== true) throw new Error(response?.error || 'project list request failed');
  projects.value = response.projects || [];
  projectRoot.value = response.root || '';
}

function adoptProject(projectObj, path, { resetHistory = true } = {}) {
  pausePlayback();
  project.value = cloneJson(projectObj);
  projectPath.value = path || '';
  if (resetHistory) history.clear();
  historyVersion.value++;
  currentFrame.value = 0;
  selectedNodeIds.value = [];
  selectedEdgeId.value = '';
  actionError.value = '';
  globalError.value = '';
  dirty.value = false;
  validationStale.value = true;
  validation.value = { ok: true, valid: true, errors: [], warnings: [], commandErrors: {}, checked: false };
  loadLayoutLocal();
  try { if (path) localStorage.setItem(LAST_PROJECT_KEY, path); } catch (e) { /* ignore */ }
  validateCurrentProject();
}

export async function openProject(path) {
  globalError.value = '';
  const response = await sendCommand({ cmd: 'animation.project.load', path });
  if (!response || response.ok !== true) {
    globalError.value = response?.error || `Failed to open ${path}`;
    return false;
  }
  adoptProject(response.project, response.path || path);
  return true;
}

export async function newProject() {
  globalError.value = '';
  const response = await sendCommand({ cmd: 'animation.project.new' });
  if (!response || response.ok !== true) {
    globalError.value = response?.error || 'Failed to create project';
    return false;
  }
  adoptProject(response.project, '');
  dirty.value = true;
  return true;
}

export async function saveProject(targetPath = '') {
  if (!project.value) return false;
  const path = targetPath || projectPath.value;
  if (!path) {
    globalError.value = 'Enter a project path to save';
    return false;
  }
  const state = await validateCurrentProject();
  if (!state.valid) {
    globalError.value = 'Project validation failed — fix errors before saving';
    return false;
  }
  const oldIdentity = currentProjectIdentity();
  const oldKey = layoutStorageKey(oldIdentity);
  const response = await sendCommand({
    cmd: 'animation.project.save',
    path,
    project: cloneJson(project.value),
  });
  if (!response || response.ok !== true) {
    globalError.value = response?.error || 'Failed to save project';
    return false;
  }
  projectPath.value = response.path || path;
  dirty.value = false;
  const newKey = layoutStorageKey();
  try {
    if (oldKey !== newKey) localStorage.setItem(newKey, JSON.stringify(layout.value));
  } catch (e) { /* ignore */ }
  try { localStorage.setItem(LAST_PROJECT_KEY, projectPath.value); } catch (e) { /* ignore */ }
  await refreshProjects().catch(() => {});
  return true;
}

export async function validateCurrentProject() {
  if (!project.value) {
    validation.value = { ok: true, valid: true, errors: [], warnings: [], commandErrors: {}, checked: true };
    return validation.value;
  }
  const serial = ++validationRequestSerial;
  validating.value = true;
  let response;
  try {
    response = await sendCommand({
      cmd: 'animation.project.validate',
      project: cloneJson(project.value),
      path: projectPath.value || '',
    });
  } catch (e) {
    validating.value = false;
    if (serial !== validationRequestSerial) return validation.value;
    const error = `validation request failed: ${e?.message || e}`;
    validation.value = {
      ok: false, valid: false, checked: true,
      errors: [{ message: error }], warnings: [], commandErrors: {},
    };
    validationStale.value = false;
    return validation.value;
  }
  if (serial !== validationRequestSerial) return validation.value;
  validating.value = false;
  validationStale.value = false;
  if (!response || response.ok !== true) {
    const error = response?.error || 'project validation failed';
    validation.value = {
      ok: false, valid: false, checked: true,
      errors: [{ message: error }], warnings: [], commandErrors: {},
    };
    return validation.value;
  }
  validation.value = {
    ok: true,
    valid: response.valid === true,
    errors: Array.isArray(response.errors) ? response.errors : [],
    warnings: Array.isArray(response.warnings) ? response.warnings : [],
    commandErrors: response.commandErrors && typeof response.commandErrors === 'object' ? response.commandErrors : {},
    checked: true,
  };
  return validation.value;
}

// ── Editor initialization ──────────────────────────────────────────────────

export async function initEditor() {
  if (editorInitialized) return;
  editorInitialized = true;
  try {
    await ensureSocket().connect();
    await loadRegistry();
    await refreshProjects();
    if (!renderClient) {
      renderClient = new AnimationRenderClient({
        sendCommand,
        onUpdate: (snapshot) => { renderState.value = snapshot; },
      });
    }
    // Optional ?project=path deep link, then last opened project, then first.
    let initialPath = '';
    try {
      const q = new URLSearchParams(location.search);
      initialPath = q.get('project') || '';
    } catch (e) { /* ignore */ }
    if (!initialPath) {
      try { initialPath = localStorage.getItem(LAST_PROJECT_KEY) || ''; } catch (e) { /* ignore */ }
    }
    if (!initialPath && projects.value.length) initialPath = projects.value[0].path;
    if (initialPath) {
      const available = projects.value.some((p) => p.path === initialPath);
      if (available || initialPath.startsWith('/')) {
        await openProject(initialPath);
      } else {
        // Still try loading last path even if not in current list (e.g. new save).
        try { await openProject(initialPath); } catch (e) { /* ignore */ }
      }
    }
  } catch (e) {
    globalError.value = `Animation editor initialization failed: ${e?.message || e}`;
    editorInitialized = false;
  }
}

export function resetEditorInit() {
  editorInitialized = false;
}

export async function reconnectEditor() {
  globalError.value = '';
  try {
    await ensureSocket().connect();
  } catch (e) {
    globalError.value = `Reconnect failed: ${e?.message || e}`;
  }
}

// ── Selection / navigation ─────────────────────────────────────────────────

export function selectNode(nodeId, additive = false) {
  selectedEdgeId.value = '';
  if (!nodeId) { selectedNodeIds.value = []; return; }
  if (additive) {
    const set = new Set(selectedNodeIds.value);
    if (set.has(nodeId)) set.delete(nodeId); else set.add(nodeId);
    selectedNodeIds.value = [...set];
  } else {
    selectedNodeIds.value = [nodeId];
  }
}

export function selectNodes(ids) {
  selectedEdgeId.value = '';
  selectedNodeIds.value = [...new Set(ids || [])];
}

export function selectEdge(edgeId) {
  selectedNodeIds.value = [];
  selectedEdgeId.value = edgeId || '';
}

export function clearSelection() {
  selectedNodeIds.value = [];
  selectedEdgeId.value = '';
}

export function navigateToNode(nodeId) {
  if (!nodeId) return;
  selectedEdgeId.value = '';
  selectedNodeIds.value = [nodeId];
  focusRequest.value = { nodeId, nonce: Date.now() + Math.random() };
  const actions = graphActions.value;
  if (actions && typeof actions.focusNode === 'function') {
    try { actions.focusNode(nodeId); } catch (e) { /* graph not mounted */ }
  }
}

export function navigateToIssue(issue) {
  const id = issueNodeId(issue);
  if (id) navigateToNode(id);
}

// ── Graph / layout actions ─────────────────────────────────────────────────

export function setNodePosition(nodeId, position) {
  if (!nodeId || !position) return;
  if (!Number.isFinite(position.x) || !Number.isFinite(position.y)) return;
  runLayoutEdit('Move graph node', [['positions', nodeId]], (p, l) => {
    if (!l.positions) l.positions = {};
    l.positions[nodeId] = { x: position.x, y: position.y };
    return { ok: true };
  });
}

export function setNodePositions(entries) {
  if (!entries || !entries.length) return;
  const paths = [];
  const valid = [];
  for (const [nodeId, position] of entries) {
    if (!nodeId || !position || !Number.isFinite(position.x) || !Number.isFinite(position.y)) continue;
    valid.push([nodeId, position]);
    paths.push(['positions', nodeId]);
  }
  if (!valid.length) return;
  runLayoutEdit('Move graph nodes', paths, (p, l) => {
    if (!l.positions) l.positions = {};
    for (const [nodeId, position] of valid) l.positions[nodeId] = { x: position.x, y: position.y };
    return { ok: true };
  });
}

export function autoLayoutGraph() {
  if (!project.value) return;
  const auto = computeAutoLayout(graphModel.value);
  runLayoutEdit('Auto layout graph', [['positions']], (p, l) => {
    l.positions = cloneJson(auto.positions);
    return { ok: true };
  });
}

export function toggleGroup(groupId) {
  if (!groupId) return;
  const collapsed = !!layout.value.collapsed?.[groupId];
  runLayoutEdit(`${collapsed ? 'Expand' : 'Collapse'} ${groupId}`, [['collapsed', groupId]], (p, l) => {
    if (!l.collapsed) l.collapsed = {};
    if (collapsed) delete l.collapsed[groupId]; else l.collapsed[groupId] = true;
    return { ok: true };
  });
}

export function setAllGroupsCollapsed(collapsed) {
  const paths = [['collapsed']];
  runLayoutEdit(collapsed ? 'Collapse all groups' : 'Expand all groups', paths, (p, l) => {
    const next = {};
    if (collapsed) {
      for (const g of graphModel.value.groups || []) next[g.id] = true;
    }
    l.collapsed = next;
    return { ok: true };
  });
}

export function zoomIn() { graphActions.value?.zoomIn?.(); }
export function zoomOut() { graphActions.value?.zoomOut?.(); }
export function fitView() { graphActions.value?.fitView?.(); }
export function zoomToSelection() { graphActions.value?.zoomToSelection?.(); }

// ── Command edits ──────────────────────────────────────────────────────────

export function addCommandFromLibrary(type) {
  if (!project.value) return { ok: false, error: 'No project loaded' };
  const meta = commandMetaByType.value.get(type);
  if (!meta) return { ok: false, error: `Unknown registered command type: ${type}` };
  const result = runProjectEdit(`Add ${meta.displayName || type}`, [['commandLog']], (p) => {
    const cmd = createCommand(p, type, meta, { frame: currentFrame.value });
    return { ok: true, commandId: cmd.id };
  });
  if (result.ok && result.commandId) {
    navigateToNode(`command:${result.commandId}`);
  }
  return result;
}

export function duplicateCommandById(commandId) {
  const result = runProjectEdit('Duplicate command', [['commandLog']], (p) => duplicateCommand(p, commandId));
  if (result.ok && result.commandId) navigateToNode(`command:${result.commandId}`);
  return result;
}

export function deleteCommandById(commandId) {
  const result = runProjectEdit('Delete command', [['commandLog']], (p) => deleteCommand(p, commandId));
  if (result.ok) {
    selectedNodeIds.value = selectedNodeIds.value.filter((id) => id !== `command:${commandId}`);
    if (selectedEdgeId.value.includes(`command:${commandId}`)) selectedEdgeId.value = '';
  }
  return result;
}

export function editCommandParameter(commandId, keyPath, value) {
  const { index } = findCommand(project.value, commandId);
  if (index < 0) return { ok: false, error: `Command not found: ${commandId}` };
  const path = ['commandLog', 'commands', index];
  const result = runProjectEdit('Edit command parameters', [path], (p) => {
    const cmd = p.commandLog.commands[index];
    if (!cmd) return { ok: false, error: 'Command not found' };
    if (!cmd.parameters || typeof cmd.parameters !== 'object') cmd.parameters = {};
    if (keyPath[0] === 'entry' && (!cmd.parameters.entry || typeof cmd.parameters.entry !== 'object')) {
      cmd.parameters.entry = cloneJson(registry.value.brushEntryDefaults || {});
    }
    const oldEntry = isObject(cmd.parameters.entry) ? cloneJson(cmd.parameters.entry) : null;
    if (value === undefined) deletePath(cmd.parameters, keyPath);
    else setPath(cmd.parameters, keyPath, cloneJson(value));
    if (keyPath.length === 1 && keyPath[0] === 'brushId' && typeof value === 'string') {
      if (!cmd.target) cmd.target = value;
    }
    // If a complete BrushEntry snapshot was replaced and only Euler fields
    // changed, keep `rot` coherent (the engine consumes the quaternion).
    if (keyPath.length === 1 && keyPath[0] === 'entry' && oldEntry && isObject(cmd.parameters.entry)) {
      const e = cmd.parameters.entry;
      const eulerChanged = ['yaw', 'pitch', 'roll'].some((k) => Number(e[k] ?? 0) !== Number(oldEntry[k] ?? 0));
      const rotChanged = JSON.stringify(e.rot) !== JSON.stringify(oldEntry.rot);
      if (eulerChanged && !rotChanged) {
        e.rot = eulerToQuat(Number(e.yaw) || 0, Number(e.pitch) || 0, Number(e.roll) || 0);
      }
    }
    return { ok: true };
  });
  return result;
}

export function setBrushEntryField(commandId, field, value) {
  // Ensure rotation stays coherent when Euler fields are edited in the entry
  // snapshot (BrushEntry rendering/apply uses the quaternion `rot`).
  if (field === 'yaw' || field === 'pitch' || field === 'roll') {
    const { index } = findCommand(project.value, commandId);
    if (index < 0) return { ok: false, error: 'Command not found' };
    const path = ['commandLog', 'commands', index];
    const result = runProjectEdit(`Edit brush ${field}`, [path], (p) => {
      const cmd = p.commandLog.commands[index];
      if (!cmd.parameters.entry || typeof cmd.parameters.entry !== 'object')
        cmd.parameters.entry = cloneJson(registry.value.brushEntryDefaults || {});
      const e = cmd.parameters.entry;
      e[field] = Number(value) || 0;
      e.rot = eulerToQuat((Number(e.yaw) || 0), (Number(e.pitch) || 0), (Number(e.roll) || 0));
      return { ok: true };
    });
    return result;
  }
  return editCommandParameter(commandId, ['entry', field], value);
}

function eulerToQuat(yawDeg, pitchDeg, rollDeg) {
  const half = Math.PI / 360;
  const y = yawDeg * half, p = pitchDeg * half, r = rollDeg * half;
  const cy = Math.cos(y), sy = Math.sin(y);
  const cp = Math.cos(p), sp = Math.sin(p);
  const cr = Math.cos(r), sr = Math.sin(r);
  // q = qy * qp * qr (matching AnimationAppSceneHost::hostBrushOperation)
  const qy = [cy, 0, sy, 0];
  const qp = [cp, sp, 0, 0];
  const qr = [cr, 0, 0, sr];
  const mul = (a, b) => [
    a[0] * b[0] - a[1] * b[1] - a[2] * b[2] - a[3] * b[3],
    a[0] * b[1] + a[1] * b[0] + a[2] * b[3] - a[3] * b[2],
    a[0] * b[2] - a[1] * b[3] + a[2] * b[0] + a[3] * b[1],
    a[0] * b[3] + a[1] * b[2] - a[2] * b[1] + a[3] * b[0],
  ];
  const q = mul(mul(qy, qp), qr);
  const len = Math.hypot(q[0], q[1], q[2], q[3]) || 1;
  return q.map((v) => v / len);
}

export function moveCommandTime(commandId, timeSeconds, useSnap = snapFrames.value) {
  const result = runProjectEdit('Move command time', [['commandLog', 'commands']], (p) =>
    setCommandTime(p, commandId, timeSeconds, { snapFrames: useSnap }));
  return result;
}

export function setCommandBaseField(commandId, field, value) {
  const { index } = findCommand(project.value, commandId);
  if (index < 0) return { ok: false, error: `Command not found: ${commandId}` };
  const path = ['commandLog', 'commands', index];
  if (field === 'time' || field === 'frame') {
    return runProjectEdit(`Edit command ${field}`, [['commandLog', 'commands']], (p) => {
      const time = field === 'time' ? Number(value) : frameToTime(p, Number(value));
      return setCommandTime(p, commandId, time, { snapFrames: true });
    });
  }
  if (field === 'dependencies') {
    return runProjectEdit('Edit command dependencies', [path], (p) => {
      const cmd = p.commandLog.commands[index];
      if (!cmd) return { ok: false, error: 'Command not found' };
      const deps = Array.isArray(value) ? value.filter((d) => typeof d === 'string' && d && d !== commandId) : [];
      cmd.dependencies = [...new Set(deps)].sort();
      return { ok: true };
    });
  }
  if (field === 'sequence') {
    const seq = Math.max(1, Math.round(Number(value) || 1));
    return runProjectEdit('Edit command order', [path, ['commandLog', 'nextSequence']], (p) => {
      const cmd = p.commandLog.commands[index];
      if (!cmd) return { ok: false, error: 'Command not found' };
      cmd.sequence = seq;
      const next = Number(p.commandLog.nextSequence) || 1;
      p.commandLog.nextSequence = String(Math.max(next, seq + 1));
      // Do not silently alter dependencies or time; sort by engine order key.
      p.commandLog.commands.sort((a, b) => {
        if ((Number(a.time) || 0) !== (Number(b.time) || 0)) return (Number(a.time) || 0) - (Number(b.time) || 0);
        if ((Number(a.sequence) || 0) !== (Number(b.sequence) || 0)) return (Number(a.sequence) || 0) - (Number(b.sequence) || 0);
        return String(a.id).localeCompare(String(b.id));
      });
      return { ok: true };
    });
  }
  return runProjectEdit(`Edit command ${field}`, [path], (p) => {
    const cmd = p.commandLog.commands[index];
    if (!cmd) return { ok: false, error: 'Command not found' };
    if (field === 'enabled') cmd.enabled = !!value;
    else if (field === 'schemaVersion') cmd.schemaVersion = Math.max(1, Math.round(Number(value) || 1));
    else if (field === 'randomSeed') cmd.randomSeed = String(value ?? '0');
    else cmd[field] = value;
    return { ok: true };
  });
}

export function addCommandDependency(sourceId, targetId) {
  const { index } = findCommand(project.value, targetId);
  if (index < 0) return { ok: false, error: `Command not found: ${targetId}` };
  const path = ['commandLog', 'commands', index];
  const result = runProjectEdit('Add command dependency', [path], (p) => addDependency(p, sourceId, targetId));
  if (result.ok === false) actionError.value = result.error;
  return result;
}

export function removeCommandDependency(sourceId, targetId) {
  const { index } = findCommand(project.value, targetId);
  if (index < 0) return { ok: false, error: `Command not found: ${targetId}` };
  const path = ['commandLog', 'commands', index];
  return runProjectEdit('Remove command dependency', [path], (p) => removeDependency(p, sourceId, targetId));
}

export function removeSelectedDependency(edge) {
  if (!edge || !edge.semantic) return { ok: false, error: 'Only explicit dependency edges can be removed here' };
  const sourceId = edge.dependencySource || edge.source.replace(/^command:/, '');
  const targetId = edge.dependencyTarget || edge.target.replace(/^command:/, '');
  const result = removeCommandDependency(sourceId, targetId);
  if (result.ok) selectedEdgeId.value = '';
  return result;
}

// ── Sequence / track / keyframe / config edits ─────────────────────────────

export function setSequenceField(seqIndex, pathOrKey, value) {
  const rel = Array.isArray(pathOrKey) ? pathOrKey : [pathOrKey];
  const seqPath = ['sequences', seqIndex, ...rel];
  const result = runProjectEdit('Edit sequence', [seqPath], (p) => {
    const seq = p.sequences?.[seqIndex];
    if (!seq) return { ok: false, error: 'Sequence not found' };
    setPath(seq, rel, cloneJson(value));
    return { ok: true };
  });
  if (result.ok && rel[0] === 'duration') {
    const maxFrame = Math.max(0, Math.ceil((timelineModel.value.duration || 0) * getFps(project.value)) - 1);
    if (currentFrame.value > maxFrame) currentFrame.value = maxFrame;
  }
  return result;
}

export function setRenderSettingField(scope, seqIndex, key, value) {
  if (scope === 'project') {
    return runProjectEdit(`Edit render setting ${key}`, [['renderSettings']], (p) => {
      if (!p.renderSettings || typeof p.renderSettings !== 'object') p.renderSettings = {};
      p.renderSettings[key] = cloneJson(value);
      return { ok: true };
    });
  }
  const path = ['sequences', seqIndex, 'renderSettings'];
  return runProjectEdit(`Edit sequence render setting ${key}`, [path], (p) => {
    const seq = p.sequences?.[seqIndex];
    if (!seq) return { ok: false, error: 'Sequence not found' };
    if (!seq.renderSettings || typeof seq.renderSettings !== 'object') seq.renderSettings = {};
    seq.renderSettings[key] = cloneJson(value);
    return { ok: true };
  });
}

export function setSimulationField(key, value) {
  return runProjectEdit(`Edit simulation ${key}`, [['simulation']], (p) => {
    if (!p.simulation || typeof p.simulation !== 'object') p.simulation = {};
    p.simulation[key] = cloneJson(value);
    return { ok: true };
  });
}

export function setRecipeField(key, value) {
  return runProjectEdit(`Edit scene recipe ${key}`, [['sceneRecipe']], (p) => {
    if (!p.sceneRecipe || typeof p.sceneRecipe !== 'object') p.sceneRecipe = {};
    p.sceneRecipe[key] = cloneJson(value);
    return { ok: true };
  });
}

export function setProjectName(name) {
  const text = String(name ?? '');
  return runProjectEdit('Rename project', [['metadata', 'name'], ['name']], (p) => {
    if (!p.metadata || typeof p.metadata !== 'object') p.metadata = {};
    p.metadata.name = text;
    p.name = text;
    return { ok: true };
  });
}

export function setProjectField(pathOrKey, value) {
  const rel = Array.isArray(pathOrKey) ? pathOrKey : [pathOrKey];
  const paths = [rel];
  if (rel.length === 1 && rel[0] === 'duration') paths.push(['timeline', 'duration']);
  if (rel.length === 1 && rel[0] === 'looping') paths.push(['timeline', 'looping']);
  if (rel.length === 1 && rel[0] === 'frameRate' && isObject(value)) {
    paths.push(['timeline', 'frameRate']);
  }
  return runProjectEdit(`Edit project ${rel.join('.')}`, paths, (p) => {
    setPath(p, rel, cloneJson(value));
    if (rel.length === 1 && rel[0] === 'duration' && isObject(p.timeline)) p.timeline.duration = Number(value) || 0;
    if (rel.length === 1 && rel[0] === 'looping' && isObject(p.timeline)) p.timeline.looping = !!value;
    if (rel.length === 1 && rel[0] === 'frameRate' && isObject(value) && isObject(p.timeline)) {
      p.timeline.frameRate = cloneJson(value);
    }
    return { ok: true };
  });
}

export function replaceCommandObject(commandId, nextCommand) {
  const { index } = findCommand(project.value, commandId);
  if (index < 0) return { ok: false, error: `Command not found: ${commandId}` };
  if (!isObject(nextCommand)) return { ok: false, error: 'Command JSON must be an object' };
  if (nextCommand.id !== commandId) return { ok: false, error: 'Command id cannot be changed here' };
  const path = ['commandLog'];
  return runProjectEdit('Edit command JSON', [path], (p) => {
    const cmd = p.commandLog.commands[index];
    if (!cmd) return { ok: false, error: 'Command not found' };
    const merged = { ...cloneJson(nextCommand) };
    // Preserve id and keep time/frame synchronized through the engine rule.
    merged.id = commandId;
    if (typeof merged.time === 'number') merged.frame = timeToFrame(p, merged.time);
    if (!Array.isArray(merged.dependencies)) merged.dependencies = [];
    merged.dependencies = [...new Set(merged.dependencies.filter((d) => typeof d === 'string' && d && d !== commandId))].sort();
    if (!isObject(merged.parameters)) merged.parameters = {};
    p.commandLog.commands[index] = merged;
    p.commandLog.commands.sort((a, b) => {
      if ((Number(a.time) || 0) !== (Number(b.time) || 0)) return (Number(a.time) || 0) - (Number(b.time) || 0);
      if ((Number(a.sequence) || 0) !== (Number(b.sequence) || 0)) return (Number(a.sequence) || 0) - (Number(b.sequence) || 0);
      return String(a.id).localeCompare(String(b.id));
    });
    return { ok: true };
  });
}

export function addSequenceAction() {
  return runProjectEdit('Add sequence', [['sequences'], ['activeSequence']], (p) => addSequence(p));
}

export function duplicateSequenceAction(seqIndex) {
  return runProjectEdit('Duplicate sequence', [['sequences'], ['activeSequence']], (p) => duplicateSequence(p, seqIndex));
}

export function removeSequenceAction(seqIndex) {
  return runProjectEdit('Remove sequence', [['sequences'], ['activeSequence']], (p) => removeSequence(p, seqIndex));
}

export function moveSequenceAction(seqIndex, newIndex) {
  return runProjectEdit('Move sequence', [['sequences'], ['activeSequence']], (p) => moveSequence(p, seqIndex, newIndex));
}

export function addTrackAction(seqIndex, propertyId) {
  const descriptor = propertyMetaById.value.get(propertyId);
  const path = ['sequences', seqIndex, 'tracks'];
  const result = runProjectEdit('Add animation track', [path], (p) => addTrack(p, seqIndex, propertyId, descriptor));
  if (result.ok) {
    const nodeId = `track:${seqIndex}:${result.index}`;
    navigateToNode(nodeId);
  }
  return result;
}

export function removeTrackAction(seqIndex, trackIndex) {
  const path = ['sequences', seqIndex, 'tracks'];
  return runProjectEdit('Remove animation track', [path], (p) => removeTrack(p, seqIndex, trackIndex));
}

export function setTrackField(seqIndex, trackIndex, field, value) {
  const path = ['sequences', seqIndex, 'tracks', trackIndex];
  return runProjectEdit(`Edit track ${field}`, [path], (p) => {
    const track = p.sequences?.[seqIndex]?.tracks?.[trackIndex];
    if (!track) return { ok: false, error: 'Track not found' };
    if (!Array.isArray(track.keyframes)) track.keyframes = [];
    if (!Array.isArray(track.modifiers)) track.modifiers = [];
    if (!Array.isArray(track.constraints)) track.constraints = [];
    track[field] = cloneJson(value);
    return { ok: true };
  });
}

export function addModifierAction(seqIndex, trackIndex) {
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'modifiers'];
  return runProjectEdit('Add modifier', [path], (p) => addModifier(p, seqIndex, trackIndex));
}

export function removeModifierAction(seqIndex, trackIndex, modIndex) {
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'modifiers'];
  return runProjectEdit('Remove modifier', [path], (p) => removeModifier(p, seqIndex, trackIndex, modIndex));
}

export function moveModifierAction(seqIndex, trackIndex, modIndex, newIndex) {
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'modifiers'];
  return runProjectEdit('Reorder modifier', [path], (p) => moveModifier(p, seqIndex, trackIndex, modIndex, newIndex));
}

export function setModifierField(seqIndex, trackIndex, modIndex, field, value) {
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'modifiers', modIndex];
  return runProjectEdit(`Edit modifier ${field}`, [path], (p) => {
    const mod = p.sequences?.[seqIndex]?.tracks?.[trackIndex]?.modifiers?.[modIndex];
    if (!mod) return { ok: false, error: 'Modifier not found' };
    mod[field] = cloneJson(value);
    return { ok: true };
  });
}

export function addConstraintAction(seqIndex, trackIndex) {
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'constraints'];
  return runProjectEdit('Add constraint', [path], (p) => addConstraint(p, seqIndex, trackIndex));
}

export function removeConstraintAction(seqIndex, trackIndex, constraintIndex) {
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'constraints'];
  return runProjectEdit('Remove constraint', [path], (p) => removeConstraint(p, seqIndex, trackIndex, constraintIndex));
}

export function setConstraintField(seqIndex, trackIndex, constraintIndex, field, value) {
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'constraints', constraintIndex];
  return runProjectEdit(`Edit constraint ${field}`, [path], (p) => {
    const c = p.sequences?.[seqIndex]?.tracks?.[trackIndex]?.constraints?.[constraintIndex];
    if (!c) return { ok: false, error: 'Constraint not found' };
    c[field] = cloneJson(value);
    return { ok: true };
  });
}

export function addKeyframeAction(seqIndex, trackIndex, timeSeconds, valueJson, interpolation = 'inherit') {
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'keyframes'];
  const result = runProjectEdit('Add keyframe', [path], (p) => addKeyframe(p, seqIndex, trackIndex, timeSeconds, valueJson, interpolation));
  if (result.ok) {
    const nodeId = `keyframe:${seqIndex}:${trackIndex}:${result.index}`;
    navigateToNode(nodeId);
  }
  return result;
}

export function removeKeyframeAction(seqIndex, trackIndex, keyIndex) {
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'keyframes'];
  return runProjectEdit('Remove keyframe', [path], (p) => removeKeyframe(p, seqIndex, trackIndex, keyIndex));
}

export function moveKeyframeAction(seqIndex, trackIndex, keyIndex, newTimeSeconds) {
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'keyframes'];
  const selectedBefore = selectedNodeIds.value[0] === `keyframe:${seqIndex}:${trackIndex}:${keyIndex}`;
  const result = runProjectEdit('Move keyframe', [path], (p) => moveKeyframe(p, seqIndex, trackIndex, keyIndex, newTimeSeconds));
  if (result.ok && selectedBefore) {
    selectedNodeIds.value = [`keyframe:${seqIndex}:${trackIndex}:${result.index}`];
  }
  return result;
}

export function duplicateKeyframeAction(seqIndex, trackIndex, keyIndex) {
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'keyframes'];
  const result = runProjectEdit('Duplicate keyframe', [path], (p) => duplicateKeyframe(p, seqIndex, trackIndex, keyIndex));
  if (result.ok) navigateToNode(`keyframe:${seqIndex}:${trackIndex}:${result.index}`);
  return result;
}

export function setKeyframeField(seqIndex, trackIndex, keyIndex, field, value) {
  if (field === 'time') return moveKeyframeAction(seqIndex, trackIndex, keyIndex, value);
  const path = ['sequences', seqIndex, 'tracks', trackIndex, 'keyframes', keyIndex];
  const result = runProjectEdit(`Edit keyframe ${field}`, [path], (p) => {
    const key = p.sequences?.[seqIndex]?.tracks?.[trackIndex]?.keyframes?.[keyIndex];
    if (!key) return { ok: false, error: 'Keyframe not found' };
    if (field === 'interpolation') key.interpolation = value || 'inherit';
    else if (field === 'components' || field === 'valueComponents') {
      setAnimationValueComponents(key.value, value);
    } else if (field === 'useCustomTangents') {
      key.useCustomTangents = !!value;
      if (key.useCustomTangents) {
        if (!key.inTangent) key.inTangent = cloneJson(key.value || makeAnimationValueJson('float', [0]));
        if (!key.outTangent) key.outTangent = cloneJson(key.value || makeAnimationValueJson('float', [0]));
      }
    } else if (field === 'inTangent' || field === 'outTangent') {
      if (!key[field]) key[field] = makeAnimationValueJson(key.value?.type || 'float', value);
      setAnimationValueComponents(key[field], value);
    } else if (field === 'bezierIn' || field === 'bezierOut') {
      key[field] = Array.isArray(value) ? value.map(Number).slice(0, 2) : [1 / 3, 1 / 3];
    } else {
      key[field] = cloneJson(value);
    }
    return { ok: true };
  });
  return result;
}

export function setKeyframeValueComponents(seqIndex, trackIndex, keyIndex, components) {
  return setKeyframeField(seqIndex, trackIndex, keyIndex, 'components', components);
}

// ── Timeline playhead / playback ───────────────────────────────────────────

export function setCurrentFrame(frame) {
  const clamped = Math.max(0, Math.min(totalFrames.value - 1, Math.round(Number(frame) || 0)));
  currentFrame.value = clamped;
}

export function setPlayheadTime(seconds) {
  if (!project.value) return;
  setCurrentFrame(timeToFrame(project.value, Math.max(0, Number(seconds) || 0)));
}

export function stepFrames(delta) {
  pausePlayback();
  setCurrentFrame(currentFrame.value + delta);
}

export function goToStart() { pausePlayback(); setCurrentFrame(0); }
export function goToEnd() { pausePlayback(); setCurrentFrame(totalFrames.value - 1); }

export function pausePlayback() {
  playing.value = false;
  if (playbackRaf) {
    cancelAnimationFrame(playbackRaf);
    playbackRaf = 0;
  }
}

export function play() {
  if (!project.value || playing.value) return;
  playing.value = true;
  playbackLastTime = performance.now();
  const tick = (now) => {
    if (!playing.value) return;
    const dt = Math.min(0.1, (now - playbackLastTime) / 1000);
    playbackLastTime = now;
    const nextTime = currentTimeSeconds.value + dt;
    const dur = timelineModel.value.duration;
    if (nextTime >= dur) {
      if (project.value.looping) setPlayheadTime(0);
      else { setCurrentFrame(totalFrames.value - 1); pausePlayback(); return; }
    } else {
      setCurrentFrame(timeToFrame(project.value, nextTime));
    }
    if (playing.value) playbackRaf = requestAnimationFrame(tick);
  };
  playbackRaf = requestAnimationFrame(tick);
}

export function togglePlayback() {
  if (playing.value) pausePlayback(); else play();
}

// ── Render integration ─────────────────────────────────────────────────────

async function validateForRender(projectSnapshot, path) {
  let response;
  try {
    response = await sendCommand({ cmd: 'animation.project.validate', project: projectSnapshot, path: path || '' });
  } catch (e) {
    return { ok: false, error: `validation request failed: ${e?.message || e}` };
  }
  if (!response || response.ok !== true) {
    return { ok: false, error: response?.error || 'validation request failed' };
  }
  if (project.value && path === projectPath.value) {
    validation.value = {
      ok: true, valid: response.valid === true, checked: true,
      errors: response.errors || [],
      warnings: response.warnings || [],
      commandErrors: response.commandErrors || {},
    };
    validationStale.value = false;
  }
  return response;
}

export async function startRender() {
  if (!project.value) return { ok: false, error: 'No project loaded' };
  if (!renderClient) {
    renderClient = new AnimationRenderClient({
      sendCommand,
      onUpdate: (snapshot) => { renderState.value = snapshot; },
    });
  }
  const snapshot = cloneJson(project.value);
  const result = await renderClient.start({
    project: snapshot,
    path: projectPath.value || '',
    validate: validateForRender,
  });
  if (result && result.ok === false && result.validation && result.validation.valid === false) {
    // Keep validation panel synchronized only when render-time validation
    // actually rejected the project (not when the render backend failed later).
    validation.value = {
      ok: true, valid: false, checked: true,
      errors: result.validation.errors || [],
      warnings: result.validation.warnings || [],
      commandErrors: result.validation.commandErrors || {},
    };
  }
  return result;
}

export async function cancelRender() {
  if (!renderClient) return { ok: false, error: 'no render client' };
  return renderClient.cancel();
}

export function resetRenderState() {
  if (renderClient) renderClient.reset();
  else renderState.value = initialRenderState();
}

export async function pollRenderOnce() {
  if (!renderClient) return null;
  return renderClient.pollOnce();
}

export function handleRenderVideoError(message) {
  if (renderClient) renderClient.handleVideoError(message);
  else renderState.value = { ...renderState.value, videoError: message || 'Video error' };
}

export function handleRenderVideoLoaded() {
  if (renderClient) renderClient.handleVideoLoaded();
  else renderState.value = { ...renderState.value, videoError: '' };
}

// For tests / diagnostics.
export function _getHistory() { return history; }
export function _getRenderClient() { return renderClient; }
export function _setRenderClientForTests(client) { renderClient = client; }
export function _getSocket() { return socket; }

export { serializeProject, parseProject, cloneJson, deepClone };
