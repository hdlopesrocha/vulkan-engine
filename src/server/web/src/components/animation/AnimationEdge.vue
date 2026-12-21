<template>
  <path
    :d="path"
    fill="none"
    :stroke="style.color"
    :stroke-width="selected ? style.width + 1 : style.width"
    :stroke-dasharray="style.dash || undefined"
    :marker-end="markerUrl"
    class="graphed-edge-line"
    :class="{ selected, semantic: data.semantic }"
  />
  <path
    :d="path"
    fill="none"
    stroke="transparent"
    stroke-width="14"
    class="graphed-edge-hit"
    @click.stop="selectEdge(id)"
  />
  <EdgeLabelRenderer v-if="showLabel">
    <div
      class="graphed-edge-label nodrag nopan"
      :class="[`kind-${data.kind}`, { selected }]"
      :style="labelStyle"
      @click.stop="selectEdge(id)"
    >
      <span class="graphed-edge-dot" :style="{ background: style.color }"></span>
      {{ labelText }}
    </div>
  </EdgeLabelRenderer>
</template>

<script setup>
import { computed } from 'vue';
import { BaseEdge, EdgeLabelRenderer, getBezierPath } from '@vue-flow/core';
import { edgeStyleFor } from '../../animation/nodeStyle.js';
import { selectEdge } from '../../animation/animationStore.js';

const props = defineProps({
  id: { type: String, required: true },
  sourceX: { type: Number, required: true },
  sourceY: { type: Number, required: true },
  targetX: { type: Number, required: true },
  targetY: { type: Number, required: true },
  sourcePosition: { type: String, default: undefined },
  targetPosition: { type: String, default: undefined },
  data: { type: Object, default: () => ({}) },
  selected: { type: Boolean, default: false },
});

const style = computed(() => edgeStyleFor(props.data?.kind));
const pathData = computed(() => getBezierPath({
  sourceX: props.sourceX,
  sourceY: props.sourceY,
  sourcePosition: props.sourcePosition,
  targetX: props.targetX,
  targetY: props.targetY,
  targetPosition: props.targetPosition,
}));
const path = computed(() => pathData.value[0]);
const labelX = computed(() => pathData.value[1]);
const labelY = computed(() => pathData.value[2]);

const markerUrl = computed(() => {
  if (props.data?.kind === 'dependency') return 'url(#graphed-arrow-dep)';
  if (props.data?.kind === 'target') return 'url(#graphed-arrow-target)';
  return '';
});
const labelText = computed(() => {
  const d = props.data || {};
  if (d.label) return d.label;
  if (d.kind === 'temporal') return '';
  if (d.kind === 'contains') return '';
  return d.kind || '';
});
const showLabel = computed(() => {
  const d = props.data || {};
  if (d.kind === 'temporal' || d.kind === 'contains' || d.kind === 'keyframe') return false;
  return !!labelText.value;
});
const labelStyle = computed(() => ({
  transform: `translate(-50%, -50%) translate(${labelX.value}px,${labelY.value}px)`,
}));
// BaseEdge is imported to keep the custom edge compatible with Vue Flow's
// edge wrapper structure and future marker support; the explicit path above
// provides independent styling per semantic edge kind.
void BaseEdge;
void props.id;
</script>
