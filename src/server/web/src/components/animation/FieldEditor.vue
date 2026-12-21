<template>
  <div class="graphed-field" :class="[`type-${field.type}`, { nested: depth > 0 }]">
    <label v-if="field.type !== 'brushEntry'" class="graphed-field-label" :title="field.help || ''">
      <span>{{ field.label || field.key }}</span>
      <span v-if="field.required" class="graphed-required">*</span>
      <span v-if="field.unit" class="graphed-muted">{{ field.unit }}</span>
    </label>

    <!-- Primitive / boolean / string -->
    <template v-if="field.type === 'boolean'">
      <label class="graphed-check">
        <input type="checkbox" :checked="!!modelValue" @change="emit('change', $event.target.checked)" />
        <span>{{ modelValue ? 'true' : 'false' }}</span>
      </label>
    </template>

    <template v-else-if="field.type === 'number' || field.type === 'integer'">
      <input
        class="graphed-input"
        type="number"
        :step="field.step ?? (field.type === 'integer' ? 1 : 'any')"
        :min="field.min"
        :max="field.max"
        :value="modelValue ?? field.default ?? (field.type === 'integer' ? 0 : 0)"
        @change="onNumberChange"
      />
    </template>

    <template v-else-if="field.type === 'string'">
      <input class="graphed-input" type="text" :value="modelValue ?? field.default ?? ''"
        @change="emit('change', $event.target.value)" />
    </template>

    <template v-else-if="field.type === 'textarea'">
      <textarea class="graphed-textarea" rows="3" :value="modelValue ?? field.default ?? ''"
        @change="emit('change', $event.target.value)"></textarea>
    </template>

    <template v-else-if="field.type === 'enum'">
      <select class="graphed-input" :value="selectedIndex" @change="onEnumChange">
        <option v-if="selectedIndex < 0" :value="-1">— select —</option>
        <option v-for="(opt, idx) in options" :key="idx" :value="idx">{{ opt.label ?? opt.value }}</option>
      </select>
    </template>

    <template v-else-if="isVectorType">
      <div class="graphed-vector" :style="{ gridTemplateColumns: `repeat(${vectorCount}, minmax(0, 1fr))` }">
        <input
          v-for="(label, idx) in vectorLabels" :key="idx"
          class="graphed-input" type="number" step="any"
          :title="`${field.label || field.key} ${label}`"
          :value="vectorValue()[idx]"
          @change="onVectorChange(idx, $event.target.value)"
        />
      </div>
      <input v-if="field.type === 'color'" type="color" class="graphed-color"
        :value="colorHex" @input="onColorPick" />
    </template>

    <template v-else-if="field.type === 'json' || field.type === 'object'">
      <textarea
        class="graphed-textarea graphed-json"
        rows="4"
        spellcheck="false"
        :value="jsonText"
        @input="jsonText = $event.target.value"
        @change="applyJson"
      ></textarea>
      <div v-if="jsonError" class="graphed-field-error">{{ jsonError }}</div>
    </template>

    <template v-else-if="field.type === 'brushEntry'">
      <div class="graphed-brush-entry">
        <details v-for="grp in brushGroups" :key="grp.name" class="graphed-brush-group" :open="grp.open">
          <summary>
            <span>{{ grp.name }}</span>
            <span class="graphed-pill">{{ grp.fields.length }}</span>
          </summary>
          <div class="graphed-brush-fields">
            <FieldEditor
              v-for="sub in grp.fields"
              :key="sub.key"
              :field="sub"
              :model-value="entryObject[sub.key]"
              :brush-entry-schema="brushEntrySchema"
              :depth="depth + 1"
              @change="onBrushFieldChange(sub.key, $event)"
            />
          </div>
        </details>
        <div v-if="unknownEntryKeys.length" class="graphed-preserve-note">
          Preserved unknown brush fields: {{ unknownEntryKeys.join(', ') }}
        </div>
      </div>
    </template>

    <template v-else>
      <input class="graphed-input" type="text" :value="modelValue ?? ''"
        @change="emit('change', $event.target.value)" />
    </template>
    <div v-if="field.help && field.type !== 'brushEntry'" class="graphed-field-help">{{ field.help }}</div>
  </div>
</template>

<script setup>
import { ref, computed, watch } from 'vue';

const props = defineProps({
  field: { type: Object, required: true },
  modelValue: { default: undefined },
  brushEntrySchema: { type: Array, default: () => [] },
  depth: { type: Number, default: 0 },
});
const emit = defineEmits(['change']);

const options = computed(() => Array.isArray(props.field.options) ? props.field.options : []);
const selectedIndex = computed(() => {
  const idx = options.value.findIndex((o) => Object.is(o.value, props.modelValue) ||
    (typeof o.value === 'number' && Number(o.value) === Number(props.modelValue)) ||
    (typeof o.value === 'string' && String(o.value) === String(props.modelValue)));
  return idx;
});

function onEnumChange(ev) {
  const idx = Number(ev.target.value);
  if (idx < 0) return;
  emit('change', options.value[idx]?.value);
}

function onNumberChange(ev) {
  const raw = ev.target.value;
  if (raw === '' || raw === null) return;
  const n = Number(raw);
  if (!Number.isFinite(n)) return;
  emit('change', props.field.type === 'integer' ? Math.round(n) : n);
}

const isVectorType = computed(() => ['vec2', 'vec3', 'vec4', 'quat', 'color'].includes(props.field.type));
const vectorCount = computed(() => {
  if (props.field.type === 'vec2') return 2;
  if (props.field.type === 'vec3') return 3;
  if (props.field.type === 'color') {
    const cur = Array.isArray(props.modelValue) ? props.modelValue : null;
    return cur && cur.length === 3 ? 3 : 4;
  }
  return 4;
});
const vectorLabels = computed(() => {
  const base = props.field.type === 'vec3' ? ['X', 'Y', 'Z'] :
    props.field.type === 'vec2' ? ['X', 'Y'] :
      props.field.type === 'quat' ? ['W', 'X', 'Y', 'Z'] : ['X', 'Y', 'Z', 'W'];
  return base.slice(0, vectorCount.value);
});

function vectorValue() {
  const cur = Array.isArray(props.modelValue) ? props.modelValue : [];
  const def = Array.isArray(props.field.default) ? props.field.default : [];
  const out = [];
  for (let i = 0; i < vectorCount.value; i++) {
    const v = Number(cur[i] ?? def[i] ?? 0);
    out.push(Number.isFinite(v) ? v : 0);
  }
  return out;
}

function onVectorChange(idx, raw) {
  const n = Number(raw);
  if (!Number.isFinite(n)) return;
  const next = vectorValue();
  next[idx] = n;
  emit('change', next);
}

const colorHex = computed(() => {
  const v = vectorValue().slice(0, 3).map((x) => Math.max(0, Math.min(255, Math.round((x <= 1 ? x : x / 255) * 255))));
  while (v.length < 3) v.push(0);
  return '#' + v.map((x) => x.toString(16).padStart(2, '0')).join('');
});

function onColorPick(ev) {
  const hex = String(ev.target.value || '#000000').replace('#', '');
  if (hex.length !== 6) return;
  const comps = [0, 2, 4].map((i) => parseInt(hex.slice(i, i + 2), 16) / 255);
  const next = vectorValue();
  for (let i = 0; i < 3; i++) next[i] = comps[i];
  emit('change', next);
}

// JSON editor with explicit apply and preserved-unknown-fields behavior.
const jsonText = ref('');
const jsonError = ref('');
function formatJson(v) {
  const value = v === undefined ? (props.field.default ?? {}) : v;
  try { return JSON.stringify(value, null, 2); } catch (e) { return ''; }
}
jsonText.value = formatJson(props.modelValue);
watch(() => props.modelValue, (v) => {
  jsonError.value = '';
  jsonText.value = formatJson(v);
}, { deep: true });
function applyJson() {
  try {
    const parsed = JSON.parse(jsonText.value);
    jsonError.value = '';
    emit('change', parsed);
  } catch (e) {
    jsonError.value = `Invalid JSON: ${e.message}`;
  }
}

// BrushEntry nested editor: schema comes from the server registry; unknown
// fields are preserved because edits copy the complete raw object.
const entryObject = computed(() => (props.modelValue && typeof props.modelValue === 'object' ? props.modelValue : {}));
const brushSchema = computed(() => props.brushEntrySchema || []);
const brushGroups = computed(() => {
  const map = new Map();
  for (const f of brushSchema.value) {
    const name = f.group || 'General';
    if (!map.has(name)) map.set(name, []);
    map.get(name).push(f);
  }
  const openGroups = new Set(['Primitive', 'Transform', 'Material', 'Display']);
  return [...map.entries()].map(([name, fields]) => ({ name, fields, open: openGroups.has(name) || props.depth > 0 }));
});
const unknownEntryKeys = computed(() => {
  const known = new Set(brushSchema.value.map((f) => f.key));
  return Object.keys(entryObject.value).filter((k) => !known.has(k));
});
function onBrushFieldChange(key, value) {
  const next = { ...entryObject.value };
  if (value === undefined) delete next[key];
  else next[key] = value;
  emit('change', next);
}
</script>
