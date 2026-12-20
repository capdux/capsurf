// src/js/impl/observable_impl.cp
// Native CP + JS implementation for WICG Observable, Subscriber, and EventTarget.prototype.when().

import {
    JSContext,
    JSValue,
    JS_Eval,
    JS_FreeValue,
    JS_GetException,
    jsIsException,
} from "../qjs_engine.cp";

const OBSERVABLE_BOOTSTRAP_JS: []const u8 =
    \\(function() {
    \\  if (typeof globalThis.Observable === 'function') {
    \\    if (typeof globalThis.__capsurf_install_observable_when === 'function') {
    \\      globalThis.__capsurf_install_observable_when();
    \\    }
    \\    return;
    \\  }
    \\  const _Promise = globalThis.Promise;
    \\  const _TypeError = globalThis.TypeError;
    \\  const _RangeError = globalThis.RangeError;
    \\  const _Object = globalThis.Object;
    \\  const _Array = globalThis.Array;
    \\  const _Symbol = globalThis.Symbol;
    \\  const _WeakMap = globalThis.WeakMap;
    \\  function newAC() {
    \\    ensureAbortControllerPatched();
    \\    const AC = globalThis.AbortController;
    \\    if (typeof AC !== 'function') throw new _TypeError('AbortController is not available');
    \\    return new AC();
    \\  }
    \\  function getCurrentRealmWindow() {
    \\    try {
    \\      const stack = globalThis.__capsurf_active_window_stack;
    \\      if (_Array.isArray(stack) && stack.length > 0) {
    \\        return stack[stack.length - 1];
    \\      }
    \\    } catch (_) {}
    \\    return globalThis;
    \\  }
    \\  function _reportError(e, realmWin) {
    \\    if (isDetachedDoc(realmWin)) return;
    \\    const targetWin = realmWin || getCurrentRealmWindow() || globalThis;
    \\    if (typeof globalThis.ErrorEvent === 'function' && typeof targetWin.dispatchEvent === 'function') {
    \\      let msg = '';
    \\      if (e !== null && typeof e === 'object' && e instanceof globalThis.Error) {
    \\        msg = e.message ? String(e.message) : 'Error';
    \\      } else {
    \\        msg = 'Uncaught ' + String(e);
    \\      }
    \\      let filename = '';
    \\      let lineno = 0;
    \\      let colno = 0;
    \\      const stack = (e && typeof e === 'object' && typeof e.stack === 'string') ? e.stack : (new globalThis.Error().stack || '');
    \\      if (typeof stack === 'string') {
    \\        const lines = stack.split('\n');
    \\        for (let i = 0; i < lines.length; i++) {
    \\          const line = lines[i];
    \\          if (line.indexOf('<observable>') >= 0) continue;
    \\          const m = line.match(/\(?([^\s()]+):(\d+):(\d+)\)?/) || line.match(/\(?([^\s()]+):(\d+)\)?/);
    \\          if (m) {
    \\            filename = m[1] || '';
    \\            lineno = parseInt(m[2], 10) || 1;
    \\            colno = m[3] ? (parseInt(m[3], 10) || 1) : 1;
    \\            break;
    \\          }
    \\        }
    \\      }
    \\      try {
    \\        const ev = new globalThis.ErrorEvent('error', {
    \\          message: msg,
    \\          filename: filename,
    \\          lineno: lineno,
    \\          colno: colno,
    \\          error: e,
    \\          cancelable: true
    \\        });
    \\        targetWin.dispatchEvent(ev);
    \\        return;
    \\      } catch (_) {}
    \\    }
    \\    if (typeof globalThis.reportError === 'function') globalThis.reportError(e);
    \\    else if (typeof console !== 'undefined' && console.error) console.error(e);
    \\  }
    \\
    \\  function _reportUnhandledRejection(reason, realmWin) {
    \\    if (isDetachedDoc(realmWin)) return;
    \\    const targetWin = realmWin || getCurrentRealmWindow() || globalThis;
    \\    const p = _Promise.reject(reason);
    \\    p.catch(() => {});
    \\    _Promise.resolve().then(() => {
    \\      if (isDetachedDoc(targetWin)) return;
    \\      if (typeof targetWin.dispatchEvent === 'function') {
    \\        let ev;
    \\        if (typeof globalThis.PromiseRejectionEvent === 'function') {
    \\          ev = new globalThis.PromiseRejectionEvent('unhandledrejection', { promise: p, reason: reason, cancelable: true });
    \\        } else if (typeof globalThis.Event === 'function') {
    \\          ev = new globalThis.Event('unhandledrejection', { cancelable: true });
    \\          try { ev.promise = p; ev.reason = reason; } catch (_) {}
    \\        }
    \\        if (ev) {
    \\          try { targetWin.dispatchEvent(ev); } catch (_) {}
    \\        }
    \\      }
    \\    });
    \\  }
    \\
    \\  const INTERNAL = {};
    \\  const subState = new _WeakMap();
    \\  const obsState = new _WeakMap();
    \\  const abortAlgos = new _WeakMap();
    \\
    \\  function isDetachedDoc(realmWin) {
    \\    try {
    \\      const w = realmWin || getCurrentRealmWindow();
    \\      if (!w) return false;
    \\      const rw = w.__capsurf_raw_win || w;
    \\      if (w._detached || w._closed || rw._detached || rw._closed) return true;
    \\      const fe = w._frameElement || rw._frameElement || (w.document && w.document._iframeElement) || w.frameElement;
    \\      if (fe && (fe._capsurf_disconnected || fe.isConnected === false)) return true;
    \\      if (w.document && w.document.defaultView === null) return true;
    \\      if (w !== globalThis && w.parent === null) return true;
    \\    } catch (_) {}
    \\    return false;
    \\  }
    \\
    \\  function defaultAbortReason() {
    \\    if (typeof globalThis.DOMException === 'function') {
    \\      return new globalThis.DOMException('signal is aborted without reason', 'AbortError');
    \\    }
    \\    const e = new Error('signal is aborted without reason');
    \\    e.name = 'AbortError';
    \\    return e;
    \\  }
    \\
    \\  function addAbortAlgorithm(sig, fn) {
    \\    if (!sig) return null;
    \\    ensureAbortControllerPatched();
    \\    let list = abortAlgos.get(sig);
    \\    if (!list) {
    \\      list = [];
    \\      abortAlgos.set(sig, list);
    \\    }
    \\    const entry = { fn, removed: false };
    \\    list.push(entry);
    \\    return entry;
    \\  }
    \\
    \\  function removeAbortAlgorithm(sig, entry) {
    \\    if (!entry) return;
    \\    entry.removed = true;
    \\    if (sig) {
    \\      const list = abortAlgos.get(sig);
    \\      if (list) {
    \\        const idx = list.indexOf(entry);
    \\        if (idx >= 0) list.splice(idx, 1);
    \\      }
    \\    }
    \\  }
    \\
    \\  function runAbortAlgorithms(sig, reason) {
    \\    const list = abortAlgos.get(sig);
    \\    if (!list || list.length === 0) return;
    \\    abortAlgos.delete(sig);
    \\    const snapshot = list.slice();
    \\    for (let i = 0; i < snapshot.length; i++) {
    \\      const entry = snapshot[i];
    \\      if (!entry.removed) {
    \\        entry.fn(reason);
    \\      }
    \\    }
    \\  }
    \\
    \\  function ensureAbortControllerPatched() {
    \\    const AC = globalThis.AbortController;
    \\    if (!AC || !AC.prototype || typeof AC.prototype.abort !== 'function') return;
    \\    if (AC.prototype.abort.__capsurf_obs_patched) return;
    \\    const origAbort = AC.prototype.abort;
    \\    function abort(reason) {
    \\      const sig = this && this.signal;
    \\      const shouldRun = sig && !sig.aborted;
    \\      const effectiveReason = (arguments.length >= 1 && reason !== undefined)
    \\        ? reason
    \\        : defaultAbortReason();
    \\      if (shouldRun) {
    \\        let thrown = false;
    \\        let thrownErr = undefined;
    \\        try {
    \\          runAbortAlgorithms(sig, effectiveReason);
    \\        } catch (e) {
    \\          thrown = true;
    \\          thrownErr = e;
    \\        }
    \\        origAbort.apply(this, arguments);
    \\        if (thrown) throw thrownErr;
    \\        return;
    \\      }
    \\      return origAbort.apply(this, arguments);
    \\    }
    \\    abort.__capsurf_obs_patched = true;
    \\    try {
    \\      _Object.defineProperty(AC.prototype, 'abort', {
    \\        value: abort, writable: true, enumerable: true, configurable: true
    \\      });
    \\    } catch (_) {}
    \\  }
    \\  ensureAbortControllerPatched();
    \\
    \\  function requireSub(self) {
    \\    const st = subState.get(self);
    \\    if (!st) throw new _TypeError('Illegal invocation');
    \\    return st;
    \\  }
    \\
    \\  function requireObs(self) {
    \\    const ost = obsState.get(self);
    \\    if (!ost) throw new _TypeError('Illegal invocation');
    \\    return ost;
    \\  }
    \\
    \\  function closeSubscription(sub, reason, hasReason) {
    \\    const st = subState.get(sub);
    \\    if (!st || !st.active) return;
    \\    st.active = false;
    \\    if (st.ownerObsState && st.ownerObsState.activeSub === sub) {
    \\      st.ownerObsState.activeSub = null;
    \\    }
    \\    for (let i = 0; i < st.internalObservers.length; i++) {
    \\      const obs = st.internalObservers[i];
    \\      obs.active = false;
    \\      if (obs.extSignal && obs.extAlgoEntry) {
    \\        removeAbortAlgorithm(obs.extSignal, obs.extAlgoEntry);
    \\        obs.extAlgoEntry = null;
    \\      }
    \\      if (obs.extSignal && obs.extAbortListener) {
    \\        try { obs.extSignal.removeEventListener('abort', obs.extAbortListener); } catch (_) {}
    \\        obs.extAbortListener = null;
    \\      }
    \\    }
    \\    st.internalObservers.length = 0;
    \\    let abortThrown = false;
    \\    let abortErr = undefined;
    \\    try {
    \\      if (hasReason) st.controller.abort(reason);
    \\      else st.controller.abort();
    \\    } catch (e) {
    \\      abortThrown = true;
    \\      abortErr = e;
    \\    }
    \\    while (st.teardowns.length > 0) {
    \\      const td = st.teardowns.pop();
    \\      try {
    \\        td();
    \\      } catch (e) {
    \\        if (!isDetachedDoc(st.realmWin)) _reportError(e, st.realmWin);
    \\      }
    \\    }
    \\    if (abortThrown) throw abortErr;
    \\  }
    \\
    \\  class Subscriber {
    \\    constructor() {
    \\      if (arguments[0] !== INTERNAL) {
    \\        throw new _TypeError('Illegal constructor');
    \\      }
    \\      subState.set(this, {
    \\        active: true,
    \\        controller: newAC(),
    \\        teardowns: [],
    \\        internalObservers: [],
    \\        ownerObsState: null,
    \\        realmWin: getCurrentRealmWindow(),
    \\      });
    \\    }
    \\
    \\    get active() {
    \\      return requireSub(this).active;
    \\    }
    \\
    \\    get signal() {
    \\      return requireSub(this).controller.signal;
    \\    }
    \\
    \\    next(value) {
    \\      const st = requireSub(this);
    \\      if (arguments.length < 1) {
    \\        throw new _TypeError("Failed to execute 'next' on 'Subscriber': 1 argument required, but only 0 present.");
    \\      }
    \\      if (!st.active || isDetachedDoc(st.realmWin)) return;
    \\      const observers = st.internalObservers.slice();
    \\      for (let i = 0; i < observers.length; i++) {
    \\        const obs = observers[i];
    \\        if (!obs.active || isDetachedDoc(st.realmWin)) continue;
    \\        if (obs.nextFn) {
    \\          try {
    \\            obs.nextFn.call(obs.observerObj, value);
    \\          } catch (e) {
    \\            if (!isDetachedDoc(st.realmWin)) _reportError(e, st.realmWin);
    \\          }
    \\        }
    \\      }
    \\    }
    \\
    \\    error(err) {
    \\      const st = requireSub(this);
    \\      if (arguments.length < 1) {
    \\        throw new _TypeError("Failed to execute 'error' on 'Subscriber': 1 argument required, but only 0 present.");
    \\      }
    \\      if (isDetachedDoc(st.realmWin)) return;
    \\      if (!st.active) {
    \\        _reportError(err, st.realmWin);
    \\        return;
    \\      }
    \\      const observers = st.internalObservers.slice();
    \\      try {
    \\        closeSubscription(this, err, true);
    \\      } catch (e) {
    \\        _reportError(e, st.realmWin);
    \\      }
    \\      for (let i = 0; i < observers.length; i++) {
    \\        const obs = observers[i];
    \\        if (obs.errorFn) {
    \\          try {
    \\            obs.errorFn.call(obs.observerObj, err);
    \\          } catch (e) {
    \\            if (!isDetachedDoc(st.realmWin)) _reportError(e, st.realmWin);
    \\          }
    \\        } else {
    \\          if (!isDetachedDoc(st.realmWin)) _reportError(err, st.realmWin);
    \\        }
    \\      }
    \\    }
    \\
    \\    complete() {
    \\      const st = requireSub(this);
    \\      if (!st.active || isDetachedDoc(st.realmWin)) return;
    \\      const observers = st.internalObservers.slice();
    \\      try {
    \\        closeSubscription(this, undefined, false);
    \\      } catch (e) {
    \\        _reportError(e, st.realmWin);
    \\      }
    \\      for (let i = 0; i < observers.length; i++) {
    \\        const obs = observers[i];
    \\        if (obs.completeFn) {
    \\          try {
    \\            obs.completeFn.call(obs.observerObj);
    \\          } catch (e) {
    \\            if (!isDetachedDoc(st.realmWin)) _reportError(e, st.realmWin);
    \\          }
    \\        }
    \\      }
    \\    }
    \\
    \\    addTeardown(teardown) {
    \\      const st = requireSub(this);
    \\      if (arguments.length < 1) {
    \\        throw new _TypeError("Failed to execute 'addTeardown' on 'Subscriber': 1 argument required, but only 0 present.");
    \\      }
    \\      if (typeof teardown !== 'function') {
    \\        throw new _TypeError("Failed to execute 'addTeardown' on 'Subscriber': parameter 1 is not of type 'Function'.");
    \\      }
    \\      if (st.active) {
    \\        st.teardowns.push(teardown);
    \\      } else {
    \\        try {
    \\          teardown();
    \\        } catch (e) {
    \\          if (!isDetachedDoc(st.realmWin)) _reportError(e, st.realmWin);
    \\        }
    \\      }
    \\    }
    \\  }
    \\  _Object.defineProperty(Subscriber.prototype, _Symbol.toStringTag, {
    \\    value: 'Subscriber', writable: false, enumerable: false, configurable: true
    \\  });
    \\
    \\  function parseObserver(observer) {
    \\    if (observer === undefined || observer === null) {
    \\      return { nextFn: null, errorFn: null, completeFn: null, observerObj: undefined };
    \\    }
    \\    if (typeof observer === 'function') {
    \\      return { nextFn: observer, errorFn: null, completeFn: null, observerObj: undefined };
    \\    }
    \\    if (typeof observer !== 'object') {
    \\      throw new _TypeError("Failed to execute 'subscribe' on 'Observable': The provided value is not of type 'ObserverUnion'.");
    \\    }
    \\    let nextFn = null;
    \\    let errorFn = null;
    \\    let completeFn = null;
    \\    if (observer.next !== undefined) {
    \\      if (typeof observer.next !== 'function') throw new _TypeError('Observer.next is not a function');
    \\      nextFn = observer.next;
    \\    }
    \\    if (observer.error !== undefined) {
    \\      if (typeof observer.error !== 'function') throw new _TypeError('Observer.error is not a function');
    \\      errorFn = observer.error;
    \\    }
    \\    if (observer.complete !== undefined) {
    \\      if (typeof observer.complete !== 'function') throw new _TypeError('Observer.complete is not a function');
    \\      completeFn = observer.complete;
    \\    }
    \\    return { nextFn, errorFn, completeFn, observerObj: observer };
    \\  }
    \\
    \\  function parseSignalOption(options) {
    \\    if (options === undefined || options === null) return undefined;
    \\    if (typeof options !== 'object') {
    \\      throw new _TypeError('SubscribeOptions must be an object');
    \\    }
    \\    const sig = options.signal;
    \\    if (sig !== undefined) {
    \\      if (!globalThis.AbortSignal || !(sig instanceof globalThis.AbortSignal)) {
    \\        throw new _TypeError("SubscribeOptions.signal must be an AbortSignal");
    \\      }
    \\    }
    \\    return sig;
    \\  }
    \\
    \\  function toUint64Range(amount) {
    \\    const n = Number(amount);
    \\    if (!Number.isFinite(n) || n === 0) return 0;
    \\    const t = Math.trunc(n);
    \\    if (t === 0) return 0;
    \\    if (t > 0 && t <= Number.MAX_SAFE_INTEGER) return t;
    \\    return Number(BigInt.asUintN(64, BigInt(t)));
    \\  }
    \\
    \\  function combineSignals(sigA, sigB) {
    \\    if (!sigA) return sigB;
    \\    if (!sigB) return sigA;
    \\    const AS = globalThis.AbortSignal;
    \\    if (AS && typeof AS.any === 'function') {
    \\      return AS.any([sigA, sigB]);
    \\    }
    \\    const ac = newAC();
    \\    if (sigA.aborted) { ac.abort(sigA.reason); return ac.signal; }
    \\    if (sigB.aborted) { ac.abort(sigB.reason); return ac.signal; }
    \\    sigA.addEventListener('abort', () => { if (!ac.signal.aborted) ac.abort(sigA.reason); }, { once: true });
    \\    sigB.addEventListener('abort', () => { if (!ac.signal.aborted) ac.abort(sigB.reason); }, { once: true });
    \\    return ac.signal;
    \\  }
    \\
    \\  class Observable {
    \\    constructor(callback) {
    \\      if (arguments.length < 1) {
    \\        throw new _TypeError("Failed to construct 'Observable': 1 argument required, but only 0 present.");
    \\      }
    \\      if (typeof callback !== 'function') {
    \\        throw new _TypeError("Failed to construct 'Observable': parameter 1 is not of type 'Function'.");
    \\      }
    \\      obsState.set(this, { callback, activeSub: null, realmWin: getCurrentRealmWindow() });
    \\    }
    \\
    \\    subscribe(observer = {}, options = {}) {
    \\      const ost = requireObs(this);
    \\      const parsedObs = parseObserver(observer);
    \\      const sig = parseSignalOption(options);
    \\      if (isDetachedDoc(ost.realmWin) || isDetachedDoc()) return;
    \\
    \\      const existingSub = ost.activeSub;
    \\      const existingSt = existingSub ? subState.get(existingSub) : null;
    \\      if (existingSub && existingSt && existingSt.active) {
    \\        if (sig && sig.aborted) return;
    \\        const entry = {
    \\          nextFn: parsedObs.nextFn,
    \\          errorFn: parsedObs.errorFn,
    \\          completeFn: parsedObs.completeFn,
    \\          observerObj: parsedObs.observerObj,
    \\          extSignal: sig || null,
    \\          extAlgoEntry: null,
    \\          extAbortListener: null,
    \\          active: true,
    \\        };
    \\        existingSt.internalObservers.push(entry);
    \\        if (sig) {
    \\          const onAbort = (reason) => {
    \\            if (!entry.active) return;
    \\            entry.active = false;
    \\            removeAbortAlgorithm(sig, entry.extAlgoEntry);
    \\            entry.extAlgoEntry = null;
    \\            if (entry.extAbortListener) {
    \\              try { sig.removeEventListener('abort', entry.extAbortListener); } catch (_) {}
    \\              entry.extAbortListener = null;
    \\            }
    \\            const idx = existingSt.internalObservers.indexOf(entry);
    \\            if (idx >= 0) existingSt.internalObservers.splice(idx, 1);
    \\            if (existingSt.internalObservers.length === 0 && existingSt.active) {
    \\              closeSubscription(existingSub, reason !== undefined ? reason : sig.reason, true);
    \\            }
    \\          };
    \\          entry.extAlgoEntry = addAbortAlgorithm(sig, onAbort);
    \\          entry.extAbortListener = () => onAbort(sig.reason);
    \\          sig.addEventListener('abort', entry.extAbortListener, { once: true });
    \\        }
    \\        return;
    \\      }
    \\
    \\      const sub = new Subscriber(INTERNAL);
    \\      const st = subState.get(sub);
    \\      st.ownerObsState = ost;
    \\
    \\      if (sig && sig.aborted) {
    \\        st.active = false;
    \\        try { st.controller.abort(sig.reason); } catch (_) {}
    \\        try {
    \\          ost.callback.call(undefined, sub);
    \\        } catch (e) {
    \\          sub.error(e);
    \\        }
    \\        return;
    \\      }
    \\
    \\      ost.activeSub = sub;
    \\      const entry = {
    \\        nextFn: parsedObs.nextFn,
    \\        errorFn: parsedObs.errorFn,
    \\        completeFn: parsedObs.completeFn,
    \\        observerObj: parsedObs.observerObj,
    \\        extSignal: sig || null,
    \\        extAlgoEntry: null,
    \\        extAbortListener: null,
    \\        active: true,
    \\      };
    \\      st.internalObservers.push(entry);
    \\
    \\      if (sig) {
    \\        const onAbort = (reason) => {
    \\          if (!entry.active) return;
    \\          entry.active = false;
    \\          removeAbortAlgorithm(sig, entry.extAlgoEntry);
    \\          entry.extAlgoEntry = null;
    \\          if (entry.extAbortListener) {
    \\            try { sig.removeEventListener('abort', entry.extAbortListener); } catch (_) {}
    \\            entry.extAbortListener = null;
    \\          }
    \\          const idx = st.internalObservers.indexOf(entry);
    \\          if (idx >= 0) st.internalObservers.splice(idx, 1);
    \\          if (st.internalObservers.length === 0 && st.active) {
    \\            closeSubscription(sub, reason !== undefined ? reason : sig.reason, true);
    \\          }
    \\        };
    \\        entry.extAlgoEntry = addAbortAlgorithm(sig, onAbort);
    \\        entry.extAbortListener = () => onAbort(sig.reason);
    \\        sig.addEventListener('abort', entry.extAbortListener, { once: true });
    \\      }
    \\
    \\      try {
    \\        ost.callback.call(undefined, sub);
    \\      } catch (e) {
    \\        sub.error(e);
    \\      }
    \\    }
    \\
    \\    static from(value) {
    \\      if (arguments.length < 1) {
    \\        throw new _TypeError("Failed to execute 'from' on 'Observable': 1 argument required, but only 0 present.");
    \\      }
    \\      if (value instanceof Observable || obsState.has(value)) {
    \\        return value;
    \\      }
    \\      if (value !== null && (typeof value === 'object' || typeof value === 'function')) {
    \\        const asyncIterCheck = value[_Symbol.asyncIterator];
    \\        if (asyncIterCheck !== undefined && asyncIterCheck !== null) {
    \\          if (typeof asyncIterCheck !== 'function') {
    \\            throw new _TypeError('Symbol.asyncIterator is not a function');
    \\          }
    \\          return new Observable(sub => {
    \\            if (!sub.active || sub.signal.aborted) return;
    \\            let asyncIterMethod;
    \\            try {
    \\              asyncIterMethod = value[_Symbol.asyncIterator];
    \\            } catch (e) {
    \\              sub.error(e);
    \\              return;
    \\            }
    \\            let iter;
    \\            if (asyncIterMethod === undefined || asyncIterMethod === null) {
    \\              let syncIterMethod;
    \\              try {
    \\                syncIterMethod = value[_Symbol.iterator];
    \\              } catch (e) {
    \\                sub.error(e);
    \\                return;
    \\              }
    \\              if (syncIterMethod === undefined || syncIterMethod === null || typeof syncIterMethod !== 'function') {
    \\                sub.error(new _TypeError('Object is not async iterable'));
    \\                return;
    \\              }
    \\              try {
    \\                iter = syncIterMethod.call(value);
    \\              } catch (e) {
    \\                sub.error(e);
    \\                return;
    \\              }
    \\            } else {
    \\              if (typeof asyncIterMethod !== 'function') {
    \\                sub.error(new _TypeError('Symbol.asyncIterator is not a function'));
    \\                return;
    \\              }
    \\              try {
    \\                iter = asyncIterMethod.call(value);
    \\              } catch (e) {
    \\                sub.error(e);
    \\                return;
    \\              }
    \\            }
    \\            if (!iter || (typeof iter !== 'object' && typeof iter !== 'function')) {
    \\              sub.error(new _TypeError('AsyncIterator must be an object'));
    \\              return;
    \\            }
    \\            if (!sub.active || sub.signal.aborted) return;
    \\            let nextMethod;
    \\            let hasNextMethodErr = false;
    \\            let nextMethodErr = undefined;
    \\            try {
    \\              nextMethod = iter.next;
    \\              if (typeof nextMethod !== 'function') {
    \\                hasNextMethodErr = true;
    \\                nextMethodErr = new _TypeError('AsyncIterator must have a next method');
    \\              }
    \\            } catch (e) {
    \\              hasNextMethodErr = true;
    \\              nextMethodErr = e;
    \\            }
    \\            if (!sub.active || sub.signal.aborted) return;
    \\            let stopped = false;
    \\            let completedOrErrored = false;
    \\            const abortEntry = addAbortAlgorithm(sub.signal, (reason) => {
    \\              if (stopped || completedOrErrored) return;
    \\              stopped = true;
    \\              const subRealm = (subState.get(sub) && subState.get(sub).realmWin) || globalThis;
    \\              let retFn;
    \\              try {
    \\                retFn = iter.return;
    \\              } catch (e) {
    \\                _reportUnhandledRejection(e, subRealm);
    \\                return;
    \\              }
    \\              if (retFn !== undefined && retFn !== null) {
    \\                if (typeof retFn !== 'function') {
    \\                  _reportUnhandledRejection(new _TypeError('AsyncIterator return() is not a function'), subRealm);
    \\                  return;
    \\                }
    \\                let retP;
    \\                try {
    \\                  retP = _Promise.resolve(retFn.call(iter, reason));
    \\                } catch (e) {
    \\                  _reportUnhandledRejection(e, subRealm);
    \\                  return;
    \\                }
    \\                retP.then(r => {
    \\                  if (r === null || (typeof r !== 'object' && typeof r !== 'function')) {
    \\                    _reportUnhandledRejection(new _TypeError('AsyncIterator return() result is not an Object'), subRealm);
    \\                  }
    \\                }, e => {
    \\                  _reportUnhandledRejection(e, subRealm);
    \\                });
    \\              }
    \\            });
    \\            function step() {
    \\              if (stopped || !sub.active) return;
    \\              let p;
    \\              if (hasNextMethodErr) {
    \\                p = _Promise.reject(nextMethodErr);
    \\              } else {
    \\                try { p = _Promise.resolve(nextMethod.call(iter)); } catch (e) { p = _Promise.reject(e); }
    \\              }
    \\              p.then(res => {
    \\                if (!res || (typeof res !== 'object' && typeof res !== 'function')) {
    \\                  if (!stopped && sub.active) {
    \\                    completedOrErrored = true;
    \\                    removeAbortAlgorithm(sub.signal, abortEntry);
    \\                    sub.error(new _TypeError('Iterator result is not an object'));
    \\                  }
    \\                  return;
    \\                }
    \\                const done = Boolean(res.done);
    \\                if (stopped || !sub.active) return;
    \\                if (done) {
    \\                  stopped = true;
    \\                  completedOrErrored = true;
    \\                  removeAbortAlgorithm(sub.signal, abortEntry);
    \\                  sub.complete();
    \\                } else {
    \\                  sub.next(res.value);
    \\                  step();
    \\                }
    \\              }, err => {
    \\                if (!stopped && sub.active) {
    \\                  completedOrErrored = true;
    \\                  removeAbortAlgorithm(sub.signal, abortEntry);
    \\                  sub.error(err);
    \\                }
    \\              });
    \\            }
    \\            step();
    \\          });
    \\        }
    \\        const iterCheck = value[_Symbol.iterator];
    \\        if (iterCheck !== undefined && iterCheck !== null) {
    \\          if (typeof iterCheck !== 'function') {
    \\            throw new _TypeError('Symbol.iterator is not a function');
    \\          }
    \\          return new Observable(sub => {
    \\            if (!sub.active || sub.signal.aborted) return;
    \\            let iterMethod;
    \\            try {
    \\              iterMethod = value[_Symbol.iterator];
    \\            } catch (e) {
    \\              sub.error(e);
    \\              return;
    \\            }
    \\            if (typeof iterMethod !== 'function') {
    \\              sub.error(new _TypeError('Symbol.iterator is not a function'));
    \\              return;
    \\            }
    \\            let iter;
    \\            try {
    \\              iter = iterMethod.call(value);
    \\            } catch (e) {
    \\              sub.error(e);
    \\              return;
    \\            }
    \\            if (!iter || (typeof iter !== 'object' && typeof iter !== 'function')) {
    \\              sub.error(new _TypeError('Iterator must be an object'));
    \\              return;
    \\            }
    \\            let nextMethod;
    \\            try {
    \\              nextMethod = iter.next;
    \\            } catch (e) {
    \\              sub.error(e);
    \\              return;
    \\            }
    \\            if (typeof nextMethod !== 'function') {
    \\              sub.error(new _TypeError('Iterator must have a next method'));
    \\              return;
    \\            }
    \\            if (!sub.active || sub.signal.aborted) return;
    \\            let returnCalled = false;
    \\            const abortEntry = addAbortAlgorithm(sub.signal, (reason) => {
    \\              if (returnCalled) return;
    \\              returnCalled = true;
    \\              const retFn = iter.return;
    \\              if (retFn !== undefined && retFn !== null) {
    \\                if (typeof retFn !== 'function') {
    \\                  throw new _TypeError('Iterator return() is not a function');
    \\                }
    \\                const retRes = retFn.call(iter, reason);
    \\                if (retRes === null || (typeof retRes !== 'object' && typeof retRes !== 'function')) {
    \\                  throw new _TypeError('Iterator return() result is not an Object');
    \\                }
    \\              }
    \\            });
    \\            try {
    \\              while (sub.active) {
    \\                const res = nextMethod.call(iter);
    \\                if (!res || (typeof res !== 'object' && typeof res !== 'function')) {
    \\                  removeAbortAlgorithm(sub.signal, abortEntry);
    \\                  sub.error(new _TypeError('Iterator result is not an object'));
    \\                  return;
    \\                }
    \\                if (res.done) {
    \\                  returnCalled = true;
    \\                  removeAbortAlgorithm(sub.signal, abortEntry);
    \\                  sub.complete();
    \\                  return;
    \\                }
    \\                sub.next(res.value);
    \\              }
    \\            } catch (e) {
    \\              removeAbortAlgorithm(sub.signal, abortEntry);
    \\              sub.error(e);
    \\            }
    \\          });
    \\        }
    \\        if (value instanceof _Promise || typeof value.then === 'function') {
    \\          return new Observable(sub => {
    \\            _Promise.resolve(value).then(
    \\              v => { if (sub.active) { sub.next(v); sub.complete(); } },
    \\              e => { if (sub.active) sub.error(e); }
    \\            );
    \\          });
    \\        }
    \\      }
    \\      throw new _TypeError('Cannot convert value to Observable');
    \\    }
    \\
    \\    map(mapper) {
    \\      requireObs(this);
    \\      if (typeof mapper !== 'function') {
    \\        throw new _TypeError("Failed to execute 'map' on 'Observable': parameter 1 is not of type 'Function'.");
    \\      }
    \\      const src = this;
    \\      return new Observable(sub => {
    \\        let idx = 0;
    \\        src.subscribe({
    \\          next(v) {
    \\            let mapped;
    \\            try { mapped = mapper(v, idx++); } catch (e) { sub.error(e); return; }
    \\            sub.next(mapped);
    \\          },
    \\          error(e) { sub.error(e); },
    \\          complete() { sub.complete(); }
    \\        }, { signal: sub.signal });
    \\      });
    \\    }
    \\
    \\    filter(predicate) {
    \\      requireObs(this);
    \\      if (typeof predicate !== 'function') {
    \\        throw new _TypeError("Failed to execute 'filter' on 'Observable': parameter 1 is not of type 'Function'.");
    \\      }
    \\      const src = this;
    \\      return new Observable(sub => {
    \\        let idx = 0;
    \\        src.subscribe({
    \\          next(v) {
    \\            let ok;
    \\            try { ok = predicate(v, idx++); } catch (e) { sub.error(e); return; }
    \\            if (ok) sub.next(v);
    \\          },
    \\          error(e) { sub.error(e); },
    \\          complete() { sub.complete(); }
    \\        }, { signal: sub.signal });
    \\      });
    \\    }
    \\
    \\    take(amount) {
    \\      requireObs(this);
    \\      if (arguments.length < 1) throw new _TypeError("1 argument required");
    \\      const count = toUint64Range(amount);
    \\      const src = this;
    \\      return new Observable(sub => {
    \\        if (count === 0) {
    \\          sub.complete();
    \\          return;
    \\        }
    \\        let remaining = count;
    \\        src.subscribe({
    \\          next(v) {
    \\            sub.next(v);
    \\            if (--remaining <= 0) sub.complete();
    \\          },
    \\          error(e) { sub.error(e); },
    \\          complete() { sub.complete(); }
    \\        }, { signal: sub.signal });
    \\      });
    \\    }
    \\
    \\    drop(amount) {
    \\      requireObs(this);
    \\      if (arguments.length < 1) throw new _TypeError("1 argument required");
    \\      const count = toUint64Range(amount);
    \\      const src = this;
    \\      return new Observable(sub => {
    \\        let remaining = count;
    \\        src.subscribe({
    \\          next(v) {
    \\            if (remaining > 0) { remaining--; return; }
    \\            sub.next(v);
    \\          },
    \\          error(e) { sub.error(e); },
    \\          complete() { sub.complete(); }
    \\        }, { signal: sub.signal });
    \\      });
    \\    }
    \\
    \\    takeUntil(value) {
    \\      requireObs(this);
    \\      if (arguments.length < 1) throw new _TypeError("1 argument required");
    \\      const notifier = Observable.from(value);
    \\      const src = this;
    \\      return new Observable(sub => {
    \\        notifier.subscribe({
    \\          next() { sub.complete(); },
    \\          error(e) { sub.complete(); }
    \\        }, { signal: sub.signal });
    \\        if (!sub.active) return;
    \\        src.subscribe({
    \\          next(v) { sub.next(v); },
    \\          error(e) { sub.error(e); },
    \\          complete() { sub.complete(); }
    \\        }, { signal: sub.signal });
    \\      });
    \\    }
    \\
    \\    flatMap(mapper) {
    \\      requireObs(this);
    \\      if (typeof mapper !== 'function') {
    \\        throw new _TypeError("Failed to execute 'flatMap' on 'Observable': parameter 1 is not of type 'Function'.");
    \\      }
    \\      const src = this;
    \\      return new Observable(sub => {
    \\        let idx = 0;
    \\        let innerActive = false;
    \\        let outerCompleted = false;
    \\        const queue = [];
    \\        function processNext(v) {
    \\          if (!sub.active) return;
    \\          innerActive = true;
    \\          let inner;
    \\          try { inner = Observable.from(mapper(v, idx++)); } catch (e) { innerActive = false; sub.error(e); return; }
    \\          let syncCompleted = false;
    \\          inner.subscribe({
    \\            next(iv) { sub.next(iv); },
    \\            error(ie) { innerActive = false; sub.error(ie); },
    \\            complete() {
    \\              innerActive = false;
    \\              syncCompleted = true;
    \\              if (queue.length > 0 && sub.active) {
    \\                processNext(queue.shift());
    \\              } else if (outerCompleted && !innerActive && sub.active) {
    \\                sub.complete();
    \\              }
    \\            }
    \\          }, { signal: sub.signal });
    \\          if (syncCompleted) return;
    \\        }
    \\        src.subscribe({
    \\          next(v) {
    \\            if (innerActive) {
    \\              queue.push(v);
    \\            } else {
    \\              processNext(v);
    \\            }
    \\          },
    \\          error(e) { sub.error(e); },
    \\          complete() {
    \\            outerCompleted = true;
    \\            if (!innerActive && queue.length === 0) sub.complete();
    \\          }
    \\        }, { signal: sub.signal });
    \\      });
    \\    }
    \\
    \\    switchMap(mapper) {
    \\      requireObs(this);
    \\      if (typeof mapper !== 'function') {
    \\        throw new _TypeError("Failed to execute 'switchMap' on 'Observable': parameter 1 is not of type 'Function'.");
    \\      }
    \\      const src = this;
    \\      return new Observable(sub => {
    \\        let idx = 0;
    \\        let innerAC = null;
    \\        let outerCompleted = false;
    \\        src.subscribe({
    \\          next(v) {
    \\            if (innerAC) innerAC.abort();
    \\            innerAC = newAC();
    \\            const myAC = innerAC;
    \\            let inner;
    \\            try { inner = Observable.from(mapper(v, idx++)); } catch (e) { sub.error(e); return; }
    \\            inner.subscribe({
    \\              next(iv) { sub.next(iv); },
    \\              error(ie) { sub.error(ie); },
    \\              complete() {
    \\                if (innerAC === myAC) innerAC = null;
    \\                if (outerCompleted && !innerAC) sub.complete();
    \\              }
    \\            }, { signal: combineSignals(sub.signal, myAC.signal) });
    \\          },
    \\          error(e) { sub.error(e); },
    \\          complete() {
    \\            outerCompleted = true;
    \\            if (!innerAC) sub.complete();
    \\          }
    \\        }, { signal: sub.signal });
    \\      });
    \\    }
    \\
    \\    inspect(inspectorUnion = {}) {
    \\      requireObs(this);
    \\      let subCb = null, nextCb = null, errCb = null, compCb = null, abortCb = null;
    \\      if (typeof inspectorUnion === 'function') {
    \\        nextCb = inspectorUnion;
    \\      } else if (inspectorUnion !== undefined && inspectorUnion !== null) {
    \\        if (typeof inspectorUnion !== 'object') throw new _TypeError('Invalid inspector');
    \\        if (inspectorUnion.subscribe !== undefined) {
    \\          if (typeof inspectorUnion.subscribe !== 'function') throw new _TypeError('subscribe is not a function');
    \\          subCb = inspectorUnion.subscribe;
    \\        }
    \\        if (inspectorUnion.next !== undefined) {
    \\          if (typeof inspectorUnion.next !== 'function') throw new _TypeError('next is not a function');
    \\          nextCb = inspectorUnion.next;
    \\        }
    \\        if (inspectorUnion.error !== undefined) {
    \\          if (typeof inspectorUnion.error !== 'function') throw new _TypeError('error is not a function');
    \\          errCb = inspectorUnion.error;
    \\        }
    \\        if (inspectorUnion.complete !== undefined) {
    \\          if (typeof inspectorUnion.complete !== 'function') throw new _TypeError('complete is not a function');
    \\          compCb = inspectorUnion.complete;
    \\        }
    \\        if (inspectorUnion.abort !== undefined) {
    \\          if (typeof inspectorUnion.abort !== 'function') throw new _TypeError('abort is not a function');
    \\          abortCb = inspectorUnion.abort;
    \\        }
    \\      }
    \\      const src = this;
    \\      return new Observable(sub => {
    \\        if (subCb) {
    \\          try { subCb.call(inspectorUnion); } catch (e) { sub.error(e); return; }
    \\        }
    \\        let abortedByUser = true;
    \\        let inspectAbortEntry = null;
    \\        if (abortCb) {
    \\          inspectAbortEntry = addAbortAlgorithm(sub.signal, (reason) => {
    \\            if (abortedByUser) {
    \\              try { abortCb.call(inspectorUnion, reason); } catch (e) { _reportError(e); }
    \\            }
    \\          });
    \\        }
    \\        src.subscribe({
    \\          next(v) {
    \\            if (nextCb) {
    \\              try { nextCb.call(inspectorUnion, v); } catch (e) { abortedByUser = false; if (inspectAbortEntry) removeAbortAlgorithm(sub.signal, inspectAbortEntry); sub.error(e); return; }
    \\            }
    \\            sub.next(v);
    \\          },
    \\          error(e) {
    \\            abortedByUser = false;
    \\            if (inspectAbortEntry) removeAbortAlgorithm(sub.signal, inspectAbortEntry);
    \\            if (errCb) {
    \\              try { errCb.call(inspectorUnion, e); } catch (e2) { sub.error(e2); return; }
    \\            }
    \\            sub.error(e);
    \\          },
    \\          complete() {
    \\            abortedByUser = false;
    \\            if (inspectAbortEntry) removeAbortAlgorithm(sub.signal, inspectAbortEntry);
    \\            if (compCb) {
    \\              try { compCb.call(inspectorUnion); } catch (e) { sub.error(e); return; }
    \\            }
    \\            sub.complete();
    \\          }
    \\        }, { signal: sub.signal });
    \\      });
    \\    }
    \\
    \\    catch(callback) {
    \\      requireObs(this);
    \\      if (typeof callback !== 'function') {
    \\        throw new _TypeError("Failed to execute 'catch' on 'Observable': parameter 1 is not of type 'Function'.");
    \\      }
    \\      const src = this;
    \\      return new Observable(sub => {
    \\        src.subscribe({
    \\          next(v) { sub.next(v); },
    \\          error(e) {
    \\            let nextObs;
    \\            try { nextObs = Observable.from(callback(e)); } catch (e2) { sub.error(e2); return; }
    \\            nextObs.subscribe({
    \\              next(v) { sub.next(v); },
    \\              error(e2) { sub.error(e2); },
    \\              complete() { sub.complete(); }
    \\            }, { signal: sub.signal });
    \\          },
    \\          complete() { sub.complete(); }
    \\        }, { signal: sub.signal });
    \\      });
    \\    }
    \\
    \\    finally(callback) {
    \\      requireObs(this);
    \\      if (typeof callback !== 'function') {
    \\        throw new _TypeError("Failed to execute 'finally' on 'Observable': parameter 1 is not of type 'Function'.");
    \\      }
    \\      const src = this;
    \\      return new Observable(sub => {
    \\        sub.addTeardown(() => callback());
    \\        src.subscribe({
    \\          next(v) { sub.next(v); },
    \\          error(e) { sub.error(e); },
    \\          complete() { sub.complete(); }
    \\        }, { signal: sub.signal });
    \\      });
    \\    }
    \\
    \\    toArray(options = {}) {
    \\      return new _Promise((resolve, reject) => {
    \\        requireObs(this);
    \\        const sig = parseSignalOption(options);
    \\        if (sig && sig.aborted) { reject(sig.reason); return; }
    \\        const arr = [];
    \\        if (sig) {
    \\          addAbortAlgorithm(sig, (r) => reject(r !== undefined ? r : sig.reason));
    \\          sig.addEventListener('abort', () => reject(sig.reason), { once: true });
    \\        }
    \\        this.subscribe({
    \\          next(v) { arr.push(v); },
    \\          error(e) { reject(e); },
    \\          complete() { resolve(arr); }
    \\        }, sig ? { signal: sig } : {});
    \\      });
    \\    }
    \\
    \\    forEach(callback, options = {}) {
    \\      return new _Promise((resolve, reject) => {
    \\        requireObs(this);
    \\        if (typeof callback !== 'function') throw new _TypeError('callback is not a function');
    \\        const sig = parseSignalOption(options);
    \\        if (sig && sig.aborted) { reject(sig.reason); return; }
    \\        const ac = newAC();
    \\        let idx = 0;
    \\        if (sig) sig.addEventListener('abort', () => reject(sig.reason), { once: true });
    \\        this.subscribe({
    \\          next(v) {
    \\            try { callback(v, idx++); } catch (e) { ac.abort(e); reject(e); }
    \\          },
    \\          error(e) { reject(e); },
    \\          complete() { resolve(undefined); }
    \\        }, { signal: combineSignals(sig, ac.signal) });
    \\      });
    \\    }
    \\
    \\    every(predicate, options = {}) {
    \\      return new _Promise((resolve, reject) => {
    \\        requireObs(this);
    \\        if (typeof predicate !== 'function') throw new _TypeError('predicate is not a function');
    \\        const sig = parseSignalOption(options);
    \\        if (sig && sig.aborted) { reject(sig.reason); return; }
    \\        const ac = newAC();
    \\        let idx = 0;
    \\        if (sig) sig.addEventListener('abort', () => reject(sig.reason), { once: true });
    \\        this.subscribe({
    \\          next(v) {
    \\            let res;
    \\            try { res = predicate(v, idx++); } catch (e) { ac.abort(e); reject(e); return; }
    \\            if (!res) { ac.abort(); resolve(false); }
    \\          },
    \\          error(e) { reject(e); },
    \\          complete() { resolve(true); }
    \\        }, { signal: combineSignals(sig, ac.signal) });
    \\      });
    \\    }
    \\
    \\    some(predicate, options = {}) {
    \\      return new _Promise((resolve, reject) => {
    \\        requireObs(this);
    \\        if (typeof predicate !== 'function') throw new _TypeError('predicate is not a function');
    \\        const sig = parseSignalOption(options);
    \\        if (sig && sig.aborted) { reject(sig.reason); return; }
    \\        const ac = newAC();
    \\        let idx = 0;
    \\        if (sig) sig.addEventListener('abort', () => reject(sig.reason), { once: true });
    \\        this.subscribe({
    \\          next(v) {
    \\            let res;
    \\            try { res = predicate(v, idx++); } catch (e) { ac.abort(e); reject(e); return; }
    \\            if (res) { ac.abort(); resolve(true); }
    \\          },
    \\          error(e) { reject(e); },
    \\          complete() { resolve(false); }
    \\        }, { signal: combineSignals(sig, ac.signal) });
    \\      });
    \\    }
    \\
    \\    find(predicate, options = {}) {
    \\      return new _Promise((resolve, reject) => {
    \\        requireObs(this);
    \\        if (typeof predicate !== 'function') throw new _TypeError('predicate is not a function');
    \\        const sig = parseSignalOption(options);
    \\        if (sig && sig.aborted) { reject(sig.reason); return; }
    \\        const ac = newAC();
    \\        let idx = 0;
    \\        if (sig) sig.addEventListener('abort', () => reject(sig.reason), { once: true });
    \\        this.subscribe({
    \\          next(v) {
    \\            let res;
    \\            try { res = predicate(v, idx++); } catch (e) { ac.abort(e); reject(e); return; }
    \\            if (res) { ac.abort(); resolve(v); }
    \\          },
    \\          error(e) { reject(e); },
    \\          complete() { resolve(undefined); }
    \\        }, { signal: combineSignals(sig, ac.signal) });
    \\      });
    \\    }
    \\
    \\    first(options = {}) {
    \\      return new _Promise((resolve, reject) => {
    \\        requireObs(this);
    \\        const sig = parseSignalOption(options);
    \\        if (sig && sig.aborted) { reject(sig.reason); return; }
    \\        const ac = newAC();
    \\        if (sig) sig.addEventListener('abort', () => reject(sig.reason), { once: true });
    \\        this.subscribe({
    \\          next(v) { ac.abort(); resolve(v); },
    \\          error(e) { reject(e); },
    \\          complete() { reject(new _RangeError('Observable completed without emitting a value')); }
    \\        }, { signal: combineSignals(sig, ac.signal) });
    \\      });
    \\    }
    \\
    \\    last(options = {}) {
    \\      return new _Promise((resolve, reject) => {
    \\        requireObs(this);
    \\        const sig = parseSignalOption(options);
    \\        if (sig && sig.aborted) { reject(sig.reason); return; }
    \\        let hasVal = false;
    \\        let lastVal = undefined;
    \\        if (sig) {
    \\          addAbortAlgorithm(sig, (r) => reject(r !== undefined ? r : sig.reason));
    \\          sig.addEventListener('abort', () => reject(sig.reason), { once: true });
    \\        }
    \\        this.subscribe({
    \\          next(v) { hasVal = true; lastVal = v; },
    \\          error(e) { reject(e); },
    \\          complete() {
    \\            if (hasVal) resolve(lastVal);
    \\            else reject(new _RangeError('Observable completed without emitting a value'));
    \\          }
    \\        }, sig ? { signal: sig } : {});
    \\      });
    \\    }
    \\
    \\    reduce(reducer, initialValue, options = {}) {
    \\      const hasInit = arguments.length >= 2;
    \\      return new _Promise((resolve, reject) => {
    \\        requireObs(this);
    \\        if (typeof reducer !== 'function') throw new _TypeError('reducer is not a function');
    \\        const sig = parseSignalOption(options);
    \\        if (sig && sig.aborted) { reject(sig.reason); return; }
    \\        const ac = newAC();
    \\        let hasAcc = hasInit;
    \\        let acc = initialValue;
    \\        let idx = 0;
    \\        if (sig) sig.addEventListener('abort', () => reject(sig.reason), { once: true });
    \\        this.subscribe({
    \\          next(v) {
    \\            if (!hasAcc) {
    \\              hasAcc = true;
    \\              acc = v;
    \\              idx++;
    \\              return;
    \\            }
    \\            try { acc = reducer(acc, v, idx++); } catch (e) { ac.abort(e); reject(e); }
    \\          },
    \\          error(e) { reject(e); },
    \\          complete() {
    \\            if (!hasAcc) reject(new _TypeError('Reduce of empty Observable with no initial value'));
    \\            else resolve(acc);
    \\          }
    \\        }, { signal: combineSignals(sig, ac.signal) });
    \\      });
    \\    }
    \\  }
    \\  function makePrototypeEnumerable(proto) {
    \\    for (const key of _Object.getOwnPropertyNames(proto)) {
    \\      if (key === 'constructor') continue;
    \\      const desc = _Object.getOwnPropertyDescriptor(proto, key);
    \\      if (desc && !desc.enumerable) {
    \\        desc.enumerable = true;
    \\        _Object.defineProperty(proto, key, desc);
    \\      }
    \\    }
    \\  }
    \\  makePrototypeEnumerable(Subscriber.prototype);
    \\  makePrototypeEnumerable(Observable.prototype);
    \\  {
    \\    const fromDesc = _Object.getOwnPropertyDescriptor(Observable, 'from');
    \\    if (fromDesc && !fromDesc.enumerable) {
    \\      fromDesc.enumerable = true;
    \\      _Object.defineProperty(Observable, 'from', fromDesc);
    \\    }
    \\  }
    \\  _Object.defineProperty(Observable.prototype, _Symbol.toStringTag, {
    \\    value: 'Observable', writable: false, enumerable: false, configurable: true
    \\  });
    \\
    \\  _Object.defineProperty(globalThis, 'Subscriber', {
    \\    value: Subscriber, writable: true, enumerable: false, configurable: true
    \\  });
    \\  _Object.defineProperty(globalThis, 'Observable', {
    \\    value: Observable, writable: true, enumerable: false, configurable: true
    \\  });
    \\  if (globalThis.window && globalThis.window !== globalThis) {
    \\    _Object.defineProperty(globalThis.window, 'Subscriber', {
    \\      value: Subscriber, writable: true, enumerable: false, configurable: true
    \\    });
    \\    _Object.defineProperty(globalThis.window, 'Observable', {
    \\      value: Observable, writable: true, enumerable: false, configurable: true
    \\    });
    \\  }
    \\
    \\  function installEventTargetWhen() {
    \\    const ET = globalThis.EventTarget;
    \\    if (ET && ET.prototype && !ET.prototype.when) {
    \\      _Object.defineProperty(ET.prototype, 'when', {
    \\        value: function when(type, options = {}) {
    \\          const CurET = globalThis.EventTarget;
    \\          if (!this || typeof this !== 'object' || ((!CurET || !(this instanceof CurET)) && !this._isEventTarget)) {
    \\            throw new _TypeError("Failed to execute 'when' on 'EventTarget': Illegal invocation");
    \\          }
    \\          if (arguments.length < 1) {
    \\            throw new _TypeError("Failed to execute 'when' on 'EventTarget': 1 argument required, but only 0 present.");
    \\          }
    \\          const eventType = String(type);
    \\          const opts = (options !== undefined && options !== null) ? options : {};
    \\          if (typeof opts !== 'object') {
    \\            throw new _TypeError("Failed to execute 'when' on 'EventTarget': parameter 2 is not of type 'ObservableEventListenerOptions'.");
    \\          }
    \\          const capture = Boolean(opts.capture);
    \\          const hasPassive = opts.passive !== undefined;
    \\          const passive = Boolean(opts.passive);
    \\          const target = this;
    \\          const whenRealmWin = getCurrentRealmWindow();
    \\          return new Observable(subscriber => {
    \\            const listener = event => {
    \\              if (isDetachedDoc(whenRealmWin) || isDetachedDoc()) return;
    \\              subscriber.next(event);
    \\            };
    \\            const addOpts = hasPassive
    \\              ? { capture, passive, signal: subscriber.signal }
    \\              : { capture, signal: subscriber.signal };
    \\            target.addEventListener(eventType, listener, addOpts);
    \\          });
    \\        },
    \\        writable: true,
    \\        enumerable: true,
    \\        configurable: true
    \\      });
    \\    }
    \\  }
    \\  installEventTargetWhen();
    \\  globalThis.__capsurf_install_observable_when = installEventTargetWhen;
    \\})();
;

pub fn registerObservableClasses(ctx: *JSContext, global_obj: JSValue) {
    * = global_obj;
    const code = OBSERVABLE_BOOTSTRAP_JS;
    let zbuf = std.heap.page_allocator.alloc(u8, code.len + 1) catch return;
    defer std.heap.page_allocator.free(zbuf);
    @memcpy(zbuf[0..code.len], code);
    zbuf[code.len] = 0;
    const res = unsafe { JS_Eval(ctx, @ptrCast(zbuf.ptr), code.len, "<observable>", 0) };
    if (jsIsException(res)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, res);
}
