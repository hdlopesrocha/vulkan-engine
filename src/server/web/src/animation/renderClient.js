// Render submission/status/video-retrieval client for the Animation Graph
// Editor. Pure JS so it is testable with an injected request function and
// timer functions. The actual rendering and UTF-8 file serving remain on the
// existing engine/WebServer side; this module only drives the existing
// request/status contract and exposes the confirmed video GET URL.

export function initialRenderState() {
  return {
    status: 'idle', // idle | validating | starting | rendering | encoding | completed | failed | cancelled | invalid
    jobId: '',
    progress: 0,
    currentFrame: 0,
    totalFrames: 0,
    submittedFrames: 0,
    encodedFrames: 0,
    failedFrames: 0,
    mp4Progress: 0,
    mp4Total: 0,
    elapsedSeconds: 0,
    estimatedRemainingSeconds: 0,
    statusMessage: '',
    error: '',
    videoAvailable: false,
    videoUrl: '',
    videoError: '',
    validation: null,
    lastResponse: null,
  };
}

function normalizeState(raw) {
  const s = raw || '';
  if (s === 'rendering' || s === 'encoding' || s === 'completed' || s === 'failed' ||
      s === 'cancelled' || s === 'idle') return s;
  return 'idle';
}

export class AnimationRenderClient {
  constructor({
    sendCommand,
    onUpdate = () => {},
    pollIntervalMs = 500,
    setTimeoutFn = (fn, ms) => setTimeout(fn, ms),
    clearTimeoutFn = (id) => clearTimeout(id),
  }) {
    if (typeof sendCommand !== 'function') throw new Error('sendCommand is required');
    this.sendCommand = sendCommand;
    this.onUpdate = onUpdate;
    this.pollIntervalMs = pollIntervalMs;
    this.setTimeoutFn = setTimeoutFn;
    this.clearTimeoutFn = clearTimeoutFn;
    this.state = initialRenderState();
    this.timer = null;
    this.polling = false;
    this.generation = 0;
  }

  snapshot() {
    return { ...this.state, validation: this.state.validation ? JSON.parse(JSON.stringify(this.state.validation)) : null };
  }

  publish(patch) {
    this.state = { ...this.state, ...patch };
    this.onUpdate(this.snapshot());
  }

  stopPolling() {
    this.generation++;
    if (this.timer != null) {
      this.clearTimeoutFn(this.timer);
      this.timer = null;
    }
    this.polling = false;
  }

  reset() {
    this.stopPolling();
    this.state = initialRenderState();
    this.onUpdate(this.snapshot());
  }

  applyJobResponse(response) {
    if (!response || !response.ok || !response.job) {
      const error = response?.error || 'render status request failed';
      this.stopPolling();
      this.publish({ status: 'failed', error, statusMessage: 'Render failed', videoAvailable: false, videoUrl: '', lastResponse: response || null });
      return false;
    }
    const job = response.job;
    const jobState = normalizeState(job.state);
    const videoAvailable = jobState === 'completed' && job.videoAvailable === true &&
      typeof job.videoUrl === 'string' && job.videoUrl.length > 0;
    const patch = {
      jobId: job.id || this.state.jobId,
      status: jobState,
      progress: Number(job.progress) || 0,
      currentFrame: Number(job.currentFrame) || 0,
      totalFrames: Number(job.totalFrames) || 0,
      submittedFrames: Number(job.submittedFrames) || 0,
      encodedFrames: Number(job.encodedFrames) || 0,
      failedFrames: Number(job.failedFrames) || 0,
      mp4Progress: Number(job.mp4Progress) || 0,
      mp4Total: Number(job.mp4Total) || 0,
      elapsedSeconds: Number(job.elapsedSeconds) || 0,
      estimatedRemainingSeconds: Number(job.estimatedRemainingSeconds) || 0,
      statusMessage: job.statusMessage || '',
      error: jobState === 'failed' ? (job.error || 'render failed') : '',
      videoAvailable,
      videoUrl: videoAvailable ? job.videoUrl : '',
      videoError: videoAvailable && this.state.videoUrl && this.state.videoUrl === job.videoUrl ? this.state.videoError : '',
      lastResponse: response,
    };
    if (jobState === 'completed' && !videoAvailable) {
      // A job cannot be considered complete/available until the server exposes
      // a confirmed video URL plus videoAvailable=true.
      patch.status = 'rendering';
      patch.statusMessage = job.statusMessage || 'Waiting for rendered video availability...';
    }
    this.publish(patch);
    if (jobState === 'completed' && videoAvailable) {
      this.stopPolling();
    } else if (jobState === 'failed' || jobState === 'cancelled' || jobState === 'idle') {
      this.stopPolling();
    }
    return true;
  }

  // Validate via the injected server validation callback before submitting.
  // Invalid projects never reach `animation.render.start`.
  async start({ project, path = '', validate }) {
    this.stopPolling();
    const requestGeneration = ++this.generation;
    this.state = { ...initialRenderState(), status: 'validating', statusMessage: 'Validating project...' };
    this.onUpdate(this.snapshot());
    if (typeof validate !== 'function') {
      this.publish({ status: 'failed', error: 'validation callback unavailable', statusMessage: 'Validation failed' });
      return { ok: false, error: 'validation callback unavailable', validation: null };
    }
    let validation;
    try {
      validation = await validate(project, path);
    } catch (e) {
      this.publish({ status: 'failed', error: `validation failed: ${e?.message || e}`, statusMessage: 'Validation failed' });
      return { ok: false, error: `validation failed: ${e?.message || e}`, validation: null };
    }
    if (requestGeneration !== this.generation) return { ok: false, error: 'cancelled' };
    if (validation && validation.ok === false) {
      const error = validation.error || 'validation request failed';
      this.publish({ status: 'failed', error, statusMessage: 'Validation failed', validation });
      return { ok: false, error, validation };
    }
    if (!validation || validation.valid !== true) {
      const errors = validation?.errors || [];
      const message = errors.length ? errors[0].message || 'project validation failed' : 'project validation failed';
      const errorText = /^project validation failed/i.test(message) ? message : `Project validation failed: ${message}`;
      this.publish({
        status: 'invalid',
        error: errorText,
        statusMessage: 'Project is invalid — fix validation errors before rendering',
        validation: validation || null,
      });
      return { ok: false, error: message, validation: validation || null };
    }
    if (requestGeneration !== this.generation) return { ok: false, error: 'cancelled' };
    this.publish({ status: 'starting', validation, error: '', statusMessage: 'Submitting render request...' });
    let response;
    try {
      response = await this.sendCommand({ cmd: 'animation.render.start', project, path });
    } catch (e) {
      const error = `render request failed: ${e?.message || e}`;
      this.publish({ status: 'failed', error, statusMessage: 'Render submission failed', lastResponse: null });
      return { ok: false, error };
    }
    if (requestGeneration !== this.generation) return { ok: false, error: 'cancelled' };
    if (!response || response.ok !== true) {
      const error = response?.error || 'render request failed';
      const errors = Array.isArray(response?.errors) ? response.errors : null;
      const invalidValidation = errors && errors.length
        ? { ok: true, valid: false, errors, warnings: [], commandErrors: {} }
        : null;
      this.publish({
        status: errors && errors.length ? 'invalid' : 'failed',
        error,
        statusMessage: errors && errors.length ? 'Project validation failed' : 'Render submission failed',
        validation: invalidValidation || validation,
        lastResponse: response || null,
      });
      return { ok: false, error, validation: invalidValidation };
    }
    if (!response.job) {
      const error = 'render response did not include a job';
      this.publish({ status: 'failed', error, statusMessage: 'Render submission failed', lastResponse: response });
      return { ok: false, error };
    }
    this.state = { ...this.state, validation };
    this.applyJobResponse(response);
    if (this.state.status === 'rendering' || this.state.status === 'encoding') {
      this.schedulePoll(requestGeneration);
    }
    return { ok: true, job: response.job, validation };
  }

  schedulePoll(generation) {
    if (generation !== this.generation) return;
    this.timer = this.setTimeoutFn(() => {
      this.timer = null;
      this.pollOnce(generation);
    }, this.pollIntervalMs);
  }

  async pollOnce(expectedGeneration = null) {
    const generation = expectedGeneration ?? this.generation;
    if (generation !== this.generation) return null;
    if (!this.state.jobId) return null;
    if (this.polling) return null;
    this.polling = true;
    let response;
    try {
      response = await this.sendCommand({ cmd: 'animation.render.status', jobId: this.state.jobId });
    } catch (e) {
      this.polling = false;
      if (generation !== this.generation) return null;
      const error = `render status failed: ${e?.message || e}`;
      this.publish({ status: 'failed', error, statusMessage: 'Render status error', videoAvailable: false, videoUrl: '' });
      this.stopPolling();
      return null;
    }
    this.polling = false;
    if (generation !== this.generation) return null;
    if (!response || response.ok !== true) {
      const error = response?.error || 'render status request failed';
      this.publish({ status: 'failed', error, statusMessage: 'Render status error', videoAvailable: false, videoUrl: '' });
      this.stopPolling();
      return response;
    }
    this.applyJobResponse(response);
    const active = this.state.status === 'rendering' || this.state.status === 'encoding';
    if (active && generation === this.generation) {
      this.schedulePoll(generation);
    } else if (!active && this.timer == null) {
      this.stopPolling();
    }
    return response;
  }

  async cancel() {
    if (!this.state.jobId) return { ok: false, error: 'no active render job' };
    let response;
    try {
      response = await this.sendCommand({ cmd: 'animation.render.cancel', jobId: this.state.jobId });
    } catch (e) {
      return { ok: false, error: `cancel failed: ${e?.message || e}` };
    }
    if (!response || response.ok !== true) {
      return { ok: false, error: response?.error || 'cancel failed' };
    }
    this.publish({ statusMessage: 'Cancellation requested...' });
    return { ok: true };
  }

  handleVideoError(message) {
    const text = typeof message === 'string' && message
      ? message
      : 'The rendered video could not be loaded or played.';
    this.publish({ videoError: text });
  }

  handleVideoLoaded() {
    if (this.state.videoError) this.publish({ videoError: '' });
  }
}
