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
    \\    const AC = globalThis.AbortController;
    \\    if (typeof AC !== 'function') throw new _TypeError('AbortController is not available');
    \\    return new AC();
    \\  }
    \\  function _reportError(e) {
    \\    if (typeof globalThis.reportError === 'function') globalThis.reportError(e);
    \\    else if (typeof console !== 'undefined' && console.error) console.error(e);
    \\  }
    \\
    \\  const INTERNAL = {};
    \\  const subState = new _WeakMap();
    \\  const obsState = new _WeakMap();
    \\
    \\  function requireSub(self) {
    \\    const st = subState.get(self);
    \\    if (!st) throw new _TypeError('Illegal invocation');
    \\    return st;
    \\  }
    \\
    \\  function requireObs(self) {
    \\    const cb = obsState.get(self);
    \\    if (!cb) throw new _TypeError('Illegal invocation');
    \\    return cb;
    \\  }
    \\
    \\  function closeSubscription(sub, reason) {
    \\    const st = subState.get(sub);
    \\    if (!st || !st.active) return;
    \\    st.active = false;
    \\    if (st.extSignal && st.extAbortListener) {
    \\      try { st.extSignal.removeEventListener('abort', st.extAbortListener); } catch (_) {}
    \\      st.extAbortListener = null;
    \\    }
    \\    try {
    \\      if (arguments.length >= 2) st.controller.abort(reason);
    \\      else st.controller.abort();
    \\    } catch (e) {
    \\      _reportError(e);
    \\    }
    \\    while (st.teardowns.length > 0) {
    \\      const td = st.teardowns.pop();
    \\      try {
    \\        td();
    \\      } catch (e) {
    \\        _reportError(e);
    \\      }
    \\    }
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
    \\        nextFn: null,
    \\        errorFn: null,
    \\        completeFn: null,
    \\        observerObj: undefined,
    \\        extSignal: null,
    \\        extAbortListener: null,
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
    \\      if (!st.active) return;
    \\      if (st.nextFn) {
    \\        try {
    \\          st.nextFn.call(st.observerObj, value);
    \\        } catch (e) {
    \\          _reportError(e);
    \\        }
    \\      }
    \\    }
    \\
    \\    error(err) {
    \\      const st = requireSub(this);
    \\      if (arguments.length < 1) {
    \\        throw new _TypeError("Failed to execute 'error' on 'Subscriber': 1 argument required, but only 0 present.");
    \\      }
    \\      if (!st.active) return;
    \\      const errFn = st.errorFn;
    \\      const obsObj = st.observerObj;
    \\      closeSubscription(this, err);
    \\      if (errFn) {
    \\        try {
    \\          errFn.call(obsObj, err);
    \\        } catch (e) {
    \\          _reportError(e);
    \\        }
    \\      } else {
    \\        _reportError(err);
    \\      }
    \\    }
    \\
    \\    complete() {
    \\      const st = requireSub(this);
    \\      if (!st.active) return;
    \\      const compFn = st.completeFn;
    \\      const obsObj = st.observerObj;
    \\      closeSubscription(this);
    \\      if (compFn) {
    \\        try {
    \\          compFn.call(obsObj);
    \\        } catch (e) {
    \\          _reportError(e);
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
    \\          _reportError(e);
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
    \\    sigA.addEventListener('abort', () => ac.abort(sigA.reason), { once: true });
    \\    sigB.addEventListener('abort', () => ac.abort(sigB.reason), { once: true });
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
    \\      obsState.set(this, callback);
    \\    }
    \\
    \\    subscribe(observer = {}, options = {}) {
    \\      const callback = requireObs(this);
    \\      const parsedObs = parseObserver(observer);
    \\      const sig = parseSignalOption(options);
    \\      const sub = new Subscriber(INTERNAL);
    \\      const st = subState.get(sub);
    \\      st.nextFn = parsedObs.nextFn;
    \\      st.errorFn = parsedObs.errorFn;
    \\      st.completeFn = parsedObs.completeFn;
    \\      st.observerObj = parsedObs.observerObj;
    \\
    \\      if (sig) {
    \\        if (sig.aborted) {
    \\          closeSubscription(sub, sig.reason);
    \\          return;
    \\        }
    \\        st.extSignal = sig;
    \\        st.extAbortListener = () => closeSubscription(sub, sig.reason);
    \\        sig.addEventListener('abort', st.extAbortListener, { once: true });
    \\      }
    \\
    \\      try {
    \\        callback.call(undefined, sub);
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
    \\        const asyncIterMethod = value[_Symbol.asyncIterator];
    \\        if (asyncIterMethod !== undefined && asyncIterMethod !== null) {
    \\          if (typeof asyncIterMethod !== 'function') {
    \\            throw new _TypeError('Symbol.asyncIterator is not a function');
    \\          }
    \\          return new Observable(sub => {
    \\            const iter = asyncIterMethod.call(value);
    \\            if (!iter || typeof iter.next !== 'function') {
    \\              sub.error(new _TypeError('AsyncIterator must have a next method'));
    \\              return;
    \\            }
    \\            let stopped = false;
    \\            sub.addTeardown(() => {
    \\              stopped = true;
    \\              if (typeof iter.return === 'function') {
    \\                try { _Promise.resolve(iter.return()).catch(() => {}); } catch (_) {}
    \\              }
    \\            });
    \\            function step() {
    \\              if (stopped || !sub.active) return;
    \\              let p;
    \\              try { p = _Promise.resolve(iter.next()); } catch (e) { sub.error(e); return; }
    \\              p.then(res => {
    \\                if (stopped || !sub.active) return;
    \\                if (res && res.done) {
    \\                  sub.complete();
    \\                } else {
    \\                  sub.next(res ? res.value : undefined);
    \\                  step();
    \\                }
    \\              }, err => {
    \\                if (!stopped && sub.active) sub.error(err);
    \\              });
    \\            }
    \\            step();
    \\          });
    \\        }
    \\        const iterMethod = value[_Symbol.iterator];
    \\        if (iterMethod !== undefined && iterMethod !== null) {
    \\          if (typeof iterMethod !== 'function') {
    \\            throw new _TypeError('Symbol.iterator is not a function');
    \\          }
    \\          return new Observable(sub => {
    \\            let iter;
    \\            try {
    \\              iter = iterMethod.call(value);
    \\            } catch (e) {
    \\              sub.error(e);
    \\              return;
    \\            }
    \\            if (!iter || typeof iter.next !== 'function') {
    \\              sub.error(new _TypeError('Iterator must have a next method'));
    \\              return;
    \\            }
    \\            try {
    \\              while (sub.active) {
    \\                const res = iter.next();
    \\                if (res.done) {
    \\                  sub.complete();
    \\                  return;
    \\                }
    \\                sub.next(res.value);
    \\              }
    \\              if (typeof iter.return === 'function') {
    \\                try { iter.return(); } catch (_) {}
    \\              }
    \\            } catch (e) {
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
    \\        let activeInner = 0;
    \\        let outerCompleted = false;
    \\        const queue = [];
    \\        let processing = false;
    \\        function startInner(innerObs) {
    \\          activeInner++;
    \\          innerObs.subscribe({
    \\            next(iv) { sub.next(iv); },
    \\            error(ie) { sub.error(ie); },
    \\            complete() {
    \\              activeInner--;
    \\              if (outerCompleted && activeInner === 0) sub.complete();
    \\            }
    \\          }, { signal: sub.signal });
    \\        }
    \\        src.subscribe({
    \\          next(v) {
    \\            let inner;
    \\            try { inner = Observable.from(mapper(v, idx++)); } catch (e) { sub.error(e); return; }
    \\            startInner(inner);
    \\          },
    \\          error(e) { sub.error(e); },
    \\          complete() {
    \\            outerCompleted = true;
    \\            if (activeInner === 0) sub.complete();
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
    \\        if (abortCb) {
    \\          sub.signal.addEventListener('abort', () => {
    \\            if (abortedByUser) {
    \\              try { abortCb.call(inspectorUnion, sub.signal.reason); } catch (e) { _reportError(e); }
    \\            }
    \\          }, { once: true });
    \\        }
    \\        src.subscribe({
    \\          next(v) {
    \\            if (nextCb) {
    \\              try { nextCb.call(inspectorUnion, v); } catch (e) { abortedByUser = false; sub.error(e); return; }
    \\            }
    \\            sub.next(v);
    \\          },
    \\          error(e) {
    \\            abortedByUser = false;
    \\            if (errCb) {
    \\              try { errCb.call(inspectorUnion, e); } catch (e2) { sub.error(e2); return; }
    \\            }
    \\            sub.error(e);
    \\          },
    \\          complete() {
    \\            abortedByUser = false;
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
    \\        const ac = newAC();
    \\        const arr = [];
    \\        if (sig) sig.addEventListener('abort', () => reject(sig.reason), { once: true });
    \\        this.subscribe({
    \\          next(v) { arr.push(v); },
    \\          error(e) { reject(e); },
    \\          complete() { resolve(arr); }
    \\        }, { signal: combineSignals(sig, ac.signal) });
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
    \\        const ac = newAC();
    \\        let hasVal = false;
    \\        let lastVal = undefined;
    \\        if (sig) sig.addEventListener('abort', () => reject(sig.reason), { once: true });
    \\        this.subscribe({
    \\          next(v) { hasVal = true; lastVal = v; },
    \\          error(e) { reject(e); },
    \\          complete() {
    \\            if (hasVal) resolve(lastVal);
    \\            else reject(new _RangeError('Observable completed without emitting a value'));
    \\          }
    \\        }, { signal: combineSignals(sig, ac.signal) });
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
    \\          if (!CurET || !(this instanceof CurET)) {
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
    \\          return new Observable(subscriber => {
    \\            const listener = event => subscriber.next(event);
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
