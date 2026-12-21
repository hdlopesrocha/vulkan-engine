<template>
  <Handle
    type="target" :position="Position.Left" id="in"
    class="graphed-handle" :class="{ hidden: data.kind !== 'command' }"
  />
  <div
    class="graphed-node"
    :class="[
      `graphed-node-${data.kind}`,
      data.validationState === 'error' ? 'has-error' : '',
      data.validationState === 'warning' ? 'has-warning' : '',
      data.enabled === false ? 'is-disabled' : '',
      data.searchDim ? 'search-dim' : '',
      data.searchMatch ? 'search-match' : '',
      selected ? 'is-selected' : '',
    ]"
    :style="{ '--node-accent': style.color, '--node-bg': style.bg }"
    :title="data.summary"
  >
    <div class="graphed-node-head">
      <span class="graphed-node-icon" aria-hidden="true">{{ style.icon }}</span>
      <span class="graphed-node-kind">{{ style.short }}</span>
      <span v-if="data.category && data.kind === 'command'" class="graphed-node-cat">{{ data.category }}</span>
      <span class="graphed-node-spacer"></span>
      <span v-if="data.validationState === 'error'" class="graphed-node-state error" title="Validation error">!</span>
      <span v-else-if="data.validationState === 'warning'" class="graphed-node-state warn" title="Validation warning">!</span>
      <span v-if="data.enabled === false" class="graphed-node-state off" title="Disabled">off</span>
    </div>
    <div class="graphed-node-title" :title="data.label">{{ data.label }}</div>
    <div class="graphed-node-sub" :title="subtitle">{{ subtitle }}</div>
    <div class="graphed-node-meta">
      <template v-if="data.kind === 'command'">
        <span class="graphed-chip">t {{ fmtTime(data.time) }}s</span>
        <span class="graphed-chip">f {{ data.frame }}</span>
        <span class="graphed-chip">#{{ data.sequenceOrdinal }}</span>
        <span v-if="data.brushRole" class="graphed-chip brush">{{ data.brushRole }}</span>
        <span v-if="data.target" class="graphed-chip target">{{ data.target }}</span>
      </template>
      <template v-else-if="data.kind === 'keyframe'">
        <span class="graphed-chip">t {{ fmtTime(data.timeLocal, 3) }}s</span>
        <span class="graphed-chip">{{ data.summary }}</span>
      </template>
      <template v-else>
        <span class="graphed-chip">{{ data.summary }}</span>
      </template>
    </div>
    <div v-if="data.validationState !== 'ok' && issues.length" class="graphed-node-error">
      {{ issues[0].message }}
    </div>
  </div>
  <Handle
    type="source" :position="Position.Right" id="out"
    class="graphed-handle" :class="{ hidden: data.kind !== 'command' }"
  />
</template>

<script setup>
import { computed } from 'vue';
import { Handle, Position } from '@vue-flow/core';
import { styleForNode, formatTime } from '../../animation/nodeStyle.js';

const props = defineProps({
  id: { type: String, required: true },
  data: { type: Object, required: true },
  selected: { type: Boolean, default: false },
});

const style = computed(() => styleForNode({ kind: props.data.kind, data: props.data }));
const issues = computed(() => props.data.issues || []);
const subtitle = computed(() => {
  const d = props.data;
  if (d.kind === 'command') {
    return d.description || d.commandType || '';
  }
  if (d.kind === 'keyframe') {
    return `${d.timeLocal?.toFixed?.(3) ?? d.timeLocal}s · ${d.summary || ''}`;
  }
  return d.summary || d.category || '';
});
const fmtTime = formatTime;
</script>
