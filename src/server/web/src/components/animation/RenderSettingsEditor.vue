<template>
  <div class="graphed-settings-editor">
    <details
      v-for="grp in groups"
      :key="grp.name"
      class="graphed-inspector-group"
      :open="grp.open"
    >
      <summary>
        <span>{{ grp.name }}</span>
        <span class="graphed-pill">{{ grp.fields.length }}</span>
      </summary>
      <div class="graphed-fields-grid">
        <FieldEditor
          v-for="field in grp.fields"
          :key="field.key"
          :field="field"
          :model-value="settings?.[field.key]"
          @change="onFieldChange(field.key, $event)"
        />
      </div>
    </details>
  </div>
</template>

<script setup>
import { computed } from 'vue';
import FieldEditor from './FieldEditor.vue';
import { registry } from '../../animation/animationStore.js';

const props = defineProps({
  settings: { type: Object, default: () => ({}) },
  scope: { type: String, default: 'sequence' },
  sequenceIndex: { type: Number, default: -1 },
});
const emit = defineEmits(['change']);

const openGroups = new Set(['Output', 'Resolution', 'Quality', 'Frames', 'Paths', 'Encoding']);
const groups = computed(() => {
  const fields = registry.value.renderSettingsFields || [];
  const map = new Map();
  for (const f of fields) {
    const name = f.group || 'General';
    if (!map.has(name)) map.set(name, []);
    map.get(name).push(f);
  }
  return [...map.entries()].map(([name, list]) => ({
    name, fields: list, open: openGroups.has(name),
  }));
});

function onFieldChange(key, value) {
  emit('change', key, value);
}
void props.scope;
void props.sequenceIndex;
</script>
