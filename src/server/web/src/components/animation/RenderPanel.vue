<template>
  <div v-if="open" class="graphed-modal-backdrop" @click.self="$emit('close')">
    <div class="graphed-modal render-panel" role="dialog" aria-modal="true" aria-label="Render status and video">
      <div class="graphed-modal-head">
        <h3>Render &amp; Video</h3>
        <button class="graphed-btn ghost" @click="$emit('close')" aria-label="Close">✕</button>
      </div>
      <div class="graphed-modal-body">
        <div v-if="validation && validation.valid === false" class="graphed-banner error">
          <b>Project is invalid and was not submitted.</b>
          <div v-for="(e, i) in (validation.errors || []).slice(0, 5)" :key="i">{{ e.message }}</div>
          <button class="graphed-btn" @click="$emit('show-validation')">Open validation panel</button>
        </div>

        <div class="graphed-render-status">
          <div class="graphed-render-status-head">
            <span class="graphed-status-badge" :class="stateClass">{{ statusLabel }}</span>
            <span v-if="jobId" class="graphed-muted">job {{ jobId }}</span>
            <span v-if="renderState.currentFrame || renderState.totalFrames" class="graphed-muted">
              frame {{ renderState.currentFrame }} / {{ renderState.totalFrames || '?' }}
            </span>
          </div>
          <div class="graphed-progress" v-if="isActive || renderState.status === 'completed'">
            <div class="graphed-progress-fill" :style="{ width: `${Math.round(progressPercent)}%` }"></div>
          </div>
          <div class="graphed-render-message">{{ renderState.statusMessage || defaultMessage }}</div>
          <div v-if="renderState.error" class="graphed-issue error"><b>error</b> {{ renderState.error }}</div>
          <div v-if="renderState.status === 'completed' && !renderState.videoAvailable" class="graphed-muted">
            Render finished; waiting for the server to confirm the video file is available…
          </div>
          <div class="graphed-render-stats" v-if="jobId">
            <span>submitted {{ renderState.submittedFrames }}</span>
            <span>encoded {{ renderState.encodedFrames }}</span>
            <span v-if="renderState.failedFrames">failed {{ renderState.failedFrames }}</span>
            <span v-if="renderState.mp4Total">MP4 {{ renderState.mp4Progress }}/{{ renderState.mp4Total }}</span>
            <span v-if="renderState.elapsedSeconds">elapsed {{ renderState.elapsedSeconds.toFixed(1) }}s</span>
            <span v-if="renderState.estimatedRemainingSeconds">eta {{ renderState.estimatedRemainingSeconds.toFixed(1) }}s</span>
          </div>
        </div>

        <div class="graphed-render-actions">
          <button class="graphed-btn primary" :disabled="isActive || !project" @click="onStart">
            {{ isActive ? 'Rendering…' : 'Render' }}
          </button>
          <button v-if="isActive" class="graphed-btn danger" @click="cancelRender">Cancel Render</button>
          <button class="graphed-btn ghost" :disabled="isActive || renderState.status === 'idle'" @click="resetRenderState">Clear Status</button>
        </div>

        <div v-if="renderState.videoAvailable && renderState.videoUrl" class="graphed-video-section">
          <div class="graphed-video-head">
            <b>Rendered Video</b>
            <a class="graphed-btn primary" :href="renderState.videoUrl" download title="Download the rendered MP4 using the existing GET video route">
              Download MP4
            </a>
          </div>
          <div v-if="renderState.videoError" class="graphed-issue error">
            <b>video error</b> {{ renderState.videoError }}
          </div>
          <video
            class="graphed-video"
            :src="renderState.videoUrl"
            controls
            playsinline
            preload="metadata"
            @error="onVideoError"
            @loadeddata="onVideoLoaded"
            @loadedmetadata="onVideoLoaded"
          ></video>
          <div class="graphed-muted small">
            Retrieved through <code>{{ renderState.videoUrl }}</code> (existing HTTP GET file route with byte-range support). Playback uses the browser's native video controls.
          </div>
        </div>
        <div v-else-if="renderState.status === 'completed' && !renderState.videoAvailable" class="graphed-muted">
          The video URL is only exposed after the existing render backend confirms completion and the rendered MP4 exists on disk.
        </div>
        <div v-else-if="!renderState.jobId && renderState.status === 'idle'" class="graphed-muted">
          No render has been submitted in this session. Rendering requires the Vulkan app server (<code>bin/app --serve</code>); the CPU-only server reports that GPU rendering is unavailable.
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
import { computed } from 'vue';
import {
  project, renderState, validation, startRender, cancelRender, resetRenderState,
  handleRenderVideoError, handleRenderVideoLoaded,
} from '../../animation/animationStore.js';

const props = defineProps({ open: { type: Boolean, default: false } });
const emit = defineEmits(['close', 'show-validation']);

const isActive = computed(() => ['validating', 'starting', 'rendering', 'encoding'].includes(renderState.value.status));
const jobId = computed(() => renderState.value.jobId || '');
const statusLabel = computed(() => {
  const s = renderState.value.status;
  const map = {
    idle: 'Idle', validating: 'Validating', starting: 'Submitting', rendering: 'Rendering',
    encoding: 'Encoding MP4', completed: 'Completed', failed: 'Failed', cancelled: 'Cancelled', invalid: 'Invalid project',
  };
  return map[s] || s;
});
const stateClass = computed(() => renderState.value.status === 'completed' ? 'ok' :
  renderState.value.status === 'failed' || renderState.value.status === 'invalid' ? 'error' :
    isActive.value ? 'busy' : 'idle');
const progressPercent = computed(() => {
  if (renderState.value.status === 'completed') return 100;
  return Math.max(0, Math.min(100, (Number(renderState.value.progress) || 0) * 100));
});
const defaultMessage = computed(() => {
  if (renderState.value.status === 'rendering') return 'Rendering frames with the existing offline Vulkan pipeline…';
  if (renderState.value.status === 'encoding') return 'Encoding the final MP4 with the existing encoder…';
  if (renderState.value.status === 'completed') return 'Render completed and the video is available.';
  if (renderState.value.status === 'cancelled') return 'Render cancelled.';
  return 'Ready to render the current project.';
});

function onStart() {
  return startRender();
}

function onVideoError() {
  handleRenderVideoError('The browser could not load or play the rendered video. Use Download MP4 or verify the render job output.');
}
function onVideoLoaded() {
  handleRenderVideoLoaded();
}
void emit;
void props;
</script>
