// Dedicated JSON WebSocket client for the Animation Graph Editor.
//
// The existing chunk viewer owns its own binary CHK1 socket in store.js. This
// client opens a second socket to the same /ws endpoint and speaks only JSON
// text frames (one request object -> one response object, matched by `id`),
// leaving the CHK1 protocol untouched.

export class AnimationSocket {
  constructor({ urlProvider, onStatus = () => {} }) {
    this.urlProvider = urlProvider;
    this.onStatus = onStatus;
    this.ws = null;
    this.connected = false;
    this.nextId = 1;
    this.pending = new Map();
    this.closedByUser = false;
    this.reconnectTimer = null;
    this.connectPromise = null;
    this.wsFactory = (url) => new WebSocket(url);
  }

  status(state, error = '') {
    this.onStatus(state, error);
  }

  connect() {
    if (this.connected && this.ws && this.ws.readyState === 1) return Promise.resolve();
    if (this.connectPromise) return this.connectPromise;
    this.closedByUser = false;
    clearTimeout(this.reconnectTimer);
    const url = this.urlProvider();
    this.status('connecting', url);
    this.connectPromise = new Promise((resolve, reject) => {
      let opened = false;
      let settled = false;
      let ws;
      try {
        ws = this.wsFactory(url);
      } catch (e) {
        this.connectPromise = null;
        this.status('error', `bad URL (${e})`);
        reject(new Error(`bad WebSocket URL (${e})`));
        return;
      }
      this.ws = ws;
      ws.onopen = () => {
        opened = true;
        this.connected = true;
        this.connectPromise = null;
        this.status('connected', 'connected');
        resolve();
      };
      ws.onclose = (ev) => {
        this.connected = false;
        this.ws = null;
        const wasPending = this.connectPromise;
        this.connectPromise = null;
        for (const [, p] of this.pending) {
          clearTimeout(p.timer);
          p.reject(new Error(`connection lost (${ev?.code || 'closed'})`));
        }
        this.pending.clear();
        this.status('disconnected', opened ? 'connection lost' : 'connection refused');
        if (!settled) {
          settled = true;
          reject(new Error(opened ? 'connection lost' : `cannot reach ${url}`));
        }
        void wasPending;
        if (!this.closedByUser) {
          this.reconnectTimer = setTimeout(() => {
            this.connect().catch(() => {});
          }, 1500);
        }
      };
      ws.onerror = () => {
        try { ws.close(); } catch (e) { /* closing */ }
      };
      ws.onmessage = (ev) => {
        if (typeof ev.data !== 'string') return;
        let message;
        try { message = JSON.parse(ev.data); } catch (e) {
          this.status('error', `invalid server JSON: ${e}`);
          return;
        }
        const id = message && message.id;
        if (id !== undefined && this.pending.has(id)) {
          const p = this.pending.get(id);
          this.pending.delete(id);
          clearTimeout(p.timer);
          p.resolve(message);
        }
      };
    });
    return this.connectPromise;
  }

  close() {
    this.closedByUser = true;
    clearTimeout(this.reconnectTimer);
    if (this.ws) {
      try { this.ws.close(); } catch (e) { /* ignore */ }
    }
    this.ws = null;
    this.connected = false;
    for (const [, p] of this.pending) {
      clearTimeout(p.timer);
      p.reject(new Error('socket closed'));
    }
    this.pending.clear();
  }

  async request(payload, timeoutMs = 60000) {
    if (!this.connected || !this.ws || this.ws.readyState !== 1) {
      await this.connect();
    }
    if (!this.connected || !this.ws || this.ws.readyState !== 1) {
      throw new Error('animation server WebSocket is not connected');
    }
    const id = this.nextId++;
    const message = { ...payload, id };
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pending.delete(id);
        reject(new Error(`request timed out: ${payload.cmd || 'command'}`));
      }, timeoutMs);
      this.pending.set(id, { resolve, reject, timer });
      try {
        this.ws.send(JSON.stringify(message));
      } catch (e) {
        clearTimeout(timer);
        this.pending.delete(id);
        reject(e);
      }
    });
  }
}
