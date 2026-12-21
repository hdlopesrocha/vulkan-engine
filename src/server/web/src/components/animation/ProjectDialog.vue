<template>
  <div v-if="open" class="graphed-modal-backdrop" @click.self="$emit('close')">
    <div class="graphed-modal" role="dialog" aria-modal="true" :aria-label="mode === 'save' ? 'Save animation project' : 'Open animation project'">
      <div class="graphed-modal-head">
        <h3>{{ mode === 'save' ? 'Save Animation Project' : 'Open Animation Project' }}</h3>
        <button class="graphed-btn ghost" @click="$emit('close')" aria-label="Close">✕</button>
      </div>
      <div class="graphed-modal-body">
        <div v-if="error" class="graphed-banner error">{{ error }}</div>
        <div class="graphed-field">
          <label class="graphed-field-label">
            {{ mode === 'save' ? 'Destination .vkanim path' : 'Project .vkanim path' }}
          </label>
          <div class="graphed-inline-add">
            <input v-model="pathInput" class="graphed-input" type="text"
              :placeholder="mode === 'save' ? 'assets/animations/my_animation.vkanim' : 'assets/animations/brick_wall_destruction.vkanim'"
              @keyup.enter="confirmPath" />
            <button class="graphed-btn primary" :disabled="!pathInput || busy" @click="confirmPath">
              {{ busy ? 'Working…' : (mode === 'save' ? 'Save' : 'Load') }}
            </button>
          </div>
          <div class="graphed-muted small">Paths are relative to the repository root ({{ projectRoot || 'project root' }}). Unknown .vkanim fields are preserved on save.</div>
        </div>

        <template v-if="mode !== 'save'">
          <div class="graphed-modal-actions">
            <button class="graphed-btn ghost" :disabled="busy" @click="reloadList">Refresh list</button>
            <button class="graphed-btn" :disabled="busy" @click="createNew">New Project</button>
          </div>
          <div class="graphed-project-list">
            <div v-if="!projects.length" class="graphed-muted">No .vkanim projects found under assets/animations (or legacy output/animations).</div>
            <button v-for="p in projects" :key="p.path" class="graphed-project-item"
              :class="{ selected: pathInput === p.path }" @click="selectProject(p)"
              @dblclick="openSelected">
              <span class="graphed-project-item-name">{{ p.name || p.path }}</span>
              <span class="graphed-project-item-path">{{ p.path }}</span>
              <span class="graphed-project-item-size">{{ formatSize(p.sizeBytes) }}</span>
            </button>
          </div>
        </template>
      </div>
    </div>
  </div>
</template>

<script setup>
import { ref, watch } from 'vue';
import {
  projects, projectRoot, projectPath, project, refreshProjects, openProject,
  newProject, saveProject, actionError, globalError,
} from '../../animation/animationStore.js';

const props = defineProps({
  open: { type: Boolean, default: false },
  mode: { type: String, default: 'open' },
});
const emit = defineEmits(['close', 'opened', 'saved']);

const pathInput = ref('');
const busy = ref(false);
const error = ref('');

watch(() => [props.open, props.mode], async ([open, mode]) => {
  if (!open) return;
  error.value = '';
  actionError.value = '';
  globalError.value = '';
  if (mode === 'save') {
    const base = projectPath.value || '';
    if (base) pathInput.value = base;
    else {
      const name = String(project.value?.name || 'untitled').trim().replace(/[^a-zA-Z0-9._-]+/g, '_').toLowerCase();
      pathInput.value = `assets/animations/${name || 'animation'}.vkanim`;
    }
  } else {
    pathInput.value = projectPath.value || '';
    try { await refreshProjects(); } catch (e) { error.value = `Cannot list projects: ${e?.message || e}`; }
  }
}, { immediate: true });

function formatSize(bytes) {
  const n = Number(bytes) || 0;
  if (n < 1024) return `${n} B`;
  if (n < 1024 * 1024) return `${(n / 1024).toFixed(1)} KiB`;
  return `${(n / (1024 * 1024)).toFixed(2)} MiB`;
}
function selectProject(p) {
  pathInput.value = p.path;
  error.value = '';
}
async function reloadList() {
  try { await refreshProjects(); } catch (e) { error.value = `Cannot list projects: ${e?.message || e}`; }
}
async function openSelected() {
  if (!pathInput.value || busy.value) return;
  busy.value = true;
  error.value = '';
  try {
    const ok = await openProject(pathInput.value);
    if (!ok) { error.value = globalError.value || `Failed to open ${pathInput.value}`; return; }
    emit('opened');
    emit('close');
  } catch (e) {
    error.value = e?.message || String(e);
  } finally {
    busy.value = false;
  }
}
async function confirmPath() {
  if (props.mode === 'save') {
    if (!pathInput.value || busy.value) return;
    busy.value = true;
    error.value = '';
    try {
      const ok = await saveProject(pathInput.value);
      if (!ok) { error.value = globalError.value || 'Save failed'; return; }
      emit('saved');
      emit('close');
    } catch (e) {
      error.value = e?.message || String(e);
    } finally {
      busy.value = false;
    }
  } else {
    await openSelected();
  }
}
async function createNew() {
  if (busy.value) return;
  busy.value = true;
  error.value = '';
  try {
    await newProject();
    emit('opened');
    emit('close');
  } finally {
    busy.value = false;
  }
}
</script>
