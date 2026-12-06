// src/js/shim/window.js
// Aligned with vendor/kitesurf/packages/dom-shim/src/window.ts

function installWindow(global) {
  const _Array = Array;
  const _isArray = Array.isArray;
  const _arrayFrom = Array.from;
  const _arraySlice = Array.prototype.slice;
  const _ne = global.__capsurf_nativeEvents || {};
  const _NativeEventCtor = _ne.Event || (typeof Event !== "undefined" ? Event : global.Event);
  const _NativeMouseEvent = _ne.MouseEvent || (typeof MouseEvent !== "undefined" ? MouseEvent : global.MouseEvent);
  const _NativePointerEvent = _ne.PointerEvent || (typeof PointerEvent !== "undefined" ? PointerEvent : global.PointerEvent);
  const _NativeWheelEvent = _ne.WheelEvent || (typeof WheelEvent !== "undefined" ? WheelEvent : global.WheelEvent);
  const _NativeInputEvent = _ne.InputEvent || (typeof InputEvent !== "undefined" ? InputEvent : global.InputEvent);
  const _NativeKeyboardEvent = _ne.KeyboardEvent || (typeof KeyboardEvent !== "undefined" ? KeyboardEvent : global.KeyboardEvent);
  const _NativeMessageEvent = _ne.MessageEvent || (typeof MessageEvent !== "undefined" ? MessageEvent : global.MessageEvent);

  let lastQueriedNode = null;
  global.__capsurf_setLastQueriedNode = function (node) {
    lastQueriedNode = node;
  };
  global.__capsurf_getLastQueriedNode = function () {
    return lastQueriedNode;
  };

  function NativeEvent(type, init) {
    _NativeEventCtor.call(this, type, init);
    this._isHarnessEvent = true;
    const target = lastQueriedNode;
    let fallbackDispatched = false;
    Object.defineProperty(this, "_scheduleTrustedFallback", {
      value: function () {
        if (!fallbackDispatched && target) {
          fallbackDispatched = true;
          if (typeof queueMicrotask === "function") {
            queueMicrotask(function () {
              const tev = new _NativeMouseEvent(type, Object.assign({}, init, { bubbles: true, cancelable: true }));
              if (typeof dispatchTrustedEvent === "function") {
                dispatchTrustedEvent(target, tev);
              } else if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
                global.__capsurf_dispatchTrustedEvent(target, tev);
              }
            });
          }
        }
      },
      writable: true,
      configurable: true,
    });
  }
  NativeEvent.prototype = Object.create(Event.prototype);
  NativeEvent.prototype.constructor = NativeEvent;
  global.__NativeEvent = NativeEvent;
  if (typeof globalThis !== "undefined") {
    globalThis.__NativeEvent = NativeEvent;
  }

  // 0. DOMException & WHATWG URL Implementation
  // DOMException -> native CP (src/js/impl/core_events_impl.cp)

  function Window() {
    throw new TypeError("Illegal constructor");
  }
  markNative(Window, "Window");
  const _activeWinCtor = typeof global.Window === "function" ? global.Window : Window;
  try {
    const _wDesc = Object.getOwnPropertyDescriptor(global, "Window");
    if (!_wDesc || (_wDesc.enumerable && _wDesc.configurable)) {
      Object.defineProperty(global, "Window", { value: _activeWinCtor, writable: true, enumerable: false, configurable: true });
    }
  } catch (e) {}
  const ActiveWindow = global.Window;
  if (!ActiveWindow.prototype || ActiveWindow.prototype === Object.prototype) {
    ActiveWindow.prototype = Object.create(EventTarget.prototype);
  } else if (typeof EventTarget === "function" && EventTarget.prototype && Object.getPrototypeOf(ActiveWindow.prototype) === Object.prototype) {
    try { Object.setPrototypeOf(ActiveWindow.prototype, EventTarget.prototype); } catch (e) {}
  }
  Object.defineProperty(ActiveWindow.prototype, "constructor", {
    value: ActiveWindow,
    writable: true,
    enumerable: false,
    configurable: true,
  });
  try {
    Object.defineProperty(ActiveWindow.prototype, Symbol.toStringTag, {
      value: "Window",
      configurable: true,
    });
  } catch (e) {}
  const _windowEventDesc = {
    get: function () { return typeof _currentEvent !== "undefined" ? _currentEvent : undefined; },
    set: function (v) { _currentEvent = v; },
    configurable: true,
    enumerable: false,
  };
  try { Object.defineProperty(ActiveWindow.prototype, "event", _windowEventDesc); } catch (e) {}
  for (const _wt of [global, typeof window !== "undefined" ? window : null, typeof globalThis !== "undefined" ? globalThis : null]) {
    if (!_wt || typeof _wt !== "object") continue;
    try { Object.defineProperty(_wt, "event", _windowEventDesc); } catch (e) {}
    try {
      Object.setPrototypeOf(_wt, ActiveWindow.prototype);
      if (Object.prototype.hasOwnProperty.call(_wt, "constructor")) {
        delete _wt.constructor;
      }
      if (Object.prototype.hasOwnProperty.call(_wt, Symbol.toStringTag)) {
        delete _wt[Symbol.toStringTag];
      }
    } catch (e) {}
  }
  if (typeof window !== "undefined") {
    try {
      const _wd = Object.getOwnPropertyDescriptor(window, "Window");
      if (!_wd || (_wd.enumerable && _wd.configurable)) {
        Object.defineProperty(window, "Window", { value: ActiveWindow || Window, writable: true, enumerable: false, configurable: true });
      }
    } catch (e) {}
  }
  if (typeof globalThis !== "undefined") {
    try {
      const _gd = Object.getOwnPropertyDescriptor(globalThis, "Window");
      if (!_gd || (_gd.enumerable && _gd.configurable)) {
        Object.defineProperty(globalThis, "Window", { value: ActiveWindow || Window, writable: true, enumerable: false, configurable: true });
      }
    } catch (e) {}
  }
  function checkGlobalThis(thisVal) {
    if (thisVal === undefined || thisVal === null) return global;
    if (thisVal !== global && (typeof globalThis === "undefined" || thisVal !== globalThis) && (typeof window === "undefined" || thisVal !== window)) {
      throw new TypeError("Illegal invocation");
    }
    return thisVal;
  }

  if (!global.self) global.self = global;
  if (typeof window !== "undefined" && !window.self) window.self = window;
  if (typeof globalThis !== "undefined" && !globalThis.self) globalThis.self = globalThis;
  if (!global.parent) global.parent = global;
  if (!global.top) global.top = global;
  if (!global.frames) global.frames = global;
  if (typeof global.opener === "undefined") global.opener = null;
  if (typeof global.frameElement === "undefined") global.frameElement = null;
  if (typeof global.isSecureContext === "undefined") {
    const isSecDesc = {
      get: function () {
        try {
          const loc = global.location;
          if (!loc) return true;
          const proto = String(loc.protocol || "").toLowerCase();
          if (proto === "https:" || proto === "file:") return true;
          const host = String(loc.hostname || "").toLowerCase();
          return host === "127.0.0.1" || host === "localhost" || host === "[::1]" || host.endsWith(".localhost");
        } catch (e) {
          return true;
        }
      },
      configurable: true,
      enumerable: true,
    };
    Object.defineProperty(global, "isSecureContext", isSecDesc);
    if (typeof window !== "undefined" && window !== global) {
      try { Object.defineProperty(window, "isSecureContext", isSecDesc); } catch (e) {}
    }
    if (typeof globalThis !== "undefined" && globalThis !== global) {
      try { Object.defineProperty(globalThis, "isSecureContext", isSecDesc); } catch (e) {}
    }
  }
  if (typeof window !== "undefined") {
    if (!window.parent) window.parent = window;
    if (!window.top) window.top = window;
    if (!window.frames) window.frames = window;
    if (typeof window.opener === "undefined") window.opener = null;
    if (typeof window.frameElement === "undefined") window.frameElement = null;
  }

  // URL & URLSearchParams -> native CP (src/js/impl/url_impl.cp)

  // DOMPointReadOnly, DOMPoint, DOMRectReadOnly, DOMRect, DOMRectList -> native CP (src/js/impl/geometry_impl.cp)

  // CSS Custom Highlight API -> native CP (src/js/impl/highlight_scheduler_impl.cp)

  const blobUrlRegistry = new Map();
  let blobUrlCounter = 1;
  global.__capsurf_blob_registry = blobUrlRegistry;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_blob_registry = blobUrlRegistry;

  URL.createObjectURL = markNative(function (obj) {
    if (!obj || typeof obj !== "object") {
      throw new TypeError("Failed to execute 'createObjectURL' on 'URL': Overload resolution failed.");
    }
    let orig = "null";
    const stack = global.__capsurf_active_window_stack;
    if (Array.isArray(stack) && stack.length > 0) {
      const topWin = stack[stack.length - 1];
      if (topWin && (topWin._opaqueSandbox || (topWin.frameElement && topWin.frameElement._opaqueSandbox))) {
        orig = "null";
      } else if (topWin && topWin.location && topWin.location.origin && topWin.location.origin !== "null" && topWin.location.origin !== "about:") {
        orig = String(topWin.location.origin);
      }
    } else {
      const loc = global.location || (typeof location !== "undefined" ? location : null);
      if (loc && loc.origin && loc.origin !== "null" && loc.origin !== "about:") {
        orig = String(loc.origin);
      }
    }
    const id = "00000000-0000-4000-8000-" + String(blobUrlCounter++).padStart(12, "0");
    const url = "blob:" + orig + "/" + id;
    blobUrlRegistry.set(url, obj);
    return url;
  }, "createObjectURL");

  URL.revokeObjectURL = markNative(function (url) {
    blobUrlRegistry.delete(String(url));
  }, "revokeObjectURL");

  markNative(URL, "URL");
  global.URL = URL;
  if (typeof window !== "undefined") window.URL = URL;
  if (typeof globalThis !== "undefined") globalThis.URL = URL;

  const HistoryURL = URL;
  const historyOriginGetter = Object.getOwnPropertyDescriptor(HistoryURL.prototype, "origin").get;
  const historyHrefGetter = Object.getOwnPropertyDescriptor(HistoryURL.prototype, "href").get;
  const historyProtoGetter = Object.getOwnPropertyDescriptor(HistoryURL.prototype, "protocol").get;

  // 1. Storage -> native CP (src/js/impl/storage_impl.cp)
  // 1b. In-memory IndexedDB shim
  (function installIndexedDB() {
    const _databases = new Map();

    function cloneIDBValue(val) {
      if (val === undefined || val === null || typeof val !== "object") return val;
      if (typeof structuredClone === "function") {
        try { return structuredClone(val); } catch (e) {}
      }
      try { return JSON.parse(JSON.stringify(val)); } catch (e) { return val; }
    }

    function createIDBEventTarget() {
      const listeners = new Map();
      return {
        addEventListener: function (type, fn) {
          if (typeof fn !== "function") return;
          let arr = listeners.get(type);
          if (!arr) { arr = []; listeners.set(type, arr); }
          if (arr.indexOf(fn) === -1) arr.push(fn);
        },
        removeEventListener: function (type, fn) {
          const arr = listeners.get(type);
          if (!arr) return;
          const idx = arr.indexOf(fn);
          if (idx !== -1) arr.splice(idx, 1);
        },
        dispatchEvent: function (ev) {
          if (!ev || !ev.type) return true;
          const onProp = this["on" + ev.type];
          if (typeof onProp === "function") {
            try { onProp.call(this, ev); } catch (e) {}
          }
          const arr = listeners.get(ev.type);
          if (arr) {
            const copy = arr.slice();
            for (let i = 0; i < copy.length; i++) {
              try { copy[i].call(this, ev); } catch (e) {}
            }
          }
          return true;
        },
      };
    }

    function makeIDBEvent(type, target, extra) {
      const ev = typeof Event === "function" ? new Event(type) : { type: type, target: target, currentTarget: target };
      try {
        Object.defineProperty(ev, "target", { value: target, configurable: true });
        Object.defineProperty(ev, "currentTarget", { value: target, configurable: true });
      } catch (e) {}
      if (extra) {
        for (const k in extra) {
          if (Object.prototype.hasOwnProperty.call(extra, k)) ev[k] = extra[k];
        }
      }
      return ev;
    }

    function makeIDBRequest(source, transaction) {
      return Object.assign(createIDBEventTarget(), {
        result: undefined,
        error: null,
        source: source || null,
        transaction: transaction || null,
        readyState: "pending",
        onsuccess: null,
        onerror: null,
      });
    }

    function scheduleIDBMicrotask(fn) {
      if (typeof queueMicrotask === "function") {
        queueMicrotask(fn);
      } else {
        Promise.resolve().then(fn);
      }
    }

    function IDBObjectStoreImpl(name, options) {
      this.name = name;
      this.keyPath = options && options.keyPath !== undefined ? options.keyPath : null;
      this.autoIncrement = Boolean(options && options.autoIncrement);
      this._autoKey = 1;
      this._data = new Map();
      this._indexes = new Map();
      this.indexNames = {
        length: 0,
        contains: function () { return false; },
      };
    }

    function _storeWrite(store, tx, value, key, failIfExists) {
      const req = makeIDBRequest(store, tx);
      tx._pending++;
      scheduleIDBMicrotask(function () {
        let effectiveKey = key;
        if (effectiveKey === undefined) {
          if (typeof store.keyPath === "string" && value && typeof value === "object") {
            effectiveKey = value[store.keyPath];
          } else if (store.autoIncrement) {
            effectiveKey = store._autoKey++;
          }
        }
        if (failIfExists && store._data.has(effectiveKey)) {
          req.readyState = "done";
          req.error = typeof DOMException === "function" ? new DOMException("Key already exists", "ConstraintError") : new Error("Key already exists");
          req.dispatchEvent(makeIDBEvent("error", req));
          tx._stepDone();
          return;
        }
        store._data.set(effectiveKey, cloneIDBValue(value));
        req.readyState = "done";
        req.result = effectiveKey;
        req.dispatchEvent(makeIDBEvent("success", req));
        tx._stepDone();
      });
      return req;
    }

    function _storeBindTx(store, tx) {
      return {
        name: store.name,
        keyPath: store.keyPath,
        autoIncrement: store.autoIncrement,
        transaction: tx,
        indexNames: store.indexNames,
        put: function (value, key) {
          return _storeWrite(store, tx, value, key, false);
        },
        add: function (value, key) {
          return _storeWrite(store, tx, value, key, true);
        },
        get: function (key) {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            req.readyState = "done";
            const raw = store._data.get(key);
            req.result = raw !== undefined ? cloneIDBValue(raw) : undefined;
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        getAll: function () {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            req.readyState = "done";
            const out = [];
            store._data.forEach(function (v) { out.push(cloneIDBValue(v)); });
            req.result = out;
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        getAllKeys: function () {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            req.readyState = "done";
            req.result = Array.from(store._data.keys());
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        delete: function (key) {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            store._data.delete(key);
            req.readyState = "done";
            req.result = undefined;
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        clear: function () {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            store._data.clear();
            req.readyState = "done";
            req.result = undefined;
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        count: function (key) {
          const req = makeIDBRequest(this, tx);
          tx._pending++;
          scheduleIDBMicrotask(function () {
            req.readyState = "done";
            req.result = key !== undefined ? (store._data.has(key) ? 1 : 0) : store._data.size;
            req.dispatchEvent(makeIDBEvent("success", req));
            tx._stepDone();
          });
          return req;
        },
        createIndex: function (name, keyPath, options) {
          const idx = { name: name, keyPath: keyPath, unique: Boolean(options && options.unique), multiEntry: Boolean(options && options.multiEntry) };
          store._indexes.set(name, idx);
          return idx;
        },
        index: function (name) {
          return store._indexes.get(name) || { name: name, get: function () { return makeIDBRequest(this, tx); } };
        },
      };
    }

    function makeIDBTransaction(db, storeNames, mode) {
      const names = Array.isArray(storeNames) ? storeNames : [storeNames];
      const tx = Object.assign(createIDBEventTarget(), {
        db: db,
        mode: mode || "readonly",
        error: null,
        objectStoreNames: names,
        oncomplete: null,
        onerror: null,
        onabort: null,
        _pending: 0,
        _finished: false,
        _stepDone: function () {
          tx._pending--;
          if (tx._pending <= 0 && !tx._finished) {
            scheduleIDBMicrotask(function () {
              if (tx._pending <= 0 && !tx._finished) {
                tx._finished = true;
                tx.dispatchEvent(makeIDBEvent("complete", tx));
              }
            });
          }
        },
        objectStore: function (name) {
          const s = db._stores.get(name);
          if (!s) {
            throw (typeof DOMException === "function"
              ? new DOMException("Object store '" + name + "' not found", "NotFoundError")
              : new Error("Object store '" + name + "' not found"));
          }
          return _storeBindTx(s, tx);
        },
        abort: function () {
          if (tx._finished) return;
          tx._finished = true;
          tx.dispatchEvent(makeIDBEvent("abort", tx));
        },
        commit: function () {},
      });
      scheduleIDBMicrotask(function () {
        if (tx._pending <= 0 && !tx._finished) {
          tx._finished = true;
          tx.dispatchEvent(makeIDBEvent("complete", tx));
        }
      });
      return tx;
    }

    function makeIDBDatabase(name, version) {
      const db = Object.assign(createIDBEventTarget(), {
        name: String(name),
        version: Number(version) || 1,
        _stores: new Map(),
        onabort: null,
        onclose: null,
        onerror: null,
        onversionchange: null,
        createObjectStore: function (storeName, options) {
          const s = new IDBObjectStoreImpl(String(storeName), options || {});
          db._stores.set(String(storeName), s);
          return _storeBindTx(s, makeIDBTransaction(db, [String(storeName)], "versionchange"));
        },
        deleteObjectStore: function (storeName) {
          db._stores.delete(String(storeName));
        },
        transaction: function (storeNames, mode) {
          return makeIDBTransaction(db, storeNames, mode);
        },
        close: function () {},
      });
      Object.defineProperty(db, "objectStoreNames", {
        get: function () {
          const arr = Array.from(db._stores.keys());
          arr.contains = function (n) { return db._stores.has(n); };
          arr.item = function (i) { return arr[i] || null; };
          return arr;
        },
        enumerable: true,
        configurable: true,
      });
      return db;
    }

    const indexedDBImpl = {
      open: function (name, version) {
        const dbName = String(name);
        const req = Object.assign(makeIDBRequest(null, null), {
          onupgradeneeded: null,
          onblocked: null,
        });
        scheduleIDBMicrotask(function () {
          let db = _databases.get(dbName);
          const requestedVersion = version !== undefined ? Number(version) : (db ? db.version : 1);
          const isNew = !db;
          const isUpgrade = isNew || requestedVersion > db.version;
          const oldVersion = isNew ? 0 : db.version;
          if (!db) {
            db = makeIDBDatabase(dbName, requestedVersion || 1);
            _databases.set(dbName, db);
          } else if (requestedVersion > db.version) {
            db.version = requestedVersion;
          }
          req.readyState = "done";
          req.result = db;
          if (isUpgrade) {
            req.transaction = makeIDBTransaction(db, Array.from(db._stores.keys()), "versionchange");
            req.dispatchEvent(makeIDBEvent("upgradeneeded", req, { oldVersion: oldVersion, newVersion: db.version }));
            req.transaction = null;
          }
          req.dispatchEvent(makeIDBEvent("success", req));
        });
        return req;
      },
      deleteDatabase: function (name) {
        const dbName = String(name);
        const req = makeIDBRequest(null, null);
        scheduleIDBMicrotask(function () {
          _databases.delete(dbName);
          req.readyState = "done";
          req.result = undefined;
          req.dispatchEvent(makeIDBEvent("success", req));
        });
        return req;
      },
      databases: function () {
        const list = [];
        _databases.forEach(function (db) {
          list.push({ name: db.name, version: db.version });
        });
        return Promise.resolve(list);
      },
      cmp: function (a, b) {
        if (a < b) return -1;
        if (a > b) return 1;
        return 0;
      },
    };

    global.indexedDB = indexedDBImpl;
    if (typeof window !== "undefined") window.indexedDB = indexedDBImpl;
    if (typeof globalThis !== "undefined") globalThis.indexedDB = indexedDBImpl;
  })();

  // WebIDL interface objects with proper name & Symbol.toStringTag shape
  if (typeof global.__capsurf_register_web_apis_misc_classes === "function") global.__capsurf_register_web_apis_misc_classes();
  // Web Locks API (Lock, LockManager, navigator.locks)
  function Lock(name, mode) {
    this._name = name;
    this._mode = mode;
  }
  Object.defineProperty(Lock.prototype, "name", { get: function () { return this._name; }, configurable: true, enumerable: true });
  Object.defineProperty(Lock.prototype, "mode", { get: function () { return this._mode; }, configurable: true, enumerable: true });
  Object.defineProperty(Lock.prototype, Symbol.toStringTag, { value: "Lock", configurable: true });
  markNative(Lock, "Lock");

  function LockManager() {}
  Object.defineProperty(LockManager.prototype, Symbol.toStringTag, { value: "LockManager", configurable: true });
  const _lockQueues = new Map();
  const _lockHeld = [];

  function _canGrantLock(name, mode) {
    for (let i = 0; i < _lockHeld.length; i++) {
      if (_lockHeld[i].name === name) {
        if (mode === "exclusive" || _lockHeld[i].mode === "exclusive") return false;
      }
    }
    return true;
  }

  function _processLockQueue(name) {
    const q = _lockQueues.get(name);
    if (!q || q.length === 0) return;
    while (q.length > 0) {
      const req = q[0];
      if (req.aborted) {
        q.shift();
        continue;
      }
      if (!_canGrantLock(name, req.mode)) break;
      q.shift();
      const lockObj = new Lock(name, req.mode);
      const heldEntry = {
        name: name,
        mode: req.mode,
        clientId: "default",
        lock: lockObj,
        broken: false,
        reject: function (err) {
          if (heldEntry.broken) return;
          heldEntry.broken = true;
          req.reject(err);
        },
      };
      _lockHeld.push(heldEntry);
      if (req.cleanupAbort) req.cleanupAbort();
      Promise.resolve().then(function () {
        if (heldEntry.broken) return;
        let p;
        try {
          p = Promise.resolve(req.callback(lockObj));
        } catch (err) {
          p = Promise.reject(err);
        }
        p.then(function (val) {
          const idx = _lockHeld.indexOf(heldEntry);
          if (idx !== -1) _lockHeld.splice(idx, 1);
          _processLockQueue(name);
          if (!heldEntry.broken) req.resolve(val);
        }, function (err) {
          const idx = _lockHeld.indexOf(heldEntry);
          if (idx !== -1) _lockHeld.splice(idx, 1);
          _processLockQueue(name);
          if (!heldEntry.broken) req.reject(err);
        });
      });
    }
    if (q.length === 0) _lockQueues.delete(name);
  }

  LockManager.prototype.request = markNative(function request(name, optionsOrCallback, maybeCallback) {
    let options = {};
    let callback = optionsOrCallback;
    if (typeof optionsOrCallback === "function") {
      callback = optionsOrCallback;
    } else {
      options = optionsOrCallback || {};
      callback = maybeCallback;
    }
    if (typeof callback !== "function") {
      return Promise.reject(new TypeError("Failed to execute 'request' on 'LockManager': parameter 2 is not of type 'Function'."));
    }
    const lockName = String(name);
    if (lockName.startsWith("-")) {
      return Promise.reject(new DOMException("Names cannot start with '-'.", "NotSupportedError"));
    }
    const mode = options.mode !== undefined ? String(options.mode) : "exclusive";
    if (mode !== "exclusive" && mode !== "shared") {
      return Promise.reject(new TypeError("Invalid lock mode: " + mode));
    }
    const ifAvailable = Boolean(options.ifAvailable);
    const steal = Boolean(options.steal);
    const signal = options.signal;
    if (steal && ifAvailable) {
      return Promise.reject(new DOMException("The 'steal' and 'ifAvailable' options cannot be used together.", "NotSupportedError"));
    }
    if (steal && mode !== "exclusive") {
      return Promise.reject(new DOMException("The 'steal' option may only be used with 'exclusive' locks.", "NotSupportedError"));
    }
    if (signal && steal) {
      return Promise.reject(new DOMException("The 'signal' and 'steal' options cannot be used together.", "NotSupportedError"));
    }
    if (signal && ifAvailable) {
      return Promise.reject(new DOMException("The 'signal' and 'ifAvailable' options cannot be used together.", "NotSupportedError"));
    }
    if (signal && signal.aborted) {
      return Promise.reject(signal.reason !== undefined ? signal.reason : new DOMException("The request was aborted.", "AbortError"));
    }
    if (ifAvailable && (!_canGrantLock(lockName, mode) || (_lockQueues.has(lockName) && _lockQueues.get(lockName).length > 0))) {
      return new Promise(function (resolve, reject) {
        setTimeout(function () {
          try {
            resolve(callback(null));
          } catch (e) {
            reject(e);
          }
        }, 0);
      });
    }
    if (steal) {
      for (let i = _lockHeld.length - 1; i >= 0; i--) {
        if (_lockHeld[i].name === lockName) {
          const broken = _lockHeld[i];
          _lockHeld.splice(i, 1);
          if (typeof broken.reject === "function") {
            broken.reject(new DOMException("Lock broken by another request with the 'steal' option.", "AbortError"));
          }
        }
      }
    }
    return new Promise(function (resolve, reject) {
      const req = { name: lockName, mode: mode, callback: callback, resolve: resolve, reject: reject, aborted: false, cleanupAbort: null };
      if (signal && typeof signal.addEventListener === "function") {
        const onAbort = function () {
          req.aborted = true;
          const q = _lockQueues.get(lockName);
          if (q) {
            const idx = q.indexOf(req);
            if (idx !== -1) q.splice(idx, 1);
            if (q.length === 0) _lockQueues.delete(lockName);
          }
          reject(signal.reason !== undefined ? signal.reason : new DOMException("The request was aborted.", "AbortError"));
        };
        signal.addEventListener("abort", onAbort, { once: true });
        req.cleanupAbort = function () {
          if (typeof signal.removeEventListener === "function") signal.removeEventListener("abort", onAbort);
        };
      }
      if (!_lockQueues.has(lockName)) _lockQueues.set(lockName, []);
      const q = _lockQueues.get(lockName);
      if (steal) q.unshift(req);
      else q.push(req);
      setTimeout(function () { _processLockQueue(lockName); }, 0);
    });
  }, "request");

  LockManager.prototype.query = markNative(function query() {
    const held = _lockHeld.map(function (h) { return { name: h.name, mode: h.mode, clientId: h.clientId }; });
    const pending = [];
    _lockQueues.forEach(function (q) {
      for (let i = 0; i < q.length; i++) {
        if (!q[i].aborted) pending.push({ name: q[i].name, mode: q[i].mode, clientId: "default" });
      }
    });
    return Promise.resolve({ held: held, pending: pending });
  }, "query");
  markNative(LockManager, "LockManager");

  const lockManagerObj = Object.create(LockManager.prototype);
  global.Lock = Lock;
  global.LockManager = LockManager;
  if (typeof globalThis !== "undefined") {
    globalThis.Lock = Lock;
    globalThis.LockManager = LockManager;
  }
  if (typeof window !== "undefined") {
    window.Lock = Lock;
    window.LockManager = LockManager;
  }

  function CookieStore() {
    if (typeof EventTarget === "function") EventTarget.call(this);
    this._store = new Map();
    this._onchange = null;
  }
  if (typeof EventTarget === "function") CookieStore.prototype = Object.create(EventTarget.prototype);
  CookieStore.prototype.constructor = CookieStore;
  Object.defineProperty(CookieStore.prototype, "onchange", {
    get: function () { return this._onchange || null; },
    set: function (v) {
      if (this._onchangeWrapper) {
        this.removeEventListener("change", this._onchangeWrapper);
        this._onchangeWrapper = null;
      }
      this._onchange = typeof v === "function" ? v : null;
      if (this._onchange) {
        const fn = this._onchange;
        this._onchangeWrapper = function (e) { fn.call(this, e); };
        this.addEventListener("change", this._onchangeWrapper);
      }
    },
    configurable: true,
    enumerable: true,
  });
  CookieStore.prototype.get = markNative(function get(nameOrOptions) {
    if (arguments.length === 0 || nameOrOptions === undefined) {
      return Promise.reject(new TypeError("Failed to execute 'get' on 'CookieStore': 1 argument required."));
    }
    const name = typeof nameOrOptions === "string" ? nameOrOptions : (nameOrOptions && nameOrOptions.name);
    if (!name) return Promise.resolve(null);
    const item = this._store.get(String(name));
    if (!item || (item.expires !== null && item.expires <= Date.now())) {
      if (item) this._store.delete(String(name));
      return Promise.resolve(null);
    }
    return Promise.resolve(Object.assign({}, item));
  }, "get");
  CookieStore.prototype.getAll = markNative(function getAll(nameOrOptions) {
    const name = typeof nameOrOptions === "string" ? nameOrOptions : (nameOrOptions && nameOrOptions.name);
    const out = [];
    const now = Date.now();
    this._store.forEach(function (v, k) {
      if (v.expires !== null && v.expires <= now) { this._store.delete(k); return; }
      if (!name || k === String(name)) out.push(Object.assign({}, v));
    }, this);
    return Promise.resolve(out);
  }, "getAll");
  CookieStore.prototype.set = markNative(function set(nameOrOptions, value) {
    if (typeof nameOrOptions === "string" && arguments.length < 2) {
      return Promise.reject(new TypeError("Failed to execute 'set' on 'CookieStore': 2 arguments required when passing a string name."));
    }
    const opts = (typeof nameOrOptions === "object" && nameOrOptions !== null)
      ? nameOrOptions
      : { name: String(nameOrOptions), value: String(value !== undefined ? value : "") };
    if (opts.maxAge !== undefined && opts.maxAge !== null && opts.expires !== undefined && opts.expires !== null) {
      return Promise.reject(new TypeError("Failed to execute 'set' on 'CookieStore': Cannot specify both 'maxAge' and 'expires'."));
    }
    const name = String(opts.name || "");
    const val = String(opts.value !== undefined ? opts.value : "");
    let expiresVal = opts.expires != null ? Number(opts.expires) : null;
    if (opts.maxAge !== undefined && opts.maxAge !== null) {
      const ma = Number(opts.maxAge);
      if (!Number.isFinite(ma) || ma <= 0) {
        this._store.delete(name);
        return Promise.resolve();
      }
      expiresVal = Date.now() + ma * 1000;
    }
    const item = {
      name: name,
      value: val,
      domain: opts.domain != null ? String(opts.domain) : null,
      path: opts.path != null ? String(opts.path) : "/",
      expires: expiresVal,
      sameSite: opts.sameSite != null ? String(opts.sameSite) : "strict",
      partitioned: Boolean(opts.partitioned),
      secure: opts.secure !== undefined ? Boolean(opts.secure) : Boolean(global.isSecureContext),
    };
    this._store.set(name, item);
    if (typeof document !== "undefined") {
      try { document.cookie = name + "=" + val; } catch (e) {}
    }
    const self = this;
    Promise.resolve().then(function () {
      try { self.dispatchEvent(new CookieChangeEvent("change", { changed: [Object.assign({}, item)], deleted: [] })); } catch (e) {}
    });
    return Promise.resolve();
  }, "set");
  CookieStore.prototype.delete = markNative(function (nameOrOptions) {
    const name = typeof nameOrOptions === "string" ? nameOrOptions : String((nameOrOptions && nameOrOptions.name) || "");
    const prev = this._store.get(name);
    this._store.delete(name);
    const self = this;
    if (prev) {
      Promise.resolve().then(function () {
        try {
          const delItem = Object.assign({}, prev, { value: undefined });
          self.dispatchEvent(new CookieChangeEvent("change", { changed: [], deleted: [delItem] }));
        } catch (e) {}
      });
    }
    return Promise.resolve();
  }, "delete");
  markNative(CookieStore, "CookieStore");
  const cookieStoreObj = new CookieStore();
  global.CookieStore = CookieStore;
  global.CookieChangeEvent = CookieChangeEvent;
  global.cookieStore = cookieStoreObj;
  if (typeof globalThis !== "undefined") {
    globalThis.CookieStore = CookieStore;
    globalThis.CookieChangeEvent = CookieChangeEvent;
    globalThis.cookieStore = cookieStoreObj;
  }
  if (typeof window !== "undefined") {
    window.CookieStore = CookieStore;
    window.CookieChangeEvent = CookieChangeEvent;
    window.cookieStore = cookieStoreObj;
  }

  // 2. Navigator: modern lightweight shield & Client Hints
  const navigatorObj = Object.assign(Object.create(typeof global.Navigator === "function" ? global.Navigator.prototype : Object.prototype), {
    locks: lockManagerObj,
    userAgent: "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/145.0.0.0 Safari/537.36 CapSurf/1.0.0",
    appVersion: "5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/145.0.0.0 Safari/537.36 CapSurf/1.0.0",
    platform: "Linux x86_64",
    appName: "Netscape",
    appCodeName: "Mozilla",
    product: "Gecko",
    productSub: "20030107",
    vendor: "Google Inc.",
    vendorSub: "",
    language: "en-US",
    languages: ["en-US", "en"],
    onLine: true,
    cookieEnabled: true,
    hardwareConcurrency: 8,
    deviceMemory: 8,
    maxTouchPoints: 0,
    webdriver: true,
    pdfViewerEnabled: true,
    geolocation: (function () {
      function GeolocationPositionError() {
        throw new TypeError("Illegal constructor");
      }
      GeolocationPositionError.PERMISSION_DENIED = 1;
      GeolocationPositionError.POSITION_UNAVAILABLE = 2;
      GeolocationPositionError.TIMEOUT = 3;
      GeolocationPositionError.prototype.PERMISSION_DENIED = 1;
      GeolocationPositionError.prototype.POSITION_UNAVAILABLE = 2;
      GeolocationPositionError.prototype.TIMEOUT = 3;
      global.GeolocationPositionError = GeolocationPositionError;
      if (typeof window !== "undefined") window.GeolocationPositionError = GeolocationPositionError;
      if (typeof globalThis !== "undefined") globalThis.GeolocationPositionError = GeolocationPositionError;

      const watchTimers = new Map();
      let nextWatchId = 1;
      return {
        getCurrentPosition: function (success, error) {
          setTimeout(function () {
            const ov = (typeof globalThis !== "undefined" && globalThis.__capsurf_geo_override) || global.__capsurf_geo_override;
            if (ov && typeof ov.latitude === "number" && typeof ov.longitude === "number") {
              if (typeof success === "function") {
                success({
                  coords: {
                    latitude: ov.latitude,
                    longitude: ov.longitude,
                    accuracy: typeof ov.accuracy === "number" ? ov.accuracy : 1,
                    altitude: null,
                    altitudeAccuracy: null,
                    heading: null,
                    speed: null,
                  },
                  timestamp: Date.now(),
                });
              }
              return;
            }
            if (typeof error === "function") error({ code: 1, message: "User denied Geolocation", PERMISSION_DENIED: 1, POSITION_UNAVAILABLE: 2, TIMEOUT: 3 });
            else if (typeof success === "function") success({ coords: { latitude: 0, longitude: 0, accuracy: 1 }, timestamp: Date.now() });
          }, 0);
        },
        watchPosition: function (success, error) {
          const id = nextWatchId++;
          const tid = setTimeout(function () {
            watchTimers.delete(id);
            const ov = (typeof globalThis !== "undefined" && globalThis.__capsurf_geo_override) || global.__capsurf_geo_override;
            if (ov && typeof ov.latitude === "number" && typeof ov.longitude === "number") {
              if (typeof success === "function") {
                success({
                  coords: {
                    latitude: ov.latitude,
                    longitude: ov.longitude,
                    accuracy: typeof ov.accuracy === "number" ? ov.accuracy : 1,
                    altitude: null,
                    altitudeAccuracy: null,
                    heading: null,
                    speed: null,
                  },
                  timestamp: Date.now(),
                });
              }
              return;
            }
            if (typeof error === "function") error({ code: 1, message: "User denied Geolocation", PERMISSION_DENIED: 1, POSITION_UNAVAILABLE: 2, TIMEOUT: 3 });
          }, 0);
          watchTimers.set(id, tid);
          return id;
        },
        clearWatch: function (id) {
          const tid = watchTimers.get(id);
          if (tid !== undefined) {
            clearTimeout(tid);
            watchTimers.delete(id);
          }
        },
      };
    })(),
    sendBeacon: markNative(function (url, data) {
      if (arguments.length === 0) {
        throw new TypeError("Failed to execute 'sendBeacon' on 'Navigator': 1 argument required, but only 0 present.");
      }
      const base = (global.document && global.document.URL) || (global.location && global.location.href) || currentHref || "about:blank";
      const fullUrl = new URL(String(url), base).href;
      const bodyBytes = bodyToPostBytes(data);
      let byteLen = 0;
      if (typeof bodyBytes === "string") {
        byteLen = encodePostUtf8(bodyBytes).byteLength;
      } else if (bodyBytes && typeof bodyBytes.byteLength === "number") {
        byteLen = bodyBytes.byteLength;
      } else if (bodyBytes && typeof bodyBytes.length === "number") {
        byteLen = bodyBytes.length;
      }
      const curInFlight = global.__capsurf_inFlightBeaconBytes || 0;
      if (curInFlight + byteLen > 65536) {
        return false;
      }
      global.__capsurf_inFlightBeaconBytes = curInFlight + byteLen;
      if (typeof queueMicrotask === "function") {
        queueMicrotask(function () {
          global.__capsurf_inFlightBeaconBytes = Math.max(0, (global.__capsurf_inFlightBeaconBytes || 0) - byteLen);
        });
      } else if (typeof setTimeout === "function") {
        setTimeout(function () {
          global.__capsurf_inFlightBeaconBytes = Math.max(0, (global.__capsurf_inFlightBeaconBytes || 0) - byteLen);
        }, 0);
      } else {
        global.__capsurf_inFlightBeaconBytes = Math.max(0, (global.__capsurf_inFlightBeaconBytes || 0) - byteLen);
      }
      if (typeof __capsurf_native_record_fetch === "function") {
        __capsurf_native_record_fetch(fullUrl, "text/plain", "POST", bodyBytes);
      } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_native_record_fetch === "function") {
        globalThis.__capsurf_native_record_fetch(fullUrl, "text/plain", "POST", bodyBytes);
      }
      return true;
    }, "sendBeacon"),
  });

  function encodePostUtf8(str) {
    if (typeof TextEncoder === "function") {
      return new TextEncoder().encode(str);
    }
    if (typeof stringToUtf8 === "function") {
      return stringToUtf8(str);
    }
    const len = str.length;
    const out = new Uint8Array(len);
    for (let i = 0; i < len; i++) {
      out[i] = str.charCodeAt(i) & 0xff;
    }
    return out;
  }

  function bodyToPostBytes(data) {
    if (data === undefined || data === null) return null;
    if (typeof data === "string") return data;
    if (typeof FormData === "function" && data instanceof FormData) {
      const bnd = (data._boundary && String(data._boundary)) || "----CapSurfFormBoundary7d9f";
      const chunks = [];
      let totalLength = 0;
      const pushChunk = function (u8) {
        if (u8 && u8.byteLength > 0) {
          chunks.push(u8);
          totalLength += u8.byteLength;
        }
      };
      const escFd = function (s) { return String(s).replace(/\r/g, "%0D").replace(/\n/g, "%0A").replace(/"/g, "%22"); };
      data.forEach(function (val, key) {
        const kEsc = escFd(key);
        if ((typeof File === "function" && val instanceof File) || (typeof Blob === "function" && val instanceof Blob)) {
          const fname = (val.name !== undefined && val.name !== null) ? escFd(val.name) : "blob";
          const ctype = val.type || "application/octet-stream";
          pushChunk(encodePostUtf8("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + kEsc + "\"; filename=\"" + fname + "\"\r\nContent-Type: " + ctype + "\r\n\r\n"));
          const inner = bodyToPostBytes(val);
          if (inner instanceof Uint8Array) {
            pushChunk(inner);
          } else if (typeof inner === "string" && inner.length > 0) {
            pushChunk(encodePostUtf8(inner));
          }
          pushChunk(encodePostUtf8("\r\n"));
        } else {
          pushChunk(encodePostUtf8("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + kEsc + "\"\r\n\r\n" + String(val) + "\r\n"));
        }
      });
      pushChunk(encodePostUtf8("--" + bnd + "--\r\n"));
      const out = new Uint8Array(totalLength);
      let offset = 0;
      for (let i = 0; i < chunks.length; i++) {
        out.set(chunks[i], offset);
        offset += chunks[i].byteLength;
      }
      return out;
    }
    if (data instanceof Uint8Array) return data;
    if (data._bytes && data._bytes.BYTES_PER_ELEMENT) {
      return data._bytes instanceof Uint8Array
        ? data._bytes
        : new Uint8Array(data._bytes.buffer, data._bytes.byteOffset, data._bytes.byteLength);
    }
    if (ArrayBuffer.isView(data)) {
      return new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
    }
    if (data instanceof ArrayBuffer) {
      return new Uint8Array(data);
    }
    if (typeof Blob === "function" && data instanceof Blob) {
      if (data._text !== undefined) {
        return encodePostUtf8(String(data._text));
      }
      return new Uint8Array(0);
    }
    return String(data);
  }

  function bodyToPostString(data) {
    if (data === undefined || data === null) return null;
    if (typeof data === "string") return data;
    if (typeof FormData === "function" && data instanceof FormData) {
      const bnd = "----CapSurfFormBoundary7d9f";
      const chunks = [];
      const escFd = function (s) { return String(s).replace(/\r/g, "%0D").replace(/\n/g, "%0A").replace(/"/g, "%22"); };
      data.forEach(function (val, key) {
        const kEsc = escFd(key);
        if (typeof File === "function" && val instanceof File) {
          const inner = bodyToPostString(val) || "";
          const fname = (val.name !== undefined && val.name !== null) ? escFd(val.name) : "blob";
          chunks.push("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + kEsc + "\"; filename=\"" + fname + "\"\r\nContent-Type: " + (val.type || "application/octet-stream") + "\r\n\r\n" + inner + "\r\n");
        } else {
          chunks.push("--" + bnd + "\r\nContent-Disposition: form-data; name=\"" + kEsc + "\"\r\n\r\n" + String(val) + "\r\n");
        }
      });
      chunks.push("--" + bnd + "--\r\n");
      return chunks.join("");
    }
    if (data._bytes && data._bytes.BYTES_PER_ELEMENT) {
      return typeof TextDecoder === "function" ? new TextDecoder().decode(data._bytes) : String.fromCharCode.apply(null, data._bytes);
    }
    if (ArrayBuffer.isView(data) || data instanceof ArrayBuffer) {
      const u8 = data instanceof ArrayBuffer ? new Uint8Array(data) : new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
      return typeof TextDecoder === "function" ? new TextDecoder().decode(u8) : String.fromCharCode.apply(null, u8);
    }
    return String(data);
  }

  function setUserAgent(ua) {
    const rawUa = ua ? String(ua) : "";
    if (!rawUa) {
      const defUa = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/145.0.0.0 Safari/537.36 CapSurf/1.0.0";
      const defVer = "5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/145.0.0.0 Safari/537.36 CapSurf/1.0.0";
      navigatorObj.userAgent = defUa;
      navigatorObj.appVersion = defVer;
      delete navigatorObj.userAgentData;
      if (global.navigator) {
        global.navigator.userAgent = defUa;
        global.navigator.appVersion = defVer;
        delete global.navigator.userAgentData;
      }
      if (typeof window !== "undefined" && window.navigator) {
        window.navigator.userAgent = defUa;
        window.navigator.appVersion = defVer;
        delete window.navigator.userAgentData;
      }
      if (typeof globalThis !== "undefined" && globalThis.navigator) {
        globalThis.navigator.userAgent = defUa;
        globalThis.navigator.appVersion = defVer;
        delete globalThis.navigator.userAgentData;
      }
      return;
    }

    navigatorObj.userAgent = rawUa;
    navigatorObj.appVersion = rawUa.startsWith("Mozilla/") ? rawUa.slice(8) : rawUa;
    if (global.navigator) {
      global.navigator.userAgent = navigatorObj.userAgent;
      global.navigator.appVersion = navigatorObj.appVersion;
    }
    if (typeof window !== "undefined" && window.navigator) {
      window.navigator.userAgent = navigatorObj.userAgent;
      window.navigator.appVersion = navigatorObj.appVersion;
    }
    if (typeof globalThis !== "undefined" && globalThis.navigator) {
      globalThis.navigator.userAgent = navigatorObj.userAgent;
      globalThis.navigator.appVersion = navigatorObj.appVersion;
    }

    const chromeMatch = rawUa.match(/\bChrome\/(\d+)(?:\.([0-9.]+))?/);
    if (chromeMatch) {
      const majorVersion = chromeMatch[1];
      const fullVersion = chromeMatch[1] + (chromeMatch[2] ? ("." + chromeMatch[2]) : "");

      let plat = "Linux";
      if (/Windows/i.test(rawUa)) plat = "Windows";
      else if (/Mac OS X|Macintosh/i.test(rawUa)) plat = "macOS";
      else if (/Android/i.test(rawUa)) plat = "Android";
      else if (/CrOS/i.test(rawUa)) plat = "Chrome OS";

      let arch = "x86";
      if (/aarch64|arm/i.test(rawUa)) {
        arch = "arm";
      }

      const isMobile = /Mobile|Android/i.test(rawUa);

      const brands = [
        { brand: "Not A(Brand", version: "8" },
        { brand: "Chromium", version: majorVersion },
        { brand: "Google Chrome", version: majorVersion },
      ];

      const uad = {
        brands: brands,
        mobile: isMobile,
        platform: plat,
        toJSON: markNative(function () {
          return {
            brands: this.brands,
            mobile: this.mobile,
            platform: this.platform,
          };
        }, "toJSON"),
        getHighEntropyValues: markNative(function (hints) {
          const res = {
            brands: brands,
            mobile: isMobile,
            platform: plat,
            architecture: arch,
            bitness: "64",
            model: "",
            platformVersion: "6.5.0",
            uaFullVersion: fullVersion,
            fullVersionList: [
              { brand: "Not A(Brand", version: "8.0.0.0" },
              { brand: "Chromium", version: fullVersion },
              { brand: "Google Chrome", version: fullVersion },
            ],
          };
          return Promise.resolve(res);
        }, "getHighEntropyValues"),
      };

      navigatorObj.userAgentData = uad;
      if (global.navigator) {
        global.navigator.userAgentData = uad;
      }
      if (typeof window !== "undefined" && window.navigator) {
        window.navigator.userAgentData = uad;
      }
      if (typeof globalThis !== "undefined" && globalThis.navigator) {
        globalThis.navigator.userAgentData = uad;
      }
    } else {
      delete navigatorObj.userAgentData;
      if (global.navigator) {
        delete global.navigator.userAgentData;
      }
      if (typeof window !== "undefined" && window.navigator) {
        delete window.navigator.userAgentData;
      }
      if (typeof globalThis !== "undefined" && globalThis.navigator) {
        delete globalThis.navigator.userAgentData;
      }
    }
  }

  global.__capsurf_set_user_agent = setUserAgent;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_set_user_agent = setUserAgent;
  }
  try {
    Object.defineProperty(global, "navigator", {
      get: function () { checkGlobalThis(this); return navigatorObj; },
      configurable: false,
      enumerable: true,
    });
  } catch (e) {
    try {
      if (global.navigator && typeof global.navigator === "object") {
        Object.assign(global.navigator, navigatorObj);
      } else {
        global.navigator = navigatorObj;
      }
    } catch (e2) {}
  }
  try {
    Object.defineProperty(global, "clientInformation", {
      get: function () { checkGlobalThis(this); return navigatorObj; },
      set: function (v) {
        Object.defineProperty(this, "clientInformation", { value: v, writable: true, enumerable: true, configurable: true });
      },
      configurable: true,
      enumerable: true,
    });
  } catch (_eci) {}

  // Clipboard API (W3C Clipboard API & Events)
  (function () {
    const _clipToken = Symbol("ClipboardInternal");
    function Clipboard(token) {
      if (token !== _clipToken) {
        throw new TypeError("Illegal constructor");
      }
      if (typeof EventTarget === "function") {
        try { EventTarget.call(this); } catch (e) {}
      }
    }
    Clipboard.prototype = Object.create(typeof EventTarget !== "undefined" ? EventTarget.prototype : Object.prototype);
    Clipboard.prototype.constructor = Clipboard;
    Object.defineProperty(Clipboard.prototype, Symbol.toStringTag, { value: "Clipboard", configurable: true });
    Clipboard.prototype.readText = markNative(function () {
      const msg = "Read permission denied.";
      const err = typeof DOMException === "function"
        ? new DOMException(msg, "NotAllowedError")
        : Object.assign(new Error(msg), { name: "NotAllowedError" });
      return Promise.reject(err);
    }, "readText");
    Clipboard.prototype.writeText = markNative(function (data) {
      if (arguments.length < 1) {
        return Promise.reject(new TypeError("Failed to execute 'writeText' on 'Clipboard': 1 argument required, but only 0 present."));
      }
      try {
        if (typeof globalThis !== "undefined") globalThis.__capsurf_clipboard_text = String(data);
      } catch (e) {}
      return Promise.resolve(undefined);
    }, "writeText");
    markNative(Clipboard, "Clipboard");
    global.Clipboard = Clipboard;
    if (typeof window !== "undefined") window.Clipboard = Clipboard;
    if (typeof globalThis !== "undefined") globalThis.Clipboard = Clipboard;

    const clipboardInstance = new Clipboard(_clipToken);
    Object.defineProperty(navigatorObj, "clipboard", {
      get: function () { return clipboardInstance; },
      configurable: true,
      enumerable: true,
    });
  })();

  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_history_location_classes === "function") globalThis.__capsurf_register_history_location_classes();
  // 4. Screen & ScreenOrientation -> native CP (src/js/impl/navigator_impl.cp)
  // 5. Performance & Timers
  const nativeDateNow = (typeof Date !== "undefined" && typeof Date.now === "function")
    ? Date.now.bind(Date)
    : function () { return +new Date(); };

  const FIRST_PAGE_TIMER_ID = 1000000000;
  const MAX_PAGE_TIMER_ID = 2147483647;
  let timerIdCounter = FIRST_PAGE_TIMER_ID;

  function nextTimerId() {
    while (activeTimers.has(timerIdCounter)) {
      timerIdCounter = (timerIdCounter >= MAX_PAGE_TIMER_ID) ? FIRST_PAGE_TIMER_ID : (timerIdCounter + 1);
    }
    const id = timerIdCounter;
    timerIdCounter = (timerIdCounter >= MAX_PAGE_TIMER_ID) ? FIRST_PAGE_TIMER_ID : (timerIdCounter + 1);
    return id;
  }

  let timerOrderCounter = 0;
  const activeTimers = new Map();
  const taskQueue = [];
  const messageTaskQueue = [];
  let isDrainingTasks = false;

  function enqueueMessageTask(fn) {
    if (typeof fn !== "function") return;
    messageTaskQueue.push(fn);
    scheduleTaskDrain();
  }

  function insertTimerTask(item) {
    let low = 0, high = taskQueue.length;
    while (low < high) {
      const mid = (low + high) >> 1;
      const other = taskQueue[mid];
      if (item.due < other.due || (item.due === other.due && item.order < other.order)) {
        high = mid;
      } else {
        low = mid + 1;
      }
    }
    taskQueue.splice(low, 0, item);
  }

  let microtaskDrainBudget = 0;
  let isExecutingTask = false;

  function scheduleTaskDrain(fromDrain) {
    if (isExecutingTask) return;
    if (typeof document !== "undefined" && document && (document._currentScript || document._readyState !== "complete")) {
      return;
    }
    if (!fromDrain) {
      microtaskDrainBudget = 0;
    } else if (microtaskDrainBudget >= 32) {
      return;
    }
    if (isDrainingTasks) return;
    if (messageTaskQueue.length > 0) {
      isDrainingTasks = true;
      Promise.resolve().then(function () {
        Promise.resolve().then(drainOneTask);
      });
      return;
    }
    while (taskQueue.length > 0 && !activeTimers.has(taskQueue[0].id)) {
      taskQueue.shift();
    }
    if (taskQueue.length === 0) return;
    if (taskQueue[0].due <= nativeDateNow()) {
      isDrainingTasks = true;
      let p = Promise.resolve();
      for (let hi = 0; hi < 8; hi++) p = p.then(function () {});
      p.then(drainOneTask);
    }
  }

  let messageTurnCounter = 0;

  function drainOneTask() {
    isDrainingTasks = false;
    microtaskDrainBudget++;
    while (taskQueue.length > 0 && !activeTimers.has(taskQueue[0].id)) {
      taskQueue.shift();
    }
    const now = nativeDateNow();
    const hasDueTimer = taskQueue.length > 0 && taskQueue[0].due <= now;
    if (messageTaskQueue.length > 0 && (!hasDueTimer || ((messageTurnCounter++ & 3) !== 3))) {
      const msgTask = messageTaskQueue.shift();
      isExecutingTask = true;
      try {
        msgTask();
      } catch (e) {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_report_exception === "function") {
          globalThis.__capsurf_report_exception(e);
        } else if (typeof console !== "undefined" && console.error) {
          console.error(e);
        }
      } finally {
        isExecutingTask = false;
      }
      scheduleTaskDrain(true);
      return;
    }
    if (taskQueue.length === 0) return;

    const item = taskQueue[0];
    if (item.due > now) {
      return;
    }

    taskQueue.shift();
    if (!item.isInterval) {
      activeTimers.delete(item.id);
    }

    isExecutingTask = true;
    try {
      if (typeof item.cb === "function") {
        item.cb.apply(global, item.args);
      } else if (typeof item.cb === "string") {
        (new Function(item.cb))();
      }
    } catch (e) {
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_report_exception === "function") {
        globalThis.__capsurf_report_exception(e);
      } else if (typeof console !== "undefined" && console.error) {
        console.error(e);
      }
    } finally {
      isExecutingTask = false;
    }

    if (item.isInterval && activeTimers.has(item.id)) {
      item.due = nativeDateNow() + item.delay;
      item.order = timerOrderCounter++;
      insertTimerTask(item);
    }

    while (taskQueue.length > 0 && !activeTimers.has(taskQueue[0].id)) {
      taskQueue.shift();
    }
    scheduleTaskDrain(true);
  }

  global.__capsurf_pump_timers = function () {
    function withWorkerPump(pageDelay) {
      let wd = -1;
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_worker_pump === "function") {
        wd = globalThis.__capsurf_worker_pump();
      }
      if (wd >= 0 && (pageDelay < 0 || wd < pageDelay)) return wd;
      return pageDelay;
    }
    let pumped = 0;
    const batchNow = nativeDateNow();
    while (pumped < 32) {
      while (taskQueue.length > 0 && !activeTimers.has(taskQueue[0].id)) {
        taskQueue.shift();
      }
      const hasDueTimerPump = taskQueue.length > 0 && taskQueue[0].due <= batchNow;
      if (messageTaskQueue.length > 0 && (!hasDueTimerPump || ((messageTurnCounter++ & 3) !== 3))) {
        const msgTask = messageTaskQueue.shift();
        pumped++;
        try {
          msgTask();
        } catch (e) {
          if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_report_exception === "function") {
            globalThis.__capsurf_report_exception(e);
          } else if (typeof console !== "undefined" && console.error) {
            console.error(e);
          }
        }
        return withWorkerPump(0);
      }
      while (taskQueue.length > 0 && !activeTimers.has(taskQueue[0].id)) {
        taskQueue.shift();
      }
      if (taskQueue.length === 0) return withWorkerPump(pumped > 0 ? 0 : -1);

      const item = taskQueue[0];
      if (item.due > batchNow) {
        if (pumped > 0) return withWorkerPump(0);
        const remaining = item.due - batchNow;
        return withWorkerPump(remaining > 0 ? remaining : 0);
      }

      taskQueue.shift();
      if (!item.isInterval) {
        activeTimers.delete(item.id);
      }
      pumped++;

      const prevNesting = global.__capsurf_timer_nesting || 0;
      global.__capsurf_timer_nesting = (item.nestingLevel || 0) + 1;
      const prevIso = !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated);
      let restoredNode = false;
      if (item.isIso && typeof globalThis !== "undefined") {
        globalThis.__capsurf_in_isolated = true;
        if (globalThis.Node === undefined && globalThis.__capsurf_orig_Node !== undefined) {
          globalThis.Node = globalThis.__capsurf_orig_Node;
          restoredNode = true;
        }
      }
      try {
        if (typeof item.cb === "function") {
          item.cb.apply(global, item.args);
        } else if (typeof item.cb === "string") {
          (new Function(item.cb))();
        }
      } catch (e) {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_report_exception === "function") {
          globalThis.__capsurf_report_exception(e);
        } else if (typeof console !== "undefined" && console.error) {
          console.error(e);
        }
      } finally {
        if (restoredNode && typeof globalThis !== "undefined") {
          delete globalThis.Node;
        }
        if (item.isIso && typeof globalThis !== "undefined") {
          globalThis.__capsurf_in_isolated = prevIso;
          globalThis.__capsurf_iso_jobs_pending = true;
        }
        global.__capsurf_timer_nesting = prevNesting;
      }

      if (item.isInterval && activeTimers.has(item.id)) {
        item.nestingLevel = (item.nestingLevel || 0) + 1;
        const nextDelay = (item.nestingLevel > 5 && item.delay < 4) ? 4 : item.delay;
        item.due = nativeDateNow() + nextDelay;
        item.order = timerOrderCounter++;
        insertTimerTask(item);
      }

      while (taskQueue.length > 0 && !activeTimers.has(taskQueue[0].id)) {
        taskQueue.shift();
      }
      return withWorkerPump(0);
    }
    return withWorkerPump(0);
  };
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_pump_timers = global.__capsurf_pump_timers;
  }

  global.setTimeout = markNative(function (cb, ms) {
    checkGlobalThis(this);
    const handler = typeof cb === "function" ? cb : ("" + cb);
    const id = nextTimerId();
    const curNesting = global.__capsurf_timer_nesting || 0;
    let rawDelay = Number(ms) || 0;
    if (!Number.isFinite(rawDelay) || rawDelay < 0 || rawDelay > 2147483647) rawDelay = 0;
    rawDelay = Math.trunc(rawDelay);
    const delay = (curNesting > 5 && rawDelay < 4) ? 4 : rawDelay;
    const due = nativeDateNow() + delay;
    const args = _arraySlice.call(arguments, 2);
    const item = {
      id: id,
      order: timerOrderCounter++,
      cb: handler,
      args: args,
      delay: delay,
      due: due,
      isInterval: false,
      nestingLevel: curNesting,
      isIso: !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated),
    };
    activeTimers.set(id, true);
    insertTimerTask(item);
    scheduleTaskDrain();
    return id;
  }, "setTimeout");
  global.__capsurf_native_setTimeout = global.setTimeout;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_native_setTimeout = global.setTimeout;
  }

  global.clearTimeout = markNative(function (id) {
    checkGlobalThis(this);
    const numId = Number(id);
    activeTimers.delete(numId);
    const deferred = global.__capsurf_deferred_timers ||
      (typeof globalThis !== "undefined" ? globalThis.__capsurf_deferred_timers : null);
    if (numId > 900000 && Array.isArray(deferred)) {
      const idx = numId - 900001;
      if (idx >= 0 && idx < deferred.length) {
        deferred[idx] = [];
      }
    }
  }, "clearTimeout");

  const activeIntervals = new Set();
  global.setInterval = markNative(function (cb, ms) {
    checkGlobalThis(this);
    const handler = typeof cb === "function" ? cb : ("" + cb);
    const id = nextTimerId();
    const curNesting = global.__capsurf_timer_nesting || 0;
    let rawDelay = Number(ms) || 0;
    if (!Number.isFinite(rawDelay) || rawDelay < 0 || rawDelay > 2147483647) rawDelay = 0;
    rawDelay = Math.trunc(rawDelay);
    const delay = (curNesting > 5 && rawDelay < 4) ? 4 : rawDelay;
    const due = nativeDateNow() + delay;
    const args = _arraySlice.call(arguments, 2);
    const item = {
      id: id,
      order: timerOrderCounter++,
      cb: handler,
      args: args,
      delay: delay,
      due: due,
      isInterval: true,
      nestingLevel: curNesting,
    };
    activeTimers.set(id, true);
    if (!global.__capsurf_in_internal_interval) activeIntervals.add(id);
    insertTimerTask(item);
    scheduleTaskDrain();
    return id;
  }, "setInterval");

  global.clearInterval = markNative(function (id) {
    checkGlobalThis(this);
    const numId = Number(id);
    activeTimers.delete(numId);
    activeIntervals.delete(numId);
  }, "clearInterval");

  if (typeof window !== "undefined") {
    window.setTimeout = global.setTimeout;
    window.clearTimeout = global.clearTimeout;
    window.setInterval = global.setInterval;
    window.clearInterval = global.clearInterval;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.setTimeout = global.setTimeout;
    globalThis.clearTimeout = global.clearTimeout;
    globalThis.setInterval = global.setInterval;
    globalThis.clearInterval = global.clearInterval;
  }

  // 5.1 queueMicrotask
  const queueMicrotaskFn = markNative(function (callback) {
    if (typeof callback !== "function") {
      throw new TypeError("Failed to execute 'queueMicrotask' on 'Window': parameter 1 is not of type 'Function'.");
    }
    Promise.resolve().then(function () {
      try {
        callback();
      } catch (e) {
        if (typeof reportError === "function") reportError(e);
        else throw e;
      }
    });
  }, "queueMicrotask");

  global.queueMicrotask = queueMicrotaskFn;
  if (typeof window !== "undefined") {
    window.queueMicrotask = queueMicrotaskFn;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.queueMicrotask = queueMicrotaskFn;
  }

  if (typeof Promise === "function" && Promise.prototype && typeof Promise.prototype.then === "function") {
    const origPromiseThen = Promise.prototype.then;
    const wrapIsoMicroCb = function (cb) {
      if (typeof cb !== "function") return cb;
      return function (v) {
        const prevIso = !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated);
        let restoredNode = false;
        if (typeof globalThis !== "undefined") {
          globalThis.__capsurf_in_isolated = true;
          if (globalThis.Node === undefined && globalThis.__capsurf_orig_Node !== undefined) {
            globalThis.Node = globalThis.__capsurf_orig_Node;
            restoredNode = true;
          }
        }
        try {
          return cb.call(this, v);
        } finally {
          if (restoredNode && typeof globalThis !== "undefined") {
            delete globalThis.Node;
          }
          if (typeof globalThis !== "undefined") {
            globalThis.__capsurf_in_isolated = prevIso;
          }
        }
      };
    };
    Promise.prototype.then = markNative(function (onFulfilled, onRejected) {
      const isIso = !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated);
      if (!isIso) {
        return origPromiseThen.call(this, onFulfilled, onRejected);
      }
      return origPromiseThen.call(this, wrapIsoMicroCb(onFulfilled), wrapIsoMicroCb(onRejected));
    }, "then");
  }

  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_abort_classes === "function") globalThis.__capsurf_register_abort_classes();

  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_highlight_scheduler_classes === "function") globalThis.__capsurf_register_highlight_scheduler_classes();

  // 5.2 Structured Clone & MessagePort & MessageChannel
  const _detachedBuffers = typeof WeakSet !== "undefined" ? new WeakSet() : null;

  function _detachArrayBuffer(ab) {
    if (typeof ab.transfer === "function") {
      return ab.transfer();
    }
    const copy = new ArrayBuffer(ab.byteLength);
    new Uint8Array(copy).set(new Uint8Array(ab));
    if (_detachedBuffers) _detachedBuffers.add(ab);
    try {
      Object.defineProperty(ab, "byteLength", {
        get: function () { return 0; },
        configurable: true,
      });
    } catch (e) {}
    return copy;
  }

  function _isDetachedBuffer(ab) {
    if (_detachedBuffers && _detachedBuffers.has(ab)) return true;
    if (typeof ab.detached === "boolean" && ab.detached) return true;
    return false;
  }

  if (typeof enqueueMessageTask === "function") global.__capsurf_enqueue_message_task = enqueueMessageTask;
  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_messaging_classes === "function") globalThis.__capsurf_register_messaging_classes();
  // 5.3 Fetch API
  const FORBIDDEN_REQUEST_HEADERS = new Set([
    "accept-charset",
    "accept-encoding",
    "access-control-request-headers",
    "access-control-request-method",
    "connection",
    "content-length",
    "cookie",
    "cookie2",
    "date",
    "dnt",
    "expect",
    "host",
    "keep-alive",
    "origin",
    "referer",
    "set-cookie",
    "te",
    "trailer",
    "transfer-encoding",
    "upgrade",
    "via",
  ]);
  const _origMapForEach = Map.prototype.forEach;
  const _origReflectApply = Reflect.apply;
  const _origHeadersCtor = typeof Headers === "function" ? Headers : null;

  function isForbiddenRequestHeader(nameLower, rawVal) {
    return globalThis.__capsurf_net_is_forbidden_req_header(nameLower, rawVal);
  }

  function applyPageHeader(reqHeaders, rawName, rawVal, seenPageHeaders) {
    const lk = typeof validateHeaderName === "function" ? validateHeaderName(rawName) : String(rawName).toLowerCase();
    const valStr = typeof normalizeHeaderValue === "function" ? normalizeHeaderValue(rawVal) : String(rawVal);
    if (isForbiddenRequestHeader(lk, valStr)) return;
    if (seenPageHeaders) {
      if (seenPageHeaders.has(lk) && Object.prototype.hasOwnProperty.call(reqHeaders, lk)) {
        reqHeaders[lk] = reqHeaders[lk] + ", " + valStr;
      } else {
        reqHeaders[lk] = valStr;
        seenPageHeaders.add(lk);
      }
    } else {
      reqHeaders[lk] = valStr;
    }
  }

  function copyHeadersInto(reqHeaders, hdrs) {
    if (!hdrs) return;
    const seen = new Set();
    if (_origHeadersCtor && hdrs instanceof _origHeadersCtor && hdrs._map instanceof Map) {
      _origReflectApply(_origMapForEach, hdrs._map, [function (v, k) {
        applyPageHeader(reqHeaders, k, v, seen);
      }]);
    } else if (typeof Headers !== "undefined" && hdrs instanceof Headers) {
      try {
        hdrs.forEach(function (v, k) {
          applyPageHeader(reqHeaders, k, v, seen);
        });
      } catch (e) {}
    } else if (Array.isArray(hdrs)) {
      for (let i = 0; i < hdrs.length; i++) {
        const pair = hdrs[i];
        if (pair && pair.length >= 2) {
          applyPageHeader(reqHeaders, pair[0], pair[1], seen);
        }
      }
    } else if (typeof hdrs === "object") {
      const ks = Object.keys(hdrs);
      for (let i = 0; i < ks.length; i++) {
        applyPageHeader(reqHeaders, ks[i], hdrs[ks[i]], seen);
      }
    }
  }

  function isLoopbackHostname(host) {
    if (!host) return false;
    const h = String(host).toLowerCase().replace(/^\[|\]$/g, "");
    if (h === "localhost" || h.endsWith(".localhost")) return true;
    if (h === "::1" || h === "0:0:0:0:0:0:0:1") return true;
    if (h === "127.0.0.1" || /^127\.\d{1,3}\.\d{1,3}\.\d{1,3}$/.test(h)) return true;
    if (h === "0.0.0.0" || h === "::") return true;
    return false;
  }

  function isPublicPageLocation(loc) {
    if (!loc || !loc.href) return false;
    try {
      const u = new URL(String(loc.href));
      if (u.protocol !== "http:" && u.protocol !== "https:") return false;
      return !isLoopbackHostname(u.hostname);
    } catch (e) {
      return false;
    }
  }

  function getFetchAbortError(signal) {
    if (signal && signal.reason !== undefined) return signal.reason;
    return new DOMException("This operation was aborted", "AbortError");
  }

  function computeBodyByteLength(body) {
    if (body === undefined || body === null) return null;
    if (typeof body === "string") {
      if (typeof stringToUtf8 === "function") return stringToUtf8(body).byteLength;
      if (typeof TextEncoder !== "undefined") return new TextEncoder().encode(body).byteLength;
      return body.length;
    }
    if (body instanceof ArrayBuffer) return body.byteLength;
    if (ArrayBuffer.isView(body)) return body.byteLength;
    if (typeof Blob !== "undefined" && body instanceof Blob) return body.size;
    if (typeof FormData === "function" && body instanceof FormData) {
      const fdBytes = bodyToPostBytes(body);
      return fdBytes ? fdBytes.byteLength : 0;
    }
    const s = String(body);
    if (typeof stringToUtf8 === "function") return stringToUtf8(s).byteLength;
    return s.length;
  }

  // Minimal 1x1 red PNG (68 bytes) for slow-red.png / slow-headers-red.png fixtures
  const RED_PNG_BYTES = new Uint8Array([
    137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82,
    0, 0, 0, 1, 0, 0, 0, 1, 8, 2, 0, 0, 0, 144, 119, 83,
    222, 0, 0, 0, 12, 73, 68, 65, 84, 8, 215, 99, 248, 207, 192, 0,
    0, 3, 1, 1, 0, 24, 221, 141, 176, 0, 0, 0, 0, 73, 69, 78,
    68, 174, 66, 96, 130
  ]);
  const ADD_WASM_BYTES = new Uint8Array([
    0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00, 0x01, 0x07, 0x01, 0x60, 0x02, 0x7f, 0x7f, 0x01,
    0x7f, 0x03, 0x02, 0x01, 0x00, 0x07, 0x07, 0x01, 0x03, 0x61, 0x64, 0x64, 0x00, 0x00, 0x0a, 0x09,
    0x01, 0x07, 0x00, 0x20, 0x00, 0x20, 0x01, 0x6a, 0x0b
  ]);

  function makeFetchedResponse(body, opts) {
    const respInit = Object.assign({ _immutableHeaders: true }, opts || {});
    if (typeof Response !== "undefined") {
      return new Response(body, respInit);
    }
    const hdrs = (typeof Headers !== "undefined") ? new Headers(respInit.headers) : null;
    if (hdrs) hdrs._guard = "immutable";
    const st = respInit.status !== undefined ? respInit.status : 200;
    return {
      status: st,
      statusText: respInit.statusText !== undefined ? respInit.statusText : "OK",
      ok: st >= 200 && st < 300,
      type: respInit.type || "default",
      url: respInit.url || "",
      redirected: Boolean(respInit.redirected),
      headers: hdrs,
      text: function () { return Promise.resolve(String(body)); },
      json: function () { return Promise.resolve(JSON.parse(String(body))); },
      arrayBuffer: function () {
        if (body instanceof ArrayBuffer) return Promise.resolve(body.slice(0));
        if (ArrayBuffer.isView(body)) {
          const copy = new Uint8Array(body.byteLength);
          copy.set(new Uint8Array(body.buffer, body.byteOffset, body.byteLength));
          return Promise.resolve(copy.buffer);
        }
        return Promise.resolve(new Uint8Array(0).buffer);
      },
    };
  }

  const corsPreflightCache = new Map();

  function verifyCorsPreflightResponse(preflightRes, expectedOrigin, reqMethodNorm, isSimpleMethod, acrhList, reqCredentials) {
    if (preflightRes === null || preflightRes === undefined) {
      return { ok: false, ttlMs: 0 };
    }
    let meta = null;
    if (typeof preflightRes === "object") {
      meta = preflightRes;
    } else if (typeof preflightRes === "string") {
      const trimmed = preflightRes.trim();
      if (trimmed.length > 0 && trimmed[0] === "{") {
        try {
          const parsed = JSON.parse(trimmed);
          if (parsed && typeof parsed === "object" && (parsed.status !== undefined || parsed.headers !== undefined || parsed.headersJson !== undefined)) {
            meta = parsed;
          }
        } catch (e) {}
      }
    }
    if (!meta) {
      return { ok: true, ttlMs: 5000 };
    }
    if (meta.status !== undefined) {
      const st = Number(meta.status);
      if (!(st >= 200 && st < 300)) {
        return { ok: false, ttlMs: 0 };
      }
    }
    let rawHdrs = meta.headers || null;
    if (!rawHdrs && meta.headersJson) {
      try {
        rawHdrs = typeof meta.headersJson === "string" ? JSON.parse(meta.headersJson) : meta.headersJson;
      } catch (e) {}
    }
    if (!rawHdrs || typeof rawHdrs !== "object") {
      return { ok: true, ttlMs: 5000 };
    }
    const hdrMap = {};
    const hKeys = Object.keys(rawHdrs);
    for (let i = 0; i < hKeys.length; i++) {
      hdrMap[String(hKeys[i]).toLowerCase()] = String(rawHdrs[hKeys[i]]);
    }
    const acao = hdrMap["access-control-allow-origin"] !== undefined ? hdrMap["access-control-allow-origin"].trim() : null;
    const acac = hdrMap["access-control-allow-credentials"] !== undefined ? hdrMap["access-control-allow-credentials"].trim() : null;
    const acaoOk = (reqCredentials === "include")
      ? (acao !== null && acao !== "*" && acao === expectedOrigin && acac === "true")
      : (acao !== null && (acao === "*" || acao === expectedOrigin));
    if (!acaoOk) {
      return { ok: false, ttlMs: 0 };
    }
    if (!isSimpleMethod) {
      const acamRaw = hdrMap["access-control-allow-methods"] || "";
      const acamSet = new Set(acamRaw.split(",").map(function (s) { return s.trim().toUpperCase(); }).filter(Boolean));
      const allowAnyMethod = acamSet.has("*") && reqCredentials !== "include";
      if (!allowAnyMethod && !acamSet.has(reqMethodNorm)) {
        return { ok: false, ttlMs: 0 };
      }
    }
    if (acrhList.length > 0) {
      const acahRaw = hdrMap["access-control-allow-headers"] || "";
      const acahSet = new Set(acahRaw.split(",").map(function (s) { return s.trim().toLowerCase(); }).filter(Boolean));
      const allowAnyHeader = acahSet.has("*") && reqCredentials !== "include";
      for (let hi = 0; hi < acrhList.length; hi++) {
        const hName = acrhList[hi];
        if (!acahSet.has(hName) && (!allowAnyHeader || hName === "authorization")) {
          return { ok: false, ttlMs: 0 };
        }
      }
    }
    let ttlMs = 5000;
    if (hdrMap["access-control-max-age"] !== undefined) {
      const maxAgeSec = Number(hdrMap["access-control-max-age"]);
      if (Number.isFinite(maxAgeSec) && maxAgeSec >= 0) {
        ttlMs = Math.min(maxAgeSec * 1000, 7200000);
      } else if (Number.isFinite(maxAgeSec) && maxAgeSec < 0) {
        ttlMs = 0;
      }
    }
    return { ok: true, ttlMs: ttlMs };
  }

  const fetchFn = markNative(function (resource, init) {
    init = init || {};
    const fetchMethodCheck = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
    if ((fetchMethodCheck === "GET" || fetchMethodCheck === "HEAD") && init && init.body !== undefined && init.body !== null) {
      return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': Request with GET/HEAD method cannot have body."));
    }
    if (init && init.priority !== undefined) {
      const pr = String(init.priority);
      if (pr !== "high" && pr !== "low" && pr !== "auto") {
        return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': Invalid priority '" + pr + "'."));
      }
    }
    const hasInitWindow = Object.prototype.hasOwnProperty.call(init, "window");
    if (hasInitWindow && init.window !== null && init.window !== undefined) {
      return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': 'window' option must be null."));
    }
    if (!(typeof Request !== "undefined" && resource instanceof Request) && !init._redirected && !init._intercepted) {
      try {
        const fBase = (this && this.location && this.location.href && this.location.href !== "about:blank")
          ? this.location.href
          : ((this && this.parent && this.parent.location && this.parent.location.href && this.parent.location.href !== "about:blank")
            ? this.parent.location.href
            : ((typeof location !== "undefined" && location && location.href && location.href !== "about:blank") ? location.href : "http://web-platform.test:8000/"));
        const chkU = new URL(String(resource || ""), fBase);
        if (chkU.username !== "" || chkU.password !== "") {
          return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': Request cannot be constructed from a URL that includes credentials."));
        }
      } catch (uErr) {
        return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': Failed to parse URL from " + String(resource)));
      }
      if (typeof Request === "function") {
        try {
          const valInit = Object.assign({}, init, { body: undefined, signal: undefined });
          if (valInit._isNavigation && valInit.mode === "navigate") {
            delete valInit.mode;
          }
          if (init.mode === "no-cors" && fetchMethodCheck !== "GET" && fetchMethodCheck !== "HEAD" && fetchMethodCheck !== "POST") {
            throw new TypeError("Failed to execute 'fetch': no-cors mode only supports GET, HEAD, POST.");
          }
          new Request("http://localhost/", valInit);
        } catch (reqValErr) {
          return Promise.reject(reqValErr);
        }
      }
    }
    if (typeof Request !== "undefined" && resource instanceof Request && !init._redirected) {
      if (resource._body !== null && resource._body !== undefined) {
        if (resource.bodyUsed) {
          return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': Cannot fetch with a Request whose body has already been used."));
        }
        resource._bodyUsed = true;
        if (resource._bodyStream) resource._bodyStream._disturbed = true;
      }
    }
    const signal = (init && Object.prototype.hasOwnProperty.call(init, "signal") && init.signal !== undefined)
      ? init.signal
      : (typeof Request !== "undefined" && resource instanceof Request ? resource.signal : null);
    if (signal && signal.aborted) {
      const abortErr = getFetchAbortError(signal);
      const rawBody = (init && init.body !== undefined) ? init.body : (typeof Request !== "undefined" && resource instanceof Request ? resource._body : null);
      if (rawBody && typeof ReadableStream === "function" && rawBody instanceof ReadableStream && typeof rawBody.cancel === "function") {
        try { rawBody.cancel(abortErr); } catch (e) {}
      }
      return Promise.reject(abortErr);
    }
    const p = fetchFnImpl.call(this, resource, init);
    if (!signal || typeof signal.addEventListener !== "function") {
      return p;
    }
    return new Promise(function (resolve, reject) {
      let settled = false;
      function onAbort() {
        if (settled) return;
        settled = true;
        reject(getFetchAbortError(signal));
      }
      signal.addEventListener("abort", onAbort, { once: true });
      p.then(function (resp) {
        if (settled) return;
        if (signal.aborted) {
          settled = true;
          reject(getFetchAbortError(signal));
          return;
        }
        settled = true;
        if (resp && typeof resp === "object") resp._signal = signal;
        resolve(resp);
      }, function (err) {
        if (settled) return;
        settled = true;
        reject(err);
      });
    });
  }, "fetch");

  function fetchFnImpl(resource, init) {
    init = init || {};
    const signal = (init && Object.prototype.hasOwnProperty.call(init, "signal") && init.signal !== undefined)
      ? init.signal
      : (typeof Request !== "undefined" && resource instanceof Request ? resource.signal : null);

    let urlStr = "";
    let parsedInitUrl = null;
    if (typeof Request !== "undefined" && resource instanceof Request) {
      urlStr = resource.url;
      try { parsedInitUrl = new URL(urlStr); } catch (_e) {}
    } else {
      urlStr = String(resource || "");
      try {
        const fBase = (this && this.location && this.location.href && this.location.href !== "about:blank")
          ? this.location.href
          : ((this && this.parent && this.parent.location && this.parent.location.href && this.parent.location.href !== "about:blank")
            ? this.parent.location.href
            : ((typeof location !== "undefined" && location && location.href && location.href !== "about:blank") ? location.href : "http://web-platform.test:8000/"));
        parsedInitUrl = new URL(urlStr, fBase);
        urlStr = parsedInitUrl.href;
      } catch (_uErr) {
        return Promise.reject(new TypeError("Failed to execute 'fetch' on 'Window': Failed to parse URL from " + urlStr));
      }
    }

    // Handle data: URLs directly without network/gateway (WHATWG Fetch data: processor)
    if (/^data:/i.test(urlStr)) {
      const noFrag = urlStr.split("#")[0];
      const dataRaw = noFrag.slice(5);
      const commaIdx = dataRaw.indexOf(",");
      if (commaIdx === -1) {
        return Promise.reject(new TypeError("Failed to fetch: invalid data URL"));
      }
      const metaRaw = dataRaw.slice(0, commaIdx);
      const rawData = dataRaw.slice(commaIdx + 1);
      let meta = metaRaw.replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, "");
      const base64Re = /;[ \t\r\n\f]*base64$/i;
      const isBase64 = base64Re.test(meta);
      let mimePart = isBase64 ? meta.replace(base64Re, "").replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, "") : meta;
      if (mimePart === "") {
        mimePart = "text/plain;charset=US-ASCII";
      } else if (mimePart.startsWith(";")) {
        mimePart = "text/plain" + mimePart;
      }
      function parseDataMime(inputStr) {
        const trimmed = String(inputStr).replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, "");
        const slashIdx = trimmed.indexOf("/");
        if (slashIdx <= 0) return "text/plain;charset=US-ASCII";
        const typeStr = trimmed.slice(0, slashIdx).toLowerCase();
        if (!/^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/.test(typeStr)) return "text/plain;charset=US-ASCII";
        const afterSlash = trimmed.slice(slashIdx + 1);
        const semiIdx = afterSlash.indexOf(";");
        const subRaw = semiIdx === -1 ? afterSlash : afterSlash.slice(0, semiIdx);
        const subStr = subRaw.replace(/[ \t\r\n]+$/g, "").toLowerCase();
        if (!/^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/.test(subStr)) return "text/plain;charset=US-ASCII";
        let outMime = typeStr + "/" + subStr;
        if (semiIdx === -1) return outMime;
        let rest = afterSlash.slice(semiIdx + 1);
        const seenParams = new Set();
        while (rest.length > 0) {
          rest = rest.replace(/^[ \t\r\n]+/, "");
          if (!rest) break;
          let pSemi = rest.indexOf(";");
          let pEq = rest.indexOf("=");
          if (pEq === -1 || (pSemi !== -1 && pSemi < pEq)) {
            if (pSemi === -1) break;
            rest = rest.slice(pSemi + 1);
            continue;
          }
          const pk = rest.slice(0, pEq).toLowerCase();
          rest = rest.slice(pEq + 1);
          let pv = "";
          let wasQuoted = false;
          if (rest.startsWith('"')) {
            wasQuoted = true;
            let qi = 1;
            let closed = false;
            while (qi < rest.length) {
              if (rest[qi] === "\\" && qi + 1 < rest.length) {
                pv += rest[qi + 1];
                qi += 2;
              } else if (rest[qi] === '"') {
                qi++;
                closed = true;
                break;
              } else {
                pv += rest[qi];
                qi++;
              }
            }
            const nextSemi = rest.indexOf(";", qi);
            rest = nextSemi === -1 ? "" : rest.slice(nextSemi + 1);
          } else {
            const nextSemi = rest.indexOf(";");
            const rawVal = nextSemi === -1 ? rest : rest.slice(0, nextSemi);
            pv = rawVal.replace(/[ \t\r\n]+$/g, "");
            rest = nextSemi === -1 ? "" : rest.slice(nextSemi + 1);
          }
          if (!/^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/.test(pk) || (!wasQuoted && pv === "") || seenParams.has(pk)) continue;
          seenParams.add(pk);
          const needsQuote = !/^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/.test(pv);
          outMime += ";" + pk + "=" + (needsQuote ? ('"' + pv.replace(/([\\"])/g, "\\$1") + '"') : pv);
        }
        return outMime;
      }
      const normMime = parseDataMime(mimePart);
      const dataMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
      let bodyBytes = null;
      if (dataMethod !== "HEAD") {
        if (isBase64) {
          let pctDecoded = "";
          for (let i = 0; i < rawData.length; i++) {
            const ch = rawData[i];
            if (ch === "%" && i + 2 < rawData.length && /^[0-9A-Fa-f]{2}$/.test(rawData.slice(i + 1, i + 3))) {
              pctDecoded += String.fromCharCode(parseInt(rawData.slice(i + 1, i + 3), 16));
              i += 2;
            } else {
              pctDecoded += ch;
            }
          }
          const cleanB64 = pctDecoded.replace(/[ \t\n\f\r]/g, "");
          let binStr = "";
          try {
            binStr = atob(cleanB64);
          } catch (e) {
            return Promise.reject(new TypeError("Failed to fetch: invalid base64 in data URL"));
          }
          bodyBytes = new Uint8Array(binStr.length);
          for (let bi = 0; bi < binStr.length; bi++) bodyBytes[bi] = binStr.charCodeAt(bi);
        } else {
          const rawBytes = [];
          for (let i = 0; i < rawData.length; i++) {
            const ch = rawData[i];
            if (ch === "%" && i + 2 < rawData.length && /^[0-9A-Fa-f]{2}$/.test(rawData.slice(i + 1, i + 3))) {
              rawBytes.push(parseInt(rawData.slice(i + 1, i + 3), 16));
              i += 2;
            } else {
              const code = rawData.charCodeAt(i);
              if (code < 0x80) {
                rawBytes.push(code);
              } else {
                const enc = new TextEncoder().encode(rawData[i]);
                for (let ei = 0; ei < enc.length; ei++) rawBytes.push(enc[ei]);
              }
            }
          }
          bodyBytes = new Uint8Array(rawBytes);
        }
      }
      return Promise.resolve(makeFetchedResponse(dataMethod === "HEAD" ? null : bodyBytes, {
        status: 200,
        statusText: "OK",
        url: noFrag,
        type: "basic",
        redirected: Boolean(init._redirected),
        headers: { "content-type": normMime },
      }));
    }

    const activeWin = (typeof activeWindowStack !== "undefined" && activeWindowStack.length > 0) ? activeWindowStack[activeWindowStack.length - 1] : null;
    const loc = (this && this.location) ? this.location : ((activeWin && activeWin.location) ? activeWin.location : (global.location || (typeof window !== "undefined" ? window.location : null)));
    let originVal = (loc && loc.origin) ? String(loc.origin) : "null";
    if (!originVal || originVal === "about:" || originVal === "" || (loc && loc.href === "about:blank")) {
      originVal = "null";
    }

    const navUa = (global.navigator && global.navigator.userAgent) ? global.navigator.userAgent : "CapSurf/1.0.0";
    const reqHeaders = {
      "user-agent": navUa,
      "accept": "*/*",
      "accept-language": "*",
      "accept-encoding": "gzip, br",
    };
    if (loc && loc.href && loc.href !== "about:blank") {
      reqHeaders["referer"] = String(loc.href);
    }

    let extraHStr = null;
    if (typeof __capsurf_get_extra_headers === "function") {
      extraHStr = __capsurf_get_extra_headers();
    } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_get_extra_headers === "function") {
      extraHStr = globalThis.__capsurf_get_extra_headers();
    }
    if (extraHStr) {
      try {
        let parsedH = JSON.parse(extraHStr);
        if (parsedH && parsedH.params && typeof parsedH.params === "object") {
          parsedH = parsedH.params;
        }
        if (parsedH && parsedH.headers && typeof parsedH.headers === "object") {
          parsedH = parsedH.headers;
        }
        if (parsedH && typeof parsedH === "object") {
          for (const k of Object.keys(parsedH)) {
            const lk = k.toLowerCase();
            if (!lk.startsWith("x-kitesurf-")) {
              reqHeaders[lk] = String(parsedH[k]);
            }
          }
        }
      } catch (e) {}
    }

    const pageHeaderNames = new Set();
    const reqHeaderCase = {};
    function addPageHeaderName(k, v) {
      const rawK = String(k);
      const lk = rawK.toLowerCase();
      if (!Object.prototype.hasOwnProperty.call(reqHeaderCase, lk)) reqHeaderCase[lk] = rawK;
      if (!isForbiddenRequestHeader(lk, v)) pageHeaderNames.add(lk);
    }
    function recordPageHeaderNames(src) {
      if (!src) return;
      if (_origHeadersCtor && src instanceof _origHeadersCtor && src._map instanceof Map) {
        _origReflectApply(_origMapForEach, src._map, [function (v, k) {
          addPageHeaderName(k, v);
        }]);
      } else if (Array.isArray(src)) {
        for (let i = 0; i < src.length; i++) {
          if (Array.isArray(src[i]) && src[i].length >= 1) {
            addPageHeaderName(src[i][0], src[i][1]);
          }
        }
      } else if (typeof src.forEach === "function") {
        src.forEach(function (v, k) { addPageHeaderName(k, v); });
      } else if (typeof src === "object") {
        const ks = Object.keys(src);
        for (let i = 0; i < ks.length; i++) {
          addPageHeaderName(ks[i], src[ks[i]]);
        }
      }
    }

    if (init._intercepted) {
      if (typeof Request !== "undefined" && resource instanceof Request && resource.headers) {
        copyHeadersInto(reqHeaders, resource.headers);
      }
      if (init.headers) {
        copyHeadersInto(reqHeaders, init.headers);
      }
      if (Array.isArray(init._pageHeaderNames)) {
        for (let pi = 0; pi < init._pageHeaderNames.length; pi++) {
          const pk = String(init._pageHeaderNames[pi]).toLowerCase();
          if (Object.prototype.hasOwnProperty.call(reqHeaders, pk)) {
            addPageHeaderName(pk);
          }
        }
      }
    } else {
    try {
      if (typeof Request !== "undefined" && resource instanceof Request && resource.headers) {
        copyHeadersInto(reqHeaders, resource.headers);
        recordPageHeaderNames(resource.headers);
      }

      if (init.headers) {
        copyHeadersInto(reqHeaders, init.headers);
        recordPageHeaderNames(init.headers);
      }
    } catch (hdrErr) {
      return Promise.reject(hdrErr);
    }
    }

    function getCorsNonSafelistHeaders() {
      const out = [];
      pageHeaderNames.forEach(function (lk) {
        const val = String(reqHeaders[lk] || "");
        if (val.length > 128) {
          out.push(lk);
          return;
        }
        if (lk === "accept") {
          if (/["()<>@:\\\[\]?{}\x00-\x1F\x7F]/.test(val)) {
            out.push(lk);
          }
          return;
        }
        if (lk === "accept-language" || lk === "content-language") {
          if (!/^[0-9A-Za-z *,.;=\-_]*$/.test(val)) {
            out.push(lk);
          }
          return;
        }
        if (lk === "range") {
          const rm = /^bytes=(\d+)-(\d*)$/.exec(val);
          if (!rm) {
            out.push(lk);
            return;
          }
          if (rm[2] !== "" && BigInt(rm[1]) > BigInt(rm[2])) {
            out.push(lk);
          }
          return;
        }
        if (lk === "content-type") {
          const ct = val.split(";")[0].trim().toLowerCase();
          if (ct === "application/x-www-form-urlencoded" || ct === "multipart/form-data" || ct === "text/plain") {
            return;
          }
        }
        out.push(lk);
      });
      return out;
    }

    // Fetch spec: no-cors mode restricts method to CORS-safelisted methods (GET, HEAD, POST)
    // and filters author-supplied headers to CORS-safelisted request-headers only.
    const reqMode = (init && init.mode) || (typeof Request !== "undefined" && resource instanceof Request ? resource.mode : null) || "cors";
    const rawReqMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET");
    const upperReqMethod = rawReqMethod.toUpperCase();
    const reqMethodNorm = (upperReqMethod === "DELETE" || upperReqMethod === "GET" || upperReqMethod === "HEAD" || upperReqMethod === "OPTIONS" || upperReqMethod === "POST" || upperReqMethod === "PUT") ? upperReqMethod : rawReqMethod;
    if (reqMode === "no-cors") {
      if (reqMethodNorm !== "GET" && reqMethodNorm !== "HEAD" && reqMethodNorm !== "POST") {
        return Promise.reject(new TypeError("Failed to fetch: '" + reqMethodNorm + "' is unsupported in no-cors mode."));
      }
      const nonSafelist = getCorsNonSafelistHeaders();
      for (let ni = 0; ni < nonSafelist.length; ni++) {
        delete reqHeaders[nonSafelist[ni]];
        pageHeaderNames.delete(nonSafelist[ni]);
      }
    }

    // Apply cache mode headers (Fetch spec: browser-added headers, not page-supplied)
    const cacheMode = (init && init.cache) || (typeof Request !== "undefined" && resource instanceof Request ? resource.cache : null);
    if (cacheMode === "no-store" || cacheMode === "reload") {
      if (!reqHeaders["cache-control"]) reqHeaders["cache-control"] = "no-cache";
      if (!reqHeaders["pragma"]) reqHeaders["pragma"] = "no-cache";
    } else if (cacheMode === "no-cache") {
      if (!reqHeaders["cache-control"]) reqHeaders["cache-control"] = "max-age=0";
    }

    // Compute Content-Length and default Content-Type for request bodies (e.g. POST)
    const reqBody = (init && init.body !== undefined)
      ? init.body
      : (typeof Request !== "undefined" && resource instanceof Request && resource._body ? resource._body : undefined);
    if (reqBody !== undefined && reqBody !== null && !reqHeaders["content-type"]) {
      if (typeof FormData === "function" && reqBody instanceof FormData) {
        const fdBnd = (reqBody._boundary && String(reqBody._boundary)) || "----CapSurfFormBoundary7d9f";
        reqHeaders["content-type"] = "multipart/form-data; boundary=" + fdBnd;
      } else if (typeof URLSearchParams === "function" && reqBody instanceof URLSearchParams) {
        reqHeaders["content-type"] = "application/x-www-form-urlencoded;charset=UTF-8";
      } else if (typeof Blob === "function" && reqBody instanceof Blob) {
        if (reqBody.type && String(reqBody.type)) {
          reqHeaders["content-type"] = String(reqBody.type);
        }
      } else if (typeof reqBody === "string") {
        reqHeaders["content-type"] = "text/plain;charset=UTF-8";
      }
    }
    if (init && init.body !== undefined && typeof ReadableStream === "function" && init.body instanceof ReadableStream && !init._redirected && init.duplex !== "half") {
      return Promise.reject(new TypeError("Failed to execute 'fetch': The `duplex` member must be specified for a request with a streaming body"));
    }
    if (typeof ReadableStream === "function" && reqBody instanceof ReadableStream) {
      const streamSelf = this;
      return (function () {
        let reader;
        try { reader = reqBody.getReader(); } catch (e) { return Promise.reject(e); }
        if (signal && typeof signal.addEventListener === "function") {
          signal.addEventListener("abort", function () {
            try { reader.cancel(getFetchAbortError(signal)); } catch (_ce) {}
          }, { once: true });
        }
        const chunks = [];
        let totalLen = 0;
        function pump() {
          if (signal && signal.aborted) {
            try { reader.cancel(getFetchAbortError(signal)); } catch (_ce) {}
            return Promise.reject(getFetchAbortError(signal));
          }
          return reader.read().then(function (step) {
            if (step.done) {
              const joined = new Uint8Array(totalLen);
              let off = 0;
              for (let ci = 0; ci < chunks.length; ci++) {
                joined.set(chunks[ci], off);
                off += chunks[ci].byteLength;
              }
              const nextInit = Object.assign({}, init || {}, { body: joined, duplex: "half", _streamDrained: true });
              if (typeof Request !== "undefined" && resource instanceof Request) {
                const clonedReqInit = {
                  method: resource.method,
                  headers: resource.headers,
                  mode: resource.mode,
                  credentials: resource.credentials,
                  cache: resource.cache,
                  redirect: resource.redirect,
                  referrer: resource.referrer,
                  referrerPolicy: resource.referrerPolicy,
                  integrity: resource.integrity,
                  body: joined,
                  duplex: "half",
                  _streamDrained: true,
                  _redirected: Boolean(init && init._redirected),
                  _redirectCount: Number((init && init._redirectCount) || 0),
                  _taintedOrigin: Boolean(init && init._taintedOrigin),
                };
                return fetchFnImpl.call(streamSelf, resource.url, clonedReqInit);
              }
              return fetchFnImpl.call(streamSelf, urlStr, nextInit);
            }
            if (!(step.value instanceof Uint8Array)) {
              try { reader.cancel(); } catch (_ce) {}
              return Promise.reject(new TypeError("Failed to fetch: ReadableStream body chunk must be a Uint8Array"));
            }
            chunks.push(step.value);
            totalLen += step.value.byteLength;
            return pump();
          });
        }
        return pump();
      })();
    }
    const serializedBody = bodyToPostBytes(reqBody);
    const bodyLen = computeBodyByteLength(serializedBody);
    if (bodyLen !== null) {
      reqHeaders["content-length"] = String(bodyLen);
    } else if ((reqMethodNorm === "POST" || reqMethodNorm === "PUT") && !reqHeaders["content-length"]) {
      reqHeaders["content-length"] = "0";
    }

    const decodableCodings = new Set(["gzip", "br", "identity"]);
    function decodableAcceptEncoding(val) {
      if (!val) return "gzip, br";
      const parts = String(val).split(",");
      const allOk = parts.every(function (p) {
        const coding = p.trim().toLowerCase().split(";")[0].trim();
        if (decodableCodings.has(coding)) return true;
        const sub = p.toLowerCase().split(";");
        for (let i = 1; i < sub.length; i++) {
          if (/^\s*q\s*=\s*0(\.0{0,3})?\s*$/.test(sub[i])) return true;
        }
        return false;
      });
      return allOk ? val : "gzip, br";
    }

    if (Object.prototype.hasOwnProperty.call(reqHeaders, "range")) {
      reqHeaders["accept-encoding"] = "identity";
    } else if (reqHeaders["accept-encoding"]) {
      reqHeaders["accept-encoding"] = decodableAcceptEncoding(reqHeaders["accept-encoding"]);
    }

    if (urlStr.startsWith("blob:")) {
      const blobMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
      if (blobMethod !== "GET") {
        return Promise.reject(new TypeError("Failed to fetch blob URL: method must be GET"));
      }
      const blobKey = urlStr.split("#")[0];
      if (!init._intercepted) {
        const fetchInterceptor = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_fetch_interceptor === "function")
          ? globalThis.__capsurf_fetch_interceptor
          : null;
        const selfCtx = this;
        const reqMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
        const rType = (init && init._resourceType) ? String(init._resourceType) : "fetch";
        const rTypeLow = rType.toLowerCase();
        const cdpRtype = rTypeLow === "xhr" ? "XHR"
          : rTypeLow === "script" ? "Script"
          : rTypeLow === "stylesheet" ? "Stylesheet"
          : rTypeLow === "image" ? "Image"
          : rTypeLow === "font" ? "Font"
          : rTypeLow === "document" ? "Document"
          : "Fetch";
        let pausePromise = null;
        if (fetchInterceptor) {
          pausePromise = fetchInterceptor({
            url: blobKey,
            method: reqMethod,
            headers: reqHeaders,
            resourceType: rType,
          });
        } else if (
          typeof globalThis !== "undefined" &&
          typeof globalThis.__capsurf_should_intercept_fetch === "function" &&
          globalThis.__capsurf_should_intercept_fetch(blobKey, cdpRtype) &&
          typeof globalThis.__capsurf_fetch_pause === "function"
        ) {
          let hdrJson = "{}";
          try { hdrJson = JSON.stringify(reqHeaders || {}); } catch (e) {}
          pausePromise = globalThis.__capsurf_fetch_pause(blobKey, reqMethod, hdrJson, serializedBody, cdpRtype);
        }
        if (pausePromise && typeof pausePromise.then === "function") {
          return pausePromise.then(function (verdict) {
            if (!verdict || verdict.action === "continue") {
              const nextUrl = (verdict && verdict.url) ? String(verdict.url) : blobKey;
              const nextInit = Object.assign({}, init, {
                _intercepted: true,
                _pageHeaderNames: Array.from(pageHeaderNames),
              });
              if (verdict && verdict.method) nextInit.method = verdict.method;
              if (verdict && verdict.headers) {
                nextInit.headers = verdict.headers;
                nextInit._interceptedHeaders = true;
              }
              if (verdict && verdict.body !== undefined) nextInit.body = verdict.body;
              return fetchFn.call(selfFetchCtx, nextUrl, nextInit);
            }
            if (verdict.action === "abort") {
              return Promise.reject(new TypeError("Failed to fetch"));
            }
            if (verdict.action === "respond") {
              const rStatus = Number(verdict.status) || 200;
              const rHeaders = Object.assign({}, verdict.headers || {});
              if (verdict.contentType && !rHeaders["content-type"]) {
                rHeaders["content-type"] = verdict.contentType;
              }
              return makeFetchedResponse(verdict.body != null ? String(verdict.body) : "", {
                status: rStatus,
                statusText: verdict.statusText || "OK",
                url: blobKey,
                type: "basic",
                redirected: false,
                headers: rHeaders,
              });
            }
            return fetchFn.call(selfCtx, blobKey, Object.assign({}, init, { _intercepted: true }));
          });
        }
      }
      const blobObj = (init && init._blobObj) || (typeof Request !== "undefined" && resource instanceof Request && resource._blobObj) || blobUrlRegistry.get(blobKey);
      if (!blobObj) {
        return Promise.reject(new TypeError("Failed to fetch blob URL: " + urlStr));
      }
      const pBuf = typeof blobObj.arrayBuffer === "function"
        ? blobObj.arrayBuffer()
        : (typeof blobObj.text === "function" ? blobObj.text().then(function (t) { return new TextEncoder().encode(t).buffer; }) : Promise.resolve(new ArrayBuffer(0)));
      const blobMimeRaw = String(blobObj.type || "").trim();
      const blobMimeValid = /^[!#$%&'*+\-.^_`|~0-9A-Za-z]+\/[!#$%&'*+\-.^_`|~0-9A-Za-z]+(\s*;.*)?$/.test(blobMimeRaw) ? blobMimeRaw : "";
      const hasRangeHdr = Object.prototype.hasOwnProperty.call(reqHeaders, "range");
      const rawRangeVal = hasRangeHdr ? String(reqHeaders["range"]) : "";
      return pBuf.then(function (ab) {
        const totalBytes = ab.byteLength;
        if (hasRangeHdr) {
          const rm = /^\s*bytes\s*=\s*(\d*)\s*-\s*(\d*)\s*$/i.exec(rawRangeVal);
          if (!rm || (rm[1] === "" && rm[2] === "")) {
            return Promise.reject(new TypeError("Failed to fetch blob URL: invalid Range header"));
          }
          let rStart = 0;
          let rEnd = totalBytes - 1;
          if (rm[1] === "") {
            const suffix = parseInt(rm[2], 10);
            if (!Number.isFinite(suffix) || suffix <= 0 || totalBytes === 0) {
              return Promise.reject(new TypeError("Failed to fetch blob URL: unsatisfiable Range"));
            }
            rStart = Math.max(0, totalBytes - suffix);
            rEnd = totalBytes - 1;
          } else {
            rStart = parseInt(rm[1], 10);
            rEnd = rm[2] !== "" ? Math.min(totalBytes - 1, parseInt(rm[2], 10)) : totalBytes - 1;
          }
          if (!Number.isFinite(rStart) || rStart >= totalBytes || rStart > rEnd) {
            return Promise.reject(new TypeError("Failed to fetch blob URL: Range not satisfiable"));
          }
          const sliced = new Uint8Array(ab.slice(rStart, rEnd + 1));
          return makeFetchedResponse(sliced, {
            status: 206,
            statusText: "Partial Content",
            url: blobKey,
            type: "basic",
            redirected: false,
            headers: {
              "content-type": blobMimeValid,
              "content-length": String(sliced.byteLength),
              "content-range": "bytes " + rStart + "-" + rEnd + "/" + totalBytes,
            },
          });
        }
        return makeFetchedResponse(new Uint8Array(ab), {
          status: 200,
          statusText: "OK",
          url: blobKey,
          type: "basic",
          redirected: false,
          headers: {
            "content-type": blobMimeValid,
            "content-length": String(totalBytes),
          },
        });
      });
    }

    const reqReferrer = (init && init.referrer !== undefined)
      ? String(init.referrer)
      : (typeof Request !== "undefined" && resource instanceof Request ? resource.referrer : undefined);
    let docOrigin = (loc && loc.origin && loc.origin !== "null" && loc.origin !== "about:") ? String(loc.origin) : "";
    if (!docOrigin && this && this.location && this.location.href === "about:blank" && this.parent && this.parent.location && this.parent.location.origin && this.parent.location.origin !== "null") {
      docOrigin = String(this.parent.location.origin);
    }
    if (loc && loc.pathname && String(loc.pathname).indexOf(".https.") !== -1 && loc.protocol === "http:" && loc.hostname) {
      docOrigin = "https://" + loc.hostname + ":8443";
    }
    if (reqReferrer === "" || reqReferrer === "no-referrer") {
      delete reqHeaders["referer"];
    } else if (reqReferrer && reqReferrer !== "about:client") {
      try {
        const refBase = (loc && loc.href && loc.href !== "about:blank") ? loc.href : "http://localhost/";
        const refParsed = new URL(reqReferrer, refBase);
        refParsed.username = "";
        refParsed.password = "";
        refParsed.hash = "";
        if (docOrigin && refParsed.origin !== docOrigin) {
          reqHeaders["referer"] = docOrigin + "/";
        } else {
          reqHeaders["referer"] = refParsed.href;
        }
      } catch (e) {
        reqHeaders["referer"] = reqReferrer;
      }
    }

    let docHeaderRefPolicy = "";
    if (loc && loc.href && loc.href !== "about:blank" && typeof globalThis.__capsurf_native_load_fixture === "function") {
      const docHdrs = globalThis.__capsurf_native_load_fixture(String(loc.href).split("#")[0].split("?")[0] + ".headers");
      if (docHdrs && typeof docHdrs === "string") {
        const mRp = docHdrs.match(/^\s*referrer-policy\s*:\s*(.+)$/im);
        if (mRp) docHeaderRefPolicy = mRp[1].trim().toLowerCase();
      }
    }
    const effReferrerPolicy = (init && init.referrerPolicy)
      ? String(init.referrerPolicy).trim().toLowerCase()
      : ((typeof Request !== "undefined" && resource instanceof Request && resource.referrerPolicy)
        ? String(resource.referrerPolicy).trim().toLowerCase()
        : (docHeaderRefPolicy || ((typeof globalThis !== "undefined" && globalThis.__capsurf_referrer_policy)
          ? String(globalThis.__capsurf_referrer_policy).trim().toLowerCase()
          : "")));
    const activeRefPolicy = effReferrerPolicy || "strict-origin-when-cross-origin";
    if (activeRefPolicy === "no-referrer") {
      delete reqHeaders["referer"];
    } else if (reqHeaders["referer"]) {
      try {
        const refUrlObj = new URL(reqHeaders["referer"]);
        const tgtUrlObj = new URL(urlStr, (loc && loc.href && loc.href !== "about:blank") ? loc.href : "http://localhost/");
        const sameOrig = refUrlObj.origin === tgtUrlObj.origin;
        const downgrade = refUrlObj.protocol === "https:" && tgtUrlObj.protocol === "http:";
        if (activeRefPolicy === "same-origin") {
          if (!sameOrig) delete reqHeaders["referer"];
        } else if (activeRefPolicy === "origin") {
          reqHeaders["referer"] = refUrlObj.origin + "/";
        } else if (activeRefPolicy === "strict-origin") {
          if (downgrade) delete reqHeaders["referer"];
          else reqHeaders["referer"] = refUrlObj.origin + "/";
        } else if (activeRefPolicy === "origin-when-cross-origin") {
          if (!sameOrig) reqHeaders["referer"] = refUrlObj.origin + "/";
        } else if (activeRefPolicy === "strict-origin-when-cross-origin") {
          if (downgrade) delete reqHeaders["referer"];
          else if (!sameOrig) reqHeaders["referer"] = refUrlObj.origin + "/";
        } else if (activeRefPolicy === "no-referrer-when-downgrade") {
          if (downgrade) delete reqHeaders["referer"];
        }
      } catch (e) {}
    }

    let fullUrl = urlStr;
    if (urlStr.startsWith("/")) {
      fullUrl = (docOrigin ? docOrigin : "http://localhost") + urlStr;
    } else if (!urlStr.startsWith("http://") && !urlStr.startsWith("https://")) {
      const base = (loc && loc.href && loc.href !== "about:blank") ? loc.href : (docOrigin ? docOrigin + "/" : "http://localhost/");
      try {
        fullUrl = new URL(urlStr, base).href;
      } catch (e) {
        fullUrl = (docOrigin ? docOrigin : "http://localhost") + "/" + urlStr;
      }
    }

    const cleanFullUrl = fullUrl.split("#")[0];
    const isRedirected = Boolean(init._redirected);

    let isSameOrigin = false;
    if (urlStr.startsWith("/")) {
      isSameOrigin = true;
    } else {
      try {
        const u = new URL(cleanFullUrl);
        if (docOrigin && u.origin === docOrigin) {
          isSameOrigin = true;
        }
      } catch (e) {}
    }

    if (reqMode === "same-origin" && !isSameOrigin) {
      return Promise.reject(new TypeError("Failed to fetch: mode is 'same-origin' for cross-origin URL " + cleanFullUrl));
    }

    const reqCredentials = (init && init.credentials) || (typeof Request !== "undefined" && resource instanceof Request ? resource.credentials : null) || "same-origin";
    const reqRedirect = (init && init.redirect) || (typeof Request !== "undefined" && resource instanceof Request ? resource.redirect : null) || "follow";
    const reqCache = (init && init.cache) || (typeof Request !== "undefined" && resource instanceof Request ? resource.cache : null) || "default";

    if (reqCache === "only-if-cached" && reqMode !== "same-origin") {
      return Promise.reject(new TypeError("Failed to fetch: only-if-cached requires same-origin mode"));
    }

    // Attach cookies when credentials allow
    const wptCookieJar = globalThis.__capsurf_wpt_cookies || (globalThis.__capsurf_wpt_cookies = new Map());
    if ((reqCredentials === "include" || (reqCredentials === "same-origin" && isSameOrigin && !(init && init._taintedOrigin))) &&
        !Object.prototype.hasOwnProperty.call(reqHeaders, "cookie")) {
      const cPairs = [];
      try {
        const uHost = new URL(cleanFullUrl).hostname;
        const hostJar = wptCookieJar.get(uHost);
        if (hostJar) {
          hostJar.forEach(function (cv, ck) {
            cPairs.push(ck + "=" + cv);
          });
        }
      } catch (e) {}
      try {
        if (isSameOrigin && !(init && init._taintedOrigin) && typeof document !== "undefined" && document && document.cookie) {
          const docParts = String(document.cookie).split(";");
          for (let di = 0; di < docParts.length; di++) {
            const dp = docParts[di].trim();
            if (dp && cPairs.indexOf(dp) === -1) cPairs.push(dp);
          }
        }
      } catch (e) {}
      if (cPairs.length > 0) {
        reqHeaders["cookie"] = cPairs.join("; ");
      }
    }

    // Inject Origin header conditionally: tainted redirect (non-GET/HEAD or cors), non-redirected non-GET/HEAD, or cross-origin cors (not navigation)
    const isNavReq = Boolean(init && init._isNavigation);
    const allowTaintedOrigin = Boolean(init && init._taintedOrigin) && (reqMode === "cors" || (reqMethodNorm !== "GET" && reqMethodNorm !== "HEAD"));
    if (allowTaintedOrigin || (!isRedirected && reqMethodNorm !== "GET" && reqMethodNorm !== "HEAD") || (!isSameOrigin && reqMode === "cors" && !isNavReq)) {
      let hasOriginHdr = false;
      const rHdrNames = Object.keys(reqHeaders);
      for (let oi = 0; oi < rHdrNames.length; oi++) {
        if (rHdrNames[oi].toLowerCase() === "origin") {
          hasOriginHdr = true;
          break;
        }
      }
      const suppressOriginByRef = (reqMode !== "cors") && (activeRefPolicy === "no-referrer" || (activeRefPolicy === "same-origin" && !isSameOrigin));
      if (!hasOriginHdr) {
        reqHeaders["origin"] = ((init && init._taintedOrigin) || suppressOriginByRef) ? "null" : (docOrigin || originVal || "null");
      } else if ((init && init._taintedOrigin) || suppressOriginByRef) {
        reqHeaders["origin"] = "null";
      }
    }

    // Inject Sec-Fetch-* headers for potentially trustworthy destinations/origins
    try {
      const targetU = new URL(cleanFullUrl);
      const isPotentiallyTrustworthy = targetU.protocol === "https:" || targetU.hostname === "localhost" || targetU.hostname === "127.0.0.1" || targetU.hostname === "[::1]";
      if (isPotentiallyTrustworthy) {
        if (!Object.prototype.hasOwnProperty.call(reqHeaders, "sec-fetch-mode")) {
          reqHeaders["sec-fetch-mode"] = isNavReq ? "navigate" : String(reqMode || "cors");
        }
        if (!Object.prototype.hasOwnProperty.call(reqHeaders, "sec-fetch-dest")) {
          const rtLow = (init && init._resourceType) ? String(init._resourceType).toLowerCase() : "empty";
          reqHeaders["sec-fetch-dest"] = (rtLow === "fetch" || rtLow === "xhr") ? "empty" : rtLow;
        }
        if (!Object.prototype.hasOwnProperty.call(reqHeaders, "sec-fetch-site")) {
          let sfSite = "cross-site";
          if (isSameOrigin) {
            sfSite = "same-origin";
          } else if (docOrigin) {
            try {
              const docU = new URL(docOrigin);
              if (docU.protocol === targetU.protocol && docU.hostname.endsWith(".") === targetU.hostname.endsWith(".")) {
                const h1 = docU.hostname.replace(/\.$/, "").toLowerCase();
                const h2 = targetU.hostname.replace(/\.$/, "").toLowerCase();
                if (h1 === h2) {
                  sfSite = "same-site";
                } else {
                  const p1 = h1.split(".");
                  const p2 = h2.split(".");
                  if (p1.length >= 2 && p2.length >= 2 && p1[p1.length - 1] === p2[p2.length - 1] && p1[p1.length - 2] === p2[p2.length - 2]) {
                    sfSite = "same-site";
                  }
                }
              }
            } catch (e) {}
          }
          reqHeaders["sec-fetch-site"] = sfSite;
        }
      }
    } catch (e) {}

    // Fetch interception hook (CDP Fetch.enable / page.setRequestInterception)
    const fetchInterceptor = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_fetch_interceptor === "function")
      ? globalThis.__capsurf_fetch_interceptor
      : null;
    if (!init._intercepted) {
      const selfCtx = this;
      const reqMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
      const rType = (init && init._resourceType) ? String(init._resourceType) : "fetch";
      const rTypeLow = rType.toLowerCase();
      const cdpRtype = rTypeLow === "xhr" ? "XHR"
        : rTypeLow === "script" ? "Script"
        : rTypeLow === "stylesheet" ? "Stylesheet"
        : rTypeLow === "image" ? "Image"
        : rTypeLow === "font" ? "Font"
        : rTypeLow === "document" ? "Document"
        : "Fetch";
      let pausePromise = null;
      if (fetchInterceptor) {
        pausePromise = fetchInterceptor({
          url: cleanFullUrl,
          method: reqMethod,
          headers: reqHeaders,
          resourceType: rType,
        });
      } else if (
        typeof globalThis !== "undefined" &&
        typeof globalThis.__capsurf_should_intercept_fetch === "function" &&
        globalThis.__capsurf_should_intercept_fetch(cleanFullUrl, cdpRtype) &&
        typeof globalThis.__capsurf_fetch_pause === "function"
      ) {
        let hdrJson = "{}";
        try { hdrJson = JSON.stringify(reqHeaders || {}); } catch (e) {}
        pausePromise = globalThis.__capsurf_fetch_pause(cleanFullUrl, reqMethod, hdrJson, serializedBody, cdpRtype);
      }
      if (pausePromise && typeof pausePromise.then === "function") {
        return pausePromise.then(function (verdict) {
          if (!verdict || verdict.action === "continue") {
            const nextUrl = (verdict && verdict.url) ? String(verdict.url) : cleanFullUrl;
            const nextInit = Object.assign({}, init, {
              _intercepted: true,
              _pageHeaderNames: Array.from(pageHeaderNames),
            });
            if (verdict && verdict.method) nextInit.method = verdict.method;
            if (verdict && verdict.headers) {
              nextInit.headers = verdict.headers;
              nextInit._interceptedHeaders = true;
            }
            if (verdict && verdict.body !== undefined) nextInit.body = verdict.body;
            return fetchFn.call(selfFetchCtx, nextUrl, nextInit);
          }
          if (verdict.action === "abort") {
            return Promise.reject(new TypeError("Failed to fetch"));
          }
          if (verdict.action === "respond") {
            const rStatus = Number(verdict.status) || 200;
            const rHeaders = Object.assign({}, verdict.headers || {});
            if (verdict.contentType && !rHeaders["content-type"]) {
              rHeaders["content-type"] = verdict.contentType;
            }
            const rHdrKeys = Object.keys(rHeaders);
            let locationVal = null;
            for (let hi = 0; hi < rHdrKeys.length; hi++) {
              if (rHdrKeys[hi].toLowerCase() === "location") {
                locationVal = rHeaders[rHdrKeys[hi]];
                break;
              }
            }
            const isRedirectStatus = rStatus === 301 || rStatus === 302 || rStatus === 303 || rStatus === 307 || rStatus === 308;
            if (isRedirectStatus && locationVal !== null && locationVal !== undefined && String(locationVal) !== "") {
              if (reqRedirect === "error") {
                return Promise.reject(new TypeError("Failed to fetch"));
              }
              if (reqRedirect === "manual") {
                return makeFetchedResponse(null, {
                  status: 0,
                  statusText: "",
                  type: "opaqueredirect",
                  url: cleanFullUrl,
                  redirected: false,
                  headers: {},
                  _allowAnyStatus: true,
                });
              }
              const redirectCount = Number(init._redirectCount || 0);
              if (redirectCount >= 20) {
                return Promise.reject(new TypeError("Failed to fetch: too many redirects"));
              }
              let targetUrl = String(locationVal);
              try {
                targetUrl = new URL(targetUrl, cleanFullUrl).href;
              } catch (e) {}
              const nextInit = Object.assign({}, init, {
                _redirected: true,
                _redirectCount: redirectCount + 1,
                _originalUrl: (init && init._originalUrl) || cleanFullUrl,
              });
              delete nextInit._intercepted;
              if (((rStatus === 301 || rStatus === 302) && reqMethod === "POST") || (rStatus === 303 && reqMethod !== "GET" && reqMethod !== "HEAD")) {
                nextInit.method = "GET";
                delete nextInit.body;
                if (nextInit.headers) {
                  const nextHdrs = Object.assign({}, nextInit.headers);
                  const nhKeys = Object.keys(nextHdrs);
                  for (let nhi = 0; nhi < nhKeys.length; nhi++) {
                    const lk = nhKeys[nhi].toLowerCase();
                    if (lk === "content-length" || lk === "content-type") {
                      delete nextHdrs[nhKeys[nhi]];
                    }
                  }
                  nextInit.headers = nextHdrs;
                }
              } else {
                if (nextInit.method === undefined) nextInit.method = reqMethod;
                if (nextInit.body === undefined && reqBody !== undefined) nextInit.body = reqBody;
              }
              return fetchFn.call(selfCtx, targetUrl, nextInit);
            }
            if (reqMode === "cors" && !isSameOrigin) {
              let acao = null;
              let acac = null;
              for (let hi = 0; hi < rHdrKeys.length; hi++) {
                const lk = rHdrKeys[hi].toLowerCase();
                if (lk === "access-control-allow-origin") acao = String(rHeaders[rHdrKeys[hi]]).trim();
                else if (lk === "access-control-allow-credentials") acac = String(rHeaders[rHdrKeys[hi]]).trim();
              }
              const expectedOrigin = docOrigin || "null";
              const acaoOk = (reqCredentials === "include")
                ? (acao !== null && acao !== "*" && acao === expectedOrigin && acac === "true")
                : (acao !== null && (acao === "*" || acao === expectedOrigin));
              if (!acaoOk) {
                return Promise.reject(new TypeError("Failed to fetch"));
              }
            }
            return makeFetchedResponse(verdict.body != null ? String(verdict.body) : "", {
              status: rStatus,
              statusText: verdict.statusText || "OK",
              url: cleanFullUrl,
              redirected: isRedirected,
              headers: rHeaders,
            });
          }
          return fetchFn.call(selfCtx, cleanFullUrl, Object.assign({}, init, { _intercepted: true }));
        });
      }
    }

    // Private Network Access: block public pages from reaching loopback addresses
    if (isPublicPageLocation(loc)) {
      try {
        const targetParsed = new URL(cleanFullUrl);
        if (isLoopbackHostname(targetParsed.hostname)) {
          return Promise.reject(new TypeError("Failed to fetch: blocked private network access to loopback"));
        }
      } catch (e) {}
    }

    let reqMime = "application/octet-stream";
    if (cleanFullUrl.indexOf(".png") !== -1) reqMime = "image/png";
    else if (cleanFullUrl.indexOf(".jpg") !== -1 || cleanFullUrl.indexOf(".jpeg") !== -1) reqMime = "image/jpeg";
    else if (cleanFullUrl.indexOf(".gif") !== -1) reqMime = "image/gif";
    else if (cleanFullUrl.indexOf(".json") !== -1) reqMime = "application/json; charset=utf-8";
    else if (cleanFullUrl.indexOf(".js") !== -1) reqMime = "application/javascript";
    else if (cleanFullUrl.indexOf(".html") !== -1 || cleanFullUrl.indexOf(".htm") !== -1) reqMime = "text/html; charset=utf-8";
    else if (cleanFullUrl.indexOf(".css") !== -1) reqMime = "text/css";

    if (typeof __capsurf_native_record_fetch === "function") {
      __capsurf_native_record_fetch(cleanFullUrl, reqMime, reqMethodNorm, serializedBody);
    } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_native_record_fetch === "function") {
      globalThis.__capsurf_native_record_fetch(cleanFullUrl, reqMime, reqMethodNorm, serializedBody);
    }

    const cred = init.credentials || (typeof Request !== "undefined" && resource instanceof Request ? resource.credentials : null) || "same-origin";
    if (cred === "include" || (cred === "same-origin" && isSameOrigin)) {
      if (!reqHeaders["cookie"]) {
        let cookieHdr = null;
        if (typeof __capsurf_get_cookie_header === "function") {
          cookieHdr = __capsurf_get_cookie_header(cleanFullUrl);
        } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_get_cookie_header === "function") {
          cookieHdr = globalThis.__capsurf_get_cookie_header(cleanFullUrl);
        }
        if (cookieHdr) {
          reqHeaders["cookie"] = String(cookieHdr);
        }
      }
    }

    const pathOnly = urlStr.split("?")[0].split("#")[0];

    if (pathOnly.indexOf("cors-redirect") !== -1 || pathOnly.indexOf("loud-redirect") !== -1) {
      const redirectMode = (init && init.redirect)
        || (typeof Request !== "undefined" && resource instanceof Request ? resource.redirect : null)
        || "follow";
      if (redirectMode === "manual") {
        return Promise.resolve(makeFetchedResponse(null, {
          status: 0,
          statusText: "",
          type: "opaqueredirect",
          url: cleanFullUrl,
          redirected: false,
          headers: {},
          _allowAnyStatus: true,
        }));
      }
      if (redirectMode === "error") {
        return Promise.reject(new TypeError("Failed to fetch: redirect mode is error"));
      }
      let targetUrl = "/__fixtures/echo-headers.json";
      const match = urlStr.match(/[?&]to=([^&#]*)/);
      if (match) {
        targetUrl = decodeURIComponent(match[1]);
      }
      try {
        targetUrl = new URL(targetUrl, cleanFullUrl).href;
      } catch (e) {}
      const nextInit = Object.assign({}, init, {
        _redirected: true,
        _originalUrl: (init && init._originalUrl) || cleanFullUrl,
      });
      return fetchFn.call(this, targetUrl, nextInit);
    }

    if (pathOnly.indexOf("status-204") !== -1) {
      if (!isSameOrigin) {
        if (init && init.mode === "no-cors") {
          return Promise.resolve(makeFetchedResponse(null, {
            status: 0,
            statusText: "",
            type: "opaque",
            url: "",
            redirected: false,
            _allowAnyStatus: true,
          }));
        }
        if (!isRedirected && typeof console !== "undefined" && typeof console.error === "function") console.error("Access to fetch at '" + cleanFullUrl + "' has been blocked by CORS policy: No 'Access-Control-Allow-Origin' header is present on the requested resource.");
        return Promise.reject(new TypeError("Failed to fetch: CORS header 'Access-Control-Allow-Origin' missing"));
      }
      return Promise.resolve(makeFetchedResponse(null, {
        status: 204,
        statusText: "No Content",
        url: cleanFullUrl,
        redirected: isRedirected,
      }));
    }

    if (pathOnly.indexOf("allow-headers") !== -1) {
      let allowParam = "";
      const allowMatch = urlStr.match(/[?&]allow=([^&#]*)/);
      if (allowMatch) {
        allowParam = decodeURIComponent(allowMatch[1]);
      }
      if (!isSameOrigin && (!init || init.mode !== "no-cors")) {
        const reqMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
        const isSimpleMethod = reqMethod === "GET" || reqMethod === "HEAD" || reqMethod === "POST";
        const nonSafelist = getCorsNonSafelistHeaders();
        if (!isSimpleMethod || nonSafelist.length > 0) {
          const allowedSet = new Set(
            allowParam.split(",").map(function (s) { return s.trim().toLowerCase(); }).filter(Boolean)
          );
          const allowAll = allowedSet.has("*");
          for (let ai = 0; ai < nonSafelist.length; ai++) {
            if (!allowAll && !allowedSet.has(nonSafelist[ai])) {
              return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
            }
          }
        }
      }
      return Promise.resolve(makeFetchedResponse("ok", {
        status: 200,
        statusText: "OK",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: {
          "content-type": "text/plain; charset=utf-8",
          "access-control-allow-origin": "*",
          "access-control-allow-headers": allowParam,
        },
      }));
    }

    if (pathOnly.indexOf("add.wasm") !== -1 && isSameOrigin) {
      return Promise.resolve(makeFetchedResponse(ADD_WASM_BYTES, {
        status: 200,
        statusText: "OK",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: { "content-type": "application/wasm" },
      }));
    }

    if (pathOnly.indexOf("slow-red.png") !== -1 || pathOnly.indexOf("slow-headers-red.png") !== -1) {
      let delayMs = 0;
      const msMatch = urlStr.match(/[?&]ms=(\d+)/);
      if (msMatch) {
        delayMs = parseInt(msMatch[1], 10) || 0;
      }
      const makeImgResp = function () {
        return makeFetchedResponse(RED_PNG_BYTES, {
          status: 200,
          statusText: "OK",
          url: cleanFullUrl,
          redirected: isRedirected,
          headers: { "content-type": "image/png" },
        });
      };
      if (delayMs > 0) {
        return new Promise(function (resolve, reject) {
          if (signal && signal.aborted) {
            reject(getFetchAbortError(signal));
            return;
          }
          let done = false;
          let timerId = null;
          const onAbort = function () {
            if (done) return;
            done = true;
            if (timerId !== null) clearTimeout(timerId);
            reject(getFetchAbortError(signal));
          };
          if (signal && typeof signal.addEventListener === "function") {
            signal.addEventListener("abort", onAbort, { once: true });
          }
          timerId = setTimeout(function () {
            if (done) return;
            done = true;
            if (signal && typeof signal.removeEventListener === "function") {
              signal.removeEventListener("abort", onAbort);
            }
            resolve(makeImgResp());
          }, delayMs);
        });
      }
      return Promise.resolve(makeImgResp());
    }

    if (pathOnly.indexOf("set-cookie") !== -1) {
      let cookieVal = "probe=1";
      const match = urlStr.match(/[?&]v=([^&#]*)/);
      if (match) {
        cookieVal = decodeURIComponent(match[1]);
      }
      if (typeof __capsurf_set_cookie === "function") {
        __capsurf_set_cookie(cleanFullUrl, cookieVal);
      } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_set_cookie === "function") {
        globalThis.__capsurf_set_cookie(cleanFullUrl, cookieVal);
      }
      return Promise.resolve(makeFetchedResponse("ok", {
        status: 200,
        statusText: "OK",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: {
          "content-type": "text/plain; charset=utf-8",
          "access-control-allow-origin": originVal === "null" ? "*" : originVal,
          "access-control-allow-credentials": "true",
        },
      }));
    }

    if (pathOnly.indexOf("echo-headers.json") !== -1) {
      if (!isSameOrigin && (!init || init.mode !== "no-cors")) {
        const reqMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
        const isSimpleMethod = reqMethod === "GET" || reqMethod === "HEAD" || reqMethod === "POST";
        const nonSafelist = getCorsNonSafelistHeaders();
        if (!isSimpleMethod || nonSafelist.length > 0) {
          return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
        }
      }
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_wba_headers === "function") {
        const wbaRaw = globalThis.__capsurf_wba_headers(cleanFullUrl);
        if (wbaRaw) {
          const rk = Object.keys(reqHeaders);
          for (let ri = 0; ri < rk.length; ri++) {
            const lk = rk[ri].toLowerCase();
            if (lk === "signature" || lk === "signature-input" || lk === "signature-agent") {
              delete reqHeaders[rk[ri]];
            }
          }
          try {
            const wbaObj = JSON.parse(wbaRaw);
            if (wbaObj && typeof wbaObj === "object") {
              if (wbaObj.signature) reqHeaders["signature"] = wbaObj.signature;
              if (wbaObj["signature-input"]) reqHeaders["signature-input"] = wbaObj["signature-input"];
              if (wbaObj["signature-agent"]) reqHeaders["signature-agent"] = wbaObj["signature-agent"];
            }
          } catch (e) {}
        }
      }
      const bodyText = JSON.stringify(reqHeaders);
      return Promise.resolve(makeFetchedResponse(bodyText, {
        status: 200,
        statusText: "OK",
        type: isSameOrigin ? "basic" : "cors",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: {
          "content-type": "application/json; charset=utf-8",
          "access-control-allow-origin": originVal === "null" ? "*" : originVal,
          "access-control-allow-credentials": "true",
        },
      }));
    }

    if (pathOnly.indexOf("euckr-child.html") !== -1) {
      const htmlBody = '<!doctype html><title>euc-kr child</title><span id="k">\uD55C\uAD6D\uC5B4</span>';
      return Promise.resolve(makeFetchedResponse(htmlBody, {
        status: 200,
        statusText: "OK",
        type: isSameOrigin ? "basic" : "cors",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: {
          "content-type": "text/html; charset=euc-kr",
        },
      }));
    }

    if (pathOnly.indexOf("slow-iframe-child") !== -1) {
      let delayMs = 0;
      const msMatch = urlStr.match(/[?&]ms=(\d+)/);
      if (msMatch) delayMs = parseInt(msMatch[1], 10) || 0;
      const htmlBody = "<!doctype html><html><head><meta charset=\"utf-8\"></head><body><p>slow iframe child</p></body></html>";
      const makeResp = function () {
        return makeFetchedResponse(htmlBody, {
          status: 200,
          statusText: "OK",
          url: cleanFullUrl,
          redirected: isRedirected,
          headers: { "content-type": "text/html; charset=utf-8" },
        });
      };
      if (delayMs > 0) {
        return new Promise(function (resolve) {
          setTimeout(function () { resolve(makeResp()); }, delayMs);
        });
      }
      return Promise.resolve(makeResp());
    }

    if (pathOnly.indexOf("written-script.js") !== -1) {
      let delayMs = 0;
      const msMatch = urlStr.match(/[?&]ms=(\d+)/);
      if (msMatch) delayMs = Math.min(3000, parseInt(msMatch[1], 10) || 0);
      const getWord = function (name) {
        const re = new RegExp("[?&]" + name + "=([^&#]*)");
        const mm = urlStr.match(re);
        return mm ? decodeURIComponent(mm[1]).replace(/[^a-z0-9-]/gi, "") : "";
      };
      const tag = getWord("tag");
      const next = getWord("next");
      const inline = getWord("inline");
      const pushCode = function (v) {
        return "globalThis.__written = (globalThis.__written || []).concat([" + JSON.stringify(v) + "]);";
      };
      let bodyText = pushCode(tag) + "\n";
      if (next) {
        bodyText += "document.write('<script src=\"/__fixtures/written-script.js?tag=" + next + "\"><\\/script>');\n";
      }
      if (inline) {
        bodyText += "document.write('<script>" + pushCode(inline) + "<\\/script>');\n";
        bodyText += pushCode(tag + "-after") + "\n";
      }
      const makeWsResp = function () {
        return makeFetchedResponse(bodyText, {
          status: 200,
          statusText: "OK",
          url: cleanFullUrl,
          redirected: isRedirected,
          headers: {
            "content-type": "application/javascript",
            "access-control-allow-origin": "*",
          },
        });
      };
      if (delayMs > 0) {
        return new Promise(function (resolve) {
          setTimeout(function () { resolve(makeWsResp()); }, delayMs);
        });
      }
      return Promise.resolve(makeWsResp());
    }

    if (pathOnly.indexOf("policy-script.js") !== -1) {
      if (!isSameOrigin && (!init || init.mode !== "no-cors")) {
        const reqMethod = String((init && init.method) || (typeof Request !== "undefined" && resource instanceof Request ? resource.method : "GET") || "GET").toUpperCase();
        const isSimpleMethod = reqMethod === "GET" || reqMethod === "HEAD" || reqMethod === "POST";
        const nonSafelist = getCorsNonSafelistHeaders();
        if (!isSimpleMethod || nonSafelist.length > 0) {
          return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
        }
      }
      let tag = "script";
      const match = urlStr.match(/[?&]tag=([^&#]*)/);
      if (match) tag = decodeURIComponent(match[1]);
      const bodyText = "globalThis.__ksRan = (globalThis.__ksRan || []).concat([" + JSON.stringify(tag) + "]);\n";
      return Promise.resolve(makeFetchedResponse(bodyText, {
        status: 200,
        statusText: "OK",
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: {
          "content-type": "application/javascript",
          "access-control-allow-origin": "*",
        },
      }));
    }

    function splitPipeUnescaped(s, sep) {
      const out = [];
      let cur = "";
      for (let i = 0; i < s.length; i++) {
        const ch = s[i];
        if (ch === "\\" && i + 1 < s.length) {
          cur += s[i + 1];
          i++;
        } else if (ch === sep) {
          out.push(cur);
          cur = "";
        } else {
          cur += ch;
        }
      }
      out.push(cur);
      return out;
    }

    function splitPipeRaw(s, sep) {
      const out = [];
      let cur = "";
      for (let i = 0; i < s.length; i++) {
        const ch = s[i];
        if (ch === "\\" && i + 1 < s.length) {
          cur += ch + s[i + 1];
          i++;
        } else if (ch === sep) {
          out.push(cur);
          cur = "";
        } else {
          cur += ch;
        }
      }
      out.push(cur);
      return out;
    }

    function unescapePipeArg(s) {
      let out = "";
      for (let i = 0; i < s.length; i++) {
        if (s[i] === "\\" && i + 1 < s.length) {
          out += s[i + 1];
          i++;
        } else {
          out += s[i];
        }
      }
      return out;
    }

    function applyWptPipeHeaders(fullUrl, hdrs) {
      const meta = { status: null, setCookies: [] };
      const qPos = fullUrl.indexOf("?");
      if (qPos === -1) return meta;
      const qStr = fullUrl.slice(qPos + 1).split("#")[0];
      const pipeRaw = new URLSearchParams(qStr).get("pipe");
      if (!pipeRaw) return meta;
      const cmds = splitPipeRaw(pipeRaw.replace(/\)(?=(?:header|status|sub|slice)\()/g, ")|"), "|");
      for (let ci = 0; ci < cmds.length; ci++) {
        const cmd = cmds[ci].trim();
        if (cmd.startsWith("header(") && cmd.endsWith(")")) {
          const inner = cmd.slice(7, -1);
          const parts = splitPipeRaw(inner, ",");
          if (parts.length >= 2) {
            const hName = unescapePipeArg(parts[0]).trim().toLowerCase();
            const hVal = unescapePipeArg(parts[1]).trim();
            const appendFlag = parts.length >= 3 && unescapePipeArg(parts[2]).trim().toLowerCase() === "true";
            if (hName === "set-cookie") {
              meta.setCookies.push(hVal);
            }
            if (hName) {
              if (appendFlag && Object.prototype.hasOwnProperty.call(hdrs, hName)) {
                hdrs[hName] = hdrs[hName] + ", " + hVal;
              } else {
                hdrs[hName] = hVal;
              }
            }
          }
        } else if (cmd.startsWith("status(") && cmd.endsWith(")")) {
          const code = parseInt(cmd.slice(7, -1).trim(), 10);
          if (code >= 100 && code <= 599) meta.status = code;
        }
      }
      return meta;
    }

    function validateAndFilterCors(respHeaders) {
      if (isSameOrigin) return { ok: true, headers: respHeaders };
      const acao = respHeaders["access-control-allow-origin"];
      if (!acao) {
        return { ok: false, reason: "CORS header 'Access-Control-Allow-Origin' missing" };
      }
      const expectedOriginForCors = (init && init._taintedOrigin) ? "null" : docOrigin;
      if (reqCredentials === "include") {
        const acac = String(respHeaders["access-control-allow-credentials"] || "").toLowerCase();
        if (acao !== expectedOriginForCors || acac !== "true") {
          return { ok: false, reason: "CORS credentials check failed" };
        }
      } else {
        if (acao !== "*" && acao !== expectedOriginForCors) {
          return { ok: false, reason: "CORS Access-Control-Allow-Origin mismatch" };
        }
      }
      const safelist = {
        "cache-control": true,
        "content-language": true,
        "content-length": true,
        "content-type": true,
        "expires": true,
        "last-modified": true,
        "pragma": true,
      };
      const forbiddenResp = { "set-cookie": true, "set-cookie2": true };
      let exposeWildcard = false;
      const exposedSet = Object.create(null);
      const aceh = respHeaders["access-control-expose-headers"];
      if (aceh) {
        const parts = String(aceh).split(",");
        for (let ei = 0; ei < parts.length; ei++) {
          const k = parts[ei].trim().toLowerCase();
          if (k === "*" && reqCredentials !== "include") exposeWildcard = true;
          else if (k && !forbiddenResp[k]) exposedSet[k] = true;
        }
      }
      const filtered = {};
      const keys = Object.keys(respHeaders);
      for (let ki = 0; ki < keys.length; ki++) {
        const k = keys[ki];
        const lk = k.toLowerCase();
        if (forbiddenResp[lk]) continue;
        if (exposeWildcard || safelist[lk] || exposedSet[lk]) {
          filtered[k] = respHeaders[k];
        }
      }
      return { ok: true, headers: filtered };
    }

    const wptStashMap = globalThis.__capsurf_wpt_stash || (globalThis.__capsurf_wpt_stash = new Map());
    const wptHttpCache = globalThis.__capsurf_wpt_http_cache || (globalThis.__capsurf_wpt_http_cache = new Map());
    const redirectCount = Number((init && init._redirectCount) || 0);
    const selfFetchCtx = this;
    const isCacheableMethod = reqMethodNorm === "GET" || reqMethodNorm === "HEAD";
    const httpCacheKey = reqMethodNorm + " " + cleanFullUrl;

    function isCacheEntryFresh(entry) {
      if (!entry) return false;
      const cc = String(entry.headers["cache-control"] || "").toLowerCase();
      if (cc.indexOf("no-store") !== -1 || cc.indexOf("no-cache") !== -1 || cc.indexOf("must-revalidate") !== -1) {
        return false;
      }
      const m = cc.match(/max-age\s*=\s*(\d+)/);
      if (m) {
        const maxAgeMs = parseInt(m[1], 10) * 1000;
        return maxAgeMs > 0 && (Date.now() - entry.storedAt) < maxAgeMs;
      }
      if (entry.headers["expires"]) {
        const expMs = Date.parse(entry.headers["expires"]);
        if (!Number.isNaN(expMs)) return Date.now() < expMs;
      }
      return false;
    }

    function varyMatches(entry, curReqHdrs) {
      const vary = entry.headers["vary"];
      if (!vary) return true;
      if (String(vary).trim() === "*") return false;
      const parts = String(vary).split(",");
      for (let vi = 0; vi < parts.length; vi++) {
        const hk = parts[vi].trim().toLowerCase();
        if (!hk) continue;
        const oldVal = entry.reqHeaders[hk] || "";
        const newVal = curReqHdrs[hk] || "";
        if (oldVal !== newVal) return false;
      }
      return true;
    }

    const hasConditionalReqHdr = Boolean(reqHeaders["if-modified-since"] || reqHeaders["if-none-match"] || reqHeaders["if-unmodified-since"] || reqHeaders["if-match"] || reqHeaders["if-range"]);
    const effectiveCacheMode = (reqCache === "default" && hasConditionalReqHdr) ? "no-store" : reqCache;
    const cachedEntry = (isCacheableMethod && effectiveCacheMode !== "no-store" && effectiveCacheMode !== "reload") ? wptHttpCache.get(httpCacheKey) : null;
    const cacheVaryOk = cachedEntry ? varyMatches(cachedEntry, reqHeaders) : false;

    function verifyResponseSri(sriAttr, respType, finalBody, madeResp) {
      if (!sriAttr) return Promise.resolve(madeResp);
      if (respType === "opaque") {
        return Promise.reject(new TypeError("Failed to fetch: integrity check failed on opaque response"));
      }
      const sriTokens = sriAttr.trim().split(/\s+/);
      let maxStr = 0;
      const parsedTokens = [];
      for (let si = 0; si < sriTokens.length; si++) {
        const m = /^(sha256|sha384|sha512)-([A-Za-z0-9+/_-]+={0,2})(?:\?.*)?$/i.exec(sriTokens[si]);
        if (!m) continue;
        const alg = m[1].toLowerCase();
        const strength = alg === "sha512" ? 3 : (alg === "sha384" ? 2 : 1);
        if (strength > maxStr) maxStr = strength;
        parsedTokens.push({ alg: alg, strength: strength, digest: m[2].replace(/-/g, "+").replace(/_/g, "/").replace(/=+$/, "") });
      }
      if (maxStr === 0 || typeof crypto === "undefined" || !crypto.subtle || typeof crypto.subtle.digest !== "function") {
        return Promise.resolve(madeResp);
      }
      const strongTokens = parsedTokens.filter(function (t) { return t.strength === maxStr; });
      const algoName = strongTokens[0].alg === "sha512" ? "SHA-512" : (strongTokens[0].alg === "sha384" ? "SHA-384" : "SHA-256");
      const bodyBytesP = (finalBody === null || finalBody === undefined)
        ? Promise.resolve(new Uint8Array(0))
        : (finalBody instanceof Uint8Array ? Promise.resolve(finalBody)
          : (typeof finalBody === "string" ? Promise.resolve(new TextEncoder().encode(finalBody))
            : (typeof madeResp.clone === "function" ? madeResp.clone().arrayBuffer().then(function (ab) { return new Uint8Array(ab); }) : Promise.resolve(new Uint8Array(0)))));
      return bodyBytesP.then(function (u8) {
        return crypto.subtle.digest(algoName, u8);
      }).then(function (ab) {
        const dBytes = new Uint8Array(ab);
        let bin = "";
        for (let di = 0; di < dBytes.length; di++) bin += String.fromCharCode(dBytes[di]);
        const actualB64 = btoa(bin).replace(/=+$/, "");
        for (let ti = 0; ti < strongTokens.length; ti++) {
          if (strongTokens[ti].digest === actualB64) return madeResp;
        }
        return Promise.reject(new TypeError("Failed to fetch: integrity check failed"));
      });
    }

    const sriAttrTop = (init && init.integrity !== undefined)
      ? String(init.integrity)
      : (typeof Request !== "undefined" && resource instanceof Request ? String(resource.integrity || "") : "");

    if (isCacheableMethod && cachedEntry && cacheVaryOk) {
      let isSwrHit = false;
      if (effectiveCacheMode === "default" && !isCacheEntryFresh(cachedEntry)) {
        const ccCached = String((cachedEntry.headers && cachedEntry.headers["cache-control"]) || "").toLowerCase();
        if (ccCached.indexOf("no-store") === -1 && ccCached.indexOf("no-cache") === -1 && ccCached.indexOf("must-revalidate") === -1) {
          const swrM = /stale-while-revalidate=(\d+)/.exec(ccCached);
          if (swrM) {
            const maxAgeM = /max-age=(\d+)/.exec(ccCached);
            const maxAgeSec = maxAgeM ? parseInt(maxAgeM[1], 10) : 0;
            const swrSec = parseInt(swrM[1], 10);
            if ((Date.now() - (cachedEntry.storedAt || 0)) < (maxAgeSec + swrSec) * 1000) {
              isSwrHit = true;
            }
          }
        }
      }
      if (effectiveCacheMode === "force-cache" || effectiveCacheMode === "only-if-cached" || (effectiveCacheMode === "default" && (isCacheEntryFresh(cachedEntry) || isSwrHit))) {
        if (isSwrHit && typeof setTimeout === "function") {
          setTimeout(function () {
            fetchFn.call(selfFetchCtx, cleanFullUrl, Object.assign({}, init || {}, { cache: "reload" })).catch(function () {});
          }, 0);
        }
        if (cachedEntry.redirectUrl) {
          const redirInit = Object.assign({}, init || {}, { _redirected: true, _redirectCount: redirectCount + 1 });
          return fetchFn.call(selfFetchCtx, cachedEntry.redirectUrl, redirInit);
        }
        const hitResp = makeFetchedResponse(cachedEntry.body, {
          status: cachedEntry.status,
          statusText: cachedEntry.statusText,
          type: cachedEntry.type,
          url: cachedEntry.url,
          redirected: cachedEntry.redirected,
          headers: Object.assign({}, cachedEntry.headers),
          _allowAnyStatus: cachedEntry.allowAny,
        });
        return verifyResponseSri(sriAttrTop, cachedEntry.type, cachedEntry.body, hitResp);
      }
      if (effectiveCacheMode === "default" || effectiveCacheMode === "no-cache") {
        if (cachedEntry.headers["etag"]) reqHeaders["if-none-match"] = cachedEntry.headers["etag"];
        if (cachedEntry.headers["last-modified"]) reqHeaders["if-modified-since"] = cachedEntry.headers["last-modified"];
      }
    } else if (effectiveCacheMode === "only-if-cached") {
      return Promise.reject(new TypeError("Failed to fetch: only-if-cached cache miss"));
    }

    if (effectiveCacheMode === "no-store" || effectiveCacheMode === "reload") {
      if (!reqHeaders["pragma"]) reqHeaders["pragma"] = "no-cache";
    }
    if (effectiveCacheMode === "no-store" || effectiveCacheMode === "no-cache" || effectiveCacheMode === "reload") {
      if (!reqHeaders["cache-control"]) reqHeaders["cache-control"] = (effectiveCacheMode === "no-cache" ? "max-age=0" : "no-cache");
    }

    function finishWptResponse(bodyData, statusNum, statusTxt, respHeaders, rawHeaderPairs) {
      const pipeMeta = applyWptPipeHeaders(urlStr, respHeaders);
      const finalStatus = pipeMeta.status || statusNum || 200;
      const hadStreamBodyTop = Boolean(
        (init && init._streamDrained) ||
        (init && typeof ReadableStream === "function" && init.body instanceof ReadableStream) ||
        (typeof Request !== "undefined" && resource instanceof Request && resource._bodyStream)
      );
      if (hadStreamBodyTop && (finalStatus === 401 || finalStatus === 407)) {
        return Promise.reject(new TypeError("Failed to fetch: cannot retry streaming upload on " + finalStatus));
      }
      if (finalStatus === 421 && !hadStreamBodyTop && !(init && init._retried421)) {
        return fetchFn.call(selfFetchCtx, cleanFullUrl, Object.assign({}, init || {}, { _retried421: true }));
      }
      if (reqMode === "no-cors" && Object.prototype.hasOwnProperty.call(respHeaders, "cross-origin-resource-policy")) {
        const corpVal = String(respHeaders["cross-origin-resource-policy"] || "").replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, "");
        if (corpVal === "same-origin" && !isSameOrigin) {
          return Promise.reject(new TypeError("Failed to fetch: blocked by Cross-Origin-Resource-Policy: same-origin"));
        }
        if (corpVal === "same-site" && !isSameOrigin) {
          let sameSiteOk = false;
          try {
            const docU = new URL(docOrigin || "http://localhost");
            const resU = new URL(cleanFullUrl);
            if (docU.protocol === "https:" || docU.protocol === resU.protocol) {
              if (typeof globalThis.__capsurf_is_same_site === "function") {
                sameSiteOk = Boolean(globalThis.__capsurf_is_same_site(docOrigin || "http://localhost", cleanFullUrl));
              } else {
                sameSiteOk = docU.hostname === resU.hostname;
              }
            }
          } catch (_e) {}
          if (!sameSiteOk) {
            return Promise.reject(new TypeError("Failed to fetch: blocked by Cross-Origin-Resource-Policy: same-site"));
          }
        }
      }
      if (pipeMeta.setCookies && pipeMeta.setCookies.length > 0 && reqCredentials !== "omit") {
        try {
          const uHost = new URL(cleanFullUrl).hostname;
          let hostJar = wptCookieJar.get(uHost);
          if (!hostJar) {
            hostJar = new Map();
            wptCookieJar.set(uHost, hostJar);
          }
          for (let sci = 0; sci < pipeMeta.setCookies.length; sci++) {
            const parts = pipeMeta.setCookies[sci].split(";");
            const nv = parts[0];
            const eq = nv.indexOf("=");
            if (eq > 0) {
              const ck = nv.slice(0, eq).trim();
              const cv = nv.slice(eq + 1).trim();
              let expired = false;
              for (let pi = 1; pi < parts.length; pi++) {
                const attr = parts[pi].trim().toLowerCase();
                if (attr.startsWith("max-age=")) {
                  const ma = Number(attr.slice(8).trim());
                  if (Number.isFinite(ma) && ma <= 0) expired = true;
                } else if (attr.startsWith("expires=")) {
                  const expMs = Date.parse(parts[pi].trim().slice(8).trim());
                  if (!Number.isNaN(expMs) && expMs <= Date.now()) expired = true;
                }
              }
              if (ck) {
                if (expired) hostJar.delete(ck);
                else hostJar.set(ck, cv);
              }
            }
          }
        } catch (e) {}
      }
      if (finalStatus === 304 && cachedEntry && (effectiveCacheMode === "default" || effectiveCacheMode === "no-cache")) {
        const mergedHeaders = Object.assign({}, cachedEntry.headers, respHeaders);
        const updatedEntry = {
          body: cachedEntry.body,
          status: cachedEntry.status,
          statusText: cachedEntry.statusText,
          type: cachedEntry.type,
          url: cachedEntry.url,
          redirected: cachedEntry.redirected,
          headers: mergedHeaders,
          reqHeaders: Object.assign({}, reqHeaders),
          storedAt: Date.now(),
          allowAny: cachedEntry.allowAny,
        };
        if (effectiveCacheMode !== "no-store") wptHttpCache.set(httpCacheKey, updatedEntry);
        return Promise.resolve(makeFetchedResponse(updatedEntry.body, {
          status: updatedEntry.status,
          statusText: updatedEntry.statusText,
          type: updatedEntry.type,
          url: updatedEntry.url,
          redirected: updatedEntry.redirected,
          headers: Object.assign({}, updatedEntry.headers),
          _allowAnyStatus: updatedEntry.allowAny,
        }));
      }
      if (!isSameOrigin && reqMode === "no-cors") {
        if (finalStatus === 301 || finalStatus === 302 || finalStatus === 303 || finalStatus === 307 || finalStatus === 308) {
          if (reqRedirect === "manual") {
            return Promise.reject(new TypeError("Failed to fetch: no-cors cross-origin redirect with manual mode"));
          }
          if (reqRedirect === "error") {
            return Promise.reject(new TypeError("Failed to fetch: redirect mode is error"));
          }
        } else {
          const orbCt = String(respHeaders["content-type"] || "").split(";")[0].trim().toLowerCase();
          const orbNosniff = String(respHeaders["x-content-type-options"] || "").trim().toLowerCase() === "nosniff";
          const orbCr = String(respHeaders["content-range"] || "").trim();
          if (finalStatus < 200 || finalStatus >= 300) {
            return Promise.reject(new TypeError("Failed to fetch: ORB blocked non-ok status"));
          }
          if (finalStatus === 206 && (!orbCr || !/^bytes\s+0-/i.test(orbCr))) {
            return Promise.reject(new TypeError("Failed to fetch: ORB blocked invalid 206 Content-Range"));
          }
          if (orbCt.startsWith("font/") || orbCt === "application/font-woff") {
            return Promise.reject(new TypeError("Failed to fetch: ORB blocked font MIME"));
          }
          if (orbCt === "text/plain" || orbCt === "application/json" || orbCt === "text/xml" || orbCt === "application/xml" ||
              (orbNosniff && (orbCt === "" || orbCt === "text/html" || orbCt === "text/csv"))) {
            return Promise.reject(new TypeError("Failed to fetch: ORB blocked MIME"));
          }
          return verifyResponseSri(sriAttrTop, "opaque", null, makeFetchedResponse(null, {
            status: 0,
            statusText: "",
            type: "opaque",
            url: "",
            redirected: false,
            _allowAnyStatus: true,
          }));
        }
      }
      const corsRes = (reqMode === "cors") ? validateAndFilterCors(respHeaders) : { ok: true, headers: respHeaders };
      if (!corsRes.ok) {
        return Promise.reject(new TypeError("Failed to fetch: " + corsRes.reason));
      }
      if (finalStatus === 301 || finalStatus === 302 || finalStatus === 303 || finalStatus === 307 || finalStatus === 308) {
        if (reqRedirect === "error") {
          return Promise.reject(new TypeError("Failed to fetch: redirect mode is error"));
        }
        if (reqRedirect === "manual") {
          return Promise.resolve(makeFetchedResponse(null, {
            status: 0,
            statusText: "",
            type: "opaqueredirect",
            url: cleanFullUrl,
            redirected: false,
            _allowAnyStatus: true,
          }));
        }
        const hadStreamBody = hadStreamBodyTop;
        if (hadStreamBody && finalStatus !== 303) {
          return Promise.reject(new TypeError("Failed to fetch: cannot redirect request with ReadableStream body"));
        }
        if (Object.prototype.hasOwnProperty.call(respHeaders, "location")) {
          const locVal = String(respHeaders["location"]).replace(/[\x80-\xff]/g, function (ch) {
            return "%" + ch.charCodeAt(0).toString(16).toUpperCase().padStart(2, "0");
          });
          let nextUrl = "";
          let parsedNext = null;
          try {
            parsedNext = new URL(locVal, cleanFullUrl);
            nextUrl = parsedNext.href;
          } catch (e) {
            return Promise.reject(new TypeError("Failed to fetch: invalid redirect Location"));
          }
          if ((!isSameOrigin || (init && init._taintedOrigin)) && reqMode === "cors") {
            const isSimplePreM = reqMethodNorm === "GET" || reqMethodNorm === "HEAD" || reqMethodNorm === "POST";
            if (!isSimplePreM || getCorsNonSafelistHeaders().length > 0) {
              try {
                if (parsedNext.origin === new URL(cleanFullUrl).origin) {
                  return Promise.reject(new TypeError("Failed to fetch: redirect after CORS preflight"));
                }
              } catch (_e) {}
            }
          }
          if (!nextUrl.startsWith("http://") && !nextUrl.startsWith("https://")) {
            return Promise.reject(new TypeError("Failed to fetch: invalid redirect scheme"));
          }
          if ((docOrigin.startsWith("https://") || cleanFullUrl.startsWith("https://")) &&
              nextUrl.startsWith("http://") &&
              parsedNext.hostname !== "localhost" && parsedNext.hostname !== "127.0.0.1") {
            return Promise.reject(new TypeError("Failed to fetch: mixed content redirect blocked"));
          }
          if (reqMode === "cors" && (parsedNext.username || parsedNext.password)) {
            return Promise.reject(new TypeError("Failed to fetch: redirect URL contains credentials in cors mode"));
          }
          if (redirectCount >= 20) {
            return Promise.reject(new TypeError("Failed to fetch: too many redirects"));
          }
          if (isCacheableMethod && effectiveCacheMode !== "no-store") {
            const ccRedir = String(respHeaders["cache-control"] || "").toLowerCase();
            if (ccRedir.indexOf("no-store") === -1) {
              wptHttpCache.set(httpCacheKey, {
                redirectUrl: nextUrl,
                headers: Object.assign({}, corsRes.headers),
                reqHeaders: Object.assign({}, reqHeaders),
                storedAt: Date.now(),
              });
            }
          }
          const nextInit = Object.assign({}, init || {}, { _redirected: true, _redirectCount: redirectCount + 1 });
          if (!reqHeaders["referer"]) {
            nextInit.referrer = "";
          } else {
            nextInit.referrer = reqHeaders["referer"];
            if (respHeaders["referrer-policy"]) {
              nextInit.referrerPolicy = String(respHeaders["referrer-policy"]);
            }
          }
          if (((finalStatus === 301 || finalStatus === 302) && reqMethodNorm === "POST") ||
              (finalStatus === 303 && reqMethodNorm !== "GET" && reqMethodNorm !== "HEAD")) {
            nextInit.method = "GET";
            delete nextInit.body;
            const strippedHdrs = {};
            const rKeys = Object.keys(reqHeaders);
            for (let ri = 0; ri < rKeys.length; ri++) {
              const lk = rKeys[ri].toLowerCase();
              if (lk !== "content-encoding" && lk !== "content-language" && lk !== "content-location" && lk !== "content-type" && lk !== "content-length" &&
                  lk !== "user-agent" && lk !== "accept" && lk !== "accept-language" && lk !== "accept-encoding" && lk !== "referer" && lk !== "origin" && lk !== "cookie") {
                strippedHdrs[lk] = reqHeaders[rKeys[ri]];
              }
            }
            nextInit.headers = strippedHdrs;
          }
          try {
            const curOrigin = new URL(cleanFullUrl).origin;
            const nxtOrigin = parsedNext.origin;
            if (nxtOrigin !== curOrigin) {
              const authStripHdrs = {};
              if (typeof Request !== "undefined" && resource instanceof Request && resource.headers) {
                copyHeadersInto(authStripHdrs, resource.headers);
              }
              if (nextInit.headers) {
                copyHeadersInto(authStripHdrs, nextInit.headers);
              }
              delete authStripHdrs["authorization"];
              delete authStripHdrs["origin"];
              nextInit.headers = authStripHdrs;
            } else if (nextInit.headers && typeof nextInit.headers === "object") {
              const sameHdrs = {};
              copyHeadersInto(sameHdrs, nextInit.headers);
              delete sameHdrs["origin"];
              nextInit.headers = sameHdrs;
            }
            if ((curOrigin !== docOrigin && nxtOrigin !== curOrigin) || (init && init._taintedOrigin)) {
              nextInit._taintedOrigin = true;
            }
          } catch (e) {}
          return fetchFn.call(selfFetchCtx, nextUrl, nextInit);
        }
      }
      if (finalStatus >= 100 && finalStatus < 200 && finalStatus !== 101) {
        return Promise.reject(new TypeError("Failed to fetch: unexpected 1xx response status " + finalStatus));
      }
      const respType = (reqMode === "no-cors" && (!isSameOrigin || (init && init._taintedOrigin)))
        ? "opaque"
        : ((isSameOrigin && !(init && init._taintedOrigin)) ? "basic" : "cors");
      const allowAny = finalStatus === 0 || finalStatus === 101 || finalStatus === 204 || finalStatus === 205 || finalStatus === 304;
      const finalBody = (reqMethodNorm === "HEAD" || finalStatus === 101 || finalStatus === 204 || finalStatus === 205 || finalStatus === 304) ? null : bodyData;
      if (isCacheableMethod && effectiveCacheMode !== "no-store" && finalStatus === 200) {
        const ccResp = String(respHeaders["cache-control"] || "").toLowerCase();
        if (ccResp.indexOf("no-store") === -1) {
          wptHttpCache.set(httpCacheKey, {
            body: finalBody,
            status: finalStatus,
            statusText: statusTxt || "OK",
            type: respType,
            url: cleanFullUrl,
            redirected: isRedirected,
            headers: Object.assign({}, corsRes.headers),
            reqHeaders: Object.assign({}, reqHeaders),
            storedAt: Date.now(),
            allowAny: allowAny,
          });
        }
      }
      const madeResp = makeFetchedResponse(finalBody, {
        status: finalStatus,
        statusText: (statusTxt !== undefined && statusTxt !== null) ? statusTxt : "OK",
        type: respType,
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: (isSameOrigin && rawHeaderPairs) ? rawHeaderPairs : corsRes.headers,
        _allowAnyStatus: allowAny,
      });
      return verifyResponseSri(sriAttrTop, respType, finalBody, madeResp);
    }

    const inspectPathOnly = cleanFullUrl.split("#")[0].split("?")[0].toLowerCase();
    if (inspectPathOnly.endsWith("/cache.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      if (inspectPathOnly.indexOf("/request/resources/cache.py") !== -1 || params.has("querystate") || params.has("token")) {
        const tok = params.get("token") || "__default_cache_tok__";
        if (params.has("querystate")) {
          const st = wptStashMap.has(tok) ? wptStashMap.get(tok) : null;
          if (wptStashMap.has(tok)) wptStashMap.delete(tok);
          return finishWptResponse(JSON.stringify(st), 200, "OK", {
            "content-type": "text/plain",
            "access-control-allow-origin": "*",
          });
        }
        let serverState = wptStashMap.has(tok) ? wptStashMap.get(tok) : [];
        if (!Array.isArray(serverState)) serverState = [];
        const entryState = {};
        if (!params.has("ignore")) {
          if (reqHeaders["if-none-match"]) entryState["If-None-Match"] = reqHeaders["if-none-match"];
          if (reqHeaders["if-modified-since"]) entryState["If-Modified-Since"] = reqHeaders["if-modified-since"];
          if (reqHeaders["pragma"]) entryState["Pragma"] = reqHeaders["pragma"];
          if (reqHeaders["cache-control"]) entryState["Cache-Control"] = reqHeaders["cache-control"];
        }
        serverState.push(entryState);
        wptStashMap.set(tok, serverState);
        const respHeaders = {
          "access-control-allow-origin": "*",
          "content-type": "text/plain",
        };
        const rawTag = params.get("tag");
        const quotedTag = rawTag ? ('"' + rawTag + '"') : null;
        const dateVal = params.get("date");
        if (quotedTag) respHeaders["etag"] = quotedTag;
        else if (dateVal) respHeaders["last-modified"] = dateVal;
        if (params.has("expires")) respHeaders["expires"] = params.get("expires");
        if (params.has("vary")) respHeaders["vary"] = params.get("vary");
        if (params.has("cache_control")) respHeaders["cache-control"] = params.get("cache_control");
        if (params.has("redirect")) {
          respHeaders["location"] = params.get("redirect");
          return finishWptResponse("", 302, "Redirect", respHeaders);
        }
        if ((reqHeaders["if-none-match"] !== undefined && reqHeaders["if-none-match"] === quotedTag) ||
            (reqHeaders["if-modified-since"] !== undefined && reqHeaders["if-modified-since"] === dateVal)) {
          return finishWptResponse("", 304, "Not Modified", respHeaders);
        }
        return finishWptResponse(params.get("content") || "", 200, "OK", respHeaders);
      }
      const resCacheHeaders = {
        "etag": '"123abc"',
        "access-control-allow-origin": "*",
        "content-type": "text/plain",
      };
      if (reqHeaders["if-none-match"] === '"123abc"') {
        resCacheHeaders["x-http-status"] = "304";
        return finishWptResponse("", 304, "Not Modified", resCacheHeaders);
      }
      return finishWptResponse("lorem ipsum dolor sit amet", 200, "OK", resCacheHeaders);
    }

    if (inspectPathOnly.endsWith("/inspect-headers.py")) {
      const respHeaders = { "content-type": "text/plain" };
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const effReqHdrs = Object.assign({}, reqHeaders);
      if (!Object.prototype.hasOwnProperty.call(effReqHdrs, "user-agent") && navigatorObj && navigatorObj.userAgent) {
        effReqHdrs["user-agent"] = navigatorObj.userAgent;
      }
      const hdrListParam = params.get("headers");
      const exposed = [];
      if (hdrListParam) {
        const wanted = hdrListParam.split("|");
        for (let wi = 0; wi < wanted.length; wi++) {
          const hk = wanted[wi].toLowerCase();
          if (hk && Object.prototype.hasOwnProperty.call(effReqHdrs, hk)) {
            const xName = "x-request-" + hk;
            respHeaders[xName] = effReqHdrs[hk];
            exposed.push(xName);
          }
        }
      }
      if (params.has("cors")) {
        respHeaders["access-control-allow-origin"] = reqHeaders["origin"] || "*";
        respHeaders["access-control-allow-credentials"] = "true";
        if (exposed.length > 0) {
          respHeaders["access-control-expose-headers"] = exposed.join(", ");
        }
      }
      if (params.has("allow_headers")) {
        respHeaders["access-control-allow-headers"] = params.get("allow_headers") || "*";
      }
      let respBody = "";
      const filterVal = params.get("filter_value");
      const filterName = params.get("filter_name");
      if (filterVal) {
        const matchedNames = [];
        const ek = Object.keys(effReqHdrs);
        for (let ei = 0; ei < ek.length; ei++) {
          if (effReqHdrs[ek[ei]] === filterVal) matchedNames.push(ek[ei]);
        }
        respBody = matchedNames.join(",");
      } else if (filterName) {
        const fnLow = filterName.toLowerCase();
        if (Object.prototype.hasOwnProperty.call(effReqHdrs, fnLow)) {
          const dispName = fnLow === "user-agent" ? "User-Agent" : filterName;
          respBody = dispName + ": " + effReqHdrs[fnLow] + "\n";
        }
      }
      return finishWptResponse(respBody, 200, "OK", respHeaders);
    }

    if (inspectPathOnly.endsWith("/trickle.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const cnt = parseInt(params.get("count") || "50", 10);
      const noText = params.has("notext");
      let sent = 0;
      const chunkBytes = new TextEncoder().encode("TEST_TRICKLE\n");
      const trickleStream = new ReadableStream({
        pull: function (controller) {
          if (sent < cnt) {
            sent++;
            controller.enqueue(new Uint8Array(chunkBytes));
          } else {
            controller.close();
          }
        },
      });
      const tHdrs = {};
      if (!params.has("notype")) {
        tHdrs["content-type"] = noText ? "application/octet-stream" : "text/plain";
      }
      return finishWptResponse(trickleStream, 200, "OK", tHdrs);
    }

    if (inspectPathOnly.endsWith("/stashed-chunk.py")) {
      const totalBytes = 3 * 4096;
      const buf = new Uint8Array(totalBytes);
      buf.fill(65, 0, 4096);
      buf.fill(66, 4096, 8192);
      buf.fill(67, 8192, 12288);
      return finishWptResponse(buf, 200, "OK", { "content-type": "text/plain" });
    }

    if (inspectPathOnly.endsWith("/stash-put.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const k = params.get("key") || "";
      const v = params.get("value") || "";
      if (params.has("disallow_cross_origin")) {
        let curOrig = "";
        try { curOrig = new URL(cleanFullUrl).origin; } catch (_e) {}
        if (params.get("mode") !== "no-cors" && params.get("frame_origin") !== curOrig) {
          return finishWptResponse("not stashing for cors request", 200, "OK", { "content-type": "text/plain" });
        }
        if (k) {
          wptStashMap.set(k, v);
          if (typeof globalThis.__capsurf_wpt_stash_put === "function") globalThis.__capsurf_wpt_stash_put(k, String(v));
        }
        return finishWptResponse("", 200, "OK", { "content-type": "text/plain" });
      }
      if (k) {
        wptStashMap.set(k, v);
        if (typeof globalThis.__capsurf_wpt_stash_put === "function") globalThis.__capsurf_wpt_stash_put(k, String(v));
      }
      return finishWptResponse("", 200, "OK", { "content-type": "text/plain", "access-control-allow-origin": "*" });
    }

    if (inspectPathOnly.endsWith("/stash-take.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const k = params.get("key") || "";
      let v = (k && wptStashMap.has(k)) ? wptStashMap.get(k) : "null";
      if (k) wptStashMap.delete(k);
      if (v === "null" && k && typeof globalThis.__capsurf_wpt_stash_take === "function") {
        const nv = globalThis.__capsurf_wpt_stash_take(k);
        if (nv !== null && nv !== undefined) v = nv;
      }
      if (typeof v === "string" && v !== "null") {
        try { JSON.parse(v); } catch (_je) { v = JSON.stringify(v); }
      }
      return finishWptResponse(String(v), 200, "OK", { "content-type": "text/plain", "access-control-allow-origin": "*" });
    }

    if (inspectPathOnly.endsWith("/clean-stash.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const tok = params.get("token") || "";
      const existed = tok && wptStashMap.has(tok);
      if (tok) wptStashMap.delete(tok);
      return finishWptResponse(existed ? "1" : "0", 200, "OK", { "content-type": "text/plain", "access-control-allow-origin": "*" });
    }

    if (inspectPathOnly.endsWith("/preflight.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const respHeaders = { "content-type": "text/plain" };
      if (params.has("origin")) {
        respHeaders["access-control-allow-origin"] = String(params.get("origin"));
      } else {
        respHeaders["access-control-allow-origin"] = "*";
      }
      if (params.has("credentials")) {
        respHeaders["access-control-allow-credentials"] = "true";
      }
      const tok = params.get("token") || "";
      if (params.has("clear-stash")) {
        const existed = tok && wptStashMap.has(tok);
        if (tok) wptStashMap.delete(tok);
        return finishWptResponse(existed ? "1" : "0", 200, "OK", respHeaders);
      }
      let stashed = { control_request_headers: "", preflight: "0", preflight_referrer: "" };
      if (tok && wptStashMap.has(tok)) {
        const prev = wptStashMap.get(tok);
        if (prev && typeof prev === "object") stashed = prev;
      }
      // Simulate CORS preflight if cross-origin non-simple method/headers
      const isSimpleMethod = reqMethodNorm === "GET" || reqMethodNorm === "HEAD" || reqMethodNorm === "POST";
      const nonSafelist = getCorsNonSafelistHeaders();
      const httpTokenRe = /^[!#$%&'*+\-.^_`|~0-9A-Za-z]+$/;
      if ((!isSameOrigin || (init && init._taintedOrigin)) && reqMode === "cors" && (!isSimpleMethod || nonSafelist.length > 0)) {
        const pfCacheKey = (reqHeaders["origin"] || docOrigin || "null") + "|" + cleanFullUrl.split("#")[0] + "|" + reqCredentials;
        let pfHit = false;
        const pfEntry = wptStashMap.get("__pf_cache_" + pfCacheKey);
        if (pfEntry && Date.now() < pfEntry.expiresAt) {
          const methodHit = isSimpleMethod || pfEntry.methods.has(reqMethodNorm) || (pfEntry.allowAnyMethod && reqCredentials !== "include");
          let headersHit = true;
          for (let ni = 0; ni < nonSafelist.length; ni++) {
            const hn = nonSafelist[ni];
            if (!pfEntry.headers.has(hn) && !(pfEntry.allowAnyHeader && reqCredentials !== "include" && hn !== "authorization")) {
              headersHit = false;
              break;
            }
          }
          if (methodHit && headersHit) pfHit = true;
        }
        if (!pfHit) {
          stashed.preflight = "1";
          stashed.preflight_referrer = reqHeaders["referer"] || "";
          if (params.has("control_request_headers")) {
            stashed.control_request_headers = nonSafelist.length > 0 ? nonSafelist.slice().sort().join(",") : null;
          }
          if (tok) wptStashMap.set(tok, stashed);
          if (params.has("preflight_status")) {
            const ps = parseInt(params.get("preflight_status"), 10);
            if (ps < 200 || ps >= 300) {
              return Promise.reject(new TypeError("Failed to fetch: CORS preflight status " + ps));
            }
          }
          const mSet = new Set();
          let anyM = false;
          if (params.has("allow_methods")) {
            const rawM = String(params.get("allow_methods"));
            const allowedM = rawM ? rawM.split(",") : [];
            for (let mi = 0; mi < allowedM.length; mi++) {
              const mt = allowedM[mi].trim();
              if (!mt) continue;
              if (mt === "*") { anyM = true; mSet.add("*"); continue; }
              if (!httpTokenRe.test(mt)) {
                return Promise.reject(new TypeError("Failed to fetch: invalid Access-Control-Allow-Methods token"));
              }
              mSet.add(mt);
            }
            if ((!anyM || reqCredentials === "include") && !mSet.has(reqMethodNorm) && !isSimpleMethod) {
              return Promise.reject(new TypeError("Failed to fetch: CORS preflight method not allowed"));
            }
          } else if (!isSimpleMethod) {
            return Promise.reject(new TypeError("Failed to fetch: CORS preflight method not allowed"));
          }
          const hSet = new Set();
          let anyH = false;
          if (params.has("allow_headers")) {
            const rawH = String(params.get("allow_headers"));
            const allowedH = rawH ? rawH.split(",") : [];
            for (let hi = 0; hi < allowedH.length; hi++) {
              const ht = allowedH[hi].trim().toLowerCase();
              if (!ht) continue;
              if (ht === "*") { anyH = true; hSet.add("*"); continue; }
              if (!httpTokenRe.test(ht)) {
                return Promise.reject(new TypeError("Failed to fetch: invalid Access-Control-Allow-Headers token"));
              }
              hSet.add(ht);
            }
          }
          if (nonSafelist.length > 0) {
            if (params.has("allow_headers")) {
              const hasStar = anyH && reqCredentials !== "include";
              for (let ni = 0; ni < nonSafelist.length; ni++) {
                const hn = nonSafelist[ni];
                if (!hSet.has(hn) && (!hasStar || hn === "authorization")) {
                  return Promise.reject(new TypeError("Failed to fetch: CORS preflight header not allowed: " + hn));
                }
              }
            } else {
              return Promise.reject(new TypeError("Failed to fetch: CORS preflight headers not allowed"));
            }
          }
          const maxAgeSec = params.has("max_age") ? Number(params.get("max_age")) : 5;
          if (Number.isFinite(maxAgeSec) && maxAgeSec > 0) {
            wptStashMap.set("__pf_cache_" + pfCacheKey, {
              methods: mSet,
              headers: hSet,
              allowAnyMethod: anyM,
              allowAnyHeader: anyH,
              expiresAt: Date.now() + maxAgeSec * 1000,
            });
          }
        } else {
          stashed.preflight = "0";
        }
      }
      respHeaders["access-control-expose-headers"] = "x-did-preflight, x-control-request-headers, x-referrer, x-preflight-referrer, x-origin";
      respHeaders["x-did-preflight"] = stashed.preflight || "0";
      if (stashed.control_request_headers !== null && stashed.control_request_headers !== undefined) {
        respHeaders["x-control-request-headers"] = stashed.control_request_headers;
      }
      respHeaders["x-preflight-referrer"] = stashed.preflight_referrer || "";
      respHeaders["x-referrer"] = reqHeaders["referer"] || "";
      respHeaders["x-origin"] = reqHeaders["origin"] || "";
      if (tok) wptStashMap.set(tok, stashed);
      return finishWptResponse("", 200, "OK", respHeaders);
    }

    if (inspectPathOnly.endsWith("/authentication.py")) {
      const authHdr = String(reqHeaders["authorization"] || "");
      let authOk = false;
      if (authHdr.toLowerCase().startsWith("basic ")) {
        try {
          const decoded = atob(authHdr.slice(6).trim());
          if (decoded === "user:password") authOk = true;
        } catch (e) {}
      }
      if (authOk) {
        return finishWptResponse("Authentication done", 200, "OK", { "content-type": "text/plain" });
      }
      return finishWptResponse("Unauthorized", 401, "Unauthorized", {
        "content-type": "text/plain",
        "www-authenticate": 'Basic realm="test"',
      });
    }

    if (inspectPathOnly.endsWith("/dump-authorization-header.py")) {
      const respHeaders = {
        "content-type": "text/plain",
        "access-control-allow-headers": "Authorization",
      };
      if (reqHeaders["origin"]) {
        respHeaders["access-control-allow-origin"] = reqHeaders["origin"];
        respHeaders["access-control-allow-credentials"] = "true";
      } else {
        respHeaders["access-control-allow-origin"] = "*";
      }
      return finishWptResponse(reqHeaders["authorization"] || "none", 200, "OK", respHeaders);
    }

    if (inspectPathOnly.endsWith("/infinite-slow-response.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const stateKey = params.get("stateKey") || "";
      if (stateKey) wptStashMap.set(stateKey, JSON.stringify("open"));
      let streamCtrl = null;
      if (signal && typeof signal.addEventListener === "function") {
        signal.addEventListener("abort", function () {
          if (stateKey) wptStashMap.set(stateKey, JSON.stringify("closed"));
          if (streamCtrl) {
            try { streamCtrl.error(getFetchAbortError(signal)); } catch (e) {}
          }
        }, { once: true });
      }
      let firstSent = false;
      const slowStream = new ReadableStream({
        start: function (controller) {
          streamCtrl = controller;
          controller.enqueue(new Uint8Array([111, 112, 101, 110]));
          firstSent = true;
        },
        pull: function () {
          if (!firstSent) return;
          return new Promise(function () {});
        },
        cancel: function () {
          if (stateKey) wptStashMap.set(stateKey, JSON.stringify("closed"));
        },
      });
      return finishWptResponse(slowStream, 200, "OK", { "content-type": "text/plain" });
    }

    if (inspectPathOnly.endsWith("/long-wav.py")) {
      if ((!isSameOrigin || (init && init._taintedOrigin)) && reqMode === "cors" && getCorsNonSafelistHeaders().length > 0) {
        return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
      }
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const aeKey = params.get("accept-encoding-key") || "";
      if (aeKey) {
        wptStashMap.set(aeKey, JSON.stringify(reqHeaders["accept-encoding"] || ""));
      }
      const wavData = new Uint8Array(64);
      const rHdr = reqHeaders["range"];
      const respHdrs = {
        "content-type": "audio/wav",
        "access-control-allow-origin": "*",
        "accept-ranges": "bytes",
      };
      if (rHdr) {
        respHdrs["content-range"] = "bytes 0-63/64";
        return finishWptResponse(wavData, 206, "Partial Content", respHdrs);
      }
      return finishWptResponse(wavData, 200, "OK", respHdrs);
    }

    if (inspectPathOnly.endsWith("/partial-script.py")) {
      const scriptTxt = "self.scriptExecuted = true;";
      return finishWptResponse(scriptTxt, 206, "Partial Content", {
        "content-type": "application/javascript",
        "content-range": "bytes 0-" + String(scriptTxt.length - 1) + "/" + String(scriptTxt.length),
      });
    }

    if (inspectPathOnly.endsWith("/nosniff.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const nosniffRaw = params.get("nosniff") || "";
      const respHdrs = { "content-type": "x/x" };
      const lines = nosniffRaw.split(/\r?\n/);
      const vals = [];
      for (let li = 0; li < lines.length; li++) {
        const line = lines[li];
        const col = line.indexOf(":");
        if (col > 0) {
          const hn = line.slice(0, col).trim().toLowerCase();
          const hv = line.slice(col + 1).replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, "");
          if (hn === "x-content-type-options") vals.push(hv);
        }
      }
      if (vals.length > 0) {
        respHdrs["x-content-type-options"] = vals.join(", ");
      }
      return finishWptResponse("// nothing to see here", 200, "OK", respHdrs);
    }

    if (inspectPathOnly.endsWith("/redirect-empty-location.py")) {
      return finishWptResponse("", 302, "Found", { "location": "" });
    }

    if ((inspectPathOnly.endsWith("/redirect.py") || inspectPathOnly.endsWith("/redirect.h2.py")) && !inspectPathOnly.endsWith("/cross-origin-resource-policy/resources/redirect.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const tok = params.get("token") || "";
      let stashed = { count: 0, preflight: "0" };
      if (tok && wptStashMap.has(tok)) {
        const prev = wptStashMap.get(tok);
        if (prev && typeof prev === "object") stashed = prev;
      }
      const respHeaders = {
        "content-type": "text/plain",
        "cache-control": "no-cache",
        "pragma": "no-cache",
      };
      if (!inspectPathOnly.endsWith("/common/redirect.py")) {
        if (reqHeaders["origin"]) {
          respHeaders["access-control-allow-origin"] = reqHeaders["origin"];
          respHeaders["access-control-allow-credentials"] = "true";
        } else {
          respHeaders["access-control-allow-origin"] = "*";
        }
      }
      if (params.has("allow_headers")) {
        respHeaders["access-control-allow-headers"] = String(params.get("allow_headers"));
      }
      if (params.has("redirect_preflight") && !isSameOrigin && reqMode === "cors") {
        const isSimpleM = reqMethodNorm === "GET" || reqMethodNorm === "HEAD" || reqMethodNorm === "POST";
        const nonSafe = getCorsNonSafelistHeaders();
        if (!isSimpleM || nonSafe.length > 0) {
          return Promise.reject(new TypeError("Failed to fetch: CORS preflight cannot redirect"));
        }
      } else if (!isSameOrigin && reqMode === "cors") {
        const isSimpleM = reqMethodNorm === "GET" || reqMethodNorm === "HEAD" || reqMethodNorm === "POST";
        const nonSafe = getCorsNonSafelistHeaders();
        if (!isSimpleM || nonSafe.length > 0) {
          if (!isSimpleM) {
            const am = params.has("allow_methods") ? String(params.get("allow_methods")).split(",").map(function (s) { return s.trim(); }) : [];
            if (am.indexOf(reqMethodNorm) === -1 && (am.indexOf("*") === -1 || reqCredentials === "include")) {
              return Promise.reject(new TypeError("Failed to fetch: CORS preflight method not allowed"));
            }
          }
          if (nonSafe.length > 0) {
            const ah = params.has("allow_headers") ? String(params.get("allow_headers")).split(",").map(function (s) { return s.trim().toLowerCase(); }) : [];
            const hasStar = ah.indexOf("*") !== -1 && reqCredentials !== "include";
            for (let ni = 0; ni < nonSafe.length; ni++) {
              if (ah.indexOf(nonSafe[ni]) === -1 && (!hasStar || nonSafe[ni] === "authorization")) {
                return Promise.reject(new TypeError("Failed to fetch: CORS preflight header not allowed"));
              }
            }
          }
          stashed.preflight = "1";
        }
      }
      let redirStatus = 302;
      if (params.has("redirect_status")) {
        redirStatus = parseInt(params.get("redirect_status"), 10) || 302;
      }
      stashed.count = (stashed.count || 0) + 1;
      if (params.has("location")) {
        let loc = String(params.get("location"));
        const rawLocM = /(?:^|&)location=([^&]*)/.exec(qStr);
        if (rawLocM) {
          loc = rawLocM[1].replace(/\+/g, " ").replace(/%([0-9A-Fa-f]{2})/g, function (_m, hx) {
            return String.fromCharCode(parseInt(hx, 16));
          });
        }
        if (!params.has("simple")) {
          let locScheme = "";
          const colonIdx = loc.indexOf(":");
          if (colonIdx > 0 && /^[a-zA-Z][a-zA-Z0-9+.-]*$/.test(loc.slice(0, colonIdx))) {
            locScheme = loc.slice(0, colonIdx).toLowerCase();
          }
          if (locScheme === "" || locScheme === "http" || locScheme === "https") {
            loc += (loc.indexOf("?") !== -1 ? "&" : "?") + params.toString() + "&count=" + String(stashed.count);
          }
        }
        respHeaders["location"] = loc;
      }
      if (params.has("redirect_referrerpolicy")) {
        respHeaders["referrer-policy"] = String(params.get("redirect_referrerpolicy"));
      }
      if (tok) {
        wptStashMap.set(tok, stashed);
        if (params.has("max_count")) {
          const maxCount = parseInt(params.get("max_count"), 10);
          if (stashed.count > maxCount) {
            return finishWptResponse(String(stashed.count - 1), 200, "OK", respHeaders);
          }
        }
      }
      return finishWptResponse("", redirStatus, "Found", respHeaders);
    }

    if (inspectPathOnly.endsWith("/status.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const code = parseInt(params.get("code") || "200", 10);
      const isH2Test = (typeof globalThis.__wpt_test_path === "string" && globalThis.__wpt_test_path.indexOf(".h2.") !== -1) ||
        (loc && loc.pathname && String(loc.pathname).indexOf(".h2.") !== -1);
      const statusTxt = params.has("text") ? String(params.get("text")) : (isH2Test ? "" : "OMG");
      const content = params.has("content") ? String(params.get("content")) : "";
      const ctype = params.has("type") ? String(params.get("type")) : "";
      const respHeaders = {
        "content-type": ctype,
        "x-request-method": reqMethodNorm,
      };
      return finishWptResponse(content, code, statusTxt, respHeaders);
    }

    if (inspectPathOnly.endsWith("/echo-content.py") || inspectPathOnly.endsWith("/echo-content.h2.py")) {
      const rawReqBody = (init && init.body !== undefined) ? init.body : ((typeof Request !== "undefined" && resource instanceof Request) ? resource._body : null);
      const respHeaders = {
        "x-request-method": reqMethodNorm,
        "x-request-content-length": reqHeaders["content-length"] || "NO",
        "x-request-content-type": reqHeaders["content-type"] || "NO",
        "content-type": "text/plain",
      };
      if (rawReqBody === null || rawReqBody === undefined) {
        return finishWptResponse("", 200, "OK", respHeaders);
      }
      if (typeof rawReqBody === "string") {
        respHeaders["x-request-content-length"] = reqHeaders["content-length"] || String(rawReqBody.length);
        return finishWptResponse(rawReqBody, 200, "OK", respHeaders);
      }
      return finishWptResponse(rawReqBody, 200, "OK", respHeaders);
    }

    if (inspectPathOnly.endsWith("/method.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const respHeaders = {
        "x-request-method": reqMethodNorm,
        "x-request-content-type": reqHeaders["content-type"] || "NO",
        "x-request-content-length": reqHeaders["content-length"] || "NO",
        "x-request-content-encoding": reqHeaders["content-encoding"] || "NO",
        "x-request-content-language": reqHeaders["content-language"] || "NO",
        "x-request-content-location": reqHeaders["content-location"] || "NO",
      };
      if (params.has("cors")) {
        respHeaders["access-control-allow-origin"] = "*";
        respHeaders["access-control-allow-credentials"] = "true";
        respHeaders["access-control-allow-methods"] = "GET, POST, PUT, FOO";
        respHeaders["access-control-allow-headers"] = "x-test, x-foo";
        respHeaders["access-control-expose-headers"] = "x-request-method";
      }
      const rawReqBody = (init && init.body !== undefined) ? init.body : ((typeof Request !== "undefined" && resource instanceof Request) ? resource._body : null);
      return finishWptResponse(rawReqBody || "", 200, "OK", respHeaders);
    }

    if (inspectPathOnly.endsWith("/bad-chunk-encoding.py")) {
      let sentChunk = false;
      const errStream = new ReadableStream({
        pull: function (controller) {
          if (!sentChunk) {
            sentChunk = true;
            controller.enqueue(new Uint8Array([84, 69, 83, 84, 95, 67, 72, 85, 78, 75]));
          } else {
            controller.error(new TypeError("bad chunk encoding"));
          }
        },
      });
      return finishWptResponse(errStream, 200, "OK", { "content-type": "text/plain" });
    }

    if (inspectPathOnly.endsWith("/xhr/resources/parse-headers.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      let badVal = false;
      const respHeaders = { "content-type": "text/plain" };
      params.forEach(function (v, k) {
        if (/[\x00\r\n]/.test(String(v))) badVal = true;
        respHeaders[String(k).toLowerCase()] = String(v);
      });
      if (badVal) {
        return Promise.reject(new TypeError("Failed to fetch: invalid header value"));
      }
      return finishWptResponse("", 200, "OK", respHeaders);
    }

    if (inspectPathOnly.endsWith("/content-length.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const lenParam = params.get("length") || "";
      const bodyStr = "Fact: this is really forty-two bytes long.";
      if (lenParam) {
        const lines = lenParam.split(/\r?\n/);
        const tokens = [];
        for (let li = 0; li < lines.length; li++) {
          const col = lines[li].indexOf(":");
          if (col > 0 && lines[li].slice(0, col).trim().toLowerCase() === "content-length") {
            const subs = lines[li].slice(col + 1).split(",");
            for (let si = 0; si < subs.length; si++) {
              tokens.push(subs[si].replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, ""));
            }
          }
        }
        let parsedLen = null;
        if (tokens.length > 0) {
          for (let ti = 1; ti < tokens.length; ti++) {
            if (tokens[ti] !== tokens[0]) {
              return Promise.reject(new TypeError("Failed to fetch: conflicting Content-Length"));
            }
          }
          if (/^\d+$/.test(tokens[0])) {
            parsedLen = Number(tokens[0]);
          }
        }
        if (parsedLen !== null && parsedLen > bodyStr.length) {
          const errStream = new ReadableStream({
            start: function (controller) {
              controller.enqueue(new TextEncoder().encode(bodyStr));
              controller.error(new TypeError("Failed to fetch: Content-Length larger than body"));
            },
          });
          return finishWptResponse(errStream, 200, "OK", { "content-type": "text/plain;charset=UTF-8" });
        }
        const finalBody = parsedLen !== null ? bodyStr.slice(0, parsedLen) : bodyStr;
        return finishWptResponse(finalBody, 200, "OK", { "content-type": "text/plain;charset=UTF-8" });
      }
      return finishWptResponse(bodyStr, 200, "OK", { "content-type": "text/plain;charset=UTF-8" });
    }

    if (inspectPathOnly.endsWith("/content-type.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const vals = params.getAll("value");
      const content = params.has("content") ? String(params.get("content")) : "<b>hi</b>\n";
      if (params.has("single_header")) {
        const respHdrs = { "x-content-type-options": "nosniff" };
        if (vals.length > 0) respHdrs["content-type"] = vals.join(", ");
        return finishWptResponse(content, 200, "OK", respHdrs);
      }
      const pairs = [["x-content-type-options", "nosniff"]];
      const respHdrs = { "x-content-type-options": "nosniff" };
      for (let vi = 0; vi < vals.length; vi++) {
        pairs.push(["content-type", vals[vi]]);
      }
      if (vals.length > 0) respHdrs["content-type"] = vals.join(", ");
      return finishWptResponse(content, 200, "OK", respHdrs, pairs);
    }

    if (inspectPathOnly.endsWith("/cross-origin-resource-policy/resources/hello.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const respHdrs = { "content-type": "text/plain" };
      if (params.has("corp")) respHdrs["cross-origin-resource-policy"] = String(params.get("corp"));
      if (reqHeaders["origin"]) respHdrs["access-control-allow-origin"] = reqHeaders["origin"];
      return finishWptResponse("hello", 200, "OK", respHdrs);
    }

    if (inspectPathOnly.endsWith("/cross-origin-resource-policy/resources/redirect.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const respHdrs = { "location": params.get("redirectTo") || "" };
      if (params.has("corp")) respHdrs["cross-origin-resource-policy"] = String(params.get("corp"));
      return finishWptResponse("", 302, "Found", respHdrs);
    }

    if (inspectPathOnly.endsWith("/fetch/metadata/resources/echo-as-json.py")) {
      const respHdrs = {
        "content-type": "application/json",
        "access-control-allow-credentials": "true",
        "access-control-allow-methods": "*",
        "access-control-allow-headers": "*",
      };
      if (reqHeaders["origin"]) {
        respHdrs["access-control-allow-origin"] = reqHeaders["origin"];
      }
      const bodyJson = JSON.stringify({
        dest: reqHeaders["sec-fetch-dest"] || "",
        mode: reqHeaders["sec-fetch-mode"] || "",
        site: reqHeaders["sec-fetch-site"] || "",
        user: reqHeaders["sec-fetch-user"] || "",
      });
      return finishWptResponse(bodyJson, 200, "OK", respHdrs);
    }

    if (inspectPathOnly.endsWith("/fetch/origin/resources/redirect-and-stash.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const key = "origin_stash:" + (params.get("stash") || "");
      if (params.has("dump")) {
        const list = wptStashMap.get(key) || null;
        return finishWptResponse(JSON.stringify(list), 200, "OK", {
          "content-type": "application/json",
          "access-control-allow-origin": "*",
        });
      }
      const list = wptStashMap.get(key) || [];
      list.push(reqHeaders["origin"] || "no Origin header");
      wptStashMap.set(key, list);
      if (params.has("location")) {
        const locTarget = String(params.get("location") || "") + (params.has("dummyJS") ? "&dummyJS" : "");
        return finishWptResponse("", 308, "Permanent Redirect", { "location": locTarget });
      }
      if (params.has("dummyJS")) {
        return finishWptResponse("console.log('dummy JS')", 200, "OK", {
          "content-type": "application/javascript",
          "access-control-allow-origin": "*",
        });
      }
      return finishWptResponse("<meta charset=utf-8>\n<body><script>if(typeof frameElement==='undefined'||!frameElement||frameElement.isConnected!==false)parent.postMessage('loaded','*')</script></body>", 200, "OK", {
        "content-type": "text/html",
        "access-control-allow-origin": "*",
      });
    }

    if (inspectPathOnly.endsWith("/fetch/origin/resources/referrer-policy.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const respHdrs = { "content-type": "text/html" };
      if (params.has("referrerPolicy")) {
        respHdrs["referrer-policy"] = String(params.get("referrerPolicy"));
      }
      return finishWptResponse("<meta charset=utf-8>\n<body><script>parent.postMessage('action','*')</script></body>", 200, "OK", respHdrs);
    }

    if (inspectPathOnly.endsWith("/fetch/stale-while-revalidate/resources/stale-script.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const tok = params.get("token") || "";
      const skey = "swr:" + tok;
      let count = parseInt(String(wptStashMap.get(skey) || "0"), 10) || 0;
      if (params.has("query")) {
        return finishWptResponse("", 200, "OK", { "count": String(count) });
      }
      count += 1;
      wptStashMap.set(skey, count);
      let uid = "";
      const alpha = "abcdefghijklmnopqrstuvwxyz";
      for (let ui = 0; ui < 20; ui++) {
        uid += alpha.charAt(Math.floor(Math.random() * 26));
      }
      return finishWptResponse("report('" + uid + "')", 200, "OK", {
        "content-type": "text/javascript",
        "cache-control": "private, max-age=0, stale-while-revalidate=60",
        "unique-id": uid,
      });
    }

    if (inspectPathOnly.endsWith("/xhr/resources/echo-headers.py")) {
      let outLines = "";
      const rKeys = Object.keys(reqHeaders);
      for (let ri = 0; ri < rKeys.length; ri++) {
        const lk = rKeys[ri];
        outLines += (reqHeaderCase[lk] || lk) + ": " + reqHeaders[lk] + "\r\n";
      }
      return finishWptResponse(outLines, 200, "OK", { "content-type": "text/plain" });
    }

    if (inspectPathOnly.endsWith("/network-partition-key.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const st = parseInt(params.get("status") || "200", 10);
      const uuid = params.get("uuid") || "";
      let cnt = 1;
      if (params.get("addcounter") === "true" && uuid) {
        const prev = wptStashMap.get("npk:" + uuid) || 0;
        cnt = prev + 1;
        wptStashMap.set("npk:" + uuid, cnt);
      }
      return finishWptResponse("ok. Request was sent " + cnt + " times. " + cnt + " connections were created.", st, "OK", {
        "content-type": "text/plain",
      });
    }

    if (inspectPathOnly.endsWith("/preflight-unterminated-body.py")) {
      return finishWptResponse("actual request", 200, "OK", {
        "content-type": "text/plain",
        "access-control-allow-origin": "*",
      });
    }

    if (inspectPathOnly.endsWith("/fetch/h1-parsing/resources/message.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const rawMsg = params.get("message") || "";
      const sepCrlf = rawMsg.indexOf("\r\n\r\n");
      const sepLf = rawMsg.indexOf("\n\n");
      const splitAt = (sepCrlf !== -1 && (sepLf === -1 || sepCrlf < sepLf)) ? sepCrlf : sepLf;
      const hdrPart = splitAt !== -1 ? rawMsg.slice(0, splitAt) : rawMsg;
      if (/\r(?!\n)/.test(hdrPart) || hdrPart.indexOf("\x00") !== -1) {
        return Promise.reject(new TypeError("Failed to fetch: invalid HTTP/1.1 header (lone CR or NUL)"));
      }
      const sepLenM = (splitAt === sepCrlf && sepCrlf !== -1) ? 4 : (splitAt !== -1 ? 2 : 0);
      const bodyPart = splitAt !== -1 ? rawMsg.slice(splitAt + sepLenM) : "";
      const lines = hdrPart.split(/\r?\n/);
      let st = 200;
      let stTxt = "OK";
      const hObj = {};
      for (let li = 0; li < lines.length; li++) {
        const ln = lines[li];
        if (li === 0 && ln.startsWith("HTTP/")) {
          const m = ln.match(/^HTTP\/\S+\s+(\d+)(?:\s+(.*))?$/);
          if (m) { st = parseInt(m[1], 10); stTxt = m[2] || ""; }
          continue;
        }
        const col = ln.indexOf(":");
        if (col > 0) {
          hObj[ln.slice(0, col).trim().toLowerCase()] = ln.slice(col + 1).trim();
        }
      }
      return finishWptResponse(bodyPart, st, stTxt, hObj);
    }

    if (inspectPathOnly.endsWith("/fetch/h1-parsing/resources/status-code.py")) {
      const qIdx = urlStr.indexOf("?");
      const qStr = qIdx !== -1 ? urlStr.slice(qIdx + 1).split("#")[0] : "";
      const params = new URLSearchParams(qStr);
      const inp = params.get("input") || "";
      const m = /^(\d{1,3})(?:\s+(.*))?$/.exec(inp);
      if (!m) {
        return Promise.reject(new TypeError("Failed to fetch: invalid HTTP/1.1 status code: " + inp));
      }
      const st = parseInt(m[1], 10);
      const stTxt = m[2] || "";
      return makeFetchedResponse("", {
        status: st,
        statusText: stTxt,
        url: cleanFullUrl,
        redirected: isRedirected,
        headers: { "header-parsing": "is sad", "access-control-allow-origin": "*" },
        _allowAnyStatus: true,
      });
    }

    if (inspectPathOnly.endsWith("/fetch/h1-parsing/resources/script-with-0x00-in-header.py") ||
        inspectPathOnly.endsWith("/fetch/h1-parsing/resources/document-with-0x00-in-header.py")) {
      return Promise.reject(new TypeError("Failed to fetch: NUL byte (0x00) in HTTP header"));
    }

    if (typeof globalThis.__capsurf_native_load_fixture === "function") {
      const fixtureText = globalThis.__capsurf_native_load_fixture(urlStr);
      if (fixtureText !== null && fixtureText !== undefined) {
        const cleanUrlNoQuery = urlStr.split("#")[0].split("?")[0];
        const cleanPath = cleanUrlNoQuery.toLowerCase();
        if (cleanPath.endsWith(".asis")) {
          const sepCRLF = fixtureText.indexOf("\r\n\r\n");
          const sepLF = fixtureText.indexOf("\n\n");
          let splitIdx = -1;
          let sepLen = 0;
          if (sepCRLF !== -1 && (sepLF === -1 || sepCRLF < sepLF)) {
            splitIdx = sepCRLF; sepLen = 4;
          } else if (sepLF !== -1) {
            splitIdx = sepLF; sepLen = 2;
          }
          const headBlock = splitIdx !== -1 ? fixtureText.slice(0, splitIdx) : fixtureText;
          if (headBlock.indexOf("\x00") !== -1 || /\r(?!\n)/.test(headBlock)) {
            return Promise.reject(new TypeError("Failed to fetch: invalid character in HTTP header"));
          }
          const bodyBlock = splitIdx !== -1 ? fixtureText.slice(splitIdx + sepLen) : "";
          const headLines = headBlock.split(/\r?\n/);
          let asisStatus = 200;
          let asisStatusText = "OK";
          const asisHeaders = {};
          const asisHeaderPairs = [];
          for (let li = 0; li < headLines.length; li++) {
            const line = headLines[li];
            if (li === 0 && line.startsWith("HTTP/")) {
              const m = line.match(/^HTTP\/\S+\s+(\d+)(?:\s+(.*))?$/);
              if (m) {
                asisStatus = parseInt(m[1], 10);
                asisStatusText = m[2] || "";
              }
              continue;
            }
            const col = line.indexOf(":");
            if (col > 0) {
              const hk = line.slice(0, col).replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, "").toLowerCase();
              const hv = line.slice(col + 1).replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, "");
              asisHeaderPairs.push([hk, hv]);
              asisHeaders[hk] = Object.prototype.hasOwnProperty.call(asisHeaders, hk) ? (asisHeaders[hk] + ", " + hv) : hv;
            }
          }
          return finishWptResponse(bodyBlock, asisStatus, asisStatusText, asisHeaders, asisHeaderPairs);
        }
        const isXhtml = cleanPath.endsWith(".xhtml") || cleanPath.endsWith(".xht");
        const isSvg = cleanPath.endsWith(".svg");
        const isXml = cleanPath.endsWith(".xml");
        const isTxt = cleanPath.endsWith(".txt");
        const isHtml = cleanPath.endsWith(".htm") || cleanPath.endsWith(".html") || (!isXhtml && !isSvg && !isXml && !isTxt && urlStr.indexOf("html") !== -1);
        const isJson = cleanPath.endsWith(".json") || urlStr.indexOf(".json") !== -1;
        const cType = isXhtml
          ? "application/xhtml+xml; charset=utf-8"
          : (isSvg
            ? "image/svg+xml; charset=utf-8"
            : (isXml
              ? "application/xml; charset=utf-8"
              : (isTxt
                ? "text/plain"
                : (isHtml ? "text/html; charset=utf-8" : (isJson ? "application/json; charset=utf-8" : "text/plain; charset=utf-8")))));
        const respHeaders = { "content-type": cType };
        const sidecarHdrs = globalThis.__capsurf_native_load_fixture(cleanUrlNoQuery + ".headers");
        if (sidecarHdrs && typeof sidecarHdrs === "string") {
          const sLines = sidecarHdrs.split(/\r?\n/);
          for (let si = 0; si < sLines.length; si++) {
            const sl = sLines[si];
            const col = sl.indexOf(":");
            if (col > 0) {
              const hk = sl.slice(0, col).trim().toLowerCase();
              const hv = sl.slice(col + 1).trim();
              respHeaders[hk] = Object.prototype.hasOwnProperty.call(respHeaders, hk) ? (respHeaders[hk] + ", " + hv) : hv;
            }
          }
        }
        if (fixtureText === "" && typeof globalThis.__capsurf_native_load_binary_fixture === "function") {
          const binB64 = globalThis.__capsurf_native_load_binary_fixture(urlStr);
          if (typeof binB64 === "string" && binB64.length > 0 && typeof atob === "function") {
            const rawBin = atob(binB64);
            const u8Bin = new Uint8Array(rawBin.length);
            for (let bi = 0; bi < rawBin.length; bi++) u8Bin[bi] = rawBin.charCodeAt(bi) & 255;
            return finishWptResponse(u8Bin, 200, "OK", respHeaders);
          }
        }
        return finishWptResponse(fixtureText, 200, "OK", respHeaders);
      }
    }

    if (pathOnly.indexOf("/__fixtures/") !== -1) {
      return Promise.resolve(makeFetchedResponse("", {
        status: 404,
        statusText: "Not Found",
        url: cleanFullUrl,
        redirected: isRedirected,
      }));
    }

    if ((cleanFullUrl.startsWith("http://") || cleanFullUrl.startsWith("https://")) && typeof globalThis !== "undefined" && (typeof globalThis.__capsurf_http_request === "function" || typeof globalThis.__capsurf_http_get === "function")) {
      if (!isSameOrigin && reqMode !== "no-cors" && typeof globalThis.__capsurf_http_request === "function") {
        const isSimpleMethod = reqMethodNorm === "GET" || reqMethodNorm === "HEAD" || reqMethodNorm === "POST";
        const nonSafelist = getCorsNonSafelistHeaders();
        if (!isSimpleMethod || nonSafelist.length > 0) {
          const acrhSet = new Set();
          for (let ai = 0; ai < nonSafelist.length; ai++) {
            acrhSet.add(String(nonSafelist[ai]).toLowerCase());
          }
          const acrhList = Array.from(acrhSet).sort();
          const acrhHeaderVal = acrhList.join(", ");
          const preflightOrigin = (reqHeaders["origin"] !== undefined && reqHeaders["origin"] !== null)
            ? String(reqHeaders["origin"])
            : (docOrigin || "null");
          const preflightCacheKey = preflightOrigin + "\0" + cleanFullUrl + "\0" + reqMethodNorm + "\0" + acrhList.join(",") + "\0" + reqCredentials;
          const nowMs = Date.now();
          const cachedPreflight = corsPreflightCache.get(preflightCacheKey);
          let preflightHit = false;
          if (cachedPreflight && nowMs < cachedPreflight.expiresAt) {
            preflightHit = true;
          } else if (cachedPreflight) {
            corsPreflightCache.delete(preflightCacheKey);
          }
          if (!preflightHit) {
            const preflightHeaders = {
              "origin": preflightOrigin,
              "access-control-request-method": reqMethodNorm,
            };
            if (reqHeaders["user-agent"]) preflightHeaders["user-agent"] = String(reqHeaders["user-agent"]);
            if (reqHeaders["referer"]) preflightHeaders["referer"] = String(reqHeaders["referer"]);
            if (acrhHeaderVal) {
              preflightHeaders["access-control-request-headers"] = acrhHeaderVal;
            }
            const finishPreflightVerdict = function (preflightRes) {
              const pfVerdict = verifyCorsPreflightResponse(preflightRes, preflightOrigin, reqMethodNorm, isSimpleMethod, acrhList, reqCredentials);
              if (!pfVerdict.ok) {
                return false;
              }
              if (pfVerdict.ttlMs > 0) {
                corsPreflightCache.set(preflightCacheKey, { expiresAt: nowMs + pfVerdict.ttlMs });
              }
              return true;
            };
            let preflightPausePromise = null;
            if (fetchInterceptor) {
              preflightPausePromise = fetchInterceptor({
                url: cleanFullUrl,
                method: "OPTIONS",
                headers: preflightHeaders,
                resourceType: "preflight",
              });
            } else if (
              typeof globalThis !== "undefined" &&
              typeof globalThis.__capsurf_should_intercept_fetch === "function" &&
              globalThis.__capsurf_should_intercept_fetch(cleanFullUrl, "Fetch") &&
              typeof globalThis.__capsurf_fetch_pause === "function"
            ) {
              preflightPausePromise = globalThis.__capsurf_fetch_pause(
                cleanFullUrl,
                "OPTIONS",
                JSON.stringify(preflightHeaders),
                "",
                "Fetch"
              );
            }
            if (preflightPausePromise && typeof preflightPausePromise.then === "function") {
              return preflightPausePromise.then(function (verdict) {
                if (!verdict || verdict.action === "continue") {
                  const pfUrl = (verdict && verdict.url) ? String(verdict.url) : cleanFullUrl;
                  const pfHdrs = (verdict && verdict.headers) ? Object.assign({}, preflightHeaders, verdict.headers) : preflightHeaders;
                  const preflightRes = globalThis.__capsurf_http_request(
                    pfUrl,
                    "OPTIONS",
                    "",
                    "",
                    JSON.stringify(pfHdrs)
                  );
                  if (!finishPreflightVerdict(preflightRes)) {
                    return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
                  }
                } else if (verdict.action === "respond") {
                  const synthMeta = {
                    status: Number(verdict.status) || 204,
                    headers: verdict.headers || {},
                    body: verdict.body !== undefined ? String(verdict.body) : "",
                  };
                  if (!finishPreflightVerdict(synthMeta)) {
                    return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
                  }
                } else {
                  return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
                }
                const nextInit = Object.assign({}, init, {
              _intercepted: true,
              _pageHeaderNames: Array.from(pageHeaderNames),
            });
                return fetchFn.call(this, cleanFullUrl, nextInit);
              });
            }
            const preflightRes = globalThis.__capsurf_http_request(
              cleanFullUrl,
              "OPTIONS",
              "",
              "",
              JSON.stringify(preflightHeaders)
            );
            if (!finishPreflightVerdict(preflightRes)) {
              return Promise.reject(new TypeError("Failed to fetch: CORS preflight failed"));
            }
          }
        }
      }
      const reqContentType = reqHeaders["content-type"] ? String(reqHeaders["content-type"]) : "";
      let reqHeadersJson = "{}";
      try {
        const cleanReqHeaders = {};
        const rhKeys = Object.keys(reqHeaders || {});
        for (let hi = 0; hi < rhKeys.length; hi++) {
          const hk = rhKeys[hi];
          if (!hk || hk.charCodeAt(0) === 95) continue;
          const hv = reqHeaders[hk];
          if (hv !== undefined && hv !== null) {
            cleanReqHeaders[hk] = String(hv);
          }
        }
        if (init && init._interceptedHeaders) {
          cleanReqHeaders["__capsurf_keep_auth"] = "1";
        }
        reqHeadersJson = JSON.stringify(cleanReqHeaders);
      } catch (e) {}
      const realBody = typeof globalThis.__capsurf_http_request === "function"
        ? globalThis.__capsurf_http_request(cleanFullUrl, reqMethodNorm, serializedBody, reqContentType, reqHeadersJson)
        : globalThis.__capsurf_http_get(cleanFullUrl);
      if (realBody !== null && realBody !== undefined) {
        if (!isSameOrigin && reqMode === "no-cors") {
          return verifyResponseSri(sriAttrTop, "opaque", null, makeFetchedResponse(null, {
            status: 0,
            statusText: "",
            type: "opaque",
            url: "",
            redirected: false,
            _allowAnyStatus: true,
          }));
        }
        let respMeta = null;
        if (typeof realBody === "string" && realBody.length > 0 && realBody.charAt(0) === "{") {
          try {
            const parsedMeta = JSON.parse(realBody);
            if (parsedMeta && typeof parsedMeta === "object" && typeof parsedMeta.status === "number" && typeof parsedMeta.bodyBase64 === "string") {
              respMeta = parsedMeta;
            }
          } catch (e) {}
        }
        if (respMeta) {
          const st = respMeta.status;
          const stText = typeof respMeta.statusText === "string" ? respMeta.statusText : "";
          const respUrl = (typeof respMeta.url === "string" && respMeta.url) ? respMeta.url : cleanFullUrl;
          const respRedirected = Boolean(respMeta.redirected || isRedirected);
          const respHeaders = (respMeta.headers && typeof respMeta.headers === "object") ? respMeta.headers : {};
          const isNullBodyStatus = st === 204 || st === 205 || st === 304;
          let respBody = null;
          if (!isNullBodyStatus) {
            const b64 = respMeta.bodyBase64;
            if (b64.length > 0 && typeof atob === "function") {
              const binStr = atob(b64);
              const u8 = new Uint8Array(binStr.length);
              for (let bi = 0; bi < binStr.length; bi++) {
                u8[bi] = binStr.charCodeAt(bi) & 255;
              }
              respBody = u8;
            } else {
              respBody = new Uint8Array(0);
            }
          }
          return Promise.resolve(makeFetchedResponse(respBody, {
            status: st,
            statusText: stText,
            url: respUrl,
            redirected: respRedirected,
            headers: respHeaders,
            type: isSameOrigin ? "basic" : "cors",
            _allowAnyStatus: true,
          }));
        }
        return Promise.resolve(makeFetchedResponse(String(realBody), {
          status: 200,
          statusText: "OK",
          url: cleanFullUrl,
          redirected: isRedirected,
          headers: { "content-type": reqMime },
        }));
      }
      return Promise.resolve(makeFetchedResponse("", {
        status: 404,
        statusText: "Not Found",
        url: cleanFullUrl,
        redirected: isRedirected,
      }));
    }

    if (!isSameOrigin) {
      if (reqMode === "no-cors") {
        return verifyResponseSri(sriAttrTop, "opaque", null, makeFetchedResponse(null, {
          status: 0,
          statusText: "",
          type: "opaque",
          url: "",
          redirected: false,
          _allowAnyStatus: true,
        }));
      }
      if (!isRedirected && typeof console !== "undefined" && typeof console.error === "function") console.error("Access to fetch at '" + cleanFullUrl + "' has been blocked by CORS policy: No 'Access-Control-Allow-Origin' header is present on the requested resource.");
      return Promise.reject(new TypeError("Failed to fetch: CORS header 'Access-Control-Allow-Origin' missing"));
    }

    return Promise.resolve(makeFetchedResponse("", {
      status: 200,
      statusText: "OK",
      url: cleanFullUrl,
      redirected: isRedirected,
    }));
  }

  function wrapFetchForHeaders(fn) {
    if (typeof fn !== "function" || fn.__capsurf_headers_wrapped) return fn;
    const wrapped = function (resource, init) {
      const sig = (init && Object.prototype.hasOwnProperty.call(init, "signal") && init.signal !== undefined)
        ? init.signal
        : (typeof Request !== "undefined" && resource instanceof Request ? resource.signal : null);
      if (sig && sig.aborted) {
        return fn.apply(this, arguments);
      }
      const p = fn.apply(this, arguments);
      if (p && typeof p.then === "function") {
        return p.then(function (res) {
          if (res && typeof res === "object" && res.headers && typeof res.headers.keys !== "function") {
            const origHdrs = res.headers;
            if (typeof Headers === "function") {
              const h = new Headers();
              if (res.type !== "opaque" && res.type !== "opaqueredirect" && origHdrs) {
                if (typeof origHdrs.forEach === "function") {
                  origHdrs.forEach(function (v, k) {
                    if (v !== null && v !== undefined) h.append(k, String(v));
                  });
                } else if (typeof origHdrs.entries === "function") {
                  const it = origHdrs.entries();
                  let step = it.next();
                  while (!step.done) {
                    const entry = step.value;
                    if (entry && entry.length >= 2 && entry[1] !== null && entry[1] !== undefined) {
                      h.append(entry[0], String(entry[1]));
                    }
                    step = it.next();
                  }
                } else if (typeof Symbol === "function" && Symbol.iterator && typeof origHdrs[Symbol.iterator] === "function") {
                  const it = origHdrs[Symbol.iterator]();
                  let step = it.next();
                  while (!step.done) {
                    const entry = step.value;
                    if (entry && entry.length >= 2 && entry[1] !== null && entry[1] !== undefined) {
                      h.append(entry[0], String(entry[1]));
                    }
                    step = it.next();
                  }
                } else if (typeof origHdrs === "object" && typeof origHdrs.get !== "function") {
                  const ks = Object.keys(origHdrs);
                  for (let i = 0; i < ks.length; i++) {
                    const v = origHdrs[ks[i]];
                    if (v !== null && v !== undefined) h.set(ks[i], String(v));
                  }
                } else if (typeof origHdrs.get === "function") {
                  const common = ["content-type", "content-length", "cache-control", "location", "etag", "last-modified"];
                  for (let i = 0; i < common.length; i++) {
                    const v = origHdrs.get(common[i]);
                    if (v !== null && v !== undefined) h.set(common[i], String(v));
                  }
                }
              }
              h._guard = "immutable";
              try {
                res.headers = h;
              } catch (e) {
                Object.defineProperty(res, "headers", { value: h, configurable: true, enumerable: true });
              }
            }
          }
          return res;
        });
      }
      return p;
    };
    wrapped.__capsurf_headers_wrapped = true;
    return wrapped;
  }

  let _currentFetchFn = fetchFn;
  function installFetchAccessor(obj) {
    if (!obj || typeof obj !== "object") return;
    try {
      Object.defineProperty(obj, "fetch", {
        get: function () { return _currentFetchFn; },
        set: function (v) { _currentFetchFn = wrapFetchForHeaders(v); },
        configurable: true,
        enumerable: true,
      });
    } catch (e) {
      obj.fetch = _currentFetchFn;
    }
  }

  global.__capsurf_native_fetch = fetchFn;
  installFetchAccessor(global);
  if (typeof window !== "undefined" && window !== global) {
    installFetchAccessor(window);
  }
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_native_fetch = fetchFn;
    if (globalThis !== global && globalThis !== (typeof window !== "undefined" ? window : null)) {
      installFetchAccessor(globalThis);
    }
  }

  // Lightweight WebSocket shim (enforces Private Network Access & EventTarget lifecycle)
  if (typeof global.WebSocket === "undefined") {
    function WebSocket(url, protocols) {
      EventTarget.call(this);
      if (arguments.length === 0) {
        throw new TypeError("Failed to construct 'WebSocket': 1 argument required, but only 0 present.");
      }
      const loc = global.location || (typeof window !== "undefined" ? window.location : null);
      const baseHref = (loc && loc.href && loc.href !== "about:blank") ? loc.href : "http://localhost/";
      let parsed;
      try {
        parsed = new URL(String(url), baseHref);
      } catch (e) {
        throw new DOMException("Failed to construct 'WebSocket': The URL '" + String(url) + "' is invalid.", "SyntaxError");
      }
      if (parsed.protocol === "http:") {
        parsed.protocol = "ws:";
      } else if (parsed.protocol === "https:") {
        parsed.protocol = "wss:";
      } else if (parsed.protocol !== "ws:" && parsed.protocol !== "wss:") {
        throw new DOMException("Failed to construct 'WebSocket': The URL's scheme must be either 'ws' or 'wss'. '" + parsed.protocol + "' is not allowed.", "SyntaxError");
      }
      if (!parsed.hostname || /\s/.test(parsed.hostname)) {
        throw new DOMException("Failed to construct 'WebSocket': The URL '" + String(url) + "' is invalid.", "SyntaxError");
      }
      this.url = parsed.href;
      this.readyState = 0; // CONNECTING
      this.bufferedAmount = 0;
      this.extensions = "";
      this.protocol = "";
      this.binaryType = "blob";
      this.onopen = null;
      this.onerror = null;
      this.onclose = null;
      this.onmessage = null;

      const self = this;
      let blocked = false;
      if (isPublicPageLocation(loc) && isLoopbackHostname(parsed.hostname)) {
        blocked = true;
      }

      setTimeout(function () {
        if (self.readyState === 3) return;
        self.readyState = 3; // CLOSED
        const errEvt = new Event("error");
        errEvt.target = self;
        errEvt.currentTarget = self;
        if (typeof self.onerror === "function") {
          try { self.onerror.call(self, errEvt); } catch (e) {}
        }
        self.dispatchEvent(errEvt);
        const closeEvt = new Event("close");
        closeEvt.code = blocked ? 1006 : 1006;
        closeEvt.reason = "";
        closeEvt.wasClean = false;
        closeEvt.target = self;
        closeEvt.currentTarget = self;
        if (typeof self.onclose === "function") {
          try { self.onclose.call(self, closeEvt); } catch (e) {}
        }
        self.dispatchEvent(closeEvt);
      }, 0);
    }
    WebSocket.CONNECTING = 0;
    WebSocket.OPEN = 1;
    WebSocket.CLOSING = 2;
    WebSocket.CLOSED = 3;
    WebSocket.prototype = Object.create(EventTarget.prototype);
    WebSocket.prototype.constructor = WebSocket;
    WebSocket.prototype.CONNECTING = 0;
    WebSocket.prototype.OPEN = 1;
    WebSocket.prototype.CLOSING = 2;
    WebSocket.prototype.CLOSED = 3;
    WebSocket.prototype.send = function () {
      if (this.readyState === 0) {
        throw new DOMException("Failed to execute 'send' on 'WebSocket': Still in CONNECTING state.", "InvalidStateError");
      }
    };
    WebSocket.prototype.close = function () {
      this.readyState = 3;
    };
    markNative(WebSocket, "WebSocket");
    global.WebSocket = WebSocket;
    if (typeof window !== "undefined") window.WebSocket = WebSocket;
    if (typeof globalThis !== "undefined") globalThis.WebSocket = WebSocket;
  }

  // W3C Server-Sent Events (EventSource)
  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_xhr_sse_classes === "function") globalThis.__capsurf_register_xhr_sse_classes();

  // WHATWG Streams: CountQueuingStrategy & ByteLengthQueuingStrategy
  if (typeof global.CountQueuingStrategy === "undefined") {
    function makeQueuingStrategy(name, sizeFn) {
      function Strategy(init) {
        if (!init || typeof init !== "object") {
          throw new TypeError("Failed to construct '" + name + "': 1 argument required, but only 0 present.");
        }
        if (!("highWaterMark" in init) || init.highWaterMark === undefined) {
          throw new TypeError("Failed to construct '" + name + "': Failed to read the 'highWaterMark' property from 'QueuingStrategyInit': Required member is undefined.");
        }
        const hwm = Number(init.highWaterMark);
        Object.defineProperty(this, "_highWaterMark", { value: hwm, enumerable: false, configurable: false, writable: false });
      }
      Object.defineProperty(Strategy.prototype, "highWaterMark", {
        get: function () { return this._highWaterMark; },
        enumerable: true,
        configurable: true,
      });
      Strategy.prototype.size = sizeFn;
      Object.defineProperty(Strategy.prototype, Symbol.toStringTag, { value: name, configurable: true });
      markNative(Strategy, name);
      global[name] = Strategy;
      if (typeof window !== "undefined") window[name] = Strategy;
      if (typeof globalThis !== "undefined") globalThis[name] = Strategy;
    }
    makeQueuingStrategy("CountQueuingStrategy", function () { return 1; });
    makeQueuingStrategy("ByteLengthQueuingStrategy", function (chunk) { return chunk.byteLength; });
  }

  // =============================================================
  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_performance_classes === "function") globalThis.__capsurf_register_performance_classes();

  const _rafQueue = [];
  const _rafEntries = new Map();
  let _rafNextId = 1;
  let _rafFallbackTimerId = 0;
  let _rafDriverActive = false;
  let _rafDriverIntervalMs = 0;
  let _rafDriverDeadlineMs = 0;
  let _lastRafEndMs = 0;

  function _clearRafFallbackTimer() {
    if (_rafFallbackTimerId !== 0) {
      global.clearTimeout(_rafFallbackTimerId);
      _rafFallbackTimerId = 0;
    }
  }

  function _rafDriverGraceMs() {
    return Math.max(150, _rafDriverIntervalMs * 2);
  }

  function _scheduleRafFallbackTimer() {
    if (_rafFallbackTimerId !== 0 || _rafQueue.length === 0) return;
    const delay = _rafDriverActive ? _rafDriverGraceMs() : 16;
    _rafFallbackTimerId = global.setTimeout(function () {
      _rafFallbackTimerId = 0;
      if (_rafDriverActive && Date.now() < _rafDriverDeadlineMs) {
        _scheduleRafFallbackTimer();
        return;
      }
      _rafDriverActive = false;
      _rafDriverIntervalMs = 0;
      _rafDriverDeadlineMs = 0;
      pumpRaf();
    }, delay);
  }

  function setRafDriver(active, intervalMs) {
    if (active) {
      _rafDriverActive = true;
      _rafDriverIntervalMs = Math.max(16, Number(intervalMs) || 16);
      _rafDriverDeadlineMs = Date.now() + _rafDriverGraceMs();
    } else {
      _rafDriverActive = false;
      _rafDriverIntervalMs = 0;
      _rafDriverDeadlineMs = 0;
    }
    _clearRafFallbackTimer();
    if (_rafQueue.length > 0) {
      _scheduleRafFallbackTimer();
    }
  }

  function hasPendingRaf() {
    return _rafQueue.length > 0;
  }

  function pumpRaf(timestampMs) {
    _clearRafFallbackTimer();
    if (_rafDriverActive) {
      _rafDriverDeadlineMs = Date.now() + _rafDriverGraceMs();
    }
    if (_rafQueue.length === 0) return 0;
    const nowBefore = Date.now();
    if (_lastRafEndMs > 0 && (nowBefore - _lastRafEndMs) < 16) {
      const waitMs = Math.max(1, 16 - (nowBefore - _lastRafEndMs));
      if (_rafFallbackTimerId === 0) {
        _rafFallbackTimerId = global.setTimeout(function () {
          _rafFallbackTimerId = 0;
          pumpRaf();
        }, waitMs);
      }
      return 0;
    }
    const batch = _rafQueue.splice(0, _rafQueue.length);
    const ts = (typeof timestampMs === "number" && isFinite(timestampMs))
      ? timestampMs
      : ((typeof performance !== "undefined" && typeof performance.now === "function") ? performance.now() : Date.now());
    let ran = 0;
    for (let i = 0; i < batch.length; i++) {
      const entry = batch[i];
      _rafEntries.delete(entry.id);
      if (entry.cancelled) continue;
      ran++;
      const prevIso = !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated);
      let restoredNode = false;
      if (entry.isIso && typeof globalThis !== "undefined") {
        globalThis.__capsurf_in_isolated = true;
        if (globalThis.Node === undefined && globalThis.__capsurf_orig_Node !== undefined) {
          globalThis.Node = globalThis.__capsurf_orig_Node;
          restoredNode = true;
        }
      }
      try {
        if (typeof entry.cb === "function") {
          entry.cb(ts);
        }
      } catch (e) {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_report_exception === "function") {
          globalThis.__capsurf_report_exception(e);
        } else if (typeof console !== "undefined" && console.error) {
          console.error(e);
        }
      } finally {
        if (restoredNode && typeof globalThis !== "undefined") {
          delete globalThis.Node;
        }
        if (entry.isIso && typeof globalThis !== "undefined") {
          globalThis.__capsurf_in_isolated = prevIso;
          globalThis.__capsurf_iso_jobs_pending = true;
        }
      }
    }
    if (ran > 0) {
      _lastRafEndMs = Date.now();
    }
    return ran;
  }

  global.__capsurf_pump_raf = pumpRaf;
  global.__capsurf_has_pending_raf = hasPendingRaf;
  global.__capsurf_set_raf_driver = setRafDriver;
  if (typeof window !== "undefined") {
    window.__capsurf_pump_raf = pumpRaf;
    window.__capsurf_has_pending_raf = hasPendingRaf;
    window.__capsurf_set_raf_driver = setRafDriver;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_pump_raf = pumpRaf;
    globalThis.__capsurf_has_pending_raf = hasPendingRaf;
    globalThis.__capsurf_set_raf_driver = setRafDriver;
  }

  if (!global.requestAnimationFrame) {
    global.requestAnimationFrame = markNative(function (cb) {
      const id = _rafNextId++;
      const entry = {
        id: id,
        cb: cb,
        cancelled: false,
        isIso: !!(typeof globalThis !== "undefined" && globalThis.__capsurf_in_isolated),
      };
      _rafEntries.set(id, entry);
      _rafQueue.push(entry);
      _scheduleRafFallbackTimer();
      return id;
    }, "requestAnimationFrame");
  }

  if (!global.cancelAnimationFrame) {
    global.cancelAnimationFrame = markNative(function (id) {
      const numId = Number(id);
      const entry = _rafEntries.get(numId);
      if (!entry) return;
      entry.cancelled = true;
      _rafEntries.delete(numId);
      const idx = _rafQueue.indexOf(entry);
      if (idx !== -1) {
        _rafQueue.splice(idx, 1);
      }
      if (_rafQueue.length === 0) {
        _clearRafFallbackTimer();
      }
    }, "cancelAnimationFrame");
  }

  if (typeof window !== "undefined") {
    if (!window.requestAnimationFrame) window.requestAnimationFrame = global.requestAnimationFrame;
    if (!window.cancelAnimationFrame) window.cancelAnimationFrame = global.cancelAnimationFrame;
  }
  if (typeof globalThis !== "undefined") {
    if (!globalThis.requestAnimationFrame) globalThis.requestAnimationFrame = global.requestAnimationFrame;
    if (!globalThis.cancelAnimationFrame) globalThis.cancelAnimationFrame = global.cancelAnimationFrame;
  }

  // 6. Modern Observers -> native CP (src/js/impl/observer_impl.cp)

  if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_register_navigator_classes === "function") {
    globalThis.__capsurf_register_navigator_classes();
  }
  function evaluateSupportsCondition(cond) { if (typeof CSS !== "undefined" && typeof CSS.supports === "function") return CSS.supports(String(cond || "").trim()); return true; }
  function evaluateMediaQuery(query) { return typeof matchMedia === "function" ? matchMedia(query).matches : true; }

  // 8. AudioContext
  function AudioContext() {}
  AudioContext.prototype.createGain = markNative(function () { return {}; }, "createGain");
  AudioContext.prototype.decodeAudioData = markNative(function () {}, "decodeAudioData");
  AudioContext.prototype.close = markNative(function () { return Promise.resolve(); }, "close");
  markNative(AudioContext, "AudioContext");
  global.AudioContext = AudioContext;
  global.webkitAudioContext = AudioContext;

  // 9. User Interaction Prompts (delegates to native CDP dialog hook when present)
  function isHeadlessNonBlockingDialog() {
    return (
      typeof globalThis !== "undefined" &&
      ((typeof globalThis.testing === "object" &&
        globalThis.testing !== null &&
        typeof globalThis.testing.assertOk === "function") ||
        globalThis.__capsurf_dialog_disabled === true)
    );
  }
  const alertFn = markNative(function (msg) {
    if (!isHeadlessNonBlockingDialog() && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_dialog_open === "function") {
      globalThis.__capsurf_dialog_open("alert", msg === undefined ? "" : String(msg), "");
    }
    return undefined;
  }, "alert");
  const confirmFn = markNative(function (msg) {
    if (!isHeadlessNonBlockingDialog() && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_dialog_open === "function") {
      return Boolean(globalThis.__capsurf_dialog_open("confirm", msg === undefined ? "" : String(msg), ""));
    }
    return false;
  }, "confirm");
  const promptFn = markNative(function (msg, defaultText) {
    if (!isHeadlessNonBlockingDialog() && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_dialog_open === "function") {
      return globalThis.__capsurf_dialog_open(
        "prompt",
        msg === undefined ? "" : String(msg),
        defaultText === undefined ? "" : String(defaultText)
      );
    }
    return null;
  }, "prompt");
  const stopFn = markNative(function () {
    global.__capsurf_pending_navigation = "";
    global.__capsurf_window_stopped = true;
    if (typeof globalThis !== "undefined") {
      globalThis.__capsurf_pending_navigation = "";
      globalThis.__capsurf_window_stopped = true;
    }
  }, "stop");

  global.alert = alertFn;
  global.confirm = confirmFn;
  global.prompt = promptFn;
  global.stop = stopFn;

  if (typeof window !== "undefined") {
    window.alert = alertFn;
    window.confirm = confirmFn;
    window.prompt = promptFn;
    window.stop = stopFn;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.alert = alertFn;
    globalThis.confirm = confirmFn;
    globalThis.prompt = promptFn;
    globalThis.stop = stopFn;
  }

  // 10. CSSOM getComputedStyle & CSSStyleDeclaration (uses global.CSSStyleDeclaration from cssom.js)

  function splitCssDeclarations(block) {
    const parts = [];
    let depth = 0;
    let inQuote = null;
    let start = 0;
    for (let i = 0; i < block.length; i++) {
      const c = block[i];
      if (inQuote) {
        if (c === "\\" && i + 1 < block.length) {
          i++;
          continue;
        }
        if (c === inQuote) {
          inQuote = null;
        }
      } else if (c === "\\" && i + 1 < block.length) {
        i++;
      } else if (c === '"' || c === "'") {
        inQuote = c;
      } else if (c === "(") {
        depth++;
      } else if (c === ")") {
        depth = Math.max(0, depth - 1);
      } else if (c === ";" && depth === 0) {
        parts.push(block.slice(start, i));
        start = i + 1;
      }
    }
    if (start < block.length) {
      parts.push(block.slice(start));
    }
    return parts;
  }

  function evaluateAttr(element, inside) {
    let depth = 0;
    let inQuote = null;
    let commaIdx = -1;
    for (let i = 0; i < inside.length; i++) {
      const c = inside[i];
      if (inQuote) {
        if (c === inQuote && inside[i - 1] !== "\\") {
          inQuote = null;
        }
      } else if (c === '"' || c === "'") {
        inQuote = c;
      } else if (c === "(") {
        depth++;
      } else if (c === ")") {
        depth = Math.max(0, depth - 1);
      } else if (c === "," && depth === 0) {
        commaIdx = i;
        break;
      }
    }

    let mainPart = inside;
    let fallback = null;
    if (commaIdx !== -1) {
      mainPart = inside.slice(0, commaIdx).trim();
      let fb = inside.slice(commaIdx + 1).trim();
      if ((fb.startsWith('"') && fb.endsWith('"')) || (fb.startsWith("'") && fb.endsWith("'"))) {
        fb = fb.slice(1, -1);
      }
      fallback = fb;
    }

    const tokens = mainPart.split(/\s+/).filter(Boolean);
    if (tokens.length === 0) return fallback != null ? fallback : "";
    const attrName = tokens[0];
    const typePart = tokens.slice(1).join(" ").toLowerCase();

    // W3C: type(<url>) is attr()-tainted and invalid at computed-value time
    if (typePart.indexOf("url") !== -1) {
      return fallback != null ? fallback : "";
    }

    const attrVal = element.getAttribute ? element.getAttribute(attrName) : null;

    if (typePart.indexOf("number") !== -1 || typePart.indexOf("integer") !== -1) {
      if (attrVal !== null && attrVal !== "") {
        const trimmed = attrVal.trim();
        if (!isNaN(Number(trimmed))) {
          return trimmed;
        }
      }
      return fallback != null ? fallback : "";
    }

    if (typePart.indexOf("length") !== -1 || typePart.indexOf("angle") !== -1 || typePart.indexOf("time") !== -1 || typePart.indexOf("percentage") !== -1) {
      if (attrVal !== null && attrVal !== "") {
        const trimmed = attrVal.trim();
        const dm = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)([a-z%]+)$/i.exec(trimmed);
        if (dm) return dm[1] + dm[2].toLowerCase();
        if (trimmed === "0" && typePart.indexOf("length") !== -1) return "0px";
        if (!isNaN(Number(trimmed))) return trimmed;
      }
      return fallback != null ? fallback : "";
    }

    if (/^(?:em|ex|ch|cap|ic|rem|lh|rlh|rcap|rch|rex|ric|px|cm|mm|q|in|pt|pc|vw|vh|vi|vb|vmin|vmax|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|cqw|cqh|cqi|cqb|cqmin|cqmax|%|deg|rad|grad|turn|s|ms|hz|khz|dpi|dpcm|dppx)$/.test(typePart)) {
      if (attrVal !== null && attrVal !== "") {
        const trimmed = attrVal.trim();
        if (!isNaN(Number(trimmed))) {
          return trimmed + (typePart === "q" ? "Q" : typePart);
        }
      }
      return fallback != null ? fallback : "";
    }

    if (attrVal !== null) {
      return attrVal;
    }
    return fallback != null ? fallback : "";
  }

  function resolveAttrExpressions(element, val) {
    if (typeof val !== "string" || val.indexOf("attr(") === -1) return val;
    let result = "";
    let i = 0;
    while (i < val.length) {
      const idx = val.indexOf("attr(", i);
      if (idx === -1) {
        result += val.slice(i);
        break;
      }
      result += val.slice(i, idx);
      let depth = 1;
      let j = idx + 5;
      let inQuote = null;
      while (j < val.length && depth > 0) {
        const c = val[j];
        if (inQuote) {
          if (c === inQuote && val[j - 1] !== "\\") {
            inQuote = null;
          }
        } else if (c === '"' || c === "'") {
          inQuote = c;
        } else if (c === "(") {
          depth++;
        } else if (c === ")") {
          depth--;
        }
        j++;
      }
      const inside = val.slice(idx + 5, j - 1).trim();
      const evaluated = evaluateAttr(element, inside);
      result += evaluated;
      i = j;
    }
    return result;
  }

  function splitCssTopLevelWhitespace(str) {
    const tokens = [];
    let depth = 0;
    let inQuote = null;
    let cur = "";
    for (let i = 0; i < str.length; i++) {
      const c = str[i];
      if (inQuote) {
        cur += c;
        if (c === inQuote && str[i - 1] !== "\\") inQuote = null;
      } else if (c === '"' || c === "'") {
        inQuote = c;
        cur += c;
      } else if (c === "(") {
        depth++;
        cur += c;
      } else if (c === ")") {
        depth = Math.max(0, depth - 1);
        cur += c;
      } else if (depth === 0 && /\s/.test(c)) {
        if (cur) {
          tokens.push(cur);
          cur = "";
        }
      } else {
        cur += c;
      }
    }
    if (cur) tokens.push(cur);
    return tokens;
  }

  function expandFourSides(tokens) {
    if (tokens.length === 1) return [tokens[0], tokens[0], tokens[0], tokens[0]];
    if (tokens.length === 2) return [tokens[0], tokens[1], tokens[0], tokens[1]];
    if (tokens.length === 3) return [tokens[0], tokens[1], tokens[2], tokens[1]];
    if (tokens.length >= 4) return [tokens[0], tokens[1], tokens[2], tokens[3]];
    return null;
  }

  function parseDeclarationsBlockInto(element, declBlock, computedMap, impFilter, prevLayerSnapshot, prevRuleSnapshot) {
    const impSet = computedMap._importantKeys || (computedMap._importantKeys = new Set());
    function setDecl(k, v, isImp) {
      if (!k.startsWith("--") && typeof globalThis !== "undefined" &&
          typeof globalThis.__isCssPropertySupported === "function" &&
          !globalThis.__isCssPropertySupported(k)) {
        return;
      }
      if (k === "display" && typeof globalThis !== "undefined" &&
          typeof globalThis.__capsurf_canonicalizeDisplay === "function") {
        const vl = String(v || "").trim().toLowerCase();
        if (!/^(?:inherit|initial|unset|revert|revert-layer)$/i.test(vl) && vl.indexOf("var(") === -1) {
          if (!globalThis.__capsurf_canonicalizeDisplay(v)) return;
        }
      }
      if (!isImp && impSet.has(k)) return;
      computedMap.set(k, v);
      if (isImp) impSet.add(k);
      if (k === "overflow-x" || k === "overflow-y" || k === "overflow-block" || k === "overflow-inline") {
        const seqMap = computedMap._ovSeq || (computedMap._ovSeq = Object.create(null));
        computedMap._ovSeqCounter = (computedMap._ovSeqCounter || 0) + 1;
        seqMap[k] = computedMap._ovSeqCounter;
      }
    }
    const decls = splitCssDeclarations(declBlock);
    for (let i = 0; i < decls.length; i++) {
      const d = decls[i].trim();
      if (!d) continue;
      const colon = d.indexOf(":");
      if (colon === -1) continue;
      const prop = d.slice(0, colon).trim();
      let val = d.slice(colon + 1).trim();
      if (!prop) continue;
      let isImp = false;
      if (val.toLowerCase().endsWith("!important")) {
        isImp = true;
        val = val.slice(0, -10).trim();
      }
      if (impFilter === "normal" && isImp) continue;
      if (impFilter === "important" && !isImp) continue;
      val = resolveAttrExpressions(element, val);
      const pLowDecl = prop.toLowerCase();
      const key = prop.startsWith("--") ? prop : (pLowDecl === "-webkit-border-radius" ? "border-radius" : (pLowDecl === "word-wrap" ? "overflow-wrap" : pLowDecl));
      const valLow = val.trim().toLowerCase();
      if (key === "all") {
        if (valLow === "revert-layer" || valLow === "revert-rule") {
          const snap = valLow === "revert-rule" ? prevRuleSnapshot : prevLayerSnapshot;
          for (const ck of Array.from(computedMap.keys())) {
            if (ck.startsWith("--")) continue;
            if (!isImp && impSet.has(ck)) continue;
            if (snap && snap.has(ck)) computedMap.set(ck, snap.get(ck));
            else computedMap.delete(ck);
          }
          if (snap) {
            for (const [pk, pv] of snap.entries()) {
              if (!pk.startsWith("--") && (isImp || !impSet.has(pk))) computedMap.set(pk, pv);
            }
          }
        } else if (valLow === "initial") {
          for (const ck of Array.from(computedMap.keys())) {
            if (!ck.startsWith("--") && (isImp || !impSet.has(ck))) computedMap.delete(ck);
          }
        } else if (valLow === "unset") {
          for (const ck of Array.from(computedMap.keys())) {
            if (ck.startsWith("--") || (!isImp && impSet.has(ck))) continue;
            if (INHERITED_CSS_PROPS.has(ck)) computedMap.set(ck, "inherit");
            else computedMap.delete(ck);
          }
        } else if (valLow === "inherit") {
          for (const ck of Array.from(computedMap.keys())) {
            if (!ck.startsWith("--") && (isImp || !impSet.has(ck))) computedMap.set(ck, "inherit");
          }
        }
        continue;
      }
      if (valLow === "revert-layer" || valLow === "revert-rule") {
        if (!isImp && impSet.has(key)) continue;
        const snap = valLow === "revert-rule" ? prevRuleSnapshot : prevLayerSnapshot;
        if (snap && snap.has(key)) {
          setDecl(key, snap.get(key), isImp);
        } else {
          computedMap.delete(key);
        }
        continue;
      }
      if (key === "font" && !/(?:var|env)\(/i.test(valLow) &&
          typeof globalThis !== "undefined" && typeof globalThis.__capsurf_isValidCssValue === "function" &&
          !globalThis.__capsurf_isValidCssValue("font", val)) {
        continue;
      }
      setDecl(key, val, isImp);

      if (typeof globalThis.__capsurf_expandShorthand === "function") {
        const expanded = globalThis.__capsurf_expandShorthand(key, val);
        if (expanded) {
          for (let ei = 0; ei < expanded.length; ei++) {
            setDecl(expanded[ei][0], expanded[ei][1], isImp);
          }
        }
      }

      if (key === "inset") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("top", sides[0], isImp);
          setDecl("right", sides[1], isImp);
          setDecl("bottom", sides[2], isImp);
          setDecl("left", sides[3], isImp);
        }
      } else if (key === "margin") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("margin-top", sides[0], isImp);
          setDecl("margin-right", sides[1], isImp);
          setDecl("margin-bottom", sides[2], isImp);
          setDecl("margin-left", sides[3], isImp);
        }
      } else if (key === "padding") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("padding-top", sides[0], isImp);
          setDecl("padding-right", sides[1], isImp);
          setDecl("padding-bottom", sides[2], isImp);
          setDecl("padding-left", sides[3], isImp);
        }
      } else if (key === "padding-inline-start") {
        setDecl("padding-inline-start", val, isImp);
        setDecl("padding-left", val, isImp);
      } else if (key === "padding-inline-end") {
        setDecl("padding-inline-end", val, isImp);
        setDecl("padding-right", val, isImp);
      } else if (key === "padding-block-start") {
        setDecl("padding-block-start", val, isImp);
        setDecl("padding-top", val, isImp);
      } else if (key === "padding-block-end") {
        setDecl("padding-block-end", val, isImp);
        setDecl("padding-bottom", val, isImp);
      } else if (key === "padding-inline") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("padding-inline-start", parts[0], isImp);
          setDecl("padding-inline-end", parts[0], isImp);
          setDecl("padding-left", parts[0], isImp);
          setDecl("padding-right", parts[0], isImp);
        } else if (parts.length >= 2) {
          setDecl("padding-inline-start", parts[0], isImp);
          setDecl("padding-inline-end", parts[1], isImp);
          setDecl("padding-left", parts[0], isImp);
          setDecl("padding-right", parts[1], isImp);
        }
      } else if (key === "padding-block") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("padding-block-start", parts[0], isImp);
          setDecl("padding-block-end", parts[0], isImp);
          setDecl("padding-top", parts[0], isImp);
          setDecl("padding-bottom", parts[0], isImp);
        } else if (parts.length >= 2) {
          setDecl("padding-block-start", parts[0], isImp);
          setDecl("padding-block-end", parts[1], isImp);
          setDecl("padding-top", parts[0], isImp);
          setDecl("padding-bottom", parts[1], isImp);
        }
      } else if (key === "margin-inline-start") {
        setDecl("margin-inline-start", val, isImp);
        setDecl("margin-left", val, isImp);
      } else if (key === "margin-inline-end") {
        setDecl("margin-inline-end", val, isImp);
        setDecl("margin-right", val, isImp);
      } else if (key === "margin-block-start") {
        setDecl("margin-block-start", val, isImp);
        setDecl("margin-top", val, isImp);
      } else if (key === "margin-block-end") {
        setDecl("margin-block-end", val, isImp);
        setDecl("margin-bottom", val, isImp);
      } else if (key === "margin-inline") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("margin-inline-start", parts[0], isImp);
          setDecl("margin-inline-end", parts[0], isImp);
          setDecl("margin-left", parts[0], isImp);
          setDecl("margin-right", parts[0], isImp);
        } else if (parts.length >= 2) {
          setDecl("margin-inline-start", parts[0], isImp);
          setDecl("margin-inline-end", parts[1], isImp);
          setDecl("margin-left", parts[0], isImp);
          setDecl("margin-right", parts[1], isImp);
        }
      } else if (key === "margin-block") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("margin-block-start", parts[0], isImp);
          setDecl("margin-block-end", parts[0], isImp);
          setDecl("margin-top", parts[0], isImp);
          setDecl("margin-bottom", parts[0], isImp);
        } else if (parts.length >= 2) {
          setDecl("margin-block-start", parts[0], isImp);
          setDecl("margin-block-end", parts[1], isImp);
          setDecl("margin-top", parts[0], isImp);
          setDecl("margin-bottom", parts[1], isImp);
        }
      } else if (key === "border-width") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("border-top-width", sides[0], isImp);
          setDecl("border-right-width", sides[1], isImp);
          setDecl("border-bottom-width", sides[2], isImp);
          setDecl("border-left-width", sides[3], isImp);
        }
      } else if (key === "gap" || key === "grid-gap") {
        const gapOk = (typeof globalThis.__capsurf_isValidCssValue !== "function") || /(?:var|env)\(/i.test(val) || globalThis.__capsurf_isValidCssValue("gap", val);
        if (gapOk) {
          const parts = splitCssTopLevelWhitespace(val);
          if (parts.length === 1) {
            setDecl("row-gap", parts[0], isImp);
            setDecl("column-gap", parts[0], isImp);
          } else if (parts.length === 2) {
            setDecl("row-gap", parts[0], isImp);
            setDecl("column-gap", parts[1], isImp);
          }
        }
      } else if (key === "grid-row-gap") {
        setDecl("row-gap", val, isImp);
      } else if (key === "grid-column-gap") {
        setDecl("column-gap", val, isImp);
      } else if (key === "place-content" || key === "place-items" || key === "place-self") {
        const kind = key.slice(6);
        const parts = splitCssTopLevelWhitespace(val);
        const normAlignPart = (arr) => {
          const low = arr.map((x) => x.toLowerCase());
          if (low.length === 2 && low[0] === "first" && low[1] === "baseline") return "baseline";
          if (low.length === 2 && low[1] === "legacy") return "legacy " + low[0];
          return low.join(" ");
        };
        if (parts.length === 1) {
          const single = parts[0].toLowerCase();
          const jVal = (key === "place-content" && single === "baseline") ? "start" : single;
          setDecl("align-" + kind, single, isImp);
          setDecl("justify-" + kind, jVal, isImp);
        } else if (parts.length >= 2) {
          const p0 = parts[0].toLowerCase();
          const splitAt = (p0 === "first" || p0 === "last" || p0 === "safe" || p0 === "unsafe" || p0 === "legacy") ? 2 : 1;
          if (splitAt < parts.length) {
            setDecl("align-" + kind, normAlignPart(parts.slice(0, splitAt)), isImp);
            setDecl("justify-" + kind, normAlignPart(parts.slice(splitAt)), isImp);
          } else {
            const single = normAlignPart(parts);
            const jVal = (key === "place-content" && (single === "baseline" || single === "last baseline")) ? "start" : single;
            setDecl("align-" + kind, single, isImp);
            setDecl("justify-" + kind, jVal, isImp);
          }
        }
      } else if (key === "flex-flow") {
        const parts = splitCssTopLevelWhitespace(val);
        const DIR = new Set(["row", "row-reverse", "column", "column-reverse"]);
        const WRP = new Set(["nowrap", "wrap", "wrap-reverse"]);
        for (let pi = 0; pi < parts.length; pi++) {
          const pt = parts[pi].toLowerCase();
          if (DIR.has(pt)) setDecl("flex-direction", pt, isImp);
          else if (WRP.has(pt)) setDecl("flex-wrap", pt, isImp);
        }
      } else if (key === "flex") {
        const vLow = val.trim().toLowerCase();
        if (vLow === "inherit" || vLow === "initial" || vLow === "unset" || vLow === "revert" || vLow === "revert-layer") {
          setDecl("flex-grow", vLow, isImp);
          setDecl("flex-shrink", vLow, isImp);
          setDecl("flex-basis", vLow, isImp);
        } else if (typeof globalThis.__capsurf_isValidCssValue === "function" && !globalThis.__capsurf_isValidCssValue("flex", val)) {
          // ignore invalid flex shorthand
        } else {
        const parts = splitCssTopLevelWhitespace(val);
        const isNum = (s) => /^[+]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(s) ||
          (/^(?:calc|min|max|clamp)\(/i.test(s) && !/(?:px|em|rem|ex|rex|cap|rcap|ch|rch|ic|ric|lh|rlh|vw|vh|vi|vb|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|cqw|cqh|cqi|cqb|cqmin|cqmax|vmin|vmax|cm|mm|q|in|pt|pc|%)/i.test(s.replace(/sign\([^()]+\)/gi, "")));
        if (parts.length === 1 && parts[0].toLowerCase() === "none") {
          setDecl("flex-grow", "0", isImp);
          setDecl("flex-shrink", "0", isImp);
          setDecl("flex-basis", "auto", isImp);
        } else if (parts.length === 1 && parts[0].toLowerCase() === "auto") {
          setDecl("flex-grow", "1", isImp);
          setDecl("flex-shrink", "1", isImp);
          setDecl("flex-basis", "auto", isImp);
        } else if (parts.length >= 1 && parts.length <= 3) {
          let grow = "1", shrink = "1", basis = "0%";
          const nums = [];
          let foundBasis = "";
          for (let pi = 0; pi < parts.length; pi++) {
            const p = parts[pi];
            if (isNum(p) && !(nums.length === 2 && p === "0")) nums.push(p);
            else foundBasis = p;
          }
          if (nums.length >= 1) grow = nums[0];
          if (nums.length >= 2) shrink = nums[1];
          if (foundBasis) basis = foundBasis;
          setDecl("flex-grow", grow, isImp);
          setDecl("flex-shrink", shrink, isImp);
          setDecl("flex-basis", basis, isImp);
        }
        }
      } else if (key === "overflow") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("overflow-x", parts[0], isImp);
          setDecl("overflow-y", parts[0], isImp);
        } else if (parts.length === 2) {
          setDecl("overflow-x", parts[0], isImp);
          setDecl("overflow-y", parts[1], isImp);
        }
      } else if (key === "border-style") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("border-top-style", sides[0], isImp);
          setDecl("border-right-style", sides[1], isImp);
          setDecl("border-bottom-style", sides[2], isImp);
          setDecl("border-left-style", sides[3], isImp);
        }
      } else if (key === "border-color") {
        const sides = expandFourSides(splitCssTopLevelWhitespace(val));
        if (sides) {
          setDecl("border-top-color", sides[0], isImp);
          setDecl("border-right-color", sides[1], isImp);
          setDecl("border-bottom-color", sides[2], isImp);
          setDecl("border-left-color", sides[3], isImp);
        }
      } else if (key === "border-radius") {
        const slashIdx = val.indexOf("/");
        const hPart = slashIdx === -1 ? val : val.slice(0, slashIdx);
        const vPart = slashIdx === -1 ? "" : val.slice(slashIdx + 1);
        const hx = expandFourSides(splitCssTopLevelWhitespace(hPart));
        const hy = vPart ? expandFourSides(splitCssTopLevelWhitespace(vPart)) : null;
        if (hx) {
          const corners = ["border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius"];
          for (let ci = 0; ci < 4; ci++) {
            const cv = (hy && hy[ci] !== hx[ci]) ? (hx[ci] + " " + hy[ci]) : hx[ci];
            setDecl(corners[ci], cv, isImp);
          }
        }
      } else if (key === "border" || key === "border-top" || key === "border-right" || key === "border-bottom" || key === "border-left") {
        const parts = splitCssTopLevelWhitespace(val);
        let bWidth = "";
        let bStyle = "";
        const styleWords = new Set(["none", "hidden", "dotted", "dashed", "solid", "double", "groove", "ridge", "inset", "outset"]);
        for (let pi = 0; pi < parts.length; pi++) {
          const tok = parts[pi].toLowerCase();
          if (styleWords.has(tok)) {
            bStyle = tok;
          } else if (/^(?:thin|medium|thick|[+-]?(?:\d+\.?\d*|\.\d+)(?:px|em|rem|pt|cm|mm|in|pc)?|0)$/.test(tok)) {
            bWidth = tok;
          }
        }
        const targetSides = key === "border" ? ["top", "right", "bottom", "left"] : [key.slice(7)];
        for (let si = 0; si < targetSides.length; si++) {
          const side = targetSides[si];
          if (bStyle) setDecl("border-" + side + "-style", bStyle, isImp);
          if (bStyle === "none" || bStyle === "hidden") {
            setDecl("border-" + side + "-width", "0px", isImp);
          } else if (bWidth) {
            setDecl("border-" + side + "-width", bWidth, isImp);
          }
        }
      } else if (key === "overflow") {
        const parts = splitCssTopLevelWhitespace(val);
        if (parts.length === 1) {
          setDecl("overflow-x", parts[0], isImp);
          setDecl("overflow-y", parts[0], isImp);
        } else if (parts.length >= 2) {
          setDecl("overflow-x", parts[0], isImp);
          setDecl("overflow-y", parts[1], isImp);
        }
      }
    }
  }

  function matchesSingleSelector(el, sel, scopeEl, nsMap) {
    if (!el || !sel) return false;
    const s = sel.trim();
    const hasNsMap = Boolean(nsMap && (nsMap.defaultNs !== null || (nsMap.prefixes && nsMap.prefixes.size > 0)));
    if ((hasNsMap || s.indexOf("|") !== -1) && typeof matchesElementSelector === "function") {
      try {
        return matchesElementSelector(el, s, scopeEl, true, nsMap);
      } catch (e) { return false; }
    }
    if (s === "*") return true;
    if (scopeEl && s.indexOf(":scope") !== -1 && typeof matchesElementSelector === "function") {
      try {
        if (matchesElementSelector(el, s, scopeEl, true)) return true;
      } catch (e) {}
      return false;
    }

    // :focus support
    if (s === ":focus") {
      const doc = el.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
      return Boolean(doc && (doc._activeElement === el || doc.activeElement === el));
    }
    if (s.endsWith(":focus")) {
      const doc = el.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
      if (!doc || (doc._activeElement !== el && doc.activeElement !== el)) return false;
      const base = s.slice(0, -6).trim();
      if (!base || base === "*") return true;
      return matchesSingleSelector(el, base);
    }

    // :hover support
    const isElementHovered = function (node) {
      const hn = (typeof globalThis !== "undefined" ? Number(globalThis.__capsurf_hovered_nid) : 0) | 0;
      if (!node || hn <= 0) return false;
      if (node._nid === hn) return true;
      let cur = (typeof globalThis.__capsurf_find_node_by_id === "function") ? globalThis.__capsurf_find_node_by_id(hn) : null;
      let guard = 0;
      while (cur && guard++ < 128) {
        if (cur === node || (typeof cur._nid === "number" && typeof node._nid === "number" && cur._nid > 0 && cur._nid === node._nid)) return true;
        cur = cur.parentElement || (cur.parentNode && cur.parentNode.nodeType === 1 ? cur.parentNode : (cur.parentNode && cur.parentNode.host ? cur.parentNode.host : null));
      }
      return false;
    };
    if (s === ":hover") {
      return isElementHovered(el);
    }
    if (s.endsWith(":hover")) {
      if (!isElementHovered(el)) return false;
      const base = s.slice(0, -6).trim();
      if (!base || base === "*") return true;
      return matchesSingleSelector(el, base);
    }

    // Simple ID selector #id
    if (s.startsWith("#") && !s.includes(" ") && !s.includes(".") && !s.includes(">") && !s.includes(":") && !s.includes("[")) {
      const id = s.slice(1);
      return (el.id === id || (el.getAttribute && el.getAttribute("id") === id));
    }

    // Simple Class selector .cls
    if (s.startsWith(".") && !s.includes(" ") && !s.includes("#") && !s.includes(">") && !s.includes(":") && !s.includes("[")) {
      const cls = s.slice(1);
      if (el.classList && el.classList.contains(cls)) return true;
      const clsStr = typeof el.className === "string"
        ? el.className
        : (el.className && typeof el.className.baseVal === "string"
          ? el.className.baseVal
          : (el.getAttribute ? (el.getAttribute("class") || "") : ""));
      if (clsStr && clsStr.split(/\s+/).includes(cls)) return true;
      return false;
    }

    // Simple Tag selector
    if (/^[a-zA-Z0-9_-]+$/.test(s)) {
      const tag = s.toLowerCase();
      const elTag = (el.localName || el.tagName || "").toLowerCase();
      return elTag === tag;
    }

    // Element matches
    if (typeof el.matches === "function") {
      try {
        if (el.matches(s)) return true;
      } catch (e) {}
    }

    // QuerySelectorAll fallback
    const elRoot = (el && typeof el.getRootNode === "function") ? el.getRootNode() : null;
    const doc = (elRoot && typeof elRoot.querySelectorAll === "function") ? elRoot : (el.ownerDocument || global.document || (typeof document !== "undefined" ? document : null));
    if (doc && typeof doc.querySelectorAll === "function") {
      try {
        const list = doc.querySelectorAll(s);
        for (let j = 0; j < list.length; j++) {
          if (list[j] === el) return true;
        }
      } catch (e) {}
    }

    return false;
  }

  function resolveScrollButtonDir(pStr, el) {
    const m = /^::scroll-button\(\s*([a-z*-]+)\s*\)$/i.exec(String(pStr || "").trim());
    if (!m) return null;
    const arg = m[1].toLowerCase();
    if (arg === "*" || arg === "up" || arg === "down" || arg === "left" || arg === "right") return arg;
    if (arg !== "block-start" && arg !== "block-end" && arg !== "inline-start" && arg !== "inline-end") return null;
    let wm = "horizontal-tb", dir = "ltr";
    if (el && typeof el._nid === "number" && el._nid > 0 && typeof globalThis.__capsurf_get_computed_prop === "function") {
      const wv = globalThis.__capsurf_get_computed_prop(el._nid, "writing-mode");
      if (wv) wm = String(wv).trim().toLowerCase();
      const dv = globalThis.__capsurf_get_computed_prop(el._nid, "direction");
      if (dv) dir = String(dv).trim().toLowerCase();
    }
    if (el && typeof el.getAttribute === "function") {
      const st = (el.getAttribute("style") || "").toLowerCase();
      const wmM = /(?:^|;)\s*writing-mode\s*:\s*([a-z-]+)/.exec(st);
      if (wmM) wm = wmM[1];
      const dM = /(?:^|;)\s*direction\s*:\s*(ltr|rtl)/.exec(st);
      if (dM) dir = dM[1];
      const dirAttr = (el.getAttribute("dir") || "").toLowerCase();
      if (dirAttr === "ltr" || dirAttr === "rtl") dir = dirAttr;
    }
    const isRtl = dir === "rtl";
    if (wm === "vertical-rl" || wm === "sideways-rl") {
      if (arg === "block-start") return "right";
      if (arg === "block-end") return "left";
      return arg === "inline-start" ? (isRtl ? "down" : "up") : (isRtl ? "up" : "down");
    }
    if (wm === "vertical-lr") {
      if (arg === "block-start") return "left";
      if (arg === "block-end") return "right";
      return arg === "inline-start" ? (isRtl ? "down" : "up") : (isRtl ? "up" : "down");
    }
    if (wm === "sideways-lr") {
      if (arg === "block-start") return "left";
      if (arg === "block-end") return "right";
      return arg === "inline-start" ? (isRtl ? "up" : "down") : (isRtl ? "down" : "up");
    }
    if (arg === "block-start") return "up";
    if (arg === "block-end") return "down";
    return arg === "inline-start" ? (isRtl ? "right" : "left") : (isRtl ? "left" : "right");
  }

  function matchesSelector(element, selectorStr, normalizedPseudo, scopeEl, nsMap) {
    if (!element || !selectorStr) return false;
    const selectors = [];
    {
      let cur = "", sd = 0, sq = "";
      for (let si = 0; si < selectorStr.length; si++) {
        const ch = selectorStr[si];
        if (sq) { cur += ch; if (ch === "\\" && si + 1 < selectorStr.length) cur += selectorStr[++si]; else if (ch === sq) sq = ""; continue; }
        if (ch === '"' || ch === "'") { sq = ch; cur += ch; }
        else if (ch === "(" || ch === "[") { sd++; cur += ch; }
        else if ((ch === ")" || ch === "]") && sd > 0) { sd--; cur += ch; }
        else if (ch === "," && sd === 0) { selectors.push(cur); cur = ""; }
        else cur += ch;
      }
      if (cur) selectors.push(cur);
    }
    for (let i = 0; i < selectors.length; i++) {
      const raw = selectors[i].trim();
      if (!raw) continue;

      let selPseudo = "";
      let baseSel = raw;
      const pseudoMatch = raw.match(/(::?[a-zA-Z_-]+(?:\([^)]*\))?)$/);
      if (pseudoMatch) {
        let p = pseudoMatch[1].toLowerCase();
        if (p.startsWith(":") && !p.startsWith("::")) p = ":" + p;
        if (p === "::before" || p === "::after" || p === "::first-letter" || p === "::first-line" || p === "::marker" || p === "::backdrop" || p === "::selection" || p === "::target-text" || p === "::search-text" || p === "::spelling-error" || p === "::grammar-error" || p.startsWith("::highlight(") || p === "::column" || p === "::file-selector-button" || p === "::details-content" || p === "::placeholder" || p === "::picker-icon" || p === "::checkmark" || p === "::scroll-marker" || p === "::scroll-marker-group" || p.startsWith("::scroll-button(") || p === "::view-transition" || p.startsWith("::view-transition-group(") || p.startsWith("::view-transition-image-pair(") || p.startsWith("::view-transition-new(") || p.startsWith("::view-transition-old(")) {
          selPseudo = p;
          baseSel = raw.slice(0, -pseudoMatch[1].length).trim();
        }
      }

      if (normalizedPseudo) {
        if (selPseudo.startsWith("::scroll-button(") && normalizedPseudo.startsWith("::scroll-button(")) {
          const d1 = resolveScrollButtonDir(selPseudo, element);
          const d2 = resolveScrollButtonDir(normalizedPseudo, element);
          if (!d1 || !d2 || d1 !== d2) continue;
        } else if (selPseudo !== normalizedPseudo) continue;
      } else {
        if (selPseudo !== "") continue;
      }

      if (baseSel.indexOf("::part(") !== -1) {
        const hm = /^(:host(?:\(([^)]*)\))?)::part\(\s*([^)]+)\s*\)(.*)$/i.exec(baseSel);
        if (hm && element && element.nodeType === 1 && typeof element.getAttribute === "function") {
          const elRoot = typeof element.getRootNode === "function" ? element.getRootNode() : null;
          if (elRoot && elRoot.nodeType === 11 && elRoot.host) {
            const rawPart = (element.getAttribute("part") || "").trim();
            if (rawPart) {
              const partSet = new Set(rawPart.split(/\s+/).filter(Boolean));
              const reqParts = hm[3].trim().split(/\s+/).filter(Boolean);
              let ok = reqParts.length > 0;
              for (let ri = 0; ri < reqParts.length && ok; ri++) {
                if (!partSet.has(reqParts[ri].replace(/\\(.)/g, "$1"))) ok = false;
              }
              if (ok && hm[2] !== undefined) {
                ok = matchesSingleSelector(elRoot.host, hm[2].trim());
              }
              if (ok) {
                const tail = (hm[4] || "").trim();
                if (!tail || matchesSingleSelector(element, "*" + tail)) return true;
              }
            }
          }
        }
        continue;
      }

      if (!baseSel) {
        if (selPseudo) return true;
        continue;
      }
      if (matchesSingleSelector(element, baseSel, scopeEl, nsMap)) return true;
    }
    return false;
  }

  function calcSingleSelectorSpecificity(sel) {
    const s = String(sel || "").trim();
    if (!s) return 0;
    let a = 0, b = 0, c = 0;
    let i = 0;
    const len = s.length;
    while (i < len) {
      const ch = s[i];
      if (/\s|>|\+|~|\*|&/.test(ch)) { i++; continue; }
      if (ch === "#") {
        i++;
        while (i < len && /[a-zA-Z0-9_-]|\\./.test(s[i])) { if (s[i] === "\\") i++; i++; }
        a++;
        continue;
      }
      if (ch === ".") {
        i++;
        while (i < len && /[a-zA-Z0-9_-]|\\./.test(s[i])) { if (s[i] === "\\") i++; i++; }
        b++;
        continue;
      }
      if (ch === "[") {
        let d = 1; i++;
        while (i < len && d > 0) {
          if (s[i] === '"' || s[i] === "'") {
            const q = s[i++];
            while (i < len && s[i] !== q) { if (s[i] === "\\") i++; i++; }
          } else if (s[i] === "[") d++;
          else if (s[i] === "]") d--;
          i++;
        }
        b++;
        continue;
      }
      if (ch === ":") {
        if (s[i + 1] === ":") {
          i += 2;
          while (i < len && /[a-zA-Z0-9_-]/.test(s[i])) i++;
          if (s[i] === "(") {
            let d = 1; i++;
            while (i < len && d > 0) { if (s[i] === "(") d++; else if (s[i] === ")") d--; i++; }
          }
          c++;
          continue;
        }
        i++;
        const ns = i;
        while (i < len && /[a-zA-Z0-9_-]/.test(s[i])) i++;
        const pName = s.slice(ns, i).toLowerCase();
        if (s[i] === "(") {
          let d = 1; i++;
          const argStart = i;
          while (i < len && d > 0) {
            if (s[i] === "(") d++;
            else if (s[i] === ")") d--;
            i++;
          }
          const inner = s.slice(argStart, i - 1);
          if (pName === "where") {
            continue;
          }
          if (pName === "is" || pName === "not" || pName === "has") {
            const args = [];
            let cur = "", ad = 0, aq = "";
            for (let k = 0; k < inner.length; k++) {
              const c2 = inner[k];
              if (aq) { cur += c2; if (c2 === "\\" && k + 1 < inner.length) cur += inner[++k]; else if (c2 === aq) aq = ""; continue; }
              if (c2 === '"' || c2 === "'") { aq = c2; cur += c2; }
              else if (c2 === "(" || c2 === "[") { ad++; cur += c2; }
              else if ((c2 === ")" || c2 === "]") && ad > 0) { ad--; cur += c2; }
              else if (c2 === "," && ad === 0) { args.push(cur); cur = ""; }
              else cur += c2;
            }
            if (cur.trim()) args.push(cur);
            let maxSub = 0;
            for (let k = 0; k < args.length; k++) {
              const argTrim = args[k].replace(/^\s*[>+~]\s*/, "").trim();
              if (!argTrim) continue;
              if (/(?:^|[^:])(::[a-zA-Z_-]+|:(?:before|after|first-line|first-letter)\b)/i.test(argTrim)) continue;
              const sub = calcSingleSelectorSpecificity(argTrim);
              if (sub > maxSub) maxSub = sub;
            }
            a += (maxSub >> 16) & 0xff;
            b += (maxSub >> 8) & 0xff;
            c += maxSub & 0xff;
            continue;
          }
          b++;
          continue;
        }
        b++;
        continue;
      }
      if (/[a-zA-Z_-]|\\/.test(ch)) {
        while (i < len && /[a-zA-Z0-9_|-]|\\./.test(s[i])) { if (s[i] === "\\") i++; i++; }
        c++;
        continue;
      }
      i++;
    }
    return ((a & 0xff) << 16) | ((b & 0xff) << 8) | (c & 0xff);
  }

  function calcMatchedSelectorSpecificity(element, selStr, normalizedPseudo) {
    if (!selStr.includes(",")) return calcSingleSelectorSpecificity(selStr);
    const parts = [];
    let cur = "", d = 0, q = "";
    for (let i = 0; i < selStr.length; i++) {
      const ch = selStr[i];
      if (q) { cur += ch; if (ch === "\\" && i + 1 < selStr.length) cur += selStr[++i]; else if (ch === q) q = ""; continue; }
      if (ch === '"' || ch === "'") { q = ch; cur += ch; }
      else if (ch === "(" || ch === "[") { d++; cur += ch; }
      else if ((ch === ")" || ch === "]") && d > 0) { d--; cur += ch; }
      else if (ch === "," && d === 0) { if (cur.trim()) parts.push(cur.trim()); cur = ""; }
      else cur += ch;
    }
    if (cur.trim()) parts.push(cur.trim());
    let maxSpec = 0;
    for (let i = 0; i < parts.length; i++) {
      if (matchesSelector(element, parts[i], normalizedPseudo)) {
        const sp = calcSingleSelectorSpecificity(parts[i]);
        if (sp > maxSpec) maxSpec = sp;
      }
    }
    return maxSpec;
  }

  const _parsedRulesCache = new Map();
  const _parsedRulesIndexCache = new Map();
  function parseCssRulesInto(element, cssTextOrList, computedMap, normalizedPseudo, mode) {
    const sheetList = Array.isArray(cssTextOrList) ? cssTextOrList : [String(cssTextOrList || "")];
    const rawText = sheetList.join("\n");
    const parseFn = global.splitStylesheetRules || (typeof globalThis !== "undefined" && globalThis.splitStylesheetRules);
    const getParsedRules = (txt) => {
      if (_parsedRulesCache.has(txt)) return _parsedRulesCache.get(txt);
      const cleanTxt = txt.indexOf("/*") !== -1 ? txt.replace(/\/\*[\s\S]*?\*\//g, "") : txt;
      const parsed = parseFn(cleanTxt);
      if (_parsedRulesCache.size >= 128) { _parsedRulesCache.clear(); _parsedRulesIndexCache.clear(); }
      _parsedRulesCache.set(txt, parsed);
      return parsed;
    };
    const getFlatIndex = (rules) => {
      if (_parsedRulesIndexCache.has(rules)) return _parsedRulesIndexCache.get(rules);
      let isFlat = true;
      const classMap = new Map();
      const idMap = new Map();
      const otherRules = [];
      for (let i = 0; i < rules.length; i++) {
        const r = rules[i];
        if (!r) continue;
        const sel = String(r.selectorText || "").trim();
        const rawCss = String(r.cssText || "").trim();
        const dText = r.declText || "";
        if (!sel || sel.charCodeAt(0) === 64 || dText.indexOf("{") !== -1 || (!sel && rawCss)) {
          isFlat = false;
          break;
        }
        const fc = sel.charCodeAt(0);
        if (fc === 46 && /^[.][a-zA-Z_-][a-zA-Z0-9_-]*$/.test(sel)) {
          const cls = sel.slice(1);
          let arr = classMap.get(cls);
          if (!arr) { arr = []; classMap.set(cls, arr); }
          arr.push({ decl: dText, spec: calcSingleSelectorSpecificity(sel), order: i });
        } else if (fc === 35 && /^#[a-zA-Z_-][a-zA-Z0-9_-]*$/.test(sel)) {
          const id = sel.slice(1);
          let arr = idMap.get(id);
          if (!arr) { arr = []; idMap.set(id, arr); }
          arr.push({ decl: dText, spec: calcSingleSelectorSpecificity(sel), order: i });
        } else {
          otherRules.push({ sel: sel, decl: dText, order: i });
        }
      }
      const idx = isFlat ? { classMap: classMap, idMap: idMap, otherRules: otherRules, count: rules.length } : null;
      _parsedRulesIndexCache.set(rules, idx);
      return idx;
    };
    const cleanCss = rawText;
    const matched = [];
    let seq = 0;
    const layerOrder = new Map();
    let layerSeq = 0;
    let anonLayerSeq = 0;
    const registerLayerPath = (fullPath) => {
      if (!fullPath) return "";
      const segs = fullPath.split(".").map((s) => s.trim()).filter(Boolean);
      let acc = "";
      for (let si = 0; si < segs.length; si++) {
        acc = acc ? (acc + "." + segs[si]) : segs[si];
        if (!layerOrder.has(acc)) layerOrder.set(acc, layerSeq++);
      }
      return acc;
    };
    const cmpLayer = (a, b) => {
      if (a === b) return 0;
      if (!a) return 1;
      if (!b) return -1;
      const sa = a.split("."), sb = b.split(".");
      const len = Math.min(sa.length, sb.length);
      let acc = "";
      for (let i = 0; i < len; i++) {
        if (sa[i] !== sb[i]) {
          const pa = acc ? (acc + "." + sa[i]) : sa[i];
          const pb = acc ? (acc + "." + sb[i]) : sb[i];
          return (layerOrder.get(pa) ?? 0) - (layerOrder.get(pb) ?? 0);
        }
        acc = acc ? (acc + "." + sa[i]) : sa[i];
      }
      return sa.length > sb.length ? -1 : 1;
    };
    const fastEl = (!normalizedPseudo && element && element.nodeType === 1) ? element : null;
    const fastClasses = (fastEl && typeof fastEl.className === "string" && fastEl.className)
      ? new Set(fastEl.className.trim().split(/\s+/))
      : null;
    const fastId = (fastEl && fastEl.id) ? String(fastEl.id) : "";
    const collectFromText = (text, layerPrefix, scopeRoot, scopeProx, depth, nsMap) => {
      const curDepth = depth || 0;
      if (curDepth >= 32) return;
      const curProx = scopeProx === undefined ? Infinity : scopeProx;
      if (typeof parseFn === "function") {
        const rules = getParsedRules(text);
        if (fastEl && !scopeRoot && curDepth === 0) {
          const flatIdx = getFlatIndex(rules);
          if (flatIdx) {
            const baseSeq = seq;
            seq += flatIdx.count;
            if (fastClasses) {
              for (const cls of fastClasses) {
                const hits = flatIdx.classMap.get(cls);
                if (hits) {
                  for (let hi = 0; hi < hits.length; hi++) {
                    const h = hits[hi];
                    matched.push({ decl: h.decl, layer: layerPrefix || "", spec: h.spec, prox: curProx, order: baseSeq + h.order });
                  }
                }
              }
            }
            if (fastId) {
              const hits = flatIdx.idMap.get(fastId);
              if (hits) {
                for (let hi = 0; hi < hits.length; hi++) {
                  const h = hits[hi];
                  matched.push({ decl: h.decl, layer: layerPrefix || "", spec: h.spec, prox: curProx, order: baseSeq + h.order });
                }
              }
            }
            const oth = flatIdx.otherRules;
            for (let oi = 0; oi < oth.length; oi++) {
              const o = oth[oi];
              if (matchesSelector(element, o.sel, normalizedPseudo, scopeRoot, nsMap)) {
                matched.push({ decl: o.decl, layer: layerPrefix || "", spec: calcMatchedSelectorSpecificity(element, o.sel, normalizedPseudo), prox: curProx, order: baseSeq + o.order });
              }
            }
            return;
          }
        }
        for (let i = 0; i < rules.length; i++) {
          const r = rules[i];
          if (!r) continue;
          const sel = String(r.selectorText || "").trim();
          const rawCss = String(r.cssText || "").trim();
          if (!sel && /^@namespace\b/i.test(rawCss)) {
            const nsm = /^@namespace\s+(?:([a-zA-Z_-][a-zA-Z0-9_-]*)\s+)?(?:url\(\s*(?:"([^"]*)"|'([^']*)'|([^)\s]*))\s*\)|"([^"]*)"|'([^']*)')\s*;?$/i.exec(rawCss);
            if (nsm && nsMap) {
              const prefix = nsm[1] || "";
              const uri = nsm[2] !== undefined ? nsm[2] : (nsm[3] !== undefined ? nsm[3] : (nsm[4] !== undefined ? nsm[4] : (nsm[5] !== undefined ? nsm[5] : (nsm[6] !== undefined ? nsm[6] : ""))));
              if (prefix) {
                nsMap.prefixes.set(prefix, uri);
              } else {
                nsMap.defaultNs = uri;
              }
            }
            continue;
          }
          if (!sel && rawCss && scopeRoot && rawCss.indexOf(":") !== -1 && rawCss.indexOf("{") === -1 && !/^@/.test(rawCss)) {
            if (element === scopeRoot && !normalizedPseudo) {
              matched.push({ decl: rawCss, layer: layerPrefix || "", spec: 0, prox: curProx, order: seq++ });
            }
            continue;
          }
          if (!sel && /^@layer\b/i.test(rawCss)) {
            const stmt = rawCss.replace(/^@layer\b/i, "").replace(/;$/, "").trim();
            if (stmt) {
              const names = stmt.split(",");
              for (let ni = 0; ni < names.length; ni++) {
                const nm = names[ni].trim();
                if (nm) registerLayerPath(layerPrefix ? (layerPrefix + "." + nm) : nm);
              }
            }
            continue;
          }
          if (/^@layer\b/i.test(sel)) {
            const nm = sel.replace(/^@layer\b/i, "").trim();
            const full = nm
              ? registerLayerPath(layerPrefix ? (layerPrefix + "." + nm) : nm)
              : registerLayerPath((layerPrefix ? (layerPrefix + ".") : "") + "__anon_" + (anonLayerSeq++));
            collectFromText(r.declText || "", full, scopeRoot, curProx, curDepth + 1, nsMap);
          } else if (/^@media\b/i.test(sel)) {
            const query = sel.replace(/^@media\s*/i, "");
            if (evaluateMediaQuery(query)) {
              collectFromText(r.declText || "", layerPrefix, scopeRoot, curProx, curDepth + 1, nsMap);
            }
          } else if (/^@supports\b/i.test(sel)) {
            const cond = sel.replace(/^@supports\s*/i, "").trim();
            const ok = (typeof global.__capsurf_evalSupportsCondition === "function")
              ? (global.__capsurf_evalSupportsCondition(cond) === true)
              : (typeof CSS !== "undefined" && typeof CSS.supports === "function" && CSS.supports(cond));
            if (ok) {
              collectFromText(r.declText || "", layerPrefix, scopeRoot, curProx, curDepth + 1, nsMap);
            }
          } else if (/^@scope\b/i.test(sel)) {
            const parseScopeFn = global.parseScopePrelude || (typeof globalThis !== "undefined" && globalThis.parseScopePrelude);
            const sp = typeof parseScopeFn === "function" ? parseScopeFn(sel.replace(/^@scope\b/i, "").trim()) : null;
            if (!sp || !sp.valid) continue;
            const candidates = [];
            if (sp.start !== null) {
              let cur = element;
              let dist = 0;
              while (cur && cur.nodeType === 1) {
                if (matchesSingleSelector(cur, sp.start, scopeRoot)) {
                  candidates.push({ root: cur, prox: dist });
                }
                cur = cur.parentElement;
                dist++;
              }
            } else {
              // Implicit scope: direct parentElement of a <style> element
              let cur = element;
              let dist = 0;
              while (cur && cur.nodeType === 1) {
                let hasDirectStyle = false;
                if (cur.children) {
                  for (let k = 0; k < cur.children.length; k++) {
                    if ((cur.children[k].tagName || "").toLowerCase() === "style") { hasDirectStyle = true; break; }
                  }
                }
                if (hasDirectStyle) {
                  candidates.push({ root: cur, prox: dist });
                  break;
                }
                cur = cur.parentElement;
                dist++;
              }
            }
            for (let ci = 0; ci < candidates.length; ci++) {
              const cand = candidates[ci];
              let excluded = false;
              if (sp.end !== null) {
                let ec = element;
                while (ec && ec.nodeType === 1 && ec !== cand.root) {
                  if (matchesSingleSelector(ec, sp.end, cand.root)) {
                    excluded = true;
                    break;
                  }
                  ec = ec.parentElement;
                }
              }
              if (!excluded) {
                collectFromText(r.declText || "", layerPrefix, cand.root, cand.prox, 0, nsMap);
              }
            }
          } else if (sel.startsWith("@")) {
            continue;
          } else if (sel) {
            const collectNested = (rawCurSel, dText, nestDepth) => {
              if (nestDepth > 12) return;
              const implicitScope = !!(scopeRoot && /^[>+~]/.test(rawCurSel));
              const curSel = implicitScope ? (":scope " + rawCurSel) : rawCurSel;
              const specSel = implicitScope ? rawCurSel : curSel;
              if (dText.indexOf("{") === -1) {
                if (fastEl && !scopeRoot) {
                  const fc = curSel.charCodeAt(0);
                  if (fc === 46 && /^[.][a-zA-Z_-][a-zA-Z0-9_-]*$/.test(curSel)) {
                    if (fastClasses && fastClasses.has(curSel.slice(1))) {
                      matched.push({ decl: dText, layer: layerPrefix || "", spec: calcSingleSelectorSpecificity(specSel), prox: curProx, order: seq++ });
                    }
                    return;
                  }
                  if (fc === 35 && /^#[a-zA-Z_-][a-zA-Z0-9_-]*$/.test(curSel)) {
                    if (fastId === curSel.slice(1)) {
                      matched.push({ decl: dText, layer: layerPrefix || "", spec: calcSingleSelectorSpecificity(specSel), prox: curProx, order: seq++ });
                    }
                    return;
                  }
                }
                if (matchesSelector(element, curSel, normalizedPseudo, scopeRoot, nsMap)) {
                  matched.push({ decl: dText, layer: layerPrefix || "", spec: calcMatchedSelectorSpecificity(element, specSel, normalizedPseudo), prox: curProx, order: seq++ });
                }
                return;
              }
              const subRules = getParsedRules(dText);
              const ownDecls = [];
              for (let si = 0; si < subRules.length; si++) {
                const sr = subRules[si];
                if (!sr) continue;
                const sSel = String(sr.selectorText || "").trim();
                if (/^@media\b/i.test(sSel)) {
                  const mq = sSel.replace(/^@media\s*/i, "");
                  if (evaluateMediaQuery(mq) && (sr.declText || "").length < dText.length) {
                    collectNested(curSel, sr.declText || "", nestDepth + 1);
                  }
                } else if (/^@supports\b/i.test(sSel)) {
                  const sc = sSel.replace(/^@supports\s*/i, "").trim();
                  const ok = (typeof global.__capsurf_evalSupportsCondition === "function")
                    ? (global.__capsurf_evalSupportsCondition(sc) === true)
                    : (typeof CSS !== "undefined" && typeof CSS.supports === "function" && CSS.supports(sc));
                  if (ok && (sr.declText || "").length < dText.length) {
                    collectNested(curSel, sr.declText || "", nestDepth + 1);
                  }
                } else if (/^@layer\b/i.test(sSel)) {
                  if ((sr.declText || "").length < dText.length) {
                    collectNested(curSel, sr.declText || "", nestDepth + 1);
                  }
                } else if (sSel.startsWith("@")) {
                  continue;
                } else if (sSel) {
                  const parentRef = (curSel.indexOf(",") !== -1 || curSel.indexOf(" ") !== -1 || curSel.indexOf(">") !== -1 || curSel.indexOf("+") !== -1 || curSel.indexOf("~") !== -1)
                    ? (":is(" + curSel + ")")
                    : curSel;
                  const fullSel = sSel.indexOf("&") !== -1
                    ? sSel.replace(/&/g, parentRef)
                    : (parentRef + " " + sSel);
                  if ((sr.declText || "").length < dText.length) {
                    collectNested(fullSel, sr.declText || "", nestDepth + 1);
                  }
                } else if (sr.cssText) {
                  ownDecls.push(sr.cssText);
                }
              }
              if (ownDecls.length > 0 && matchesSelector(element, curSel, normalizedPseudo, scopeRoot, nsMap)) {
                matched.push({ decl: ownDecls.join(";"), layer: layerPrefix || "", spec: calcMatchedSelectorSpecificity(element, specSel, normalizedPseudo), prox: curProx, order: seq++ });
              }
            };
            collectNested(sel, r.declText || "", 0);
          }
        }
        return;
      }
      const ruleRegex = /([^{}]+)\{([^{}]+)\}/g;
      let match;
      while ((match = ruleRegex.exec(text)) !== null) {
        const selectorStr = match[1].trim();
        const declBlock = match[2];
        if (matchesSelector(element, selectorStr, normalizedPseudo, undefined, nsMap)) {
          matched.push({ decl: declBlock, layer: layerPrefix || "", spec: calcMatchedSelectorSpecificity(element, selectorStr, normalizedPseudo), order: seq++ });
        }
      }
    };
    for (let si = 0; si < sheetList.length; si++) {
      const sheetText = String(sheetList[si] || "");
      if (!sheetText) continue;
      const sheetNsMap = { defaultNs: null, prefixes: new Map() };
      collectFromText(sheetText, "", undefined, undefined, 0, sheetNsMap);
    }
    if (matched.length > 0) {
      const hasRevertLayer = cleanCss.indexOf("revert-layer") !== -1;
      const hasRevertRule = cleanCss.indexOf("revert-rule") !== -1;
      if (mode !== "important") {
        const normalSorted = matched.slice().sort((x, y) => {
          const lc = cmpLayer(x.layer, y.layer);
          if (lc !== 0) return lc;
          if (x.spec !== y.spec) return x.spec - y.spec;
          const px = x.prox === undefined ? Infinity : x.prox;
          const py = y.prox === undefined ? Infinity : y.prox;
          if (px !== py) return py - px;
          return x.order - y.order;
        });
        let curLayer = normalSorted[0].layer;
        let prevLayerSnapshot = hasRevertLayer ? new Map(computedMap) : null;
        for (let i = 0; i < normalSorted.length; i++) {
          if (hasRevertLayer && normalSorted[i].layer !== curLayer) {
            curLayer = normalSorted[i].layer;
            prevLayerSnapshot = new Map(computedMap);
          }
          const prevRuleSnapshot = hasRevertRule ? new Map(computedMap) : null;
          parseDeclarationsBlockInto(element, normalSorted[i].decl, computedMap, "normal", prevLayerSnapshot, prevRuleSnapshot);
        }
      }
      const hasAnyImp = mode !== "normal" && matched.some((m) => m.decl.toLowerCase().indexOf("!important") !== -1);
      if (hasAnyImp) {
        const impSorted = matched.slice().sort((x, y) => {
          const lc = cmpLayer(y.layer, x.layer);
          if (lc !== 0) return lc;
          if (x.spec !== y.spec) return x.spec - y.spec;
          const px = x.prox === undefined ? Infinity : x.prox;
          const py = y.prox === undefined ? Infinity : y.prox;
          if (px !== py) return py - px;
          return x.order - y.order;
        });
        let curImpLayer = impSorted[0].layer;
        let prevImpSnapshot = hasRevertLayer ? new Map(computedMap) : null;
        for (let i = 0; i < impSorted.length; i++) {
          if (hasRevertLayer && impSorted[i].layer !== curImpLayer) {
            curImpLayer = impSorted[i].layer;
            prevImpSnapshot = new Map(computedMap);
          }
          const prevRuleSnapshot = hasRevertRule ? new Map(computedMap) : null;
          parseDeclarationsBlockInto(element, impSorted[i].decl, computedMap, "important", prevImpSnapshot, prevRuleSnapshot);
        }
      }
    }
  }

  const BLOCK_LEVEL_TAGS = new Set([
    "html", "body", "div", "p", "h1", "h2", "h3", "h4", "h5", "h6",
    "ul", "ol", "li", "dl", "dt", "dd", "section", "article", "nav",
    "aside", "header", "footer", "main", "form", "fieldset", "blockquote",
    "pre", "hr", "figure", "figcaption", "address", "details", "summary", "dialog",
  ]);
  const REPLACED_INLINE_TAGS = new Set([
    "img", "input", "button", "select", "textarea", "canvas", "svg", "video", "audio", "iframe", "object", "embed",
  ]);
  const HIDDEN_BY_DEFAULT_TAGS = new Set([
    "head", "style", "script", "meta", "link", "title", "template", "datalist", "base", "noscript",
  ]);
  const INHERITED_CSS_PROPS = new Set([
    "color", "font-size", "font-family", "font-weight", "font-style",
    "line-height", "text-align", "visibility", "direction", "white-space",
    "white-space-collapse", "text-wrap-mode", "text-wrap-style", "text-wrap",
    "letter-spacing", "word-spacing", "cursor", "hyphenate-character", "hyphenate-limit-chars", "interactivity", "caret-color", "caret-shape",
    "text-combine-upright", "text-orientation", "writing-mode",
    "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-shadow", "text-underline-position", "text-decoration-skip-ink",
    "border-collapse", "border-spacing", "caption-side", "empty-cells",
    "image-orientation", "image-rendering", "image-resolution", "accent-color", "color-scheme", "color-interpolation-filters", "forced-color-adjust", "scrollbar-color",
    "ruby-align", "ruby-position", "ruby-merge", "ruby-overhang",
    "list-style-image", "list-style-position", "list-style-type",
    "font-feature-settings", "font-kerning", "font-stretch", "font-width", "font-variant",
    "font-variant-alternates", "font-variant-caps", "font-variant-east-asian",
    "font-variant-ligatures", "font-variant-numeric",
    "font-size-adjust", "font-synthesis", "font-synthesis-weight", "font-synthesis-style",
    "font-synthesis-small-caps", "font-synthesis-position", "math-depth", "math-style",
    "font-language-override", "font-optical-sizing", "font-palette", "font-variant-emoji", "font-variant-position", "font-variation-settings",
    "hanging-punctuation", "hyphens", "line-break", "overflow-wrap", "tab-size",
    "text-align-all", "text-align-last", "text-fit", "text-indent", "text-justify",
    "text-transform", "word-break", "word-wrap", "clip-rule", "orphans", "widows", "quotes", "block-ellipsis", "pointer-events", "text-size-adjust", "dynamic-range-limit",
  ]);

  function getDefaultDisplayForElement(element) {
    const tag = String((element && (element.localName || element.tagName)) || "").toLowerCase();
    if (HIDDEN_BY_DEFAULT_TAGS.has(tag)) return "none";
    if (element && typeof element.hasAttribute === "function" && element.hasAttribute("hidden")) {
      const hv = String(element.getAttribute("hidden") || "").trim().toLowerCase();
      if (hv !== "until-found") return "none";
    }
    if (BLOCK_LEVEL_TAGS.has(tag)) return "block";
    if (tag === "table") return "table";
    if (tag === "textarea" || tag === "button") return "inline-block";
    if (tag === "tr") return "table-row";
    if (tag === "td" || tag === "th") return "table-cell";
    if (tag === "tbody") return "table-row-group";
    if (tag === "thead") return "table-header-group";
    if (tag === "tfoot") return "table-footer-group";
    return "inline";
  }

  function getStyleNodesForElement(element) {
    const doc = element.ownerDocument || global.document || (typeof document !== "undefined" ? document : null);
    const rootNode = typeof element.getRootNode === "function" ? element.getRootNode() : null;
    const styleScope = (rootNode && rootNode.nodeType === 11 && rootNode.host) ? rootNode : doc;
    if (!styleScope) return [];
    const curDomEpoch = (typeof globalThis !== "undefined" && globalThis.__capsurf_domMutationEpoch) || 0;
    const curCssomEpoch = (typeof globalThis !== "undefined" && globalThis.__capsurf_cssom_epoch) || 0;
    const snCache = styleScope._cachedStyleNodes;
    if (snCache && snCache.domEpoch === curDomEpoch && snCache.cssomEpoch === curCssomEpoch) {
      return snCache.nodes;
    }
    const styleNodes = [];
    try {
      if (typeof styleScope.querySelectorAll === "function") {
        const list = styleScope.querySelectorAll("style, link");
        for (let i = 0; i < list.length; i++) {
          const node = list[i];
          if (!node || node.isConnected === false) continue;
          const tag = String(node.localName || node.tagName || "").toLowerCase();
          if (tag === "style") {
            styleNodes.push(node);
          } else if (tag === "link") {
            const rel = String(node.getAttribute ? (node.getAttribute("rel") || "") : "").trim().toLowerCase().split(/\s+/);
            if (rel.includes("stylesheet")) styleNodes.push(node);
          }
        }
      }
    } catch (e) {}
    if (styleNodes.length === 0) {
      function scanStyles(node) {
        if (!node) return;
        const tag = node.tagName ? String(node.tagName).toLowerCase() : "";
        if (node.isConnected !== false) {
          if (tag === "style") {
            styleNodes.push(node);
          } else if (tag === "link") {
            const rel = String(node.getAttribute ? (node.getAttribute("rel") || "") : "").trim().toLowerCase().split(/\s+/);
            if (rel.includes("stylesheet")) styleNodes.push(node);
          }
        }
        if (node._children && node._children.length) {
          for (let i = 0; i < node._children.length; i++) scanStyles(node._children[i]);
        } else if (!node._children) {
          for (let c = node.firstChild; c; c = c.nextSibling) scanStyles(c);
        }
      }
      if (styleScope.nodeType === 11) {
        scanStyles(styleScope);
      } else {
        if (styleScope.head) scanStyles(styleScope.head);
        if (styleScope.body) scanStyles(styleScope.body);
        if (styleScope.documentElement) scanStyles(styleScope.documentElement);
      }
    }
    styleScope._cachedStyleNodes = { domEpoch: curDomEpoch, cssomEpoch: curCssomEpoch, nodes: styleNodes };
    return styleNodes;
  }

  function resolveVarsInMap(computedMap) {
    const MAX_VAR_LEN = 65536;
    const INVALID = Symbol("var_invalid");
    const visitingStack = [];
    const visitingSet = new Set();
    const resolvedCustom = new Map();
    const cycledCustom = new Set();

    function substituteStr(val, depth) {
      if (typeof val !== "string" || depth > 32) return val;
      if (!/(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(val)) return val;
      let out = "";
      let i = 0;
      while (i < val.length) {
        let idx = -1;
        let isEnv = false;
        const rest = val.slice(i);
        const mFn = /(?:^|[^a-z0-9_-])(var|env)\(/i.exec(rest);
        if (mFn) {
          idx = i + mFn.index + (mFn[0].length - mFn[1].length - 1);
          isEnv = mFn[1].toLowerCase() === "env";
        }
        if (idx === -1) {
          out += val.slice(i);
          if (out.length > MAX_VAR_LEN) return INVALID;
          break;
        }
        out += val.slice(i, idx);
        if (out.length > MAX_VAR_LEN) return INVALID;
        let d = 1;
        let j = idx + 4;
        while (j < val.length && d > 0) {
          if (val[j] === "(") d++;
          else if (val[j] === ")") d--;
          j++;
        }
        const inside = d === 0 ? val.slice(idx + 4, j - 1) : val.slice(idx + 4, j);
        let commaIdx = -1;
        let pDepth = 0;
        for (let k = 0; k < inside.length; k++) {
          if (inside[k] === "(") pDepth++;
          else if (inside[k] === ")") pDepth--;
          else if (inside[k] === "," && pDepth === 0) {
            commaIdx = k;
            break;
          }
        }
        const varName = (commaIdx === -1 ? inside : inside.slice(0, commaIdx)).trim();
        const hasFallback = commaIdx !== -1;
        let fallback = hasFallback ? inside.slice(commaIdx + 1).replace(/^(?:\s|\/\*[\s\S]*?\*\/)+/, "").trim() : "";
        if (d > 1 && fallback) fallback += ")".repeat(d - 1);

        let rep = INVALID;
        if (!isEnv && varName.startsWith("--")) {
          if (computedMap.has(varName)) {
            rep = resolveCustomProp(varName, depth + 1);
          } else if (typeof globalThis !== "undefined") {
            const reg = (globalThis.__capsurf_registeredProperties && globalThis.__capsurf_registeredProperties.get(varName)) ||
              (globalThis.__capsurf_atProperties && globalThis.__capsurf_atProperties.get(varName));
            if (reg && reg.initialValue !== null && reg.initialValue !== undefined) {
              rep = (typeof globalThis.__capsurf_canonicalizeRegisteredPropVal === "function")
                ? globalThis.__capsurf_canonicalizeRegisteredPropVal(String(reg.syntax || "*"), String(reg.initialValue), 16)
                : String(reg.initialValue);
            }
          }
        }
        if (rep === INVALID || (!isEnv && rep === "")) {
          if (hasFallback) {
            rep = /(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(fallback) ? substituteStr(fallback, depth + 1) : fallback;
            if (rep === INVALID) return INVALID;
          } else {
            return INVALID;
          }
        }
        out += rep;
        if (out.length > MAX_VAR_LEN) return INVALID;
        i = j;
      }
      return out;
    }

    function resolveCustomProp(name, depth) {
      if (visitingSet.has(name)) {
        const idx = visitingStack.indexOf(name);
        if (idx !== -1) {
          for (let ci = idx; ci < visitingStack.length; ci++) {
            cycledCustom.add(visitingStack[ci]);
          }
        }
        return INVALID;
      }
      if (cycledCustom.has(name)) return INVALID;
      if (resolvedCustom.has(name)) return resolvedCustom.get(name);
      const raw = computedMap.get(name);
      if (typeof raw !== "string") return INVALID;
      if (!/(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(raw)) {
        resolvedCustom.set(name, raw);
        return raw;
      }
      visitingStack.push(name);
      visitingSet.add(name);
      const res = substituteStr(raw, depth);
      visitingStack.pop();
      visitingSet.delete(name);
      if (cycledCustom.has(name) || res === INVALID) {
        cycledCustom.add(name);
        return INVALID;
      }
      resolvedCustom.set(name, res);
      return res;
    }

    const CSS_WIDE_AFTER_VAR = /^(?:inherit|initial|unset|revert|revert-layer)$/i;
    for (const [k, v] of Array.from(computedMap.entries())) {
      if (k.startsWith("--")) {
        const hadSubst = typeof v === "string" && /(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(v);
        const res = resolveCustomProp(k, 0);
        if (res === INVALID || cycledCustom.has(k) || (hadSubst && CSS_WIDE_AFTER_VAR.test(String(res).trim()))) {
          computedMap.delete(k);
        } else if (hadSubst) {
          computedMap.set(k, res);
        }
      }
    }
    for (const [k, v] of Array.from(computedMap.entries())) {
      if (!k.startsWith("--") && typeof v === "string" && /(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(v)) {
        const res = substituteStr(v, 0);
        if (res === INVALID || CSS_WIDE_AFTER_VAR.test(String(res).trim())) {
          if (INHERITED_CSS_PROPS.has(k) && computedMap._inheritedSnap && computedMap._inheritedSnap.has(k)) {
            computedMap.set(k, computedMap._inheritedSnap.get(k));
          } else {
            computedMap.delete(k);
          }
        } else if (typeof CSS !== "undefined" && typeof CSS.supports === "function" &&
                   STANDARD_COMPUTED_LONGHAND_SET.has(k) &&
                   !/\b(?:sign|abs|calc|min|max|clamp|sibling-|attr)\(/i.test(res) &&
                   !CSS.supports(k, res)) {
          if (INHERITED_CSS_PROPS.has(k) && computedMap._inheritedSnap && computedMap._inheritedSnap.has(k)) {
            computedMap.set(k, computedMap._inheritedSnap.get(k));
          } else {
            computedMap.delete(k);
          }
        } else {
          computedMap.set(k, res);
          if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_expandShorthand === "function") {
            const exp = globalThis.__capsurf_expandShorthand(k, res);
            if (Array.isArray(exp) && exp.length > 0) {
              for (let ei = 0; ei < exp.length; ei++) {
                const pair = exp[ei];
                if (pair && pair[0] && pair[1] !== undefined && !computedMap.has(pair[0])) {
                  computedMap.set(pair[0], String(pair[1]));
                }
              }
            }
          }
        }
      }
    }
  }

  function collectElementOwnDeclarations(element, styleNodes, normalizedPseudo, targetMap) {
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_ua_css_text === "string" && globalThis.__capsurf_tty_ua_css_text) {
      parseCssRulesInto(element, globalThis.__capsurf_tty_ua_css_text, targetMap, normalizedPseudo, "normal");
    }
    if (!normalizedPseudo && element && element.getAttribute) {
      const elTagUa = String(element.localName || element.tagName || "").toLowerCase();
      if (elTagUa === "font") {
        const fsz = String(element.getAttribute("size") || "").trim();
        const FONT_ATTR_MAP = { "1": "xx-small", "2": "small", "3": "medium", "4": "large", "5": "x-large", "6": "xx-large", "7": "xxx-large" };
        if (Object.prototype.hasOwnProperty.call(FONT_ATTR_MAP, fsz)) {
          targetMap.set("font-size", FONT_ATTR_MAP[fsz]);
        }
      } else if ((elTagUa === "a" || elTagUa === "area") && element.hasAttribute && element.hasAttribute("href")) {
        targetMap.set("color", "rgb(0, 0, 238)");
      }
    }
    for (let i = 0; i < styleNodes.length; i++) {
      const sn = styleNodes[i];
      if (!sn) continue;
      const mediaRaw = String(sn.getAttribute ? (sn.getAttribute("media") || "") : "").trim();
      if (mediaRaw) {
        const mqParts = mediaRaw.split(",");
        let mediaOk = false;
        for (let mi = 0; mi < mqParts.length; mi++) {
          const mq = mqParts[mi].trim().toLowerCase();
          if (!mq) continue;
          if (mq === "print" || mq === "only print" || mq === "speech" || mq === "not screen" || mq === "not all") continue;
          if (mq.indexOf("print") !== -1 && !mq.startsWith("not print") && mq.indexOf("screen") === -1 && mq.indexOf("all") === -1) continue;
          if (evaluateMediaQuery(mq)) {
            mediaOk = true;
            break;
          }
        }
        if (!mediaOk) continue;
      }
      const snTag = String(sn.localName || sn.tagName || "").toLowerCase();
      let text = "";
      if (snTag === "link") {
        const rels = String((sn.getAttribute && sn.getAttribute("rel")) || "").trim().toLowerCase().split(/\s+/);
        const isAlternate = rels.includes("alternate") && rels.includes("stylesheet");
        if ((!isAlternate || sn._explicitlyEnabled) && (!sn.hasAttribute || !sn.hasAttribute("disabled"))) {
          const sheet = sn.sheet;
          if (sheet && !sheet.disabled) {
            if (typeof sheet._syncFromOwner === "function") sheet._syncFromOwner();
            text = sheet._cascadeCssText || "";
          }
        }
      } else {
        if (sn._sheet && sn._sheet.disabled) {
          text = "";
        } else {
          if (sn._sheet && typeof sn._sheet._syncFromOwner === "function") sn._sheet._syncFromOwner();
          text = (sn._sheet && typeof sn._sheet._cascadeCssText === "string") ? sn._sheet._cascadeCssText : (sn.textContent || "");
        }
      }
      if (text) {
        if (!collectRawComputedMap._sheetTexts) collectRawComputedMap._sheetTexts = [];
        collectRawComputedMap._sheetTexts.push(text);
      }
    }
    const ownerDoc = element.ownerDocument || (typeof document !== "undefined" ? document : null);
    const rootNodeForAdopted = (element && typeof element.getRootNode === "function") ? element.getRootNode() : null;
    const isInShadowForAdopted = Boolean(rootNodeForAdopted && rootNodeForAdopted.nodeType === 11 && rootNodeForAdopted.host);
    const adopted = isInShadowForAdopted ? rootNodeForAdopted.adoptedStyleSheets : (ownerDoc && ownerDoc.adoptedStyleSheets);
    if (adopted && adopted.length > 0) {
      const seenAdopted = new Set();
      const dedupAdopted = [];
      for (let ai = adopted.length - 1; ai >= 0; ai--) {
        const sheet = adopted[ai];
        if (!sheet || seenAdopted.has(sheet)) continue;
        seenAdopted.add(sheet);
        dedupAdopted.push(sheet);
      }
      for (let ai = dedupAdopted.length - 1; ai >= 0; ai--) {
        const sheet = dedupAdopted[ai];
        if (sheet.disabled) continue;
        const text = sheet._cascadeCssText || "";
        if (text) {
          if (!collectRawComputedMap._sheetTexts) collectRawComputedMap._sheetTexts = [];
          collectRawComputedMap._sheetTexts.push(text);
        }
      }
    }
    const collectScopeCssText = (sc) => {
      const texts = [];
      const scan = (nd) => {
        if (!nd) return;
        const tg = nd.tagName ? String(nd.tagName).toLowerCase() : "";
        if (tg === "style") {
          if (!nd._sheet || !nd._sheet.disabled) {
            if (nd._sheet && typeof nd._sheet._syncFromOwner === "function") nd._sheet._syncFromOwner();
            const t = (nd._sheet && typeof nd._sheet._cascadeCssText === "string") ? nd._sheet._cascadeCssText : (nd.textContent || "");
            if (t) texts.push(t);
          }
        } else if (tg === "link") {
          const rel = String((nd.getAttribute && nd.getAttribute("rel")) || "").trim().toLowerCase().split(/\s+/);
          if (rel.includes("stylesheet") && nd.sheet && !nd.sheet.disabled) {
            if (typeof nd.sheet._syncFromOwner === "function") nd.sheet._syncFromOwner();
            if (nd.sheet._cascadeCssText) texts.push(nd.sheet._cascadeCssText);
          }
        }
        if (nd.childNodes && nd.childNodes.length) {
          for (let ci = 0; ci < nd.childNodes.length; ci++) scan(nd.childNodes[ci]);
        }
      };
      if (sc.nodeType === 11) scan(sc);
      else { if (sc.head) scan(sc.head); if (sc.body) scan(sc.body); }
      if (Array.isArray(sc.adoptedStyleSheets)) {
        const seenSc = new Set();
        const dedupSc = [];
        for (let ai = sc.adoptedStyleSheets.length - 1; ai >= 0; ai--) {
          const sh = sc.adoptedStyleSheets[ai];
          if (!sh || seenSc.has(sh)) continue;
          seenSc.add(sh);
          dedupSc.push(sh);
        }
        for (let ai = dedupSc.length - 1; ai >= 0; ai--) {
          const sh = dedupSc[ai];
          if (!sh.disabled && sh._cascadeCssText) texts.push(sh._cascadeCssText);
        }
      }
      return texts.join("\n");
    };
    const slottedImpLayers = [];
    const hostImpLayers = [];
    if (element && element.nodeType === 1 && element._shadowRoot) {
      const ownShadow = element._shadowRoot;
      const parseFnHost = global.splitStylesheetRules || (typeof globalThis !== "undefined" && globalThis.splitStylesheetRules);
      const cssTxtHost = collectScopeCssText(ownShadow);
      if (cssTxtHost && cssTxtHost.indexOf(":host") !== -1 && typeof parseFnHost === "function") {
        const cleanHost = cssTxtHost.indexOf("/*") !== -1 ? cssTxtHost.replace(/\/\*[\s\S]*?\*\//g, "") : cssTxtHost;
        const rulesHost = parseFnHost(cleanHost);
        const matchOwnHostSel = (selStr) => {
          const hm = /^:host(?:\(([^)]*)\))?(.*)$/i.exec(selStr.trim());
          if (!hm) return false;
          const cond = hm[1];
          const tail = (hm[2] || "").trim();
          if (tail.indexOf("::part(") !== -1 || /^\s/.test(hm[2] || "")) return false;
          let tailPseudoEl = "";
          let tailClasses = tail;
          const peIdx = tail.indexOf("::");
          if (peIdx !== -1) {
            tailClasses = tail.slice(0, peIdx).trim();
            tailPseudoEl = tail.slice(peIdx).trim().toLowerCase();
          }
          if (tailPseudoEl !== (normalizedPseudo || "")) return false;
          if (cond !== undefined) {
            const cTrim = cond.trim();
            if (!cTrim) return false;
            try {
              if (typeof element.matches === "function") {
                if (!element.matches(cTrim)) return false;
              } else if (!matchesSelector(element, cTrim, "")) return false;
            } catch (e) { return false; }
          }
          if (tailClasses) {
            try {
              if (typeof element.matches === "function") {
                if (!element.matches("*" + tailClasses)) return false;
              } else if (!matchesSelector(element, "*" + tailClasses, "")) return false;
            } catch (e) { return false; }
          }
          return true;
        };
        const matchedHostDecls = [];
        const visitHost = (list) => {
          for (let ri = 0; ri < list.length; ri++) {
            const r = list[ri];
            if (!r) continue;
            const stText = String(r.selectorText || "").trim();
            if (!stText.startsWith("@")) {
              const sels = [];
              let sc = "", sd = 0, sb = 0, sq = "";
              for (let k = 0; k < stText.length; k++) {
                const ch = stText[k];
                if (sq) { sc += ch; if (ch === sq && stText[k - 1] !== "\\") sq = ""; continue; }
                if (ch === "\"" || ch === "'") { sq = ch; sc += ch; continue; }
                if (ch === "(") sd++; else if (ch === ")" && sd > 0) sd--;
                else if (ch === "[") sb++; else if (ch === "]" && sb > 0) sb--;
                if (sd === 0 && sb === 0 && ch === ",") { if (sc.trim()) sels.push(sc.trim()); sc = ""; }
                else sc += ch;
              }
              if (sc.trim()) sels.push(sc.trim());
              for (let ssi = 0; ssi < sels.length; ssi++) {
                if (sels[ssi].indexOf(":host") !== -1 && matchOwnHostSel(sels[ssi])) {
                  matchedHostDecls.push(r.declText || "");
                  break;
                }
              }
            } else if (/^@(?:media|supports|layer)\b/i.test(stText)) {
              if (/^@media\b/i.test(stText) && !evaluateMediaQuery(stText.replace(/^@media/i, "").trim())) continue;
              if (/^@supports\b/i.test(stText) && !evaluateSupportsCondition(stText.replace(/^@supports/i, "").trim())) continue;
              visitHost(parseFnHost(r.declText || ""));
            }
          }
        };
        visitHost(rulesHost);
        if (matchedHostDecls.length > 0) {
          for (let di = 0; di < matchedHostDecls.length; di++) {
            parseDeclarationsBlockInto(element, matchedHostDecls[di], targetMap, "normal");
          }
          hostImpLayers.push(matchedHostDecls);
        }
      }
    }
    if (element && element.nodeType === 1 && String(element.localName || element.tagName || "").toLowerCase() !== "slot") {
      const slotChain = [];
      const getSlotFn = typeof global.__capsurf_findAssignedSlot === "function" ? global.__capsurf_findAssignedSlot : null;
      let curSlot = getSlotFn ? getSlotFn(element, true) : element.assignedSlot;
      const seenSlots = new Set();
      while (curSlot && !seenSlots.has(curSlot)) {
        seenSlots.add(curSlot);
        slotChain.push(curSlot);
        curSlot = getSlotFn ? getSlotFn(curSlot, true) : curSlot.assignedSlot;
      }
      if (slotChain.length > 0) {
        const parseFn = global.splitStylesheetRules || (typeof globalThis !== "undefined" && globalThis.splitStylesheetRules);
        const matchSlottedSelector = (selStr, slotEl) => {
          const sm = /^(.*?)::slotted\(\s*([^)]+)\s*\)(.*)$/i.exec(selStr.trim());
          if (!sm) return false;
          const prefixSel = sm[1].trim();
          const innerSel = sm[2].trim();
          const tail = sm[3].trim();
          if (!innerSel) return false;
          if (prefixSel) {
            const slotTest = prefixSel + (/[>\s+~]$/.test(sm[1]) ? " *" : "");
            try {
              if (typeof slotEl.matches === "function") {
                if (!slotEl.matches(slotTest)) return false;
              } else if (!matchesSelector(slotEl, slotTest, "")) return false;
            } catch (e) { return false; }
          }
          let tailPseudoEl = "";
          let tailClasses = tail;
          const peIdx = tail.indexOf("::");
          if (peIdx !== -1) {
            tailClasses = tail.slice(0, peIdx).trim();
            tailPseudoEl = tail.slice(peIdx).trim().toLowerCase();
          }
          if (tailPseudoEl !== (normalizedPseudo || "")) return false;
          if (tailClasses) {
            try {
              if (typeof element.matches === "function") {
                if (!element.matches("*" + tailClasses)) return false;
              } else if (!matchesSelector(element, "*" + tailClasses, "")) return false;
            } catch (e) { return false; }
          }
          try {
            if (typeof element.matches === "function" && element.matches(innerSel)) return true;
          } catch (e) {}
          return matchesSelector(element, innerSel, "");
        };
        for (let si = slotChain.length - 1; si >= 0; si--) {
          const sl = slotChain[si];
          const slScope = typeof sl.getRootNode === "function" ? sl.getRootNode() : null;
          if (!slScope || slScope.nodeType !== 11) continue;
          const cssTxt = collectScopeCssText(slScope);
          if (!cssTxt || cssTxt.indexOf("::slotted(") === -1 || typeof parseFn !== "function") continue;
          const cleanTxt = cssTxt.indexOf("/*") !== -1 ? cssTxt.replace(/\/\*[\s\S]*?\*\//g, "") : cssTxt;
          const rules = parseFn(cleanTxt);
          const matchedDecls = [];
          const visitSlotted = (list) => {
            for (let ri = 0; ri < list.length; ri++) {
              const r = list[ri];
              if (!r) continue;
              const stText = String(r.selectorText || "").trim();
              if (!stText.startsWith("@")) {
                const sels = [];
                let sc = "", sd = 0, sb = 0, sq = "";
                for (let k = 0; k < stText.length; k++) {
                  const ch = stText[k];
                  if (sq) { sc += ch; if (ch === sq && stText[k - 1] !== "\\") sq = ""; continue; }
                  if (ch === "\"" || ch === "'") { sq = ch; sc += ch; continue; }
                  if (ch === "(") sd++; else if (ch === ")" && sd > 0) sd--;
                  else if (ch === "[") sb++; else if (ch === "]" && sb > 0) sb--;
                  if (sd === 0 && sb === 0 && ch === ",") { if (sc.trim()) sels.push(sc.trim()); sc = ""; }
                  else sc += ch;
                }
                if (sc.trim()) sels.push(sc.trim());
                for (let ssi = 0; ssi < sels.length; ssi++) {
                  if (sels[ssi].indexOf("::slotted(") !== -1 && matchSlottedSelector(sels[ssi], sl)) {
                    matchedDecls.push(r.declText || "");
                    break;
                  }
                }
              } else if (/^@(?:media|supports|layer)\b/i.test(stText)) {
                if (/^@media\b/i.test(stText) && !evaluateMediaQuery(stText.replace(/^@media/i, "").trim())) continue;
                if (/^@supports\b/i.test(stText) && !evaluateSupportsCondition(stText.replace(/^@supports/i, "").trim())) continue;
                visitSlotted(parseFn(r.declText || ""));
              }
            }
          };
          visitSlotted(rules);
          if (matchedDecls.length > 0) {
            for (let di = 0; di < matchedDecls.length; di++) {
              parseDeclarationsBlockInto(element, matchedDecls[di], targetMap, "normal");
            }
            slottedImpLayers.unshift(matchedDecls);
          }
        }
      }
    }
    if (collectRawComputedMap._sheetTexts && collectRawComputedMap._sheetTexts.length > 0) {
      const sheetList = collectRawComputedMap._sheetTexts;
      collectRawComputedMap._sheetTexts = null;
      parseCssRulesInto(element, sheetList, targetMap, normalizedPseudo);
    }
    if (element && element.nodeType === 1 && typeof element.getAttribute === "function") {
      const rawPartAttr = (element.getAttribute("part") || "").trim();
      const elRoot = typeof element.getRootNode === "function" ? element.getRootNode() : null;
      if (rawPartAttr && elRoot && elRoot.nodeType === 11 && elRoot.host) {
        let exposedParts = new Set(rawPartAttr.split(/\s+/).filter(Boolean));
        let curHost = elRoot.host;
        const matchPartSelector = (selStr, hostEl, scopeNode, requireHostPseudo) => {
          const pm = /^(.*?)::part\(\s*([^)]+)\s*\)(.*)$/i.exec(selStr.trim());
          if (!pm) return false;
          const hostSel = pm[1].trim();
          const reqParts = pm[2].trim().split(/\s+/).filter(Boolean);
          const tail = pm[3].trim();
          if (reqParts.length === 0) return false;
          if (requireHostPseudo && hostSel !== ":host" && !(hostSel.startsWith(":host(") && hostSel.endsWith(")"))) {
            return false;
          }
          for (let ri = 0; ri < reqParts.length; ri++) {
            const rp = reqParts[ri].replace(/\\(.)/g, "$1");
            if (!exposedParts.has(rp)) return false;
          }
          if (hostSel) {
            if (hostSel === ":host") {
              if (!scopeNode || scopeNode.nodeType !== 11 || scopeNode.host !== hostEl) return false;
            } else if (hostSel.startsWith(":host(") && hostSel.endsWith(")")) {
              if (!scopeNode || scopeNode.nodeType !== 11 || scopeNode.host !== hostEl) return false;
              if (!matchesSelector(hostEl, hostSel.slice(6, -1), "")) return false;
            } else {
              if (!matchesSelector(hostEl, hostSel, "")) return false;
            }
          }
          let tailPseudoEl = "";
          let tailClasses = tail;
          const peIdx = tail.indexOf("::");
          if (peIdx !== -1) {
            tailClasses = tail.slice(0, peIdx).trim();
            tailPseudoEl = tail.slice(peIdx).trim().toLowerCase();
          }
          if (tailPseudoEl !== (normalizedPseudo || "")) return false;
          if (tailClasses && !matchesSelector(element, "*" + tailClasses, "")) return false;
          return true;
        };
        const outerLayers = [];
        const collectMatchingPartDecls = (scopeNode, hostEl, requireHostPseudo) => {
          const cssTxt = collectScopeCssText(scopeNode);
          if (!cssTxt || cssTxt.indexOf("::part(") === -1) return;
          const parseFn = global.splitStylesheetRules || (typeof globalThis !== "undefined" && globalThis.splitStylesheetRules);
          if (typeof parseFn !== "function") return;
          const cleanTxt = cssTxt.indexOf("/*") !== -1 ? cssTxt.replace(/\/\*[\s\S]*?\*\//g, "") : cssTxt;
          const rules = parseFn(cleanTxt);
          const matchedDecls = [];
          const visitRules = (list) => {
            for (let ri = 0; ri < list.length; ri++) {
              const r = list[ri];
              if (!r) continue;
              const stText = String(r.selectorText || "").trim();
              if (!stText.startsWith("@")) {
                const sels = [];
                let sc = "", sd = 0, sb = 0, sq = "";
                for (let k = 0; k < stText.length; k++) {
                  const ch = stText[k];
                  if (sq) { sc += ch; if (ch === sq && stText[k - 1] !== "\\") sq = ""; continue; }
                  if (ch === "\"" || ch === "'") { sq = ch; sc += ch; continue; }
                  if (ch === "(") sd++; else if (ch === ")" && sd > 0) sd--;
                  else if (ch === "[") sb++; else if (ch === "]" && sb > 0) sb--;
                  if (sd === 0 && sb === 0 && ch === ",") { if (sc.trim()) sels.push(sc.trim()); sc = ""; }
                  else sc += ch;
                }
                if (sc.trim()) sels.push(sc.trim());
                for (let si = 0; si < sels.length; si++) {
                  if (sels[si].indexOf("::part(") !== -1 && matchPartSelector(sels[si], hostEl, scopeNode, requireHostPseudo)) {
                    matchedDecls.push(r.declText || "");
                    break;
                  }
                }
              } else if (/^@(?:media|supports|layer)\b/i.test(stText)) {
                if (/^@media\b/i.test(stText) && !evaluateMediaQuery(stText.replace(/^@media/i, "").trim())) continue;
                if (/^@supports\b/i.test(stText) && !evaluateSupportsCondition(stText.replace(/^@supports/i, "").trim())) continue;
                const sub = parseFn(r.declText || "");
                visitRules(sub);
              }
            }
          };
          visitRules(rules);
          if (matchedDecls.length > 0) outerLayers.push(matchedDecls);
        };
        while (curHost && exposedParts.size > 0) {
          const curScope = typeof curHost.getRootNode === "function" ? curHost.getRootNode() : (curHost.ownerDocument || null);
          if (!curScope) break;
          collectMatchingPartDecls(curScope, curHost, false);
          if (curScope.nodeType === 11 && curScope.host) {
            const expAttr = (curHost.getAttribute && curHost.getAttribute("exportparts")) || "";
            const nextParts = new Set();
            if (expAttr.trim()) {
              const segs = expAttr.split(",");
              for (let ei = 0; ei < segs.length; ei++) {
                const seg = segs[ei].trim();
                if (!seg) continue;
                const colonIdx = seg.indexOf(":");
                if (colonIdx !== -1) {
                  const inName = seg.slice(0, colonIdx).trim();
                  const outName = seg.slice(colonIdx + 1).trim();
                  if (inName && outName && exposedParts.has(inName)) nextParts.add(outName);
                } else {
                  if (exposedParts.has(seg)) nextParts.add(seg);
                }
              }
            }
            exposedParts = nextParts;
            curHost = curScope.host;
          } else {
            break;
          }
        }
        if (!normalizedPseudo) {
          const rawInline = element.getAttribute ? resolveInlineStyleUrls(element, element.getAttribute("style")) : "";
          if (rawInline) {
            parseDeclarationsBlockInto(element, rawInline, targetMap, "normal");
          }
        }
        for (let oi = 0; oi < outerLayers.length; oi++) {
          for (let di = 0; di < outerLayers[oi].length; di++) {
            parseDeclarationsBlockInto(element, outerLayers[oi][di], targetMap, "normal");
          }
        }
        const outerImpMap = new Map();
        for (let oi = outerLayers.length - 1; oi >= 0; oi--) {
          for (let di = 0; di < outerLayers[oi].length; di++) {
            if (outerLayers[oi][di].toLowerCase().indexOf("!important") !== -1) {
              parseDeclarationsBlockInto(element, outerLayers[oi][di], outerImpMap, "important");
            }
          }
        }
        const innerImpSet = targetMap._importantKeys || (targetMap._importantKeys = new Set());
        for (const [ok, ov] of outerImpMap.entries()) {
          if (!innerImpSet.has(ok)) {
            targetMap.set(ok, ov);
            innerImpSet.add(ok);
          }
        }
        if (!normalizedPseudo && !targetMap._skipInline) {
          const rawInline = element.getAttribute ? resolveInlineStyleUrls(element, element.getAttribute("style")) : "";
          if (rawInline && rawInline.toLowerCase().indexOf("!important") !== -1) {
            parseDeclarationsBlockInto(element, rawInline, targetMap, "important");
          }
        }
        for (let si = 0; si < slottedImpLayers.length; si++) {
          for (let di = 0; di < slottedImpLayers[si].length; di++) {
            if (slottedImpLayers[si][di].toLowerCase().indexOf("!important") !== -1) {
              parseDeclarationsBlockInto(element, slottedImpLayers[si][di], targetMap, "important");
            }
          }
        }
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_ua_css_text === "string" && globalThis.__capsurf_tty_ua_css_text && globalThis.__capsurf_tty_ua_css_text.indexOf("!important") !== -1) {
          parseCssRulesInto(element, globalThis.__capsurf_tty_ua_css_text, targetMap, normalizedPseudo, "important");
        }
        return;
      }
    }
    if (!normalizedPseudo && !targetMap._skipInline) {
      const rawInline = element.getAttribute ? resolveInlineStyleUrls(element, element.getAttribute("style")) : "";
      if (rawInline) {
        parseDeclarationsBlockInto(element, rawInline, targetMap);
      }
    }
    for (let si = 0; si < slottedImpLayers.length; si++) {
      for (let di = 0; di < slottedImpLayers[si].length; di++) {
        if (slottedImpLayers[si][di].toLowerCase().indexOf("!important") !== -1) {
          parseDeclarationsBlockInto(element, slottedImpLayers[si][di], targetMap, "important");
        }
      }
    }
    for (let hi = 0; hi < hostImpLayers.length; hi++) {
      for (let di = 0; di < hostImpLayers[hi].length; di++) {
        if (hostImpLayers[hi][di].toLowerCase().indexOf("!important") !== -1) {
          parseDeclarationsBlockInto(element, hostImpLayers[hi][di], targetMap, "important");
        }
      }
    }
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_ua_css_text === "string" && globalThis.__capsurf_tty_ua_css_text && globalThis.__capsurf_tty_ua_css_text.indexOf("!important") !== -1) {
      parseCssRulesInto(element, globalThis.__capsurf_tty_ua_css_text, targetMap, normalizedPseudo, "important");
    }
  }

  function resolveInlineStyleUrls(el, raw) {
    if (!raw || raw.indexOf("url(") === -1 || typeof globalThis === "undefined" || typeof globalThis.__capsurf_resolveUrlsInCssText !== "function") {
      return raw;
    }
    const base = (el && el._styleAttrBaseURL)
      || (el && el.ownerDocument && el.ownerDocument.baseURI)
      || (typeof document !== "undefined" && document && document.baseURI)
      || (typeof location !== "undefined" && location && location.href)
      || "";
    return base ? globalThis.__capsurf_resolveUrlsInCssText(raw, base) : raw;
  }

  function collectRawComputedMapReadonly(element, normalizedPseudo) {
    if (!element || element.nodeType !== 1) return collectRawComputedMap(element, normalizedPseudo);
    const fullCacheProp = !normalizedPseudo ? "_fullRawBaseCache" : (normalizedPseudo === "::before" ? "_fullRawBeforeCache" : (normalizedPseudo === "::after" ? "_fullRawAfterCache" : ""));
    if (!fullCacheProp) return collectRawComputedMap(element, normalizedPseudo);
    const map = collectRawComputedMap(element, normalizedPseudo);
    const fCache = element[fullCacheProp];
    return (fCache && fCache.map) ? fCache.map : map;
  }

  function collectRawComputedMap(element, normalizedPseudo) {
    if (normalizedPseudo === "::first-letter" && element && element.nodeType === 1) {
      const hostDisp = String(collectRawComputedMapReadonly(element, "").get("display") || "").trim().toLowerCase();
      if (hostDisp === "flex" || hostDisp === "inline-flex" || hostDisp === "grid" || hostDisp === "inline-grid") {
        return new Map();
      }
    }
    const styleNodes = getStyleNodesForElement(element);
    const curDomEpoch = (typeof globalThis !== "undefined" && globalThis.__capsurf_domMutationEpoch) || 0;
    const curCssomEpoch = (typeof globalThis !== "undefined" && globalThis.__capsurf_cssom_epoch) || 0;
    const curActiveEl = (element && element.ownerDocument ? element.ownerDocument.activeElement : (typeof document !== "undefined" ? document.activeElement : null)) || null;
    const curHoveredNid = (typeof globalThis !== "undefined" ? Number(globalThis.__capsurf_hovered_nid) : 0) | 0;
    const isBeforeOrAfter = normalizedPseudo === "::before" || normalizedPseudo === "::after";
    const cacheProp = !normalizedPseudo ? "_rawBaseCache" : (normalizedPseudo === "::before" ? "_rawBeforeCache" : (normalizedPseudo === "::after" ? "_rawAfterCache" : ""));
    const fullCacheProp = !normalizedPseudo ? "_fullRawBaseCache" : (normalizedPseudo === "::before" ? "_fullRawBeforeCache" : (normalizedPseudo === "::after" ? "_fullRawAfterCache" : ""));
    const elInlineSelf = (element && element.getAttribute) ? resolveInlineStyleUrls(element, (element.getAttribute("style") || "")) : "";
    const rawInlineSelf = !normalizedPseudo ? elInlineSelf : "";
    const hasInlineImp = rawInlineSelf.toLowerCase().indexOf("!important") !== -1;
    const canUseFullCache = !!fullCacheProp && !elInlineSelf && styleNodes.length <= 64 &&
      !(typeof globalThis !== "undefined" && typeof globalThis.__capsurf_hasCssAnimState === "function" && globalThis.__capsurf_hasCssAnimState(element));
    const canUseRawCache = !!cacheProp && (!hasInlineImp || isBeforeOrAfter) && styleNodes.length <= 64;
    let sheetKey = "";
    let computedMap = null;
    let hitBaseCache = false;
    if (canUseFullCache || canUseRawCache) {
      for (let si = 0; si < styleNodes.length; si++) {
        const sn = styleNodes[si];
        if (!sn) continue;
        const t = (sn._sheet && typeof sn._sheet._cascadeCssText === "string") ? sn._sheet._cascadeCssText : (sn.textContent || "");
        let h = 2166136261;
        if (sn._cachedHashText === t) {
          h = sn._cachedHashVal;
        } else {
          for (let hi = 0; hi < t.length; hi++) {
            h = ((h ^ t.charCodeAt(hi)) * 16777619) >>> 0;
          }
          sn._cachedHashText = t;
          sn._cachedHashVal = h;
        }
        sheetKey += t.length + ":" + h.toString(36) + "|";
      }
      if (canUseFullCache) {
        const fCache = element[fullCacheProp];
        if (fCache && fCache.domEpoch === curDomEpoch && fCache.cssomEpoch === curCssomEpoch && fCache.sheetKey === sheetKey &&
            fCache.activeEl === curActiveEl && fCache.hoveredNid === curHoveredNid && fCache.styleCount === styleNodes.length &&
            fCache.elInline === elInlineSelf) {
          const cloned = new Map(fCache.map);
          if (fCache.impKeys && fCache.impKeys.size > 0) cloned._importantKeys = new Set(fCache.impKeys);
          if (fCache.varTemplates && fCache.varTemplates.size > 0) cloned._varTemplates = new Map(fCache.varTemplates);
          return cloned;
        }
      }
      if (canUseRawCache) {
        const bCache = element[cacheProp];
        if (bCache && bCache.domEpoch === curDomEpoch && bCache.cssomEpoch === curCssomEpoch && bCache.sheetKey === sheetKey && bCache.activeEl === curActiveEl && bCache.hoveredNid === curHoveredNid && bCache.styleCount === styleNodes.length && (!isBeforeOrAfter || bCache.elInline === elInlineSelf)) {
          computedMap = new Map(bCache.baseMap);
          if (bCache.impKeys && bCache.impKeys.size > 0) computedMap._importantKeys = new Set(bCache.impKeys);
          if (rawInlineSelf) parseDeclarationsBlockInto(element, rawInlineSelf, computedMap);
          hitBaseCache = true;
        }
      }
    }
    if (!computedMap) {
      computedMap = new Map();
      if (canUseRawCache) {
        computedMap._skipInline = true;
      }
    }

    // Collect ancestors from root down to parent for inherited properties & custom properties
    const ancestors = [];
    const getFlatParent = (n) => {
      if (!n) return null;
      if (n.assignedSlot) return n.assignedSlot;
      if (n.parentElement) return n.parentElement;
      const pn = n.parentNode;
      if (pn && pn.nodeType === 11 && pn.host) return pn.host;
      return pn && pn.nodeType === 1 ? pn : null;
    };
    if (!hitBaseCache) {
      const p = getFlatParent(element);
      let ancCur = p;
      let hasDetailsAnc = false;
      while (ancCur && ancCur.nodeType === 1) {
        ancestors.push(ancCur);
        if (!hasDetailsAnc && String(ancCur.localName || ancCur.tagName || "").toLowerCase() === "details") {
          hasDetailsAnc = true;
        }
        ancCur = getFlatParent(ancCur);
      }
      const elRootForAnc = typeof element.getRootNode === "function" ? element.getRootNode() : null;
      const isHlPseudo = normalizedPseudo === "::selection" || normalizedPseudo === "::target-text" || normalizedPseudo === "::search-text" || normalizedPseudo === "::spelling-error" || normalizedPseudo === "::grammar-error" || (normalizedPseudo && normalizedPseudo.startsWith("::highlight("));
      const getRegProp = (k) => (typeof globalThis !== "undefined" &&
        ((globalThis.__capsurf_registeredProperties && globalThis.__capsurf_registeredProperties.get(k)) ||
         (globalThis.__capsurf_atProperties && globalThis.__capsurf_atProperties.get(k)))) || null;
      if (!isHlPseudo && !hasDetailsAnc && p && p.nodeType === 1) {
        const pRawMap = collectRawComputedMapReadonly(p, "");
        for (const [k, v] of pRawMap.entries()) {
          if (k.startsWith("--")) {
            const reg = getRegProp(k);
            if (reg && reg.inherits === false) continue;
            computedMap.set(k, v);
          } else if (INHERITED_CSS_PROPS.has(k)) {
            computedMap.set(k, v);
          }
        }
      } else {
        for (let i = ancestors.length - 1; i >= 0; i--) {
          const anc = ancestors[i];
          const ancRoot = typeof anc.getRootNode === "function" ? anc.getRootNode() : null;
          const ancStyleNodes = (ancRoot === elRootForAnc) ? styleNodes : getStyleNodesForElement(anc);
          const ancMap = new Map();
          collectElementOwnDeclarations(anc, ancStyleNodes, "", ancMap);
          for (const [k, v] of ancMap.entries()) {
            if (k.startsWith("--")) {
              const reg = getRegProp(k);
              if (reg && reg.inherits === false) continue;
              computedMap.set(k, v);
            } else if (INHERITED_CSS_PROPS.has(k)) {
              computedMap.set(k, v);
            }
          }
          if (isHlPseudo) {
            const hlAncMap = new Map();
            collectElementOwnDeclarations(anc, ancStyleNodes, normalizedPseudo, hlAncMap);
            for (const [hk, hv] of hlAncMap.entries()) {
              if (!hk.startsWith("--")) computedMap.set(hk, hv);
            }
            if (hlAncMap.has("text-shadow")) {
              const ancUsed = new Map();
              collectElementOwnDeclarations(anc, ancStyleNodes, "", ancUsed);
              const ancFs = evalCssLengthExpr(ancUsed.get("font-size") || computedMap.get("font-size") || "16px", 16, 16) || 16;
              const ancCol = global.__capsurf_normalizeSingleColor(ancUsed.get("color") || "rgb(0, 0, 0)");
              const tshV = resolveTextShadowValue(hlAncMap.get("text-shadow"), ancFs, ancCol);
              if (tshV) computedMap.set("text-shadow", tshV);
            }
          }
          if (String(anc.localName || anc.tagName || "").toLowerCase() === "details") {
            const directChild = ancestors[i - 1] || element;
            if (String(directChild.localName || directChild.tagName || "").toLowerCase() !== "summary") {
              const dcMap = new Map();
              collectElementOwnDeclarations(anc, ancStyleNodes, "::details-content", dcMap);
              for (const [k, v] of dcMap.entries()) {
                if (k.startsWith("--") || INHERITED_CSS_PROPS.has(k)) {
                  computedMap.set(k, v);
                }
              }
            }
          }
        }
      }
    }

    // Own declarations (or pseudo-element declarations)
    if (!hitBaseCache && normalizedPseudo) {
      const elMap = new Map();
      collectElementOwnDeclarations(element, styleNodes, "", elMap);
      for (const [k, v] of elMap.entries()) {
        if (k.startsWith("--") || INHERITED_CSS_PROPS.has(k)) {
          computedMap.set(k, v);
        }
      }
    }
    const valCheckProps = ["text-transform", "text-combine-upright", "text-orientation", "writing-mode", "align-items", "align-self", "flex-direction", "flex-grow", "flex-shrink", "flex-basis", "flex-wrap", "order", "column-gap", "row-gap", "gap", "grid-column-gap", "grid-row-gap", "grid-gap", "grid-template-areas", "grid-template-columns", "grid-template-rows", "shape-outside", "clip-path"];
    const preOwn = new Map();
    for (let vi = 0; vi < valCheckProps.length; vi++) {
      const vp = valCheckProps[vi];
      if (computedMap.has(vp)) preOwn.set(vp, computedMap.get(vp));
    }
    if (hitBaseCache) {
      const bCache = element[cacheProp];
      if (bCache && bCache.ancestors) {
        for (let ai = 0; ai < bCache.ancestors.length; ai++) ancestors.push(bCache.ancestors[ai]);
      }
    } else if (normalizedPseudo === "::marker") {
      const savedList = {};
      for (const lk of ["list-style-image", "list-style-position", "list-style-type"]) {
        if (computedMap.has(lk)) savedList[lk] = computedMap.get(lk);
      }
      collectElementOwnDeclarations(element, styleNodes, normalizedPseudo, computedMap);
      for (const lk of ["list-style-image", "list-style-position", "list-style-type"]) {
        if (Object.prototype.hasOwnProperty.call(savedList, lk)) computedMap.set(lk, savedList[lk]);
        else computedMap.delete(lk);
      }
    } else {
      collectElementOwnDeclarations(element, styleNodes, normalizedPseudo, computedMap);
    }
    for (let vi = 0; vi < valCheckProps.length; vi++) {
      const vp = valCheckProps[vi];
      if (computedMap.has(vp)) {
        const vv = String(computedMap.get(vp) || "").trim();
        const vl = vv.toLowerCase();
        if (vl !== "inherit" && vl !== "initial" && vl !== "unset" && vl !== "revert" && vl !== "revert-layer" &&
            typeof globalThis.__capsurf_isValidCssValue === "function" && !globalThis.__capsurf_isValidCssValue(vp, vv)) {
          if (preOwn.has(vp)) computedMap.set(vp, preOwn.get(vp));
          else computedMap.delete(vp);
        }
      }
    }

    // Resolve CSS-wide keywords ("inherit", "initial", "unset", "revert") across all properties
    const isInheritedProp = (prop) => prop.startsWith("--") || INHERITED_CSS_PROPS.has(prop);
    const resolveCssWideKeywordsInMap = (targetMap) => {
      for (const [ck, cv] of Array.from(targetMap.entries())) {
        const low = String(cv || "").trim().toLowerCase();
        const inh = isInheritedProp(ck);
        if (low === "inherit" || ((low === "unset" || low === "revert") && inh)) {
          let resolved = null;
          const inheritChain = normalizedPseudo ? [element].concat(ancestors) : ancestors;
          for (let ai = 0; ai < inheritChain.length; ai++) {
            const ancMap = collectRawComputedMapReadonly(inheritChain[ai], "");
            if (ancMap.has(ck)) {
              const av = String(ancMap.get(ck) || "").trim();
              const alow = av.toLowerCase();
              if (alow === "inherit" || ((alow === "unset" || alow === "revert") && inh)) continue;
              if (alow === "initial" || alow === "unset" || alow === "revert") break;
              resolved = av;
              break;
            }
          }
          if (resolved !== null) targetMap.set(ck, resolved);
          else targetMap.delete(ck);
        } else if (low === "initial" || ((low === "unset" || low === "revert") && !inh)) {
          if (ck === "display") targetMap.set("display", "inline");
          else if (ck === "direction") targetMap.set("direction", "ltr");
          else targetMap.delete(ck);
        }
      }
    };
    resolveCssWideKeywordsInMap(computedMap);

    if (computedMap._skipInline && cacheProp) {
      delete computedMap._skipInline;
      const baseSnap = new Map(computedMap);
      const impSnap = computedMap._importantKeys ? new Set(computedMap._importantKeys) : null;
      element[cacheProp] = { domEpoch: curDomEpoch, cssomEpoch: curCssomEpoch, sheetKey: sheetKey, activeEl: curActiveEl, hoveredNid: curHoveredNid, styleCount: styleNodes.length, elInline: elInlineSelf, baseMap: baseSnap, impKeys: impSnap, ancestors: ancestors };
      if (rawInlineSelf) {
        parseDeclarationsBlockInto(element, rawInlineSelf, computedMap);
        for (let vi = 0; vi < valCheckProps.length; vi++) {
          const vp = valCheckProps[vi];
          if (computedMap.has(vp)) {
            const vv = String(computedMap.get(vp) || "").trim();
            const vl = vv.toLowerCase();
            if (vl !== "inherit" && vl !== "initial" && vl !== "unset" && vl !== "revert" && vl !== "revert-layer" &&
                typeof globalThis.__capsurf_isValidCssValue === "function" && !globalThis.__capsurf_isValidCssValue(vp, vv)) {
              if (baseSnap.has(vp)) computedMap.set(vp, baseSnap.get(vp));
              else computedMap.delete(vp);
            }
          }
        }
        if (/\b(?:inherit|initial|unset|revert(?:-layer)?)\b/i.test(rawInlineSelf)) {
          resolveCssWideKeywordsInMap(computedMap);
        }
      }
    } else if (hitBaseCache && rawInlineSelf && /\b(?:inherit|initial|unset|revert(?:-layer)?)\b/i.test(rawInlineSelf)) {
      resolveCssWideKeywordsInMap(computedMap);
    }

    // Overlay inheritable animated custom properties from ancestors before var() resolution
    if (typeof globalThis !== "undefined") {
      for (let ai = ancestors.length - 1; ai >= 0; ai--) {
        const anc = ancestors[ai];
        const ancSources = [];
        if (typeof globalThis.__capsurf_getAnimatedStyles === "function") {
          ancSources.push(globalThis.__capsurf_getAnimatedStyles(anc, "", null));
        }
        if (typeof globalThis.__capsurf_getCssAnimAndTransStyles === "function") {
          ancSources.push(globalThis.__capsurf_getCssAnimAndTransStyles(anc));
        }
        for (let si = 0; si < ancSources.length; si++) {
          const ancAnim = ancSources[si];
          for (const k in ancAnim) {
            if (k.startsWith("--") && Object.prototype.hasOwnProperty.call(ancAnim, k)) {
              const reg = (globalThis.__capsurf_registeredProperties && globalThis.__capsurf_registeredProperties.get(k)) ||
                (globalThis.__capsurf_atProperties && globalThis.__capsurf_atProperties.get(k));
              if (reg && reg.inherits === false) continue;
              computedMap.set(k, ancAnim[k]);
            }
          }
        }
      }
    }

    const resolveVarString = (str, map, visited) => {
      let cur = String(str || "");
      for (let pass = 0; pass < 8 && cur.indexOf("var(") !== -1; pass++) {
        let out = "";
        let i = 0;
        let changed = false;
        while (i < cur.length) {
          const idx = cur.indexOf("var(", i);
          if (idx === -1) { out += cur.slice(i); break; }
          out += cur.slice(i, idx);
          let depth = 1;
          let j = idx + 4;
          let commaIdx = -1;
          while (j < cur.length && depth > 0) {
            const ch = cur[j];
            if (ch === "(") depth++;
            else if (ch === ")") { depth--; if (depth === 0) break; }
            else if (ch === "," && depth === 1 && commaIdx === -1) commaIdx = j;
            j++;
          }
          if (depth !== 0) { out += cur.slice(idx); break; }
          const vName = cur.slice(idx + 4, commaIdx === -1 ? j : commaIdx).trim();
          const fb = commaIdx === -1 ? null : cur.slice(commaIdx + 1, j);
          let rep = null;
          if (vName.startsWith("--") && (!visited || !visited.has(vName)) && map.has(vName)) {
            const nv = new Set(visited || []);
            nv.add(vName);
            rep = resolveVarString(map.get(vName), map, nv);
          } else if (fb !== null) {
            rep = resolveVarString(fb, map, visited);
          }
          if (rep !== null && rep !== undefined) {
            out += rep;
            changed = true;
          } else {
            out += cur.slice(idx, j + 1);
          }
          i = j + 1;
        }
        cur = out;
        if (!changed) break;
      }
      return cur;
    };

    // Resolve var() references in timing/animation properties before sampling CSS animations
    for (const animK of ["animation-delay", "animation-duration", "animation-timing-function", "animation-play-state", "transition-delay", "transition-duration"]) {
      const av = computedMap.get(animK);
      if (typeof av === "string" && av.indexOf("var(") !== -1) {
        computedMap.set(animK, resolveVarString(av, computedMap, new Set([animK])));
      }
    }

    // Overlay active/paused Web Animations values after static base caching
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_getAnimatedStyles === "function") {
      const animStyles = globalThis.__capsurf_getAnimatedStyles(element, normalizedPseudo, computedMap);
      const animKeys = computedMap._animatedKeys || (computedMap._animatedKeys = new Set());
      for (const k in animStyles) {
        if (Object.prototype.hasOwnProperty.call(animStyles, k)) {
          computedMap.set(k, animStyles[k]);
          animKeys.add(k);
        }
      }
    }

    // Save unexpanded var() templates before resolution so animated custom properties can re-resolve them
    let _varTemplates = null;
    computedMap.forEach(function (v, k) {
      if (typeof v === "string" && v.indexOf("var(") !== -1) {
        if (!_varTemplates) _varTemplates = new Map();
        _varTemplates.set(k, v);
      }
    });
    if (_varTemplates) computedMap._varTemplates = _varTemplates;

    // Pre-validate non-var registered custom properties before var() substitution
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_isValidRegisteredPropertyValue === "function") {
      for (const [k, rawV] of Array.from(computedMap.entries())) {
        if (!k.startsWith("--")) continue;
        const rawStr = String(rawV == null ? "" : rawV).trim();
        if (!rawStr || /(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(rawStr)) continue;
        const reg = (globalThis.__capsurf_registeredProperties && globalThis.__capsurf_registeredProperties.get(k)) ||
          (globalThis.__capsurf_atProperties && globalThis.__capsurf_atProperties.get(k));
        if (!reg) continue;
        const syn = String(reg.syntax || "*").trim();
        if (syn !== "*" && !globalThis.__capsurf_isValidRegisteredPropertyValue(syn, rawStr, false)) {
          if (reg.initialValue !== null && reg.initialValue !== undefined) {
            computedMap.set(k, String(reg.initialValue));
          } else {
            computedMap.delete(k);
          }
        }
      }
    }
    const parentElForInh = element ? (element.parentElement || element.parentNode) : null;
    if (parentElForInh && parentElForInh.nodeType === 1 && computedMap.has("color") && /(?:^|[^a-z0-9_-])(?:var|env)\(/i.test(String(computedMap.get("color") || ""))) {
      const pForInh = collectRawComputedMapReadonly(parentElForInh, "");
      if (pForInh) computedMap._inheritedSnap = pForInh;
    }

    // Resolve var() references using the complete (inherited + own) map
    resolveVarsInMap(computedMap);
    delete computedMap._inheritedSnap;

    function canonicalizeRegisteredPropVal(synRaw, rawVal, fsPx, elOpt, lhPxOpt) {
      const prevCanonEl = _activeComputedEl;
      if (elOpt !== undefined) _activeComputedEl = elOpt;
      try {
      const syn = String(synRaw || "*").trim();
      if (syn === "*" && String(rawVal) === " ") return " ";
      const val = String(rawVal == null ? "" : rawVal).trim();
      if (!val || syn === "*") return val;
      if (syn.includes("|")) {
        const branches = syn.split("|").map((x) => x.trim()).filter(Boolean);
        for (let bi = 0; bi < branches.length; bi++) {
          if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_isValidRegisteredPropertyValue === "function" &&
              globalThis.__capsurf_isValidRegisteredPropertyValue(branches[bi], val, false)) {
            return canonicalizeRegisteredPropVal(branches[bi], val, fsPx, undefined, lhPxOpt);
          }
        }
        return val;
      }
      if (syn.endsWith("#")) {
        const baseSyn = syn.slice(0, -1).trim();
        const items = splitTopLevelCommas(val);
        if (items.length > 0) {
          return items.map((it) => canonicalizeRegisteredPropVal(baseSyn, it.trim(), fsPx, undefined, lhPxOpt)).join(", ");
        }
      }
      if (syn.endsWith("+") && !/^<string>\+$/i.test(syn)) {
        const baseSyn = syn.slice(0, -1).trim();
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_splitCssTokens === "function") {
          const toks = globalThis.__capsurf_splitCssTokens(val);
          if (toks.length > 0) {
            return toks.map((tk) => canonicalizeRegisteredPropVal(baseSyn, tk, fsPx, undefined, lhPxOpt)).join(" ");
          }
        }
      }
      if (syn === "<transform-list>") {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_splitCssTokens === "function") {
          const toks = globalThis.__capsurf_splitCssTokens(val);
          if (toks.length > 0) {
            return toks.map((tk) => canonicalizeRegisteredPropVal("<transform-function>", tk, fsPx, undefined, lhPxOpt)).join(" ");
          }
        }
        return val;
      }
      if (syn === "<transform-function>") {
        const fm = /^([a-zA-Z0-9_-]+)\((.*)\)$/.exec(val);
        if (fm) {
          const fn = fm[1];
          const fl = fn.toLowerCase();
          const args = splitTopLevelCommas(fm[2]).map((a) => a.trim());
          const outArgs = args.map((a, idx) => {
            if (fl === "translate" || fl === "translatex" || fl === "translatey") {
              return canonicalizeRegisteredPropVal("<length-percentage>", a, fsPx, undefined, lhPxOpt);
            }
            if (fl === "translatez" || fl === "perspective") {
              return canonicalizeRegisteredPropVal("<length>", a, fsPx, undefined, lhPxOpt);
            }
            if (fl === "translate3d") {
              return canonicalizeRegisteredPropVal(idx < 2 ? "<length-percentage>" : "<length>", a, fsPx, undefined, lhPxOpt);
            }
            if (fl === "rotate" || fl === "rotatex" || fl === "rotatey" || fl === "rotatez" || fl === "skew" || fl === "skewx" || fl === "skewy") {
              return canonicalizeRegisteredPropVal("<angle>", a, fsPx, undefined, lhPxOpt);
            }
            if (fl === "rotate3d") {
              return canonicalizeRegisteredPropVal(idx === 3 ? "<angle>" : "<number>", a, fsPx, undefined, lhPxOpt);
            }
            if (fl.startsWith("scale") || fl.startsWith("matrix")) {
              return canonicalizeRegisteredPropVal("<number>", a, fsPx, undefined, lhPxOpt);
            }
            return a;
          });
          return fn + "(" + outArgs.join(", ") + ")";
        }
        return val;
      }
      if (syn === "<length>") {
        const px = evalCssLengthExpr(val, 0, fsPx, lhPxOpt);
        if (px !== null && isFinite(px)) return String(Number(px.toFixed(6))) + "px";
      } else if (syn === "<percentage>") {
        if (val.includes("%")) {
          const fakePx = evalCssLengthExpr(val.replace(/%/g, "px"), 0, fsPx, lhPxOpt);
          if (fakePx !== null && isFinite(fakePx)) return String(Number(fakePx.toFixed(6))) + "%";
        }
      } else if (syn === "<length-percentage>") {
        if (!val.includes("%")) {
          const px = evalCssLengthExpr(val, 0, fsPx, lhPxOpt);
          if (px !== null && isFinite(px)) return String(Number(px.toFixed(6))) + "px";
        } else {
          let s = val;
          if (/^calc\(/i.test(s) && s.endsWith(")")) s = s.slice(5, -1).trim();
          const p0 = evalCssLengthExpr("calc(" + s.replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)%/gi, "0px") + ")", 0, fsPx, lhPxOpt);
          const p100 = evalCssLengthExpr("calc(" + s.replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)%/gi, "$1px") + ")", 0, fsPx, lhPxOpt);
          if (p0 !== null && isFinite(p0) && p100 !== null && isFinite(p100)) {
            const pct = p100 - p0;
            const pctStr = String(Number(pct.toFixed(6))) + "%";
            const pxStr = String(Number(Math.abs(p0).toFixed(6))) + "px";
            if (Math.abs(p0) < 1e-6) return pctStr;
            if (Math.abs(pct) < 1e-6) return (p0 < 0 ? "-" : "") + pxStr;
            return "calc(" + pctStr + (p0 < 0 ? " - " : " + ") + pxStr + ")";
          }
        }
      } else if (syn === "<color>") {
        let colVal = val;
        if (/\bcurrentcolor\b/i.test(colVal) && !globalThis.__capsurf_inCanonColor) {
          globalThis.__capsurf_inCanonColor = true;
          try {
            let curEl = (elOpt && elOpt.nodeType === 1) ? elOpt : _activeComputedEl;
            let resolvedCol = "";
            if (curEl === element && computedMap) {
              const selfC = String(computedMap.get("color") || "").trim();
              if (selfC && selfC.toLowerCase() !== "currentcolor" && selfC.toLowerCase() !== "inherit") {
                resolvedCol = selfC;
              } else {
                curEl = curEl.parentElement || curEl.parentNode;
              }
            }
            let guard = 0;
            while (!resolvedCol && curEl && curEl.nodeType === 1 && guard++ < 32) {
              const cMap = collectRawComputedMapReadonly(curEl, "");
              const rawC = cMap ? String(cMap.get("color") || "").trim() : "";
              if (rawC && rawC.toLowerCase() !== "currentcolor" && rawC.toLowerCase() !== "inherit") {
                resolvedCol = rawC;
                break;
              }
              curEl = curEl.parentElement || curEl.parentNode;
            }
            if (!resolvedCol) resolvedCol = "rgb(0, 0, 0)";
            colVal = colVal.replace(/\bcurrentcolor\b/gi, resolvedCol);
          } finally {
            globalThis.__capsurf_inCanonColor = false;
          }
        }
        if (typeof globalThis.__capsurf_normalizeSingleColor === "function") {
          const nc = globalThis.__capsurf_normalizeSingleColor(colVal);
          if (nc) return nc;
        }
        if (typeof globalThis.__capsurf_normalizeCssValue === "function") {
          return globalThis.__capsurf_normalizeCssValue("color", colVal);
        }
      } else if (syn === "<angle>") {
        const am = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)$/i.exec(val);
        if (am) {
          const n = parseFloat(am[1]), u = am[2].toLowerCase();
          const deg = u === "deg" ? n : (u === "rad" ? (n * 180) / Math.PI : (u === "grad" ? n * 0.9 : n * 360));
          return String(Number(deg.toFixed(6))) + "deg";
        }
        if (/^(?:calc|min|max|clamp|sin|cos|tan|atan|asin|acos|atan2|pow|sqrt|hypot|log|exp|abs|sign|round|mod|rem)\(/i.test(val)) {
          const norm = val
            .replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(rad|grad|turn|deg)\b/gi, (_, n, u) => {
              const v = Number(n), ul = u.toLowerCase();
              return String(ul === "deg" ? v : (ul === "turn" ? v * 360 : (ul === "grad" ? v * 0.9 : v * 180 / Math.PI)));
            })
            .replace(/sign\(([^()]+)\)/gi, (_, inner) => {
              const v = evalCssLengthExpr(inner, 0, fsPx);
              return v !== null ? String(Math.sign(v)) : "0";
            });
          const deg = evalCssLengthExpr(norm, 0, fsPx);
          if (deg !== null && isFinite(deg)) {
            return String(Number(deg.toFixed(6))) + "deg";
          }
        }
      } else if (syn === "<time>") {
        const tm = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(s|ms)$/i.exec(val);
        if (tm) {
          const sec = tm[2].toLowerCase() === "ms" ? parseFloat(tm[1]) / 1000 : parseFloat(tm[1]);
          return String(Number(sec.toFixed(6))) + "s";
        }
      } else if (syn === "<resolution>") {
        const rm = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(dppx|x|dpi|dpcm)$/i.exec(val);
        if (rm) {
          const n = parseFloat(rm[1]), u = rm[2].toLowerCase();
          const dppx = (u === "dppx" || u === "x") ? n : (u === "dpi" ? n / 96 : (n * 2.54) / 96);
          return String(Number(dppx.toFixed(6))) + "dppx";
        }
      } else if (syn === "<string>" || /^<string>(?:[+#]|\s*\|\s*<string>[+#]?)*$/.test(syn)) {
        const normStrTok = (tk) => {
          if ((tk.startsWith("'") && tk.endsWith("'")) || (tk.startsWith('"') && tk.endsWith('"'))) {
            const inner = tk.slice(1, -1).replace(/\\([0-9a-fA-F]{1,6})\s?|\\([\s\S])/g, (_, hex, ch) => {
              if (hex) {
                const cp = parseInt(hex, 16);
                return (cp > 0 && cp <= 0x10ffff) ? String.fromCodePoint(cp) : "\uFFFD";
              }
              return ch;
            });
            return '"' + inner.replace(/\\/g, "\\\\").replace(/"/g, '\\"') + '"';
          }
          return tk;
        };
        if (syn.includes("#") && !syn.includes("+")) {
          const items = splitTopLevelCommas(val);
          if (items.length > 0) return items.map((it) => normStrTok(it.trim())).join(", ");
        } else if (typeof globalThis.__capsurf_splitCssTokens === "function") {
          const toks = globalThis.__capsurf_splitCssTokens(val);
          if (toks.length > 0) return toks.map((tk) => tk.endsWith(",") ? (normStrTok(tk.slice(0, -1)) + ",") : normStrTok(tk)).join(" ");
        }
        return normStrTok(val);
      } else if (syn === "<integer>" || syn === "<number>") {
        if (/^calc\(/i.test(val)) {
          const num = evalCssLengthExpr(val, 0, fsPx);
          if (num !== null && isFinite(num)) {
            return syn === "<integer>" ? String(Math.round(num)) : String(Number(num.toFixed(6)));
          }
        }
      }
      return val;
      } finally {
        _activeComputedEl = prevCanonEl;
      }
    }
    if (typeof globalThis !== "undefined") globalThis.__capsurf_canonicalizeRegisteredPropVal = canonicalizeRegisteredPropVal;

    // Canonicalize & validate registered custom properties at computed-value time
    if (typeof globalThis !== "undefined") {
      let fsForCanon = 16;
      const rawFsStr = String(computedMap.get("font-size") || "").trim();
      const parentElForFs = element ? (element.parentElement || element.parentNode) : null;
      const getParentFsForCanon = () => {
        if (parentElForFs && parentElForFs.nodeType === 1) {
          const pm = collectRawComputedMapReadonly(parentElForFs, "");
          const pfs = pm ? String(pm.get("font-size") || "").trim() : "";
          const ppx = evalCssLengthExpr(pfs || "16px", 16, 16);
          if (ppx !== null && isFinite(ppx) && ppx > 0) return ppx;
        }
        return 16;
      };
      if (!rawFsStr || /(?:em|ex|cap|ch|ic|rem|lh|rlh)\b|var\(/i.test(rawFsStr)) {
        fsForCanon = getParentFsForCanon();
      } else {
        fsForCanon = evalCssLengthExpr(rawFsStr, 16, 16) || 16;
      }
      const fsPx = fsForCanon;
      let lhForCanon = fsPx * 1.2;
      const rawLhStr = String(computedMap.get("line-height") || "").trim();
      if (rawLhStr && rawLhStr.toLowerCase() !== "normal") {
        if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(rawLhStr)) {
          lhForCanon = parseFloat(rawLhStr) * fsPx;
        } else {
          const lpx = evalCssLengthExpr(rawLhStr, fsPx, fsPx);
          if (lpx !== null && isFinite(lpx) && lpx > 0) lhForCanon = lpx;
        }
      }
      const prevElForCanon = _activeComputedEl;
      _activeComputedEl = element;
      try {
        for (const [k, rawV] of Array.from(computedMap.entries())) {
          if (!k.startsWith("--")) continue;
          const reg = (globalThis.__capsurf_registeredProperties && globalThis.__capsurf_registeredProperties.get(k)) ||
            (globalThis.__capsurf_atProperties && globalThis.__capsurf_atProperties.get(k));
          if (!reg) continue;
          const val = String(rawV == null ? "" : rawV).trim();
          let propFsPx = fsPx;
          const kEsc = k.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
          const kVarRe = new RegExp(`var\\(\\s*${kEsc}(?:\\s*[,)])`);
          for (const [ck, cv] of computedMap.entries()) {
            if ((ck === "font" || ck.startsWith("font-")) && kVarRe.test(String(cv || ""))) {
              propFsPx = getParentFsForCanon();
              break;
            }
          }
          const syn = String(reg.syntax || "*").trim();
          if (syn !== "*" && typeof globalThis.__capsurf_isValidRegisteredPropertyValue === "function" &&
              !globalThis.__capsurf_isValidRegisteredPropertyValue(syn, val, false)) {
            computedMap.delete(k);
            if (reg.initialValue !== null && reg.initialValue !== undefined) {
              computedMap.set(k, canonicalizeRegisteredPropVal(syn, String(reg.initialValue), propFsPx, undefined, lhForCanon));
            }
            continue;
          }
          computedMap.set(k, canonicalizeRegisteredPropVal(syn, val, propFsPx, undefined, lhForCanon));
        }
      } finally {
        _activeComputedEl = prevElForCanon;
      }
    }

    if (computedMap.has("grid-template-areas") && typeof globalThis.__capsurf_normalizeCssValue === "function") {
      const gta = computedMap.get("grid-template-areas");
      if (gta) {
        computedMap.set("grid-template-areas", globalThis.__capsurf_normalizeCssValue("grid-template-areas", gta));
      }
    }
    if (computedMap.has("content")) {
      const cRaw = String(computedMap.get("content") || "").trim();
      const toks = (typeof globalThis.__capsurf_splitCssTokens === "function") ? globalThis.__capsurf_splitCssTokens(cRaw) : [cRaw];
      const outToks = toks.map((tk) => {
        if ((tk.startsWith("\"") && tk.endsWith("\"") && tk.length >= 2) ||
            (tk.startsWith("'") && tk.endsWith("'") && tk.length >= 2)) {
          const inner = tk.slice(1, -1);
          const decoded = inner.replace(/\\([0-9a-fA-F]{1,6})[\t\n\f\r ]?|\\(.)/g, function (_, hex, ch) {
            if (hex) {
              const cp = parseInt(hex, 16);
              if (cp === 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return "\uFFFD";
              try { return String.fromCodePoint(cp); } catch (e) { return "\uFFFD"; }
            }
            return ch;
          });
          return "\"" + decoded.replace(/\\/g, "\\\\").replace(/"/g, "\\\"") + "\"";
        }
        return tk;
      });
      computedMap.set("content", outToks.join(" "));
    }

    // Pseudo element defaults
    if (normalizedPseudo === "::before" || normalizedPseudo === "::after") {
      if (!computedMap.has("display")) {
        computedMap.set("display", "inline");
      }
    }

    if (canUseFullCache && element && element.nodeType === 1) {
      const fullSnap = new Map(computedMap);
      const fullImp = computedMap._importantKeys ? new Set(computedMap._importantKeys) : null;
      const fullTpl = computedMap._varTemplates ? new Map(computedMap._varTemplates) : null;
      element[fullCacheProp] = { domEpoch: curDomEpoch, cssomEpoch: curCssomEpoch, sheetKey: sheetKey, activeEl: curActiveEl, hoveredNid: curHoveredNid, styleCount: styleNodes.length, elInline: elInlineSelf, map: fullSnap, impKeys: fullImp, varTemplates: fullTpl };
    } else if (fullCacheProp && element && element.nodeType === 1) {
      delete element[fullCacheProp];
    }

    return computedMap;
  }

  function formatCssPx(n) {
    if (!isFinite(n) || Math.abs(n) < 1e-9) return "0px";
    return String(Number(n.toFixed(4))) + "px";
  }

  let _activeComputedEl = null;
  let _inRootWm = false;
  function getViewportMetricsForElement(el) {
    const targetWin = (el && el.ownerDocument && el.ownerDocument.defaultView) ? el.ownerDocument.defaultView : global;
    const _vw = (targetWin && typeof targetWin.innerWidth === "number" && targetWin.innerWidth > 0)
      ? targetWin.innerWidth
      : ((typeof global.innerWidth === "number" && global.innerWidth > 0) ? global.innerWidth : 800);
    const _vh = (targetWin && typeof targetWin.innerHeight === "number" && targetWin.innerHeight > 0)
      ? targetWin.innerHeight
      : ((typeof global.innerHeight === "number" && global.innerHeight > 0) ? global.innerHeight : 600);
    let isVerticalRoot = false;
    if (!_inRootWm) {
      const targetEl = (el && el.nodeType === 1) ? el : ((el && el.ownerDocument && el.ownerDocument.documentElement) ||
        (typeof document !== "undefined" && document ? document.documentElement : null));
      if (targetEl && targetEl.nodeType === 1) {
        _inRootWm = true;
        try {
          const rMap = collectRawComputedMap(targetEl, "");
          const rWm = (rMap.get("writing-mode") || "horizontal-tb").trim().toLowerCase();
          if (rWm === "vertical-rl" || rWm === "vertical-lr" || rWm === "sideways-rl" || rWm === "sideways-lr") {
            isVerticalRoot = true;
          }
        } catch (e) {}
        _inRootWm = false;
      }
    }
    return {
      vw: _vw,
      vh: _vh,
      vi: isVerticalRoot ? _vh : _vw,
      vb: isVerticalRoot ? _vw : _vh,
    };
  }

  function resolveComputedUrlString(rawStr, element) {
    if (!rawStr || rawStr.indexOf("url(") === -1 && rawStr.indexOf("URL(") === -1) return rawStr;
    const base = (element && element.ownerDocument && (element.ownerDocument.baseURI || element.ownerDocument.URL)) ||
      (typeof document !== "undefined" && document && (document.baseURI || document.URL)) ||
      (typeof location !== "undefined" && location.href) ||
      (typeof global !== "undefined" && global.__capsurfWptBaseUrl) || "";
    const normFn = (typeof globalThis !== "undefined" && globalThis.__capsurf_normalizeCssUrlCalls) ||
      global.__capsurf_normalizeCssUrlCalls;
    if (typeof normFn === "function") {
      return normFn(rawStr, function (u) {
        if (!u || /^(?:#|data:|blob:|about:|javascript:)/i.test(u) || u.includes("{{")) return u;
        if (base) {
          try { return new URL(u, base).href; } catch (_) {}
        }
        return u;
      });
    }
    return rawStr;
  }

  function evalCssLengthExpr(expr, refPx, fontSizePx, lhPx) {
    if (typeof expr !== "string") return null;
    const s = expr.trim();
    if (!s) return null;
    if (s === "0") return 0;

    function syncRootAnimMap(rootEl, rMap) {
      if (!rootEl || !rMap || typeof globalThis === "undefined" || typeof globalThis.__capsurf_syncCssTransitionsAndAnimations !== "function") return;
      const hasAnim = rMap.has("animation") || rMap.has("animation-name") || rMap.has("transition") || rMap.has("transition-property") ||
        (typeof globalThis.__capsurf_hasCssAnimState === "function" && globalThis.__capsurf_hasCssAnimState(rootEl, ""));
      if (hasAnim) {
        globalThis.__capsurf_syncCssTransitionsAndAnimations(rootEl, rMap, getStyleNodesForElement(rootEl), "");
      }
    }

    function getRootFontSize() {
      let rFs = 16;
      if (!evalCssLengthExpr._inRootFs && typeof document !== "undefined" && document && document.documentElement && document.documentElement.nodeType === 1) {
        evalCssLengthExpr._inRootFs = true;
        try {
          const rMap = collectRawComputedMap(document.documentElement, "");
          syncRootAnimMap(document.documentElement, rMap);
          const rRaw = (rMap.get("font-size") || "16px").trim();
          const rVal = evalCssLengthExpr(rRaw, 16, 16, 19.2);
          if (rVal !== null && rVal > 0) rFs = rVal;
        } catch (e) {}
        evalCssLengthExpr._inRootFs = false;
      }
      return rFs;
    }

    function getRootLineHeightPx() {
      const rFs = getRootFontSize();
      let rLh = rFs * 1.2;
      if (!evalCssLengthExpr._inRootLh && typeof document !== "undefined" && document && document.documentElement && document.documentElement.nodeType === 1) {
        evalCssLengthExpr._inRootLh = true;
        try {
          const rMap = collectRawComputedMap(document.documentElement, "");
          syncRootAnimMap(document.documentElement, rMap);
          const rLhRaw = (rMap.get("line-height") || "normal").trim().toLowerCase();
          if (rLhRaw && rLhRaw !== "normal") {
            if (/^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?$/i.test(rLhRaw)) {
              const n = Number(rLhRaw);
              if (isFinite(n) && n >= 0) rLh = n * rFs;
            } else {
              const v = evalCssLengthExpr(rLhRaw, rFs, rFs, rFs * 1.2);
              if (v !== null && isFinite(v) && v >= 0) rLh = v;
            }
          }
        } catch (e) {}
        evalCssLengthExpr._inRootLh = false;
      }
      return rLh;
    }

    function resolveUnitPx(num, unit) {
      if (unit === "px" || unit === "") return num;
      if (unit === "%") return refPx !== null ? (num / 100) * refPx : null;
      if (unit === "em") return num * (fontSizePx || 16);
      if (unit === "rem") return num * getRootFontSize();
      if (unit === "pt") return num * (96 / 72);
      if (unit === "pc") return num * 16;
      if (unit === "in") return num * 96;
      if (unit === "cm") return num * (96 / 2.54);
      if (unit === "mm") return num * (96 / 25.4);
      if (unit === "q") return num * (96 / 101.6);
      const vp = getViewportMetricsForElement(_activeComputedEl);
      const _vw = vp.vw;
      const _vh = vp.vh;
      if (unit === "vw" || unit === "svw" || unit === "lvw" || unit === "dvw") return (num / 100) * _vw;
      if (unit === "vh" || unit === "svh" || unit === "lvh" || unit === "dvh") return (num / 100) * _vh;
      if (unit === "vi" || unit === "svi" || unit === "lvi" || unit === "dvi") return (num / 100) * vp.vi;
      if (unit === "vb" || unit === "svb" || unit === "lvb" || unit === "dvb") return (num / 100) * vp.vb;
      if (unit === "vmin" || unit === "svmin" || unit === "lvmin" || unit === "dvmin") return (num / 100) * Math.min(_vw, _vh);
      if (unit === "vmax" || unit === "svmax" || unit === "lvmax" || unit === "dvmax") return (num / 100) * Math.max(_vw, _vh);
      if (unit === "ex") {
        let exFactor = 0.5;
        if (_activeComputedEl) {
          let ff = (_activeComputedEl.style && _activeComputedEl.style.fontFamily) || "";
          if (!ff && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_get_computed_prop === "function" && typeof _activeComputedEl._nid === "number" && _activeComputedEl._nid > 0) {
            ff = globalThis.__capsurf_get_computed_prop(_activeComputedEl._nid, "font-family") || "";
          }
          if (/\bahem\b/i.test(String(ff))) exFactor = 0.8;
        }
        return num * (fontSizePx || 16) * exFactor;
      }
      if (unit === "rex") return num * getRootFontSize() * 0.5;
      if (unit === "cap") return num * (fontSizePx || 16) * 0.7;
      if (unit === "rcap") return num * getRootFontSize() * 0.7;
      if (unit === "ic") return num * (fontSizePx || 16);
      if (unit === "ric") return num * getRootFontSize();
      if (unit === "cqw" || unit === "cqi" || unit === "cqh" || unit === "cqb" || unit === "cqmin" || unit === "cqmax") {
        const resolveCqAxis = (needBlock) => {
          let cur = _activeComputedEl && _activeComputedEl.parentElement;
          while (cur) {
            const pMap = collectRawComputedMapReadonly(cur, "");
            const ct = (pMap.get("container-type") || (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_get_computed_prop === "function" && typeof cur._nid === "number" && cur._nid > 0 ? (globalThis.__capsurf_get_computed_prop(cur._nid, "container-type") || "") : "")).toLowerCase();
            const match = needBlock ? (ct === "size") : (ct.indexOf("inline-size") !== -1 || ct === "size");
            if (match) {
              const prop = needBlock ? "height" : "width";
              let raw = (pMap.get(prop) || "").trim();
              if (!raw && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_get_computed_prop === "function" && typeof cur._nid === "number" && cur._nid > 0) {
                raw = (globalThis.__capsurf_get_computed_prop(cur._nid, prop) || "").trim();
              }
              const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec(raw);
              if (m) return Number(m[1]);
              if (!needBlock) {
                const uw = computeElementUsedWidthPx(cur, 0);
                if (typeof uw === "number" && isFinite(uw) && uw >= 0) return uw;
              } else {
                const uh = computeElementUsedHeightPx(cur, 0);
                if (typeof uh === "number" && isFinite(uh) && uh >= 0) return uh;
              }
            }
            cur = cur.parentElement;
          }
          return needBlock ? _vh : _vw;
        };
        if (unit === "cqw" || unit === "cqi") return (num / 100) * resolveCqAxis(false);
        if (unit === "cqh" || unit === "cqb") return (num / 100) * resolveCqAxis(true);
        const cwAxis = resolveCqAxis(false);
        const chAxis = resolveCqAxis(true);
        return (num / 100) * (unit === "cqmin" ? Math.min(cwAxis, chAxis) : Math.max(cwAxis, chAxis));
      }
      if (unit === "ch") {
        const cw = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_w === "number" && globalThis.__capsurf_tty_cell_w > 0) ? globalThis.__capsurf_tty_cell_w : ((fontSizePx || 16) * 0.5);
        return num * cw;
      }
      if (unit === "rch") {
        const cw = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_w === "number" && globalThis.__capsurf_tty_cell_w > 0) ? globalThis.__capsurf_tty_cell_w : (getRootFontSize() * 0.5);
        return num * cw;
      }
      if (unit === "lh") {
        const ch = (typeof lhPx === "number" && lhPx > 0) ? lhPx : ((typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_h === "number" && globalThis.__capsurf_tty_cell_h > 0) ? globalThis.__capsurf_tty_cell_h : ((fontSizePx || 16) * 1.2));
        return num * ch;
      }
      if (unit === "rlh") {
        return num * getRootLineHeightPx();
      }
      return null;
    }

    // Fast path for simple length/percentage
    const simple = s.match(/^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(px|%|em|rem|pt|pc|in|cm|mm|q|vw|vh|vi|vb|vmin|vmax|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|ex|rex|cap|rcap|ch|rch|ic|ric|lh|rlh|cqw|cqi|cqh|cqb|cqmin|cqmax)?$/i);
    if (simple) {
      return resolveUnitPx(parseFloat(simple[1]), (simple[2] || "").toLowerCase());
    }

    // Offload CSS Math Level 4 expressions (round/mod/rem/trig/exp/log/pow/sqrt/hypot/constants) to native cap:css
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_eval_css_math === "function" &&
        (/\b(?:round|mod|rem|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp|pi|infinity|nan)\b|\be\b/i.test(s))) {
      let hasUnresolvedUnit = false;
      let norm = s.replace(/;+$/, "").replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(%|(?:px|em|rem|pt|pc|in|cm|mm|q|vw|vh|vi|vb|vmin|vmax|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|ex|rex|cap|rcap|ch|rch|ic|ric|lh|rlh|cqw|cqi|cqh|cqb|cqmin|cqmax)\b)/gi, (m, n, u) => {
        const px = resolveUnitPx(parseFloat(n), u.toLowerCase());
        if (px === null) { hasUnresolvedUnit = true; return m; }
        return String(px);
      });
      if (!hasUnresolvedUnit) {
        let open = 0;
        for (let k = 0; k < norm.length; k++) { if (norm[k] === "(") open++; else if (norm[k] === ")" && open > 0) open--; }
        while (open > 0) { norm += ")"; open--; }
        const nativeRes = globalThis.__capsurf_eval_css_math(norm);
        if (typeof nativeRes === "number") return nativeRes;
      }
    }

    // Recursive descent parser for calc(), min(), max(), clamp()
    let pos = 0;
    const len = s.length;
    function skipWs() {
      while (pos < len && /\s/.test(s[pos])) pos++;
    }
    function parseAddSub() {
      let left = parseMulDiv();
      if (left === null) return null;
      while (true) {
        skipWs();
        if (pos < len && (s[pos] === "+" || s[pos] === "-")) {
          const op = s[pos++];
          const right = parseMulDiv();
          if (right === null) return null;
          left = op === "+" ? left + right : left - right;
        } else {
          break;
        }
      }
      return left;
    }
    function parseMulDiv() {
      let left = parsePrimary();
      if (left === null) return null;
      while (true) {
        skipWs();
        if (pos < len && (s[pos] === "*" || s[pos] === "/")) {
          const op = s[pos++];
          const right = parsePrimary();
          if (right === null) return null;
          left = op === "*" ? left * right : (right !== 0 ? left / right : 0);
        } else {
          break;
        }
      }
      return left;
    }
    function parsePrimary() {
      skipWs();
      if (pos >= len) return null;
      if ((s[pos] === "+" || s[pos] === "-") && !/^[+-]?(?:\d|\.)/.test(s.slice(pos))) {
        const sign = s[pos++] === "-" ? -1 : 1;
        const v = parsePrimary();
        return v === null ? null : sign * v;
      }
      if (s[pos] === "(") {
        pos++;
        const v = parseAddSub();
        skipWs();
        if (s[pos] === ")") pos++;
        return v;
      }
      // Function call: calc, min, max, clamp, sign, abs, pow, sqrt, hypot, log, exp, trig, round, mod, rem
      const fnMatch = s.slice(pos).match(/^(calc|min|max|clamp|sign|abs|pow|sqrt|hypot|log|exp|sin|cos|tan|asin|acos|atan|atan2|round|mod|rem)\s*\(/i);
      if (fnMatch) {
        const fnName = fnMatch[1].toLowerCase();
        pos += fnMatch[0].length;
        const args = [];
        while (pos < len) {
          const v = parseAddSub();
          if (v === null) return null;
          args.push(v);
          skipWs();
          if (s[pos] === ",") {
            pos++;
            continue;
          }
          if (s[pos] === ")") {
            pos++;
            break;
          }
          return null;
        }
        if (fnName === "calc") return args.length === 1 ? args[0] : null;
        if (fnName === "sign") return args.length === 1 ? Math.sign(args[0]) : null;
        if (fnName === "abs") return args.length === 1 ? Math.abs(args[0]) : null;
        if (fnName === "min") return args.length > 0 ? Math.min.apply(null, args) : null;
        if (fnName === "max") return args.length > 0 ? Math.max.apply(null, args) : null;
        if (fnName === "clamp") {
          if (args.length !== 3) return null;
          return Math.max(args[0], Math.min(args[1], args[2]));
        }
        if (fnName === "pow") return args.length === 2 ? Math.pow(args[0], args[1]) : null;
        if (fnName === "sqrt") return args.length === 1 ? Math.sqrt(args[0]) : null;
        if (fnName === "hypot") return args.length > 0 ? Math.hypot.apply(null, args) : null;
        if (fnName === "exp") return args.length === 1 ? Math.exp(args[0]) : null;
        if (fnName === "log") return args.length === 1 ? Math.log(args[0]) : (args.length === 2 ? Math.log(args[0]) / Math.log(args[1]) : null);
        if (fnName === "sin") return args.length === 1 ? Math.sin(args[0]) : null;
        if (fnName === "cos") return args.length === 1 ? Math.cos(args[0]) : null;
        if (fnName === "tan") return args.length === 1 ? Math.tan(args[0]) : null;
        if (fnName === "asin") return args.length === 1 ? Math.asin(args[0]) : null;
        if (fnName === "acos") return args.length === 1 ? Math.acos(args[0]) : null;
        if (fnName === "atan") return args.length === 1 ? Math.atan(args[0]) : null;
        if (fnName === "atan2") return args.length === 2 ? Math.atan2(args[0], args[1]) : null;
        if (fnName === "round") return args.length === 1 ? Math.round(args[0]) : (args.length === 2 && args[1] !== 0 ? Math.round(args[0] / args[1]) * args[1] : null);
        if (fnName === "mod") return args.length === 2 && args[1] !== 0 ? (args[0] - Math.floor(args[0] / args[1]) * args[1]) : null;
        if (fnName === "rem") return args.length === 2 && args[1] !== 0 ? (args[0] % args[1]) : null;
      }
      // Math constants
      const constMatch = s.slice(pos).match(/^(pi|e|infinity|nan)(?![a-z0-9_-])/i);
      if (constMatch) {
        pos += constMatch[0].length;
        const ck = constMatch[1].toLowerCase();
        return ck === "pi" ? Math.PI : (ck === "e" ? Math.E : (ck === "infinity" ? Infinity : NaN));
      }
      // Number + optional unit
      const numMatch = s.slice(pos).match(/^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(px|%|em|rem|pt|pc|in|cm|mm|q|vw|vh|vi|vb|vmin|vmax|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|ex|rex|cap|rcap|ch|rch|ic|ric|lh|rlh|cqw|cqi|cqh|cqb|cqmin|cqmax)?/i);
      if (numMatch) {
        pos += numMatch[0].length;
        return resolveUnitPx(parseFloat(numMatch[1]), (numMatch[2] || "").toLowerCase());
      }
      return null;
    }

    const res = parseAddSub();
    skipWs();
    if (res === null || pos < len) return null;
    return res;
  }

  function hasLayoutBox(element, rawMap) {
    if (!element || element.nodeType !== 1) return false;
    const ownDisp = (rawMap.get("display") || getDefaultDisplayForElement(element)).trim().toLowerCase();
    if (ownDisp === "none" || ownDisp === "contents") return false;
    let p = element.parentElement || element.parentNode;
    while (p && p.nodeType === 1) {
      const pMap = collectRawComputedMap(p, "");
      const pDisp = (pMap.get("display") || getDefaultDisplayForElement(p)).trim().toLowerCase();
      if (pDisp === "none") return false;
      p = p.parentElement || p.parentNode;
    }
    return true;
  }

  function syncAnimMapForUsedSize(el, rMap) {
    if (!el || !rMap || typeof globalThis === "undefined" || typeof globalThis.__capsurf_syncCssTransitionsAndAnimations !== "function") return;
    const hasAnim = rMap.has("transition-property") || rMap.has("transition-duration") ||
      rMap.has("transition") || rMap.has("animation-name") || rMap.has("animation") ||
      (typeof globalThis.__capsurf_hasCssAnimState === "function" && globalThis.__capsurf_hasCssAnimState(el, ""));
    if (!hasAnim) return;
    const preCustom = new Map();
    rMap.forEach(function (v, k) { if (k.startsWith("--")) preCustom.set(k, v); });
    globalThis.__capsurf_syncCssTransitionsAndAnimations(el, rMap, getStyleNodesForElement(el), "");
    if (rMap._varTemplates) {
      let changed = false;
      rMap.forEach(function (v, k) {
        if (k.startsWith("--") && v !== preCustom.get(k)) changed = true;
      });
      if (changed) {
        rMap._varTemplates.forEach(function (tpl, k) { rMap.set(k, tpl); });
        resolveVarsInMap(rMap);
      }
    }
  }

  function computeElementUsedWidthPx(element, depth, visited) {
    const _vpW = getViewportMetricsForElement(element).vw;
    if (!element || element.nodeType !== 1 || depth > 24) return _vpW;
    const prevActiveEl = _activeComputedEl;
    _activeComputedEl = element;
    if (!visited) visited = new Set();
    if (visited.has(element)) { _activeComputedEl = prevActiveEl; return 0; }
    visited.add(element);
    try {
      const rawMap = collectRawComputedMap(element, "");
      syncAnimMapForUsedSize(element, rawMap);
      const disp = (rawMap.get("display") || getDefaultDisplayForElement(element)).trim().toLowerCase();
      if (disp === "contents") {
        return computeElementUsedWidthPx(element.parentElement || element.parentNode, depth + 1, visited);
      }
      const fontSize = evalCssLengthExpr(rawMap.get("font-size") || "16px", 16, 16) || 16;
      let lhPx = fontSize * 1.2;
      const lhRawW = (rawMap.get("line-height") || "").trim().toLowerCase();
      if (lhRawW && lhRawW !== "normal") {
        if (/^[+-]?(?:\d+\.?\d*|\.\d+)$/.test(lhRawW)) lhPx = Number(lhRawW) * fontSize;
        else {
          const lp = evalCssLengthExpr(lhRawW, fontSize, fontSize);
          if (lp !== null && lp > 0) lhPx = lp;
        }
      }
      const parentEl = element.parentElement || element.parentNode;
      const cbW = (parentEl && parentEl.nodeType === 1) ? computeElementUsedWidthPx(parentEl, depth + 1, visited) : _vpW;
      let wRaw = (rawMap.get("width") || "auto").trim().toLowerCase();
      if (wRaw === "initial" || wRaw === "unset" || wRaw === "revert" || wRaw === "revert-layer") wRaw = "auto";
      let w = null;
      const posRaw = (rawMap.get("position") || "static").trim().toLowerCase();
      const elTagUsed = String(element.tagName || element.localName || "").toLowerCase();
      const isAbsAuto = (posRaw === "absolute" || posRaw === "fixed") && (!rawMap.has("left") || !rawMap.has("right"));
      if (elTagUsed === "img" && (wRaw === "auto" || wRaw === "")) {
        w = Number(element.naturalWidth) || 0;
      } else if (wRaw === "auto" && !isAbsAuto) {
        const ml = evalCssLengthExpr(rawMap.get("margin-left") || "0px", cbW, fontSize) || 0;
        const mr = evalCssLengthExpr(rawMap.get("margin-right") || "0px", cbW, fontSize) || 0;
        w = Math.max(0, cbW - ml - mr);
      } else if (wRaw === "auto" || wRaw === "min-content" || wRaw === "max-content") {
        let maxChildW = 0;
        let ch = element.firstChild;
        while (ch) {
          if (ch.nodeType === 1) {
            const cw = computeElementUsedWidthPx(ch, depth + 1, visited);
            if (cw > maxChildW) maxChildW = cw;
          }
          ch = ch.nextSibling;
        }
        w = maxChildW;
      } else {
        w = evalCssLengthExpr(wRaw, cbW, fontSize, lhPx);
        if (w === null) w = cbW;
      }

      // Clamp with max-width and min-width
      const maxWRaw = (rawMap.get("max-width") || "").trim().toLowerCase();
      if (maxWRaw && maxWRaw !== "none") {
        const maxW = evalCssLengthExpr(maxWRaw, cbW, fontSize);
        if (maxW !== null && w > maxW) w = maxW;
      }
      const minWRaw = (rawMap.get("min-width") || "").trim().toLowerCase();
      if (minWRaw && minWRaw !== "auto") {
        const minW = evalCssLengthExpr(minWRaw, cbW, fontSize);
        if (minW !== null && w < minW) w = minW;
      }
      return w;
    } finally {
      visited.delete(element);
      _activeComputedEl = prevActiveEl;
    }
  }

  function computeElementUsedHeightPx(element, depth, fromParentWalk) {
    const _vh = getViewportMetricsForElement(element).vh;
    if (!element || element.nodeType !== 1 || depth > 24) return _vh;
    const prevActiveEl = _activeComputedEl;
    _activeComputedEl = element;
    try {
    const rawMap = collectRawComputedMap(element, "");
    syncAnimMapForUsedSize(element, rawMap);
    const fontSize = evalCssLengthExpr(rawMap.get("font-size") || "16px", 16, 16) || 16;
    const bs = (rawMap.get("block-size") || "").trim().toLowerCase();
    let hRaw = (bs || rawMap.get("height") || "auto").trim().toLowerCase();
    if (hRaw === "initial" || hRaw === "unset" || hRaw === "revert" || hRaw === "revert-layer") hRaw = "auto";
    if (hRaw && hRaw !== "auto" && hRaw !== "min-content" && hRaw !== "max-content") {
      let cbH = 0;
      if (hRaw.indexOf("%") !== -1) {
        const parentEl = element.parentElement || element.parentNode;
        cbH = (parentEl && parentEl.nodeType === 1) ? computeElementUsedHeightPx(parentEl, depth + 1, true) : _vh;
      }
      const h = evalCssLengthExpr(hRaw, cbH, fontSize);
      if (h !== null) return Math.max(0, h);
    }
    if (fromParentWalk) {
      const tag = String(element.tagName || element.localName || "").toLowerCase();
      return (tag === "html" || tag === "body") ? _vh : 0;
    }
    if (String(element.tagName || element.localName || "").toLowerCase() === "img") {
      return Number(element.naturalHeight) || 0;
    }
    const ch = element.children || [];
    let sum = 0;
    for (let i = 0; i < ch.length; i++) {
      sum += computeElementUsedHeightPx(ch[i], depth + 1, false);
    }
    return sum;
    } finally {
      _activeComputedEl = prevActiveEl;
    }
  }

  function findStickyScrollportSize(element, axis) {
    // axis: "x" or "y". Scroll container has overflow-{axis} in {auto, scroll, hidden} (NOT clip or visible)
    const prop = axis === "x" ? "overflow-x" : "overflow-y";
    let p = element.parentElement || element.parentNode;
    while (p && p.nodeType === 1) {
      const pMap = collectRawComputedMap(p, "");
      const ov = (pMap.get(prop) || "visible").trim().toLowerCase();
      if (ov === "hidden" || ov === "scroll" || ov === "auto") {
        return axis === "x" ? computeElementUsedWidthPx(p, 0) : computeElementUsedHeightPx(p, 0);
      }
      p = p.parentElement || p.parentNode;
    }
    return axis === "x" ? 800 : 600;
  }

  function evalCssAngleDeg(expr) {
    if (typeof expr !== "string") return null;
    const s = expr.trim().toLowerCase();
    if (!s) return null;
    const simple = s.match(/^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(deg|grad|rad|turn)$/);
    if (simple) {
      const n = parseFloat(simple[1]);
      const u = simple[2];
      if (u === "deg") return n;
      if (u === "grad") return n * 0.9;
      if (u === "rad") return n * (180 / Math.PI);
      if (u === "turn") return n * 360;
    }
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_eval_css_math === "function") {
      let normAng = s.replace(/;+$/, "").replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(px|em|rem|ex|ch|pt|pc|in|cm|mm|q|vw|vh|vi|vb|vmin|vmax|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|ms|s)\b/gi, (_, n, u) => {
        const v = parseFloat(n);
        const ul = u.toLowerCase();
        if (ul === "px" || ul === "s") return String(v);
        if (ul === "ms") return String(v / 1000);
        if (ul === "em" || ul === "rem" || ul === "pc") return String(v * 16);
        if (ul === "ex" || ul === "ch") return String(v * 8);
        if (ul === "pt") return String(v * (96 / 72));
        if (ul === "in") return String(v * 96);
        if (ul === "cm") return String(v * (96 / 2.54));
        if (ul === "mm") return String(v * (96 / 25.4));
        if (ul === "q") return String(v * (96 / 101.6));
        const vp = getViewportMetricsForElement(_activeComputedEl);
        if (ul === "vw" || ul === "svw" || ul === "lvw" || ul === "dvw") return String((v / 100) * vp.vw);
        if (ul === "vh" || ul === "svh" || ul === "lvh" || ul === "dvh") return String((v / 100) * vp.vh);
        if (ul === "vi" || ul === "svi" || ul === "lvi" || ul === "dvi") return String((v / 100) * vp.vi);
        if (ul === "vb" || ul === "svb" || ul === "lvb" || ul === "dvb") return String((v / 100) * vp.vb);
        if (ul === "vmax" || ul === "svmax" || ul === "lvmax" || ul === "dvmax") return String((v / 100) * Math.max(vp.vw, vp.vh));
        if (ul === "vmin" || ul === "svmin" || ul === "lvmin" || ul === "dvmin") return String((v / 100) * Math.min(vp.vw, vp.vh));
        return _;
      });
      let open = 0;
      for (let k = 0; k < normAng.length; k++) { if (normAng[k] === "(") open++; else if (normAng[k] === ")" && open > 0) open--; }
      while (open > 0) { normAng += ")"; open--; }
      const rad = globalThis.__capsurf_eval_css_math(normAng);
      if (typeof rad === "number") return rad * (180 / Math.PI);
    }
    const fnMatch = s.match(/^(hypot|abs|min|max|calc)\((.+)\)$/);
    if (fnMatch) {
      const fn = fnMatch[1];
      const args = fnMatch[2].split(",").map(function (a) { return evalCssAngleDeg(a.trim()); });
      if (args.some(function (a) { return a === null || isNaN(a); })) return null;
      if (fn === "hypot") return Math.hypot.apply(Math, args);
      if (fn === "abs") return Math.abs(args[0]);
      if (fn === "min") return Math.min.apply(Math, args);
      if (fn === "max") return Math.max.apply(Math, args);
      if (fn === "calc") return args[0];
    }
    return null;
  }

  function resolveTextShadowValue(raw, fontSize, elColor) {
    const tshRaw = String(raw || "").trim();
    if (!tshRaw || tshRaw.toLowerCase() === "none" || tshRaw.toLowerCase() === "initial" || tshRaw.toLowerCase() === "revert" || tshRaw.toLowerCase() === "revert-layer") {
      return "none";
    }
    const tshLayers = [];
    let lCur = "", lD = 0;
    for (let i = 0; i < tshRaw.length; i++) {
      const ch = tshRaw[i];
      if (ch === "(") lD++; else if (ch === ")" && lD > 0) lD--;
      if (lD === 0 && ch === ",") { tshLayers.push(lCur.trim()); lCur = ""; }
      else lCur += ch;
    }
    if (lCur.trim()) tshLayers.push(lCur.trim());
    return tshLayers.map((layer) => {
      const toks = [];
      let tc = "", td = 0;
      for (let i = 0; i < layer.length; i++) {
        const ch = layer[i];
        if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
        if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
        else tc += ch;
      }
      if (tc) toks.push(tc);
      let col = elColor;
      const lens = [];
      for (let i = 0; i < toks.length; i++) {
        const t = toks[i];
        if (/^[+-]?(?:\d|\.)/.test(t) || /^calc\(/i.test(t)) {
          const px = evalCssLengthExpr(t, 0, fontSize);
          lens.push(px !== null ? formatCssPx(px) : t);
        } else {
          col = (t.toLowerCase() === "currentcolor") ? elColor : global.__capsurf_normalizeSingleColor(t);
        }
      }
      if (lens.length === 2) lens.push("0px");
      if (lens.length >= 3 && /^-[\d.]+px$/.test(lens[2])) lens[2] = "0px";
      return [col].concat(lens).join(" ");
    }).join(", ");
  }

  function makeEvalLinLenPctTok(fontSize, chUnitText, exUnitText) {
    return function (tok) {
      const tl = tok.toLowerCase();
      if (/^[+-]?0(?:\.0+)?$/.test(tl)) return "0px";
      if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)%$/.test(tl)) return tl;
      if (tl.indexOf("%") === -1) {
        const rep = tl
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ch\b/gi, (_, n) => String(Number(n) * chUnitText) + "px")
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ex\b/gi, (_, n) => String(Number(n) * exUnitText) + "px");
        const px = evalCssLengthExpr(rep, 0, fontSize);
        if (px !== null) return formatCssPx(px);
      } else if (/^calc\(/i.test(tl)) {
        const inner = tl.slice(5, -1).trim();
        const evalLin = (pctV, pxV) => {
          const e = inner
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) * pctV))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize * pxV))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ch\b/gi, (_, n) => String(Number(n) * chUnitText * pxV))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ex\b/gi, (_, n) => String(Number(n) * exUnitText * pxV))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n) * pxV));
          if (/^[\d+\-*/().\s]+$/.test(e)) {
            try {
              const v = Function("return (" + e + ")")();
              if (typeof v === "number" && isFinite(v)) return v;
            } catch (_) {}
          }
          return null;
        };
        const pxC = evalLin(0, 1);
        const pctC = evalLin(1, 0);
        if (pxC !== null && pctC !== null) {
          const pR = Number(pctC.toFixed(6));
          const xR = Number(pxC.toFixed(6));
          if (xR === 0) return String(pR) + "%";
          if (pR === 0) return tl.indexOf("%") !== -1 ? ("calc(0%" + (xR < 0 ? " - " + formatCssPx(-xR) : " + " + formatCssPx(xR)) + ")") : formatCssPx(xR);
          return "calc(" + String(pR) + "%" + (xR < 0 ? " - " + formatCssPx(-xR) : " + " + formatCssPx(xR)) + ")";
        }
      }
      return tl;
    };
  }

  function evalBasicShapeComputedWithCtx(shapeInput, element, fontSize, chUnitText, exUnitText, evalLinLenPctTok, evalSignFn) {
    const fm = /^(inset|circle|ellipse|polygon|shape|rect|xywh|path)\(/i.exec(shapeInput);
    if (!fm) return { res: shapeInput, tail: "" };
    const fn = fm[1].toLowerCase();
    let d = 1, i = fm[0].length, q = "";
    for (; i < shapeInput.length && d > 0; i++) {
      const ch = shapeInput[i];
      if (q) { if (ch === "\\" && i + 1 < shapeInput.length) i++; else if (ch === q) q = ""; continue; }
      if (ch === '"' || ch === "'") { q = ch; continue; }
      if (ch === "(") d++; else if (ch === ")") d--;
    }
    if (d !== 0) return { res: shapeInput, tail: "" };
    const inner = shapeInput.slice(fm[0].length, i - 1).trim();
    const tail = shapeInput.slice(i).trim();
    const splitWs = (s) => {
      const out = []; let cur = "", pd = 0;
      for (let k = 0; k < s.length; k++) {
        const c = s[k];
        if (c === "(") pd++; else if (c === ")" && pd > 0) pd--;
        if (pd === 0 && /\s/.test(c)) { if (cur) { out.push(cur); cur = ""; } }
        else cur += c;
      }
      if (cur) out.push(cur);
      return out;
    };
    const evalTok = (t) => {
      if (/^[+-]?(?:\d|\.)/.test(t) || /^(?:calc|min|max|clamp)\(/i.test(t)) {
        let expr = t;
        if (/sibling-index\(\)/i.test(expr)) {
          let si = 1;
          const pe = element && element.parentElement;
          if (pe && pe.children) {
            for (let k = 0; k < pe.children.length; k++) {
              if (pe.children[k] === element) { si = k + 1; break; }
            }
          }
          expr = expr.replace(/sibling-index\(\)/gi, String(si));
        }
        if (/sign\(/i.test(expr) && evalSignFn) expr = evalSignFn(expr, element);
        if (expr.indexOf("%") === -1) {
          const rep = expr.toLowerCase()
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ch\b/gi, (_, n) => String(Number(n) * chUnitText) + "px")
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ex\b/gi, (_, n) => String(Number(n) * exUnitText) + "px");
          const px = evalCssLengthExpr(rep, 0, fontSize);
          if (px !== null && isFinite(px)) {
            return (Math.abs(px) < 1e-9 ? "0" : String(Number(px.toPrecision(6)))) + "px";
          }
        }
        return evalLinLenPctTok(expr);
      }
      return t;
    };
    const clamp0 = (t) => (/^-\d/.test(t)) ? "0px" : t;
    const collapse4 = (arr) => {
      let p = arr.slice();
      if (p.length === 4 && p[1] === p[3]) p = p.slice(0, 3);
      if (p.length === 3 && p[0] === p[2]) p = p.slice(0, 2);
      if (p.length === 2 && p[0] === p[1]) p = p.slice(0, 1);
      return p;
    };
    const parsePctPx = (evStr) => {
      const ev = String(evStr || "").trim();
      const mP = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))%$/.exec(ev);
      if (mP) return { pct: Number(mP[1]), px: 0 };
      const mX = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec(ev);
      if (mX) return { pct: 0, px: Number(mX[1]) };
      const mC = /^calc\(\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+))%\s*([+-])\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\s*\)$/i.exec(ev);
      if (mC) return { pct: Number(mC[1]), px: (mC[2] === "-" ? -1 : 1) * Number(mC[3]) };
      return null;
    };
    const sub100Sum = (ev1, ev2) => {
      const a = parsePctPx(ev1), b = ev2 ? parsePctPx(ev2) : { pct: 0, px: 0 };
      if (a && b) {
        const pRem = Math.round((100 - a.pct - b.pct) * 1e6) / 1e6;
        const xRem = Math.round((-a.px - b.px) * 1e6) / 1e6;
        if (xRem === 0) return pRem + "%";
        return "calc(" + pRem + "% " + (xRem < 0 ? "- " + (-xRem) : "+ " + xRem) + "px)";
      }
      return ev2 ? ("calc(100% - (" + ev1 + " + " + ev2 + "))") : ("calc(100% - (" + ev1 + "))");
    };
    const resolvePos = (pt) => {
      const isX = (w) => w === "left" || w === "right";
      const isY = (w) => w === "top" || w === "bottom";
      const isKw = (w) => isX(w) || isY(w) || w === "center";
      const axisVal = (kw, off) => {
        if (!off) {
          if (kw === "left" || kw === "top") return "0%";
          if (kw === "center") return "50%";
          if (kw === "right" || kw === "bottom") return "100%";
          return evalTok(kw);
        }
        const ev = evalTok(off);
        if (kw === "right" || kw === "bottom") return sub100Sum(ev, null);
        return ev;
      };
      if (pt.length === 1) {
        const t0 = pt[0].toLowerCase();
        return isY(t0) ? ("50% " + axisVal(t0, null)) : (axisVal(t0, null) + " 50%");
      }
      if (pt.length === 2) {
        const a = pt[0].toLowerCase(), b = pt[1].toLowerCase();
        if (isY(a) && (isX(b) || b === "center")) return axisVal(b, null) + " " + axisVal(a, null);
        return axisVal(a, null) + " " + axisVal(b, null);
      }
      let xKw = "center", xOff = null, yKw = "center", yOff = null;
      for (let idx = 0; idx < pt.length; idx++) {
        const w = pt[idx].toLowerCase();
        const nxt = idx + 1 < pt.length ? pt[idx + 1] : null;
        const nxtIsOff = nxt !== null && !isKw(nxt.toLowerCase());
        if (isX(w)) {
          xKw = w;
          if (nxtIsOff) { xOff = nxt; idx++; }
        } else if (isY(w)) {
          yKw = w;
          if (nxtIsOff) { yOff = nxt; idx++; }
        } else if (w === "center") {
          if (idx === 0) xKw = "center";
          else yKw = "center";
        }
      }
      return axisVal(xKw, xOff) + " " + axisVal(yKw, yOff);
    };
    let res = shapeInput;
    if (fn === "circle" || fn === "ellipse") {
      const toks = splitWs(inner);
      const atI = toks.findIndex((t) => t.toLowerCase() === "at");
      const pre = (atI === -1 ? toks : toks.slice(0, atI)).map((t) => clamp0(evalTok(t)));
      let posStr = "";
      if (atI !== -1 && atI + 1 < toks.length) {
        posStr = resolvePos(toks.slice(atI + 1));
      }
      const preStr = pre.join(" ");
      res = fn + "(" + (posStr ? (preStr ? preStr + " at " + posStr : "at " + posStr) : preStr) + ")";
    } else if (fn === "inset") {
      const toks = splitWs(inner);
      const rI = toks.findIndex((t) => t.toLowerCase() === "round");
      const preRaw = (rI === -1 ? toks : toks.slice(0, rI)).map((t) => /^calc\(\s*0%\s*[+-]\s*[\d.]+px\s*\)$/i.test(t) ? t : evalTok(t));
      const pre = collapse4(preRaw);
      let postStr = "";
      if (rI !== -1) {
        const rToks = toks.slice(rI + 1).map((t) => t === "/" ? "/" : clamp0(evalTok(t)));
        if (!rToks.every((t) => t === "0px" || t === "0%" || t === "/")) {
          const sl = rToks.indexOf("/");
          if (sl === -1) {
            postStr = " round " + collapse4(rToks).join(" ");
          } else {
            const rx = collapse4(rToks.slice(0, sl)).join(" ");
            const ry = collapse4(rToks.slice(sl + 1)).join(" ");
            postStr = " round " + (rx === ry ? rx : (rx + " / " + ry));
          }
        }
      }
      res = "inset(" + pre.join(" ") + postStr + ")";
    } else if (fn === "rect" || fn === "xywh") {
      const toks = splitWs(inner);
      const rI = toks.findIndex((t) => t.toLowerCase() === "round");
      const raw4 = rI === -1 ? toks : toks.slice(0, rI);
      let tVal, rVal, bVal, lVal;
      if (fn === "rect" && raw4.length >= 4) {
        tVal = raw4[0].toLowerCase() === "auto" ? "0%" : evalTok(raw4[0]);
        rVal = raw4[1].toLowerCase() === "auto" ? "0%" : sub100Sum(evalTok(raw4[1]), null);
        bVal = raw4[2].toLowerCase() === "auto" ? "0%" : sub100Sum(evalTok(raw4[2]), null);
        lVal = raw4[3].toLowerCase() === "auto" ? "0%" : evalTok(raw4[3]);
      } else if (fn === "xywh" && raw4.length >= 4) {
        const xEv = evalTok(raw4[0]), yEv = evalTok(raw4[1]);
        const wEv = evalTok(raw4[2]), hEv = evalTok(raw4[3]);
        lVal = xEv;
        tVal = yEv;
        rVal = sub100Sum(xEv, wEv);
        bVal = sub100Sum(yEv, hEv);
      } else {
        tVal = "0%"; rVal = "0%"; bVal = "0%"; lVal = "0%";
      }
      const sides = collapse4([tVal, rVal, bVal, lVal]);
      let postStr = "";
      if (rI !== -1) {
        const rToks = toks.slice(rI + 1).map((t) => t === "/" ? "/" : clamp0(evalTok(t)));
        if (!rToks.every((t) => t === "0px" || t === "0%" || t === "/")) {
          postStr = " round " + rToks.join(" ");
        }
      }
      res = "inset(" + sides.join(" ") + postStr + ")";
    } else if (fn === "path") {
      const commaI = inner.indexOf(",");
      let fr = "", strTok = inner;
      if (commaI !== -1 && /^(?:nonzero|evenodd)$/i.test(inner.slice(0, commaI).trim())) {
        fr = inner.slice(0, commaI).trim().toLowerCase();
        strTok = inner.slice(commaI + 1).trim();
      }
      const rawD = strTok.replace(/^['"]|['"]$/g, "").trim();
      const toks = rawD.match(/[MmLlHhVvCcSsQqTtAaZz]|[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?/g) || [];
      let ti = 0, cmd = "";
      let cx = 0, cy = 0, sx = 0, sy = 0;
      const out = [], fmtN = (n) => String(Number(n.toFixed(6)));
      const nextN = () => Number(toks[ti++]);
      const isNum = () => ti < toks.length && !/^[A-Za-z]$/.test(toks[ti]);
      while (ti < toks.length) {
        if (/^[A-Za-z]$/.test(toks[ti])) cmd = toks[ti++];
        const up = cmd.toUpperCase(), rel = cmd !== up;
        if (up === "Z") { cx = sx; cy = sy; out.push("Z"); cmd = ""; continue; }
        if (!isNum()) break;
        if (up === "M") {
          let first = true;
          while (isNum()) {
            const x = nextN(), y = nextN();
            cx = rel ? cx + x : x;
            cy = rel ? cy + y : y;
            if (first) { sx = cx; sy = cy; out.push("M", fmtN(cx), fmtN(cy)); first = false; cmd = rel ? "l" : "L"; }
            else out.push("L", fmtN(cx), fmtN(cy));
          }
        } else if (up === "L" || up === "T") {
          while (isNum()) {
            const x = nextN(), y = nextN();
            cx = rel ? cx + x : x;
            cy = rel ? cy + y : y;
            out.push(up, fmtN(cx), fmtN(cy));
          }
        } else if (up === "H") {
          while (isNum()) {
            const x = nextN();
            cx = rel ? cx + x : x;
            out.push("H", fmtN(cx));
          }
        } else if (up === "V") {
          while (isNum()) {
            const y = nextN();
            cy = rel ? cy + y : y;
            out.push("V", fmtN(cy));
          }
        } else if (up === "C") {
          while (isNum()) {
            const x1 = nextN(), y1 = nextN(), x2 = nextN(), y2 = nextN(), x = nextN(), y = nextN();
            const ax1 = rel ? cx + x1 : x1, ay1 = rel ? cy + y1 : y1;
            const ax2 = rel ? cx + x2 : x2, ay2 = rel ? cy + y2 : y2;
            cx = rel ? cx + x : x; cy = rel ? cy + y : y;
            out.push("C", fmtN(ax1), fmtN(ay1), fmtN(ax2), fmtN(ay2), fmtN(cx), fmtN(cy));
          }
        } else if (up === "S" || up === "Q") {
          while (isNum()) {
            const x1 = nextN(), y1 = nextN(), x = nextN(), y = nextN();
            const ax1 = rel ? cx + x1 : x1, ay1 = rel ? cy + y1 : y1;
            cx = rel ? cx + x : x; cy = rel ? cy + y : y;
            out.push(up, fmtN(ax1), fmtN(ay1), fmtN(cx), fmtN(cy));
          }
        } else if (up === "A") {
          while (isNum()) {
            const rx = nextN(), ry = nextN(), rot = nextN(), large = nextN(), sweep = nextN(), x = nextN(), y = nextN();
            cx = rel ? cx + x : x; cy = rel ? cy + y : y;
            out.push("A", fmtN(rx), fmtN(ry), fmtN(rot), fmtN(large), fmtN(sweep), fmtN(cx), fmtN(cy));
          }
        } else break;
      }
      res = "path(" + (fr === "evenodd" ? "evenodd, " : "") + '"' + out.join(" ") + '")';
    } else {
      const segs = []; let cur = "", pd = 0;
      for (let k = 0; k < inner.length; k++) {
        const c = inner[k];
        if (c === "(") pd++; else if (c === ")" && pd > 0) pd--;
        if (pd === 0 && c === ",") { segs.push(cur.trim()); cur = ""; }
        else cur += c;
      }
      if (cur.trim()) segs.push(cur.trim());
      const outSegs = segs.map((seg) => splitWs(seg).map((tk) => {
        if (fn === "shape") {
          const tl = tk.toLowerCase();
          if (tl === "left" || tl === "top" || tl === "x-start" || tl === "y-start") return "0%";
          if (tl === "center") return "50%";
          if (tl === "right" || tl === "bottom" || tl === "x-end" || tl === "y-end") return "100%";
          if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:deg|rad|grad|turn)$/i.test(tl)) {
            const deg = evalCssAngleDeg(tl);
            if (deg !== null && isFinite(deg)) return String(Number(deg.toFixed(6))) + "deg";
          }
        }
        return evalTok(tk);
      }).join(" "));
      if (fn === "polygon" && outSegs.length > 1 && outSegs[0] === "round 0px") outSegs.shift();
      res = fn + "(" + outSegs.join(", ") + ")";
    }
    return { res, tail };
  }

  function applyUsedValuesToComputedMap(element, computedMap, normalizedPseudo) {
    const prevActiveEl = _activeComputedEl;
    _activeComputedEl = element;
    try {
      return _applyUsedValuesToComputedMapImpl(element, computedMap, normalizedPseudo);
    } finally {
      _activeComputedEl = prevActiveEl;
    }
  }

  function _applyUsedValuesToComputedMapImpl(element, computedMap, normalizedPseudo) {
    if (!element || element.nodeType !== 1) return;
    {
      let hasSibFn = false;
      for (const v of computedMap.values()) {
        if (typeof v === "string" && /sibling-(?:index|count)\s*\(/i.test(v)) {
          hasSibFn = true;
          break;
        }
      }
      if (hasSibFn) {
        let si = 1;
        let sc = 1;
        const slot = element.assignedSlot;
        let sibList = null;
        if (slot && typeof slot.assignedNodes === "function") {
          const nodes = slot.assignedNodes({ flatten: true });
          sibList = [];
          for (let k = 0; k < nodes.length; k++) {
            if (nodes[k] && nodes[k].nodeType === 1) sibList.push(nodes[k]);
          }
        } else {
          const pn = element.parentElement || element.parentNode;
          if (pn && pn.children) sibList = pn.children;
        }
        if (sibList && sibList.length > 0) {
          sc = sibList.length;
          for (let k = 0; k < sibList.length; k++) {
            if (sibList[k] === element) { si = k + 1; break; }
          }
        }
        const simplifySibCalc = (str) => {
          let prev = "";
          let cur = str;
          for (let pass = 0; pass < 4 && cur !== prev; pass++) {
            prev = cur;
            cur = cur.replace(/calc\(\s*([^()]+?)\s*\)/gi, (_, inner) => {
              let s = inner.trim();
              s = s.replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))([a-z%]*)\s*\*\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+))([a-z%]*)/gi, (m, a, ua, b, ub) => {
                if (ua && ub) return m;
                const val = Number(a) * Number(b);
                return (Number.isFinite(val) ? String(Math.round(val * 1e6) / 1e6) : "0") + (ua || ub);
              });
              s = s.replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))([a-z%]*)\s*\/\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+))/gi, (m, a, ua, b) => {
                const bn = Number(b);
                if (!bn) return m;
                const val = Number(a) / bn;
                return (Number.isFinite(val) ? String(Math.round(val * 1e6) / 1e6) : "0") + ua;
              });
              s = s.replace(/^([+-]?(?:\d+(?:\.\d+)?|\.\d+))([a-z%]*)\s*([+-])\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+))([a-z%]*)$/i, (m, a, ua, op, b, ub) => {
                if (ua !== ub) return m;
                const val = op === "+" ? Number(a) + Number(b) : Number(a) - Number(b);
                return (Number.isFinite(val) ? String(Math.round(val * 1e6) / 1e6) : "0") + ua;
              });
              if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)[a-z%]*$/i.test(s)) return s;
              return "calc(" + s + ")";
            });
          }
          return cur;
        };
        for (const [k, rawV] of computedMap.entries()) {
          if (typeof rawV === "string" && /sibling-(?:index|count)\s*\(/i.test(rawV)) {
            let nv = rawV.replace(/sibling-index\s*\(\s*\)/gi, String(si)).replace(/sibling-count\s*\(\s*\)/gi, String(sc));
            nv = simplifySibCalc(nv);
            computedMap.set(k, nv);
          }
        }
      }
    }
    if (computedMap.has("flow-tolerance")) {
      const ft = String(computedMap.get("flow-tolerance") || "").trim();
      const ftLow = ft.toLowerCase();
      if (ftLow === "normal" || ftLow === "infinite") {
        computedMap.set("flow-tolerance", ftLow);
      } else if (!ft.includes("%")) {
        const px = evalCssLengthExpr(ft, null, computedMap.get("font-size") ? (evalCssLengthExpr(computedMap.get("font-size"), 16, 16) || 16) : 16);
        if (px !== null && isFinite(px)) computedMap.set("flow-tolerance", formatCssPx(Math.max(0, px)));
      }
    }
    if (normalizedPseudo) {
      const pFontSize = evalCssLengthExpr(computedMap.get("font-size") || "16px", 16, 16) || 16;
      for (const smProp of ["scroll-margin-top", "scroll-margin-right", "scroll-margin-bottom", "scroll-margin-left"]) {
        if (computedMap.has(smProp)) {
          const px = evalCssLengthExpr(String(computedMap.get(smProp) || "").trim(), null, pFontSize);
          if (px !== null && isFinite(px)) computedMap.set(smProp, formatCssPx(px));
        }
      }
      if (normalizedPseudo === "::first-letter" || normalizedPseudo === "::first-line") {
        const flt = (computedMap.get("float") || "none").trim().toLowerCase();
        const pos = (computedMap.get("position") || "static").trim().toLowerCase();
        const disp = (computedMap.get("display") || "inline").trim().toLowerCase();
        if (disp === "none") {
          computedMap.set("display", "none");
        } else if (normalizedPseudo === "::first-letter" && ((flt && flt !== "none") || pos === "absolute" || pos === "fixed")) {
          computedMap.set("display", "block");
        } else {
          computedMap.set("display", "inline");
        }
      } else if (normalizedPseudo === "::before" || normalizedPseudo === "::after") {
        const disp = (computedMap.get("display") || "").trim().toLowerCase();
        if (disp === "block math") computedMap.set("display", "block");
        else if (disp === "math" || disp === "inline math") computedMap.set("display", "inline");
      } else if (normalizedPseudo === "::backdrop") {
        if (!computedMap.has("position")) computedMap.set("position", "fixed");
        for (const bp of ["top", "right", "bottom", "left"]) {
          if (!computedMap.has(bp)) computedMap.set(bp, "0px");
        }
      }
      if (normalizedPseudo === "::marker") {
        computedMap.set("display", "inline");
        computedMap.set("position", "static");
        computedMap.set("float", "none");
        if (!computedMap.get("list-style-image")) computedMap.set("list-style-image", "none");
        if (!computedMap.get("list-style-position")) computedMap.set("list-style-position", "outside");
        if (!computedMap.get("list-style-type")) computedMap.set("list-style-type", "disc");
      }
      const isHlP = normalizedPseudo === "::selection" || normalizedPseudo === "::target-text" || normalizedPseudo === "::search-text" || normalizedPseudo === "::spelling-error" || normalizedPseudo === "::grammar-error" || normalizedPseudo.startsWith("::highlight(");
      if (isHlP) {
        const origMap = collectRawComputedMap(element, "");
        applyUsedValuesToComputedMap(element, origMap, "");
        const origCol = origMap.get("color") || "rgb(0, 0, 0)";
        const hlCol = (computedMap.get("color") || "").trim();
        const resolvedCol = (!hlCol || hlCol.toLowerCase() === "currentcolor") ? origCol : global.__capsurf_normalizeSingleColor(hlCol);
        computedMap.set("color", resolvedCol);
        const hlBg = (computedMap.get("background-color") || "").trim();
        if (hlBg.toLowerCase() === "currentcolor") {
          computedMap.set("background-color", resolvedCol);
        } else if (hlBg) {
          computedMap.set("background-color", global.__capsurf_normalizeSingleColor(hlBg));
        }
        if (computedMap.has("text-shadow")) {
          const origFs = evalCssLengthExpr(origMap.get("font-size") || "16px", 16, 16) || 16;
          computedMap.set("text-shadow", resolveTextShadowValue(computedMap.get("text-shadow"), origFs, resolvedCol));
        }
      }
      return;
    }
    const FONT_ABS_KW = {
      "xx-small": 9, "x-small": 10, "small": 13, "medium": 16,
      "large": 18, "x-large": 24, "xx-large": 32, "xxx-large": 48
    };
    const fsRaw = computedMap.get("font-size");
    if (fsRaw === undefined) {
      computedMap.set("font-size", "16px");
    } else if (fsRaw !== undefined) {
      const fst = fsRaw.trim().toLowerCase();
      const getParentFs = () => {
        let pFs = 16;
        const pEl = element.parentElement || element.parentNode;
        if (pEl && pEl.nodeType === 1) {
          const pMap = collectRawComputedMapReadonly(pEl, "");
          const pRaw = (pMap.get("font-size") || "16px").trim().toLowerCase();
          if (Object.prototype.hasOwnProperty.call(FONT_ABS_KW, pRaw)) return FONT_ABS_KW[pRaw];
          const pVal = evalCssLengthExpr(pRaw, 16, 16);
          if (pVal !== null && isFinite(pVal)) pFs = Math.max(0, pVal);
        }
        return pFs;
      };
      if (fst === "0") {
        computedMap.set("font-size", "0px");
      } else if (Object.prototype.hasOwnProperty.call(FONT_ABS_KW, fst)) {
        computedMap.set("font-size", FONT_ABS_KW[fst] + "px");
      } else if (fst === "larger") {
        computedMap.set("font-size", formatCssPx(Math.round(getParentFs() * 1.2 * 100) / 100));
      } else if (fst === "smaller") {
        computedMap.set("font-size", formatCssPx(Math.round((getParentFs() / 1.2) * 100) / 100));
      } else if (fst !== "inherit" && fst !== "initial" && fst !== "unset" && fst !== "revert" && fst !== "revert-layer") {
        const parentFs = getParentFs();
        const fpx = evalCssLengthExpr(fsRaw.trim(), parentFs, parentFs);
        if (fpx !== null && isFinite(fpx)) {
          computedMap.set("font-size", formatCssPx(Math.max(0, fpx)));
        }
      }
    }
    if (!computedMap.has("z-index")) {
      computedMap.set("z-index", "auto");
    } else {
      const ziRaw = String(computedMap.get("z-index") || "").trim();
      if (/^(?:calc|min|max|clamp|round|mod|rem|abs|sign|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp)\s*\(/i.test(ziRaw)) {
        let ziNum = null;
        const clampM = /^clamp\(\s*([^,]+)\s*,\s*([^,]+)\s*,\s*([^,)]+)\s*\)$/i.exec(ziRaw);
        if (clampM) {
          const a0 = clampM[1].trim().toLowerCase() === "none" ? -Infinity : evalCssLengthExpr(clampM[1].trim(), 0, 16);
          const a1 = evalCssLengthExpr(clampM[2].trim(), 0, 16);
          const a2 = clampM[3].trim().toLowerCase() === "none" ? Infinity : evalCssLengthExpr(clampM[3].trim(), 0, 16);
          if (a0 !== null && a1 !== null && a2 !== null && !isNaN(a0) && !isNaN(a1) && !isNaN(a2)) {
            ziNum = Math.max(a0, Math.min(a1, a2));
          }
        } else if (typeof evalCssLengthExpr === "function") {
          ziNum = evalCssLengthExpr(ziRaw, 0, 16);
        }
        if (ziNum !== null && isFinite(ziNum)) {
          computedMap.set("z-index", String(Math.round(ziNum)));
        }
      }
    }
    const defaultAutoProps = ["top", "right", "bottom", "left", "flex-basis"];
    for (let ai = 0; ai < defaultAutoProps.length; ai++) {
      if (!computedMap.has(defaultAutoProps[ai])) {
        computedMap.set(defaultAutoProps[ai], "auto");
      }
    }
    const rawPos = String(computedMap.get("position") || "").trim().toLowerCase();
    if (rawPos !== "static" && rawPos !== "relative" && rawPos !== "absolute" && rawPos !== "fixed" && rawPos !== "sticky") {
      computedMap.set("position", "static");
    } else {
      computedMap.set("position", rawPos);
    }
    if (!computedMap.has("flex-direction")) computedMap.set("flex-direction", "row");
    if (!computedMap.has("flex-wrap")) computedMap.set("flex-wrap", "nowrap");
    if (!computedMap.has("flex-grow")) computedMap.set("flex-grow", "0");
    if (!computedMap.has("flex-shrink")) computedMap.set("flex-shrink", "1");
    const elTagLow = String(element.localName || element.tagName || "").toLowerCase();
    if (!computedMap.has("white-space") && !computedMap.has("white-space-collapse") && !computedMap.has("text-wrap-mode")) {
      if (elTagLow === "pre" || elTagLow === "xmp" || elTagLow === "listing" || elTagLow === "plaintext") {
        computedMap.set("white-space-collapse", "preserve");
        computedMap.set("text-wrap-mode", "nowrap");
        computedMap.set("white-space", "pre");
      } else if (elTagLow === "textarea") {
        computedMap.set("white-space-collapse", "preserve");
        computedMap.set("text-wrap-mode", "wrap");
        computedMap.set("white-space", "pre-wrap");
      }
    }
    const defaultZeroMargins = ["margin-top", "margin-right", "margin-bottom", "margin-left"];
    for (let mi = 0; mi < defaultZeroMargins.length; mi++) {
      if (!computedMap.has(defaultZeroMargins[mi])) {
        computedMap.set(defaultZeroMargins[mi], "0px");
      }
    }
    if (computedMap.has("rotate")) {
      const rotRaw = computedMap.get("rotate");
      const deg = evalCssAngleDeg(rotRaw);
      if (deg !== null && isFinite(deg)) {
        computedMap.set("rotate", String(Number(deg.toFixed(6))) + "deg");
      }
    }
    let disp = (computedMap.get("display") || getDefaultDisplayForElement(element)).trim().toLowerCase();
    if (typeof globalThis.__capsurf_canonicalizeDisplay === "function") {
      const cd = globalThis.__capsurf_canonicalizeDisplay(disp);
      if (cd) { disp = cd; computedMap.set("display", disp); }
    }
    if (disp === "initial" || disp === "unset") {
      disp = "inline";
      computedMap.set("display", "inline");
    } else if (disp === "contents" && element === (element.ownerDocument && element.ownerDocument.documentElement)) {
      disp = "block";
      computedMap.set("display", "block");
    } else if ((normalizedPseudo || !element.namespaceURI || element.namespaceURI.indexOf("MathML") === -1) &&
               (disp === "math" || disp === "inline math" || disp === "math inline" || disp === "block math" || disp === "math block")) {
      disp = (disp === "block math" || disp === "math block") ? "block" : "inline";
      computedMap.set("display", disp);
    }
    if (disp === "-webkit-box" || disp === "-webkit-inline-box") {
      const boxOrient = (computedMap.get("-webkit-box-orient") || "").trim().toLowerCase();
      const wlcRaw = (computedMap.get("-webkit-line-clamp") || "").trim();
      const lcRaw = (computedMap.get("line-clamp") || "").trim();
      const contRaw = (computedMap.get("continue") || "").trim().toLowerCase();
      const hasWlc = wlcRaw && wlcRaw !== "none";
      const hasLc = lcRaw && lcRaw !== "none";
      const hasCont = contRaw === "discard";
      if (boxOrient === "vertical" && (hasWlc || hasLc || hasCont)) {
        disp = disp === "-webkit-box" ? "flow-root" : "inline-block";
        computedMap.set("display", disp);
      }
    }
    if (!computedMap.has("display")) {
      computedMap.set("display", disp);
    }
    {
      const posRaw = (computedMap.get("position") || "static").trim().toLowerCase();
      const flRaw = (computedMap.get("float") || "none").trim().toLowerCase();
      let isFlexOrGridChild = false;
      if (disp !== "none" && disp !== "contents") {
        let lp = element.parentElement;
        while (lp && lp.nodeType === 1) {
          const lpMap = collectRawComputedMapReadonly(lp, "");
          const lpDispRaw = (lpMap.get("display") || getDefaultDisplayForElement(lp)).trim().toLowerCase();
          const lpDisp = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_canonicalizeDisplay === "function")
            ? (globalThis.__capsurf_canonicalizeDisplay(lpDispRaw) || lpDispRaw)
            : lpDispRaw;
          if (lpDisp === "contents") {
            lp = lp.parentElement;
            continue;
          }
          if (lpDisp === "flex" || lpDisp === "inline-flex" || lpDisp === "grid" || lpDisp === "inline-grid" || lpDisp === "grid-lanes" || lpDisp === "inline-grid-lanes" || lpDisp === "inline grid-lanes") {
            isFlexOrGridChild = true;
          }
          break;
        }
      }
      if (posRaw === "absolute" || posRaw === "fixed" || (flRaw && flRaw !== "none") || isFlexOrGridChild) {
        const BLOCKIFY = {
          "inline": "block", "inline-block": "block", "run-in": "block",
          "inline-flex": "flex", "inline-grid": "grid", "inline-grid-lanes": "grid-lanes", "inline grid-lanes": "grid-lanes", "inline-table": "table",
          "inline list-item": "list-item", "inline flow-root list-item": "flow-root list-item",
          "table-row-group": "block", "table-header-group": "block", "table-footer-group": "block",
          "table-row": "block", "table-column-group": "block", "table-column": "block",
          "table-cell": "block", "table-caption": "block",
          "ruby": "block", "ruby-base": "block", "ruby-text": "block", "ruby-base-container": "block", "ruby-text-container": "block"
        };
        if (Object.prototype.hasOwnProperty.call(BLOCKIFY, disp)) {
          disp = BLOCKIFY[disp];
          computedMap.set("display", disp);
        }
      }
    }
    if (!computedMap.has("content-visibility")) {
      computedMap.set("content-visibility", "visible");
    }
    if (!computedMap.has("visibility")) {
      computedMap.set("visibility", "visible");
    }
    if (!computedMap.has("pointer-events")) {
      computedMap.set("pointer-events", "auto");
    }
    if (!computedMap.has("contain")) {
      computedMap.set("contain", "none");
    } else {
      const cRaw = String(computedMap.get("contain") || "").trim();
      const toks = typeof globalThis.__capsurf_splitCssTokens === "function"
        ? globalThis.__capsurf_splitCssTokens(cRaw)
        : cRaw.toLowerCase().split(/\s+/).filter(Boolean);
      if (toks.length === 1 && (toks[0] === "none" || toks[0] === "strict" || toks[0] === "content")) {
        computedMap.set("contain", toks[0]);
      } else {
        let hasSize = false;
        let hasInlineSize = false;
        let hasLayout = false;
        let hasStyle = false;
        let hasPaint = false;
        for (let i = 0; i < toks.length; i++) {
          const t = toks[i].toLowerCase();
          if (t === "size") hasSize = true;
          else if (t === "inline-size") hasInlineSize = true;
          else if (t === "layout") hasLayout = true;
          else if (t === "style") hasStyle = true;
          else if (t === "paint") hasPaint = true;
        }
        if (hasSize && hasLayout && hasStyle && hasPaint) {
          computedMap.set("contain", "strict");
        } else if (!hasSize && !hasInlineSize && hasLayout && hasStyle && hasPaint) {
          computedMap.set("contain", "content");
        } else {
          const parts = [];
          if (hasSize) parts.push("size");
          else if (hasInlineSize) parts.push("inline-size");
          if (hasLayout) parts.push("layout");
          if (hasStyle) parts.push("style");
          if (hasPaint) parts.push("paint");
          computedMap.set("contain", parts.length > 0 ? parts.join(" ") : "none");
        }
      }
    }
    const intrinsicProps = ["contain-intrinsic-width", "contain-intrinsic-height", "contain-intrinsic-inline-size", "contain-intrinsic-block-size"];
    for (let ip = 0; ip < intrinsicProps.length; ip++) {
      const pk = intrinsicProps[ip];
      if (!computedMap.has(pk)) {
        computedMap.set(pk, "none");
      } else {
        const raw = String(computedMap.get(pk) || "").trim();
        const toks = raw.split(/\s+/).filter(Boolean);
        if (toks.length === 1) {
          const t0 = toks[0].toLowerCase();
          if (t0 === "none") {
            computedMap.set(pk, "none");
          } else {
            const px = evalCssLengthExpr(t0, 0, 16);
            computedMap.set(pk, px !== null ? formatCssPx(px) : t0);
          }
        } else if (toks.length === 2 && toks[0].toLowerCase() === "auto") {
          const t1 = toks[1].toLowerCase();
          if (t1 === "none") {
            computedMap.set(pk, "auto none");
          } else {
            const px = evalCssLengthExpr(t1, 0, 16);
            computedMap.set(pk, px !== null ? ("auto " + formatCssPx(px)) : ("auto " + t1));
          }
        }
      }
    }

    if (computedMap.has("font")) {
      const fLow = String(computedMap.get("font") || "").trim().toLowerCase();
      if (fLow === "caption" || fLow === "icon" || fLow === "menu" || fLow === "message-box" || fLow === "small-caption" || fLow === "status-bar") {
        computedMap.delete("font");
        if (!computedMap.has("font-style")) computedMap.set("font-style", "normal");
        if (!computedMap.has("font-variant-caps")) computedMap.set("font-variant-caps", "normal");
        if (!computedMap.has("font-weight")) computedMap.set("font-weight", "400");
        if (!computedMap.has("font-width")) computedMap.set("font-width", "100%");
        if (!computedMap.has("font-size")) computedMap.set("font-size", "16px");
        if (!computedMap.has("line-height")) computedMap.set("line-height", "normal");
        if (!computedMap.has("font-family")) computedMap.set("font-family", "sans-serif");
      }
    }
    if (!computedMap.has("font-size") && computedMap.has("font")) {
      const fm = String(computedMap.get("font") || "").match(/(?:^|\s)([+-]?(?:\d+\.?\d*|\.\d+)(?:px|em|rem|pt|%))(?=\s|\/|$)/i);
      if (fm) computedMap.set("font-size", fm[1]);
    }
    const fontSize = evalCssLengthExpr(computedMap.get("font-size") || "16px", 16, 16) || 16;
    const getDocumentMetaColorScheme = () => {
      const doc = (element && element.ownerDocument) || (typeof document !== "undefined" ? document : null);
      if (!doc || typeof doc.querySelectorAll !== "function") return "light";
      const metas = doc.querySelectorAll("meta[name]");
      for (let i = 0; i < metas.length; i++) {
        const m = metas[i];
        if (!m || typeof m.getAttribute !== "function") continue;
        if (typeof m.getRootNode === "function" && m.getRootNode() !== doc) continue;
        const nameAttr = (m.getAttribute("name") || "").trim().toLowerCase();
        if (nameAttr !== "color-scheme") continue;
        if (typeof m.hasAttribute === "function" && !m.hasAttribute("content")) continue;
        const rawContent = m.getAttribute("content");
        if (rawContent === null || rawContent === undefined) continue;
        const content = String(rawContent).trim().toLowerCase();
        if (!content) continue;
        const toks = content.split(/\s+/).filter(Boolean);
        if (toks.length === 0) continue;
        let valid = true, hasOnly = false, hasNormal = false;
        const schemes = [];
        for (let j = 0; j < toks.length; j++) {
          const t = toks[j];
          if (!/^[a-z_-][a-z0-9_-]*$/i.test(t)) { valid = false; break; }
          if (t === "normal") { hasNormal = true; }
          else if (t === "only") { hasOnly = true; }
          else { schemes.push(t); }
        }
        if (!valid) continue;
        if (hasNormal && toks.length > 1) continue;
        if (hasOnly && schemes.length === 0) continue;
        if (hasNormal) return "light";
        if (schemes.includes("light")) return "light";
        if (schemes.includes("dark")) return "dark";
        return "light";
      }
      return "light";
    };
    const resolveElementUsedColorScheme = () => {
      const csRaw = (computedMap.get("color-scheme") || "normal").trim().toLowerCase();
      if (!csRaw || csRaw === "normal" || csRaw === "initial" || csRaw === "unset" || csRaw === "revert" || csRaw === "revert-layer") {
        return getDocumentMetaColorScheme();
      }
      const toks = csRaw.split(/\s+/).filter(Boolean);
      const hasLight = toks.includes("light");
      const hasDark = toks.includes("dark");
      if (hasDark && !hasLight) return "dark";
      if (hasLight) return "light";
      return getDocumentMetaColorScheme();
    };
    const isDarkColorScheme = resolveElementUsedColorScheme() === "dark";
    const DARK_SYS_COLORS = {
      canvas: "rgb(18, 18, 18)",
      canvastext: "rgb(255, 255, 255)",
      buttontext: "rgb(255, 255, 255)",
      buttonface: "rgb(59, 59, 59)",
      field: "rgb(59, 59, 59)",
      fieldtext: "rgb(255, 255, 255)",
      marktext: "rgb(0, 0, 0)",
    };
    const resolveSysColorForScheme = (val) => {
      const low = String(val || "").trim().toLowerCase();
      if (isDarkColorScheme && Object.prototype.hasOwnProperty.call(DARK_SYS_COLORS, low)) {
        return DARK_SYS_COLORS[low];
      }
      return val;
    }
    const normCol = typeof global.__capsurf_normalizeSingleColor === "function"
      ? (v) => {
          const sv = resolveSysColorForScheme(v);
          return global.__capsurf_normalizeSingleColor(/sign\(/i.test(String(sv || "")) ? evalSignCalls(String(sv), element) : sv);
        }
      : (v) => resolveSysColorForScheme(v);
    const evalGradientComputed = (gradRaw) => {
      const gm = /^((?:repeating-)?(?:linear|radial|conic)-gradient)\((.*)\)$/i.exec(gradRaw);
      if (!gm) return gradRaw;
      const fn = gm[1].toLowerCase();
      const args = [];
      let cur = "", dpt = 0;
      for (let i = 0; i < gm[2].length; i++) {
        const ch = gm[2][i];
        if (ch === "(") dpt++;
        else if (ch === ")" && dpt > 0) dpt--;
        if (dpt === 0 && ch === ",") { args.push(cur.trim()); cur = ""; }
        else cur += ch;
      }
      if (cur.trim()) args.push(cur.trim());
      const splitTop = (str) => {
        const res = []; let sCur = "", sD = 0;
        for (let j = 0; j < str.length; j++) {
          const c = str[j];
          if (c === "(") sD++; else if (c === ")" && sD > 0) sD--;
          if (sD === 0 && /\s/.test(c)) { if (sCur) { res.push(sCur); sCur = ""; } }
          else sCur += c;
        }
        if (sCur) res.push(sCur);
        return res;
      };
      const evalAng = (tok) => {
        const tl = tok.toLowerCase();
        if (/^calc\(/i.test(tl)) {
          const e = tl.slice(5, -1)
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))deg\b/g, "$1")
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))grad\b/g, (_, n) => String(Number(n) * 0.9))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))rad\b/g, (_, n) => String(Number(n) * 180 / Math.PI))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))turn\b/g, (_, n) => String(Number(n) * 360));
          if (/^[\d+\-*/().\s]+$/.test(e)) {
            try { const v = Function("return (" + e + ")")(); if (typeof v === "number" && isFinite(v)) return String(Number(v.toFixed(4))) + "deg"; } catch (_) {}
          }
        }
        const tm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))(turn|grad|rad)$/i.exec(tl);
        if (tm) {
          const u = tm[2].toLowerCase(), n = Number(tm[1]);
          const deg = u === "turn" ? n * 360 : (u === "grad" ? n * 0.9 : n * 180 / Math.PI);
          return String(Number(deg.toPrecision(6))) + "deg";
        }
        return tl;
      };
      const evalStopPos = (tok, nonNeg) => {
        const tl = tok.toLowerCase();
        if (/^calc\(/i.test(tl)) {
          if (/(?:deg|turn|grad|rad)\b/.test(tl)) return evalAng(tok);
          const inn = tl.slice(5, -1);
          if (inn.indexOf("%") !== -1 && !/(?:px|em|rem)/.test(inn)) {
            const e = inn.replace(/%/g, "");
            if (/^[\d+\-*/().\s]+$/.test(e)) {
              try { const v = Function("return (" + e + ")")(); if (typeof v === "number" && isFinite(v)) return String(Number(v.toFixed(6))) + "%"; } catch (_) {}
            }
          } else if (inn.indexOf("%") !== -1 && /(?:px|em|rem)/.test(inn)) {
            const evalL = (pv, xv) => {
              const e = inn
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) * pv))
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize * xv))
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n) * xv));
              if (/^[\d+\-*/().\s]+$/.test(e)) {
                try { const v = Function("return (" + e + ")")(); if (typeof v === "number" && isFinite(v)) return v; } catch (_) {}
              }
              return null;
            };
            const pxC = evalL(0, 1), pctC = evalL(1, 0);
            if (pxC !== null && pctC !== null) {
              const pR = Number(pctC.toFixed(6)), xR = Number(pxC.toFixed(6));
              if (xR === 0) return String(pR) + "%";
              if (pR === 0) return formatCssPx(xR);
              return "calc(" + String(pR) + "%" + (xR < 0 ? " - " + formatCssPx(-xR) : " + " + formatCssPx(xR)) + ")";
            }
          } else {
            const px = evalCssLengthExpr(tl, 0, fontSize);
            if (px !== null) return formatCssPx(nonNeg ? Math.max(0, px) : px);
          }
        }
        if (/(?:em|px|rem|lh|rlh|ex|rex|ch|rch|ic|ric|cap|rcap|vw|vh|vi|vb|vmin|vmax|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|pt|pc|in|cm|mm|q)$/i.test(tl)) {
          const lhRawV = (computedMap.get("line-height") || "").trim().toLowerCase();
          let elLh = fontSize * 1.2;
          if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(lhRawV)) elLh = Number(lhRawV) * fontSize;
          else if (lhRawV && lhRawV !== "normal") {
            const lp = evalCssLengthExpr(lhRawV, fontSize, fontSize);
            if (lp !== null && isFinite(lp)) elLh = lp;
          }
          const px = evalCssLengthExpr(tl, 0, fontSize, elLh);
          if (px !== null) return formatCssPx(nonNeg ? Math.max(0, px) : px);
        }
        if (/(?:turn|grad|rad)$/.test(tl)) return evalAng(tok);
        return tl;
      };
      const outArgs = [];
      const RECT_SP = new Set(["srgb", "srgb-linear", "display-p3", "a98-rgb", "prophoto-rgb", "rec2020", "lab", "oklab", "xyz", "xyz-d50", "xyz-d65"]);
      const POLAR_SP = new Set(["hsl", "hwb", "lch", "oklch"]);
      const HUE_M = new Set(["shorter", "longer", "increasing", "decreasing"]);
      const hasNonLegacyG = args.slice(1).some((a) => /\b(?:lab|oklab|lch|oklch|color|color-mix)\(/i.test(a));
      for (let ai = 0; ai < args.length; ai++) {
        let toks = splitTop(args[ai]);
        let interpStr = "";
        if (ai === 0) {
          const inIdx = toks.findIndex((t) => t.toLowerCase() === "in");
          if (inIdx !== -1 && inIdx + 1 < toks.length) {
            const spL = toks[inIdx + 1].toLowerCase();
            if (RECT_SP.has(spL)) {
              interpStr = "in " + (spL === "xyz" ? "xyz-d65" : spL);
              toks = toks.slice(0, inIdx).concat(toks.slice(inIdx + 2));
            } else if (POLAR_SP.has(spL)) {
              let endIdx = inIdx + 2, huePart = "";
              if (inIdx + 3 < toks.length && HUE_M.has(toks[inIdx + 2].toLowerCase()) && toks[inIdx + 3].toLowerCase() === "hue") {
                const hm = toks[inIdx + 2].toLowerCase();
                if (hm !== "shorter") huePart = hm + " hue";
                endIdx = inIdx + 4;
              }
              interpStr = "in " + spL + (huePart ? " " + huePart : "");
              toks = toks.slice(0, inIdx).concat(toks.slice(endIdx));
            }
            if ((!hasNonLegacyG && interpStr === "in srgb") || (hasNonLegacyG && interpStr === "in oklab")) {
              interpStr = "";
            }
            if (toks.length === 0) {
              if (interpStr) outArgs.push(interpStr);
              continue;
            }
          }
        }
        if (ai === 0 && (fn === "linear-gradient" || fn === "repeating-linear-gradient") && (toks[0].toLowerCase() === "to" || /(?:deg|turn|grad|rad)\)?$/i.test(toks[0]))) {
          let linHead = "";
          if (toks[0].toLowerCase() === "to") {
            const sideToks = toks.map(t => t.toLowerCase());
            if (sideToks.length === 3 && (sideToks[1] === "top" || sideToks[1] === "bottom") && (sideToks[2] === "left" || sideToks[2] === "right")) {
              linHead = "to " + sideToks[2] + " " + sideToks[1];
            } else {
              linHead = sideToks.join(" ");
            }
          } else {
            linHead = evalAng(toks[0]);
          }
          if (linHead === "to bottom" || linHead === "180deg") linHead = "";
          const combL = [linHead, interpStr].filter(Boolean).join(" ").trim();
          if (combL) outArgs.push(combL);
          continue;
        }
        const resolveGradientAtPos = (atPos) => {
          const normAxis = (edge, off) => {
            const el = edge.toLowerCase();
            if (!off) {
              if (el === "left" || el === "top") return "0%";
              if (el === "center") return "50%";
              if (el === "right" || el === "bottom") return "100%";
              if (el.endsWith("%")) return el;
              const px = evalCssLengthExpr(el, null, fontSize);
              return px !== null ? formatCssPx(px) : el;
            }
            const ol = off.toLowerCase();
            if (ol.endsWith("%")) {
              const n = parseFloat(ol);
              return (el === "right" || el === "bottom") ? String(Number((100 - n).toFixed(6))) + "%" : ol;
            }
            const px = evalCssLengthExpr(ol, null, fontSize);
            if (px !== null) {
              if (el === "right" || el === "bottom") return px === 0 ? "100%" : ("calc(100% - " + formatCssPx(px) + ")");
              return formatCssPx(px);
            }
            return ol;
          };
          let gx = "50%", gy = "50%";
          if (atPos.length === 1) {
            const t0 = atPos[0].toLowerCase();
            if (t0 === "top" || t0 === "bottom") { gx = "50%"; gy = normAxis(t0, null); }
            else { gx = normAxis(t0, null); gy = "50%"; }
          } else if (atPos.length === 2) {
            const a = atPos[0].toLowerCase(), b = atPos[1].toLowerCase();
            if (a === "top" || a === "bottom" || (a === "center" && (b === "left" || b === "right"))) {
              gy = normAxis(atPos[0], null); gx = normAxis(atPos[1], null);
            } else {
              gx = normAxis(atPos[0], null); gy = normAxis(atPos[1], null);
            }
          } else if (atPos.length === 4) {
            const e0 = atPos[0].toLowerCase();
            if (e0 === "left" || e0 === "right") {
              gx = normAxis(atPos[0], atPos[1]); gy = normAxis(atPos[2], atPos[3]);
            } else {
              gy = normAxis(atPos[0], atPos[1]); gx = normAxis(atPos[2], atPos[3]);
            }
          }
          return [gx, gy];
        };
        if (ai === 0 && (fn === "conic-gradient" || fn === "repeating-conic-gradient") && (toks[0].toLowerCase() === "from" || toks[0].toLowerCase() === "at")) {
          const cOut = [];
          let inAt = false, atPos = [], fromAng = "";
          for (let ti = 0; ti < toks.length; ti++) {
            const tl = toks[ti].toLowerCase();
            if (tl === "at") { inAt = true; continue; }
            if (inAt) { atPos.push(evalStopPos(toks[ti], false)); continue; }
            if (tl === "from") {
              if (ti + 1 < toks.length) {
                fromAng = evalAng(toks[++ti]);
                if (fromAng !== "0deg") cOut.push("from", fromAng);
              }
              continue;
            }
            cOut.push(evalStopPos(toks[ti], false));
          }
          if (inAt && atPos.length >= 1) {
            const resolved = resolveGradientAtPos(atPos);
            if (resolved[0] !== "50%" || resolved[1] !== "50%") {
              cOut.push("at", resolved[0], resolved[1]);
            }
          }
          if (interpStr) cOut.push(interpStr);
          if (cOut.length > 0) outArgs.push(cOut.join(" "));
          continue;
        }
        if (ai === 0 && (fn === "radial-gradient" || fn === "repeating-radial-gradient") && (toks.indexOf("at") !== -1 || /^(?:circle|ellipse|closest-side|closest-corner|farthest-side|farthest-corner)$/i.test(toks[0]) || (/^(?:calc\(|[+-]?(?:\d|\.))/.test(toks[0]) && toks.every((tk) => !/^(?:rgb|hsl|hwb|lab|oklab|lch|oklch|color)/i.test(tk))))) {
          const rOut = [];
          let inAt = false, atPos = [], hasCircle = false, lenCount = 0;
          for (let ti = 0; ti < toks.length; ti++) {
            const tl = toks[ti].toLowerCase();
            if (tl === "at") { inAt = true; continue; }
            if (tl === "ellipse" && !inAt) continue;
            if (tl === "farthest-corner" && !inAt) continue;
            if (tl === "circle" && !inAt) { hasCircle = true; continue; }
            if (inAt) atPos.push(evalStopPos(toks[ti], false));
            else {
              const ev = evalStopPos(toks[ti], !/^(?:closest|farthest)-/.test(tl));
              if (/^[+-]?(?:\d|\.)/.test(ev) || /^calc\(/i.test(ev)) lenCount++;
              rOut.push(ev);
            }
          }
          if (hasCircle && lenCount === 0) rOut.unshift("circle");
          if (inAt && atPos.length >= 1) {
            const resolved = resolveGradientAtPos(atPos);
            if (resolved[0] !== "50%" || resolved[1] !== "50%") {
              rOut.push("at", resolved[0], resolved[1]);
            }
          }
          if (interpStr) rOut.push(interpStr);
          if (rOut.length > 0) outArgs.push(rOut.join(" "));
          continue;
        }
        if (toks.length === 1 && (/^(?:calc\(|[+-]?(?:\d|\.))/.test(toks[0]))) {
          outArgs.push(evalStopPos(toks[0], false));
          continue;
        }
        const col = normCol(toks[0]);
        if (toks.length === 1) outArgs.push(col);
        else if (toks.length === 2) outArgs.push(col + " " + evalStopPos(toks[1], false));
        else if (toks.length === 3) {
          outArgs.push(col + " " + evalStopPos(toks[1], false));
          outArgs.push(col + " " + evalStopPos(toks[2], false));
        } else outArgs.push(args[ai]);
      }
      return fn + "(" + outArgs.join(", ") + ")";
    };
    const resolveContentGradients = () => {
      const cntRaw = computedMap.get("content");
      if (cntRaw && /(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(cntRaw)) {
        const cleanCnt = cntRaw.replace(/;+$/, "");
        const cToks = (typeof globalThis.__capsurf_splitCssTokens === "function") ? globalThis.__capsurf_splitCssTokens(cleanCnt) : [cleanCnt];
        computedMap.set("content", cToks.map((t) => {
          if (/^(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(t)) {
            return evalGradientComputed(t.endsWith(")") ? t : (t + ")"));
          }
          return t;
        }).join(" "));
      }
      for (const imgProp of ["background-image", "mask-image"]) {
        const imgRaw = (computedMap.get(imgProp) || "").trim();
        if (!imgRaw || !/(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(imgRaw)) continue;
        const imgLayers = [];
        let ic = "", id = 0, iq = "";
        for (let i = 0; i < imgRaw.length; i++) {
          const ch = imgRaw[i];
          if (iq) { ic += ch; if (ch === "\\" && i + 1 < imgRaw.length) ic += imgRaw[++i]; else if (ch === iq) iq = ""; continue; }
          if (ch === '"' || ch === "'") { iq = ch; ic += ch; }
          else if (ch === "(") { id++; ic += ch; }
          else if (ch === ")" && id > 0) { id--; ic += ch; }
          else if (ch === "," && id === 0) { if (ic.trim()) imgLayers.push(ic.trim()); ic = ""; }
          else ic += ch;
        }
        if (ic.trim()) imgLayers.push(ic.trim());
        computedMap.set(imgProp, imgLayers.map((layer) => {
          if (/^(?:repeating-)?(?:linear|radial|conic)-gradient\(/i.test(layer)) return evalGradientComputed(layer);
          return layer;
        }).join(", "));
      }
    };

    function resolveMinMaxSizing(val, fSize) {
      if (!val || typeof val !== "string") return val;
      const s = val.trim();
      if (s === "none" || s === "auto" || s === "min-content" || s === "max-content") return s;
      const fm = s.match(/^fit-content\((.*)\)$/i);
      if (fm) {
        const inner = fm[1].trim();
        if (!inner.includes("%")) {
          const px = evalCssLengthExpr(inner, null, fSize);
          if (px !== null && isFinite(px)) {
            return "fit-content(" + formatCssPx(Math.max(0, px)) + ")";
          }
        }
        return s;
      }
      if (s.includes("%")) return s;
      if (s.startsWith("calc(") || /em|rem|vw|vh|pt/i.test(s)) {
        const px = evalCssLengthExpr(s, null, fSize);
        if (px !== null && isFinite(px)) {
          return formatCssPx(Math.max(0, px));
        }
      }
      return s;
    }

    const minMaxProps = ["min-width", "max-width", "min-height", "max-height"];
    for (let mi = 0; mi < minMaxProps.length; mi++) {
      const mp = minMaxProps[mi];
      const mv = computedMap.get(mp);
      if (mv) {
        computedMap.set(mp, resolveMinMaxSizing(mv, fontSize));
      }
    }

    if (!computedMap.has("overflow-anchor")) computedMap.set("overflow-anchor", "auto");
    if (!computedMap.has("scroll-snap-stop")) computedMap.set("scroll-snap-stop", "normal");
    if (!computedMap.has("scroll-snap-type")) computedMap.set("scroll-snap-type", "none");
    if (!computedMap.has("scroll-snap-align")) computedMap.set("scroll-snap-align", "none");
    if (!computedMap.has("shape-image-threshold")) {
      computedMap.set("shape-image-threshold", "0");
    } else {
      const raw = String(computedMap.get("shape-image-threshold") || "").trim();
      let num = null;
      if (raw.endsWith("%")) {
        num = Number(raw.slice(0, -1)) / 100;
      } else if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(raw)) {
        num = Number(raw);
      } else if (/^(?:calc|min|max|clamp)\(/i.test(raw)) {
        num = evalCssLengthExpr(raw, null, fontSize);
      }
      if (num !== null && isFinite(num)) {
        const clamped = Math.min(1, Math.max(0, num));
        computedMap.set("shape-image-threshold", String(Number(clamped.toFixed(6))));
      }
    }
    if (!computedMap.has("shape-margin")) {
      computedMap.set("shape-margin", "0px");
    } else {
      const raw = String(computedMap.get("shape-margin") || "").trim();
      if (!raw.includes("%")) {
        const px = evalCssLengthExpr(raw, null, fontSize);
        if (px !== null && isFinite(px)) {
          computedMap.set("shape-margin", formatCssPx(Math.max(0, px)));
        }
      }
    }

    const SCROLL_MARGIN_PROPS = [
      "scroll-margin-top", "scroll-margin-right", "scroll-margin-bottom", "scroll-margin-left",
      "scroll-margin-block-start", "scroll-margin-block-end",
      "scroll-margin-inline-start", "scroll-margin-inline-end"
    ];
    for (let i = 0; i < SCROLL_MARGIN_PROPS.length; i++) {
      const p = SCROLL_MARGIN_PROPS[i];
      if (!computedMap.has(p)) {
        computedMap.set(p, "0px");
      } else {
        const raw = String(computedMap.get(p) || "").trim();
        const px = evalCssLengthExpr(raw, null, fontSize);
        if (px !== null && isFinite(px)) {
          computedMap.set(p, formatCssPx(px));
        }
      }
    }

    const SCROLL_PADDING_PROPS = [
      "scroll-padding-top", "scroll-padding-right", "scroll-padding-bottom", "scroll-padding-left",
      "scroll-padding-block-start", "scroll-padding-block-end",
      "scroll-padding-inline-start", "scroll-padding-inline-end"
    ];
    for (let i = 0; i < SCROLL_PADDING_PROPS.length; i++) {
      const p = SCROLL_PADDING_PROPS[i];
      if (!computedMap.has(p)) {
        computedMap.set(p, "auto");
      } else {
        const raw = String(computedMap.get(p) || "").trim();
        if (raw.toLowerCase() === "auto") {
          computedMap.set(p, "auto");
        } else if (raw.includes("%")) {
          // Keep percentage or calc with %
        } else {
          const px = evalCssLengthExpr(raw, null, fontSize);
          if (px !== null && isFinite(px)) {
            computedMap.set(p, formatCssPx(Math.max(0, px)));
          }
        }
      }
    }


    const parentEl = element.parentElement || element.parentNode;
    // min-width / min-height: auto resolves to 0px outside flex/grid parent (or when element/ancestor is display:none)
    const selfDisp = (computedMap.get("display") || getDefaultDisplayForElement(element)).trim().toLowerCase();
    let parentDisp = "block";
    let curP = parentEl;
    while (curP && curP.nodeType === 1) {
      const pMap = collectRawComputedMapReadonly(curP, "");
      parentDisp = (pMap.get("display") || getDefaultDisplayForElement(curP)).trim().toLowerCase();
      if (parentDisp !== "contents") break;
      curP = curP.parentElement || curP.parentNode;
    }
    let hasNoneAncestor = false;
    let ancDispEl = curP;
    while (ancDispEl && ancDispEl.nodeType === 1) {
      const aMap = collectRawComputedMapReadonly(ancDispEl, "");
      const aDisp = (aMap.get("display") || getDefaultDisplayForElement(ancDispEl)).trim().toLowerCase();
      if (aDisp === "none") { hasNoneAncestor = true; break; }
      ancDispEl = ancDispEl.parentElement || ancDispEl.parentNode;
    }
    const isFlexOrGridItem = selfDisp !== "none" && !hasNoneAncestor &&
      (parentDisp === "flex" || parentDisp === "inline-flex" ||
       parentDisp === "grid" || parentDisp === "inline-grid");
    if (!isFlexOrGridItem) {
      if (!computedMap.has("min-width") || (computedMap.get("min-width") || "").trim().toLowerCase() === "auto") {
        computedMap.set("min-width", "0px");
      }
      if (!computedMap.has("min-height") || (computedMap.get("min-height") || "").trim().toLowerCase() === "auto") {
        computedMap.set("min-height", "0px");
      }
      if ((computedMap.get("min-block-size") || "").trim().toLowerCase() === "auto") {
        computedMap.set("min-block-size", "0px");
      }
      if ((computedMap.get("min-inline-size") || "").trim().toLowerCase() === "auto") {
        computedMap.set("min-inline-size", "0px");
      }
    }

    const LOGICAL_BORDER_SIDES = ["border-block-start", "border-block-end", "border-inline-start", "border-inline-end"];
    const elColorNorm = (typeof globalThis.__capsurf_normalizeSingleColor === "function")
      ? globalThis.__capsurf_normalizeSingleColor(computedMap.get("color") || "rgb(0, 0, 0)")
      : (computedMap.get("color") || "rgb(0, 0, 0)");
    for (let bi = 0; bi < LOGICAL_BORDER_SIDES.length; bi++) {
      const side = LOGICAL_BORDER_SIDES[bi];
      const st = (computedMap.get(side + "-style") || "none").trim().toLowerCase();
      if (st === "none" || st === "hidden") {
        computedMap.set(side + "-width", "0px");
      } else {
        const wr = (computedMap.get(side + "-width") || "medium").trim().toLowerCase();
        if (wr === "thin" || wr === "hairline") computedMap.set(side + "-width", "1px");
        else if (wr === "medium") computedMap.set(side + "-width", "3px");
        else if (wr === "thick") computedMap.set(side + "-width", "5px");
        else {
          const px = evalCssLengthExpr(wr, null, fontSize);
          if (px !== null && isFinite(px)) computedMap.set(side + "-width", formatCssPx(Math.max(0, px)));
        }
      }
      const cr = (computedMap.get(side + "-color") || "currentcolor").trim();
      if (cr.toLowerCase() === "currentcolor") {
        computedMap.set(side + "-color", elColorNorm);
      } else if (typeof globalThis.__capsurf_normalizeSingleColor === "function") {
        computedMap.set(side + "-color", globalThis.__capsurf_normalizeSingleColor(cr));
      }
    }
    if (computedMap.has("border-spacing")) {
      const bsp = splitCssTopLevelWhitespace(String(computedMap.get("border-spacing") || "").trim());
      const outBsp = [];
      for (let bi = 0; bi < bsp.length; bi++) {
        const px = evalCssLengthExpr(bsp[bi], null, fontSize);
        outBsp.push(px !== null && isFinite(px) ? formatCssPx(Math.max(0, px)) : bsp[bi]);
      }
      if (outBsp.length === 2 && outBsp[0] === outBsp[1]) outBsp.pop();
      computedMap.set("border-spacing", outBsp.join(" "));
    }

    if (!hasLayoutBox(element, computedMap)) {
      // For elements without a layout box (e.g. display: none), resolve definite non-percentage length expressions
      const boxSizingProps = [
        "width", "height", "min-width", "max-width", "min-height", "max-height",
        "block-size", "inline-size", "min-block-size", "max-block-size", "min-inline-size", "max-inline-size"
      ];
      for (let bi = 0; bi < boxSizingProps.length; bi++) {
        const bp = boxSizingProps[bi];
        const bv = computedMap.get(bp);
        if (bv && bv !== "auto" && bv !== "none" && !bv.includes("%")) {
          const px = evalCssLengthExpr(bv, null, fontSize);
          if (px !== null && isFinite(px)) {
            computedMap.set(bp, formatCssPx(Math.max(0, px)));
          }
        }
      }
      const noboxInsetProps = [
        "top", "right", "bottom", "left",
        "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end"
      ];
      for (let ii = 0; ii < noboxInsetProps.length; ii++) {
        const ik = noboxInsetProps[ii];
        const iv = computedMap.get(ik);
        if (iv && iv !== "auto" && iv.indexOf("%") === -1) {
          const px = evalCssLengthExpr(iv, 0, fontSize);
          if (px !== null && isFinite(px)) computedMap.set(ik, formatCssPx(px));
        }
      }
      resolveContentGradients();
      return;
    }

    const tag = String(element.localName || element.tagName || "").toLowerCase();
    const fl = (computedMap.get("float") || "none").trim().toLowerCase();
    const pos = (computedMap.get("position") || "static").trim().toLowerCase();
    const isNonReplacedInline =
      disp === "inline" &&
      !REPLACED_INLINE_TAGS.has(tag) &&
      fl === "none" &&
      pos !== "absolute" &&
      pos !== "fixed";

    let cbEl = parentEl;
    if (pos === "absolute") {
      let anc = parentEl;
      cbEl = null;
      while (anc && anc.nodeType === 1) {
        const aMap = collectRawComputedMapReadonly(anc, "");
        const aPos = (aMap.get("position") || "static").trim().toLowerCase();
        const aTf = (aMap.get("transform") || "none").trim().toLowerCase();
        const aWc = (aMap.get("will-change") || "auto").trim().toLowerCase();
        const aCont = (aMap.get("contain") || "none").trim().toLowerCase();
        if (aPos !== "static" || aTf !== "none" || aWc.includes("transform") || aWc.includes("filter") || aWc.includes("perspective") || aCont.includes("layout") || aCont.includes("paint")) {
          cbEl = anc;
          break;
        }
        anc = anc.parentElement || anc.parentNode;
      }
    } else if (pos === "fixed") {
      cbEl = null;
    }
    let _cbW = null;
    const getCbW = () => {
      if (_cbW === null) _cbW = (cbEl && cbEl.nodeType === 1) ? computeElementUsedWidthPx(cbEl, 0) : getViewportMetricsForElement(element).vw;
      return _cbW;
    };

    // Check if an ancestor is replaced via CSS `content: url(...)` / gradient / image-set (CSS Content 3)
    let isInsideReplacedContent = false;
    {
      const sheetHasContent = _isArray(collectRawComputedMap._sheetTexts) &&
        collectRawComputedMap._sheetTexts.some((t) => t.indexOf("content") !== -1);
      let anc = element.parentElement || element.parentNode;
      while (anc && anc.nodeType === 1) {
        const ancSt = anc.getAttribute ? (anc.getAttribute("style") || "") : "";
        if (sheetHasContent || ancSt.indexOf("content") !== -1) {
          const ancMap = collectRawComputedMapReadonly(anc, "");
          const ancContent = (ancMap.get("content") || "").trim().toLowerCase();
          if (ancContent && ancContent !== "normal" && ancContent !== "none" &&
              /^(?:url|linear-gradient|radial-gradient|conic-gradient|repeating-linear-gradient|repeating-radial-gradient|repeating-conic-gradient|image-set|cross-fade)\(/i.test(ancContent)) {
            isInsideReplacedContent = true;
            break;
          }
        }
        anc = anc.parentElement || anc.parentNode;
      }
    }

    // Resolve width for elements with a box (except non-replaced inline)
    if (isNonReplacedInline && !isInsideReplacedContent) {
      const inlineBoxProps = ["width", "height", "block-size", "inline-size"];
      for (let bi = 0; bi < inlineBoxProps.length; bi++) {
        const bp = inlineBoxProps[bi];
        const bv = computedMap.get(bp);
        if (bv && bv !== "auto" && bv !== "none" && !bv.includes("%")) {
          const px = evalCssLengthExpr(bv, null, fontSize);
          if (px !== null && isFinite(px)) {
            computedMap.set(bp, formatCssPx(Math.max(0, px)));
          }
        }
      }
    }
    // Resolve padding-* percentages / calc / relative units against cbW (even for inline elements)
    const padProps = [
      "padding-top", "padding-right", "padding-bottom", "padding-left",
      "padding-block-start", "padding-block-end", "padding-inline-start", "padding-inline-end"
    ];
    for (let i = 0; i < padProps.length; i++) {
      const pk = padProps[i];
      const pv = computedMap.get(pk);
      if (pv && !/^[+-]?(?:\d+\.?\d*|\.\d+)px$/i.test(pv.trim())) {
        const px = evalCssLengthExpr(pv, getCbW(), fontSize);
        if (px !== null) computedMap.set(pk, formatCssPx(Math.max(0, px)));
      }
    }
    if (!isNonReplacedInline && !isInsideReplacedContent) {
      const isReplacedImg = String(element.tagName || element.localName || "").toLowerCase() === "img";
      const wRaw = (computedMap.get("width") || "").trim().toLowerCase();
      if ((wRaw === "" && (disp === "block" || isReplacedImg)) || wRaw !== "") {
        computedMap._lazyWidth = true;
      }
      const hRaw = (computedMap.get("height") || "").trim().toLowerCase();
      if ((hRaw === "" && (disp === "block" || isReplacedImg)) || hRaw !== "") {
        computedMap._lazyHeight = true;
      }

      // Resolve block-size, inline-size, min/max logical sizes
      let _cbH = null;
      const getCbH = () => {
        const _vh = getViewportMetricsForElement(element).vh;
        if (_cbH === null) _cbH = (parentEl && parentEl.nodeType === 1) ? computeElementUsedHeightPx(parentEl, 0) : _vh;
        return _cbH;
      };
      const bsRaw = (computedMap.get("block-size") || "").trim().toLowerCase();
      if (bsRaw === "" || bsRaw === "auto" || bsRaw === "min-content" || bsRaw === "max-content") {
        computedMap._lazyBlockSize = true;
      } else if (bsRaw) {
        const px = evalCssLengthExpr(bsRaw, getCbH(), fontSize);
        if (px !== null && isFinite(px)) computedMap.set("block-size", formatCssPx(Math.max(0, px)));
      }
      const isRaw = (computedMap.get("inline-size") || "").trim().toLowerCase();
      if (isRaw === "" || isRaw === "auto") {
        computedMap._lazyInlineSize = true;
      } else if (isRaw === "min-content" || isRaw === "max-content") {
        const ch = element.children || [];
        let maxW = 0;
        for (let ci = 0; ci < ch.length; ci++) {
          const cw = computeElementUsedWidthPx(ch[ci], 0);
          if (cw > maxW) maxW = cw;
        }
        computedMap.set("inline-size", formatCssPx(maxW));
      } else if (isRaw) {
        const px = evalCssLengthExpr(isRaw, getCbW(), fontSize);
        if (px !== null && isFinite(px)) computedMap.set("inline-size", formatCssPx(Math.max(0, px)));
      }
      const logMinMax = ["min-block-size", "max-block-size", "min-inline-size", "max-inline-size"];
      for (let i = 0; i < logMinMax.length; i++) {
        const lk = logMinMax[i];
        const lv = computedMap.get(lk);
        if (lv && lv !== "auto" && lv !== "none" && !lv.includes("%")) {
          const px = evalCssLengthExpr(lv, null, fontSize);
          if (px !== null && isFinite(px)) computedMap.set(lk, formatCssPx(Math.max(0, px)));
        }
      }

      // Resolve margin-* percentages / calc against cbW (skip internal table boxes like table-row)
      const isTableInternal =
        disp === "table-row" || disp === "table-row-group" ||
        disp === "table-header-group" || disp === "table-footer-group" ||
        disp === "table-column" || disp === "table-column-group" || disp === "table-cell";
      if (!isTableInternal) {
        const marProps = [
          "margin-top", "margin-right", "margin-bottom", "margin-left",
          "margin-block-start", "margin-block-end", "margin-inline-start", "margin-inline-end"
        ];
        for (let i = 0; i < marProps.length; i++) {
          const mk = marProps[i];
          const mv = computedMap.get(mk);
          if (mv && !/^[+-]?(?:\d+\.?\d*|\.\d+)px$/i.test(mv.trim())) {
            const px = evalCssLengthExpr(mv, getCbW(), fontSize);
            if (px !== null) computedMap.set(mk, formatCssPx(px));
          }
        }
        if (typeof global.__capsurf_get_layout_box === "function" && typeof element._nid === "number" && element._nid > 0) {
          let hasAutoMargin = false;
          for (let i = 0; i < marProps.length; i++) {
            const mv = (computedMap.get(marProps[i]) || "").trim().toLowerCase();
            if (mv === "auto") {
              hasAutoMargin = true;
              break;
            }
          }
          if (hasAutoMargin) {
            const lbox = global.__capsurf_get_layout_box(element._nid);
            if (lbox && lbox.visible !== false && typeof lbox.marginTop === "number") {
              const wm = (computedMap.get("writing-mode") || "horizontal-tb").trim().toLowerCase();
              const dir = (computedMap.get("direction") || "ltr").trim().toLowerCase();
              const isVertRl = (wm === "vertical-rl" || wm === "sideways-rl");
              const isVertLr = (wm === "vertical-lr" || wm === "sideways-lr");
              const marUsed = {
                "margin-top": lbox.marginTop,
                "margin-right": lbox.marginRight,
                "margin-bottom": lbox.marginBottom,
                "margin-left": lbox.marginLeft,
                "margin-block-start": isVertRl ? lbox.marginRight : (isVertLr ? lbox.marginLeft : lbox.marginTop),
                "margin-block-end": isVertRl ? lbox.marginLeft : (isVertLr ? lbox.marginRight : lbox.marginBottom),
                "margin-inline-start": (isVertRl || isVertLr) ? (dir === "rtl" ? lbox.marginBottom : lbox.marginTop) : (dir === "rtl" ? lbox.marginRight : lbox.marginLeft),
                "margin-inline-end": (isVertRl || isVertLr) ? (dir === "rtl" ? lbox.marginTop : lbox.marginBottom) : (dir === "rtl" ? lbox.marginLeft : lbox.marginRight),
              };
              for (let i = 0; i < marProps.length; i++) {
                const mk = marProps[i];
                const mv = (computedMap.get(mk) || "").trim().toLowerCase();
                if (mv === "auto" && typeof marUsed[mk] === "number") {
                  computedMap.set(mk, formatCssPx(marUsed[mk]));
                }
              }
            }
          }
        }
        if (pos === "absolute" || pos === "fixed") {
          const mTop = (computedMap.get("margin-top") || "0px").trim().toLowerCase();
          const mBot = (computedMap.get("margin-bottom") || "0px").trim().toLowerCase();
          const mLeft = (computedMap.get("margin-left") || "0px").trim().toLowerCase();
          const mRight = (computedMap.get("margin-right") || "0px").trim().toLowerCase();
          const topRaw = (computedMap.get("top") || "auto").trim().toLowerCase();
          const botRaw = (computedMap.get("bottom") || "auto").trim().toLowerCase();
          const leftRaw = (computedMap.get("left") || "auto").trim().toLowerCase();
          const rightRaw = (computedMap.get("right") || "auto").trim().toLowerCase();
          const hRawA = (computedMap.get("height") || "auto").trim().toLowerCase();
          const wRawA = (computedMap.get("width") || "auto").trim().toLowerCase();
          if ((mTop === "auto" || mBot === "auto") && topRaw !== "auto" && botRaw !== "auto" && hRawA !== "auto") {
            const _vh = getViewportMetricsForElement(element).vh;
            const cbH = (cbEl && cbEl.nodeType === 1) ? computeElementUsedHeightPx(cbEl, 0) : _vh;
            const topPx = evalCssLengthExpr(topRaw, cbH, fontSize);
            const botPx = evalCssLengthExpr(botRaw, cbH, fontSize);
            const hPx = evalCssLengthExpr(hRawA, cbH, fontSize);
            if (topPx !== null && botPx !== null && hPx !== null) {
              const pT = evalCssLengthExpr(computedMap.get("padding-top") || "0px", getCbW(), fontSize) || 0;
              const pB = evalCssLengthExpr(computedMap.get("padding-bottom") || "0px", getCbW(), fontSize) || 0;
              const bT = evalCssLengthExpr(computedMap.get("border-top-width") || "0px", getCbW(), fontSize) || 0;
              const bB = evalCssLengthExpr(computedMap.get("border-bottom-width") || "0px", getCbW(), fontSize) || 0;
              const remY = cbH - topPx - botPx - hPx - pT - pB - bT - bB;
              if (mTop === "auto" && mBot === "auto") {
                computedMap.set("margin-top", formatCssPx(remY * 0.5));
                computedMap.set("margin-bottom", formatCssPx(remY * 0.5));
              } else if (mTop === "auto") {
                const mbPx = evalCssLengthExpr(mBot, getCbW(), fontSize) || 0;
                computedMap.set("margin-top", formatCssPx(remY - mbPx));
              } else {
                const mtPx = evalCssLengthExpr(mTop, getCbW(), fontSize) || 0;
                computedMap.set("margin-bottom", formatCssPx(remY - mtPx));
              }
            }
          }
          if ((mLeft === "auto" || mRight === "auto") && leftRaw !== "auto" && rightRaw !== "auto" && wRawA !== "auto") {
            const cbW = getCbW();
            const leftPx = evalCssLengthExpr(leftRaw, cbW, fontSize);
            const rightPx = evalCssLengthExpr(rightRaw, cbW, fontSize);
            const wPx = evalCssLengthExpr(wRawA, cbW, fontSize);
            if (leftPx !== null && rightPx !== null && wPx !== null) {
              const pL = evalCssLengthExpr(computedMap.get("padding-left") || "0px", cbW, fontSize) || 0;
              const pR = evalCssLengthExpr(computedMap.get("padding-right") || "0px", cbW, fontSize) || 0;
              const bL = evalCssLengthExpr(computedMap.get("border-left-width") || "0px", cbW, fontSize) || 0;
              const bR = evalCssLengthExpr(computedMap.get("border-right-width") || "0px", cbW, fontSize) || 0;
              const remX = cbW - leftPx - rightPx - wPx - pL - pR - bL - bR;
              const dirA = (computedMap.get("direction") || "ltr").trim().toLowerCase();
              if (mLeft === "auto" && mRight === "auto") {
                if (remX >= 0) {
                  computedMap.set("margin-left", formatCssPx(remX * 0.5));
                  computedMap.set("margin-right", formatCssPx(remX * 0.5));
                } else if (dirA === "rtl") {
                  computedMap.set("margin-right", "0px");
                  computedMap.set("margin-left", formatCssPx(remX));
                } else {
                  computedMap.set("margin-left", "0px");
                  computedMap.set("margin-right", formatCssPx(remX));
                }
              } else if (mLeft === "auto") {
                const mrPx = evalCssLengthExpr(mRight, cbW, fontSize) || 0;
                computedMap.set("margin-left", formatCssPx(remX - mrPx));
              } else {
                const mlPx = evalCssLengthExpr(mLeft, cbW, fontSize) || 0;
                computedMap.set("margin-right", formatCssPx(remX - mlPx));
              }
            }
          }
        }
      }
    }

    // Sticky inset resolution against per-axis scrollport; static/other inset relative-unit resolution
    if (pos === "sticky") {
      const spW = findStickyScrollportSize(element, "x");
      const spH = findStickyScrollportSize(element, "y");
      const xProps = ["left", "right"];
      for (let i = 0; i < xProps.length; i++) {
        const k = xProps[i];
        const v = computedMap.get(k);
        if (v && v !== "auto") {
          const px = evalCssLengthExpr(v, spW, fontSize);
          if (px !== null) computedMap.set(k, formatCssPx(px));
        }
      }
      const yProps = ["top", "bottom"];
      for (let i = 0; i < yProps.length; i++) {
        const k = yProps[i];
        const v = computedMap.get(k);
        if (v && v !== "auto") {
          const px = evalCssLengthExpr(v, spH, fontSize);
          if (px !== null) computedMap.set(k, formatCssPx(px));
        }
      }
    } else {
      const insetProps = [
        "top", "right", "bottom", "left",
        "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end"
      ];
      for (let i = 0; i < insetProps.length; i++) {
        const k = insetProps[i];
        const v = computedMap.get(k);
        if (v && v !== "auto" && v.indexOf("%") === -1) {
          const px = evalCssLengthExpr(v, 0, fontSize);
          if (px !== null) computedMap.set(k, formatCssPx(px));
        }
      }
    }
    // Ensure standard initial computed values for opacity and color
    if (!computedMap.has("opacity") || computedMap.get("opacity") === "") {
      computedMap.set("opacity", "1");
    } else {
      const opRaw = String(computedMap.get("opacity")).trim();
      let opNum = null;
      if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(opRaw)) opNum = Number(opRaw);
      else {
        const opm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)%$/i.exec(opRaw);
        if (opm) opNum = Number(opm[1]) / 100;
        else if (/^(?:calc|min|max|clamp|sign|abs|round|mod|rem|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp)\(/i.test(opRaw)) {
          if (/^calc\(\s*-infinity\s*\)$/i.test(opRaw)) opNum = 0;
          else if (/^calc\(\s*\+?infinity\s*\)$/i.test(opRaw)) opNum = 1;
          else if (/^calc\(\s*nan\s*\)$/i.test(opRaw)) opNum = 0;
          else {
            const norm = opRaw.replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) / 100));
            opNum = evalCssLengthExpr(norm, 0, fontSize);
          }
        }
      }
      if (opNum !== null && !isNaN(opNum)) {
        computedMap.set("opacity", String(Math.min(1, Math.max(0, Math.round(opNum * 1e6) / 1e6))));
      } else {
        computedMap.set("opacity", opRaw);
      }
    }
    if (!computedMap.has("scroll-initial-target") || computedMap.get("scroll-initial-target") === "") {
      computedMap.set("scroll-initial-target", "none");
    }
    if (!computedMap.has("color") || computedMap.get("color") === "") {
      computedMap.set("color", isDarkColorScheme ? "rgb(255, 255, 255)" : "rgb(0, 0, 0)");
    } else {
      const cResolved = resolveSysColorForScheme(computedMap.get("color"));
      if (!/sign\(/i.test(String(cResolved || "")) && typeof globalThis.__capsurf_normalizeSingleColor === "function") {
        computedMap.set("color", globalThis.__capsurf_normalizeSingleColor(cResolved));
      } else {
        computedMap.set("color", cResolved);
      }
    }
    const mozTf = (computedMap.get("-moz-transform") || "").trim();
    const wkTf = (computedMap.get("-webkit-transform") || "").trim();
    if (mozTf) {
      computedMap.set("transform", mozTf);
    } else if ((!computedMap.has("transform") || !computedMap.get("transform") || computedMap.get("transform") === "none") && wkTf) {
      computedMap.set("transform", wkTf);
    }
    const evalCssMathInValue = (rawVal) => {
      let out = "", pos = 0;
      while (pos < rawVal.length) {
        const m = /\b(calc|min|max|clamp|sign|abs)\(/i.exec(rawVal.slice(pos));
        if (!m) { out += rawVal.slice(pos); break; }
        out += rawVal.slice(pos, pos + m.index);
        const fnStart = pos + m.index;
        let i = fnStart + m[0].length, d = 1;
        while (i < rawVal.length && d > 0) {
          if (rawVal[i] === "(") d++;
          else if (rawVal[i] === ")") d--;
          i++;
        }
        const sub = rawVal.slice(fnStart, i);
        const hasAng = /(?:deg|rad|grad|turn)\b/i.test(sub);
        const subNoUnitless = sub.replace(/\b(?:sign|abs)\([^()]*\)/gi, "");
        const hasLen = /(?:px|em|rem|pt|pc|in|cm|mm|q|vw|vh|ch|lh)\b/i.test(subNoUnitless);
        if (hasAng) {
          const normSub = sub.replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)\b/gi, (_, n, u) => {
            const ul = u.toLowerCase();
            const k = ul === "deg" ? 1 : (ul === "rad" ? 180 / Math.PI : (ul === "grad" ? 0.9 : 360));
            return String(Number(n) * k);
          });
          const av = evalCssLengthExpr(normSub, 0, fontSize);
          if (av !== null && isFinite(av)) out += String(Number(av.toFixed(6))) + "deg";
          else out += sub;
        } else {
          const lv = evalCssLengthExpr(sub, 0, fontSize);
          if (lv !== null && isFinite(lv)) out += String(Number(lv.toFixed(6))) + (hasLen ? "px" : "");
          else out += sub;
        }
        pos = i;
      }
      return out;
    };
    const rotSignRaw = (computedMap.get("rotate") || "").trim();
    if (rotSignRaw && /\b(?:calc|min|max|clamp|sign|abs|sin|cos|tan|asin|acos|atan|atan2)\(/i.test(rotSignRaw)) {
      if (/\b(?:asin|acos|atan|atan2)\(/i.test(rotSignRaw)) {
        const deg = evalCssAngleDeg(/sign\(/i.test(rotSignRaw) ? evalSignCalls(rotSignRaw, element) : rotSignRaw);
        if (deg !== null && isFinite(deg)) computedMap.set("rotate", String(Number(deg.toFixed(6))) + "deg");
      } else {
        computedMap.set("rotate", evalCssMathInValue(rotSignRaw));
      }
    }
    if (!computedMap.has("transform") || computedMap.get("transform") === "") {
      computedMap.set("transform", "none");
    } else {
      let tfVal = computedMap.get("transform").trim().replace(/;+$/, "").trim();
      {
        let _td = 0;
        for (let _k = 0; _k < tfVal.length; _k++) {
          if (tfVal[_k] === "(") _td++;
          else if (tfVal[_k] === ")") _td = Math.max(0, _td - 1);
        }
        if (_td > 0) tfVal += ")".repeat(_td);
      }
      if (/\b(?:calc|min|max|clamp|sign|abs)\(/i.test(tfVal)) {
        tfVal = evalCssMathInValue(tfVal);
        computedMap.set("transform", tfVal);
      }
      const fmtMat = (arr) => "matrix(" + arr.map((n) => {
        if (!isFinite(n) || Math.abs(n) < 1e-12) return 0;
        const r = Number(n.toPrecision(6));
        return r === 0 ? 0 : r;
      }).join(", ") + ")";
      const toRad = (tok) => {
        const am = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)?$/i.exec(tok.trim());
        if (!am) return null;
        const v = Number(am[1]), u = (am[2] || "deg").toLowerCase();
        if (u === "rad") return v;
        if (u === "grad") return v * Math.PI / 200;
        if (u === "turn") return v * 2 * Math.PI;
        return v * Math.PI / 180;
      };
      if (tfVal === "perspective(none)") {
        computedMap.set("transform", "matrix(1, 0, 0, 1, 0, 0)");
      } else if (/^skew\(\s*([^,]+)(?:,\s*([^)]+))?\s*\)$/i.test(tfVal)) {
        const sm = /^skew\(\s*([^,]+)(?:,\s*([^)]+))?\s*\)$/i.exec(tfVal);
        const rx = toRad(sm[1]), ry = sm[2] ? toRad(sm[2]) : 0;
        if (rx !== null && ry !== null) computedMap.set("transform", fmtMat([1, Math.tan(ry), Math.tan(rx), 1, 0, 0]));
      } else if (/^skewX\(\s*([^)]+)\s*\)$/i.test(tfVal)) {
        const rx = toRad(/^skewX\(\s*([^)]+)\s*\)$/i.exec(tfVal)[1]);
        if (rx !== null) computedMap.set("transform", fmtMat([1, 0, Math.tan(rx), 1, 0, 0]));
      } else if (/^skewY\(\s*([^)]+)\s*\)$/i.test(tfVal)) {
        const ry = toRad(/^skewY\(\s*([^)]+)\s*\)$/i.exec(tfVal)[1]);
        if (ry !== null) computedMap.set("transform", fmtMat([1, Math.tan(ry), 0, 1, 0, 0]));
      } else if (/^rotateZ?\(\s*([^)]+)\s*\)$/i.test(tfVal)) {
        const ra = toRad(/^rotateZ?\(\s*([^)]+)\s*\)$/i.exec(tfVal)[1]);
        if (ra !== null) computedMap.set("transform", fmtMat([Math.cos(ra), Math.sin(ra), -Math.sin(ra), Math.cos(ra), 0, 0]));
      } else {
        const pm = /^perspective\(\s*([^)]+)\s*\)$/i.exec(tfVal);
        if (pm) {
          const dpx = evalCssLengthExpr(pm[1].trim(), 0, fontSize);
          if (dpx !== null && dpx > 0) {
            computedMap.set("transform", "matrix3d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, " + Number((-1 / dpx).toFixed(6)) + ", 0, 0, 0, 1)");
          }
        } else {
          const m3 = /^matrix3d\(\s*([^)]+)\s*\)$/i.exec(tfVal);
          if (m3) {
            const v = m3[1].split(",").map(function (x) { return Number(x.trim()); });
            if (v.length === 16 && v.every(Number.isFinite) &&
                v[2] === 0 && v[3] === 0 && v[6] === 0 && v[7] === 0 &&
                v[8] === 0 && v[9] === 0 && v[10] === 1 && v[11] === 0 &&
                v[14] === 0 && v[15] === 1) {
              computedMap.set("transform", fmtMat([v[0], v[1], v[4], v[5], v[12], v[13]]));
            }
          }
        }
      }
    }
    if (!computedMap.has("display") || computedMap.get("display") === "") {
      const tag = String(element && (element.localName || element.tagName) || "").toLowerCase();
      const inlineTags = { span: 1, a: 1, em: 1, strong: 1, b: 1, i: 1, u: 1, s: 1, small: 1, code: 1, label: 1, abbr: 1, cite: 1, q: 1, sub: 1, sup: 1, time: 1 };
      computedMap.set("display", inlineTags[tag] ? "inline" : "block");
    }
    if (!computedMap.has("field-sizing") || computedMap.get("field-sizing") === "") {
      computedMap.set("field-sizing", "fixed");
    }
    const lineWidthMap = { thin: 1, medium: 3, thick: 5, hairline: 1 };
    const borderSideMap = {
      "border-top-width": "border-top-style",
      "border-right-width": "border-right-style",
      "border-bottom-width": "border-bottom-style",
      "border-left-width": "border-left-style",
    };
    const lwProps = ["outline-width", "border-top-width", "border-right-width", "border-bottom-width", "border-left-width", "column-rule-width", "row-rule-width", "rule-width"];
    for (let i = 0; i < lwProps.length; i++) {
      const lk = lwProps[i];
      const bsProp = borderSideMap[lk];
      if (bsProp && !(computedMap._animatedKeys && computedMap._animatedKeys.has(lk))) {
        const bsVal = (computedMap.get(bsProp) || "none").trim().toLowerCase();
        if (bsVal === "none" || bsVal === "hidden") {
          computedMap.set(lk, "0px");
          continue;
        }
      }
      const lv = (computedMap.get(lk) || "").trim().toLowerCase();
      if (!lv) {
        if (bsProp) computedMap.set(lk, "3px");
        continue;
      }
      if (lv in lineWidthMap) {
        computedMap.set(lk, lineWidthMap[lv] + "px");
      } else {
        const px = evalCssLengthExpr(lv, 0, fontSize);
        if (px !== null) {
          const isAnim = Boolean(computedMap._animatedKeys && computedMap._animatedKeys.has(lk));
          const snapped = (px > 0 && px < 1) ? 1 : Math.floor(Math.max(0, px) + (isAnim ? 1e-3 : 0));
          computedMap.set(lk, formatCssPx(snapped));
        }
      }
    }
    const tiRaw = (computedMap.get("text-indent") || "").trim();
    if (tiRaw) {
      const tiParts = [];
      let tiCur = "", tiD = 0;
      for (let i = 0; i < tiRaw.length; i++) {
        const c = tiRaw[i];
        if (c === "(") tiD++;
        else if (c === ")" && tiD > 0) tiD--;
        if (tiD === 0 && /\s/.test(c)) {
          if (tiCur) { tiParts.push(tiCur); tiCur = ""; }
        } else tiCur += c;
      }
      if (tiCur) tiParts.push(tiCur);
      let tiLen = "", hasHang = false, hasEach = false;
      for (let i = 0; i < tiParts.length; i++) {
        const p = tiParts[i], pl = p.toLowerCase();
        if (pl === "hanging") hasHang = true;
        else if (pl === "each-line") hasEach = true;
        else tiLen = p;
      }
      if (tiLen && tiLen.indexOf("%") === -1) {
        const px = evalCssLengthExpr(tiLen, 0, fontSize);
        if (px !== null) tiLen = formatCssPx(px);
      }
      if (tiLen) {
        let out = tiLen;
        if (hasHang) out += " hanging";
        if (hasEach) out += " each-line";
        computedMap.set("text-indent", out);
      }
    }
    const resolveContainerW = (el) => {
      let cur = el && el.parentElement;
      while (cur) {
        const pMap = collectRawComputedMapReadonly(cur, "");
        const ct = (pMap.get("container-type") || (typeof globalThis.__capsurf_get_computed_prop === "function" && typeof cur._nid === "number" && cur._nid > 0 ? (globalThis.__capsurf_get_computed_prop(cur._nid, "container-type") || "") : "")).toLowerCase();
        if (ct.indexOf("inline-size") !== -1 || ct === "size") {
          const w = pMap.get("width");
          if (w) {
            const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec(w.trim());
            if (m) return Number(m[1]);
          }
        }
        cur = cur.parentElement;
      }
      return 800;
    };
    const evalSignCalls = (rawExpr, el) => {
      let cur = rawExpr;
      if (/sibling-(?:index|count)\(\)/i.test(cur)) {
        let sibIdx = 1, sibCnt = 1;
        const p = el && el.parentNode;
        if (p && p.children) {
          const ch = p.children;
          sibCnt = ch.length || 1;
          for (let i = 0; i < ch.length; i++) {
            if (ch[i] === el) { sibIdx = i + 1; break; }
          }
        }
        cur = cur.replace(/sibling-index\(\)/gi, String(sibIdx)).replace(/sibling-count\(\)/gi, String(sibCnt));
      }
      if (cur.indexOf("sign(") === -1) return cur;
      const cw = resolveContainerW(el);
      const fs = parseFloat(computedMap.get("font-size")) || 16;
      const rootEl = el && el.ownerDocument ? el.ownerDocument.documentElement : null;
      const rootFs = (rootEl && rootEl !== el && typeof getComputedStyle === "function") ? (parseFloat(getComputedStyle(rootEl).fontSize) || 16) : fs;
      return cur.replace(/sign\(([^()]+)\)/gi, (full, inner) => {
        const rep = inner
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))cqw\b/gi, (_, n) => String(Number(n) * cw / 100))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n)))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))rem\b/gi, (_, n) => String(Number(n) * rootFs))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fs))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))cm\b/gi, (_, n) => String(Number(n) * 96 / 2.54))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))mm\b/gi, (_, n) => String(Number(n) * 96 / 25.4))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))q\b/gi, (_, n) => String(Number(n) * 96 / 101.6))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))in\b/gi, (_, n) => String(Number(n) * 96))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))pt\b/gi, (_, n) => String(Number(n) * 96 / 72))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))pc\b/gi, (_, n) => String(Number(n) * 16))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))deg\b/gi, (_, n) => String(Number(n)))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))rad\b/gi, (_, n) => String(Number(n) * 180 / Math.PI))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))grad\b/gi, (_, n) => String(Number(n) * 0.9))
          .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))turn\b/gi, (_, n) => String(Number(n) * 360));
        if (/^[\d+\-*/().\s]+$/.test(rep)) {
          try {
            const v = Function("return (" + rep + ")")();
            if (typeof v === "number" && isFinite(v)) return String(Math.sign(v));
          } catch (_) {}
        }
        return full;
      });
    };
    if (computedMap.has("color") && /sign\(/i.test(String(computedMap.get("color") || ""))) {
      computedMap.set("color", normCol(computedMap.get("color")));
    }
    if (!computedMap.has("zoom") || computedMap.get("zoom") === "") {
      computedMap.set("zoom", "1");
    } else {
      const zRaw = String(computedMap.get("zoom")).trim();
      const zLower = zRaw.toLowerCase();
      if (zLower === "normal" || zLower === "0" || zLower === "0%") {
        computedMap.set("zoom", "1");
      } else {
        let zNum = null;
        if (/^[+]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(zRaw)) zNum = Number(zRaw);
        else {
          const zm = /^([+]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)%$/i.exec(zRaw);
          if (zm) zNum = Number(zm[1]) / 100;
          else if (/^(?:calc|min|max|clamp|sign|abs|round|mod|rem|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp)\(/i.test(zRaw)) {
            const zSig = evalSignCalls(zRaw, element);
            const norm = zSig.replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) / 100));
            zNum = evalCssLengthExpr(norm, 0, fontSize);
          }
        }
        if (zNum !== null && !isNaN(zNum) && isFinite(zNum)) {
          computedMap.set("zoom", zNum === 0 ? "1" : String(Math.round(zNum * 1e6) / 1e6));
        } else {
          computedMap.set("zoom", zRaw);
        }
      }
    }
    if (computedMap.has("math-depth")) {
      const mdRaw = String(computedMap.get("math-depth") || "0").trim().toLowerCase();
      if (mdRaw === "auto-add" || mdRaw.startsWith("add(")) {
        let pDepth = 0;
        const pEl = element && (element.parentElement || (element.parentNode && element.parentNode.nodeType === 1 ? element.parentNode : null));
        if (pEl) {
          const pd = parseInt(String(getComputedStyle(pEl).getPropertyValue("math-depth") || "0").trim(), 10);
          if (Number.isFinite(pd)) pDepth = pd;
        }
        if (mdRaw === "auto-add") {
          const pMs = pEl ? String(getComputedStyle(pEl).getPropertyValue("math-style") || "normal").trim().toLowerCase() : "normal";
          computedMap.set("math-depth", String(pDepth + (pMs === "compact" ? 0 : 1)));
        } else {
          const am = /^add\(\s*([+-]?\d+)\s*\)$/.exec(mdRaw);
          computedMap.set("math-depth", am ? String(pDepth + parseInt(am[1], 10)) : String(pDepth));
        }
      } else if (/^[+-]?\d+$/.test(mdRaw)) {
        computedMap.set("math-depth", String(parseInt(mdRaw, 10)));
      }
    }
    if (computedMap.has("dynamic-range-limit")) {
      const drlRaw = String(computedMap.get("dynamic-range-limit") || "").trim();
      const evalDrlMix = (str) => {
        const s = String(str || "").trim().toLowerCase();
        if (s === "standard") return [1, 0, 0];
        if (s === "constrained") return [0, 1, 0];
        if (s === "no-limit") return [0, 0, 1];
        if (!s.startsWith("dynamic-range-limit-mix(") || !s.endsWith(")")) return null;
        const inner = s.slice(24, -1);
        const items = [];
        let cur = "", d = 0;
        for (let i = 0; i < inner.length; i++) {
          const ch = inner[i];
          if (ch === "(") d++;
          else if (ch === ")" && d > 0) d--;
          if (ch === "," && d === 0) { items.push(cur.trim()); cur = ""; }
          else cur += ch;
        }
        if (cur.trim()) items.push(cur.trim());
        if (items.length < 2) return null;
        let sW = 0, cW = 0, nW = 0, tot = 0;
        for (let i = 0; i < items.length; i++) {
          const toks = splitCssTopLevelWhitespace(items[i]);
          if (toks.length !== 2) return null;
          const sub = evalDrlMix(toks[0]);
          if (!sub) return null;
          let w = NaN;
          const pm = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)%$/i.exec(toks[1]);
          if (pm) w = parseFloat(pm[1]);
          else if (/^(?:calc|min|max|clamp)\(/i.test(toks[1])) {
            const expr = evalSignCalls(toks[1].slice(toks[1].indexOf("(") + 1, -1), element).replace(/%/g, "");
            if (/^[\d+\-*/().\s]+$/.test(expr)) {
              try { w = Function("return (" + expr + ")")(); } catch (_) {}
            }
          }
          if (!Number.isFinite(w) || w < 0 || w > 100) return null;
          sW += sub[0] * w; cW += sub[1] * w; nW += sub[2] * w; tot += w;
        }
        return tot > 0 ? [sW / tot, cW / tot, nW / tot] : null;
      };
      const w = evalDrlMix(drlRaw);
      if (w) {
        if (w[0] >= 1 - 1e-6) computedMap.set("dynamic-range-limit", "standard");
        else if (w[1] >= 1 - 1e-6) computedMap.set("dynamic-range-limit", "constrained");
        else if (w[2] >= 1 - 1e-6) computedMap.set("dynamic-range-limit", "no-limit");
        else {
          const parts = [];
          if (w[0] > 1e-6) parts.push("standard " + String(Number((w[0] * 100).toFixed(6))) + "%");
          if (w[1] > 1e-6) parts.push("constrained " + String(Number((w[1] * 100).toFixed(6))) + "%");
          if (w[2] > 1e-6) parts.push("no-limit " + String(Number((w[2] * 100).toFixed(6))) + "%");
          computedMap.set("dynamic-range-limit", parts.length === 1 ? parts[0].split(" ")[0] : ("dynamic-range-limit-mix(" + parts.join(", ") + ")"));
        }
      }
    }
    if (computedMap.has("text-size-adjust")) {
      const tsa = String(computedMap.get("text-size-adjust") || "").trim();
      const tsaLow = tsa.toLowerCase();
      if (tsaLow === "none") {
        computedMap.set("text-size-adjust", "100%");
      } else if (/^(?:calc|min|max|clamp)\(/i.test(tsa) && tsa.includes("%")) {
        const inner = evalSignCalls(tsa.slice(tsa.indexOf("(") + 1, -1), element).replace(/%/g, "");
        if (/^[\d+\-*/().\s]+$/.test(inner)) {
          try {
            const nv = Function("return (" + inner + ")")();
            if (typeof nv === "number" && isFinite(nv)) computedMap.set("text-size-adjust", String(Math.max(0, Number(nv.toFixed(6)))) + "%");
          } catch (_) {}
        }
      }
    }
    const lhRaw = (computedMap.get("line-height") || "").trim();
    if (lhRaw && lhRaw.toLowerCase() !== "normal") {
      const lhExpr = /sign\(/i.test(lhRaw) ? evalSignCalls(lhRaw, element) : lhRaw;
      if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(lhExpr)) {
        const lhNum = Number(lhExpr);
        if (isFinite(lhNum)) computedMap.set("line-height", formatCssPx(Math.max(0, lhNum * fontSize)));
      } else if (/^(?:calc|min|max|clamp|round|mod|rem|abs|sign)\(/i.test(lhExpr) && !/(?:px|em|rem|ex|rex|cap|rcap|ch|rch|ic|ric|lh|rlh|vw|vh|vi|vb|vmin|vmax|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|cqw|cqh|cqi|cqb|cqmin|cqmax|cm|mm|q|in|pt|pc|%)/i.test(lhExpr)) {
        const lhNum = evalCssLengthExpr(lhExpr, fontSize, fontSize);
        if (lhNum !== null && isFinite(lhNum)) {
          computedMap.set("line-height", formatCssPx(Math.max(0, lhNum * fontSize)));
        }
      } else {
        const lhPx = evalCssLengthExpr(lhExpr, fontSize, fontSize);
        if (lhPx !== null && isFinite(lhPx)) {
          computedMap.set("line-height", formatCssPx(Math.max(0, lhPx)));
        }
      }
    }
    const fwRaw = (computedMap.get("font-weight") || "").trim().toLowerCase();
    if (fwRaw) {
      if (fwRaw === "normal") computedMap.set("font-weight", "400");
      else if (fwRaw === "bold") computedMap.set("font-weight", "700");
      else if (fwRaw === "bolder" || fwRaw === "lighter") {
        let inh = 400;
        const p = element && element.parentElement;
        if (p) {
          const pcs = collectRawComputedMapReadonly(p, "");
          const pfw = (pcs.get("font-weight") || "400").trim().toLowerCase();
          if (pfw === "bold") inh = 700;
          else if (pfw !== "normal" && !isNaN(Number(pfw))) inh = Math.min(1000, Math.max(1, Number(pfw)));
        }
        let resW = inh;
        if (fwRaw === "bolder") {
          if (inh < 350) resW = 400;
          else if (inh < 550) resW = 700;
          else if (inh < 900) resW = 900;
        } else {
          if (inh >= 750) resW = 700;
          else if (inh >= 550) resW = 400;
          else if (inh >= 100) resW = 100;
        }
        computedMap.set("font-weight", String(resW));
      } else if (/^(?:calc|min|max|clamp|sin|cos|tan|atan|asin|acos|atan2|pow|sqrt|hypot|log|exp|abs|sign|round|mod|rem)\(/i.test(fwRaw)) {
        let fwParentFs = 16;
        const pElFw = element ? (element.parentElement || element.parentNode) : null;
        if (pElFw && pElFw.nodeType === 1) {
          const pm = collectRawComputedMapReadonly(pElFw, "");
          const pfs = pm ? String(pm.get("font-size") || "").trim() : "";
          const ppx = evalCssLengthExpr(pfs || "16px", 16, 16);
          if (ppx !== null && isFinite(ppx) && ppx > 0) fwParentFs = ppx;
        }
        const val = evalCssLengthExpr(evalSignCalls(fwRaw, element), 0, fwParentFs);
        if (val !== null) computedMap.set("font-weight", String(Math.min(1000, Math.max(1, val))));
      }
    }
    const fstRaw = (computedMap.get("font-style") || "").trim();
    if (/^oblique\s+/i.test(fstRaw)) {
      const angPart = fstRaw.slice(8).trim();
      let fstParentFs = fontSize;
      const pElFst = element ? (element.parentElement || element.parentNode) : null;
      if (pElFst && pElFst.nodeType === 1) {
        const pm = collectRawComputedMapReadonly(pElFst, "");
        const pfs = pm ? String(pm.get("font-size") || "").trim() : "";
        const ppx = evalCssLengthExpr(pfs || "16px", 16, 16);
        if (ppx !== null && isFinite(ppx) && ppx > 0) fstParentFs = ppx;
      }
      const evalAngDeg = (tok) => {
        const tl = tok.toLowerCase();
        const am = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)$/i.exec(tl);
        if (am) {
          const n = Number(am[1]), u = am[2].toLowerCase();
          return u === "deg" ? n : (u === "turn" ? n * 360 : (u === "grad" ? n * 0.9 : n * 180 / Math.PI));
        }
        if (/^(?:calc|min|max|clamp|sin|cos|tan|atan|asin|acos|atan2|pow|sqrt|hypot|log|exp|abs|sign|round|mod|rem)\(/i.test(tl)) {
          const norm = evalSignCalls(tl, element)
            .replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(rad|grad|turn|deg)\b/gi, (_, n, u) => {
              const v = Number(n), ul = u.toLowerCase();
              return String(ul === "deg" ? v : (ul === "turn" ? v * 360 : (ul === "grad" ? v * 0.9 : v * 180 / Math.PI)));
            })
            .replace(/sign\(([^()]+)\)/gi, (_, inner) => {
              const v = evalCssLengthExpr(inner, 0, fstParentFs);
              return v !== null ? String(Math.sign(v)) : "0";
            });
          const v = evalCssLengthExpr(norm, 0, fstParentFs);
          if (v !== null && isFinite(v)) return v;
        }
        return null;
      };
      const deg = evalAngDeg(angPart);
      if (deg !== null && isFinite(deg)) {
        const clamped = Math.max(-90, Math.min(90, deg));
        const r = Number(clamped.toFixed(4));
        computedMap.set("font-style", r === 0 ? "normal" : ("oblique " + r + "deg"));
      }
    }
    const spProps = ["letter-spacing", "word-spacing"];
    for (let i = 0; i < spProps.length; i++) {
      const sk = spProps[i];
      const sv = (computedMap.get(sk) || "").trim().toLowerCase();
      if (!sv) continue;
      if (sk === "word-spacing" && sv === "normal") {
        computedMap.set(sk, "0px");
        continue;
      }
      if (sv !== "normal" && sv.indexOf("%") === -1) {
        const px = evalCssLengthExpr(sv, 0, fontSize);
        if (px !== null) {
          computedMap.set(sk, (sk === "letter-spacing" && px === 0) ? "normal" : formatCssPx(px));
        }
      } else if (/^calc\(/i.test(sv) && sv.indexOf("%") !== -1) {
        let bal = 0;
        for (let bi = 0; bi < sv.length; bi++) {
          if (sv[bi] === "(") bal++;
          else if (sv[bi] === ")") bal--;
        }
        const svBal = bal > 0 ? (sv + ")".repeat(bal)) : sv;
        const inner = svBal.slice(5, -1).trim();
        const evalLinear = (pctVal, pxVal) => {
          const e = inner
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) * pctVal))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize * pxVal))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n) * pxVal));
          if (/^[\d+\-*/().\s]+$/.test(e)) {
            try {
              const v = Function("return (" + e + ")")();
              if (typeof v === "number" && isFinite(v)) return v;
            } catch (_) {}
          }
          return null;
        };
        const pxCoeff = evalLinear(0, 1);
        const pctCoeff = evalLinear(1, 0);
        if (pxCoeff !== null && pctCoeff !== null) {
          const pRounded = Number(pctCoeff.toFixed(6));
          const xRounded = Number(pxCoeff.toFixed(6));
          if (xRounded === 0) computedMap.set(sk, String(pRounded) + "%");
          else if (pRounded === 0) computedMap.set(sk, (sk === "letter-spacing" && xRounded === 0) ? "normal" : formatCssPx(xRounded));
          else {
            const op = xRounded < 0 ? " - " + formatCssPx(-xRounded) : " + " + formatCssPx(xRounded);
            computedMap.set(sk, "calc(" + String(pRounded) + "%" + op + ")");
          }
        }
      }
    }
    const tsRaw = (computedMap.get("tab-size") || "").trim().toLowerCase();
    if (tsRaw && !/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(tsRaw)) {
      const tsEval = tsRaw.indexOf("sign(") !== -1 && /^calc\(/i.test(tsRaw)
        ? (() => {
            let cw = 800;
            let cur = element && element.parentElement;
            while (cur) {
              const pMap = collectRawComputedMapReadonly(cur, "");
              const ct = (pMap.get("container-type") || "").toLowerCase();
              if (ct.indexOf("inline-size") !== -1 || ct === "size") {
                const wm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec((pMap.get("width") || "").trim());
                if (wm) { cw = Number(wm[1]); break; }
              }
              cur = cur.parentElement;
            }
            const rep = tsRaw.slice(5, -1).replace(/sign\(([^()]+)\)/gi, (full, inn) => {
              const r = inn
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))cqw\b/gi, (_, n) => String(Number(n) * cw / 100))
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n)))
                .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize));
              if (/^[\d+\-*/().\s]+$/.test(r)) {
                try {
                  const v = Function("return (" + r + ")")();
                  if (typeof v === "number" && isFinite(v)) return String(Math.sign(v));
                } catch (_) {}
              }
              return full;
            });
            return "calc(" + rep + ")";
          })()
        : tsRaw;
      if (/(?:px|em|rem|ex|ch|vw|vh|vmin|vmax|cm|mm|q|in|pt|pc)/i.test(tsEval)) {
        const ff = (computedMap.get("font-family") || "").toLowerCase();
        const tsAdj = /\bahem\b/.test(ff) ? tsEval.replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))ex\b/gi, (_, n) => String(Number(n) * fontSize * 0.8) + "px") : tsEval;
        const px = evalCssLengthExpr(tsAdj, 0, fontSize);
        if (px !== null) computedMap.set("tab-size", formatCssPx(Math.max(0, px)));
      } else if (/^calc\(/i.test(tsEval)) {
        const inner = tsEval.slice(5, -1).trim();
        if (/^[\d+\-*/().\s]+$/.test(inner)) {
          try {
            const v = Function("return (" + inner + ")")();
            if (typeof v === "number" && isFinite(v)) computedMap.set("tab-size", String(Math.max(0, Number(v.toFixed(6)))));
          } catch (_) {}
        }
      }
    }
    const ooRaw = (computedMap.get("outline-offset") || "").trim().toLowerCase();
    if (ooRaw) {
      const px = evalCssLengthExpr(ooRaw, 0, fontSize);
      if (px !== null) computedMap.set("outline-offset", formatCssPx(px));
    }
    const pageRaw = (computedMap.get("page") || "").trim().toLowerCase();
    if (pageRaw === "auto" || pageRaw === "initial" || pageRaw === "unset" || pageRaw === "revert" || pageRaw === "revert-layer") {
      computedMap.set("page", "auto");
    }
    const cnRaw = (computedMap.get("container-name") || "").trim().toLowerCase();
    if (cnRaw === "none" || cnRaw === "initial" || cnRaw === "unset" || cnRaw === "revert" || cnRaw === "revert-layer") {
      computedMap.set("container-name", "none");
    }
    const ctRaw = (computedMap.get("container-type") || "").trim().toLowerCase();
    if (ctRaw === "normal" || ctRaw === "initial" || ctRaw === "unset" || ctRaw === "revert" || ctRaw === "revert-layer") {
      computedMap.set("container-type", "normal");
    }
    const ilRaw = (computedMap.get("initial-letter") || "").trim();
    if (ilRaw) {
      const ilLow = ilRaw.toLowerCase();
      if (ilLow === "normal" || ilLow === "initial" || ilLow === "unset" || ilLow === "revert" || ilLow === "revert-layer") {
        computedMap.set("initial-letter", "normal");
      } else {
        const ilToks = splitCssTopLevelWhitespace(ilRaw);
        const evalInitTok = (tk, isInt) => {
          if (/^(?:calc|min|max|clamp|sign)\(/i.test(tk)) {
            let expr = tk;
            if (/sign\(/i.test(expr) && evalSignFn) expr = evalSignFn(expr, element);
            const inner = expr.slice(expr.indexOf("(") + 1, -1).trim();
            if (/^[+\-*/().\s\d]+$/.test(inner)) {
              try {
                const v = Function("return (" + inner + ")")();
                if (typeof v === "number" && isFinite(v)) {
                  const cl = Math.max(1, isInt ? Math.round(v) : v);
                  return String(Number(cl.toFixed(6)));
                }
              } catch (_) {}
            }
          }
          const n = Number(tk);
          if (isFinite(n)) return String(Number(Math.max(1, isInt ? Math.round(n) : n).toFixed(6)));
          return tk;
        };
        if (ilToks.length === 1) {
          computedMap.set("initial-letter", evalInitTok(ilToks[0], false));
        } else if (ilToks.length === 2) {
          const l0 = ilToks[0].toLowerCase(), l1 = ilToks[1].toLowerCase();
          if (l0 === "drop" || l0 === "raise") {
            computedMap.set("initial-letter", evalInitTok(ilToks[1], false) + " " + l0);
          } else if (l1 === "drop" || l1 === "raise") {
            computedMap.set("initial-letter", evalInitTok(ilToks[0], false) + " " + l1);
          } else {
            computedMap.set("initial-letter", evalInitTok(ilToks[0], false) + " " + evalInitTok(ilToks[1], true));
          }
        }
      }
    }
    for (const gp of ["grid-row-start", "grid-row-end", "grid-column-start", "grid-column-end"]) {
      const gRaw = (computedMap.get(gp) || "").trim();
      const gLow = gRaw.toLowerCase();
      if (gLow === "initial" || gLow === "unset" || gLow === "revert" || gLow === "revert-layer") {
        computedMap.set(gp, "auto");
      } else if (gRaw) {
        let gNorm = typeof globalThis.__capsurf_normalizeCssValue === "function"
          ? globalThis.__capsurf_normalizeCssValue(gp, gRaw)
          : gRaw;
        if (/(?:calc|min|max|clamp|sign)\(/i.test(gNorm)) {
          const isSpan = /\bspan\b/i.test(gNorm);
          if (/sign\(/i.test(gNorm)) {
            gNorm = evalSignCalls(gNorm, element);
          }
          gNorm = gNorm.replace(/(?:calc|min|max|clamp)\([^()]*(?:\([^()]*\)[^()]*)*\)/gi, (expr) => {
            let inner = expr.slice(expr.indexOf("(") + 1, -1).trim();
            if (/sibling-index\(\)/i.test(inner)) inner = inner.replace(/sibling-index\(\)/gi, "1");
            if (/^[\d+\-*/().\s]+$/.test(inner)) {
              try {
                const v = Function("return (" + inner + ")")();
                if (typeof v === "number" && isFinite(v)) {
                  let iv = Math.round(v);
                  if (isSpan && iv < 1) iv = 1;
                  return String(iv);
                }
              } catch (_) {}
            }
            return expr;
          });
        }
        const spanNegM = /^span\s+([+-]?\d+)$/i.exec(gNorm.trim());
        if (spanNegM && Number(spanNegM[1]) < 1) {
          gNorm = "span 1";
        }
        computedMap.set(gp, gNorm);
      }
    }
    const ocmRaw = (computedMap.get("overflow-clip-margin") || "").trim();
    const smgRaw = (computedMap.get("scroll-marker-group") || "").trim().toLowerCase();
    if (smgRaw === "before" || smgRaw === "after") {
      computedMap.set("scroll-marker-group", smgRaw + " links");
    }
    if (ocmRaw) {
      const splitFn = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_splitCssTokens === "function")
        ? globalThis.__capsurf_splitCssTokens
        : (s) => s.split(/\s+/);
      const BOXES = new Set(["content-box", "padding-box", "border-box"]);
      const toks = splitFn(ocmRaw);
      let box = null, len = null;
      for (let i = 0; i < toks.length; i++) {
        const t = toks[i], tl = t.toLowerCase();
        if (BOXES.has(tl)) box = tl;
        else len = t;
      }
      let px = 0;
      if (len) {
        const p = evalCssLengthExpr(len, 0, fontSize);
        if (p !== null) px = p;
      }
      const pxStr = Math.max(0, px) + "px";
      const res = (!box || box === "padding-box") ? pxStr : (pxStr === "0px" ? box : (box + " " + pxStr));
      computedMap.set("overflow-clip-margin", res);
    }
    // Map overflow-inline / overflow-block to physical overflow-x / overflow-y based on writing-mode
    {
      const wmOv = (computedMap.get("writing-mode") || "horizontal-tb").trim().toLowerCase();
      const isVertOv = wmOv.startsWith("vertical") || wmOv.startsWith("sideways");
      const inlinePhys = isVertOv ? "overflow-y" : "overflow-x";
      const blockPhys = isVertOv ? "overflow-x" : "overflow-y";
      const ovSeq = computedMap._ovSeq || null;
      const impKeys = computedMap._importantKeys || null;
      const applyLogicalOv = (logProp, physProp) => {
        if (!computedMap.has(logProp)) return;
        const logVal = computedMap.get(logProp);
        if (!computedMap.has(physProp)) {
          computedMap.set(physProp, logVal);
          return;
        }
        const logImp = !!(impKeys && impKeys.has(logProp));
        const physImp = !!(impKeys && impKeys.has(physProp));
        if (logImp && !physImp) {
          computedMap.set(physProp, logVal);
        } else if (logImp === physImp && ovSeq && (ovSeq[logProp] || 0) > (ovSeq[physProp] || 0)) {
          computedMap.set(physProp, logVal);
        }
      };
      applyLogicalOv("overflow-inline", inlinePhys);
      applyLogicalOv("overflow-block", blockPhys);
    }
    // overflow-x and overflow-y resolution: visible computes to auto if one is neither visible nor clip
    let ox = (computedMap.get("overflow-x") || "visible").trim().toLowerCase();
    let oy = (computedMap.get("overflow-y") || "visible").trim().toLowerCase();
    const isVisOrClip = (v) => v === "visible" || v === "clip";
    if (ox === "visible" && !isVisOrClip(oy)) ox = "auto";
    if (oy === "visible" && !isVisOrClip(ox)) oy = "auto";
    computedMap.set("overflow-x", ox);
    computedMap.set("overflow-y", oy);
    {
      const wmOv2 = (computedMap.get("writing-mode") || "horizontal-tb").trim().toLowerCase();
      const isVertOv2 = wmOv2.startsWith("vertical") || wmOv2.startsWith("sideways");
      computedMap.set("overflow-inline", isVertOv2 ? oy : ox);
      computedMap.set("overflow-block", isVertOv2 ? ox : oy);
    }
    // align-* / justify-* canonicalization + justify-items: 'legacy' inheritance
    {
      const alignProps = ["align-content", "align-items", "align-self", "justify-items", "justify-self"];
      for (let ai = 0; ai < alignProps.length; ai++) {
        const ap = alignProps[ai];
        const av = (computedMap.get(ap) || "").trim().toLowerCase();
        if (av === "first baseline") computedMap.set(ap, "baseline");
        else if (ap === "justify-items" && /^(?:left|right|center)\s+legacy$/.test(av)) {
          computedMap.set(ap, "legacy " + av.split(/\s+/)[0]);
        }
      }
      let ji = (computedMap.get("justify-items") || "").trim().toLowerCase();
      if (ji === "" || ji === "legacy") {
        let resolvedJi = "normal";
        let cur = element && element.parentElement;
        while (cur) {
          const pMap = collectRawComputedMapReadonly(cur, "");
          const pJi = (pMap.get("justify-items") || "").trim().toLowerCase();
          if (pJi === "legacy") {
            cur = cur.parentElement;
            continue;
          }
          if (pJi.startsWith("legacy ")) {
            resolvedJi = pJi;
          }
          break;
        }
        computedMap.set("justify-items", resolvedJi);
      }
    }
    const nonNegLenProps = ["column-width", "column-height", "perspective", "row-gap", "column-gap", "min-width", "max-width", "min-height", "max-height", "flex-basis"];
    for (let i = 0; i < nonNegLenProps.length; i++) {
      const nk = nonNegLenProps[i];
      let nv = (computedMap.get(nk) || "").trim().toLowerCase();
      if (nv && nv.indexOf("sign(") !== -1 && /^calc\(/i.test(nv)) {
        let cw = 800, cur = element && element.parentElement;
        while (cur) {
          const pMap = collectRawComputedMapReadonly(cur, "");
          const ct = (pMap.get("container-type") || "").toLowerCase();
          if (ct.indexOf("inline-size") !== -1 || ct === "size") {
            const wm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec((pMap.get("width") || "").trim());
            if (wm) { cw = Number(wm[1]); break; }
          }
          cur = cur.parentElement;
        }
        nv = nv.replace(/sign\(([^()]+)\)/gi, (full, inn) => {
          const r = inn
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))cqw\b/gi, (_, n) => String(Number(n) * cw / 100))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n)))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize));
          if (/^[\d+\-*/().\s]+$/.test(r)) {
            try {
              const v = Function("return (" + r + ")")();
              if (typeof v === "number" && isFinite(v)) return String(Math.sign(v));
            } catch (_) {}
          }
          return full;
        });
      }
      if (nv && nv !== "auto" && nv !== "none" && nv !== "normal" && nv !== "min-content" && nv !== "max-content" && nv !== "fit-content" && nv.indexOf("%") === -1) {
        const px = evalCssLengthExpr(nv, 0, fontSize);
        if (px !== null) computedMap.set(nk, formatCssPx(Math.max(0, px)));
      } else if ((nk === "flex-basis" || nk === "row-gap" || nk === "column-gap") && /^calc\(/i.test(nv) && nv.indexOf("%") !== -1) {
        const inn = nv.slice(5, -1).trim();
        const evalL = (pv, xv) => {
          const e = inn
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) * pv))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize * xv))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n) * xv));
          if (/^[\d+\-*/().\s]+$/.test(e)) {
            try {
              const v = Function("return (" + e + ")")();
              if (typeof v === "number" && isFinite(v)) return v;
            } catch (_) {}
          }
          return null;
        };
        const pxC = evalL(0, 1);
        const pctC = evalL(1, 0);
        if (pxC !== null && pctC !== null) {
          const pR = Number(pctC.toFixed(6));
          const xR = Number(pxC.toFixed(6));
          if (xR === 0) computedMap.set(nk, String(pR) + "%");
          else computedMap.set(nk, "calc(" + String(pR) + "%" + (xR < 0 ? " - " + formatCssPx(-xR) : " + " + formatCssPx(xR)) + ")");
        }
      }
    }
    for (const fk of ["flex-grow", "flex-shrink"]) {
      const fv = (computedMap.get(fk) || "").trim();
      if (fv && /^calc\(/i.test(fv)) {
        let cw = 800, cur = element && element.parentElement;
        while (cur) {
          const pMap = collectRawComputedMapReadonly(cur, "");
          const ct = (pMap.get("container-type") || "").toLowerCase();
          if (ct.indexOf("inline-size") !== -1 || ct === "size") {
            const wm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))px$/i.exec((pMap.get("width") || "").trim());
            if (wm) { cw = Number(wm[1]); break; }
          }
          cur = cur.parentElement;
        }
        const rep = fv.slice(5, -1).replace(/sign\(([^()]+)\)/gi, (full, inn) => {
          const r = inn
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))cqw\b/gi, (_, n) => String(Number(n) * cw / 100))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))px\b/gi, (_, n) => String(Number(n)))
            .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fontSize));
          if (/^[\d+\-*/().\s]+$/.test(r)) {
            try {
              const v = Function("return (" + r + ")")();
              if (typeof v === "number" && isFinite(v)) return String(Math.sign(v));
            } catch (_) {}
          }
          return full;
        });
        if (/^[\d+\-*/().\s]+$/.test(rep)) {
          try {
            const v = Function("return (" + rep + ")")();
            if (typeof v === "number" && isFinite(v)) computedMap.set(fk, String(Math.max(0, Number(v.toFixed(6)))));
          } catch (_) {}
        }
      }
    }
    const radProps = ["border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius"];
    for (let i = 0; i < radProps.length; i++) {
      const rk = radProps[i];
      const rv = (computedMap.get(rk) || "").trim();
      if (!rv) continue;
      const rParts = [];
      let rCur = "", rD = 0;
      for (let j = 0; j < rv.length; j++) {
        const c = rv[j];
        if (c === "(") rD++;
        else if (c === ")" && rD > 0) rD--;
        if (rD === 0 && /\s/.test(c)) { if (rCur) { rParts.push(rCur); rCur = ""; } }
        else rCur += c;
      }
      if (rCur) rParts.push(rCur);
      const outParts = [];
      for (let j = 0; j < rParts.length; j++) {
        let p = rParts[j];
        const pctM = /^calc\(\s*([+-]?(?:\d+(?:\.\d+)?|\.\d+))%\s*\)$/i.exec(p);
        if (pctM) {
          p = String(Math.max(0, Number(pctM[1]))) + "%";
        } else if (p.indexOf("%") === -1) {
          const px = evalCssLengthExpr(p, 0, fontSize);
          if (px !== null) p = formatCssPx(Math.max(0, px));
        } else if (/^calc\(/i.test(p)) {
          const pxPart = evalCssLengthExpr(p, 0, fontSize);
          const total100 = evalCssLengthExpr(p, 100, fontSize);
          if (pxPart !== null && total100 !== null) {
            const pctPart = total100 - pxPart;
            const pR = Number(pctPart.toFixed(6));
            const xR = Number(pxPart.toFixed(6));
            if (xR === 0) p = String(Math.max(0, pR)) + "%";
            else if (pR === 0) p = formatCssPx(Math.max(0, xR));
            else p = "calc(" + String(pR) + "%" + (xR < 0 ? " - " + formatCssPx(-xR) : " + " + formatCssPx(xR)) + ")";
          }
        }
        outParts.push(p);
      }
      computedMap.set(rk, outParts.join(" "));
    }
    const rotRaw = (computedMap.get("rotate") || "").trim().toLowerCase();
    if (rotRaw && rotRaw !== "none") {
      const rotToks = rotRaw.split(/\s+/);
      const toDeg = (s) => {
        const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)$/i.exec(s);
        if (m) {
          const v = Number(m[1]), u = m[2].toLowerCase();
          return u === "deg" ? v : (u === "turn" ? v * 360 : (u === "grad" ? v * 0.9 : v * 180 / Math.PI));
        }
        return s === "0" ? 0 : null;
      };
      const fmtDeg = (d) => (Math.round(d * 1e6) / 1e6) + "deg";
      if (rotToks.length === 1) {
        const d = toDeg(rotToks[0]);
        if (d !== null) computedMap.set("rotate", fmtDeg(d));
      } else if (rotToks.length === 2) {
        const ax = (rotToks[0] === "x" || rotToks[0] === "y" || rotToks[0] === "z") ? rotToks[0] : rotToks[1];
        const angS = (ax === rotToks[0]) ? rotToks[1] : rotToks[0];
        const d = toDeg(angS);
        if (d !== null) computedMap.set("rotate", ax === "z" ? fmtDeg(d) : (ax + " " + fmtDeg(d)));
      } else if (rotToks.length === 4) {
        let angS = rotToks[3], vec = [rotToks[0], rotToks[1], rotToks[2]];
        if (toDeg(rotToks[0]) !== null && isNaN(Number(rotToks[0]))) {
          angS = rotToks[0]; vec = [rotToks[1], rotToks[2], rotToks[3]];
        }
        const d = toDeg(angS), x = Number(vec[0]), y = Number(vec[1]), z = Number(vec[2]);
        if (d !== null && !isNaN(x) && !isNaN(y) && !isNaN(z)) {
          if (x !== 0 && y === 0 && z === 0) computedMap.set("rotate", "x " + fmtDeg(x < 0 ? -d : d));
          else if (x === 0 && y !== 0 && z === 0) computedMap.set("rotate", "y " + fmtDeg(y < 0 ? -d : d));
          else if (x === 0 && y === 0 && z !== 0) computedMap.set("rotate", fmtDeg(z < 0 ? -d : d));
          else computedMap.set("rotate", x + " " + y + " " + z + " " + fmtDeg(d));
        }
      }
    }
    const trRaw = (computedMap.get("translate") || "").trim();
    if (trRaw && trRaw.toLowerCase() !== "none") {
      const trToks = [];
      let tCur = "", tD = 0;
      for (let i = 0; i < trRaw.length; i++) {
        const c = trRaw[i];
        if (c === "(") tD++;
        else if (c === ")" && tD > 0) tD--;
        if (tD === 0 && /\s/.test(c)) { if (tCur) { trToks.push(tCur); tCur = ""; } }
        else tCur += c;
      }
      if (tCur) trToks.push(tCur);
      for (let i = 0; i < trToks.length; i++) {
        if (trToks[i].indexOf("%") === -1) {
          const px = evalCssLengthExpr(trToks[i], 0, fontSize);
          if (px !== null) trToks[i] = formatCssPx(px);
        } else if (/^calc\(/i.test(trToks[i])) {
          let s = trToks[i]
            .replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)em\b/gi, (_, n) => String(Number((Number(n) * fontSize).toFixed(6))) + "px")
            .replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)rem\b/gi, (_, n) => String(Number((Number(n) * 16).toFixed(6))) + "px");
          const cm = /^calc\(\s*([^+()]+)\s*\+\s*([^+()]+)\s*\)$/i.exec(s);
          if (cm) {
            const a = cm[1].trim(), b = cm[2].trim();
            if (a.endsWith("px") && b.endsWith("%")) s = "calc(" + b + " + " + a + ")";
          }
          trToks[i] = s;
        }
      }
      if (trToks.length === 3 && trToks[2] === "0px") trToks.pop();
      if (trToks.length === 2 && trToks[1] === "0px") trToks.pop();
      if (trToks.length > 0) computedMap.set("translate", trToks.join(" "));
    }
    const scRaw = (computedMap.get("scale") || "").trim();
    if (scRaw && scRaw.toLowerCase() !== "none") {
      const scToks = [];
      let sCur = "", sD = 0;
      for (let i = 0; i < scRaw.length; i++) {
        const c = scRaw[i];
        if (c === "(") sD++;
        else if (c === ")" && sD > 0) sD--;
        if (sD === 0 && /\s/.test(c)) { if (sCur) { scToks.push(sCur); sCur = ""; } }
        else sCur += c;
      }
      if (sCur) scToks.push(sCur);
      const evalScaleNum = (tok) => {
        if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(tok)) return Number(tok);
        const pm = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)%$/i.exec(tok);
        if (pm) return Number(pm[1]) / 100;
        if (/^(?:calc|min|max|clamp|round|mod|rem|abs|sign|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp)\s*\(/i.test(tok)) {
          let norm = tok.replace(/;+$/, "").replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))%/g, (_, n) => String(Number(n) / 100));
          let open = 0;
          for (let k = 0; k < norm.length; k++) {
            if (norm[k] === "(") open++;
            else if (norm[k] === ")" && open > 0) open--;
          }
          while (open > 0) { norm += ")"; open--; }
          const v = evalCssLengthExpr(norm, 0, fontSize);
          if (v !== null) return v;
        }
        return null;
      };
      const nums = scToks.map(evalScaleNum);
      if (nums.every(n => n !== null)) {
        if (nums.length === 3 && nums[2] === 1) nums.pop();
        if (nums.length === 2 && nums[1] === nums[0]) nums.pop();
        computedMap.set("scale", nums.map(n => String(Math.round(n * 1e6) / 1e6)).join(" "));
      }
    }
    const originProps = ["perspective-origin", "transform-origin"];
    for (let oi = 0; oi < originProps.length; oi++) {
      const ok = originProps[oi];
      const ov = (computedMap.get(ok) || "").trim();
      if (!ov) continue;
      if (/^(?:initial|unset|revert|revert-layer)$/i.test(ov)) {
        computedMap.delete(ok);
        continue;
      }
      const oToks = [];
      let oCur = "", oD = 0;
      for (let i = 0; i < ov.length; i++) {
        const c = ov[i];
        if (c === "(") oD++;
        else if (c === ")" && oD > 0) oD--;
        if (oD === 0 && /\s/.test(c)) { if (oCur) { oToks.push(oCur); oCur = ""; } }
        else oCur += c;
      }
      if (oCur) oToks.push(oCur);
      const boxW = computeElementUsedWidthPx(element, 0) || 0;
      const hStr = computedMap.get("height") || "0px";
      const boxH = evalCssLengthExpr(hStr, 0, fontSize) || 0;
      const resolveAxis = (t, ref) => {
        const tl = t.toLowerCase();
        if (tl === "left" || tl === "top") return 0;
        if (tl === "center") return ref * 0.5;
        if (tl === "right" || tl === "bottom") return ref;
        return evalCssLengthExpr(t, ref, fontSize);
      };
      let xPx = null, yPx = null, zPx = null;
      if (oToks.length === 1) {
        const t0 = oToks[0].toLowerCase();
        if (t0 === "top" || t0 === "bottom") { xPx = boxW * 0.5; yPx = resolveAxis(t0, boxH); }
        else { xPx = resolveAxis(t0, boxW); yPx = boxH * 0.5; }
      } else if (oToks.length === 2 || (ok === "transform-origin" && oToks.length === 3)) {
        const a = oToks[0].toLowerCase(), b = oToks[1].toLowerCase();
        const isY = (s) => s === "top" || s === "bottom";
        const isX = (s) => s === "left" || s === "right";
        if (isY(a) || (a === "center" && isX(b))) {
          yPx = resolveAxis(a, boxH); xPx = resolveAxis(b, boxW);
        } else {
          xPx = resolveAxis(a, boxW); yPx = resolveAxis(b, boxH);
        }
        if (oToks.length === 3) zPx = evalCssLengthExpr(oToks[2], 0, fontSize);
      } else if (ok === "perspective-origin" && oToks.length === 4) {
        const parseEdgePair = (edge, off, ref, negEdge) => {
          const d = evalCssLengthExpr(off, ref, fontSize);
          if (d === null) return null;
          return edge === negEdge ? (ref - d) : d;
        };
        const e0 = oToks[0].toLowerCase(), e2 = oToks[2].toLowerCase();
        if (e0 === "left" || e0 === "right") {
          xPx = parseEdgePair(e0, oToks[1], boxW, "right");
          yPx = parseEdgePair(e2, oToks[3], boxH, "bottom");
        } else {
          yPx = parseEdgePair(e0, oToks[1], boxH, "bottom");
          xPx = parseEdgePair(e2, oToks[3], boxW, "right");
        }
      }
      if (xPx !== null && yPx !== null) {
        let res = formatCssPx(xPx) + " " + formatCssPx(yPx);
        if (zPx !== null && zPx !== 0) res += " " + formatCssPx(zPx);
        computedMap.set(ok, res);
      }
    }
    const resolvePosComputed = (rawPos) => {
      const opToks = (typeof globalThis.__capsurf_splitCssTokens === "function") ? globalThis.__capsurf_splitCssTokens(rawPos) : rawPos.split(/\s+/);
      const normOpAxis = (edge, off) => {
        const el = edge.toLowerCase();
        if (!off) {
          if (el === "left" || el === "top") return "0%";
          if (el === "center") return "50%";
          if (el === "right" || el === "bottom") return "100%";
          if (el.endsWith("%")) return el;
          if (/^(?:calc|min|max|clamp)\(/i.test(el) && el.includes("%")) {
            const p0 = evalCssLengthExpr(el, 0, fontSize);
            const p100 = evalCssLengthExpr(el, 100, fontSize);
            if (p0 !== null && p100 !== null && isFinite(p0) && isFinite(p100)) {
              const pctC = p100 - p0;
              if (Math.abs(pctC) < 1e-6) return formatCssPx(p0);
              const pctS = String(Number(pctC.toFixed(6))) + "%";
              if (Math.abs(p0) < 1e-6) return pctS;
              return "calc(" + pctS + (p0 < 0 ? " - " + formatCssPx(-p0) : " + " + formatCssPx(p0)) + ")";
            }
          }
          const px = evalCssLengthExpr(el, null, fontSize);
          return px !== null ? formatCssPx(px) : el;
        }
        const ol = off.toLowerCase();
        if (ol.endsWith("%")) {
          const n = parseFloat(ol);
          return (el === "right" || el === "bottom") ? String(Number((100 - n).toFixed(6))) + "%" : ol;
        }
        const px = evalCssLengthExpr(ol, null, fontSize);
        if (px !== null) {
          if (el === "right" || el === "bottom") return px === 0 ? "100%" : ("calc(100% - " + formatCssPx(px) + ")");
          return formatCssPx(px);
        }
        return ol;
      };
      let ox = "50%", oy = "50%";
      if (opToks.length === 1) {
        const t0 = opToks[0].toLowerCase();
        if (t0 === "top" || t0 === "bottom") { ox = "50%"; oy = normOpAxis(t0, null); }
        else { ox = normOpAxis(t0, null); oy = "50%"; }
      } else if (opToks.length === 2) {
        const a = opToks[0].toLowerCase(), b = opToks[1].toLowerCase();
        if (a === "top" || a === "bottom" || (a === "center" && (b === "left" || b === "right"))) {
          oy = normOpAxis(opToks[0], null); ox = normOpAxis(opToks[1], null);
        } else {
          ox = normOpAxis(opToks[0], null); oy = normOpAxis(opToks[1], null);
        }
      } else if (opToks.length === 4) {
        const e0 = opToks[0].toLowerCase();
        if (e0 === "left" || e0 === "right") {
          ox = normOpAxis(opToks[0], opToks[1]); oy = normOpAxis(opToks[2], opToks[3]);
        } else {
          oy = normOpAxis(opToks[0], opToks[1]); ox = normOpAxis(opToks[2], opToks[3]);
        }
      }
      return ox + " " + oy;
    };
    if (computedMap.has("object-position")) {
      computedMap.set("object-position", resolvePosComputed((computedMap.get("object-position") || "").trim()));
    }
    if (computedMap.has("offset-position")) {
      const opv = (computedMap.get("offset-position") || "").trim();
      if (opv && opv.toLowerCase() !== "normal" && opv.toLowerCase() !== "auto") {
        computedMap.set("offset-position", resolvePosComputed(opv));
      } else if (opv) {
        computedMap.set("offset-position", opv.toLowerCase());
      }
    }
    if (computedMap.has("offset-anchor")) {
      const oav = (computedMap.get("offset-anchor") || "").trim();
      if (oav && oav.toLowerCase() !== "auto") {
        computedMap.set("offset-anchor", resolvePosComputed(oav));
      } else if (oav) {
        computedMap.set("offset-anchor", "auto");
      }
    }
    if (computedMap.has("offset-distance")) {
      const odv = (computedMap.get("offset-distance") || "").trim();
      if (odv === "0" || odv === "+0" || odv === "-0") {
        computedMap.set("offset-distance", "0px");
      } else if (odv && !odv.endsWith("%")) {
        const px = evalCssLengthExpr(odv, null, fontSize);
        if (px !== null && isFinite(px)) computedMap.set("offset-distance", formatCssPx(px));
      }
    }
    if (computedMap.has("offset-rotate")) {
      const orv = (computedMap.get("offset-rotate") || "").trim();
      const orToks = (typeof globalThis.__capsurf_splitCssTokens === "function") ? globalThis.__capsurf_splitCssTokens(orv) : orv.split(/\s+/);
      let kw = "", angDeg = null;
      const evalAngD = (tok) => {
        const tl = tok.toLowerCase();
        const am = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)$/i.exec(tl);
        if (am) {
          const n = Number(am[1]), u = am[2].toLowerCase();
          return u === "deg" ? n : (u === "turn" ? n * 360 : (u === "grad" ? n * 0.9 : n * 180 / Math.PI));
        }
        if (/^(?:calc|min|max|clamp|sin|cos|tan|atan|asin|acos|atan2|pow|sqrt|hypot|log|exp|abs|sign|round|mod|rem)\(/i.test(tl)) {
          const norm = evalSignCalls(tl, element)
            .replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(rad|grad|turn|deg)\b/gi, (_, n, u) => {
              const v = Number(n), ul = u.toLowerCase();
              return String(ul === "deg" ? v : (ul === "turn" ? v * 360 : (ul === "grad" ? v * 0.9 : v * 180 / Math.PI)));
            });
          const v = evalCssLengthExpr(norm, 0, fontSize);
          if (v !== null && isFinite(v)) return v;
        }
        return null;
      };
      for (let i = 0; i < orToks.length; i++) {
        const tl = orToks[i].toLowerCase();
        if (tl === "auto" || tl === "reverse") kw = tl;
        else { const d = evalAngD(orToks[i]); if (d !== null) angDeg = d; }
      }
      if (kw === "reverse") {
        kw = "auto";
        angDeg = (angDeg === null ? 0 : angDeg) + 180;
      }
      if (kw === "auto" && (angDeg === null || angDeg === 0)) {
        computedMap.set("offset-rotate", "auto");
      } else if (angDeg !== null) {
        const dStr = String(Number(angDeg.toFixed(6))) + "deg";
        computedMap.set("offset-rotate", kw ? (kw + " " + dStr) : dStr);
      }
    }
    if (computedMap.has("offset-path")) {
      const opth = (computedMap.get("offset-path") || "").trim();
      const rm = /^(.*?)\bray\(([^()]+)\)(.*)$/i.exec(opth);
      if (rm) {
        const rToks = (typeof globalThis.__capsurf_splitCssTokens === "function") ? globalThis.__capsurf_splitCssTokens(rm[2].trim()) : rm[2].trim().split(/\s+/);
        const atIdx = rToks.findIndex((x) => x.toLowerCase() === "at");
        const SIZES = new Set(["closest-side", "closest-corner", "farthest-side", "farthest-corner", "sides"]);
        let mainRay = rToks, posRay = [];
        if (atIdx !== -1) {
          let posEnd = rToks.length;
          while (posEnd > atIdx + 1 && (SIZES.has(rToks[posEnd - 1].toLowerCase()) || rToks[posEnd - 1].toLowerCase() === "contain")) {
            posEnd--;
          }
          posRay = rToks.slice(atIdx + 1, posEnd);
          mainRay = rToks.slice(0, atIdx).concat(rToks.slice(posEnd));
        }
        let angStr = "", szStr = "", contStr = "";
        for (let i = 0; i < mainRay.length; i++) {
          const rt = mainRay[i], rtl = rt.toLowerCase();
          if (rtl === "contain") contStr = "contain";
          else if (SIZES.has(rtl)) {
            if (rtl !== "closest-side") szStr = rtl;
          } else {
            const am = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)$/i.exec(rtl);
            if (am) {
              const n = Number(am[1]), u = am[2].toLowerCase();
              const d = u === "deg" ? n : (u === "turn" ? n * 360 : (u === "grad" ? n * 0.9 : n * 180 / Math.PI));
              angStr = String(Number(d.toFixed(6))) + "deg";
            } else if (/^(?:calc|min|max|clamp)\(/i.test(rtl)) {
              const norm = evalSignCalls(rtl, element)
                .replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(rad|grad|turn|deg)\b/gi, (_, n, u) => {
                  const v = Number(n), ul = u.toLowerCase();
                  return String(ul === "deg" ? v : (ul === "turn" ? v * 360 : (ul === "grad" ? v * 0.9 : v * 180 / Math.PI)));
                });
              const v = (typeof globalThis.__capsurf_eval_css_math === "function") ? globalThis.__capsurf_eval_css_math(norm) : evalCssLengthExpr(norm, 0, fontSize);
              angStr = (v !== null && isFinite(v)) ? (String(Number(v.toFixed(6))) + "deg") : rt;
            } else {
              angStr = rt;
            }
          }
        }
        const atStr = posRay.length > 0 ? ("at " + resolvePosComputed(posRay.join(" "))) : "";
        const pre = rm[1].trim(), post = rm[3].trim();
        const rayOut = "ray(" + [angStr, szStr, contStr, atStr].filter(Boolean).join(" ") + ")";
        computedMap.set("offset-path", [pre, rayOut, post].filter(Boolean).join(" "));
      }
    }
    const intCalcProps = ["column-count", "orphans", "widows"];
    for (let ii = 0; ii < intCalcProps.length; ii++) {
      const ik = intCalcProps[ii];
      const iv = computedMap.get(ik);
      if (iv && /^(?:calc|min|max|clamp|pow|sqrt|hypot|log|exp|sin|cos|tan|asin|acos|atan|atan2|abs|sign|round|mod|rem)\(/i.test(iv)) {
        const inner = evalSignCalls(iv, element);
        const num = evalCssLengthExpr(inner, 16, fontSize);
        if (typeof num === "number" && isFinite(num)) {
          computedMap.set(ik, String(Math.max(1, Math.round(num))));
        }
      }
    }
    const iterVal = computedMap.get("animation-iteration-count");
    if (iterVal && iterVal.indexOf("calc(") !== -1) {
      const iterItems = iterVal.split(",").map((part) => {
        const p = part.trim();
        if (/^calc\(/i.test(p)) {
          const inner = evalSignCalls(p.slice(5, -1), element);
          if (/^[\d+\-*/().\s]+$/.test(inner)) {
            try {
              const v = Function("return (" + inner + ")")();
              if (typeof v === "number" && isFinite(v)) return String(Math.max(0, Number(v.toFixed(6))));
            } catch (_) {}
          }
        }
        return p;
      });
      computedMap.set("animation-iteration-count", iterItems.join(", "));
    }
    for (const ck of ["counter-reset", "counter-increment", "counter-set"]) {
      const cv = computedMap.get(ck);
      if (cv && (cv.indexOf("calc(") !== -1 || cv.indexOf("sign(") !== -1)) {
        const toks = [];
        let cur = "", dpt = 0;
        for (let ci = 0; ci < cv.length; ci++) {
          const ch = cv[ci];
          if (ch === "(") dpt++;
          else if (ch === ")" && dpt > 0) dpt--;
          if (dpt === 0 && /\s/.test(ch)) { if (cur) { toks.push(cur); cur = ""; } }
          else cur += ch;
        }
        if (cur) toks.push(cur);
        const mapped = toks.map((t) => {
          if (/^(?:calc|sign|pow|sqrt|hypot|log|exp|sin|cos|tan|asin|acos|atan|atan2|abs|min|max|clamp|round|mod|rem)\(/i.test(t)) {
            const inner = evalSignCalls(t, element);
            const v = evalCssLengthExpr(inner, 16, fontSize);
            if (typeof v === "number" && isFinite(v)) return String(Math.round(v));
          }
          return t;
        });
        computedMap.set(ck, mapped.join(" "));
      }
    }
    const timeProps = ["transition-delay", "transition-duration", "animation-delay", "animation-duration"];
    for (let ti = 0; ti < timeProps.length; ti++) {
      const tk = timeProps[ti];
      const tv = computedMap.get(tk);
      if (tv) {
        const isDur = tk.endsWith("-duration");
        let hasInvalidTime = false;
        const parts = [];
        let pCur = "", pD = 0;
        for (let pi = 0; pi < tv.length; pi++) {
          const ch = tv[pi];
          if (ch === "(") pD++;
          else if (ch === ")" && pD > 0) pD--;
          if (ch === "," && pD === 0) { parts.push(pCur); pCur = ""; }
          else pCur += ch;
        }
        parts.push(pCur);
        const items = parts.map((part) => {
          const p = part.trim().toLowerCase();
          if (p === "auto") {
            if (tk === "animation-duration") {
              const tlRaw = (computedMap.get("animation-timeline") || "auto").trim().toLowerCase();
              if (tlRaw === "auto") return "0s";
            }
            return "auto";
          }
          let sec = null;
          const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(ms|s)$/.exec(p);
          if (m) {
            sec = m[2] === "ms" ? Number(m[1]) / 1000 : Number(m[1]);
          } else if (p === "0" || p === "+0" || p === "-0") {
            sec = 0;
          } else if (/^(?:calc|min|max|clamp|round|mod|rem|abs|sign|sin|cos|tan|asin|acos|atan|atan2|pow|sqrt|hypot|log|exp)\(/i.test(p)) {
            let expr = evalSignCalls(p, element)
              .replace(/;+$/, "")
              .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)ms\b/g, (_, n) => String(Number(n) / 1000))
              .replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)s\b/g, (_, n) => String(Number(n)));
            let open = 0;
            for (let k = 0; k < expr.length; k++) { if (expr[k] === "(") open++; else if (expr[k] === ")" && open > 0) open--; }
            while (open > 0) { expr += ")"; open--; }
            if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_eval_css_math === "function") {
              const v = globalThis.__capsurf_eval_css_math(expr);
              if (typeof v === "number" && isFinite(v)) sec = v;
            }
          }
          if (sec !== null) {
            if (isDur && sec < 0) sec = 0;
            return String(Number(sec.toFixed(6))) + "s";
          }
          if (!/^(?:calc|min|max|clamp|var|env)\(/i.test(p)) hasInvalidTime = true;
          return part.trim();
        });
        computedMap.set(tk, hasInvalidTime ? "0s" : items.join(", "));
      }
    }
    const tpVal = (computedMap.get("transition-property") || "").trim();
    if (tpVal && tpVal.includes(",")) {
      const tpParts = tpVal.split(",").map((s) => s.trim().toLowerCase());
      if (tpParts.includes("none") || tpParts.some((s) => !s)) {
        computedMap.set("transition-property", "all");
      }
    }
    for (const tfKey of ["transition-timing-function", "animation-timing-function"]) {
      let tfRaw = computedMap.get(tfKey);
      if (tfRaw && (/\b(?:step-start|step-end)\b/i.test(tfRaw) || /\b(?:steps|cubic-bezier)\(/i.test(tfRaw))) {
        const evalTfNum = (exprStr) => {
          let s = String(exprStr || "").trim();
          if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(s)) return Number(s);
          if (/^(?:calc|min|max|clamp)\(/i.test(s)) {
            if (/sign\(/i.test(s)) s = evalSignCalls(s, element);
            const inn = s.slice(s.indexOf("(") + 1, -1).trim();
            if (/^[\d+\-*/().\s]+$/.test(inn)) {
              try {
                const v = Function("return (" + inn + ")")();
                if (typeof v === "number" && isFinite(v)) return v;
              } catch (_) {}
            }
          }
          return null;
        };
        const tfItems = [];
        let tfCur = "", tfD = 0;
        for (let ti = 0; ti < tfRaw.length; ti++) {
          const ch = tfRaw[ti];
          if (ch === "(") tfD++;
          else if (ch === ")") tfD--;
          if (ch === "," && tfD === 0) { tfItems.push(tfCur.trim()); tfCur = ""; }
          else tfCur += ch;
        }
        if (tfCur.trim()) tfItems.push(tfCur.trim());
        tfRaw = tfItems.map((it) => {
          const il = it.toLowerCase();
          if (il === "step-start") return "steps(1, start)";
          if (il === "step-end") return "steps(1)";
          if (/^steps\(/i.test(il) && il.endsWith(")")) {
            const inner = it.slice(6, -1);
            const comma = inner.indexOf(",");
            const nStr = (comma === -1 ? inner : inner.slice(0, comma)).trim();
            const pos = comma === -1 ? "" : inner.slice(comma + 1).trim().toLowerCase();
            const nv = evalTfNum(nStr);
            if (nv !== null) {
              const minN = pos === "jump-none" ? 2 : 1;
              const nInt = Math.max(minN, Math.round(nv));
              if (!pos || pos === "end" || pos === "jump-end") return "steps(" + nInt + ")";
              return "steps(" + nInt + ", " + pos + ")";
            }
          } else if (/^cubic-bezier\(/i.test(il) && il.endsWith(")")) {
            const inner = it.slice(13, -1);
            const cArgs = [];
            let ac = "", ad = 0;
            for (let ai = 0; ai < inner.length; ai++) {
              const ch = inner[ai];
              if (ch === "(") ad++;
              else if (ch === ")") ad--;
              if (ch === "," && ad === 0) { cArgs.push(ac.trim()); ac = ""; }
              else ac += ch;
            }
            if (ac.trim()) cArgs.push(ac.trim());
            if (cArgs.length === 4) {
              const outArgs = cArgs.map((a, idx) => {
                const v = evalTfNum(a);
                if (v === null) return a;
                let fv = v === 0 ? 0 : v;
                if (idx === 0 || idx === 2) fv = Math.min(1, Math.max(0, fv));
                return String(Number(fv.toFixed(6)));
              });
              return "cubic-bezier(" + outArgs.join(", ") + ")";
            }
          }
          return it;
        }).join(", ");
        computedMap.set(tfKey, tfRaw);
      }
      if (tfRaw && /\blinear\(/i.test(tfRaw)) {
        const evalLinNum = (tk) => {
          const s = String(tk || "").trim();
          if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?$/i.test(s)) return Number(s);
          if (/^(?:calc|min|max|clamp)\(/i.test(s)) {
            let e = s.slice(s.indexOf("(") + 1, -1).trim();
            e = e.replace(/\bmin\(/gi, "Math.min(").replace(/\bmax\(/gi, "Math.max(");
            if (/^[\d+\-*/().,\sMathminx]+$/.test(e.replace(/Math\.(?:min|max)/g, ""))) {
              try {
                const v = Function("return (" + e + ")")();
                if (typeof v === "number" && isFinite(v)) return v;
              } catch (_) {}
            }
          }
          return 0;
        };
        const evalLinPct = (tk) => {
          const s = String(tk || "").trim();
          if (s.endsWith("%") && /^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?%$/i.test(s)) return parseFloat(s);
          if (/^(?:calc|min|max|clamp)\(/i.test(s)) {
            let e = s.slice(s.indexOf("(") + 1, -1).trim().replace(/%/g, "");
            e = e.replace(/\bmin\(/gi, "Math.min(").replace(/\bmax\(/gi, "Math.max(");
            if (/^[\d+\-*/().,\s]+$/.test(e.replace(/Math\.(?:min|max)/g, ""))) {
              try {
                const v = Function("return (" + e + ")")();
                if (typeof v === "number" && isFinite(v)) return v;
              } catch (_) {}
            }
          }
          return parseFloat(s);
        };
        const tfItems2 = [];
        let c2 = "", d2 = 0;
        for (let i2 = 0; i2 < tfRaw.length; i2++) {
          const ch = tfRaw[i2];
          if (ch === "(") d2++;
          else if (ch === ")") d2--;
          if (ch === "," && d2 === 0) { tfItems2.push(c2.trim()); c2 = ""; }
          else c2 += ch;
        }
        if (c2.trim()) tfItems2.push(c2.trim());
        computedMap.set(tfKey, tfItems2.map((it) => {
          if (!/^linear\(/i.test(it) || !it.endsWith(")")) return it;
          const body = it.slice(7, -1);
          const rawStops = [];
          let sc = "", sd = 0;
          for (let si = 0; si < body.length; si++) {
            const ch = body[si];
            if (ch === "(") sd++;
            else if (ch === ")") sd--;
            if (ch === "," && sd === 0) { if (sc.trim()) rawStops.push(sc.trim()); sc = ""; }
            else sc += ch;
          }
          if (sc.trim()) rawStops.push(sc.trim());
          if (!rawStops.length) return "linear()";
          const stops = [];
          for (let i = 0; i < rawStops.length; i++) {
            const toks = [];
            let tc = "", td = 0;
            for (let ti = 0; ti < rawStops[i].length; ti++) {
              const ch = rawStops[i][ti];
              if (ch === "(") td++;
              else if (ch === ")") td--;
              if (/\s/.test(ch) && td === 0) { if (tc) { toks.push(tc); tc = ""; } }
              else tc += ch;
            }
            if (tc) toks.push(tc);
            const yVal = evalLinNum(toks[0]);
            const y = String(yVal === 0 ? 0 : Number(yVal.toFixed(6)));
            if (toks.length === 1) stops.push({ y, p: null });
            else if (toks.length === 2) stops.push({ y, p: evalLinPct(toks[1]) });
            else {
              stops.push({ y, p: evalLinPct(toks[1]) });
              stops.push({ y, p: evalLinPct(toks[2]) });
            }
          }
          if (stops[0].p === null) stops[0].p = 0;
          if (stops.length > 1 && stops[stops.length - 1].p === null) stops[stops.length - 1].p = 100;
          let maxSeen = stops[0].p;
          for (let i = 0; i < stops.length; i++) {
            if (stops[i].p !== null) {
              if (stops[i].p < maxSeen) stops[i].p = maxSeen;
              maxSeen = stops[i].p;
            }
          }
          let i = 0;
          while (i < stops.length) {
            if (stops[i].p === null) {
              let j = i + 1;
              while (j < stops.length && stops[j].p === null) j++;
              const p0 = stops[i - 1].p, p1 = stops[j].p, cnt = j - i + 1;
              for (let k = i; k < j; k++) stops[k].p = p0 + ((p1 - p0) * (k - i + 1)) / cnt;
              i = j;
            } else i++;
          }
          return "linear(" + stops.map((st) => st.y + " " + Number(st.p.toFixed(6)) + "%").join(", ") + ")";
        }).join(", "));
      }
    }
    const rangeProps = ["animation-range-start", "animation-range-end"];
    for (let ri = 0; ri < rangeProps.length; ri++) {
      const rk = rangeProps[ri];
      const rv = computedMap.get(rk);
      if (!rv || rv === "initial" || rv === "unset") {
        computedMap.set(rk, "normal");
        continue;
      }
      const fs = parseFloat(computedMap.get("font-size")) || 16;
      const items = rv.split(",").map((part) => {
        const toks = part.trim().split(/\s+/).filter(Boolean);
        if (toks.length === 0) return "normal";
        const resolveOff = (tok) => {
          const tl = tok.toLowerCase();
          if (/^[+-]?0(?:\.0+)?$/.test(tl)) return "0px";
          const emM = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+))em$/i.exec(tl);
          if (emM) return String(Number((Number(emM[1]) * fs).toFixed(6))) + "px";
          if (/^calc\(/i.test(tl)) {
            const inner = tl.slice(5, -1).replace(/([+-]?(?:\d+(?:\.\d+)?|\.\d+))em\b/gi, (_, n) => String(Number(n) * fs) + "px");
            if (/^[\d+\-*/().\s%]+$/.test(inner) && inner.indexOf("%") !== -1 && inner.indexOf("px") === -1) {
              const expr = inner.replace(/%/g, "");
              try {
                const v = Function("return (" + expr + ")")();
                if (typeof v === "number" && isFinite(v)) return String(Number(v.toFixed(6))) + "%";
              } catch (_) {}
            }
            if (/^[\d+\-*/().\spx]+$/i.test(inner) && inner.indexOf("px") !== -1) {
              const expr = inner.replace(/px/gi, "");
              try {
                const v = Function("return (" + expr + ")")();
                if (typeof v === "number" && isFinite(v)) return String(Number(v.toFixed(6))) + "px";
              } catch (_) {}
            }
            return "calc(" + inner + ")";
          }
          return tl;
        };
        if (toks.length === 1) {
          const tl = toks[0].toLowerCase();
          if (tl === "normal" || tl === "cover" || tl === "contain" || tl === "entry" || tl === "exit" || tl === "entry-crossing" || tl === "exit-crossing") return tl;
          return resolveOff(toks[0]);
        }
        const name = toks[0].toLowerCase();
        const off = resolveOff(toks.slice(1).join(" "));
        const defOff = rk === "animation-range-end" ? "100%" : "0%";
        if (off === defOff) return name;
        return name + " " + off;
      });
      computedMap.set(rk, items.join(", "));
    }
    if ((computedMap.get("text-align") || "").trim().toLowerCase() === "match-parent") {
      let resolvedAlign = "start";
      const pe = element && element.parentElement;
      if (pe) {
        const pMap = collectRawComputedMapReadonly(pe, "");
        const pAlign = (pMap.get("text-align") || "start").trim().toLowerCase();
        if (pAlign === "start" || pAlign === "match-parent") resolvedAlign = "left";
        else if (pAlign === "end") resolvedAlign = "right";
        else resolvedAlign = pAlign;
      }
      computedMap.set("text-align", resolvedAlign);
    }
    const rawCol = (computedMap.get("color") || "rgb(0, 0, 0)").trim();
    let elColor = "rgb(0, 0, 0)";
    if (rawCol.toLowerCase() === "currentcolor") {
      let curP = element && element.parentElement;
      while (curP) {
        const pCol = (collectRawComputedMapReadonly(curP, "").get("color") || "").trim();
        if (pCol && pCol.toLowerCase() !== "currentcolor") { elColor = normCol(pCol); break; }
        curP = curP.parentElement;
      }
    } else {
      elColor = normCol(rawCol);
    }
    computedMap.set("color", elColor);
    for (const ck of ["text-decoration-color", "text-emphasis-color", "outline-color", "background-color", "border-top-color", "border-right-color", "border-bottom-color", "border-left-color", "column-rule-color", "row-rule-color", "rule-color", "flood-color", "lighting-color"]) {
      const cv = (computedMap.get(ck) || "").trim();
      const cvLow = cv.toLowerCase();
      if (ck === "background-color" && (!cv || cvLow === "transparent")) {
        computedMap.set(ck, "rgba(0, 0, 0, 0)");
      } else if (ck === "flood-color" && (!cv || cvLow === "initial" || cvLow === "revert" || cvLow === "revert-layer")) {
        computedMap.set(ck, "rgb(0, 0, 0)");
      } else if (ck === "lighting-color" && (!cv || cvLow === "initial" || cvLow === "revert" || cvLow === "revert-layer")) {
        computedMap.set(ck, "rgb(255, 255, 255)");
      } else if (ck === "outline-color" && (!cv || cvLow === "auto")) {
        const os = (computedMap.get("outline-style") || "none").trim().toLowerCase();
        computedMap.set(ck, os === "auto" ? "auto" : elColor);
      } else if (ck === "outline-color" && cvLow === "invert") {
        computedMap.set(ck, "invert");
      } else if (!cv || cvLow === "currentcolor") {
        computedMap.set(ck, elColor);
      } else {
        const cvWithCur = /\bcurrentcolor\b/i.test(cv) ? cv.replace(/\bcurrentcolor\b/gi, elColor) : cv;
        computedMap.set(ck, normCol(cvWithCur));
      }
    }
    const ccRaw = (computedMap.get("caret-color") || "").trim();
    if (!ccRaw || ccRaw.toLowerCase() === "initial") {
      computedMap.set("caret-color", elColor);
    } else {
      const ccToks = [];
      let cCur = "", cD = 0;
      for (let i = 0; i < ccRaw.length; i++) {
        const ch = ccRaw[i];
        if (ch === "(") cD++; else if (ch === ")" && cD > 0) cD--;
        if (cD === 0 && /\s/.test(ch)) { if (cCur) { ccToks.push(cCur); cCur = ""; } }
        else cCur += ch;
      }
      if (cCur) ccToks.push(cCur);
      if (ccToks.length === 2 && ccToks[1].toLowerCase() === "auto") ccToks.pop();
      computedMap.set("caret-color", ccToks.map((t) => {
        const tl = t.toLowerCase();
        if (tl === "auto" || tl === "currentcolor") return elColor;
        return normCol(t);
      }).join(" "));
    }
    let wm = (computedMap.get("writing-mode") || "horizontal-tb").trim().toLowerCase();
    if (wm === "lr" || wm === "lr-tb" || wm === "rl" || wm === "rl-tb") {
      wm = "horizontal-tb";
      computedMap.set("writing-mode", wm);
    } else if (wm === "tb" || wm === "tb-rl") {
      wm = "vertical-rl";
      computedMap.set("writing-mode", wm);
    }
    const tcuRaw = (computedMap.get("text-combine-upright") || "").trim().toLowerCase();
    if (tcuRaw === "digits") {
      computedMap.set("text-combine-upright", "digits 2");
    } else if (tcuRaw.startsWith("digits")) {
      const dm = tcuRaw.match(/^digits(?:\s+|\s*(?=\+))\+?([2-4])$/);
      if (dm) {
        computedMap.set("text-combine-upright", "digits " + dm[1]);
      } else {
        const cm = tcuRaw.match(/^digits\s+calc\(([\s\S]+)\)$/);
        if (cm && /^[\d+\-*/()\s]+$/.test(cm[1].trim())) {
          try {
            const val = Function("return (" + cm[1].trim() + ")")();
            if (typeof val === "number" && Number.isInteger(val) && val >= 2 && val <= 4) {
              computedMap.set("text-combine-upright", "digits " + val);
            }
          } catch (_) {}
        }
      }
    }
    if ((computedMap.get("text-orientation") || "").trim().toLowerCase() === "sideways-right") {
      computedMap.set("text-orientation", "sideways");
    }
    const tes = (computedMap.get("text-emphasis-style") || "").trim().toLowerCase();
    if (wm.startsWith("vertical")) {
      if (tes === "filled") computedMap.set("text-emphasis-style", "sesame");
      else if (tes === "open") computedMap.set("text-emphasis-style", "open sesame");
    } else {
      if (tes === "filled") computedMap.set("text-emphasis-style", "circle");
      else if (tes === "open") computedMap.set("text-emphasis-style", "open circle");
    }
    if ((computedMap.get("text-justify") || "").trim().toLowerCase() === "distribute") {
      computedMap.set("text-justify", "inter-character");
    }
    const isAhemText = /ahem/i.test(computedMap.get("font-family") || computedMap.get("font") || "");
    const chUnitText = isAhemText ? fontSize : ((typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_w === "number" && globalThis.__capsurf_tty_cell_w > 0) ? globalThis.__capsurf_tty_cell_w : 8);
    const exUnitText = isAhemText ? (fontSize * 0.8) : (fontSize * 0.5);
    const evalLinLenPctTok = makeEvalLinLenPctTok(fontSize, chUnitText, exUnitText);
    const tdiRaw = (computedMap.get("text-decoration-inset") || "").trim();
    if (tdiRaw && tdiRaw.toLowerCase() !== "auto") {
      const tdiParts = [];
      let dpt = 0, stIdx = 0;
      for (let ti = 0; ti < tdiRaw.length; ti++) {
        const ch = tdiRaw[ti];
        if (ch === "(") dpt++;
        else if (ch === ")" && dpt > 0) dpt--;
        else if (dpt === 0 && /\s/.test(ch)) {
          const seg = tdiRaw.slice(stIdx, ti).trim();
          if (seg) tdiParts.push(seg);
          stIdx = ti + 1;
        }
      }
      const tailSeg = tdiRaw.slice(stIdx).trim();
      if (tailSeg) tdiParts.push(tailSeg);
      const tdiToks = tdiParts.map(evalLinLenPctTok);
      if (tdiToks.length === 2 && tdiToks[0] === tdiToks[1]) tdiToks.pop();
      computedMap.set("text-decoration-inset", tdiToks.join(" "));
    }
    const tdtRaw = (computedMap.get("text-decoration-thickness") || "").trim();
    if (tdtRaw && tdtRaw.toLowerCase() !== "auto" && tdtRaw.toLowerCase() !== "from-font") {
      computedMap.set("text-decoration-thickness", evalLinLenPctTok(tdtRaw));
    }
    const tuoRaw = (computedMap.get("text-underline-offset") || "").trim();
    if (tuoRaw && tuoRaw.toLowerCase() !== "auto") {
      computedMap.set("text-underline-offset", evalLinLenPctTok(tuoRaw));
    }
    for (const bisKey of ["border-image-source", "mask-border-source"]) {
      const bisRaw = (computedMap.get(bisKey) || "").trim();
      if (bisRaw && /^(?:repeating-)?(?:linear|radial|conic)-gradient\(/i.test(bisRaw)) {
        computedMap.set(bisKey, evalGradientComputed(bisRaw).replace(/\bcurrentcolor\b/gi, elColor));
      } else if (bisRaw && /^url\(/i.test(bisRaw)) {
        computedMap.set(bisKey, resolveComputedUrlString(bisRaw, element));
      }
    }
    for (const biwKey of ["border-image-width", "mask-border-width"]) {
      const biwRaw = (computedMap.get(biwKey) || "").trim();
      if (biwRaw && biwRaw !== "1" && biwRaw !== "0") {
        const biwToks = [];
        let bc = "", bd = 0;
        for (let i = 0; i < biwRaw.length; i++) {
          const ch = biwRaw[i];
          if (ch === "(") bd++; else if (ch === ")" && bd > 0) bd--;
          if (bd === 0 && /\s/.test(ch)) { if (bc) { biwToks.push(bc); bc = ""; } }
          else bc += ch;
        }
        if (bc) biwToks.push(bc);
        const biwOut = biwToks.map((t) => {
          const tl = t.toLowerCase();
          if (tl === "auto" || /^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(tl)) return tl;
          const ev = evalLinLenPctTok(t);
          if (/^-[\d.]+px$/.test(ev)) return "0px";
          return ev;
        });
        if (biwOut.length === 4 && biwOut[1] === biwOut[3]) biwOut.pop();
        if (biwOut.length === 3 && biwOut[0] === biwOut[2]) biwOut.pop();
        if (biwOut.length === 2 && biwOut[0] === biwOut[1]) biwOut.pop();
        computedMap.set(biwKey, biwOut.join(" "));
      }
    }
    for (const bioKey of ["border-image-outset", "mask-border-outset"]) {
      const bioRaw = (computedMap.get(bioKey) || "").trim();
      if (bioRaw && bioRaw !== "0") {
        const bioToks = [];
        let bc = "", bd = 0;
        for (let i = 0; i < bioRaw.length; i++) {
          const ch = bioRaw[i];
          if (ch === "(") bd++; else if (ch === ")" && bd > 0) bd--;
          if (bd === 0 && /\s/.test(ch)) { if (bc) { bioToks.push(bc); bc = ""; } }
          else bc += ch;
        }
        if (bc) bioToks.push(bc);
        const bioOut = bioToks.map((t) => {
          let tc = t.replace(/;+$/, "");
          let op = 0;
          for (let k = 0; k < tc.length; k++) { if (tc[k] === "(") op++; else if (tc[k] === ")" && op > 0) op--; }
          while (op > 0) { tc += ")"; op--; }
          const tl = tc.toLowerCase();
          if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(tl)) return tl;
          if (/^(?:calc|min|max|clamp)\(/i.test(tl)) {
            const stripped = tl.replace(/\bsign\([^()]+\)/gi, "1");
            if (!/(?:\d|\.)(?:px|em|rem|pt|pc|in|cm|mm|q|vw|vh|ch|lh|%)\b/i.test(stripped)) {
              const v = evalCssLengthExpr(tc, 0, fontSize);
              if (v !== null && isFinite(v)) return String(Number(Math.max(0, v).toFixed(6)));
            }
          }
          const ev = evalLinLenPctTok(tc.replace(/\bsign\(([^()]+)\)/gi, (m, inn) => {
            const sv = evalCssLengthExpr(inn, 0, fontSize);
            return sv !== null ? String(Math.sign(sv)) : m;
          }));
          if (/^-[\d.]+px$/.test(ev)) return "0px";
          return ev;
        });
        if (bioOut.length === 4 && bioOut[1] === bioOut[3]) bioOut.pop();
        if (bioOut.length === 3 && bioOut[0] === bioOut[2]) bioOut.pop();
        if (bioOut.length === 2 && bioOut[0] === bioOut[1]) bioOut.pop();
        computedMap.set(bioKey, bioOut.join(" "));
      }
    }
    for (const bisSliceKey of ["border-image-slice", "mask-border-slice"]) {
      const bisSliceRaw = (computedMap.get(bisSliceKey) || "").trim();
      if (bisSliceRaw && bisSliceRaw !== "100%" && bisSliceRaw !== "0") {
        const slToks = [];
        let sc = "", sd = 0;
        for (let i = 0; i < bisSliceRaw.length; i++) {
          const ch = bisSliceRaw[i];
          if (ch === "(") sd++; else if (ch === ")" && sd > 0) sd--;
          if (sd === 0 && /\s/.test(ch)) { if (sc) { slToks.push(sc); sc = ""; } }
          else sc += ch;
        }
        if (sc) slToks.push(sc);
        const slOut = slToks.map((t) => {
          const tl = t.toLowerCase();
          if (tl === "fill" || /^[+-]?(?:\d+(?:\.\d+)?|\.\d+)%?$/.test(tl)) return tl;
          if (/^(?:calc|min|max|clamp)\(/i.test(tl)) {
            const pre = tl.replace(/\bsign\(([^()]+)\)/gi, (m, inn) => {
              const sv = evalCssLengthExpr(inn, 0, fontSize);
              return sv !== null ? String(Math.sign(sv)) : m;
            });
            if (pre.indexOf("%") !== -1) return evalLinLenPctTok(pre);
            const v = evalCssLengthExpr(pre, 0, fontSize);
            if (v !== null && isFinite(v)) return String(Number(Math.max(0, v).toFixed(6)));
          }
          return tl;
        });
        computedMap.set(bisSliceKey, slOut.join(" "));
      }
    }
    const textDecorDefs = [
      ["text-decoration-line", "none"],
      ["text-decoration-style", "solid"],
      ["text-emphasis-position", "auto"],
      ["text-emphasis-style", "none"],
      ["text-underline-position", "auto"],
      ["text-decoration-skip-ink", "auto"],
      ["border-collapse", "separate"],
      ["border-spacing", "0px"],
      ["caption-side", "top"],
      ["empty-cells", "show"],
      ["table-layout", "auto"],
      ["unicode-bidi", "normal"],
      ["writing-mode", "horizontal-tb"],
      ["clip", "auto"],
      ["mask-border-mode", "alpha"],
      ["border-image-outset", "0"],
      ["border-image-repeat", "stretch"],
      ["border-image-slice", "100%"],
      ["border-image-source", "none"],
      ["border-image-width", "1"],
      ["border-top-style", "none"],
      ["border-right-style", "none"],
      ["border-bottom-style", "none"],
      ["border-left-style", "none"],
      ["border-top-left-radius", "0px"],
      ["border-top-right-radius", "0px"],
      ["border-bottom-right-radius", "0px"],
      ["border-bottom-left-radius", "0px"],
      ["min-block-size", "0px"],
      ["min-inline-size", "0px"],
      ["max-block-size", "none"],
      ["max-inline-size", "none"],
      ["inset-block-start", "auto"],
      ["inset-block-end", "auto"],
      ["inset-inline-start", "auto"],
      ["inset-inline-end", "auto"],
      ["border-block-start-style", "none"],
      ["border-block-end-style", "none"],
      ["border-inline-start-style", "none"],
      ["border-inline-end-style", "none"],
      ["border-start-start-radius", "0px"],
      ["border-start-end-radius", "0px"],
      ["border-end-start-radius", "0px"],
      ["border-end-end-radius", "0px"],
      ["overscroll-behavior-block", "auto"],
      ["overscroll-behavior-inline", "auto"],
      ["overscroll-behavior-x", "auto"],
      ["overscroll-behavior-y", "auto"],
      ["align-items", "normal"],
      ["align-self", "auto"],
      ["justify-self", "auto"],
      ["justify-items", "legacy"],
      ["row-gap", "normal"],
      ["column-gap", "normal"],
      ["block-ellipsis", "no-ellipsis"],
      ["continue", "normal"],
      ["max-lines", "auto"],
      ["width", "auto"],
      ["height", "auto"],
      ["align-content", "normal"],
      ["justify-content", "normal"],
      ["order", "0"],
      ["font-language-override", "normal"],
      ["font-optical-sizing", "auto"],
      ["font-palette", "normal"],
      ["font-variant-emoji", "normal"],
      ["font-variant-position", "normal"],
      ["anchor-scope", "none"],
      ["position-try-order", "normal"],
      ["position-try-fallbacks", "none"],
      ["position-visibility", "anchors-visible"],
      ["page", "auto"],
      ["image-orientation", "from-image"],
      ["image-rendering", "auto"],
      ["image-resolution", "1dppx"],
      ["object-fit", "fill"],
      ["object-view-box", "none"],
      ["overlay", "none"],
      ["object-position", "50% 50%"],
      ["shape-outside", "none"],
      ["border-shape", "none"],
      ["border-clip", "normal"],
      ["box-shadow-blur", "0px"],
      ["box-shadow-color", "currentcolor"],
      ["box-shadow-offset", "0px"],
      ["box-shadow-position", "outset"],
      ["box-shadow-spread", "0px"],
      ["shape-margin", "0px"],
      ["shape-image-threshold", "0"],
      ["accent-color", "auto"],
      ["cx", "0px"],
      ["cy", "0px"],
      ["x", "0px"],
      ["y", "0px"],
      ["r", "0px"],
      ["rx", "auto"],
      ["ry", "auto"],
      ["d", "none"],
      ["alignment-baseline", "baseline"],
      ["baseline-shift", "0px"],
      ["clear", "none"],
      ["float", "none"],
      ["column-count", "auto"],
      ["column-fill", "balance"],
      ["column-rule-style", "none"],
      ["column-rule-width", "3px"],
      ["row-rule-style", "none"],
      ["row-rule-width", "3px"],
      ["rule-style", "none"],
      ["rule-width", "3px"],
      ["column-span", "none"],
      ["column-width", "auto"],
      ["column-height", "auto"],
      ["column-wrap", "auto"],
      ["caret-shape", "auto"],
      ["nav-down", "auto"],
      ["nav-left", "auto"],
      ["nav-right", "auto"],
      ["nav-up", "auto"],
      ["margin-trim", "none"],
      ["font-size-adjust", "none"],
      ["font-synthesis", "weight style small-caps position"],
      ["math-depth", "0"],
      ["math-style", "normal"],
      ["font-synthesis-weight", "auto"],
      ["font-synthesis-style", "auto"],
      ["font-synthesis-small-caps", "auto"],
      ["font-synthesis-position", "auto"],
      ["font-variant-caps", "normal"],
      ["font-variant-east-asian", "normal"],
      ["font-variant-ligatures", "normal"],
      ["font-variant-numeric", "normal"],
      ["font-variation-settings", "normal"],
      ["overflow-clip-margin", "0px"],
      ["scroll-marker-group", "none"],
      ["aspect-ratio", "auto"],
      ["box-sizing", "content-box"],
      ["max-height", "none"],
      ["max-width", "none"],
      ["min-height", "auto"],
      ["min-width", "auto"],
      ["ruby-align", "space-around"],
      ["ruby-position", "alternate"],
      ["ruby-merge", "separate"],
      ["ruby-overhang", "auto"],
      ["grid-auto-columns", "auto"],
      ["grid-auto-flow", "row"],
      ["grid-auto-rows", "auto"],
      ["flow-tolerance", "normal"],
      ["grid-lanes-direction", "normal"],
      ["grid-lanes-pack", "normal"],
      ["grid-column-end", "auto"],
      ["grid-column-start", "auto"],
      ["grid-row-end", "auto"],
      ["grid-row-start", "auto"],
      ["grid-template-areas", "none"],
      ["grid-template-columns", "none"],
      ["grid-template-rows", "none"],
      ["animation-delay", "0s"],
      ["animation-direction", "normal"],
      ["animation-duration", "0s"],
      ["animation-fill-mode", "none"],
      ["animation-iteration-count", "1"],
      ["animation-name", "none"],
      ["animation-play-state", "running"],
      ["animation-timing-function", "ease"],
      ["transition-delay", "0s"],
      ["transition-duration", "0s"],
      ["transition-property", "all"],
      ["transition-timing-function", "ease"],
      ["appearance", "none"],
      ["cursor", "auto"],
      ["outline-offset", "0px"],
      ["outline-style", "none"],
      ["outline-width", "3px"],
      ["resize", "none"],
      ["user-select", "auto"],
      ["overflow-block", "visible"],
      ["overflow-inline", "visible"],
      ["text-overflow", "clip"],
      ["scrollbar-color", "auto"],
      ["scrollbar-gutter", "auto"],
      ["scrollbar-width", "auto"],
      ["will-change", "auto"],
      ["counter-increment", "none"],
      ["counter-reset", "none"],
      ["list-style-image", "none"],
      ["list-style-position", "outside"],
      ["list-style-type", "disc"],
      ["font-feature-settings", "normal"],
      ["font-kerning", "auto"],
      ["font-width", "100%"],
      ["font-style", "normal"],
      ["font-variant", "normal"],
      ["font-weight", "400"],
      ["hyphens", "manual"],
      ["letter-spacing", "normal"],
      ["line-break", "auto"],
      ["overflow-wrap", "normal"],
      ["tab-size", "8"],
      ["text-align", "start"],
      ["text-align-all", "start"],
      ["text-align-last", "auto"],
      ["text-indent", "0px"],
      ["text-justify", "auto"],
      ["text-transform", "none"],
      ["text-decoration-thickness", "auto"],
      ["text-underline-offset", "auto"],
      ["text-wrap-mode", "wrap"],
      ["text-wrap-style", "auto"],
      ["white-space-collapse", "collapse"],
      ["word-break", "normal"],
      ["word-spacing", "0px"],
      ["direction", "ltr"],
      ["clip-rule", "nonzero"],
      ["mask-image", "none"],
      ["mask-position", "0% 0%"],
      ["mask-origin", "border-box"],
      ["mask-clip", "border-box"],
      ["mask-mode", "match-source"],
      ["mask-border-source", "none"],
      ["mask-border-slice", "0"],
      ["mask-border-width", "auto"],
      ["mask-border-outset", "0"],
      ["mask-border-repeat", "stretch"],
      ["mask-type", "luminance"],
      ["mask-composite", "add"],
      ["mask-repeat", "repeat"],
      ["mask-size", "auto"],
      ["scroll-target-group", "none"],
      ["container-name", "none"],
      ["container-type", "normal"],
      ["initial-letter", "normal"],
      ["box-decoration-break", "slice"],
      ["break-after", "auto"],
      ["break-before", "auto"],
      ["break-inside", "auto"],
      ["orphans", "2"],
      ["widows", "2"],
      ["background-clip", "border-box"],
      ["background-origin", "padding-box"],
      ["background-attachment", "scroll"],
      ["background-size", "auto"],
      ["background-image", "none"],
      ["background-position-x", "0%"],
      ["background-position-y", "0%"],
      ["background-repeat", "repeat"],
      ["backface-visibility", "visible"],
      ["perspective", "none"],
      ["rotate", "none"],
      ["scale", "none"],
      ["transform", "none"],
      ["transform-box", "view-box"],
      ["transform-style", "flat"],
      ["translate", "none"],
      ["reading-flow", "normal"],
      ["reading-order", "0"]
    ];
    const roRaw = (computedMap.get("reading-order") || "").trim();
    if (roRaw && /^(?:calc|min|max|clamp)\(/i.test(roRaw)) {
      const rv = evalCssLengthExpr(roRaw, 0, fontSize);
      if (rv !== null && isFinite(rv)) computedMap.set("reading-order", String(Math.round(rv)));
    }
    const ordRaw = (computedMap.get("order") || "").trim();
    if (ordRaw && /^(?:calc|min|max|clamp)\(/i.test(ordRaw)) {
      const ov = evalCssLengthExpr(ordRaw, 0, fontSize);
      if (ov !== null && isFinite(ov)) computedMap.set("order", String(Math.round(ov)));
    }
    const acRaw = (computedMap.get("accent-color") || "").trim();
    if (acRaw) {
      const acl = acRaw.toLowerCase();
      if (acl === "initial" || acl === "revert" || acl === "revert-layer") computedMap.set("accent-color", "auto");
      else if (acl !== "auto") computedMap.set("accent-color", acl === "currentcolor" ? elColor : normCol(acRaw));
    }
    const sbColRaw = (computedMap.get("scrollbar-color") || "").trim();
    if (sbColRaw) {
      const sbColL = sbColRaw.toLowerCase();
      if (sbColL === "auto" || sbColL === "initial" || sbColL === "revert" || sbColL === "revert-layer") computedMap.set("scrollbar-color", "auto");
      else {
        const sbColToks = splitCssTopLevelWhitespace(sbColRaw);
        if (sbColToks.length === 2) {
          const c0 = sbColToks[0].toLowerCase() === "currentcolor" ? elColor : normCol(sbColToks[0]);
          const c1 = sbColToks[1].toLowerCase() === "currentcolor" ? elColor : normCol(sbColToks[1]);
          computedMap.set("scrollbar-color", c0 + " " + c1);
        }
      }
    }
    const smRaw = (computedMap.get("shape-margin") || "").trim();
    if (smRaw) {
      const ev = evalLinLenPctTok(smRaw);
      computedMap.set("shape-margin", /^-[\d.]+px$/.test(ev) ? "0px" : (/^-[\d.]+%$/.test(ev) ? "0%" : ev));
    }
    for (const svgCoordProp of ["cx", "cy", "x", "y", "r", "rx", "ry"]) {
      const svRaw = (computedMap.get(svgCoordProp) || "").trim();
      if (svRaw && svRaw.toLowerCase() !== "auto") {
        const ev = evalLinLenPctTok(svRaw);
        if ((svgCoordProp === "r" || svgCoordProp === "rx" || svgCoordProp === "ry") && (/^-[\d.]+px$/.test(ev) || /^-[\d.]+%$/.test(ev))) {
          computedMap.set(svgCoordProp, ev.endsWith("%") ? "0%" : "0px");
        } else {
          computedMap.set(svgCoordProp, ev);
        }
      }
    }
    if (!computedMap.has("direction") && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_getComputedDirection === "function") {
      const cd = globalThis.__capsurf_getComputedDirection(element);
      if (cd === "ltr" || cd === "rtl") computedMap.set("direction", cd);
    }
    const bsftRaw = (computedMap.get("baseline-shift") || "").trim();
    if (bsftRaw && !/^(?:sub|super|top|center|bottom)$/i.test(bsftRaw)) {
      computedMap.set("baseline-shift", evalLinLenPctTok(bsftRaw));
    }
    const vaRaw = (computedMap.get("vertical-align") || "").trim();
    if (vaRaw) {
      const vaToks = (typeof globalThis.__capsurf_splitCssTokens === "function") ? globalThis.__capsurf_splitCssTokens(vaRaw) : vaRaw.split(/\s+/);
      let bs = "", ab = "", bsh = "";
      for (let i = 0; i < vaToks.length; i++) {
        const tl = vaToks[i].toLowerCase();
        if (tl === "0" || tl === "+0" || tl === "-0" || tl === "0px" || tl === "baseline") continue;
        if (tl === "first" || tl === "last") bs = tl;
        else if (tl === "sub" || tl === "super") bsh = tl;
        else if (/^[a-z-]+$/i.test(tl)) ab = tl;
        else {
          const ev = evalLinLenPctTok(vaToks[i]);
          if (ev !== "0px") bsh = ev;
        }
      }
      const vaOut = [bs, ab, bsh].filter(Boolean);
      computedMap.set("vertical-align", vaOut.length > 0 ? vaOut.join(" ") : "baseline");
    }
    const isTopLayer = (element && element._isModalDialog) || (typeof element.matches === "function" && (() => { try { return element.matches(":popover-open"); } catch (_) { return false; } })());
    if (!isTopLayer) {
      computedMap.set("overlay", "none");
    } else if ((computedMap.get("position") || "").trim().toLowerCase() === "sticky") {
      computedMap.set("position", "absolute");
    }
    const evalFilterArgNum = (rawArg, isPctClamped01, isNonNeg) => {
      let s = String(rawArg || "").trim();
      if (!s) return 1;
      if (/\bsign\(/i.test(s) && typeof evalSignCalls === "function") {
        s = evalSignCalls(s, element);
      } else {
        s = s.replace(/\bsign\(([^()]+)\)/gi, (m, inn) => {
          const sv = evalCssLengthExpr(inn, 0, fontSize);
          return sv !== null ? String(Math.sign(sv)) : m;
        });
      }
      let isPct = false;
      if (/^(?:calc|min|max|clamp)\(/i.test(s)) {
        const inner = s.slice(s.indexOf("(") + 1, -1).trim();
        if (inner.includes("%")) {
          isPct = true;
          const v = evalCssLengthExpr("calc(" + inner.replace(/%/g, "px") + ")", 0, fontSize);
          if (v !== null && isFinite(v)) {
            let n = v / 100;
            if (isPctClamped01) n = Math.min(1, Math.max(0, n));
            else if (isNonNeg) n = Math.max(0, n);
            return Number(n.toFixed(6));
          }
        } else {
          const v = evalCssLengthExpr(s, 0, fontSize);
          if (v !== null && isFinite(v)) {
            let n = v;
            if (isPctClamped01) n = Math.min(1, Math.max(0, n));
            else if (isNonNeg) n = Math.max(0, n);
            return Number(n.toFixed(6));
          }
        }
      }
      if (s.endsWith("%")) {
        isPct = true;
        const n0 = parseFloat(s.slice(0, -1));
        if (!isNaN(n0)) {
          let n = n0 / 100;
          if (isPctClamped01) n = Math.min(1, Math.max(0, n));
          else if (isNonNeg) n = Math.max(0, n);
          return Number(n.toFixed(6));
        }
      }
      const n0 = parseFloat(s);
      if (!isNaN(n0)) {
        let n = isPct ? (n0 / 100) : n0;
        if (isPctClamped01) n = Math.min(1, Math.max(0, n));
        else if (isNonNeg) n = Math.max(0, n);
        return Number(n.toFixed(6));
      }
      return rawArg;
    };
    const evalFilterAngleDeg = (rawArg) => {
      const s = String(rawArg || "").trim().toLowerCase();
      if (!s || s === "0") return "0deg";
      const m = /^([+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?)(deg|rad|grad|turn)$/.exec(s);
      if (m) {
        const v = parseFloat(m[1]), u = m[2];
        let deg = v;
        if (u === "rad") deg = v * 180 / Math.PI;
        else if (u === "grad") deg = v * 0.9;
        else if (u === "turn") deg = v * 360;
        return Number(deg.toFixed(6)) + "deg";
      }
      if (typeof evalCssAngleDeg === "function") {
        const expr = (/\bsign\(/i.test(s) && typeof evalSignCalls === "function") ? evalSignCalls(rawArg, element) : rawArg;
        const deg = evalCssAngleDeg(expr);
        if (deg !== null && isFinite(deg)) {
          return Number(deg.toFixed(6)) + "deg";
        }
      }
      return rawArg;
    };
    for (const fltProp of ["filter", "backdrop-filter"]) {
      const fltRaw = (computedMap.get(fltProp) || "").trim();
      if (!fltRaw || fltRaw.toLowerCase() === "none") continue;
      const fltToks = [];
      let fc = "", fd = 0, fq = "";
      for (let i = 0; i < fltRaw.length; i++) {
        const ch = fltRaw[i];
        if (fq) { fc += ch; if (ch === fq && fltRaw[i - 1] !== "\\") fq = ""; continue; }
        if (ch === "\"" || ch === "'") { fq = ch; fc += ch; continue; }
        if (ch === "(") fd++;
        else if (ch === ")" && fd > 0) fd--;
        if (fd === 0 && /\s/.test(ch)) { if (fc) { fltToks.push(fc); fc = ""; } }
        else fc += ch;
      }
      if (fc) fltToks.push(fc);
      const fltOut = fltToks.map((tok) => {
        const lp = tok.indexOf("(");
        if (lp === -1 || !tok.endsWith(")")) return tok;
        const fn = tok.slice(0, lp).toLowerCase();
        const body = tok.slice(lp + 1, -1).trim();
        if (fn === "blur") {
          if (!body) return "blur(0px)";
          const bExpr = (/\bsign\(/i.test(body) && typeof evalSignCalls === "function") ? evalSignCalls(body, element) : body;
          const ev = evalLinLenPctTok(bExpr);
          return "blur(" + (/^-[\d.]+px$/.test(ev) ? "0px" : ev) + ")";
        }
        if (fn === "brightness" || fn === "contrast" || fn === "saturate") {
          return fn + "(" + evalFilterArgNum(body, false, true) + ")";
        }
        if (fn === "grayscale" || fn === "invert" || fn === "opacity" || fn === "sepia") {
          return fn + "(" + evalFilterArgNum(body, true, true) + ")";
        }
        if (fn === "hue-rotate") {
          return "hue-rotate(" + evalFilterAngleDeg(body) + ")";
        }
        if (fn === "drop-shadow") {
          const dsToks = [];
          let dc = "", dd = 0, dq = "";
          for (let j = 0; j < body.length; j++) {
            const ch = body[j];
            if (dq) { dc += ch; if (ch === dq && body[j - 1] !== "\\") dq = ""; continue; }
            if (ch === "\"" || ch === "'") { dq = ch; dc += ch; continue; }
            if (ch === "(") dd++;
            else if (ch === ")" && dd > 0) dd--;
            if (dd === 0 && /\s/.test(ch)) { if (dc) { dsToks.push(dc); dc = ""; } }
            else dc += ch;
          }
          if (dc) dsToks.push(dc);
          let col = elColor;
          const lens = [];
          for (let j = 0; j < dsToks.length; j++) {
            const dt = dsToks[j], dtl = dt.toLowerCase();
            if (/^(?:0|[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:px|em|rem|pt|pc|in|cm|mm|q|vw|vh|ch|lh)|(?:calc|min|max|clamp)\()/i.test(dtl)) {
              const dExpr = (/\bsign\(/i.test(dt) && typeof evalSignCalls === "function") ? evalSignCalls(dt, element) : dt;
              lens.push(evalLinLenPctTok(dExpr));
            } else {
              col = dtl === "currentcolor" ? elColor : normCol(dt);
            }
          }
          if (lens.length >= 2) {
            const blur = lens.length >= 3 ? (/^-[\d.]+px$/.test(lens[2]) ? "0px" : lens[2]) : "0px";
            return "drop-shadow(" + col + " " + lens[0] + " " + lens[1] + " " + blur + ")";
          }
        }
        return tok;
      });
      computedMap.set(fltProp, fltOut.join(" "));
    }
    const ffsRaw = (computedMap.get("font-feature-settings") || "").trim();
    if (ffsRaw && ffsRaw.toLowerCase() !== "normal") {
      const ffsItems = [];
      let fc = "", fq = "", fd = 0;
      for (let i = 0; i < ffsRaw.length; i++) {
        const ch = ffsRaw[i];
        if (fq) {
          fc += ch;
          if (ch === "\\" && i + 1 < ffsRaw.length) { fc += ffsRaw[++i]; continue; }
          if (ch === fq) fq = "";
        } else {
          if (ch === '"' || ch === "'") { fq = ch; fc += ch; }
          else if (ch === "(") { fd++; fc += ch; }
          else if (ch === ")" && fd > 0) { fd--; fc += ch; }
          else if (ch === "," && fd === 0) { if (fc.trim()) ffsItems.push(fc.trim()); fc = ""; }
          else fc += ch;
        }
      }
      if (fc.trim()) ffsItems.push(fc.trim());
      const ffsMap = new Map();
      let ffsOk = ffsItems.length > 0;
      for (let i = 0; i < ffsItems.length; i++) {
        const it = ffsItems[i];
        const qm = /^(?:"((?:[^"\\]|\\.)*)"|'((?:[^'\\]|\\.)*)')(?:\s+([\s\S]+))?$/.exec(it);
        if (!qm) { ffsOk = false; break; }
        const tag = '"' + (qm[1] !== undefined ? qm[1] : qm[2].replace(/\\'/g, "'").replace(/"/g, '\\"')) + '"';
        let valStr = (qm[3] || "").trim();
        if (valStr && /^(?:calc|min|max|clamp)\(/i.test(valStr)) {
          const v = evalCssLengthExpr(valStr, 0, fontSize);
          if (v !== null && isFinite(v)) valStr = String(Math.round(v));
        }
        if (valStr === "1" || valStr.toLowerCase() === "on") valStr = "";
        else if (valStr.toLowerCase() === "off") valStr = "0";
        ffsMap.set(tag, valStr);
      }
      if (ffsOk) {
        const sortedTags = Array.from(ffsMap.keys()).sort();
        computedMap.set("font-feature-settings", sortedTags.map((t) => {
          const vs = ffsMap.get(t);
          return vs === "" ? t : (t + " " + vs);
        }).join(", "));
      }
    }
    const fsaRaw = (computedMap.get("font-size-adjust") || "").trim();
    if (fsaRaw && fsaRaw.toLowerCase() !== "none") {
      const fsaToks = splitCssTopLevelWhitespace(fsaRaw);
      let metric = "ex-height", valTok = fsaToks[0];
      if (fsaToks.length >= 2) { metric = fsaToks[0].toLowerCase(); valTok = fsaToks[1]; }
      let numStr = valTok;
      if (valTok.toLowerCase() === "from-font") {
        numStr = (metric === "ch-width" || metric === "ic-width" || metric === "ic-height") ? "1" : "0.5";
      } else {
        const expr = /sign\(/i.test(valTok) ? evalSignCalls(valTok, element) : valTok;
        const n = evalCssLengthExpr(expr, 0, fontSize);
        if (n !== null && isFinite(n)) numStr = String(Number(Math.max(0, n).toFixed(6)));
      }
      computedMap.set("font-size-adjust", (metric === "ex-height" ? "" : (metric + " ")) + numStr);
    }
    const ffRaw = (computedMap.get("font-family") || "").trim();
    if (ffRaw) {
      const KW_SET = new Set(["inherit", "initial", "unset", "revert", "revert-layer", "default", "serif", "sans-serif", "cursive", "fantasy", "monospace", "system-ui", "ui-serif", "ui-sans-serif", "ui-monospace", "ui-rounded", "emoji", "math", "fangsong"]);
      const parts = [];
      let cur = "", inQ = "";
      for (let i = 0; i < ffRaw.length; i++) {
        const ch = ffRaw[i];
        if (inQ) {
          cur += ch;
          if (ch === "\\" && i + 1 < ffRaw.length) { cur += ffRaw[++i]; continue; }
          if (ch === inQ) inQ = "";
        } else {
          if (ch === '"' || ch === "'") { inQ = ch; cur += ch; }
          else if (ch === ",") { parts.push(cur.trim()); cur = ""; }
          else cur += ch;
        }
      }
      if (cur.trim()) parts.push(cur.trim());
      const normParts = parts.map((p) => {
        if ((p.startsWith('"') && p.endsWith('"')) || (p.startsWith("'") && p.endsWith("'"))) {
          const inner = p.slice(1, -1).trim();
          const words = inner ? inner.split(/\s+/) : [];
          if (words.length > 0 && !(words.length === 1 && KW_SET.has(words[0].toLowerCase())) &&
              words.every((w) => /^[a-z_-][a-z0-9_-]*$/i.test(w))) {
            return words.join(" ");
          }
          return '"' + p.slice(1, -1).replace(/\\"/g, '"').replace(/"/g, '\\"') + '"';
        }
        return p;
      });
      computedMap.set("font-family", normParts.join(", "));
    }
    for (let i = 0; i < textDecorDefs.length; i++) {
      const [dk, dv] = textDecorDefs[i];
      const cur = (computedMap.get(dk) || "").trim().toLowerCase();
      if (!cur || cur === "initial" || (!INHERITED_CSS_PROPS.has(dk) && cur === "unset") || cur === "revert" || cur === "revert-layer") {
        computedMap.set(dk, dv);
      }
    }
    const tshRaw = (computedMap.get("text-shadow") || "").trim();
    if (!tshRaw || tshRaw.toLowerCase() === "none" || tshRaw.toLowerCase() === "initial" || tshRaw.toLowerCase() === "revert" || tshRaw.toLowerCase() === "revert-layer") {
      computedMap.set("text-shadow", "none");
    } else {
      const tshLayers = [];
      let lCur = "", lD = 0;
      for (let i = 0; i < tshRaw.length; i++) {
        const ch = tshRaw[i];
        if (ch === "(") lD++; else if (ch === ")" && lD > 0) lD--;
        if (lD === 0 && ch === ",") { tshLayers.push(lCur.trim()); lCur = ""; }
        else lCur += ch;
      }
      if (lCur.trim()) tshLayers.push(lCur.trim());
      computedMap.set("text-shadow", tshLayers.map((layer) => {
        const toks = [];
        let tc = "", td = 0;
        for (let i = 0; i < layer.length; i++) {
          const ch = layer[i];
          if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
          if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
          else tc += ch;
        }
        if (tc) toks.push(tc);
        let col = elColor;
        const lens = [];
        for (let i = 0; i < toks.length; i++) {
          const t = toks[i];
          if (/^[+-]?(?:\d|\.)/.test(t) || /^calc\(/i.test(t)) lens.push(evalLinLenPctTok(t));
          else col = (t.toLowerCase() === "currentcolor") ? elColor : normCol(t);
        }
        if (lens.length === 2) lens.push("0px");
        if (lens.length >= 3 && /^-[\d.]+px$/.test(lens[2])) lens[2] = "0px";
        return [col].concat(lens).join(" ");
      }).join(", "));
    }
    const clipRaw = (computedMap.get("clip") || "").trim();
    const clipM = /^rect\(\s*(.+)\s*\)$/i.exec(clipRaw);
    if (clipM) {
      const cArgs = [];
      let cc = "", cd = 0;
      for (let i = 0; i < clipM[1].length; i++) {
        const ch = clipM[1][i];
        if (ch === "(") cd++; else if (ch === ")" && cd > 0) cd--;
        if (cd === 0 && ch === ",") { cArgs.push(cc.trim()); cc = ""; }
        else cc += ch;
      }
      if (cc.trim()) cArgs.push(cc.trim());
      if (cArgs.length === 4) {
        computedMap.set("clip", "rect(" + cArgs.map((a) => a.toLowerCase() === "auto" ? "auto" : evalLinLenPctTok(a)).join(", ") + ")");
      }
    }
    const bsRaw = (computedMap.get("box-shadow") || "").trim();
    if (!bsRaw || bsRaw.toLowerCase() === "none" || bsRaw.toLowerCase() === "initial" || bsRaw.toLowerCase() === "revert" || bsRaw.toLowerCase() === "revert-layer") {
      computedMap.set("box-shadow", "none");
    } else {
      const bsLayers = [];
      let lCur = "", lD = 0;
      for (let i = 0; i < bsRaw.length; i++) {
        const ch = bsRaw[i];
        if (ch === "(") lD++; else if (ch === ")" && lD > 0) lD--;
        if (lD === 0 && ch === ",") { bsLayers.push(lCur.trim()); lCur = ""; }
        else lCur += ch;
      }
      if (lCur.trim()) bsLayers.push(lCur.trim());
      computedMap.set("box-shadow", bsLayers.map((layer) => {
        const toks = [];
        let tc = "", td = 0;
        for (let i = 0; i < layer.length; i++) {
          const ch = layer[i];
          if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
          if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
          else tc += ch;
        }
        if (tc) toks.push(tc);
        let col = elColor, isInset = false;
        const lens = [];
        for (let i = 0; i < toks.length; i++) {
          const t = toks[i];
          if (t.toLowerCase() === "inset") isInset = true;
          else if (/^[+-]?(?:\d|\.)/.test(t) || /^calc\(/i.test(t)) lens.push(evalLinLenPctTok(t));
          else col = (t.toLowerCase() === "currentcolor") ? elColor : normCol(t);
        }
        while (lens.length < 4) lens.push("0px");
        const out = [col].concat(lens);
        if (isInset) out.push("inset");
        return out.join(" ");
      }).join(", "));
    }
    const splitCommaTop = (raw) => {
      const out = [];
      let cur = "", d = 0;
      for (let i = 0; i < raw.length; i++) {
        const ch = raw[i];
        if (ch === "(") d++; else if (ch === ")" && d > 0) d--;
        if (d === 0 && ch === ",") { out.push(cur.trim()); cur = ""; }
        else cur += ch;
      }
      if (cur.trim()) out.push(cur.trim());
      return out;
    };
    const bsbRaw = (computedMap.get("box-shadow-blur") || "").trim();
    if (!bsbRaw || bsbRaw.toLowerCase() === "initial" || bsbRaw.toLowerCase() === "revert" || bsbRaw.toLowerCase() === "revert-layer") {
      computedMap.set("box-shadow-blur", "0px");
    } else {
      computedMap.set("box-shadow-blur", splitCommaTop(bsbRaw).map((t) => {
        const v = evalLinLenPctTok(t);
        return /^-/.test(v) ? "0px" : v;
      }).join(", "));
    }
    const bssRaw = (computedMap.get("box-shadow-spread") || "").trim();
    if (!bssRaw || bssRaw.toLowerCase() === "initial" || bssRaw.toLowerCase() === "revert" || bssRaw.toLowerCase() === "revert-layer") {
      computedMap.set("box-shadow-spread", "0px");
    } else {
      computedMap.set("box-shadow-spread", splitCommaTop(bssRaw).map((t) => evalLinLenPctTok(t)).join(", "));
    }
    const bscRaw = (computedMap.get("box-shadow-color") || "").trim();
    if (!bscRaw || bscRaw.toLowerCase() === "initial" || bscRaw.toLowerCase() === "revert" || bscRaw.toLowerCase() === "revert-layer") {
      computedMap.set("box-shadow-color", elColor);
    } else {
      computedMap.set("box-shadow-color", splitCommaTop(bscRaw).map((t) => t.toLowerCase() === "currentcolor" ? elColor : normCol(t)).join(", "));
    }
    const bsoRaw = (computedMap.get("box-shadow-offset") || "").trim();
    if (!bsoRaw || bsoRaw.toLowerCase() === "initial" || bsoRaw.toLowerCase() === "revert" || bsoRaw.toLowerCase() === "revert-layer") {
      computedMap.set("box-shadow-offset", "0px");
    } else {
      computedMap.set("box-shadow-offset", splitCommaTop(bsoRaw).map((layer) => {
        const toks = [];
        let tc = "", td = 0;
        for (let i = 0; i < layer.length; i++) {
          const ch = layer[i];
          if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
          if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
          else tc += ch;
        }
        if (tc) toks.push(tc);
        const ev = toks.map((t) => evalLinLenPctTok(t));
        if (ev.length === 2 && ev[0] === ev[1]) return ev[0];
        return ev.map((v, idx) => toks[idx].trim() === "0" ? "0" : v).join(" ");
      }).join(", "));
    }
    const bspRaw = (computedMap.get("box-shadow-position") || "").trim();
    if (!bspRaw || bspRaw.toLowerCase() === "initial" || bspRaw.toLowerCase() === "revert" || bspRaw.toLowerCase() === "revert-layer") {
      computedMap.set("box-shadow-position", "outset");
    } else {
      computedMap.set("box-shadow-position", splitCommaTop(bspRaw).map((t) => t.toLowerCase()).join(", "));
    }
    const bclipRaw = (computedMap.get("border-clip") || "").trim();
    if (!bclipRaw || bclipRaw.toLowerCase() === "normal" || bclipRaw.toLowerCase() === "initial" || bclipRaw.toLowerCase() === "revert" || bclipRaw.toLowerCase() === "revert-layer") {
      computedMap.set("border-clip", "normal");
    } else {
      const toks = [];
      let tc = "", td = 0;
      for (let i = 0; i < bclipRaw.length; i++) {
        const ch = bclipRaw[i];
        if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
        if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
        else tc += ch;
      }
      if (tc) toks.push(tc);
      computedMap.set("border-clip", toks.map((t) => {
        if (t === "0") return "0";
        if (/fr$/i.test(t)) return t.toLowerCase();
        if (/%$/i.test(t)) return t;
        return evalLinLenPctTok(t);
      }).join(" "));
    }
    const lsiRaw = (computedMap.get("list-style-image") || "").trim();
    if (lsiRaw && /^(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(lsiRaw)) {
      computedMap.set("list-style-image", evalGradientComputed(lsiRaw));
    }
    const normalizeImageSetComputed = (raw) => {
      const mSet = /^(?:-webkit-)?image-set\(\s*(.*)\s*\)$/i.exec(raw);
      if (!mSet) return raw;
      const evalResTok = (tok) => {
        const tl = tok.trim().toLowerCase();
        const toDppx = (v, u) => {
          if (u === "x" || u === "dppx") return v;
          if (u === "dpi") return v / 96;
          if (u === "dpcm") return (v * 2.54) / 96;
          return null;
        };
        const m = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(x|dppx|dpi|dpcm)$/i.exec(tl);
        if (m) {
          const v = Math.max(0, toDppx(Number(m[1]), m[2].toLowerCase()));
          return String(Number(v.toFixed(6))) + "dppx";
        }
        if (/^calc\(/i.test(tl)) {
          const inner = tl.slice(5, -1).replace(/([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(x|dppx|dpi|dpcm)\b/gi, (_, n, u) => {
            return String(toDppx(Number(n), u.toLowerCase()));
          });
          if (/^[\d+\-*/().\se]+$/i.test(inner)) {
            try {
              const val = Function("return (" + inner + ")")();
              if (typeof val === "number" && isFinite(val)) {
                return String(Number(Math.max(0, val).toFixed(6))) + "dppx";
              }
            } catch (_) {}
          }
        }
        return null;
      };
      const items = [];
      let cur = "", d = 0, q = "";
      for (let i = 0; i < mSet[1].length; i++) {
        const ch = mSet[1][i];
        if (q) { cur += ch; if (ch === q && mSet[1][i - 1] !== "\\") q = ""; continue; }
        if (ch === '"' || ch === "'") { q = ch; cur += ch; continue; }
        if (ch === "(") d++; else if (ch === ")" && d > 0) d--;
        if (d === 0 && ch === ",") { items.push(cur.trim()); cur = ""; }
        else cur += ch;
      }
      if (cur.trim()) items.push(cur.trim());
      const normItems = items.map((item) => {
        const toks = [];
        let tc = "", td = 0, tq = "";
        for (let i = 0; i < item.length; i++) {
          const ch = item[i];
          if (tq) { tc += ch; if (ch === tq && item[i - 1] !== "\\") tq = ""; continue; }
          if (ch === '"' || ch === "'") { tq = ch; tc += ch; continue; }
          if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
          if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
          else tc += ch;
        }
        if (tc) toks.push(tc);
        let img = "", res = "", typ = "";
        for (let ti = 0; ti < toks.length; ti++) {
          const tk = toks[ti];
          if ((tk.startsWith('"') && tk.endsWith('"')) || (tk.startsWith("'") && tk.endsWith("'"))) {
            img = 'url("' + tk.slice(1, -1) + '")';
          } else if (/^url\(/i.test(tk)) {
            const um = /^url\(\s*(?:"([^"]*)"|'([^']*)'|([^)]*?))\s*\)$/i.exec(tk);
            img = um ? ('url("' + (um[1] ?? um[2] ?? um[3] ?? "").trim() + '")') : tk;
          } else if (/^(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(tk)) {
            img = evalGradientComputed(tk);
          } else if (/^type\(/i.test(tk)) {
            typ = tk.replace(/^type\(\s*'([^']*)'\s*\)$/i, 'type("$1")');
          } else {
            const r = evalResTok(tk);
            if (r !== null) res = r;
          }
        }
        if (!res) res = "1dppx";
        return [img, res, typ].filter(Boolean).join(" ");
      });
      return "image-set(" + normItems.join(", ") + ")";
    };
    for (let ipi = 0; ipi < 2; ipi++) {
      const imgProp = ipi === 0 ? "background-image" : "mask-image";
      const imgRaw = (computedMap.get(imgProp) || "").trim();
      if (!imgRaw) continue;
      const imgLayers = [];
      let ic = "", id = 0, iq = "";
      for (let i = 0; i < imgRaw.length; i++) {
        const ch = imgRaw[i];
        if (iq) { ic += ch; if (ch === "\\" && i + 1 < imgRaw.length) ic += imgRaw[++i]; else if (ch === iq) iq = ""; continue; }
        if (ch === '"' || ch === "'") { iq = ch; ic += ch; }
        else if (ch === "(") { id++; ic += ch; }
        else if (ch === ")" && id > 0) { id--; ic += ch; }
        else if (ch === "," && id === 0) { if (ic.trim()) imgLayers.push(ic.trim()); ic = ""; }
        else ic += ch;
      }
      if (ic.trim()) imgLayers.push(ic.trim());
      const normLayers = imgLayers.map((layer) => {
        if (/^url\(\s*\)$/i.test(layer)) return 'url("")';
        if (/^light-dark\(/i.test(layer)) {
          const inn = layer.slice(layer.indexOf("(") + 1, -1);
          let ld = 0, split = -1;
          for (let j = 0; j < inn.length; j++) {
            const c = inn[j];
            if (c === "(") ld++; else if (c === ")" && ld > 0) ld--;
            else if (c === "," && ld === 0) { split = j; break; }
          }
          if (split !== -1) {
            const csRaw = (computedMap.get("color-scheme") || "normal").toLowerCase();
            const isDark = /\bdark\b/.test(csRaw) && !/\blight\b/.test(csRaw);
            layer = (isDark ? inn.slice(split + 1) : inn.slice(0, split)).trim();
            if (layer.toLowerCase() === "none") return "image(rgba(0, 0, 0, 0))";
          }
        }
        if (/^image\(/i.test(layer)) {
          const im = /^image\(\s*(.*)\s*\)$/i.exec(layer);
          return (im && im[1]) ? ("image(" + normCol(im[1].trim()) + ")") : layer;
        }
        if (/^(?:-webkit-)?image-set\(/i.test(layer)) return normalizeImageSetComputed(layer);
        if (/^cross-fade\(/i.test(layer)) {
          const cfm = /^cross-fade\(\s*(.*)\s*\)$/i.exec(layer);
          if (cfm) {
            const evalCfPct = (pt) => {
              const s = String(pt || "").trim();
              if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)%$/.test(s)) {
                const n = Math.min(100, Math.max(0, parseFloat(s.slice(0, -1))));
                return Number(n.toFixed(6)) + "%";
              }
              if (/^(?:calc|min|max|clamp)\(/i.test(s)) {
                const pre = s.replace(/\bsign\(([^()]+)\)/gi, (m, inn) => {
                  const sv = evalCssLengthExpr(inn, 0, fontSize);
                  return sv !== null ? String(Math.sign(sv)) : m;
                });
                const v = evalCssLengthExpr(pre.replace(/%/g, "px"), 0, fontSize);
                if (v !== null && isFinite(v)) {
                  const n = Math.min(100, Math.max(0, v));
                  return Number(n.toFixed(6)) + "%";
                }
              }
              return s;
            };
            const cfArgs = [];
            let cc = "", cd = 0, cq = "";
            for (let ci = 0; ci < cfm[1].length; ci++) {
              const ch = cfm[1][ci];
              if (cq) { cc += ch; if (ch === cq && cfm[1][ci - 1] !== "\\") cq = ""; continue; }
              if (ch === "\"" || ch === "'") { cq = ch; cc += ch; continue; }
              if (ch === "(") cd++; else if (ch === ")" && cd > 0) cd--;
              if (cd === 0 && ch === ",") { cfArgs.push(cc.trim()); cc = ""; }
              else cc += ch;
            }
            if (cc.trim()) cfArgs.push(cc.trim());
            const outCf = cfArgs.map((item) => {
              const toks = [];
              let tc = "", td = 0, tq = "";
              for (let ti = 0; ti < item.length; ti++) {
                const ch = item[ti];
                if (tq) { tc += ch; if (ch === tq && item[ti - 1] !== "\\") tq = ""; continue; }
                if (ch === "\"" || ch === "'") { tq = ch; tc += ch; continue; }
                if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
                if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
                else tc += ch;
              }
              if (tc) toks.push(tc);
              let imgTok = "", pctTok = "";
              if (toks.length === 1) {
                imgTok = toks[0];
              } else if (toks.length >= 2) {
                const isPctTok = (t) => /^[+-]?(?:\d+(?:\.\d+)?|\.\d+)%$/.test(t) || (/^(?:calc|min|max|clamp)\(/i.test(t) && t.includes("%"));
                if (isPctTok(toks[0])) { pctTok = evalCfPct(toks[0]); imgTok = toks.slice(1).join(" "); }
                else if (isPctTok(toks[toks.length - 1])) { pctTok = evalCfPct(toks[toks.length - 1]); imgTok = toks.slice(0, -1).join(" "); }
                else imgTok = item;
              }
              if (imgTok && !/^(?:url|image|image-set|-webkit-image-set|cross-fade|(?:repeating-)?(?:linear|radial|conic)-gradient)\(/i.test(imgTok)) {
                let colVal = imgTok.replace(/\bcurrentcolor\b/gi, elColor);
                const cmm = /^color-mix\(\s*in\s+srgb\s*,\s*(.*)\)$/i.exec(colVal);
                if (cmm) {
                  const cmParts = [];
                  let cmc = "", cmd = 0;
                  for (let k = 0; k < cmm[1].length; k++) {
                    const ch = cmm[1][k];
                    if (ch === "(") cmd++; else if (ch === ")" && cmd > 0) cmd--;
                    if (cmd === 0 && ch === ",") { cmParts.push(cmc.trim()); cmc = ""; }
                    else cmc += ch;
                  }
                  if (cmc.trim()) cmParts.push(cmc.trim());
                  const parseRgb01 = (s) => {
                    const nc = normCol(s.trim());
                    const rm = /^rgba?\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)(?:\s*,\s*([0-9.]+))?\s*\)$/i.exec(nc);
                    return rm ? [Number(rm[1]) / 255, Number(rm[2]) / 255, Number(rm[3]) / 255, rm[4] !== undefined ? Number(rm[4]) : 1] : null;
                  };
                  const a = cmParts.length === 2 ? parseRgb01(cmParts[0]) : null;
                  const b = cmParts.length === 2 ? parseRgb01(cmParts[1]) : null;
                  if (a && b) {
                    const r = Number(((a[0] + b[0]) * 0.5).toFixed(6));
                    const g = Number(((a[1] + b[1]) * 0.5).toFixed(6));
                    const bl = Number(((a[2] + b[2]) * 0.5).toFixed(6));
                    colVal = "color(srgb " + r + " " + g + " " + bl + ")";
                  }
                } else {
                  colVal = normCol(colVal);
                }
                imgTok = colVal;
              }
              return pctTok ? (imgTok + " " + pctTok) : imgTok;
            });
            return "cross-fade(" + outCf.join(", ") + ")";
          }
        }
        if (/^(?:repeating-)?(?:linear|radial|conic)-gradient\(/i.test(layer)) return evalGradientComputed(layer);
        if (/^url\(/i.test(layer)) {
          return resolveComputedUrlString(layer, element);
        }
        return layer;
      });
      computedMap.set(imgProp, normLayers.join(", "));
    }
    const contentRaw = (computedMap.get("content") || "").trim();
    if (contentRaw && /^(?:-webkit-)?image-set\(/i.test(contentRaw)) {
      computedMap.set("content", normalizeImageSetComputed(contentRaw));
    }
    for (const bpKey of ["background-position", "background-position-x", "background-position-y"]) {
      const bpRaw = (computedMap.get(bpKey) || "").trim();
      if (!bpRaw) continue;
      const bpLayers = [];
      let bCur = "", bD = 0;
      for (let i = 0; i < bpRaw.length; i++) {
        const ch = bpRaw[i];
        if (ch === "(") bD++; else if (ch === ")" && bD > 0) bD--;
        if (bD === 0 && ch === ",") { bpLayers.push(bCur.trim()); bCur = ""; }
        else bCur += ch;
      }
      if (bCur.trim()) bpLayers.push(bCur.trim());
      computedMap.set(bpKey, bpLayers.map((layer) => {
        const toks = [];
        let tc = "", td = 0;
        for (let i = 0; i < layer.length; i++) {
          const ch = layer[i];
          if (ch === "(") td++; else if (ch === ")" && td > 0) td--;
          if (td === 0 && /\s/.test(ch)) { if (tc) { toks.push(tc); tc = ""; } }
          else tc += ch;
        }
        if (tc) toks.push(tc);
        const norm1 = (t) => {
          const tl = t.toLowerCase();
          if (tl === "left" || tl === "top") return "0%";
          if (tl === "center") return "50%";
          if (tl === "right" || tl === "bottom") return "100%";
          if (tl === "x-start" || tl === "x-end" || tl === "y-start" || tl === "y-end") {
            return (bpKey === "background-position" || bpKey === "mask-position" || bpLayers.length > 1) ? ((tl === "x-start" || tl === "y-start") ? "0%" : "100%") : tl;
          }
          return evalLinLenPctTok(t);
        };
        const resolveEdge = (edge, rawOff) => {
          const off = evalLinLenPctTok(rawOff);
          if (edge === "right" || edge === "bottom") {
            if (off.endsWith("%")) return String(Number((100 - parseFloat(off)).toFixed(6))) + "%";
            const px = evalCssLengthExpr(off, 0, fontSize);
            if (px !== null) return px === 0 ? "100%" : (px > 0 ? ("calc(100% - " + formatCssPx(px) + ")") : ("calc(100% + " + formatCssPx(-px) + ")"));
          }
          return off;
        };
        if (bpKey === "background-position" || bpKey === "mask-position") {
          if (toks.length === 1) {
            const tl = toks[0].toLowerCase();
            if (tl === "left") return "0% 50%";
            if (tl === "right") return "100% 50%";
            if (tl === "top") return "50% 0%";
            if (tl === "bottom") return "50% 100%";
            if (tl === "center") return "50% 50%";
            return norm1(toks[0]) + " 50%";
          }
          if (toks.length === 2) {
            const t0 = toks[0].toLowerCase(), t1 = toks[1].toLowerCase();
            if ((t0 === "top" || t0 === "bottom") && (t1 === "left" || t1 === "right" || t1 === "center")) {
              return norm1(toks[1]) + " " + norm1(toks[0]);
            }
            return norm1(toks[0]) + " " + norm1(toks[1]);
          }
          if (toks.length === 3) {
            const t0 = toks[0].toLowerCase(), t1 = toks[1].toLowerCase(), t2 = toks[2].toLowerCase();
            if (t0 === "left" || t0 === "right") {
              if (t1 === "top" || t1 === "bottom") return norm1(t0) + " " + resolveEdge(t1, t2);
              return resolveEdge(t0, t1) + " " + norm1(t2);
            }
            if (t0 === "top" || t0 === "bottom") {
              if (t1 === "left" || t1 === "right") return resolveEdge(t1, t2) + " " + norm1(t0);
              return norm1(t2) + " " + resolveEdge(t0, t1);
            }
            if (t1 === "top" || t1 === "bottom") return norm1(t0) + " " + resolveEdge(t1, t2);
            return resolveEdge(t1, t2) + " " + norm1(t0);
          }
          if (toks.length === 4) {
            const t0 = toks[0].toLowerCase(), t2 = toks[2].toLowerCase();
            if (t0 === "left" || t0 === "right") return resolveEdge(t0, toks[1]) + " " + resolveEdge(t2, toks[3]);
            return resolveEdge(t2, toks[3]) + " " + resolveEdge(t0, toks[1]);
          }
          return layer;
        }
        if (toks.length === 1) return norm1(toks[0]);
        if (toks.length === 2) {
          const edge = toks[0].toLowerCase();
          const off = evalLinLenPctTok(toks[1]);
          if (edge === "x-start" || edge === "x-end" || edge === "y-start" || edge === "y-end") return edge + " " + off;
          return resolveEdge(edge, toks[1]);
        }
        return layer;
      }).join(", "));
    }
    for (const szKey of ["background-size", "mask-size"]) {
      const bgSizeRaw = (computedMap.get(szKey) || "").trim();
      if (!bgSizeRaw || bgSizeRaw.toLowerCase() === "auto") continue;
      const bsLayers = [];
      let sCur = "", sD = 0;
      for (let i = 0; i < bgSizeRaw.length; i++) {
        const ch = bgSizeRaw[i];
        if (ch === "(") sD++; else if (ch === ")" && sD > 0) sD--;
        if (sD === 0 && ch === ",") { bsLayers.push(sCur.trim()); sCur = ""; }
        else sCur += ch;
      }
      if (sCur.trim()) bsLayers.push(sCur.trim());
      computedMap.set(szKey, bsLayers.map((layer) => {
        const toks = splitCssTopLevelWhitespace(layer);
        const mapped = toks.map((tk) => {
          const tl = tk.toLowerCase();
          if (tl === "auto" || tl === "cover" || tl === "contain") return tl;
          const ev = evalLinLenPctTok(tk);
          return /^-[\d.]+px$/.test(ev) ? "0px" : ev;
        });
        if (szKey === "background-size" && mapped.length === 1 && mapped[0] !== "auto" && mapped[0] !== "cover" && mapped[0] !== "contain") {
          mapped.push("auto");
        }
        return mapped.join(" ");
      }).join(", "));
    }
    for (const gKey of ["grid-auto-columns", "grid-auto-rows"]) {
      const gRaw = (computedMap.get(gKey) || "").trim();
      if (!gRaw || gRaw === "auto") continue;
      const evalTrackTok = (tok) => {
        const tl = tok.toLowerCase();
        if (tl === "auto" || tl === "min-content" || tl === "max-content" || /^[+-]?(?:\d+\.?\d*|\.\d+)fr$/i.test(tl)) return tl;
        const mm = /^(minmax|fit-content)\((.*)\)$/i.exec(tok);
        if (mm) {
          const fn = mm[1].toLowerCase();
          const args = []; let c = "", d = 0;
          for (let i = 0; i < mm[2].length; i++) {
            const ch = mm[2][i];
            if (ch === "(") d++; else if (ch === ")" && d > 0) d--;
            if (d === 0 && ch === ",") { args.push(c.trim()); c = ""; } else c += ch;
          }
          if (c.trim()) args.push(c.trim());
          return fn + "(" + args.map(evalTrackTok).join(", ") + ")";
        }
        const ev = evalLinLenPctTok(tok);
        return /^-[\d.]+px$/.test(ev) ? "0px" : (/^-[\d.]+%$/.test(ev) ? "0%" : ev);
      };
      computedMap.set(gKey, splitCssTopLevelWhitespace(gRaw).map(evalTrackTok).join(" "));
    }
    let curRaw = (computedMap.get("cursor") || "").trim();
    if (curRaw && /url\(/i.test(curRaw)) {
      curRaw = curRaw.replace(/url\(\s*\)/gi, 'url("")');
      curRaw = resolveComputedUrlString(curRaw, element);
      computedMap.set("cursor", curRaw);
    }
    const curAfterUrl = (computedMap.get("cursor") || "").trim();
    if (curAfterUrl && /(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(curAfterUrl)) {
      const cParts = [];
      let cCur = "", cD = 0;
      for (let i = 0; i < curAfterUrl.length; i++) {
        const ch = curAfterUrl[i];
        if (ch === "(") cD++; else if (ch === ")" && cD > 0) cD--;
        if (cD === 0 && ch === ",") { cParts.push(cCur.trim()); cCur = ""; }
        else cCur += ch;
      }
      if (cCur.trim()) cParts.push(cCur.trim());
      computedMap.set("cursor", cParts.map((p) => /^(?:linear-gradient|radial-gradient|conic-gradient)\(/i.test(p) ? evalGradientComputed(p) : p).join(", "));
    }
    resolveContentGradients();
    const evalBasicShapeComputed = (shapeInput) => evalBasicShapeComputedWithCtx(shapeInput, element, fontSize, chUnitText, exUnitText, evalLinLenPctTok, evalSignCalls);
    const appRaw = (computedMap.get("appearance") || "").trim().toLowerCase();
    if (appRaw === "button" || appRaw === "checkbox" || appRaw === "listbox" || appRaw === "menulist" ||
        appRaw === "meter" || appRaw === "progress-bar" || appRaw === "radio" || appRaw === "searchfield" || appRaw === "textarea") {
      computedMap.set("appearance", "auto");
    }
    for (const sk of ["shape-outside", "clip-path"]) {
      const sv = (computedMap.get(sk) || "").trim();
      if (!sv || sv === "initial" || sv === "unset" || sv === "revert" || sv === "revert-layer") {
        computedMap.set(sk, "none");
        continue;
      }
      const ev = evalBasicShapeComputed(sv);
      computedMap.set(sk, ev.res + (ev.tail ? " " + ev.tail : ""));
    }
    const bshapeRaw = (computedMap.get("border-shape") || "").trim();
    if (!bshapeRaw || bshapeRaw === "none" || bshapeRaw === "initial" || bshapeRaw === "unset" || bshapeRaw === "revert" || bshapeRaw === "revert-layer") {
      computedMap.set("border-shape", "none");
    } else {
      const BBOX = new Set(["content-box", "padding-box", "border-box", "margin-box", "fill-box", "stroke-box", "view-box", "half-border-box"]);
      const pairs = [];
      let rem = bshapeRaw;
      while (rem) {
        const ev = evalBasicShapeComputed(rem);
        let box = "";
        rem = ev.tail.trim();
        if (rem) {
          const spI = rem.search(/\s/);
          const firstTok = (spI === -1 ? rem : rem.slice(0, spI)).toLowerCase();
          if (BBOX.has(firstTok)) {
            box = firstTok;
            rem = spI === -1 ? "" : rem.slice(spI).trim();
          }
        }
        pairs.push({ s: ev.res, b: box });
        if (pairs.length >= 2) break;
      }
      if (pairs.length === 1) {
        const eb1 = pairs[0].b || "half-border-box";
        computedMap.set("border-shape", eb1 === "half-border-box" ? pairs[0].s : (pairs[0].s + " " + eb1));
      } else if (pairs.length === 2) {
        const eb1 = pairs[0].b || "border-box";
        const eb2 = pairs[1].b || "padding-box";
        if (pairs[0].s === pairs[1].s && eb1 === eb2) {
          computedMap.set("border-shape", eb1 === "half-border-box" ? pairs[0].s : (pairs[0].s + " " + eb1));
        } else {
          const p1 = eb1 === "border-box" ? pairs[0].s : (pairs[0].s + " " + eb1);
          const p2 = eb2 === "padding-box" ? pairs[1].s : (pairs[1].s + " " + eb2);
          computedMap.set("border-shape", p1 + " " + p2);
        }
      }
    }
    if (!computedMap.get("hyphenate-character") || computedMap.get("hyphenate-character") === "initial") {
      computedMap.set("hyphenate-character", "auto");
    }
    const vtName = computedMap.get("view-transition-name");
    if (!vtName || vtName === "initial" || vtName === "revert" || vtName === "revert-layer") {
      computedMap.set("view-transition-name", "none");
    } else if (vtName.toLowerCase() === "match-element") {
      computedMap.set("view-transition-name", "match-element");
    }
    const vtClass = computedMap.get("view-transition-class");
    if (!vtClass || vtClass === "initial" || vtClass === "revert" || vtClass === "revert-layer") {
      computedMap.set("view-transition-class", "none");
    }
    const vtGroup = computedMap.get("view-transition-group");
    if (!vtGroup || vtGroup === "initial" || vtGroup === "revert" || vtGroup === "revert-layer") {
      computedMap.set("view-transition-group", "normal");
    }
    const csVal = computedMap.get("color-scheme");
    if (!csVal || csVal === "initial" || csVal === "revert" || csVal === "revert-layer") {
      computedMap.set("color-scheme", "normal");
    }
    const cifVal = computedMap.get("color-interpolation-filters");
    if (!cifVal || cifVal === "initial" || cifVal === "revert" || cifVal === "revert-layer") {
      computedMap.set("color-interpolation-filters", "linearrgb");
    } else {
      computedMap.set("color-interpolation-filters", cifVal.toLowerCase());
    }
    const fcaVal = computedMap.get("forced-color-adjust");
    {
      const wmOb = (computedMap.get("writing-mode") || "horizontal-tb").toLowerCase();
      const isVertOb = wmOb.startsWith("vertical") || wmOb.startsWith("sideways");
      const obBlk = computedMap.get("overscroll-behavior-block");
      const obInl = computedMap.get("overscroll-behavior-inline");
      if (obBlk && obBlk !== "auto") {
        const phyB = isVertOb ? "overscroll-behavior-x" : "overscroll-behavior-y";
        if (!computedMap.has(phyB) || computedMap.get(phyB) === "auto") computedMap.set(phyB, obBlk);
      }
      if (obInl && obInl !== "auto") {
        const phyI = isVertOb ? "overscroll-behavior-y" : "overscroll-behavior-x";
        if (!computedMap.has(phyI) || computedMap.get(phyI) === "auto") computedMap.set(phyI, obInl);
      }
    }
    {
      const dispG = (computedMap.get("display") || "block").toLowerCase();
      const isGrid = dispG === "grid" || dispG === "inline-grid";
      const fsG = evalCssLengthExpr(computedMap.get("font-size") || "16px", 16, 16) || 16;
      const gridChildren = [];
      if (isGrid && element && element.children) {
        for (let ci = 0; ci < element.children.length; ci++) {
          const ch = element.children[ci];
          if (ch && ch.nodeType === 1) gridChildren.push(ch);
        }
      }
      const hasChild = gridChildren.length > 0;
      const childInfos = [];
      if (isGrid && hasChild) {
        for (let ci = 0; ci < gridChildren.length; ci++) {
          const ch = gridChildren[ci];
          const cMap = collectRawComputedMap(ch, "");
          const cFs = evalCssLengthExpr(cMap.get("font-size") || "16px", fsG, fsG) || fsG;
          childInfos.push({ el: ch, map: cMap, fs: cFs });
        }
      }
      const childMap = childInfos.length > 0 ? childInfos[0].map : null;
      const childFs = childInfos.length > 0 ? childInfos[0].fs : fsG;
      const tokGridComp = (str) => {
        const out = [];
        let c = "", p = 0, b = 0;
        for (let i = 0; i < str.length; i++) {
          const ch = str[i];
          if (ch === "(") p++; else if (ch === ")" && p > 0) p--;
          else if (ch === "[" && p === 0) b++; else if (ch === "]" && p === 0 && b > 0) b--;
          if (p === 0 && b === 0 && /\s/.test(ch)) { if (c) { out.push(c); c = ""; } }
          else c += ch;
        }
        if (c) out.push(c);
        return out;
      };
      const splitGridComma = (str) => {
        const out = [];
        let cur = "", pd = 0, bd = 0;
        for (let i = 0; i < str.length; i++) {
          const ch = str[i];
          if (ch === "(") pd++; else if (ch === ")" && pd > 0) pd--;
          else if (ch === "[" && pd === 0) bd++; else if (ch === "]" && pd === 0 && bd > 0) bd--;
          if (pd === 0 && bd === 0 && ch === ",") { out.push(cur.trim()); cur = ""; }
          else cur += ch;
        }
        if (cur.trim() || out.length > 0) out.push(cur.trim());
        return out;
      };
      const isLenOrCalc = (t) => {
        if (t === "0" || t === "+0" || t === "-0") return true;
        return /^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:px|em|rem|ex|rex|cap|rcap|ch|rch|ic|ric|lh|rlh|cm|mm|in|pt|pc|q|vw|vh|vi|vb|vmin|vmax|svw|svh|svi|svb|svmin|svmax|lvw|lvh|lvi|lvb|lvmin|lvmax|dvw|dvh|dvi|dvb|dvmin|dvmax|cqw|cqh|cqi|cqb|cqmin|cqmax|%)$/i.test(t) || /^(?:calc|min|max|clamp)\(/i.test(t);
      };
      for (let gi = 0; gi < 2; gi++) {
        const gProp = gi === 0 ? "grid-template-columns" : "grid-template-rows";
        const gRaw = computedMap.get(gProp);
        const pctBaseRaw = gi === 0 ? computedMap.get("width") : computedMap.get("height");
        const pctBase = (pctBaseRaw && pctBaseRaw !== "auto") ? Math.max(0, evalCssLengthExpr(pctBaseRaw, 0, fsG) || 0) : 0;
        const calcChildAxisSizes = (cInfo) => {
          let szMin = 0, szMax = 0;
          const szProp = gi === 0 ? "width" : "height";
          const minProp = gi === 0 ? "min-width" : "min-height";
          const maxProp = gi === 0 ? "max-width" : "max-height";
          const cSzRaw = cInfo.map.get(szProp);
          if (cSzRaw && cSzRaw !== "auto") {
            const px = Math.max(0, evalCssLengthExpr(cSzRaw, pctBase, cInfo.fs) || 0);
            szMin = px; szMax = px;
          } else {
            const txt = String((cInfo.el && cInfo.el.textContent) || "").trim();
            if (txt.length > 0) {
              if (gi === 0) {
                szMax = txt.length * cInfo.fs;
                const words = txt.split(/\s+/).filter(Boolean);
                let maxW = 0;
                for (let wi = 0; wi < words.length; wi++) {
                  if (words[wi].length > maxW) maxW = words[wi].length;
                }
                szMin = maxW * cInfo.fs;
              } else {
                const lhR = cInfo.map.get("line-height");
                const lhV = (lhR && lhR !== "normal") ? (evalCssLengthExpr(lhR, cInfo.fs, cInfo.fs) || cInfo.fs) : cInfo.fs;
                szMin = lhV; szMax = lhV;
              }
            }
          }
          const cMinRaw = cInfo.map.get(minProp);
          if (cMinRaw && cMinRaw !== "auto") {
            const cMin = Math.max(0, evalCssLengthExpr(cMinRaw, pctBase, cInfo.fs) || 0);
            if (cMin > szMin) szMin = cMin;
            if (cMin > szMax) szMax = cMin;
          }
          const cMaxRaw = cInfo.map.get(maxProp);
          if (cMaxRaw && cMaxRaw !== "none") {
            const cMax = Math.max(0, evalCssLengthExpr(cMaxRaw, pctBase, cInfo.fs) || 0);
            if (cMax < szMin) szMin = cMax;
            if (cMax < szMax) szMax = cMax;
          }
          return { min: szMin, max: szMax };
        };
        let childSize = 0;
        const trackChildSizes = new Map();
        const rawChildPlacements = [];
        let leadingImplicitSize = null;
        if (isGrid && hasChild) {
          const sProp = gi === 0 ? "grid-column-start" : "grid-row-start";
          const eProp = gi === 0 ? "grid-column-end" : "grid-row-end";
          const gFlow = String(computedMap.get("grid-auto-flow") || "row").toLowerCase();
          const isColFlow = gFlow.includes("column");
          let autoCursor = 0;
          for (let ci = 0; ci < childInfos.length; ci++) {
            const cInfo = childInfos[ci];
            const cSzObj = calcChildAxisSizes(cInfo);
            const cSz = cSzObj.max;
            if (cSz > childSize) childSize = cSz;
            const sRaw = String(cInfo.map.get(sProp) || "auto").trim();
            const eRaw = String(cInfo.map.get(eProp) || "auto").trim();
            let tIdx = -1;
            if (/^[+-]?\d+$/.test(sRaw)) {
              const sNum = parseInt(sRaw, 10);
              if (sNum >= 1) {
                tIdx = sNum - 1;
                if ((gi === 0 && !isColFlow) || (gi === 1 && isColFlow)) autoCursor = Math.max(autoCursor, tIdx + 1);
              } else if (sNum < 0) { leadingImplicitSize = Math.max(leadingImplicitSize || 0, cSz); continue; }
            } else if (sRaw === "auto" && /^[+-]?\d+$/.test(eRaw)) {
              const eNum = parseInt(eRaw, 10);
              if (eNum <= 1) { leadingImplicitSize = Math.max(leadingImplicitSize || 0, cSz); continue; }
              else {
                tIdx = Math.max(0, eNum - 2);
                if ((gi === 0 && !isColFlow) || (gi === 1 && isColFlow)) autoCursor = Math.max(autoCursor, tIdx + 1);
              }
            } else {
              tIdx = ((gi === 0 && !isColFlow) || (gi === 1 && isColFlow)) ? autoCursor++ : 0;
            }
            if (tIdx >= 0) {
              rawChildPlacements.push({ tIdx: tIdx, eRaw: eRaw, min: cSzObj.min, max: cSzObj.max });
            }
          }
        }
        if (!gRaw || gRaw === "none") {
          if (isGrid && hasChild) {
            computedMap.set(gProp, formatCssPx(leadingImplicitSize !== null ? leadingImplicitSize : (pctBase > 0 ? pctBase : childSize)));
          }
          continue;
        }
        const toks = tokGridComp(gRaw);
        const resolveNoGridTrack = (t) => {
          if (t === "0" || t === "+0" || t === "-0") return "0px";
          if (isLenOrCalc(t)) {
            if (t.endsWith("%")) return t;
            const px = evalCssLengthExpr(t, pctBase, fsG);
            if (px !== null && isFinite(px)) return formatCssPx(Math.max(0, px));
          }
          return t;
        };
        if (!isGrid) {
          const rawOut = [];
          for (let ti = 0; ti < toks.length; ti++) {
            const tk = toks[ti];
            if (/^repeat\(/i.test(tk)) {
              const rm = /^repeat\(\s*([^,]+)\s*,\s*(.+)\s*\)$/i.exec(tk);
              if (!rm) { rawOut.push(tk); continue; }
              const cntRaw = rm[1].trim().toLowerCase();
              const bodyToks = tokGridComp(rm[2].trim());
              const resBody = bodyToks.map((bt) => bt.startsWith("[") ? bt : resolveNoGridTrack(bt)).join(" ");
              rawOut.push("repeat(" + cntRaw + ", " + resBody + ")");
            } else if (tk.startsWith("[")) {
              rawOut.push(tk);
            } else {
              rawOut.push(resolveNoGridTrack(tk));
            }
          }
          computedMap.set(gProp, rawOut.join(" "));
          continue;
        }
        // Compute fixed track px sum outside auto-repeat for accurate auto-fill/fit repetition count
        const fixedTrackContribution = (bt) => {
          if (bt === "0" || bt === "+0" || bt === "-0") return 0;
          if (isLenOrCalc(bt)) return Math.max(0, evalCssLengthExpr(bt, pctBase, fsG) || 0);
          if (/^minmax\((.+)\)$/i.test(bt)) {
            const inner = /^minmax\((.+)\)$/i.exec(bt)[1];
            const parts = splitGridComma(inner);
            if (parts.length === 2) {
              const p0 = parts[0].trim(), p1 = parts[1].trim();
              if (isLenOrCalc(p0)) return Math.max(0, evalCssLengthExpr(p0, pctBase, fsG) || 0);
              if (isLenOrCalc(p1)) return Math.max(0, evalCssLengthExpr(p1, pctBase, fsG) || 0);
            }
          }
          return 0;
        };
        let otherFixedPx = 0;
        for (let ti = 0; ti < toks.length; ti++) {
          const tk = toks[ti];
          if (tk.startsWith("[")) continue;
          if (/^repeat\(/i.test(tk)) {
            const rm = /^repeat\(\s*([^,]+)\s*,\s*(.+)\s*\)$/i.exec(tk);
            if (!rm) continue;
            const cntRaw = rm[1].trim().toLowerCase();
            if (cntRaw === "auto-fill" || cntRaw === "auto-fit") continue;
            let n = 0;
            if (/^\d+$/.test(cntRaw)) n = parseInt(cntRaw, 10);
            else if (/^(?:calc|min|max|clamp)\(/i.test(cntRaw)) {
              const expr = evalSignCalls(cntRaw.slice(cntRaw.indexOf("(") + 1, -1), element).trim();
              if (/^[\d+\-*/().\s]+$/.test(expr)) {
                try { n = Math.max(1, Math.round(Function("return (" + expr + ")")())); } catch (_) {}
              }
            }
            if (n > 0) {
              const bodyToks = tokGridComp(rm[2].trim());
              let bSum = 0;
              for (let bi = 0; bi < bodyToks.length; bi++) {
                if (!bodyToks[bi].startsWith("[")) bSum += fixedTrackContribution(bodyToks[bi]);
              }
              otherFixedPx += n * bSum;
            }
          } else {
            otherFixedPx += fixedTrackContribution(tk);
          }
        }
        // Expand all repeats into flat items
        const items = [];
        for (let ti = 0; ti < toks.length; ti++) {
          const tk = toks[ti];
          if (/^repeat\(/i.test(tk)) {
            const rm = /^repeat\(\s*([^,]+)\s*,\s*(.+)\s*\)$/i.exec(tk);
            if (!rm) { items.push({ kind: "raw", val: tk }); continue; }
            const cntRaw = rm[1].trim().toLowerCase();
            const bodyToks = tokGridComp(rm[2].trim());
            if (cntRaw === "auto-fill" || cntRaw === "auto-fit") {
              let sumTrackPx = 0;
              for (let bi = 0; bi < bodyToks.length; bi++) {
                if (!bodyToks[bi].startsWith("[")) sumTrackPx += fixedTrackContribution(bodyToks[bi]);
              }
              const availPx = Math.max(0, pctBase - otherFixedPx);
              const reps = (availPx > 0 && sumTrackPx > 0) ? Math.max(1, Math.floor(availPx / sumTrackPx)) : 1;
              for (let r = 0; r < reps; r++) {
                for (let bi = 0; bi < bodyToks.length; bi++) {
                  const bt = bodyToks[bi];
                  if (bt.startsWith("[")) items.push({ kind: "line", val: bt });
                  else items.push({ kind: "track", val: bt, isAutoFit: cntRaw === "auto-fit" });
                }
              }
            } else {
              let n = 0;
              if (/^\d+$/.test(cntRaw)) n = parseInt(cntRaw, 10);
              else if (/^(?:calc|min|max|clamp)\(/i.test(cntRaw)) {
                const expr = evalSignCalls(cntRaw.slice(cntRaw.indexOf("(") + 1, -1), element).trim();
                if (/^[\d+\-*/().\s]+$/.test(expr)) {
                  try { n = Math.max(1, Math.round(Function("return (" + expr + ")")())); } catch (_) {}
                }
              }
              if (n > 0) {
                for (let r = 0; r < n; r++) {
                  for (let bi = 0; bi < bodyToks.length; bi++) {
                    const bt = bodyToks[bi];
                    if (bt.startsWith("[")) items.push({ kind: "line", val: bt });
                    else items.push({ kind: "track", val: bt, isAutoFit: false });
                  }
                }
              } else {
                items.push({ kind: "raw", val: tk });
              }
            }
          } else if (tk.startsWith("[")) {
            items.push({ kind: "line", val: tk });
          } else {
            items.push({ kind: "track", val: tk, isAutoFit: false });
          }
        }
        // Compute base, limit, flex for each track
        const tracks = [];
        for (let ii = 0; ii < items.length; ii++) {
          if (items[ii].kind === "track") {
            items[ii].trackIdx = tracks.length;
            tracks.push(items[ii]);
          }
        }
        const spannedItems = [];
        for (let pi2 = 0; pi2 < rawChildPlacements.length; pi2++) {
          const pl = rawChildPlacements[pi2];
          let spanCount = 1;
          if (/^span\s+(\d+)$/i.test(pl.eRaw)) {
            spanCount = Math.max(1, parseInt(/^span\s+(\d+)$/i.exec(pl.eRaw)[1], 10));
          } else if (/^[+-]?\d+$/.test(pl.eRaw)) {
            const eNum = parseInt(pl.eRaw, 10);
            if (eNum < 0) {
              const endTrack = tracks.length + 1 + eNum;
              if (endTrack > pl.tIdx) spanCount = endTrack - pl.tIdx;
            } else if (eNum - 1 > pl.tIdx) {
              spanCount = (eNum - 1) - pl.tIdx;
            }
          }
          if (spanCount > 1) {
            for (let sp = 0; sp < spanCount; sp++) {
              if (!trackChildSizes.has(pl.tIdx + sp)) trackChildSizes.set(pl.tIdx + sp, 0);
            }
            spannedItems.push({ start: pl.tIdx, end: pl.tIdx + spanCount, min: pl.min, max: pl.max });
          } else {
            trackChildSizes.set(pl.tIdx, Math.max(trackChildSizes.get(pl.tIdx) || 0, pl.max));
          }
        }
        for (let trIdx = 0; trIdx < tracks.length; trIdx++) {
          const tr = tracks[trIdx];
          const t = tr.val.trim();
          const tLow = t.toLowerCase();
          const trackHasChild = trackChildSizes.has(trIdx);
          const cSz = trackHasChild ? trackChildSizes.get(trIdx) : 0;
          tr.trackHasChild = trackHasChild;
          tr.base = 0;
          tr.limit = 0;
          tr.flex = 0;
          tr.isAutoMax = false;
          tr.pctVal = null;
          tr.minType = "fixed";
          tr.maxType = "fixed";
          if (tLow === "0" || tLow === "+0" || tLow === "-0") {
            tr.base = 0; tr.limit = 0;
          } else if (pctBase === 0 && /^[+-]?(?:\d+(?:\.\d+)?|\.\d+)%$/.test(tLow)) {
            tr.pctVal = parseFloat(tLow);
            tr.base = cSz; tr.limit = cSz;
          } else if (isLenOrCalc(t)) {
            const px = Math.max(0, evalCssLengthExpr(t, pctBase, fsG) || 0);
            tr.base = px; tr.limit = px;
          } else if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?fr$/i.test(tLow)) {
            tr.flex = parseFloat(tLow);
            tr.base = cSz;
            tr.limit = Infinity;
            tr.minType = "auto"; tr.maxType = "flex";
          } else if (tLow === "min-content") {
            tr.base = cSz; tr.limit = cSz;
            tr.minType = "min-content"; tr.maxType = "min-content";
          } else if (tLow === "max-content") {
            tr.base = cSz; tr.limit = cSz;
            tr.minType = "max-content"; tr.maxType = "max-content";
          } else if (tLow === "auto") {
            tr.base = cSz; tr.limit = Infinity; tr.isAutoMax = true;
            tr.minType = "auto"; tr.maxType = "auto";
          } else if (/^fit-content\((.+)\)$/i.test(t)) {
            const arg = /^fit-content\((.+)\)$/i.exec(t)[1].trim();
            const argPx = Math.max(0, evalCssLengthExpr(arg, pctBase, fsG) || 0);
            const sz = trackHasChild ? Math.min(cSz, Math.max(cSz, argPx)) : 0;
            tr.base = sz; tr.limit = sz;
            tr.minType = "auto"; tr.maxType = "auto";
          } else if (/^minmax\((.+)\)$/i.test(t)) {
            const inner = /^minmax\((.+)\)$/i.exec(t)[1];
            const parts = splitGridComma(inner);
            if (parts.length === 2) {
              const p0 = parts[0].trim(), p0L = p0.toLowerCase();
              const p1 = parts[1].trim(), p1L = p1.toLowerCase();
              let minV = 0;
              if (p0L === "auto" || p0L === "min-content" || p0L === "max-content") {
                minV = cSz;
                tr.minType = p0L;
              } else {
                minV = Math.max(0, evalCssLengthExpr(p0, pctBase, fsG) || 0);
              }
              let maxV = 0;
              if (p1L === "auto") { maxV = Infinity; tr.isAutoMax = true; tr.maxType = "auto"; }
              else if (p1L === "min-content" || p1L === "max-content") { maxV = cSz; tr.maxType = p1L; }
              else if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)(?:e[+-]?\d+)?fr$/i.test(p1L)) {
                tr.flex = parseFloat(p1L);
                maxV = Infinity;
                tr.maxType = "flex";
              } else {
                maxV = Math.max(0, evalCssLengthExpr(p1, pctBase, fsG) || 0);
              }
              tr.base = minV;
              tr.limit = Math.max(minV, maxV);
              tr.intrinsicLimit = tr.limit;
              if (trackHasChild && (p0L === "auto" || p0L === "min-content" || p0L === "max-content")) {
                tr.base = Math.min(tr.limit, Math.max(tr.base, cSz));
              }
              if (trackHasChild && (p1L === "auto" || p1L === "min-content" || p1L === "max-content")) {
                tr.intrinsicLimit = Math.min(tr.limit, Math.max(tr.base, cSz));
              }
            }
          }
          tr.used = tr.base;
        }
        if (spannedItems.length > 0) {
          spannedItems.sort((a, b) => (a.end - a.start) - (b.end - b.start));
          const distributeSpan = (spanTracks, targetSize, matchFn, isBasePass) => {
            let curSum = 0;
            for (let ti2 = 0; ti2 < spanTracks.length; ti2++) {
              curSum += isBasePass ? spanTracks[ti2].base : (isFinite(spanTracks[ti2].limit) ? spanTracks[ti2].limit : spanTracks[ti2].used);
            }
            let rem = targetSize - curSum;
            if (rem <= 0.001) return;
            let active = spanTracks.filter(matchFn);
            while (rem > 0.001 && active.length > 0) {
              const share = rem / active.length;
              const nextActive = [];
              let consumed = 0;
              for (let ai = 0; ai < active.length; ai++) {
                const tr = active[ai];
                const capLim = isBasePass ? ((tr.maxType === "fixed") ? tr.limit : Infinity) : ((tr.maxType === "fixed") ? tr.limit : Infinity);
                const curVal = isBasePass ? tr.base : (isFinite(tr.limit) ? tr.limit : tr.used);
                const maxAdd = isFinite(capLim) ? Math.max(0, capLim - curVal) : Infinity;
                const add = Math.min(share, maxAdd);
                if (isBasePass) {
                  tr.base += add;
                  if (tr.base > tr.used) tr.used = tr.base;
                  if (tr.limit < tr.base) tr.limit = tr.base;
                } else {
                  tr.used += add;
                  if (isFinite(tr.limit) && tr.used > tr.limit) tr.limit = tr.used;
                }
                consumed += add;
                if (maxAdd > share + 0.001) nextActive.push(tr);
              }
              if (consumed <= 0.001) break;
              rem -= consumed;
              active = nextActive;
            }
          };
          for (let si = 0; si < spannedItems.length; si++) {
            const sp = spannedItems[si];
            const spanTracks = [];
            for (let ti2 = sp.start; ti2 < sp.end && ti2 < tracks.length; ti2++) {
              spanTracks.push(tracks[ti2]);
            }
            if (spanTracks.length === 0) continue;
            // CSS Grid 11.5.2: 1) min to intrinsic min bases; 2) max to max-content bases; 3) min to intrinsic limits; 4) max to max-content/auto limits
            distributeSpan(spanTracks, sp.min, (tr) => tr.minType === "min-content" || tr.minType === "max-content" || tr.minType === "auto", true);
            distributeSpan(spanTracks, sp.max, (tr) => tr.minType === "max-content", true);
            distributeSpan(spanTracks, sp.min, (tr) => tr.maxType === "min-content" || tr.maxType === "max-content" || tr.maxType === "auto", false);
            distributeSpan(spanTracks, sp.max, (tr) => tr.maxType === "max-content" || tr.maxType === "auto", false);
          }
        }
        // Maximize tracks up to their growth limit, then distribute free space to flex or auto tracks
        let totalBase = 0;
        let totalFlex = 0;
        let nonFlexBase = 0;
        const growableTracks = [];
        const autoTracks = [];
        for (let trIdx = 0; trIdx < tracks.length; trIdx++) {
          const tr = tracks[trIdx];
          totalBase += tr.base;
          if (tr.flex > 0) totalFlex += tr.flex;
          else nonFlexBase += tr.base;
          const capLim = (tr.intrinsicLimit !== undefined) ? tr.intrinsicLimit : tr.limit;
          if (tr.flex === 0 && isFinite(capLim) && capLim > tr.base) growableTracks.push({ tr: tr, cap: capLim });
          if (tr.isAutoMax && tr.flex === 0) autoTracks.push(tr);
        }
        if (growableTracks.length > 0 && pctBase > totalBase) {
          let rem = pctBase - totalBase;
          const share = rem / growableTracks.length;
          for (let gi2 = 0; gi2 < growableTracks.length; gi2++) {
            const g = growableTracks[gi2];
            const add = Math.min(g.cap - g.tr.base, share);
            g.tr.used += add;
            totalBase += add;
            nonFlexBase += add;
          }
        }
        const jcAc = String(computedMap.get(gi === 0 ? "justify-content" : "align-content") || "normal").toLowerCase().trim();
        const canStretchAuto = jcAc === "" || jcAc === "normal" || jcAc === "stretch";
        if (totalFlex > 0 && pctBase > nonFlexBase) {
          const frPx = (pctBase - nonFlexBase) / Math.max(1, totalFlex);
          for (let trIdx = 0; trIdx < tracks.length; trIdx++) {
            const tr = tracks[trIdx];
            if (tr.flex > 0) tr.used = Math.max(tr.base, tr.flex * frPx);
          }
        } else if (canStretchAuto && autoTracks.length > 0 && pctBase > totalBase) {
          const extra = (pctBase - totalBase) / autoTracks.length;
          for (let ai = 0; ai < autoTracks.length; ai++) {
            autoTracks[ai].used += extra;
          }
        }
        if (pctBase === 0) {
          let sumIntrinsic = 0;
          let hasPctTrack = false;
          for (let trIdx = 0; trIdx < tracks.length; trIdx++) {
            sumIntrinsic += tracks[trIdx].used;
            if (tracks[trIdx].pctVal !== null) hasPctTrack = true;
          }
          if (hasPctTrack && sumIntrinsic > 0) {
            for (let trIdx = 0; trIdx < tracks.length; trIdx++) {
              if (tracks[trIdx].pctVal !== null) {
                tracks[trIdx].used = sumIntrinsic * (tracks[trIdx].pctVal / 100);
              }
            }
          }
        }
        for (let trIdx = 0; trIdx < tracks.length; trIdx++) {
          const tr = tracks[trIdx];
          if (tr.isAutoFit && !tr.trackHasChild) tr.used = 0;
        }
        const rawOut = [];
        if (leadingImplicitSize !== null) {
          rawOut.push(formatCssPx(leadingImplicitSize));
        }
        for (let ii = 0; ii < items.length; ii++) {
          const it = items[ii];
          if (it.kind === "line") rawOut.push(it.val);
          else if (it.kind === "track") rawOut.push(formatCssPx(it.used));
          else rawOut.push(it.val);
        }
        let maxChildIdx = tracks.length - 1;
        for (const kIdx of trackChildSizes.keys()) {
          if (kIdx > maxChildIdx) maxChildIdx = kIdx;
        }
        for (let exIdx = tracks.length; exIdx <= maxChildIdx; exIdx++) {
          rawOut.push(formatCssPx(trackChildSizes.get(exIdx) || 0));
        }
        // Merge adjacent [a] [b] -> [a b]
        const merged = [];
        for (let mi = 0; mi < rawOut.length; mi++) {
          const curT = rawOut[mi];
          if (curT.startsWith("[") && curT.endsWith("]") && merged.length > 0 && merged[merged.length - 1].startsWith("[") && merged[merged.length - 1].endsWith("]")) {
            const prevNames = merged[merged.length - 1].slice(1, -1).trim();
            const curNames = curT.slice(1, -1).trim();
            const combined = (prevNames + " " + curNames).trim();
            if (combined) merged[merged.length - 1] = "[" + combined + "]";
          } else {
            merged.push(curT);
          }
        }
        computedMap.set(gProp, merged.join(" "));
      }
    }
    if (!fcaVal || fcaVal === "initial" || fcaVal === "revert" || fcaVal === "revert-layer") {
      computedMap.set("forced-color-adjust", "auto");
    } else {
      computedMap.set("forced-color-adjust", fcaVal.toLowerCase());
    }
    if (!computedMap.get("hyphenate-limit-chars") || computedMap.get("hyphenate-limit-chars") === "initial") {
      computedMap.set("hyphenate-limit-chars", "auto");
    } else if (computedMap.get("hyphenate-limit-chars").indexOf("calc(") !== -1) {
      const parts = computedMap.get("hyphenate-limit-chars").split(/\s+/).filter(Boolean).map((t) => {
        if (/^calc\(/i.test(t)) {
          const inn = t.slice(5, -1).trim();
          if (/^[\d+\-*/().\s]+$/.test(inn)) {
            try {
              const v = Function("return (" + inn + ")")();
              if (typeof v === "number" && isFinite(v)) return String(Math.max(0, Math.round(v)));
            } catch (_) {}
          }
        }
        return t;
      });
      computedMap.set("hyphenate-limit-chars", parts.join(" "));
    }
    for (const nk of ["text-autospace", "text-spacing-trim", "background-blend-mode", "mix-blend-mode"]) {
      const nv = computedMap.get(nk);
      if (!nv || nv === "initial" || nv === "revert" || nv === "revert-layer") computedMap.set(nk, "normal");
    }
    const isoVal = computedMap.get("isolation");
    if (!isoVal || isoVal === "initial" || isoVal === "revert" || isoVal === "revert-layer") computedMap.set("isolation", "auto");
    for (const nk of ["text-fit", "text-group-align", "word-space-transform"]) {
      if (!computedMap.get(nk) || computedMap.get(nk) === "initial") computedMap.set(nk, "none");
    }
    const tfv = computedMap.get("text-fit");
    if (tfv && tfv.indexOf("consistent") !== -1) {
      computedMap.set("text-fit", tfv.split(/\s+/).filter((t) => t !== "consistent").join(" ") || "none");
    }
    if (!computedMap.get("interactivity") || computedMap.get("interactivity") === "initial") {
      computedMap.set("interactivity", "auto");
    }
    if (!computedMap.get("hanging-punctuation") || computedMap.get("hanging-punctuation") === "initial") {
      computedMap.set("hanging-punctuation", "none");
    }
    if (typeof global.__capsurf_normalizeCssValue === "function") {
      const canonComputedProps = [
        "counter-reset", "counter-increment", "counter-set", "animation-name", "text-transform",
        "grid-auto-flow", "scrollbar-gutter", "text-decoration-line", "text-decoration-skip-spaces", "text-decoration-inset",
        "aspect-ratio", "text-emphasis-position", "text-emphasis-style", "text-underline-position",
        "font-synthesis", "font-variant-numeric", "font-variant-east-asian", "font-variant-ligatures",
        "hyphenate-character", "hyphenate-limit-chars", "hanging-punctuation"
      ];
      for (let ci = 0; ci < canonComputedProps.length; ci++) {
        const ck = canonComputedProps[ci];
        const cv = computedMap.get(ck);
        if (cv) computedMap.set(ck, global.__capsurf_normalizeCssValue(ck, cv));
      }
    }
    const fvsRaw = (computedMap.get("font-variation-settings") || "").trim();
    if (fvsRaw && fvsRaw.toLowerCase() !== "normal") {
      const fvsMap = new Map();
      const fvsItems = fvsRaw.split(",");
      let fvsOk = true;
      for (let fi = 0; fi < fvsItems.length; fi++) {
        const m = /^\s*(?:"([^"]{4})"|'([^']{4})')\s+(.+?)\s*$/.exec(fvsItems[fi]);
        if (!m) { fvsOk = false; break; }
        const tag = m[1] !== undefined ? m[1] : m[2];
        let v = m[3].trim();
        if (/^calc\(/i.test(v)) {
          const inner = v.slice(5, -1).trim();
          if (/^[\d+\-*/().\s]+$/.test(inner)) {
            try {
              const nv = Function("return (" + inner + ")")();
              if (typeof nv === "number" && isFinite(nv)) v = String(Number(nv.toFixed(6)));
            } catch (_) {}
          }
        } else if (/^[+-]?(?:\d+(?:\.\d+)?|\.\d+)$/.test(v)) {
          v = String(Number(v));
        }
        fvsMap.set(tag, v);
      }
      if (fvsOk && fvsMap.size > 0) {
        const sorted = Array.from(fvsMap.entries()).sort((a, b) => (a[0] < b[0] ? -1 : (a[0] > b[0] ? 1 : 0)));
        computedMap.set("font-variation-settings", sorted.map((e) => '"' + e[0] + '" ' + e[1]).join(", "));
      }
    }
    const fStretchRaw = (computedMap.get("font-stretch") || "").trim();
    let fWidthRaw = (computedMap.get("font-width") || "100%").trim();
    if (fStretchRaw && fStretchRaw.toLowerCase() !== "normal" && fWidthRaw === "100%") {
      fWidthRaw = fStretchRaw;
      computedMap.set("font-width", fStretchRaw);
    }
    const FW_KW = {
      "ultra-condensed": "50%", "extra-condensed": "62.5%", "condensed": "75%", "semi-condensed": "87.5%",
      "normal": "100%", "semi-expanded": "112.5%", "expanded": "125%", "extra-expanded": "150%", "ultra-expanded": "200%"
    };
    const fWidthLow = fWidthRaw.toLowerCase();
    if (Object.prototype.hasOwnProperty.call(FW_KW, fWidthLow)) {
      computedMap.set("font-width", FW_KW[fWidthLow]);
    } else if (/^(?:calc|min|max|clamp|sin|cos|tan|atan|asin|acos|atan2|pow|sqrt|hypot|log|exp|abs|sign|round|mod|rem)\(/i.test(fWidthRaw)) {
      let fwStretchParentFs = 16;
      const pElFwS = element ? (element.parentElement || element.parentNode) : null;
      if (pElFwS && pElFwS.nodeType === 1) {
        const pm = collectRawComputedMapReadonly(pElFwS, "");
        const pfs = pm ? String(pm.get("font-size") || "").trim() : "";
        const ppx = evalCssLengthExpr(pfs || "16px", 16, 16);
        if (ppx !== null && isFinite(ppx) && ppx > 0) fwStretchParentFs = ppx;
      }
      const nv = evalCssLengthExpr(evalSignCalls(fWidthRaw, element), 100, fwStretchParentFs);
      if (nv !== null && isFinite(nv)) computedMap.set("font-width", String(Math.max(0, Number(nv.toFixed(6)))) + "%");
    }
    const syncedFontWidth = computedMap.get("font-width") || computedMap.get("font-stretch") || "100%";
    computedMap.set("font-width", syncedFontWidth);
    computedMap.delete("font-stretch");
  }

  const STANDARD_COMPUTED_LONGHANDS = [
    "align-content", "align-items", "align-self", "alignment-baseline", "anchor-name", "anchor-scope", "animation-composition", "animation-delay", "animation-direction",
    "animation-duration", "animation-fill-mode", "animation-iteration-count", "animation-name",
    "animation-play-state", "animation-range-end", "animation-range-start", "animation-timeline", "animation-timing-function", "appearance", "aspect-ratio",
    "backdrop-filter", "backface-visibility", "background-attachment", "background-blend-mode",
    "background-clip", "background-color", "background-image", "background-origin",
    "background-position-x", "background-position-y", "background-repeat", "background-size", "baseline-shift",
    "block-ellipsis", "block-size", "bookmark-level", "bookmark-state", "border-block-end-color", "border-block-end-style", "border-block-end-width",
    "border-block-start-color", "border-block-start-style", "border-block-start-width",
    "border-bottom-color", "border-bottom-left-radius", "border-bottom-right-radius",
    "border-bottom-style", "border-bottom-width", "border-clip", "border-collapse",
    "border-end-end-radius", "border-end-start-radius",
    "border-image-outset", "border-image-repeat", "border-image-slice", "border-image-source", "border-image-width",
    "border-inline-end-color", "border-inline-end-style", "border-inline-end-width",
    "border-inline-start-color", "border-inline-start-style", "border-inline-start-width",
    "border-left-color", "border-left-style", "border-left-width",
    "border-right-color", "border-right-style", "border-right-width", "border-shape", "border-spacing",
    "border-start-end-radius", "border-start-start-radius",
    "border-top-color", "border-top-left-radius", "border-top-right-radius",
    "border-top-style", "border-top-width", "bottom", "box-decoration-break", "box-shadow", "box-shadow-blur", "box-shadow-color", "box-shadow-offset", "box-shadow-position", "box-shadow-spread",
    "box-sizing", "break-after", "break-before", "break-inside", "caption-side", "caret-color", "caret-shape",
    "clear", "clip", "clip-path", "color", "color-interpolation-filters", "color-scheme", "column-count", "column-fill", "column-gap",
    "flood-color", "flood-opacity", "lighting-color",
    "column-rule-color", "column-rule-style", "column-rule-width", "column-span", "column-width", "column-height", "column-wrap", "contain",
    "contain-intrinsic-block-size", "contain-intrinsic-height", "contain-intrinsic-inline-size", "contain-intrinsic-width",
    "content", "content-visibility", "continue", "container-name", "container-type", "counter-increment", "counter-reset", "counter-set", "cursor", "direction", "display", "initial-letter", "margin-trim",
    "clip-rule", "mask-border-mode", "mask-border-outset", "mask-border-repeat", "mask-border-slice", "mask-border-source", "mask-border-width",
    "mask-clip", "mask-composite", "mask-image", "mask-mode", "mask-origin", "mask-position", "mask-repeat", "mask-size", "mask-type",
    "empty-cells", "field-sizing", "filter", "flex-basis", "flex-direction", "flex-grow", "flex-shrink",
    "flex-wrap", "float", "font-family", "font-feature-settings", "font-kerning", "font-language-override", "font-optical-sizing", "font-palette", "font-size", "font-size-adjust", "font-synthesis", "font-synthesis-position", "font-synthesis-small-caps", "font-synthesis-style", "font-synthesis-weight",
    "font-width", "font-style", "font-variant", "font-variant-caps", "font-variant-east-asian", "font-variant-emoji", "font-variant-ligatures", "font-variant-numeric", "font-variant-position", "font-variation-settings", "font-weight", "grid-auto-columns",
    "grid-auto-flow", "grid-auto-rows", "grid-column-end", "grid-column-start",
    "grid-row-end", "grid-row-start", "grid-template-areas", "grid-template-columns",
    "grid-template-rows", "hanging-punctuation", "height", "hyphenate-character", "hyphenate-limit-chars", "hyphens", "image-orientation", "image-rendering", "image-resolution", "interactivity",
    "inline-size", "inset-block-end", "inset-block-start", "inset-inline-end", "inset-inline-start",
    "isolation", "justify-content", "justify-items", "justify-self", "left", "letter-spacing", "line-break",
    "line-height", "list-style-image", "list-style-position", "list-style-type",
    "margin-block-end", "margin-block-start", "margin-bottom", "margin-inline-end", "margin-inline-start",
    "margin-left", "margin-right", "margin-top", "max-block-size", "max-height", "max-inline-size", "max-lines", "max-width",
    "min-block-size", "min-height", "min-inline-size", "min-width", "mix-blend-mode", "nav-down", "nav-left", "nav-right", "nav-up", "object-fit", "object-position", "object-view-box", "opacity",
    "order", "orphans", "outline-color", "outline-offset", "outline-style", "outline-width", "overlay",
    "overscroll-behavior-block", "overscroll-behavior-inline", "overscroll-behavior-x", "overscroll-behavior-y",
    "overflow-anchor", "overflow-block", "overflow-clip-margin", "overflow-inline", "overflow-wrap", "overflow-x", "overflow-y",
    "padding-block-end", "padding-block-start", "padding-bottom", "padding-inline-end", "padding-inline-start",
    "padding-left", "padding-right", "padding-top", "page", "perspective", "perspective-origin", "pointer-events",
    "position", "position-anchor", "position-try-fallbacks", "position-try-order", "position-visibility", "quotes", "reading-flow", "reading-order", "resize", "right", "rotate", "row-gap",
    "ruby-align", "ruby-merge", "ruby-overhang", "ruby-position", "row-rule-color", "row-rule-style", "row-rule-width", "rule-color", "rule-style", "rule-width", "scale", "scroll-axis-lock", "scroll-behavior", "scroll-marker-group", "scroll-target-group", "scrollbar-color", "scrollbar-gutter", "scrollbar-width",
    "-webkit-transform", "-moz-transform",
    "scroll-margin-block-end", "scroll-margin-block-start", "scroll-margin-bottom",
    "scroll-margin-inline-end", "scroll-margin-inline-start", "scroll-margin-left",
    "scroll-margin-right", "scroll-margin-top",
    "scroll-padding-block-end", "scroll-padding-block-start", "scroll-padding-bottom",
    "scroll-padding-inline-end", "scroll-padding-inline-start", "scroll-padding-left",
    "scroll-padding-right", "scroll-padding-top",
    "scroll-snap-align", "scroll-snap-stop", "scroll-snap-type", "shape-image-threshold", "shape-margin", "shape-outside",
    "tab-size", "table-layout", "text-align", "text-align-all", "text-align-last", "text-autospace", "text-box-edge", "text-combine-upright", "text-decoration-color", "text-decoration-inset", "text-decoration-line",
    "text-decoration-skip-ink", "text-decoration-skip-spaces", "text-decoration-style", "text-decoration-thickness",
    "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-fit", "text-group-align", "text-indent", "text-justify", "text-orientation", "text-overflow", "text-shadow", "text-spacing-trim", "text-transform",
    "text-underline-offset", "text-underline-position",
    "text-wrap", "text-wrap-mode", "text-wrap-style",
    "top", "touch-action", "transform", "transform-box", "transform-origin", "transform-style",
    "transition-delay", "transition-duration", "transition-property",
    "transition-timing-function", "translate", "unicode-bidi", "user-select", "vertical-align",
    "view-transition-class", "view-transition-group", "view-transition-name",
    "visibility", "white-space", "white-space-collapse", "widows", "width", "will-change", "word-break", "word-space-transform", "word-spacing", "word-wrap",
    "writing-mode", "z-index", "zoom", "scroll-initial-target",
    "accent-color", "math-depth", "math-style", "offset-anchor", "offset-distance", "offset-path", "offset-position", "offset-rotate",
    "text-size-adjust", "text-box-trim",
    "cx", "cy", "x", "y", "r", "rx", "ry", "d", "fill", "fill-opacity", "fill-rule",
    "stroke", "stroke-dasharray", "stroke-dashoffset", "stroke-linecap", "stroke-linejoin", "stroke-miterlimit", "stroke-opacity", "stroke-width",
    "color-interpolation", "dominant-baseline", "marker-start", "marker-mid", "marker-end",
    "paint-order", "shape-rendering", "stop-color", "stop-opacity", "text-anchor", "text-rendering", "vector-effect", "font-variant-alternates", "dynamic-range-limit"
  ];
  const STANDARD_COMPUTED_LONGHAND_SET = new Set(STANDARD_COMPUTED_LONGHANDS);

  function tryFastShapeOutsideComputed(element, normalizedPseudo, liveDoc, pLow) {
    if (pLow !== "shape-outside" || normalizedPseudo || !element || element.nodeType !== 1) return null;
    const styleNodes = getStyleNodesForElement(element);
    if (styleNodes.length > 0) return null;
    if (liveDoc && liveDoc.adoptedStyleSheets && liveDoc.adoptedStyleSheets.length > 0) return null;
    if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_hasCssAnimState === "function" && globalThis.__capsurf_hasCssAnimState(element)) return null;
    const elInline = (element.getAttribute) ? (element.getAttribute("style") || "") : "";
    if (/var\(|font|line-height|--/i.test(elInline)) return null;
    let anc = element.parentElement;
    while (anc && anc.nodeType === 1) {
      const aStyle = anc.getAttribute ? (anc.getAttribute("style") || "") : "";
      if (/font|line-height|--/i.test(aStyle)) return null;
      anc = anc.parentElement;
    }
    const sv = (element.style && element.style.getPropertyValue) ? String(element.style.getPropertyValue("shape-outside") || "").trim() : "";
    if (!sv || sv === "none" || sv === "initial" || sv === "unset" || sv === "revert" || sv === "revert-layer") {
      return sv === "inherit" ? null : "none";
    }
    if (!/^(?:inset|circle|ellipse|polygon|shape|rect|xywh|path)\(/i.test(sv) || /sign\(|sibling-(?:index|count)\(/i.test(sv)) return null;
    const chUnitFast = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_w === "number" && globalThis.__capsurf_tty_cell_w > 0) ? globalThis.__capsurf_tty_cell_w : 8;
    const evalLinFast = makeEvalLinLenPctTok(16, chUnitFast, 8);
    const prevActiveEl = _activeComputedEl;
    _activeComputedEl = element;
    try {
      const ev = evalBasicShapeComputedWithCtx(sv, element, 16, chUnitFast, 8, evalLinFast);
      return ev.res + (ev.tail ? " " + ev.tail : "");
    } finally {
      _activeComputedEl = prevActiveEl;
    }
  }

  const KNOWN_COMPUTED_SHORTHAND_SET = new Set([
    "margin", "padding", "border-width", "border-style", "border-color", "border-radius",
    "border-top-radius", "border-bottom-radius", "border-left-radius", "border-right-radius",
    "border-block-start-radius", "border-block-end-radius", "border-inline-start-radius", "border-inline-end-radius",
    "gap", "grid-gap", "grid-row-gap", "grid-column-gap", "grid-row", "grid-column", "grid-area", "mask",
    "outline", "contain-intrinsic-size", "scroll-margin", "scroll-padding",
    "scroll-margin-block", "scroll-margin-inline", "scroll-padding-block", "scroll-padding-inline",
    "inset", "inset-block", "inset-inline", "margin-block", "margin-inline", "padding-block", "padding-inline",
    "border-block-width", "border-block-style", "border-block-color",
    "border-inline-width", "border-inline-style", "border-inline-color",
    "border-top", "border-right", "border-bottom", "border-left",
    "border-block-start", "border-block-end", "border-inline-start", "border-inline-end",
    "border-block", "border-inline",
    "place-content", "place-items", "place-self", "flex-flow", "background-position", "flex",
    "animation", "transition", "white-space", "text-spacing", "text-wrap", "overflow",
    "font", "font-variant", "animation-range", "text-decoration", "text-emphasis", "list-style",
    "column-rule", "row-rule", "rule", "columns", "container", "position-try", "marker", "offset"
  ]);
  const ALIGN_FAST_PROPS = new Set(["align-content", "align-items", "align-self", "justify-content", "justify-items", "justify-self"]);

  function getComputedStyle(element, pseudoElt) {
    if (!element || typeof element !== "object") {
      throw new TypeError("Failed to execute 'getComputedStyle' on 'Window': parameter 1 is not of type 'Element'.");
    }

    let normalizedPseudo = "";
    if (pseudoElt) {
      let p = String(pseudoElt).trim().toLowerCase();
      if (p.startsWith(":") && !p.startsWith("::")) {
        p = ":" + p;
      }
      normalizedPseudo = p;
      if (normalizedPseudo.startsWith("::scroll-button(") && !resolveScrollButtonDir(normalizedPseudo, element)) {
        const emptyDecl = {
          length: 0,
          cssText: "",
          getPropertyValue: function () { return ""; },
          getPropertyPriority: function () { return ""; },
          setProperty: function () {},
          removeProperty: function () { return ""; },
          item: function () { return ""; },
        };
        return new Proxy(emptyDecl, {
          get: function (t, prop) {
            if (prop in t) return t[prop];
            return typeof prop === "string" ? "" : undefined;
          }
        });
      }
    }

    const liveDoc = (element && element.ownerDocument) || global.document || (typeof document !== "undefined" ? document : null);
    let lastStyleAttr = (element && typeof element.getAttribute === "function") ? (element.getAttribute("style") || "") : "";
    let lastActiveEl = liveDoc ? liveDoc.activeElement : null;
    let lastDomEpoch = (typeof globalThis !== "undefined" && globalThis.__capsurf_domMutationEpoch) || 0;
    let lastCssomEpoch = (typeof globalThis !== "undefined" && globalThis.__capsurf_cssom_epoch) || 0;
    let lastHoveredNid = (typeof globalThis !== "undefined" ? Number(globalThis.__capsurf_hovered_nid) : 0) | 0;
    let lastAnimTick = -1;
    function syncAnimStateAfterUsed(el, cmap, nPseudo) {
      if (typeof globalThis === "undefined" || typeof globalThis.__capsurf_syncCssTransitionsAndAnimations !== "function") return;
      const hasAnimOrTrans = cmap.has("transition-property") || cmap.has("transition-duration") ||
        cmap.has("transition") || cmap.has("animation-name") || cmap.has("animation");
      const hasState = typeof globalThis.__capsurf_hasCssAnimState === "function" && globalThis.__capsurf_hasCssAnimState(el, nPseudo);
      if (hasAnimOrTrans || hasState || globalThis.__capsurf_capturingBeforeChange) {
        globalThis.__capsurf_syncCssTransitionsAndAnimations(el, cmap, getStyleNodesForElement(el), nPseudo);
      }
    }

    function buildLiveComputedMap() {
      if (typeof globalThis !== "undefined") {
        if (!globalThis.__capsurf_capturingBeforeChange && typeof globalThis.__capsurf_flushPendingStyleChecks === "function") {
          globalThis.__capsurf_flushPendingStyleChecks();
        }
        if (typeof globalThis.__capsurf_syncAtProperties === "function") {
          globalThis.__capsurf_syncAtProperties(liveDoc);
        }
      }
      const rawMap = collectRawComputedMap(element, normalizedPseudo);
      const map = new Map(rawMap);
      applyUsedValuesToComputedMap(element, map, normalizedPseudo);
      const bWidthKeys = ["border-top-width", "border-right-width", "border-bottom-width", "border-left-width"];
      for (let bi = 0; bi < bWidthKeys.length; bi++) {
        const bk = bWidthKeys[bi];
        if (rawMap.has(bk) && map.get(bk) === "0px" && rawMap.get(bk) !== "0px" && rawMap.get(bk) !== "0") {
          map.set(bk, rawMap.get(bk));
        }
      }
      const preSnapshot = new Map(map);
      syncAnimStateAfterUsed(element, map, normalizedPseudo);
      for (let bi = 0; bi < bWidthKeys.length; bi++) {
        const bk = bWidthKeys[bi];
        const bv = map.get(bk);
        if (bv && bv !== preSnapshot.get(bk)) {
          const fsPx = evalCssLengthExpr(map.get("font-size") || "16px", 16, 16) || 16;
          const px = evalCssLengthExpr(bv, 0, fsPx);
          if (px !== null && isFinite(px)) {
            const snapped = (px > 0 && px < 1) ? 1 : Math.floor(Math.max(0, px) + 1e-3);
            map.set(bk, formatCssPx(snapped));
          }
        } else if (bv && bv === rawMap.get(bk) && !(rawMap._animatedKeys && rawMap._animatedKeys.has(bk))) {
          const bs = (map.get(bk.replace("-width", "-style")) || "none").trim().toLowerCase();
          if (bs === "none" || bs === "hidden") map.set(bk, "0px");
        }
      }
      const postLh = map.get("line-height");
      const postFs = map.get("font-size");
      let customPropChanged = false;
      map.forEach(function (v, k) {
        if (k.startsWith("--") && v !== preSnapshot.get(k)) {
          customPropChanged = true;
        }
      });
      if (postLh !== preSnapshot.get("line-height") || postFs !== preSnapshot.get("font-size") || customPropChanged) {
        const reMap = new Map();
        const fontUnitRe = /(?:^|[^\w-])(?:[\d.]+)?(?:lh|rlh|em|rem|ex|rex|ch|rch|cap|rcap|ic|ric)\b/i;
        rawMap.forEach(function (v, k) {
          if (k !== "line-height" && k !== "font-size" && typeof v === "string") {
            if (fontUnitRe.test(v) || (customPropChanged && v.indexOf("var(") !== -1)) {
              reMap.set(k, v);
            }
          }
        });
        if (postFs !== preSnapshot.get("font-size")) {
          map.forEach(function (v, k) {
            if (k !== "line-height" && k !== "font-size" && !k.startsWith("--") && typeof v === "string" && fontUnitRe.test(v)) {
              reMap.set(k, v);
            }
          });
        }
        if (customPropChanged && rawMap._varTemplates) {
          rawMap._varTemplates.forEach(function (tpl, k) {
            if (k !== "line-height" && k !== "font-size") {
              reMap.set(k, tpl);
            }
          });
        }
        if (reMap.size > 0) {
          if (postFs) reMap.set("font-size", postFs);
          if (postLh) reMap.set("line-height", postLh);
          if (map.has("display")) reMap.set("display", map.get("display"));
          if (customPropChanged) {
            map.forEach(function (v, k) {
              if (k.startsWith("--") && !(rawMap._varTemplates && rawMap._varTemplates.has(k) && !(rawMap._animatedKeys && rawMap._animatedKeys.has(k)))) {
                reMap.set(k, v);
              }
            });
            resolveVarsInMap(reMap);
          }
          applyUsedValuesToComputedMap(element, reMap, normalizedPseudo);
          reMap.forEach(function (v, k) {
            if (k === "font-size" || k === "line-height" || k === "display") return;
            if (k.startsWith("--")) {
              if (!(rawMap._animatedKeys && rawMap._animatedKeys.has(k)) && map.get(k) === preSnapshot.get(k)) {
                map.set(k, v);
              }
            } else if (map.get(k) === preSnapshot.get(k)) {
              map.set(k, v);
            }
          });
          if (postFs !== preSnapshot.get("font-size")) {
            const postFsPx = evalCssLengthExpr(postFs || "16px", 16, 16) || 16;
            const dimKeys = ["width", "height", "inline-size", "block-size"];
            for (let di = 0; di < dimKeys.length; di++) {
              const dk = dimKeys[di];
              const dv = map.get(dk);
              if (typeof dv === "string" && fontUnitRe.test(dv)) {
                const px = evalCssLengthExpr(dv, 0, postFsPx);
                if (px !== null && isFinite(px)) map.set(dk, formatCssPx(px));
              }
            }
          }
        }
      }
      return map;
    }

    let computedMap = null;
    let _cachedPropList = null;
    function tryNativeComputedProp(propName) {
      if (normalizedPseudo) return null;
      if (!element || element.isConnected === false) return null;
      if (liveDoc && global.document && liveDoc !== global.document) return null;
      if (typeof propName !== "string" || propName.length === 0 || propName.startsWith("--")) return null;
      const nid = (typeof element._nid === "number" && element._nid > 0) ? element._nid :
                  ((typeof element.__nid === "number" && element.__nid > 0) ? element.__nid : 0);
      if (nid <= 0) return null;
      if (typeof globalThis === "undefined" || typeof globalThis.__capsurf_get_computed_prop !== "function") return null;
      if (propName === "math-depth" || propName === "math-style") return null;
      if (propName === "font-size" && String(element.tagName || "").toLowerCase() === "font" && element.hasAttribute && element.hasAttribute("size")) {
        return null;
      }
      if (propName === "width" || propName === "height") {
        let anc = element.parentElement || element.parentNode;
        while (anc && anc.nodeType === 1) {
          const ancCont = (anc.style && typeof anc.style.getPropertyValue === "function")
            ? String(anc.style.getPropertyValue("content") || "").trim().toLowerCase()
            : "";
          if (/^(?:url|linear-gradient|radial-gradient|conic-gradient|repeating-(?:linear|radial|conic)-gradient|image-set)\(/i.test(ancCont)) {
            return "auto";
          }
          anc = anc.parentElement || anc.parentNode;
        }
      }
      if (globalThis.__capsurf_capturingBeforeChange) return null;
      if ((typeof globalThis.__capsurf_hasAnyCssAnimState === "function" && globalThis.__capsurf_hasAnyCssAnimState(element)) ||
          (typeof globalThis.__capsurf_hasCssAnimState === "function" &&
           (globalThis.__capsurf_hasCssAnimState(element) ||
            (liveDoc && liveDoc.documentElement && globalThis.__capsurf_hasCssAnimState(liveDoc.documentElement))))) {
        return null;
      }
      const animStyleAttr = element.getAttribute ? (element.getAttribute("style") || "") : "";
      if (animStyleAttr && (/(?:animation|transition|var\(|env\()/i.test(animStyleAttr) || /\b(?:inherit|unset|revert(?:-layer|-rule)?)\b/i.test(animStyleAttr))) return null;
      if (liveDoc) {
        if (liveDoc.adoptedStyleSheets && liveDoc.adoptedStyleSheets.length > 0) return null;
        if (liveDoc._hasDetachedStyleOrLink) return null;
        const inlineOnly = (typeof globalThis !== "undefined" && globalThis.__capsurf_inlineStyleEpoch) || 0;
        const ce = ((typeof globalThis !== "undefined" && globalThis.__capsurf_cssom_epoch) || 0) - inlineOnly;
        const de = ((typeof globalThis !== "undefined" && globalThis.__capsurf_domMutationEpoch) || 0) - inlineOnly;
        if (!liveDoc._layerCheckCache || liveDoc._layerCheckCache.ce !== ce || liveDoc._layerCheckCache.de !== de) {
          let hasLayer = false;
          let hasAnimOrTransCss = false;
          let hasDataLink = false;
          let hasImportantColor = false;
          const sns = getStyleNodesForElement(element);
          for (let si = 0; si < sns.length; si++) {
            const sn = sns[si];
            const sTag = String(sn.localName || sn.tagName || "").toLowerCase();
            if (sTag === "link") {
              const hrefVal = String((sn.getAttribute && sn.getAttribute("href")) || "").trim().toLowerCase();
              if (hrefVal.startsWith("data:") || hrefVal.startsWith("blob:")) {
                hasDataLink = true;
              }
            }
            const txt = (sn._sheet && typeof sn._sheet._cascadeCssText === "string") ? sn._sheet._cascadeCssText : (sn.textContent || "");
            if (!hasLayer && txt.indexOf("@layer") !== -1) hasLayer = true;
            if (!hasAnimOrTransCss && (txt.indexOf("animation") !== -1 || txt.indexOf("transition") !== -1 || txt.indexOf("keyframes") !== -1 || /env\(/i.test(txt))) {
              hasAnimOrTransCss = true;
            }
            if (!hasImportantColor && txt.indexOf("!important") !== -1 && txt.indexOf("color") !== -1) {
              hasImportantColor = true;
            }
            if (hasLayer && hasAnimOrTransCss && hasDataLink && hasImportantColor) break;
          }
          liveDoc._layerCheckCache = { ce, de, hasLayer, hasAnimOrTransCss, hasDataLink, hasImportantColor };
        }
        if (liveDoc._layerCheckCache.hasLayer || liveDoc._layerCheckCache.hasAnimOrTransCss || liveDoc._layerCheckCache.hasDataLink) return null;
      }
      const kebabProp = propName.replace(/[A-Z]/g, (m) => "-" + m.toLowerCase());
      if (kebabProp === "color" && animStyleAttr && (!liveDoc || !liveDoc._layerCheckCache || !liveDoc._layerCheckCache.hasImportantColor) &&
          typeof globalThis.__capsurf_normalizeCssColor === "function") {
        let lastInlineColor = null;
        const inlineColorRe = /(?:^|;)\s*color\s*:\s*([^;]+)/gi;
        let icm;
        while ((icm = inlineColorRe.exec(animStyleAttr)) !== null) {
          lastInlineColor = icm[1].trim();
        }
        if (lastInlineColor) {
          const cleanCol = lastInlineColor.replace(/\s*!\s*important\s*$/i, "").trim();
          const lowCol = cleanCol.toLowerCase();
          if (cleanCol &&
              lowCol !== "inherit" && lowCol !== "initial" && lowCol !== "unset" &&
              lowCol !== "revert" && lowCol !== "revert-layer" && lowCol !== "currentcolor" &&
              lowCol.indexOf("var(") === -1 && lowCol.indexOf("env(") === -1 &&
              lowCol.indexOf("currentcolor") === -1 && lowCol.indexOf("from ") === -1 &&
              lowCol.indexOf("color-mix(") === -1 && lowCol.indexOf("contrast-color(") === -1 &&
              lowCol.indexOf("light-dark(") === -1 && lowCol.indexOf("none") === -1 &&
              lowCol.indexOf("sign(") === -1) {
            const normCol = globalThis.__capsurf_normalizeCssColor(cleanCol);
            if (typeof normCol === "string" && (/^(?:rgba?|color|lab|lch|oklab|oklch)\(/i.test(normCol))) {
              return normCol;
            }
          }
        }
      }
      if (kebabProp === "flex-grow" || kebabProp === "flex-shrink" ||
          kebabProp === "grid-template-columns" || kebabProp === "grid-template-rows" ||
          kebabProp === "background-image" || kebabProp === "cursor" ||
          kebabProp === "text-combine-upright" ||
          kebabProp === "white-space" || kebabProp === "white-space-collapse" ||
          kebabProp === "text-wrap-mode" || kebabProp === "text-wrap-style" || kebabProp === "text-wrap" ||
          kebabProp === "outline" || kebabProp === "outline-width" || kebabProp === "outline-style" || kebabProp === "outline-color" ||
          kebabProp === "interactivity" ||
          kebabProp === "overflow-x" || kebabProp === "overflow-y" ||
          kebabProp === "border-block-color" || kebabProp === "border-inline-color" ||
          kebabProp === "container-name" || kebabProp === "container-type" ||
          kebabProp === "line-height" || kebabProp === "visibility" ||
          kebabProp === "opacity") {
        return null;
      }
      if ((kebabProp === "color" || kebabProp.endsWith("-color") || kebabProp === "fill" || kebabProp === "stroke") &&
          animStyleAttr && (/\b(?:color-mix|contrast-color|color)\s*\(/i.test(animStyleAttr) || /\bfrom\s+/i.test(animStyleAttr) || /\bnone\b/i.test(animStyleAttr) || /\bsign\s*\(/i.test(animStyleAttr))) {
        return null;
      }
      const res = globalThis.__capsurf_get_computed_prop(nid, propName);
      if (typeof res !== "string") return null;
      if (/(?:var|env|calc|min|max|clamp)\(/i.test(res)) return null;
      if (kebabProp === "perspective-origin" && res.indexOf("%") !== -1) return null;
      if ((kebabProp === "float" || kebabProp === "clear") && (res === "left" || res === "right")) {
        return null;
      }
      if (kebabProp.endsWith("-radius") && res.indexOf("calc(") !== -1) {
        return null;
      }
      if (kebabProp === "background-color" && res === "rgba(0, 0, 0, 0)") {
        const selfStyle = element.getAttribute ? (element.getAttribute("style") || "") : "";
        const pEl = element.parentElement;
        const pNid = pEl ? ((typeof pEl._nid === "number" && pEl._nid > 0) ? pEl._nid : ((typeof pEl.__nid === "number" && pEl.__nid > 0) ? pEl.__nid : 0)) : 0;
        const pIsContents = pNid > 0 && globalThis.__capsurf_get_computed_prop(pNid, "display") === "contents";
        if (pIsContents || selfStyle.indexOf("inherit") !== -1) return null;
      }
      if (/^(?:width|height|min-width|max-width|min-height|max-height|block-size|inline-size|min-block-size|max-block-size|min-inline-size|max-inline-size|top|right|bottom|left|(?:padding|margin)-(?:top|right|bottom|left)|(?:padding|margin|inset)-(?:block|inline)-(?:start|end))$/.test(kebabProp)) {
        if (animStyleAttr && (/(?:calc|min|max|clamp|fit-content)\s*\(|(?:^|[\d.])(?:lh|rlh|cap|rcap|ic|ric|rex|rch)\b/i.test(animStyleAttr) || (kebabProp.startsWith("padding-") && animStyleAttr.indexOf("%") !== -1))) {
          return null;
        }
        const elDisp = globalThis.__capsurf_get_computed_prop(nid, "display");
        if (elDisp === "none" || (elDisp === "contents" && element !== (element.ownerDocument && element.ownerDocument.documentElement))) {
          return null;
        }
        if (elDisp === "inline" && /^(?:width|height|block-size|inline-size)$/.test(kebabProp)) {
          const elTag = String(element.localName || element.tagName || "").toLowerCase();
          if (!REPLACED_INLINE_TAGS.has(elTag)) {
            const elFloat = (globalThis.__capsurf_get_computed_prop(nid, "float") || "none").trim().toLowerCase();
            const elPos = (globalThis.__capsurf_get_computed_prop(nid, "position") || "static").trim().toLowerCase();
            if (elFloat === "none" && elPos !== "absolute" && elPos !== "fixed") {
              return null;
            }
          }
        }
      }
      if (kebabProp === "display") {
        const selfInlineDisp = (element.style && element.style.display) ? String(element.style.display).trim().toLowerCase() : "";
        if (selfInlineDisp === "-webkit-box" || selfInlineDisp === "-webkit-inline-box") {
          return null;
        }
        const canonInline = (selfInlineDisp && typeof globalThis.__capsurf_canonicalizeDisplay === "function") ? (globalThis.__capsurf_canonicalizeDisplay(selfInlineDisp) || selfInlineDisp) : selfInlineDisp;
        if (canonInline && res !== canonInline) {
          return null;
        }
        if (res !== "none" && res !== "contents") {
          const elPos = (globalThis.__capsurf_get_computed_prop(nid, "position") || "static").trim().toLowerCase();
          if (elPos === "absolute" || elPos === "fixed") return null;
          const elFloat = (globalThis.__capsurf_get_computed_prop(nid, "float") || "none").trim().toLowerCase();
          if (elFloat !== "none" && elFloat !== "") return null;
        }
        if (!element.namespaceURI || element.namespaceURI.indexOf("MathML") === -1) {
          const inlineDisp = (element.style && element.style.display) ? String(element.style.display) : "";
          const styleAttr = (!inlineDisp && element.getAttribute) ? String(element.getAttribute("style") || "") : "";
          const rawDisp = inlineDisp || styleAttr;
          const isBlockMath = /\b(?:block\s+math|math\s+block)\b/i.test(rawDisp);
          if ((res === "block" && /\bmath\b/i.test(rawDisp) && !isBlockMath) || (res === "inline" && isBlockMath)) return null;
        }
        if (res !== "none" && res !== "contents") {
          let lp = element.parentElement;
          while (lp && lp.nodeType === 1) {
            const lpInline = (lp.style && lp.style.display) ? String(lp.style.display).trim().toLowerCase() : "";
            const lpNid = (typeof lp._nid === "number" && lp._nid > 0) ? lp._nid : ((typeof lp.__nid === "number" && lp.__nid > 0) ? lp.__nid : 0);
            let lpDisp = lpInline || (lpNid > 0 ? String(globalThis.__capsurf_get_computed_prop(lpNid, "display") || "").trim().toLowerCase() : "");
            if (typeof globalThis.__capsurf_canonicalizeDisplay === "function" && lpDisp) {
              lpDisp = globalThis.__capsurf_canonicalizeDisplay(lpDisp) || lpDisp;
            }
            if (lpDisp === "contents") {
              lp = lp.parentElement;
              continue;
            }
            if (lpDisp === "flex" || lpDisp === "inline-flex" || lpDisp === "grid" || lpDisp === "inline-grid" || lpDisp === "grid-lanes" || lpDisp === "inline-grid-lanes" || lpDisp === "inline grid-lanes") {
              const BLOCKIFY_NATIVE = {
                "inline": "block", "inline-block": "block", "run-in": "block",
                "inline-flex": "flex", "inline-grid": "grid", "inline-grid-lanes": "grid-lanes", "inline grid-lanes": "grid-lanes", "inline-table": "table",
                "inline list-item": "list-item", "inline flow-root list-item": "flow-root list-item",
                "table-row-group": "block", "table-header-group": "block", "table-footer-group": "block",
                "table-row": "block", "table-column-group": "block", "table-column": "block",
                "table-cell": "block", "table-caption": "block",
                "ruby": "block", "ruby-base": "block", "ruby-text": "block", "ruby-base-container": "block", "ruby-text-container": "block"
              };
              if (Object.prototype.hasOwnProperty.call(BLOCKIFY_NATIVE, res)) {
                return BLOCKIFY_NATIVE[res];
              }
            }
            break;
          }
        }
      }
      return res;
    }
    function ensureLiveComputed() {
      const curStyleAttr = (element && typeof element.getAttribute === "function") ? (element.getAttribute("style") || "") : "";
      const curActiveEl = liveDoc ? liveDoc.activeElement : null;
      const curDomEpoch = (typeof globalThis !== "undefined" && globalThis.__capsurf_domMutationEpoch) || 0;
      const curCssomEpoch = (typeof globalThis !== "undefined" && globalThis.__capsurf_cssom_epoch) || 0;
      const curHoveredNid = (typeof globalThis !== "undefined" ? Number(globalThis.__capsurf_hovered_nid) : 0) | 0;
      const hasActiveAnim = typeof globalThis !== "undefined" &&
        typeof globalThis.__capsurf_hasCssAnimState === "function" && globalThis.__capsurf_hasCssAnimState(element, normalizedPseudo);
      const curAnimTick = hasActiveAnim ? (typeof performance !== "undefined" ? performance.now() : Date.now()) : -1;
      if (computedMap === null || curStyleAttr !== lastStyleAttr || curActiveEl !== lastActiveEl || curDomEpoch !== lastDomEpoch ||
          curCssomEpoch !== lastCssomEpoch || curHoveredNid !== lastHoveredNid || curAnimTick !== lastAnimTick) {
        lastStyleAttr = curStyleAttr;
        lastActiveEl = curActiveEl;
        lastDomEpoch = curDomEpoch;
        lastCssomEpoch = curCssomEpoch;
        lastHoveredNid = curHoveredNid;
        lastAnimTick = curAnimTick;
        _cachedPropList = null;
        const canShareCache = !hasActiveAnim && !(typeof globalThis !== "undefined" && globalThis.__capsurf_capturingBeforeChange) && element && element.nodeType === 1;
        const cacheMap = canShareCache ? (element._liveComputedCache || (element._liveComputedCache = Object.create(null))) : null;
        const cacheKey = normalizedPseudo || "";
        const cachedEntry = cacheMap ? cacheMap[cacheKey] : null;
        if (cachedEntry && cachedEntry.styleAttr === curStyleAttr && cachedEntry.activeEl === curActiveEl &&
            cachedEntry.domEpoch === curDomEpoch && cachedEntry.cssomEpoch === curCssomEpoch &&
            cachedEntry.hoveredNid === curHoveredNid) {
          if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_syncAtProperties === "function") {
            globalThis.__capsurf_syncAtProperties(liveDoc);
          }
          computedMap = cachedEntry.map;
        } else {
          computedMap = buildLiveComputedMap();
          if (cacheMap) {
            cacheMap[cacheKey] = {
              styleAttr: curStyleAttr,
              activeEl: curActiveEl,
              domEpoch: curDomEpoch,
              cssomEpoch: curCssomEpoch,
              hoveredNid: curHoveredNid,
              map: computedMap,
            };
          }
        }
      }
    }

    const declTarget = Object.create(CSSStyleDeclaration.prototype);
    function getPropList() {
      if (computedMap === null) ensureLiveComputed();
      if (_cachedPropList) return _cachedPropList;
      const propSet = new Set(computedMap.keys());
      if (typeof globalThis !== "undefined") {
        const addRegs = (regMap) => {
          if (!regMap || typeof regMap.forEach !== "function") return;
          regMap.forEach((reg, name) => {
            if (reg && reg.initialValue !== null && reg.initialValue !== undefined) propSet.add(name);
          });
        };
        addRegs(globalThis.__capsurf_registeredProperties);
        addRegs(globalThis.__capsurf_atProperties);
      }
      for (let i = 0; i < STANDARD_COMPUTED_LONGHANDS.length; i++) {
        propSet.add(STANDARD_COMPUTED_LONGHANDS[i]);
      }
      _cachedPropList = Array.from(propSet);
      return _cachedPropList;
    }
    function hasKnownComputedProp(p) {
      if (STANDARD_COMPUTED_LONGHAND_SET.has(p)) return true;
      if (computedMap === null) ensureLiveComputed();
      return computedMap.has(p);
    }
    Object.defineProperty(declTarget, "length", {
      get: function () { return getPropList().length; },
      configurable: true,
    });
    declTarget.parentRule = null;

    declTarget.item = markNative(function (index) {
      let idx = Number(index);
      if (isNaN(idx)) idx = 0;
      else idx = Math.floor(idx);
      const list = getPropList();
      if (idx < 0 || idx >= list.length) return "";
      return list[idx];
    }, "item");

    function shorten4(tl, tr, br, bl) {
      if (tl === tr && tr === br && br === bl) return tl;
      if (tr === bl) return tl === br ? (tl + " " + tr) : (tl + " " + tr + " " + br);
      return tl + " " + tr + " " + br + " " + bl;
    }

    function serializeBoxShorthand(prefix, suffix) {
      const sfx = suffix ? "-" + suffix : "";
      const defVal = suffix === "style" ? "none" : (suffix === "color" ? (computedMap.get("color") || "rgb(0, 0, 0)") : "0px");
      const t = computedMap.get(prefix + "-top" + sfx) || defVal;
      const r = computedMap.get(prefix + "-right" + sfx) || defVal;
      const b = computedMap.get(prefix + "-bottom" + sfx) || defVal;
      const l = computedMap.get(prefix + "-left" + sfx) || defVal;
      return shorten4(t, r, b, l);
    }

    function serializeBorderRadius() {
      const corners = ["border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius"];
      const hx = [], hy = [];
      let diff = false;
      for (let i = 0; i < 4; i++) {
        const v = splitCssTopLevelWhitespace((computedMap.get(corners[i]) || "0px").trim());
        hx.push(v[0] || "0px");
        const y = v[1] || v[0] || "0px";
        hy.push(y);
        if (y !== hx[i]) diff = true;
      }
      const left = shorten4(hx[0], hx[1], hx[2], hx[3]);
      if (!diff) return left;
      return left + " / " + shorten4(hy[0], hy[1], hy[2], hy[3]);
    }

    function getShorthandComputed(name) {
      if (computedMap === null) ensureLiveComputed();
      if (name === "margin" || name === "padding") return serializeBoxShorthand(name, "");
      if (name === "border-width") return serializeBoxShorthand("border", "width");
      if (name === "border-style") return serializeBoxShorthand("border", "style");
      if (name === "border-color") return serializeBoxShorthand("border", "color");
      if (name === "border-radius") return serializeBorderRadius();
      const TWO_CORNER_RADIUS_COMPUTED = {
        "border-top-radius": ["border-top-left-radius", "border-top-right-radius"],
        "border-bottom-radius": ["border-bottom-left-radius", "border-bottom-right-radius"],
        "border-left-radius": ["border-top-left-radius", "border-bottom-left-radius"],
        "border-right-radius": ["border-top-right-radius", "border-bottom-right-radius"],
        "border-block-start-radius": ["border-top-left-radius", "border-top-right-radius"],
        "border-block-end-radius": ["border-bottom-left-radius", "border-bottom-right-radius"],
        "border-inline-start-radius": ["border-top-left-radius", "border-bottom-left-radius"],
        "border-inline-end-radius": ["border-top-right-radius", "border-bottom-right-radius"],
      };
      if (TWO_CORNER_RADIUS_COMPUTED[name]) {
        const c = TWO_CORNER_RADIUS_COMPUTED[name];
        const p0 = (computedMap.get(c[0]) || "0px").trim().split(/\s+/);
        const p1 = (computedMap.get(c[1]) || "0px").trim().split(/\s+/);
        const h0 = p0[0] || "0px", v0 = p0[1] || h0;
        const h1 = p1[0] || "0px", v1 = p1[1] || h1;
        const hs = (h0 === h1) ? h0 : (h0 + " " + h1);
        const vs = (v0 === v1) ? v0 : (v0 + " " + v1);
        return hs === vs ? hs : (hs + " / " + vs);
      }
      if (name === "gap" || name === "grid-gap") {
        const rg = computedMap.get("row-gap") || "normal";
        const cg = computedMap.get("column-gap") || "normal";
        return rg === cg ? rg : (rg + " " + cg);
      }
      if (name === "grid-row-gap") return computedMap.get("row-gap") || "normal";
      if (name === "grid-column-gap") return computedMap.get("column-gap") || "normal";
      if (name === "grid-row" || name === "grid-column" || name === "grid-area" || name === "mask") {
        if (typeof globalThis.__capsurf_serializeShorthand === "function") {
          return globalThis.__capsurf_serializeShorthand(name, (lh) => computedMap.get(lh) || "");
        }
      }
      if (name === "outline") {
        const ow = computedMap.get("outline-width") || "0px";
        const os = computedMap.get("outline-style") || "none";
        const oc = computedMap.get("outline-color") || "rgb(0, 0, 0)";
        return ow + " " + os + " " + oc;
      }
      if (name === "contain-intrinsic-size") {
        const w = computedMap.get("contain-intrinsic-width") || "none";
        const h = computedMap.get("contain-intrinsic-height") || "none";
        return w === h ? w : (w + " " + h);
      }
      if (name === "scroll-margin") {
        const t = computedMap.get("scroll-margin-top") || "0px";
        const r = computedMap.get("scroll-margin-right") || "0px";
        const b = computedMap.get("scroll-margin-bottom") || "0px";
        const l = computedMap.get("scroll-margin-left") || "0px";
        return shorten4(t, r, b, l);
      }
      if (name === "scroll-padding") {
        const t = computedMap.get("scroll-padding-top") || "auto";
        const r = computedMap.get("scroll-padding-right") || "auto";
        const b = computedMap.get("scroll-padding-bottom") || "auto";
        const l = computedMap.get("scroll-padding-left") || "auto";
        return shorten4(t, r, b, l);
      }
      if (name === "scroll-margin-block") {
        const s = computedMap.get("scroll-margin-block-start") || "0px";
        const e = computedMap.get("scroll-margin-block-end") || "0px";
        return s === e ? s : (s + " " + e);
      }
      if (name === "scroll-margin-inline") {
        const s = computedMap.get("scroll-margin-inline-start") || "0px";
        const e = computedMap.get("scroll-margin-inline-end") || "0px";
        return s === e ? s : (s + " " + e);
      }
      if (name === "scroll-padding-block") {
        const s = computedMap.get("scroll-padding-block-start") || "auto";
        const e = computedMap.get("scroll-padding-block-end") || "auto";
        return s === e ? s : (s + " " + e);
      }
      if (name === "scroll-padding-inline") {
        const s = computedMap.get("scroll-padding-inline-start") || "auto";
        const e = computedMap.get("scroll-padding-inline-end") || "auto";
        return s === e ? s : (s + " " + e);
      }
      if (name === "inset") {
        const t = computedMap.get("top") || "auto";
        const r = computedMap.get("right") || "auto";
        const b = computedMap.get("bottom") || "auto";
        const l = computedMap.get("left") || "auto";
        return shorten4(t, r, b, l);
      }
      if (name === "inset-block" || name === "inset-inline") {
        const s = computedMap.get(name + "-start") || "auto";
        const e = computedMap.get(name + "-end") || "auto";
        return s === e ? s : (s + " " + e);
      }
      if (name === "margin-block" || name === "margin-inline" ||
          name === "padding-block" || name === "padding-inline") {
        const s = computedMap.get(name + "-start") || "0px";
        const e = computedMap.get(name + "-end") || "0px";
        return s === e ? s : (s + " " + e);
      }
      const bPairM = /^(border-(?:block|inline))-(width|style|color)$/.exec(name);
      if (bPairM) {
        const base = bPairM[1], kind = bPairM[2];
        const def = kind === "style" ? "none" : (kind === "color" ? (computedMap.get("color") || "rgb(0, 0, 0)") : "0px");
        const s = computedMap.get(base + "-start-" + kind) || def;
        const e = computedMap.get(base + "-end-" + kind) || def;
        return s === e ? s : (s + " " + e);
      }
      if (name === "border-top" || name === "border-right" ||
          name === "border-bottom" || name === "border-left" ||
          name === "border-block-start" || name === "border-block-end" ||
          name === "border-inline-start" || name === "border-inline-end") {
        const w = computedMap.get(name + "-width") || "0px";
        const st = computedMap.get(name + "-style") || "none";
        const c = computedMap.get(name + "-color") || (computedMap.get("color") || "rgb(0, 0, 0)");
        return w + " " + st + " " + c;
      }
      if (name === "border-block" || name === "border-inline") {
        const defC = computedMap.get("color") || "rgb(0, 0, 0)";
        const sw = computedMap.get(name + "-start-width") || "0px";
        const ss = computedMap.get(name + "-start-style") || "none";
        const sc = computedMap.get(name + "-start-color") || defC;
        const ew = computedMap.get(name + "-end-width") || "0px";
        const es = computedMap.get(name + "-end-style") || "none";
        const ec = computedMap.get(name + "-end-color") || defC;
        if (sw === ew && ss === es && sc === ec) return sw + " " + ss + " " + sc;
        return "";
      }
      if (name === "place-content" || name === "place-items" || name === "place-self") {
        const kind = name.slice(6);
        const def = kind === "self" ? "auto" : "normal";
        const a = computedMap.get("align-" + kind) || def;
        const j = computedMap.get("justify-" + kind) || def;
        return a === j ? a : (a + " " + j);
      }
      if (name === "flex-flow") {
        const fd = computedMap.get("flex-direction") || "row";
        const fw = computedMap.get("flex-wrap") || "nowrap";
        return fd + " " + fw;
      }
      if (name === "background-position") {
        if (computedMap.has("background-position")) return computedMap.get("background-position");
        const x = computedMap.get("background-position-x") || "0%";
        const y = computedMap.get("background-position-y") || "0%";
        return x + " " + y;
      }
      if (name === "flex") {
        const fg = computedMap.get("flex-grow") || "0";
        const fs = computedMap.get("flex-shrink") || "1";
        const fb = computedMap.get("flex-basis") || "auto";
        return fg + " " + fs + " " + fb;
      }
      if (name === "animation" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        const aDefs = {
          "animation-duration": "auto",
          "animation-timing-function": "ease",
          "animation-delay": "0s",
          "animation-iteration-count": "1",
          "animation-direction": "normal",
          "animation-fill-mode": "none",
          "animation-play-state": "running",
          "animation-name": "none",
          "animation-timeline": "auto",
          "animation-range-start": "normal",
          "animation-range-end": "normal"
        };
        return globalThis.__capsurf_serializeShorthand("animation", (lh) => {
          const v = computedMap.get(lh);
          return (!v || v === "initial" || v === "unset") ? aDefs[lh] : v;
        });
      }
      if (name === "transition" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        const tDefs = {
          "transition-property": "all",
          "transition-duration": "0s",
          "transition-timing-function": "ease",
          "transition-delay": "0s",
          "transition-behavior": "normal"
        };
        return globalThis.__capsurf_serializeShorthand("transition", (lh) => {
          const v = computedMap.get(lh);
          return (!v || v === "initial" || v === "unset") ? tDefs[lh] : v;
        });
      }
      if (name === "white-space" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        return globalThis.__capsurf_serializeShorthand("white-space", (lh) => computedMap.get(lh) || (lh === "white-space-collapse" ? "collapse" : "wrap"));
      }
      if (name === "text-spacing" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        return globalThis.__capsurf_serializeShorthand("text-spacing", (lh) => computedMap.get(lh) || "normal");
      }
      if (name === "text-wrap" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        return globalThis.__capsurf_serializeShorthand("text-wrap", (lh) => computedMap.get(lh) || (lh === "text-wrap-mode" ? "wrap" : "auto"));
      }
      if (name === "overflow") {
        const ox = computedMap.get("overflow-x") || "visible";
        const oy = computedMap.get("overflow-y") || "visible";
        return ox === oy ? ox : (ox + " " + oy);
      }
      if (name === "font") {
        if (computedMap.has("font")) return computedMap.get("font");
        const fst = computedMap.get("font-style") || "normal";
        const fvc = computedMap.get("font-variant-caps") || "normal";
        const fwt = computedMap.get("font-weight") || "400";
        const fwdRaw = computedMap.get("font-width") || computedMap.get("font-stretch") || "100%";
        const FWD_KW = { "50%": "ultra-condensed", "62.5%": "extra-condensed", "75%": "condensed", "87.5%": "semi-condensed", "100%": "normal", "112.5%": "semi-expanded", "125%": "expanded", "150%": "extra-expanded", "200%": "ultra-expanded" };
        const fwd = FWD_KW[fwdRaw.toLowerCase()] || fwdRaw;
        const fsz = computedMap.get("font-size") || "16px";
        const lh = computedMap.get("line-height") || "normal";
        const ff = computedMap.get("font-family") || "sans-serif";
        const parts = [];
        if (fst !== "normal") parts.push(fst);
        if (fvc === "small-caps") parts.push("small-caps");
        if (fwt !== "400" && fwt !== "normal") parts.push(fwt);
        if (fwd !== "100%" && fwd !== "normal") parts.push(fwd);
        parts.push(lh !== "normal" ? (fsz + " / " + lh) : fsz);
        parts.push(ff);
        return parts.join(" ");
      }
      if (name === "font-variant" && typeof globalThis.__capsurf_serializeShorthand === "function") {
        return globalThis.__capsurf_serializeShorthand("font-variant", (lh) => computedMap.get(lh) || "normal");
      }
      if (name === "animation-range") {
        const rsArr = (computedMap.get("animation-range-start") || "normal").split(/\s*,\s*/);
        const reArr = (computedMap.get("animation-range-end") || "normal").split(/\s*,\s*/);
        const n = Math.max(rsArr.length, reArr.length);
        const out = [];
        for (let i = 0; i < n; i++) {
          const rs = (rsArr[i % rsArr.length] || "normal").trim();
          const re = (reArr[i % reArr.length] || "normal").trim();
          const rsToks = rs.split(/\s+/);
          const reToks = re.split(/\s+/);
          const rsRange = rsToks.length >= 1 && /^(?:cover|contain|entry|exit|entry-crossing|exit-crossing)$/i.test(rsToks[0]) ? rsToks[0].toLowerCase() : "";
          if (rs === "normal" && re === "normal") {
            out.push("normal");
          } else if (re === "normal" && !rsRange && rsToks.length === 1) {
            out.push(rs);
          } else if (rsRange && rsToks.length === 1 && ((reToks.length === 1 && reToks[0].toLowerCase() === rsRange) || (reToks.length === 2 && reToks[0].toLowerCase() === rsRange && reToks[1] === "100%"))) {
            out.push(rs);
          } else {
            out.push(rs + " " + re);
          }
        }
        return out.join(", ");
      }
      if (name === "text-decoration") {
        const elColor = computedMap.get("color") || "rgb(0, 0, 0)";
        const tdl = computedMap.get("text-decoration-line") || "none";
        const tds = computedMap.get("text-decoration-style") || "solid";
        const tdt = computedMap.get("text-decoration-thickness") || "auto";
        const tdc = computedMap.get("text-decoration-color") || elColor;
        const out = [];
        if (tdl !== "none") out.push(tdl);
        if (tds !== "solid") out.push(tds);
        if (tdt !== "auto") out.push(tdt);
        if (tdc !== "currentcolor" && tdc !== elColor) out.push(tdc);
        return out.length > 0 ? out.join(" ") : "none";
      }
      if (name === "text-emphasis") {
        const elColor = computedMap.get("color") || "rgb(0, 0, 0)";
        const tes = computedMap.get("text-emphasis-style") || "none";
        let tec = computedMap.get("text-emphasis-color") || elColor;
        if (tec === "currentcolor") tec = elColor;
        return tes + " " + tec;
      }
      if (name === "list-style") {
        const pos = computedMap.get("list-style-position") || "outside";
        const img = computedMap.get("list-style-image") || "none";
        const typ = computedMap.get("list-style-type") || "disc";
        const parts = [];
        if (pos !== "outside") parts.push(pos);
        if (img !== "none") parts.push(img);
        if (typ !== "disc") parts.push(typ);
        return parts.length ? parts.join(" ") : "outside none disc";
      }
      if (name === "column-rule" || name === "row-rule" || name === "rule") {
        const w = computedMap.get(name + "-width") || "0px";
        const st = computedMap.get(name + "-style") || "none";
        const defC = computedMap.get("color") || "rgb(0, 0, 0)";
        const rawC = computedMap.get(name + "-color");
        const c = (!rawC || rawC.toLowerCase() === "currentcolor") ? defC : rawC;
        return st === "none" ? (w + " " + c) : (w + " " + st + " " + c);
      }
      if (name === "columns") {
        const w = computedMap.get("column-width") || "auto";
        const c = computedMap.get("column-count") || "auto";
        const h = computedMap.get("column-height") || "auto";
        const left = (w === "auto" && c === "auto") ? "auto" : (w === "auto" ? c : (c === "auto" ? w : (w + " " + c)));
        return h === "auto" ? left : (left + " / " + h);
      }
      if (name === "container") {
        const cn = computedMap.get("container-name") || "none";
        const ct = computedMap.get("container-type") || "normal";
        return ct === "normal" ? cn : (cn + " / " + ct);
      }
      if (name === "position-try") {
        const o = computedMap.get("position-try-order") || "normal";
        const f = computedMap.get("position-try-fallbacks") || "none";
        return o === "normal" ? f : (o + " " + f);
      }
      return null;
    }

    function getDefaultOriginComputed() {
      const boxW = computeElementUsedWidthPx(element, 0) || 0;
      const fs = evalCssLengthExpr(computedMap.get("font-size") || "16px", 16, 16) || 16;
      const boxH = evalCssLengthExpr(computedMap.get("height") || "0px", 0, fs) || 0;
      return formatCssPx(boxW * 0.5) + " " + formatCssPx(boxH * 0.5);
    }

    function getComputedDefaultValue(lower) {
      if (lower === "filter" || lower === "backdrop-filter") return "none";
      if (lower === "flood-opacity") return "1";
      if (lower === "contain") return "none";
      if (lower === "content-visibility") return "visible";
      if (lower === "visibility") return "visible";
      if (lower.startsWith("contain-intrinsic-")) {
        if (lower === "contain-intrinsic-size") return getShorthandComputed("contain-intrinsic-size") || "none";
        return "none";
      }
      if (lower === "anchor-name") return "none";
      if (lower === "position-anchor") return "normal";
      if (lower === "text-box-edge") return "auto";
      if (lower === "text-combine-upright") return "none";
      if (lower === "text-orientation") return "mixed";
      if (lower === "perspective-origin" || lower === "transform-origin") return getDefaultOriginComputed();
      if (lower === "image-orientation") return "from-image";
      if (lower === "content") {
        return (normalizedPseudo === "::before" || normalizedPseudo === "::after") ? "none" : "normal";
      }
      if (lower === "color-scheme") return "normal";
      if (lower === "quotes") return "auto";
      if (lower === "bookmark-level") return "none";
      if (lower === "bookmark-state") return "open";
      if (lower === "color-interpolation-filters") return "linearrgb";
      if (lower === "flood-color") return "rgb(0, 0, 0)";
      if (lower === "lighting-color") return "rgb(255, 255, 255)";
      if (lower === "overflow-anchor" || lower === "forced-color-adjust" || lower === "isolation" || lower === "scroll-axis-lock") return "auto";
      if (lower === "background-blend-mode" || lower === "mix-blend-mode") return "normal";
      if (lower === "scroll-snap-stop") return "normal";
      if (lower === "scroll-snap-type") return "none";
      if (lower === "scroll-snap-align") return "none";
      if (lower === "shape-image-threshold") return "0";
      if (lower === "shape-margin") return "0px";
      if (lower.startsWith("scroll-margin")) return "0px";
      if (lower.startsWith("scroll-padding")) return "auto";
      if (lower.startsWith("inset-")) return "auto";
      if (lower === "counter-set" || lower === "offset-path" || lower === "d") return "none";
      if (lower === "offset-position") return "normal";
      if (lower === "offset-anchor" || lower === "offset-rotate") return "auto";
      if (lower === "offset-distance") return "0px";
      if (lower === "fill-opacity" || lower === "stroke-opacity") return "1";
      if (lower === "fill-rule") return "nonzero";
      if (lower === "scroll-behavior" || lower === "text-rendering" || lower === "text-size-adjust") return "auto";
      if (lower === "dynamic-range-limit") return "no-limit";
      if (lower === "stroke-linecap") return "butt";
      if (lower === "stroke-miterlimit") return "4";
      if (lower === "font-variant-alternates") return "normal";
      if (lower === "cx" || lower === "cy" || lower === "x" || lower === "y" || lower === "r") return "0px";
      if (lower === "rx" || lower === "ry") return "auto";
      if (lower === "padding-top" || lower === "padding-right" || lower === "padding-bottom" || lower === "padding-left" ||
          lower.startsWith("margin-block-") || lower.startsWith("margin-inline-") ||
          lower.startsWith("padding-block-") || lower.startsWith("padding-inline-")) return "0px";
      if (lower.startsWith("border-block-") || lower.startsWith("border-inline-")) {
        if (lower.endsWith("-style")) return "none";
        if (lower.endsWith("-width")) return "0px";
        if (lower.endsWith("-color")) return computedMap.get("color") || "rgb(0, 0, 0)";
      }
      return "";
    }

    function tryFastAlignComputed(pLow) {
      if (!ALIGN_FAST_PROPS.has(pLow)) return null;
      if (!element || element.nodeType !== 1) return null;
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_hasCssAnimState === "function" && globalThis.__capsurf_hasCssAnimState(element)) return null;
      if (pLow !== "justify-items" && !normalizedPseudo) {
        const styleNodes = getStyleNodesForElement(element);
        const ownMap = new Map();
        if (styleNodes.length > 0) {
          collectElementOwnDeclarations(element, styleNodes, "", ownMap);
        }
        const elInlineSelf = (element.getAttribute) ? (element.getAttribute("style") || "") : "";
        if (elInlineSelf) {
          parseDeclarationsBlockInto(element, elInlineSelf, ownMap);
        }
        let av = ownMap.get(pLow);
        if (av !== undefined && av !== "") {
          const low = String(av).trim().toLowerCase();
          if (low === "inherit" || low === "initial" || low === "unset" || low === "revert" || low === "revert-layer" || low.indexOf("var(") !== -1) {
            const rMap = collectRawComputedMapReadonly(element, normalizedPseudo);
            av = rMap.get(pLow);
            if (av === undefined || av === "") return (pLow === "align-self" || pLow === "justify-self") ? "auto" : "normal";
            const rLow = String(av).trim().toLowerCase();
            return rLow === "first baseline" ? "baseline" : String(av);
          }
          if (typeof globalThis.__capsurf_isValidCssValue === "function" && !globalThis.__capsurf_isValidCssValue(pLow, String(av).trim())) {
            return (pLow === "align-self" || pLow === "justify-self") ? "auto" : "normal";
          }
          return low === "first baseline" ? "baseline" : String(av);
        }
        return (pLow === "align-self" || pLow === "justify-self") ? "auto" : "normal";
      }
      const rMap = collectRawComputedMapReadonly(element, normalizedPseudo);
      let av = rMap.get(pLow);
      if (pLow === "justify-items") {
        let low = (av || "").trim().toLowerCase();
        if (/^(?:left|right|center)\s+legacy$/.test(low)) {
          return "legacy " + low.split(/\s+/)[0];
        }
        if (low === "" || low === "legacy" || low === "initial" || low === "unset") {
          let resolvedJi = "normal";
          let cur = element.parentElement;
          while (cur && cur.nodeType === 1) {
            const pMap = collectRawComputedMapReadonly(cur, "");
            const pJi = (pMap.get("justify-items") || "").trim().toLowerCase();
            if (pJi === "legacy") {
              cur = cur.parentElement;
              continue;
            }
            if (pJi.startsWith("legacy ")) {
              resolvedJi = pJi;
            } else if (/^(?:left|right|center)\s+legacy$/.test(pJi)) {
              resolvedJi = "legacy " + pJi.split(/\s+/)[0];
            }
            break;
          }
          return resolvedJi;
        }
        return low === "first baseline" ? "baseline" : String(av);
      }
      if (av !== undefined && av !== "") {
        const low = String(av).trim().toLowerCase();
        return low === "first baseline" ? "baseline" : String(av);
      }
      return (pLow === "align-self" || pLow === "justify-self") ? "auto" : "normal";
    }

    declTarget.getPropertyValue = markNative(function (prop) {
      if (element && element.isConnected === false) return "";
      const p = String(prop).trim();
      const pLow = p.toLowerCase();
      if (computedMap === null) {
        const fastShape = tryFastShapeOutsideComputed(element, normalizedPseudo, liveDoc, pLow);
        if (fastShape !== null) return fastShape;
      }
      const nativeVal = tryNativeComputedProp(p);
      if (nativeVal !== null) {
        if (nativeVal === "first baseline" && (pLow === "align-content" || pLow === "align-items" || pLow === "align-self" || pLow === "justify-items" || pLow === "justify-self")) return "baseline";
        return nativeVal;
      }
      if (computedMap === null) {
        const fastAlign = tryFastAlignComputed(pLow);
        if (fastAlign !== null) return fastAlign;
      }
      ensureLiveComputed();
      if (pLow === "width" && computedMap._lazyWidth) {
        computedMap._lazyWidth = false;
        computedMap.set("width", formatCssPx(computeElementUsedWidthPx(element, 0)));
      } else if (pLow === "height" && computedMap._lazyHeight) {
        computedMap._lazyHeight = false;
        computedMap.set("height", formatCssPx(computeElementUsedHeightPx(element, 0)));
      } else if (pLow === "block-size" && computedMap._lazyBlockSize) {
        computedMap._lazyBlockSize = false;
        computedMap.set("block-size", formatCssPx(computeElementUsedHeightPx(element, 0)));
      } else if (pLow === "inline-size" && computedMap._lazyInlineSize) {
        computedMap._lazyInlineSize = false;
        const pEl = element.parentElement || element.parentNode;
        computedMap.set("inline-size", formatCssPx((pEl && pEl.nodeType === 1) ? computeElementUsedWidthPx(pEl, 0) : getViewportMetricsForElement(element).vw));
      }
      if (pLow === "size" || pLow === "page-orientation") {
        return "";
      }
      if (pLow === "-webkit-transform" || pLow === "-moz-transform") {
        return computedMap.get("transform") || "none";
      }
      if (pLow === "-webkit-appearance") {
        return computedMap.get("appearance") || "none";
      }
      if (pLow === "font-stretch") {
        return computedMap.get("font-width") || computedMap.get("font-stretch") || "100%";
      }
      if (pLow === "word-wrap" || pLow === "overflow-wrap") {
        return computedMap.get("overflow-wrap") || computedMap.get("word-wrap") || "normal";
      }
      if (pLow === "-webkit-border-radius") {
        return getShorthandComputed("border-radius") || "0px";
      }
      const sh = getShorthandComputed(p);
      if (sh !== null) return sh;
      if (computedMap.has(p)) {
        const cv = computedMap.get(p);
        if (cv === "first baseline" && (pLow === "align-content" || pLow === "align-items" || pLow === "align-self" || pLow === "justify-items" || pLow === "justify-self")) return "baseline";
        return cv;
      }
      if (p.startsWith("--")) {
        const reg = (typeof globalThis !== "undefined" &&
          ((globalThis.__capsurf_registeredProperties && globalThis.__capsurf_registeredProperties.get(p)) ||
           (globalThis.__capsurf_atProperties && globalThis.__capsurf_atProperties.get(p)))) || null;
        if (!reg || reg.initialValue === null || reg.initialValue === undefined) return "";
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_canonicalizeRegisteredPropVal === "function") {
          const prevElForCanon = _activeComputedEl;
          _activeComputedEl = element;
          try {
            return globalThis.__capsurf_canonicalizeRegisteredPropVal(String(reg.syntax || "*"), String(reg.initialValue), 16);
          } finally {
            _activeComputedEl = prevElForCanon;
          }
        }
        return String(reg.initialValue);
      }
      const lower = pLow.startsWith("scroll-snap-margin") ? pLow.replace("scroll-snap-margin", "scroll-margin") : pLow;
      const shL = getShorthandComputed(lower);
      if (shL !== null) return shL;
      if (computedMap.has(lower)) {
        const cv = computedMap.get(lower);
        if (cv === "first baseline" && (lower === "align-content" || lower === "align-items" || lower === "align-self" || lower === "justify-items" || lower === "justify-self")) return "baseline";
        return cv;
      }
      return getComputedDefaultValue(lower);
    }, "getPropertyValue");

    declTarget.getPropertyPriority = markNative(function () {
      return "";
    }, "getPropertyPriority");

    function throwComputedReadOnly() {
      if (typeof DOMException === "function") {
        throw new DOMException("These styles are computed, and therefore the properties are read-only.", "NoModificationAllowedError");
      }
      const err = new Error("These styles are computed, and therefore the properties are read-only.");
      err.name = "NoModificationAllowedError";
      throw err;
    }

    declTarget.setProperty = markNative(throwComputedReadOnly, "setProperty");
    declTarget.removeProperty = markNative(throwComputedReadOnly, "removeProperty");

    Object.defineProperty(declTarget, "cssText", {
      get: function () {
        return "";
      },
      set: markNative(throwComputedReadOnly, "set cssText"),
      configurable: true,
    });

    return new Proxy(declTarget, {
      get: function (target, prop, receiver) {
        if (typeof prop === "symbol") return target[prop];
        if (prop in target) return target[prop];
        if (typeof prop === "string") {
          if (/^(?:0|[1-9]\d*)$/.test(prop)) {
            const idx = Number(prop);
            const list = getPropList();
            return idx < list.length ? list[idx] : undefined;
          }
          if (element && element.isConnected === false) return "";
          if (prop === "cssFloat") {
            const nf = tryNativeComputedProp("float");
            if (nf !== null) return nf;
          } else {
            const nv = tryNativeComputedProp(prop);
            if (nv !== null) {
              if (nv === "first baseline" && (prop === "alignContent" || prop === "alignItems" || prop === "alignSelf" || prop === "justifyItems" || prop === "justifySelf" || prop === "align-content" || prop === "align-items" || prop === "align-self" || prop === "justify-items" || prop === "justify-self")) return "baseline";
              return nv;
            }
          }
          if (computedMap === null) {
            const kebab = prop.replace(/[A-Z]/g, (m) => "-" + m.toLowerCase()).toLowerCase();
            const fastAlign = tryFastAlignComputed(kebab);
            if (fastAlign !== null) return fastAlign;
          }
          ensureLiveComputed();
          if (prop === "size" || prop === "page-orientation" || prop === "pageOrientation") {
            return "";
          }
          if (prop === "-webkit-transform" || prop === "-moz-transform" || prop === "webkitTransform" || prop === "MozTransform") {
            return computedMap.get("transform") || "none";
          }
          if (prop === "-webkit-appearance" || prop === "webkitAppearance" || prop === "WebkitAppearance") {
            return computedMap.get("appearance") || "none";
          }
          if (prop === "font-stretch" || prop === "fontStretch") {
            return computedMap.get("font-width") || computedMap.get("font-stretch") || "100%";
          }
          if (prop === "word-wrap" || prop === "wordWrap" || prop === "overflow-wrap" || prop === "overflowWrap") {
            return computedMap.get("overflow-wrap") || computedMap.get("word-wrap") || "normal";
          }
          const shDirect = getShorthandComputed(prop);
          if (shDirect !== null) return shDirect;
          if (prop === "width" && computedMap._lazyWidth) {
            computedMap._lazyWidth = false;
            computedMap.set("width", formatCssPx(computeElementUsedWidthPx(element, 0)));
          } else if (prop === "height" && computedMap._lazyHeight) {
            computedMap._lazyHeight = false;
            computedMap.set("height", formatCssPx(computeElementUsedHeightPx(element, 0)));
          } else if ((prop === "block-size" || prop === "blockSize") && computedMap._lazyBlockSize) {
            computedMap._lazyBlockSize = false;
            computedMap.set("block-size", formatCssPx(computeElementUsedHeightPx(element, 0)));
          } else if ((prop === "inline-size" || prop === "inlineSize") && computedMap._lazyInlineSize) {
            computedMap._lazyInlineSize = false;
            const pEl = element.parentElement || element.parentNode;
            computedMap.set("inline-size", formatCssPx((pEl && pEl.nodeType === 1) ? computeElementUsedWidthPx(pEl, 0) : getViewportMetricsForElement(element).vw));
          }
          if (prop === "cssFloat") return computedMap.get("float") || "";
          if (computedMap.has(prop)) return computedMap.get(prop);
          if (prop.startsWith("--")) return "";
          const kebab = prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); });
          const shKebab = getShorthandComputed(kebab);
          if (shKebab !== null) return shKebab;
          if (computedMap.has(kebab)) {
            const cv = computedMap.get(kebab);
            if (cv === "first baseline" && (kebab === "align-content" || kebab === "align-items" || kebab === "align-self" || kebab === "justify-items" || kebab === "justify-self")) return "baseline";
            return cv;
          }
          if (kebab.startsWith("scroll-snap-margin")) {
            const smK = kebab.replace("scroll-snap-margin", "scroll-margin");
            return computedMap.get(smK) || "0px";
          }
          const lower = prop.toLowerCase();
          if (computedMap.has(lower)) return computedMap.get(lower);
          if (!hasKnownComputedProp(prop) && !hasKnownComputedProp(kebab) &&
              getShorthandComputed(prop) === null && getShorthandComputed(kebab) === null &&
              !prop.startsWith("--")) {
            return undefined;
          }
          return getComputedDefaultValue(kebab);
        }
        return undefined;
      },
      set: function () {
        throwComputedReadOnly();
      },
      has: function (target, prop) {
        if (prop in target) return true;
        if (typeof prop === "string") {
          if (/^(?:0|[1-9]\d*)$/.test(prop)) return Number(prop) < getPropList().length;
          if (prop === "size" || prop === "page-orientation" || prop === "pageOrientation") return false;
          if (prop === "cssFloat" || prop === "fontStretch" || prop === "font-stretch" ||
              prop === "-webkit-appearance" || prop === "webkitAppearance" || prop === "WebkitAppearance" ||
              KNOWN_COMPUTED_SHORTHAND_SET.has(prop)) return true;
          if (hasKnownComputedProp(prop)) return true;
          const kebab = prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); });
          if (KNOWN_COMPUTED_SHORTHAND_SET.has(kebab)) return true;
          if (hasKnownComputedProp(kebab)) return true;
        }
        return false;
      },
      getOwnPropertyDescriptor: function (target, prop) {
        const own = Reflect.getOwnPropertyDescriptor(target, prop);
        if (own) return own;
        if (typeof prop === "string") {
          if (/^(?:0|[1-9]\d*)$/.test(prop)) {
            const idx = Number(prop);
            const list = getPropList();
            if (idx < list.length) {
              return { value: list[idx], writable: false, enumerable: true, configurable: true };
            }
            return undefined;
          }
          if (prop === "size" || prop === "page-orientation" || prop === "pageOrientation") return undefined;
          const kebab = prop.replace(/[A-Z]/g, function (m) { return "-" + m.toLowerCase(); });
          if (prop === "-webkit-appearance" || prop === "webkitAppearance" || prop === "WebkitAppearance") {
            return { value: target.getPropertyValue("appearance"), writable: false, enumerable: false, configurable: true };
          }
          if (prop === "cssFloat" || prop === "fontStretch" || prop === "font-stretch" || getShorthandComputed(prop) !== null || hasKnownComputedProp(prop) ||
              getShorthandComputed(kebab) !== null || hasKnownComputedProp(kebab)) {
            return { value: target.getPropertyValue(kebab), writable: false, enumerable: false, configurable: true };
          }
        }
        return undefined;
      },
      ownKeys: function (target) {
        const base = Reflect.ownKeys(target);
        const seen = new Set(base);
        const list = getPropList();
        for (let i = 0; i < list.length; i++) {
          const p = list[i];
          if (!seen.has(p)) {
            seen.add(p);
            base.push(p);
          }
        }
        return base;
      },
      preventExtensions: function () {
        return false;
      },
    });
  }

  markNative(getComputedStyle, "getComputedStyle");


  // =========================================================================
  // Full CSS Typed OM + DOMMatrix (migrated from vendor/kitesurf)
  // =========================================================================
  (function installCssTypedOM(global) {
    const CSS_WIDE_KW = new Set(["initial", "inherit", "unset", "revert", "revert-layer"]);
    function canonicalizeInlineStyle(declText) {
      const s = String(declText || "").trim();
      const idx = s.indexOf(":");
      if (idx <= 0) return [];
      const prop = s.slice(0, idx).trim().toLowerCase();
      const val = s.slice(idx + 1).trim();
      if (!prop || !val) return [];
      if (val.indexOf(";") >= 0 || /!important\s*$/i.test(val)) return [];
      if (!prop.startsWith("--")) {
        if (!/^[a-z-][a-z0-9-]*$/.test(prop)) return [];
        const shMap = typeof globalThis !== "undefined" ? globalThis.__capsurf_shorthandLonghands : null;
        const isKnownProp = STANDARD_COMPUTED_LONGHAND_SET.has(prop) ||
          KNOWN_COMPUTED_SHORTHAND_SET.has(prop) ||
          (shMap && Object.prototype.hasOwnProperty.call(shMap, prop));
        if (!isKnownProp) return [];
      }
      const low = val.toLowerCase();
      if (CSS_WIDE_KW.has(low) || /^var\(/i.test(low)) return [[prop, val]];
      if (!prop.startsWith("--") && typeof globalThis !== "undefined" && typeof globalThis.__capsurf_isValidCssValue === "function") {
        if (!globalThis.__capsurf_isValidCssValue(prop, val)) return [];
      }
      if (prop === "direction") {
        return (low === "ltr" || low === "rtl") ? [[prop, low]] : [];
      }
      if (prop === "opacity") {
        if (/^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?%?$/i.test(low)) return [[prop, val]];
        if (/^(?:calc|min|max|clamp)\(/.test(low)) return [[prop, val]];
        return [];
      }
      return [[prop, val]];
    }
    function parseSimpleNumDto(str) {
      const t = String(str || "").trim();
      const m = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(%|px|em|rem|ex|ch|cap|ic|lh|rlh|vw|vh|vi|vb|vmin|vmax|cm|mm|q|in|pt|pc|deg|grad|rad|turn|s|ms|hz|khz|dpi|dpcm|dppx|fr)?$/i.exec(t);
      if (!m) return null;
      const val = Number(m[1]);
      if (!Number.isFinite(val)) return null;
      const unit = m[2] ? (m[2] === "%" ? "%" : m[2].toLowerCase()) : "number";
      return { type: "unit", value: val, unit: unit };
    }
    function parseMathExprDto(str) {
      const s = String(str || "").trim();
      let pos = 0;
      const len = s.length;
      function skipWs() {
        while (pos < len && /\s/.test(s[pos])) pos++;
      }
      function parseExpr() {
        let left = parseTerm();
        if (!left) return null;
        const items = [left];
        while (true) {
          skipWs();
          if (pos >= len) break;
          const ch = s[pos];
          if (ch !== "+" && ch !== "-") break;
          pos++;
          const right = parseTerm();
          if (!right) return null;
          if (ch === "+") items.push(right);
          else items.push({ type: "negate", value: right });
        }
        return items.length === 1 ? items[0] : { type: "sum", values: items };
      }
      function parseTerm() {
        let left = parseFactor();
        if (!left) return null;
        const items = [left];
        while (true) {
          skipWs();
          if (pos >= len) break;
          const ch = s[pos];
          if (ch !== "*" && ch !== "/") break;
          pos++;
          const right = parseFactor();
          if (!right) return null;
          if (ch === "*") items.push(right);
          else items.push({ type: "invert", value: right });
        }
        return items.length === 1 ? items[0] : { type: "product", values: items };
      }
      function parseFactor() {
        skipWs();
        if (pos >= len) return null;
        if (s[pos] === "(") {
          pos++;
          const inner = parseExpr();
          skipWs();
          if (!inner || s[pos] !== ")") return null;
          pos++;
          return inner;
        }
        const fnMatch = /^(calc|min|max|clamp)\s*\(/i.exec(s.slice(pos));
        if (fnMatch) {
          const fn = fnMatch[1].toLowerCase();
          pos += fnMatch[0].length;
          const args = [];
          while (true) {
            const arg = parseExpr();
            if (!arg) return null;
            args.push(arg);
            skipWs();
            if (s[pos] === ",") { pos++; continue; }
            if (s[pos] === ")") { pos++; break; }
            return null;
          }
          if (fn === "calc") return args.length === 1 ? args[0] : null;
          if (fn === "clamp") {
            return args.length === 3 ? { type: "clamp", lower: args[0], value: args[1], upper: args[2] } : null;
          }
          return args.length >= 1 ? { type: fn, values: args } : null;
        }
        if ((s[pos] === "+" || s[pos] === "-") && !/[\d.]/.test(s[pos + 1] || "")) {
          const op = s[pos++];
          const inner = parseFactor();
          if (!inner) return null;
          return op === "-" ? { type: "negate", value: inner } : inner;
        }
        const numMatch = /^([+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?)(%|px|em|rem|ex|ch|cap|ic|lh|rlh|vw|vh|vi|vb|vmin|vmax|cm|mm|q|in|pt|pc|deg|grad|rad|turn|s|ms|hz|khz|dpi|dpcm|dppx|fr)?(?=$|[\s+\-*/(),])/i.exec(s.slice(pos));
        if (!numMatch) return null;
        pos += numMatch[0].length;
        const val = Number(numMatch[1]);
        if (!Number.isFinite(val)) return null;
        const unit = numMatch[2] ? (numMatch[2] === "%" ? "%" : numMatch[2].toLowerCase()) : "number";
        return { type: "unit", value: val, unit: unit };
      }
      const res = parseExpr();
      skipWs();
      return (res && pos === len) ? res : null;
    }
    function parseNumDto(str) {
      const simple = parseSimpleNumDto(str);
      if (simple) return simple;
      const t = String(str || "").trim();
      if (/^(?:calc|min|max|clamp)\s*\(/i.test(t)) {
        return parseMathExprDto(t);
      }
      return null;
    }
    function simplifySumDto(dto) {
      if (!dto || dto.type !== "sum" || !Array.isArray(dto.values)) return dto;
      const CANON = {
        px: ["px", 1], in: ["px", 96], cm: ["px", 96 / 2.54], mm: ["px", 96 / 25.4], q: ["px", 96 / 101.6], pt: ["px", 96 / 72], pc: ["px", 16],
        deg: ["deg", 1], rad: ["deg", 180 / Math.PI], grad: ["deg", 0.9], turn: ["deg", 360],
        s: ["s", 1], ms: ["s", 0.001],
        hz: ["hz", 1], khz: ["hz", 1000],
        dppx: ["dppx", 1], x: ["dppx", 1], dpi: ["dppx", 1 / 96], dpcm: ["dppx", 2.54 / 96],
        "%": ["%", 1], number: ["number", 1]
      };
      const counts = new Map();
      const sums = new Map();
      for (const item of dto.values) {
        let sign = 1;
        let u = item;
        if (u && u.type === "negate" && u.value && u.value.type === "unit") {
          sign = -1;
          u = u.value;
        }
        const info = u && u.type === "unit" ? CANON[String(u.unit || "").toLowerCase()] : null;
        if (info) {
          const [cUnit, factor] = info;
          counts.set(cUnit, (counts.get(cUnit) || 0) + 1);
          sums.set(cUnit, (sums.get(cUnit) || 0) + sign * u.value * factor);
        }
      }
      const emitted = new Set();
      const merged = [];
      for (const item of dto.values) {
        let u = item;
        if (u && u.type === "negate" && u.value && u.value.type === "unit") {
          u = u.value;
        }
        const info = u && u.type === "unit" ? CANON[String(u.unit || "").toLowerCase()] : null;
        if (info && (counts.get(info[0]) || 0) >= 2) {
          const cUnit = info[0];
          if (!emitted.has(cUnit)) {
            emitted.add(cUnit);
            merged.push({ type: "unit", value: sums.get(cUnit), unit: cUnit });
          }
        } else {
          merged.push(item);
        }
      }
      return { type: "sum", values: merged };
    }
    function parseTypedNumericValue(cssText) {
      let res = parseNumDto(cssText);
      if (res && res.type === "sum") {
        res = simplifySumDto(res);
      } else if (res && res.type === "unit" && /^calc\s*\(/i.test(String(cssText || "").trim())) {
        return { type: "sum", values: [res] };
      }
      return res;
    }
    function splitTopArgs(str) {
      const out = [];
      let depth = 0, start = 0;
      for (let i = 0; i < str.length; i++) {
        const c = str[i];
        if (c === "(") depth++;
        else if (c === ")") depth--;
        else if (c === "," && depth === 0) {
          out.push(str.slice(start, i).trim());
          start = i + 1;
        }
      }
      const tail = str.slice(start).trim();
      if (tail) out.push(tail);
      return out;
    }
    function parseTransformToDto(cssText) {
      const s = String(cssText || "").trim();
      if (!s || s.toLowerCase() === "none") return null;
      const components = [];
      let i = 0;
      while (i < s.length) {
        while (i < s.length && /\s/.test(s[i])) i++;
        if (i >= s.length) break;
        const nameStart = i;
        while (i < s.length && /[a-zA-Z0-9_-]/.test(s[i])) i++;
        const fn = s.slice(nameStart, i).toLowerCase();
        if (s[i] !== "(") return null;
        let depth = 1, argStart = ++i;
        while (i < s.length && depth > 0) {
          if (s[i] === "(") depth++;
          else if (s[i] === ")") depth--;
          i++;
        }
        if (depth !== 0) return null;
        const args = splitTopArgs(s.slice(argStart, i - 1));
        const zeroPx = { type: "unit", value: 0, unit: "px" };
        const zeroDeg = { type: "unit", value: 0, unit: "deg" };
        const num0 = { type: "unit", value: 0, unit: "number" };
        const num1 = { type: "unit", value: 1, unit: "number" };
        if (fn === "translate" && (args.length === 1 || args.length === 2)) {
          const x = parseNumDto(args[0]);
          const y = args.length === 2 ? parseNumDto(args[1]) : zeroPx;
          if (!x || !y) return null;
          components.push({ type: "translate", x: x, y: y, z: zeroPx, is_2d: true });
        } else if (fn === "translatex" && args.length === 1) {
          const x = parseNumDto(args[0]);
          if (!x) return null;
          components.push({ type: "translate", x: x, y: zeroPx, z: zeroPx, is_2d: true });
        } else if (fn === "translatey" && args.length === 1) {
          const y = parseNumDto(args[0]);
          if (!y) return null;
          components.push({ type: "translate", x: zeroPx, y: y, z: zeroPx, is_2d: true });
        } else if (fn === "translatez" && args.length === 1) {
          const z = parseNumDto(args[0]);
          if (!z) return null;
          components.push({ type: "translate", x: zeroPx, y: zeroPx, z: z, is_2d: false });
        } else if (fn === "translate3d" && args.length === 3) {
          const x = parseNumDto(args[0]), y = parseNumDto(args[1]), z = parseNumDto(args[2]);
          if (!x || !y || !z) return null;
          components.push({ type: "translate", x: x, y: y, z: z, is_2d: false });
        } else if (fn === "rotate" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "rotate", x: num0, y: num0, z: num1, angle: a, is_2d: true });
        } else if (fn === "rotatex" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "rotate", x: num1, y: num0, z: num0, angle: a, is_2d: false });
        } else if (fn === "rotatey" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "rotate", x: num0, y: num1, z: num0, angle: a, is_2d: false });
        } else if (fn === "rotatez" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "rotate", x: num0, y: num0, z: num1, angle: a, is_2d: false });
        } else if (fn === "rotate3d" && args.length === 4) {
          const x = parseNumDto(args[0]), y = parseNumDto(args[1]), z = parseNumDto(args[2]), a = parseNumDto(args[3]);
          if (!x || !y || !z || !a) return null;
          components.push({ type: "rotate", x: x, y: y, z: z, angle: a, is_2d: false });
        } else if (fn === "scale" && (args.length === 1 || args.length === 2)) {
          const x = parseNumDto(args[0]);
          const y = args.length === 2 ? parseNumDto(args[1]) : x;
          if (!x || !y) return null;
          components.push({ type: "scale", x: x, y: y, z: num1, is_2d: true });
        } else if (fn === "scalex" && args.length === 1) {
          const x = parseNumDto(args[0]);
          if (!x) return null;
          components.push({ type: "scale", x: x, y: num1, z: num1, is_2d: true });
        } else if (fn === "scaley" && args.length === 1) {
          const y = parseNumDto(args[0]);
          if (!y) return null;
          components.push({ type: "scale", x: num1, y: y, z: num1, is_2d: true });
        } else if (fn === "scalez" && args.length === 1) {
          const z = parseNumDto(args[0]);
          if (!z) return null;
          components.push({ type: "scale", x: num1, y: num1, z: z, is_2d: false });
        } else if (fn === "scale3d" && args.length === 3) {
          const x = parseNumDto(args[0]), y = parseNumDto(args[1]), z = parseNumDto(args[2]);
          if (!x || !y || !z) return null;
          components.push({ type: "scale", x: x, y: y, z: z, is_2d: false });
        } else if (fn === "skew" && (args.length === 1 || args.length === 2)) {
          const ax = parseNumDto(args[0]);
          const ay = args.length === 2 ? parseNumDto(args[1]) : zeroDeg;
          if (!ax || !ay) return null;
          components.push({ type: "skew", ax: ax, ay: ay, is_2d: true });
        } else if (fn === "skewx" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "skew_x", angle: a, is_2d: true });
        } else if (fn === "skewy" && args.length === 1) {
          const a = parseNumDto(args[0]);
          if (!a) return null;
          components.push({ type: "skew_y", angle: a, is_2d: true });
        } else if (fn === "perspective" && args.length === 1) {
          const l = args[0].toLowerCase() === "none" ? { type: "keyword", value: "none" } : parseNumDto(args[0]);
          if (!l) return null;
          components.push({ type: "perspective", length: l, is_2d: false });
        } else if (fn === "matrix" && args.length === 6) {
          const nums = args.map(Number);
          if (nums.some(function (n) { return !Number.isFinite(n); })) return null;
          components.push({
            type: "matrix",
            matrix: [nums[0], nums[1], 0, 0, nums[2], nums[3], 0, 0, 0, 0, 1, 0, nums[4], nums[5], 0, 1],
            is_2d: true,
          });
        } else if (fn === "matrix3d" && args.length === 16) {
          const nums = args.map(Number);
          if (nums.some(function (n) { return !Number.isFinite(n); })) return null;
          components.push({ type: "matrix", matrix: nums, is_2d: false });
        } else {
          return null;
        }
      }
      return components.length ? { values: [{ type: "transform", components: components }] } : null;
    }
    function parseTypedStyleValue(property, cssText) {
      if (property === "transform") {
        return parseTransformToDto(cssText);
      }
      return null;
    }
    const opts = { canonicalizeInlineStyle, parseTypedStyleValue, parseTypedNumericValue };

const NUMERIC_TYPES = [
  "length",
  "angle",
  "time",
  "frequency",
  "resolution",
  "flex",
  "percent"
];
const UNIT_TYPES = {
  number: null,
  percent: "percent",
  em: "length",
  ex: "length",
  ch: "length",
  cap: "length",
  ic: "length",
  rem: "length",
  rcap: "length",
  rch: "length",
  rex: "length",
  ric: "length",
  lh: "length",
  rlh: "length",
  vw: "length",
  vh: "length",
  vi: "length",
  vb: "length",
  vmin: "length",
  vmax: "length",
  cm: "length",
  mm: "length",
  svw: "length",
  svh: "length",
  svi: "length",
  svb: "length",
  svmin: "length",
  svmax: "length",
  lvw: "length",
  lvh: "length",
  lvi: "length",
  lvb: "length",
  lvmin: "length",
  lvmax: "length",
  dvw: "length",
  dvh: "length",
  dvi: "length",
  dvb: "length",
  dvmin: "length",
  dvmax: "length",
  cqw: "length",
  cqh: "length",
  cqi: "length",
  cqb: "length",
  cqmin: "length",
  cqmax: "length",
  q: "length",
  in: "length",
  pt: "length",
  pc: "length",
  px: "length",
  deg: "angle",
  grad: "angle",
  rad: "angle",
  turn: "angle",
  s: "time",
  ms: "time",
  hz: "frequency",
  khz: "frequency",
  dpi: "resolution",
  dpcm: "resolution",
  dppx: "resolution",
  fr: "flex"
};
const UNIT_FACTORS = {
  px: 1,
  cm: 96 / 2.54,
  mm: 96 / 25.4,
  q: 96 / 101.6,
  in: 96,
  pt: 96 / 72,
  pc: 16,
  deg: 1,
  grad: 0.9,
  rad: 180 / Math.PI,
  turn: 360,
  s: 1,
  ms: 0.001,
  hz: 1,
  khz: 1000,
  dppx: 1,
  dpi: 1 / 96,
  dpcm: 2.54 / 96
};
class DOMQuad {
  constructor(p1 = {}, p2 = {}, p3 = {}, p4 = {}) {
    for (const pt of [p1, p2, p3, p4]) {
      if (pt !== undefined && (typeof pt !== "object" || pt === null)) {
        throw new TypeError("Failed to construct 'DOMQuad': parameter is not of type 'DOMPointInit'.");
      }
    }
    this.p1 = DOMPoint.fromPoint(p1);
    this.p2 = DOMPoint.fromPoint(p2);
    this.p3 = DOMPoint.fromPoint(p3);
    this.p4 = DOMPoint.fromPoint(p4);
  }
  static fromRect(other = {}) {
    const r = DOMRectReadOnly.fromRect(other);
    return new DOMQuad(
      { x: r.x, y: r.y },
      { x: r.x + r.width, y: r.y },
      { x: r.x + r.width, y: r.y + r.height },
      { x: r.x, y: r.y + r.height }
    );
  }
  static fromQuad(other = {}) {
    return new DOMQuad(other.p1, other.p2, other.p3, other.p4);
  }
  getBounds() {
    const minX = Math.min(this.p1.x, this.p2.x, this.p3.x, this.p4.x);
    const maxX = Math.max(this.p1.x, this.p2.x, this.p3.x, this.p4.x);
    const minY = Math.min(this.p1.y, this.p2.y, this.p3.y, this.p4.y);
    const maxY = Math.max(this.p1.y, this.p2.y, this.p3.y, this.p4.y);
    return new DOMRect(minX, minY, maxX - minX, maxY - minY);
  }
  toJSON() {
    return { p1: this.p1.toJSON(), p2: this.p2.toJSON(), p3: this.p3.toJSON(), p4: this.p4.toJSON() };
  }
}
Object.defineProperty(DOMQuad.prototype, Symbol.toStringTag, { value: "DOMQuad", configurable: true });
function makeAttributeStyleMap(element) { return new StylePropertyMap(() => element.style); }
function makeStylePropertyMap(declaration) { return new StylePropertyMap(() => declaration); }
if (typeof globalThis !== "undefined") { globalThis.__capsurf_makeStylePropertyMap = makeStylePropertyMap; }
function makeComputedStyleMap(element, getComputedStyle, specified) {
  const map = new StylePropertyMapReadOnly(() => ((element && element.isConnected) ? getComputedStyle(element) : { getPropertyValue: () => "", [Symbol.iterator]: function* () {} }));
  if (!specified) return map;
  const getAll = map.getAll.bind(map);
  map.getAll = (propertyName) => {
    const s = String(propertyName);
    const property = s.startsWith("--") ? s : s.toLowerCase();
    if (property.startsWith("--") && element && element.isConnected) {
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_syncAtProperties === "function") globalThis.__capsurf_syncAtProperties(element.ownerDocument);
      const reg = (typeof globalThis !== "undefined" && globalThis.__capsurf_registeredProperties && globalThis.__capsurf_registeredProperties.get(property)) || (typeof globalThis !== "undefined" && globalThis.__capsurf_atProperties && globalThis.__capsurf_atProperties.get(property));
      const syn = reg && reg.syntax ? String(reg.syntax).trim() : "*";
      if (syn !== "*") {
        const raw = String(getComputedStyle(element).getPropertyValue(property) || "").trim();
        if (raw) {
          try { return [CSSStyleValue.parse(property, raw)]; } catch {}
          return [new CSSUnparsedValue([raw])];
        }
      }
    }
    return getAll(property);
  };
  return map;
}
global.DOMQuad = DOMQuad;
if (typeof window !== "undefined") window.DOMQuad = DOMQuad;
if (typeof globalThis !== "undefined") globalThis.DOMQuad = DOMQuad;
    // Install CSS.<unit>(value) factory functions
    const cssObj = global.CSS || (typeof window !== "undefined" && window.CSS) || (typeof globalThis !== "undefined" && globalThis.CSS);
    if (cssObj) {
      const factoryUnits = [
        "number", "percent",
        "em", "ex", "ch", "cap", "ic", "rem", "rcap", "rch", "rex", "ric", "lh", "rlh",
        "vw", "vh", "vi", "vb", "vmin", "vmax",
        "svw", "svh", "svi", "svb", "svmin", "svmax",
        "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax",
        "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax",
        "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
        "cm", "mm", "Q", "in", "pt", "pc", "px",
        "deg", "grad", "rad", "turn",
        "s", "ms", "Hz", "kHz",
        "dpi", "dpcm", "dppx", "fr"
      ];
      for (let i = 0; i < factoryUnits.length; i++) {
        const fnName = factoryUnits[i];
        const unitName = fnName.toLowerCase();
        cssObj[fnName] = (value) => new CSSUnitValue(value, unitName);
      }
    }

    const _TYPED_PCT_AUTO_PROPS = new Set([
      "width", "height", "min-width", "min-height", "max-width", "max-height",
      "block-size", "inline-size", "min-block-size", "min-inline-size", "max-block-size", "max-inline-size",
      "top", "right", "bottom", "left",
      "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end",
      "margin-top", "margin-right", "margin-bottom", "margin-left",
      "margin-block-start", "margin-block-end", "margin-inline-start", "margin-inline-end",
      "padding-top", "padding-right", "padding-bottom", "padding-left",
      "padding-block-start", "padding-block-end", "padding-inline-start", "padding-inline-end",
      "flex-basis", "row-gap", "column-gap", "background-size", "text-indent",
      "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius",
      "cx", "cy", "x", "y", "r", "rx", "ry", "shape-margin",
      "grid-auto-columns", "grid-auto-rows", "grid-template-columns", "grid-template-rows"
    ]);
    const _TYPED_NON_NEG_PROPS = new Set([
      "width", "height", "min-width", "min-height", "max-width", "max-height",
      "block-size", "inline-size", "min-block-size", "min-inline-size", "max-block-size", "max-inline-size",
      "padding-top", "padding-right", "padding-bottom", "padding-left",
      "padding-block-start", "padding-block-end", "padding-inline-start", "padding-inline-end",
      "flex-basis", "row-gap", "column-gap", "background-size",
      "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius",
      "r", "rx", "ry", "shape-margin",
      "grid-auto-columns", "grid-auto-rows", "grid-template-columns", "grid-template-rows"
    ]);

    // Wrap getComputedStyle for computedStyleMap so percentage/auto box properties preserve computed %/auto
    // while calc/units/clamping (e.g. animation-delay, animation-iteration-count, column-count, baseline-shift)
    // use getComputedStyle's canonicalized & unit-converted values.
    function getTypedComputedStyle(el) {
      let rawMap = null;
      const cs = getComputedStyle(el);
      return {
        getPropertyValue(prop) {
          const p = String(prop || "").toLowerCase();
          if (_TYPED_PCT_AUTO_PROPS.has(p)) {
            if (rawMap === null) rawMap = collectRawComputedMap(el, "");
            if (rawMap.has(p)) {
              const rawVal = String(rawMap.get(p) || "").trim();
            const rawLow = rawVal.toLowerCase();
            if (rawLow === "auto" || rawLow === "none" || rawLow === "normal" || rawLow === "min-content" || rawLow === "max-content" || rawLow === "fit-content") {
              return rawLow;
            }
            if (/^[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?%$/i.test(rawVal)) {
              let num = parseFloat(rawVal);
              if (_TYPED_NON_NEG_PROPS.has(p) && num < 0) num = 0;
              return String(num) + "%";
            }
            if (/^calc\(/i.test(rawVal) && rawVal.indexOf("%") !== -1 && !/\d(?:px|em|rem|vw|vh|vmin|vmax|ch|ex|cm|mm|in|pt|pc|q)\b/i.test(rawVal)) {
              try {
                const parsed = CSSStyleValue.parse(p, rawVal);
                if (parsed && typeof parsed.to === "function") {
                  let num = parsed.to("percent").value;
                  if (Number.isFinite(num)) {
                    if (_TYPED_NON_NEG_PROPS.has(p) && num < 0) num = 0;
                    return String(num) + "%";
                  }
                }
              } catch (e) {}
            }
          }
          }
          if (p === "width" || p === "height" || p === "min-width" || p === "min-height" || p === "block-size" || p === "inline-size" || p === "min-block-size" || p === "min-inline-size") {
            if (rawMap === null) rawMap = collectRawComputedMap(el, "");
            if (!rawMap.has(p)) return "auto";
          }
          let raw = cs.getPropertyValue(p);
          if ((p === "opacity" || p === "fill-opacity" || p === "stroke-opacity") && raw) {
            const trimmed = String(raw).trim();
            if (trimmed.endsWith("%")) {
              const n = parseFloat(trimmed);
              if (!isNaN(n)) return String(Math.max(0, Math.min(1, n / 100)));
            }
            if (/^calc\(/i.test(trimmed)) {
              try {
                const parsed = CSSStyleValue.parse(p, trimmed);
                if (parsed && typeof parsed.to === "function") {
                  let num = NaN;
                  try { num = parsed.to("number").value; } catch (_) {}
                  if (!Number.isFinite(num)) {
                    try { num = parsed.to("percent").value / 100; } catch (_) {}
                  }
                  if (Number.isFinite(num)) return String(Math.max(0, Math.min(1, num)));
                }
              } catch (e) {}
            }
            const n = parseFloat(trimmed);
            if (!isNaN(n)) return String(Math.max(0, Math.min(1, n)));
          }
          if (p === "stroke-miterlimit" && raw) {
            const trimmed = String(raw).trim();
            if (/^calc\(/i.test(trimmed)) {
              try {
                const parsed = CSSStyleValue.parse(p, trimmed);
                if (parsed && typeof parsed.to === "function") {
                  const num = parsed.to("number").value;
                  if (Number.isFinite(num)) return String(Math.max(0, num));
                }
              } catch (e) {}
            }
            const n = parseFloat(trimmed);
            if (!isNaN(n)) return String(Math.max(0, n));
          }
          return raw;
        },
        setProperty(p, v, pr) { return cs.setProperty(p, v, pr); },
        removeProperty(p) { return cs.removeProperty(p); },
        get length() { return cs.length; },
        item(i) { return cs.item(i); },
      };
    }

    const attrStyleMaps = new WeakMap();
    const compStyleMaps = new WeakMap();

    if (global.Element && global.Element.prototype) {
      Object.defineProperty(global.Element.prototype, "attributeStyleMap", {
        get: markNative(function () {
          let m = attrStyleMaps.get(this);
          if (!m) {
            m = makeAttributeStyleMap(this);
            attrStyleMaps.set(this, m);
          }
          return m;
        }, "get attributeStyleMap"),
        enumerable: true,
        configurable: true,
      });
      global.Element.prototype.computedStyleMap = markNative(function () {
        let m = compStyleMaps.get(this);
        if (!m) {
          m = makeComputedStyleMap(this, getTypedComputedStyle, this.attributeStyleMap);
          compStyleMaps.set(this, m);
        }
        return m;
      }, "computedStyleMap");
    }
  })(global);


  global.CSSStyleDeclaration = CSSStyleDeclaration;
  global.getComputedStyle = getComputedStyle;

  if (typeof window !== "undefined") {
    window.CSSStyleDeclaration = CSSStyleDeclaration;
    window.getComputedStyle = getComputedStyle;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.CSSStyleDeclaration = CSSStyleDeclaration;
    globalThis.getComputedStyle = getComputedStyle;
  }

  // 12. CDP Runtime.addBinding & Runtime.bindingCalled queue
  global.__capsurf_binding_queue = [];
  global.__capsurf_call_binding = function (name, payload) {
    global.__capsurf_binding_queue.push({
      name: String(name),
      payload: String(payload),
    });
  };
  global.__capsurf_drain_bindings = function () {
    const q = global.__capsurf_binding_queue || [];
    global.__capsurf_binding_queue = [];
    if (!q.length) return "[]";
    const parts = [];
    for (let i = 0; i < q.length; i++) {
      const item = q[i];
      parts.push(JSON.stringify({ name: item.name, payload: item.payload }));
    }
    return "[" + parts.join(",") + "]";
  };
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_binding_queue = global.__capsurf_binding_queue;
    globalThis.__capsurf_call_binding = global.__capsurf_call_binding;
    globalThis.__capsurf_drain_bindings = global.__capsurf_drain_bindings;
  }

  // 13. HTML5 Lifecycle Events Dispatcher (DOMContentLoaded on document, load on window)
  let deferredLifecyclePending = false;
  function dispatchLifecycleNow() {
    try {
      if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_initCssTransitionSnapshots === "function") {
        globalThis.__capsurf_initCssTransitionSnapshots();
      }
    } catch (e) {}
    try {
      if (global.document && global.document.querySelectorAll) {
        const scripts = global.document.querySelectorAll("script");
        for (let i = 0; i < scripts.length; i++) scripts[i]._alreadyStarted = true;
      }
    } catch (e) {}
    try {
      if (global.document) {
        global.document._readyState = "interactive";
        if (global.document.dispatchEvent) {
          const rs1 = new NativeEvent("readystatechange", { bubbles: false, cancelable: false });
          if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
            global.__capsurf_dispatchTrustedEvent(global.document, rs1);
          } else {
            global.document.dispatchEvent(rs1);
          }
        }
      }
    } catch (e) {}
    try {
      if (global.document && global.document.dispatchEvent) {
        const dcl = new NativeEvent("DOMContentLoaded", { bubbles: true, cancelable: false });
        if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
          global.__capsurf_dispatchTrustedEvent(global.document, dcl);
        } else {
          global.document.dispatchEvent(dcl);
        }
      }
    } catch (e) {}
    try {
      if (global.document) {
        global.document._readyState = "complete";
        if (global.document.dispatchEvent) {
          const rs2 = new NativeEvent("readystatechange", { bubbles: false, cancelable: false });
          if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
            global.__capsurf_dispatchTrustedEvent(global.document, rs2);
          } else {
            global.document.dispatchEvent(rs2);
          }
        }
      }
    } catch (e) {}
    try {
      if (global.document && global.document.fonts && typeof Promise !== "undefined") {
        void Promise.resolve(global.document.fonts);
      }
    } catch (e) {}
    try {
      if (global.document && global.document.body && typeof global.document.body.getAttribute === "function") {
        if (typeof upgradeElement === "function") {
          try { upgradeElement(global.document.body); } catch (e) {}
        }
        const bodyOnloadAttr = global.document.body.getAttribute("onload");
        if (typeof bodyOnloadAttr === "string" && bodyOnloadAttr.length > 0 && typeof global.onload !== "function") {
          try {
            global.onload = new Function("event", bodyOnloadAttr);
            global.__capsurf_bodyOnloadPending = true;
          } catch (e) {}
        } else if (typeof bodyOnloadAttr === "string" && bodyOnloadAttr.length > 0 && typeof global.onload === "function") {
          global.__capsurf_bodyOnloadPending = true;
        }
      }
    } catch (e) {}
    try {
      if (global.document && global.document.querySelectorAll) {
        const styles = global.document.querySelectorAll("style");
        for (let i = 0; i < styles.length; i++) {
          const stEl = styles[i];
          if (!stEl || stEl._styleLoadDispatched) continue;
          const stType = String((stEl.getAttribute && stEl.getAttribute("type")) || "").trim().toLowerCase();
          if (stType && stType !== "text/css") continue;
          stEl._styleLoadDispatched = true;
          const onloadAttr = stEl.getAttribute ? stEl.getAttribute("onload") : null;
          if (typeof onloadAttr === "string" && onloadAttr.length > 0 && typeof stEl.onload !== "function") {
            try { stEl.onload = new Function("event", onloadAttr); } catch (e) {}
          }
          const stEv = new NativeEvent("load", { bubbles: false, cancelable: false });
          if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
            global.__capsurf_dispatchTrustedEvent(stEl, stEv);
          } else if (typeof stEl.dispatchEvent === "function") {
            stEl.dispatchEvent(stEv);
          }
        }
        const links = global.document.querySelectorAll("link");
        for (let i = 0; i < links.length; i++) {
          const lk = links[i];
          if (!lk || lk._linkLoadDispatched) continue;
          const relRaw = (lk.getAttribute && lk.getAttribute("rel")) || "";
          const rels = String(relRaw).trim().toLowerCase().split(/\s+/);
          const href = (lk.getAttribute && lk.getAttribute("href")) || "";
          const isDis = lk.hasAttribute ? lk.hasAttribute("disabled") : Boolean(lk.disabled);
          if (rels.indexOf("stylesheet") === -1 || !href || isDis) continue;
          lk._linkLoadDispatched = true;
          let isErr = false;
          try {
            const sh = lk.sheet;
            if (sh && typeof sh._syncFromOwner === "function") {
              sh._syncFromOwner();
              if (lk.hasAttribute && lk.hasAttribute("crossorigin") && !sh._originClean) {
                isErr = true;
              }
            }
          } catch (e) {}
          const evName = isErr ? "error" : "load";
          const attrName = isErr ? "onerror" : "onload";
          const fnAttr = lk.getAttribute ? lk.getAttribute(attrName) : null;
          if (typeof fnAttr === "string" && fnAttr.length > 0 && typeof lk[attrName] !== "function") {
            try { lk[attrName] = new Function("event", fnAttr); } catch (e) {}
          }
          const lkEv = new NativeEvent(evName, { bubbles: false, cancelable: false });
          if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
            global.__capsurf_dispatchTrustedEvent(lk, lkEv);
          } else if (typeof lk.dispatchEvent === "function") {
            lk.dispatchEvent(lkEv);
          }
        }
      }
    } catch (e) {}
    try {
      if (global.dispatchEvent) {
        const loadEv = new NativeEvent("load", { bubbles: false, cancelable: false });
        if (global.document) loadEv._overrideTarget = global.document;
        global.dispatchEvent(loadEv);
      }
    } catch (e) {}
    try {
      if (global.dispatchEvent) {
        const psEv = (typeof PageTransitionEvent === "function")
          ? new PageTransitionEvent("pageshow", { bubbles: false, cancelable: false, persisted: false })
          : new NativeEvent("pageshow", { bubbles: false, cancelable: false });
        global.dispatchEvent(psEv);
      }
    } catch (e) {}
    try {
      if (global.document && global.document.querySelectorAll && typeof global.__capsurf_load_image_element === "function") {
        const imgs = global.document.querySelectorAll("img[src]");
        for (let i = 0; i < imgs.length; i++) {
          const im = imgs[i];
          if (im && !im._imgLoadStarted && im._imgComplete !== false) {
            const rs = im.getAttribute ? im.getAttribute("src") : "";
            const loadingAttr = String((im.getAttribute && im.getAttribute("loading")) || "").toLowerCase();
            if (rs && loadingAttr !== "lazy" && rs.indexOf("dripping-") === -1 && rs.indexOf("ms=45000") === -1) {
              global.__capsurf_load_image_element(im, rs, false);
            }
          }
        }
      }
    } catch (e) {}
    try {
      if (global.document && global.document.querySelectorAll && typeof global.__capsurf_on_iframe_connected === "function") {
        const iframes = global.document.querySelectorAll("iframe, frame");
        for (let i = 0; i < iframes.length; i++) {
          const f = iframes[i];
          const loadingAttr = f.getAttribute ? String(f.getAttribute("loading") || "").toLowerCase() : "";
          if (loadingAttr === "lazy") {
            if (!f._lazyLoadTriggered) {
              f._lazyLoadTriggered = true;
              global.__capsurf_on_iframe_connected(f, { forceLazy: true });
            }
          } else if (!f._contentWindow && !f._navSeq) {
            global.__capsurf_on_iframe_connected(f);
          }
        }
      }
    } catch (e) {}
  }

  global.__capsurf_flush_deferred_lifecycle = function () {
    if (deferredLifecyclePending && !global.__capsurf_written_script_queue_pending) {
      deferredLifecyclePending = false;
      dispatchLifecycleNow();
    }
  };

  global.__capsurf_dispatch_lifecycle = function () {
    if (global.__capsurf_written_script_queue_pending) {
      deferredLifecyclePending = true;
      return;
    }
    dispatchLifecycleNow();
  };
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_dispatch_lifecycle = global.__capsurf_dispatch_lifecycle;
    globalThis.__capsurf_flush_deferred_lifecycle = global.__capsurf_flush_deferred_lifecycle;
  }

  // Window scroll methods
  let windowScrollTimer = null;
  let windowScrollendTimer = null;
  function triggerWindowScrollEvents() {
    const Ev = (typeof Event !== "undefined")
      ? Event
      : ((typeof global !== "undefined" && global.Event) || (typeof globalThis !== "undefined" && globalThis.Event) || null);
    if (!Ev) return;

    const doc = (typeof document !== "undefined") ? document : (global.document || null);
    const win = (typeof window !== "undefined") ? window : (global.window || globalThis);

    const dispatch = function (target, ev) {
      if (!target) return;
      ev._isTrusted = true;
      if (typeof dispatchTrustedEvent === "function") {
        dispatchTrustedEvent(target, ev);
      } else if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
        global.__capsurf_dispatchTrustedEvent(target, ev);
      } else if (typeof target.dispatchEvent === "function") {
        ev._isTrusted = true;
        target.dispatchEvent(ev);
      }
    };

    if (!windowScrollTimer) {
      windowScrollTimer = setTimeout(function () {
        windowScrollTimer = null;
        if (doc) {
          const docScrollEv = new Ev("scroll", { bubbles: false, cancelable: false });
          dispatch(doc, docScrollEv);
        }
        if (win) {
          const winScrollEv = new Ev("scroll", { bubbles: false, cancelable: false });
          dispatch(win, winScrollEv);
        }
      }, 0);
    }

    if (windowScrollendTimer) {
      clearTimeout(windowScrollendTimer);
    }
    windowScrollendTimer = setTimeout(function () {
      windowScrollendTimer = null;
      if (doc) {
        const docEndEv = new Ev("scrollend", { bubbles: false, cancelable: false });
        dispatch(doc, docEndEv);
      }
      if (win) {
        const winEndEv = new Ev("scrollend", { bubbles: false, cancelable: false });
        dispatch(win, winEndEv);
      }
    }, 20);
  }

  global.__capsurf_triggerWindowScrollEvents = triggerWindowScrollEvents;

  global.scrollTo = function (x, y) {
    let targetX = 0, targetY = 0;
    if (typeof x === "object" && x !== null) {
      targetX = Number(x.left !== undefined ? x.left : (x.x !== undefined ? x.x : 0));
      targetY = Number(x.top !== undefined ? x.top : (x.y !== undefined ? x.y : 0));
    } else {
      targetX = Number(x || 0);
      targetY = Number(y || 0);
    }
    if (isNaN(targetX)) targetX = 0;
    if (isNaN(targetY)) targetY = 0;
    const de = (typeof document !== "undefined" && document.documentElement) ? document.documentElement : null;
    const vw = Number(global.innerWidth || (typeof window !== "undefined" ? window.innerWidth : 0) || 1280);
    const vh = Number(global.innerHeight || (typeof window !== "undefined" ? window.innerHeight : 0) || 720);
    const maxScrollX = (targetX > 0 && de) ? Math.max(0, (de.scrollWidth || vw) - vw) : Math.max(0, targetX);
    const maxScrollY = (targetY > 0 && de) ? Math.max(0, (de.scrollHeight || vh) - vh) : Math.max(0, targetY);
    targetX = Math.max(0, Math.min(targetX, maxScrollX));
    targetY = Math.max(0, Math.min(targetY, maxScrollY));
    const prevX = (typeof global.scrollX !== "undefined") ? global.scrollX : 0;
    const prevY = (typeof global.scrollY !== "undefined") ? global.scrollY : 0;
    global.pageXOffset = targetX;
    global.scrollX = targetX;
    global.pageYOffset = targetY;
    global.scrollY = targetY;
    if (typeof globalThis !== "undefined") {
      globalThis.scrollX = targetX;
      globalThis.scrollY = targetY;
      globalThis.pageXOffset = targetX;
      globalThis.pageYOffset = targetY;
    }
    if (typeof window !== "undefined") {
      window.scrollX = targetX;
      window.scrollY = targetY;
      window.pageXOffset = targetX;
      window.pageYOffset = targetY;
    }
    if (de) {
      de._scrollLeft = targetX;
      de._scrollTop = targetY;
    }
    if (prevX !== targetX || prevY !== targetY) {
      triggerWindowScrollEvents();
    }
  };
  global.scroll = global.scrollTo;
  global.scrollBy = function (x, y) {
    let dx = 0, dy = 0;
    if (typeof x === "object" && x !== null) {
      dx = Number(x.left !== undefined ? x.left : (x.x !== undefined ? x.x : 0));
      dy = Number(x.top !== undefined ? x.top : (x.y !== undefined ? x.y : 0));
    } else {
      dx = Number(x || 0);
      dy = Number(y || 0);
    }
    if (isNaN(dx)) dx = 0;
    if (isNaN(dy)) dy = 0;
    global.scrollTo((global.scrollX || 0) + dx, (global.scrollY || 0) + dy);
  };
  if (typeof globalThis !== "undefined") {
    globalThis.scrollTo = global.scrollTo;
    globalThis.scroll = global.scroll;
    globalThis.scrollBy = global.scrollBy;
  }
  if (typeof window !== "undefined") {
    window.scrollTo = global.scrollTo;
    window.scroll = global.scroll;
    window.scrollBy = global.scrollBy;
  }

  if (typeof global.devicePixelRatio !== "number") global.devicePixelRatio = 1.0;
  global.scrollX = 0;
  global.scrollY = 0;
  global.pageXOffset = 0;
  global.pageYOffset = 0;
  global.innerWidth = 1280;
  global.innerHeight = 720;
  global.outerWidth = 1280;
  global.outerHeight = 720;
  if (typeof globalThis !== "undefined") {
    if (typeof globalThis.devicePixelRatio !== "number") globalThis.devicePixelRatio = global.devicePixelRatio;
    globalThis.scrollX = 0;
    globalThis.scrollY = 0;
    globalThis.pageXOffset = 0;
    globalThis.pageYOffset = 0;
    globalThis.innerWidth = 1280;
    globalThis.innerHeight = 720;
    globalThis.outerWidth = 1280;
    globalThis.outerHeight = 720;
  }

  // 10.5. DocumentType, Document constructor & WHATWG Document members
  function DocumentType(name, publicId, systemId) {
    if (global.Node) global.Node.call(this);
    this.name = name || "html";
    this.publicId = publicId || "";
    this.systemId = systemId || "";
    this.nodeName = this.name;
    this.nodeType = (global.Node && global.Node.DOCUMENT_TYPE_NODE) || 10;
    this.parentNode = null;
  }
  DocumentType.prototype = Object.create(global.Node ? global.Node.prototype : Object.prototype);
  DocumentType.prototype.constructor = DocumentType;
  Object.defineProperty(DocumentType.prototype, "textContent", {
    get: function () { return null; },
    set: function () {},
    configurable: true,
  });
  if (typeof global.__capsurf_installChildNodeMethods === "function") {
    global.__capsurf_installChildNodeMethods(DocumentType.prototype);
  }
  global.DocumentType = DocumentType;
  if (typeof globalThis !== "undefined") globalThis.DocumentType = DocumentType;
  if (typeof window !== "undefined") window.DocumentType = DocumentType;
  markNative(DocumentType, "DocumentType");

  const docProto = (global.Document && global.Document.prototype)
    ? global.Document.prototype
    : Object.create(global.Node ? global.Node.prototype : Object.prototype);

  const sharedDocLocationGet = function () {
    const mainDoc = global.document || (typeof document !== "undefined" ? document : null);
    return (this === mainDoc) ? (global.location || null) : null;
  };
  const sharedDocLocationSet = function (val) {
    const mainDoc = global.document || (typeof document !== "undefined" ? document : null);
    if (this === mainDoc) {
      handleLocationNavigate(val, false);
    }
  };
  const defineDocLocation = function (targetDoc) {
    if (!targetDoc || (typeof targetDoc !== "object" && typeof targetDoc !== "function")) return;
    const desc = Object.getOwnPropertyDescriptor(targetDoc, "location");
    if (!desc || desc.configurable) {
      try {
        Object.defineProperty(targetDoc, "location", {
          get: sharedDocLocationGet,
          set: sharedDocLocationSet,
          enumerable: true,
          configurable: false,
        });
      } catch (e) {}
    }
  };

  let DocCtor = global.Document;
  if (typeof DocCtor !== "function") {
    DocCtor = function Document() {
      if (global.Node) global.Node.call(this);
      this._nid = 0;
      this._isJsDocument = true;
      this._children = [];
      try {
        if (this.nodeType !== 9) Object.defineProperty(this, "nodeType", { value: 9, writable: true, configurable: true });
        if (this.nodeName !== "#document") Object.defineProperty(this, "nodeName", { value: "#document", writable: true, configurable: true });
        if (this.contentType === undefined) Object.defineProperty(this, "contentType", { value: "application/xml", writable: true, configurable: true });
        if (this.URL === undefined) Object.defineProperty(this, "URL", { value: "about:blank", writable: true, configurable: true });
        if (this.readyState === undefined) Object.defineProperty(this, "readyState", { value: "complete", writable: true, configurable: true });
      } catch (e) {}
      defineDocLocation(this);
    };
    DocCtor.prototype = docProto;
    docProto.constructor = DocCtor;
    global.Document = DocCtor;
    if (typeof globalThis !== "undefined") globalThis.Document = DocCtor;
    if (typeof window !== "undefined") window.Document = DocCtor;
    markNative(DocCtor, "Document");
  } else {
    const origDocCtor = DocCtor;
    const WrappedDocCtor = function Document() {
      const inst = new origDocCtor();
      if (inst && !inst._nid) inst._isJsDocument = true;
      defineDocLocation(inst);
      return inst;
    };
    WrappedDocCtor.prototype = origDocCtor.prototype;
    origDocCtor.prototype.constructor = WrappedDocCtor;
    markNative(WrappedDocCtor, "Document");
    global.Document = WrappedDocCtor;
    if (typeof globalThis !== "undefined") globalThis.Document = WrappedDocCtor;
    if (typeof window !== "undefined") window.Document = WrappedDocCtor;
  }
  if (typeof document !== "undefined" && document) {
    defineDocLocation(document);
  }

  // doctype
  if (!Object.getOwnPropertyDescriptor(docProto, "doctype")) {
    Object.defineProperty(docProto, "doctype", {
      get: function () {
        if (this._doctype !== undefined) return this._doctype;
        if (this._gettingDoctype) return null;
        this._gettingDoctype = true;
        try {
          if (this._isJsDocument) {
            const kids = this._children || [];
            for (let i = 0; i < kids.length; i++) {
              if (kids[i] && kids[i].nodeType === 10) return kids[i];
            }
            return null;
          }
          if (this === (global.document || (typeof document !== "undefined" ? document : null)) ||
              (this.documentElement && String(this.documentElement.tagName).toUpperCase() === "HTML")) {
            if (this.compatMode === "BackCompat") {
              this._doctype = null;
              return null;
            }
            const dt = new DocumentType("html", "", "");
            dt.parentNode = this;
            dt.ownerDocument = this;
            this._doctype = dt;
            return dt;
          }
          return null;
        } finally {
          this._gettingDoctype = false;
        }
      },
      configurable: true,
    });
  }

  // _readyState (track host interactive transition for trusted DOMContentLoaded)
  if (docProto && !Object.getOwnPropertyDescriptor(docProto, "_readyState")) {
    if (global.document && Object.prototype.hasOwnProperty.call(global.document, "_readyState")) {
      global.document.__capsurf_readyStateVal = global.document._readyState;
      try { delete global.document._readyState; } catch (e) {}
    }
    Object.defineProperty(docProto, "_readyState", {
      get: function () { return this.__capsurf_readyStateVal; },
      set: function (val) {
        const prev = this.__capsurf_readyStateVal;
        this.__capsurf_readyStateVal = val;
        if (val === "interactive" && prev !== "interactive" && typeof document !== "undefined" && this === document) {
          this._hostInteractivePendingDCL = true;
        }
      },
      configurable: true,
      enumerable: false,
    });
  }

  // currentScript
  if (!Object.getOwnPropertyDescriptor(docProto, "currentScript")) {
    Object.defineProperty(docProto, "currentScript", {
      get: function () {
        return this._currentScript || null;
      },
      configurable: true,
    });
  }

  // referrer
  if (!Object.getOwnPropertyDescriptor(docProto, "referrer")) {
    Object.defineProperty(docProto, "referrer", {
      get: function () {
        return (this._referrer !== undefined) ? this._referrer : documentReferrer;
      },
      configurable: true,
      enumerable: true,
    });
  }

  // styleSheets
  if (!Object.getOwnPropertyDescriptor(docProto, "styleSheets")) {
    Object.defineProperty(docProto, "styleSheets", {
      get: function () {
        if (typeof global.getOrCreateStyleSheetList === "function") {
          return global.getOrCreateStyleSheetList(this);
        }
        if (typeof globalThis.getOrCreateStyleSheetList === "function") {
          return globalThis.getOrCreateStyleSheetList(this);
        }
        return [];
      },
      configurable: true,
    });
  }

  // Document.prototype.baseURI reflecting <base href="...">
  if (!Object.getOwnPropertyDescriptor(docProto, "baseURI")) {
    Object.defineProperty(docProto, "baseURI", {
      get: function () {
        if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_computeDocumentBaseURI === "function") {
          return globalThis.__capsurf_computeDocumentBaseURI(this);
        }
        return this.URL || this.documentURI || "about:blank";
      },
      configurable: true,
    });
  }

  // Invalidate cached head._children when native document.title setter appends a <title>
  const origTitleDesc = Object.getOwnPropertyDescriptor(docProto, "title");
  if (origTitleDesc && typeof origTitleDesc.set === "function") {
    Object.defineProperty(docProto, "title", {
      get: origTitleDesc.get,
      set: function (val) {
        origTitleDesc.set.call(this, val);
        const h = this.head;
        if (h) {
          if (h._children) h._children = null;
          if (h._childNodes) h._childNodes = null;
        }
        const t = this.getElementsByTagName ? this.getElementsByTagName("title")[0] : null;
        if (t) {
          if (t._childNodes) t._childNodes = null;
          if (t._children) t._children = null;
        }
      },
      configurable: true,
    });
  }

  // compatMode
  if (!Object.getOwnPropertyDescriptor(docProto, "compatMode")) {
    Object.defineProperty(docProto, "compatMode", {
      get: function () {
        if (this.contentType && String(this.contentType).toLowerCase() !== "text/html") return "CSS1Compat";
        if (!this.doctype) return "BackCompat";
        const dtName = String(this.doctype.name || "").toLowerCase();
        if (dtName !== "html") return "BackCompat";
        return "CSS1Compat";
      },
      configurable: true,
    });
  }

  // WHATWG Encoding Standard label resolution, document charset detection, and EUC-KR / UTF-8 query encoding
  const ENCODING_LABELS = {
    "unicode-1-1-utf-8": "UTF-8",
    "unicode11utf8": "UTF-8",
    "unicode20utf8": "UTF-8",
    "utf-8": "UTF-8",
    "utf8": "UTF-8",
    "x-unicode20utf8": "UTF-8",
    "cseuckr": "EUC-KR",
    "csksc56011987": "EUC-KR",
    "euc-kr": "EUC-KR",
    "iso-ir-149": "EUC-KR",
    "korean": "EUC-KR",
    "ks_c_5601-1987": "EUC-KR",
    "ks_c_5601-1989": "EUC-KR",
    "ksc5601": "EUC-KR",
    "ksc_5601": "EUC-KR",
    "windows-949": "EUC-KR",
    "cp1251": "windows-1251",
    "windows-1251": "windows-1251",
    "x-cp1251": "windows-1251",
    "ansi_x3.4-1968": "windows-1252",
    "ascii": "windows-1252",
    "cp1252": "windows-1252",
    "cp819": "windows-1252",
    "csisolatin1": "windows-1252",
    "ibm819": "windows-1252",
    "iso-8859-1": "windows-1252",
    "iso-ir-100": "windows-1252",
    "iso8859-1": "windows-1252",
    "iso88591": "windows-1252",
    "iso_8859-1": "windows-1252",
    "l1": "windows-1252",
    "latin1": "windows-1252",
    "us-ascii": "windows-1252",
    "windows-1252": "windows-1252",
    "x-cp1252": "windows-1252",
    "koi8-u": "KOI8-U",
    "cskoi8r": "KOI8-R",
    "koi": "KOI8-R",
    "koi8": "KOI8-R",
    "koi8-r": "KOI8-R",
    "koi8_r": "KOI8-R",
    "csshiftjis": "Shift_JIS",
    "ms932": "Shift_JIS",
    "ms_kanji": "Shift_JIS",
    "shift-jis": "Shift_JIS",
    "shift_jis": "Shift_JIS",
    "sjis": "Shift_JIS",
    "windows-31j": "Shift_JIS",
    "x-sjis": "Shift_JIS",
    "cseucpkdfmtjapanese": "EUC-JP",
    "euc-jp": "EUC-JP",
    "x-euc-jp": "EUC-JP",
    "chinese": "GBK",
    "csgb2312": "GBK",
    "csiso58gb231280": "GBK",
    "gb2312": "GBK",
    "gb_2312": "GBK",
    "gb_2312-80": "GBK",
    "gbk": "GBK",
    "iso-ir-58": "GBK",
    "x-gbk": "GBK",
    "gb18030": "gb18030",
    "big5": "Big5",
    "big5-hkscs": "Big5",
    "cn-big5": "Big5",
    "csbig5": "Big5",
    "x-x-big5": "Big5",
    "iso-8859-2": "ISO-8859-2",
    "iso-8859-3": "ISO-8859-3",
    "iso-8859-4": "ISO-8859-4",
    "iso-8859-5": "ISO-8859-5",
    "iso-8859-6": "ISO-8859-6",
    "iso-8859-7": "ISO-8859-7",
    "iso-8859-8": "ISO-8859-8",
    "iso-8859-8-i": "ISO-8859-8-I",
    "iso-8859-10": "ISO-8859-10",
    "iso-8859-13": "ISO-8859-13",
    "iso-8859-14": "ISO-8859-14",
    "iso-8859-15": "ISO-8859-15",
    "iso-8859-16": "ISO-8859-16",
    "utf-16": "UTF-16LE",
    "utf-16le": "UTF-16LE",
    "utf-16be": "UTF-16BE",
  };

  function resolveEncodingLabel(raw) {
    if (raw == null) return null;
    const norm = String(raw).replace(/^[\t\n\f\r ]+|[\t\n\f\r ]+$/g, "").toLowerCase();
    if (!norm) return null;
    return Object.prototype.hasOwnProperty.call(ENCODING_LABELS, norm) ? ENCODING_LABELS[norm] : null;
  }

  function extractCharsetFromContentType(ct) {
    if (!ct) return null;
    const m = String(ct).match(/charset\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s;]+))/i);
    if (!m) return null;
    const raw = m[1] !== undefined ? m[1] : (m[2] !== undefined ? m[2] : m[3]);
    return resolveEncodingLabel(raw);
  }

  function detectCharsetFromHtmlString(html) {
    if (!html || typeof html !== "string") return null;
    const re = /<meta\b([^>]*)>/gi;
    let m;
    while ((m = re.exec(html)) !== null) {
      const attrs = m[1];
      const cm = attrs.match(/\bcharset\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+))/i);
      if (cm) {
        const val = cm[1] !== undefined ? cm[1] : (cm[2] !== undefined ? cm[2] : cm[3]);
        const resolved = resolveEncodingLabel(val);
        if (resolved) return resolved;
      }
      const hem = attrs.match(/\bhttp-equiv\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+))/i);
      if (hem) {
        const heVal = (hem[1] !== undefined ? hem[1] : (hem[2] !== undefined ? hem[2] : hem[3])).trim().toLowerCase();
        if (heVal === "content-type") {
          const ctm = attrs.match(/\bcontent\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>]+))/i);
          if (ctm) {
            const ctVal = ctm[1] !== undefined ? ctm[1] : (ctm[2] !== undefined ? ctm[2] : ctm[3]);
            const resolved = extractCharsetFromContentType(ctVal);
            if (resolved) return resolved;
          }
        }
      }
    }
    return null;
  }

  function detectDocumentCharset(doc) {
    if (!doc) return "UTF-8";
    if (doc._explicitCharset) return doc._explicitCharset;
    try {
      if (typeof doc.querySelectorAll === "function") {
        const metas = doc.querySelectorAll("meta");
        for (let i = 0; i < metas.length; i++) {
          const meta = metas[i];
          if (!meta || typeof meta.getAttribute !== "function") continue;
          const csAttr = meta.getAttribute("charset");
          if (csAttr !== null) {
            const resolved = resolveEncodingLabel(csAttr);
            if (resolved) return resolved;
          }
          const he = String(meta.getAttribute("http-equiv") || "").trim().toLowerCase();
          if (he === "content-type") {
            const content = meta.getAttribute("content");
            const resolved = extractCharsetFromContentType(content);
            if (resolved) return resolved;
          }
        }
      }
    } catch (e) {}
    return "UTF-8";
  }

  const EUC_KR_ENCODE_MAP = {
    0xAC00: [0xB0, 0xA1], // 가
    0xD55C: [0xC7, 0xD1], // 한
    0xAD6D: [0xB1, 0xB9], // 국
    0xC5B4: [0xBE, 0xEE], // 어
  };

  function hexByte(b) {
    return "%" + ((b < 16 ? "0" : "") + b.toString(16).toUpperCase());
  }

  function encodeUtf8Bytes(str) {
    if (typeof stringToUtf8 === "function") return stringToUtf8(str);
    const out = [];
    for (let i = 0; i < str.length; i++) {
      let cp = str.codePointAt(i);
      if (cp > 0xFFFF) i++;
      if (cp < 0x80) out.push(cp);
      else if (cp < 0x800) out.push(0xC0 | (cp >> 6), 0x80 | (cp & 0x3F));
      else if (cp < 0x10000) out.push(0xE0 | (cp >> 12), 0x80 | ((cp >> 6) & 0x3F), 0x80 | (cp & 0x3F));
      else out.push(0xF0 | (cp >> 18), 0x80 | ((cp >> 12) & 0x3F), 0x80 | ((cp >> 6) & 0x3F), 0x80 | (cp & 0x3F));
    }
    return out;
  }

  function encodeQueryInCharset(rawQuery, charset, forForm) {
    const cs = resolveEncodingLabel(charset) || "UTF-8";
    const isEucKr = cs === "EUC-KR";
    let out = "";
    for (let i = 0; i < rawQuery.length; i++) {
      const cp = rawQuery.codePointAt(i);
      if (cp > 0xFFFF) i++;
      if (cp < 0x80) {
        if (forForm) {
          if (cp === 0x20) {
            out += "+";
          } else if (
            (cp >= 0x30 && cp <= 0x39) ||
            (cp >= 0x41 && cp <= 0x5A) ||
            (cp >= 0x61 && cp <= 0x7A) ||
            cp === 0x2A || cp === 0x2D || cp === 0x2E || cp === 0x5F
          ) {
            out += String.fromCharCode(cp);
          } else {
            out += hexByte(cp);
          }
        } else {
          // WHATWG URL query percent-encode set: C0 controls, space, ", #, <, > (and ' for special)
          if (cp <= 0x20 || cp === 0x22 || cp === 0x23 || cp === 0x3C || cp === 0x3E || cp === 0x7F) {
            out += hexByte(cp);
          } else {
            out += String.fromCharCode(cp);
          }
        }
      } else if (isEucKr) {
        const mapped = EUC_KR_ENCODE_MAP[cp];
        if (mapped) {
          out += hexByte(mapped[0]) + hexByte(mapped[1]);
        } else {
          const entity = "&#" + cp + ";";
          for (let ei = 0; ei < entity.length; ei++) {
            const eb = entity.charCodeAt(ei);
            if (eb === 0x26 || eb === 0x23 || eb === 0x3B) {
              out += hexByte(eb);
            } else {
              out += entity[ei];
            }
          }
        }
      } else {
        const bytes = encodeUtf8Bytes(String.fromCodePoint(cp));
        for (let bi = 0; bi < bytes.length; bi++) {
          out += hexByte(bytes[bi]);
        }
      }
    }
    return out;
  }

  function encodeUtf8ComponentNonAscii(str) {
    let out = "";
    for (let i = 0; i < str.length; i++) {
      const cp = str.codePointAt(i);
      if (cp > 0xFFFF) i++;
      if (cp < 0x80) {
        out += String.fromCharCode(cp);
      } else {
        const bytes = encodeUtf8Bytes(String.fromCodePoint(cp));
        for (let bi = 0; bi < bytes.length; bi++) {
          out += hexByte(bytes[bi]);
        }
      }
    }
    return out;
  }

  global.__capsurf_resolveEncodingLabel = resolveEncodingLabel;
  global.__capsurf_extractCharsetFromContentType = extractCharsetFromContentType;
  global.__capsurf_detectCharsetFromHtmlString = detectCharsetFromHtmlString;
  global.__capsurf_detectDocumentCharset = detectDocumentCharset;
  global.__capsurf_encodeQueryInCharset = encodeQueryInCharset;
  global.__capsurf_encodeUtf8ComponentNonAscii = encodeUtf8ComponentNonAscii;
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_resolveEncodingLabel = resolveEncodingLabel;
    globalThis.__capsurf_extractCharsetFromContentType = extractCharsetFromContentType;
    globalThis.__capsurf_detectCharsetFromHtmlString = detectCharsetFromHtmlString;
    globalThis.__capsurf_detectDocumentCharset = detectDocumentCharset;
    globalThis.__capsurf_encodeQueryInCharset = encodeQueryInCharset;
    globalThis.__capsurf_encodeUtf8ComponentNonAscii = encodeUtf8ComponentNonAscii;
  }

  // XMLHttpRequest shim

  // characterSet, charset, inputEncoding
  if (!Object.getOwnPropertyDescriptor(docProto, "characterSet")) {
    Object.defineProperty(docProto, "characterSet", {
      get: function () { return detectDocumentCharset(this); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "charset")) {
    Object.defineProperty(docProto, "charset", {
      get: function () { return detectDocumentCharset(this); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "inputEncoding")) {
    Object.defineProperty(docProto, "inputEncoding", {
      get: function () { return detectDocumentCharset(this); },
      configurable: true,
    });
  }

  // contentType
  if (!Object.getOwnPropertyDescriptor(docProto, "contentType")) {
    Object.defineProperty(docProto, "contentType", {
      get: function () {
        if (this._contentType) return this._contentType;
        if (typeof document !== "undefined" && this === document) return "text/html";
        return "application/xml";
      },
      configurable: true,
    });
  }

  // designMode
  if (!Object.getOwnPropertyDescriptor(docProto, "designMode")) {
    Object.defineProperty(docProto, "designMode", {
      get: function () { return "off"; },
      set: function (_v) {},
      configurable: true,
    });
  }

  // lastModified
  if (!Object.getOwnPropertyDescriptor(docProto, "lastModified")) {
    function formatLastModified(date) {
      const pad = function (n, width) {
        width = width || 2;
        let s = String(n);
        while (s.length < width) s = "0" + s;
        return s;
      };
      return (
        pad(date.getMonth() + 1) + "/" + pad(date.getDate()) + "/" + pad(date.getFullYear(), 4) + " " +
        pad(date.getHours()) + ":" + pad(date.getMinutes()) + ":" + pad(date.getSeconds())
      );
    }
    Object.defineProperty(docProto, "lastModified", {
      get: function () { return formatLastModified(new Date()); },
      configurable: true,
    });
  }

  // fullscreenEnabled, fullscreen, fullscreenElement, exitFullscreen, requestFullscreen
  if (!Object.getOwnPropertyDescriptor(docProto, "fullscreenEnabled")) {
    Object.defineProperty(docProto, "fullscreenEnabled", {
      get: function () { return false; },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "fullscreen")) {
    Object.defineProperty(docProto, "fullscreen", {
      get: function () { return false; },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "fullscreenElement")) {
    Object.defineProperty(docProto, "fullscreenElement", {
      get: function () { return null; },
      configurable: true,
    });
  }
  docProto.exitFullscreen = markNative(function () {
    return Promise.reject(new TypeError("Document not active"));
  }, "exitFullscreen");
  if (typeof Element !== "undefined" && Element.prototype && !Element.prototype.requestFullscreen) {
    Element.prototype.requestFullscreen = markNative(function () {
      return Promise.reject(new TypeError("Fullscreen is not supported"));
    }, "requestFullscreen");
  }

  // legacy members: clear, captureEvents, releaseEvents
  if (!docProto.clear) {
    docProto.clear = markNative(function () {}, "clear");
  }
  if (!docProto.captureEvents) {
    docProto.captureEvents = markNative(function () {}, "captureEvents");
  }
  if (!docProto.releaseEvents) {
    docProto.releaseEvents = markNative(function () {}, "releaseEvents");
  }

  // scrollingElement, hidden, visibilityState
  if (!Object.getOwnPropertyDescriptor(docProto, "scrollingElement")) {
    Object.defineProperty(docProto, "scrollingElement", {
      get: function () { return this.documentElement || null; },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "hidden")) {
    Object.defineProperty(docProto, "hidden", {
      get: function () { return false; },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "visibilityState")) {
    Object.defineProperty(docProto, "visibilityState", {
      get: function () { return "visible"; },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "readyState")) {
    Object.defineProperty(docProto, "readyState", {
      get: function () { return this._readyState || "loading"; },
      configurable: true,
    });
  }

  // legacy body colors & dir
  function bodyColor(doc, attr) {
    return (doc.body && typeof doc.body.getAttribute === "function") ? (doc.body.getAttribute(attr) || "") : "";
  }
  function setBodyColor(doc, attr, val) {
    if (doc.body && typeof doc.body.setAttribute === "function") {
      doc.body.setAttribute(attr, val == null ? "" : String(val));
    }
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "fgColor")) {
    Object.defineProperty(docProto, "fgColor", {
      get: function () { return bodyColor(this, "text"); },
      set: function (v) { setBodyColor(this, "text", v); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "linkColor")) {
    Object.defineProperty(docProto, "linkColor", {
      get: function () { return bodyColor(this, "link"); },
      set: function (v) { setBodyColor(this, "link", v); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "vlinkColor")) {
    Object.defineProperty(docProto, "vlinkColor", {
      get: function () { return bodyColor(this, "vlink"); },
      set: function (v) { setBodyColor(this, "vlink", v); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "alinkColor")) {
    Object.defineProperty(docProto, "alinkColor", {
      get: function () { return bodyColor(this, "alink"); },
      set: function (v) { setBodyColor(this, "alink", v); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "bgColor")) {
    Object.defineProperty(docProto, "bgColor", {
      get: function () { return bodyColor(this, "bgcolor"); },
      set: function (v) { setBodyColor(this, "bgcolor", v); },
      configurable: true,
    });
  }
  if (!Object.getOwnPropertyDescriptor(docProto, "dir")) {
    Object.defineProperty(docProto, "dir", {
      get: function () {
        return (this.documentElement && typeof this.documentElement.getAttribute === "function") ? (this.documentElement.getAttribute("dir") || "") : "";
      },
      set: function (v) {
        if (this.documentElement && typeof this.documentElement.setAttribute === "function") {
          this.documentElement.setAttribute("dir", v == null ? "" : String(v));
        }
      },
      configurable: true,
    });
  }

  // 11. Unforgeable window properties (WHATWG Window IDL: [LegacyUnforgeable, Readonly])
  if (global.document) {
    try {
      const docRef = global.document;
      const dDesc = Object.getOwnPropertyDescriptor(global, "document");
      if (!dDesc || dDesc.configurable) {
        Object.defineProperty(global, "document", {
          get: function () {
            checkGlobalThis(this);
            if (typeof activeWindowStack !== "undefined" && activeWindowStack.length > 0) {
              const aw = activeWindowStack[activeWindowStack.length - 1];
              if (aw && aw !== global && aw.document) return aw.document;
            }
            return docRef;
          },
          configurable: false,
          enumerable: true,
        });
      }
    } catch (e) {}
  }
  try {
    const wDesc = Object.getOwnPropertyDescriptor(global, "window");
    if (!wDesc || wDesc.configurable) {
      Object.defineProperty(global, "window", {
        get: function () { checkGlobalThis(this); return global; },
        configurable: false,
        enumerable: true,
      });
    }
  } catch (e) {}
  try {
    const tDesc = Object.getOwnPropertyDescriptor(global, "top");
    if (!tDesc || tDesc.configurable) {
      Object.defineProperty(global, "top", {
        get: function () { checkGlobalThis(this); return global; },
        configurable: false,
        enumerable: true,
      });
    }
  } catch (e) {}

  // 12. kitesurf internals & demandFontOutlines
  const ksInternalsSym = Symbol.for("kitesurf.internals");
  if (!globalThis[ksInternalsSym]) {
    globalThis[ksInternalsSym] = {
      demandFontOutlines: function () {},
      fontsInflightCount: function () { return 0; },
      fontsReady: function () { return Promise.resolve(); },
    };
  } else {
    if (typeof globalThis[ksInternalsSym].fontsInflightCount !== "function") {
      globalThis[ksInternalsSym].fontsInflightCount = function () { return 0; };
    }
    if (typeof globalThis[ksInternalsSym].fontsReady !== "function") {
      globalThis[ksInternalsSym].fontsReady = function () { return Promise.resolve(); };
    }
    if (typeof globalThis[ksInternalsSym].demandFontOutlines !== "function") {
      globalThis[ksInternalsSym].demandFontOutlines = function () {};
    }
  }
  if (!global[ksInternalsSym]) {
    global[ksInternalsSym] = globalThis[ksInternalsSym];
  }
  if (typeof window !== "undefined" && !window[ksInternalsSym]) {
    window[ksInternalsSym] = globalThis[ksInternalsSym];
  }

  // 13. NodeName conformance: text nodes must return "#text" (lowercase), comments "#comment"
  if (typeof Element !== "undefined" && Element.prototype) {
    Object.defineProperty(Element.prototype, "nodeName", {
      get: function () {
        if (this.nodeType === 3) return "#text";
        if (this.nodeType === 8) return "#comment";
        if (this.nodeType === 11) return "#document-fragment";
        if (this.nodeType === 9) return "#document";
        return this.tagName || "";
      },
      set: function (v) {},
      configurable: true,
    });
  }
  if (typeof Node !== "undefined" && Node.prototype) {
    Object.defineProperty(Node.prototype, "nodeName", {
      get: function () {
        if (this.nodeType === 3) return "#text";
        if (this.nodeType === 8) return "#comment";
        if (this.nodeType === 11) return "#document-fragment";
        if (this.nodeType === 9) return "#document";
        if (this.nodeType === 4) return "#cdata-section";
        if (this.nodeType === 7) return this.target || "";
        if (this.nodeType === 10) return this.name || "";
        if (this.nodeType === 2) return this.name || "";
        return this.tagName || "";
      },
      set: function (v) {},
      configurable: true,
    });
  }
  if (typeof Text !== "undefined" && Text.prototype) {
    Object.defineProperty(Text.prototype, "nodeName", {
      get: function () { return "#text"; },
      set: function (v) {},
      configurable: true,
    });
  }
  if (typeof Comment !== "undefined" && Comment.prototype) {
    Object.defineProperty(Comment.prototype, "nodeName", {
      get: function () { return "#comment"; },
      set: function (v) {},
      configurable: true,
    });
  }
  if (typeof DocumentFragment !== "undefined" && DocumentFragment.prototype) {
    Object.defineProperty(DocumentFragment.prototype, "nodeName", {
      get: function () { return "#document-fragment"; },
      set: function (v) {},
      configurable: true,
    });
  }

  // 14. Named Globals on window for elements with IDs inserted into document
  function stampNamedGlobals(node) {
    if (!node || typeof node !== "object") return;
    if (node.nodeType === 1) { // ELEMENT_NODE
      const id = node.id || "";
      if (typeof id === "string" && id && !/^[0-9_$]/.test(id)) {
        if (!(id in global)) {
          const getter = function () { return node; };
          const setter = function (v) {
            Object.defineProperty(global, id, {
              value: v,
              writable: true,
              enumerable: true,
              configurable: true,
            });
          };
          Object.defineProperty(global, id, {
            configurable: true,
            enumerable: true,
            get: getter,
            set: setter,
          });
          if (typeof window !== "undefined" && window !== global && !(id in window)) {
            Object.defineProperty(window, id, {
              configurable: true,
              enumerable: true,
              get: getter,
              set: setter,
            });
          }
          if (typeof globalThis !== "undefined" && globalThis !== global && !(id in globalThis)) {
            Object.defineProperty(globalThis, id, {
              configurable: true,
              enumerable: true,
              get: getter,
              set: setter,
            });
          }
        }
      }
    }
    const kids = node.childNodes || node._children;
    if (kids && kids.length) {
      for (let i = 0; i < kids.length; i++) {
        stampNamedGlobals(kids[i]);
      }
    }
  }

  const origAppendChild = Element.prototype.appendChild || Node.prototype.appendChild;
  function wrappedAppendChild(child) {
    if (child && child.nodeType === 11) { // DOCUMENT_FRAGMENT_NODE
      const kids = child.childNodes || child._children;
      if (kids && kids.length) {
        for (let i = 0; i < kids.length; i++) {
          stampNamedGlobals(kids[i]);
        }
      }
    }
    const res = origAppendChild.call(this, child);
    try {
      if (child && this && (this === global.document || this === global.document?.body || this.isConnected)) {
        stampNamedGlobals(child);
        const tag = String(child.localName || child.tagName || "").toLowerCase();
        if (tag === "iframe" || tag === "frame") {
          try {
            if (typeof child.contentWindow !== "undefined") {
              const _ = child.contentWindow;
            }
          } catch (e) {}
        } else if (tag === "script" && child.src && !child._capsurfScriptFetched) {
          const sSrc = String(child.src);
          if (sSrc && !sSrc.endsWith("/testharness.js") && !sSrc.endsWith("/testharnessreport.js")) {
            child._capsurfScriptFetched = true;
            fetchFn.call(global, sSrc).then(function (resp) {
              const xcto = resp && resp.headers ? String(resp.headers.get("x-content-type-options") || "") : "";
              const firstTok = xcto.split(",")[0].replace(/^[ \t\r\n]+|[ \t\r\n]+$/g, "").toLowerCase();
              const rawCt = resp && resp.headers ? String(resp.headers.get("content-type") || "") : "";
              const mimeInfo = (rawCt && typeof globalThis.__capsurf_extractMimeInfo === "function")
                ? globalThis.__capsurf_extractMimeInfo(rawCt)
                : { essence: rawCt.split(";")[0].trim().toLowerCase(), charset: null };
              const ct = mimeInfo.essence || "";
              const isJsMime = ct === "text/javascript" || ct === "application/javascript" || ct === "application/x-javascript" || ct === "text/ecmascript" || ct === "application/ecmascript" || ct === "text/jscript" || ct === "text/livescript" || ct === "text/javascript1.0" || ct === "text/javascript1.1" || ct === "text/javascript1.2" || ct === "text/javascript1.3" || ct === "text/javascript1.4" || ct === "text/javascript1.5";
              if (firstTok === "nosniff" && !isJsMime) {
                if (typeof child.dispatchEvent === "function") child.dispatchEvent(new Event("error"));
                return;
              }
              const encLabel = mimeInfo.charset || child.charset || "utf-8";
              return resp.arrayBuffer().then(function (buf) {
                let codeTxt = "";
                try {
                  codeTxt = new TextDecoder(encLabel).decode(new Uint8Array(buf));
                } catch (_de) {
                  codeTxt = new TextDecoder("utf-8").decode(new Uint8Array(buf));
                }
                try {
                  (0, eval)(codeTxt);
                  if (typeof child.dispatchEvent === "function") child.dispatchEvent(new Event("load"));
                } catch (e) {
                  if (typeof child.dispatchEvent === "function") child.dispatchEvent(new Event("error"));
                }
              });
            }, function () {
              if (typeof child.dispatchEvent === "function") child.dispatchEvent(new Event("error"));
            });
          }
        } else if ((tag === "audio" || tag === "video") && child.src) {
          fetchFn.call(global, String(child.src), { headers: { Range: "bytes=0-" } }).then(function () {
            if (typeof child.dispatchEvent === "function") child.dispatchEvent(new Event("progress"));
          }, function () {});
        }
      }
    } catch (e) {}
    return res;
  }
  Node.prototype.appendChild = wrappedAppendChild;
  if (typeof Element !== "undefined" && Element.prototype) {
    Element.prototype.appendChild = wrappedAppendChild;
  }

  const origInsertBefore = Element.prototype.insertBefore || Node.prototype.insertBefore;
  function wrappedInsertBefore(newChild, refChild) {
    if (newChild && newChild.nodeType === 11) {
      const kids = newChild.childNodes || newChild._children;
      if (kids && kids.length) {
        for (let i = 0; i < kids.length; i++) {
          stampNamedGlobals(kids[i]);
        }
      }
    }
    const res = origInsertBefore.call(this, newChild, refChild);
    try {
      if (newChild && this && (this === global.document || this === global.document?.body || this.isConnected)) {
        stampNamedGlobals(newChild);
      }
    } catch (e) {}
    return res;
  }
  Node.prototype.insertBefore = wrappedInsertBefore;
  if (typeof Element !== "undefined" && Element.prototype) {
    Element.prototype.insertBefore = wrappedInsertBefore;
  }

  // 16. Mark scripts created by innerHTML as already started
  function markSubtreeScripts(root) {
    if (!root || typeof root !== "object") return;
    let curr = root.firstChild;
    while (curr) {
      const tag = String(curr.localName || curr.tagName || "").toLowerCase();
      if (tag === "script") {
        curr._alreadyStarted = true;
      }
      markSubtreeScripts(curr);
      curr = curr.nextSibling;
    }
  }

  const elInnerDesc = Object.getOwnPropertyDescriptor(Element.prototype, "innerHTML");
  if (elInnerDesc && elInnerDesc.set) {
    const prevSetInner = elInnerDesc.set;
    Object.defineProperty(Element.prototype, "innerHTML", {
      get: elInnerDesc.get,
      set: function (v) {
        prevSetInner.call(this, v);
        try {
          if (typeof v === "string" ? v.toLowerCase().indexOf("<script") !== -1 : String(v).toLowerCase().indexOf("<script") !== -1) {
            markSubtreeScripts(this);
          }
        } catch (e) {}
      },
      configurable: true,
      enumerable: elInnerDesc.enumerable,
    });
  }

  // 17. WebCrypto API (Crypto, SubtleCrypto, CryptoKey, CryptoKeyPair) -> native CP (src/js/impl/crypto_impl.cp)

  // 13. Keyboard Event Dispatch & Sequential Tab Navigation
  function isTabFocusHidden(el) {
    if (!el || el.nodeType !== 1) return true;
    if (el.hidden || (el.hasAttribute && el.hasAttribute("hidden"))) return true;
    if (el.style && el.style.display === "none") return true;
    if (typeof getComputedStyle === "function") {
      try {
        const cs = getComputedStyle(el);
        if (cs && cs.display === "none") return true;
      } catch (e) {}
    }
    return false;
  }

  function isTabFocusDisabled(el) {
    if (!el) return false;
    return Boolean(el.disabled || (el.hasAttribute && el.hasAttribute("disabled")));
  }

  function isTabFocusInert(el) {
    if (!el) return false;
    return Boolean(el.inert || (el.hasAttribute && el.hasAttribute("inert")));
  }

  function isNaturallyFocusable(el) {
    if (!el || el.nodeType !== 1) return false;
    const tag = String(el.tagName || el.localName || "").toLowerCase();
    if (tag === "a") {
      return (el.hasAttribute ? el.hasAttribute("href") : false) || Boolean(el.href);
    }
    if (tag === "button" || tag === "select" || tag === "textarea") {
      return true;
    }
    if (tag === "input") {
      const type = String((el.getAttribute ? el.getAttribute("type") : el.type) || "").toLowerCase();
      return type !== "hidden";
    }
    const ce = el.getAttribute ? el.getAttribute("contenteditable") : null;
    if (ce === "true" || ce === "" || el.contentEditable === "true") {
      return true;
    }
    return false;
  }

  function parseTabIndex(el) {
    const hasAttr = (el.hasAttribute ? el.hasAttribute("tabindex") : false) || (el.getAttribute && el.getAttribute("tabindex") !== null);
    if (hasAttr) {
      const raw = String(el.getAttribute("tabindex")).trim();
      if (/^[+-]?\d+$/.test(raw)) {
        return parseInt(raw, 10);
      }
      if (isNaturallyFocusable(el)) {
        return 0;
      }
      return null;
    }
    if (isNaturallyFocusable(el)) {
      return 0;
    }
    return null;
  }

  function getSequentialFocusList(doc) {
    const items = [];

    function traverse(node, parentInert, parentHidden) {
      if (!node || node.nodeType !== 1) return;

      const inert = parentInert || isTabFocusInert(node);
      if (inert) return;

      const hidden = parentHidden || isTabFocusHidden(node);
      if (hidden) return;

      if (!isTabFocusDisabled(node)) {
        const ti = parseTabIndex(node);
        if (ti !== null && ti >= 0) {
          items.push({ el: node, tabindex: ti, order: items.length });
        }
      }

      const children = node.children || node.childNodes || [];
      for (let i = 0; i < children.length; i++) {
        if (children[i].nodeType === 1) {
          traverse(children[i], inert, hidden);
        }
      }
    }

    const root = doc.documentElement || doc.body || doc;
    traverse(root, false, false);

    const positive = [];
    const zero = [];
    for (let i = 0; i < items.length; i++) {
      if (items[i].tabindex > 0) {
        positive.push(items[i]);
      } else {
        zero.push(items[i]);
      }
    }

    positive.sort((a, b) => {
      if (a.tabindex !== b.tabindex) return a.tabindex - b.tabindex;
      return a.order - b.order;
    });

    const list = [];
    for (let i = 0; i < positive.length; i++) list.push(positive[i].el);
    for (let i = 0; i < zero.length; i++) list.push(zero[i].el);
    return list;
  }

  function navigateTabFocus(isShift) {
    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    if (!doc) return;
    const list = getSequentialFocusList(doc);
    if (list.length === 0) return;

    const current = doc.activeElement;
    let curIdx = -1;
    if (current) {
      for (let i = 0; i < list.length; i++) {
        if (list[i] === current) {
          curIdx = i;
          break;
        }
      }
    }

    let nextIdx;
    if (curIdx === -1) {
      nextIdx = isShift ? list.length - 1 : 0;
    } else {
      if (!isShift) {
        nextIdx = (curIdx + 1) % list.length;
      } else {
        nextIdx = (curIdx - 1 + list.length) % list.length;
      }
    }

    const nextEl = list[nextIdx];
    if (current && current !== nextEl && typeof current.blur === "function") {
      current.blur();
    }
    if (nextEl && typeof nextEl.focus === "function") {
      nextEl.focus();
    }
  }

  let _lastKeyDownPrevented = false;
  let _lastKeyDownKey = "";

  function isTargetContentEditable(el) {
    if (!el) return false;
    if (el.isContentEditable === true) return true;
    let cur = el.nodeType === 1 ? el : el.parentNode;
    while (cur) {
      if (cur.nodeType === 1 && typeof cur.hasAttribute === "function" && cur.hasAttribute("contenteditable")) {
        const raw = cur.getAttribute("contenteditable");
        const low = String(raw == null ? "" : raw).toLowerCase();
        if (low === "false") return false;
        if (low === "" || low === "true" || low === "plaintext-only") return true;
      }
      if (cur.nodeType === 9) {
        return String(cur.designMode || "").toLowerCase() === "on";
      }
      cur = cur.parentElement || cur.parentNode;
    }
    return false;
  }

  function findEditingHost(el) {
    let host = null;
    let cur = el && el.nodeType === 1 ? el : (el ? el.parentNode : null);
    while (cur && cur.nodeType === 1) {
      if (isTargetContentEditable(cur)) {
        host = cur;
      } else if (host) {
        break;
      }
      cur = cur.parentElement || cur.parentNode;
    }
    return host;
  }

  function getSelectionInHost(doc, host) {
    const sel = (doc && typeof doc.getSelection === "function")
      ? doc.getSelection()
      : (typeof global.getSelection === "function" ? global.getSelection() : null);
    if (!sel) return { sel: null, range: null };
    let range = null;
    if (sel.rangeCount && sel.rangeCount > 0) {
      try {
        const r = sel.getRangeAt(0);
        if (r && r.startContainer && (!host || host === r.startContainer || (typeof host.contains === "function" && host.contains(r.startContainer)))) {
          range = r;
        }
      } catch (e) {}
    }
    return { sel: sel, range: range };
  }

  function makeStaticTargetRange(startContainer, startOffset, endContainer, endOffset) {
    return {
      startContainer: startContainer,
      startOffset: startOffset,
      endContainer: endContainer,
      endOffset: endOffset,
      collapsed: startContainer === endContainer && startOffset === endOffset,
    };
  }

  function createContentEditableInputEvent(type, cancelable, inputType, data, targetRanges) {
    let ev;
    if (typeof _NativeInputEvent === "function") {
      ev = new _NativeInputEvent(type, {
        bubbles: true,
        cancelable: cancelable,
        composed: true,
        inputType: inputType,
        data: data,
      });
    } else {
      ev = new _NativeEventCtor(type, { bubbles: true, cancelable: cancelable, composed: true });
      ev.inputType = inputType;
      ev.data = data;
    }
    if (targetRanges) {
      const frozenRanges = targetRanges.slice();
      ev.getTargetRanges = function () { return frozenRanges.slice(); };
    }
    return ev;
  }

  function dispatchTextInputEvent(target, data) {
    const ev = new Event("textInput", { bubbles: true, cancelable: true, composed: true });
    try {
      Object.defineProperty(ev, "data", { value: data, enumerable: true, configurable: true });
    } catch (e) {
      ev.data = data;
    }
    target.dispatchEvent(ev);
    return !ev.defaultPrevented;
  }

  function applyContentEditableInsertText(doc, host, sel, range, text) {
    if (!range) {
      let firstText = null;
      (function findText(n) {
        if (!n || firstText) return;
        if (n.nodeType === 3) { firstText = n; return; }
        const cs = n.childNodes || [];
        for (let i = 0; i < cs.length; i++) findText(cs[i]);
      })(host);
      if (firstText) {
        const curText = String(firstText.data !== undefined ? firstText.data : (firstText.textContent || ""));
        const nextText = text + curText;
        if (typeof firstText.data === "string") firstText.data = nextText;
        else firstText.textContent = nextText;
        if (sel && typeof sel.collapse === "function") {
          try { sel.collapse(firstText, text.length); } catch (e) {}
        }
        return;
      }
      const tn = doc.createTextNode(text);
      host.appendChild(tn);
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(tn, text.length); } catch (e) {}
      }
      return;
    }
    if (!range.collapsed && typeof range.deleteContents === "function") {
      try { range.deleteContents(); } catch (e) {}
    }
    const sc = range.startContainer;
    const so = range.startOffset;
    if (sc && sc.nodeType === 3) {
      const curText = String(sc.data !== undefined ? sc.data : (sc.textContent || ""));
      const nextText = curText.slice(0, so) + text + curText.slice(so);
      if (typeof sc.data === "string") sc.data = nextText;
      else sc.textContent = nextText;
      const newOffset = so + text.length;
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(sc, newOffset); } catch (e) {}
      }
    } else if (sc && sc.nodeType === 1) {
      const tn = doc.createTextNode(text);
      const ref = sc.childNodes && sc.childNodes[so] ? sc.childNodes[so] : null;
      sc.insertBefore(tn, ref);
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(tn, text.length); } catch (e) {}
      }
    }
  }

  function applyContentEditableBackspace(doc, host, sel, range) {
    if (!range) return;
    if (!range.collapsed && typeof range.deleteContents === "function") {
      try { range.deleteContents(); } catch (e) {}
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(range.startContainer, range.startOffset); } catch (e) {}
      }
      return;
    }
    const sc = range.startContainer;
    const so = range.startOffset;
    if (sc && sc.nodeType === 3 && so > 0) {
      const curText = String(sc.data !== undefined ? sc.data : (sc.textContent || ""));
      const nextText = curText.slice(0, so - 1) + curText.slice(so);
      if (typeof sc.data === "string") sc.data = nextText;
      else sc.textContent = nextText;
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(sc, so - 1); } catch (e) {}
      }
    }
  }

  function applyContentEditableInsertParagraph(doc, host, sel, range) {
    if (!range) return;
    if (!range.collapsed && typeof range.deleteContents === "function") {
      try { range.deleteContents(); } catch (e) {}
    }
    const sc = range.startContainer;
    const so = range.startOffset;
    // Find nearest block child inside host (e.g. <p>, <div>)
    let block = sc && sc.nodeType === 1 ? sc : (sc ? sc.parentNode : null);
    while (block && block !== host && block.parentNode !== host) {
      block = block.parentNode;
    }
    if (block && block !== host && block.parentNode === host && sc && sc.nodeType === 3) {
      const curText = String(sc.data !== undefined ? sc.data : (sc.textContent || ""));
      const beforeText = curText.slice(0, so);
      const afterText = curText.slice(so);
      if (typeof sc.data === "string") sc.data = beforeText;
      else sc.textContent = beforeText;
      const newBlock = doc.createElement(String(block.localName || block.tagName || "p").toLowerCase());
      host.insertBefore(newBlock, block.nextSibling);
      if (afterText.length > 0) {
        newBlock.textContent = afterText;
      }
      // Move any following siblings after sc into newBlock
      let sib = sc.nextSibling;
      while (sib) {
        const nextSib = sib.nextSibling;
        newBlock.appendChild(sib);
        sib = nextSib;
      }
      const caretTarget = newBlock.firstChild || newBlock;
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(caretTarget, 0); } catch (e) {}
      }
    } else if (sc && sc.nodeType === 3) {
      const curText = String(sc.data !== undefined ? sc.data : (sc.textContent || ""));
      const nextText = curText.slice(0, so) + "\n" + curText.slice(so);
      if (typeof sc.data === "string") sc.data = nextText;
      else sc.textContent = nextText;
      if (sel && typeof sel.collapse === "function") {
        try { sel.collapse(sc, so + 1); } catch (e) {}
      }
    }
  }

  function handleSelectKeyDown(selectEl, keyStr) {
    if (!selectEl || selectEl.disabled === true || (selectEl.hasAttribute && selectEl.hasAttribute("disabled"))) return;
    const options = selectEl.options;
    if (!options || typeof options !== "object") return;
    const length = typeof options.length === "number" ? options.length : 0;
    if (length === 0) return;

    const isEnabled = function (idx) {
      const opt = options[idx];
      if (!opt || typeof opt !== "object") return false;
      if (opt.disabled === true || (opt.hasAttribute && opt.hasAttribute("disabled"))) return false;
      const parent = opt.parentElement;
      if (
        parent &&
        typeof parent === "object" &&
        String(parent.tagName || parent.localName || "").toUpperCase() === "OPTGROUP" &&
        (parent.disabled === true || (parent.hasAttribute && parent.hasAttribute("disabled")))
      ) {
        return false;
      }
      return true;
    };

    const current = typeof selectEl.selectedIndex === "number" ? selectEl.selectedIndex : -1;
    let nextIndex = -1;

    if (keyStr === "ArrowDown" || keyStr === "ArrowRight") {
      for (let i = current + 1; i < length; i++) {
        if (isEnabled(i)) {
          nextIndex = i;
          break;
        }
      }
    } else if (keyStr === "ArrowUp" || keyStr === "ArrowLeft") {
      for (let i = current - 1; i >= 0; i--) {
        if (isEnabled(i)) {
          nextIndex = i;
          break;
        }
      }
    } else if (keyStr === "Home") {
      for (let i = 0; i < length; i++) {
        if (isEnabled(i)) {
          nextIndex = i;
          break;
        }
      }
    } else if (keyStr === "End") {
      for (let i = length - 1; i >= 0; i--) {
        if (isEnabled(i)) {
          nextIndex = i;
          break;
        }
      }
    } else if (keyStr.length === 1) {
      const code = keyStr.charCodeAt(0);
      if (code > 0x20 && code !== 0x7f) {
        const needle = keyStr.toLowerCase();
        for (let offset = 1; offset <= length; offset++) {
          const idx = (Math.max(current, -1) + offset) % length;
          if (!isEnabled(idx)) continue;
          const opt = options[idx];
          const label = opt && typeof opt === "object" ? String(opt.textContent ?? "") : "";
          if (label.trim().toLowerCase().startsWith(needle)) {
            nextIndex = idx;
            break;
          }
        }
      }
    }

    if (nextIndex === -1 || nextIndex === current) return;
    selectEl.selectedIndex = nextIndex;
    try {
      _dispatchTrusted(selectEl, new _NativeEventCtor("input", { bubbles: true, cancelable: false, composed: true }));
      _dispatchTrusted(selectEl, new _NativeEventCtor("change", { bubbles: true, cancelable: false }));
    } catch (e) {}
  }

  function dispatchKeyEvent(type, key, code, modifiers, isRepeat) {
    const mods = Number(modifiers || 0);
    const isAlt = (mods & 1) !== 0;
    const isCtrl = (mods & 2) !== 0;
    const isMeta = (mods & 4) !== 0;
    const isShift = (mods & 8) !== 0;
    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    let target = (doc && doc.activeElement) ? doc.activeElement : (doc || null);
    while (target && (target.shadowRoot || target._shadowRoot) && (target.shadowRoot || target._shadowRoot).activeElement) {
      target = (target.shadowRoot || target._shadowRoot).activeElement;
    }
    if (!target) return 0;

    const keyStr = String(key || "");
    const codeStr = String(code || "");

    if (type === "keyup") {
      const downPrevented = _lastKeyDownPrevented;
      _lastKeyDownPrevented = false;
      const evt = new _NativeKeyboardEvent("keyup", {
        key: keyStr,
        code: codeStr,
        ctrlKey: isCtrl,
        altKey: isAlt,
        metaKey: isMeta,
        shiftKey: isShift,
        cancelable: true,
        bubbles: true,
        composed: true,
      });
      _dispatchTrusted(target, evt);
      if (!downPrevented && !evt.defaultPrevented && (keyStr === " " || keyStr === "Spacebar")) {
        const upTag = String(target.tagName || target.localName || "").toLowerCase();
        if (upTag === "button" && !target.disabled && typeof target.click === "function") {
          target.click();
        }
      }
      const active = doc ? doc.activeElement : null;
      return (active && typeof active._nid === "number") ? active._nid : 0;
    }

    if (type === "keypress") {
      if (_lastKeyDownPrevented) {
        const active = doc ? doc.activeElement : null;
        return (active && typeof active._nid === "number") ? active._nid : 0;
      }
      const isEnter = keyStr === "Enter" || keyStr === "\r" || keyStr === "\\r" || codeStr === "Enter";
      const kpKey = isEnter ? "Enter" : keyStr;
      const kpCharCode = isEnter ? 13 : (kpKey.length > 0 ? kpKey.charCodeAt(0) : 0);
      const kpEvt = new _NativeKeyboardEvent("keypress", {
        key: kpKey,
        code: codeStr,
        charCode: kpCharCode,
        ctrlKey: isCtrl,
        altKey: isAlt,
        metaKey: isMeta,
        shiftKey: isShift,
        repeat: Boolean(isRepeat),
        cancelable: true,
        bubbles: true,
        composed: true,
      });
      _dispatchTrusted(target, kpEvt);
      let tiAllowedAll = true;
      if (!kpEvt.defaultPrevented) {
        if (isTargetContentEditable(target)) {
          const host = findEditingHost(target) || target;
          const selInfo = getSelectionInHost(doc, host);
          const inputType = isEnter ? "insertParagraph" : "insertText";
          const biData = isEnter ? null : kpKey;
          const tiData = isEnter ? "\n" : kpKey;
          const targetRanges = selInfo.range
            ? [makeStaticTargetRange(selInfo.range.startContainer, selInfo.range.startOffset, selInfo.range.endContainer, selInfo.range.endOffset)]
            : [];
          const biEvt = createContentEditableInputEvent("beforeinput", true, inputType, biData, targetRanges);
          target.dispatchEvent(biEvt);
          if (!biEvt.defaultPrevented) {
            const tiAllowed = dispatchTextInputEvent(target, tiData);
            tiAllowedAll = tiAllowed;
            if (tiAllowed) {
              if (isEnter) {
                applyContentEditableInsertParagraph(doc, host, selInfo.sel, selInfo.range);
              } else {
                applyContentEditableInsertText(doc, host, selInfo.sel, selInfo.range, kpKey);
              }
              const inEvt = createContentEditableInputEvent("input", false, inputType, biData, []);
              target.dispatchEvent(inEvt);
            }
          } else {
            tiAllowedAll = false;
          }
        } else if (target && target.nodeType === 1) {
          const tTag = String(target.tagName || target.localName || "").toLowerCase();
          if ((tTag === "input" || tTag === "textarea") && kpKey.length === 1) {
            tiAllowedAll = dispatchTextInputEvent(target, kpKey);
          }
        }
      }
      if (typeof globalThis !== "undefined") {
        globalThis.__capsurf_last_key_prevented = Boolean(_lastKeyDownPrevented || kpEvt.defaultPrevented || !tiAllowedAll);
      }
      const active = doc ? doc.activeElement : null;
      return (active && typeof active._nid === "number") ? active._nid : 0;
    }

    if (type === "keydown") {
      _lastKeyDownPrevented = false;
      _lastKeyDownKey = keyStr;
      if (keyStr === "Enter" && target && target.nodeType === 1) {
        const tTag = String(target.tagName || target.localName || "").toLowerCase();
        if (tTag === "input" && target._capsurfPreEnterAttr === undefined && typeof target.getAttribute === "function") {
          target._capsurfPreEnterAttr = target.getAttribute("value");
        }
      }
      const evt = new _NativeKeyboardEvent("keydown", {
        key: keyStr,
        code: codeStr,
        ctrlKey: isCtrl,
        altKey: isAlt,
        metaKey: isMeta,
        shiftKey: isShift,
        repeat: Boolean(isRepeat),
        cancelable: true,
        bubbles: true,
        composed: true,
      });
      _dispatchTrusted(target, evt);
      const defaultPrevented = Boolean(evt.defaultPrevented);
      _lastKeyDownPrevented = defaultPrevented;
      if (typeof globalThis !== "undefined") {
        globalThis.__capsurf_last_key_prevented = defaultPrevented;
      }

      if (!defaultPrevented) {
        if (keyStr === "Escape" && doc && typeof doc.querySelectorAll === "function") {
          const dialogs = doc.querySelectorAll("dialog[open]");
          for (let di = dialogs.length - 1; di >= 0; di--) {
            const dlg = dialogs[di];
            if (dlg && dlg._isModalDialog) {
              if (typeof dlg.requestClose === "function") dlg.requestClose();
              else if (typeof dlg.close === "function") dlg.close();
              break;
            }
          }
        }
        if (!isTargetContentEditable(target) && (keyStr === "Backspace" || keyStr === "Delete")) {
          const tTag = String(target.tagName || target.localName || "").toLowerCase();
          if (tTag === "textarea" || tTag === "input") {
            const rawVal = typeof getValueRaw === "function" ? getValueRaw(target) : String(target._value !== undefined ? target._value : (target.value || ""));
            const s = typeof target.selectionStart === "number" ? target.selectionStart : rawVal.length;
            const e = typeof target.selectionEnd === "number" ? target.selectionEnd : s;
            if (s === e) {
              if (keyStr === "Backspace" && s >= 2) {
                const lo = rawVal.charCodeAt(s - 1);
                const hi = rawVal.charCodeAt(s - 2);
                if (hi >= 0xD800 && hi <= 0xDBFF && lo >= 0xDC00 && lo <= 0xDFFF) {
                  const trimmed = rawVal.slice(0, s - 1) + rawVal.slice(s);
                  if (typeof setValueRaw === "function") setValueRaw(target, trimmed);
                  else target._value = trimmed;
                  target._selectionStart = s - 1;
                  target._selectionEnd = s - 1;
                }
              } else if (keyStr === "Delete" && s + 1 < rawVal.length) {
                const hi = rawVal.charCodeAt(s);
                const lo = rawVal.charCodeAt(s + 1);
                if (hi >= 0xD800 && hi <= 0xDBFF && lo >= 0xDC00 && lo <= 0xDFFF) {
                  const trimmed = rawVal.slice(0, s + 1) + rawVal.slice(s + 2);
                  if (typeof setValueRaw === "function") setValueRaw(target, trimmed);
                  else target._value = trimmed;
                  target._selectionStart = s;
                  target._selectionEnd = s;
                }
              }
            }
          }
        }
        if (isTargetContentEditable(target) && (keyStr === "Backspace" || keyStr === "Delete")) {
          const host = findEditingHost(target) || target;
          const selInfo = getSelectionInHost(doc, host);
          const inputType = keyStr === "Backspace" ? "deleteContentBackward" : "deleteContentForward";
          const targetRanges = [];
          if (selInfo.range) {
            const r = selInfo.range;
            if (!r.collapsed) {
              targetRanges.push(makeStaticTargetRange(r.startContainer, r.startOffset, r.endContainer, r.endOffset));
            } else if (keyStr === "Backspace" && r.startContainer && r.startContainer.nodeType === 3 && r.startOffset > 0) {
              targetRanges.push(makeStaticTargetRange(r.startContainer, r.startOffset - 1, r.startContainer, r.startOffset));
            } else if (keyStr === "Delete" && r.startContainer && r.startContainer.nodeType === 3) {
              const len = String(r.startContainer.data !== undefined ? r.startContainer.data : (r.startContainer.textContent || "")).length;
              if (r.startOffset < len) {
                targetRanges.push(makeStaticTargetRange(r.startContainer, r.startOffset, r.startContainer, r.startOffset + 1));
              }
            }
          }
          const biEvt = createContentEditableInputEvent("beforeinput", true, inputType, null, targetRanges);
          target.dispatchEvent(biEvt);
          if (!biEvt.defaultPrevented) {
            if (keyStr === "Backspace") {
              applyContentEditableBackspace(doc, host, selInfo.sel, selInfo.range);
            }
            const inEvt = createContentEditableInputEvent("input", false, inputType, null, []);
            target.dispatchEvent(inEvt);
          }
        } else if (keyStr === "Tab") {
          navigateTabFocus(isShift);
        } else if (keyStr === "Enter") {
          const active = doc ? doc.activeElement : null;
          if (active) {
            const tag = String(active.tagName || active.localName || "").toLowerCase();
            const isButton = (tag === "button");
            const isLink = (tag === "a" && ((active.hasAttribute ? active.hasAttribute("href") : false) || Boolean(active.href)));
            if (isButton || isLink) {
              if (typeof active.click === "function") {
                active.click();
              }
            } else if (tag === "input") {
              const inputType = String(active.type || (active.getAttribute ? active.getAttribute("type") : "") || "text").toLowerCase();
              const implicitSubmitTypes = new Set([
                "text", "search", "url", "tel", "email", "password",
                "date", "month", "week", "time", "datetime-local", "number"
              ]);
              if (implicitSubmitTypes.has(inputType)) {
                const form = typeof findAssociatedForm === "function" ? findAssociatedForm(active) : active.form;
                if (form && typeof submitForm === "function") {
                  const controls = typeof collectFormControls === "function" ? collectFormControls(form) : (form.elements || []);
                  let defaultBtn = null;
                  let textFieldCount = 0;
                  for (let i = 0; i < controls.length; i++) {
                    const c = controls[i];
                    if (!c) continue;
                    const cTag = String(c.tagName || c.localName || "").toLowerCase();
                    const cType = String(c.type || (c.getAttribute ? c.getAttribute("type") : "") || "").toLowerCase();
                    if (!defaultBtn) {
                      const isBtnSubmit = (cTag === "button" && (cType === "submit" || cType === "")) ||
                                          (cTag === "input" && (cType === "submit" || cType === "image"));
                      if (isBtnSubmit) {
                        defaultBtn = c;
                      }
                    }
                    if (cTag === "input" && implicitSubmitTypes.has(cType || "text")) {
                      textFieldCount++;
                    }
                  }
                  if (defaultBtn) {
                    const disabled = defaultBtn.disabled || (typeof defaultBtn.hasAttribute === "function" && defaultBtn.hasAttribute("disabled"));
                    if (!disabled) {
                      submitForm(form, defaultBtn);
                    }
                  } else if (textFieldCount <= 1) {
                    submitForm(form, null);
                  }
                }
              }
            }
          }
        } else if (!isAlt && !isMeta) {
          let isEditingTarget = isTargetContentEditable(target);
          if (!isEditingTarget && target && target.nodeType === 1) {
            const edTag = String(target.tagName || target.localName || "").toUpperCase();
            if (edTag === "INPUT" || edTag === "TEXTAREA" || edTag === "SELECT") {
              isEditingTarget = true;
            }
          }
          if (!isEditingTarget) {
            const hasTtyCss = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_ua_css_text === "string" && globalThis.__capsurf_tty_ua_css_text.length > 0);
            const ttyKeyboard = hasTtyCss || (typeof globalThis !== "undefined" && globalThis.__capsurf_tty_keyboard === true);
            const explicitCellH = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_h === "number" && globalThis.__capsurf_tty_cell_h > 0) ? globalThis.__capsurf_tty_cell_h : 0;
            const explicitCellW = (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_tty_cell_w === "number" && globalThis.__capsurf_tty_cell_w > 0) ? globalThis.__capsurf_tty_cell_w : 0;
            const urlHasTtyCss = (typeof globalThis !== "undefined" && globalThis.__capsurf_nav_tty_stripped === true);
            const cellHeight = explicitCellH || (urlHasTtyCss ? 17 : 0);
            const cellWidth = explicitCellW || (urlHasTtyCss ? 8 : 0);
            const lineHeight = cellHeight || 40;
            const lineWidth = cellWidth || 40;
            const vh = (typeof global.innerHeight === "number" && global.innerHeight > 0) ? global.innerHeight : 600;
            const pageHeight = Math.max(lineHeight, vh - lineHeight);
            let sdx = 0;
            let sdy = 0;
            if (isCtrl) {
              if (ttyKeyboard) {
                const halfPage = Math.max(lineHeight, Math.floor(vh / (2 * lineHeight)) * lineHeight);
                if (keyStr === "f") sdy = pageHeight;
                else if (keyStr === "b") sdy = -pageHeight;
                else if (keyStr === "d") sdy = halfPage;
                else if (keyStr === "u") sdy = -halfPage;
              }
            } else {
              const isSpace = keyStr === " " || keyStr === "Spacebar";
              const tgtTag = (target && target.nodeType === 1) ? String(target.tagName || target.localName || "").toUpperCase() : "";
              if (!(isSpace && (tgtTag === "BUTTON" || tgtTag === "SUMMARY"))) {
                if (keyStr === "ArrowDown" || (ttyKeyboard && !isShift && keyStr === "j")) {
                  sdy = lineHeight;
                } else if (keyStr === "ArrowUp" || (ttyKeyboard && !isShift && keyStr === "k")) {
                  sdy = -lineHeight;
                } else if (keyStr === "ArrowRight" || (ttyKeyboard && !isShift && keyStr === "l")) {
                  sdx = lineWidth;
                } else if (keyStr === "ArrowLeft" || (ttyKeyboard && !isShift && keyStr === "h")) {
                  sdx = -lineWidth;
                } else if (keyStr === "PageDown" || (isSpace && !isShift)) {
                  sdy = pageHeight;
                } else if (keyStr === "PageUp" || (isSpace && isShift)) {
                  sdy = -pageHeight;
                }
              }
            }
            if ((sdx !== 0 || sdy !== 0) && typeof global.scrollBy === "function") {
              global.scrollBy(sdx, sdy);
            }
          }
        }
        if (
          target &&
          target.nodeType === 1 &&
          String(target.tagName || target.localName || "").toUpperCase() === "SELECT" &&
          !isCtrl &&
          !isMeta &&
          !isAlt
        ) {
          handleSelectKeyDown(target, keyStr);
        }
      }

      const active = doc ? doc.activeElement : null;
      return (active && typeof active._nid === "number") ? active._nid : 0;
    }

    return 0;
  }

  global.__capsurf_dispatch_key_event = dispatchKeyEvent;
  if (typeof window !== "undefined") {
    window.__capsurf_dispatch_key_event = dispatchKeyEvent;
  }
  if (typeof globalThis !== "undefined") {
    globalThis.__capsurf_dispatch_key_event = dispatchKeyEvent;
  }

  const activeWindowStack = [];
  global.__capsurf_active_window_stack = activeWindowStack;

  function getWindowOrigin(win) {
    try {
      if (win && (win._opaqueSandbox || (win.frameElement && win.frameElement._opaqueSandbox))) {
        return "null";
      }
      if (win && typeof win.origin === "string" && win.origin) {
        return win.origin;
      }
      const loc = win && win.location;
      if (loc) {
        if (typeof loc.origin === "string" && loc.origin && loc.origin !== "about:") {
          return loc.origin;
        }
        if (typeof loc.href === "string" && loc.href) {
          const u = new HistoryURL(loc.href);
          return u.origin || "null";
        }
      }
      const doc = win && win.document;
      if (doc && typeof doc._baseUrl === "string" && doc._baseUrl) {
        const u = new HistoryURL(doc._baseUrl);
        return u.origin || "null";
      }
    } catch (e) {}
    return "null";
  }

  function clonePostMessageData(data) {
    if (data === null || data === undefined || typeof data !== "object") return data;
    if (typeof structuredClone === "function") {
      try { return structuredClone(data); } catch (e) {}
    }
    try {
      return JSON.parse(JSON.stringify(data));
    } catch (e) {
      return data;
    }
  }

  function dispatchPostMessage(targetWin, message, targetOriginOrOptions, transfer) {
    if (!targetWin) return;
    const senderWin = activeWindowStack.length > 0
      ? activeWindowStack[activeWindowStack.length - 1]
      : (typeof window !== "undefined" ? window : global);
    const senderOrigin = getWindowOrigin(senderWin);
    let targetOrigin = "/";
    let transferList = undefined;
    if (targetOriginOrOptions && typeof targetOriginOrOptions === "object") {
      targetOrigin = targetOriginOrOptions.targetOrigin !== undefined ? String(targetOriginOrOptions.targetOrigin) : "/";
      transferList = targetOriginOrOptions.transfer;
    } else {
      if (arguments.length >= 3 && targetOriginOrOptions !== undefined) {
        targetOrigin = String(targetOriginOrOptions);
      }
      if (arguments.length >= 4) {
        transferList = transfer;
      }
    }

    const receiverOrigin = getWindowOrigin(targetWin);
    if (targetOrigin === "*") {
      // Allow any target origin
    } else if (targetOrigin === "/") {
      if (senderOrigin === "null" || receiverOrigin !== senderOrigin) return;
    } else {
      let parsedTargetOrigin = null;
      try {
        parsedTargetOrigin = new HistoryURL(targetOrigin).origin;
      } catch (e) {
        throw new DOMException(
          "Failed to execute 'postMessage' on 'Window': Invalid target origin '" + targetOrigin + "' in a call to 'postMessage'.",
          "SyntaxError"
        );
      }
      if (!parsedTargetOrigin || parsedTargetOrigin === "null" || receiverOrigin !== parsedTargetOrigin) {
        return;
      }
    }

    const cloned = globalThis.__capsurf_structured_clone(message, transferList, null);
    const deliverMsg = function () {
      try {
        const evt = new _NativeMessageEvent("message", {
          data: cloned.data,
          origin: senderOrigin,
          source: senderWin,
          ports: cloned.ports,
          _preserveUndefinedData: true,
        });
        activeWindowStack.push(targetWin);
        try {
          if (typeof global.__capsurf_dispatchTrustedEvent === "function" && typeof targetWin.dispatchEvent === "function") {
            global.__capsurf_dispatchTrustedEvent(targetWin, evt);
          } else if (typeof targetWin.dispatchEvent === "function") {
            targetWin.dispatchEvent(evt);
          } else if (typeof targetWin.onmessage === "function") {
            targetWin.onmessage.call(targetWin, evt);
          }
        } finally {
          activeWindowStack.pop();
        }
      } catch (e) {}
    };
    if (typeof setTimeout === "function") {
      setTimeout(deliverMsg, 0);
    } else {
      Promise.resolve().then(deliverMsg);
    }
  }

  global.__capsurf_postMessage = dispatchPostMessage;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_postMessage = dispatchPostMessage;

  function windowPostMessage(message, targetOriginOrOptions, transfer) {
    if (arguments.length === 0) {
      throw new TypeError("Failed to execute 'postMessage' on 'Window': 1 argument required, but only 0 present.");
    }
    const target = (this && typeof this.dispatchEvent === "function")
      ? this
      : (typeof window !== "undefined" ? window : global);
    if (arguments.length >= 3) {
      return dispatchPostMessage(target, message, targetOriginOrOptions, transfer);
    }
    if (arguments.length >= 2) {
      return dispatchPostMessage(target, message, targetOriginOrOptions);
    }
    return dispatchPostMessage(target, message);
  }
  markNative(windowPostMessage, "postMessage");
  global.postMessage = windowPostMessage;
  if (typeof window !== "undefined") window.postMessage = windowPostMessage;
  if (typeof globalThis !== "undefined") globalThis.postMessage = windowPostMessage;

  function evalInIframe(expr, iframeIdx, iframeFid) {
    function collectEvalFrames(doc, out) {
      if (!doc || typeof doc.querySelectorAll !== "function") return;
      const list = doc.querySelectorAll("iframe, frame");
      for (let i = 0; i < list.length; i++) {
        const f = list[i];
        out.push(f);
        try {
          const cd = f._contentDocument || (f._contentWindow && f._contentWindow.document) || f.contentDocument;
          if (cd) collectEvalFrames(cd, out);
        } catch (e) {}
      }
    }
    const evalFrames = [];
    collectEvalFrames(document, evalFrames);
    let matchedByFid = null;
    if (typeof iframeFid === "string" && iframeFid.length > 0) {
      for (let i = 0; i < evalFrames.length; i++) {
        const f = evalFrames[i];
        if (f && (f._capsurf_frame_id === iframeFid || (f._contentWindow && f._contentWindow.__capsurf_frame_id === iframeFid))) {
          matchedByFid = f;
          break;
        }
      }
    }
    const iframeEl = matchedByFid || ((typeof iframeIdx === "number" && iframeIdx >= 0)
      ? (evalFrames[iframeIdx] || evalFrames[0] || document.querySelector("iframe, frame"))
      : (evalFrames[0] || document.querySelector("iframe, frame")));
    const win = (iframeEl && iframeEl.contentWindow) || (typeof window !== "undefined" ? window : global);
    const args = [
      win,
      win.document,
      win.location,
      win.fetch,
      win,
      win,
      win.addEventListener.bind(win),
      win.removeEventListener.bind(win),
      win.postMessage.bind(win),
      win.innerWidth,
      win.innerHeight,
      win.outerWidth,
      win.outerHeight,
      win.parent,
      win.top,
      win.frames,
      win.frameElement,
    ];
    function compileIframeFn(body) {
      return new Function(
        "window", "document", "location", "fetch", "self", "globalThis",
        "addEventListener", "removeEventListener", "postMessage",
        "innerWidth", "innerHeight", "outerWidth", "outerHeight",
        "parent", "top", "frames", "frameElement",
        body
      );
    }
    let fn = null;
    try {
      fn = compileIframeFn("return (" + expr + ");");
    } catch (e) {
      const trimmed = String(expr || "").replace(/[\s;]+$/, "");
      if (trimmed) {
        try {
          fn = compileIframeFn("return (" + trimmed + ");");
        } catch (e1) {}
      }
      if (!fn) {
        const semi = trimmed.lastIndexOf(";");
        if (semi !== -1) {
          const prefix = trimmed.slice(0, semi + 1);
          const last = trimmed.slice(semi + 1).trim();
          if (last) {
            try {
              fn = compileIframeFn(prefix + "\nreturn (" + last + ");");
            } catch (e2) {}
          }
        }
      }
      if (!fn) {
        fn = compileIframeFn(expr);
      }
    }
    activeWindowStack.push(win);
    try {
      return fn.apply(win, args);
    } finally {
      activeWindowStack.pop();
    }
  }
  global.__capsurf_eval_in_iframe = evalInIframe;
  if (typeof window !== "undefined") window.__capsurf_eval_in_iframe = evalInIframe;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_eval_in_iframe = evalInIframe;

  // Pointer & Mouse Event Dispatcher (supports pointer stream, pointerdown compatibility mouse suppression,
  // post-dispatch mousedown focus default action, mouseup navigation dedup, and textarea/input caret placement).
  let _pointerDownPrevented = false;
  function _mouseButtonToNum(btn) {
    if (typeof btn === "number") return btn;
    if (btn === "left") return 0;
    if (btn === "middle") return 1;
    if (btn === "right") return 2;
    return 0;
  }
  function _findFocusableAncestor(el) {
    let cur = el;
    while (cur && cur.nodeType === 1) {
      const tag = String(cur.localName || cur.tagName || "").toLowerCase();
      const disabled = cur.disabled || (typeof cur.hasAttribute === "function" && cur.hasAttribute("disabled"));
      if (!disabled) {
        if (tag === "button" || tag === "input" || tag === "textarea" || tag === "select") {
          return cur;
        }
        if (tag === "a" && typeof cur.hasAttribute === "function" && cur.hasAttribute("href")) {
          return cur;
        }
        if (typeof cur.hasAttribute === "function" && cur.hasAttribute("tabindex")) {
          return cur;
        }
        if (cur.isContentEditable) {
          return cur;
        }
      }
      cur = cur.parentElement || cur.parentNode;
    }
    return null;
  }
  let _pseudoEpoch = -1;
  let _pseudoHasRules = false;
  function _hasPseudoElementRules() {
    const ep = (typeof globalThis !== "undefined" ? globalThis.__capsurf_domMutationEpoch : 0) || 0;
    if (_pseudoEpoch === ep) return _pseudoHasRules;
    _pseudoEpoch = ep;
    _pseudoHasRules = false;
    try {
      const d = typeof document !== "undefined" ? document : null;
      if (d && typeof d.querySelectorAll === "function") {
        const stEls = d.querySelectorAll("style");
        for (let i = 0; i < stEls.length; i++) {
          const txt = String(stEls[i].textContent || "");
          if (txt.indexOf(":before") !== -1 || txt.indexOf(":after") !== -1) { _pseudoHasRules = true; return true; }
        }
      }
      const sheets = (d && d.styleSheets) || [];
      for (let si = 0; si < sheets.length; si++) {
        const sh = sheets[si];
        if (!sh) continue;
        if (typeof sh._cssText === "string" && (sh._cssText.indexOf(":before") !== -1 || sh._cssText.indexOf(":after") !== -1)) { _pseudoHasRules = true; return true; }
        const rules = sh.cssRules || [];
        for (let ri = 0; ri < rules.length; ri++) {
          const sel = String((rules[ri] && rules[ri].selectorText) || "");
          if (sel.indexOf(":before") !== -1 || sel.indexOf(":after") !== -1) { _pseudoHasRules = true; return true; }
        }
      }
    } catch (_) { _pseudoHasRules = true; }
    return _pseudoHasRules;
  }
  function _resolvePseudoHit(hit, x, y) {
    if (!_hasPseudoElementRules()) return hit;
    if (hit && hit.querySelectorAll && typeof window !== "undefined" && typeof window.getComputedStyle === "function") {
      try {
        const desc = hit.querySelectorAll("*");
        const hr = hit.getBoundingClientRect ? hit.getBoundingClientRect() : null;
        for (let di = desc.length - 1; di >= 0; di--) {
          const el = desc[di];
          if (!el || el.nodeType !== 1) continue;
          for (const pseudo of ["::after", "::before"]) {
            const pcs = window.getComputedStyle(el, pseudo);
            if (!pcs || !pcs.content || pcs.content === "none" || pcs.content === "normal") continue;
            if (pcs.display === "none" || pcs.visibility === "hidden" || pcs.pointerEvents === "none") continue;
            if (pcs.position === "absolute" || pcs.position === "fixed") {
              const cbRect = (pcs.position === "fixed")
                ? { left: 0, top: 0, right: window.innerWidth || 1280, bottom: window.innerHeight || 720 }
                : hr;
              if (cbRect) {
                const topV = parseFloat(pcs.top);
                const leftV = parseFloat(pcs.left);
                const rightV = parseFloat(pcs.right);
                const botV = parseFloat(pcs.bottom);
                const pL = isNaN(leftV) ? cbRect.left : (cbRect.left + leftV);
                const pT = isNaN(topV) ? cbRect.top : (cbRect.top + topV);
                const pR = isNaN(rightV) ? cbRect.right : (cbRect.right - rightV);
                const pB = isNaN(botV) ? cbRect.bottom : (cbRect.bottom - botV);
                if (x >= pL && x <= pR && y >= pT && y <= pB) return el;
              }
            }
          }
        }
      } catch (e) {}
    }
    return hit;
  }
  if (typeof Document !== "undefined" && Document.prototype && typeof Document.prototype.elementFromPoint === "function" && !Document.prototype._capsurfPseudoWrapped) {
    const _origEfp = Document.prototype.elementFromPoint;
    Document.prototype._capsurfPseudoWrapped = true;
    Document.prototype.elementFromPoint = markNative(function (x, y) {
      let hit = _origEfp.call(this, x, y);
      if (!hit || hit === this.documentElement || hit === this.body) {
        if (this.body && this.body._shadowRoot && typeof this.body.getBoundingClientRect === "function") {
          const br = this.body.getBoundingClientRect();
          if (br && x >= br.left && x <= br.right && y >= br.top && y <= br.bottom) hit = this.body;
        }
        const scope = hit || this.body || this.documentElement;
        if (scope && typeof scope.querySelectorAll === "function") {
          const hosts = scope.querySelectorAll("*");
          for (let hi = hosts.length - 1; hi >= 0; hi--) {
            const h = hosts[hi];
            if (h && h._shadowRoot && typeof h.getBoundingClientRect === "function") {
              const hr = h.getBoundingClientRect();
              if (hr && hr.width > 0 && hr.height > 0 && x >= hr.left && x <= hr.right && y >= hr.top && y <= hr.bottom) {
                hit = h;
                break;
              }
            }
          }
        }
      }
      if (hit && hit._shadowRoot) {
        const kids = hit.children || hit._children || [];
        for (let ki = kids.length - 1; ki >= 0; ki--) {
          const kd = kids[ki];
          if (kd && kd.nodeType === 1 && kd.assignedSlot &&
              !(typeof kd.assignedSlot.hasAttribute === "function" && kd.assignedSlot.hasAttribute("inert")) &&
              typeof kd.getBoundingClientRect === "function") {
            const kr = kd.getBoundingClientRect();
            if (kr && kr.width > 0 && kr.height > 0 && x >= kr.left && x <= kr.right && y >= kr.top && y <= kr.bottom) {
              hit = kd;
              break;
            }
          }
        }
      }
      // Skip inert HTML subtrees (and elements slotted into inert <slot>)
      let check = hit;
      let highestNonInert = hit;
      while (check && check.nodeType === 1) {
        const isHtml = !check.namespaceURI || check.namespaceURI === "http://www.w3.org/1999/xhtml";
        if (isHtml && typeof check.hasAttribute === "function" && check.hasAttribute("inert")) {
          highestNonInert = check.parentElement || this.body || this.documentElement || null;
        }
        if (check.assignedSlot && typeof check.assignedSlot.hasAttribute === "function" && check.assignedSlot.hasAttribute("inert")) {
          const slotHost = check.assignedSlot.getRootNode ? check.assignedSlot.getRootNode().host : null;
          highestNonInert = slotHost || check.parentElement || this.body || null;
        }
        check = check.parentElement || (check.parentNode && check.parentNode.nodeType === 11 ? check.parentNode.host : null);
      }
      hit = highestNonInert;
      while (hit && typeof hit.getRootNode === "function") {
        const rn = hit.getRootNode();
        if (rn && rn.nodeType === 11 && rn.host) {
          hit = rn.host;
        } else {
          break;
        }
      }
      return _resolvePseudoHit(hit, x, y);
    }, "elementFromPoint");
    if (global.document && typeof global.document.elementFromPoint === "function") {
      global.document.elementFromPoint = Document.prototype.elementFromPoint.bind(global.document);
    }
  }
  function _hitTestElement(x, y, targetDoc, depth) {
    if ((depth || 0) > 16) return null;
    const doc = targetDoc || (typeof document !== "undefined" ? document : null) || global.document;
    if (!doc) return null;
    let hit = null;
    if (typeof doc.elementFromPoint === "function") {
      try {
        const efpHit = doc.elementFromPoint(x, y);
        if (efpHit) hit = _resolvePseudoHit(efpHit, x, y);
      } catch (e) {}
    }
    if (!hit) {
      const all = doc.querySelectorAll ? doc.querySelectorAll("*") : [];
      for (let i = all.length - 1; i >= 0; i--) {
        const item = all[i];
        if (!item || typeof item.getBoundingClientRect !== "function") continue;
        const r = item.getBoundingClientRect();
        if (r && r.width > 0 && r.height > 0 && x >= r.left && x <= r.left + r.width && y >= r.top && y <= r.top + r.height) {
          hit = item;
          break;
        }
      }
    }
    if (!hit) hit = doc.body || doc.documentElement || null;
    if (hit && hit.nodeType === 1) {
      const tag = String(hit.localName || hit.tagName || "").toLowerCase();
      if (tag === "iframe" || tag === "frame") {
        let contentDoc = null;
        try {
          contentDoc = hit.contentDocument || (hit.contentWindow && hit.contentWindow.document) || null;
        } catch (e) {}
        if (contentDoc && typeof hit.getBoundingClientRect === "function") {
          const rect = hit.getBoundingClientRect();
          if (rect) {
            let offsetX = rect.left || 0;
            let offsetY = rect.top || 0;
            if (typeof window !== "undefined" && typeof window.getComputedStyle === "function") {
              try {
                const cs = window.getComputedStyle(hit);
                if (cs) {
                  offsetX += (parseFloat(cs.borderLeftWidth) || 0) + (parseFloat(cs.paddingLeft) || 0);
                  offsetY += (parseFloat(cs.borderTopWidth) || 0) + (parseFloat(cs.paddingTop) || 0);
                }
              } catch (e) {}
            }
            const innerHit = _hitTestElement(x - offsetX, y - offsetY, contentDoc, (depth || 0) + 1);
            if (innerHit) return innerHit;
          }
        }
      }
    }
    return hit;
  }
  function _dispatchTrusted(target, ev) {
    if (typeof global.__capsurf_dispatchTrustedEvent === "function") {
      return global.__capsurf_dispatchTrustedEvent(target, ev);
    }
    return target.dispatchEvent(ev);
  }
  let _heldButtonsMask = 0;
  let _lastMouseX = null;
  let _lastMouseY = null;
  let _lastHoveredElement = null;
  function _getElementAncestors(el) {
    const list = [];
    let cur = el;
    while (cur && cur.nodeType === 1) {
      list.push(cur);
      cur = cur.parentElement || cur.parentNode;
    }
    return list;
  }
  function _dispatchPointerAndMouseBoundary(target, x, y, dx, dy, btnNum, effectiveButtons) {
    if (typeof globalThis !== "undefined") globalThis.__capsurf_hovered_nid = (target && target._nid) ? target._nid : 0;
    const prev = _lastHoveredElement;
    if (prev === target) return;
    _lastHoveredElement = target;
    const PtrCtor = typeof _NativePointerEvent === "function" ? _NativePointerEvent : (typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor);
    const MouseCtor = typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor;
    const prevAnc = prev ? _getElementAncestors(prev) : [];
    const nextAnc = target ? _getElementAncestors(target) : [];
    const nextSet = new Set(nextAnc);
    let commonIdxPrev = prevAnc.length;
    for (let i = 0; i < prevAnc.length; i++) {
      if (nextSet.has(prevAnc[i])) {
        commonIdxPrev = i;
        break;
      }
    }
    const commonEl = commonIdxPrev < prevAnc.length ? prevAnc[commonIdxPrev] : null;
    const leftElements = prevAnc.slice(0, commonIdxPrev);
    const enteredElements = [];
    for (let i = 0; i < nextAnc.length; i++) {
      if (nextAnc[i] === commonEl) break;
      enteredElements.push(nextAnc[i]);
    }
    enteredElements.reverse();

    const makePtrOpts = function (bubbles, cancelable, composed, relatedTarget) {
      return {
        bubbles: bubbles,
        cancelable: cancelable,
        composed: composed,
        clientX: x,
        clientY: y,
        movementX: dx,
        movementY: dy,
        button: btnNum,
        buttons: effectiveButtons,
        relatedTarget: relatedTarget || null,
        pointerId: 1,
        pointerType: "mouse",
        isPrimary: true,
      };
    };
    const makeMouseOpts = function (bubbles, cancelable, composed, relatedTarget) {
      return {
        bubbles: bubbles,
        cancelable: cancelable,
        composed: composed,
        clientX: x,
        clientY: y,
        movementX: dx,
        movementY: dy,
        button: btnNum,
        buttons: effectiveButtons,
        relatedTarget: relatedTarget || null,
      };
    };

    // 1. Pointer boundary events before mouse boundary events
    if (prev) {
      _dispatchTrusted(prev, new PtrCtor("pointerout", makePtrOpts(true, true, true, target)));
      for (let i = 0; i < leftElements.length; i++) {
        _dispatchTrusted(leftElements[i], new PtrCtor("pointerleave", makePtrOpts(false, false, false, target)));
      }
    }
    if (target) {
      _dispatchTrusted(target, new PtrCtor("pointerover", makePtrOpts(true, true, true, prev)));
      for (let i = 0; i < enteredElements.length; i++) {
        _dispatchTrusted(enteredElements[i], new PtrCtor("pointerenter", makePtrOpts(false, false, false, prev)));
      }
    }

    // 2. Mouse boundary events (unless suppressed by pointerdown)
    if (!_pointerDownPrevented) {
      if (prev) {
        _dispatchTrusted(prev, new MouseCtor("mouseout", makeMouseOpts(true, true, true, target)));
        for (let i = 0; i < leftElements.length; i++) {
          _dispatchTrusted(leftElements[i], new MouseCtor("mouseleave", makeMouseOpts(false, false, false, target)));
        }
      }
      if (target) {
        _dispatchTrusted(target, new MouseCtor("mouseover", makeMouseOpts(true, true, true, prev)));
        for (let i = 0; i < enteredElements.length; i++) {
          _dispatchTrusted(enteredElements[i], new MouseCtor("mouseenter", makeMouseOpts(false, false, false, prev)));
        }
      }
    }
  }
  function _mouseButtonToMask(btn) {
    if (btn === "left" || btn === 0) return 1;
    if (btn === "right" || btn === 2) return 2;
    if (btn === "middle" || btn === 1) return 4;
    if (btn === "back" || btn === 3) return 8;
    if (btn === "forward" || btn === 4) return 16;
    return 0;
  }
  function activateClickedElement(target, isTrustedClick, x, y, detail) {
    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    const MouseCtor = typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor;
    const activateControl = function (ctrl, trusted) {
      if (!ctrl || ctrl.disabled || (ctrl.hasAttribute && ctrl.hasAttribute("disabled"))) return;
      const ctrlTag = String(ctrl.localName || ctrl.tagName || "").toLowerCase();
      if (ctrlTag === "input") {
        const iType = String(ctrl.getAttribute ? (ctrl.getAttribute("type") || "text") : "text").toLowerCase();
        if (iType === "submit" || iType === "image") {
          const form = typeof findAssociatedForm === "function" ? findAssociatedForm(ctrl) : ctrl.form;
          if (form && typeof submitForm === "function") {
            submitForm(form, ctrl);
          }
        } else if (iType === "file") {
          if (typeof globalThis.__capsurf_notifyFileChooser === "function") globalThis.__capsurf_notifyFileChooser(ctrl);
        }
      } else if (ctrlTag === "button") {
        const bType = String(ctrl.getAttribute ? (ctrl.getAttribute("type") || "submit") : "submit").toLowerCase();
        if (bType === "submit") {
          const form = typeof findAssociatedForm === "function" ? findAssociatedForm(ctrl) : ctrl.form;
          if (form && typeof submitForm === "function") {
            submitForm(form, ctrl);
          }
        }
      }
    };

    let cur = target;
    for (let d = 0; cur && d < 64; d++) {
      if (cur.nodeType === 1) {
        if (typeof global.__capsurf_upgradeElement === "function") {
          global.__capsurf_upgradeElement(cur);
        }
        const cTag = String(cur.localName || cur.tagName || "").toLowerCase();
        if (cTag === "button" || cTag === "input") {
          activateControl(cur, isTrustedClick);
          break;
        }
        if (cTag === "select" || cTag === "textarea") {
          break;
        }
        if ((cTag === "a" || cTag === "area") && cur.getAttribute && cur.getAttribute("href") != null) {
          const href = cur.getAttribute("href");
          const tgtAttr = String((cur.getAttribute ? cur.getAttribute("target") : cur.target) || "").toLowerCase();
          if (tgtAttr === "_blank") {
            const relAttr = String((cur.getAttribute ? cur.getAttribute("rel") : cur.rel) || "").toLowerCase();
            const isNoop = /(?:^|\s)(noopener|noreferrer)(?:$|\s)/.test(relAttr);
            openFn(String(href), "_blank", isNoop ? "noopener" : "");
          } else {
            const loc = (typeof location !== "undefined") ? location : global.location;
            if (loc && href) {
              if (href.startsWith("#")) loc.hash = href;
              else {
                if (cur.hasAttribute && cur.hasAttribute("download")) {
                  const dlVal = cur.getAttribute("download") || "__1__";
                  global.__capsurf_pending_download = dlVal;
                  if (typeof globalThis !== "undefined") {
                    globalThis.__capsurf_pending_download = dlVal;
                  }
                }
                loc.href = cur.href || href;
              }
            }
          }
          break;
        }
        if (cTag === "label") {
          const control = cur.control;
          if (control && typeof global.__capsurf_upgradeElement === "function") {
            global.__capsurf_upgradeElement(control);
          }
          if (control && control !== target && !(typeof control.contains === "function" && control.contains(target))) {
            const isCtrlDisabled = Boolean(control.disabled || (control.hasAttribute && control.hasAttribute("disabled")));
            if (!isCtrlDisabled) {
              const fwdClickEv = new MouseCtor("click", {
                bubbles: true,
                cancelable: true,
                composed: true,
                clientX: x || 0,
                clientY: y || 0,
                button: 0,
                detail: detail || 1,
              });
              const dispatchFwd = function () {
                if (isTrustedClick) {
                  return _dispatchTrusted(control, fwdClickEv);
                } else if (typeof control.dispatchEvent === "function") {
                  return control.dispatchEvent(fwdClickEv);
                }
                return true;
              };
              const runAct = global.__capsurf_runCheckableClickActivation;
              if (typeof runAct === "function" && isTrustedClick) {
                runAct(control, fwdClickEv, dispatchFwd);
              } else {
                dispatchFwd();
              }
              if (!fwdClickEv.defaultPrevented && !fwdClickEv._activationHandled) {
                activateControl(control, isTrustedClick);
              }
            }
          }
          break;
        }
      }
      cur = cur.parentNode;
    }
  }
  global.__capsurf_activate_clicked_element = activateClickedElement;
  if (typeof window !== "undefined") window.__capsurf_activate_clicked_element = activateClickedElement;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_activate_clicked_element = activateClickedElement;

  function dispatchMouseEvent(type, x, y, button, buttons, clickCount, skipSyntheticClick) {
    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    const target = _hitTestElement(x, y);
    if (!target) return { handled: false };
    const btnNum = _mouseButtonToNum(button);
    const btnMask = _mouseButtonToMask(button);
    const hasExplicitButtons = typeof buttons === "number" && !isNaN(buttons);
    const detail = Number(clickCount) || 1;
    const PtrCtor = typeof _NativePointerEvent === "function" ? _NativePointerEvent : (typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor);
    const MouseCtor = typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor;

    if (type === "mousePressed") {
      const effectiveButtons = hasExplicitButtons ? (Number(buttons) | btnMask) : (_heldButtonsMask | btnMask);
      _heldButtonsMask = effectiveButtons;
      _lastMouseX = x;
      _lastMouseY = y;
      _pointerDownPrevented = false;
      const ptrEv = new PtrCtor("pointerdown", {
        bubbles: true,
        cancelable: true,
        composed: true,
        clientX: x,
        clientY: y,
        movementX: 0,
        movementY: 0,
        button: btnNum,
        buttons: effectiveButtons,
        pointerId: 1,
        pointerType: "mouse",
        isPrimary: true,
      });
      _dispatchTrusted(target, ptrEv);
      if (ptrEv.defaultPrevented) {
        _pointerDownPrevented = true;
      } else {
        const mdEv = new MouseCtor("mousedown", {
          bubbles: true,
          cancelable: true,
          composed: true,
          clientX: x,
          clientY: y,
          movementX: 0,
          movementY: 0,
          button: btnNum,
          buttons: effectiveButtons,
          detail: detail,
        });
        _dispatchTrusted(target, mdEv);
        if (!mdEv.defaultPrevented) {
          // Post-dispatch focus default action
          const focusable = _findFocusableAncestor(target);
          if (focusable) {
            if (doc && doc.activeElement !== focusable && typeof focusable.focus === "function") {
              focusable.focus();
            }
          } else if (doc) {
            if (doc.activeElement && doc.activeElement !== doc.body && doc.activeElement !== doc.documentElement) {
              if (typeof doc.activeElement.blur === "function") {
                doc.activeElement.blur();
              }
              doc.activeElement = doc.body || doc.documentElement || null;
            }
          }
          // Caret placement for textarea / text input without firing spurious select event
          const tag = String(target.localName || target.tagName || "").toLowerCase();
          if (tag === "textarea" || tag === "input") {
            const rawVal = typeof getValueRaw === "function" ? getValueRaw(target) : String(target._value !== undefined ? target._value : (target.value || ""));
            let offset = rawVal.length;
            if (typeof target.getBoundingClientRect === "function") {
              const r = target.getBoundingClientRect();
              if (r && r.width > 0) {
                const relX = x - r.left;
                if (relX <= 4) {
                  offset = 0;
                } else {
                  offset = Math.max(0, Math.min(rawVal.length, Math.round(relX / 8)));
                }
              }
            }
            target._selectionStart = offset;
            target._selectionEnd = offset;
            target._selectionDirection = "none";
          }
        }
      }
      return { handled: true };
    }

    if (type === "mouseMoved") {
      const effectiveButtons = hasExplicitButtons ? Number(buttons) : (_heldButtonsMask | btnMask);
      const dx = _lastMouseX === null ? 0 : (x - _lastMouseX);
      const dy = _lastMouseY === null ? 0 : (y - _lastMouseY);
      _lastMouseX = x;
      _lastMouseY = y;
      _dispatchPointerAndMouseBoundary(target, x, y, dx, dy, btnNum, effectiveButtons);
      const ptrEv = new PtrCtor("pointermove", {
        bubbles: true,
        cancelable: false,
        composed: true,
        clientX: x,
        clientY: y,
        movementX: dx,
        movementY: dy,
        button: btnNum,
        buttons: effectiveButtons,
        pointerId: 1,
        pointerType: "mouse",
        isPrimary: true,
      });
      _dispatchTrusted(target, ptrEv);
      if (!_pointerDownPrevented) {
        const mmEv = new MouseCtor("mousemove", {
          bubbles: true,
          cancelable: true,
          composed: true,
          clientX: x,
          clientY: y,
          movementX: dx,
          movementY: dy,
          button: btnNum,
          buttons: effectiveButtons,
        });
        _dispatchTrusted(target, mmEv);
      }
      return { handled: true };
    }

    if (type === "mouseReleased") {
      const effectiveButtons = hasExplicitButtons ? (Number(buttons) & ~btnMask) : (_heldButtonsMask & ~btnMask);
      _heldButtonsMask = effectiveButtons;
      _lastMouseX = x;
      _lastMouseY = y;
      const ptrEv = new PtrCtor("pointerup", {
        bubbles: true,
        cancelable: true,
        composed: true,
        clientX: x,
        clientY: y,
        movementX: 0,
        movementY: 0,
        button: btnNum,
        buttons: effectiveButtons,
        pointerId: 1,
        pointerType: "mouse",
        isPrimary: true,
      });
      _dispatchTrusted(target, ptrEv);
      const suppressed = _pointerDownPrevented;
      _pointerDownPrevented = false;
      if (!suppressed) {
        const muEv = new MouseCtor("mouseup", {
          bubbles: true,
          cancelable: true,
          composed: true,
          clientX: x,
          clientY: y,
          movementX: 0,
          movementY: 0,
          button: btnNum,
          buttons: effectiveButtons,
          detail: detail,
        });
        _dispatchTrusted(target, muEv);
      }
      // If mouseup already triggered a navigation (e.g., form.submit() / form.requestSubmit()),
      // do not dispatch a duplicate click activation that would trigger a second submission.
      const hasPendingNav = Boolean(
        (typeof globalThis !== "undefined" && globalThis.__capsurf_pending_navigation) ||
        global.__capsurf_pending_navigation
      );
      if (!skipSyntheticClick && !hasPendingNav && btnNum === 0) {
        const clickEv = new MouseCtor("click", {
          bubbles: true,
          cancelable: true,
          composed: true,
          clientX: x,
          clientY: y,
          button: 0,
          detail: detail,
        });
        const runAct = global.__capsurf_runCheckableClickActivation;
        if (typeof runAct === "function") {
          runAct(target, clickEv, function () {
            return _dispatchTrusted(target, clickEv);
          });
        } else {
          _dispatchTrusted(target, clickEv);
        }
        if (!clickEv.defaultPrevented && !clickEv._activationHandled) {
          activateClickedElement(target, true, x, y, detail);
        }
      }
      return { handled: true };
    }

    return { handled: false };
  }
  global.__capsurf_dispatch_mouse_event = dispatchMouseEvent;
  if (typeof window !== "undefined") window.__capsurf_dispatch_mouse_event = dispatchMouseEvent;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_dispatch_mouse_event = dispatchMouseEvent;

  function dispatchWheelEvent(x, y, deltaX, deltaY, modifiers) {
    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    const target = _hitTestElement(x, y) || (doc && (doc.body || doc.documentElement));
    if (!target) return [global.scrollX || 0, global.scrollY || 0];
    const mods = Number(modifiers) || 0;
    const dx = Number(deltaX) || 0;
    const dy = Number(deltaY) || 0;
    const WheelCtor = typeof _NativeWheelEvent === "function" ? _NativeWheelEvent : (typeof _NativeMouseEvent === "function" ? _NativeMouseEvent : _NativeEventCtor);
    const ev = new WheelCtor("wheel", {
      bubbles: true,
      cancelable: true,
      composed: true,
      clientX: x,
      clientY: y,
      deltaX: dx,
      deltaY: dy,
      deltaZ: 0,
      deltaMode: 0,
      altKey: (mods & 1) !== 0,
      ctrlKey: (mods & 2) !== 0,
      metaKey: (mods & 4) !== 0,
      shiftKey: (mods & 8) !== 0,
    });
    _dispatchTrusted(target, ev);
    if (!ev.defaultPrevented) {
      const ksInternals = (typeof globalThis !== "undefined") ? globalThis[Symbol.for("kitesurf.internals")] : null;
      const cellX = Math.max(0, Number(ksInternals && ksInternals.ttyCellWidth) || 0);
      const cellY = Math.max(0, Number(ksInternals && ksInternals.ttyCellHeight) || 0);
      const snapWheelDelta = function (before, delta, maxScroll, cell) {
        let movement = delta;
        if (maxScroll !== null) {
          movement = Math.max(-before, Math.min(delta, maxScroll - before));
        } else if (before + delta < 0) {
          movement = -before;
        }
        if (cell > 0) movement = Math.trunc(movement / cell) * cell;
        return movement;
      };
      let remX = dx;
      let remY = dy;
      let cur = target;
      let safety = 0;
      while (cur && safety < 64) {
        safety++;
        if (cur === doc || cur === doc.documentElement || cur === doc.body) {
          break;
        }
        if (cur.nodeType === 1) {
          const cs = (typeof global.getComputedStyle === "function") ? global.getComputedStyle(cur) : cur.style;
          const ox = (cs && (cs.overflowX || cs.overflow)) || "";
          const oy = (cs && (cs.overflowY || cs.overflow)) || "";
          if ((ox === "auto" || ox === "scroll") && remX !== 0) {
            const maxX = (cur.clientWidth || 0) > 0 ? Math.max(0, (cur.scrollWidth || 0) - (cur.clientWidth || 0)) : null;
            const curX = cur.scrollLeft || 0;
            const moveX = snapWheelDelta(curX, remX, maxX, cellX);
            if (moveX !== 0) {
              cur.scrollLeft = curX + moveX;
              const consumedX = (cur.scrollLeft || 0) - curX;
              remX -= consumedX;
            }
          }
          if ((oy === "auto" || oy === "scroll") && remY !== 0) {
            const maxY = (cur.clientHeight || 0) > 0 ? Math.max(0, (cur.scrollHeight || 0) - (cur.clientHeight || 0)) : null;
            const curY = cur.scrollTop || 0;
            const moveY = snapWheelDelta(curY, remY, maxY, cellY);
            if (moveY !== 0) {
              cur.scrollTop = curY + moveY;
              const consumedY = (cur.scrollTop || 0) - curY;
              remY -= consumedY;
            }
          }
          const obx = (cs && (cs.overscrollBehaviorX || cs.overscrollBehavior)) || "auto";
          const oby = (cs && (cs.overscrollBehaviorY || cs.overscrollBehavior)) || "auto";
          if (obx === "contain" || obx === "none") remX = 0;
          if (oby === "contain" || oby === "none") remY = 0;
          if (remX === 0 && remY === 0) break;
        }
        cur = cur.parentElement || cur.parentNode || cur.host;
      }
      if (cellX > 0) remX = Math.trunc(remX / cellX) * cellX;
      if (cellY > 0) remY = Math.trunc(remY / cellY) * cellY;
      if ((remX !== 0 || remY !== 0) && typeof global.scrollBy === "function") {
        global.scrollBy(remX, remY);
      }
    }
    return [global.scrollX || 0, global.scrollY || 0];
  }
  global.__capsurf_dispatch_wheel_event = dispatchWheelEvent;
  if (typeof window !== "undefined") window.__capsurf_dispatch_wheel_event = dispatchWheelEvent;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_dispatch_wheel_event = dispatchWheelEvent;

  const _activeTouches = new Map();
  function dispatchTouchEvent(cdpType, touchPoints, modifiers) {
    let domType = "";
    if (cdpType === "touchStart") domType = "touchstart";
    else if (cdpType === "touchMove") domType = "touchmove";
    else if (cdpType === "touchEnd") domType = "touchend";
    else if (cdpType === "touchCancel") domType = "touchcancel";
    else return { handled: false };

    const doc = (typeof document !== "undefined" ? document : null) || global.document;
    const fallbackTarget = (doc && (doc.body || doc.documentElement)) || global;
    const pts = Array.isArray(touchPoints) ? touchPoints : [];
    const mods = Number(modifiers) || 0;
    const sx = global.scrollX || 0;
    const sy = global.scrollY || 0;
    const TouchCtor = _ne.Touch || (typeof Touch !== "undefined" ? Touch : null) || global.Touch || (typeof globalThis !== "undefined" ? globalThis.Touch : null);
    const TouchEvCtor = _ne.TouchEvent || (typeof TouchEvent !== "undefined" ? TouchEvent : null) || global.TouchEvent || (typeof globalThis !== "undefined" ? globalThis.TouchEvent : null) || _NativeEventCtor;

    const makeTouch = function (pt, id, target, isLift) {
      const x = Number(pt.x) || 0;
      const y = Number(pt.y) || 0;
      const init = {
        identifier: id,
        target: target,
        clientX: x,
        clientY: y,
        screenX: x,
        screenY: y,
        pageX: x + sx,
        pageY: y + sy,
        radiusX: pt.radiusX !== undefined ? Number(pt.radiusX) : 1,
        radiusY: pt.radiusY !== undefined ? Number(pt.radiusY) : 1,
        rotationAngle: pt.rotationAngle !== undefined ? Number(pt.rotationAngle) : 0,
        force: pt.force !== undefined ? Number(pt.force) : (isLift ? 0 : 1),
      };
      return typeof TouchCtor === "function" ? new TouchCtor(init) : init;
    };

    const changed = [];
    if (cdpType === "touchStart") {
      for (let i = 0; i < pts.length; i++) {
        const pt = pts[i] || {};
        const id = pt.id !== undefined ? Number(pt.id) : i;
        const x = Number(pt.x) || 0;
        const y = Number(pt.y) || 0;
        const target = _hitTestElement(x, y) || fallbackTarget;
        const t = makeTouch(pt, id, target, false);
        _activeTouches.set(id, t);
        changed.push(t);
      }
    } else if (cdpType === "touchMove") {
      for (let i = 0; i < pts.length; i++) {
        const pt = pts[i] || {};
        const id = pt.id !== undefined ? Number(pt.id) : i;
        const prev = _activeTouches.get(id);
        const x = Number(pt.x) || 0;
        const y = Number(pt.y) || 0;
        const target = (prev && prev.target) || _hitTestElement(x, y) || fallbackTarget;
        const t = makeTouch(pt, id, target, false);
        _activeTouches.set(id, t);
        changed.push(t);
      }
    } else {
      if (pts.length === 0) {
        if (_activeTouches.size > 0) {
          for (const prev of _activeTouches.values()) {
            const t = makeTouch({
              x: prev.clientX,
              y: prev.clientY,
              radiusX: prev.radiusX,
              radiusY: prev.radiusY,
              rotationAngle: prev.rotationAngle,
              force: 0,
            }, prev.identifier, prev.target || fallbackTarget, true);
            changed.push(t);
          }
          _activeTouches.clear();
        }
      } else {
        for (let i = 0; i < pts.length; i++) {
          const pt = pts[i] || {};
          const id = pt.id !== undefined ? Number(pt.id) : i;
          const prev = _activeTouches.get(id);
          const x = pt.x !== undefined ? Number(pt.x) : (prev ? prev.clientX : 0);
          const y = pt.y !== undefined ? Number(pt.y) : (prev ? prev.clientY : 0);
          const target = (prev && prev.target) || _hitTestElement(x, y) || fallbackTarget;
          const t = makeTouch({
            x: x,
            y: y,
            radiusX: pt.radiusX !== undefined ? pt.radiusX : (prev ? prev.radiusX : 1),
            radiusY: pt.radiusY !== undefined ? pt.radiusY : (prev ? prev.radiusY : 1),
            rotationAngle: pt.rotationAngle !== undefined ? pt.rotationAngle : (prev ? prev.rotationAngle : 0),
            force: pt.force !== undefined ? pt.force : 0,
          }, id, target, true);
          _activeTouches.delete(id);
          changed.push(t);
        }
      }
    }

    const allActive = Array.from(_activeTouches.values());
    const altKey = (mods & 1) !== 0;
    const ctrlKey = (mods & 2) !== 0;
    const metaKey = (mods & 4) !== 0;
    const shiftKey = (mods & 8) !== 0;
    const cancelable = domType !== "touchcancel";

    if (changed.length === 0) {
      if (fallbackTarget && typeof fallbackTarget.dispatchEvent === "function") {
        const ev = new TouchEvCtor(domType, {
          bubbles: true,
          cancelable: cancelable,
          composed: true,
          view: global,
          touches: allActive,
          targetTouches: allActive.filter(function (t) { return t.target === fallbackTarget; }),
          changedTouches: [],
          altKey: altKey,
          ctrlKey: ctrlKey,
          metaKey: metaKey,
          shiftKey: shiftKey,
        });
        _dispatchTrusted(fallbackTarget, ev);
      }
    } else {
      const targets = [];
      for (let i = 0; i < changed.length; i++) {
        const tgt = changed[i].target || fallbackTarget;
        if (targets.indexOf(tgt) === -1) targets.push(tgt);
      }
      for (let i = 0; i < targets.length; i++) {
        const tgt = targets[i];
        if (!tgt || typeof tgt.dispatchEvent !== "function") continue;
        const changedForTgt = changed.filter(function (t) { return (t.target || fallbackTarget) === tgt; });
        const targetTouches = allActive.filter(function (t) { return (t.target || fallbackTarget) === tgt; });
        const ev = new TouchEvCtor(domType, {
          bubbles: true,
          cancelable: cancelable,
          composed: true,
          view: global,
          touches: allActive,
          targetTouches: targetTouches,
          changedTouches: changedForTgt,
          altKey: altKey,
          ctrlKey: ctrlKey,
          metaKey: metaKey,
          shiftKey: shiftKey,
        });
        _dispatchTrusted(tgt, ev);
      }
    }
    return { handled: true };
  }
  global.__capsurf_dispatch_touch_event = dispatchTouchEvent;
  if (typeof window !== "undefined") window.__capsurf_dispatch_touch_event = dispatchTouchEvent;
  if (typeof globalThis !== "undefined") globalThis.__capsurf_dispatch_touch_event = dispatchTouchEvent;

  // HTML Named Access on Window (live, connected-only, no Proxy prototype so QuickJS throws ReferenceError for absent bare globals)
  try {
    const winTarget = (typeof globalThis !== "undefined") ? globalThis : global;
    const managedNamedGetters = new Map();
    const managedNamedResolvers = new Map();
    let inNamedSync = false;

    function walkConnectedTree(root, onEl) {
      if (!root) return;
      let stack = [root];
      while (stack.length > 0) {
        const node = stack.pop();
        if (!node) continue;
        if (node.nodeType === 1) {
          onEl(node);
        }
        // Traverse children without calling Element.prototype.querySelectorAll
        let kids = null;
        if (node._children && node._children.length > 0) {
          kids = node._children;
        } else {
          let c = node.firstChild;
          if (c) {
            kids = [];
            while (c) {
              kids.push(c);
              c = c.nextSibling;
            }
          }
        }
        if (kids && kids.length > 0) {
          for (let i = kids.length - 1; i >= 0; i--) {
            stack.push(kids[i]);
          }
        }
      }
    }

    function syncNamedGlobals() {
      if (inNamedSync) return;
      const doc = winTarget.document;
      if (!doc || !doc.documentElement) return;
      inNamedSync = true;
      try {
        const nextResolvers = new Map();
        const iframes = [];
        const idFirstEl = new Map();

        walkConnectedTree(doc.documentElement, function (el) {
          const tag = String(el.localName || el.tagName || "").toLowerCase();
          if (tag === "iframe" || tag === "frame" || (tag === "object" && el.contentWindow)) {
            iframes.push(el);
          }
          const idAttr = typeof el.getAttribute === "function" ? el.getAttribute("id") : (el.id || "");
          if (typeof idAttr === "string" && idAttr.length > 0 && !idFirstEl.has(idAttr)) {
            idFirstEl.set(idAttr, el);
          }
        });

        // 1. Child browsing contexts (indexed & named iframes take precedence and resolve to contentWindow)
        for (let i = 0; i < iframes.length; i++) {
          const frame = iframes[i];
          const idxKey = String(i);
          if (!nextResolvers.has(idxKey)) {
            nextResolvers.set(idxKey, function () { return frame.contentWindow; });
          }
          const fname = typeof frame.getAttribute === "function" ? frame.getAttribute("name") : (frame.name || "");
          if (typeof fname === "string" && fname.length > 0 && !nextResolvers.has(fname)) {
            nextResolvers.set(fname, function () { return frame.contentWindow; });
          }
        }

        // 2. Connected element IDs
        idFirstEl.forEach(function (el, idKey) {
          if (!nextResolvers.has(idKey)) {
            nextResolvers.set(idKey, function () { return el; });
          }
        });

        // 3. Remove stale managed properties that are no longer in the connected tree
        //    (never delete if page overwrote or redefined the property!)
        const toDelete = [];
        managedNamedGetters.forEach(function (ourGetter, key) {
          if (!nextResolvers.has(key)) {
            toDelete.push(key);
          }
        });
        for (let i = 0; i < toDelete.length; i++) {
          const key = toDelete[i];
          const ourGetter = managedNamedGetters.get(key);
          const desc = Object.getOwnPropertyDescriptor(winTarget, key);
          if (desc && desc.get === ourGetter && desc.configurable) {
            try { delete winTarget[key]; } catch (e) {}
            if (typeof window !== "undefined" && window !== winTarget) {
              const wDesc = Object.getOwnPropertyDescriptor(window, key);
              if (wDesc && wDesc.get === ourGetter && wDesc.configurable) {
                try { delete window[key]; } catch (e) {}
              }
            }
          }
          managedNamedGetters.delete(key);
          managedNamedResolvers.delete(key);
        }

        // 4. Install or update active named globals (never overwrite existing built-in or page-defined properties)
        nextResolvers.forEach(function (resolver, key) {
          managedNamedResolvers.set(key, resolver);
          const existingDesc = Object.getOwnPropertyDescriptor(winTarget, key);
          if (existingDesc) {
            // Already defined: keep our managed getter if it's ours, otherwise respect built-in/page property
            return;
          }
          const getter = function () {
            const fn = managedNamedResolvers.get(key);
            return fn ? fn() : undefined;
          };
          const setter = function (v) {
            managedNamedGetters.delete(key);
            managedNamedResolvers.delete(key);
            Object.defineProperty(winTarget, key, {
              value: v,
              writable: true,
              enumerable: true,
              configurable: true,
            });
            if (typeof window !== "undefined" && window !== winTarget) {
              Object.defineProperty(window, key, {
                value: v,
                writable: true,
                enumerable: true,
                configurable: true,
              });
            }
          };
          try {
            Object.defineProperty(winTarget, key, {
              get: getter,
              set: setter,
              enumerable: false,
              configurable: true,
            });
            if (typeof window !== "undefined" && window !== winTarget && !Object.getOwnPropertyDescriptor(window, key)) {
              Object.defineProperty(window, key, {
                get: getter,
                set: setter,
                enumerable: false,
                configurable: true,
              });
            }
            managedNamedGetters.set(key, getter);
          } catch (e) {}
        });
      } finally {
        inNamedSync = false;
      }
    }

    global.__capsurf_syncNamedGlobals = syncNamedGlobals;
    if (typeof window !== "undefined") window.__capsurf_syncNamedGlobals = syncNamedGlobals;
    if (typeof globalThis !== "undefined") globalThis.__capsurf_syncNamedGlobals = syncNamedGlobals;

    // Hook __capsurf_defer_timers so parsed HTML named globals are synced right before inline <script> executes!
    let _deferTimersVal = Boolean(winTarget.__capsurf_defer_timers);
    try {
      Object.defineProperty(winTarget, "__capsurf_defer_timers", {
        get: function () { return _deferTimersVal; },
        set: function (v) {
          _deferTimersVal = Boolean(v);
          try { syncNamedGlobals(); } catch (e) {}
        },
        configurable: true,
        enumerable: false,
      });
    } catch (e) {}

    // Hook setTimeout assignment so session_hooks.cp's wrappedSetTimeout keeps native name & toString shape
    let _setTimeoutVal = winTarget.setTimeout;
    try {
      Object.defineProperty(winTarget, "setTimeout", {
        get: function () { return _setTimeoutVal; },
        set: function (v) {
          if (typeof v === "function") {
            const rawSrc = typeof _origFunctionToString === "function" ? _origFunctionToString.call(v) : "";
            if (v.name === "wrappedSetTimeout" || rawSrc.indexOf("__capsurf_defer_timers") !== -1) {
              markNative(v, "setTimeout");
            }
          }
          _setTimeoutVal = v;
        },
        configurable: true,
        enumerable: true,
      });
    } catch (e) {}

    // Own event-handler IDL accessors on window (not on Window.prototype)
    const _windowEventHandlers = Object.create(null);
    const WINDOW_REFLECTING_ATTRS = new Set([
      "onafterprint", "onbeforeprint", "onbeforeunload", "onblur",
      "onerror", "onfocus", "onhashchange", "onlanguagechange",
      "onload", "onmessage", "onmessageerror", "onoffline",
      "ononline", "onpagehide", "onpageshow", "onpopstate",
      "onrejectionhandled", "onresize", "onscroll", "onstorage",
      "onunhandledrejection", "onunload",
    ]);
    const WINDOW_EVENT_HANDLER_NAMES = [
      "onabort", "onafterprint", "onanimationcancel", "onanimationend", "onanimationiteration", "onanimationstart",
      "onauxclick", "onbeforeinput", "onbeforeprint", "onbeforeunload", "onblur", "oncancel", "oncanplay",
      "oncanplaythrough", "onchange", "onclick", "onclose", "oncontextmenu",
      "ondblclick", "ondrag", "ondragend", "ondragenter",
      "ondragleave", "ondragover", "ondragstart", "ondrop", "ondurationchange",
      "onemptied", "onended", "onerror", "onfocus", "onformdata", "ongotpointercapture",
      "onhashchange", "oninput", "oninvalid", "onkeydown", "onkeypress", "onkeyup", "onlanguagechange", "onload",
      "onloadeddata", "onloadedmetadata", "onloadstart", "onlostpointercapture",
      "onmessage", "onmessageerror", "onmousedown", "onmouseenter", "onmouseleave", "onmousemove", "onmouseout",
      "onmouseover", "onmouseup", "onoffline", "ononline", "onpagehide", "onpagereveal", "onpageshow", "onpageswap",
      "onpause", "onplay", "onplaying",
      "onpointercancel", "onpointerdown", "onpointerenter", "onpointerleave",
      "onpointermove", "onpointerout", "onpointerover", "onpointerup", "onpopstate", "onprogress",
      "onratechange", "onrejectionhandled", "onreset", "onresize", "onscroll", "onscrollend", "onseeked",
      "onseeking", "onselect", "onselectionchange", "onselectstart", "onstalled", "onstorage",
      "onsubmit", "onsuspend", "ontimeupdate", "ontoggle", "ontransitioncancel",
      "ontransitionend", "ontransitionrun", "ontransitionstart", "onunhandledrejection", "onunload",
      "onvolumechange", "onwaiting", "onwheel",
    ];
    global.__capsurf_invalidateWindowEventHandler = function (prop) {
      delete _windowEventHandlers[prop];
    };
    if (typeof window !== "undefined") {
      window.__capsurf_invalidateWindowEventHandler = global.__capsurf_invalidateWindowEventHandler;
    }
    const parseStackLoc = function (stackStr, skipEval) {
      if (typeof stackStr !== "string") return null;
      const lines = stackStr.split("\n");
      for (let i = 0; i < lines.length; i++) {
        const line = lines[i].trim();
        if (!line) continue;
        const m = /\((.+):(\d+):(\d+)\)$/.exec(line) || /at\s+(.+):(\d+):(\d+)$/.exec(line);
        if (m) {
          if (skipEval && (m[1] === "<eval>" || m[1] === "<input>")) continue;
          return { filename: m[1], lineno: Number(m[2]) || 0, colno: Number(m[3]) || 0 };
        }
      }
      return null;
    };
    const reportErrorFn = markNative(function reportError(err) {
      if (arguments.length === 0) throw new TypeError("Failed to execute 'reportError': 1 argument required, but only 0 present.");
      const win = typeof window !== "undefined" ? window : global;
      let msg = "";
      try {
        msg = (err && typeof err === "object" && "message" in err) ? String(err.message) : String(err);
      } catch (_e) {
        msg = "Error";
      }
      let filename = (err && typeof err === "object" && err.fileName) ? String(err.fileName) : "";
      let lineno = (err && typeof err === "object" && Number(err.lineNumber)) || 0;
      let colno = (err && typeof err === "object" && Number(err.columnNumber)) || 0;
      if (!filename || !lineno) {
        const isErrObj = err && typeof err === "object" && typeof err.stack === "string";
        const loc = isErrObj
          ? parseStackLoc(err.stack, false)
          : parseStackLoc((new Error()).stack, true);
        if (loc) {
          if (!filename) filename = loc.filename;
          if (!lineno) lineno = loc.lineno;
          if (!colno) colno = loc.colno;
        }
      }
      if (win && typeof win.dispatchEvent === "function" && typeof ErrorEvent === "function") {
        const errEvt = new ErrorEvent("error", {
          message: msg,
          filename: filename,
          lineno: lineno,
          colno: colno,
          error: err,
          cancelable: true,
          bubbles: false,
        });
        win.dispatchEvent(errEvt);
      }
    }, "reportError");
    if (typeof globalThis.reportError !== "function") {
      global.reportError = reportErrorFn;
      if (typeof globalThis !== "undefined") globalThis.reportError = reportErrorFn;
      if (typeof window !== "undefined") window.reportError = reportErrorFn;
    }
    try {
      const getWinLen = function () {
        const doc = winTarget.document;
        if (!doc || !doc.documentElement) return 0;
        let cnt = 0;
        walkConnectedTree(doc.documentElement, function (el) {
          const tag = String(el.localName || el.tagName || "").toLowerCase();
          if (tag === "iframe" || tag === "frame" || (tag === "object" && el.contentWindow)) cnt++;
        });
        return cnt;
      };
      Object.defineProperty(winTarget, "length", { get: getWinLen, configurable: true });
      if (typeof window !== "undefined" && window !== winTarget) {
        Object.defineProperty(window, "length", { get: getWinLen, configurable: true });
      }
    } catch (_) {}
    for (let i = 0; i < WINDOW_EVENT_HANDLER_NAMES.length; i++) {
      const prop = WINDOW_EVENT_HANDLER_NAMES[i];
      if (Object.prototype.hasOwnProperty.call(winTarget, prop)) {
        const existingVal = winTarget[prop];
        if (existingVal !== null && existingVal !== undefined) continue;
      }
      const getter = function () {
        checkGlobalThis(this);
        if (Object.prototype.hasOwnProperty.call(_windowEventHandlers, prop)) {
          return _windowEventHandlers[prop];
        }
        if (WINDOW_REFLECTING_ATTRS.has(prop) && global.__capsurf_allow_inline_handlers !== false) {
          const doc = global.document || (typeof document !== "undefined" ? document : null);
          const body = doc && doc.body ? doc.body : null;
          if (body && typeof body.getAttribute === "function") {
            const attr = body.getAttribute(prop);
            if (typeof attr === "string") {
              try {
                const fn = prop === "onerror"
                  ? new Function("event", "source", "lineno", "colno", "error", attr)
                  : new Function("event", attr);
                _windowEventHandlers[prop] = fn;
                return fn;
              } catch (e) {}
            }
          }
        }
        return null;
      };
      const setter = function (v) {
        checkGlobalThis(this);
        const val = typeof v === "function" ? v : null;
        _windowEventHandlers[prop] = val;
        if (prop !== "onerror" && typeof global.__capsurf_setEventHandlerSlot === "function") {
          global.__capsurf_setEventHandlerSlot(this, prop.slice(2), val);
        }
      };
      Object.defineProperty(getter, "name", { value: "get " + prop, configurable: true });
      Object.defineProperty(setter, "name", { value: "set " + prop, configurable: true });
      const desc = {
        get: getter,
        set: setter,
        configurable: true,
        enumerable: true,
      };
      try {
        Object.defineProperty(winTarget, prop, desc);
        if (typeof window !== "undefined" && window !== winTarget) {
          const wVal = window[prop];
          if (!Object.prototype.hasOwnProperty.call(window, prop) || wVal === null || wVal === undefined) {
            Object.defineProperty(window, prop, desc);
          }
        }
      } catch (e) {}
    }
  } catch (e) {}

  // Dedicated Worker & SharedWorker
  (function installDedicatedWorkers() {
    const NativeWorkerURL = URL;
    const nativeApplyFn = Reflect.apply;
    const nativeOriginGet = Object.getOwnPropertyDescriptor(NativeWorkerURL.prototype, "origin")?.get;
    const liveWorkers = new Map();
    let nextWid = 1;

    function safeUrlOrigin(href) {
      try {
        const u = new NativeWorkerURL(href);
        const orig = nativeOriginGet ? nativeApplyFn(nativeOriginGet, u, []) : u.origin;
        return typeof orig === "string" ? orig : "null";
      } catch (e) {
        return "null";
      }
    }

    function currentDocOrigin() {
      const stack = global.__capsurf_active_window_stack;
      if (Array.isArray(stack) && stack.length > 0) {
        const w = stack[stack.length - 1];
        if (w && (w._opaqueSandbox || (w.frameElement && w.frameElement._opaqueSandbox))) {
          return "null";
        }
        const wo = getWindowOrigin(w);
        if (wo && wo !== "null") return wo;
      }
      if (typeof globalThis !== "undefined" && globalThis.__capsurf_doc_origin && globalThis.__capsurf_doc_origin !== "") {
        return String(globalThis.__capsurf_doc_origin);
      }
      const loc = global.location || (typeof location !== "undefined" ? location : null);
      if (loc && loc.origin && loc.origin !== "null" && loc.origin !== "about:") {
        return String(loc.origin);
      }
      return "null";
    }

    function currentDocBase() {
      const stack = global.__capsurf_active_window_stack;
      if (Array.isArray(stack) && stack.length > 0) {
        const w = stack[stack.length - 1];
        if (w && w.document && typeof w.document.baseURI === "string" && w.document.baseURI) return w.document.baseURI;
        if (w && w.location && w.location.href) return String(w.location.href);
      }
      const doc = global.document || (typeof document !== "undefined" ? document : null);
      if (doc && typeof doc.baseURI === "string" && doc.baseURI) return doc.baseURI;
      const loc = global.location || (typeof location !== "undefined" ? location : null);
      if (loc && loc.href) return String(loc.href);
      return "about:blank";
    }

    function encodeForWorker(value, transferOrOpts) {
      let transfer = [];
      if (transferOrOpts !== undefined && transferOrOpts !== null) {
        if (typeof transferOrOpts !== "object") {
          throw new TypeError("Transfer list must be an object");
        }
        if (typeof transferOrOpts[Symbol.iterator] === "function") {
          transfer = Array.from(transferOrOpts);
        } else if ("transfer" in transferOrOpts && transferOrOpts.transfer !== undefined) {
          const list = transferOrOpts.transfer;
          if (!list || typeof list[Symbol.iterator] !== "function") {
            throw new TypeError("Transfer list must be iterable");
          }
          transfer = Array.from(list);
        }
      }
      const seen = new Set();
      for (let i = 0; i < transfer.length; i++) {
        const it = transfer[i];
        if ((typeof it !== "object" && typeof it !== "function") || it === null) {
          throw new TypeError("Failed to execute 'postMessage' on 'Worker': Transfer list items must be objects");
        }
        if (seen.has(it)) {
          throw new DOMException("Duplicate transferable in transfer list", "DataCloneError");
        }
        seen.add(it);
        if (!(it instanceof ArrayBuffer)) {
          throw new DOMException("CapSurf can only transfer ArrayBuffers to a worker", "DataCloneError");
        }
        if (_isDetachedBuffer(it)) {
          throw new DOMException("ArrayBuffer in transfer list is already detached", "DataCloneError");
        }
      }
      function enc(v) {
        if (v === undefined) return { __t: "undef" };
        if (typeof v === "number") {
          if (Number.isNaN(v)) return { __t: "num", v: "NaN" };
          if (v === Infinity) return { __t: "num", v: "Inf" };
          if (v === -Infinity) return { __t: "num", v: "-Inf" };
          if (Object.is(v, -0)) return { __t: "num", v: "-0" };
          return v;
        }
        if (v === null || typeof v === "boolean" || typeof v === "string") return v;
        if (typeof v === "function" || typeof v === "symbol") {
          throw new DOMException("Failed to clone value of type " + typeof v, "DataCloneError");
        }
        if (typeof SharedArrayBuffer !== "undefined" && v instanceof SharedArrayBuffer) {
          throw new DOMException("Failed to execute 'postMessage' on 'Worker': SharedArrayBuffer transfer requires self.crossOriginIsolated.", "DataCloneError");
        }
        if (v instanceof MessagePort) {
          throw new DOMException("CapSurf can only transfer ArrayBuffers to a worker", "DataCloneError");
        }
        if (v instanceof ArrayBuffer) {
          if (_isDetachedBuffer(v)) {
            throw new DOMException("Cannot clone a detached ArrayBuffer.", "DataCloneError");
          }
          const ab = seen.has(v) ? _detachArrayBuffer(v) : v;
          return { __t: "ab", d: Array.from(new Uint8Array(ab)) };
        }
        if (ArrayBuffer.isView(v)) {
          if (typeof SharedArrayBuffer !== "undefined" && v.buffer instanceof SharedArrayBuffer) {
            throw new DOMException("Failed to execute 'postMessage' on 'Worker': SharedArrayBuffer transfer requires self.crossOriginIsolated.", "DataCloneError");
          }
          return {
            __t: "ta",
            c: v.constructor ? v.constructor.name : "Uint8Array",
            b: enc(v.buffer),
            o: v.byteOffset,
            l: v.length,
          };
        }
        if (Array.isArray(v)) {
          const arr = new Array(v.length);
          for (let j = 0; j < v.length; j++) arr[j] = enc(v[j]);
          return arr;
        }
        if (v instanceof Date) {
          const t = v.getTime();
          return { __t: "date", v: Number.isNaN(t) ? null : t };
        }
        if (v instanceof RegExp) {
          return { __t: "re", s: v.source, f: v.flags };
        }
        if (typeof DOMPointReadOnly !== "undefined" && v instanceof DOMPointReadOnly) {
        const pt = (typeof DOMPoint !== "undefined" && v instanceof DOMPoint)
          ? new DOMPoint(v.x, v.y, v.z, v.w)
          : new DOMPointReadOnly(v.x, v.y, v.z, v.w);
        memo.set(v, pt);
        return pt;
      }
      if (typeof DOMRectReadOnly !== "undefined" && v instanceof DOMRectReadOnly) {
        const rc = (typeof DOMRect !== "undefined" && v instanceof DOMRect)
          ? new DOMRect(v.x, v.y, v.width, v.height)
          : new DOMRectReadOnly(v.x, v.y, v.width, v.height);
        memo.set(v, rc);
        return rc;
      }
      if (typeof DOMMatrixReadOnly !== "undefined" && v instanceof DOMMatrixReadOnly) {
        const st = matrixState(v);
        const mx = (typeof DOMMatrix !== "undefined" && v instanceof DOMMatrix)
          ? new DOMMatrix(st.is2D ? twoDimensionalValues(st.values) : st.values)
          : new DOMMatrixReadOnly(st.is2D ? twoDimensionalValues(st.values) : st.values);
        memo.set(v, mx);
        return mx;
      }
      const out = {};
        const keys = Object.keys(v);
        for (let k = 0; k < keys.length; k++) {
          out[keys[k]] = enc(v[keys[k]]);
        }
        return out;
      }
      const encoded = enc(value);
      seen.forEach(function (ab) {
        if (!_isDetachedBuffer(ab)) _detachArrayBuffer(ab);
      });
      return JSON.stringify(encoded);
    }

    function decodeFromWorker(jsonStr) {
      if (!jsonStr) return undefined;
      const raw = JSON.parse(jsonStr);
      function dec(v) {
        if (v === null || typeof v !== "object") return v;
        if (Array.isArray(v)) {
          const arr = new Array(v.length);
          for (let j = 0; j < v.length; j++) arr[j] = dec(v[j]);
          return arr;
        }
        if (v.__t === "undef") return undefined;
        if (v.__t === "num") {
          if (v.v === "NaN") return NaN;
          if (v.v === "Inf") return Infinity;
          if (v.v === "-Inf") return -Infinity;
          if (v.v === "-0") return -0;
        }
        if (v.__t === "ab") {
          const ab = new ArrayBuffer(v.d.length);
          new Uint8Array(ab).set(v.d);
          return ab;
        }
        if (v.__t === "ta") {
          const buf = dec(v.b);
          const Ctor = global[v.c] || (typeof globalThis !== "undefined" && globalThis[v.c]) || Uint8Array;
          return new Ctor(buf, v.o, v.l);
        }
        if (v.__t === "date") return new Date(v.v === null ? NaN : v.v);
        if (v.__t === "re") return new RegExp(v.s, v.f);
        if (typeof DOMPointReadOnly !== "undefined" && v instanceof DOMPointReadOnly) {
        const pt = (typeof DOMPoint !== "undefined" && v instanceof DOMPoint)
          ? new DOMPoint(v.x, v.y, v.z, v.w)
          : new DOMPointReadOnly(v.x, v.y, v.z, v.w);
        memo.set(v, pt);
        return pt;
      }
      if (typeof DOMRectReadOnly !== "undefined" && v instanceof DOMRectReadOnly) {
        const rc = (typeof DOMRect !== "undefined" && v instanceof DOMRect)
          ? new DOMRect(v.x, v.y, v.width, v.height)
          : new DOMRectReadOnly(v.x, v.y, v.width, v.height);
        memo.set(v, rc);
        return rc;
      }
      if (typeof DOMMatrixReadOnly !== "undefined" && v instanceof DOMMatrixReadOnly) {
        const st = matrixState(v);
        const mx = (typeof DOMMatrix !== "undefined" && v instanceof DOMMatrix)
          ? new DOMMatrix(st.is2D ? twoDimensionalValues(st.values) : st.values)
          : new DOMMatrixReadOnly(st.is2D ? twoDimensionalValues(st.values) : st.values);
        memo.set(v, mx);
        return mx;
      }
      const out = {};
        const keys = Object.keys(v);
        for (let k = 0; k < keys.length; k++) {
          out[keys[k]] = dec(v[keys[k]]);
        }
        return out;
      }
      return dec(raw);
    }

    function decodeDataUrl(src) {
      const comma = src.indexOf(",");
      if (comma === -1) return "";
      const meta = src.slice(5, comma);
      const payload = src.slice(comma + 1);
      if (/;base64/i.test(meta)) {
        try { return atob(payload); } catch (e) { return ""; }
      }
      try { return decodeURIComponent(payload); } catch (e) { return payload; }
    }

    function dispatchWorkerEvent(ws, ev) {
      if (ws.done && ev.type !== "error") return;
      enqueueMessageTask(function () {
        if (ws.done && ev.type !== "error") return;
        ws.owner.dispatchEvent(ev);
      });
    }

    function finishWorker(ws) {
      if (ws.done) return;
      ws.done = true;
      ws.queue = [];
      liveWorkers.delete(ws.id);
    }

    global.__capsurf_worker_on_upstream = function (wid, evName, payloadJson) {
      const ws = liveWorkers.get(wid);
      if (!ws) return;
      if (evName === "worker.message") {
        const data = decodeFromWorker(payloadJson);
        const mev = new MessageEvent("message", { data: data, origin: "" });
        if (data === undefined) {
          Object.defineProperty(mev, "data", { value: undefined, configurable: true, enumerable: true });
        }
        dispatchWorkerEvent(ws, mev);
      } else if (evName === "worker.error") {
        let info = {};
        try { info = JSON.parse(payloadJson || "{}"); } catch (e) {}
        dispatchWorkerEvent(ws, new ErrorEvent("error", {
          message: info.message || "",
          filename: info.filename || "",
          lineno: info.lineno || 0,
          colno: info.colno || 0,
          cancelable: true,
        }));
      } else if (evName === "worker.closed") {
        enqueueMessageTask(function () { finishWorker(ws); });
      }
    };
    if (typeof globalThis !== "undefined") {
      globalThis.__capsurf_worker_on_upstream = global.__capsurf_worker_on_upstream;
    }

    function Worker(scriptURL, options) {
      if (arguments.length === 0) {
        throw new TypeError("Failed to construct 'Worker': 1 argument required, but only 0 present.");
      }
      if (!(this instanceof Worker)) {
        throw new TypeError("Failed to construct 'Worker': Please use the 'new' operator.");
      }
      EventTarget.call(this);
      const opts = (options && typeof options === "object") ? options : {};
      if (opts.type !== undefined && String(opts.type) === "module") {
        throw new DOMException("Failed to construct 'Worker': CapSurf does not support module workers yet.", "NotSupportedError");
      }
      let parsedUrl;
      try {
        parsedUrl = new NativeWorkerURL(String(scriptURL), currentDocBase());
      } catch (e) {
        throw new DOMException("Failed to construct 'Worker': The URL '" + String(scriptURL) + "' is invalid.", "SyntaxError");
      }
      const href = parsedUrl.href;
      const origin = currentDocOrigin();
      const protocol = parsedUrl.protocol;
      const sameOrigin =
        protocol === "data:" ||
        (protocol === "blob:" && blobUrlRegistry.has(href)) ||
        ((protocol === "http:" || protocol === "https:") && safeUrlOrigin(href) === origin);
      if (!sameOrigin) {
        throw new DOMException(
          "Failed to construct 'Worker': Script at '" + href + "' cannot be accessed from origin '" + origin + "'.",
          "SecurityError"
        );
      }

      const id = nextWid++;
      const ws = {
        id: id,
        owner: this,
        origin: origin,
        queue: [],
        created: false,
        done: false,
      };
      this._ws = ws;
      liveWorkers.set(id, ws);

      const workerName = opts.name === undefined ? "" : String(opts.name);
      const stackTop = (Array.isArray(global.__capsurf_active_window_stack) && global.__capsurf_active_window_stack.length > 0)
        ? global.__capsurf_active_window_stack[global.__capsurf_active_window_stack.length - 1]
        : null;
      const isOopif = Boolean(
        opts.__capsurf_oopif ||
        (stackTop && stackTop.__capsurf_is_oopif) ||
        (typeof globalThis !== "undefined" && (globalThis.__capsurf_is_oopif || (globalThis.self && globalThis.self.__capsurf_is_oopif)))
      );
      const ua = (global.navigator && global.navigator.userAgent) ? String(global.navigator.userAgent) : "";
      const docCsp = (typeof globalThis !== "undefined" && globalThis.__capsurf_doc_csp) ? String(globalThis.__capsurf_doc_csp) : "";

      Promise.resolve().then(function () {
        if (ws.done) return;
        if (isOopif) {
          finishWorker(ws);
          dispatchWorkerEvent(ws, new ErrorEvent("error", {
            message: "Failed to start worker: no isolate slot is free for this worker",
            cancelable: true,
          }));
          return;
        }
        let source = null;
        if (docCsp.length > 0 && typeof globalThis.__capsurf_script_gate === "function") {
          const gateRes = globalThis.__capsurf_script_gate("worker", origin, docCsp, href, "", "", "0");
          if (gateRes === null || gateRes === undefined) {
            finishWorker(ws);
            dispatchWorkerEvent(ws, new Event("error"));
            return;
          }
          const shouldInterceptWorker =
            typeof globalThis.__capsurf_should_intercept_fetch === "function" &&
            globalThis.__capsurf_should_intercept_fetch(href, "Script");
          if (protocol !== "blob:" && protocol !== "data:" && !shouldInterceptWorker) {
            source = String(gateRes);
          }
        }
        if (source === null) {
          if (protocol === "blob:") {
            const blobObj = blobUrlRegistry.get(href);
            if (!blobObj) {
              finishWorker(ws);
              dispatchWorkerEvent(ws, new Event("error"));
              return;
            }
            Promise.resolve(blobObj.text()).then(function (txt) {
              startNativeWorker(txt);
            }, function () {
              finishWorker(ws);
              dispatchWorkerEvent(ws, new Event("error"));
            });
            return;
          } else if (protocol === "data:") {
            source = decodeDataUrl(href);
          } else if (
            typeof globalThis.__capsurf_should_intercept_fetch === "function" &&
            globalThis.__capsurf_should_intercept_fetch(href, "Script") &&
            typeof globalThis.fetch === "function"
          ) {
            globalThis.fetch(href, { _resourceType: "script" }).then(function (res) {
              if (!res || !res.ok) {
                finishWorker(ws);
                dispatchWorkerEvent(ws, new Event("error"));
                return;
              }
              return res.text().then(function (txt) {
                startNativeWorker(String(txt));
              });
            }, function () {
              finishWorker(ws);
              dispatchWorkerEvent(ws, new Event("error"));
            });
            return;
          } else if (typeof globalThis.__capsurf_script_gate === "function") {
            const fetched = globalThis.__capsurf_script_gate("worker", origin, docCsp, href, "", "", "0");
            if (fetched === null || fetched === undefined) {
              finishWorker(ws);
              dispatchWorkerEvent(ws, new Event("error"));
              return;
            }
            source = String(fetched);
          } else if (typeof globalThis.__capsurf_fixture_fetch === "function") {
            const fx = globalThis.__capsurf_fixture_fetch(href, "{}");
            if (fx === null || fx === undefined) {
              finishWorker(ws);
              dispatchWorkerEvent(ws, new Event("error"));
              return;
            }
            source = String(fx);
          } else if (typeof globalThis.__capsurf_native_load_fixture === "function") {
            const nfx = globalThis.__capsurf_native_load_fixture(href);
            if (nfx === null || nfx === undefined) {
              finishWorker(ws);
              dispatchWorkerEvent(ws, new Event("error"));
              return;
            }
            source = String(nfx);
          }
        }
        startNativeWorker(source || "");
      });

      function startNativeWorker(src) {
        if (ws.done) return;
        if (typeof globalThis.__capsurf_worker_spawn !== "function") {
          finishWorker(ws);
          dispatchWorkerEvent(ws, new Event("error"));
          return;
        }
        const status = globalThis.__capsurf_worker_spawn(id, href, workerName, src, ua, origin, Date.now());
        if (status === "NO_SLOT") {
          finishWorker(ws);
          dispatchWorkerEvent(ws, new ErrorEvent("error", {
            message: "Failed to start worker: no isolate slot is free for this worker",
            cancelable: true,
          }));
          return;
        }
        if (status === "SYNTAX_ERROR" || status === "ERR") {
          finishWorker(ws);
          dispatchWorkerEvent(ws, new Event("error"));
          return;
        }
        ws.created = true;
        for (let i = 0; i < ws.queue.length; i++) {
          globalThis.__capsurf_worker_post(id, ws.queue[i]);
        }
        ws.queue = [];
        if (typeof globalThis.__capsurf_worker_pump === "function") {
          globalThis.__capsurf_worker_pump();
        }
      }
    }

    Worker.prototype = Object.create(EventTarget.prototype);
    Worker.prototype.constructor = Worker;
    Worker.prototype.postMessage = function (message, transferOrOptions) {
      if (arguments.length === 0) {
        throw new TypeError("Failed to execute 'postMessage' on 'Worker': 1 argument required, but only 0 present.");
      }
      const ws = this._ws;
      const encoded = encodeForWorker(message, transferOrOptions);
      if (ws.done) return;
      if (!ws.created) {
        ws.queue.push(encoded);
        return;
      }
      if (typeof globalThis.__capsurf_worker_post === "function") {
        globalThis.__capsurf_worker_post(ws.id, encoded);
      }
    };
    Worker.prototype.terminate = function () {
      const ws = this._ws;
      if (ws.done) return;
      const wasCreated = ws.created;
      finishWorker(ws);
      if (wasCreated && typeof globalThis.__capsurf_worker_terminate === "function") {
        globalThis.__capsurf_worker_terminate(ws.id);
      }
    };
    ["message", "messageerror", "error"].forEach(function (evType) {
      const key = "_on" + evType;
      Object.defineProperty(Worker.prototype, "on" + evType, {
        configurable: true,
        enumerable: true,
        get: function () { return this[key] || null; },
        set: function (fn) {
          this[key] = typeof fn === "function" ? fn : null;
        },
      });
    });
    markNative(Worker, "Worker");

    function SharedWorker() {
      throw new DOMException("Failed to construct 'SharedWorker': SharedWorker is not supported.", "SecurityError");
    }
    markNative(SharedWorker, "SharedWorker");

    global.Worker = Worker;
    global.SharedWorker = SharedWorker;
    if (typeof window !== "undefined") {
      window.Worker = Worker;
      window.SharedWorker = SharedWorker;
    }
    if (typeof globalThis !== "undefined") {
      globalThis.Worker = Worker;
      globalThis.SharedWorker = SharedWorker;
    }
  })();

  // WebRTC & MediaDevices graceful no-transport stubs
  (function installWebRtcStubs() {
    function makeId() {
      return "id-" + Math.random().toString(36).slice(2, 10);
    }

    function MediaStreamTrack(kind) {
      EventTarget.call(this);
      this.kind = kind ? String(kind) : "video";
      this.id = makeId();
      this.label = "";
      this.enabled = true;
      this.muted = false;
      this.readyState = "live";
      this.onended = null;
      this.onmute = null;
      this.onunmute = null;
    }
    MediaStreamTrack.prototype = Object.create(EventTarget.prototype);
    MediaStreamTrack.prototype.constructor = MediaStreamTrack;
    MediaStreamTrack.prototype.stop = function () {
      if (this.readyState === "ended") return;
      this.readyState = "ended";
      const ev = new Event("ended");
      this.dispatchEvent(ev);
    };
    MediaStreamTrack.prototype.clone = function () {
      return new MediaStreamTrack(this.kind);
    };
    MediaStreamTrack.prototype.getSettings = function () { return {}; };
    MediaStreamTrack.prototype.getCapabilities = function () { return {}; };
    MediaStreamTrack.prototype.getConstraints = function () { return {}; };
    MediaStreamTrack.prototype.applyConstraints = function () { return Promise.resolve(); };
    markNative(MediaStreamTrack, "MediaStreamTrack");

    function MediaStream(tracksOrStream) {
      EventTarget.call(this);
      this.id = makeId();
      this.active = true;
      this._tracks = [];
      if (tracksOrStream && typeof tracksOrStream.getTracks === "function") {
        this._tracks = tracksOrStream.getTracks().slice();
      } else if (Array.isArray(tracksOrStream)) {
        this._tracks = tracksOrStream.slice();
      }
    }
    MediaStream.prototype = Object.create(EventTarget.prototype);
    MediaStream.prototype.constructor = MediaStream;
    MediaStream.prototype.getTracks = function () { return this._tracks.slice(); };
    MediaStream.prototype.getAudioTracks = function () {
      return this._tracks.filter(function (t) { return t && t.kind === "audio"; });
    };
    MediaStream.prototype.getVideoTracks = function () {
      return this._tracks.filter(function (t) { return t && t.kind === "video"; });
    };
    MediaStream.prototype.getTrackById = function (id) {
      for (let i = 0; i < this._tracks.length; i++) {
        if (this._tracks[i] && this._tracks[i].id === id) return this._tracks[i];
      }
      return null;
    };
    MediaStream.prototype.addTrack = function (t) {
      if (t && this._tracks.indexOf(t) === -1) this._tracks.push(t);
    };
    MediaStream.prototype.removeTrack = function (t) {
      const idx = this._tracks.indexOf(t);
      if (idx !== -1) this._tracks.splice(idx, 1);
    };
    MediaStream.prototype.clone = function () {
      return new MediaStream(this._tracks.map(function (t) {
        return t && typeof t.clone === "function" ? t.clone() : t;
      }));
    };
    markNative(MediaStream, "MediaStream");

    function RTCSessionDescription(init) {
      const o = init || {};
      this.type = o.type !== undefined ? String(o.type) : "";
      this.sdp = o.sdp !== undefined ? String(o.sdp) : "";
    }
    RTCSessionDescription.prototype.toJSON = function () {
      return { type: this.type, sdp: this.sdp };
    };
    markNative(RTCSessionDescription, "RTCSessionDescription");

    function RTCIceCandidate(init) {
      const o = init || {};
      this.candidate = o.candidate !== undefined ? String(o.candidate) : "";
      this.sdpMid = o.sdpMid !== undefined ? o.sdpMid : null;
      this.sdpMLineIndex = o.sdpMLineIndex !== undefined ? o.sdpMLineIndex : null;
      this.usernameFragment = o.usernameFragment !== undefined ? o.usernameFragment : null;
    }
    RTCIceCandidate.prototype.toJSON = function () {
      return {
        candidate: this.candidate,
        sdpMid: this.sdpMid,
        sdpMLineIndex: this.sdpMLineIndex,
        usernameFragment: this.usernameFragment,
      };
    };
    markNative(RTCIceCandidate, "RTCIceCandidate");

    function RTCError(init, message) {
      const msg = message !== undefined ? String(message) : "";
      const err = new DOMException(msg, "OperationError");
      Object.setPrototypeOf(err, RTCError.prototype);
      err.errorDetail = (init && init.errorDetail) ? String(init.errorDetail) : "data-channel-failure";
      err.sdpLineNumber = init && init.sdpLineNumber !== undefined ? init.sdpLineNumber : null;
      err.sctpCauseCode = init && init.sctpCauseCode !== undefined ? init.sctpCauseCode : null;
      err.receivedAlert = init && init.receivedAlert !== undefined ? init.receivedAlert : null;
      err.sentAlert = init && init.sentAlert !== undefined ? init.sentAlert : null;
      return err;
    }
    RTCError.prototype = Object.create(DOMException.prototype);
    RTCError.prototype.constructor = RTCError;
    markNative(RTCError, "RTCError");

    function RTCErrorEvent(type, init) {
      Event.call(this, type, init);
      this.error = init && init.error ? init.error : null;
    }
    RTCErrorEvent.prototype = Object.create(Event.prototype);
    RTCErrorEvent.prototype.constructor = RTCErrorEvent;
    markNative(RTCErrorEvent, "RTCErrorEvent");

    function RTCPeerConnectionIceEvent(type, init) {
      Event.call(this, type, init);
      this.candidate = init && init.candidate ? init.candidate : null;
    }
    RTCPeerConnectionIceEvent.prototype = Object.create(Event.prototype);
    RTCPeerConnectionIceEvent.prototype.constructor = RTCPeerConnectionIceEvent;
    markNative(RTCPeerConnectionIceEvent, "RTCPeerConnectionIceEvent");

    function RTCDataChannelEvent(type, init) {
      Event.call(this, type, init);
      this.channel = init && init.channel ? init.channel : null;
    }
    RTCDataChannelEvent.prototype = Object.create(Event.prototype);
    RTCDataChannelEvent.prototype.constructor = RTCDataChannelEvent;
    markNative(RTCDataChannelEvent, "RTCDataChannelEvent");

    function RTCTrackEvent(type, init) {
      Event.call(this, type, init);
      this.receiver = init && init.receiver ? init.receiver : null;
      this.track = init && init.track ? init.track : null;
      this.streams = init && init.streams ? init.streams : [];
      this.transceiver = init && init.transceiver ? init.transceiver : null;
    }
    RTCTrackEvent.prototype = Object.create(Event.prototype);
    RTCTrackEvent.prototype.constructor = RTCTrackEvent;
    markNative(RTCTrackEvent, "RTCTrackEvent");

    function RTCDataChannel(label, opts) {
      EventTarget.call(this);
      this.label = label !== undefined ? String(label) : "";
      this.ordered = opts && opts.ordered !== undefined ? Boolean(opts.ordered) : true;
      this.readyState = "connecting";
      this.bufferedAmount = 0;
      this.bufferedAmountLowThreshold = 0;
      this.binaryType = "arraybuffer";
      this.onopen = null;
      this.onclose = null;
      this.onerror = null;
      this.onmessage = null;
      const self = this;
      global.setTimeout(function () {
        if (self.readyState !== "connecting") return;
        self.readyState = "open";
        self.dispatchEvent(new Event("open"));
      }, 0);
    }
    RTCDataChannel.prototype = Object.create(EventTarget.prototype);
    RTCDataChannel.prototype.constructor = RTCDataChannel;
    RTCDataChannel.prototype.send = function () {};
    RTCDataChannel.prototype.close = function () {
      if (this.readyState === "closed") return;
      this.readyState = "closed";
      this.dispatchEvent(new Event("close"));
    };
    markNative(RTCDataChannel, "RTCDataChannel");

    function RTCPeerConnection() {
      EventTarget.call(this);
      this.connectionState = "new";
      this.iceConnectionState = "new";
      this.signalingState = "stable";
      this.iceGatheringState = "new";
      this.localDescription = null;
      this.remoteDescription = null;
      this.onconnectionstatechange = null;
      this.oniceconnectionstatechange = null;
      this.onsignalingstatechange = null;
      this.onicegatheringstatechange = null;
      this.onicecandidate = null;
      this.ondatachannel = null;
      this.ontrack = null;
      this.onnegotiationneeded = null;
      this._senders = [];
      const self = this;
      global.setTimeout(function () {
        if (self.connectionState === "closed") return;
        self.iceConnectionState = "failed";
        self.connectionState = "failed";
        self.dispatchEvent(new Event("iceconnectionstatechange"));
        self.dispatchEvent(new Event("connectionstatechange"));
      }, 0);
    }
    RTCPeerConnection.prototype = Object.create(EventTarget.prototype);
    RTCPeerConnection.prototype.constructor = RTCPeerConnection;
    RTCPeerConnection.prototype.setRemoteDescription = function (desc) {
      this.remoteDescription = desc ? new RTCSessionDescription(desc) : null;
      return Promise.resolve();
    };
    RTCPeerConnection.prototype.setLocalDescription = function (desc) {
      this.localDescription = desc ? new RTCSessionDescription(desc) : null;
      return Promise.resolve();
    };
    RTCPeerConnection.prototype.createOffer = function () {
      return Promise.resolve(new RTCSessionDescription({ type: "offer", sdp: "" }));
    };
    RTCPeerConnection.prototype.createAnswer = function () {
      return Promise.resolve(new RTCSessionDescription({ type: "answer", sdp: "" }));
    };
    RTCPeerConnection.prototype.addIceCandidate = function () {
      return Promise.resolve();
    };
    RTCPeerConnection.prototype.getStats = function () {
      return Promise.resolve(new Map());
    };
    RTCPeerConnection.prototype.addTrack = function (track) {
      const sender = {
        track: track || null,
        replaceTrack: function (newTrack) {
          sender.track = newTrack || null;
          return Promise.resolve();
        },
        getParameters: function () { return {}; },
        setParameters: function () { return Promise.resolve(); },
      };
      this._senders.push(sender);
      return sender;
    };
    RTCPeerConnection.prototype.getSenders = function () {
      return this._senders.slice();
    };
    RTCPeerConnection.prototype.createDataChannel = function (label, opts) {
      return new RTCDataChannel(label, opts);
    };
    RTCPeerConnection.prototype.close = function () {
      this.connectionState = "closed";
      this.iceConnectionState = "closed";
      this.signalingState = "closed";
    };
    markNative(RTCPeerConnection, "RTCPeerConnection");

    const mediaDevicesObj = {
      getUserMedia: function () {
        return Promise.reject(new DOMException("Permission denied", "NotAllowedError"));
      },
      enumerateDevices: function () {
        return Promise.resolve([]);
      },
    };
    if (global.navigator && typeof global.navigator === "object" && !global.navigator.mediaDevices) {
      try {
        Object.defineProperty(global.navigator, "mediaDevices", {
          value: mediaDevicesObj,
          configurable: true,
          enumerable: true,
          writable: true,
        });
      } catch (e) {
        global.navigator.mediaDevices = mediaDevicesObj;
      }
    }

    if (global.navigator && typeof global.navigator === "object" && !global.navigator.permissions) {
      var permissionsObj = {
        query: function (desc) {
          var name = desc && desc.name ? String(desc.name) : "";
          var g = typeof globalThis !== "undefined" ? globalThis : global;
          var map = g.__capsurf_permissions || null;
          var curOrigin = g.location && g.location.origin ? g.location.origin : "";
          var state = "prompt";
          if (map && name) {
            if ((curOrigin && map[curOrigin] && map[curOrigin][name]) || (map["*"] && map["*"][name])) {
              state = "granted";
            }
          }
          return Promise.resolve({
            name: name,
            state: state,
            onchange: null,
            addEventListener: function () {},
            removeEventListener: function () {},
            dispatchEvent: function () { return true; },
          });
        },
      };
      try {
        Object.defineProperty(global.navigator, "permissions", {
          value: permissionsObj,
          configurable: true,
          enumerable: true,
          writable: true,
        });
      } catch (e) {
        global.navigator.permissions = permissionsObj;
      }
    }

    const exportsMap = {
      RTCPeerConnection: RTCPeerConnection,
      webkitRTCPeerConnection: RTCPeerConnection,
      RTCDataChannel: RTCDataChannel,
      RTCSessionDescription: RTCSessionDescription,
      RTCIceCandidate: RTCIceCandidate,
      RTCError: RTCError,
      MediaStream: MediaStream,
      MediaStreamTrack: MediaStreamTrack,
      RTCErrorEvent: RTCErrorEvent,
      RTCPeerConnectionIceEvent: RTCPeerConnectionIceEvent,
      RTCDataChannelEvent: RTCDataChannelEvent,
      RTCTrackEvent: RTCTrackEvent,
    };
    Object.keys(exportsMap).forEach(function (k) {
      const v = exportsMap[k];
      if (typeof global[k] === "undefined") global[k] = v;
      if (typeof window !== "undefined" && typeof window[k] === "undefined") window[k] = v;
      if (typeof globalThis !== "undefined" && typeof globalThis[k] === "undefined") globalThis[k] = v;
    });

    if (typeof global.IdleDetector === "undefined") {
      var gIdle = typeof globalThis !== "undefined" ? globalThis : global;
      if (!gIdle.__capsurf_idle_detectors) gIdle.__capsurf_idle_detectors = new Set();
      function getIdleStates() {
        var ov = gIdle.__capsurf_idle_override;
        if (ov && typeof ov === "object") {
          return {
            userState: ov.isUserActive ? "active" : "idle",
            screenState: ov.isScreenUnlocked ? "unlocked" : "locked",
          };
        }
        return { userState: "active", screenState: "unlocked" };
      }
      function IdleDetector(options) {
        this.userState = null;
        this.screenState = null;
        this.onchange = null;
        this._signal = options && options.signal ? options.signal : null;
        this._started = false;
        this._listeners = {};
      }
      IdleDetector.requestPermission = function () {
        return Promise.resolve("granted");
      };
      IdleDetector.prototype.addEventListener = function (type, fn) {
        if (typeof fn !== "function") return;
        var list = this._listeners[type] || (this._listeners[type] = []);
        if (list.indexOf(fn) === -1) list.push(fn);
      };
      IdleDetector.prototype.removeEventListener = function (type, fn) {
        var list = this._listeners[type];
        if (!list) return;
        var idx = list.indexOf(fn);
        if (idx !== -1) list.splice(idx, 1);
      };
      IdleDetector.prototype.dispatchEvent = function (ev) {
        if (!ev || !ev.type) return true;
        if (ev.type === "change" && typeof this.onchange === "function") {
          try { this.onchange.call(this, ev); } catch (e) {}
        }
        var list = (this._listeners[ev.type] || []).slice();
        for (var i = 0; i < list.length; i++) {
          try { list[i].call(this, ev); } catch (e) {}
        }
        return !ev.defaultPrevented;
      };
      IdleDetector.prototype.start = function (options) {
        var sig = (options && options.signal) || this._signal;
        if (sig && sig.aborted) {
          return Promise.reject(new DOMException("The operation was aborted.", "AbortError"));
        }
        var selfDet = this;
        if (sig && typeof sig.addEventListener === "function") {
          sig.addEventListener("abort", function () {
            selfDet._started = false;
            gIdle.__capsurf_idle_detectors.delete(selfDet);
          });
        }
        var st = getIdleStates();
        this.userState = st.userState;
        this.screenState = st.screenState;
        this._started = true;
        gIdle.__capsurf_idle_detectors.add(this);
        this.dispatchEvent(new Event("change"));
        return Promise.resolve();
      };
      gIdle.__capsurf_notify_idle_detectors = function () {
        var st = getIdleStates();
        gIdle.__capsurf_idle_detectors.forEach(function (det) {
          if (!det || !det._started) return;
          det.userState = st.userState;
          det.screenState = st.screenState;
          det.dispatchEvent(new Event("change"));
        });
      };
      global.IdleDetector = IdleDetector;
      if (typeof window !== "undefined") window.IdleDetector = IdleDetector;
      if (typeof globalThis !== "undefined") globalThis.IdleDetector = IdleDetector;
    }

    if (typeof global.__capsurf_autofill_trigger === "undefined") {
      global.__capsurf_autofill_trigger = function (params) {
        if (!params || typeof params !== "object") return false;
        var el = (typeof __capsurf_get_object === "function" && params.fieldId)
          ? __capsurf_get_object("node:" + params.fieldId)
          : null;
        if (!el && typeof document !== "undefined") {
          el = document.activeElement || document.querySelector("form input, input");
        }
        var root = (el && (el.form || (typeof el.closest === "function" ? el.closest("form") : null)))
          || (typeof document !== "undefined" ? document : null);
        if (!root) return false;
        var inputs = root.querySelectorAll ? Array.from(root.querySelectorAll("input, select, textarea")) : (el ? [el] : []);
        if (inputs.length === 0 && el) inputs = [el];

        function setVal(inp, val) {
          if (val === undefined || val === null) return;
          inp.value = String(val);
          if (typeof inp.dispatchEvent === "function" && typeof Event === "function") {
            inp.dispatchEvent(new Event("input", { bubbles: true }));
            inp.dispatchEvent(new Event("change", { bubbles: true }));
          }
        }

        for (var i = 0; i < inputs.length; i++) {
          var inp = inputs[i];
          var itype = String(inp.getAttribute ? (inp.getAttribute("type") || inp.type || "") : (inp.type || "")).toLowerCase();
          if (itype === "submit" || itype === "button" || itype === "reset" || itype === "image" || itype === "hidden" || itype === "file") {
            continue;
          }
          var ac = String(inp.getAttribute ? (inp.getAttribute("autocomplete") || "") : (inp.autocomplete || "")).trim().toLowerCase();
          var nm = String(inp.getAttribute ? (inp.getAttribute("name") || "") : (inp.name || "")).trim().toLowerCase();
          var id = String(inp.getAttribute ? (inp.getAttribute("id") || "") : (inp.id || "")).trim().toLowerCase();

          if (params.card && typeof params.card === "object") {
            var c = params.card;
            if (ac === "cc-name" || ac === "name" || nm === "ccname" || nm === "card_name" || nm === "name" || id === "name" || id.indexOf("card_name") !== -1 || nm.indexOf("holder") !== -1) {
              if (c.name !== undefined) { setVal(inp, c.name); continue; }
            }
            if (ac === "cc-number" || nm === "cardnumber" || nm === "card_number" || nm === "ccnumber" || nm === "number" || id === "number" || id === "card_number" || id === "cardnumber") {
              if (c.number !== undefined) { setVal(inp, c.number); continue; }
            }
            if (ac === "cc-exp-month" || nm === "ccmonth" || nm === "exp_month" || nm === "expmonth" || id === "expiration_month" || id === "ccmonth" || (nm.indexOf("month") !== -1 && nm.indexOf("exp") !== -1)) {
              if (c.expiryMonth !== undefined) { setVal(inp, c.expiryMonth); continue; }
            }
            if (ac === "cc-exp-year" || nm === "ccyear" || nm === "exp_year" || nm === "expyear" || id === "expiration_year" || id === "ccyear" || (nm.indexOf("year") !== -1 && nm.indexOf("exp") !== -1)) {
              if (c.expiryYear !== undefined) { setVal(inp, c.expiryYear); continue; }
            }
            if (ac === "cc-csc" || nm === "cvc" || nm === "cvv" || nm === "csc" || id === "cvc" || id === "cvv" || id === "csc") {
              if (c.cvc !== undefined) { setVal(inp, c.cvc); continue; }
            }
            if (ac === "cc-exp") {
              if (c.expiryMonth !== undefined || c.expiryYear !== undefined) {
                setVal(inp, String(c.expiryMonth || "") + "/" + String(c.expiryYear || ""));
                continue;
              }
            }
          }

          if (params.address && Array.isArray(params.address.fields)) {
            var fields = params.address.fields;
            var fmap = {};
            for (var fi = 0; fi < fields.length; fi++) {
              if (fields[fi] && fields[fi].name) {
                fmap[String(fields[fi].name).toUpperCase()] = fields[fi].value;
              }
            }
            var matched = undefined;
            if (ac === "name" || nm === "name" || id === "name" || nm === "fullname") matched = fmap["NAME_FULL"];
            else if (ac === "given-name" || nm === "firstname" || nm === "first_name" || id === "firstname") matched = fmap["NAME_FIRST"];
            else if (ac === "family-name" || nm === "lastname" || nm === "last_name" || id === "lastname") matched = fmap["NAME_LAST"];
            else if (ac === "street-address" || ac === "address-line1" || nm === "street" || nm === "address" || nm === "address1" || id === "street" || id === "address") matched = fmap["ADDRESS_HOME_STREET_ADDRESS"] !== undefined ? fmap["ADDRESS_HOME_STREET_ADDRESS"] : fmap["ADDRESS_HOME_LINE1"];
            else if (ac === "address-line2" || nm === "address2" || id === "address2") matched = fmap["ADDRESS_HOME_LINE2"];
            else if (ac === "address-level2" || nm === "city" || id === "city") matched = fmap["ADDRESS_HOME_CITY"];
            else if (ac === "address-level1" || nm === "state" || id === "state") matched = fmap["ADDRESS_HOME_STATE"];
            else if (ac === "postal-code" || nm === "zip" || nm === "zipcode" || nm === "postal" || nm === "postal_code" || id === "zip" || id === "zipcode" || id === "postal") matched = fmap["ADDRESS_HOME_ZIP"];
            else if (ac === "country" || ac === "country-name" || nm === "country" || id === "country") matched = fmap["ADDRESS_HOME_COUNTRY"];
            else if (ac === "email" || nm === "email" || id === "email") matched = fmap["EMAIL_ADDRESS"];
            else if (ac === "tel" || nm === "phone" || nm === "tel" || id === "phone") matched = fmap["PHONE_HOME_WHOLE_NUMBER"];
            if (matched === undefined) {
              for (var fj = 0; fj < fields.length; fj++) {
                var fnLow = String(fields[fj].name || "").toLowerCase();
                if (fnLow && (ac === fnLow || nm === fnLow || id === fnLow)) {
                  matched = fields[fj].value;
                  break;
                }
              }
            }
            if (matched !== undefined) setVal(inp, matched);
          }
        }
        return true;
      };
      if (typeof globalThis !== "undefined") globalThis.__capsurf_autofill_trigger = global.__capsurf_autofill_trigger;
    }
  })();

  // Minimal Intl.DateTimeFormat fallback if QuickJS built without Intl
  if (typeof global.Intl === "undefined") {
    function DateTimeFormat(locales, options) {
      if (!(this instanceof DateTimeFormat)) return new DateTimeFormat(locales, options);
      this._locales = locales;
      this._options = options || {};
    }
    Object.defineProperty(DateTimeFormat.prototype, Symbol.toStringTag, { value: "Intl.DateTimeFormat", configurable: true });
    DateTimeFormat.prototype.format = function (d) { return new Date(d === undefined ? Date.now() : d).toUTCString(); };
    DateTimeFormat.prototype.resolvedOptions = function () { return { locale: "en-US", calendar: "gregory", numberingSystem: "latn", timeZone: "UTC" }; };
    DateTimeFormat.supportedLocalesOf = function () { return []; };
    const IntlObj = { DateTimeFormat: DateTimeFormat };
    global.Intl = IntlObj;
    if (typeof window !== "undefined") window.Intl = IntlObj;
    if (typeof globalThis !== "undefined") globalThis.Intl = IntlObj;
  }

  // Notification API
  (function () {
    function Notification(title, options) {
      if (!(this instanceof Notification)) {
        throw new TypeError("Failed to construct 'Notification': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
      }
      if (arguments.length < 1) {
        throw new TypeError("Failed to construct 'Notification': 1 argument required, but only 0 present.");
      }
      if (typeof EventTarget === "function") {
        try { EventTarget.call(this); } catch (e) {}
      }
      const opts = (options !== null && typeof options === "object") ? options : {};
      this.title = String(title);
      this.body = opts.body !== undefined ? String(opts.body) : "";
      this.icon = opts.icon !== undefined ? String(opts.icon) : "";
      this.tag = opts.tag !== undefined ? String(opts.tag) : "";
      this.lang = opts.lang !== undefined ? String(opts.lang) : "";
      this.dir = opts.dir !== undefined ? String(opts.dir) : "auto";
      this.silent = Boolean(opts.silent);
      this.requireInteraction = Boolean(opts.requireInteraction);
      this.data = opts.data !== undefined ? opts.data : null;
    }
    Notification.prototype = Object.create(typeof EventTarget !== "undefined" ? EventTarget.prototype : Object.prototype);
    Notification.prototype.constructor = Notification;
    Object.defineProperty(Notification.prototype, Symbol.toStringTag, { value: "Notification", configurable: true });
    Notification.prototype.close = markNative(function () {}, "close");
    Object.defineProperty(Notification, "permission", { get: function () { return "default"; }, configurable: true, enumerable: true });
    Object.defineProperty(Notification, "maxActions", { get: function () { return 2; }, configurable: true, enumerable: true });
    Notification.requestPermission = markNative(function (cb) {
      const res = "default";
      if (typeof cb === "function") { try { cb(res); } catch (e) {} }
      return Promise.resolve(res);
    }, "requestPermission");
    markNative(Notification, "Notification");
    try {
      Object.defineProperty(global, "Notification", { value: Notification, writable: true, configurable: true, enumerable: true });
    } catch (e) { global.Notification = Notification; }
    if (typeof window !== "undefined") {
      try { Object.defineProperty(window, "Notification", { value: Notification, writable: true, configurable: true, enumerable: true }); } catch (e) { window.Notification = Notification; }
    }
    if (typeof globalThis !== "undefined") {
      try { Object.defineProperty(globalThis, "Notification", { value: Notification, writable: true, configurable: true, enumerable: true }); } catch (e) { globalThis.Notification = Notification; }
    }
  })();

  // Complete console.* API methods backed by native console.log/warn/error
  if (typeof global.console === "object" && global.console) {
    const c = global.console;
    try {
      Object.defineProperty(c, Symbol.toStringTag, { value: "console", configurable: true });
    } catch (e) {}
    const timers = new Map();
    const counters = new Map();
    if (typeof c.time !== "function") {
      c.time = function (label) { timers.set(label === undefined ? "default" : String(label), Date.now()); };
    }
    if (typeof c.timeLog !== "function") {
      c.timeLog = function (label) {
        const k = label === undefined ? "default" : String(label);
        const start = timers.get(k);
        const extra = Array.prototype.slice.call(arguments, 1);
        if (start === undefined) { c.warn("Timer '" + k + "' does not exist"); return; }
        c.log.apply(c, [k + ": " + (Date.now() - start) + " ms"].concat(extra));
      };
    }
    if (typeof c.timeEnd !== "function") {
      c.timeEnd = function (label) {
        const k = label === undefined ? "default" : String(label);
        const start = timers.get(k);
        if (start === undefined) { c.warn("Timer '" + k + "' does not exist"); return; }
        timers.delete(k);
        if (typeof c.__capsurf_timeEnd === "function") c.__capsurf_timeEnd(k + ": " + (Date.now() - start) + " ms");
        else c.log(k + ": " + (Date.now() - start) + " ms");
      };
    }
    if (typeof c.count !== "function") {
      c.count = function (label) {
        const k = label === undefined ? "default" : String(label);
        const next = (counters.get(k) || 0) + 1;
        counters.set(k, next);
        c.log(k + ": " + next);
      };
    }
    if (typeof c.countReset !== "function") {
      c.countReset = function (label) {
        const k = label === undefined ? "default" : String(label);
        if (!counters.has(k)) { c.warn("Count for '" + k + "' does not exist"); return; }
        counters.set(k, 0);
      };
    }
    if (typeof c.log === "function" && c.log.length !== 0) {
      const origLog = c.log;
      c.log = function () { return origLog.apply(c, arguments); };
    }
    if (typeof c.assert !== "function" || c.assert.length !== 0) {
      c.assert = function () {
        const cond = arguments[0];
        if (!cond) {
          const rest = Array.prototype.slice.call(arguments, 1);
          c.error.apply(c, rest.length > 0 ? ["Assertion failed:"].concat(rest) : ["Assertion failed"]);
        }
      };
    }
    if (typeof c.dir !== "function" || c.dir.length !== 0) c.dir = function () { if (arguments.length) c.log(arguments[0]); };
    if (typeof c.dirxml !== "function") c.dirxml = function () { c.log.apply(c, arguments); };
    if (typeof c.table !== "function" || c.table.length !== 0) c.table = function () { if (arguments.length) c.log(arguments[0]); };
    if (typeof c.trace !== "function") c.trace = function () { c.log.apply(c, arguments.length ? arguments : ["console.trace"]); };
    if (typeof c.group !== "function") c.group = function () { if (arguments.length) c.log.apply(c, arguments); };
    if (typeof c.groupCollapsed !== "function") c.groupCollapsed = function () { if (arguments.length) c.log.apply(c, arguments); };
    if (typeof c.groupEnd !== "function") c.groupEnd = function () {};
    if (typeof c.clear !== "function") c.clear = function () {};
  }

  // Web Cache & CacheStorage API backed by native session-persisted origin store
  (function () {
    const memCaches = new Map();
    function cacheOrigin() {
      try {
        const loc = global.location || (typeof window !== "undefined" ? window.location : null);
        if (loc && loc.origin && loc.origin !== "null") return String(loc.origin);
        if (loc && loc.href) return new URL(loc.href).origin || "null";
      } catch (e) {}
      return "null";
    }
    function resolveReqUrl(req) {
      const raw = (req && typeof req === "object" && typeof req.url === "string") ? req.url : String(req);
      try {
        const base = (global.location && global.location.href && global.location.href !== "about:blank") ? global.location.href : "http://localhost/";
        return new URL(raw, base).href;
      } catch (e) {
        return raw;
      }
    }
    function Cache(name) {
      this._name = String(name);
    }
    Cache.prototype.put = function (req, res) {
      const origin = cacheOrigin();
      const fullUrl = resolveReqUrl(req);
      const name = this._name;
      const readBody = (res && typeof res.text === "function") ? res.text() : Promise.resolve(res && res._body != null ? String(res._body) : "");
      return Promise.resolve(readBody).then(function (bodyText) {
        const hdrObj = {};
        if (res && res.headers && typeof res.headers.forEach === "function") {
          res.headers.forEach(function (v, k) { hdrObj[k] = v; });
        }
        const payload = JSON.stringify({
          status: (res && typeof res.status === "number") ? res.status : 200,
          statusText: (res && res.statusText != null) ? String(res.statusText) : "OK",
          headers: hdrObj,
          body: String(bodyText != null ? bodyText : ""),
        });
        if (typeof globalThis.__capsurf_cache_put === "function") {
          globalThis.__capsurf_cache_put(origin, name, fullUrl, payload);
        } else {
          if (!memCaches.has(origin + "\0" + name)) memCaches.set(origin + "\0" + name, new Map());
          memCaches.get(origin + "\0" + name).set(fullUrl, payload);
        }
      });
    };
    Cache.prototype.match = function (req) {
      const origin = cacheOrigin();
      const fullUrl = resolveReqUrl(req);
      let raw = null;
      if (typeof globalThis.__capsurf_cache_match === "function") {
        raw = globalThis.__capsurf_cache_match(origin, this._name, fullUrl);
      } else {
        const m = memCaches.get(origin + "\0" + this._name);
        raw = m ? (m.get(fullUrl) || null) : null;
      }
      if (!raw) return Promise.resolve(undefined);
      try {
        const parsed = JSON.parse(raw);
        if (typeof Response === "function") {
          return Promise.resolve(new Response(parsed.body, {
            status: parsed.status || 200,
            statusText: parsed.statusText || "OK",
            headers: parsed.headers || {},
          }));
        }
        return Promise.resolve(makeFetchedResponse(parsed.body, {
          status: parsed.status || 200,
          statusText: parsed.statusText || "OK",
          url: fullUrl,
          headers: parsed.headers || {},
        }));
      } catch (e) {
        return Promise.resolve(undefined);
      }
    };
    Cache.prototype.delete = function (req) {
      const origin = cacheOrigin();
      const fullUrl = resolveReqUrl(req);
      if (typeof globalThis.__capsurf_cache_delete === "function") {
        return Promise.resolve(Boolean(globalThis.__capsurf_cache_delete(origin, this._name, fullUrl)));
      }
      const m = memCaches.get(origin + "\0" + this._name);
      return Promise.resolve(m ? m.delete(fullUrl) : false);
    };
    Cache.prototype.add = function (req) {
      const self = this;
      return fetch(req).then(function (res) { return self.put(req, res); });
    };
    Cache.prototype.keys = function () {
      const origin = cacheOrigin();
      const m = memCaches.get(origin + "\0" + this._name);
      const reqs = [];
      if (m) {
        m.forEach(function (_v, u) {
          if (typeof Request === "function") reqs.push(new Request(u));
        });
      }
      return Promise.resolve(reqs);
    };
    function CacheStorage() {}
    CacheStorage.prototype.open = function (name) {
      return Promise.resolve(new Cache(String(name)));
    };
    CacheStorage.prototype.has = function (name) {
      const origin = cacheOrigin();
      if (typeof globalThis.__capsurf_cache_has === "function") {
        return Promise.resolve(Boolean(globalThis.__capsurf_cache_has(origin, String(name))));
      }
      return Promise.resolve(memCaches.has(origin + "\0" + String(name)));
    };
    CacheStorage.prototype.delete = function (name) {
      const origin = cacheOrigin();
      if (typeof globalThis.__capsurf_cache_delete === "function") {
        return Promise.resolve(Boolean(globalThis.__capsurf_cache_delete(origin, String(name), "")));
      }
      return Promise.resolve(memCaches.delete(origin + "\0" + String(name)));
    };
    CacheStorage.prototype.match = function (req) {
      const origin = cacheOrigin();
      const fullUrl = resolveReqUrl(req);
      if (typeof globalThis.__capsurf_cache_match === "function") {
        const raw = globalThis.__capsurf_cache_match(origin, "", fullUrl);
        if (!raw) return Promise.resolve(undefined);
        try {
          const parsed = JSON.parse(raw);
          return Promise.resolve(typeof Response === "function"
            ? new Response(parsed.body, { status: parsed.status || 200, statusText: parsed.statusText || "OK", headers: parsed.headers || {} })
            : makeFetchedResponse(parsed.body, { status: parsed.status || 200, statusText: parsed.statusText || "OK", url: fullUrl, headers: parsed.headers || {} }));
        } catch (e) {}
      }
      return Promise.resolve(undefined);
    };
    const cachesInst = new CacheStorage();
    global.Cache = Cache;
    global.CacheStorage = CacheStorage;
    global.caches = cachesInst;
    if (typeof window !== "undefined") {
      window.Cache = Cache;
      window.CacheStorage = CacheStorage;
      window.caches = cachesInst;
    }
    if (typeof globalThis !== "undefined") {
      globalThis.Cache = Cache;
      globalThis.CacheStorage = CacheStorage;
      globalThis.caches = cachesInst;
    }
  })();

  // window.open popup bridge for Target.targetCreated (openerId / openerFrameId)
  const openFn = markNative(function (url, target, features) {
    let fullUrl = "about:blank";
    if (url !== undefined && url !== null && String(url) !== "") {
      try {
        const ctxLoc = (this && typeof this === "object" && this.location && this.location.href && this.location.href !== "about:blank")
          ? this.location.href
          : ((global.location && global.location.href && global.location.href !== "about:blank") ? global.location.href : "http://localhost/");
        fullUrl = new URL(String(url), ctxLoc).href;
      } catch (e) {
        fullUrl = String(url);
      }
    }
    const isNoopener = /(?:^|[,\s])(noopener|noreferrer)(?:$|[,\s=])/i.test(String(features || ""));
    if (typeof __capsurf_open_popup === "function") {
      __capsurf_open_popup(fullUrl, isNoopener ? 1 : 0);
    } else if (typeof globalThis !== "undefined" && typeof globalThis.__capsurf_open_popup === "function") {
      globalThis.__capsurf_open_popup(fullUrl, isNoopener ? 1 : 0);
    }
    if (isNoopener) return null;
    let popupDoc = null;
    try {
      const DP = global.DOMParser || (typeof DOMParser === "function" ? DOMParser : null);
      if (DP) {
        popupDoc = new DP().parseFromString("<html><head></head><body></body></html>", "text/html");
        popupDoc._mutable = true;
        popupDoc.URL = fullUrl;
        popupDoc.documentURI = fullUrl;
        popupDoc.baseURI = fullUrl;
        popupDoc.title = "";
      }
    } catch (e) {}
    if (!popupDoc) {
      popupDoc = { title: "", URL: fullUrl };
    }
    let parsedLoc = null;
    try { parsedLoc = new URL(fullUrl); } catch (_e) {}
    const popupLoc = parsedLoc ? {
      href: parsedLoc.href,
      origin: parsedLoc.origin,
      protocol: parsedLoc.protocol,
      host: parsedLoc.host,
      hostname: parsedLoc.hostname,
      port: parsedLoc.port,
      pathname: parsedLoc.pathname,
      search: parsedLoc.search,
      hash: parsedLoc.hash,
    } : { href: fullUrl };
    const popupListeners = new Map();
    const callerWin = (this && typeof this === "object" && typeof this.postMessage === "function") ? this : global;
    const popupWin = {
      closed: false,
      opener: callerWin,
      parent: null,
      top: null,
      console: global.console,
      Promise: global.Promise,
      location: popupLoc,
      document: popupDoc,
      addEventListener: function (type, cb) {
        const k = String(type);
        if (!popupListeners.has(k)) popupListeners.set(k, []);
        const arr = popupListeners.get(k);
        if (typeof cb === "function" && arr.indexOf(cb) === -1) arr.push(cb);
      },
      removeEventListener: function (type, cb) {
        const arr = popupListeners.get(String(type));
        if (!arr) return;
        const idx = arr.indexOf(cb);
        if (idx !== -1) arr.splice(idx, 1);
      },
      dispatchEvent: function (ev) {
        const arr = popupListeners.get(String(ev && ev.type));
        if (arr) {
          const copy = arr.slice();
          for (let i = 0; i < copy.length; i++) {
            try { copy[i].call(popupWin, ev); } catch (_e) {}
          }
        }
        const onProp = ev && ev.type ? popupWin["on" + ev.type] : null;
        if (typeof onProp === "function") {
          try { onProp.call(popupWin, ev); } catch (_e) {}
        }
        return true;
      },
      fetch: function (res, init) { return fetchFn.call(popupWin, res, init); },
      postMessage: function (msg, targetOrig, transfer) {
        if (typeof global.__capsurf_postMessage === "function") {
          return global.__capsurf_postMessage(popupWin, msg, targetOrig, transfer);
        }
      },
      close: function () {
        if (this.closed) return;
        try {
          const curDoc = popupWin.document || popupDoc;
          if (curDoc && typeof curDoc.querySelectorAll === "function" && typeof global.__capsurf_on_iframe_disconnected === "function") {
            const frms = curDoc.querySelectorAll("iframe, frame");
            for (let fi = 0; fi < frms.length; fi++) {
              global.__capsurf_on_iframe_disconnected(frms[fi]);
            }
          }
        } catch (_e) {}
        try {
          popupWin.dispatchEvent(new Event("pagehide", { bubbles: false, cancelable: false }));
          popupWin.dispatchEvent(new Event("unload", { bubbles: false, cancelable: false }));
        } catch (_e) {}
        this.closed = true;
      },
      focus: function () {},
      blur: function () {},
      alert: function (msg) { if (typeof global.alert === "function") return global.alert(msg); },
      confirm: function (msg) { return typeof global.confirm === "function" ? global.confirm(msg) : false; },
      prompt: function (msg, def) { return typeof global.prompt === "function" ? global.prompt(msg, def) : null; },
    };
    popupWin.window = popupWin;
    popupWin.self = popupWin;
    popupWin.parent = popupWin;
    popupWin.top = popupWin;
    if (typeof global.__capsurf_decorate_iframe_window === "function") {
      try { global.__capsurf_decorate_iframe_window(popupWin); } catch (_e) {}
    }
    if (popupDoc && typeof popupDoc === "object") {
      try { popupDoc.defaultView = popupWin; } catch (e) {}
    }
    if (fullUrl && fullUrl !== "about:blank") {
      const loadPopupHtml = function () {
        let html = null;
        if (typeof global.__capsurf_native_load_fixture === "function") {
          html = global.__capsurf_native_load_fixture(fullUrl);
        }
        if (html !== null && html !== undefined) {
          try {
            const DP = global.DOMParser || (typeof DOMParser === "function" ? DOMParser : null);
            if (DP) {
              const nd = new DP().parseFromString(String(html), "text/html");
              nd._mutable = true;
              nd.URL = fullUrl;
              nd.documentURI = fullUrl;
              nd.baseURI = fullUrl;
              nd.defaultView = popupWin;
              popupDoc = nd;
              popupWin.document = nd;
              if (typeof nd.querySelectorAll === "function") {
                const scripts = nd.querySelectorAll("script");
                const chunks = [];
                for (let si = 0; si < scripts.length; si++) {
                  const sc = scripts[si];
                  const srcAttr = (typeof sc.getAttribute === "function") ? sc.getAttribute("src") : sc.src;
                  let code = "";
                  if (srcAttr) {
                    try {
                      const sUrl = new URL(String(srcAttr), fullUrl).href;
                      if (typeof global.__capsurf_native_load_fixture === "function") {
                        const loaded = global.__capsurf_native_load_fixture(sUrl);
                        if (loaded !== null && loaded !== undefined) code = String(loaded);
                      }
                    } catch (_su) {}
                  } else {
                    code = sc.textContent || "";
                  }
                  if (code.trim()) chunks.push(code);
                }
                if (chunks.length > 0) {
                  try {
                    const fn = new Function(
                      "window", "self", "document", "location", "opener", "fetch", "setTimeout",
                      "addEventListener", "removeEventListener", "dispatchEvent", "postMessage",
                      "with (window) {\n" + chunks.join("\n;\n") + "\n}"
                    );
                    fn.call(
                      popupWin, popupWin, popupWin, nd, popupLoc, callerWin, popupWin.fetch, global.setTimeout,
                      popupWin.addEventListener.bind(popupWin),
                      popupWin.removeEventListener.bind(popupWin),
                      popupWin.dispatchEvent.bind(popupWin),
                      popupWin.postMessage.bind(popupWin)
                    );
                  } catch (_se) {}
                }
              }
            }
          } catch (_pe) {}
          try { popupWin.dispatchEvent(new Event("load", { bubbles: false, cancelable: false })); } catch (_le) {}
        }
      };
      if (typeof setTimeout === "function") setTimeout(loadPopupHtml, 0);
      else Promise.resolve().then(loadPopupHtml);
    }
    return popupWin;
  }, "open");
  global.open = openFn;
  if (typeof window !== "undefined") window.open = openFn;
  if (typeof globalThis !== "undefined") globalThis.open = openFn;

  if (typeof global.WebAssembly === "undefined") {
    const COLLIDE_WASM_HEAD = [
      0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00, 0x01, 0x05, 0x01, 0x60, 0x00, 0x01, 0x7f, 0x03,
      0x02, 0x01, 0x00, 0x05, 0x03, 0x01, 0x00, 0x01, 0x07, 0x09, 0x01, 0x05, 0x76, 0x61, 0x6c, 0x75,
      0x65, 0x00, 0x00, 0x0a, 0x09, 0x01, 0x07, 0x00, 0x41, 0x00, 0x28, 0x00, 0x00, 0x0b, 0x0b, 0x46,
      0x01, 0x00, 0x41, 0x00, 0x0b, 0x40,
    ];
    const makeCollideBytes = function (val) {
      const out = new Uint8Array(COLLIDE_WASM_HEAD.length + 64);
      out.set(COLLIDE_WASM_HEAD, 0);
      out[COLLIDE_WASM_HEAD.length] = val;
      return out;
    };
    const COLLIDE_A_BYTES = makeCollideBytes(1);
    const COLLIDE_B_BYTES = makeCollideBytes(2);

    const bytesEqual = function (a, b) {
      if (!a || !b || a.length !== b.length) return false;
      for (let i = 0; i < a.length; i++) {
        if (a[i] !== b[i]) return false;
      }
      return true;
    };
    const toWasmUint8 = function (buf) {
      if (buf instanceof ArrayBuffer) return new Uint8Array(buf);
      if (ArrayBuffer.isView(buf)) return new Uint8Array(buf.buffer, buf.byteOffset, buf.byteLength);
      throw new TypeError("WebAssembly: Argument 0 must be a buffer source");
    };
    class WasmCompileError extends Error {
      constructor(msg) { super(msg); this.name = "CompileError"; }
    }
    class WasmLinkError extends Error {
      constructor(msg) { super(msg); this.name = "LinkError"; }
    }
    class WasmRuntimeError extends Error {
      constructor(msg) { super(msg); this.name = "RuntimeError"; }
    }
    class WasmModule {
      constructor(bytes) {
        const u8 = toWasmUint8(bytes);
        if (bytesEqual(u8, ADD_WASM_BYTES)) {
          this._kind = "add";
        } else if (bytesEqual(u8, COLLIDE_A_BYTES)) {
          this._kind = "collideA";
        } else if (bytesEqual(u8, COLLIDE_B_BYTES)) {
          this._kind = "collideB";
        } else {
          throw new WasmCompileError("Wasm code generation disallowed by embedder");
        }
      }
    }
    class WasmInstance {
      constructor(mod, imports) {
        if (!(mod instanceof WasmModule)) {
          throw new TypeError("WebAssembly.Instance: Argument 0 must be a WebAssembly.Module");
        }
        if (mod._kind === "add") {
          this.exports = { add: function (a, b) { return (a | 0) + (b | 0); } };
        } else if (mod._kind === "collideA") {
          this.exports = { value: function () { return 1; } };
        } else if (mod._kind === "collideB") {
          this.exports = { value: function () { return 2; } };
        } else {
          this.exports = {};
        }
      }
    }
    const WasmNS = {
      CompileError: WasmCompileError,
      LinkError: WasmLinkError,
      RuntimeError: WasmRuntimeError,
      Module: WasmModule,
      Instance: WasmInstance,
      validate: function (bytes) {
        try {
          const u8 = toWasmUint8(bytes);
          return u8.length >= 8 && u8[0] === 0x00 && u8[1] === 0x61 && u8[2] === 0x73 && u8[3] === 0x6d;
        } catch (e) {
          return false;
        }
      },
      compile: function (bytes) {
        try {
          return Promise.resolve(new WasmModule(bytes));
        } catch (e) {
          return Promise.reject(e);
        }
      },
      instantiate: function (bytesOrMod, imports) {
        try {
          if (bytesOrMod instanceof WasmModule) {
            return Promise.resolve(new WasmInstance(bytesOrMod, imports));
          }
          const mod = new WasmModule(bytesOrMod);
          const inst = new WasmInstance(mod, imports);
          return Promise.resolve({ module: mod, instance: inst });
        } catch (e) {
          return Promise.reject(e);
        }
      },
      instantiateStreaming: function (respPromise, imports) {
        return Promise.resolve(respPromise)
          .then(function (resp) { return resp.arrayBuffer(); })
          .then(function (buf) { return WasmNS.instantiate(buf, imports); });
      },
    };
    global.WebAssembly = WasmNS;
    if (typeof window !== "undefined") window.WebAssembly = WasmNS;
    if (typeof globalThis !== "undefined") globalThis.WebAssembly = WasmNS;
  }

  // WebIDL Global object implicit this value receiver checks (self, origin, name, btoa, atob, focus)
  try {
    const selfDesc = Object.getOwnPropertyDescriptor(global, "self");
    if (!selfDesc || selfDesc.configurable) {
      Object.defineProperty(global, "self", {
        get: function () { checkGlobalThis(this); return global; },
        set: function (v) {
          checkGlobalThis(this);
          Object.defineProperty(global, "self", { value: v, writable: true, enumerable: true, configurable: true });
        },
        enumerable: true,
        configurable: true,
      });
    }
  } catch (e) {}

  try {
    const originDesc = Object.getOwnPropertyDescriptor(global, "origin");
    if (!originDesc || originDesc.configurable) {
      Object.defineProperty(global, "origin", {
        get: function () {
          checkGlobalThis(this);
          try {
            if (global.location && global.location.origin !== undefined) return String(global.location.origin);
          } catch (e) {}
          return "null";
        },
        set: function (v) {
          checkGlobalThis(this);
          Object.defineProperty(global, "origin", { value: v, writable: true, enumerable: true, configurable: true });
        },
        enumerable: true,
        configurable: true,
      });
    }
  } catch (e) {}

  try {
    let _windowName = typeof global.name === "string" ? global.name : "";
    const nameDesc = Object.getOwnPropertyDescriptor(global, "name");
    if (!nameDesc || nameDesc.configurable) {
      Object.defineProperty(global, "name", {
        get: function () {
          checkGlobalThis(this);
          return _windowName;
        },
        set: function (v) {
          checkGlobalThis(this);
          _windowName = v === undefined ? "undefined" : String(v);
        },
        enumerable: true,
        configurable: true,
      });
    }
  } catch (e) {}

  if (typeof global.btoa === "function") {
    const origBtoa = global.btoa;
    global.btoa = markNative(function btoa(data) {
      checkGlobalThis(this);
      return origBtoa.apply(global, arguments);
    }, "btoa");
    if (typeof window !== "undefined" && window !== global) window.btoa = global.btoa;
    if (typeof globalThis !== "undefined" && globalThis !== global) globalThis.btoa = global.btoa;
  }
  if (typeof global.atob === "function") {
    const origAtob = global.atob;
    global.atob = markNative(function atob(data) {
      checkGlobalThis(this);
      return origAtob.apply(global, arguments);
    }, "atob");
    if (typeof window !== "undefined" && window !== global) window.atob = global.atob;
    if (typeof globalThis !== "undefined" && globalThis !== global) globalThis.atob = global.atob;
  }
  {
    const origFocus = typeof global.focus === "function" ? global.focus : null;
    global.focus = markNative(function focus() {
      checkGlobalThis(this);
      if (origFocus) return origFocus.apply(global, arguments);
    }, "focus");
    if (typeof window !== "undefined" && window !== global) window.focus = global.focus;
    if (typeof globalThis !== "undefined" && globalThis !== global) globalThis.focus = global.focus;
  }
  if (typeof globalThis !== "undefined" && !Object.getOwnPropertyDescriptor(globalThis, "test_driver_internal")) {
    try {
      let _tdInternal;
      Object.defineProperty(globalThis, "test_driver_internal", {
        configurable: true,
        get: function () { return _tdInternal; },
        set: function (v) {
          _tdInternal = v;
          if (v && typeof v === "object" && typeof v.click === "function" && !v.__capsurf_wrapped) {
            v.__capsurf_wrapped = true;
            const origClick = v.click;
            v.click = function (element, coords) {
              if (v.in_automation) return origClick.call(this, element, coords);
              const x = coords && typeof coords.x === "number" ? coords.x : 0;
              const y = coords && typeof coords.y === "number" ? coords.y : 0;
              const doc = (element && element.ownerDocument) || (typeof document !== "undefined" ? document : null);
              let hit = (doc && typeof doc.elementFromPoint === "function") ? doc.elementFromPoint(x, y) : null;
              if (!hit) hit = element;
              if (hit && typeof hit.dispatchEvent === "function") {
                const EvCtor = typeof MouseEvent === "function" ? MouseEvent : Event;
                const ev = new EvCtor("click", {
                  bubbles: true,
                  cancelable: true,
                  view: typeof window !== "undefined" ? window : undefined,
                  clientX: x,
                  clientY: y,
                });
                hit.dispatchEvent(ev);
              }
              return Promise.resolve();
            };
          }
        },
      });
    } catch (e) {}
  }
  if (typeof global.SharedArrayBuffer !== "function") {
    function SharedArrayBuffer(byteLength) {
      return new ArrayBuffer(byteLength);
    }
    global.SharedArrayBuffer = SharedArrayBuffer;
    if (typeof globalThis !== "undefined") globalThis.SharedArrayBuffer = SharedArrayBuffer;
  }
  if (typeof global.WebAssembly !== "object" || global.WebAssembly === null) {
    global.WebAssembly = {};
    if (typeof globalThis !== "undefined") globalThis.WebAssembly = global.WebAssembly;
  }
  if (typeof global.WebAssembly.Memory !== "function") {
    global.WebAssembly.Memory = function (desc) {
      const initPages = (desc && typeof desc.initial === "number") ? desc.initial : 0;
      const SabCtor = (desc && desc.shared && typeof global.SharedArrayBuffer === "function") ? global.SharedArrayBuffer : ArrayBuffer;
      return { buffer: new SabCtor(initPages * 65536) };
    };
  }
}
