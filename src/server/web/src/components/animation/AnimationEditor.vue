<template>
  <div class="graphed-root">
    <AnimationToolbar
      @back="$emit('back')"
      @open-project="openDialog('open')"
      @save-as="openDialog('save')"
      @show-validation="focusValidation"
      @render="onRender"
      @show-render="renderOpen = true"
    />
    <div v-if="connectionStatus !== 'connected'" class="graphed-banner connection">
      <span>Animation server connection: <b>{{ connectionStatus }}</b> — {{ connectionError || 'reconnecting…' }}</span>
      <button class="graphed-btn" @click="reconnectEditor">Reconnect</button>
    </div>
    <div v-if="globalError" class="graphed-banner error global">
      <span>{{ globalError }}</span>
      <button class="graphed-btn ghost" @click="globalError = ''">Dismiss</button>
      <button class="graphed-btn" @click="retryInit">Retry</button>
    </div>
    <div class="graphed-main">
      <NodeLibrary />
      <div class="graphed-center">
        <div class="graphed-canvas-wrap">
          <GraphCanvas />
        </div>
        <AnimationTimeline />
      </div>
      <div class="graphed-right">
        <AnimationInspector />
        <GraphValidationPanel />
      </div>
    </div>
    <ProjectDialog
      :open="dialogOpen"
      :mode="dialogMode"
      @close="dialogOpen = false"
      @opened="onProjectOpened"
      @saved="onProjectSaved"
    />
    <RenderPanel :open="renderOpen" @close="renderOpen = false" @show-validation="onShowValidationFromRender" />
  </div>
</template>

<script setup>
import { ref, onMounted, onUnmounted } from 'vue';
import AnimationToolbar from './AnimationToolbar.vue';
import NodeLibrary from './NodeLibrary.vue';
import GraphCanvas from './GraphCanvas.vue';
import AnimationTimeline from './AnimationTimeline.vue';
import AnimationInspector from './AnimationInspector.vue';
import GraphValidationPanel from './GraphValidationPanel.vue';
import ProjectDialog from './ProjectDialog.vue';
import RenderPanel from './RenderPanel.vue';
import {
  initEditor, resetEditorInit, reconnectEditor, pausePlayback, undo, redo,
  startRender, validation, project, projectPath, graphModel, renderState,
  connectionStatus, connectionError, globalError, selectedNodeIds, selectedEdgeId,
  organization, layout, dirty, validating, validationStale, actionError,
} from '../../animation/animationStore.js';

defineEmits(['back']);

const dialogOpen = ref(false);
const dialogMode = ref('open');
const renderOpen = ref(false);

function openDialog(mode) {
  dialogMode.value = mode;
  dialogOpen.value = true;
}
function onProjectOpened() {
  actionError.value = '';
}
function onProjectSaved() {
  actionError.value = '';
}
function focusValidation() {
  const el = document.querySelector('.graphed-validation-panel');
  if (el?.scrollIntoView) el.scrollIntoView({ block: 'nearest' });
}
async function onRender() {
  renderOpen.value = true;
  await startRender();
}
function onShowValidationFromRender() {
  renderOpen.value = false;
  focusValidation();
}
async function retryInit() {
  globalError.value = '';
  resetEditorInit();
  await initEditor();
}

function handleKeyDown(ev) {
  const t = (ev.target && ev.target.tagName) || '';
  if (t === 'INPUT' || t === 'TEXTAREA' || t === 'SELECT' || ev.target?.isContentEditable) return;
  const mod = ev.ctrlKey || ev.metaKey;
  if (!mod) return;
  const key = ev.key.toLowerCase();
  if (key === 'z' && !ev.shiftKey) {
    ev.preventDefault();
    undo();
  } else if ((key === 'z' && ev.shiftKey) || key === 'y') {
    ev.preventDefault();
    redo();
  }
}

let hooked = false;
function installTestHook() {
  window.__animationGraph = () => ({
    projectLoaded: !!project.value,
    projectPath: projectPath.value,
    projectName: project.value?.name || '',
    nodeCount: graphModel.value.nodes.length,
    edgeCount: graphModel.value.edges.length,
    selectedNodeIds: [...selectedNodeIds.value],
    selectedEdgeId: selectedEdgeId.value,
    organization: organization.value,
    layoutPositions: Object.keys(layout.value.positions || {}).length,
    dirty: dirty.value,
    validating: validating.value,
    validationStale: validationStale.value,
    valid: validation.value.valid,
    validationErrors: validation.value.errors?.length || 0,
    validationWarnings: validation.value.warnings?.length || 0,
    renderStatus: renderState.value.status,
    renderJobId: renderState.value.jobId,
    videoAvailable: renderState.value.videoAvailable,
    videoUrl: renderState.value.videoUrl,
  });
  hooked = true;
}

onMounted(() => {
  installTestHook();
  window.addEventListener('keydown', handleKeyDown);
  initEditor();
});

onUnmounted(() => {
  window.removeEventListener('keydown', handleKeyDown);
  pausePlayback();
  if (hooked && window.__animationGraph) {
    try { delete window.__animationGraph; } catch (e) { window.__animationGraph = undefined; }
  }
});
</script>
