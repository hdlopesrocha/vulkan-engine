<template>
  <section class="graphed-validation-panel">
    <div class="graphed-validation-head">
      <div>
        <b>Validation</b>
        <span class="graphed-muted">
          {{ validating ? 'checking engine…' : validationStale ? 'edits pending validation…' : (validation.checked ? 'engine result' : 'not yet checked') }}
        </span>
      </div>
      <div class="graphed-validation-actions">
        <span class="graphed-pill err" v-if="errors.length">{{ errors.length }} error(s)</span>
        <span class="graphed-pill warn" v-if="warnings.length">{{ warnings.length }} warning(s)</span>
        <button class="graphed-btn ghost" :disabled="!project || validating" @click="revalidate">Revalidate</button>
      </div>
    </div>
    <div class="graphed-validation-body">
      <div v-if="!project" class="graphed-muted">No project loaded.</div>
      <template v-else>
        <div v-if="validation.ok === false" class="graphed-issue error">
          <b>error</b> {{ validation.errors?.[0]?.message || 'Validation request failed' }}
        </div>
        <div v-if="!errors.length && !warnings.length && validation.valid && validation.checked" class="graphed-validation-ok">
          ✓ Project passes the engine validation (project model, command registry/schema, dependencies, frame/time consistency, tracks, recipe, simulation and render settings).
        </div>
        <button v-for="(issue, i) in errors" :key="`e${i}`" class="graphed-issue error clickable"
          :title="issueNodeId(issue) ? 'Click to navigate to the affected node' : 'Project-level validation issue'"
          @click="navigateToIssue(issue)">
          <b>{{ issueNodeId(issue) ? 'node error' : 'error' }}</b>
          <span>{{ issue.message }}</span>
          <small v-if="issue.commandId">command: {{ issue.commandId }}</small>
        </button>
        <button v-for="(issue, i) in warnings" :key="`w${i}`" class="graphed-issue warn clickable"
          :title="issueNodeId(issue) ? 'Click to navigate to the affected node' : 'Engine warning'"
          @click="navigateToIssue(issue)">
          <b>warning</b>
          <span>{{ warningText(issue) }}</span>
          <small v-if="issue && issue.commandId">command: {{ issue.commandId }}</small>
        </button>
      </template>
    </div>
  </section>
</template>

<script setup>
import { computed } from 'vue';
import {
  project, validation, validating, validationStale,
  validateCurrentProject, navigateToIssue, issueNodeId,
} from '../../animation/animationStore.js';

const errors = computed(() => validation.value.errors || []);
const warnings = computed(() => (validation.value.warnings || []).map((w) => typeof w === 'string' ? { message: w } : w));

function warningText(w) {
  return typeof w === 'string' ? w : (w?.message || 'warning');
}
async function revalidate() {
  await validateCurrentProject();
}
</script>
