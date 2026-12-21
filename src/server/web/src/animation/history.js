// Lightweight transactional undo/redo history for the Animation Graph Editor.
//
// Each transaction records section-level before/after patches (for example a
// command array, one sequence/track, simulation or a layout entry) rather than
// cloning the full project for every small edit. Undo/redo mutate the raw
// project/layout roots in place; the Vue store rebuilds its derived graph and
// schedules engine validation afterwards.

import { cloneJson, getPath, setPath, deletePath } from './projectAdapter.js';

export function diffPath(root, path) {
  // Returns before/after snapshots for applying an inversion later. Callers
  // use this around a mutation, or simply capture clonePath() before editing.
  return cloneJson(getPath(root, path));
}

export function applyHistoryPatch(roots, patch, side) {
  const root = roots[patch.root];
  if (!root) return;
  const value = patch[side];
  if (value === undefined) deletePath(root, patch.path);
  else setPath(root, patch.path, cloneJson(value));
}

export class EditHistory {
  constructor(limit = 100) {
    this.limit = Math.max(1, limit);
    this.undoStack = [];
    this.redoStack = [];
  }

  get canUndo() { return this.undoStack.length > 0; }
  get canRedo() { return this.redoStack.length > 0; }
  get undoLabel() { return this.undoStack.length ? this.undoStack[this.undoStack.length - 1].label : ''; }
  get redoLabel() { return this.redoStack.length ? this.redoStack[this.redoStack.length - 1].label : ''; }

  record(label, patches) {
    const cleaned = (patches || []).filter((p) => p && p.path && JSON.stringify(p.before) !== JSON.stringify(p.after));
    if (!cleaned.length) return false;
    this.undoStack.push({ label: label || 'Edit', patches: cleaned });
    if (this.undoStack.length > this.limit) this.undoStack.shift();
    this.redoStack = [];
    return true;
  }

  undo(roots) {
    const entry = this.undoStack.pop();
    if (!entry) return null;
    // Apply before snapshots in reverse order.
    for (let i = entry.patches.length - 1; i >= 0; i--) {
      applyHistoryPatch(roots, entry.patches[i], 'before');
    }
    this.redoStack.push(entry);
    return entry;
  }

  redo(roots) {
    const entry = this.redoStack.pop();
    if (!entry) return null;
    for (const patch of entry.patches) {
      applyHistoryPatch(roots, patch, 'after');
    }
    this.undoStack.push(entry);
    return entry;
  }

  clear() {
    this.undoStack = [];
    this.redoStack = [];
  }
}

// Captures section snapshots and returns patches after a mutator runs.
export function createTransaction(roots, pathsByRoot, label, mutator) {
  const entries = [];
  for (const [rootName, paths] of Object.entries(pathsByRoot || {})) {
    const root = roots[rootName];
    if (!root) continue;
    for (const path of paths) {
      entries.push({ root: rootName, path, before: cloneJson(getPath(root, path)) });
    }
  }
  const result = mutator();
  const patches = [];
  for (const entry of entries) {
    const after = cloneJson(getPath(roots[entry.root], entry.path));
    if (JSON.stringify(entry.before) !== JSON.stringify(after)) {
      patches.push({ root: entry.root, path: entry.path, before: entry.before, after });
    }
  }
  return { result, patches, label };
}
