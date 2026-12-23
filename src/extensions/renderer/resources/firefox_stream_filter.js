// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): Firefox's StreamFilter,
// which webRequest.filterResponseData() returns. Its states and what each
// method does in them are Firefox's
// (toolkit/components/extensions/webrequest/StreamFilterChild.cpp). The natives
// (extensions/renderer/api/firefox_stream_filter.h) move the data.

const natives = requireNative('firefoxStreamFilter');

class StreamFilterDataEvent extends Event {
  #data;

  constructor(data) {
    super('data');
    this.#data = data;
  }

  get data() {
    return this.#data;
  }
}

class StreamFilter extends EventTarget {
  #filter;
  #status = 'uninitialized';
  #error = '';
  // The browser's events that the listeners didn't get yet.
  #events = [];
  // onstart and so on: undefined until it is first set.
  #handlers = {__proto__: null};

  static {
    for (const type of ['start', 'data', 'stop', 'error']) {
      Object.defineProperty(this.prototype, `on${type}`, {
        configurable: true,
        enumerable: true,
        get() {
          return this.#handlers[type] ?? null;
        },
        set(handler) {
          // As a DOM event handler: its place among the listeners is where it
          // was first set.
          if (this.#handlers[type] === undefined) {
            this.addEventListener(
                type, event => this.#handlers[type]?.call(this, event));
          }
          this.#handlers[type] = typeof handler === 'function' ? handler : null;
        },
      });
    }
  }

  constructor(requestId) {
    super();
    this.#filter = natives.Connect(requestId, (type, detail) => {
      if (!this.#hasEnded()) {
        this.#events.push({type, detail});
        this.#dispatchEvents();
      }
    });
  }

  get status() {
    return this.#status;
  }

  get error() {
    return this.#error;
  }

  write(data) {
    if (this.#hasEnded() || !this.#hasStarted()) {
      this.#throwInState('write');
    }
    if (!natives.Write(this.#filter, data)) {
      throw new TypeError(
          'StreamFilter.write: the data is not an ArrayBuffer or a Uint8Array');
    }
  }

  suspend() {
    if (this.#status === 'transferringdata') {
      this.#status = 'suspended';
    } else if (this.#status !== 'suspended') {
      this.#throwInState('suspend');
    }
  }

  resume() {
    if (this.#status === 'suspended') {
      this.#status = 'transferringdata';
      // The caller sees the new status before the listeners get what waited.
      Promise.resolve().then(() => this.#dispatchEvents());
    } else if (this.#status !== 'transferringdata') {
      this.#throwInState('resume');
    }
  }

  close() {
    if (this.#status !== 'closed') {
      this.#end('close', 'closed');
      natives.Close(this.#filter);
    }
  }

  disconnect() {
    if (this.#status !== 'disconnected') {
      this.#end('disconnect', 'disconnected');
      // The browser still has the data that the listeners didn't get, and
      // writes it first.
      natives.Disconnect(this.#filter);
    }
  }

  #hasStarted() {
    return this.#status !== 'uninitialized';
  }

  #hasEnded() {
    return ['closed', 'disconnected', 'failed'].includes(this.#status);
  }

  #end(method, status) {
    if (this.#hasEnded() || !this.#hasStarted()) {
      this.#throwInState(method);
    }
    this.#status = status;
    this.#events = [];
  }

  #throwInState(method) {
    throw new Error(`StreamFilter.${method}: the filter is ${this.#status}`);
  }

  #dispatchEvents() {
    while (this.#events.length > 0) {
      const {type, detail} = this.#events[0];
      // As in Firefox, a suspended filter gets its stop event when no data
      // waits.
      if (type === 'data' && this.#status === 'suspended') {
        return;
      }
      this.#events.shift();
      switch (type) {
        case 'start':
          this.#status = 'transferringdata';
          this.dispatchEvent(new Event('start'));
          break;
        case 'data':
          natives.DataReceived(this.#filter);
          this.dispatchEvent(new StreamFilterDataEvent(detail));
          break;
        case 'stop':
          this.#status = 'finishedtransferringdata';
          this.dispatchEvent(new Event('stop'));
          break;
        case 'error':
          this.#status = 'failed';
          this.#error = detail;
          this.dispatchEvent(new Event('error'));
          break;
      }
    }
  }
}

exports.$set('createStreamFilter', requestId => new StreamFilter(requestId));
