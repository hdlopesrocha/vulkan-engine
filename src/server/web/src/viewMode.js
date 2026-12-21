import { ref } from 'vue';

// Top-level workspace switch inside the existing Vue app. The chunk viewer
// remains the default; the Animation Graph Editor is a separate workspace
// mounted inside the same SPA (no second app, no extra HTTP route).
export const viewMode = ref('viewer'); // 'viewer' | 'animation'

export function setViewMode(mode) {
  viewMode.value = mode === 'animation' ? 'animation' : 'viewer';
}
