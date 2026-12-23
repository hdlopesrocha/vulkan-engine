// Pure `.vkanim` project adapter for the Animation Graph Editor.
//
// The raw project JSON object is authoritative for the editor. This module
// never re-implements the animation runtime or its validation rules: it edits
// the real project fields in place while preserving unknown fields, derives a
// graph/timeline view from those fields, and delegates validity/authoritative
// checks to the C++ engine via the server API. No Vue or DOM dependency lives
// here so the module is unit-testable under Node.

export const PROJECT_FORMAT = 'vulkan-animation';
export const PROJECT_VERSION = 2;

const KNOWN_TOP_LEVEL = new Set([
  'format', 'compatibilityFormat', 'version', 'metadata', 'name', 'scene',
  'timeline', 'frameRate', 'duration', 'looping', 'resolution', 'renderSettings',
  'activeSequence', 'sequences', 'audioTracks', 'sceneRecipe', 'commandLog',
  'simulation', 'description', 'engineVersion', 'createdUtc',
]);

const VALUE_TYPE_COMPONENTS = {
  float: 1, int: 1, bool: 1,
  vec2: 2, vec3: 3, vec4: 4, color: 4, quat: 4,
};

export function cloneJson(value) {
  return value === undefined ? undefined : JSON.parse(JSON.stringify(value));
}

export function deepClone(value) {
  return cloneJson(value);
}

export function isObject(v) {
  return v !== null && typeof v === 'object' && !Array.isArray(v);
}

export function getPath(obj, path) {
  let cur = obj;
  for (const key of path) {
    if (cur == null) return undefined;
    cur = cur[key];
  }
  return cur;
}

export function setPath(obj, path, value) {
  if (!path.length) return value;
  let cur = obj;
  for (let i = 0; i < path.length - 1; i++) {
    const key = path[i];
    if (cur[key] === undefined || cur[key] === null || typeof cur[key] !== 'object') {
      cur[key] = typeof path[i + 1] === 'number' ? [] : {};
    }
    cur = cur[key];
  }
  cur[path[path.length - 1]] = value;
  return obj;
}

export function deletePath(obj, path) {
  if (!path.length) return;
  let cur = obj;
  for (let i = 0; i < path.length - 1; i++) {
    if (cur == null) return;
    cur = cur[path[i]];
  }
  if (cur == null) return;
  const key = path[path.length - 1];
  if (Array.isArray(cur) && typeof key === 'number') cur.splice(key, 1);
  else delete cur[key];
}

export function clonePath(obj, path) {
  return cloneJson(getPath(obj, path));
}

export function rationalFps(project) {
  let num = Number(project?.frameRate?.numerator ?? project?.timeline?.frameRate?.numerator);
  let den = Number(project?.frameRate?.denominator ?? project?.timeline?.frameRate?.denominator);
  if (!(Number.isFinite(num) && num > 0)) num = 30;
  if (!(Number.isFinite(den) && den > 0)) den = 1;
  return { numerator: num, denominator: den };
}

export function getFps(project) {
  const { numerator, denominator } = rationalFps(project);
  return numerator / denominator;
}

export function frameToTime(project, frame) {
  const { numerator, denominator } = rationalFps(project);
  return (Number(frame) || 0) * denominator / numerator;
}

export function timeToFrame(project, time) {
  const { numerator, denominator } = rationalFps(project);
  return Math.round((Number(time) || 0) * numerator / denominator);
}

export function snapTimeToFrame(project, time) {
  const frame = Math.max(0, timeToFrame(project, time));
  return { frame, time: frameToTime(project, frame) };
}

// Mirrors AnimationProject::sequenceOverlap/combinedDuration with effective
// CrossFade overlap clamping (no triple overlaps).
export function sequenceLayout(project) {
  const seqs = Array.isArray(project?.sequences) ? project.sequences : [];
  const n = seqs.length;
  const overlaps = new Array(Math.max(0, n - 1)).fill(0);
  let previousIncoming = 0;
  for (let i = 0; i + 1 < n; i++) {
    const out = seqs[i];
    const inc = seqs[i + 1];
    const durOut = Math.max(0, Number(out?.duration) || 0);
    const durIn = Math.max(0, Number(inc?.duration) || 0);
    let overlap = 0;
    if (out?.transition?.type === 'crossfade') {
      overlap = Math.max(0, Number(out?.transition?.duration) || 0);
      overlap = Math.min(overlap, Math.max(0, durOut - previousIncoming));
      overlap = Math.min(overlap, durIn);
    }
    overlaps[i] = overlap;
    previousIncoming = overlap;
  }
  const starts = new Array(n).fill(0);
  for (let i = 1; i < n; i++) {
    const prevDur = Math.max(0, Number(seqs[i - 1]?.duration) || 0);
    starts[i] = starts[i - 1] + prevDur - overlaps[i - 1];
  }
  const layout = seqs.map((seq, i) => {
    const duration = Math.max(0, Number(seq?.duration) || 0);
    return {
      index: i,
      name: seq?.name ?? `Sequence ${i + 1}`,
      start: starts[i],
      duration,
      end: starts[i] + duration,
      overlapToNext: overlaps[i] ?? 0,
    };
  });
  const combined = n === 0 ? 0 : Math.max(0, layout[n - 1].end);
  return { sequences: layout, combinedDuration: combined };
}

export function combinedDuration(project) {
  return sequenceLayout(project).combinedDuration;
}

export function sequenceAtGlobalTime(project, globalTime) {
  const { sequences } = sequenceLayout(project);
  if (!sequences.length) return null;
  const t = Math.max(0, Number(globalTime) || 0);
  for (const seq of sequences) {
    const inRange = seq.duration > 0
      ? (t >= seq.start - 1e-12 && t < seq.end - 1e-12)
      : (t >= seq.start - 1e-12 && seq.index === sequences.length - 1);
    if (inRange) return seq;
  }
  // At/after the end clamp to the last non-zero sequence (mirrors engine).
  let idx = sequences.length - 1;
  while (idx > 0 && sequences[idx].duration <= 0) idx--;
  if (t <= 0) {
    idx = 0;
    while (idx + 1 < sequences.length && sequences[idx].duration <= 0) idx++;
  }
  return sequences[idx];
}

export function commandLog(project) {
  if (!isObject(project.commandLog)) project.commandLog = {};
  if (!Array.isArray(project.commandLog.commands)) project.commandLog.commands = [];
  if (project.commandLog.schemaVersion === undefined) project.commandLog.schemaVersion = 1;
  if (project.commandLog.nextSequence === undefined) project.commandLog.nextSequence = '1';
  return project.commandLog;
}

export function findCommand(project, id) {
  const log = commandLog(project);
  const idx = log.commands.findIndex((c) => c && c.id === id);
  return { index: idx, command: idx >= 0 ? log.commands[idx] : null };
}

export function commandOrderKey(command) {
  const time = Number(command?.time) || 0;
  const seq = Number(command?.sequence) || 0;
  const id = String(command?.id ?? '');
  return { time, seq, id };
}

export function sortCommands(project) {
  const log = commandLog(project);
  log.commands.sort((a, b) => {
    const ka = commandOrderKey(a);
    const kb = commandOrderKey(b);
    if (ka.time !== kb.time) return ka.time - kb.time;
    if (ka.seq !== kb.seq) return ka.seq - kb.seq;
    return ka.id < kb.id ? -1 : ka.id > kb.id ? 1 : 0;
  });
  return log.commands;
}

export function allocateCommandId(project, prefix = 'cmd_') {
  const log = commandLog(project);
  const ids = new Set(log.commands.map((c) => c && c.id));
  let n = log.commands.length + 1;
  for (;;) {
    const id = `${prefix}${String(n).padStart(6, '0')}`;
    n++;
    if (!ids.has(id)) return id;
  }
}

export function allocateCommandSequence(project) {
  const log = commandLog(project);
  let next = Number(log.nextSequence);
  if (!Number.isFinite(next) || next < 1) next = 1;
  for (const c of log.commands) next = Math.max(next, (Number(c?.sequence) || 0) + 1);
  log.nextSequence = String(next + 1);
  return next;
}

export function deriveCommandTarget(type, parameters) {
  if (!isObject(parameters)) return '';
  for (const key of ['brushId', 'objectId', 'materialId', 'layerId', 'property', 'target', 'lightId']) {
    if (typeof parameters[key] === 'string' && parameters[key]) {
      if (key === 'target' && type === 'SetProperty' && typeof parameters.property === 'string') continue;
      return parameters[key];
    }
  }
  return '';
}

export function createCommand(project, type, meta, { frame = 0, parameters } = {}) {
  const defaults = meta?.defaults && isObject(meta.defaults) ? cloneJson(meta.defaults) : {};
  const params = parameters !== undefined ? cloneJson(parameters) : defaults;
  const snapped = snapTimeToFrame(project, frameToTime(project, frame));
  const command = {
    id: allocateCommandId(project),
    type,
    schemaVersion: Number(meta?.schemaVersion ?? 1),
    time: snapped.time,
    frame: snapped.frame,
    sequence: allocateCommandSequence(project),
    target: deriveCommandTarget(type, params),
    parameters: params,
    dependencies: [],
    randomSeed: '0',
    description: meta?.displayName ? `Add ${meta.displayName}` : '',
    group: meta?.category ?? '',
    metadata: null,
    enabled: true,
    recorded: true,
    status: 'pending',
    error: '',
    validation: '',
  };
  const log = commandLog(project);
  log.commands.push(command);
  sortCommands(project);
  return command;
}

export function duplicateCommand(project, commandId) {
  const { command } = findCommand(project, commandId);
  if (!command) return { ok: false, error: `Command not found: ${commandId}` };
  const log = commandLog(project);
  const copy = cloneJson(command);
  copy.id = allocateCommandId(project);
  copy.sequence = allocateCommandSequence(project);
  copy.description = command.description ? `${command.description} (copy)` : `Copy of ${commandId}`;
  copy.status = 'pending';
  copy.error = '';
  copy.validation = '';
  copy.recorded = true;
  log.commands.push(copy);
  sortCommands(project);
  return { ok: true, commandId: copy.id };
}

export function commandDependents(project, commandId) {
  return commandLog(project).commands
    .filter((c) => c && c.id !== commandId && Array.isArray(c.dependencies) && c.dependencies.includes(commandId))
    .map((c) => c.id);
}

export function deleteCommand(project, commandId) {
  const { index, command } = findCommand(project, commandId);
  if (index < 0) return { ok: false, error: `Command not found: ${commandId}` };
  const dependents = commandDependents(project, commandId);
  if (dependents.length) {
    return {
      ok: false,
      error: `Cannot delete command '${commandId}': required by dependency of ${dependents.join(', ')}`,
    };
  }
  commandLog(project).commands.splice(index, 1);
  void command;
  return { ok: true };
}

export function setCommandTime(project, commandId, timeSeconds, { snapFrames = true } = {}) {
  const { command } = findCommand(project, commandId);
  if (!command) return { ok: false, error: `Command not found: ${commandId}` };
  let t = Number(timeSeconds);
  if (!Number.isFinite(t)) return { ok: false, error: 'Command time must be finite' };
  if (t < 0) t = 0;
  if (snapFrames) {
    const snapped = snapTimeToFrame(project, t);
    command.time = snapped.time;
    command.frame = snapped.frame;
  } else {
    command.time = t;
    command.frame = timeToFrame(project, t);
  }
  sortCommands(project);
  return { ok: true, time: command.time, frame: command.frame };
}

export function commandDependsOn(project, commandId, dependencyId) {
  const { command } = findCommand(project, commandId);
  return !!command && Array.isArray(command.dependencies) && command.dependencies.includes(dependencyId);
}

export function wouldCreateDependencyCycle(project, sourceId, targetId) {
  if (sourceId === targetId) return true;
  return dependencyReaches(project, sourceId, targetId);
}

export function addDependency(project, sourceId, targetId) {
  if (sourceId === targetId) return { ok: false, error: 'A command cannot depend on itself' };
  const source = findCommand(project, sourceId).command;
  const target = findCommand(project, targetId).command;
  if (!source) return { ok: false, error: `Dependency command not found: ${sourceId}` };
  if (!target) return { ok: false, error: `Command not found: ${targetId}` };
  if (!Array.isArray(target.dependencies)) target.dependencies = [];
  if (target.dependencies.includes(sourceId)) return { ok: true, unchanged: true };
  // Cycle check: target would depend on source; detect whether source already
  // reaches target through its dependency chain (following dependencies).
  if (dependencyReaches(project, sourceId, targetId)) {
    return { ok: false, error: `Adding dependency ${sourceId} -> ${targetId} would create a cycle` };
  }
  target.dependencies.push(sourceId);
  target.dependencies.sort();
  return { ok: true, unchanged: false };
}

function dependencyReaches(project, startId, goalId) {
  const commands = new Map(commandLog(project).commands.map((c) => [c.id, c]));
  const stack = [startId];
  const seen = new Set();
  while (stack.length) {
    const id = stack.pop();
    if (id === goalId) return true;
    if (seen.has(id)) continue;
    seen.add(id);
    const cmd = commands.get(id);
    if (!cmd || !Array.isArray(cmd.dependencies)) continue;
    for (const dep of cmd.dependencies) stack.push(dep);
  }
  return false;
}

export function removeDependency(project, sourceId, targetId) {
  const target = findCommand(project, targetId).command;
  if (!target) return { ok: false, error: `Command not found: ${targetId}` };
  if (!Array.isArray(target.dependencies)) target.dependencies = [];
  const before = target.dependencies.length;
  target.dependencies = target.dependencies.filter((dep) => dep !== sourceId);
  target.dependencies.sort();
  return { ok: true, changed: target.dependencies.length !== before };
}

export function setCommandField(project, commandId, path, value) {
  const { command } = findCommand(project, commandId);
  if (!command) return { ok: false, error: `Command not found: ${commandId}` };
  if (!path.length) return { ok: false, error: 'Empty command path' };
  setPath(command, path, cloneJson(value));
  if (path[0] === 'parameters' && path.length === 2 && path[1] === 'brushId') {
    if (!command.target && typeof value === 'string') command.target = value;
  }
  if (path[0] === 'time' || path[0] === 'frame') {
    // Keep time/frame consistent when edited through the inspector.
    if (path[0] === 'time') {
      command.frame = timeToFrame(project, Number(command.time) || 0);
    } else {
      command.time = frameToTime(project, Number(command.frame) || 0);
    }
    sortCommands(project);
  }
  return { ok: true, command };
}

export function valueComponentCount(type) {
  return VALUE_TYPE_COMPONENTS[type] ?? 1;
}

export function makeAnimationValueJson(type, components = []) {
  const count = valueComponentCount(type);
  const comps = new Array(count).fill(0);
  for (let i = 0; i < count; i++) {
    const v = Number(components[i] ?? 0);
    comps[i] = Number.isFinite(v) ? v : 0;
  }
  if (type === 'bool') comps[0] = comps[0] >= 0.5 ? 1 : 0;
  if (type === 'int') comps[0] = Math.round(comps[0]);
  const raw = new Array(4).fill(0);
  for (let i = 0; i < Math.min(4, count); i++) raw[i] = comps[i];
  return { type, components: comps, raw };
}

export function valueComponents(value) {
  if (!isObject(value)) return [0];
  const type = value.type ?? 'float';
  const count = valueComponentCount(type);
  const raw = Array.isArray(value.raw) ? value.raw : [];
  const comps = Array.isArray(value.components) ? value.components : [];
  const out = [];
  for (let i = 0; i < count; i++) {
    const v = Number(raw[i] ?? comps[i] ?? 0);
    out.push(Number.isFinite(v) ? v : 0);
  }
  return out;
}

export function setAnimationValueComponents(valueJson, components) {
  const type = valueJson?.type ?? 'float';
  const count = valueComponentCount(type);
  let comps = components;
  if (!Array.isArray(comps)) comps = [comps];
  const normalized = makeAnimationValueJson(type, comps.slice(0, count));
  if (isObject(valueJson)) {
    // Preserve unknown members on the value object; update known fields.
    valueJson.type = normalized.type;
    valueJson.components = normalized.components;
    valueJson.raw = normalized.raw;
    return valueJson;
  }
  return normalized;
}

export function formatAnimationValue(value) {
  if (!isObject(value)) return '';
  const type = value.type ?? 'float';
  const comps = valueComponents(value);
  if (type === 'bool') return comps[0] >= 0.5 ? 'true' : 'false';
  if (type === 'int') return String(Math.round(comps[0]));
  return comps.map((v) => (Number.isInteger(v) ? String(v) : Number(v.toFixed(4)))).join(', ');
}

export function ensureTrackShape(track) {
  if (!isObject(track)) return track;
  if (!Array.isArray(track.keyframes)) track.keyframes = [];
  if (!Array.isArray(track.modifiers)) track.modifiers = [];
  if (!Array.isArray(track.constraints)) track.constraints = [];
  if (track.enabled === undefined) track.enabled = true;
  if (!track.valueType) track.valueType = 'float';
  if (!track.defaultInterpolation) track.defaultInterpolation = 'linear';
  if (!track.extrapolation) track.extrapolation = 'hold';
  return track;
}

export function addKeyframe(project, seqIndex, trackIndex, timeSeconds, valueJson, interpolation = 'inherit') {
  const seq = project?.sequences?.[seqIndex];
  const track = ensureTrackShape(seq?.tracks?.[trackIndex]);
  if (!track) return { ok: false, error: 'Track not found' };
  let t = Number(timeSeconds);
  if (!Number.isFinite(t) || t < 0) return { ok: false, error: 'Keyframe time must be finite and non-negative' };
  if (!isObject(valueJson)) return { ok: false, error: 'Keyframe value is missing' };
  if (track.keyframes.some((k) => Math.abs((Number(k.time) || 0) - t) <= 1e-7))
    return { ok: false, error: 'A keyframe already exists at that time' };
  const key = {
    time: t,
    value: cloneJson(valueJson),
    interpolation: interpolation || 'inherit',
    useCustomTangents: false,
    bezierIn: [1 / 3, 1 / 3],
    bezierOut: [1 / 3, 1 / 3],
  };
  track.keyframes.push(key);
  track.keyframes.sort((a, b) => (Number(a.time) || 0) - (Number(b.time) || 0));
  const index = track.keyframes.indexOf(key);
  return { ok: true, index };
}

export function removeKeyframe(project, seqIndex, trackIndex, keyIndex) {
  const track = project?.sequences?.[seqIndex]?.tracks?.[trackIndex];
  if (!track || !Array.isArray(track.keyframes) || keyIndex < 0 || keyIndex >= track.keyframes.length)
    return { ok: false, error: 'Keyframe not found' };
  track.keyframes.splice(keyIndex, 1);
  return { ok: true };
}

export function moveKeyframe(project, seqIndex, trackIndex, keyIndex, newTimeSeconds) {
  const track = ensureTrackShape(project?.sequences?.[seqIndex]?.tracks?.[trackIndex]);
  if (!track || !Array.isArray(track.keyframes) || keyIndex < 0 || keyIndex >= track.keyframes.length)
    return { ok: false, error: 'Keyframe not found' };
  const t = Number(newTimeSeconds);
  if (!Number.isFinite(t) || t < 0) return { ok: false, error: 'Keyframe time must be finite and non-negative' };
  for (let i = 0; i < track.keyframes.length; i++) {
    if (i === keyIndex) continue;
    if (Math.abs((Number(track.keyframes[i].time) || 0) - t) <= 1e-7)
      return { ok: false, error: 'Another keyframe already exists at that time' };
  }
  const key = track.keyframes[keyIndex];
  const valueBefore = cloneJson(key.value);
  key.time = t;
  track.keyframes.sort((a, b) => (Number(a.time) || 0) - (Number(b.time) || 0));
  const newIndex = track.keyframes.indexOf(key);
  // Value must be untouched by a time move.
  if (JSON.stringify(key.value) !== JSON.stringify(valueBefore)) {
    key.value = valueBefore;
  }
  return { ok: true, index: newIndex, value: key.value };
}

export function duplicateKeyframe(project, seqIndex, trackIndex, keyIndex) {
  const track = ensureTrackShape(project?.sequences?.[seqIndex]?.tracks?.[trackIndex]);
  if (!track || !Array.isArray(track.keyframes) || keyIndex < 0 || keyIndex >= track.keyframes.length)
    return { ok: false, error: 'Keyframe not found' };
  const src = track.keyframes[keyIndex];
  let t = (Number(src.time) || 0) + frameToTime(project, 1);
  for (let tries = 0; tries < 1000; tries++, t += frameToTime(project, 1)) {
    if (!track.keyframes.some((k) => Math.abs((Number(k.time) || 0) - t) <= 1e-7)) break;
  }
  const copy = cloneJson(src);
  copy.time = t;
  track.keyframes.push(copy);
  track.keyframes.sort((a, b) => (Number(a.time) || 0) - (Number(b.time) || 0));
  return { ok: true, index: track.keyframes.indexOf(copy) };
}

export function defaultOverlayLayers() {
  return [
    {
      id: 'branding-banner', name: 'Developed By Banner', type: 'video', enabled: true,
      opacity: 1, x: 0, y: 0, width: 0, height: 480,
      imagePath: '', videoPath: 'assets/branding/developed-by-banner.mp4',
      videoLoop: true, videoStartSeconds: 0,
      chromaKey: true, chromaKeyColor: [0, 1, 0], chromaKeySimilarity: 0.6, chromaKeySmoothness: 0.2,
      text: '', fontPath: 'assets/fonts/Rajdhani-SemiBold.ttf', fontSize: 32, lineHeight: 32,
      color: [1, 1, 1, 1], shadow: true,
    },
  ];
}

export function defaultWallDestruction() {
  return {
    enabled: false,
    wall: { width: 4, height: 3, thickness: 0.55, brickWidth: 0.42, brickHeight: 0.19, mortar: 0.015, mortarRecess: 0.006, brickDensity: 1850, mortarDensity: 2100, irregularity: 0.18, seed: 1337 },
    sphere: { radius: 0.16, density: 11340, startPosition: [0, 1.3, -5], initialVelocity: [0, 2.7, 12], initialAngularVelocity: [0, 0, 0] },
    fracture: { seedCount: 24, resolution: 24, randomSeed: 4242, irregularity: 0.35, materialAwareStrength: 0.65, affectedWidth: 1.5, affectedHeight: 1.15, impactImpulseFraction: 1.0 },
    physics: { gravity: 9.81, simulationFrequency: 120, solverIterations: 8, substeps: 1, restitution: 0.18, staticFriction: 0.65, dynamicFriction: 0.45, contactTolerance: 0.0015, sleepingLinearThreshold: 0.04, sleepingAngularThreshold: 0.08, sleepTime: 0.45, continuousCollision: true },
    visual: { fragmentDetail: 1, dustIntensity: 0.8, secondaryDebris: 1, shadowQuality: 1, dustEnabled: true, debrisEnabled: true, shadowsEnabled: true },
  };
}

export function defaultRealBrickDestruction() {
  return {
    enabled: false,
    wall: {
      width: 2.475, height: 2.015, thickness: 0.1025,
      brickLength: 0.215, brickHeight: 0.065, brickDepth: 0.1025,
      mortar: 0.01, mortarRecess: 0.006,
      brickDensity: 1900, mortarDensity: 2000, irregularity: 0.25, seed: 7331,
    },
    sphere: {
      radius: 0.5, density: 7800,
      startPosition: [0, 0.5, 16.5],
      initialVelocity: [0, 0, -8],
      initialAngularVelocity: [-16, 0, 0],
    },
    structure: {
      mortarStrength: 1, directImpactRadius: 0.56, damageRadius: 1.75,
      crackSpeed: 0.58, supportDelay: 0.55, neighborLoad: 0.5,
      bondFailureLoad: 0.95, impactImpulse: 1, randomSeed: 9241,
    },
    physics: {
      gravity: 9.81, simulationFrequency: 30, solverIterations: 10, substeps: 4,
      restitution: 0.12, staticFriction: 0.7, dynamicFriction: 0.5,
      contactTolerance: 0.0015, sleepingLinearThreshold: 0.045,
      sleepingAngularThreshold: 0.1, sleepTime: 0.55, continuousCollision: true,
    },
    visual: {
      dustIntensity: 1, secondaryDebris: 1,
      dustEnabled: true, debrisEnabled: true, shadowsEnabled: true,
    },
  };
}

export function defaultCameraConfig() {
  return {
    up: [0, 1, 0], sensorHeightMm: 24, defaultFocalLengthMm: 35, defaultFovDegrees: 60,
    useFocalLength: false, lookAtTargetActive: false, autoOrientAlongSpline: false,
    bankInTurns: false, bankStrength: 0.5, showPath: true,
  };
}

export function addSequence(project, name) {
  if (!isObject(project)) return { ok: false, error: 'Project is missing' };
  if (!Array.isArray(project.sequences)) project.sequences = [];
  const n = project.sequences.length;
  let seqName = name || `Sequence ${String(n + 1).padStart(2, '0')}`;
  const names = new Set(project.sequences.map((s) => s?.name));
  if (!name) {
    let candidate = seqName; let k = n + 1;
    while (names.has(candidate)) candidate = `Sequence ${String(++k).padStart(2, '0')}`;
    seqName = candidate;
  }
  const seq = {
    name: seqName,
    duration: Number(project.duration) || 10,
    camera: defaultCameraConfig(),
    renderSettings: cloneJson(project.renderSettings ?? {}),
    transition: { type: 'cut', duration: 1 },
    wallDestruction: defaultWallDestruction(),
    realBrickDestruction: defaultRealBrickDestruction(),
    overlayLayers: defaultOverlayLayers(),
    tracks: [],
  };
  project.sequences.push(seq);
  return { ok: true, index: project.sequences.length - 1 };
}

export function duplicateSequence(project, index) {
  const seqs = project?.sequences;
  if (!Array.isArray(seqs) || index < 0 || index >= seqs.length)
    return { ok: false, error: 'Sequence not found' };
  const copy = cloneJson(seqs[index]);
  copy.name = `${copy.name || 'Sequence'} Copy`;
  seqs.push(copy);
  project.activeSequence = seqs.length - 1;
  return { ok: true, index: seqs.length - 1 };
}

export function removeSequence(project, index) {
  const seqs = project?.sequences;
  if (!Array.isArray(seqs) || index < 0 || index >= seqs.length)
    return { ok: false, error: 'Sequence not found' };
  if (seqs.length <= 1) return { ok: false, error: 'A project must keep at least one sequence' };
  seqs.splice(index, 1);
  let active = Number(project.activeSequence) || 0;
  if (active >= seqs.length) active = seqs.length - 1;
  if (active > index) active--;
  project.activeSequence = active;
  return { ok: true };
}

export function moveSequence(project, index, newIndex) {
  const seqs = project?.sequences;
  if (!Array.isArray(seqs) || index < 0 || index >= seqs.length)
    return { ok: false, error: 'Sequence not found' };
  const clamped = Math.max(0, Math.min(seqs.length - 1, newIndex));
  if (clamped === index) return { ok: true, unchanged: true };
  const [seq] = seqs.splice(index, 1);
  seqs.splice(clamped, 0, seq);
  project.activeSequence = clamped;
  return { ok: true, index: clamped };
}

export function addTrack(project, seqIndex, propertyId, descriptor) {
  const seq = project?.sequences?.[seqIndex];
  if (!seq) return { ok: false, error: 'Sequence not found' };
  const id = String(propertyId || '').trim();
  if (!id) return { ok: false, error: 'Property ID is required' };
  if (!Array.isArray(seq.tracks)) seq.tracks = [];
  if (seq.tracks.some((t) => t && t.propertyId === id))
    return { ok: false, error: `A track for '${id}' already exists in this sequence` };
  const track = {
    propertyId: id,
    targetId: id,
    displayName: descriptor?.displayName || id,
    enabled: true,
    valueType: descriptor?.valueType || 'float',
    defaultInterpolation: descriptor?.defaultInterpolation || 'linear',
    extrapolation: 'hold',
    keyframes: [],
    modifiers: [],
    constraints: [],
  };
  seq.tracks.push(track);
  return { ok: true, index: seq.tracks.length - 1, track };
}

export function removeTrack(project, seqIndex, trackIndex) {
  const seq = project?.sequences?.[seqIndex];
  if (!seq || !Array.isArray(seq.tracks) || trackIndex < 0 || trackIndex >= seq.tracks.length)
    return { ok: false, error: 'Track not found' };
  seq.tracks.splice(trackIndex, 1);
  return { ok: true };
}

export function addModifier(project, seqIndex, trackIndex) {
  const track = ensureTrackShape(project?.sequences?.[seqIndex]?.tracks?.[trackIndex]);
  if (!track) return { ok: false, error: 'Track not found' };
  const modifier = {
    type: 'sine', blend: 'add', enabled: true,
    amplitude: [1, 1, 1, 1], offset: [0, 0, 0, 0],
    frequency: 1, phase: 0, seed: 0, octaves: 3,
    lacunarity: 2, gain: 0.5, damping: 4,
  };
  track.modifiers.push(modifier);
  return { ok: true, index: track.modifiers.length - 1 };
}

export function removeModifier(project, seqIndex, trackIndex, modIndex) {
  const track = project?.sequences?.[seqIndex]?.tracks?.[trackIndex];
  if (!track || !Array.isArray(track.modifiers) || modIndex < 0 || modIndex >= track.modifiers.length)
    return { ok: false, error: 'Modifier not found' };
  track.modifiers.splice(modIndex, 1);
  return { ok: true };
}

export function moveModifier(project, seqIndex, trackIndex, modIndex, newIndex) {
  const track = project?.sequences?.[seqIndex]?.tracks?.[trackIndex];
  if (!track || !Array.isArray(track.modifiers) || modIndex < 0 || modIndex >= track.modifiers.length)
    return { ok: false, error: 'Modifier not found' };
  const clamped = Math.max(0, Math.min(track.modifiers.length - 1, newIndex));
  if (clamped === modIndex) return { ok: true, unchanged: true };
  const [m] = track.modifiers.splice(modIndex, 1);
  track.modifiers.splice(clamped, 0, m);
  return { ok: true, index: clamped };
}

export function addConstraint(project, seqIndex, trackIndex) {
  const track = ensureTrackShape(project?.sequences?.[seqIndex]?.tracks?.[trackIndex]);
  if (!track) return { ok: false, error: 'Track not found' };
  track.constraints.push({ type: 'clamp', enabled: true, parameters: {} });
  return { ok: true, index: track.constraints.length - 1 };
}

export function removeConstraint(project, seqIndex, trackIndex, constraintIndex) {
  const track = project?.sequences?.[seqIndex]?.tracks?.[trackIndex];
  if (!track || !Array.isArray(track.constraints) || constraintIndex < 0 || constraintIndex >= track.constraints.length)
    return { ok: false, error: 'Constraint not found' };
  track.constraints.splice(constraintIndex, 1);
  return { ok: true };
}

// ── Graph derivation ───────────────────────────────────────────────────────

function commandTypeMeta(registry, type) {
  const commands = Array.isArray(registry?.commands) ? registry.commands : [];
  return commands.find((c) => c && c.type === type) || null;
}

function categoryMeta(registry, category) {
  const commands = Array.isArray(registry?.commands) ? registry.commands : [];
  return commands.find((c) => c && c.category === category) || null;
}

function brushIdOf(command) {
  if (!isObject(command)) return '';
  const p = command.parameters;
  if (isObject(p) && typeof p.brushId === 'string' && p.brushId) return p.brushId;
  if (typeof command.target === 'string' && command.target && String(command.type || '').includes('Brush')) return command.target;
  return '';
}

function brushRole(type) {
  const t = String(type || '');
  if (t === 'CreateBrush') return 'create';
  if (t === 'EditBrush') return 'edit';
  if (t === 'MoveBrush') return 'move';
  if (t === 'RotateBrush') return 'rotate';
  if (t === 'ScaleBrush') return 'scale';
  if (t === 'SetBrushOperation') return 'operation';
  if (t === 'SetBrushFalloff') return 'falloff';
  if (t === 'SetBrushMaterial') return 'material';
  if (t === 'ApplyBrush') return 'apply';
  if (t === 'RemoveBrush') return 'remove';
  return 'command';
}

function safeKey(value) {
  return encodeURIComponent(String(value ?? '')).replace(/%/g, '_');
}

function makeNode(kind, id, label, data = {}, extra = {}) {
  return {
    id, kind, type: kind === 'group' ? 'group' : 'editor', label,
    data: { kind, label, ...data },
    ...extra,
  };
}

function makeEdge(id, source, target, kind, label = '', semantic = false, extra = {}) {
  return { id, source, target, kind, label, semantic, ...extra };
}

export function effectiveCommandTarget(command) {
  const p = isObject(command?.parameters) ? command.parameters : {};
  for (const key of ['brushId', 'objectId', 'materialId', 'layerId', 'property', 'target', 'lightId']) {
    if (typeof p[key] === 'string' && p[key]) {
      if (key === 'target' && command.type === 'SetProperty' && typeof p.property === 'string') continue;
      return p[key];
    }
  }
  return typeof command?.target === 'string' ? command.target : '';
}

function trackView(track) {
  if (!isObject(track)) return null;
  return {
    ...track,
    enabled: track.enabled !== false,
    valueType: track.valueType || 'float',
    defaultInterpolation: track.defaultInterpolation || 'linear',
    extrapolation: track.extrapolation || 'hold',
    keyframes: Array.isArray(track.keyframes) ? track.keyframes : [],
    modifiers: Array.isArray(track.modifiers) ? track.modifiers : [],
    constraints: Array.isArray(track.constraints) ? track.constraints : [],
  };
}

export function buildGraph(project, options = {}) {
  const registry = options.registry || {};
  const organization = options.organization || 'category';
  const layout = sequenceLayout(project);
  const log = commandLog(project);
  const commands = log.commands.filter(isObject);
  const seqs = Array.isArray(project.sequences) ? project.sequences : [];
  const recipe = isObject(project.sceneRecipe) ? project.sceneRecipe : {};

  const nodes = [];
  const edges = [];
  const groups = new Map(); // groupId -> { id, label, kind, childIds, meta }
  const groupFor = (id, label, kind = 'group', meta = {}) => {
    if (!groups.has(id)) groups.set(id, { id, label, kind, childIds: [], meta });
    return groups.get(id);
  };
  const addToGroup = (groupId, node) => {
    const g = groupFor(groupId, groupId.replace(/^group:/, ''));
    g.childIds.push(node.id);
    node.parent = groupId;
    nodes.push(node);
    return node;
  };
  groupFor('group:project', 'Project & Scene');
  groupFor('group:resources', 'Scene Resources');
  groupFor('group:properties', 'Properties');
  groupFor('group:brushes', 'Brushes');

  // ── Project / recipe / simulation / render nodes ───────────────────────
  const fps = getFps(project);
  const duration = layout.combinedDuration;
  addToGroup('group:project',
    makeNode('project', 'project', project.name || 'Untitled Animation', {
      summary: `${duration.toFixed(2)}s · ${fps.toFixed(2)} FPS · ${seqs.length} sequence(s) · ${commands.length} command(s)`,
      path: ['metadata', 'name'],
    }));
  addToGroup('group:project',
    makeNode('recipe', 'recipe', `${recipe.sceneType || 'empty'} · ${recipe.sceneName || 'Scene'}`, {
      summary: `world ${recipe.worldSize ?? '-'} · chunk ${recipe.chunkSize ?? '-'} · ${(recipe.dynamicLayers || []).length} layer(s) · ${(recipe.objects || []).length} object(s) · ${(recipe.assets || []).length} asset(s)`,
      path: ['sceneRecipe'],
    }));
  addToGroup('group:project',
    makeNode('simulation', 'simulation', 'Simulation Timeline', {
      summary: `step ${project.simulation?.fixedTimeStep ?? 0} · seed ${project.simulation?.seed ?? 0} · ${project.simulation?.deterministic === false ? 'realtime' : 'deterministic'}${project.simulation?.checkpointsEnabled === false ? '' : ' · checkpoints'}`,
      path: ['simulation'],
    }));
  const projectRS = project.renderSettings || {};
  addToGroup('group:project',
    makeNode('render', 'render:project', 'Project Render Settings', {
      summary: `${projectRS.width ?? '-'}×${projectRS.height ?? '-'} · ${projectRS.outputMode || 'image_sequence'}/${projectRS.imageFormat || 'png'} · ${projectRS.qualityPreset || 'Standard'}`,
      path: ['renderSettings'],
      scope: 'project',
    }));
  edges.push(makeEdge('project:recipe', 'project', 'recipe', 'structure', 'contains'));
  edges.push(makeEdge('project:simulation', 'project', 'simulation', 'structure', 'contains'));
  edges.push(makeEdge('project:render', 'project', 'render:project', 'structure', 'contains'));

  // ── Scene recipe resources (layers, objects, materials, assets) ────────
  const resources = new Map(); // key -> node id
  const addResource = (key, kindLabel, idLabel, summary, source = 'recipe') => {
    if (resources.has(key)) return resources.get(key);
    const nodeId = `resource:${safeKey(key)}`;
    addToGroup('group:resources', makeNode('resource', nodeId, `${kindLabel} ${idLabel}`, {
      summary, resourceKey: key, resourceKind: kindLabel, path: source === 'recipe' ? ['sceneRecipe'] : null,
    }));
    resources.set(key, nodeId);
    return nodeId;
  };
  for (const layer of Array.isArray(recipe.dynamicLayers) ? recipe.dynamicLayers : []) {
    if (!isObject(layer)) continue;
    const id = String(layer.layerId ?? layer.id ?? layer.name ?? 'layer');
    addResource(`layer:${id}`, 'Layer', id, `${layer.name || id} · ${layer.renderer || 'Solid'}${layer.enabled === false ? ' · disabled' : ''}`);
  }
  for (const obj of Array.isArray(recipe.objects) ? recipe.objects : []) {
    if (!isObject(obj)) continue;
    const id = String(obj.objectId ?? obj.id ?? obj.name ?? 'object');
    addResource(`object:${id}`, 'Object', id, obj.kind || obj.type || obj.name || 'scene object');
  }
  if (isObject(recipe.materials)) {
    for (const key of Object.keys(recipe.materials)) {
      addResource(`material:${key}`, 'Material', key, summarizeJson(recipe.materials[key]));
    }
  }
  for (const asset of Array.isArray(recipe.assets) ? recipe.assets : []) {
    if (!isObject(asset)) continue;
    const key = String(asset.key ?? asset.path ?? 'asset');
    addResource(`asset:${key}`, 'Asset', key, `${asset.type || 'asset'} · ${asset.path || ''}${asset.required ? ' · required' : ''}`);
  }
  if (groups.get('group:resources')?.childIds.length) {
    edges.push(makeEdge('recipe:resources', 'recipe', 'group:resources', 'structure', 'declares', true, { semanticTargetGroup: true }));
  }

  // ── Property nodes ─────────────────────────────────────────────────────
  const propertyDescriptors = new Map();
  for (const d of Array.isArray(registry?.properties) ? registry.properties : []) {
    if (d && d.id) propertyDescriptors.set(d.id, d);
  }
  const propertyNodes = new Map();
  const ensurePropertyNode = (propertyId) => {
    if (propertyNodes.has(propertyId)) return propertyNodes.get(propertyId);
    const nodeId = `property:${safeKey(propertyId)}`;
    const desc = propertyDescriptors.get(propertyId);
    addToGroup('group:properties', makeNode('property', nodeId, propertyId, {
      propertyId,
      category: desc?.category || 'Property',
      displayName: desc?.displayName || propertyId,
      valueType: desc?.valueType || 'float',
      summary: `${desc?.category || 'Property'} · ${desc?.valueType || 'float'}${desc?.hasRange ? ` · [${desc.minValue}, ${desc.maxValue}]` : ''}`,
      descriptor: desc || null,
    }));
    propertyNodes.set(propertyId, nodeId);
    return nodeId;
  };

  // ── Sequences, tracks, keyframes, sequence render settings ─────────────
  const sequenceNodeIds = [];
  for (let si = 0; si < seqs.length; si++) {
    const seq = seqs[si];
    const info = layout.sequences[si];
    const groupId = `group:sequence:${si}`;
    const seqNodeId = `sequence:${si}`;
    sequenceNodeIds.push(seqNodeId);
    groupFor(groupId, `Sequence ${si + 1}: ${seq?.name || 'Sequence'}`);
    const trackCount = Array.isArray(seq?.tracks) ? seq.tracks.length : 0;
    addToGroup(groupId, makeNode('sequence', seqNodeId, seq?.name || `Sequence ${si + 1}`, {
      sequenceIndex: si,
      summary: `${Number(info?.duration || 0).toFixed(2)}s @ ${Number(info?.start || 0).toFixed(2)}s · ${trackCount} track(s) · ${seq?.transition?.type || 'cut'} · ${Array.isArray(seq?.overlayLayers) ? seq.overlayLayers.length : 0} overlay(s)`,
      timeRange: { start: info?.start ?? 0, duration: info?.duration ?? 0 },
      path: ['sequences', si],
    }));
    edges.push(makeEdge(`project:sequence:${si}`, 'project', seqNodeId, 'structure', 'contains'));
    const seqRS = seq?.renderSettings || {};
    const renderNodeId = `render:seq:${si}`;
    addToGroup(groupId, makeNode('render', renderNodeId, 'Sequence Render Settings', {
      summary: `${seqRS.width ?? projectRS.width ?? '-'}×${seqRS.height ?? projectRS.height ?? '-'} · ${seqRS.outputMode || 'mp4'}/${seqRS.videoCodec || 'h264'} · CRF ${seqRS.crf ?? 18}`,
      path: ['sequences', si, 'renderSettings'],
      scope: 'sequence',
      sequenceIndex: si,
    }));
    edges.push(makeEdge(`sequence:${si}:render`, seqNodeId, renderNodeId, 'structure', 'uses'));

    const tracks = Array.isArray(seq?.tracks) ? seq.tracks : [];
    for (let ti = 0; ti < tracks.length; ti++) {
      const track = trackView(tracks[ti]);
      if (!track) continue;
      const trackNodeId = `track:${si}:${ti}`;
      addToGroup(groupId, makeNode('track', trackNodeId, track.displayName || track.propertyId, {
        sequenceIndex: si,
        trackIndex: ti,
        propertyId: track.propertyId,
        summary: `${track.propertyId} → ${track.targetId || track.propertyId} · ${track.valueType} · ${track.keyframes.length} key(s) · ${track.defaultInterpolation || 'linear'} · ${track.extrapolation || 'hold'}${track.enabled === false ? ' · disabled' : ''}`,
        path: ['sequences', si, 'tracks', ti],
      }));
      edges.push(makeEdge(`sequence:${si}:track:${ti}:contains`, seqNodeId, trackNodeId, 'contains', 'track'));
      const propNodeId = ensurePropertyNode(String(track.propertyId || 'property'));
      edges.push(makeEdge(`track:${si}:${ti}:property`, trackNodeId, propNodeId, 'property', 'animates'));
      const keys = Array.isArray(track.keyframes) ? track.keyframes : [];
      for (let ki = 0; ki < keys.length; ki++) {
        const key = keys[ki];
        if (!isObject(key)) continue;
        const keyNodeId = `keyframe:${si}:${ti}:${ki}`;
        addToGroup(groupId, makeNode('keyframe', keyNodeId, formatAnimationValue(key.value) || 'key', {
          sequenceIndex: si,
          trackIndex: ti,
          keyframeIndex: ki,
          timeLocal: Number(key.time) || 0,
          timeGlobal: (info?.start ?? 0) + (Number(key.time) || 0),
          summary: `t=${(Number(key.time) || 0).toFixed(3)}s · ${key.value?.type || 'float'} · ${key.interpolation || 'inherit'}`,
          path: ['sequences', si, 'tracks', ti, 'keyframes', ki],
        }));
        edges.push(makeEdge(`track:${si}:${ti}:key:${ki}`, trackNodeId, keyNodeId, 'keyframe', ''));
      }
    }
  }

  // ── Commands and brush lifecycle ───────────────────────────────────────
  const brushMap = new Map(); // brushId -> { operations: [], createId, removeId, applyIds }
  for (const command of commands) {
    const bid = brushIdOf(command);
    if (!bid) continue;
    if (!brushMap.has(bid)) brushMap.set(bid, { brushId: bid, operations: [], createId: '', removeId: '', applyIds: [] });
    const entry = brushMap.get(bid);
    const role = brushRole(command.type);
    entry.operations.push({ id: command.id, type: command.type, role, time: Number(command.time) || 0 });
    if (role === 'create') entry.createId = command.id;
    if (role === 'remove') entry.removeId = command.id;
    if (role === 'apply') entry.applyIds.push(command.id);
  }

  const orderedCommands = [...commands].sort((a, b) => {
    const ka = commandOrderKey(a); const kb = commandOrderKey(b);
    if (ka.time !== kb.time) return ka.time - kb.time;
    if (ka.seq !== kb.seq) return ka.seq - kb.seq;
    return ka.id < kb.id ? -1 : ka.id > kb.id ? 1 : 0;
  });

  const commandGroupFor = (command) => {
    const meta = commandTypeMeta(registry, command.type);
    const category = meta?.category || command.group || 'Unknown';
    const bid = brushIdOf(command);
    if (organization === 'brush') {
      if (bid) return { id: `group:brush:${safeKey(bid)}`, label: `Brush ${bid}` };
      return { id: `group:commands:${safeKey(category)}`, label: category };
    }
    if (organization === 'category') {
      if (bid) return { id: `group:brush:${safeKey(bid)}`, label: `Brush ${bid}` };
      return { id: `group:commands:${safeKey(category)}`, label: category };
    }
    if (organization === 'sequence') {
      const seq = sequenceAtGlobalTime(project, Number(command.time) || 0);
      if (seq) return { id: `group:time-seq:${seq.index}`, label: `Commands · ${seq.name}` };
      return { id: 'group:time-outside', label: 'Commands · Outside Sequences' };
    }
    if (organization === 'target') {
      const target = effectiveCommandTarget(command);
      if (bid) return { id: `group:target:brush:${safeKey(bid)}`, label: `Brush ${bid}` };
      if (target) return { id: `group:target:${safeKey(target)}`, label: `Target ${target}` };
      return { id: `group:commands:${safeKey(category)}`, label: category };
    }
    // temporal bins
    const total = Math.max(duration, 1);
    const bins = Math.max(1, Math.min(8, Math.ceil(total / 2)));
    const bin = Math.max(0, Math.min(bins - 1, Math.floor(((Number(command.time) || 0) / total) * bins)));
    const a = (total * bin / bins).toFixed(1);
    const b = (total * (bin + 1) / bins).toFixed(1);
    return { id: `group:temporal:${bin}`, label: `Commands · ${a}–${b}s` };
  };

  const brushHubNodes = new Map();
  const ensureBrushHub = (brushId) => {
    if (brushHubNodes.has(brushId)) return brushHubNodes.get(brushId);
    const entry = brushMap.get(brushId) || { brushId, operations: [], createId: '', removeId: '', applyIds: [] };
    const nodeId = `brush:${safeKey(brushId)}`;
    const first = entry.operations[0];
    const last = entry.operations[entry.operations.length - 1];
    const hub = makeNode('brush', nodeId, `Brush ${brushId}`, {
      brushId,
      summary: `${entry.operations.length} operation(s) · ${entry.operations.map((o) => o.role).join(' → ')}`,
      createCommandId: entry.createId,
      removeCommandId: entry.removeId,
      applyCommandIds: entry.applyIds,
      operations: entry.operations,
      path: null,
    });
    brushHubNodes.set(brushId, hub);
    return hub;
  };

  for (const command of orderedCommands) {
    const meta = commandTypeMeta(registry, command.type);
    const category = meta?.category || command.group || 'Unknown';
    const bid = brushIdOf(command);
    const group = commandGroupFor(command);
    groupFor(group.id, group.label);
    const role = bid ? brushRole(command.type) : '';
    const node = makeNode('command', `command:${command.id}`, meta?.displayName || command.type || command.id, {
      commandId: command.id,
      commandType: command.type,
      category,
      displayName: meta?.displayName || command.type,
      schemaVersion: command.schemaVersion ?? 1,
      reversible: meta?.reversible ?? false,
      time: Number(command.time) || 0,
      frame: Number(command.frame) || 0,
      sequenceOrdinal: Number(command.sequence) || 0,
      target: command.target || '',
      description: command.description || '',
      enabled: command.enabled !== false,
      status: command.status || 'pending',
      error: command.error || '',
      validation: command.validation || '',
      brushId: bid || '',
      brushRole: role,
      summary: `${command.type} · t=${(Number(command.time) || 0).toFixed(2)}s f=${command.frame ?? 0} · #${command.sequence ?? 0}${command.target ? ` · ${command.target}` : ''}${role ? ` · ${role}` : ''}`,
      path: ['commandLog', 'commands', log.commands.indexOf(command)],
      supportsDuplicate: true,
      supportsDelete: true,
    });
    addToGroup(group.id, node);
  }

  // Brush hub nodes / lifecycle edges. For category/brush organizations, hub
  // nodes share the brush lane group; otherwise they live in group:brushes.
  for (const [brushId, entry] of brushMap) {
    const hub = ensureBrushHub(brushId);
    const categoryOrg = organization === 'category' || organization === 'brush';
    const bidGroup = `group:brush:${safeKey(brushId)}`;
    if (categoryOrg && groups.has(bidGroup)) {
      hub.parent = bidGroup;
      groups.get(bidGroup).childIds.unshift(hub.id);
      nodes.push(hub);
    } else {
      addToGroup('group:brushes', hub);
    }
    for (const op of entry.operations) {
      edges.push(makeEdge(
        `brush:${safeKey(brushId)}:lifecycle:${op.id}`,
        hub.id, `command:${op.id}`, 'brush-lifecycle', op.role,
      ));
    }
  }

  // ── Explicit dependency edges ──────────────────────────────────────────
  const commandIds = new Set(commands.map((c) => c.id));
  for (const command of commands) {
    const deps = Array.isArray(command.dependencies) ? command.dependencies : [];
    for (const dep of deps) {
      if (!dep) continue;
      if (!commandIds.has(dep)) continue; // missing dependency is a validation error
      edges.push(makeEdge(`dep:${dep}->${command.id}`, `command:${dep}`, `command:${command.id}`,
        'dependency', 'depends', true, { dependencySource: dep, dependencyTarget: command.id }));
    }
  }

  // ── Temporal ordering edges (derived; non-mutating) ────────────────────
  for (let i = 0; i + 1 < orderedCommands.length; i++) {
    const a = orderedCommands[i];
    const b = orderedCommands[i + 1];
    edges.push(makeEdge(`temporal:${a.id}->${b.id}`, `command:${a.id}`, `command:${b.id}`,
      'temporal', '', false));
  }

  // ── Derived sequence membership edges for commands ─────────────────────
  for (const command of commands) {
    const seq = sequenceAtGlobalTime(project, Number(command.time) || 0);
    if (!seq) continue;
    const seqNodeId = `sequence:${seq.index}`;
    if (!sequenceNodeIds.includes(seqNodeId)) continue;
    edges.push(makeEdge(`occurs:${command.id}->${seq.index}`, `command:${command.id}`, seqNodeId,
      'sequence-membership', 'occurs in', false));

    // Semantic target edges to scene resources/properties.
    const target = effectiveCommandTarget(command);
    if (target) {
      const resourceKeyCandidates = [
        `object:${target}`, `material:${target}`, `layer:${target}`, `asset:${target}`,
      ];
      for (const key of resourceKeyCandidates) {
        if (resources.has(key)) {
          edges.push(makeEdge(`target:${command.id}->${key}`, `command:${command.id}`, resources.get(key),
            'target', 'targets', false));
          break;
        }
      }
      if (propertyNodes.has(target) && !brushIdOf(command)) {
        edges.push(makeEdge(`targetprop:${command.id}->${safeKey(target)}`, `command:${command.id}`,
          propertyNodes.get(target), 'target', 'targets', false));
      }
    }
  }

  // Materialize groups as graph nodes (group nodes first so parents precede
  // children in Vue Flow).
  const groupNodes = [];
  const materializedGroups = [];
  for (const g of groups.values()) {
    if (!g.childIds.length) continue;
    materializedGroups.push(g);
    groupNodes.push(makeNode('group', g.id, g.label, {
      groupKind: g.kind,
      childCount: g.childIds.length,
      childIds: [...g.childIds],
      collapsible: true,
    }));
  }
  // Filter edges whose endpoints don't exist (e.g. group:resources edge to group
  // node itself is valid once materialized).
  const allNodes = [...groupNodes, ...nodes];
  const ids = new Set(allNodes.map((n) => n.id));
  const filteredEdges = edges.filter((e) => ids.has(e.source) && ids.has(e.target));
  return { nodes: allNodes, edges: filteredEdges, groups: materializedGroups };
}

export function summarizeJson(value) {
  if (value === null || value === undefined) return '';
  if (typeof value !== 'object') return String(value);
  if (Array.isArray(value)) return `${value.length} item(s)`;
  const keys = Object.keys(value);
  if (keys.length <= 3) return keys.map((k) => `${k}=${typeof value[k] === 'object' ? '…' : value[k]}`).join(' · ');
  return `${keys.length} fields`;
}

// ── Timeline helpers ───────────────────────────────────────────────────────

export function buildTimeline(project) {
  const layout = sequenceLayout(project);
  const commands = commandLog(project).commands.filter(isObject);
  const rows = [];
  for (const seq of layout.sequences) rows.push({ kind: 'sequence', ...seq });
  const commandRows = commands.map((c) => {
    const meta = c.type;
    return {
      kind: 'command', id: c.id, type: c.type,
      category: c.group || 'Unknown',
      time: Number(c.time) || 0,
      frame: Number(c.frame) || 0,
      label: c.type,
      target: c.target || '',
      timeGlobal: Number(c.time) || 0,
    };
  });
  const seqs = Array.isArray(project.sequences) ? project.sequences : [];
  const trackRows = [];
  for (let si = 0; si < seqs.length; si++) {
    const seq = seqs[si];
    const start = layout.sequences[si]?.start ?? 0;
    const tracks = Array.isArray(seq?.tracks) ? seq.tracks : [];
    for (let ti = 0; ti < tracks.length; ti++) {
      const track = trackView(tracks[ti]);
      if (!track) continue;
      const keys = (track.keyframes || []).map((key, ki) => ({
        kind: 'keyframe', sequenceIndex: si, trackIndex: ti, keyframeIndex: ki,
        timeLocal: Number(key.time) || 0,
        timeGlobal: start + (Number(key.time) || 0),
        value: key.value, interpolation: key.interpolation || 'inherit',
      }));
      trackRows.push({
        kind: 'track', sequenceIndex: si, trackIndex: ti,
        propertyId: track.propertyId, displayName: track.displayName || track.propertyId,
        enabled: track.enabled !== false, valueType: track.valueType, keys,
      });
    }
  }
  const marks = {
    commands: commandRows,
    brushCommands: commandRows.filter((c) => String(c.type).includes('Brush')),
    environmentCommands: commandRows.filter((c) => String(c.type).startsWith('Configure') || String(c.type).startsWith('Set') && /Weather|TimeOfDay|Season|Sky|Sun|Moon|Cloud|Wind|Water|Snow|Fog|Atmosphere/.test(c.type)),
    cameraCommands: commandRows.filter((c) => c.type === 'SetCameraPose'),
    simulation: [],
  };
  // Derived simulation markers from dayNight/weather config if present.
  const sim = isObject(project.simulation) ? project.simulation : {};
  if (isObject(sim.dayNight) && sim.dayNight.enabled) {
    marks.simulation.push({ kind: 'simulation', label: 'Day/Night cycle', timeGlobal: 0, detail: sim.dayNight });
  }
  if (isObject(sim.weather) && Object.keys(sim.weather).length) {
    marks.simulation.push({ kind: 'simulation', label: 'Weather timeline', timeGlobal: 0, detail: sim.weather });
  }
  return { layout, commands: commandRows, tracks: trackRows, marks };
}

// ── Serialization ──────────────────────────────────────────────────────────

export function serializeProject(project) {
  return JSON.stringify(project, null, 2);
}

export function parseProject(jsonText) {
  const parsed = JSON.parse(jsonText);
  if (!isObject(parsed)) throw new Error('Project root must be a JSON object');
  return parsed;
}

export function projectIdentity(project, path) {
  if (path) return `path:${path}`;
  return `name:${project?.name || 'Untitled Animation'}|${project?.scene?.path || ''}`;
}

export function preserveUnknownFields(project) {
  // The raw object already holds every field; this helper exists as a
  // documented invariant for tests: unknown top-level keys are retained.
  const unknown = {};
  for (const key of Object.keys(project || {})) {
    if (!KNOWN_TOP_LEVEL.has(key)) unknown[key] = project[key];
  }
  return unknown;
}
