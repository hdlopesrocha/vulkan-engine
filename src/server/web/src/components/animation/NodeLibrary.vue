<template>
  <aside class="graphed-library">
    <div class="graphed-panel-head">
      <span>Node Library</span>
      <span class="graphed-pill">{{ filteredCommands.length }}</span>
    </div>
    <div class="graphed-library-search">
      <input v-model="query" type="search" placeholder="Search commands or properties…" aria-label="Search node library" />
    </div>
    <div class="graphed-library-scroll">
      <div v-if="!registryLoaded" class="graphed-muted">Loading command registry…</div>
      <template v-else>
        <div v-for="cat in categories" :key="cat" class="graphed-library-cat">
          <div class="graphed-library-cat-head">
            <span class="graphed-cat-dot" :style="{ background: catStyle(cat).color }"></span>
            <span>{{ cat }}</span>
            <span class="graphed-pill">{{ commandsByCategory[cat].length }}</span>
          </div>
          <button
            v-for="cmd in commandsByCategory[cat]"
            :key="cmd.type"
            class="graphed-library-item"
            draggable="true"
            :title="cmd.description || `Add ${cmd.type} at the current frame`"
            @click="addCommand(cmd.type)"
            @dragstart="onDragStart($event, cmd.type)"
          >
            <span class="graphed-library-icon" :style="{ color: catStyle(cat).color, borderColor: catStyle(cat).color }">{{ catStyle(cat).icon }}</span>
            <span class="graphed-library-text">
              <b>{{ cmd.displayName || cmd.type }}</b>
              <small>{{ cmd.type }} · v{{ cmd.schemaVersion ?? 1 }}{{ cmd.reversible === false ? ' · non-reversible' : '' }}</small>
            </span>
          </button>
        </div>
        <details class="graphed-library-tracks" open>
          <summary>
            <span class="graphed-cat-dot" style="background:#2dd4bf"></span>
            Animation Tracks
            <span class="graphed-pill">{{ filteredProperties.length }}</span>
          </summary>
          <div class="graphed-library-hint">
            Add a property track to the active sequence ({{ activeSequenceLabel }}).
          </div>
          <button
            v-for="prop in filteredProperties"
            :key="prop.id"
            class="graphed-library-item track"
            :title="prop.note || `Add track ${prop.id} (${prop.valueType})`"
            @click="addTrack(prop.id)"
          >
            <span class="graphed-library-icon track">TRK</span>
            <span class="graphed-library-text">
              <b>{{ prop.displayName || prop.id }}</b>
              <small>{{ prop.id }} · {{ prop.valueType }} · {{ prop.category }}</small>
            </span>
          </button>
        </details>
        <div v-if="!filteredCommands.length && !filteredProperties.length" class="graphed-muted">
          No registry command or property matches “{{ query }}”.
        </div>
      </template>
    </div>
  </aside>
</template>

<script setup>
import { ref, computed } from 'vue';
import {
  registry, registryLoaded, project, commandMetaByType,
  addCommandFromLibrary, addTrackAction, actionError,
} from '../../animation/animationStore.js';
import { CATEGORY_STYLE } from '../../animation/nodeStyle.js';

const query = ref('');

function catStyle(cat) {
  return CATEGORY_STYLE[cat] || CATEGORY_STYLE.Unknown;
}

const filteredCommands = computed(() => {
  const q = query.value.trim().toLowerCase();
  const list = registry.value.commands || [];
  if (!q) return list;
  return list.filter((c) => `${c.type} ${c.displayName || ''} ${c.category || ''}`.toLowerCase().includes(q));
});

const categories = computed(() => {
  const present = new Set(filteredCommands.value.map((c) => c.category || 'Unknown'));
  const order = (registry.value.categories || []).filter((c) => present.has(c));
  for (const c of present) if (!order.includes(c)) order.push(c);
  return order;
});

const commandsByCategory = computed(() => {
  const map = {};
  for (const cat of categories.value) map[cat] = [];
  for (const cmd of filteredCommands.value) {
    const cat = cmd.category || 'Unknown';
    if (!map[cat]) map[cat] = [];
    map[cat].push(cmd);
  }
  return map;
});

const filteredProperties = computed(() => {
  const q = query.value.trim().toLowerCase();
  const list = registry.value.properties || [];
  if (!q) return list;
  return list.filter((p) => `${p.id} ${p.displayName || ''} ${p.category || ''}`.toLowerCase().includes(q));
});

const activeSequenceLabel = computed(() => {
  const idx = Number(project.value?.activeSequence) || 0;
  const seq = project.value?.sequences?.[idx];
  return seq?.name || `Sequence ${idx + 1}`;
});

function addCommand(type) {
  actionError.value = '';
  const result = addCommandFromLibrary(type);
  if (result && result.ok === false) actionError.value = result.error || 'Could not add command';
}

function onDragStart(ev, type) {
  ev.dataTransfer.effectAllowed = 'copy';
  ev.dataTransfer.setData('application/x-vulkan-command', type);
  ev.dataTransfer.setData('text/plain', type);
}

function addTrack(propertyId) {
  actionError.value = '';
  const idx = Number(project.value?.activeSequence) || 0;
  const result = addTrackAction(idx, propertyId);
  if (result && result.ok === false) actionError.value = result.error || 'Could not add track';
}

void commandMetaByType;
</script>
