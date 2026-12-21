<template>
  <Handle type="target" :position="Position.Left" id="in" class="graphed-handle hidden" />
  <div class="graphed-group" :class="{ collapsed: data.collapsed, selected }" :data-group-kind="data.groupKind || 'group'">
    <div class="graphed-group-head">
      <button
        class="graphed-group-toggle nodrag nopan"
        :title="data.collapsed ? 'Expand group' : 'Collapse group'"
        @click.stop="toggleGroup(id)"
      >{{ data.collapsed ? '▸' : '▾' }}</button>
      <span class="graphed-group-title" :title="data.label">{{ data.label }}</span>
      <span class="graphed-group-count">{{ data.childCount }}</span>
    </div>
    <div v-if="data.collapsed" class="graphed-group-collapsed-note">
      {{ data.childCount }} node(s) hidden — click ▸ to expand
    </div>
  </div>
  <Handle type="source" :position="Position.Right" id="out" class="graphed-handle hidden" />
</template>

<script setup>
import { Handle, Position } from '@vue-flow/core';
import { toggleGroup } from '../../animation/animationStore.js';

defineProps({
  id: { type: String, required: true },
  data: { type: Object, required: true },
  selected: { type: Boolean, default: false },
});
</script>
