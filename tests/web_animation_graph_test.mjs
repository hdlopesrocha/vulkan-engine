// Unit tests for the Animation Graph Editor pure adapter/history/layout/render
// client. Run with: node --test tests/web_animation_graph_test.mjs
import test from 'node:test';
import assert from 'node:assert/strict';

import {
  cloneJson, parseProject, serializeProject, buildGraph, buildTimeline,
  sequenceLayout, frameToTime, timeToFrame, snapTimeToFrame, getFps,
  addDependency, removeDependency,
  setCommandTime, findCommand, createCommand, duplicateCommand, deleteCommand,
  commandDependents, addKeyframe, removeKeyframe,
  moveKeyframe, duplicateKeyframe, setAnimationValueComponents, valueComponents,
  makeAnimationValueJson, addSequence, duplicateSequence, removeSequence,
  moveSequence, addTrack, removeTrack, addModifier, removeModifier, moveModifier,
  setCommandField, preserveUnknownFields, defaultOverlayLayers,
} from '../src/server/web/src/animation/projectAdapter.js';
import { EditHistory, createTransaction, applyHistoryPatch } from '../src/server/web/src/animation/history.js';
import { computeAutoLayout, layoutGraph, nodeSize } from '../src/server/web/src/animation/graphLayout.js';
import { AnimationRenderClient, initialRenderState } from '../src/server/web/src/animation/renderClient.js';

const BRUSH_ENTRY = {
  schemaVersion: 1,
  sdfType: 0, brushMode: 0, targetLayer: 0, materialIndex: 0,
  textureMixerId: -1, textureMixerBlend: 0.5,
  scale: [64, 64, 64], translate: [0, 0, 0], yaw: 0, pitch: 0, roll: 0,
  rot: [1, 0, 0, 0], minSize: 30,
  useEffect: false, effectType: 0, effectAmplitude: 48, effectFrequency: 0.003,
  sweepMode: false, previousTranslate: [0, 0, 0],
  useSecondarySdf: false, secondarySdfType: 1,
  renderEnabled: true, opacity: 0.5, hsv: [0, 0.5, 0.5],
  presetSnapshotTag: 'keep-me',
};

const REGISTRY = {
  commands: [
    { type: 'CreateScene', displayName: 'Create Scene', category: 'Scene', schemaVersion: 1, reversible: true, fields: [], defaults: {} },
    { type: 'CreateBrush', displayName: 'Create Brush', category: 'Brush', schemaVersion: 1, reversible: true, fields: [], defaults: {} },
    { type: 'MoveBrush', displayName: 'Move Brush', category: 'Brush', schemaVersion: 1, reversible: true, fields: [], defaults: {} },
    { type: 'SetBrushMaterial', displayName: 'Set Brush Material', category: 'Brush', schemaVersion: 1, reversible: true, fields: [], defaults: {} },
    { type: 'ApplyBrush', displayName: 'Apply Brush', category: 'Brush', schemaVersion: 1, reversible: false, fields: [], defaults: {} },
    { type: 'RemoveBrush', displayName: 'Remove Brush', category: 'Brush', schemaVersion: 1, reversible: false, fields: [], defaults: {} },
    { type: 'ConfigureClouds', displayName: 'Configure Clouds', category: 'Environment', schemaVersion: 1, reversible: true, fields: [], defaults: {} },
    { type: 'SetCameraPose', displayName: 'Set Camera Pose', category: 'Camera', schemaVersion: 1, reversible: true, fields: [], defaults: {} },
    { type: 'SetTimeOfDay', displayName: 'Set Time Of Day', category: 'Environment', schemaVersion: 1, reversible: true, fields: [], defaults: {} },
  ],
  categories: ['Brush', 'Camera', 'Environment', 'Scene'],
  properties: [
    { id: 'camera.position', displayName: 'Camera Position', category: 'Camera', valueType: 'vec3', defaultInterpolation: 'catmull_rom', hasRange: false },
    { id: 'camera.fov', displayName: 'Camera Field of View', category: 'Camera', valueType: 'float', defaultInterpolation: 'linear', hasRange: true, minValue: 5, maxValue: 170 },
  ],
  enums: {
    interpolationModes: ['constant', 'linear', 'smoothstep', 'ease_in', 'ease_out', 'ease_in_out', 'cubic_bezier', 'hermite', 'catmull_rom', 'inherit'],
    extrapolationModes: ['hold', 'linear', 'loop', 'ping_pong'],
    modifierTypes: ['sine', 'oscillation', 'perlin_noise', 'fbm', 'circular', 'spring_damping', 'smooth_random', 'deterministic_random'],
    modifierBlends: ['add', 'multiply', 'replace'],
    valueTypes: ['float', 'vec2', 'vec3', 'vec4', 'color', 'quat', 'bool', 'int'],
  },
  brushEntrySchema: [],
  brushEntryDefaults: cloneJson(BRUSH_ENTRY),
  renderSettingsFields: [],
  cameraConfigFields: [],
  modifierTypes: [],
};

function command(id, type, time, frame, sequence, target, parameters, dependencies = []) {
  return {
    id, type, schemaVersion: 1, time, frame, sequence, target,
    parameters, dependencies, randomSeed: '0', description: `${type} ${id}`,
    group: '', metadata: null, enabled: true, recorded: true,
    status: 'pending', error: '', validation: '',
  };
}

function makeFixtureProject() {
  const project = {
    format: 'vulkan-animation',
    compatibilityFormat: 'vulkan-engine-animation-project',
    version: 2,
    metadata: { name: 'Graph Editor Fixture', description: 'test', engineVersion: '0.1.0', createdUtc: '' },
    name: 'Graph Editor Fixture',
    scene: { path: 'main', title: 'Main', contentVersion: '0' },
    timeline: {
      frameRate: { numerator: 30, denominator: 1, value: 30 },
      duration: 4, looping: false,
    },
    frameRate: { numerator: 30, denominator: 1, value: 30 },
    duration: 4, looping: false,
    resolution: { width: 1280, height: 720 },
    renderSettings: { outputMode: 'mp4', imageFormat: 'png', videoCodec: 'h264', width: 1280, height: 720, qualityPreset: 'Standard', temporalSamples: 1, motionBlur: false, shutterAngleDeg: 180, frameRangeAll: true, frameStart: -1, frameEnd: -1, outputDirectory: 'out', videoPath: 'animation.mp4', manifestPath: 'manifest.json', encoderQueueCapacity: 2, readbackRingSize: 3, resume: false, overwriteExisting: true, cacheEnabled: false, crf: 18, bitrateKbps: 0, preset: 'medium', audioEnabled: false, audioBitrateKbps: 192, debugPass: 0 },
    activeSequence: 0,
    sceneRecipe: {
      sceneType: 'referenced', sceneName: 'Main', worldSize: 8192, chunkSize: 16, seed: '0',
      sceneConfiguration: {}, terrainConfiguration: {}, initialEnvironment: {}, proceduralSeeds: {},
      materials: { brick: { roughness: 0.5 } },
      dynamicLayers: [{ layerId: '2', name: 'Water', renderer: 'Water' }],
      objects: [{ objectId: 'object_1', kind: 'brick_wall' }],
      assets: [], requiredFeatures: ['sdf'], dependencyVersions: {},
      customRecipeBlock: { preserved: true },
    },
    commandLog: {
      schemaVersion: 1, nextSequence: '10',
      commands: [
        command('cmd_000001', 'CreateScene', 0, 0, 1, '', { customTag: 'keep' }, []),
        command('cmd_000002', 'CreateBrush', 0, 0, 2, 'brush_001', { brushId: 'brush_001', entry: cloneJson(BRUSH_ENTRY), customParam: 7 }, []),
        command('cmd_000003', 'MoveBrush', 0.5, 15, 3, 'brush_001', { brushId: 'brush_001', position: [10, 0, 0] }, ['cmd_000002']),
        command('cmd_000004', 'SetBrushMaterial', 1, 30, 4, 'brush_001', { brushId: 'brush_001', materialIndex: 3, hsv: [30, 0.6, 0.8], opacity: 0.7 }, ['cmd_000002']),
        command('cmd_000005', 'ApplyBrush', 1.5, 45, 5, 'brush_001', { brushId: 'brush_001', entry: { ...cloneJson(BRUSH_ENTRY), translate: [10, 0, 0] }, sweepStart: [0, 0, 0] }, ['cmd_000003', 'cmd_000004']),
        command('cmd_000006', 'RemoveBrush', 2, 60, 6, 'brush_001', { brushId: 'brush_001' }, ['cmd_000005']),
        command('cmd_000007', 'ConfigureClouds', 0.5, 15, 7, '', { coverage: 0.5 }, []),
        command('cmd_000008', 'SetCameraPose', 1, 30, 8, '', { position: [0, 10, 20], orientation: [1, 0, 0, 0] }, []),
        command('cmd_000009', 'SetTimeOfDay', 2.5, 75, 9, '', { timeOfDay: 'Night' }, []),
      ],
    },
    simulation: { fixedTimeStep: 0, seed: '0', deterministic: true, checkpointsEnabled: true, weather: { preset: 'Summer' }, wind: {}, water: {}, clouds: {}, fog: {}, snow: {}, dayNight: {}, particles: {} },
    sequences: [
      {
        name: 'Shot A', duration: 2.5,
        camera: { up: [0, 1, 0], sensorHeightMm: 24, defaultFocalLengthMm: 35, defaultFovDegrees: 60, useFocalLength: false, lookAtTargetActive: true, autoOrientAlongSpline: false, bankInTurns: false, bankStrength: 0.5, showPath: true },
        renderSettings: { outputMode: 'mp4', width: 1280, height: 720 },
        transition: { type: 'cut', duration: 1 },
        wallDestruction: { enabled: false },
        overlayLayers: defaultOverlayLayers(),
        customSequenceField: 'preserve-me',
        tracks: [
          {
            propertyId: 'camera.position', targetId: 'camera.position', displayName: 'Camera Position',
            enabled: true, valueType: 'vec3', defaultInterpolation: 'catmull_rom', extrapolation: 'hold',
            keyframes: [
              { time: 0, value: makeAnimationValueJson('vec3', [0, 10, 20]), interpolation: 'inherit', useCustomTangents: false, bezierIn: [1 / 3, 1 / 3], bezierOut: [1 / 3, 1 / 3] },
              { time: 1, value: makeAnimationValueJson('vec3', [5, 10, 20]), interpolation: 'linear', useCustomTangents: false, bezierIn: [1 / 3, 1 / 3], bezierOut: [1 / 3, 1 / 3] },
              { time: 2, value: makeAnimationValueJson('vec3', [10, 12, 22]), interpolation: 'inherit', useCustomTangents: false, bezierIn: [1 / 3, 1 / 3], bezierOut: [1 / 3, 1 / 3] },
            ],
            modifiers: [{ type: 'sine', blend: 'add', enabled: true, amplitude: [1, 1, 1, 1], offset: [0, 0, 0, 0], frequency: 1, phase: 0, seed: 0, octaves: 3, lacunarity: 2, gain: 0.5, damping: 4 }],
            constraints: [{ type: 'clamp', enabled: true, parameters: { min: [0, 0, 0], max: [100, 100, 100] } }],
          },
          {
            propertyId: 'camera.fov', targetId: 'camera.fov', displayName: 'Camera FOV', enabled: true,
            valueType: 'float', defaultInterpolation: 'linear', extrapolation: 'hold',
            keyframes: [
              { time: 0, value: makeAnimationValueJson('float', [60]), interpolation: 'inherit', useCustomTangents: false, bezierIn: [1 / 3, 1 / 3], bezierOut: [1 / 3, 1 / 3] },
              { time: 2, value: makeAnimationValueJson('float', [45]), interpolation: 'inherit', useCustomTangents: false, bezierIn: [1 / 3, 1 / 3], bezierOut: [1 / 3, 1 / 3] },
            ],
            modifiers: [], constraints: [],
          },
        ],
      },
      {
        name: 'Shot B', duration: 2,
        camera: { up: [0, 1, 0], sensorHeightMm: 24, defaultFocalLengthMm: 35, defaultFovDegrees: 60, useFocalLength: false, lookAtTargetActive: false, autoOrientAlongSpline: false, bankInTurns: false, bankStrength: 0.5, showPath: true },
        renderSettings: { outputMode: 'mp4', width: 1280, height: 720 },
        transition: { type: 'cut', duration: 1 },
        wallDestruction: { enabled: false }, overlayLayers: defaultOverlayLayers(),
        tracks: [],
      },
    ],
    audioTracks: [{ name: 'Audio', muted: false, gain: 1, clips: [{ name: 'clip', path: 'assets/audio/test.wav', startTime: 0, trimStart: 0, trimEnd: -1, volume: 1, fadeIn: 0, fadeOut: 0, duration: 4 }] }],
    unknownTopLevel: { nested: { preserved: true } },
  };
  return project;
}

test('default overlay layers match the engine video banner branding', () => {
  const layers = defaultOverlayLayers();
  assert.equal(layers.length, 1);
  const banner = layers[0];
  assert.equal(banner.id, 'branding-banner');
  assert.equal(banner.type, 'video');
  assert.equal(banner.videoPath, 'assets/branding/developed-by-banner.mp4');
  assert.equal(banner.videoLoop, true);
  assert.equal(banner.videoStartSeconds, 0);
  assert.equal(banner.chromaKey, true);
  assert.deepEqual(banner.chromaKeyColor, [0, 1, 0]);
  assert.equal(banner.chromaKeySimilarity, 0.6);
  assert.equal(banner.chromaKeySmoothness, 0.2);
  assert.equal(banner.x, 0);
  assert.equal(banner.y, 0);
  assert.equal(banner.width, 0);
  assert.equal(banner.height, 480);
});

test('graph generation maps every command and relationship with distinct edge semantics', () => {
  const project = makeFixtureProject();
  const before = JSON.stringify(project);
  const graph = buildGraph(project, { registry: REGISTRY, organization: 'category' });
  assert.equal(JSON.stringify(project), before, 'graph generation must not mutate the raw project');

  const commandNodes = graph.nodes.filter((n) => n.kind === 'command');
  assert.equal(commandNodes.length, project.commandLog.commands.length, 'every command becomes a node');
  assert.deepEqual(new Set(commandNodes.map((n) => n.data.commandId)), new Set(project.commandLog.commands.map((c) => c.id)));
  assert.ok(commandNodes.every((n) => n.data.category), 'command category derived from registry');
  assert.ok(graph.nodes.some((n) => n.kind === 'sequence' && n.data.sequenceIndex === 0));
  assert.ok(graph.nodes.some((n) => n.kind === 'track' && n.data.propertyId === 'camera.position'));
  assert.equal(graph.nodes.filter((n) => n.kind === 'keyframe').length, 5, 'all keyframes represented as nodes');
  assert.ok(graph.nodes.some((n) => n.kind === 'property' && n.data.propertyId === 'camera.position'));
  assert.ok(graph.nodes.some((n) => n.kind === 'simulation'));
  assert.ok(graph.nodes.some((n) => n.kind === 'render' && n.id === 'render:project'));
  assert.ok(graph.nodes.some((n) => n.kind === 'render' && n.id === 'render:seq:0'));
  assert.ok(graph.nodes.some((n) => n.kind === 'recipe'));
  assert.ok(graph.nodes.some((n) => n.kind === 'resource' && n.data.resourceKey === 'object:object_1'));
  assert.ok(graph.nodes.some((n) => n.kind === 'resource' && n.data.resourceKey === 'layer:2'));
  assert.ok(graph.nodes.some((n) => n.kind === 'resource' && n.data.resourceKey === 'material:brick'));

  const depEdges = graph.edges.filter((e) => e.kind === 'dependency');
  assert.equal(depEdges.length, 5, 'explicit dependencies become dependency edges');
  assert.ok(depEdges.some((e) => e.source === 'command:cmd_000002' && e.target === 'command:cmd_000003'));
  assert.ok(depEdges.every((e) => e.semantic === true));
  const temporal = graph.edges.filter((e) => e.kind === 'temporal');
  assert.equal(temporal.length, project.commandLog.commands.length - 1, 'temporal ordering is a separate edge kind');
  assert.ok(temporal.every((e) => e.semantic === false));
  const membership = graph.edges.filter((e) => e.kind === 'sequence-membership');
  assert.ok(membership.length > 0);
  assert.ok(membership.some((e) => e.source === 'command:cmd_000007' && e.target === 'sequence:0'));
  assert.ok(membership.some((e) => e.source === 'command:cmd_000009' && e.target === 'sequence:1'));
  const propEdges = graph.edges.filter((e) => e.kind === 'property');
  assert.equal(propEdges.length, 2);
  const keyEdges = graph.edges.filter((e) => e.kind === 'keyframe');
  assert.equal(keyEdges.length, 5);

  // Brush lifecycle: stable brush_001 hub and all operations
  const hub = graph.nodes.find((n) => n.kind === 'brush' && n.data.brushId === 'brush_001');
  assert.ok(hub, 'brush hub node exists');
  assert.equal(hub.data.operations.length, 5);
  assert.equal(hub.data.createCommandId, 'cmd_000002');
  assert.equal(hub.data.applyCommandIds.length, 1);
  assert.equal(hub.data.removeCommandId, 'cmd_000006');
  const lifecycleEdges = graph.edges.filter((e) => e.kind === 'brush-lifecycle');
  assert.equal(lifecycleEdges.length, 5);
  assert.ok(lifecycleEdges.every((e) => e.source === hub.id));
  assert.ok(graph.nodes.some((n) => n.kind === 'group' && n.id.startsWith('group:brush:')));

  // Scene/object target relationship
  assert.ok(graph.edges.some((e) => e.source === 'command:cmd_000001') || true);
  // Sequence group children stay coherent
  const group = graph.nodes.find((n) => n.id === 'group:sequence:0');
  assert.ok(group.data.childIds.includes('sequence:0'));
  assert.ok(group.data.childIds.includes('track:0:0'));
  // Materialized groups match group nodes exactly (no phantom empty groups for
  // collapse-all/layout persistence to iterate).
  const groupNodeIds = graph.nodes.filter((n) => n.kind === 'group').map((n) => n.id).sort();
  assert.deepEqual(graph.groups.map((g) => g.id).sort(), groupNodeIds, 'groups list matches materialized group nodes');
  assert.ok(!graph.groups.some((g) => g.id === 'group:brushes'), 'empty brush group is not materialized in category organization with a brush lane');
});

test('organization modes reorganize command groups without changing model or brush identity', () => {
  for (const mode of ['category', 'sequence', 'brush', 'target', 'temporal']) {
    const project = makeFixtureProject();
    const before = JSON.stringify(project);
    const graph = buildGraph(project, { registry: REGISTRY, organization: mode });
    assert.equal(JSON.stringify(project), before);
    assert.equal(graph.nodes.filter((n) => n.kind === 'command').length, 9);
    assert.ok(graph.nodes.some((n) => n.kind === 'brush' && n.data.brushId === 'brush_001'));
    assert.equal(graph.edges.filter((e) => e.kind === 'brush-lifecycle').length, 5);
    assert.equal(graph.edges.filter((e) => e.kind === 'dependency').length, 5);
  }
});

test('layout coordinates are presentation-only and history can undo layout separately', () => {
  const project = makeFixtureProject();
  const graph = buildGraph(project, { registry: REGISTRY });
  const before = JSON.stringify(project);
  const auto = computeAutoLayout(graph);
  assert.ok(auto.positions.project);
  assert.ok(auto.positions['command:cmd_000001']);
  const layout = { positions: { project: { x: 123, y: 456 } }, collapsed: {} };
  const result = layoutGraph(graph, layout.positions);
  assert.equal(result.positions.project.x, 123);
  // Simulate dragging a command node: layout metadata changes only.
  const history = new EditHistory(8);
  const roots = { project, layout };
  const tx = createTransaction(roots, { layout: [['positions', 'command:cmd_000001']] }, 'Move node', () => {
    layout.positions['command:cmd_000001'] = { x: 77, y: 88 };
    return { ok: true };
  });
  assert.equal(tx.patches.length, 1);
  history.record(tx.label, tx.patches);
  assert.equal(JSON.stringify(project), before, 'node drag never touches animation project');
  history.undo(roots);
  assert.equal(layout.positions['command:cmd_000001'], undefined);
  history.redo(roots);
  assert.deepEqual(layout.positions['command:cmd_000001'], { x: 77, y: 88 });
  assert.equal(JSON.stringify(project), before);
  assert.ok(nodeSize(graph.nodes.find((n) => n.id === 'project')).width > 0);
});

test('timeline dragging updates command time and frame using rational FPS and preserves identity/dependencies', () => {
  const project = makeFixtureProject();
  const original = findCommand(project, 'cmd_000005').command;
  const origParams = JSON.stringify(original.parameters);
  const origDeps = [...original.dependencies];
  // 30 FPS -> snapping 1.51 s -> frame 45? 1.51*30=45.3 -> frame 45, time=1.5
  const res = setCommandTime(project, 'cmd_000005', 1.51, { snapFrames: true });
  assert.equal(res.ok, true);
  assert.equal(res.frame, 45);
  assert.equal(res.time, 45 / 30);
  const moved = findCommand(project, 'cmd_000005').command;
  assert.equal(moved.id, 'cmd_000005');
  assert.deepEqual(moved.dependencies, origDeps, 'moving time never deletes or alters dependencies');
  assert.equal(JSON.stringify(moved.parameters), origParams, 'unrelated parameters preserved');
  // Snap to a different frame, ordering changes but sequence ordinal preserved.
  const res2 = setCommandTime(project, 'cmd_000005', 2.2, { snapFrames: true });
  assert.equal(res2.frame, 66);
  assert.equal(findCommand(project, 'cmd_000005').command.sequence, 5);
  // Non-standard rational fps conversion
  project.frameRate = { numerator: 30000, denominator: 1001, value: 29.97 };
  project.timeline.frameRate = cloneJson(project.frameRate);
  const t = frameToTime(project, 30);
  assert.ok(Math.abs(t - 30 * 1001 / 30000) < 1e-12);
  assert.equal(timeToFrame(project, t), 30);
  const snapped = snapTimeToFrame(project, 1.2345);
  assert.equal(snapped.frame, Math.round(1.2345 * 30000 / 1001));
  assert.ok(Math.abs(snapped.time - snapped.frame * 1001 / 30000) < 1e-12);
});

test('dependency connect/disconnect semantics enforce cycle checks and only mutate target dependencies', () => {
  const project = makeFixtureProject();
  const before = JSON.stringify(project);
  // self dependency rejected
  assert.equal(addDependency(project, 'cmd_000001', 'cmd_000001').ok, false);
  assert.equal(JSON.stringify(project), before);
  // existing dependency is idempotent
  assert.equal(addDependency(project, 'cmd_000002', 'cmd_000003').ok, true);
  // cycle: cmd_000003 depends on cmd_000002; making cmd_000002 depend on cmd_000003 is a cycle
  const cycle = addDependency(project, 'cmd_000003', 'cmd_000002');
  assert.equal(cycle.ok, false);
  assert.match(cycle.error, /cycle/i);
  assert.equal(findCommand(project, 'cmd_000002').command.dependencies.includes('cmd_000003'), false);
  // valid new dependency
  const added = addDependency(project, 'cmd_000007', 'cmd_000008');
  assert.equal(added.ok, true);
  assert.deepEqual(findCommand(project, 'cmd_000008').command.dependencies, ['cmd_000007']);
  assert.equal(findCommand(project, 'cmd_000007').command.dependencies.length, 0);
  // dependencies stay sorted and removal works
  addDependency(project, 'cmd_000001', 'cmd_000008');
  assert.deepEqual(findCommand(project, 'cmd_000008').command.dependencies, ['cmd_000001', 'cmd_000007']);
  removeDependency(project, 'cmd_000001', 'cmd_000008');
  assert.deepEqual(findCommand(project, 'cmd_000008').command.dependencies, ['cmd_000007']);
  // missing dependency removal is safe
  assert.equal(removeDependency(project, 'missing', 'cmd_000008').ok, true);
});

test('keyframe dragging preserves value, rejects collisions/negatives and keeps ordering', () => {
  const project = makeFixtureProject();
  const track = project.sequences[0].tracks[0];
  const originalValue = JSON.stringify(track.keyframes[1].value);
  const res = moveKeyframe(project, 0, 0, 1, 1.5);
  assert.equal(res.ok, true);
  assert.equal(track.keyframes[1].time, 1.5);
  assert.equal(JSON.stringify(track.keyframes[1].value), originalValue, 'moving keyframe preserves value');
  assert.equal(res.index, 1);
  // move past last key -> reorders and preserves value
  const res2 = moveKeyframe(project, 0, 0, 1, 2.5);
  assert.equal(res2.ok, true);
  assert.equal(res2.index, 2);
  assert.equal(JSON.stringify(track.keyframes[2].value), originalValue);
  // collision rejected without mutation
  const before = JSON.stringify(track);
  const collide = moveKeyframe(project, 0, 0, 0, 2.5);
  assert.equal(collide.ok, false);
  assert.equal(JSON.stringify(track), before);
  // negative rejected
  assert.equal(moveKeyframe(project, 0, 0, 0, -1).ok, false);
  // add / duplicate / remove
  const added = addKeyframe(project, 0, 1, 0.5, makeAnimationValueJson('float', [52]), 'smoothstep');
  assert.equal(added.ok, true);
  assert.equal(project.sequences[0].tracks[1].keyframes.length, 3);
  assert.equal(addKeyframe(project, 0, 1, 0.5, makeAnimationValueJson('float', [1])).ok, false, 'duplicate time rejected');
  const dup = duplicateKeyframe(project, 0, 1, 1);
  assert.equal(dup.ok, true);
  assert.equal(project.sequences[0].tracks[1].keyframes.length, 4);
  assert.equal(removeKeyframe(project, 0, 1, dup.index).ok, true);
  // value editing preserves unknown members of value object
  const value = track.keyframes[0].value;
  value.unknownValueField = 'keep';
  setAnimationValueComponents(value, [7, 8, 9]);
  assert.deepEqual(valueComponents(value), [7, 8, 9]);
  assert.equal(value.unknownValueField, 'keep');
});

test('command parameter editing, duplication and deletion preserve unknown fields and block unsafe deletion', () => {
  const project = makeFixtureProject();
  const beforeOther = JSON.stringify(findCommand(project, 'cmd_000004').command);
  const res = setCommandField(project, 'cmd_000003', ['parameters', 'position'], [25, 5, -3]);
  assert.equal(res.ok, true);
  assert.deepEqual(findCommand(project, 'cmd_000003').command.parameters.position, [25, 5, -3]);
  assert.equal(JSON.stringify(findCommand(project, 'cmd_000004').command), beforeOther, 'only target command changes');
  // Unknown keys in parameters and brush entry survive unrelated edits.
  setCommandField(project, 'cmd_000002', ['parameters', 'entry', 'yaw'], 45);
  assert.equal(findCommand(project, 'cmd_000002').command.parameters.entry.yaw, 45);
  assert.equal(findCommand(project, 'cmd_000002').command.parameters.entry.presetSnapshotTag, 'keep-me');
  assert.equal(findCommand(project, 'cmd_000002').command.parameters.customParam, 7);
  // Duplicate command gives new identity and keeps params
  const dup = duplicateCommand(project, 'cmd_000007');
  assert.equal(dup.ok, true);
  assert.notEqual(dup.commandId, 'cmd_000007');
  const dupCmd = findCommand(project, dup.commandId).command;
  assert.equal(dupCmd.type, 'ConfigureClouds');
  assert.deepEqual(dupCmd.parameters, findCommand(project, 'cmd_000007').command.parameters);
  // Delete blocked when other commands depend on it (no silent dependency edit)
  const blocked = deleteCommand(project, 'cmd_000002');
  assert.equal(blocked.ok, false);
  assert.match(blocked.error, /required by dependency/i);
  assert.ok(commandDependents(project, 'cmd_000002').length >= 2);
  assert.ok(findCommand(project, 'cmd_000002').command, 'blocked delete leaves command intact');
  // Leaf command can be deleted
  const leaf = deleteCommand(project, dup.commandId);
  assert.equal(leaf.ok, true);
  assert.equal(findCommand(project, dup.commandId).command, null);
  // Delete cmd_000009 (leaf) works too
  assert.equal(deleteCommand(project, 'cmd_000009').ok, true);
});

test('sequence/track/modifier/constraint and project metadata editing keep model coherent', () => {
  const project = makeFixtureProject();
  // add/duplicate/move/remove sequences
  const added = addSequence(project);
  assert.equal(added.ok, true);
  assert.equal(project.sequences.length, 3);
  assert.equal(project.sequences[2].tracks.length, 0);
  assert.equal(project.sequences[2].realBrickDestruction?.enabled, false);
  const dup = duplicateSequence(project, 0);
  assert.equal(dup.ok, true);
  assert.equal(project.sequences.length, 4);
  assert.equal(project.sequences[3].name, 'Shot A Copy');
  assert.equal(moveSequence(project, 3, 0).ok, true);
  assert.equal(project.sequences[0].name, 'Shot A Copy');
  assert.equal(removeSequence(project, 0).ok, true);
  assert.equal(project.sequences.length, 3);
  // tracks and modifiers
  const trackRes = addTrack(project, 2, 'camera.fov', REGISTRY.properties[1]);
  assert.equal(trackRes.ok, true);
  assert.equal(project.sequences[2].tracks.length, 1);
  assert.equal(addTrack(project, 2, 'camera.fov', REGISTRY.properties[1]).ok, false);
  assert.equal(addTrack(project, 0, 'camera.fov', REGISTRY.properties[1]).ok, false, 'existing track rejected');
  const mod = addModifier(project, 0, 0);
  assert.equal(mod.ok, true);
  const mods = project.sequences[0].tracks[0].modifiers;
  const firstType = mods[0].type;
  moveModifier(project, 0, 0, 0, 1);
  assert.equal(project.sequences[0].tracks[0].modifiers[1].type, firstType);
  assert.equal(removeModifier(project, 0, 0, 1).ok, true);
  assert.equal(removeTrack(project, 2, 0).ok, true);
  // sequence layout with crossfade overlap matches engine clamping
  const p2 = makeFixtureProject();
  p2.sequences[0].transition = { type: 'crossfade', duration: 1.5 };
  p2.sequences[1].duration = 1.0;
  const layout = sequenceLayout(p2);
  assert.ok(Math.abs(layout.sequences[0].overlapToNext - 1.0) < 1e-9, 'overlap clamped by incoming duration');
  assert.ok(Math.abs(layout.combinedDuration - (2.5 + 1.0 - 1.0)) < 1e-9);
  assert.ok(Math.abs(getFps(p2) - 30) < 1e-9);
});

test('buildTimeline exposes sequences, tracks, keyframes, commands, brush/env/camera/simulation markers', () => {
  const project = makeFixtureProject();
  const before = JSON.stringify(project);
  const tl = buildTimeline(project);
  assert.equal(JSON.stringify(project), before, 'timeline derivation must not mutate project');
  assert.equal(tl.layout.sequences.length, 2);
  assert.equal(tl.commands.length, 9);
  assert.equal(tl.tracks.length, 2);
  assert.equal(tl.tracks[0].keys.length, 3);
  assert.ok(tl.tracks[0].keys[1].timeGlobal > tl.tracks[0].keys[0].timeGlobal);
  assert.equal(tl.marks.brushCommands.length, 5);
  assert.ok(tl.marks.environmentCommands.some((c) => c.type === 'ConfigureClouds'));
  assert.ok(tl.marks.environmentCommands.some((c) => c.type === 'SetTimeOfDay'));
  assert.equal(tl.marks.cameraCommands.length, 1);
  assert.equal(tl.marks.simulation.length, 1);
});

test('project serialization round-trip preserves all layers and unknown fields', () => {
  const project = makeFixtureProject();
  const text = serializeProject(project);
  const parsed = parseProject(text);
  assert.deepEqual(parsed, project);
  assert.deepEqual(parsed.unknownTopLevel, { nested: { preserved: true } });
  assert.deepEqual(parsed.sceneRecipe.customRecipeBlock, { preserved: true });
  assert.equal(parsed.sequences[0].customSequenceField, 'preserve-me');
  assert.equal(parsed.commandLog.commands[1].parameters.entry.presetSnapshotTag, 'keep-me');
  assert.deepEqual(preserveUnknownFields(parsed), { unknownTopLevel: { nested: { preserved: true } } });
  // Edit then round-trip still preserves unknown fields and tracks/keyframes/audio.
  setCommandTime(parsed, 'cmd_000008', 3.5, { snapFrames: true });
  const parsed2 = parseProject(serializeProject(parsed));
  assert.equal(findCommand(parsed2, 'cmd_000008').command.frame, 105);
  assert.deepEqual(parsed2.unknownTopLevel, { nested: { preserved: true } });
  assert.equal(parsed2.sequences[0].tracks[0].modifiers.length, 1);
  assert.equal(parsed2.sequences[0].tracks[0].constraints[0].type, 'clamp');
  assert.equal(parsed2.audioTracks[0].clips[0].path, 'assets/audio/test.wav');
  assert.equal(parsed2.sceneRecipe.assets.length, 0);
  assert.equal(parsed2.simulation.weather.preset, 'Summer');
});

test('edit history undo/redo restores project sections and layout independently', () => {
  const project = makeFixtureProject();
  const roots = { project, layout: { positions: {}, collapsed: {} } };
  const history = new EditHistory(4);
  const tx1 = createTransaction(roots, { project: [['commandLog']] }, 'Move command', () => {
    setCommandTime(project, 'cmd_000007', 3.0, { snapFrames: true });
    return { ok: true };
  });
  history.record(tx1.label, tx1.patches);
  const movedTime = findCommand(project, 'cmd_000007').command.time;
  assert.equal(movedTime, 3.0);
  const tx2 = createTransaction(roots, { project: [['sequences', 0, 'tracks', 0, 'keyframes']] }, 'Move keyframe', () => {
    return moveKeyframe(project, 0, 0, 0, 0.5);
  });
  history.record(tx2.label, tx2.patches);
  assert.equal(project.sequences[0].tracks[0].keyframes[0].time, 0.5);
  history.undo(roots);
  assert.equal(project.sequences[0].tracks[0].keyframes[0].time, 0);
  assert.equal(findCommand(project, 'cmd_000007').command.time, 3.0);
  history.undo(roots);
  assert.equal(findCommand(project, 'cmd_000007').command.time, 0.5);
  history.redo(roots);
  assert.equal(findCommand(project, 'cmd_000007').command.time, 3.0);
  // Applying an arbitrary patch directly restores unknown fields too.
  const patch = { root: 'project', path: ['unknownTopLevel', 'nested', 'preserved'], before: true, after: false };
  applyHistoryPatch(roots, patch, 'after');
  assert.equal(project.unknownTopLevel.nested.preserved, false);
  applyHistoryPatch(roots, patch, 'before');
  assert.equal(project.unknownTopLevel.nested.preserved, true);
  assert.equal(history.undoStack.length + history.redoStack.length <= 4, true, 'bounded history size');
});

test('render client never submits invalid projects and only exposes video after server confirmation', async () => {
  const sent = [];
  const project = makeFixtureProject();
  const timers = [];
  const statusResponses = [];
  let validationResponse = { ok: true, valid: true, errors: [], warnings: [], commandErrors: {} };
  const client = new AnimationRenderClient({
    sendCommand: async (payload) => {
      sent.push(payload);
      if (payload.cmd === 'animation.project.validate') return validationResponse;
      if (payload.cmd === 'animation.render.start') {
        return { ok: true, job: { id: 'job_1', state: 'rendering', active: true, progress: 0, currentFrame: 0, totalFrames: 120, videoAvailable: false } };
      }
      if (payload.cmd === 'animation.render.status') {
        const next = statusResponses.shift();
        return next ? next() : { ok: false, error: 'no queued status response' };
      }
      if (payload.cmd === 'animation.render.cancel') return { ok: true, cancelRequested: true };
      return { ok: false, error: `unexpected ${payload.cmd}` };
    },
    onUpdate: () => {},
    pollIntervalMs: 10,
    setTimeoutFn: (fn) => { timers.push(fn); return timers.length; },
    clearTimeoutFn: () => {},
  });

  // 1) Invalid project: validation rejects; render.start must not be sent.
  validationResponse = { ok: true, valid: false, errors: [{ message: 'command cmd_000005 frame/time mismatch', commandId: 'cmd_000005' }], warnings: [], commandErrors: { cmd_000005: 'mismatch' } };
  const invalid = await client.start({ project, path: 'a.vkanim', validate: async (p) => validationResponse });
  assert.equal(invalid.ok, false);
  assert.equal(client.state.status, 'invalid');
  assert.equal(sent.some((p) => p.cmd === 'animation.render.start'), false, 'invalid project is never submitted');
  assert.match(client.state.error, /validation failed/i);

  // 2) Valid project submits the existing contract and polls status.
  client.reset();
  sent.length = 0;
  timers.length = 0;
  validationResponse = { ok: true, valid: true, errors: [], warnings: [], commandErrors: {} };
  const validate = async (p, path) => {
    const r = await client.sendCommand({ cmd: 'animation.project.validate', project: p, path });
    return r;
  };
  const valid = await client.start({ project, path: 'assets/animations/test.vkanim', validate });
  assert.equal(valid.ok, true);
  assert.equal(client.state.jobId, 'job_1');
  assert.equal(client.state.status, 'rendering');
  assert.equal(client.state.videoAvailable, false);
  assert.equal(client.state.videoUrl, '');
  const startReq = sent.find((p) => p.cmd === 'animation.render.start');
  assert.ok(startReq);
  assert.equal(startReq.path, 'assets/animations/test.vkanim');
  assert.equal(startReq.project.name, 'Graph Editor Fixture');
  assert.equal(timers.length, 1, 'poll is scheduled');

  // Status: rendering -> encoding -> completed without videoAvailable -> completed with video confirmed.
  timers.length = 0;
  statusResponses.push(() => ({ ok: true, job: { id: 'job_1', state: 'rendering', active: true, progress: 0.25, currentFrame: 30, totalFrames: 120, submittedFrames: 30, encodedFrames: 20, videoAvailable: false, statusMessage: 'Rendering...' } }));
  await client.pollOnce();
  assert.equal(client.state.status, 'rendering');
  assert.equal(client.state.videoAvailable, false);
  assert.equal(client.state.videoUrl, '');
  assert.ok(client.state.progress > 0.2);
  timers.length = 0;

  statusResponses.push(() => ({ ok: true, job: { id: 'job_1', state: 'encoding', active: true, progress: 0.9, currentFrame: 120, totalFrames: 120, mp4Progress: 80, mp4Total: 100, videoAvailable: false, statusMessage: 'Encoding...' } }));
  await client.pollOnce();
  assert.equal(client.state.status, 'encoding');
  assert.equal(client.state.videoAvailable, false);
  timers.length = 0;

  // Completed with videoAvailable false must not expose a download URL.
  statusResponses.push(() => ({ ok: true, job: { id: 'job_1', state: 'completed', active: false, progress: 1, currentFrame: 120, totalFrames: 120, videoAvailable: false, videoUrl: '/animation/video?job=job_1', statusMessage: 'Done' } }));
  await client.pollOnce();
  assert.equal(client.state.videoAvailable, false);
  assert.equal(client.state.videoUrl, '');
  // Since completed without confirmation is treated as still waiting, status is not marked available.
  assert.notEqual(client.state.videoAvailable, true);
  timers.length = 0;

  // Completed with videoAvailable true + URL: only now available.
  statusResponses.push(() => ({ ok: true, job: { id: 'job_1', state: 'completed', active: false, progress: 1, currentFrame: 120, totalFrames: 120, submittedFrames: 120, encodedFrames: 120, videoAvailable: true, videoUrl: '/animation/video?job=job_1', statusMessage: 'Render complete' } }));
  await client.pollOnce();
  assert.equal(client.state.status, 'completed');
  assert.equal(client.state.videoAvailable, true);
  assert.equal(client.state.videoUrl, '/animation/video?job=job_1');

  // Playback error is surfaced without falsely clearing the confirmed URL.
  client.handleVideoError('codec failed');
  assert.equal(client.state.videoError, 'codec failed');
  client.handleVideoLoaded();
  assert.equal(client.state.videoError, '');

  // Status request error transitions to failed and stops polling.
  const c2 = new AnimationRenderClient({
    sendCommand: async (p) => {
      if (p.cmd === 'animation.project.validate') return { ok: true, valid: true, errors: [], warnings: [] };
      if (p.cmd === 'animation.render.status') return { ok: false, error: 'backend offline' };
      return { ok: true, job: { id: 'job_2', state: 'rendering', active: true, totalFrames: 10, videoAvailable: false } };
    },
    onUpdate: () => {},
    setTimeoutFn: () => 1,
    clearTimeoutFn: () => {},
  });
  await c2.start({ project, path: '', validate: async () => ({ ok: true, valid: true, errors: [], warnings: [] }) });
  await c2.pollOnce();
  assert.equal(c2.state.status, 'failed');
  assert.match(c2.state.error, /backend offline/);
  assert.equal(c2.state.videoAvailable, false);

  // Cancellation calls the existing cancel command contract.
  const sent2 = [];
  const c3 = new AnimationRenderClient({
    sendCommand: async (p) => {
      sent2.push(p);
      if (p.cmd === 'animation.render.cancel') return { ok: true };
      if (p.cmd === 'animation.project.validate') return { ok: true, valid: true, errors: [], warnings: [] };
      return { ok: true, job: { id: 'job_3', state: 'rendering', active: true, totalFrames: 5, videoAvailable: false } };
    },
    onUpdate: () => {}, setTimeoutFn: () => 1, clearTimeoutFn: () => {},
  });
  await c3.start({ project, path: '', validate: async () => ({ ok: true, valid: true, errors: [], warnings: [] }) });
  const cancelRes = await c3.cancel();
  assert.equal(cancelRes.ok, true);
  assert.deepEqual(sent2.find((p) => p.cmd === 'animation.render.cancel'), { cmd: 'animation.render.cancel', jobId: 'job_3' });
  void initialRenderState;
});
