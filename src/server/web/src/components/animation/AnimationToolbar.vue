<template>
  <header class="graphed-toolbar">
    <div class="graphed-tb-group">
      <button class="graphed-btn ghost graphed-back" title="Back to the 3D chunk viewer" @click="$emit('back')">◀ 3D Viewer</button>
      <span class="graphed-brand">Animation Graph</span>
      <span class="graphed-conn-dot" :class="connectionStatus" :title="`WebSocket: ${connectionStatus} ${connectionError}`"></span>
    </div>

    <div class="graphed-tb-group project">
      <input v-if="project" class="graphed-project-name" :value="project.name || ''"
        title="Project name" @change="onRename" aria-label="Project name" />
      <span v-else class="graphed-muted">No project loaded</span>
      <span v-if="dirty" class="graphed-dirty" title="Unsaved project edits">● unsaved</span>
      <span v-else-if="project" class="graphed-muted small">{{ projectPath || 'unsaved' }}</span>
      <button class="graphed-btn" @click="$emit('open-project')">Open</button>
      <button class="graphed-btn" @click="onNew" title="Create a new empty v2 animation project">New</button>
      <button class="graphed-btn primary" :disabled="!project || saving" @click="onSave" title="Validate and save the current .vkanim project">
        {{ saving ? 'Saving…' : 'Save' }}
      </button>
      <button class="graphed-btn ghost" :disabled="!project" @click="$emit('save-as')" title="Save to a new path">Save As</button>
    </div>

    <div class="graphed-tb-group">
      <button class="graphed-btn ghost" :disabled="!canUndo" :title="canUndo ? `Undo: ${undoLabel}` : 'Nothing to undo'" @click="undo">↶ Undo</button>
      <button class="graphed-btn ghost" :disabled="!canRedo" :title="canRedo ? `Redo: ${redoLabel}` : 'Nothing to redo'" @click="redo">↷ Redo</button>
      <button class="graphed-validation-pill" :class="validationClass" :title="validationTitle" @click="$emit('show-validation')">
        <span class="graphed-val-dot"></span>
        <span>{{ validationLabel }}</span>
        <span v-if="errorCount" class="graphed-val-count err">{{ errorCount }}E</span>
        <span v-if="warningCount" class="graphed-val-count warn">{{ warningCount }}W</span>
      </button>
    </div>

    <div class="graphed-tb-group playback" v-if="project">
      <button class="graphed-btn icon" title="Go to start" @click="goToStart">⏮</button>
      <button class="graphed-btn icon" title="Previous frame" @click="stepFrames(-1)">◀</button>
      <button class="graphed-btn icon play" :title="playing ? 'Pause preview' : 'Play preview'" @click="togglePlayback">
        {{ playing ? '⏸' : '▶' }}
      </button>
      <button class="graphed-btn icon" title="Next frame" @click="stepFrames(1)">▶</button>
      <button class="graphed-btn icon" title="Go to end" @click="goToEnd">⏭</button>
      <span class="graphed-time-display" :title="`Frame ${currentFrame} of ${totalFrames - 1} · ${fpsLabel} FPS`">
        <b>{{ fmtTime(currentTimeSeconds, 2) }}s</b>
        <small>f {{ currentFrame }} / {{ Math.max(0, totalFrames - 1) }}</small>
      </span>
      <span class="graphed-pill">{{ fpsLabel }} FPS</span>
    </div>

    <div class="graphed-tb-group">
      <button class="graphed-btn icon" title="Zoom out graph" @click="zoomOut">−</button>
      <button class="graphed-btn icon" title="Zoom in graph" @click="zoomIn">+</button>
      <button class="graphed-btn ghost" title="Fit graph to content" @click="fitView">Fit</button>
      <button class="graphed-btn ghost" title="Zoom to selected nodes" @click="zoomToSelection">Selection</button>
      <select class="graphed-tb-select" :value="organization" title="Graph organization"
        @change="organization = $event.target.value">
        <option value="category">Organize: Category</option>
        <option value="sequence">Organize: Sequence</option>
        <option value="brush">Organize: Brush</option>
        <option value="target">Organize: Target</option>
        <option value="temporal">Organize: Temporal</option>
      </select>
      <button class="graphed-btn ghost" title="Automatically arrange node positions" @click="onAutoLayout">Auto Layout</button>
      <button class="graphed-btn ghost" title="Collapse all graph groups" @click="setAllGroupsCollapsed(true)">Collapse</button>
      <button class="graphed-btn ghost" title="Expand all graph groups" @click="setAllGroupsCollapsed(false)">Expand</button>
      <label class="graphed-check" title="Show derived temporal ordering edges">
        <input type="checkbox" v-model="showTemporalEdges" /> temporal
      </label>
      <input v-model="searchQuery" type="search" class="graphed-search" placeholder="Search nodes…"
        aria-label="Search graph nodes" />
    </div>

    <div class="graphed-tb-group end">
      <button class="graphed-btn primary render-btn" :disabled="!project || renderActive" @click="$emit('render')"
        :title="renderActive ? 'Render in progress' : 'Validate project and render using the existing offline pipeline'">
        {{ renderActive ? 'Rendering…' : 'Render' }}
      </button>
      <button class="graphed-btn" :class="{ accent: renderState.videoAvailable }" @click="$emit('show-render')"
        :title="renderState.videoAvailable ? 'Play/download rendered video' : 'Open render status and video panel'">
        {{ renderState.videoAvailable ? 'Video ✓' : 'Render Panel' }}
      </button>
    </div>
  </header>
</template>

<script setup>
import { ref, computed } from 'vue';
import {
  project, projectPath, dirty, connectionStatus, connectionError,
  organization, searchQuery, showTemporalEdges, validation, validating,
  validationStale, currentTimeSeconds, currentFrame, totalFrames, playing,
  canUndo, canRedo, undoLabel, redoLabel, renderState,
  setProjectName, newProject, saveProject, undo, redo,
  goToStart, goToEnd, stepFrames, togglePlayback,
  zoomIn, zoomOut, fitView, zoomToSelection, autoLayoutGraph,
  setAllGroupsCollapsed, actionError, globalError,
} from '../../animation/animationStore.js';

defineEmits(['back', 'open-project', 'save-as', 'show-validation', 'render', 'show-render']);

const saving = ref(false);

const fpsLabel = computed(() => {
  if (!project.value) return '30';
  const n = Number(project.value.frameRate?.numerator ?? 30);
  const d = Number(project.value.frameRate?.denominator ?? 1);
  return d === 1 ? String(n) : `${n}/${d}`;
});
const errorCount = computed(() => validation.value.errors?.length || 0);
const warningCount = computed(() => validation.value.warnings?.length || 0);
const renderActive = computed(() => renderState.value.status === 'rendering' || renderState.value.status === 'encoding' ||
  renderState.value.status === 'starting' || renderState.value.status === 'validating');
const validationClass = computed(() => {
  if (validating.value || validationStale.value) return 'checking';
  if (validation.value.ok === false) return 'unreachable';
  if (validation.value.valid === false || errorCount.value > 0) return 'invalid';
  if (warningCount.value > 0) return 'warning';
  return 'valid';
});
const validationLabel = computed(() => {
  if (!project.value) return 'No project';
  if (validating.value || validationStale.value) return 'Validating…';
  if (validation.value.ok === false) return 'Validation unavailable';
  if (validation.value.valid === false || errorCount.value > 0) return `Invalid (${errorCount.value})`;
  if (warningCount.value > 0) return `Valid · ${warningCount.value} warning(s)`;
  return 'Valid';
});
const validationTitle = computed(() => {
  const parts = [];
  if (errorCount.value) parts.push(`${errorCount.value} error(s)`);
  if (warningCount.value) parts.push(`${warningCount.value} warning(s)`);
  if (actionError.value) parts.push(actionError.value);
  if (globalError.value) parts.push(globalError.value);
  return parts.join(' · ') || 'Engine validation status (click to open validation panel)';
});

function fmtTime(s, digits = 2) {
  const n = Number(s);
  return Number.isFinite(n) ? n.toFixed(digits) : '0.00';
}

function onRename(ev) {
  const result = setProjectName(ev.target.value);
  if (result && result.ok === false) actionError.value = result.error || '';
}
async function onNew() {
  actionError.value = '';
  await newProject();
}
async function onSave() {
  if (!project.value || saving.value) return;
  saving.value = true;
  actionError.value = '';
  try {
    const ok = await saveProject(projectPath.value);
    if (!ok && globalError.value) actionError.value = globalError.value;
  } finally {
    saving.value = false;
  }
}
function onAutoLayout() {
  autoLayoutGraph();
  fitView();
}
</script>
