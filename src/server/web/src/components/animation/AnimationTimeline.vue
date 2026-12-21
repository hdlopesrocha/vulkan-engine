<template>
  <section class="graphed-timeline">
    <div class="graphed-timeline-head">
      <div class="graphed-timeline-title">
        <b>Timeline</b>
        <span class="graphed-pill">{{ fmtTime(currentTimeSeconds) }}s · frame {{ currentFrame }}</span>
        <span class="graphed-muted">/ {{ fmtTime(duration) }}s · {{ totalFrames }} frames @ {{ fpsLabel }} FPS</span>
        <span v-if="dragPreviewText" class="graphed-pill accent">{{ dragPreviewText }}</span>
      </div>
      <div class="graphed-timeline-controls">
        <label class="graphed-check" title="Snap command and keyframe drags to project frames">
          <input type="checkbox" v-model="snapFrames" /> snap frames
        </label>
        <button class="graphed-btn ghost" title="Zoom timeline out" @click="setZoom(pxPerSecond / 1.25)">−</button>
        <input class="graphed-timeline-zoom" type="number" min="4" max="500" step="4"
          :value="Math.round(pxPerSecond)" @change="setZoom(Number($event.target.value) || 80)" title="Pixels per second" />
        <span class="graphed-muted">px/s</span>
        <button class="graphed-btn ghost" title="Zoom timeline in" @click="setZoom(pxPerSecond * 1.25)">+</button>
        <button class="graphed-btn ghost" title="Fit timeline zoom to the visible width" @click="zoomToFit">fit</button>
      </div>
    </div>
    <div v-if="!project" class="graphed-muted graphed-timeline-empty">No project loaded.</div>
    <div v-else ref="scrollEl" class="graphed-timeline-scroll">
      <div class="graphed-timeline-content" :style="{ width: `${labelWidth + timelineWidth}px` }">
        <div class="graphed-timeline-ruler-row">
          <div class="graphed-timeline-label sticky">Time / Frames</div>
          <div ref="rulerEl" class="graphed-timeline-ruler" :style="{ width: `${timelineWidth}px` }"
            @pointerdown="beginScrub">
            <div v-for="t in frameTicks" :key="`f${t.frame}`" class="graphed-tick minor"
              :style="{ left: `${t.time * pxPerSecond}px` }"></div>
            <div v-for="t in majorTicks" :key="`m${t.time}`" class="graphed-tick major"
              :style="{ left: `${t.time * pxPerSecond}px` }">
              <span class="graphed-tick-label">{{ t.label }}</span>
            </div>
          </div>
        </div>

        <!-- Sequence bars -->
        <div class="graphed-timeline-row">
          <div class="graphed-timeline-label sticky">Sequences</div>
          <div class="graphed-timeline-lane" :style="{ width: `${timelineWidth}px` }">
            <div v-for="seq in seqRows" :key="seq.index" class="graphed-seq-bar"
              :class="{ selected: isSelected(`sequence:${seq.index}`) }"
              :style="{ left: `${seq.start * pxPerSecond}px`, width: `${Math.max(4, seq.duration * pxPerSecond)}px` }"
              :title="`${seq.name} · ${seq.duration.toFixed(2)}s @ ${seq.start.toFixed(2)}s${seq.overlapToNext ? ` · crossfade overlap ${seq.overlapToNext.toFixed(2)}s` : ''}`"
              @click.stop="navigateToNode(`sequence:${seq.index}`)">
              <span class="graphed-seq-name">{{ seq.name }}</span>
              <span v-if="seq.overlapToNext > 0" class="graphed-seq-overlap"
                :style="{ width: `${seq.overlapToNext * pxPerSecond}px` }"
                :title="`CrossFade overlap ${seq.overlapToNext.toFixed(2)}s`"></span>
            </div>
          </div>
        </div>

        <!-- Command markers -->
        <div class="graphed-timeline-row">
          <div class="graphed-timeline-label sticky">
            Commands <span class="graphed-pill">{{ commands.length }}</span>
          </div>
          <div class="graphed-timeline-lane" :style="{ width: `${timelineWidth}px` }">
            <button v-for="c in commands" :key="c.id" class="graphed-marker command"
              :class="[`cat-${c.category}`, { selected: isSelected(`command:${c.id}`), dragging: dragPreview?.kind === 'command' && dragPreview.id === c.id }]"
              :style="{ left: `${previewTimeForCommand(c) * pxPerSecond}px`, '--marker-color': markerColor(c) }"
              :title="`${c.type} · ${c.id}\nt=${fmtTime(c.time, 3)}s frame=${c.frame}${c.target ? ` target=${c.target}` : ''}\nDrag horizontally to change time/frame; click to inspect`"
              @pointerdown="beginItemDrag($event, { kind: 'command', id: c.id, nodeId: `command:${c.id}`, time: c.time, label: c.type })">
              <span>{{ categoryIcon(c.category) }}</span>
            </button>
            <div v-if="!commands.length" class="graphed-lane-empty">no commands</div>
          </div>
        </div>

        <!-- Brush operations -->
        <div class="graphed-timeline-row compact">
          <div class="graphed-timeline-label sticky">Brush operations <span class="graphed-pill">{{ brushCommands.length }}</span></div>
          <div class="graphed-timeline-lane" :style="{ width: `${timelineWidth}px` }">
            <button v-for="c in brushCommands" :key="`b-${c.id}`" class="graphed-marker brush"
              :class="{ selected: isSelected(`command:${c.id}`) }"
              :style="{ left: `${previewTimeForCommand(c) * pxPerSecond}px` }"
              :title="`${c.type} · ${c.id} · t=${fmtTime(c.time, 3)}s`"
              @pointerdown="beginItemDrag($event, { kind: 'command', id: c.id, nodeId: `command:${c.id}`, time: c.time, label: c.type })">
              <span>BR</span>
            </button>
          </div>
        </div>

        <!-- Environment changes -->
        <div class="graphed-timeline-row compact">
          <div class="graphed-timeline-label sticky">Environment <span class="graphed-pill">{{ envCommands.length }}</span></div>
          <div class="graphed-timeline-lane" :style="{ width: `${timelineWidth}px` }">
            <button v-for="c in envCommands" :key="`e-${c.id}`" class="graphed-marker env"
              :class="{ selected: isSelected(`command:${c.id}`) }"
              :style="{ left: `${previewTimeForCommand(c) * pxPerSecond}px` }"
              :title="`${c.type} · ${c.id} · t=${fmtTime(c.time, 3)}s`"
              @pointerdown="beginItemDrag($event, { kind: 'command', id: c.id, nodeId: `command:${c.id}`, time: c.time, label: c.type })">
              <span>EN</span>
            </button>
            <div v-if="!envCommands.length" class="graphed-lane-empty">no environment commands</div>
          </div>
        </div>

        <!-- Camera commands -->
        <div class="graphed-timeline-row compact">
          <div class="graphed-timeline-label sticky">Camera <span class="graphed-pill">{{ cameraCommands.length }}</span></div>
          <div class="graphed-timeline-lane" :style="{ width: `${timelineWidth}px` }">
            <button v-for="c in cameraCommands" :key="`c-${c.id}`" class="graphed-marker camera"
              :class="{ selected: isSelected(`command:${c.id}`) }"
              :style="{ left: `${previewTimeForCommand(c) * pxPerSecond}px` }"
              :title="`${c.type} · ${c.id} · t=${fmtTime(c.time, 3)}s`"
              @pointerdown="beginItemDrag($event, { kind: 'command', id: c.id, nodeId: `command:${c.id}`, time: c.time, label: c.type })">
              <span>CM</span>
            </button>
            <div v-if="!cameraCommands.length" class="graphed-lane-empty">no camera pose commands (camera animation is usually on tracks)</div>
          </div>
        </div>

        <!-- Simulation markers -->
        <div class="graphed-timeline-row compact">
          <div class="graphed-timeline-label sticky">Simulation <span class="graphed-pill">{{ simMarks.length }}</span></div>
          <div class="graphed-timeline-lane" :style="{ width: `${timelineWidth}px` }">
            <span v-for="(m, mi) in simMarks" :key="`s${mi}`" class="graphed-sim-marker"
              :style="{ left: `${(m.timeGlobal || 0) * pxPerSecond}px` }"
              :title="m.label">{{ m.label }}</span>
            <span class="graphed-sim-marker static" :style="{ left: '0px' }"
              :title="`Simulation seed ${project.simulation?.seed ?? 0}, fixed step ${project.simulation?.fixedTimeStep ?? 0}`">
              Simulation timeline ({{ project.simulation?.deterministic === false ? 'realtime' : 'deterministic' }})
            </span>
          </div>
        </div>

        <!-- Track / keyframe rows -->
        <div v-for="row in trackRows" :key="`t-${row.sequenceIndex}-${row.trackIndex}`" class="graphed-timeline-row track-row">
          <div class="graphed-timeline-label sticky clickable" :title="`${row.propertyId} · ${row.valueType} · ${row.enabled ? 'enabled' : 'disabled'}`"
            @click="navigateToNode(`track:${row.sequenceIndex}:${row.trackIndex}`)">
            <span class="graphed-track-key">{{ row.propertyId }}</span>
            <small>{{ row.displayName }}</small>
          </div>
          <div class="graphed-timeline-lane" :style="{ width: `${timelineWidth}px` }"
            @dblclick="navigateToNode(`track:${row.sequenceIndex}:${row.trackIndex}`)">
            <div class="graphed-track-line" :style="{}"></div>
            <button v-for="(key, ki) in row.keys" :key="`k-${ki}`" class="graphed-keyframe-diamond"
              :class="{ selected: isSelected(`keyframe:${row.sequenceIndex}:${row.trackIndex}:${ki}`), dragging: dragPreview?.kind === 'keyframe' && dragPreview.sequenceIndex === row.sequenceIndex && dragPreview.trackIndex === row.trackIndex && dragPreview.keyIndex === ki }"
              :style="{ left: `${previewTimeForKey(row, ki, key) * pxPerSecond}px` }"
              :title="`${row.propertyId} key #${ki} · t=${fmtTime(key.timeLocal, 3)}s (global ${fmtTime(key.timeGlobal, 3)}s) · ${key.interpolation || 'inherit'}\nDrag horizontally to change time; value is preserved`"
              @pointerdown.stop="beginItemDrag($event, {
                kind: 'keyframe', sequenceIndex: row.sequenceIndex, trackIndex: row.trackIndex,
                keyIndex: ki, nodeId: `keyframe:${row.sequenceIndex}:${row.trackIndex}:${ki}`,
                startLocal: key.timeLocal, sequenceStart: sequenceStartFor(row.sequenceIndex),
                time: key.timeGlobal, label: `${row.propertyId} key #${ki}`,
              })">
            </button>
          </div>
        </div>

        <div v-if="!trackRows.length" class="graphed-timeline-row empty">
          <div class="graphed-timeline-label sticky">Tracks</div>
          <div class="graphed-timeline-lane" :style="{ width: `${timelineWidth}px` }">
            <span class="graphed-lane-empty">no animation tracks in this project</span>
          </div>
        </div>

        <div class="graphed-playhead" :style="{ left: `${labelWidth + clampPlayhead() * pxPerSecond}px` }">
          <span class="graphed-playhead-handle"></span>
        </div>
      </div>
    </div>
  </section>
</template>

<script setup>
import { ref, computed, onUnmounted } from 'vue';
import {
  project, timelineModel, currentTimeSeconds, currentFrame,
  totalFrames, snapFrames, selectedNodeIds, navigateToNode, actionError,
  moveCommandTime, moveKeyframeAction, setPlayheadTime,
} from '../../animation/animationStore.js';
import { CATEGORY_STYLE } from '../../animation/nodeStyle.js';
import { snapTimeToFrame, frameToTime, timeToFrame, getFps } from '../../animation/projectAdapter.js';

const labelWidth = 156;
const scrollEl = ref(null);
const rulerEl = ref(null);
const pxPerSecond = ref(80);
const drag = ref(null);
const dragPreview = ref(null);

const timelineWidth = computed(() => Math.max(520, (timelineModel.value.duration || 1) * pxPerSecond.value + 80));
const duration = computed(() => timelineModel.value.duration || 1);
const fps = computed(() => timelineModel.value.fps || 30);
const fpsLabel = computed(() => {
  const n = Number(project.value?.frameRate?.numerator ?? 30);
  const d = Number(project.value?.frameRate?.denominator ?? 1);
  return d === 1 ? String(n) : `${n}/${d}`;
});

const commands = computed(() => timelineModel.value.commands || []);
const brushCommands = computed(() => timelineModel.value.marks?.brushCommands || []);
const envCommands = computed(() => timelineModel.value.marks?.environmentCommands || []);
const cameraCommands = computed(() => timelineModel.value.marks?.cameraCommands || []);
const simMarks = computed(() => timelineModel.value.marks?.simulation || []);
const seqRows = computed(() => timelineModel.value.layout?.sequences || []);
const trackRows = computed(() => timelineModel.value.tracks || []);

const majorStep = computed(() => {
  const minPx = 64;
  const raw = minPx / pxPerSecond.value;
  const steps = [0.05, 0.1, 0.2, 0.25, 0.5, 1, 2, 5, 10, 15, 30, 60, 120];
  return steps.find((s) => s >= raw) || Math.ceil(raw / 60) * 60;
});
const majorTicks = computed(() => {
  const step = majorStep.value;
  const out = [];
  const dur = duration.value;
  const count = Math.min(400, Math.floor(dur / step + 1e-9) + 1);
  for (let i = 0; i < count; i++) {
    const t = i * step;
    out.push({
      time: t,
      label: `${t < 10 && step < 1 ? t.toFixed(2) : t.toFixed(step < 1 ? 1 : 0)}s · f${timeToFrame(project.value, t)}`,
    });
  }
  if (dur > 0 && out[out.length - 1].time < dur - 1e-6) {
    out.push({ time: dur, label: `${dur.toFixed(2)}s · f${timeToFrame(project.value, dur)}` });
  }
  return out;
});
const frameTicks = computed(() => {
  if (!project.value) return [];
  const f = getFps(project.value);
  if (pxPerSecond.value / f < 5.5) return [];
  const total = Math.ceil(duration.value * f);
  if (total > 600) return [];
  const out = [];
  for (let i = 0; i <= total; i++) out.push({ frame: i, time: frameToTime(project.value, i) });
  return out;
});

function fmtTime(s, digits = 2) {
  const n = Number(s);
  return Number.isFinite(n) ? n.toFixed(digits) : '0.00';
}
function clampPlayhead() {
  return Math.max(0, Math.min(duration.value, currentTimeSeconds.value));
}
function markerColor(c) {
  return CATEGORY_STYLE[c.category]?.color || CATEGORY_STYLE.Unknown.color;
}
function categoryIcon(category) {
  return CATEGORY_STYLE[category]?.icon || 'CMD';
}
function isSelected(nodeId) {
  return selectedNodeIds.value.includes(nodeId);
}
function sequenceStartFor(seqIndex) {
  return timelineModel.value.layout?.sequences?.[seqIndex]?.start || 0;
}
function previewTimeForCommand(c) {
  if (dragPreview.value && dragPreview.value.kind === 'command' && dragPreview.value.id === c.id) {
    return dragPreview.value.time;
  }
  return c.time;
}
function previewTimeForKey(row, ki, key) {
  if (dragPreview.value && dragPreview.value.kind === 'keyframe' &&
      dragPreview.value.sequenceIndex === row.sequenceIndex &&
      dragPreview.value.trackIndex === row.trackIndex &&
      dragPreview.value.keyIndex === ki) {
    return dragPreview.value.time;
  }
  return key.timeGlobal;
}
const dragPreviewText = computed(() => {
  const d = dragPreview.value;
  if (!d) return '';
  if (d.kind === 'command') return `Drag ${d.label}: t=${fmtTime(d.time, 3)}s frame=${timeToFrame(project.value, d.time)}`;
  if (d.kind === 'keyframe') return `Drag ${d.label}: t=${fmtTime(d.time - d.sequenceStart, 3)}s (global ${fmtTime(d.time, 3)}s)`;
  if (d.kind === 'scrub') return `Playhead: t=${fmtTime(d.time, 3)}s frame=${timeToFrame(project.value, d.time)}`;
  return '';
});

function setZoom(v) {
  pxPerSecond.value = Math.max(4, Math.min(600, Number(v) || 80));
}
function zoomToFit() {
  const el = scrollEl.value;
  if (!el) return;
  const usable = Math.max(100, el.clientWidth - labelWidth - 24);
  setZoom(usable / Math.max(0.1, duration.value));
}

function removeDragListeners() {
  window.removeEventListener('pointermove', onDragMove);
  window.removeEventListener('pointerup', onDragEnd);
}
function clearDrag() {
  removeDragListeners();
  drag.value = null;
}

function onDragMove(ev) {
  const d = drag.value;
  if (!d) return;
  if (d.kind === 'scrub') {
    const rect = d.rect;
    let t = (ev.clientX - rect.left) / pxPerSecond.value;
    t = Math.max(0, Math.min(duration.value, t));
    if (snapFrames.value && project.value) t = snapTimeToFrame(project.value, t).time;
    setPlayheadTime(t);
    dragPreview.value = { kind: 'scrub', time: t };
    return;
  }
  const dx = ev.clientX - d.startX;
  if (Math.abs(dx) > 3) d.moved = true;
  const rawTime = d.startTime + dx / pxPerSecond.value;
  let time = Math.max(0, rawTime);
  if (d.kind === 'command') {
    if (snapFrames.value) time = snapTimeToFrame(project.value, time).time;
    else time = Math.max(0, time);
    dragPreview.value = { kind: 'command', id: d.id, time, moved: d.moved };
  } else if (d.kind === 'keyframe') {
    let local = Math.max(0, d.startLocal + dx / pxPerSecond.value);
    if (snapFrames.value) local = snapTimeToFrame(project.value, local).time;
    // Keep global time consistent with local time (sequence may overlap/precede).
    dragPreview.value = {
      kind: 'keyframe', sequenceIndex: d.sequenceIndex, trackIndex: d.trackIndex,
      keyIndex: d.keyIndex, time: d.sequenceStart + local, localTime: local, moved: d.moved,
    };
  }
}

function onDragEnd() {
  const d = drag.value;
  const p = dragPreview.value;
  clearDrag();
  if (!d) { dragPreview.value = null; return; }
  if (d.kind === 'scrub') { dragPreview.value = null; return; }
  const moved = p && p.moved;
  dragPreview.value = null;
  if (!moved) {
    navigateToNode(d.nodeId);
    return;
  }
  if (d.kind === 'command') {
    const res = moveCommandTime(d.id, p.time, snapFrames.value);
    if (res && res.ok === false) actionError.value = res.error || '';
  } else if (d.kind === 'keyframe') {
    let local = p.localTime;
    if (snapFrames.value) local = snapTimeToFrame(project.value, local).time;
    const res = moveKeyframeAction(d.sequenceIndex, d.trackIndex, d.keyIndex, local);
    if (res && res.ok === false) actionError.value = res.error || '';
  }
}

function beginItemDrag(ev, item) {
  if (ev.button !== 0) return;
  ev.preventDefault();
  ev.stopPropagation();
  removeDragListeners();
  drag.value = { ...item, startX: ev.clientX, startTime: item.time, moved: false };
  window.addEventListener('pointermove', onDragMove);
  window.addEventListener('pointerup', onDragEnd);
}

function beginScrub(ev) {
  if (ev.button !== 0 || !rulerEl.value) return;
  ev.preventDefault();
  removeDragListeners();
  const rect = rulerEl.value.getBoundingClientRect();
  drag.value = { kind: 'scrub', rect };
  const t = Math.max(0, Math.min(duration.value, (ev.clientX - rect.left) / pxPerSecond.value));
  setPlayheadTime(t);
  dragPreview.value = { kind: 'scrub', time: t };
  window.addEventListener('pointermove', onDragMove);
  window.addEventListener('pointerup', onDragEnd);
}

onUnmounted(() => {
  removeDragListeners();
});

</script>
