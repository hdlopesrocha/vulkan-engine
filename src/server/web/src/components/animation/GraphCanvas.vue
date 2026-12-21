<template>
  <div class="graphed-canvas" @dragover.prevent @drop="handleDrop">
    <svg class="graphed-edge-defs" width="0" height="0" aria-hidden="true">
      <defs>
        <marker id="graphed-arrow-dep" viewBox="0 0 10 10" refX="8" refY="5"
          markerWidth="7" markerHeight="7" orient="auto-start-reverse">
          <path d="M0,0 L10,5 L0,10 z" fill="#f59e0b" />
        </marker>
        <marker id="graphed-arrow-target" viewBox="0 0 10 10" refX="8" refY="5"
          markerWidth="6" markerHeight="6" orient="auto-start-reverse">
          <path d="M0,0 L10,5 L0,10 z" fill="#84cc16" />
        </marker>
      </defs>
    </svg>
    <VueFlow
      v-model:nodes="flowNodes"
      v-model:edges="flowEdges"
      :node-types="nodeTypes"
      :edge-types="edgeTypes"
      :auto-connect="false"
      :fit-view-on-init="false"
      :min-zoom="0.06"
      :max-zoom="2.8"
      :pan-on-drag="true"
      :zoom-on-scroll="true"
      :zoom-on-double-click="false"
      :selection-on-drag="false"
      :multi-selection-key-code="'Shift'"
      :default-viewport="{ zoom: 0.62, x: 60, y: 40 }"
      :delete-key-code="null"
      @connect="handleConnect"
      @node-click="handleNodeClick"
      @node-drag-stop="handleNodeDragStop"
      @edge-click="handleEdgeClick"
      @pane-click="handlePaneClick"
      @selection-end="handleSelectionEnd"
      @nodes-initialized="handleNodesInitialized"
    >
      <Background variant="dots" :gap="26" :size="1" color="#1e293b" />
      <MiniMap
        position="bottom-right"
        pannable
        zoomable
        :width="190"
        :height="126"
        :node-color="miniMapColor"
        mask-color="rgba(8, 12, 18, 0.78)"
        mask-stroke-color="#334155"
        :mask-stroke-width="1"
      />
      <div v-if="!project" class="graphed-canvas-empty">
        <div class="graphed-empty-card">
          <h3>No animation project loaded</h3>
          <p>Open an existing <code>.vkanim</code> project or create a new one to inspect its scene recipe, sequences, tracks, commands, brushes and render configuration.</p>
        </div>
      </div>
    </VueFlow>
    <div class="graphed-canvas-legend" v-if="project">
      <span class="graphed-legend-item"><i class="line dep"></i>explicit dependency</span>
      <span class="graphed-legend-item"><i class="line tmp"></i>temporal order</span>
      <span class="graphed-legend-item"><i class="line seq"></i>sequence region</span>
      <span class="graphed-legend-item"><i class="line brush"></i>brush lifecycle</span>
      <span class="graphed-legend-item"><i class="line target"></i>target link</span>
      <span class="graphed-legend-item graphed-canvas-counts">{{ visibleCount }} nodes · {{ visibleEdgeCount }} edges</span>
    </div>
  </div>
</template>

<script setup>
import {
  ref, computed, watch, onMounted, onUnmounted, nextTick, markRaw,
} from 'vue';
import { VueFlow, useVueFlow } from '@vue-flow/core';
import { Background } from '@vue-flow/background';
import { MiniMap } from '@vue-flow/minimap';
import AnimationNode from './AnimationNode.vue';
import AnimationGroupNode from './AnimationGroupNode.vue';
import AnimationEdge from './AnimationEdge.vue';
import {
  project, projectPath, selectedNodeIds, selectedEdgeId, layout, organization,
  graphModel, selectableGraph, layoutResult, graphNodeById,
  selectNode, selectNodes, selectEdge, clearSelection,
  setNodePositions, addCommandFromLibrary, addCommandDependency,
  removeSelectedDependency, deleteCommandById, removeKeyframeAction,
  nodeIssues, nodeValidationState, issuesByNode,
  searchQuery, focusRequest, graphActions, actionError,
} from '../../animation/animationStore.js';
import { nodeSize } from '../../animation/graphLayout.js';
import { styleForNode } from '../../animation/nodeStyle.js';

const nodeTypes = { editor: markRaw(AnimationNode), group: markRaw(AnimationGroupNode) };
const edgeTypes = { editor: markRaw(AnimationEdge) };

const flowNodes = ref([]);
const flowEdges = ref([]);
const visibleCount = computed(() => flowNodes.value.length);
const visibleEdgeCount = computed(() => flowEdges.value.length);

const {
  fitView: apiFitView,
  zoomIn: apiZoomIn,
  zoomOut: apiZoomOut,
  setCenter: apiSetCenter,
  getViewport: apiGetViewport,
  getSelectedNodes: apiGetSelectedNodes,
  findNode: apiFindNode,
  screenToFlowCoordinate,
} = useVueFlow();

let lastFittedProjectKey = '';
let pendingFit = false;
let pendingFitTimer = 0;
let actions = null;

const miniMapColor = (node) => {
  if (node.type === 'group') return '#1e293b';
  const style = styleForNode(node.data || {});
  return style?.color || '#475569';
};

const nodeTypesMap = computed(() => nodeTypes);
const edgeTypesMap = computed(() => edgeTypes);

function absoluteNodePosition(nodeId) {
  const graphNode = graphNodeById.value.get(nodeId);
  const pos = layoutResult.value.positions[nodeId] || { x: 0, y: 0 };
  if (graphNode?.parent) {
    const parentPos = layoutResult.value.positions[graphNode.parent] || { x: 0, y: 0 };
    return { x: parentPos.x + pos.x, y: parentPos.y + pos.y };
  }
  return { x: pos.x, y: pos.y };
}

function rebuildFlow() {
  const graph = selectableGraph.value;
  const selectedNodesSet = new Set(selectedNodeIds.value);
  const collapsed = layout.value.collapsed || {};
  const query = String(searchQuery.value || '').trim().toLowerCase();
  const hiddenIds = new Set();
  for (const node of graph.nodes) {
    if (node.kind !== 'group' && node.parent && collapsed[node.parent]) hiddenIds.add(node.id);
  }
  const visibleNodes = graph.nodes.filter((n) => !hiddenIds.has(n.id));
  const visibleIds = new Set(visibleNodes.map((n) => n.id));

  const newNodes = visibleNodes.map((node) => {
    const pos = layoutResult.value.positions[node.id] || { x: 0, y: 0 };
    const isGroup = node.kind === 'group';
    const size = isGroup
      ? (layoutResult.value.groupSizes[node.id] || { width: 320, height: 180 })
      : nodeSize(node);
    const isCollapsed = isGroup && !!collapsed[node.id];
    const issues = nodeIssues(node.id);
    const vState = nodeValidationState(node.id);
    let searchMatch = false;
    let searchDim = false;
    if (query) {
      const hay = [
        node.id, node.label, node.kind, node.data?.category, node.data?.commandType,
        node.data?.propertyId, node.data?.target, node.data?.summary, node.data?.brushId,
      ].filter(Boolean).join(' ').toLowerCase();
      searchMatch = hay.includes(query);
      searchDim = !searchMatch;
    }
    const flowNode = {
      id: node.id,
      type: isGroup ? 'group' : 'editor',
      position: { x: pos.x, y: pos.y },
      width: isCollapsed ? 300 : size.width,
      height: isCollapsed ? 48 : size.height,
      data: {
        ...node.data,
        kind: node.kind,
        label: node.label,
        issues,
        validationState: vState,
        collapsed: isCollapsed,
        searchMatch,
        searchDim,
      },
      draggable: true,
      selectable: true,
      connectable: node.kind === 'command',
      focusable: true,
      deletable: false,
      selected: selectedNodesSet.has(node.id),
      zIndex: isGroup ? -10 : (node.kind === 'brush' ? 1 : 2),
      class: `graphed-flow-node kind-${node.kind}${isGroup ? ' is-group' : ''}${isCollapsed ? ' is-collapsed' : ''}`,
      ...(node.parent ? { parentNode: node.parent, extent: 'parent' } : {}),
    };
    return flowNode;
  });

  const newEdges = graph.edges
    .filter((e) => visibleIds.has(e.source) && visibleIds.has(e.target))
    .map((edge) => ({
      id: edge.id,
      source: edge.source,
      target: edge.target,
      sourceHandle: 'out',
      targetHandle: 'in',
      type: 'editor',
      data: {
        kind: edge.kind,
        label: edge.label,
        semantic: edge.semantic,
        dependencySource: edge.dependencySource,
        dependencyTarget: edge.dependencyTarget,
      },
      selected: selectedEdgeId.value === edge.id,
      selectable: true,
      deletable: false,
      focusable: true,
      zIndex: edge.kind === 'dependency' ? 12 : 1,
      class: `graphed-flow-edge kind-${edge.kind}${selectedEdgeId.value === edge.id ? ' selected' : ''}`,
    }));
  flowNodes.value = newNodes;
  flowEdges.value = newEdges;
}

function syncSelectionFlags() {
  const nodeSet = new Set(selectedNodeIds.value);
  for (const n of flowNodes.value) {
    if (!!n.selected !== nodeSet.has(n.id)) n.selected = nodeSet.has(n.id);
  }
  for (const e of flowEdges.value) {
    if (!!e.selected !== (selectedEdgeId.value === e.id)) e.selected = selectedEdgeId.value === e.id;
  }
}

watch(
  [selectableGraph, selectedNodeIds, selectedEdgeId, searchQuery, issuesByNode],
  () => { rebuildFlow(); },
  { deep: true },
);

watch(selectedNodeIds, () => syncSelectionFlags(), { deep: true });
watch(selectedEdgeId, () => syncSelectionFlags());

function fitProjectView(duration = 0) {
  nextTick(() => {
    if (!flowNodes.value.length) return;
    try { apiFitView({ padding: 0.16, duration, maxZoom: 1.0 }); } catch (e) { /* ignore */ }
  });
}

function requestInitialFit() {
  pendingFit = true;
  clearTimeout(pendingFitTimer);
  pendingFitTimer = setTimeout(() => {
    if (!pendingFit) return;
    fitProjectView(0);
    pendingFit = false;
  }, 120);
}

watch(
  () => [project.value ? (project.value.name || '') : '', project.value?.scene?.path || '', organization.value, project.value ? projectPath.value : ''],
  () => {
    if (!project.value) return;
    const key = `${project.value?.name || ''}|${project.value?.scene?.path || ''}|${organization.value}|${projectPath.value}|${graphModel.value.nodes.length}`;
    if (key !== lastFittedProjectKey) {
      lastFittedProjectKey = key;
      requestInitialFit();
    }
  },
);

watch(focusRequest, (req) => {
  if (!req || !req.nodeId) return;
  nextTick(() => {
    const abs = absoluteNodePosition(req.nodeId);
    const graphNode = graphNodeById.value.get(req.nodeId);
    const size = graphNode?.kind === 'group'
      ? (layoutResult.value.groupSizes[req.nodeId] || { width: 320, height: 180 })
      : nodeSize(graphNode || {});
    const viewport = (() => { try { return apiGetViewport?.() || { zoom: 0.7 }; } catch (e) { return { zoom: 0.7 }; } })();
    const zoom = Math.max(0.65, Math.min(1.15, viewport?.zoom || 0.7));
    try {
      apiSetCenter(abs.x + size.width / 2, abs.y + size.height / 2, { zoom, duration: 240 });
    } catch (e) { /* ignore */ }
  });
});

function handleNodeClick({ node, event }) {
  if (!node) return;
  const additive = !!(event && (event.shiftKey || event.ctrlKey || event.metaKey));
  selectNode(node.id, additive);
}

function handleEdgeClick({ edge }) {
  if (edge) selectEdge(edge.id);
}

function handlePaneClick() {
  clearSelection();
}

function handleNodesInitialized() {
  if (pendingFit) {
    fitProjectView(0);
    pendingFit = false;
  }
}

function handleNodeDragStop(e) {
  const list = Array.isArray(e?.nodes) && e.nodes.length ? e.nodes : (e?.node ? [e.node] : []);
  const entries = [];
  for (const n of list) {
    if (!n || !n.position) continue;
    entries.push([n.id, { x: n.position.x, y: n.position.y }]);
  }
  if (entries.length) setNodePositions(entries);
}

function handleConnect(connection) {
  if (!connection || !connection.source || !connection.target) return;
  if (!connection.source.startsWith('command:') || !connection.target.startsWith('command:')) {
    actionError.value = 'Only command nodes can be connected with explicit dependencies';
    return;
  }
  const sourceId = connection.source.slice('command:'.length);
  const targetId = connection.target.slice('command:'.length);
  const result = addCommandDependency(sourceId, targetId);
  if (result && result.ok === false) actionError.value = result.error || 'Dependency rejected';
}

function handleSelectionEnd() {
  const selected = (() => {
    try {
      const raw = apiGetSelectedNodes;
      const list = raw && typeof raw === 'object' && 'value' in raw ? raw.value : raw;
      return Array.isArray(list) ? list : [];
    } catch (e) { return []; }
  })();
  if (selected.length) {
    selectNodes(selected.map((n) => n.id));
  }
}

function handleDrop(ev) {
  const type = ev.dataTransfer?.getData('application/x-vulkan-command') ||
    ev.dataTransfer?.getData('text/plain');
  if (type) {
    addCommandFromLibrary(type);
    ev.preventDefault();
  }
}

function handleKeyDown(ev) {
  const t = (ev.target && ev.target.tagName) || '';
  if (t === 'INPUT' || t === 'TEXTAREA' || t === 'SELECT' || ev.target?.isContentEditable) return;
  if (ev.key === 'Escape') { clearSelection(); return; }
  if (ev.key === 'Delete' || ev.key === 'Backspace') {
    if (selectedEdge.value) {
      ev.preventDefault();
      const result = removeSelectedDependency(selectedEdge.value);
      if (result && result.ok === false) actionError.value = result.error || '';
      return;
    }
    if (selectedNodeIds.value.length === 1) {
      const node = graphNodeById.value.get(selectedNodeIds.value[0]);
      if (!node) return;
      if (node.kind === 'command') {
        ev.preventDefault();
        const res = deleteCommandById(node.data.commandId);
        if (res && res.ok === false) actionError.value = res.error || '';
      } else if (node.kind === 'keyframe') {
        ev.preventDefault();
        const res = removeKeyframeAction(node.data.sequenceIndex, node.data.trackIndex, node.data.keyframeIndex);
        if (res && res.ok === false) actionError.value = res.error || '';
      }
    }
  }
}

onMounted(() => {
  rebuildFlow();
  actions = {
    fitView: () => nextTick(() => apiFitView({ padding: 0.16, duration: 180, maxZoom: 1.0 })),
    zoomIn: () => apiZoomIn({ duration: 140 }),
    zoomOut: () => apiZoomOut({ duration: 140 }),
    zoomToSelection: () => {
      const ids = selectedNodeIds.value;
      if (!ids.length) { nextTick(() => apiFitView({ padding: 0.16, duration: 180, maxZoom: 1.0 })); return; }
      try {
        if (typeof apiFindNode === 'function') {
          nextTick(() => apiFitView({ nodes: ids, padding: 0.32, duration: 200, maxZoom: 1.2 }));
        } else {
          nextTick(() => apiFitView({ padding: 0.16, duration: 180 }));
        }
      } catch (e) { /* ignore */ }
    },
    focusNode: (nodeId) => {
      nextTick(() => {
        const abs = absoluteNodePosition(nodeId);
        const vp = (() => { try { return apiGetViewport?.() || { zoom: 0.7 }; } catch (e) { return { zoom: 0.7 }; } })();
        const zoom = Math.max(0.65, Math.min(1.15, vp?.zoom || 0.7));
        try { apiSetCenter(abs.x + 120, abs.y + 60, { zoom, duration: 220 }); } catch (e) { /* ignore */ }
      });
    },
  };
  graphActions.value = actions;
  window.addEventListener('keydown', handleKeyDown);
});

onUnmounted(() => {
  clearTimeout(pendingFitTimer);
  window.removeEventListener('keydown', handleKeyDown);
  if (graphActions.value === actions) graphActions.value = null;
});

// Keeps the linter aware that screenToFlowCoordinate is available for future
// drop-position placement; the current drop adds a command at the playhead.
void screenToFlowCoordinate;
void nodeTypesMap;
void edgeTypesMap;
</script>
