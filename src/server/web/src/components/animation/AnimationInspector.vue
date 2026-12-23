<template>
  <aside class="graphed-inspector">
    <div class="graphed-panel-head">
      <span>Properties Inspector</span>
      <span v-if="selectedNode" class="graphed-pill">{{ selectedNode.kind }}</span>
      <span v-else-if="selectedEdge" class="graphed-pill">edge</span>
    </div>

    <div class="graphed-inspector-scroll">
      <div v-if="actionError" class="graphed-banner error">{{ actionError }}</div>

      <!-- No selection / multiple selection -->
      <div v-if="!selectedNode && !selectedEdge" class="graphed-muted graphed-inspector-empty">
        <p v-if="selectedNodes.length > 1">{{ selectedNodes.length }} nodes selected. Click a single node to edit it.</p>
        <p v-else>Select a node or edge in the graph or timeline to inspect and edit its underlying animation project fields.</p>
        <div v-if="selectedNodes.length > 1" class="graphed-selection-list">
          <button v-for="n in selectedNodes" :key="n.id" class="graphed-link" @click="navigateToNode(n.id)">
            {{ n.label }} <small>{{ n.kind }}</small>
          </button>
        </div>
      </div>

      <!-- Edge inspector -->
      <template v-else-if="selectedEdge">
        <section class="graphed-insp-section">
          <h4>{{ edgeKindLabel(selectedEdge.kind) }}</h4>
          <div class="graphed-kv">
            <b>from</b><span>{{ nodeLabel(selectedEdge.source) }}</span>
            <b>to</b><span>{{ nodeLabel(selectedEdge.target) }}</span>
            <b>kind</b><span>{{ selectedEdge.kind }}</span>
            <b>meaning</b><span>{{ edgeMeaning(selectedEdge.kind) }}</span>
            <b>mutates model</b><span>{{ selectedEdge.semantic ? 'yes (explicit command dependency)' : 'no (display-only relationship)' }}</span>
          </div>
          <div v-if="selectedEdge.semantic" class="graphed-insp-actions">
            <button class="graphed-btn danger" @click="removeEdge">Remove explicit dependency</button>
          </div>
          <div v-else class="graphed-muted note">
            This edge is derived from the project model (temporal order, sequence region, brush identity, track/property or target relationship). It cannot be toggled directly and does not affect command execution.
          </div>
        </section>
      </template>

      <!-- Command node -->
      <template v-else-if="selectedNode.kind === 'command' && selectedCommand">
        <section class="graphed-insp-section">
          <div class="graphed-insp-title-row">
            <div>
              <h3>{{ commandMeta?.displayName || selectedCommand.type }}</h3>
              <div class="graphed-muted">{{ selectedCommand.type }} · {{ commandMeta?.category || 'Unknown' }} · schema v{{ selectedCommand.schemaVersion ?? 1 }}</div>
            </div>
            <span class="graphed-status-badge" :class="nodeStatusClass">{{ nodeStatusLabel }}</span>
          </div>
          <div class="graphed-insp-actions">
            <button class="graphed-btn" :disabled="!commandMeta?.reversible && !commandMeta" @click="duplicateSelectedCommand">Duplicate</button>
            <button class="graphed-btn danger" @click="deleteSelectedCommand">Delete</button>
          </div>
          <div v-if="nodeIssues.length" class="graphed-issue-list">
            <div v-for="(issue, i) in nodeIssues" :key="i" class="graphed-issue" :class="issue.severity">
              <b>{{ issue.severity }}</b> {{ issue.message }}
            </div>
          </div>
        </section>

        <section class="graphed-insp-section">
          <h4>Execution & metadata</h4>
          <div class="graphed-fields-grid">
            <div class="graphed-field">
              <label class="graphed-field-label">ID</label>
              <code class="graphed-code">{{ selectedCommand.id }}</code>
            </div>
            <div class="graphed-field">
              <label class="graphed-field-label">Type</label>
              <code class="graphed-code">{{ selectedCommand.type }}</code>
            </div>
            <FieldEditor :field="{ key: 'enabled', label: 'Enabled', type: 'boolean' }"
              :model-value="selectedCommand.enabled !== false"
              @change="(v) => setCommandBaseField(selectedCommand.id, 'enabled', v)" />
            <FieldEditor :field="{ key: 'time', label: 'Time (s)', type: 'number', step: 0.001, min: 0 }"
              :model-value="selectedCommand.time"
              @change="(v) => setCommandBaseField(selectedCommand.id, 'time', v)" />
            <FieldEditor :field="{ key: 'frame', label: 'Frame', type: 'integer', min: 0 }"
              :model-value="selectedCommand.frame"
              @change="(v) => setCommandBaseField(selectedCommand.id, 'frame', v)" />
            <FieldEditor :field="{ key: 'sequence', label: 'Order Sequence', type: 'integer', min: 1, help: 'Execution-order ordinal used with time and id for deterministic ordering (not an AnimationSequence index).' }"
              :model-value="selectedCommand.sequence"
              @change="(v) => setCommandBaseField(selectedCommand.id, 'sequence', v)" />
            <FieldEditor :field="{ key: 'target', label: 'Target', type: 'string' }"
              :model-value="selectedCommand.target"
              @change="(v) => setCommandBaseField(selectedCommand.id, 'target', v)" />
            <FieldEditor :field="{ key: 'group', label: 'Group', type: 'string' }"
              :model-value="selectedCommand.group"
              @change="(v) => setCommandBaseField(selectedCommand.id, 'group', v)" />
            <FieldEditor :field="{ key: 'description', label: 'Description', type: 'textarea' }"
              :model-value="selectedCommand.description"
              @change="(v) => setCommandBaseField(selectedCommand.id, 'description', v)" />
          </div>
          <div class="graphed-field">
            <label class="graphed-field-label">Explicit dependencies</label>
            <div class="graphed-dep-list">
              <span v-if="!selectedCommand.dependencies?.length" class="graphed-muted">none — executes at its temporal position unless connected explicitly</span>
              <span v-for="dep in selectedCommand.dependencies || []" :key="dep" class="graphed-chip dep-chip">
                <button class="graphed-link" @click="navigateToNode(`command:${dep}`)">{{ dep }}</button>
                <button class="graphed-chip-x" title="Remove dependency" @click="removeDep(dep)">×</button>
              </span>
            </div>
            <div class="graphed-inline-add">
              <select v-model="newDependencyId" class="graphed-input">
                <option value="">Add dependency: select command…</option>
                <option v-for="c in dependencyCandidates" :key="c.id" :value="c.id">{{ c.id }} · {{ c.type }} · t={{ fmt(c.time) }}s</option>
              </select>
              <button class="graphed-btn" :disabled="!newDependencyId" @click="addDep">Add</button>
            </div>
            <div v-if="missingDependencies.length" class="graphed-field-error">
              Missing dependencies: {{ missingDependencies.join(', ') }}
            </div>
          </div>
        </section>

        <section v-if="brushLifecycle.length" class="graphed-insp-section">
          <h4>Brush lifecycle · {{ selectedBrushId }}</h4>
          <div class="graphed-insp-actions">
            <button class="graphed-btn" v-if="brushHubNodeId" @click="navigateToNode(brushHubNodeId)">Open brush hub</button>
            <span class="graphed-muted">{{ brushLifecycle.length }} operation(s) share this stable brushId</span>
          </div>
          <div class="graphed-lifecycle">
            <button v-for="op in brushLifecycle" :key="op.id" class="graphed-lifecycle-item"
              :class="{ current: op.id === selectedCommand.id }" @click="navigateToNode(`command:${op.id}`)">
              <span class="graphed-chip brush">{{ op.role }}</span>
              <span>{{ op.type }}</span>
              <small>t={{ fmt(op.time) }}s</small>
            </button>
          </div>
        </section>

        <section class="graphed-insp-section">
          <h4>Command parameters</h4>
          <div v-if="missingRequiredFields.length" class="graphed-banner warn">
            <div>Required parameters are missing a value:</div>
            <div v-for="f in missingRequiredFields" :key="f.key" class="graphed-missing-row">
              <span>{{ f.label || f.key }} ({{ f.type }})</span>
              <button class="graphed-btn" @click="addParamField(f)">Initialize {{ f.key }}</button>
            </div>
          </div>
          <div class="graphed-params">
            <div v-for="field in presentSchemaFields" :key="field.key" class="graphed-param-block">
              <div class="graphed-param-block-head">
                <span class="graphed-muted">{{ field.group || 'Parameters' }}</span>
                <button v-if="!field.required" class="graphed-chip-x" title="Remove parameter field" @click="removeParamField(field)">×</button>
              </div>
              <FieldEditor
                :field="field"
                :model-value="selectedCommand.parameters?.[field.key]"
                :brush-entry-schema="registry.brushEntrySchema"
                @change="(v) => editCommandParameter(selectedCommand.id, [field.key], v)"
              />
            </div>
          </div>
          <div v-if="absentSchemaFields.length" class="graphed-inline-add" style="margin-top:8px">
            <select v-model="addParamKey" class="graphed-input">
              <option value="">Add optional parameter…</option>
              <option v-for="f in absentSchemaFields" :key="f.key" :value="f.key">{{ f.label || f.key }} · {{ f.type }}</option>
            </select>
            <button class="graphed-btn" :disabled="!addParamKey" @click="addSelectedOptionalParam">Add</button>
          </div>
          <div v-if="unknownParamKeys.length" class="graphed-preserve-note">
            Preserved unknown parameter fields: {{ unknownParamKeys.join(', ') }}
          </div>
        </section>

        <details class="graphed-insp-section graphed-advanced">
          <summary>Advanced raw command JSON</summary>
          <p class="graphed-muted">Edit the full command record (unknown fields and metadata are preserved when valid). Time/frame are re-synchronized by the engine rule on apply.</p>
          <textarea v-model="rawCommandText" class="graphed-textarea graphed-json" rows="12" spellcheck="false"></textarea>
          <div v-if="rawCommandError" class="graphed-field-error">{{ rawCommandError }}</div>
          <div class="graphed-insp-actions">
            <button class="graphed-btn" @click="applyRawCommand">Apply raw command JSON</button>
            <button class="graphed-btn ghost" @click="refreshRawCommand">Reload from project</button>
          </div>
        </details>
      </template>

      <!-- Brush hub -->
      <template v-else-if="selectedNode.kind === 'brush'">
        <section class="graphed-insp-section">
          <h3>Brush {{ selectedNode.data.brushId }}</h3>
          <div class="graphed-kv">
            <b>brushId</b><span>{{ selectedNode.data.brushId }}</span>
            <b>operations</b><span>{{ selectedNode.data.operations?.length || 0 }}</span>
            <b>create</b><span>{{ selectedNode.data.createCommandId || '—' }}</span>
            <b>applied</b><span>{{ (selectedNode.data.applyCommandIds || []).join(', ') || '—' }}</span>
            <b>removed</b><span>{{ selectedNode.data.removeCommandId || '—' }}</span>
          </div>
          <div class="graphed-lifecycle">
            <button v-for="op in selectedNode.data.operations || []" :key="op.id"
              class="graphed-lifecycle-item" @click="navigateToNode(`command:${op.id}`)">
              <span class="graphed-chip brush">{{ op.role }}</span>
              <span>{{ op.type }}</span>
              <small>t={{ fmt(op.time) }}s</small>
            </button>
          </div>
          <p class="graphed-muted note">Brush identity and lifecycle are derived from the actual <code>brushId</code> parameters of registered commands. Selecting a command shows and edits its real parameters; ApplyBrush snapshots remain complete and immutable per command.</p>
        </section>
      </template>

      <!-- Sequence -->
      <template v-else-if="selectedNode.kind === 'sequence' && selectedSequence">
        <section class="graphed-insp-section">
          <div class="graphed-insp-title-row">
            <h3>{{ selectedSequence.name }}</h3>
            <span class="graphed-muted">Sequence {{ selectedNode.data.sequenceIndex + 1 }}</span>
          </div>
          <div class="graphed-insp-actions">
            <button class="graphed-btn" @click="duplicateSeq">Duplicate</button>
            <button class="graphed-btn danger" :disabled="(project.sequences?.length || 0) <= 1" @click="deleteSeq">Delete</button>
          </div>
          <div class="graphed-fields-grid">
            <FieldEditor :field="{ key: 'name', label: 'Name', type: 'string' }"
              :model-value="selectedSequence.name"
              @change="(v) => setSequenceField(seqIndex, 'name', v)" />
            <FieldEditor :field="{ key: 'duration', label: 'Duration (s)', type: 'number', min: 0, step: 0.1 }"
              :model-value="selectedSequence.duration"
              @change="(v) => setSequenceField(seqIndex, 'duration', v)" />
            <FieldEditor :field="{ key: 'transitionType', label: 'Transition Type', type: 'enum', options: [{ value: 'cut', label: 'Cut' }, { value: 'crossfade', label: 'CrossFade' }] }"
              :model-value="selectedSequence.transition?.type || 'cut'"
              @change="(v) => setSequenceField(seqIndex, ['transition', 'type'], v)" />
            <FieldEditor :field="{ key: 'transitionDuration', label: 'Transition Duration (s)', type: 'number', min: 0, step: 0.05, help: 'CrossFade overlap uses the outgoing sequence transition duration clamped by both sequence lengths.' }"
              :model-value="selectedSequence.transition?.duration ?? 1"
              @change="(v) => setSequenceField(seqIndex, ['transition', 'duration'], v)" />
            <FieldEditor :field="{ key: 'wallDestruction', label: 'Wall Destruction Enabled', type: 'boolean' }"
              :model-value="!!selectedSequence.wallDestruction?.enabled"
              @change="(v) => setSequenceField(seqIndex, ['wallDestruction', 'enabled'], v)" />
            <FieldEditor :field="{ key: 'realBrickDestruction', label: 'Real Brick Destruction Enabled', type: 'boolean' }"
              :model-value="!!selectedSequence.realBrickDestruction?.enabled"
              @change="(v) => setSequenceField(seqIndex, ['realBrickDestruction', 'enabled'], v)" />
          </div>
          <div class="graphed-kv" style="margin-top:8px">
            <b>time range</b><span>{{ fmt(selectedNode.data.timeRange?.start) }}s → {{ fmt((selectedNode.data.timeRange?.start || 0) + (selectedNode.data.timeRange?.duration || 0)) }}s</span>
            <b>tracks</b><span>{{ selectedSequence.tracks?.length || 0 }}</span>
            <b>overlays</b><span>{{ selectedSequence.overlayLayers?.length || 0 }} layer(s)</span>
          </div>
        </section>
        <section class="graphed-insp-section">
          <h4>Camera rig</h4>
          <div class="graphed-fields-grid">
            <FieldEditor v-for="f in cameraFields" :key="f.key" :field="f"
              :model-value="selectedSequence.camera?.[f.key]"
              @change="(v) => setSequenceField(seqIndex, ['camera', f.key], v)" />
          </div>
        </section>
        <section class="graphed-insp-section">
          <h4>Sequence render settings</h4>
          <RenderSettingsEditor :settings="selectedSequence.renderSettings || {}" scope="sequence" :sequence-index="seqIndex"
            @change="(key, value) => setRenderSettingField('sequence', seqIndex, key, value)" />
        </section>
        <section class="graphed-insp-section">
          <h4>Tracks ({{ selectedSequence.tracks?.length || 0 }})</h4>
          <div class="graphed-list-buttons">
            <button v-for="(t, ti) in selectedSequence.tracks || []" :key="ti" class="graphed-link"
              @click="navigateToNode(`track:${seqIndex}:${ti}`)">
              {{ t.displayName || t.propertyId }} <small>{{ t.propertyId }} · {{ t.keyframes?.length || 0 }} key(s)</small>
            </button>
          </div>
        </section>
      </template>

      <!-- Track -->
      <template v-else-if="selectedNode.kind === 'track' && selectedTrack">
        <section class="graphed-insp-section">
          <div class="graphed-insp-title-row">
            <div>
              <h3>{{ selectedTrack.displayName || selectedTrack.propertyId }}</h3>
              <div class="graphed-muted">Sequence {{ seqIndex + 1 }} · track {{ trackIndex }}</div>
            </div>
            <div class="graphed-insp-actions">
              <button class="graphed-btn" @click="navigateToNode(`sequence:${seqIndex}`)">Sequence</button>
              <button class="graphed-btn danger" @click="deleteTrack">Delete track</button>
            </div>
          </div>
          <div class="graphed-fields-grid">
            <FieldEditor :field="{ key: 'propertyId', label: 'Property ID', type: 'string' }"
              :model-value="selectedTrack.propertyId"
              @change="(v) => setTrackField(seqIndex, trackIndex, 'propertyId', v)" />
            <FieldEditor :field="{ key: 'targetId', label: 'Target ID', type: 'string' }"
              :model-value="selectedTrack.targetId || selectedTrack.propertyId"
              @change="(v) => setTrackField(seqIndex, trackIndex, 'targetId', v)" />
            <FieldEditor :field="{ key: 'displayName', label: 'Display Name', type: 'string' }"
              :model-value="selectedTrack.displayName"
              @change="(v) => setTrackField(seqIndex, trackIndex, 'displayName', v)" />
            <FieldEditor :field="{ key: 'enabled', label: 'Enabled', type: 'boolean' }"
              :model-value="selectedTrack.enabled !== false"
              @change="(v) => setTrackField(seqIndex, trackIndex, 'enabled', v)" />
            <FieldEditor :field="{ key: 'valueType', label: 'Value Type', type: 'enum', options: enumSelect('valueTypes') }"
              :model-value="selectedTrack.valueType"
              @change="(v) => setTrackField(seqIndex, trackIndex, 'valueType', v)" />
            <FieldEditor :field="{ key: 'defaultInterpolation', label: 'Default Interpolation', type: 'enum', options: enumSelect('interpolationModes', ['inherit']) }"
              :model-value="selectedTrack.defaultInterpolation"
              @change="(v) => setTrackField(seqIndex, trackIndex, 'defaultInterpolation', v)" />
            <FieldEditor :field="{ key: 'extrapolation', label: 'Extrapolation', type: 'enum', options: enumSelect('extrapolationModes') }"
              :model-value="selectedTrack.extrapolation"
              @change="(v) => setTrackField(seqIndex, trackIndex, 'extrapolation', v)" />
          </div>
        </section>

        <section class="graphed-insp-section">
          <h4>Keyframes ({{ (selectedTrack.keyframes || []).length }})</h4>
          <div class="graphed-insp-actions">
            <button class="graphed-btn" @click="addKeyframeHere">Add keyframe at playhead</button>
          </div>
          <div class="graphed-list-buttons">
            <button v-for="(k, ki) in selectedTrack.keyframes || []" :key="ki" class="graphed-link"
              @click="navigateToNode(`keyframe:${seqIndex}:${trackIndex}:${ki}`)">
              #{{ ki }} · t={{ fmt(k.time, 3) }}s · {{ formatVal(k.value) }} <small>{{ k.interpolation || 'inherit' }}</small>
            </button>
          </div>
        </section>

        <section class="graphed-insp-section">
          <h4>Modifiers (evaluated in order)</h4>
          <div class="graphed-insp-actions">
            <button class="graphed-btn" @click="addModifierAction(seqIndex, trackIndex)">Add modifier</button>
          </div>
          <div v-for="(mod, mi) in selectedTrack.modifiers || []" :key="mi" class="graphed-card">
            <div class="graphed-card-head">
              <b>Modifier {{ mi + 1 }} · {{ mod.type }}</b>
              <div class="graphed-insp-actions">
                <button class="graphed-btn ghost" :disabled="mi === 0" @click="moveModifierAction(seqIndex, trackIndex, mi, mi - 1)">↑</button>
                <button class="graphed-btn ghost" :disabled="mi === (selectedTrack.modifiers.length - 1)" @click="moveModifierAction(seqIndex, trackIndex, mi, mi + 1)">↓</button>
                <button class="graphed-btn danger" @click="removeModifierAction(seqIndex, trackIndex, mi)">Remove</button>
              </div>
            </div>
            <div class="graphed-fields-grid">
              <FieldEditor v-for="f in modifierFields" :key="f.key" :field="f"
                :model-value="mod[f.key]"
                @change="(v) => setModifierField(seqIndex, trackIndex, mi, f.key, v)" />
            </div>
          </div>
        </section>

        <section class="graphed-insp-section">
          <h4>Constraints (post-evaluation order)</h4>
          <div class="graphed-insp-actions">
            <button class="graphed-btn" @click="addConstraintAction(seqIndex, trackIndex)">Add constraint</button>
          </div>
          <div v-for="(c, ci) in selectedTrack.constraints || []" :key="ci" class="graphed-card">
            <div class="graphed-card-head">
              <b>Constraint {{ ci + 1 }}</b>
              <button class="graphed-btn danger" @click="removeConstraintAction(seqIndex, trackIndex, ci)">Remove</button>
            </div>
            <div class="graphed-fields-grid">
              <FieldEditor :field="{ key: 'type', label: 'Type', type: 'string' }" :model-value="c.type"
                @change="(v) => setConstraintField(seqIndex, trackIndex, ci, 'type', v)" />
              <FieldEditor :field="{ key: 'enabled', label: 'Enabled', type: 'boolean' }" :model-value="c.enabled !== false"
                @change="(v) => setConstraintField(seqIndex, trackIndex, ci, 'enabled', v)" />
              <FieldEditor :field="{ key: 'parameters', label: 'Parameters', type: 'json' }" :model-value="c.parameters || {}"
                @change="(v) => setConstraintField(seqIndex, trackIndex, ci, 'parameters', v)" />
            </div>
          </div>
        </section>
      </template>

      <!-- Keyframe -->
      <template v-else-if="selectedNode.kind === 'keyframe' && selectedKeyframe">
        <section class="graphed-insp-section">
          <div class="graphed-insp-title-row">
            <div>
              <h3>Keyframe {{ keyIndex }}</h3>
              <div class="graphed-muted">{{ selectedNode.data.summary }}</div>
            </div>
            <div class="graphed-insp-actions">
              <button class="graphed-btn" @click="navigateToNode(`track:${seqIndex}:${trackIndex}`)">Track</button>
              <button class="graphed-btn" @click="duplicateKeyframeAction(seqIndex, trackIndex, keyIndex)">Duplicate</button>
              <button class="graphed-btn danger" @click="deleteKeyframe">Delete</button>
            </div>
          </div>
          <div class="graphed-fields-grid">
            <FieldEditor :field="{ key: 'time', label: 'Time in sequence (s)', type: 'number', min: 0, step: 0.001 }"
              :model-value="selectedKeyframe.time"
              @change="(v) => setKeyframeField(seqIndex, trackIndex, keyIndex, 'time', v)" />
            <FieldEditor :field="keyframeValueField" :model-value="keyframeEditorValue"
              @change="onKeyframeValueChange" />
            <FieldEditor :field="{ key: 'interpolation', label: 'Outgoing Interpolation', type: 'enum', options: enumSelect('interpolationModes') }"
              :model-value="selectedKeyframe.interpolation || 'inherit'"
              @change="(v) => setKeyframeField(seqIndex, trackIndex, keyIndex, 'interpolation', v)" />
            <FieldEditor :field="{ key: 'useCustomTangents', label: 'Custom Tangents', type: 'boolean' }"
              :model-value="!!selectedKeyframe.useCustomTangents"
              @change="(v) => setKeyframeField(seqIndex, trackIndex, keyIndex, 'useCustomTangents', v)" />
          </div>
          <div v-if="selectedKeyframe.useCustomTangents" class="graphed-fields-grid">
            <FieldEditor :field="tangentField('In Tangent')" :model-value="tangentEditorValue('inTangent')"
              @change="(v) => onTangentChange('inTangent', v)" />
            <FieldEditor :field="tangentField('Out Tangent')" :model-value="tangentEditorValue('outTangent')"
              @change="(v) => onTangentChange('outTangent', v)" />
          </div>
          <div class="graphed-fields-grid">
            <FieldEditor :field="{ key: 'bezierIn', label: 'Bezier In Handle', type: 'vec2', step: 0.01 }"
              :model-value="selectedKeyframe.bezierIn || [0.3333, 0.3333]"
              @change="(v) => setKeyframeField(seqIndex, trackIndex, keyIndex, 'bezierIn', v)" />
            <FieldEditor :field="{ key: 'bezierOut', label: 'Bezier Out Handle', type: 'vec2', step: 0.01 }"
              :model-value="selectedKeyframe.bezierOut || [0.3333, 0.3333]"
              @change="(v) => setKeyframeField(seqIndex, trackIndex, keyIndex, 'bezierOut', v)" />
          </div>
          <p class="graphed-muted note">Inherit uses the owning track default interpolation. Dragging a keyframe on the timeline changes only its time; its value is preserved.</p>
        </section>
      </template>

      <!-- Render settings node -->
      <template v-else-if="selectedNode.kind === 'render'">
        <section class="graphed-insp-section">
          <h3>{{ selectedNode.label }}</h3>
          <div class="graphed-kv">
            <b>scope</b><span>{{ selectedNode.data.scope }}</span>
            <b>settings</b><span>{{ selectedNode.data.summary }}</span>
          </div>
        </section>
        <section class="graphed-insp-section">
          <RenderSettingsEditor :settings="renderSettingsObject" :scope="selectedNode.data.scope"
            :sequence-index="selectedNode.data.scope === 'sequence' ? selectedNode.data.sequenceIndex : -1"
            @change="onRenderSettingChange" />
        </section>
      </template>

      <!-- Simulation -->
      <template v-else-if="selectedNode.kind === 'simulation'">
        <section class="graphed-insp-section">
          <h3>Simulation Timeline</h3>
          <div class="graphed-fields-grid">
            <FieldEditor :field="{ key: 'fixedTimeStep', label: 'Fixed Time Step (s, 0 = frame)', type: 'number', min: 0, step: 0.001 }"
              :model-value="simulation.fixedTimeStep ?? 0"
              @change="(v) => setSimulationField('fixedTimeStep', v)" />
            <FieldEditor :field="{ key: 'seed', label: 'Seed', type: 'string' }"
              :model-value="String(simulation.seed ?? '0')"
              @change="(v) => setSimulationField('seed', v)" />
            <FieldEditor :field="{ key: 'deterministic', label: 'Deterministic', type: 'boolean' }"
              :model-value="simulation.deterministic !== false"
              @change="(v) => setSimulationField('deterministic', v)" />
            <FieldEditor :field="{ key: 'checkpointsEnabled', label: 'Checkpoints Enabled', type: 'boolean' }"
              :model-value="simulation.checkpointsEnabled !== false"
              @change="(v) => setSimulationField('checkpointsEnabled', v)" />
          </div>
        </section>
        <section class="graphed-insp-section">
          <h4>Simulation blocks</h4>
          <details v-for="block in simulationBlocks" :key="block" class="graphed-inspector-group">
            <summary><span>{{ block }}</span></summary>
            <FieldEditor :field="{ key: block, label: block, type: 'json' }"
              :model-value="simulation[block] || {}"
              @change="(v) => setSimulationField(block, v)" />
          </details>
        </section>
      </template>

      <!-- Scene recipe -->
      <template v-else-if="selectedNode.kind === 'recipe'">
        <section class="graphed-insp-section">
          <h3>Scene Recipe</h3>
          <p class="graphed-muted note">The recipe describes how the scene is reconstructed. Octree/GPU payloads are forbidden and never serialized in animation projects.</p>
          <div class="graphed-fields-grid">
            <FieldEditor v-for="f in recipeFields.filter(x => x.type !== 'json')" :key="f.key" :field="f"
              :model-value="recipe[f.key]"
              @change="(v) => setRecipeField(f.key, v)" />
          </div>
        </section>
        <section class="graphed-insp-section">
          <h4>Recipe data blocks (JSON)</h4>
          <details v-for="f in recipeFields.filter(x => x.type === 'json')" :key="f.key" class="graphed-inspector-group">
            <summary><span>{{ f.label }}</span></summary>
            <FieldEditor :field="f" :model-value="recipe[f.key]"
              @change="(v) => setRecipeField(f.key, v)" />
          </details>
          <div v-if="unknownRecipeKeys.length" class="graphed-preserve-note">
            Preserved unknown recipe fields: {{ unknownRecipeKeys.join(', ') }}
          </div>
        </section>
      </template>

      <!-- Resource -->
      <template v-else-if="selectedNode.kind === 'resource'">
        <section class="graphed-insp-section">
          <h3>{{ selectedNode.label }}</h3>
          <div class="graphed-kv">
            <b>key</b><span>{{ selectedNode.data.resourceKey }}</span>
            <b>kind</b><span>{{ selectedNode.data.resourceKind }}</span>
            <b>summary</b><span>{{ selectedNode.data.summary }}</span>
          </div>
          <p class="graphed-muted note">Scene resource declarations live in <code>sceneRecipe</code> (dynamic layers, objects, materials, assets). Open the Scene Recipe node to inspect or edit the full JSON blocks.</p>
          <button class="graphed-btn" @click="navigateToNode('recipe')">Open Scene Recipe</button>
        </section>
      </template>

      <!-- Property node -->
      <template v-else-if="selectedNode.kind === 'property'">
        <section class="graphed-insp-section">
          <h3>{{ selectedNode.label }}</h3>
          <div class="graphed-kv">
            <b>display name</b><span>{{ selectedNode.data.displayName }}</span>
            <b>category</b><span>{{ selectedNode.data.category }}</span>
            <b>value type</b><span>{{ selectedNode.data.valueType }}</span>
            <b>range</b><span>{{ selectedNode.data.descriptor?.hasRange ? `${selectedNode.data.descriptor.minValue} .. ${selectedNode.data.descriptor.maxValue}` : 'unbounded' }}</span>
            <b>default interp</b><span>{{ selectedNode.data.descriptor?.defaultInterpolation || '—' }}</span>
            <b>note</b><span>{{ selectedNode.data.descriptor?.note || '—' }}</span>
          </div>
          <p class="graphed-muted note">Tracks linked to this property drive the engine's registered property resolver at playback/render time. Double-click or use the timeline to navigate tracks.</p>
        </section>
      </template>

      <!-- Project -->
      <template v-else-if="selectedNode.kind === 'project'">
        <section class="graphed-insp-section">
          <h3>Project</h3>
          <div class="graphed-fields-grid">
            <FieldEditor :field="{ key: 'name', label: 'Project Name', type: 'string' }"
              :model-value="project.name"
              @change="setProjectName" />
            <FieldEditor :field="{ key: 'description', label: 'Description', type: 'textarea' }"
              :model-value="project.metadata?.description || ''"
              @change="(v) => setProjectField(['metadata', 'description'], v)" />
            <FieldEditor :field="{ key: 'duration', label: 'Project Duration (s)', type: 'number', min: 0, step: 0.1 }"
              :model-value="project.duration"
              @change="(v) => setProjectField('duration', v)" />
            <FieldEditor :field="{ key: 'looping', label: 'Looping', type: 'boolean' }"
              :model-value="!!project.looping"
              @change="(v) => setProjectField('looping', v)" />
            <FieldEditor :field="{ key: 'fpsNum', label: 'Frame Rate Numerator', type: 'integer', min: 1 }"
              :model-value="project.frameRate?.numerator ?? 30"
              @change="(v) => setProjectField('frameRate', { numerator: Math.max(1, v), denominator: project.frameRate?.denominator || 1, value: Math.max(1, v) / (project.frameRate?.denominator || 1) })" />
            <FieldEditor :field="{ key: 'fpsDen', label: 'Frame Rate Denominator', type: 'integer', min: 1 }"
              :model-value="project.frameRate?.denominator ?? 1"
              @change="(v) => setProjectField('frameRate', { numerator: project.frameRate?.numerator || 30, denominator: Math.max(1, v), value: (project.frameRate?.numerator || 30) / Math.max(1, v) })" />
          </div>
          <div class="graphed-kv" style="margin-top:8px">
            <b>format version</b><span>{{ project.version }}</span>
            <b>scene</b><span>{{ project.scene?.title || '—' }} ({{ project.scene?.path || '—' }})</span>
            <b>sequences</b><span>{{ project.sequences?.length || 0 }}</span>
            <b>commands</b><span>{{ project.commandLog?.commands?.length || 0 }}</span>
            <b>audio tracks</b><span>{{ project.audioTracks?.length || 0 }}</span>
            <b>unknown fields</b><span>{{ unknownProjectKeys.join(', ') || 'none' }}</span>
          </div>
          <div class="graphed-insp-actions">
            <button class="graphed-btn" @click="addSequenceAction">Add sequence</button>
          </div>
        </section>
      </template>

      <template v-else>
        <section class="graphed-insp-section">
          <h3>{{ selectedNode.label }}</h3>
          <div class="graphed-kv">
            <b>kind</b><span>{{ selectedNode.kind }}</span>
            <b>summary</b><span>{{ selectedNode.data?.summary || '—' }}</span>
          </div>
        </section>
      </template>
    </div>
  </aside>
</template>

<script setup>
import { ref, computed, watch } from 'vue';
import FieldEditor from './FieldEditor.vue';
import RenderSettingsEditor from './RenderSettingsEditor.vue';
import {
  project, registry, selectedNode, selectedNodes, selectedEdge,
  graphModel, commandMetaByType, propertyMetaById,
  editCommandParameter, setCommandBaseField, duplicateCommandById, deleteCommandById,
  addCommandDependency, removeCommandDependency, removeSelectedDependency,
  navigateToNode, actionError, currentTimeSeconds, timelineModel,
  replaceCommandObject, setProjectName, setProjectField,
  setSequenceField, setRenderSettingField, setSimulationField, setRecipeField,
  addSequenceAction, duplicateSequenceAction, removeSequenceAction,
  addTrackAction, removeTrackAction, setTrackField,
  addModifierAction, removeModifierAction, moveModifierAction, setModifierField,
  addConstraintAction, removeConstraintAction, setConstraintField,
  addKeyframeAction, removeKeyframeAction, duplicateKeyframeAction,
  setKeyframeField, setKeyframeValueComponents,
  cloneJson,
  nodeIssues as nodeIssuesFor,
} from '../../animation/animationStore.js';
import {
  cloneJson as clone, findCommand, commandLog, makeAnimationValueJson,
  valueComponents, formatAnimationValue, setAnimationValueComponents,
  getPath,
} from '../../animation/projectAdapter.js';

const newDependencyId = ref('');
const addParamKey = ref('');
const rawCommandText = ref('');
const rawCommandError = ref('');

function fmt(v, d = 2) {
  const n = Number(v);
  return Number.isFinite(n) ? n.toFixed(d) : '—';
}

// ── Selected node routing ──────────────────────────────────────────────────

const nodeKind = computed(() => selectedNode.value?.kind || '');
const cmdId = computed(() => selectedNode.value?.data?.commandId || '');
const selectedCommand = computed(() => cmdId.value ? findCommand(project.value, cmdId.value).command : null);
const commandMeta = computed(() => selectedCommand.value ? commandMetaByType.value.get(selectedCommand.value.type) : null);
const nodeIssues = computed(() => selectedNode.value ? nodeIssuesFor(selectedNode.value.id) : []);
const nodeIssuesList = nodeIssues;

const nodeStatusClass = computed(() => {
  const issues = nodeIssuesList.value;
  if (issues.some((i) => i.severity === 'error')) return 'error';
  if (issues.some((i) => i.severity === 'warning')) return 'warn';
  if (selectedCommand.value?.status && selectedCommand.value.status !== 'pending') return selectedCommand.value.status;
  return 'ok';
});
const nodeStatusLabel = computed(() => {
  const issues = nodeIssuesList.value;
  if (issues.some((i) => i.severity === 'error')) return 'invalid';
  if (issues.some((i) => i.severity === 'warning')) return 'warning';
  return selectedCommand.value?.status || 'valid';
});

// For template convenience alias.
const nodeIssuesListForTemplate = nodeIssuesList;
void nodeIssuesListForTemplate;

// ── Command helpers ────────────────────────────────────────────────────────

const paramSchemaFields = computed(() => {
  const fields = commandMeta.value?.fields;
  return Array.isArray(fields) ? fields : [];
});
const params = computed(() => (selectedCommand.value?.parameters && typeof selectedCommand.value.parameters === 'object')
  ? selectedCommand.value.parameters : {});
const presentSchemaFields = computed(() => paramSchemaFields.value.filter((f) =>
  Object.prototype.hasOwnProperty.call(params.value, f.key)));
const missingRequiredFields = computed(() => paramSchemaFields.value.filter((f) =>
  f.required && !Object.prototype.hasOwnProperty.call(params.value, f.key)));
const absentSchemaFields = computed(() => paramSchemaFields.value.filter((f) =>
  !Object.prototype.hasOwnProperty.call(params.value, f.key) && !f.required));
const unknownParamKeys = computed(() => {
  const known = new Set(paramSchemaFields.value.map((f) => f.key));
  return Object.keys(params.value).filter((k) => !known.has(k));
});
const missingDependencies = computed(() => {
  const ids = new Set(commandLog(project.value).commands.map((c) => c.id));
  return (selectedCommand.value?.dependencies || []).filter((d) => !ids.has(d));
});
const dependencyCandidates = computed(() => {
  const cur = selectedCommand.value;
  if (!cur) return [];
  const deps = new Set(cur.dependencies || []);
  return commandLog(project.value).commands.filter((c) => c && c.id !== cur.id && !deps.has(c.id));
});
const selectedBrushId = computed(() => {
  const c = selectedCommand.value;
  if (!c) return '';
  if (c.parameters && typeof c.parameters.brushId === 'string' && c.parameters.brushId) return c.parameters.brushId;
  if (String(c.type || '').includes('Brush') && c.target) return c.target;
  return '';
});
const brushLifecycle = computed(() => {
  const bid = selectedBrushId.value;
  if (!bid) return [];
  return commandLog(project.value).commands.filter((c) => c && (
    (c.parameters && c.parameters.brushId === bid) ||
    (String(c.type || '').includes('Brush') && c.target === bid)
  )).map((c) => ({
    id: c.id, type: c.type, time: Number(c.time) || 0,
    role: brushRoleOf(c.type),
  })).sort((a, b) => a.time - b.time || a.id.localeCompare(b.id));
});
const brushHubNodeId = computed(() => {
  const bid = selectedBrushId.value;
  if (!bid) return '';
  const node = graphModel.value.nodes.find((n) => n.kind === 'brush' && n.data?.brushId === bid);
  return node?.id || '';
});

function brushRoleOf(type) {
  const map = {
    CreateBrush: 'create', EditBrush: 'edit', MoveBrush: 'move', RotateBrush: 'rotate',
    ScaleBrush: 'scale', SetBrushOperation: 'operation', SetBrushFalloff: 'falloff',
    SetBrushMaterial: 'material', ApplyBrush: 'apply', RemoveBrush: 'remove',
  };
  return map[type] || 'command';
}

function defaultForField(field) {
  if (field.default !== undefined) return clone(field.default);
  if (field.type === 'boolean') return false;
  if (field.type === 'number' || field.type === 'integer') return 0;
  if (field.type === 'string' || field.type === 'textarea') return '';
  if (field.type === 'enum') return field.options?.[0]?.value ?? '';
  if (field.type === 'vec2') return [0, 0];
  if (field.type === 'vec3') return [0, 0, 0];
  if (field.type === 'quat') return [1, 0, 0, 0];
  if (field.type === 'vec4' || field.type === 'color') return [0, 0, 0, 1];
  if (field.type === 'brushEntry') return clone(registry.value.brushEntryDefaults || {});
  return {};
}

function addParamField(field) {
  addParamKey.value = '';
  const result = editCommandParameter(cmdId.value, [field.key], defaultForField(field));
  if (result && result.ok === false) actionError.value = result.error || '';
}

function addSelectedOptionalParam() {
  const field = absentSchemaFields.value.find((f) => f.key === addParamKey.value);
  if (field) addParamField(field);
}

function removeParamField(field) {
  if (field.required) return;
  editCommandParameter(cmdId.value, [field.key], undefined);
}

function addDep() {
  if (!newDependencyId.value) return;
  const res = addCommandDependency(newDependencyId.value, cmdId.value);
  if (res && res.ok !== false) newDependencyId.value = '';
}

function removeDep(dep) {
  const res = removeCommandDependency(dep, cmdId.value);
  if (res && res.ok === false) actionError.value = res.error || '';
}

function duplicateSelectedCommand() {
  if (!cmdId.value) return;
  duplicateCommandById(cmdId.value);
}

function deleteSelectedCommand() {
  if (!cmdId.value) return;
  const res = deleteCommandById(cmdId.value);
  if (res && res.ok === false) actionError.value = res.error || '';
}

// Raw command JSON editor
function refreshRawCommand() {
  rawCommandError.value = '';
  rawCommandText.value = selectedCommand.value ? JSON.stringify(selectedCommand.value, null, 2) : '';
}
watch(() => [selectedNode.value?.id, selectedNode.value?.kind], () => { refreshRawCommand(); newDependencyId.value = ''; addParamKey.value = ''; });
watch(() => selectedCommand.value?.parameters, () => { /* raw view stays user-controlled until reload */ }, { deep: true });
function applyRawCommand() {
  rawCommandError.value = '';
  let parsed;
  try { parsed = JSON.parse(rawCommandText.value); } catch (e) {
    rawCommandError.value = `Invalid JSON: ${e.message}`;
    return;
  }
  const res = replaceCommandObject(cmdId.value, parsed);
  if (res && res.ok === false) rawCommandError.value = res.error || 'Rejected';
  else refreshRawCommand();
}

// Edges / labels
function nodeLabel(id) {
  const node = graphModel.value.nodes.find((n) => n.id === id);
  return node?.label || id;
}
function edgeKindLabel(kind) {
  const names = {
    dependency: 'Explicit Command Dependency', temporal: 'Temporal Ordering (derived)',
    'sequence-membership': 'Sequence Region Membership (derived)', contains: 'Ownership / Membership (derived)',
    property: 'Property Relationship (derived)', keyframe: 'Keyframe Ownership (derived)',
    'brush-lifecycle': 'Brush Lifecycle Relationship (derived)', target: 'Target Relationship (derived)',
    structure: 'Project Structure (derived)',
  };
  return names[kind] || kind;
}
function edgeMeaning(kind) {
  const map = {
    dependency: 'Target command depends on source command; evaluated in topological order before it, regardless of timestamps.',
    temporal: 'Derived deterministic execution order (timeSeconds, sequence, id). Not a dependency.',
    'sequence-membership': 'Derived from the command timestamp falling inside the sequence interval on the combined timeline. Display only.',
    contains: 'Structural ownership (project/sequence/track/resource).',
    property: 'Track drives the shared property descriptor.',
    keyframe: 'Keyframe belongs to this track.',
    'brush-lifecycle': 'Brush operation shares this stable brushId; shows lifecycle without a second brush state model.',
    target: 'Derived from command target/parameter ids pointing at a scene resource/property.',
    structure: 'Project composition relationship.',
  };
  return map[kind] || '';
}
function removeEdge() {
  if (!selectedEdge.value) return;
  const res = removeSelectedDependency(selectedEdge.value);
  if (res && res.ok === false) actionError.value = res.error || '';
}

// ── Sequence / track / keyframe / settings ─────────────────────────────────

const seqIndex = computed(() => {
  const d = selectedNode.value?.data;
  return Number.isInteger(d?.sequenceIndex) ? d.sequenceIndex : -1;
});
const trackIndex = computed(() => {
  const d = selectedNode.value?.data;
  return Number.isInteger(d?.trackIndex) ? d.trackIndex : -1;
});
const keyIndex = computed(() => {
  const d = selectedNode.value?.data;
  return Number.isInteger(d?.keyframeIndex) ? d.keyframeIndex : -1;
});
const selectedSequence = computed(() => {
  const idx = seqIndex.value;
  return idx >= 0 ? project.value?.sequences?.[idx] || null : null;
});
const selectedTrack = computed(() => {
  if (seqIndex.value < 0 || trackIndex.value < 0) return null;
  const raw = project.value?.sequences?.[seqIndex.value]?.tracks?.[trackIndex.value];
  if (!raw) return null;
  return {
    ...raw,
    enabled: raw.enabled !== false,
    keyframes: Array.isArray(raw.keyframes) ? raw.keyframes : [],
    modifiers: Array.isArray(raw.modifiers) ? raw.modifiers : [],
    constraints: Array.isArray(raw.constraints) ? raw.constraints : [],
  };
});
const selectedKeyframe = computed(() => {
  if (seqIndex.value < 0 || trackIndex.value < 0 || keyIndex.value < 0) return null;
  return project.value?.sequences?.[seqIndex.value]?.tracks?.[trackIndex.value]?.keyframes?.[keyIndex.value] || null;
});
const cameraFields = computed(() => registry.value.cameraConfigFields || []);
const recipe = computed(() => project.value?.sceneRecipe || {});
const recipeFields = computed(() => [
  { key: 'sceneType', label: 'Scene Type', type: 'string' },
  { key: 'sceneName', label: 'Scene Name', type: 'string' },
  { key: 'worldSize', label: 'World Size', type: 'number', min: 0.001 },
  { key: 'chunkSize', label: 'Chunk Size', type: 'number', min: 0.001 },
  { key: 'seed', label: 'Seed', type: 'string' },
  { key: 'requiredFeatures', label: 'Required Features', type: 'json' },
  { key: 'sceneConfiguration', label: 'Scene Configuration', type: 'json' },
  { key: 'terrainConfiguration', label: 'Terrain Configuration', type: 'json' },
  { key: 'initialEnvironment', label: 'Initial Environment', type: 'json' },
  { key: 'proceduralSeeds', label: 'Procedural Seeds', type: 'json' },
  { key: 'materials', label: 'Materials', type: 'json' },
  { key: 'dynamicLayers', label: 'Dynamic Layers', type: 'json' },
  { key: 'objects', label: 'Objects', type: 'json' },
  { key: 'assets', label: 'Assets', type: 'json' },
  { key: 'dependencyVersions', label: 'Dependency Versions', type: 'json' },
]);
const unknownRecipeKeys = computed(() => {
  const known = new Set(recipeFields.value.map((f) => f.key));
  return Object.keys(recipe.value).filter((k) => !known.has(k));
});
const simulation = computed(() => project.value?.simulation || {});
const simulationBlocks = ['weather', 'wind', 'water', 'clouds', 'fog', 'snow', 'dayNight', 'particles'];
const unknownProjectKeys = computed(() => {
  const known = new Set(['format','compatibilityFormat','version','metadata','name','description','engineVersion','createdUtc','scene','timeline','frameRate','duration','looping','resolution','renderSettings','activeSequence','sequences','audioTracks','sceneRecipe','commandLog','simulation']);
  return Object.keys(project.value || {}).filter((k) => !known.has(k));
});
const renderSettingsObject = computed(() => {
  const n = selectedNode.value;
  if (!n || n.kind !== 'render') return {};
  if (n.data.scope === 'sequence') {
    const idx = n.data.sequenceIndex;
    return project.value?.sequences?.[idx]?.renderSettings || {};
  }
  return project.value?.renderSettings || {};
});
function onRenderSettingChange(key, value) {
  const n = selectedNode.value;
  if (!n) return;
  setRenderSettingField(n.data.scope === 'sequence' ? 'sequence' : 'project',
    n.data.scope === 'sequence' ? n.data.sequenceIndex : -1, key, value);
}

function enumSelect(enumKey, exclude = []) {
  const values = registry.value.enums?.[enumKey] || [];
  return values.filter((v) => !exclude.includes(v)).map((v) => ({ value: v, label: v }));
}

function duplicateSeq() {
  const res = duplicateSequenceAction(seqIndex.value);
  if (res.ok) navigateToNode(`sequence:${res.index}`);
}
function deleteSeq() {
  const res = removeSequenceAction(seqIndex.value);
  if (res && res.ok === false) actionError.value = res.error || '';
  if (res.ok) clearSelectionSafe();
}
function clearSelectionSafe() {
  // selection is cleared automatically only if the node disappeared from the
  // graph; navigate to project in that case.
  navigateToNode('project');
}
function deleteTrack() {
  const res = removeTrackAction(seqIndex.value, trackIndex.value);
  if (res && res.ok === false) actionError.value = res.error || '';
  if (res.ok) navigateToNode(`sequence:${seqIndex.value}`);
}

const modifierFields = computed(() => [
  { key: 'type', label: 'Type', type: 'enum', options: enumSelect('modifierTypes') },
  { key: 'blend', label: 'Blend Mode', type: 'enum', options: enumSelect('modifierBlends') },
  { key: 'enabled', label: 'Enabled', type: 'boolean' },
  { key: 'amplitude', label: 'Amplitude (xyzw)', type: 'vec4', step: 0.01 },
  { key: 'offset', label: 'Offset (xyzw)', type: 'vec4', step: 0.01 },
  { key: 'frequency', label: 'Frequency', type: 'number', step: 0.01 },
  { key: 'phase', label: 'Phase', type: 'number', step: 0.01 },
  { key: 'seed', label: 'Seed', type: 'integer', min: 0 },
  { key: 'octaves', label: 'Octaves', type: 'integer', min: 1 },
  { key: 'lacunarity', label: 'Lacunarity', type: 'number', step: 0.01 },
  { key: 'gain', label: 'Gain', type: 'number', step: 0.01 },
  { key: 'damping', label: 'Damping', type: 'number', step: 0.01 },
]);

function addKeyframeHere() {
  const track = selectedTrack.value;
  if (!track) return;
  const info = timelineModel.value.layout.sequences[seqIndex.value];
  let localTime = Math.max(0, currentTimeSeconds.value - (info?.start || 0));
  localTime = Math.min(localTime, Math.max(0, (info?.duration || project.value?.duration || 10)));
  let value = (track.keyframes && track.keyframes[0]?.value)
    ? clone(track.keyframes[0].value)
    : makeAnimationValueJson(track.valueType || 'float', [track.valueType === 'quat' ? 1 : 0]);
  if (track.valueType === 'quat') value = makeAnimationValueJson('quat', [1, 0, 0, 0]);
  const res = addKeyframeAction(seqIndex.value, trackIndex.value, localTime, value, 'inherit');
  if (res && res.ok === false) actionError.value = res.error || '';
}

// Keyframe value editor mapping
function valueFieldForType(type, label = 'Value') {
  const t = type || 'float';
  if (t === 'bool') return { key: 'value', label, type: 'boolean' };
  if (t === 'int') return { key: 'value', label, type: 'integer' };
  if (t === 'float') return { key: 'value', label, type: 'number', step: 0.01 };
  if (t === 'vec2') return { key: 'value', label, type: 'vec2' };
  if (t === 'vec3') return { key: 'value', label, type: 'vec3' };
  if (t === 'quat') return { key: 'value', label, type: 'quat' };
  if (t === 'color') return { key: 'value', label, type: 'color' };
  return { key: 'value', label, type: 'vec4' };
}
function editorValueFromComponents(type, components) {
  const comps = Array.isArray(components) ? components : [0];
  if (type === 'bool') return comps[0] >= 0.5;
  if (type === 'int' || type === 'float') return Number(comps[0]) || 0;
  return comps;
}
function componentsFromEditorValue(type, value) {
  if (type === 'bool') return [value ? 1 : 0];
  if (type === 'int' || type === 'float') return [Number(value) || 0];
  return Array.isArray(value) ? value.map(Number) : [0];
}
const keyframeValueField = computed(() => valueFieldForType(selectedTrack.value?.valueType || selectedKeyframe.value?.value?.type || 'float'));
const keyframeEditorValue = computed(() => {
  const k = selectedKeyframe.value;
  if (!k) return 0;
  const type = k.value?.type || selectedTrack.value?.valueType || 'float';
  return editorValueFromComponents(type, valueComponents(k.value));
});
function onKeyframeValueChange(v) {
  const type = selectedTrack.value?.valueType || selectedKeyframe.value?.value?.type || 'float';
  setKeyframeValueComponents(seqIndex.value, trackIndex.value, keyIndex.value, componentsFromEditorValue(type, v));
}
function tangentField(label) {
  return valueFieldForType(selectedTrack.value?.valueType || 'float', label);
}
function tangentEditorValue(field) {
  const k = selectedKeyframe.value;
  if (!k) return 0;
  const type = selectedTrack.value?.valueType || 'float';
  const value = k[field];
  if (!value) return editorValueFromComponents(type, [0]);
  return editorValueFromComponents(type, valueComponents(value));
}
function onTangentChange(field, v) {
  const type = selectedTrack.value?.valueType || 'float';
  setKeyframeField(seqIndex.value, trackIndex.value, keyIndex.value, field, componentsFromEditorValue(type, v));
}
function deleteKeyframe() {
  const res = removeKeyframeAction(seqIndex.value, trackIndex.value, keyIndex.value);
  if (res && res.ok === false) actionError.value = res.error || '';
  if (res.ok) navigateToNode(`track:${seqIndex.value}:${trackIndex.value}`);
}
function formatVal(v) { return formatAnimationValue(v); }

void propertyMetaById;
void setAnimationValueComponents;
void getPath;
void selectedNodes;
void actionError;
</script>
